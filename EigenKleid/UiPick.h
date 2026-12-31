// EigenKleid: finds the plot object at a point of a figure, for clicks.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_UiPick_H
#define EigenKleid_UiPick_H

#include "UiModel.h"

namespace EigenKleid {
namespace internal {

// Tests objects against one point, in pixels, for axes that are seen from above.
struct PlotPicker {
  using Points = std::vector<std::pair<double, double>>;
  struct Scale {
    double from = 0, size = 0, low = 0, high = 1;
    bool log = false, reverse = false;
    double pixel(double v) const {
      double t = log ? std::log(v / low) / std::log(high / low) : (v - low) / (high - low);
      if (reverse) t = 1 - t;
      return from + size * t;
    }
    double data(double p) const {
      double t = size > 0 ? (p - from) / size : 0;
      if (reverse) t = 1 - t;
      return log ? low * std::pow(high / low, t) : low + (high - low) * t;
    }
  };
  static constexpr double margin = 4;  // a line can be missed by this number of pixels
  Scale x, y;
  double px, py;

  PlotPicker(const GraphicsObject& ax, double atX, double atY) : px(atX), py(atY) {
    const ui::Rect r = ui::rectInFigure(ax);
    x = scale(ax, "x", r.x, r.width);
    y = scale(ax, "y", r.y, r.height);
  }
  static Scale scale(const GraphicsObject& ax, const std::string& d, double from, double size) {
    Array lim;
    ax.property(d + "Lim", lim);
    Scale s;
    s.from = from;
    s.size = size;
    s.low = lim.elementAs<double>(0);
    s.high = lim.elementAs<double>(1);
    s.log = ax.textOf(d + "scale") == "log" && s.low > 0;
    s.reverse = ax.textOf(d + "dir") == "reverse";
    return s;
  }
  static bool fromAbove(const GraphicsObject& ax) {
    const std::vector<double> v = uiNumbers(ax, "view");
    return v.size() != 2 || (std::fmod(v[0], 360) == 0 && v[1] == 90);
  }

  std::pair<double, double> point(double a, double b) const { return {x.pixel(a), y.pixel(b)}; }
  bool nearSegment(const std::pair<double, double>& a, const std::pair<double, double>& b, double limit) const {
    const double dx = b.first - a.first, dy = b.second - a.second, l = dx * dx + dy * dy;
    double t = l > 0 ? ((px - a.first) * dx + (py - a.second) * dy) / l : 0;
    t = std::min(1.0, std::max(0.0, t));
    return std::hypot(px - a.first - t * dx, py - a.second - t * dy) <= limit;  // false for NaN
  }
  bool nearLine(const Points& p, double limit) const {
    for (size_t k = 1; k < p.size(); ++k)
      if (nearSegment(p[k - 1], p[k], limit)) return true;
    return false;
  }
  bool inside(const Points& p) const {
    bool in = false;
    for (size_t k = 0, j = p.size() - 1; k < p.size(); j = k++)
      if ((p[k].second > py) != (p[j].second > py) &&
          px < (p[j].first - p[k].first) * (py - p[k].second) / (p[j].second - p[k].second) + p[k].first)
        in = !in;
    return in;
  }
  bool inBox(double x0, double y0, double x1, double y1) const {
    const auto a = point(x0, y0), b = point(x1, y1);
    return px >= std::min(a.first, b.first) && px <= std::max(a.first, b.first) && py >= std::min(a.second, b.second) &&
           py <= std::max(a.second, b.second);
  }
  static bool plain(const GraphicsObject& o, const char* key) { return o.textOf(key) == "none"; }
  static double points(double v) { return v * pixelsPerInch / 72; }

  // Whether the point is on the object.
  bool hits(const GraphicsObject& o) const {
    std::vector<double> xs = uiNumbers(o, "xdata"), ys = uiNumbers(o, "ydata");
    const double limit = margin + points(uiNumber(o, "linewidth", 0.5)) / 2;
    if (o.type == "image") {
      const auto c = o.props.find("cdata");
      if (c == o.props.end() || c->second.value.isEmpty()) return false;
      const auto span = [](const std::vector<double>& v, double n) {
        const double a = v.empty() ? 1 : v.front(), b = v.size() < 2 ? a + n - 1 : v.back();
        const double half = n > 1 ? (b - a) / (n - 1) / 2 : 0.5;
        return std::make_pair(a - half, b + half);
      };
      const auto a = span(xs, double(c->second.value.cols())), b = span(ys, double(c->second.value.rows()));
      return inBox(a.first, b.first, a.second, b.second);
    }
    if (o.type == "surface") {
      if (xs.empty() || ys.empty()) return false;
      const auto a = std::minmax_element(xs.begin(), xs.end()), b = std::minmax_element(ys.begin(), ys.end());
      return inBox(*a.first, *b.first, *a.second, *b.second);
    }
    if (o.type == "rectangle") {
      const std::vector<double> p = uiNumbers(o, "position");
      if (p.size() != 4) return false;
      const Points c{point(p[0], p[1]), point(p[0] + p[2], p[1]), point(p[0] + p[2], p[1] + p[3]),
                     point(p[0], p[1] + p[3]), point(p[0], p[1])};
      const bool open = !o.has("facecolor") || plain(o, "facecolor");
      return nearLine(c, limit) || (!open && inside(c));
    }
    if (o.type == "patch") return onPatch(o, limit);
    if (o.type == "text") return onText(o);
    if (o.type == "constantline") {
      const auto axis = o.props.find("interceptaxis");
      const bool level = axis != o.props.end() && uiPlain(axis->second.value) == "y";
      const double v = uiNumber(o, "value", NAN);
      return std::abs(level ? py - y.pixel(v) : px - x.pixel(v)) <= limit;
    }
    if (o.type == "histogram") {
      const std::vector<double> e = uiNumbers(o, "binedges"), v = uiNumbers(o, "values");
      for (size_t k = 0; k < v.size() && k + 1 < e.size(); ++k)
        if (inBox(e[k], y.log ? y.low : 0, e[k + 1], v[k])) return true;
      return false;
    }
    if (ys.empty()) return false;
    if (xs.empty())
      for (size_t k = 0; k < ys.size(); ++k) xs.push_back(double(k + 1));
    const size_t n = std::min(xs.size(), ys.size());
    if (o.type == "bar") {
      const bool lying = o.textOf("horizontal") == "on";
      double step = n > 1 ? INFINITY : 1;
      for (size_t k = 1; k < n; ++k) step = std::min(step, std::abs(xs[k] - xs[k - 1]));
      const double half = 0.4 * step, zero = (lying ? x : y).log ? (lying ? x : y).low : 0;
      for (size_t k = 0; k < n; ++k)
        if (lying ? inBox(zero, xs[k] - half, ys[k], xs[k] + half) : inBox(xs[k] - half, zero, xs[k] + half, ys[k]))
          return true;
      return false;
    }
    Points p;
    for (size_t k = 0; k < n; ++k) p.push_back(point(xs[k], ys[k]));
    const double floor = y.pixel(y.log ? y.low : 0);
    if (o.type == "area") {
      p.insert(p.begin(), {p.front().first, floor});
      p.emplace_back(p.back().first, floor);
      return inside(p) || nearLine(p, limit);
    }
    if (o.type == "scatter") {
      const std::vector<double> s = uiNumbers(o, "sizedata");
      for (size_t k = 0; k < n; ++k) {
        const double area = s.empty() ? 36 : s[s.size() == n ? k : 0];
        if (std::hypot(px - p[k].first, py - p[k].second) <= std::max(margin, points(std::sqrt(area)) / 2 + 1))
          return true;
      }
      return false;
    }
    if (o.type == "quiver") {
      const std::vector<double> u = uiNumbers(o, "udata"), v = uiNumbers(o, "vdata");
      for (size_t k = 0; k < std::min(n, std::min(u.size(), v.size())); ++k)
        if (nearSegment(p[k], point(xs[k] + u[k], ys[k] + v[k]), limit)) return true;
      return false;
    }
    if (o.type != "line" && o.type != "stair" && o.type != "stem" && o.type != "errorbar") return false;
    if (!plain(o, "marker") || n == 1) {
      const double radius = std::max(margin, points(uiNumber(o, "markersize", 6)) / 2 + 1);
      for (const auto& q : p)
        if (std::hypot(px - q.first, py - q.second) <= radius) return true;
    }
    if (o.type == "errorbar") {
      const std::vector<double> down = uiNumbers(o, "ynegativedelta"), up = uiNumbers(o, "ypositivedelta");
      for (size_t k = 0; k < std::min(n, std::min(down.size(), up.size())); ++k)
        if (nearSegment(point(xs[k], ys[k] - down[k]), point(xs[k], ys[k] + up[k]), limit)) return true;
    }
    if (plain(o, "linestyle")) return false;
    if (o.type == "stem") {
      for (const auto& q : p)
        if (nearSegment({q.first, floor}, q, limit)) return true;
      return false;
    }
    if (o.type == "stair")
      for (size_t k = p.size(); k-- > 1;) p.insert(p.begin() + Eigen::Index(k), {p[k].first, p[k - 1].second});
    return nearLine(p, limit);
  }
  bool onPatch(const GraphicsObject& o, double limit) const {
    const auto v = o.props.find("vertices"), f = o.props.find("faces");
    if (v == o.props.end() || f == o.props.end() || v->second.value.cols() < 2) return false;
    const Array &vertices = v->second.value, &faces = f->second.value;
    const bool open = plain(o, "facecolor");
    for (Eigen::Index r = 0; r < faces.rows(); ++r) {
      Points p;
      for (Eigen::Index c = 0; c < faces.cols(); ++c) {
        const double k = faces.elementAs<double>(r + c * faces.rows());
        if (!(k >= 1 && k <= double(vertices.rows()))) break;
        const Eigen::Index at = Eigen::Index(k) - 1;
        p.push_back(point(vertices.elementAs<double>(at), vertices.elementAs<double>(at + vertices.rows())));
      }
      if (p.empty()) continue;
      if (!open && inside(p)) return true;
      p.push_back(p.front());
      if (!plain(o, "edgecolor") && nearLine(p, limit)) return true;
    }
    return false;
  }
  // The box of a text without rotation.
  bool onText(const GraphicsObject& o) const {
    const std::vector<double> at = uiNumbers(o, "position");
    const std::string units = o.textOf("units");
    if (at.size() < 2 || (units != "data" && units != "normalized")) return false;
    const auto p =
        units == "data" ? point(at[0], at[1]) : std::make_pair(x.from + at[0] * x.size, y.from + at[1] * y.size);
    double w = 0, h = 0;
    const auto s = o.props.find("string");
    if (s == o.props.end() || s->second.value.isEmpty()) return false;
    uiTextSize(o, uiJoined(uiLines(s->second.value)), w, h);
    const std::string across = o.textOf("horizontalalignment"), up = o.textOf("verticalalignment");
    const double left = p.first - (across == "center" ? w / 2 : across == "right" ? w : 0);
    const double bottom = p.second - (up == "middle" ? h / 2 : up == "top" || up == "cap" ? h : 0);
    return px >= left && px <= left + w && py >= bottom && py <= bottom + h;
  }

  // The object in front, or null. The newest child is in front.
  GraphicsPtr find(const GraphicsObject& o) const {
    for (const GraphicsPtr& p : o.kids) {
      const std::string parts = p->textOf("pickableparts");
      if (parts == "none" || (p->textOf("visible") == "off" && parts != "all")) continue;
      if (const GraphicsPtr q = find(*p)) return q;
      if (hits(*p)) return p;
    }
    return nullptr;
  }
};

}  // namespace internal

namespace ui {

// The plot object at a point of the figure, in pixels from its lower left corner; the axes when there is none, and also
// for axes that are not seen from above.
inline ObjectPtr objectAt(const ObjectPtr& axes, double x, double y) {
  if (!internal::PlotPicker::fromAbove(*axes)) return axes;
  const ObjectPtr p = internal::PlotPicker(*axes, x, y).find(*axes);
  return p ? p : axes;
}

}  // namespace ui
}  // namespace EigenKleid

#endif  // EigenKleid_UiPick_H
