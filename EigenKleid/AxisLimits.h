// EigenKleid: rounded limits and ticks of an axis. A host program can use these functions for limits of its own.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_AxisLimits_H
#define EigenKleid_AxisLimits_H

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace ui {

// A step of 1, 2 or 5 times a power of ten that divides the range into about this many parts. The borders between the
// steps are the geometric means of neighbors, so 5 gives 4 to 8 parts. GNU Octave 11.3 shows the same steps.
inline double tickStep(double range, double parts = 5) {
  const double raw = range / parts, p = std::pow(10, std::floor(std::log10(raw))), f = raw / p;
  return p * (f <= std::sqrt(2.0) ? 1 : f <= std::sqrt(10.0) ? 2 : f <= std::sqrt(50.0) ? 5 : 10);
}

namespace detail {
// The multiple k of a step, without the rounding error of 3 * 0.1.
inline double multiple(double k, double step) {
  return k == 0 ? 0 : step < 1 ? k / std::round(1 / step) : k * std::round(step);
}
inline double multipleBelow(double x, double step) {
  const double q = x / step;
  return std::floor(q + std::max(1e-9, 4e-16 * std::abs(q)));
}
inline double multipleAbove(double x, double step) { return -multipleBelow(-x, step); }
}  // namespace detail

// The limits for data from lo to hi: outward to the next tick, on a logarithmic axis to the next power of ten. Equal
// values get 10% on each side.
inline std::pair<double, double> roundedLimits(double lo, double hi, bool logScale = false) {
  if (logScale) {
    double a = detail::multipleBelow(std::log10(lo), 1), b = detail::multipleAbove(std::log10(hi), 1);
    if (a == b) --a, ++b;
    return {std::pow(10, a), std::pow(10, b)};
  }
  if (lo == hi) {
    const double d = lo == 0 ? 1 : std::abs(lo) / 10;
    lo -= d;
    hi += d;
  }
  const std::pair<double, double> data{lo, hi};
  double before = 0;
  for (int k = 0; k < 10; ++k) {  // the rounded limits can need a larger step
    const double step = tickStep(hi - lo);
    if (!(step > 0) || !std::isfinite(step)) return data;
    if (step == before) break;
    lo = detail::multiple(detail::multipleBelow(lo, step), step);
    hi = detail::multiple(detail::multipleAbove(hi, step), step);
    before = step;
  }
  return lo < hi ? std::make_pair(lo, hi) : data;
}

// The ticks inside the given limits, which need not be rounded. The size of the picture tells how many parts fit; 5 is
// what a program sees.
inline std::vector<double> axisTicks(double lo, double hi, bool logScale = false, double parts = 5) {
  std::vector<double> v;
  if (!std::isfinite(lo) || !std::isfinite(hi) || !(lo < hi) || !(parts > 0)) return v;
  if (logScale && lo > 0) {
    const double a = detail::multipleAbove(std::log10(lo), 1), b = detail::multipleBelow(std::log10(hi), 1);
    const double each = std::max(1.0, std::ceil((b - a + 1) / (4 * parts)));  // decades from one tick to the next
    for (double k = a; k <= b; k += each) v.push_back(std::pow(10, k));
    if (v.size() > 1) return v;
    v.clear();  // less than one decade: the ticks of a linear axis
  }
  const double step = tickStep(hi - lo, parts);
  if (!(step > 0) || !std::isfinite(step)) return v;
  const double last = detail::multipleBelow(hi, step);
  for (double k = detail::multipleAbove(lo, step); k <= last && v.size() < 1000; ++k)
    v.push_back(detail::multiple(k, step));
  return v;
}

}  // namespace ui
}  // namespace EigenKleid

#endif  // EigenKleid_AxisLimits_H
