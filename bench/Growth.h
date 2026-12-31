// Decides from the measured times of a benchmark whether it scales worse than its expected class.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Growth_H
#define Eigenkleid_Growth_H

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>

namespace bench {

enum class Order { N, NLogN, NSquared, NCubed };

inline double work(Order o, double n) {
  switch (o) {
    case Order::N:
      return n;
    case Order::NLogN:
      return n * std::log2(n);
    case Order::NSquared:
      return n * n;
    default:
      return n * n * n;
  }
}

struct Growth {
  double factor = 1;  // time per unit of expected work: the largest size relative to the cheapest smaller one
  double limit = 0;
  bool measured = false;  // three sizes are necessary
  bool ok() const { return !measured || factor <= limit; }
};

// A cache that is too small raises the time per unit by a limited factor (about 4); a worse class raises it with N.
inline Growth growthOf(Order expected, const std::map<double, double>& timeBySize) {
  static constexpr double cacheLimit = 6;
  Growth g;
  if (timeBySize.size() < 3) return g;
  const auto last = std::prev(timeBySize.end());
  double cheapest = std::numeric_limits<double>::infinity();
  for (auto it = timeBySize.begin(); it != last; ++it)
    cheapest = std::min(cheapest, it->second / work(expected, it->first));
  g.factor = last->second / work(expected, last->first) / cheapest;
  // The square root of the size range is halfway between the expected class and one with a factor N more.
  g.limit = std::min(cacheLimit, std::sqrt(last->first / timeBySize.begin()->first));
  g.measured = true;
  return g;
}

}  // namespace bench

#endif  // Eigenkleid_Growth_H
