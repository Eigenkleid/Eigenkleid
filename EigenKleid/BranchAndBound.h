// EigenKleid: branch and bound for linear programs with integer variables.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_BranchAndBound_H
#define EigenKleid_BranchAndBound_H

#include <chrono>
#include <memory>
#include <queue>

#include "Simplex.h"

namespace EigenKleid {
namespace internal {

// Minimizes c' * x like Simplex, where some variables must be whole numbers.
//
// Each node of the tree is a linear program with tighter bounds. The search goes down from a node to one of its two
// children until a branch ends, and then continues at the open node with the lowest bound. Each program starts from the
// last basis of its parent.
class BranchAndBound {
 public:
  using Vec = Simplex::Vec;
  enum class Status { Optimal, Infeasible, Unbounded, Limit, Numerical };

  double relativeGap = 1e-6, absoluteGap = 1e-9;
  size_t maxNodes = std::numeric_limits<size_t>::max();
  double maxSeconds = std::numeric_limits<double>::infinity();
  std::function<void()> check;

  BranchAndBound(const Simplex::Columns& A, const Vec& c, const Vec& rowLo, const Vec& rowHi, const Vec& lo,
                 const Vec& hi, std::vector<uint8_t> whole)
      : m_A(A),
        m_c(c),
        m_rowLo(rowLo),
        m_rowHi(rowHi),
        m_lo(lo),
        m_hi(hi),
        m_whole(std::move(whole)),
        m_costs(size_t(c.size())),
        m_lp(A, c, rowLo, rowHi, lo, hi) {
    m_wholeCost = true;
    for (int j = 0; j < size(); ++j) {
      if (m_whole[size_t(j)]) {
        m_lo[j] = std::ceil(m_lo[j] - tolerance);
        m_hi[j] = std::floor(m_hi[j] + tolerance);
        m_list.push_back(j);
        m_lp.setBounds(j, m_lo[j], m_hi[j]);
      }
      if (m_c[j] != 0 && !(m_whole[size_t(j)] && m_c[j] == std::floor(m_c[j]))) m_wholeCost = false;
    }
  }

  const Vec& x() const { return m_best; }
  double objective() const { return m_value; }
  bool found() const { return m_found > 0; }
  size_t solutions() const { return m_found; }
  size_t nodes() const { return m_nodes; }
  size_t iterations() const { return m_lp.iterations(); }
  // A lower bound of the objective of all solutions.
  double bound() const { return std::min(m_bound, m_value); }

  // Uses a point as the first solution when it is one.
  void suggest(const Vec& x) {
    if (x.size() == size()) accept(x);
  }

  Status solve() {
    m_lp.check = check;
    const Simplex::Status root = m_lp.solve();
    ++m_nodes;
    if (root == Simplex::Status::Infeasible) return Status::Infeasible;
    if (root == Simplex::Status::Unbounded) return Status::Unbounded;
    if (root != Simplex::Status::Optimal) return Status::Numerical;
    m_bound = m_lp.objective();
    dive();
    auto first = std::make_shared<Node>();
    first->bound = m_bound;
    first->basis = std::make_shared<Simplex::Basis>(m_rootBasis);
    m_open.push(first);
    bool numerical = false;
    while (!m_open.empty()) {
      NodePtr node = m_open.top();
      m_open.pop();
      m_bound = std::max(m_bound, node->bound);
      if (node->bound >= cutoff()) {
        drop(node->bound);
        break;
      }
      enter(*node);
      while (node) {
        if (m_nodes >= maxNodes || seconds() > maxSeconds) return finish(Status::Limit);
        if (check) check();
        node = process(node, numerical);
      }
    }
    if (numerical) return finish(Status::Numerical);
    return m_found ? finish(Status::Optimal) : Status::Infeasible;
  }

 private:
  static constexpr double tolerance = 1e-6;  // how far a value can be from a whole number
  static constexpr int reliable = 4;  // observations of a pseudo-cost that make it usable without strong branching
  struct Node;
  using NodePtr = std::shared_ptr<Node>;
  // One tighter bound, and the way to the root.
  struct Node {
    NodePtr parent;
    int variable = -1;
    double lo = 0, hi = 0;
    double bound = 0;
    double distance = 0;  // of the value in the parent to the new bound
    bool up = false;
    size_t depth = 0;
    std::shared_ptr<const Simplex::Basis> basis;
  };
  struct Later {
    bool operator()(const NodePtr& a, const NodePtr& b) const {
      return a->bound != b->bound ? a->bound > b->bound : a->depth < b->depth;
    }
  };
  // The mean increase of the objective for a change of the variable by 1, down and up.
  struct PseudoCost {
    double sum[2] = {0, 0};
    int count[2] = {0, 0};
  };

  Simplex::Columns m_A;
  Vec m_c, m_rowLo, m_rowHi, m_lo, m_hi;
  std::vector<uint8_t> m_whole;
  std::vector<int> m_list;  // the integer variables
  std::vector<PseudoCost> m_costs;
  Simplex m_lp;
  Simplex::Basis m_rootBasis;
  std::vector<int> m_changed;  // the variables whose bounds in the linear program are not those of the root
  std::priority_queue<NodePtr, std::vector<NodePtr>, Later> m_open;
  Vec m_best;
  double m_value = std::numeric_limits<double>::infinity(), m_bound = -std::numeric_limits<double>::infinity();
  double m_dropped = std::numeric_limits<double>::infinity();  // the lowest bound of the nodes that the gap closed
  size_t m_found = 0, m_nodes = 0;
  size_t m_trials = 0;  // steps of strong branching
  bool m_wholeCost = false;
  std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();

  int size() const { return int(m_c.size()); }
  double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count(); }
  // How far the objective of a linear program can be from the exact value.
  static double accuracy(double value) { return 1e-9 * std::max(1.0, std::abs(value)); }
  // After a complete search only the nodes that the gap closed can have a better solution. Otherwise the open nodes can
  // have one too; the last one that was taken had the lowest bound.
  Status finish(Status s) {
    m_bound = s == Status::Optimal ? std::min(m_dropped, m_value) : std::min(m_bound, m_dropped);
    if (m_found && m_bound > m_value - accuracy(m_value)) m_bound = m_value;
    return s;
  }
  // Ends a node with this bound. When all objectives are whole numbers, the next one is a bound too.
  void drop(double bound) {
    m_dropped = std::min(m_dropped, m_wholeCost ? std::ceil(bound - margin(bound) / 2) : bound);
  }
  static double margin(double value) { return std::max(1e-6, accuracy(value)); }
  // A node with this bound or a higher one cannot give a solution that is better by more than the gap.
  double cutoff() const {
    if (!m_found) return std::numeric_limits<double>::infinity();
    const double gap = std::max(absoluteGap, relativeGap * std::abs(m_value));
    return m_wholeCost ? std::min(m_value - gap, m_value - 1 + margin(m_value)) : m_value - gap;
  }
  static double fraction(double v) { return std::abs(v - std::round(v)); }

  void change(int j, double lo, double hi) {
    m_lp.setBounds(j, lo, hi);
    m_changed.push_back(j);
  }
  void restore() {
    for (int j : m_changed) m_lp.setBounds(j, m_lo[j], m_hi[j]);
    m_changed.clear();
  }
  // Sets the bounds of a node, and the basis from which it starts.
  void enter(const Node& node) {
    restore();
    std::vector<const Node*> way;
    for (const Node* n = &node; n; n = n->parent.get())
      if (n->variable >= 0) way.push_back(n);
    for (size_t k = way.size(); k-- > 0;) change(way[k]->variable, way[k]->lo, way[k]->hi);
    if (node.basis) m_lp.setBasis(*node.basis);
  }

  // Keeps x when it satisfies all conditions and is better than the best solution.
  bool accept(const Vec& given) {
    Vec x = given;
    for (int j : m_list) {
      if (fraction(x[j]) > 1e-9) return false;
      x[j] = std::round(x[j]);
    }
    for (int j = 0; j < size(); ++j) {
      if (x[j] < m_lo[j] - 1e-7 || x[j] > m_hi[j] + 1e-7) return false;
      x[j] = std::min(std::max(x[j], m_lo[j]), m_hi[j]);
    }
    const Vec r = m_A * x;
    for (Eigen::Index i = 0; i < r.size(); ++i) {
      const double room = 1e-7 * std::max({1.0, std::isfinite(m_rowLo[i]) ? std::abs(m_rowLo[i]) : 0,
                                           std::isfinite(m_rowHi[i]) ? std::abs(m_rowHi[i]) : 0});
      if (r[i] < m_rowLo[i] - room || r[i] > m_rowHi[i] + room) return false;
    }
    const double value = m_c.dot(x);
    if (m_found && value >= m_value) return false;
    m_best = x;
    m_value = value;
    ++m_found;
    return true;
  }
  // The integer variables take the whole numbers next to x, and the linear program gives the best other values.
  void acceptRounded(const Vec& x) {
    const std::vector<int> before = m_changed;
    const Simplex::Basis basis = m_lp.basis();
    std::vector<std::pair<double, double>> bounds;
    for (int j : m_list) {
      bounds.push_back(m_lp.bounds(j));
      m_lp.setBounds(j, std::round(x[j]), std::round(x[j]));
    }
    m_lp.limit = std::numeric_limits<double>::infinity();
    if (m_lp.solve() == Simplex::Status::Optimal) accept(m_lp.x());
    for (size_t k = 0; k < m_list.size(); ++k) m_lp.setBounds(m_list[k], bounds[k].first, bounds[k].second);
    m_lp.setBasis(basis);
    m_changed = before;
  }

  // Goes down with the variable that is next to a whole number, to find a first solution.
  // Ref: Berthold, Primal Heuristics for Mixed Integer Programs, Diploma thesis, TU Berlin (2006), Algorithm 1 with
  // fractional diving.
  void dive() {
    m_rootBasis = m_lp.basis();
    for (int step = 0; step < 2000; ++step) {
      const Vec x = m_lp.x();
      int best = -1;
      double least = 1;
      for (int j : m_list)
        if (const double f = fraction(x[j]); f > tolerance && f < least) least = f, best = j;
      if (best < 0) {
        acceptRounded(x);
        break;
      }
      // All variables that are whole already stay so while the search goes down, which keeps the dive short.
      for (int j : m_list)
        if (const auto b = m_lp.bounds(j); b.first < b.second && fraction(x[j]) <= tolerance && step % 8 == 7)
          change(j, std::round(x[j]), std::round(x[j]));
      const auto b = m_lp.bounds(best);
      const double to = std::round(x[best]);
      change(best, to > x[best] ? to : b.first, to > x[best] ? b.second : to);
      if (m_lp.solve() != Simplex::Status::Optimal) {
        change(best, to > x[best] ? b.first : to + 1, to > x[best] ? to - 1 : b.second);
        if (m_lp.solve() != Simplex::Status::Optimal) break;
      }
      if (m_found && m_lp.objective() >= cutoff()) break;
    }
    restore();
    m_lp.setBasis(m_rootBasis);
  }

  // Solves the program of a node and branches. The result is the child with which the search continues, or none.
  NodePtr process(const NodePtr& node, bool& numerical) {
    ++m_nodes;
    m_lp.limit = cutoff();
    Simplex::Status s = m_lp.solve();
    if (s == Simplex::Status::Numerical) {  // again from the basis of the root
      m_lp.setBasis(m_rootBasis);
      s = m_lp.solve();
    }
    if (s != Simplex::Status::Optimal) {
      if (s != Simplex::Status::Infeasible) numerical = true;
      return nullptr;
    }
    const double value = m_lp.objective();
    if (m_lp.aboveLimit()) {
      drop(value);
      return nullptr;
    }
    if (node->variable >= 0 && node->distance > tolerance) {
      PseudoCost& p = m_costs[size_t(node->variable)];
      p.sum[node->up] += std::max(value - node->parent->bound, 0.0) / node->distance;
      ++p.count[node->up];
    }
    node->bound = std::max(node->bound, value);
    if (value >= cutoff()) {
      drop(value);
      return nullptr;
    }
    const Vec x = m_lp.x();
    const auto basis = std::make_shared<const Simplex::Basis>(m_lp.basis());
    int j = choose(x, value, basis);
    if (j == none) {
      acceptRounded(x);
      if (m_found && m_value <= value + accuracy(value)) return nullptr;
      // The whole numbers give a worse solution or none: a small difference counts, for example with a large factor.
      double most = 1e-9;
      for (int k : m_list)
        if (const double f = fraction(x[k]); f > most) most = f, j = k;
      if (j == none || value >= cutoff()) {
        drop(value);
        if (!m_found) numerical = true;
        return nullptr;
      }
    }
    if (j == empty) return nullptr;
    const auto b = m_lp.bounds(j);
    const double down = std::floor(x[j]);
    NodePtr child[2];
    for (const bool up : {false, true}) {
      child[up] = std::make_shared<Node>();
      Node& n = *child[up];
      n.parent = node;
      n.variable = j;
      n.lo = up ? down + 1 : b.first;
      n.hi = up ? b.second : down;
      n.bound = value;
      n.distance = up ? down + 1 - x[j] : x[j] - down;
      n.up = up;
      n.depth = node->depth + 1;
      n.basis = basis;
    }
    // The search continues where the best solution is, or else on the nearer side.
    const bool up = m_found ? m_best[j] > x[j] : x[j] - down > 0.5;
    m_open.push(child[!up]);
    change(j, child[up]->lo, child[up]->hi);
    return child[up];
  }

  static constexpr int none = -1, empty = -2;
  // The variable for the next branch: the one with the largest product of the increases of the objective in both
  // children. Pseudo-costs estimate them; when there are too few observations, both programs are solved for some steps.
  // The result is none when all values are whole, and empty when the node has no solution.
  // Ref: Le Bodic & Nemhauser, Math. Program. 166 (2017) 369, 3.1. https://doi.org/10.1007/s10107-016-1101-8
  int choose(const Vec& x, double value, const std::shared_ptr<const Simplex::Basis>& basis) {
    struct Candidate {
      int j;
      double score;
    };
    double mean[2] = {0, 0};
    int count[2] = {0, 0};
    for (int j : m_list)
      for (int side : {0, 1})
        if (const PseudoCost& p = m_costs[size_t(j)]; p.count[side]) {
          mean[side] += p.sum[side] / p.count[side];
          ++count[side];
        }
    for (int side : {0, 1}) mean[side] = count[side] ? mean[side] / count[side] : 1;
    const auto score = [](double l, double r) { return std::max(l, 1e-6) * std::max(r, 1e-6); };
    std::vector<Candidate> list;
    for (int j : m_list) {
      if (fraction(x[j]) <= tolerance) continue;
      const PseudoCost& p = m_costs[size_t(j)];
      const double f = x[j] - std::floor(x[j]);
      double gain[2];
      for (int side : {0, 1}) gain[side] = p.count[side] ? p.sum[side] / p.count[side] : mean[side];
      list.push_back({j, score(gain[0] * f, gain[1] * (1 - f))});
    }
    if (list.empty()) return none;
    std::stable_sort(list.begin(), list.end(),
                     [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    int best = list[0].j, tried = 0, since = 0;
    double most = -1;
    const size_t limit = m_lp.maxIterations;
    for (const Candidate& c : list) {
      PseudoCost& p = m_costs[size_t(c.j)];
      // The trial steps are at most about half of all steps.
      const bool costly = m_trials > 500 + m_lp.iterations() / 2;
      if (std::min(p.count[0], p.count[1]) >= reliable || costly) {
        if (c.score > most) most = c.score, best = c.j;
        if (++since > 8) break;
        continue;
      }
      if (++tried > 40 || since > 8) break;
      const double down = std::floor(x[c.j]);
      const auto b = m_lp.bounds(c.j);
      double gain[2] = {0, 0};
      double bound[2] = {0, 0};
      bool closed[2] = {false, false};
      for (int side : {0, 1}) {
        m_lp.setBounds(c.j, side ? down + 1 : b.first, side ? b.second : down);
        m_lp.maxIterations = m_lp.iterations() + 100;
        const size_t before = m_lp.iterations();
        const Simplex::Status s = m_lp.solve();
        m_trials += m_lp.iterations() - before;
        m_lp.maxIterations = limit;
        const double distance = side ? down + 1 - x[c.j] : x[c.j] - down;
        if (s == Simplex::Status::Infeasible || (s == Simplex::Status::Optimal && m_lp.objective() >= cutoff())) {
          closed[side] = true;
          bound[side] = s == Simplex::Status::Optimal ? m_lp.objective() : std::numeric_limits<double>::infinity();
        } else if (s == Simplex::Status::Optimal || s == Simplex::Status::Iterations) {
          gain[side] = std::max(m_lp.objective() - value, 0.0);
          if (s == Simplex::Status::Optimal) p.sum[side] += gain[side] / distance, ++p.count[side];
        }
        m_lp.setBasis(*basis);
      }
      m_lp.setBounds(c.j, b.first, b.second);
      if (closed[0] && closed[1]) {
        drop(std::min(bound[0], bound[1]));
        return empty;
      }
      if (closed[0] || closed[1]) return c.j;  // one child is empty, which makes the other one tighter for free
      const double s = score(gain[0], gain[1]);
      if (s > most)
        most = s, best = c.j, since = 0;
      else
        ++since;
    }
    return best;
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_BranchAndBound_H
