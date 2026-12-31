// Eigenkleid: presolve steps for linear programs with integer variables, and the search in the coordinates of a
// lattice.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_IntegerProgram_H
#define Eigenkleid_IntegerProgram_H

#include <numeric>
#include <optional>

#include "BranchAndBound.h"

namespace Eigenkleid {
namespace internal {

// Minimizes c' * x with rowLo <= A * x <= rowHi and lo <= x <= hi, where some variables must be whole numbers.
//
// Branch and bound need not end when an integer variable has no bound: 3 * x + 3 * y = 1 has solutions in every branch
// but no whole ones. So the rows first give bounds. When a variable stays without bounds and the search does not end
// soon, it starts again with other variables, for which the rows have a triangular form. The same happens for very wide
// bounds.
class IntegerProgram {
 public:
  using Vec = Simplex::Vec;
  using Columns = Simplex::Columns;
  using Rows = Simplex::Rows;
  using Status = BranchAndBound::Status;
  struct Problem {
    Columns A;
    Vec c, rowLo, rowHi, lo, hi;
    std::vector<uint8_t> whole;
  };

  double relativeGap = 1e-6, absoluteGap = 1e-9;
  size_t maxNodes = std::numeric_limits<size_t>::max();
  double maxSeconds = std::numeric_limits<double>::infinity();
  size_t maxOpenNodes = 30000;  // while an integer variable has no bounds: the tree gets deep, and each node slower
  std::function<void()> check;

  explicit IntegerProgram(Problem p) : m_p(std::move(p)) {}

  const Vec& x() const { return m_x; }
  // A lower bound of the objective of all solutions.
  double bound() const { return m_bound; }
  size_t solutions() const { return m_solutions; }
  size_t nodes() const { return m_nodes; }

  Status solve(const Vec& start) {
    const Status s = search(start);
    if (s != Status::Unbounded) return s;
    // The linear program has no least value. The integer program has none either, when it has a solution.
    IntegerProgram any(*this);
    any.m_p.c.setZero();
    any.m_x.resize(0);
    const bool none = any.search(start) == Status::Infeasible;
    m_nodes = any.m_nodes;
    return none ? Status::Infeasible : Status::Unbounded;
  }

  // Makes the rows and the bounds of integer variables tighter. The result is false when there is no solution.
  // Ref: Achterberg et al., Proc. 26th RAMP Symp. (2014) 181, 2 and 6. A row with whole numbers only is also divided by
  // their greatest common divisor, and then its limits can be whole numbers.
  static bool strengthen(Problem& p) {
    const Rows R = p.A;
    // The bounds of the other variables serve only in this function.
    Vec lo = p.lo, hi = p.hi;
    for (Eigen::Index j = 0; j < lo.size(); ++j) {
      if (p.whole[size_t(j)]) lo[j] = std::ceil(lo[j] - tolerance), hi[j] = std::floor(hi[j] + tolerance);
      if (lo[j] > hi[j] + tolerance) return false;
    }
    for (Eigen::Index i = 0; i < R.rows(); ++i) {
      const double unit = divisor(R, i, p.whole);
      if (unit == 0) continue;
      p.rowLo[i] = std::ceil(p.rowLo[i] / unit - tolerance) * unit;
      p.rowHi[i] = std::floor(p.rowHi[i] / unit + tolerance) * unit;
      if (p.rowLo[i] > p.rowHi[i] + tolerance * unit) return false;
    }
    bool changed = true;
    for (int round = 0; round < 20 && changed; ++round) {
      changed = false;
      for (Eigen::Index i = 0; i < R.rows(); ++i) {
        Activity least, most;
        double size = 1;
        for (Rows::InnerIterator it(R, i); it; ++it) {
          const double a = it.value(), l = a * lo[it.col()], h = a * hi[it.col()];
          if (a == 0) continue;
          least.add(std::min(l, h), 1);
          most.add(std::max(l, h), 1);
          for (double term : {l, h})
            if (std::isfinite(term)) size = std::max(size, std::abs(term));
        }
        const double room = tolerance * size;
        if (least.value() > p.rowHi[i] + room || most.value() < p.rowLo[i] - room) return false;
        for (Rows::InnerIterator it(R, i); it; ++it) {
          const Eigen::Index j = it.col();
          const double a = it.value();
          if (std::abs(a) < 1e-9 || lo[j] == hi[j]) continue;
          least.add(std::min(a * lo[j], a * hi[j]), -1);
          most.add(std::max(a * lo[j], a * hi[j]), -1);
          double top = (p.rowHi[i] - least.value()) / a, bottom = (p.rowLo[i] + most.value(-1)) / a;
          if (a < 0) std::swap(top, bottom);
          const double loose = std::max(room / std::abs(a), tolerance);
          double worth = 0.5;  // smaller changes of the bounds of the other variables can go on without end
          if (p.whole[size_t(j)]) {
            top = std::floor(top + loose);
            bottom = std::ceil(bottom - loose);
          } else {
            top += loose;
            bottom -= loose;
            worth = 1e-2 * std::max(1.0, std::min(hi[j] - lo[j], farthest));
          }
          if (std::abs(top) < farthest && top < hi[j] - worth) hi[j] = top, changed = true;
          if (std::abs(bottom) < farthest && bottom > lo[j] + worth) lo[j] = bottom, changed = true;
          if (lo[j] > hi[j] + (p.whole[size_t(j)] ? 0 : 2 * loose)) return false;
          least.add(std::min(a * lo[j], a * hi[j]), 1);
          most.add(std::max(a * lo[j], a * hi[j]), 1);
        }
      }
    }
    for (Eigen::Index j = 0; j < lo.size(); ++j)
      if (p.whole[size_t(j)]) p.lo[j] = lo[j], p.hi[j] = hi[j];
    return true;
  }

 private:
  using Whole = Eigen::Matrix<int64_t, Eigen::Dynamic, Eigen::Dynamic>;
  static constexpr double tolerance = 1e-6;
  static constexpr double farthest = 1e9;      // bounds beyond this do not help the search
  static constexpr int64_t largest = 1 << 20;  // of the numbers in the change of the variables
  static constexpr double infinite = std::numeric_limits<double>::infinity();
  static constexpr double wide = 100;       // a range with more values can take as long as one without bounds
  static constexpr size_t patience = 2000;  // nodes before the search changes to other variables

  // A sum with infinite terms of one sign.
  struct Activity {
    double sum = 0, sign = 0;
    int infinities = 0;
    void add(double term, int times) {
      if (std::isfinite(term))
        sum += times * term;
      else
        infinities += times, sign = term;
    }
    double value(int times = 1) const { return times * (infinities ? sign : sum); }
  };
  // The same problem with x = origin + basis * y.
  struct Lattice {
    Problem p;
    Vec origin;
    Columns basis;
  };

  Problem m_p;
  std::vector<int64_t> m_cost;  // the direction of the cost in the integer variables, or 0
  Vec m_x;
  double m_bound = -infinite, m_value = infinite;
  size_t m_solutions = 0, m_nodes = 0;
  std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();

  // The largest number of which all coefficients of a row are multiples, when all its variables are whole numbers; 0
  // when there is no simple one, or when the row has another variable (unless mixed is set).
  static double divisor(const Rows& R, Eigen::Index i, const std::vector<uint8_t>& whole, bool mixed = false) {
    for (const double scale : {1.0, 2.0, 3.0, 10.0, 100.0, 1000.0}) {
      int64_t g = 0;
      bool fits = true;
      for (Rows::InnerIterator it(R, i); it && fits; ++it) {
        if (it.value() == 0) continue;
        const double a = it.value() * scale;
        if (!mixed && !whole[size_t(it.col())]) return 0;
        fits = std::abs(a) < 1e12 && std::abs(a - std::round(a)) <= 1e-12 * std::abs(a);
        if (fits) g = std::gcd(g, int64_t(std::llround(a)));
      }
      if (fits) return double(g) / scale;
    }
    return 0;
  }

  // Equations can give the other variables from the integer ones. This adds the rows and the bounds of other variables
  // in which they are replaced and only integer variables are left. The cost becomes a row without limits, for
  // lattice(). Ref: Aardal & Wolsey (2010), Lemma 1, for combinations of the equations.
  void project() {
    const Rows R = m_p.A;
    const Eigen::Index n = m_p.c.size(), m = R.rows();
    struct Row {
      std::vector<int64_t> a;
      double lo, hi;
      bool changed;
    };
    std::vector<Row> rows;
    m_cost.assign(size_t(n), 0);
    if (n > 400 || m > 400) return;
    const auto add = [&](const Rows& from, Eigen::Index i, double lo, double hi) {
      const double unit = divisor(from, i, m_p.whole, true);
      if (unit == 0) return false;
      Row r{std::vector<int64_t>(size_t(n), 0), lo / unit, hi / unit, false};
      for (Rows::InnerIterator it(from, i); it; ++it) r.a[size_t(it.col())] = std::llround(it.value() / unit);
      rows.push_back(std::move(r));
      return true;
    };
    const bool cost = add(Rows(m_p.c.transpose().sparseView()), 0, -infinite, infinite);
    for (Eigen::Index i = 0; i < m; ++i) add(R, i, m_p.rowLo[i], m_p.rowHi[i]);
    for (Eigen::Index j = 0; j < n; ++j)
      if (!m_p.whole[size_t(j)] && (std::isfinite(m_p.lo[j]) || std::isfinite(m_p.hi[j]))) {
        rows.push_back({std::vector<int64_t>(size_t(n), 0), m_p.lo[j], m_p.hi[j], false});
        rows.back().a[size_t(j)] = 1;
      }
    for (size_t j = 0; j < size_t(n); ++j) {
      if (m_p.whole[j]) continue;
      size_t pivot = rows.size();
      for (size_t k = cost; k < rows.size(); ++k)
        if (rows[k].a[j] != 0 && rows[k].lo == rows[k].hi &&
            (pivot == rows.size() || std::abs(rows[k].a[j]) < std::abs(rows[pivot].a[j])))
          pivot = k;
      if (pivot == rows.size()) continue;
      const Row used = rows[pivot];
      rows.erase(rows.begin() + std::ptrdiff_t(pivot));
      for (Row& r : rows) {
        if (r.a[j] == 0) continue;
        const int64_t common = std::gcd(r.a[j], used.a[j]), sign = used.a[j] < 0 ? -1 : 1;
        const int64_t f = std::abs(used.a[j]) / common, g = sign * r.a[j] / common;
        int64_t all = 0;
        for (size_t v = 0; v < size_t(n); ++v) {
          r.a[v] = f * r.a[v] - g * used.a[v];
          if (std::abs(r.a[v]) > largest) return;
          all = std::gcd(all, r.a[v]);
        }
        const double unit = double(std::max<int64_t>(all, 1));
        for (int64_t& v : r.a) v /= int64_t(unit);
        r.lo = (double(f) * r.lo - double(g) * used.lo) / unit;
        r.hi = (double(f) * r.hi - double(g) * used.lo) / unit;
        r.changed = true;
      }
    }
    const auto onlyWhole = [&](const Row& r) {
      for (size_t v = 0; v < size_t(n); ++v)
        if (r.a[v] != 0 && !m_p.whole[v]) return false;
      return true;
    };
    if (cost && onlyWhole(rows[0])) m_cost = rows[0].a;
    std::vector<Eigen::Triplet<double, int>> t;
    for (Eigen::Index i = 0; i < m; ++i)
      for (Rows::InnerIterator it(R, i); it; ++it) t.emplace_back(int(i), int(it.col()), it.value());
    std::vector<double> lo(m_p.rowLo.data(), m_p.rowLo.data() + m), hi(m_p.rowHi.data(), m_p.rowHi.data() + m);
    for (size_t k = cost; k < rows.size(); ++k) {
      if (!rows[k].changed || !onlyWhole(rows[k])) continue;
      for (size_t v = 0; v < size_t(n); ++v)
        if (rows[k].a[v] != 0) t.emplace_back(int(lo.size()), int(v), double(rows[k].a[v]));
      lo.push_back(rows[k].lo);
      hi.push_back(rows[k].hi);
    }
    m_p.A.resize(Eigen::Index(lo.size()), n);
    m_p.A.setFromTriplets(t.begin(), t.end());
    m_p.rowLo = Eigen::Map<const Vec>(lo.data(), Eigen::Index(lo.size()));
    m_p.rowHi = Eigen::Map<const Vec>(hi.data(), Eigen::Index(hi.size()));
  }

  // Whether an integer variable has a range of more than this width; by default, no bound on one side.
  static bool isWide(const Problem& p, Eigen::Index j, double width) {
    return p.whole[size_t(j)] && (std::isinf(p.lo[j]) || std::isinf(p.hi[j]) || p.hi[j] - p.lo[j] > width);
  }
  static bool isOpen(const Problem& p, double width = infinite) {
    for (Eigen::Index j = 0; j < p.c.size(); ++j)
      if (isWide(p, j, width)) return true;
    return false;
  }

  Status search(const Vec& start) {
    if (!strengthen(m_p)) return Status::Infeasible;
    if (!isOpen(m_p, wide)) return run(m_p, start, maxNodes, nullptr);
    const Status first = run(m_p, start, std::min(maxNodes, patience), nullptr);
    if (first == Status::Optimal || first == Status::Infeasible || stopped()) return first;
    project();
    if (!strengthen(m_p)) return Status::Infeasible;
    bool none = false;
    std::optional<Lattice> other = lattice(none);
    if (none || (other && !strengthen(other->p))) return Status::Infeasible;
    if (first == Status::Unbounded) return first;
    Problem& p = other ? other->p : m_p;
    const double shift = other ? m_p.c.dot(other->origin) : 0;
    // The best solution can give bounds, so the search starts again with them. Without bounds it may have no end.
    for (const size_t nodes : {maxOpenNodes / 5, maxOpenNodes}) {
      if (!strengthenWithCost(p, shift)) return finish();
      const bool open = isOpen(p);
      const size_t left = maxNodes - m_nodes;
      const Status s = run(p, m_x.size() ? m_x : start, open ? std::min(left, nodes) : left, other ? &*other : nullptr);
      if (s == Status::Infeasible) return finish();
      if (s != Status::Limit || !open || stopped()) return s;
    }
    return Status::Limit;
  }
  // No solution is better than the best one.
  Status finish() {
    if (!m_solutions) return Status::Infeasible;
    m_bound = m_value;
    return Status::Optimal;
  }
  // Bounds from the limits of the cost: the bound of the search and the best solution. The result is false when there
  // is no better solution.
  bool strengthenWithCost(Problem& form, double shift) const {
    Problem p = form;
    const double room = tolerance * std::max(1.0, std::abs(m_bound));
    const Eigen::Index m = p.A.rows(), n = p.A.cols();
    std::vector<Eigen::Triplet<double, int>> t;
    for (Eigen::Index j = 0; j < n; ++j) {
      for (Columns::InnerIterator it(p.A, j); it; ++it) t.emplace_back(int(it.row()), int(j), it.value());
      if (p.c[j] != 0) t.emplace_back(int(m), int(j), p.c[j]);
    }
    p.A.resize(m + 1, n);
    p.A.setFromTriplets(t.begin(), t.end());
    p.rowLo.conservativeResize(m + 1);
    p.rowHi.conservativeResize(m + 1);
    p.rowLo[m] = m_bound - shift - room;
    p.rowHi[m] = m_solutions ? m_value - shift : infinite;
    if (!strengthen(p)) return false;
    form.lo = p.lo;
    form.hi = p.hi;
    return true;
  }
  double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count(); }
  bool stopped() const { return m_nodes >= maxNodes || seconds() > maxSeconds; }

  // Branch and bound for one form of the problem. It keeps the best solution of all runs.
  Status run(const Problem& p, const Vec& start, size_t nodes, const Lattice* form) {
    BranchAndBound b(p.A, p.c, p.rowLo, p.rowHi, p.lo, p.hi, p.whole);
    b.relativeGap = relativeGap;
    b.absoluteGap = absoluteGap;
    b.maxNodes = nodes;
    b.maxSeconds = maxSeconds - seconds();
    b.check = check;
    if (!form) b.suggest(start);
    const Status s = b.solve();
    m_nodes += b.nodes();
    m_solutions += b.solutions();
    const double shift = form ? m_p.c.dot(form->origin) : 0;
    if (b.found() && b.objective() + shift < m_value) {
      m_value = b.objective() + shift;
      m_x = form ? Vec(form->origin + form->basis * b.x()) : b.x();
      m_x.array() += 0.0;  // no negative zeros
    }
    m_bound = std::min(std::max(m_bound, b.bound() + shift), m_value);
    return s;
  }

  // Other integer variables y in place of those that have no bounds, and of those that share an equation with them. All
  // solutions in whole numbers of the equations have the form x = x0 + Q * y, and the Hermite normal form (D, 0) = W *
  // U gives x0 and Q; there is no solution when a step does not give whole numbers. The other rows and the bounds
  // follow the equations in W, so that they are triangular in y too: each row with two limits bounds one more variable.
  // Ref: Aardal & Wolsey, Math. Program. 121 (2010) 337, 1.1 and Observation 2.
  // https://doi.org/10.1007/s10107-008-0236-7
  std::optional<Lattice> lattice(bool& none) const {
    const Problem& p = m_p;
    const Rows R = p.A;
    const Eigen::Index n = p.c.size(), m = R.rows();
    std::vector<double> unit(static_cast<size_t>(m));
    for (Eigen::Index i = 0; i < m; ++i) unit[size_t(i)] = divisor(R, i, p.whole);
    std::vector<int> place(size_t(n), -1);
    std::vector<Eigen::Index> chosen;
    const auto choose = [&](Eigen::Index j) {
      if (place[size_t(j)] >= 0) return false;
      place[size_t(j)] = int(chosen.size());
      chosen.push_back(j);
      return true;
    };
    for (Eigen::Index j = 0; j < n; ++j)
      if (isWide(p, j, wide)) choose(j);
    const auto equation = [&](Eigen::Index i) { return unit[size_t(i)] != 0 && p.rowLo[i] == p.rowHi[i]; };
    const auto touches = [&](Eigen::Index i) {
      for (Rows::InnerIterator it(R, i); it; ++it)
        if (it.value() != 0 && place[size_t(it.col())] >= 0) return true;
      return false;
    };
    for (bool more = true; more;) {
      more = false;
      for (Eigen::Index i = 0; i < m; ++i)
        if (equation(i) && touches(i))
          for (Rows::InnerIterator it(R, i); it; ++it)
            if (it.value() != 0 && choose(it.col())) more = true;
    }
    const Eigen::Index k = Eigen::Index(chosen.size());
    if (k > 200) return std::nullopt;
    // W: the equations, the cost, the rows with two limits, the bounds of single variables, and the other rows. The
    // search limits the cost on both sides.
    std::vector<std::vector<int64_t>> W;
    std::vector<double> right;
    const auto addRow = [&](Eigen::Index i) {
      std::vector<int64_t> w(size_t(k), 0);
      for (Rows::InnerIterator it(R, i); it; ++it)
        if (const int at = place[size_t(it.col())]; at >= 0) w[size_t(at)] = std::llround(it.value() / unit[size_t(i)]);
      W.push_back(std::move(w));
    };
    for (Eigen::Index i = 0; i < m; ++i)
      if (equation(i) && touches(i)) addRow(i), right.push_back(std::round(p.rowLo[i] / unit[size_t(i)]));
    W.emplace_back(size_t(k), 0);
    for (Eigen::Index s = 0; s < k; ++s) W.back()[size_t(s)] = m_cost[size_t(chosen[size_t(s)])];
    for (const int limits : {2, -1, 1}) {
      if (limits < 0) {
        for (const int bounds : {2, 1})
          for (Eigen::Index s = 0; s < k; ++s)
            if (std::isfinite(p.lo[chosen[size_t(s)]]) + std::isfinite(p.hi[chosen[size_t(s)]]) == bounds) {
              W.emplace_back(size_t(k), 0);
              W.back()[size_t(s)] = 1;
            }
        continue;
      }
      for (Eigen::Index i = 0; i < m; ++i)
        if (unit[size_t(i)] != 0 && !equation(i) && touches(i) &&
            std::isfinite(p.rowLo[i]) + std::isfinite(p.rowHi[i]) == limits)
          addRow(i);
    }
    Whole U = Whole::Identity(k, k);
    Vec fixed = Vec::Zero(k);  // the variables y that the equations decide
    Eigen::Index pivots = 0, decided = 0;
    for (size_t i = 0; i < W.size() && pivots < k; ++i) {
      // Euclid's algorithm on the elements of this row after the pivots; the columns of U follow.
      Eigen::Matrix<int64_t, 1, Eigen::Dynamic> w =
          Eigen::Map<Eigen::Matrix<int64_t, 1, Eigen::Dynamic>>(W[i].data(), k) * U;
      while (true) {
        Eigen::Index least = -1;
        int others = 0;
        for (Eigen::Index j = pivots; j < k; ++j)
          if (w[j] != 0) {
            ++others;
            if (least < 0 || std::abs(w[j]) < std::abs(w[least])) least = j;
          }
        if (least < 0) break;
        if (others == 1) {
          if (w[least] < 0) U.col(least) *= -1, w[least] *= -1;
          U.col(least).swap(U.col(pivots));
          std::swap(w[least], w[pivots]);
          break;
        }
        for (Eigen::Index j = pivots; j < k; ++j)
          if (j != least && w[j] != 0) {
            const int64_t q = std::llround(double(w[j]) / double(w[least]));
            U.col(j) -= q * U.col(least);
            w[j] -= q * w[least];
          }
        if (U.cwiseAbs().maxCoeff() > largest) return std::nullopt;
      }
      const bool pivot = w[pivots] != 0;
      if (i < right.size()) {
        double rest = right[i];
        for (Eigen::Index j = 0; j < decided; ++j) rest -= double(w[j]) * fixed[j];
        if (pivot) fixed[pivots] = rest / double(w[pivots]);
        if (std::abs(rest) > 1e15) return std::nullopt;
        if (pivot ? fixed[pivots] != std::round(fixed[pivots]) : rest != 0) {
          none = true;
          return std::nullopt;
        }
        decided += pivot;
      }
      pivots += pivot;
    }
    // With bounds only the equations are a reason for other variables.
    if (decided == 0 && !isOpen(p)) return std::nullopt;
    if (decided == 0 && (U.cwiseAbs().rowwise().sum().array() == 1).all()) return std::nullopt;  // the same variables

    Lattice r;
    const Eigen::Index free = k - decided, rest = n - k;
    std::vector<Eigen::Triplet<double, int>> t;
    r.origin = Vec::Zero(n);
    int column = 0;
    for (Eigen::Index j = 0; j < n; ++j)
      if (place[size_t(j)] < 0) t.emplace_back(int(j), column++, 1.0);
    const Vec x0 = U.cast<double>() * fixed;
    if (x0.size() && x0.cwiseAbs().maxCoeff() > 1e12) return std::nullopt;
    for (Eigen::Index s = 0; s < k; ++s) {
      r.origin[chosen[size_t(s)]] = x0[s];
      for (Eigen::Index f = 0; f < free; ++f)
        if (U(s, decided + f) != 0) t.emplace_back(int(chosen[size_t(s)]), int(rest + f), double(U(s, decided + f)));
    }
    r.basis.resize(n, rest + free);
    r.basis.setFromTriplets(t.begin(), t.end());
    // The bounds of the old variables are rows for the new ones.
    std::vector<Eigen::Index> bounded;
    for (Eigen::Index j : chosen)
      if (std::isfinite(p.lo[j]) || std::isfinite(p.hi[j])) bounded.push_back(j);
    t.clear();
    for (Eigen::Index i = 0; i < m; ++i)
      for (Rows::InnerIterator it(R, i); it; ++it) t.emplace_back(int(i), int(it.col()), it.value());
    for (size_t b = 0; b < bounded.size(); ++b) t.emplace_back(int(m + Eigen::Index(b)), int(bounded[b]), 1.0);
    Columns all(m + Eigen::Index(bounded.size()), n);
    all.setFromTriplets(t.begin(), t.end());
    Problem& q = r.p;
    q.A = all * r.basis;
    q.A.prune(0.0);
    const Vec shift = all * r.origin;
    q.rowLo.resize(all.rows());
    q.rowHi.resize(all.rows());
    q.rowLo.head(m) = p.rowLo;
    q.rowHi.head(m) = p.rowHi;
    for (size_t b = 0; b < bounded.size(); ++b) {
      q.rowLo[m + Eigen::Index(b)] = p.lo[bounded[b]];
      q.rowHi[m + Eigen::Index(b)] = p.hi[bounded[b]];
    }
    q.rowLo -= shift;
    q.rowHi -= shift;
    q.c = r.basis.transpose() * p.c;
    q.lo = Vec::Constant(rest + free, -infinite);
    q.hi = Vec::Constant(rest + free, infinite);
    q.whole.assign(size_t(rest + free), 1);
    column = 0;
    for (Eigen::Index j = 0; j < n; ++j)
      if (place[size_t(j)] < 0) {
        q.lo[column] = p.lo[j];
        q.hi[column] = p.hi[j];
        q.whole[size_t(column++)] = p.whole[size_t(j)];
      }
    return r;
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_IntegerProgram_H
