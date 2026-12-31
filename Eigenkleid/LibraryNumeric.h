// Eigenkleid: Delaunay triangulation, matchings and components of sparse patterns, graph helpers and digital filters.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryNumeric_H
#define Eigenkleid_LibraryNumeric_H

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <numeric>
#include <queue>
#include <vector>

namespace Eigenkleid {
namespace internal {

// Triangles by a sweep over the sorted points and edge flips. Ref: Lawson, in Mathematical Software III (1977) 161.
// https://doi.org/10.1016/b978-0-12-587260-7.50011-x
class Delaunay {
 public:
  using Triangle = std::array<int, 3>;

  // Counterclockwise triangles of the points (x, y); equal points after the first one are left out.
  static std::vector<Triangle> triangulate(const std::vector<double>& x, const std::vector<double>& y,
                                           bool& duplicates) {
    Delaunay d(x, y);
    d.run(duplicates);
    return std::move(d.m_t);
  }

 private:
  const std::vector<double>&m_x, &m_y;
  std::vector<Triangle> m_t, m_n;  // vertices, and the neighbor across the edge v[i] -> v[i + 1]
  std::vector<std::pair<int, int>> m_stack;

  Delaunay(const std::vector<double>& x, const std::vector<double>& y) : m_x(x), m_y(y) {}

  // Sign of the exact sum of n doubles. Ref: Shewchuk, Discrete Comput. Geom. 18 (1997) 305.
  // https://doi.org/10.1007/pl00009321
  static int signOfSum(const double* v, int n) {
    double e[16];
    int m = 0;
    for (int k = 0; k < n; ++k) {
      double q = v[k];
      int out = 0;
      for (int j = 0; j < m; ++j) {
        const double s = q + e[j], b = s - q, r = (q - (s - b)) + (e[j] - b);
        q = s;
        if (r != 0) e[out++] = r;
      }
      if (q != 0) e[out++] = q;
      m = out;
    }
    return m == 0 ? 0 : (e[m - 1] > 0 ? 1 : -1);
  }
  // 1 when a, b, c turn counterclockwise, 0 when they are collinear.
  int turn(int a, int b, int c) const {
    const double ax = m_x[size_t(a)], ay = m_y[size_t(a)], bx = m_x[size_t(b)], by = m_y[size_t(b)],
                 cx = m_x[size_t(c)], cy = m_y[size_t(c)];
    const double l = (ax - cx) * (by - cy), r = (ay - cy) * (bx - cx), det = l - r;
    if (std::abs(det) > 4e-16 * (std::abs(l) + std::abs(r))) return det > 0 ? 1 : -1;
    const double f[6][2] = {{ax, by}, {-ay, bx}, {bx, cy}, {-by, cx}, {cx, ay}, {-cy, ax}};
    double v[12];
    for (int k = 0; k < 6; ++k) {
      v[2 * k + 1] = f[k][0] * f[k][1];
      v[2 * k] = std::fma(f[k][0], f[k][1], -v[2 * k + 1]);
    }
    return signOfSum(v, 12);
  }
  // Whether d is inside the circle through a, b, c by more than the rounding error.
  bool inCircle(int a, int b, int c, int d) const {
    const double dx = m_x[size_t(d)], dy = m_y[size_t(d)];
    const double ax = m_x[size_t(a)] - dx, ay = m_y[size_t(a)] - dy, bx = m_x[size_t(b)] - dx, by = m_y[size_t(b)] - dy,
                 cx = m_x[size_t(c)] - dx, cy = m_y[size_t(c)] - dy;
    const double a2 = ax * ax + ay * ay, b2 = bx * bx + by * by, c2 = cx * cx + cy * cy;
    const double det = a2 * (bx * cy - by * cx) - b2 * (ax * cy - ay * cx) + c2 * (ax * by - ay * bx);
    const double size = a2 * (std::abs(bx * cy) + std::abs(by * cx)) + b2 * (std::abs(ax * cy) + std::abs(ay * cx)) +
                        c2 * (std::abs(ax * by) + std::abs(ay * bx));
    return det > 1e-14 * size;
  }

  int add(int a, int b, int c) {
    m_t.push_back({a, b, c});
    m_n.push_back({-1, -1, -1});
    return int(m_t.size()) - 1;
  }
  int edgeOf(int t, int from) const {
    const Triangle& v = m_t[size_t(t)];
    return v[0] == from ? 0 : v[1] == from ? 1 : 2;
  }
  void link(int t, int from, int u, int to) {
    m_n[size_t(t)][size_t(edgeOf(t, from))] = u;
    m_n[size_t(u)][size_t(edgeOf(u, to))] = t;
  }

  void legalize(std::vector<int>& touched) {
    while (!m_stack.empty()) {
      auto [t, e] = m_stack.back();
      m_stack.pop_back();
      const int u = m_n[size_t(t)][size_t(e)];
      if (u < 0) continue;
      const int a = m_t[size_t(t)][size_t(e)], b = m_t[size_t(t)][size_t((e + 1) % 3)],
                c = m_t[size_t(t)][size_t((e + 2) % 3)];
      const int f = edgeOf(u, b), d = m_t[size_t(u)][size_t((f + 2) % 3)];
      if (!inCircle(a, b, c, d) || turn(a, d, c) <= 0 || turn(d, b, c) <= 0) continue;
      // The edge a-b becomes c-d.
      const int bc = m_n[size_t(t)][size_t((e + 1) % 3)], ca = m_n[size_t(t)][size_t((e + 2) % 3)],
                ad = m_n[size_t(u)][size_t((f + 1) % 3)], db = m_n[size_t(u)][size_t((f + 2) % 3)];
      m_t[size_t(t)] = {a, d, c};
      m_t[size_t(u)] = {d, b, c};
      m_n[size_t(t)] = {ad, u, ca};
      m_n[size_t(u)] = {db, bc, t};
      if (ad >= 0) m_n[size_t(ad)][size_t(edgeOf(ad, d))] = t;
      if (bc >= 0) m_n[size_t(bc)][size_t(edgeOf(bc, c))] = u;
      m_stack.insert(m_stack.end(), {{t, 0}, {t, 2}, {u, 0}, {u, 1}});
      touched.insert(touched.end(), {t, u});
    }
  }

  void run(bool& duplicates) {
    const size_t n = m_x.size();
    std::vector<int> o(n);
    std::iota(o.begin(), o.end(), 0);
    auto key = [&](int k) { return std::make_pair(m_x[size_t(k)], m_y[size_t(k)]); };
    std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return key(a) < key(b); });
    o.erase(std::unique(o.begin(), o.end(), [&](int a, int b) { return key(a) == key(b); }), o.end());
    duplicates = o.size() < n;
    size_t k = 2;
    while (k < o.size() && turn(o[0], o[1], o[k]) == 0) ++k;
    if (k >= o.size())
      raise("delaunay: the points are collinear or there are too few unique points", "Eigenkleid:delaunay:degenerate");
    // The hull as a ring: the next and previous vertex, and the triangle on the edge to the next vertex.
    std::vector<int> next(n, -1), prev(n, -1), tri(n, -1);
    auto join = [&](int a, int b, int t) {
      next[size_t(a)] = b;
      prev[size_t(b)] = a;
      tri[size_t(a)] = t;
    };
    const int p = o[k];
    const bool left = turn(o[0], o[1], p) > 0;
    int last = -1;
    for (size_t j = 0; j + 1 < k; ++j) {
      const int a = o[j], b = o[j + 1], t = left ? add(a, b, p) : add(b, a, p);
      if (left)
        join(a, b, t);
      else
        join(b, a, t);
      if (last >= 0) {
        if (left)
          link(t, p, last, a);
        else
          link(t, a, last, p);
      }
      if (j == 0) {
        if (left)
          join(p, a, t);
        else
          join(a, p, t);
      }
      if (j + 2 == k) {
        if (left)
          join(b, p, t);
        else
          join(p, b, t);
      }
      last = t;
    }
    for (int t = 0; t < int(m_t.size()); ++t)
      for (int e = 0; e < 3; ++e) m_stack.emplace_back(t, e);
    settle(next, tri);
    for (size_t j = k + 1; j < o.size(); ++j) {
      const int q = o[j];
      // The sorted order makes the newest hull vertex visible from q.
      int hi = o[j - 1], lo = hi, first = -1, before = -1;
      const size_t base = m_t.size();
      while (turn(hi, next[size_t(hi)], q) < 0) {
        const int b = next[size_t(hi)], in = tri[size_t(hi)], t = add(b, hi, q);
        link(t, b, in, hi);
        if (before >= 0) link(t, hi, before, q);
        if (first < 0) first = t;
        before = t;
        hi = b;
      }
      int after = first;
      while (turn(prev[size_t(lo)], lo, q) < 0) {
        const int a = prev[size_t(lo)], in = tri[size_t(a)], t = add(lo, a, q);
        link(t, lo, in, a);
        if (after >= 0) link(t, q, after, lo);
        if (before < 0) before = t;
        after = t;
        lo = a;
      }
      if (m_t.size() == base) continue;
      join(lo, q, after);
      join(q, hi, before);
      for (size_t t = base; t < m_t.size(); ++t) m_stack.emplace_back(int(t), 0);
      settle(next, tri);
    }
    // Slivers on the hull have no area within the rounding error.
    m_t.erase(std::remove_if(m_t.begin(), m_t.end(),
                             [&](const Triangle& v) {
                               const double ax = m_x[size_t(v[1])] - m_x[size_t(v[0])],
                                            ay = m_y[size_t(v[1])] - m_y[size_t(v[0])],
                                            bx = m_x[size_t(v[2])] - m_x[size_t(v[0])],
                                            by = m_y[size_t(v[2])] - m_y[size_t(v[0])];
                               return ax * by - ay * bx <= 1e-15 * (ax * ax + ay * ay + bx * bx + by * by);
                             }),
              m_t.end());
  }

  // Flips edges, then renews the triangles that the hull edges point to.
  void settle(const std::vector<int>& next, std::vector<int>& tri) {
    std::vector<int> touched;
    for (const auto& s : m_stack) touched.push_back(s.first);
    legalize(touched);
    for (int t : touched)
      for (int e = 0; e < 3; ++e) {
        const int a = m_t[size_t(t)][size_t(e)];
        if (m_n[size_t(t)][size_t(e)] < 0 && next[size_t(a)] == m_t[size_t(t)][size_t((e + 1) % 3)]) tri[size_t(a)] = t;
      }
  }
};

// The Dulmage-Mendelsohn decomposition of a sparse pattern. Ref: Pothen & Fan, ACM TOMS 16 (1990) 303.
// https://doi.org/10.1145/98267.98287
struct DulmageMendelsohn {
  using Lists = std::vector<std::vector<int>>;
  Lists rowsOf, colsOf;                 // rows in a column, columns in a row
  std::vector<int> rowMatch, colMatch;  // the column matched to a row, the row matched to a column; -1 for none
  std::vector<int> p, q, r, s;
  std::array<int, 5> cc{}, rr{};

  DulmageMendelsohn(Lists columns, int rows) : rowsOf(std::move(columns)), colsOf(size_t(rows)) {
    for (size_t c = 0; c < rowsOf.size(); ++c)
      for (int k : rowsOf[c]) colsOf[size_t(k)].push_back(int(c));
    match();
  }
  int rank() const {
    return int(std::count_if(colMatch.begin(), colMatch.end(), [](int k) { return k >= 0; }));
  }

  void decompose() {
    const int m = int(colsOf.size()), n = int(rowsOf.size());
    // 1: reached from unmatched columns (more columns than rows), 3: from unmatched rows, 2: the square part.
    std::vector<int> rowPart(size_t(m), 2), colPart(size_t(n), 2);
    reach(rowsOf, colMatch, rowMatch, colPart, rowPart, 1);
    reach(colsOf, rowMatch, colMatch, rowPart, colPart, 3);
    for (int c = 0; c < n; ++c)
      if (colPart[size_t(c)] == 1 && colMatch[size_t(c)] < 0) q.push_back(c);
    cc[1] = int(q.size());
    r.push_back(0);
    s.push_back(0);
    auto pairs = [&](int part) {
      for (int k = 0; k < m; ++k)
        if (rowPart[size_t(k)] == part && rowMatch[size_t(k)] >= 0) {
          p.push_back(k);
          q.push_back(rowMatch[size_t(k)]);
        }
    };
    pairs(1);
    rr[1] = int(p.size());
    cc[2] = int(q.size());
    if (!q.empty()) close();
    components(rowPart);
    rr[2] = int(p.size());
    cc[3] = int(q.size());
    pairs(3);
    rr[3] = int(p.size());
    for (int k = 0; k < m; ++k)
      if (rowPart[size_t(k)] == 3 && rowMatch[size_t(k)] < 0) p.push_back(k);
    if (int(p.size()) > r.back() || int(q.size()) > s.back()) close();
    rr[4] = m;
    cc[4] = n;
  }

 private:
  void close() {
    r.push_back(int(p.size()));
    s.push_back(int(q.size()));
  }
  // A maximum matching by breadth-first phases. Ref: Hopcroft & Karp, SIAM J. Comput. 2 (1973) 225.
  // https://doi.org/10.1137/0202019
  void match() {
    const int n = int(rowsOf.size());
    rowMatch.assign(colsOf.size(), -1);
    colMatch.assign(size_t(n), -1);
    for (int c = 0; c < n; ++c)
      for (int k : rowsOf[size_t(c)])
        if (rowMatch[size_t(k)] < 0) {
          rowMatch[size_t(k)] = c;
          colMatch[size_t(c)] = k;
          break;
        }
    std::vector<int> level(size_t(n), 0), at(size_t(n), 0), path;
    for (;;) {
      std::vector<int> queue;
      for (int c = 0; c < n; ++c) {
        level[size_t(c)] = colMatch[size_t(c)] < 0 ? 0 : -1;
        if (colMatch[size_t(c)] < 0) queue.push_back(c);
      }
      bool open = false;
      for (size_t h = 0; h < queue.size(); ++h)
        for (int k : rowsOf[size_t(queue[h])]) {
          const int c = rowMatch[size_t(k)];
          if (c < 0)
            open = true;
          else if (level[size_t(c)] < 0) {
            level[size_t(c)] = level[size_t(queue[h])] + 1;
            queue.push_back(c);
          }
        }
      if (!open) return;
      std::fill(at.begin(), at.end(), 0);
      for (int root = 0; root < n; ++root) {
        if (colMatch[size_t(root)] >= 0) continue;
        path.assign(1, root);
        while (!path.empty()) {
          const int c = path.back();
          const auto& rows = rowsOf[size_t(c)];
          if (at[size_t(c)] == int(rows.size())) {
            path.pop_back();
            if (!path.empty()) ++at[size_t(path.back())];
            continue;
          }
          const int next = rowMatch[size_t(rows[size_t(at[size_t(c)])])];
          if (next < 0) {
            for (int v : path) {
              const int k = rowsOf[size_t(v)][size_t(at[size_t(v)])];
              rowMatch[size_t(k)] = v;
              colMatch[size_t(v)] = k;
              at[size_t(v)] = int(rowsOf[size_t(v)].size());
            }
            break;
          }
          if (level[size_t(next)] == level[size_t(c)] + 1 && at[size_t(next)] < int(rowsOf[size_t(next)].size()))
            path.push_back(next);
          else
            ++at[size_t(c)];
        }
      }
    }
  }
  // Marks all that alternating paths reach from the unmatched members of one side.
  static void reach(const Lists& other, const std::vector<int>& own, const std::vector<int>& back,
                    std::vector<int>& ownPart, std::vector<int>& otherPart, int mark) {
    std::vector<int> queue;
    for (size_t k = 0; k < own.size(); ++k)
      if (own[k] < 0) {
        ownPart[k] = mark;
        queue.push_back(int(k));
      }
    for (size_t h = 0; h < queue.size(); ++h)
      for (int k : other[size_t(queue[h])]) {
        if (otherPart[size_t(k)] == mark) continue;
        otherPart[size_t(k)] = mark;
        const int b = back[size_t(k)];
        if (b >= 0 && ownPart[size_t(b)] != mark) {
          ownPart[size_t(b)] = mark;
          queue.push_back(b);
        }
      }
  }
  // Strong components of the square part, in block upper triangular order. Ref: Tarjan, SIAM J. Comput. 1 (1972) 146.
  // https://doi.org/10.1137/0201010
  void components(const std::vector<int>& rowPart) {
    const size_t n = rowsOf.size();
    std::vector<int> num(n, 0), low(n, 0), stack;
    std::vector<char> on(n, 0);
    std::vector<std::pair<int, size_t>> calls;
    int count = 0;
    for (size_t root = 0; root < n; ++root) {
      if (colMatch[root] < 0 || rowPart[size_t(colMatch[root])] != 2 || num[root]) continue;
      calls.emplace_back(int(root), 0);
      while (!calls.empty()) {
        const size_t c = size_t(calls.back().first);
        if (calls.back().second == 0 && !num[c]) {
          num[c] = low[c] = ++count;
          stack.push_back(int(c));
          on[c] = 1;
        }
        bool down = false;
        while (calls.back().second < rowsOf[c].size()) {
          const int k = rowsOf[c][calls.back().second++];
          if (rowPart[size_t(k)] != 2) continue;
          const size_t d = size_t(rowMatch[size_t(k)]);
          if (!num[d]) {
            calls.emplace_back(int(d), 0);
            down = true;
            break;
          }
          if (on[d]) low[c] = std::min(low[c], num[d]);
        }
        if (down) continue;
        calls.pop_back();
        if (!calls.empty()) {
          const size_t up = size_t(calls.back().first);
          low[up] = std::min(low[up], low[c]);
        }
        if (low[c] != num[c]) continue;
        std::vector<int> block;
        size_t d;
        do {
          d = size_t(stack.back());
          stack.pop_back();
          on[d] = 0;
          block.push_back(int(d));
        } while (d != c);
        std::sort(block.begin(), block.end());
        for (int b : block) {
          q.push_back(b);
          p.push_back(colMatch[size_t(b)]);
        }
        close();
      }
    }
  }
};

template <typename Config>
void Lib<Config>::registerNumeric(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  constexpr double base = double(Config::indexBase);
  static const auto reals = [](const Array& a, const char* fn) {
    if (!isArithmeticClass(a.classId()) || a.isComplex())
      raise(std::string(fn) + ": the inputs must be real", std::string("Eigenkleid:") + fn + ":badInput");
    const Array f = a.full();
    std::vector<double> t;
    return std::vector<double>(asVector<double>(f, t));
  };
  static const auto row = [](const std::vector<int>& v, double add) {
    std::vector<double> d;
    for (int k : v) d.push_back(double(k) + add);
    return Array::make(ClassId::Double, {1, Eigen::Index(d.size())}, std::move(d));
  };
  // Zero-based node numbers below n.
  static const auto nodes = [](const Array& a, Eigen::Index n, const char* fn) {
    std::vector<int> out;
    for (double v : reals(a, fn)) {
      v -= double(Config::indexBase);
      if (!(v >= 0) || v != std::floor(v) || v >= double(n))
        raise(std::string(fn) + ": invalid node number", std::string("Eigenkleid:") + fn + ":badNode");
      out.push_back(int(v));
    }
    return out;
  };

  def("delaunay", [](In& in, Values& a, int) {
    nargs(a, 1, 3);
    if (a.size() == 3) {
      for (Array& x : a) x = in.callLibrary("reshape", {x, Array(), number(1)}, 1)[0];
      return in.callLibrary("delaunayn", {O::cat(2, a)}, 1);
    }
    if (a.size() == 1 && a[0].ndims() == 2 && a[0].cols() == 3) return in.callLibrary("delaunayn", a, 1);
    std::vector<double> x = reals(a[0], "delaunay"), y;
    if (a.size() == 1) {
      if (a[0].ndims() != 2 || a[0].cols() != 2)
        raise("delaunay: the points must be the rows of a matrix with 2 or 3 columns", "Eigenkleid:delaunay:badInput");
      y.assign(x.begin() + a[0].rows(), x.end());
      x.resize(size_t(a[0].rows()));
    } else {
      y = reals(a[1], "delaunay");
    }
    if (x.size() != y.size())
      raise("delaunay: the coordinates must have the same number of elements", "Eigenkleid:delaunay:sizeMismatch");
    for (size_t k = 0; k < x.size(); ++k)
      if (!std::isfinite(x[k]) || !std::isfinite(y[k]))
        raise("delaunay: the coordinates must be finite", "Eigenkleid:delaunay:badInput");
    if (x.size() > size_t(std::numeric_limits<int>::max() / 4))
      raise("delaunay: too many points", "Eigenkleid:delaunay:badInput");
    bool duplicates = false;
    const auto t = Delaunay::triangulate(x, y, duplicates);
    if (duplicates) in.printError("Warning: delaunay: duplicate points are ignored.\n");
    std::vector<double> out;
    for (size_t c = 0; c < 3; ++c)
      for (const auto& v : t) out.push_back(double(v[c]) + base);
    return one(Array::make(ClassId::Double, {Eigen::Index(t.size()), 3}, std::move(out)));
  });

  static const auto pattern = [](const Array& a, const char* fn) {
    if (!isArithmeticClass(a.classId()) || a.ndims() != 2)
      raise(std::string(fn) + ": the argument must be a matrix", std::string("Eigenkleid:") + fn + ":badInput");
    checkSize({std::max(a.rows(), a.cols()), 1});
    typename DulmageMendelsohn::Lists columns(size_t(a.cols()));
    if constexpr (Config::sparse) {
      if (a.isSparse()) {
        a.visitSparse([&](auto tag) {
          using T = decltype(tag);
          const SparseStorage<T>& m = a.sparseData<T>();
          for (Eigen::Index c = 0; c < m.outerSize(); ++c)
            for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it)
              if (it.value() != T(0)) columns[size_t(c)].push_back(int(it.row()));
          return 0;
        });
        return DulmageMendelsohn(std::move(columns), int(a.rows()));
      }
    }
    a.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      const auto& v = a.data<T>();
      for (Eigen::Index c = 0; c < a.cols(); ++c)
        for (Eigen::Index k = 0; k < a.rows(); ++k)
          if (v[size_t(c * a.rows() + k)] != T(0)) columns[size_t(c)].push_back(int(k));
      return 0;
    });
    return DulmageMendelsohn(std::move(columns), int(a.rows()));
  };
  def("sprank", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(number(double(pattern(a[0], "sprank").rank())));
  });
  // [p, q, r, s, cc, rr] = dmperm(A); one output gives the matching of the columns.
  def("dmperm", [](In&, Values& a, int nargout) {
    nargs(a, 1, 1);
    if (nargout > 6) raise("Too many output arguments", "Eigenkleid:maxlhs");
    DulmageMendelsohn d = pattern(a[0], "dmperm");
    if (nargout < 2) {
      std::vector<double> m;
      for (int k : d.colMatch) m.push_back(k < 0 ? 0.0 : double(k) + base);
      return one(Array::make(ClassId::Double, {1, Eigen::Index(m.size())}, std::move(m)));
    }
    d.decompose();
    Values out{row(d.p, base),
               row(d.q, base),
               row(d.r, base),
               row(d.s, base),
               row(std::vector<int>(d.cc.begin(), d.cc.end()), base),
               row(std::vector<int>(d.rr.begin(), d.rr.end()), base)};
    out.resize(size_t(nargout));
    return out;
  });

  // [tree, label, size] = el_forest(from, to, n): the edges that join two trees when taken in order, and the
  // components in the order of their first nodes. Ref: Kruskal, Proc. AMS 7 (1956) 48.
  // https://doi.org/10.1090/s0002-9939-1956-0078686-7
  def("el_forest", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    const Eigen::Index n = count(a[2]);
    const std::vector<int> from = nodes(a[0], n, "graph"), to = nodes(a[1], n, "graph");
    if (from.size() != to.size())
      raise("graph: the end nodes must have the same size", "Eigenkleid:graph:sizeMismatch");
    std::vector<int> up(static_cast<size_t>(n));
    std::iota(up.begin(), up.end(), 0);
    auto root = [&](int k) {
      while (up[size_t(k)] != k) k = up[size_t(k)] = up[size_t(up[size_t(k)])];
      return k;
    };
    std::vector<uint8_t> tree(from.size(), 0);
    for (size_t k = 0; k < from.size(); ++k) {
      const int f = root(from[k]), t = root(to[k]);
      if (f == t) continue;
      up[size_t(std::max(f, t))] = std::min(f, t);
      tree[k] = 1;
    }
    std::vector<double> label(static_cast<size_t>(n)), size;
    for (int k = 0; k < int(n); ++k) {
      const int r = root(k);
      if (r == k) {
        size.push_back(0);
        label[size_t(k)] = double(size.size());
      }
      label[size_t(k)] = label[size_t(r)];
      ++size[size_t(label[size_t(k)]) - 1];
    }
    const Eigen::Index m = Eigen::Index(tree.size()), c = Eigen::Index(size.size());
    return Values{Array::make(ClassId::Logical, {m, 1}, std::move(tree)),
                  Array::make(ClassId::Double, {1, n}, std::move(label)),
                  Array::make(ClassId::Double, {1, c}, std::move(size))};
  });
  // The edges that leave each node: their numbers, and for an undirected graph also those of the edges that arrive.
  auto edgesOf = [](const std::vector<int>& from, const std::vector<int>& to, Eigen::Index n, bool directed) {
    std::vector<std::vector<int>> edges(static_cast<size_t>(n));
    for (size_t k = 0; k < from.size(); ++k) {
      edges[size_t(from[k])].push_back(int(k));
      if (!directed && from[k] != to[k]) edges[size_t(to[k])].push_back(int(k));
    }
    return edges;
  };
  // [dist, edge] = el_paths(from, to, weight, n, start, directed): distances and the last edge of each shortest path,
  // 0 for none. Ref: Dijkstra, Numer. Math. 1 (1959) 269.
  // https://doi.org/10.1007/bf01386390
  // With a negative weight, a node goes back into the queue when its distance changes; a node that n edges reach is on
  // or behind a cycle with a negative length.
  def("el_paths", [edgesOf](In&, Values& a, int) {
    nargs(a, 6, 6);
    const Eigen::Index n = count(a[3]);
    const std::vector<int> from = nodes(a[0], n, "graph"), to = nodes(a[1], n, "graph"),
                           start = nodes(a[4], n, "graph");
    const std::vector<double> w = reals(a[2], "graph");
    const bool directed = O::isTrue(a[5]);
    if (from.size() != to.size() || from.size() != w.size() || start.size() != 1)
      raise("graph: the edges and weights must have the same size", "Eigenkleid:graph:sizeMismatch");
    const bool negative = std::any_of(w.begin(), w.end(), [](double x) { return !(x >= 0); });
    if (std::any_of(w.begin(), w.end(), [](double x) { return std::isnan(x); }) || (negative && !directed))
      raise("graph: the weights must not be NaN, and negative weights need a digraph",
            "Eigenkleid:graph:negativeWeight");
    const auto edges = edgesOf(from, to, n, directed);
    std::vector<double> dist(static_cast<size_t>(n), std::numeric_limits<double>::infinity()), last(size_t(n), 0.0);
    dist[size_t(start[0])] = 0;
    // Calls next(j) for each node j that is nearer through node k.
    const auto relax = [&](int k, auto next) {
      const double d = dist[size_t(k)];
      for (int e : edges[size_t(k)]) {
        const int j = from[size_t(e)] == k ? to[size_t(e)] : from[size_t(e)];
        if (!(d + w[size_t(e)] < dist[size_t(j)])) continue;
        dist[size_t(j)] = d + w[size_t(e)];
        last[size_t(j)] = double(e) + 1;
        next(j);
      }
    };
    if (!negative) {
      using Item = std::pair<double, int>;
      std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
      queue.emplace(0.0, start[0]);
      while (!queue.empty()) {
        const auto [d, k] = queue.top();
        queue.pop();
        if (!(d > dist[size_t(k)])) relax(k, [&](int j) { queue.emplace(dist[size_t(j)], j); });
      }
    } else {
      std::queue<int> queue;
      std::vector<Eigen::Index> length(size_t(n), 0);
      std::vector<uint8_t> waits(size_t(n), 0);
      queue.push(start[0]);
      while (!queue.empty()) {
        pollInterrupt();
        const int k = queue.front();
        queue.pop();
        waits[size_t(k)] = 0;
        relax(k, [&](int j) {
          length[size_t(j)] = length[size_t(k)] + 1;
          if (length[size_t(j)] >= n) raise("graph: a cycle has a negative length", "Eigenkleid:graph:InvalidArgument");
          if (!waits[size_t(j)]) queue.push(j);
          waits[size_t(j)] = 1;
        });
      }
    }
    return Values{Array::make(ClassId::Double, {1, n}, std::move(dist)),
                  Array::make(ClassId::Double, {1, n}, std::move(last))};
  });
  // k = el_search(from, to, n, start, directed, depth): the nodes in the order of a breadth-first or depth-first
  // search. The neighbors of a node are visited in the order of their numbers.
  def("el_search", [edgesOf](In&, Values& a, int) {
    nargs(a, 6, 6);
    const Eigen::Index n = count(a[2]);
    const std::vector<int> from = nodes(a[0], n, "graph"), to = nodes(a[1], n, "graph"),
                           start = nodes(a[3], n, "graph");
    const bool depth = O::isTrue(a[5]);
    const auto edges = edgesOf(from, to, n, O::isTrue(a[4]));
    std::vector<double> order;
    std::vector<uint8_t> seen(size_t(n), 0);
    std::deque<int> open(start.begin(), start.end());
    std::vector<int> next;
    while (!open.empty()) {
      const int k = depth ? open.back() : open.front();
      depth ? open.pop_back() : open.pop_front();
      if (seen[size_t(k)]) continue;
      seen[size_t(k)] = 1;
      order.push_back(pos(k));
      next.clear();
      for (int e : edges[size_t(k)]) next.push_back(from[size_t(e)] == k ? to[size_t(e)] : from[size_t(e)]);
      std::sort(next.begin(), next.end());
      if (depth) std::reverse(next.begin(), next.end());
      for (int j : next)
        if (!seen[size_t(j)]) open.push_back(j);
    }
    const Eigen::Index m = Eigen::Index(order.size());
    return one(Array::make(ClassId::Double, {m, 1}, std::move(order)));
  });
  // label = el_strong(from, to, n): the strongly connected components, in the order of their first nodes. "low" is
  // LOWLINK of the reference; the path of the search is kept in a list instead of in recursive calls.
  // Ref: Tarjan, SIAM J. Comput. 1 (1972) 146. https://doi.org/10.1137/0201010
  def("el_strong", [edgesOf](In&, Values& a, int) {
    nargs(a, 3, 3);
    const Eigen::Index n = count(a[2]);
    const std::vector<int> from = nodes(a[0], n, "graph"), to = nodes(a[1], n, "graph");
    const auto edges = edgesOf(from, to, n, true);
    std::vector<int> number(size_t(n), 0), low(size_t(n), 0), component(size_t(n), -1), points;
    std::vector<size_t> next(size_t(n), 0);
    std::vector<int> path;
    int reached = 0, found = 0;
    for (int root = 0; root < int(n); ++root) {
      if (number[size_t(root)]) continue;
      path.push_back(root);
      while (!path.empty()) {
        const size_t v = size_t(path.back());
        if (!number[v]) {
          low[v] = number[v] = ++reached;
          points.push_back(int(v));
        }
        if (next[v] < edges[v].size()) {
          const int w = to[size_t(edges[v][next[v]++])];
          if (!number[size_t(w)])
            path.push_back(w);
          else if (component[size_t(w)] < 0)  // it is still on the stack of points
            low[v] = std::min(low[v], number[size_t(w)]);
          continue;
        }
        path.pop_back();
        if (!path.empty()) low[size_t(path.back())] = std::min(low[size_t(path.back())], low[v]);
        if (low[v] != number[v]) continue;
        for (int w = -1; w != int(v);) {
          w = points.back();
          points.pop_back();
          component[size_t(w)] = found;
        }
        ++found;
      }
    }
    std::vector<double> name(size_t(found), 0), label(static_cast<size_t>(n));
    double names = 0;
    for (size_t k = 0; k < label.size(); ++k) {
      double& c = name[size_t(component[k])];
      if (c == 0) c = ++names;
      label[k] = c;
    }
    return one(Array::make(ClassId::Double, {1, n}, std::move(label)));
  });
  // [k, ok] = el_toposort(from, to, n): an order in which each edge goes forward; ok is false when there is a cycle.
  def("el_toposort", [edgesOf](In&, Values& a, int) {
    nargs(a, 3, 3);
    const Eigen::Index n = count(a[2]);
    const std::vector<int> from = nodes(a[0], n, "graph"), to = nodes(a[1], n, "graph");
    const auto edges = edgesOf(from, to, n, true);
    std::vector<int> before(size_t(n), 0);
    for (int j : to) ++before[size_t(j)];
    std::priority_queue<int, std::vector<int>, std::greater<int>> open;
    for (int k = 0; k < int(n); ++k)
      if (!before[size_t(k)]) open.push(k);
    std::vector<double> order;
    while (!open.empty()) {
      const int k = open.top();
      open.pop();
      order.push_back(pos(k));
      for (int e : edges[size_t(k)])
        if (!--before[size_t(to[size_t(e)])]) open.push(to[size_t(e)]);
    }
    const Eigen::Index m = Eigen::Index(order.size());
    return Values{Array::make(ClassId::Double, {m, 1}, std::move(order)), boolean(m == n)};
  });
  // [value, flow, side] = el_maxflow(from, to, capacity, n, s, t, directed): the largest flow from s to t, the flow in
  // each edge, negative against its direction, and the nodes on the side of s of the smallest cut. Each phase finds the
  // number of edges from s to each node over edges with free capacity, then a flow that fills all shortest paths.
  def("el_maxflow", [edgesOf](In&, Values& a, int) {
    nargs(a, 7, 7);
    const Eigen::Index n = count(a[3]);
    const std::vector<int> from = nodes(a[0], n, "graph"), to = nodes(a[1], n, "graph"),
                           ends = {nodes(a[4], n, "graph").at(0), nodes(a[5], n, "graph").at(0)};
    const std::vector<double> c = reals(a[2], "graph");
    const bool directed = O::isTrue(a[6]);
    if (from.size() != to.size() || from.size() != c.size())
      raise("graph: the edges and weights must have the same size", "Eigenkleid:graph:sizeMismatch");
    if (std::any_of(c.begin(), c.end(), [](double x) { return !(x >= 0); }))
      raise("maxflow: the capacities must not be negative", "Eigenkleid:graph:InvalidArgument");
    const auto edges = edgesOf(from, to, n, false);
    // Free capacity of an edge in its direction [0] and against it [1].
    std::vector<std::array<double, 2>> free(c.size());
    for (size_t e = 0; e < c.size(); ++e) free[e] = {c[e], directed ? 0 : c[e]};
    std::vector<double> flow(c.size(), 0.0);
    double value = 0;
    std::vector<int> level;
    while (true) {
      pollInterrupt();
      level.assign(size_t(n), -1);
      std::queue<int> queue;
      queue.push(ends[0]);
      level[size_t(ends[0])] = 0;
      while (!queue.empty()) {
        const int k = queue.front();
        queue.pop();
        for (int e : edges[size_t(k)]) {
          const bool back = from[size_t(e)] != k;
          const int j = back ? from[size_t(e)] : to[size_t(e)];
          if (level[size_t(j)] >= 0 || !(free[size_t(e)][back] > 0)) continue;
          level[size_t(j)] = level[size_t(k)] + 1;
          queue.push(j);
        }
      }
      if (level[size_t(ends[1])] < 0) break;
      std::vector<size_t> at(size_t(n), 0);  // the edges before this one lead nowhere
      std::vector<int> path;
      int k = ends[0];
      while (true) {
        if (k == ends[1]) {
          double push = std::numeric_limits<double>::infinity();
          int from2 = ends[0];
          std::vector<uint8_t> back;
          for (int e : path) {
            back.push_back(from[size_t(e)] != from2);
            push = std::min(push, free[size_t(e)][back.back()]);
            from2 = back.back() ? from[size_t(e)] : to[size_t(e)];
          }
          if (std::isinf(push)) raise("maxflow: the flow has no limit", "Eigenkleid:graph:InvalidArgument");
          for (size_t q = 0; q < path.size(); ++q) {
            free[size_t(path[q])][back[q]] -= push;
            free[size_t(path[q])][!back[q]] += push;
            flow[size_t(path[q])] += back[q] ? -push : push;
          }
          value += push;
          path.clear();
          k = ends[0];
          continue;
        }
        const auto& list = edges[size_t(k)];
        size_t& p = at[size_t(k)];
        for (; p < list.size(); ++p) {
          const size_t e = size_t(list[p]);
          const bool back = from[e] != k;
          if (free[e][back] > 0 && level[size_t(back ? from[e] : to[e])] == level[size_t(k)] + 1) break;
        }
        if (p < list.size()) {
          const size_t e = size_t(list[p]);
          path.push_back(list[p]);
          k = from[e] == k ? to[e] : from[e];
        } else if (path.empty()) {
          break;
        } else {
          const size_t e = size_t(path.back());
          path.pop_back();
          k = from[e] == k ? to[e] : from[e];
          ++at[size_t(k)];
        }
      }
    }
    std::vector<uint8_t> side(static_cast<size_t>(n));
    for (size_t k = 0; k < side.size(); ++k) side[k] = level[k] >= 0;
    return Values{number(value), Array::make(ClassId::Double, {Eigen::Index(flow.size()), 1}, std::move(flow)),
                  Array::make(ClassId::Logical, {n, 1}, std::move(side))};
  });

  // [y, zf] = filter(b, a, x, zi, dim) in the transposed direct form II. Ref: Oppenheim & Schafer, Discrete-Time
  // Signal Processing (2010) Ch. 6.
  def("filter", [](In&, Values& a, int nargout) {
    nargs(a, 3, 5);
    bool cplx = false, single = false;
    for (size_t k = 0; k < a.size() && k < 4; ++k) {
      if (!isFloatClass(a[k].classId()) && !(k < 3 && isArithmeticClass(a[k].classId())))
        raise("filter: the inputs must be numeric", "Eigenkleid:filter:badInput");
      cplx = cplx || a[k].isComplex();
      single = single || a[k].is(ClassId::Single);
    }
    for (size_t k = 0; k < 2; ++k)
      if (a[k].isEmpty() || !a[k].isVector())
        raise("filter: the coefficients must be nonempty vectors", "Eigenkleid:filter:badCoefficients");
    const Array x = a[2].full();
    size_t dim = 0;
    if (a.size() > 4) {
      dim = size_t(count(a[4]));
      if (dim < 1) raise("filter: the dimension must be a positive integer", "Eigenkleid:filter:badDim");
      --dim;
    } else {
      while (dim + 1 < x.dims().size() && x.dims()[dim] == 1) ++dim;
      if (x.dims()[dim] == 1) dim = 0;
    }
    return O::withFloatType(ClassId::Double, cplx, [&](auto tag) -> Values {
      using T = decltype(tag);
      std::vector<T> tb, ta, tx, tz;
      const Array fb = a[0].full(), fa = a[1].full();
      std::vector<T> b = asVector<T>(fb, tb), c = asVector<T>(fa, ta);
      const std::vector<T>& v = asVector<T>(x, tx);
      if (c[0] == T(0))
        raise("filter: the first denominator coefficient must not be zero", "Eigenkleid:filter:zeroLead");
      const size_t order = std::max(b.size(), c.size());
      b.resize(order, T(0));
      c.resize(order, T(0));
      const T lead = c[0];
      for (T& t : b) t /= lead;
      for (T& t : c) t /= lead;
      const Dims& d = x.dims();
      const size_t n = dim < d.size() ? size_t(d[dim]) : 1;
      size_t step = 1;
      for (size_t k = 0; k < std::min(dim, d.size()); ++k) step *= size_t(d[k]);
      const size_t lines = n == 0 ? 0 : v.size() / n;
      std::vector<T> z((order - 1) * lines, T(0)), y(v.size());
      if (a.size() > 3 && !a[3].isEmpty()) {
        const Array fz = a[3].full();
        const std::vector<T>& given = asVector<T>(fz, tz);
        if (given.size() != order - 1 && (given.size() != z.size() || size_t(fz.dims()[0]) != order - 1))
          raise("filter: the initial state must have one row for each delay", "Eigenkleid:filter:badState");
        for (size_t k = 0; k < z.size(); ++k) z[k] = given[k % given.size()];
      }
      for (size_t l = 0; l < lines; ++l) {
        const size_t first = l / step * step * n + l % step;
        T* s = z.data() + l * (order - 1);
        for (size_t k = 0; k < n; ++k) {
          const T u = v[first + k * step], out = b[0] * u + (order > 1 ? s[0] : T(0));
          for (size_t j = 1; j < order; ++j) s[j - 1] = (j + 1 < order ? s[j] : T(0)) + b[j] * u - c[j] * out;
          y[first + k * step] = out;
        }
      }
      Values r{Array::make(ClassId::Double, d, std::move(y), cplx),
               Array::make(ClassId::Double, {Eigen::Index(order - 1), Eigen::Index(lines)}, std::move(z), cplx)};
      for (Array& o : r) {
        if (cplx) o.narrowComplex();
        if constexpr (Config::integers)
          if (single) o = O::convert(o, ClassId::Single);
      }
      r.resize(size_t(std::max(nargout, 1)));
      return r;
    });
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryNumeric_H
