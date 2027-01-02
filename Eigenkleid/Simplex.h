// Eigenkleid: the simplex method for linear programs with bounds on the variables and on the rows.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Simplex_H
#define Eigenkleid_Simplex_H

#include <Eigen/Core>
#include <Eigen/SparseCore>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "Random.h"
#include "SparseLu.h"

namespace Eigenkleid {
namespace internal {

// Minimizes c' * x with rowLo <= A * x <= rowHi and lo <= x <= hi, where bounds can be infinite.
//
// Each row i gets a variable n + i with A * x + s = 0, so that all conditions are bounds of variables. The dual simplex
// method with steepest edge pricing makes the basis feasible; it needs reduced costs with the right signs, and costs
// that do not have them are changed for this phase. The primal simplex method then ends with the true costs. After
// a change of bounds, solve() continues from the last basis, as branch and bound needs it.
// Ref: Koberstein, The Dual Simplex Method, Techniques for a Fast and Stable Implementation, Dissertation, Univ.
// Paderborn (2005), and Comput. Optim. Appl. 41 (2008) 185. https://doi.org/10.1007/s10589-008-9207-4
// In the dissertation: 3.1.6 (the method), 4.4 (changed costs). The basis has the product form of 3.1.5, not an LU
// update.
class Simplex {
 public:
  using Vec = Eigen::VectorXd;
  using Columns = Eigen::SparseMatrix<double, Eigen::ColMajor, int>;
  using Rows = Eigen::SparseMatrix<double, Eigen::RowMajor, int>;
  enum class Status { Optimal, Infeasible, Unbounded, Iterations, Numerical };
  // The variables of the basis, for the others whether they are at the upper bound, and the weights of the dual method,
  // which belong to the variables of the basis.
  struct Basis {
    std::vector<int> head;
    std::vector<uint8_t> upper;
    Vec weight;
  };

  Simplex(const Columns& A, const Vec& c, const Vec& rowLo, const Vec& rowHi, const Vec& lo, const Vec& hi)
      : m_m(int(A.rows())), m_n(int(A.cols())), m_all(m_m + m_n), m_A(A) {
    Vec top = rowHi, bottom = rowLo;
    dropNegligible(lo, hi, bottom, top);
    scale();
    m_true = Vec::Zero(m_all);
    m_true.head(m_n) = c.cwiseProduct(m_scale.head(m_n));
    m_cost = m_true;
    m_lo.resize(m_all);
    m_hi.resize(m_all);
    for (int j = 0; j < m_n; ++j) setBounds(j, lo[j], hi[j]);
    for (int i = 0; i < m_m; ++i) setBounds(m_n + i, -top[i], -bottom[i]);
    m_upper.assign(size_t(m_all), 0);
    m_head.resize(size_t(m_m));
    for (int i = 0; i < m_m; ++i) m_head[size_t(i)] = m_n + i;
    m_x = m_d = Vec::Zero(m_all);
    m_weight = Vec::Ones(m_m);
  }

  void setBounds(int j, double lo, double hi) {
    m_lo[j] = lo / m_scale[j];
    m_hi[j] = hi / m_scale[j];
  }
  std::pair<double, double> bounds(int j) const { return {m_lo[j] * m_scale[j], m_hi[j] * m_scale[j]}; }
  // The present basis. Its factors stay ready until the next call, for a return to it with setBasis.
  Basis basis() {
    if (m_factored) m_kept = {m_head, m_lu, m_etas};
    return {m_head, m_upper, m_weight};
  }
  void setBasis(const Basis& b) {
    m_upper = b.upper;
    m_weight = b.weight;
    if (b.head == m_head && m_factored) return;
    m_head = b.head;
    m_factored = m_kept.lu && m_kept.head == m_head;
    if (!m_factored) return;
    m_lu = m_kept.lu;
    m_etas = m_kept.etas;
    place();
  }

  size_t maxIterations = std::numeric_limits<size_t>::max();
  std::function<void()> check;                             // called now and then; it can throw
  double limit = std::numeric_limits<double>::infinity();  // solve() can end when the objective is above it
  size_t iterations() const { return m_iterations; }
  bool aboveLimit() const { return m_above; }

  Status solve() {
    m_above = false;
    for (int j = 0; j < m_all; ++j)
      if (m_lo[j] > m_hi[j]) {
        if (m_lo[j] - m_hi[j] > feasible * std::max(1.0, std::abs(m_lo[j]))) return Status::Infeasible;
        m_lo[j] = m_hi[j];
      }
    m_cost = m_true;
    m_shifted = false;
    if (!start()) return Status::Numerical;
    // A second pass is only needed when the new factorization of the last basis shows that it is not optimal.
    for (int pass = 0; pass < 10; ++pass) {
      makeDualFeasible();
      Status s = dual();
      if (s != Status::Optimal || m_above) return s;
      if (m_shifted) {
        m_cost = m_true;
        m_shifted = false;
        computeDuals();
        s = primal();
        if (s != Status::Optimal) return s;
      }
      // New factors, when the present ones are the result of many steps.
      if (m_etas.size() > 20 && !factor()) return Status::Numerical;
      computePrimals();
      computeDuals();
      if (worstPrimal() <= 10 * feasible && worstDual() <= 10 * optimal) return Status::Optimal;
    }
    return worstPrimal() < 1e-6 && worstDual() < 1e-6 ? Status::Optimal : Status::Numerical;
  }

  Vec x() const { return m_x.head(m_n).cwiseProduct(m_scale.head(m_n)); }
  // The reduced costs c - A' * y of the variables.
  Vec reducedCosts() const { return m_d.head(m_n).cwiseQuotient(m_scale.head(m_n)); }
  // The multipliers -y of the rows: positive for a row at its upper bound.
  Vec multipliers() const { return m_d.tail(m_m).cwiseQuotient(m_scale.tail(m_m)); }
  double objective() const { return m_true.dot(m_x); }

 private:
  static constexpr double feasible = 1e-9, optimal = 1e-9, pivotSize = 1e-7;
  static constexpr double infinite = std::numeric_limits<double>::infinity();
  static constexpr size_t updates = 80;  // of the factors of the basis before new ones
  // The basis after a change of column r is the old one times a matrix that has this column in place of a unit vector.
  struct Eta {
    int r;
    double pivot;
    std::vector<std::pair<int, double>> rest;
  };

  using Factors = SparseLu<Columns>;
  struct Kept {
    std::vector<int> head;
    std::shared_ptr<Factors> lu;
    std::vector<Eta> etas;
  };

  int m_m, m_n, m_all;
  Columns m_A;
  Rows m_R;
  Vec m_scale;  // of the variables: the value is the scaled value times this
  Vec m_true, m_cost, m_lo, m_hi, m_x, m_d, m_weight;
  std::vector<int> m_head, m_place;  // the variable of each basis column, and the column of each variable or -1
  std::vector<uint8_t> m_upper;
  std::shared_ptr<Factors> m_lu;
  std::vector<Eta> m_etas;
  Kept m_kept;
  bool m_factored = false, m_shifted = false, m_above = false;
  size_t m_iterations = 0;
  rnd::Twister m_random{1};

  // Takes the limits from rows whose elements are all rounding errors beside others in their columns, when no values
  // within the bounds are beyond the limit by more than the tolerance. The scaling would make such a row a hard one.
  void dropNegligible(const Vec& lo, const Vec& hi, Vec& rowLo, Vec& rowHi) const {
    std::vector<uint8_t> small(size_t(m_m), 1);
    Vec least = Vec::Zero(m_m), most = Vec::Zero(m_m);
    for (int j = 0; j < m_n; ++j) {
      double largest = 0;
      for (Columns::InnerIterator it(m_A, j); it; ++it) largest = std::max(largest, std::abs(it.value()));
      for (Columns::InnerIterator it(m_A, j); it; ++it) {
        const double a = it.value();
        if (a == 0) continue;
        if (!(std::abs(a) <= 1e-8 * largest)) small[size_t(it.row())] = 0;
        least[it.row()] += a > 0 ? a * lo[j] : a * hi[j];
        most[it.row()] += a > 0 ? a * hi[j] : a * lo[j];
      }
    }
    for (int i = 0; i < m_m; ++i) {
      if (!small[size_t(i)]) continue;
      if (most[i] > rowHi[i] && most[i] <= rowHi[i] + 10 * feasible) rowHi[i] = infinite;
      if (least[i] < rowLo[i] && least[i] >= rowLo[i] - 10 * feasible) rowLo[i] = -infinite;
    }
  }

  // Rows and columns whose least and largest elements have a product near 1; powers of two keep the values exact. An
  // element that is a rounding error beside others in its row and in its column does not count.
  void scale() {
    Vec row = Vec::Ones(m_m), col = Vec::Ones(m_n), inRow = Vec::Zero(m_m), inCol = Vec::Zero(m_n);
    for (int j = 0; j < m_n; ++j)
      for (Columns::InnerIterator it(m_A, j); it; ++it) {
        const double v = std::abs(it.value());
        inRow[it.row()] = std::max(inRow[it.row()], v), inCol[j] = std::max(inCol[j], v);
      }
    for (int pass = 0; pass < 6; ++pass)
      for (const bool rows : {true, false}) {
        Vec& s = rows ? row : col;
        Vec least = Vec::Constant(s.size(), std::numeric_limits<double>::infinity()), most = Vec::Zero(s.size());
        for (int j = 0; j < m_n; ++j)
          for (Columns::InnerIterator it(m_A, j); it; ++it) {
            const double v = std::abs(it.value()) * (rows ? col[j] : row[it.row()]);
            const Eigen::Index k = rows ? it.row() : j;
            if (std::abs(it.value()) > 1e-13 * std::min(inRow[it.row()], inCol[j]))
              least[k] = std::min(least[k], v), most[k] = std::max(most[k], v);
          }
        for (Eigen::Index k = 0; k < s.size(); ++k)
          if (most[k] > 0) s[k] = 1 / std::sqrt(least[k] * most[k]);
      }
    const auto power = [](double v) { return std::exp2(std::round(std::log2(v))); };
    row = row.unaryExpr(power);
    col = col.unaryExpr(power);
    for (int j = 0; j < m_n; ++j)
      for (Columns::InnerIterator it(m_A, j); it; ++it) it.valueRef() *= col[j] * row[it.row()];
    m_A.makeCompressed();
    m_R = m_A;
    m_scale.resize(m_all);
    m_scale.head(m_n) = col;
    m_scale.tail(m_m) = row.cwiseInverse();
  }

  bool isFixed(int j) const { return m_lo[j] == m_hi[j]; }
  bool isFree(int j) const { return std::isinf(m_lo[j]) && std::isinf(m_hi[j]); }
  // How much the reduced cost of a variable outside of the basis has the wrong sign.
  double wrong(int j) const {
    if (isFixed(j)) return 0;
    if (isFree(j)) return std::abs(m_d[j]);
    return std::max(0.0, m_upper[size_t(j)] ? m_d[j] : -m_d[j]);
  }
  double worstDual() const {
    double w = 0;
    for (int j = 0; j < m_all; ++j)
      if (m_place[size_t(j)] < 0) w = std::max(w, wrong(j));
    return w;
  }
  double worstPrimal() const {
    double w = 0;
    for (int j : m_head) w = std::max({w, m_lo[j] - m_x[j], m_x[j] - m_hi[j]});
    return w;
  }

  // ---- the basis ----
  void addColumn(int j, double t, Vec& v) const {
    if (j >= m_n)
      v[j - m_n] += t;
    else
      for (Columns::InnerIterator it(m_A, j); it; ++it) v[it.row()] += t * it.value();
  }
  void place() {
    m_place.assign(size_t(m_all), -1);
    for (int i = 0; i < m_m; ++i) m_place[size_t(m_head[size_t(i)])] = i;
  }
  bool factor() {
    place();
    m_etas.clear();
    std::vector<Eigen::Triplet<double, int>> t;
    for (int i = 0; i < m_m; ++i) {
      const int j = m_head[size_t(i)];
      if (j >= m_n)
        t.emplace_back(j - m_n, i, 1.0);
      else
        for (Columns::InnerIterator it(m_A, j); it; ++it) t.emplace_back(int(it.row()), i, it.value());
    }
    Columns B(m_m, m_m);
    B.setFromTriplets(t.begin(), t.end());
    m_lu = std::make_shared<Factors>(B);
    return m_factored = m_lu->info() == Eigen::Success;
  }
  // The factors of the present basis; one that is singular is replaced by the variables of the rows.
  bool start() {
    if (m_m == 0) {
      m_place.assign(size_t(m_all), -1);
    } else if (!m_factored && !factor()) {
      for (int i = 0; i < m_m; ++i) m_head[size_t(i)] = m_n + i;
      if (!factor()) return false;
      m_weight.setOnes();
    }
    computePrimals();
    computeDuals();
    return true;
  }
  // The solution v of B * v = b.
  Vec forward(const Vec& b) const {
    if (m_m == 0) return b;
    Vec v = m_lu->solve(b);
    for (const Eta& e : m_etas) {
      const double t = v[e.r] / e.pivot;
      if (t != 0)
        for (const auto& p : e.rest) v[p.first] -= p.second * t;
      v[e.r] = t;
    }
    return v;
  }
  // The solution v of B' * v = b.
  Vec backward(Vec b) const {
    if (m_m == 0) return b;
    for (size_t k = m_etas.size(); k-- > 0;) {
      const Eta& e = m_etas[k];
      double t = b[e.r];
      for (const auto& p : e.rest) t -= p.second * b[p.first];
      b[e.r] = t / e.pivot;
    }
    return m_lu->transpose().solve(b);
  }
  // Variable q takes the place of the variable in column r of the basis; column = B \ a(q).
  void exchange(int r, int q, const Vec& column) {
    Eta e{r, column[r], {}};
    for (int i = 0; i < m_m; ++i)
      if (i != r && std::abs(column[i]) > 1e-14) e.rest.emplace_back(i, column[i]);
    m_etas.push_back(std::move(e));
    m_place[size_t(m_head[size_t(r)])] = -1;
    m_head[size_t(r)] = q;
    m_place[size_t(q)] = r;
  }
  void computePrimals() {
    Vec b = Vec::Zero(m_m);
    for (int j = 0; j < m_all; ++j) {
      if (m_place[size_t(j)] >= 0) continue;
      if (std::isinf(m_lo[j]) != std::isinf(m_hi[j])) m_upper[size_t(j)] = std::isinf(m_lo[j]);
      m_x[j] = isFree(j) ? 0 : m_upper[size_t(j)] ? m_hi[j] : m_lo[j];
      if (m_x[j] != 0) addColumn(j, -m_x[j], b);
    }
    const Vec v = forward(b);
    for (int i = 0; i < m_m; ++i) m_x[m_head[size_t(i)]] = v[i];
  }
  void computeDuals() {
    Vec b(m_m);
    for (int i = 0; i < m_m; ++i) b[i] = m_cost[m_head[size_t(i)]];
    const Vec y = backward(b);
    m_d.head(m_n) = m_cost.head(m_n) - m_A.transpose() * y;
    m_d.tail(m_m) = m_cost.tail(m_m) - y;
    for (int j : m_head) m_d[j] = 0;
  }
  // The elements v' * a(j) of all variables.
  void rowOf(const Vec& v, Vec& row) const {
    row.setZero(m_all);
    for (int i = 0; i < m_m; ++i) {
      const double t = v[i];
      if (std::abs(t) < 1e-14) continue;
      row[m_n + i] = t;
      for (Rows::InnerIterator it(m_R, i); it; ++it) row[it.col()] += t * it.value();
    }
  }
  bool renew() {
    if (!factor()) return false;
    computePrimals();
    computeDuals();
    return true;
  }
  void changeCost(int j, double by) {
    m_cost[j] += by;
    m_d[j] += by;
    m_shifted = true;
  }

  // A variable with two bounds goes to the one that fits its reduced cost; other wrong signs go away with the cost.
  void makeDualFeasible() {
    bool moved = false;
    for (int j = 0; j < m_all; ++j) {
      if (m_place[size_t(j)] >= 0 || wrong(j) <= optimal) continue;
      if (std::isfinite(m_lo[j]) && std::isfinite(m_hi[j])) {
        m_upper[size_t(j)] = !m_upper[size_t(j)];
        moved = true;
      } else {
        changeCost(j, -m_d[j]);
      }
    }
    if (moved) computePrimals();
  }

  // Whether the row v' * [A, I], whose product with all variables is 0, proves that no point is within the bounds: the
  // product has the same sign for all values between them, also when one bound changes by the tolerance.
  bool provesInfeasible(const Vec& v) const {
    static constexpr double rounding = 1e-13;
    double least = 0, most = 0, size = 0, largest = 0;
    for (int j = 0; j < m_all; ++j) {
      double a = 0, terms = 0;
      if (j >= m_n)
        a = v[j - m_n], terms = std::abs(a);
      else
        for (Columns::InnerIterator it(m_A, j); it; ++it) {
          a += v[it.row()] * it.value();
          terms += std::abs(v[it.row()] * it.value());
        }
      if (a == 0) continue;
      // With an infinite bound only a coefficient that is a rounding error counts as 0.
      const bool zero = std::abs(a) <= 10 * rounding * std::max(terms, 1.0);
      const double low = a > 0 ? m_lo[j] : m_hi[j], high = a > 0 ? m_hi[j] : m_lo[j];
      if (!(zero && std::isinf(low))) least += a * low;
      if (!(zero && std::isinf(high))) most += a * high;
      for (double b : {low, high})
        if (std::isfinite(b)) size += terms * std::abs(b);
      largest = std::max(largest, std::abs(a));
    }
    const double margin = feasible * largest + rounding * size;
    return least > margin || most < -margin;
  }

  // ---- the dual simplex method ----
  Status dual() {
    size_t still = 0;  // steps in a row that do not change the objective
    Vec row;
    std::vector<int> candidates, group, passed;
    int failures = 0, doubts = 0;
    double pivotLimit = pivotSize;
    while (true) {
      if (m_etas.size() >= updates && !renew()) return Status::Numerical;
      if (m_iterations >= maxIterations) return Status::Iterations;
      if (check && m_iterations % 64 == 0) check();
      if (!m_shifted && std::isfinite(limit) && m_cost.dot(m_x) > limit) {
        m_above = true;
        return Status::Optimal;
      }
      // The variable that leaves the basis.
      int r = -1;
      double most = 0;
      for (int i = 0; i < m_m; ++i) {
        const int j = m_head[size_t(i)];
        const double over = std::max(m_lo[j] - m_x[j], m_x[j] - m_hi[j]);
        if (over > feasible && over * over > most * m_weight[i]) most = over * over / m_weight[i], r = i;
      }
      if (r < 0) return Status::Optimal;
      ++m_iterations;
      const int out = m_head[size_t(r)];
      const bool toUpper = m_x[out] > m_hi[out];
      const double sign = toUpper ? 1 : -1;
      Vec unit = Vec::Zero(m_m);
      unit[r] = 1;
      const Vec rho = backward(unit);
      m_weight[r] = rho.squaredNorm();
      rowOf(rho, row);

      // The ratio test. Ref: Koberstein (2005) 6.2.2.4. Each reduced cost d - t * sign * row reaches 0 at some t. A
      // variable with two bounds can pass this point and go to its other bound while the slope of the objective stays
      // positive (3.2). In each group of nearly equal ratios the largest pivot is taken. The slope is the distance of
      // the leaving variable to its bound when all passed variables have moved. When it is 0 within the tolerance after
      // the last group, a solution exists, at which all of them are at their other bounds: this group must not be
      // passed.
      candidates.clear();
      passed.clear();
      for (int j = 0; j < m_all; ++j) {
        if (m_place[size_t(j)] >= 0 || isFixed(j)) continue;
        const double a = sign * row[j];
        if (std::abs(a) > pivotLimit && (isFree(j) || (m_upper[size_t(j)] ? a < 0 : a > 0))) candidates.push_back(j);
      }
      double largest = 1;
      for (int j : candidates) largest = std::max(largest, std::abs(row[j]));
      group.clear();
      double slope = sign * m_x[out] - sign * (toUpper ? m_hi[out] : m_lo[out]);
      int q = -1;
      while (!candidates.empty()) {
        double end = std::numeric_limits<double>::infinity();
        for (int j : candidates) end = std::min(end, (std::abs(m_d[j]) + optimal) / std::abs(row[j]));
        group.clear();
        double loss = 0;
        for (int j : candidates)
          if (std::abs(m_d[j]) / std::abs(row[j]) <= end) {
            group.push_back(j);
            loss += std::abs(row[j]) * (m_hi[j] - m_lo[j]);
          }
        if (slope - loss > feasible * largest) {
          slope -= loss;
          passed.insert(passed.end(), group.begin(), group.end());
          candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                          [&](int j) { return std::abs(m_d[j]) / std::abs(row[j]) <= end; }),
                           candidates.end());
          continue;
        }
        for (int j : group)
          if (q < 0 || std::abs(row[j]) > std::abs(row[q])) q = j;
        break;
      }
      if (q < 0) {
        // Without a candidate the program probably has no solution (6.2.2.1). New factors and the row itself must show
        // it.
        if (!m_etas.empty()) {
          if (!renew()) return Status::Numerical;
          continue;
        }
        if (provesInfeasible(rho)) return Status::Infeasible;
        if (++doubts > 20) return Status::Numerical;
        if (group.empty()) {  // perhaps there is a candidate with a small pivot
          if (pivotLimit < pivotSize) return Status::Numerical;
          pivotLimit = 1e-3 * pivotSize;
          continue;
        }
        passed.resize(passed.size() - group.size());
        for (int j : group)
          if (q < 0 || std::abs(row[j]) > std::abs(row[q])) q = j;
      }
      Vec column = Vec::Zero(m_m);
      addColumn(q, 1, column);
      column = forward(column);
      if (std::abs(column[r] - row[q]) > 1e-7 * (1 + std::abs(column[r])) || std::abs(column[r]) < pivotLimit / 10) {
        if (m_etas.empty() && ++failures > 20) return Status::Numerical;
        if (!renew()) return Status::Numerical;
        if (failures) perturb();
        continue;
      }

      if (!passed.empty()) {
        Vec b = Vec::Zero(m_m);
        for (int j : passed) {
          m_upper[size_t(j)] = !m_upper[size_t(j)];
          const double to = m_upper[size_t(j)] ? m_hi[j] : m_lo[j];
          addColumn(j, m_x[j] - to, b);
          m_x[j] = to;
        }
        b = forward(b);
        for (int i = 0; i < m_m; ++i) m_x[m_head[size_t(i)]] += b[i];
      }
      // The step of the dual variables.
      double t = m_d[q] / column[r];
      if (t * sign < 0) {
        changeCost(q, -m_d[q]);
        t = 0;
      }
      if (t != 0)
        for (int j = 0; j < m_all; ++j)
          if (m_place[size_t(j)] < 0 && row[j] != 0) m_d[j] -= t * row[j];
      m_d[q] = 0;
      m_d[out] = -t;
      still = std::abs(t) < 1e-12 ? still + 1 : 0;
      // The step of the primal variables.
      const double bound = toUpper ? m_hi[out] : m_lo[out], step = (m_x[out] - bound) / column[r];
      for (int i = 0; i < m_m; ++i) m_x[m_head[size_t(i)]] -= step * column[i];
      m_x[q] += step;
      m_x[out] = bound;
      m_upper[size_t(out)] = toUpper;
      // The weights: the squared lengths of the rows of the inverse. Ref: Forrest & Goldfarb, Math. Program. 57
      // (1992) 341, eq. 3.4. https://doi.org/10.1007/BF01581089
      const Vec tau = forward(rho);
      const double wr = m_weight[r];
      for (int i = 0; i < m_m; ++i) {
        if (i == r || column[i] == 0) continue;
        const double k = column[i] / column[r];
        m_weight[i] = std::max(m_weight[i] - 2 * k * tau[i] + k * k * wr, 1e-4);
      }
      m_weight[r] = std::max(wr / (column[r] * column[r]), 1e-4);
      exchange(r, q, column);
      pivotLimit = pivotSize;
      // Rounding can give small wrong signs; they go into the costs.
      for (int j : group)
        if (m_place[size_t(j)] < 0 && wrong(j) > 0) changeCost(j, -m_d[j]);
      if (still > 50 + size_t(m_m) / 10) {
        perturb();
        still = 0;
      }
    }
  }
  // Ref: Koberstein (2005) 6.3.1, with one size for all columns.
  // Small random changes of the costs that keep the signs of the reduced costs end a sequence of steps of length 0.
  void perturb() {
    for (int j = 0; j < m_all; ++j) {
      if (m_place[size_t(j)] >= 0 || isFixed(j) || isFree(j)) continue;
      const double by = (1 + std::abs(m_cost[j])) * 1e-6 * (0.5 + rnd::uniform(m_random));
      changeCost(j, m_upper[size_t(j)] ? -by : by);
    }
  }

  // ---- the primal simplex method, from a feasible basis ----
  // The weights are those of the devex rule: squares of the approximate column lengths in a framework of variables.
  // Ref: Harris, Math. Program. 5 (1973) 1, 3.1.7 and 3.1.8. https://doi.org/10.1007/BF01580108
  Status primal() {
    Vec weight, row;
    std::vector<uint8_t> framework(static_cast<size_t>(m_all));
    const auto rectify = [&] {
      weight.setOnes(m_all);
      for (size_t j = 0; j < framework.size(); ++j) framework[j] = m_place[j] < 0;
    };
    rectify();
    size_t still = 0;
    int failures = 0;
    while (true) {
      if (m_etas.size() >= updates && !renew()) return Status::Numerical;
      if (m_iterations >= maxIterations) return Status::Iterations;
      if (check && m_iterations % 64 == 0) check();
      // The variable that enters. After many steps of length 0 it is the first one, which cannot cycle.
      // Ref: Bland, Math. Oper. Res. 2 (1977) 103. https://doi.org/10.1287/moor.2.2.103
      const bool first = still > 200 + size_t(m_m);
      int q = -1;
      double most = 0;
      for (int j = 0; j < m_all; ++j) {
        if (m_place[size_t(j)] >= 0) continue;
        const double w = wrong(j);
        if (w <= optimal || w * w <= most * weight[j]) continue;
        most = w * w / weight[j];
        q = j;
        if (first) break;
      }
      if (q < 0) return Status::Optimal;
      ++m_iterations;
      const double sign = m_d[q] < 0 ? 1 : -1;  // whether the variable grows
      Vec column = Vec::Zero(m_m);
      addColumn(q, 1, column);
      column = forward(column);
      // The first basic variable at a bound; of nearly equal ones the one with the largest pivot.
      const auto room = [&](int i, double slack) {
        const int j = m_head[size_t(i)];
        const double a = sign * column[i], bound = a > 0 ? m_lo[j] : m_hi[j];
        return std::isinf(bound) ? std::numeric_limits<double>::infinity()
                                 : std::max(0.0, (a > 0 ? m_x[j] - bound : bound - m_x[j]) + slack) / std::abs(a);
      };
      double end = std::numeric_limits<double>::infinity();
      for (int i = 0; i < m_m; ++i)
        if (std::abs(column[i]) > pivotSize) end = std::min(end, room(i, first ? 0 : feasible));
      int r = -1;
      if (std::isfinite(end))
        for (int i = 0; i < m_m; ++i)
          if (std::abs(column[i]) > pivotSize && room(i, 0) <= end &&
              (r < 0 || (first ? m_head[size_t(i)] < m_head[size_t(r)] : std::abs(column[i]) > std::abs(column[r]))))
            r = i;
      double step = r < 0 ? std::numeric_limits<double>::infinity() : room(r, 0);
      const double across = m_hi[q] - m_lo[q];
      if (across <= step) {  // to the other bound, without a change of the basis
        if (std::isinf(across)) {
          if (m_etas.empty()) return Status::Unbounded;
          if (!renew()) return Status::Numerical;
          continue;
        }
        for (int i = 0; i < m_m; ++i) m_x[m_head[size_t(i)]] -= sign * across * column[i];
        m_upper[size_t(q)] = !m_upper[size_t(q)];
        m_x[q] = m_upper[size_t(q)] ? m_hi[q] : m_lo[q];
        still = 0;
        continue;
      }
      Vec unit = Vec::Zero(m_m);
      unit[r] = 1;
      rowOf(backward(unit), row);
      if (std::abs(column[r] - row[q]) > 1e-7 * (1 + std::abs(column[r]))) {
        if (m_etas.empty() && ++failures > 20) return Status::Numerical;
        if (!renew()) return Status::Numerical;
        if (failures) weight[q] *= 1e6;
        continue;
      }
      still = step * std::abs(m_d[q]) < 1e-14 * (1 + std::abs(m_true.dot(m_x))) ? still + 1 : 0;
      const int out = m_head[size_t(r)];
      const bool toUpper = sign * column[r] < 0;
      for (int i = 0; i < m_m; ++i) m_x[m_head[size_t(i)]] -= sign * step * column[i];
      m_x[q] += sign * step;
      m_x[out] = toUpper ? m_hi[out] : m_lo[out];
      m_upper[size_t(out)] = toUpper;
      // The exact weight of the column that enters: its square length in the framework.
      double wq = framework[size_t(q)];
      for (int i = 0; i < m_m; ++i)
        if (framework[size_t(m_head[size_t(i)])]) wq += column[i] * column[i];
      const bool failed = wq < 0.25 * weight[q];
      const double t = m_d[q] / column[r];
      for (int j = 0; j < m_all; ++j) {
        if (m_place[size_t(j)] >= 0 || row[j] == 0) continue;
        m_d[j] -= t * row[j];
        const double k = row[j] / column[r];
        weight[j] = std::max(weight[j], k * k * wq);
      }
      m_d[q] = 0;
      m_d[out] = -t;
      weight[out] = std::max(wq / (column[r] * column[r]), 1.0);
      exchange(r, q, column);
      if (failed) rectify();
      m_weight.setOnes();  // the dual method starts again with new weights
    }
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_Simplex_H
