// Eigenkleid: fewer triangles for a surface.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SurfaceSimplification_H
#define Eigenkleid_SurfaceSimplification_H

#include <Eigen/Dense>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <queue>
#include <vector>

namespace Eigenkleid {
namespace internal {

// Contracts edges until at most `target` triangles are left. The cost of an edge is the sum of the squared distances of
// its new point from the planes of the triangles around it, kept as one quadric for each point; open borders get planes
// at a right angle to the surface. A contraction that turns a triangle over, or that joins parts of the surface, is not
// allowed, so more triangles than the target can stay.
// Ref: Garland & Heckbert, Proc. SIGGRAPH 97 (1997) 209, doi:10.1145/258734.258849.
class SurfaceSimplification {
 public:
  using Point = Eigen::Vector3d;
  using Triangle = std::array<int, 3>;
  std::vector<Point> points;
  std::vector<Triangle> triangles;

  void run(size_t target, const std::function<void()>& check) {
    if (triangles.size() <= target) return;
    // Positions relative to the size of the surface keep the quadrics well scaled.
    Point low = points[size_t(triangles[0][0])], high = low;
    for (const Triangle& t : triangles)
      for (const int p : t) {
        low = low.cwiseMin(points[size_t(p)]);
        high = high.cwiseMax(points[size_t(p)]);
      }
    const double size = (high - low).maxCoeff();
    if (!(size > 0) || !std::isfinite(size)) return;
    for (Point& p : points) p = (p - low) / size;
    prepare();
    size_t left = triangles.size(), steps = 0;
    while (left > target && !m_heap.empty()) {
      if (++steps % 1024 == 0) check();
      const Edge e = m_heap.top();
      m_heap.pop();
      if (m_version[size_t(e.a)] != e.versionA || m_version[size_t(e.b)] != e.versionB) continue;
      if (allowed(e)) left -= contract(e);
    }
    std::vector<Triangle> kept;
    for (size_t k = 0; k < triangles.size(); ++k)
      if (m_alive[k]) kept.push_back(triangles[k]);
    triangles = std::move(kept);
    for (Point& p : points) p = p * size + low;
  }

  // Removes the points without a triangle.
  void compact() {
    std::vector<int> to(points.size(), -1);
    std::vector<Point> kept;
    for (Triangle& t : triangles)
      for (int& p : t) {
        if (to[size_t(p)] < 0) {
          to[size_t(p)] = int(kept.size());
          kept.push_back(points[size_t(p)]);
        }
        p = to[size_t(p)];
      }
    points = std::move(kept);
  }

 private:
  using Quadric = Eigen::Matrix4d;
  struct Edge {
    double cost;
    int a, b;
    unsigned versionA, versionB;
    Point to;
    bool operator<(const Edge& o) const { return cost != o.cost ? cost > o.cost : a != o.a ? a > o.a : b > o.b; }
  };
  std::vector<Quadric, Eigen::aligned_allocator<Quadric>> m_quadrics;
  std::vector<std::vector<int>> m_around;  // the triangles at each point
  std::vector<unsigned> m_version;         // counts the changes at each point, to find old edges in the heap
  std::vector<bool> m_alive;
  std::priority_queue<Edge> m_heap;

  static Quadric plane(const Point& normal, const Point& at, double weight) {
    Eigen::Vector4d p;
    p << normal, -normal.dot(at);
    return weight * p * p.transpose();
  }
  static double error(const Quadric& q, const Point& p) {
    const Eigen::Vector4d v = p.homogeneous();
    return v.dot(q * v);
  }
  Point normalOf(const Triangle& t) const {
    const Point& p = points[size_t(t[0])];
    return (points[size_t(t[1])] - p).cross(points[size_t(t[2])] - p);
  }

  void prepare() {
    const size_t n = points.size();
    m_quadrics.assign(n, Quadric::Zero());
    m_around.assign(n, {});
    m_version.assign(n, 0);
    m_alive.assign(triangles.size(), true);
    std::vector<std::array<int, 3>> edges;  // both ends in order, and a triangle
    for (size_t k = 0; k < triangles.size(); ++k) {
      const Triangle& t = triangles[k];
      Point normal = normalOf(t);
      const double length = normal.norm();
      for (size_t j = 0; j < 3; ++j) {
        m_around[size_t(t[j])].push_back(int(k));
        if (length > 0) m_quadrics[size_t(t[j])] += plane(normal / length, points[size_t(t[0])], 1);
        edges.push_back({std::min(t[j], t[(j + 1) % 3]), std::max(t[j], t[(j + 1) % 3]), int(k)});
      }
    }
    std::sort(edges.begin(), edges.end());
    for (size_t k = 0; k < edges.size();) {
      size_t end = k + 1;
      while (end < edges.size() && edges[end][0] == edges[k][0] && edges[end][1] == edges[k][1]) ++end;
      if (end == k + 1) {  // an open border
        const Point &a = points[size_t(edges[k][0])], &b = points[size_t(edges[k][1])];
        const Point across = (b - a).cross(normalOf(triangles[size_t(edges[k][2])]));
        if (across.norm() > 0) {
          const Quadric q = plane(across.normalized(), a, 1000);
          m_quadrics[size_t(edges[k][0])] += q;
          m_quadrics[size_t(edges[k][1])] += q;
        }
      }
      k = end;
    }
    // The costs need the complete quadrics.
    for (size_t k = 0; k < edges.size(); ++k)
      if (k == 0 || edges[k][0] != edges[k - 1][0] || edges[k][1] != edges[k - 1][1]) add(edges[k][0], edges[k][1]);
  }

  void add(int a, int b) {
    if (a == b) return;
    if (a > b) std::swap(a, b);
    const Quadric q = m_quadrics[size_t(a)] + m_quadrics[size_t(b)];
    const Point &p = points[size_t(a)], &r = points[size_t(b)];
    Edge e{0, a, b, m_version[size_t(a)], m_version[size_t(b)], (p + r) / 2};
    e.cost = error(q, e.to);
    const auto better = [&](const Point& x) {
      const double c = error(q, x);
      if (c < e.cost) e.cost = c, e.to = x;
    };
    better(p);
    better(r);
    // The best point of all, when the planes determine it and it is not far away.
    const Eigen::Matrix3d m = q.topLeftCorner<3, 3>();
    const double scale = m.trace() / 3;
    if (std::abs(m.determinant()) > 1e-6 * scale * scale * scale) {
      const Point x = -m.inverse() * q.topRightCorner<3, 1>();
      if ((x - (p + r) / 2).norm() <= 2 * (p - r).norm()) better(x);
    }
    e.cost = std::max(e.cost, 0.0);
    // Short edges first where the surface is flat and all costs are zero.
    e.cost += 1e-9 * (p - r).squaredNorm();
    m_heap.push(e);
  }

  bool has(int triangle, int p) const {
    const Triangle& t = triangles[size_t(triangle)];
    return t[0] == p || t[1] == p || t[2] == p;
  }
  std::vector<int> neighbors(int p) const {
    std::vector<int> out;
    for (const int k : m_around[size_t(p)])
      for (const int q : triangles[size_t(k)])
        if (q != p) out.push_back(q);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }

  bool allowed(const Edge& e) {
    size_t shared = 0;
    for (const int k : m_around[size_t(e.a)]) shared += has(k, e.b);
    if (shared == 0) return false;
    // The ends can only have the third points of their common triangles in common; else parts of the surface meet.
    const std::vector<int> a = neighbors(e.a), b = neighbors(e.b);
    std::vector<int> common;
    std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(common));
    if (common.size() != shared) return false;
    for (const int p : {e.a, e.b})
      for (const int k : m_around[size_t(p)]) {
        if (has(k, e.a) && has(k, e.b)) continue;
        const Triangle& t = triangles[size_t(k)];
        std::array<Point, 3> v;
        for (size_t j = 0; j < 3; ++j) v[j] = t[j] == p ? e.to : points[size_t(t[j])];
        const Point before = normalOf(t), after = (v[1] - v[0]).cross(v[2] - v[0]);
        if (before.norm() > 0 && !(after.dot(before) > 0.2 * after.norm() * before.norm())) return false;
      }
    return true;
  }

  // Moves both ends to the new point, which keeps the name a. Returns the number of triangles that disappear.
  size_t contract(const Edge& e) {
    size_t gone = 0;
    points[size_t(e.a)] = e.to;
    m_quadrics[size_t(e.a)] += m_quadrics[size_t(e.b)];
    std::vector<int> stay;
    for (const int p : {e.a, e.b})
      for (const int k : m_around[size_t(p)]) {
        if (!m_alive[size_t(k)]) continue;
        if (has(k, e.a) && has(k, e.b)) {
          m_alive[size_t(k)] = false;
          ++gone;
          for (const int q : triangles[size_t(k)])
            if (q != e.a && q != e.b) {
              auto& list = m_around[size_t(q)];
              list.erase(std::remove(list.begin(), list.end(), k), list.end());
            }
        } else {
          stay.push_back(k);
        }
      }
    for (const int k : stay)
      for (int& q : triangles[size_t(k)])
        if (q == e.b) q = e.a;
    m_around[size_t(e.a)] = std::move(stay);
    m_around[size_t(e.b)].clear();
    ++m_version[size_t(e.a)];
    ++m_version[size_t(e.b)];
    for (const int q : neighbors(e.a)) add(e.a, q);
    return gone;
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_SurfaceSimplification_H
