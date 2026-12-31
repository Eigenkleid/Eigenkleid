// EigenKleid: the sum of numbers, rounded once, so that it does not depend on their order.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_ExactSum_H
#define EigenKleid_ExactSum_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace EigenKleid {
namespace internal {

// The double next to the exact sum of value(0), ..., value(n - 1); a tie goes to the even one. Infinities and NaN give
// the same result as a loop. When the sum of the magnitudes can overflow, digits below 2^-1010 are lost, the same ones
// for each order.
// Ref: Shewchuk, Discrete Comput. Geom. 18 (1997) 305, Theorems 7 and 10. https://doi.org/10.1007/pl00009321
class ExactSum {
 public:
  template <typename Value>
  static double of(size_t n, const Value& value) {
    double s = value(0), e = 0, largest = std::abs(s);
    bool exact = true;
    for (size_t k = 1; k < n; ++k) {
      const double x = value(k);
      double r, lost;
      largest = std::max(largest, std::abs(x));
      s = add(s, x, r);
      e = add(e, r, lost);
      exact &= lost == 0;
    }
    if (!std::isfinite(s) || !(largest <= std::numeric_limits<double>::max() / double(n))) {
      double special = 0;
      for (size_t k = 0; k < n; ++k)
        if (!std::isfinite(value(k))) special += value(k);
      if (std::isnan(special)) return std::numeric_limits<double>::quiet_NaN();
      if (special != 0) return special;
      return rounded(n, [&](size_t k) { return value(k) * 0x1p-64; }) * 0x1p64;
    }
    // s + e is the exact sum, so that this addition is its only rounding.
    if (exact) return e == 0 ? s : s + e;
    return rounded(n, value);
  }

 private:
  // a + b, and its rounding error.
  static double add(double a, double b, double& error) {
    const double s = a + b, v = s - a;
    error = (a - (s - v)) + (b - v);
    return s;
  }

  template <typename Value>
  static double rounded(size_t n, const Value& value) {
    std::vector<double> p;  // parts that do not overlap, the largest at the end; their sum is exact
    for (size_t k = 0; k < n; ++k) {
      double q = value(k), r;
      size_t kept = 0;
      for (size_t j = 0; j < p.size(); ++j) {
        q = add(q, p[j], r);
        if (r != 0) p[kept++] = r;
      }
      p.resize(kept);
      if (q != 0) p.push_back(q);
    }
    if (p.empty()) return 0;
    double s = p.back(), r = 0;
    p.pop_back();
    while (!p.empty() && r == 0) {
      s = add(s, p.back(), r);
      p.pop_back();
    }
    // The smaller parts matter only when r is half of the last digit of s.
    if (!p.empty() && (r > 0) == (p.back() > 0)) {
      const double twice = 2 * r, up = s + twice;
      if (up - s == twice) s = up;
    }
    return s;
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_ExactSum_H
