// EigenKleid: random numbers that are the same on every computer.
// SPDX-License-Identifier: MPL-2.0
//
// The C++ standard fixes the numbers of its generators, but not those of the distributions of <random>, of
// std::shuffle and of std::generate_canonical: each standard library has its own. These functions use the
// generator only.
#ifndef EigenKleid_Random_H
#define EigenKleid_Random_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace internal {
namespace rnd {

// The generator MT19937, with its state open to save and restore.
// Ref: Matsumoto & Nishimura, ACM Trans. Model. Comput. Simul. 8 (1998) 3. https://doi.org/10.1145/272991.272995
struct Twister {
  using result_type = uint32_t;
  static constexpr size_t N = 624, M = 397;
  std::array<uint32_t, N> words;
  size_t next = N;  // the position in words; N when all words are used

  explicit Twister(uint32_t s = 0) { seed(s); }
  static constexpr uint32_t min() { return 0; }
  static constexpr uint32_t max() { return 0xffffffffu; }
  // The seed 0 stands for 5489, the seed of the reference program when none is given.
  void seed(uint32_t s) {
    words[0] = s == 0 ? 5489u : s;
    for (size_t k = 1; k < N; ++k) words[k] = 1812433253u * (words[k - 1] ^ (words[k - 1] >> 30)) + uint32_t(k);
    next = N;
  }
  void seed(std::seed_seq& s) {
    s.generate(words.begin(), words.end());
    next = N;
  }
  uint32_t operator()() {
    if (next >= N) refill();
    uint32_t y = words[next++];
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    return y ^ (y >> 18);
  }
  // The state as numbers: the words and the position in them.
  std::vector<uint32_t> state() const {
    std::vector<uint32_t> s(words.begin(), words.end());
    s.push_back(uint32_t(next));
    return s;
  }
  // False when s is not a state.
  bool restore(const std::vector<double>& s) {
    if (s.size() != N + 1 || !(s.back() <= double(N))) return false;
    for (double x : s)
      if (!(x >= 0 && x < 4294967296.0 && x == std::floor(x))) return false;
    for (size_t k = 0; k < N; ++k) words[k] = uint32_t(s[k]);
    next = size_t(s.back());
    return true;
  }

 private:
  void refill() {
    const auto mix = [this](size_t k, size_t after, size_t from) {
      const uint32_t y = (words[k] & 0x80000000u) | (words[after] & 0x7fffffffu);
      words[k] = words[from] ^ (y >> 1) ^ ((0u - (y & 1u)) & 0x9908b0dfu);
    };
    for (size_t k = 0; k < N - M; ++k) mix(k, k + 1, k + M);
    for (size_t k = N - M; k < N - 1; ++k) mix(k, k + 1, k + M - N);
    mix(N - 1, 0, M - 1);
    next = 0;
  }
};

// Uniform in the open interval (0, 1) with 53 random bits from two words, as in the reference program.
inline double uniform(Twister& g) {
  while (true) {
    const uint32_t a = g() >> 5, b = g() >> 6;
    if (a != 0 || b != 0) return (a * 67108864.0 + b) / 9007199254740992.0;
  }
}

// Uniform in (0, 1) in single precision: the centers of 2^23 equal parts.
inline float uniformSingle(Twister& g) { return (float(g() >> 9) + 0.5f) / 8388608.0f; }

// Uniform integer from 0 to n - 1, for 0 < n < 2^53. The product is below n also after rounding.
inline uint64_t below(uint64_t n, Twister& g) { return uint64_t(uniform(g) * double(n)); }

// Uniform in the open interval (0, 1): the centers of 2^52 equal parts.
template <typename Generator>
double uniform(Generator& g) {
  return (double(static_cast<uint64_t>(g()) >> 12) + 0.5) * 0x1p-52;
}

// The high half of the product a * b; low receives the low half.
inline uint64_t multiplyHigh(uint64_t a, uint64_t b, uint64_t& low) {
  const uint64_t mask = 0xFFFFFFFF, a0 = a & mask, a1 = a >> 32, b0 = b & mask, b1 = b >> 32;
  const uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0;
  const uint64_t middle = (p00 >> 32) + (p01 & mask) + (p10 & mask);
  low = a * b;
  return a1 * b1 + (p01 >> 32) + (p10 >> 32) + (middle >> 32);
}

// Uniform integer from 0 to n - 1, for n > 0. Ref: Lemire, ACM Trans. Model. Comput. Simul. 29 (2019) 3, Alg. 5.
// https://doi.org/10.1145/3230636
template <typename Generator>
uint64_t below(uint64_t n, Generator& g) {
  uint64_t low, x = multiplyHigh(g(), n, low);
  if (low < n)
    for (const uint64_t excess = (0 - n) % n; low < excess;) x = multiplyHigh(g(), n, low);
  return x;
}

// Uniform integer from lo to hi; the length of the range must be below 2^63.
template <typename Generator>
int64_t integer(int64_t lo, int64_t hi, Generator& g) {
  return lo + int64_t(below(uint64_t(hi) - uint64_t(lo) + 1, g));
}

// Normal numbers with mean 0 and variance 1, by the polar method.
// Ref: Marsaglia & Bray, SIAM Rev. 6 (1964) 260. https://doi.org/10.1137/1006063
class Normal {
 public:
  template <typename Generator>
  double operator()(Generator& g) {
    if (m_full) {
      m_full = false;
      return m_spare;
    }
    double u, v, s;
    do {
      u = 2 * uniform(g) - 1;
      v = 2 * uniform(g) - 1;
      s = u * u + v * v;
    } while (s >= 1);
    const double f = std::sqrt(-2 * std::log(s) / s);
    m_spare = u * f;
    m_full = true;
    return v * f;
  }

 private:
  double m_spare = 0;
  bool m_full = false;
};

template <typename T, typename Generator>
void shuffle(std::vector<T>& v, Generator& g) {
  for (size_t k = v.size(); k > 1; --k) std::swap(v[k - 1], v[size_t(below(k, g))]);
}

}  // namespace rnd
}  // namespace internal
}  // namespace EigenKleid

#endif
