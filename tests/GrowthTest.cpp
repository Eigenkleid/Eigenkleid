// The rule that decides whether a benchmark scales worse than expected.
// SPDX-License-Identifier: MPL-2.0
#include "../bench/Growth.h"

#include <gtest/gtest.h>

#include <vector>

namespace {

using bench::growthOf;
using bench::Order;

// Times of the sizes lo, 2 lo, ... hi from a function of N.
template <typename F>
std::map<double, double> times(double lo, double hi, F f) {
  std::map<double, double> t;
  for (double n = lo; n <= hi; n *= 2) t[n] = f(n);
  return t;
}

TEST(Growth, AcceptsTheExpectedClass) {
  EXPECT_TRUE(growthOf(Order::N, times(1024, 1 << 20, [](double n) { return 5000 + 3 * n; })).ok());
  EXPECT_TRUE(growthOf(Order::NLogN, times(1024, 1 << 20, [](double n) { return n * std::log2(n); })).ok());
  EXPECT_TRUE(growthOf(Order::NCubed, times(32, 1024, [](double n) { return n * n * n + 90 * n * n; })).ok());
  EXPECT_TRUE(growthOf(Order::NSquared, times(1024, 1 << 18, [](double n) { return std::pow(n, 1.5); })).ok());
}

TEST(Growth, AcceptsTheLimitedRiseOfALargeMemory) {
  // Nanoseconds per N at 2^17 and 2^23, as measured on Linux with a cache of 16 MB.
  const double perN[][2] = {{29, 110}, {83, 332}, {35, 147}};
  for (const auto& p : perN) {
    const auto rise = [&](double n) {
      const double at = (std::log2(n) - 17) / 6;
      return n * (p[0] + (p[1] - p[0]) * std::min(1.0, std::max(0.0, at)));
    };
    const auto g = growthOf(Order::N, times(1024, 1 << 23, rise));
    EXPECT_TRUE(g.ok()) << g.factor;
    EXPECT_GT(g.factor, 3.5);
  }
}

TEST(Growth, FindsAWorseClass) {
  EXPECT_FALSE(growthOf(Order::N, times(1024, 1 << 18, [](double n) { return n * n; })).ok());
  EXPECT_FALSE(growthOf(Order::NLogN, times(1024, 1 << 18, [](double n) { return n * n; })).ok());
  EXPECT_FALSE(growthOf(Order::N, times(8, 64, [](double n) { return n * n; })).ok());
  EXPECT_FALSE(growthOf(Order::NSquared, times(32, 512, [](double n) { return n * n * n; })).ok());
  // A quadratic part that is as large as the linear part at an eighth of the range.
  EXPECT_FALSE(growthOf(Order::N, times(1024, 1 << 18, [](double n) { return n + n * n / (1 << 15); })).ok());
}

TEST(Growth, NeedsThreeSizes) {
  const auto g = growthOf(Order::N, {{1024, 1}, {2048, 100}});
  EXPECT_FALSE(g.measured);
  EXPECT_TRUE(g.ok());
}

}  // namespace
