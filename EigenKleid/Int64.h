// EigenKleid: exact, saturating arithmetic and comparison of int64 and uint64 values, also with double operands.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Int64_H
#define EigenKleid_Int64_H

#include "Array.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <type_traits>
#include <vector>

namespace EigenKleid {
namespace internal {

inline bool is64BitClass(ClassId c) { return c == ClassId::Int64 || c == ClassId::UInt64; }

template <typename T>
using is_int64 = std::integral_constant<bool, std::is_same<T, int64_t>::value || std::is_same<T, uint64_t>::value>;

// Sign and magnitude of a whole number; over is set when the magnitude is 2^64 or more.
struct Magnitude {
  uint64_t value = 0;
  bool negative = false;
  bool over = false;
};

template <typename T>
Magnitude magnitudeOf(T x) {
  static_assert(is_int64<T>::value, "a 64-bit integer type is necessary");
  return x < T(0) ? Magnitude{uint64_t(0) - uint64_t(x), true, false} : Magnitude{uint64_t(x), false, false};
}

template <typename R>
R saturate(const Magnitude& m) {
  const uint64_t max = uint64_t(std::numeric_limits<R>::max());
  if (!m.negative) return m.over || m.value > max ? std::numeric_limits<R>::max() : R(m.value);
  if (!std::is_signed<R>::value) return R(0);
  return m.over || m.value > max ? std::numeric_limits<R>::min() : R(uint64_t(0) - m.value);
}

// A finite double d as mantissa * 2^exponent, with an odd mantissa unless d is 0.
struct Binary {
  uint64_t mantissa = 0;
  int exponent = 0;
  explicit Binary(double d) {
    if (d == 0) return;
    mantissa = uint64_t(std::ldexp(std::frexp(std::abs(d), &exponent), 53));
    exponent -= 53;
    for (int s = 32; s; s /= 2)
      if (!(mantissa & ((uint64_t(1) << s) - 1))) {
        mantissa >>= s;
        exponent += s;
      }
  }
};

// a * b * 2^e, rounded half away from zero.
inline Magnitude scaledProduct(uint64_t a, uint64_t b, int e, bool negative) {
  const uint64_t low = 0xffffffffu, p = (a & low) * (b & low), q = (a >> 32) * (b & low), r = (a & low) * (b >> 32);
  const uint64_t mid = (p >> 32) + (q & low) + (r & low);
  uint64_t lo = (mid << 32) | (p & low), hi = (a >> 32) * (b >> 32) + (q >> 32) + (r >> 32) + (mid >> 32);
  if (!hi && !lo) return {0, negative, false};
  if (e >= 0) return {e < 64 ? lo << e : 0, negative, hi || e >= 64 || (e && lo >> (64 - e))};
  int s = -e - 1;  // keeps one bit for the rounding
  if (s >= 128) return {0, negative, false};
  if (s >= 64) {
    lo = hi;
    hi = 0;
    s -= 64;
  }
  if (s) {
    lo = (lo >> s) | (hi << (64 - s));
    hi >>= s;
  }
  const bool up = lo & 1;
  lo = (lo >> 1) | (hi << 63);
  hi >>= 1;
  return {lo + up, negative, hi || (up && lo == ~uint64_t(0))};
}

// n / d * 2^e for d > 0, rounded half away from zero.
inline Magnitude scaledQuotient(uint64_t n, uint64_t d, int e, bool negative) {
  if (e < 0) {
    const uint64_t twice = e >= -64 ? (n >> (-e - 1)) / d : 0;
    return {(twice >> 1) + (twice & 1), negative, false};
  }
  uint64_t q = n / d, r = n % d;
  int free = 0;  // leading zero bits of d
  for (int s = 32; s; s /= 2)
    if (!((d << free) >> (64 - s))) free += s;
  while (e && (q || r)) {
    const int s = std::max(1, std::min(e, free));
    if (q >> (64 - s)) return {0, negative, true};
    if (free) {
      r <<= s;
      q = (q << s) | (r / d);
      r %= d;
    } else {
      const bool carry = r >= d - r;
      r = carry ? r - (d - r) : r + r;
      q = 2 * q + carry;
    }
    e -= s;
  }
  const bool up = r >= d - r;
  return {q + up, negative, up && q == ~uint64_t(0)};
}

// Operations with result class R. One operand has type R, and the other one has type R or double.
template <typename R>
struct Exact {
  static_assert(is_int64<R>::value, "a 64-bit integer type is necessary");

  static R limit(bool negative) { return saturate<R>({0, negative, true}); }

  static R add(R x, R y) { return saturate<R>(sum(magnitudeOf(x), magnitudeOf(y))); }
  static R sub(R x, R y) { return saturate<R>(sum(magnitudeOf(x), negated(magnitudeOf(y)))); }
  // A double operand is rounded first, as in GNU Octave.
  static R add(R x, double y) { return sumWithDouble(magnitudeOf(x), y); }
  static R add(double x, R y) { return add(y, x); }
  static R sub(R x, double y) { return sumWithDouble(magnitudeOf(x), -y); }
  static R sub(double x, R y) { return sumWithDouble(negated(magnitudeOf(y)), x); }

  static R mul(R x, R y) {
    const Magnitude a = magnitudeOf(x), b = magnitudeOf(y);
    return saturate<R>(scaledProduct(a.value, b.value, 0, a.negative != b.negative));
  }
  static R mul(R x, double y) {
    if (std::isnan(y) || x == 0) return 0;
    const Magnitude a = magnitudeOf(x);
    const bool negative = a.negative != std::signbit(y);
    if (std::isinf(y)) return limit(negative);
    const Binary b(y);
    return saturate<R>(scaledProduct(a.value, b.mantissa, b.exponent, negative));
  }
  static R mul(double x, R y) { return mul(y, x); }

  static R div(R x, R y) {
    if (y == 0) return x == 0 ? R(0) : limit(x < R(0));
    const Magnitude a = magnitudeOf(x), b = magnitudeOf(y);
    return saturate<R>(scaledQuotient(a.value, b.value, 0, a.negative != b.negative));
  }
  static R div(R x, double y) {
    if (std::isnan(y) || std::isinf(y) || x == 0) return 0;
    const Magnitude a = magnitudeOf(x);
    const bool negative = a.negative != std::signbit(y);
    if (y == 0) return limit(negative);
    const Binary b(y);
    return saturate<R>(scaledQuotient(a.value, b.mantissa, -b.exponent, negative));
  }
  static R div(double x, R y) {
    if (std::isnan(x) || x == 0) return 0;
    const Magnitude b = magnitudeOf(y);
    const bool negative = b.negative != std::signbit(x);
    if (std::isinf(x) || y == 0) return limit(negative);
    const Binary a(x);
    return saturate<R>(scaledQuotient(a.mantissa, b.value, a.exponent, negative));
  }

  // Powers with a whole exponent are exact, and x^y with y < 0 is cut to a whole number; the others use double.
  static R pow(R x, R y) {
    if (y < R(0)) return x == R(1) || (x == R(-1) && !(y & 1)) ? R(1) : x == R(-1) ? x : R(0);
    const Magnitude a = magnitudeOf(x);
    Magnitude r{1, a.negative && (y & 1), false}, base{a.value, false, false};
    for (uint64_t k = uint64_t(y); k; k >>= 1) {
      if (k & 1) r = times(r, base);
      base = times(base, base);
    }
    return saturate<R>(r);
  }
  static R pow(R x, double y) {
    if (y >= 0 && y < 9223372036854775808.0 && y == std::floor(y)) return pow(x, R(y));
    return roundSaturate<R>(std::pow(double(x), y));
  }
  static R pow(double x, R y) { return roundSaturate<R>(std::pow(x, double(y))); }

  // Whole quotient with the rounding 'f' (fix), 'r' (round), 'c' (ceil) or 'd' (floor).
  static R idivide(R x, R y, char mode) {
    const Magnitude a = magnitudeOf(x), b = magnitudeOf(y);
    if (y == 0 || mode == 'r' || a.value % b.value == 0) return div(x, y);
    const bool negative = a.negative != b.negative;
    return saturate<R>({a.value / b.value + (mode == (negative ? 'd' : 'c')), negative, false});
  }

  // Remainder with the sign of x, and modulus with the sign of y.
  static R rem(R x, R y) {
    if (y == 0) return 0;
    const Magnitude a = magnitudeOf(x), b = magnitudeOf(y);
    return saturate<R>({a.value % b.value, a.negative, false});
  }
  static R mod(R x, R y) {
    if (y == 0) return x;
    const R r = rem(x, y);
    return r != 0 && ((r < R(0)) != (y < R(0))) ? R(r + y) : r;
  }

 private:
  static Magnitude negated(Magnitude m) {
    m.negative = !m.negative;
    return m;
  }
  static Magnitude sum(const Magnitude& a, const Magnitude& b) {
    if (a.negative == b.negative) return {a.value + b.value, a.negative, a.value + b.value < a.value};
    return a.value >= b.value ? Magnitude{a.value - b.value, a.negative, false}
                              : Magnitude{b.value - a.value, b.negative, false};
  }
  static R sumWithDouble(const Magnitude& a, double y) {
    if (std::isnan(y)) return saturate<R>(a);
    const double m = std::round(std::abs(y)), two64 = 18446744073709551616.0;
    const bool negative = std::signbit(y);
    if (m < two64) return saturate<R>(sum(a, {uint64_t(m), negative, false}));
    if (a.negative == negative || a.value == 0 || m - two64 >= two64) return limit(negative);
    // m - a.value = (m - 2^64) + (2^64 - a.value)
    const uint64_t rest = uint64_t(m - two64), v = rest + (uint64_t(0) - a.value);
    return saturate<R>({v, negative, v < rest});
  }
  static Magnitude times(const Magnitude& a, const Magnitude& b) {
    if ((a.value == 0 && !a.over) || (b.value == 0 && !b.over)) return {0, a.negative, false};
    if (a.over || b.over) return {0, a.negative, true};
    return scaledProduct(a.value, b.value, 0, a.negative);
  }
};

// Order of two exact values: -1, 0 or 1, and 2 when one of them is NaN.
template <typename A, typename B>
int order(A x, B y) {
  if constexpr (std::is_same<A, B>::value) {
    return x < y ? -1 : x > y ? 1 : x == y ? 0 : 2;
  } else if constexpr (std::is_same<A, double>::value) {
    const int o = order(y, x);
    return o == 2 ? 2 : -o;
  } else if constexpr (std::is_same<B, double>::value) {
    if (std::isnan(y)) return 2;
    const double f = std::floor(y), end = std::is_signed<A>::value ? 9223372036854775808.0 : 18446744073709551616.0;
    if (f >= end) return -1;
    if (f < double(std::numeric_limits<A>::min())) return 1;
    const int o = order(x, A(f));
    return o == 0 && f < y ? -1 : o;
  } else if constexpr (std::is_signed<A>::value) {
    return x < 0 ? -1 : order(uint64_t(x), y);
  } else {
    return y < 0 ? 1 : order(x, uint64_t(y));
  }
}

// Calls f(v) with the elements of a real array: int64_t, uint64_t, or double for the other classes.
template <typename F>
auto withExactVector(const Array& a, F&& f) {
  if (a.is(ClassId::Int64)) return f(a.data<int64_t>());
  if (a.is(ClassId::UInt64)) return f(a.data<uint64_t>());
  return f(a.convertedTo<double>());
}

// Numbers with the same order and equality as the elements of a real array, also above 2^53.
inline std::vector<double> orderKeys(const Array& a) {
  std::vector<double> keys = a.convertedTo<double>();
  if (!is64BitClass(a.classId()) ||
      std::all_of(keys.begin(), keys.end(), [](double d) { return std::abs(d) < 9007199254740992.0; }))
    return keys;
  return withExactVector(a, [&](const auto& v) {
    auto s = v;
    std::sort(s.begin(), s.end());
    s.erase(std::unique(s.begin(), s.end()), s.end());
    for (size_t k = 0; k < v.size(); ++k) keys[k] = double(std::lower_bound(s.begin(), s.end(), v[k]) - s.begin());
    return keys;
  });
}

// a * a + b * b without rounding, in three limbs of 64 bits from the top down.
inline std::array<uint64_t, 3> sumOfSquares(uint64_t a, uint64_t b) {
  std::array<uint64_t, 3> sum{};
  for (uint64_t v : {a, b}) {
    const uint64_t lo = v & 0xFFFFFFFFu, hi = v >> 32, mid = lo * hi;  // v^2 = hi^2 2^64 + mid 2^33 + lo^2
    const uint64_t low = lo * lo + (mid << 33), high = hi * hi + (mid >> 31) + (low < (mid << 33));
    sum[2] += low;
    const uint64_t carry = sum[2] < low;
    sum[1] += carry;
    sum[0] += sum[1] < carry;
    sum[1] += high;
    sum[0] += sum[1] < high;
  }
  return sum;
}

// The ranks of complex integers by their size, then by their angle in (-pi, pi], from exact sizes.
inline std::vector<double> complexIntegerRanks(const Array& a) {
  return a.visitComplexInteger([&](auto tag) {
    const auto& v = a.data<decltype(tag)>();
    struct Key {
      std::array<uint64_t, 3> size;
      long double angle;
      bool operator<(const Key& o) const { return size != o.size ? size < o.size : angle < o.angle; }
    };
    const auto size = [](auto x) { return x < 0 ? uint64_t(0) - uint64_t(x) : uint64_t(x); };
    std::vector<Key> keys;
    for (const auto& z : v)
      keys.push_back({sumOfSquares(size(z.re), size(z.im)),
                      std::atan2(static_cast<long double>(z.im), static_cast<long double>(z.re))});
    std::vector<size_t> order(keys.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::sort(order.begin(), order.end(), [&](size_t p, size_t q) { return keys[p] < keys[q]; });
    std::vector<double> ranks(keys.size());
    for (size_t k = 1; k < order.size(); ++k)
      ranks[order[k]] = ranks[order[k - 1]] + (keys[order[k - 1]] < keys[order[k]]);
    return ranks;
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_Int64_H
