// EigenKleid: convex hulls.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryGeometry_H
#define EigenKleid_LibraryGeometry_H

#include <algorithm>
#include <array>
#include <functional>
#include <numeric>

namespace EigenKleid {
namespace internal {

// ---- convex hulls ----

struct ConvexHull {
  using Points = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic>;

  static double scaleOf(const Points& p) {
    return (p.colwise().maxCoeff() - p.colwise().minCoeff()).maxCoeff() + p.cwiseAbs().maxCoeff();
  }
  [[noreturn]] static void flat() {
    raise("Cannot compute the convex hull: the points are collinear or coplanar, or there are too few unique points",
          "EigenKleid:convhull:degenerate");
  }

  // Counterclockwise indices of the hull in the plane, without the repeated first one. Ref: Andrew, Inf. Process. Lett.
  // 9 (1979) 216.
  // https://doi.org/10.1016/0020-0190(79)90072-3
  static std::vector<Eigen::Index> plane(const Points& p, double& area) {
    std::vector<Eigen::Index> order(static_cast<size_t>(p.rows())), h;
    std::iota(order.begin(), order.end(), Eigen::Index(0));
    std::stable_sort(order.begin(), order.end(), [&](Eigen::Index a, Eigen::Index b) {
      return p(a, 0) != p(b, 0) ? p(a, 0) < p(b, 0) : p(a, 1) < p(b, 1);
    });
    const double tol = 4 * std::numeric_limits<double>::epsilon() * scaleOf(p);
    // Whether b lies on the left of the line from a to c, or on it.
    auto drop = [&](Eigen::Index a, Eigen::Index b, Eigen::Index c) {
      const double x = p(c, 0) - p(a, 0), y = p(c, 1) - p(a, 1);
      return x * (p(b, 1) - p(a, 1)) - y * (p(b, 0) - p(a, 0)) >= -tol * (std::abs(x) + std::abs(y));
    };
    auto chain = [&](auto from, auto to) {
      const size_t base = h.size();
      for (auto k = from; k != to; ++k) {
        while (h.size() >= base + 2 && drop(h[h.size() - 2], h.back(), *k)) h.pop_back();
        if (h.size() > base && p(h.back(), 0) == p(*k, 0) && p(h.back(), 1) == p(*k, 1)) continue;
        h.push_back(*k);
      }
      h.pop_back();
    };
    chain(order.begin(), order.end());
    chain(order.rbegin(), order.rend());
    if (h.size() < 3) flat();
    area = 0;
    for (size_t k = 1; k + 1 < h.size(); ++k)
      area += (p(h[k], 0) - p(h[0], 0)) * (p(h[k + 1], 1) - p(h[0], 1)) -
              (p(h[k], 1) - p(h[0], 1)) * (p(h[k + 1], 0) - p(h[0], 0));
    area /= 2;
    return h;
  }

  using Vec = Eigen::Vector3d;
  struct Face {
    std::array<int, 3> v, next;  // vertices, and the neighbor across the edge v[i] -> v[i + 1]
    Vec normal;
    double offset = 0;
    std::vector<int> outside;
    bool dead = false;
  };

  // Outward triangles of the hull in space by Quickhull. Ref: Barber, Dobkin & Huhdanpaa, ACM TOMS 22 (1996) 469.
  // https://doi.org/10.1145/235815.235821
  static std::vector<std::array<int, 3>> space(const Points& points, double& volume) {
    double tol = 16 * std::numeric_limits<double>::epsilon() * scaleOf(points);
    std::vector<std::array<int, 3>> triangles;
    for (int attempt = 0; attempt < 4; ++attempt, tol *= 100)
      if (trySpace(points, tol, triangles)) {
        const Vec c = points.colwise().mean().transpose();
        volume = 0;
        for (const auto& t : triangles)
          volume += (at(points, t[0]) - c).dot((at(points, t[1]) - c).cross(at(points, t[2]) - c)) / 6;
        return triangles;
      }
    flat();
  }

 private:
  static Vec at(const Points& p, int k) { return p.row(k).transpose(); }

  // False when rounding errors break the topology; a larger tolerance helps then.
  static bool trySpace(const Points& p, double tol, std::vector<std::array<int, 3>>& triangles) {
    const int n = int(p.rows());
    std::vector<Face> faces;
    auto add = [&](int a, int b, int c) {
      Face f;
      f.v = {a, b, c};
      f.next = {-1, -1, -1};
      f.normal = (at(p, b) - at(p, a)).cross(at(p, c) - at(p, a));
      const double len = f.normal.norm();
      if (len > 0) f.normal /= len;
      f.offset = f.normal.dot(at(p, a));
      faces.push_back(std::move(f));
      return len > 0;
    };
    auto height = [&](const Face& f, int k) { return f.normal.dot(at(p, k)) - f.offset; };
    // The first simplex: two extreme points, the point farthest from their line, and the one farthest from the plane.
    int s[4] = {0, 0, 0, 0};
    double best = -1;
    for (int d = 0; d < 3; ++d) {
      Eigen::Index lo, hi;
      const double w = p.col(d).maxCoeff(&hi) - p.col(d).minCoeff(&lo);
      if (w > best) best = w, s[0] = int(lo), s[1] = int(hi);
    }
    if (best <= tol) flat();
    const Vec line = (at(p, s[1]) - at(p, s[0])).normalized();
    best = tol;
    for (int k = 0; k < n; ++k) {
      const double d = (at(p, k) - at(p, s[0])).cross(line).norm();
      if (d > best) best = d, s[2] = k;
    }
    if (best <= tol) flat();
    add(s[0], s[1], s[2]);
    best = tol;
    for (int k = 0; k < n; ++k) {
      const double d = std::abs(height(faces[0], k));
      if (d > best) best = d, s[3] = k;
    }
    if (best <= tol) flat();
    if (height(faces[0], s[3]) > 0) std::swap(s[1], s[2]);
    faces.clear();
    add(s[0], s[1], s[2]);
    add(s[1], s[0], s[3]);
    add(s[2], s[1], s[3]);
    add(s[0], s[2], s[3]);
    faces[0].next = {1, 2, 3};
    faces[1].next = {0, 3, 2};
    faces[2].next = {0, 1, 3};
    faces[3].next = {0, 2, 1};
    auto distribute = [&](int k, size_t from) {
      for (size_t f = from; f < faces.size(); ++f)
        if (height(faces[f], k) > tol) {
          faces[f].outside.push_back(k);
          return;
        }
    };
    for (int k = 0; k < n; ++k)
      if (std::find(s, s + 4, k) == s + 4) distribute(k, 0);

    std::vector<int> startsAt(static_cast<size_t>(n), -1), mark, visible, stack;
    for (size_t now = 0; now < faces.size(); ++now) {
      if (faces[now].dead || faces[now].outside.empty()) continue;
      // Among points of equal height the lexicographically largest one is a corner of the hull.
      int top = -1;
      double most = 0;
      for (int k : faces[now].outside) {
        const double h = height(faces[now], k);
        bool take = top < 0 || h > most + tol;
        if (!take && h > most - tol) {
          for (int d = 0; d < 3 && !take; ++d) {
            if (p(k, d) < p(top, d)) break;
            take = p(k, d) > p(top, d);
          }
        }
        if (take) top = k, most = h;
      }
      mark.resize(faces.size(), 0);
      visible.clear();
      stack.assign(1, int(now));
      mark[now] = 1;
      std::vector<std::array<int, 3>> horizon;  // from, to, the face behind
      while (!stack.empty()) {
        const int f = stack.back();
        stack.pop_back();
        visible.push_back(f);
        for (int e = 0; e < 3; ++e) {
          const int g = faces[size_t(f)].next[size_t(e)];
          if (mark[size_t(g)] == 1) continue;
          if (height(faces[size_t(g)], top) > tol) {
            mark[size_t(g)] = 1;
            stack.push_back(g);
          } else {
            horizon.push_back({faces[size_t(f)].v[size_t(e)], faces[size_t(f)].v[size_t((e + 1) % 3)], g});
          }
        }
      }
      const size_t first = faces.size();
      bool good = horizon.size() >= 3;
      for (const auto& h : horizon) {
        good = add(h[0], h[1], top) && good;
        good = startsAt[size_t(h[0])] < 0 && good;
        startsAt[size_t(h[0])] = int(faces.size()) - 1;
      }
      for (size_t k = 0; k < horizon.size() && good; ++k) {
        Face& f = faces[first + k];
        const int next = startsAt[size_t(horizon[k][1])];
        good = next >= 0;
        if (!good) break;
        f.next[0] = horizon[k][2];
        f.next[1] = next;
        faces[size_t(next)].next[2] = int(first + k);
        Face& g = faces[size_t(horizon[k][2])];
        for (size_t e = 0; e < 3; ++e)
          if (g.v[e] == horizon[k][1] && g.v[(e + 1) % 3] == horizon[k][0]) g.next[e] = int(first + k);
      }
      for (const auto& h : horizon) startsAt[size_t(h[0])] = -1;
      if (!good) return false;
      for (int f : visible) {
        Face& v = faces[size_t(f)];
        v.dead = true;
        std::vector<int> points;
        points.swap(v.outside);
        for (int k : points)
          if (k != top) distribute(k, first);
      }
    }
    triangles.clear();
    for (const Face& f : faces)
      if (!f.dead) triangles.push_back(f.v);
    return true;
  }
};

// ---- decomposition ----

template <typename Config>
void Lib<Config>::registerGeometry(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  // The hull of the points in the rows of P, or in vectors of coordinates.
  auto hull = [](In& in, Values& a, int nargout, bool matrixOnly) -> Values {
    while (!matrixOnly && a.size() >= 3 && isText(a[a.size() - 2])) {
      if (lower(text(a[a.size() - 2])) != "simplify")
        raise("convhull: unknown option", "EigenKleid:convhull:badOption");
      a.resize(a.size() - 2);
    }
    nargs(a, 1, matrixOnly ? 1 : 3);
    for (const Array& x : a)
      if (!isArithmeticClass(x.classId()) || x.isComplex() || x.ndims() > 2)
        raise("convhull: the coordinates must be real", "EigenKleid:convhull:badInput");
    ConvexHull::Points p;
    std::vector<double> tmp;
    if (a.size() == 1) {
      const Array m = a[0].full();
      if (matrixOnly && m.cols() > 3) return in.callLibrary("el_hull", {m}, nargout);
      if (m.cols() != 2 && m.cols() != 3)
        raise("convhull: the matrix of points must have 2 or 3 columns", "EigenKleid:convhull:badInput");
      const auto& v = asVector<double>(m, tmp);
      p = Eigen::Map<const ConvexHull::Points>(v.data(), m.rows(), m.cols());
    } else {
      p.resize(a[0].numel(), Eigen::Index(a.size()));
      for (size_t k = 0; k < a.size(); ++k) {
        if (!(a[k].dims() == a[0].dims() || (a[k].isVector() && a[0].isVector() && a[k].numel() == a[0].numel())))
          raise("convhull: the coordinates must have the same size", "EigenKleid:convhull:sizeMismatch");
        const Array x = a[k].full();
        std::vector<double> t;
        const auto& v = asVector<double>(x, t);
        p.col(Eigen::Index(k)) = Eigen::Map<const Eigen::VectorXd>(v.data(), p.rows());
      }
    }
    if (p.rows() < p.cols() + 1) ConvexHull::flat();
    if (!p.allFinite()) raise("convhull: the coordinates must be finite", "EigenKleid:convhull:badInput");
    if (p.rows() > std::numeric_limits<int>::max()) raise("convhull: too many points", "EigenKleid:convhull:badInput");
    double measure = 0;
    std::vector<double> r;
    Dims d;
    const double base = double(Config::indexBase);
    if (p.cols() == 2) {
      auto h = ConvexHull::plane(p, measure);
      if (matrixOnly) {
        d = {Eigen::Index(h.size()), 2};
        for (Eigen::Index k : h) r.push_back(double(k) + base);
        for (size_t k = 0; k < h.size(); ++k) r.push_back(double(h[(k + 1) % h.size()]) + base);
      } else {
        h.push_back(h[0]);
        d = {Eigen::Index(h.size()), 1};
        for (Eigen::Index k : h) r.push_back(double(k) + base);
      }
    } else {
      auto h = ConvexHull::space(p, measure);
      d = {Eigen::Index(h.size()), 3};
      for (size_t c = 0; c < 3; ++c)
        for (const auto& t : h) r.push_back(double(t[c]) + base);
    }
    Values out{Array::make(ClassId::Double, d, std::move(r))};
    if (nargout > 1) out.push_back(number(measure));
    return out;
  };
  def("convhull", [hull](In& in, Values& a, int nargout) { return hull(in, a, nargout, false); });
  def("convhulln", [hull](In& in, Values& a, int nargout) { return hull(in, a, nargout, true); });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryGeometry_H
