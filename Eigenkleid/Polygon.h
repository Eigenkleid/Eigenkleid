// Eigenkleid: regions of the plane with polygons as boundary.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Polygon_H
#define Eigenkleid_Polygon_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>
#include <unordered_map>
#include <utility>
#include <vector>

#include "EventSignal.h"

namespace Eigenkleid {
namespace internal {

// Closed loops of points. The boundaries of a result go clockwise and its holes counterclockwise, each from its first
// input vertex.
struct Polygons {
  using Point = std::array<double, 2>;
  using Loop = std::vector<Point>;
  std::vector<Loop> loops;
  std::vector<bool> hole;
  std::vector<int> region;  // the number of the region that a loop belongs to

  static double cross(const Point& a, const Point& b, const Point& c) {
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
  }
  // Twice the area, positive for a counterclockwise loop.
  static double area2(const Loop& p) {
    double s = 0;
    for (size_t k = 1; k + 1 < p.size(); ++k) s += cross(p[0], p[k], p[k + 1]);
    return s;
  }
  static double length(const Loop& p) {
    double s = 0;
    for (size_t k = 0; k < p.size(); ++k) {
      const Point &a = p[k], &b = p[(k + 1) % p.size()];
      s += std::hypot(b[0] - a[0], b[1] - a[1]);
    }
    return s;
  }
  // The distance between a point and a segment.
  static double distance(const Point& p, const Point& a, const Point& b) {
    const double x = b[0] - a[0], y = b[1] - a[1], n = x * x + y * y;
    const double t = n > 0 ? std::clamp(((p[0] - a[0]) * x + (p[1] - a[1]) * y) / n, 0.0, 1.0) : 0;
    return std::hypot(p[0] - (a[0] + t * x), p[1] - (a[1] + t * y));
  }
  // Points closer than this are one point. The rounding errors of an intersection are far below it.
  static double tolerance(std::initializer_list<const std::vector<Loop>*> all) {
    double m = 0;
    for (const auto* v : all)
      for (const Loop& l : *v)
        for (const Point& p : l) m = std::max({m, std::abs(p[0]), std::abs(p[1])});
    return std::ldexp(m, -44);
  }
  // Whether a loop goes around a point an odd number of times.
  static bool around(const Loop& l, const Point& p) {
    bool in = false;
    for (size_t k = 0; k < l.size(); ++k) {
      const Point &a = l[k], &b = l[(k + 1) % l.size()];
      if ((a[1] <= p[1]) != (b[1] <= p[1]) && (p[1] - a[1]) / (b[1] - a[1]) * (b[0] - a[0]) + a[0] > p[0]) in = !in;
    }
    return in;
  }
  // Points on the boundary belong to the region.
  static bool contains(const std::vector<Loop>& all, const Point& p, double tol) {
    bool in = false;
    for (const Loop& l : all) {
      for (size_t k = 0; k < l.size(); ++k)
        if (distance(p, l[k], l[(k + 1) % l.size()]) <= tol) return true;
      in = in != around(l, p);
    }
    return in;
  }

  // Finds which loops are holes, and the region of each loop: a loop inside of an odd number of others is a hole in the
  // smallest of them.
  void nest(double tol) {
    const size_t n = loops.size();
    hole.assign(n, false), region.assign(n, -1);
    std::vector<double> area(n);
    for (size_t k = 0; k < n; ++k) area[k] = std::abs(area2(loops[k]));
    std::vector<int> parent(n, -1);
    for (size_t k = 0; k < n; ++k) {
      pollInterrupt();
      size_t depth = 0;
      for (size_t j = 0; j < n; ++j) {
        if (j == k || !(area[j] > area[k]) || !inside(loops[k], loops[j], tol)) continue;
        ++depth;
        if (parent[k] < 0 || area[j] < area[size_t(parent[k])]) parent[k] = int(j);
      }
      hole[k] = depth % 2;
    }
    int count = 0;
    for (size_t k = 0; k < n; ++k)
      if (!hole[k]) region[k] = count++;
    for (size_t k = 0; k < n; ++k)
      if (hole[k]) region[k] = region[size_t(parent[k])];
  }
  // Whether a loop is inside of another one that it does not cross; it can touch it.
  static bool inside(const Loop& l, const Loop& in, double tol) {
    for (size_t k = 0; k < 2 * l.size(); ++k) {
      const Point &a = l[k / 2], &b = l[(k / 2 + 1) % l.size()];
      const Point p = k % 2 ? Point{(a[0] + b[0]) / 2, (a[1] + b[1]) / 2} : a;
      bool on = false;
      for (size_t j = 0; j < in.size() && !on; ++j) on = distance(p, in[j], in[(j + 1) % in.size()]) <= tol;
      if (!on) return around(in, p);
    }
    return false;
  }
};

// The subdivision of the plane by the edges of two sets of loops. Edges are split where they meet, equal edges become
// one, and each edge gets the winding numbers on its two sides. A region is then the set of cells whose winding numbers
// fit, and its boundary the edges between a cell that fits and one that does not. Ref: Smith, Tech. Rep.
// UCAM-CL-TR-766, Univ. Cambridge (2009), 6.1-6.2. https://doi.org/10.48456/tr-766
class PolygonOverlay {
 public:
  using Point = Polygons::Point;
  using Loop = Polygons::Loop;

  explicit PolygonOverlay(double tol) : m_tol(tol), m_cell(tol > 0 ? 8 * tol : 1) {}

  // Adds the edges of a loop to the set 0 or 1.
  void add(const Loop& l, int set) {
    std::vector<int> id;
    for (const Point& p : l) id.push_back(vertex(p));
    for (size_t k = 0; k < id.size(); ++k) {
      const int u = id[k], v = id[(k + 1) % id.size()];
      if (u != v) m_edges.push_back({u, v, {set == 0, set == 1}});
    }
  }

  // The region of the points whose winding numbers (a, b) in the two sets fit.
  template <typename Fits>
  Polygons region(const Fits& fits, bool keepCollinear = false) {
    split();
    std::vector<Edge> kept;
    const auto sides = windings();
    for (size_t k = 0; k < m_edges.size(); ++k) {
      const Edge& e = m_edges[k];
      const std::array<int, 2>& r = sides[k];
      const bool right = fits(r[0], r[1]), left = fits(r[0] + e.w[0], r[1] + e.w[1]);
      if (right != left) kept.push_back(right ? e : Edge{e.v, e.u, e.w});
    }
    return trace(kept, keepCollinear);
  }

 private:
  struct Edge {
    int u, v;
    std::array<int, 2> w;  // what the winding numbers grow by from the right side to the left one
  };
  double m_tol, m_cell;
  std::vector<Point> m_points;
  std::vector<Edge> m_edges;
  std::unordered_map<uint64_t, std::vector<int>> m_grid;

  static uint64_t key(int64_t x, int64_t y) {
    return uint64_t(x) * 0x9E3779B97F4A7C15ull ^ (uint64_t(y) + 0x7F4A7C15ull) * 0xC2B2AE3D27D4EB4Full;
  }
  // The number of a point; a point close to an earlier one is that one.
  int vertex(const Point& p) {
    const int64_t x = int64_t(std::floor(p[0] / m_cell)), y = int64_t(std::floor(p[1] / m_cell));
    for (int64_t i = -1; i < 2; ++i)
      for (int64_t j = -1; j < 2; ++j) {
        const auto it = m_grid.find(key(x + i, y + j));
        if (it == m_grid.end()) continue;
        for (int k : it->second) {
          const Point& q = m_points[size_t(k)];
          if (std::hypot(p[0] - q[0], p[1] - q[1]) <= m_tol) return k;
        }
      }
    m_points.push_back(p);
    m_grid[key(x, y)].push_back(int(m_points.size()) - 1);
    return int(m_points.size()) - 1;
  }
  const Point& at(int k) const { return m_points[size_t(k)]; }

  // Splits all edges at the points where they meet, until no edge changes: a new point is rounded, so that an edge can
  // move and meet another one.
  void split() {
    merge();
    for (int round = 0; round < 50; ++round) {
      const size_t n = m_edges.size();
      std::vector<std::vector<int>> cuts(n);
      std::vector<size_t> order(n);
      std::vector<std::array<double, 4>> box(n);
      for (size_t k = 0; k < n; ++k) {
        const Point &a = at(m_edges[k].u), &b = at(m_edges[k].v);
        box[k] = {std::min(a[0], b[0]) - m_tol, std::max(a[0], b[0]) + m_tol, std::min(a[1], b[1]) - m_tol,
                  std::max(a[1], b[1]) + m_tol};
      }
      std::iota(order.begin(), order.end(), size_t(0));
      std::sort(order.begin(), order.end(), [&](size_t p, size_t q) { return box[p][0] < box[q][0]; });
      bool any = false;
      for (size_t i = 0; i < n; ++i) {
        pollInterrupt();
        const size_t p = order[i];
        for (size_t j = i + 1; j < n && box[order[j]][0] <= box[p][1]; ++j) {
          const size_t q = order[j];
          if (box[q][2] <= box[p][3] && box[p][2] <= box[q][3]) any = meet(p, q, cuts) || any;
        }
      }
      if (!any) return;
      std::vector<Edge> next;
      for (size_t k = 0; k < n; ++k) {
        const Edge e = m_edges[k];
        const Point a = at(e.u), b = at(e.v);
        const auto place = [&](int c) { return (at(c)[0] - a[0]) * (b[0] - a[0]) + (at(c)[1] - a[1]) * (b[1] - a[1]); };
        std::sort(cuts[k].begin(), cuts[k].end(), [&](int c, int d) { return place(c) < place(d); });
        int u = e.u;
        for (int c : cuts[k])
          if (c != u) next.push_back({u, c, e.w}), u = c;
        next.push_back({u, e.v, e.w});
      }
      m_edges = std::move(next);
      merge();
    }
  }
  // Notes the points at which two edges have to be split.
  bool meet(size_t p, size_t q, std::vector<std::vector<int>>& cuts) {
    const Edge &e = m_edges[p], &f = m_edges[q];
    bool any = false;
    const auto ends = [&](const Edge& s, size_t k, int c) {
      if (c == s.u || c == s.v || Polygons::distance(at(c), at(s.u), at(s.v)) > m_tol) return;
      cuts[k].push_back(c);
      any = true;
    };
    ends(e, p, f.u), ends(e, p, f.v), ends(f, q, e.u), ends(f, q, e.v);
    if (any || e.u == f.u || e.u == f.v || e.v == f.u || e.v == f.v) return any;
    const Point a = at(e.u), b = at(e.v), c = at(f.u), d = at(f.v);
    const double s = Polygons::cross(a, b, c), t = Polygons::cross(a, b, d);
    if (!((s < 0) != (t < 0)) || (Polygons::cross(c, d, a) < 0) == (Polygons::cross(c, d, b) < 0)) return false;
    const double r = s / (s - t);
    const int x = vertex({c[0] + r * (d[0] - c[0]), c[1] + r * (d[1] - c[1])});
    if (x != e.u && x != e.v) cuts[p].push_back(x), any = true;
    if (x != f.u && x != f.v) cuts[q].push_back(x), any = true;
    return any;
  }
  // Equal edges become one, with the sums of their steps; one without a step goes.
  void merge() {
    std::map<std::pair<int, int>, std::array<int, 2>> all;
    for (const Edge& e : m_edges) {
      if (e.u == e.v) continue;
      const int sign = e.u < e.v ? 1 : -1;
      std::array<int, 2>& w = all[{std::min(e.u, e.v), std::max(e.u, e.v)}];
      w[0] += sign * e.w[0], w[1] += sign * e.w[1];
    }
    m_edges.clear();
    for (const auto& e : all)
      if (e.second[0] || e.second[1]) m_edges.push_back({e.first.first, e.first.second, e.second});
  }

  // The winding numbers on the right side of each edge: those of the edges that a ray from its middle crosses. The ray
  // is parallel to the axis that is farther from the direction of the edge.
  std::vector<std::array<int, 2>> windings() const {
    const size_t n = m_edges.size();
    std::vector<std::array<int, 2>> right(n);
    for (int axis = 0; axis < 2; ++axis) {  // rays along x cross edges in ranges of y, and the other way round
      const size_t along = size_t(axis), over = size_t(1 - axis);
      double lo = std::numeric_limits<double>::infinity(), hi = -lo;
      for (const Edge& e : m_edges)
        for (int k : {e.u, e.v}) lo = std::min(lo, at(k)[over]), hi = std::max(hi, at(k)[over]);
      const double step = hi > lo ? double(n) / (hi - lo) : 0;
      const auto slot = [&](double x) { return std::min(size_t(std::max(0.0, (x - lo) * step)), n - 1); };
      std::vector<std::vector<size_t>> slots(n);
      for (size_t k = 0; k < n; ++k) {
        const double a = at(m_edges[k].u)[over], b = at(m_edges[k].v)[over];
        for (size_t j = slot(std::min(a, b)); j <= slot(std::max(a, b)); ++j) slots[j].push_back(k);
      }
      for (size_t k = 0; k < n; ++k) {
        const Edge& e = m_edges[k];
        const Point &a = at(e.u), &b = at(e.v);
        const double dx = b[0] - a[0], dy = b[1] - a[1];
        if ((std::abs(dy) >= std::abs(dx)) != (axis == 0)) continue;
        pollInterrupt();
        const Point m{(a[0] + b[0]) / 2, (a[1] + b[1]) / 2};
        std::array<int, 2> s{0, 0};
        for (size_t j : slots[slot(m[over])]) {
          if (j == k) continue;
          const Point &c = at(m_edges[j].u), &d = at(m_edges[j].v);
          if ((c[over] <= m[over]) == (d[over] <= m[over])) continue;
          const double x = c[along] + (m[over] - c[over]) / (d[over] - c[over]) * (d[along] - c[along]);
          if (!(x > m[along])) continue;
          const int sign = (d[over] > c[over]) == (axis == 0) ? 1 : -1;
          s[0] += sign * m_edges[j].w[0], s[1] += sign * m_edges[j].w[1];
        }
        // The ray starts beside the edge, on its right side when the edge goes up, or to the left.
        const bool onRight = axis == 0 ? dy > 0 : dx < 0;
        right[k] = onRight ? s : std::array<int, 2>{s[0] - e.w[0], s[1] - e.w[1]};
      }
    }
    return right;
  }

  // Joins edges with the region on their right side to loops that touch themselves nowhere.
  Polygons trace(std::vector<Edge>& edges, bool keepCollinear) const {
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.u < b.u; });
    std::vector<std::vector<size_t>> out(m_points.size());
    for (size_t k = 0; k < edges.size(); ++k) out[size_t(edges[k].u)].push_back(k);
    std::vector<uint8_t> used(edges.size());
    std::vector<int> place(m_points.size(), -1);
    std::vector<std::vector<int>> all;
    for (size_t first = 0; first < edges.size(); ++first) {
      if (used[first]) continue;
      pollInterrupt();
      std::vector<int> path{edges[first].u};
      place[size_t(edges[first].u)] = 0;
      for (size_t e = first;;) {
        used[e] = 1;
        const int from = edges[e].u, v = edges[e].v;
        if (const int k = place[size_t(v)]; k >= 0) {
          all.emplace_back(path.begin() + k, path.end());
          for (size_t j = size_t(k) + 1; j < path.size(); ++j) place[size_t(path[j])] = -1;
          path.resize(size_t(k) + 1);
          if (k == 0) break;
        } else {
          place[size_t(v)] = int(path.size());
          path.push_back(v);
        }
        // The next edge is the first one counterclockwise from the edge just used, across the region.
        const double x = at(from)[0] - at(v)[0], y = at(from)[1] - at(v)[1];
        double best = std::numeric_limits<double>::infinity();
        size_t next = edges.size();
        for (size_t k : out[size_t(v)]) {
          if (used[k]) continue;
          const double p = at(edges[k].v)[0] - at(v)[0], q = at(edges[k].v)[1] - at(v)[1];
          double angle = std::atan2(x * q - y * p, x * p + y * q);
          if (angle <= 0) angle += 2 * 3.14159265358979323846;
          if (angle < best) best = angle, next = k;
        }
        if (next == edges.size()) break;
        e = next;
      }
      for (int k : path) place[size_t(k)] = -1;
    }
    return finish(all, keepCollinear);
  }

  // The loops as points, without thin ones, and without points on straight lines.
  Polygons finish(std::vector<std::vector<int>>& all, bool keepCollinear) const {
    std::vector<std::pair<int, Loop>> outer, holes;
    for (std::vector<int>& l : all) {
      for (bool again = !keepCollinear; again && l.size() > 2;) {
        again = false;
        for (size_t k = 0; k < l.size() && l.size() > 2;) {
          const Point &a = at(l[(k + l.size() - 1) % l.size()]), &b = at(l[k]), &c = at(l[(k + 1) % l.size()]);
          if (Polygons::distance(b, a, c) <= m_tol)
            l.erase(l.begin() + long(k)), again = true;
          else
            ++k;
        }
      }
      if (l.size() < 3) continue;
      std::rotate(l.begin(), std::min_element(l.begin(), l.end()), l.end());
      Loop p;
      for (int k : l) p.push_back(at(k));
      const double area = Polygons::area2(p);
      if (std::abs(area) <= m_tol * Polygons::length(p)) continue;
      (area < 0 ? outer : holes).emplace_back(l[0], std::move(p));
    }
    const auto byFirst = [](const auto& a, const auto& b) { return a.first < b.first; };
    std::stable_sort(outer.begin(), outer.end(), byFirst);
    std::stable_sort(holes.begin(), holes.end(), byFirst);
    Polygons r;
    for (auto* v : {&outer, &holes})
      for (auto& l : *v) r.loops.push_back(std::move(l.second));
    r.nest(m_tol);
    return r;
  }
};

// ---- operations ----

// The region in which a loop of the set lies an odd number of times, as loops that do not cross.
inline Polygons simplified(const std::vector<Polygons::Loop>& p, bool keepCollinear = false) {
  PolygonOverlay o(Polygons::tolerance({&p}));
  for (const auto& l : p) o.add(l, 0);
  return o.region([](int a, int) { return a % 2 != 0; }, keepCollinear);
}

inline Polygons combined(const std::vector<Polygons::Loop>& p, const std::vector<Polygons::Loop>& q, char op,
                         bool keepCollinear) {
  PolygonOverlay o(Polygons::tolerance({&p, &q}));
  for (const auto& l : p) o.add(l, 0);
  for (const auto& l : q) o.add(l, 1);
  return o.region(
      [op](int a, int b) {
        const bool x = a % 2 != 0, y = b % 2 != 0;
        return op == '|' ? x || y : op == '&' ? x && y : op == '-' ? x && !y : x != y;
      },
      keepCollinear);
}

// All points up to the distance d from a region, or for d < 0 those that keep the distance -d from its outside: the
// region with, or without, a strip along each edge and a sector of a circle at each corner.
inline Polygons buffered(const std::vector<Polygons::Loop>& given, double d) {
  using Point = Polygons::Point;
  const Polygons p = simplified(given);
  const double r = std::abs(d), tol = Polygons::tolerance({&given});
  if (!(r > tol)) return p;
  PolygonOverlay o(std::max(tol, std::ldexp(r, -44)));
  for (const auto& l : p.loops) o.add(l, 0);
  for (const auto& l : p.loops) {
    const size_t n = l.size();
    std::vector<Point> normal(n);  // to the outside, or to the inside for d < 0
    for (size_t k = 0; k < n; ++k) {
      const Point &a = l[k], &b = l[(k + 1) % n];
      const double x = b[0] - a[0], y = b[1] - a[1], s = d / std::hypot(x, y);
      normal[k] = {-y * s, x * s};
    }
    for (size_t k = 0; k < n; ++k) {
      const Point &a = l[k], &b = l[(k + 1) % n], &u = normal[k], &v = normal[(k + 1) % n];
      const Point c{a[0] + u[0], a[1] + u[1]}, e{b[0] + u[0], b[1] + u[1]};
      o.add(d > 0 ? Polygons::Loop{a, b, e, c} : Polygons::Loop{a, c, e, b}, 1);
      // The corner at b opens a gap between the strips when the boundary turns away from them.
      const double turn = std::atan2(u[0] * v[1] - u[1] * v[0], u[0] * v[0] + u[1] * v[1]);
      if ((turn < 0) != (d > 0) || turn == 0) continue;
      const int steps = std::max(1, int(std::ceil(std::abs(turn) / (3.14159265358979323846 / 32))));
      Polygons::Loop fan{b};
      for (int j = 0; j <= steps; ++j) {
        const double t = turn * j / steps, cs = std::cos(t), sn = std::sin(t);
        fan.push_back(j == steps ? Point{b[0] + v[0], b[1] + v[1]}
                                 : Point{b[0] + cs * u[0] - sn * u[1], b[1] + sn * u[0] + cs * u[1]});
      }
      if (turn < 0) std::reverse(fan.begin() + 1, fan.end());
      o.add(fan, 1);
    }
  }
  return o.region([d](int a, int b) { return d > 0 ? a % 2 != 0 || b != 0 : a % 2 != 0 && b == 0; });
}

// Triangles of the points of all loops, which must not cross. A bridge joins each hole to the boundary around it, and
// then the corners that hold no other point are cut off one after the other.
inline std::vector<std::array<int, 3>> triangulated(const Polygons& p) {
  using Point = Polygons::Point;
  std::vector<Point> at;
  std::vector<std::vector<int>> ids;
  for (const auto& l : p.loops) {
    ids.emplace_back();
    for (const Point& x : l) ids.back().push_back(int(at.size())), at.push_back(x);
  }
  const auto cross = [&](int a, int b, int c) { return Polygons::cross(at[size_t(a)], at[size_t(b)], at[size_t(c)]); };
  // 1 when a, b, c turn counterclockwise, -1 clockwise, and 0 when they are on a line up to the distance at which two
  // points are one: intersections are rounded, so that their last digits must not decide.
  const double tol = Polygons::tolerance({&p.loops});
  const auto turn = [&](int a, int b, int c) {
    const auto far = [&](int i, int j) {
      return std::hypot(at[size_t(i)][0] - at[size_t(j)][0], at[size_t(i)][1] - at[size_t(j)][1]);
    };
    const double x = cross(a, b, c);
    return std::abs(x) <= tol * std::max({far(a, b), far(b, c), far(c, a)}) ? 0 : x > 0 ? 1 : -1;
  };
  // Whether the point b of a line is outside of the part from a to c.
  const auto beyond = [&](int a, int b, int c) {
    const Point &x = at[size_t(a)], &y = at[size_t(b)], &z = at[size_t(c)];
    return (x[0] - y[0]) * (z[0] - y[0]) + (x[1] - y[1]) * (z[1] - y[1]) > 0;
  };
  // A corner on an edge of another loop is a point of that loop too, so that the loops touch at points only.
  for (std::vector<int>& l : ids) {
    pollInterrupt();
    std::vector<int> all;
    for (size_t k = 0; k < l.size(); ++k) {
      const Point &x = at[size_t(l[k])], &y = at[size_t(l[(k + 1) % l.size()])];
      std::vector<std::pair<double, int>> on;
      for (size_t q = 0; q < at.size(); ++q)
        if (at[q] != x && at[q] != y && Polygons::distance(at[q], x, y) <= tol)
          on.emplace_back(std::hypot(at[q][0] - x[0], at[q][1] - x[1]), int(q));
      std::sort(on.begin(), on.end());
      all.push_back(l[k]);
      for (const auto& q : on)
        if (at[size_t(all.back())] != at[size_t(q.second)]) all.push_back(q.second);
    }
    l = std::move(all);
  }
  std::vector<std::array<int, 3>> out;
  for (size_t outer = 0; outer < ids.size(); ++outer) {
    if (p.hole[outer]) continue;
    std::vector<int> ring = ids[outer];
    if (Polygons::area2(p.loops[outer]) < 0) std::reverse(ring.begin(), ring.end());
    std::vector<std::vector<int>> holes;
    for (size_t k = 0; k < ids.size(); ++k)
      if (p.hole[k] && p.region[k] == p.region[outer]) {
        holes.push_back(ids[k]);
        if (Polygons::area2(p.loops[k]) > 0) std::reverse(holes.back().begin(), holes.back().end());
        // The rightmost point first.
        std::rotate(holes.back().begin(),
                    std::max_element(holes.back().begin(), holes.back().end(),
                                     [&](int a, int b) { return at[size_t(a)] < at[size_t(b)]; }),
                    holes.back().end());
      }
    std::sort(holes.begin(), holes.end(),
              [&](const auto& a, const auto& b) { return at[size_t(b[0])] < at[size_t(a[0])]; });
    // Whether the direction from the corner k of the ring to a point goes into the region.
    const auto enters = [&](size_t k, int q) {
      const int v = ring[k], u = ring[(k + ring.size() - 1) % ring.size()], w = ring[(k + 1) % ring.size()];
      const bool l = turn(u, v, q) >= 0, r = turn(v, w, q) >= 0;
      const int corner = turn(u, v, w);
      if (corner == 0 && beyond(u, v, w)) return true;  // the end of a bridge
      return corner >= 0 ? l && r : l || r;
    };
    // A hole that touches the ring is joined there.
    const auto joinTouching = [&] {
      for (bool again = true; again;) {
        again = false;
        // After a join, l is gone: again comes first in the conditions.
        for (size_t h = 0; !again && h < holes.size(); ++h) {
          std::vector<int>& l = holes[h];
          for (size_t j = 0; !again && j < l.size(); ++j)
            for (size_t k = 0; !again && k < ring.size(); ++k) {
              if (at[size_t(l[j])] != at[size_t(ring[k])] || !enters(k, l[(j + 1) % l.size()])) continue;
              std::rotate(l.begin(), l.begin() + long(j), l.end());
              l.push_back(l[0]);
              ring.insert(ring.begin() + long(k) + 1, l.begin() + 1, l.end());
              holes.erase(holes.begin() + long(h));
              again = true;
            }
        }
      }
    };
    for (joinTouching(); !holes.empty(); joinTouching()) {
      pollInterrupt();
      const std::vector<int> hole = holes[0];
      const int from = hole[0];
      const Point a = at[size_t(from)];
      // The nearest point of the ring that the hole sees.
      std::vector<size_t> order(ring.size());
      std::iota(order.begin(), order.end(), size_t(0));
      const auto far = [&](size_t k) {
        return std::hypot(at[size_t(ring[k])][0] - a[0], at[size_t(ring[k])][1] - a[1]);
      };
      std::sort(order.begin(), order.end(), [&](size_t i, size_t j) { return far(i) < far(j); });
      const auto blocked = [&](int to, const std::vector<int>& l) {
        for (size_t k = 0; k < l.size(); ++k) {
          const int c = l[k], d = l[(k + 1) % l.size()];
          const Point &x = at[size_t(c)], &y = at[size_t(to)];
          if (x != a && x != y && turn(from, to, c) == 0 && !beyond(from, c, to))
            return true;  // the bridge would go through a point
          if (at[size_t(c)] == at[size_t(to)] || at[size_t(d)] == at[size_t(to)] || c == from || d == from) continue;
          if (turn(from, to, c) * turn(from, to, d) < 0 && turn(c, d, from) * turn(c, d, to) < 0) return true;
        }
        return false;
      };
      size_t best = order[0];
      for (size_t k : order) {
        const int to = ring[k];
        if (!enters(k, from) || blocked(to, ring)) continue;
        bool free = true;
        for (size_t j = 0; j < holes.size() && free; ++j) free = !blocked(to, holes[j]);
        if (free) {
          best = k;
          break;
        }
      }
      std::vector<int> joined(ring.begin(), ring.begin() + long(best) + 1);
      joined.insert(joined.end(), hole.begin(), hole.end());
      joined.push_back(from);
      joined.insert(joined.end(), ring.begin() + long(best), ring.end());
      ring = std::move(joined);
      holes.erase(holes.begin());
    }
    // Touching boundaries can leave an order of the cuts that does not end; another first corner then gives another
    // one.
    double area = 0;
    for (size_t k = 0; k < ring.size(); ++k) area += cross(ring[0], ring[k], ring[(k + 1) % ring.size()]);
    const std::vector<int> whole = ring;
    const size_t done = out.size();
    for (size_t start = 0; start < whole.size(); ++start) {
      ring = whole;
      out.resize(done);
      while (ring.size() > 3) {
        pollInterrupt();
        const size_t n = ring.size();
        size_t cut = n, thin = 0;
        double least = std::numeric_limits<double>::infinity();
        // A corner without other points in its triangle or on its sides; else a point on a straight line; else a corner
        // with points on the side that the cut makes.
        for (int pass = 0; pass < 3 && cut == n; ++pass)
          for (size_t m = 0; m < n && cut == n; ++m) {
            const size_t k = (m + start) % n;
            const int a = ring[(k + n - 1) % n], b = ring[k], c = ring[(k + 1) % n];
            const double area = cross(a, b, c);
            if (std::abs(area) < least) least = std::abs(area), thin = k;
            const int corner = turn(a, b, c);
            if (pass == 1) {
              if (corner == 0 && (at[size_t(a)] == at[size_t(c)] || !beyond(a, b, c))) cut = k;
              continue;
            }
            if (corner <= 0) continue;
            bool empty = true;
            for (size_t j = 0; j < n && empty; ++j) {
              const int q = ring[j];
              const Point& x = at[size_t(q)];
              const bool onA = x == at[size_t(a)], onB = x == at[size_t(b)], onC = x == at[size_t(c)];
              if (!onA && !onB && !onC) {
                empty = !(turn(a, b, q) >= 0 && turn(b, c, q) >= 0 && turn(c, a, q) >= (pass == 0 ? 0 : 1));
              } else if (j != k && j != (k + 1) % n && j != (k + n - 1) % n) {
                // Another part of the ring touches this corner: its edges must not go into the triangle.
                for (int z : {ring[(j + 1) % n], ring[(j + n - 1) % n]})
                  empty = empty &&
                          !((onC || turn(a, b, z) > 0) && (onA || turn(b, c, z) > 0) && (onB || turn(c, a, z) > 0));
              }
            }
            if (empty) cut = k;
          }
        if (cut == n) cut = thin;  // only rounding can leave no corner to cut
        const int a = ring[(cut + n - 1) % n], b = ring[cut], c = ring[(cut + 1) % n];
        if (turn(a, b, c) > 0) out.push_back({a, b, c});
        ring.erase(ring.begin() + long(cut));
      }
      if (ring.size() == 3 && turn(ring[0], ring[1], ring[2]) > 0) out.push_back({ring[0], ring[1], ring[2]});
      double sum = 0;
      for (size_t k = done; k < out.size(); ++k) sum += cross(out[k][0], out[k][1], out[k][2]);
      if (std::abs(sum - area) <= 4 * tol * Polygons::length(p.loops[outer])) break;
    }
  }
  return out;
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_Polygon_H
