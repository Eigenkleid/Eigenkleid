// EigenKleid: triangulation in any dimension, search in simplices, and contour lines.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibrarySpatial_H
#define EigenKleid_LibrarySpatial_H

#include <array>
#include <map>
#include <random>
#include <set>
#include <unordered_map>
#include <utility>

namespace EigenKleid {
namespace internal {

// Delaunay triangulation in d dimensions by insertion of one point at a time. Simplices with the vertex -1 (at
// infinity) cover the outside of the convex hull. Points on a common sphere get a consistent choice from a symbolic
// perturbation. Ref: Watson, Comput. J. 24 (1981) 167; Bowyer, Comput. J. 24 (1981) 162.
// https://doi.org/10.1093/comjnl/24.2.167
// https://doi.org/10.1093/comjnl/24.2.162
class SimplexMesh {
 public:
  using Points = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>;
  using Work = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic>;

  // The vertices of the simplices, d + 1 for each; empty when all points are in a hyperplane.
  static std::vector<int> triangulate(Points x) {
    SimplexMesh m(std::move(x));
    if (!m.start()) return {};
    for (int p : m.m_order) m.insert(p);
    std::vector<int> out;
    for (size_t c = 0; c < m.cells(); ++c) {
      if (!m.m_alive[c] || m.infinite(int(c)) >= 0) continue;
      const int* v = m.vertex(int(c));
      if (m.orientation(v, -1, 0) <= 0) continue;
      out.insert(out.end(), v, v + m.m_d + 1);
    }
    return out;
  }

 private:
  explicit SimplexMesh(Points x) : m_x(std::move(x)), m_d(int(m_x.cols())), m_a(m_d + 1, m_d + 1) {
    const Eigen::RowVectorXd lo = m_x.colwise().minCoeff(), hi = m_x.colwise().maxCoeff();
    const double size = (hi - lo).maxCoeff();
    m_x.rowwise() -= (lo + hi) / 2;
    if (size > 0) m_x /= size;
    std::mt19937_64 random(5489);
    m_shift.resize(size_t(m_x.rows()));
    for (double& w : m_shift) w = double(random() >> 12);
    std::vector<int> rows(size_t(m_x.rows()));
    std::iota(rows.begin(), rows.end(), 0);
    std::sort(rows.begin(), rows.end(), [&](int p, int q) {
      for (int k = 0; k < m_d; ++k)
        if (m_x(p, k) != m_x(q, k)) return m_x(p, k) < m_x(q, k);
      return p < q;
    });
    for (size_t k = 0; k < rows.size(); ++k)
      if (k == 0 || m_x.row(rows[k]) != m_x.row(rows[k - 1])) m_order.push_back(rows[k]);
    for (size_t k = m_order.size(); k > 1; --k) std::swap(m_order[k - 1], m_order[size_t(random() % k)]);
  }

  size_t cells() const { return m_alive.size(); }
  int* vertex(int c) { return &m_v[size_t(c) * size_t(m_d + 1)]; }
  int* neighbor(int c) { return &m_n[size_t(c) * size_t(m_d + 1)]; }
  int infinite(int c) {
    const int* v = vertex(c);
    for (int k = 0; k <= m_d; ++k)
      if (v[k] < 0) return k;
    return -1;
  }

  // Sign of a determinant by elimination; zero when it is small relative to the lengths of the rows.
  double determinant(int n, double small) {
    double det = 1, bound = 1;
    for (int r = 0; r < n; ++r) bound *= m_a.row(r).head(n).norm();
    for (int c = 0; c < n; ++c) {
      Eigen::Index p = 0;
      const double top = m_a.col(c).segment(c, n - c).cwiseAbs().maxCoeff(&p);
      if (top == 0) return 0;
      if (p != 0) {
        m_a.row(c).swap(m_a.row(c + p));
        det = -det;
      }
      det *= m_a(c, c);
      for (int r = c + 1; r < n; ++r) {
        const double f = m_a(r, c) / m_a(c, c);
        if (f != 0) m_a.row(r).segment(c, n - c) -= f * m_a.row(c).segment(c, n - c);
      }
    }
    return std::abs(det) <= small * bound ? 0 : det;
  }

  // Orientation of the vertices v with the vertex at slot (when it is not negative) replaced by the point p.
  double orientation(const int* v, int slot, int p) {
    const int first = slot == 0 ? p : v[0];
    for (int k = 1; k <= m_d; ++k) m_a.row(k - 1).head(m_d) = m_x.row(k == slot ? p : v[k]) - m_x.row(first);
    return determinant(m_d, 1e-14);
  }

  // True when the point p is inside the sphere through the vertices of the simplex.
  bool inSphere(const int* v, int p) {
    const double flip = m_d % 2 ? -1 : 1;
    double size = 0;
    for (int k = 0; k <= m_d; ++k) size = std::max(size, (m_x.row(v[k]) - m_x.row(p)).squaredNorm());
    if (size == 0) return false;
    const double scale = 1 / std::sqrt(size);
    auto fill = [&](bool perturbed) {
      for (int k = 0; k <= m_d; ++k) {
        m_a.row(k).head(m_d) = scale * (m_x.row(v[k]) - m_x.row(p));
        m_a(k, m_d) =
            perturbed ? (m_shift[size_t(v[k])] - m_shift[size_t(p)]) * 0x1p-52 : m_a.row(k).head(m_d).squaredNorm();
      }
    };
    fill(false);
    double det = determinant(m_d + 1, 1e-14);
    if (det == 0) {
      fill(true);
      det = determinant(m_d + 1, 0);
    }
    return flip * det > 0;
  }

  bool conflict(int c, int p) {
    const int k = infinite(c);
    if (k < 0) return inSphere(vertex(c), p);
    const double o = orientation(vertex(c), k, p);
    return o != 0 ? o > 0 : inSphere(vertex(neighbor(c)[k]), p);
  }

  int add(const int* v) {
    int c;
    if (m_free.empty()) {
      c = int(cells());
      m_alive.push_back(1);
      m_mark.push_back(0);
      m_v.insert(m_v.end(), v, v + m_d + 1);
      m_n.insert(m_n.end(), size_t(m_d + 1), -1);
    } else {
      c = m_free.back();
      m_free.pop_back();
      m_alive[size_t(c)] = 1;
      m_mark[size_t(c)] = 0;
      std::copy(v, v + m_d + 1, vertex(c));
    }
    return c;
  }

  // Joins the simplices of a list over the facets that two of them share; skip is a slot that has its neighbor already.
  void join(const std::vector<int>& list, const std::vector<int>& skip) {
    struct Facet {
      std::vector<int> v;
      int c, k;
    };
    std::vector<Facet> f;
    for (size_t t = 0; t < list.size(); ++t)
      for (int k = 0; k <= m_d; ++k) {
        if (!skip.empty() && k == skip[t]) continue;
        Facet g{{}, list[t], k};
        const int* v = vertex(list[t]);
        for (int j = 0; j <= m_d; ++j)
          if (j != k) g.v.push_back(v[j]);
        std::sort(g.v.begin(), g.v.end());
        f.push_back(std::move(g));
      }
    std::sort(f.begin(), f.end(), [](const Facet& a, const Facet& b) { return a.v < b.v; });
    for (size_t t = 0; t < f.size(); t += 2) {
      if (t + 1 == f.size() || f[t].v != f[t + 1].v)
        raise("delaunayn: the points are too close to a degenerate position", "EigenKleid:delaunayn:degenerate");
      neighbor(f[t].c)[f[t].k] = f[t + 1].c;
      neighbor(f[t + 1].c)[f[t + 1].k] = f[t].c;
    }
  }

  // The first simplex: each new vertex is the point farthest from the plane through the vertices before it.
  bool start() {
    if (m_order.size() < size_t(m_d + 1)) return false;
    std::vector<int> v{m_order[0]};
    Points rest = m_x.rowwise() - Eigen::RowVectorXd(m_x.row(v[0]));
    for (int k = 0; k < m_d; ++k) {
      Eigen::Index far = 0;
      const double length = std::sqrt(rest.rowwise().squaredNorm().maxCoeff(&far));
      if (!(length > 1e-12)) return false;
      v.push_back(int(far));
      const Eigen::RowVectorXd u = rest.row(far) / length;
      const Eigen::VectorXd along = rest * u.transpose();
      rest -= along * u;
    }
    const double o = orientation(v.data(), -1, 0);
    if (o == 0) return false;
    if (o < 0) std::swap(v[0], v[1]);
    std::vector<int> list{add(v.data())};
    for (int k = 0; k <= m_d; ++k) {
      std::vector<int> g = v;
      g[size_t(k)] = -1;
      std::swap(g[0], g[1]);  // the other orientation: positive for points outside
      list.push_back(add(g.data()));
    }
    join(list, {});
    m_order.erase(std::remove_if(m_order.begin(), m_order.end(),
                                 [&](int p) { return std::find(v.begin(), v.end(), p) != v.end(); }),
                  m_order.end());
    m_last = list[0];
    return true;
  }

  // A simplex in conflict with the point p: a walk towards the point, and a search of all simplices if it fails.
  int locate(int p) {
    int c = m_last;
    if (const int k = infinite(c); k >= 0) c = neighbor(c)[k];
    for (size_t step = 0; step < cells() + 16; ++step) {
      if (infinite(c) >= 0) break;
      int next = -1;
      for (int j = 0; j <= m_d && next < 0; ++j) {
        const int k = int((size_t(j) + step) % size_t(m_d + 1));
        if (orientation(vertex(c), k, p) < 0) next = neighbor(c)[k];
      }
      if (next < 0) break;
      c = next;
    }
    if (conflict(c, p)) return c;
    for (size_t t = 0; t < cells(); ++t)
      if (m_alive[t] && conflict(int(t), p)) return int(t);
    return -1;
  }

  void insert(int p) {
    pollInterrupt();
    const int first = locate(p);
    if (first < 0) return;
    std::vector<int> hole{first}, fresh, skip;
    std::vector<std::pair<int, int>> rim;  // simplex of the hole, slot
    m_mark[size_t(first)] = 1;
    std::vector<int> seen;
    for (size_t t = 0; t < hole.size(); ++t)
      for (int k = 0; k <= m_d; ++k) {
        const int n = neighbor(hole[t])[k];
        if (m_mark[size_t(n)] == 1) continue;
        if (m_mark[size_t(n)] == 0) {
          m_mark[size_t(n)] = conflict(n, p) ? 1 : 2;
          if (m_mark[size_t(n)] == 1)
            hole.push_back(n);
          else
            seen.push_back(n);
        }
        if (m_mark[size_t(n)] == 2) rim.emplace_back(hole[t], k);
      }
    for (const auto& r : rim) {
      std::vector<int> v(vertex(r.first), vertex(r.first) + m_d + 1);
      const int outer = neighbor(r.first)[r.second];
      v[size_t(r.second)] = p;
      const int c = add(v.data());
      neighbor(c)[r.second] = outer;
      int* back = neighbor(outer);
      // Two facets of the outer simplex can touch the hole, so the slot is found from the vertices.
      for (int j = 0; j <= m_d; ++j) {
        if (back[j] != r.first) continue;
        const int out = vertex(outer)[j];
        if (std::find(v.begin(), v.end(), out) == v.end()) {
          back[j] = c;
          break;
        }
      }
      fresh.push_back(c);
      skip.push_back(r.second);
    }
    for (int n : seen) m_mark[size_t(n)] = 0;
    for (int c : hole) {
      m_alive[size_t(c)] = 0;
      m_free.push_back(c);
    }
    join(fresh, skip);
    m_last = fresh[0];
  }

  Points m_x;
  int m_d;
  Work m_a;
  std::vector<double> m_shift;
  std::vector<int> m_order, m_v, m_n, m_free;
  std::vector<uint8_t> m_alive, m_mark;
  int m_last = 0;
};

// Contour lines of values on a grid with bilinear cells. The larger values are on the left of a line.
class ContourLines {
 public:
  // Appends the lines of one level to out, each with a head (level, number of points).
  static void level(const double* z, int rows, int cols, const double* x, const double* y, double v,
                    std::vector<double>& out) {
    const size_t n = 2 * size_t(rows) * size_t(cols);
    std::vector<int> next(n, -1);
    std::vector<uint8_t> entered(n, 0);
    // The edge 2 i goes from the grid point i to the next column, 2 i + 1 to the next row.
    for (int c = 0; c + 1 < cols; ++c)
      for (int r = 0; r + 1 < rows; ++r) {
        const int i = r + c * rows, corner[4] = {i, i + rows, i + rows + 1, i + 1};
        const int edge[4] = {2 * i, 2 * (i + rows) + 1, 2 * (i + 1), 2 * i + 1};
        bool in[4];
        int count = 0;
        double sum = 0;
        for (int k = 0; k < 4; ++k) {
          in[k] = z[corner[k]] >= v;
          count += in[k];
          sum += z[corner[k]];
        }
        if (count == 0 || count == 4 || std::isnan(sum)) {
          bool missing = false;
          for (int k : corner) missing = missing || std::isnan(z[k]);
          if (count == 0 || count == 4 || missing) continue;
        }
        const bool saddle = count == 2 && in[0] == in[2], joined = sum / 4 >= v;
        for (int k = 0; k < 4; ++k) {
          if (!in[k] || in[(k + 1) % 4]) continue;
          int e = (k + 3) % 4;  // cuts off the high corner k
          if (saddle ? joined : count == 3)
            e = (k + 1) % 4;  // cuts off the low corner after k
          else if (count == 2 && !saddle)
            e = (k + 2) % 4;
          next[size_t(edge[k])] = edge[e];
          entered[size_t(edge[e])] = 1;
        }
      }
    for (int pass = 0; pass < 2; ++pass)  // open lines, then closed lines
      for (size_t s = 0; s < n; ++s) {
        if (next[s] < 0 || (pass == 0 && entered[s])) continue;
        const size_t head = out.size();
        out.push_back(v);
        out.push_back(0);
        size_t e = s;
        while (true) {
          const int i = int(e / 2), j = e % 2 ? i + 1 : i + rows;
          double t = (v - z[i]) / (z[j] - z[i]);
          if (!std::isfinite(t)) t = std::isinf(z[i]) ? 1 : 0;
          const double px = t == 1 ? x[j] : x[i] + t * (x[j] - x[i]), py = t == 1 ? y[j] : y[i] + t * (y[j] - y[i]);
          const size_t m = out.size();
          if (m == head + 2 || px != out[m - 2] || py != out[m - 1]) {
            out.push_back(px);
            out.push_back(py);
          }
          const int f = next[e];
          if (f < 0) break;
          next[e] = -1;
          e = size_t(f);
        }
        const size_t points = (out.size() - head) / 2 - 1;
        if (points < 2)
          out.resize(head);
        else
          out[head + 1] = double(points);
      }
  }
};

// Triangles of the surface where a volume has a value. Ref: Lorensen & Cline, Comput. Graph. (SIGGRAPH) 21 (1987) 163.
// https://doi.org/10.1145/37402.37422
class MarchingCubes {
 public:
  // The crossed edges of the triangles for each of the 256 cases, three for each triangle. On each face of the cube,
  // lines that cut off the corners inside connect the crossed edges; neighbors use the same lines, so the surface has
  // no holes.
  using Table = std::array<std::vector<int>, 256>;
  static const Table& table() {
    static const Table t = [] {
      // Corner bits: 1 the column, 2 the row, 4 the page. Each face goes around its corners as seen from outside.
      static constexpr int face[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4},
                                         {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
      Table out;
      for (int c = 0; c < 256; ++c) {
        std::array<int, 12> next;
        next.fill(-1);
        const auto in = [c](int k) { return (c >> k & 1) != 0; };
        for (const auto& f : face)
          for (int k = 0; k < 4; ++k) {
            if (!in(f[k]) || in(f[(k + 1) % 4])) continue;
            int j = k;
            while (in(f[(j + 3) % 4])) j = (j + 3) % 4;
            next[size_t(edgeOf(f[k], f[(k + 1) % 4]))] = edgeOf(f[(j + 3) % 4], f[j]);
          }
        for (int e = 0; e < 12; ++e) {
          std::vector<int> loop;
          for (int i = e; next[size_t(i)] >= 0;) {
            loop.push_back(i);
            i = std::exchange(next[size_t(i)], -1);
          }
          for (size_t k = 2; k < loop.size(); ++k)
            for (int i : {loop[0], loop[k], loop[k - 1]}) out[size_t(c)].push_back(i);
        }
      }
      return out;
    }();
    return t;
  }
  // The two corners of an edge.
  static std::pair<int, int> ends(int edge) {
    const int axis = edge / 4, at = edge % 4;
    const int low = axis == 0 ? 2 * at : axis == 1 ? (at & 1) + 4 * (at >> 1) : at;
    return {low, low | 1 << axis};
  }
  static int edgeOf(int a, int b) {
    if (a > b) std::swap(a, b);
    for (int e = 0; e < 12; ++e)
      if (ends(e) == std::make_pair(a, b)) return e;
    return -1;
  }

  // The vertices are on the lines between the grid points from (inside) and to (outside). Without sharing, each cube
  // has vertices of its own.
  static void run(const double* v, const Dims& d, double iso, bool share, std::vector<double>& faces,
                  std::vector<Eigen::Index>& from, std::vector<Eigen::Index>& to) {
    const Eigen::Index m = d[0], n = d[1], p = d[2], step[3] = {m, 1, m * n};
    std::unordered_map<Eigen::Index, Eigen::Index> known;
    const Table& cases = table();
    for (Eigen::Index k = 0; k + 1 < p; ++k)
      for (Eigen::Index j = 0; j + 1 < n; ++j)
        for (Eigen::Index i = 0; i + 1 < m; ++i) {
          const Eigen::Index base = i + m * (j + n * k);
          int c = 0;
          bool missing = false;
          Eigen::Index at[8];
          for (int q = 0; q < 8; ++q) {
            at[q] = base + (q & 1) * step[0] + (q >> 1 & 1) * step[1] + (q >> 2) * step[2];
            missing = missing || std::isnan(v[at[q]]);
            c |= (v[at[q]] > iso) << q;
          }
          if (missing || cases[size_t(c)].empty()) continue;
          if (!share) known.clear();
          const auto& list = cases[size_t(c)];
          for (size_t t = 0; t < list.size(); t += 3) {
            Eigen::Index id[3];
            for (size_t u = 0; u < 3; ++u) {
              const auto q = ends(list[t + u]);
              const bool first = c >> q.first & 1;
              const Eigen::Index inside = at[first ? q.first : q.second], outside = at[first ? q.second : q.first];
              // A grid point with the value itself is one vertex for all its edges.
              const Eigen::Index key = v[outside] == iso ? 4 * outside + 3 : 4 * at[q.first] + list[t + u] / 4;
              const auto r = known.emplace(key, Eigen::Index(from.size()));
              if (r.second) {
                from.push_back(inside);
                to.push_back(outside);
              }
              id[u] = r.first->second;
            }
            if (id[0] == id[1] || id[1] == id[2] || id[0] == id[2]) continue;
            for (Eigen::Index u : id) faces.push_back(double(u));
          }
        }
  }
};

template <typename Config>
void Lib<Config>::registerSpatial(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  constexpr double base = double(Config::indexBase);
  using ColMajor = Eigen::Map<const Eigen::MatrixXd>;

  // el_simplices(x): the simplices of the points in the rows of x; the script functions have checked the input.
  def("el_simplices", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Eigen::Index d = a[0].cols();
    std::vector<double> t;
    const auto& v = asVector<double>(a[0], t);
    const std::vector<int> s = SimplexMesh::triangulate(ColMajor(v.data(), a[0].rows(), d));
    const size_t w = size_t(d + 1), n = s.size() / w;
    std::vector<double> r(s.size());
    for (size_t k = 0; k < n; ++k)
      for (size_t j = 0; j < w; ++j) r[k + j * n] = double(s[k * w + j]) + base;
    return one(Array::make(ClassId::Double, {Eigen::Index(n), Eigen::Index(w)}, std::move(r)));
  });
  // [k, p] = el_simplexsearch(x, t, q): the first simplex that contains each query point, and the barycentric
  // coordinates.
  def("el_simplexsearch", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    std::vector<double> t0, t1, t2;
    const auto &xv = asVector<double>(a[0], t0), &tv = asVector<double>(a[1], t1), &qv = asVector<double>(a[2], t2);
    const Eigen::Index d = a[0].cols(), n = a[2].rows();
    const ColMajor x(xv.data(), a[0].rows(), d), t(tv.data(), a[1].rows(), d + 1), q(qv.data(), n, d);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> at(size_t(n), nan), weight(size_t(n * (d + 1)), nan);
    std::vector<Eigen::Index> left;
    for (Eigen::Index k = 0; k < n; ++k)
      if (q.row(k).allFinite()) left.push_back(k);
    Eigen::MatrixXd m(d, d);
    Eigen::VectorXd p(d);
    for (Eigen::Index s = 0; s < t.rows() && !left.empty(); ++s) {
      const Eigen::VectorXd first = x.row(Eigen::Index(t(s, 0) - base)).transpose();
      for (Eigen::Index j = 0; j < d; ++j) m.col(j) = x.row(Eigen::Index(t(s, j + 1) - base)).transpose() - first;
      const Eigen::VectorXd lo = first + m.cwiseMin(0).rowwise().minCoeff(),
                            hi = first + m.cwiseMax(0).rowwise().maxCoeff();
      const double tol = 1e-12 * (hi - lo).maxCoeff();
      const Eigen::PartialPivLU<Eigen::MatrixXd> lu(m);
      size_t kept = 0;
      for (Eigen::Index k : left) {
        bool in = true;
        for (Eigen::Index j = 0; j < d && in; ++j) in = q(k, j) >= lo[j] - tol && q(k, j) <= hi[j] + tol;
        if (in) {
          p = lu.solve(q.row(k).transpose() - first);
          const double rest = 1 - p.sum();
          in = p.allFinite() && rest >= -1e-12 && p.minCoeff() >= -1e-12;
          if (in) {
            at[size_t(k)] = double(s) + base;
            weight[size_t(k)] = rest;
            for (Eigen::Index j = 0; j < d; ++j) weight[size_t(k + (j + 1) * n)] = p[j];
          }
        }
        if (!in) left[kept++] = k;
      }
      left.resize(kept);
    }
    return Values{Array::make(ClassId::Double, {n, 1}, std::move(at)),
                  Array::make(ClassId::Double, {n, d + 1}, std::move(weight))};
  });
  // [k, j, w] = el_naturalweights(x, y, t, qx, qy, s): the value at query k is the sum of w * value(j); s has the
  // triangle of each query. The weight of a neighbor is the area that the cell of the query takes from the cell of the
  // neighbor. Ref: Sibson, Math. Proc. Camb. Philos. Soc. 87 (1980) 151. https://doi.org/10.1017/s0305004100056589
  def("el_naturalweights", [](In&, Values& a, int) {
    nargs(a, 6, 6);
    using P = Eigen::Vector2d;
    std::vector<double> b[6], out[3];
    const std::vector<double>* v[6];
    for (size_t k = 0; k < 6; ++k) v[k] = &asVector<double>(a[k], b[k]);
    const auto point = [&](Eigen::Index k) { return P((*v[0])[size_t(k)], (*v[1])[size_t(k)]); };
    const Eigen::Index m = a[2].rows();
    const auto corner = [&](Eigen::Index t, int k) { return Eigen::Index((*v[2])[size_t(t + k * m)] - base); };
    const auto cross = [](const P& p, const P& q) { return p.x() * q.y() - p.y() * q.x(); };
    const auto center = [&](const P& p, const P& q, const P& r) {
      const P u = q - p, w = r - p;
      return P(p + (P(w.y(), -w.x()) * u.squaredNorm() + P(-u.y(), u.x()) * w.squaredNorm()) / (2 * cross(u, w)));
    };
    std::map<std::pair<Eigen::Index, Eigen::Index>, Eigen::Index> owner;  // of the directed edges
    std::vector<P> middle;
    for (Eigen::Index t = 0; t < m; ++t) {
      for (int k = 0; k < 3; ++k) owner[{corner(t, k), corner(t, (k + 1) % 3)}] = t;
      middle.push_back(center(point(corner(t, 0)), point(corner(t, 1)), point(corner(t, 2))));
    }
    for (size_t k = 0; k < v[3]->size(); ++k) {
      if (std::isnan((*v[5])[k])) continue;
      const P q((*v[3])[k], (*v[4])[k]);
      const auto add = [&](Eigen::Index j, double w) {
        out[0].push_back(double(k) + base);
        out[1].push_back(double(j) + base);
        out[2].push_back(w);
      };
      std::vector<Eigen::Index> hole{Eigen::Index((*v[5])[k] - base)};
      std::map<Eigen::Index, std::pair<Eigen::Index, Eigen::Index>>
          rim;  // from a corner: the next corner, the triangle inside
      std::set<Eigen::Index> inside{hole[0]};
      bool done = false;
      for (size_t i = 0; i < hole.size() && !done; ++i) {
        const Eigen::Index t = hole[i];
        for (int c = 0; c < 3 && !done; ++c) {
          const Eigen::Index p0 = corner(t, c), p1 = corner(t, (c + 1) % 3);
          const auto n = owner.find({p1, p0});
          const P e = point(p1) - point(p0), d = q - point(p0);
          if (n == owner.end() && std::abs(cross(e, d)) <= 1e-12 * e.squaredNorm()) {  // on the hull
            const double r = std::min(std::max(d.dot(e) / e.squaredNorm(), 0.0), 1.0);
            add(p0, 1 - r);
            add(p1, r);
            done = true;
            break;
          }
          if (d.norm() <= 1e-14 * e.norm()) {
            add(p0, 1);
            done = true;
            break;
          }
          if (n != owner.end() && !inside.count(n->second)) {
            const P& o = middle[size_t(n->second)];
            if ((q - o).squaredNorm() < (point(p0) - o).squaredNorm() * (1 - 1e-12)) {
              inside.insert(n->second);
              hole.push_back(n->second);
            }
          }
        }
      }
      if (done) continue;
      for (Eigen::Index t : hole)
        for (int c = 0; c < 3; ++c) {
          const auto n = owner.find({corner(t, (c + 1) % 3), corner(t, c)});
          if (n == owner.end() || !inside.count(n->second)) rim[corner(t, c)] = {corner(t, (c + 1) % 3), t};
        }
      std::map<Eigen::Index, Eigen::Index> before;
      for (const auto& r : rim) before[r.second.first] = r.first;
      std::vector<std::pair<Eigen::Index, double>> share;
      double total = 0;
      for (const auto& r : rim) {
        // The part of the cell of this corner: between the centers with the edges at it, around the old centers.
        const Eigen::Index j = r.first, next = r.second.first, last = before[j];
        const P first = center(q, point(j), point(next));
        std::vector<P> ring{first};
        for (Eigen::Index t = r.second.second, turns = 0; turns < m; ++turns) {
          ring.push_back(middle[size_t(t)]);
          int c = 0;
          while (corner(t, c) != j) ++c;
          const Eigen::Index other = corner(t, (c + 2) % 3);
          if (other == last) break;
          t = owner[{j, other}];
        }
        ring.push_back(center(q, point(last), point(j)));
        double area = 0;
        for (size_t i = 1; i + 1 < ring.size(); ++i) area += cross(ring[i] - first, ring[i + 1] - first);
        share.emplace_back(j, std::abs(area));
        total += std::abs(area);
      }
      for (const auto& w : share) add(w.first, w.second / total);
    }
    Values r;
    for (auto& w : out) r.push_back(Array::make(ClassId::Double, {Eigen::Index(w.size()), 1}, std::move(w)));
    return r;
  });
  // [faces, from, to] = el_marchingcubes(v, value, share): the vertices are between the elements from and to of v.
  def("el_marchingcubes", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    std::vector<double> t, f;
    std::vector<Eigen::Index> p, q;
    MarchingCubes::run(asVector<double>(a[0], t).data(), a[0].dims(), num(a[1]), num(a[2]) != 0, f, p, q);
    const Eigen::Index n = Eigen::Index(f.size() / 3), w = Eigen::Index(p.size());
    std::vector<double> r(f.size());
    for (Eigen::Index k = 0; k < n; ++k)
      for (Eigen::Index j = 0; j < 3; ++j) r[size_t(k + j * n)] = f[size_t(3 * k + j)] + base;
    const auto list = [&](const std::vector<Eigen::Index>& s) {
      std::vector<double> u;
      for (Eigen::Index k : s) u.push_back(double(k) + base);
      return Array::make(ClassId::Double, {w, 1}, std::move(u));
    };
    return Values{Array::make(ClassId::Double, {n, 3}, std::move(r)), list(p), list(q)};
  });
  // el_contourlines(x, y, z, levels): x and y have the size of z.
  def("el_contourlines", [](In&, Values& a, int) {
    nargs(a, 4, 4);
    std::vector<double> t0, t1, t2, t3, out;
    const auto &x = asVector<double>(a[0], t0), &y = asVector<double>(a[1], t1), &z = asVector<double>(a[2], t2),
               &v = asVector<double>(a[3], t3);
    if (z.size() > size_t(std::numeric_limits<int>::max() / 4))
      raise("contourc: the matrix is too large", "EigenKleid:contourc:badInput");
    for (double level : v)
      ContourLines::level(z.data(), int(a[2].rows()), int(a[2].cols()), x.data(), y.data(), level, out);
    const Eigen::Index n = Eigen::Index(out.size() / 2);
    return one(Array::make(ClassId::Double, {n > 0 ? 2 : 0, n}, std::move(out)));
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibrarySpatial_H
