// EigenKleid: discrete Fourier transforms of several lines at the same time.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Fourier_H
#define EigenKleid_Fourier_H

#include <Eigen/Core>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <complex>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace internal {

// exp(2 pi i k / n) from an angle of at most pi / 4.
inline std::complex<double> unitRoot(Eigen::Index k, Eigen::Index n) {
  const Eigen::Index octant = 8 * k / n;
  const Eigen::Index q = (octant + 1) / 2;  // nearest quarter
  const double t = 1.57079632679489661923 * (double(4 * k - q * n) / double(n));
  const double c = std::cos(t), s = std::sin(t);
  if (q % 4 == 0) return {c, s};
  if (q % 4 == 1) return {-s, c};
  if (q % 4 == 2) return {-c, -s};
  return {s, -c};
}

// One packet of doubles. A product and a sum are one fused operation where the processor has it.
struct DoublePacket {
  using V = DoublePacket;
  using Packet = Eigen::internal::packet_traits<double>::type;
  static constexpr int size = Eigen::internal::packet_traits<double>::size;
  Packet p;

  static V load(const double* x) {
    V v;
    std::memcpy(&v.p, x, sizeof(Packet));
    return v;
  }
  static V constant(double x) {
    double a[size];
    std::fill(a, a + size, x);
    return load(a);
  }
  void store(double* x) const { Eigen::internal::pstoreu(x, p); }
  V operator+(V o) const { return {Eigen::internal::padd(p, o.p)}; }
  V operator-(V o) const { return {Eigen::internal::psub(p, o.p)}; }
  V operator*(V o) const { return {Eigen::internal::pmul(p, o.p)}; }
  V& operator+=(V o) { return *this = *this + o; }
  // this * a + b and this * a - b
  V timesPlus(V a, V b) const { return {Eigen::internal::pmadd(p, a.p, b.p)}; }
  V timesMinus(V a, V b) const { return {Eigen::internal::pmsub(p, a.p, b.p)}; }
};

// Forward transform of a length without prime factors above 200. Element k of line b is at [b + lanes * k] of the
// arrays of real and imaginary parts. Each line gets the same operations for any number of lanes. Ref: Temperton, J.
// Comput. Phys. 52 (1983) 1. https://doi.org/10.1016/0021-9991(83)90013-X Odd factors use the symmetry of the sums.
// Ref: Singleton, IEEE Trans. Audio Electroacoust. 17 (1969) 93. https://doi.org/10.1109/TAU.1969.1162042
class SelfSortingFft {
 public:
  using Index = Eigen::Index;
  using V = DoublePacket;
  static constexpr Index packetSize = V::size;

  static bool supports(Index n) {
    for (Index p = 2; p <= largestFactor; ++p)
      while (n % p == 0) n /= p;
    return n == 1;
  }

  explicit SelfSortingFft(Index n) : m_size(n), m_cos(static_cast<size_t>(n)), m_sin(static_cast<size_t>(n)) {
    for (Index k = 0; k < n; ++k) {
      const std::complex<double> w = std::conj(unitRoot(k, n));
      m_cos[size_t(k)] = w.real();
      m_sin[size_t(k)] = w.imag();
    }
    for (Index p : {4, 2})
      for (; n % p == 0; n /= p) m_radices.push_back(p);
    for (Index p = 3; n > 1; p += 2)
      for (; n % p == 0; n /= p) m_radices.push_back(p);
  }

  Index size() const { return m_size; }

  // Transforms (xr, xi) with the work space (yr, yi), and swaps the pointers so that the result is in (xr, xi). The
  // number of lanes is a multiple of packetSize.
  void run(double*& xr, double*& xi, double*& yr, double*& yi, Index lanes) const {
    Index n = m_size;
    for (Index p : m_radices) {
      switch (p) {
        case 2:
          pass<2>(xr, xi, yr, yi, n, lanes);
          break;
        case 3:
          pass<3>(xr, xi, yr, yi, n, lanes);
          break;
        case 4:
          pass<4>(xr, xi, yr, yi, n, lanes);
          break;
        case 5:
          pass<5>(xr, xi, yr, yi, n, lanes);
          break;
        case 7:
          pass<7>(xr, xi, yr, yi, n, lanes);
          break;
        case 11:
          pass<11>(xr, xi, yr, yi, n, lanes);
          break;
        case 13:
          pass<13>(xr, xi, yr, yi, n, lanes);
          break;
        default:
          passPrime(p, xr, xi, yr, yi, n, lanes);
      }
      std::swap(xr, yr);
      std::swap(xi, yi);
      n /= p;
      lanes *= p;
    }
  }

 private:
  static constexpr Index largestFactor = 200;
  Index m_size;
  std::vector<double> m_cos, m_sin;  // the real and imaginary parts of the roots of unity
  std::vector<Index> m_radices;

  static void rotate(V& r, V& i, V c, V s) {
    const V x = r.timesMinus(c, i * s);
    i = r.timesPlus(s, i * c);
    r = x;
  }

  // One factor R of the current length n, for s independent sequences.
  template <int R>
  void pass(const double* xr, const double* xi, double* yr, double* yi, Index n, Index s) const {
    constexpr int half = (R - 1) / 2;
    const Index m = n / R, step = m_size / n;
    V c[half + 1][half + 1], d[half + 1][half + 1];  // cosines and sines of the angles of an odd factor
    if constexpr (R % 2 == 1)
      for (int j = 1; j <= half; ++j)
        for (int k = 1; k <= half; ++k) {
          const size_t at = size_t(j * k % R * (m_size / R));
          c[j][k] = V::constant(R == 3 ? -0.5 : m_cos[at]);
          d[j][k] = V::constant(m_sin[at]);
        }
    for (Index q = 0; q < m; ++q) {
      V wr[R], wi[R];
      for (int k = 1; k < R; ++k) {
        wr[k] = V::constant(m_cos[size_t(q * k * step)]);
        wi[k] = V::constant(m_sin[size_t(q * k * step)]);
      }
      for (Index t = 0; t < s; t += packetSize) {
        V ar[R], ai[R], br[R], bi[R];
        for (int j = 0; j < R; ++j) {
          ar[j] = V::load(xr + t + s * (q + m * j));
          ai[j] = V::load(xi + t + s * (q + m * j));
        }
        if constexpr (R == 2) {
          br[0] = ar[0] + ar[1], bi[0] = ai[0] + ai[1];
          br[1] = ar[0] - ar[1], bi[1] = ai[0] - ai[1];
        } else if constexpr (R == 4) {
          const V er = ar[0] + ar[2], ei = ai[0] + ai[2], fr = ar[0] - ar[2], fi = ai[0] - ai[2];
          const V gr = ar[1] + ar[3], gi = ai[1] + ai[3], hr = ar[1] - ar[3], hi = ai[1] - ai[3];
          br[0] = er + gr, bi[0] = ei + gi;
          br[1] = fr + hi, bi[1] = fi - hr;
          br[2] = er - gr, bi[2] = ei - gi;
          br[3] = fr - hi, bi[3] = fi + hr;
        } else {
          br[0] = ar[0], bi[0] = ai[0];
          V pr[half + 1], pi[half + 1], mr[half + 1], mi[half + 1];
          for (int j = 1; j <= half; ++j) {
            pr[j] = ar[j] + ar[R - j], pi[j] = ai[j] + ai[R - j];
            mr[j] = ar[j] - ar[R - j], mi[j] = ai[j] - ai[R - j];
            br[0] = br[0] + pr[j], bi[0] = bi[0] + pi[j];
          }
          for (int k = 1; k <= half; ++k) {
            V er = pr[1].timesPlus(c[1][k], ar[0]), ei = pi[1].timesPlus(c[1][k], ai[0]);
            V fr = mr[1] * d[1][k], fi = mi[1] * d[1][k];
            for (int j = 2; j <= half; ++j) {
              er = pr[j].timesPlus(c[j][k], er), ei = pi[j].timesPlus(c[j][k], ei);
              fr = mr[j].timesPlus(d[j][k], fr), fi = mi[j].timesPlus(d[j][k], fi);
            }
            br[k] = er - fi, bi[k] = ei + fr;
            br[R - k] = er + fi, bi[R - k] = ei - fr;
          }
        }
        double *zr = yr + t + s * R * q, *zi = yi + t + s * R * q;
        br[0].store(zr);
        bi[0].store(zi);
        for (int k = 1; k < R; ++k) {
          if (q > 0) rotate(br[k], bi[k], wr[k], wi[k]);
          br[k].store(zr + s * k);
          bi[k].store(zi + s * k);
        }
      }
    }
  }

  // The same for an odd factor p that is known at run time.
  void passPrime(Index p, const double* xr, const double* xi, double* yr, double* yi, Index n, Index s) const {
    const Index half = (p - 1) / 2, m = n / p, step = m_size / n;
    V c[largestFactor], d[largestFactor], pr[largestFactor / 2], pi[largestFactor / 2], mr[largestFactor / 2],
        mi[largestFactor / 2];
    for (Index k = 0; k < p; ++k) {
      c[k] = V::constant(m_cos[size_t(k * (m_size / p))]);
      d[k] = V::constant(m_sin[size_t(k * (m_size / p))]);
    }
    for (Index q = 0; q < m; ++q) {
      const auto put = [&](Index t, Index k, V r, V i) {
        if (q > 0) rotate(r, i, V::constant(m_cos[size_t(q * k * step)]), V::constant(m_sin[size_t(q * k * step)]));
        r.store(yr + t + s * (p * q + k));
        i.store(yi + t + s * (p * q + k));
      };
      for (Index t = 0; t < s; t += packetSize) {
        const V r0 = V::load(xr + t + s * q), i0 = V::load(xi + t + s * q);
        for (Index j = 0; j < half; ++j) {
          const Index a = t + s * (q + m * (j + 1)), b = t + s * (q + m * (p - 1 - j));
          const V ar = V::load(xr + a), ai = V::load(xi + a), br = V::load(xr + b), bi = V::load(xi + b);
          pr[j] = ar + br, pi[j] = ai + bi, mr[j] = ar - br, mi[j] = ai - bi;
        }
        for (Index k = 0; k <= half; ++k) {
          // Sums of blocks have smaller rounding errors than one long sum.
          constexpr Index block = 4, parts = 4;
          const V zero = V::constant(0);
          V er = zero, ei = zero, fr = zero, fi = zero;
          for (Index j = 0, at = k; j < half;) {
            V e[parts][4] = {
                {zero, zero, zero, zero}, {zero, zero, zero, zero}, {zero, zero, zero, zero}, {zero, zero, zero, zero}};
            for (Index l = 0; l < block && j < half; ++l)
              for (Index h = 0; h < parts && j < half; ++h, ++j) {
                e[h][0] = pr[j].timesPlus(c[at], e[h][0]);
                e[h][1] = pi[j].timesPlus(c[at], e[h][1]);
                e[h][2] = mr[j].timesPlus(d[at], e[h][2]);
                e[h][3] = mi[j].timesPlus(d[at], e[h][3]);
                if ((at += k) >= p) at -= p;
              }
            er += (e[0][0] + e[1][0]) + (e[2][0] + e[3][0]);
            ei += (e[0][1] + e[1][1]) + (e[2][1] + e[3][1]);
            fr += (e[0][2] + e[1][2]) + (e[2][2] + e[3][2]);
            fi += (e[0][3] + e[1][3]) + (e[2][3] + e[3][3]);
          }
          er += r0;
          ei += i0;
          put(t, k, er - fi, ei + fr);
          if (k > 0) put(t, p - k, er + fi, ei - fr);
        }
      }
    }
  }
};

// Forward transform of a short length, for several lines stored as in SelfSortingFft; lengths with a large prime factor
// use the chirp transform. An exchange of the real and imaginary parts before and after gives the inverse transform.
// Ref: Bluestein, IEEE Trans. Audio Electroacoust. 18 (1970) 451. https://doi.org/10.1109/tau.1970.1162132
class FourierPlan {
 public:
  using Index = Eigen::Index;
  using Cx = std::complex<double>;

  // The plan of a length, or null when the lines are too long. Each thread keeps its plans.
  static std::shared_ptr<const FourierPlan> get(Index n) {
    static thread_local std::map<Index, std::shared_ptr<const FourierPlan>> plans;
    const auto it = plans.find(n);
    if (it != plans.end()) return it->second;
    const Index size =
        n > longest || SelfSortingFft::supports(n) ? n : Index(std::exp2(std::ceil(std::log2(double(2 * n - 1)))));
    if (size > longest) return nullptr;
    if (plans.size() >= 64) plans.clear();
    return plans[n] = std::make_shared<const FourierPlan>(n, size);
  }

  FourierPlan(Index n, Index size) : m_length(n), m_fft(size) {
    if (size == n) return;
    for (Index k = 0; k < n; ++k) m_chirp.push_back(std::conj(unitRoot(k * k % (2 * n), 2 * n)));
    constexpr Index lanes = SelfSortingFft::packetSize;
    std::vector<double> work(size_t(4 * lanes * size));
    double *xr = work.data(), *xi = xr + lanes * size, *yr = xi + lanes * size, *yi = yr + lanes * size;
    for (Index k = 0; k < n; ++k)
      for (Index at : {k, (size - k) % size}) {
        xr[lanes * at] = m_chirp[size_t(k)].real();
        xi[lanes * at] = -m_chirp[size_t(k)].imag();
      }
    m_fft.run(xr, xi, yr, yi, lanes);
    for (Index k = 0; k < size; ++k) m_filter.push_back(Cx(xr[lanes * k], xi[lanes * k]) / double(size));
  }

  // The number of elements of each line in the arrays of run.
  Index size() const { return m_fft.size(); }

  // As SelfSortingFft::run.
  void run(double*& xr, double*& xi, double*& yr, double*& yi, Index lanes) const {
    if (m_chirp.empty()) return m_fft.run(xr, xi, yr, yi, lanes);
    multiply(m_chirp, xr, xi, lanes);
    std::fill(xr + m_length * lanes, xr + size() * lanes, 0.0);
    std::fill(xi + m_length * lanes, xi + size() * lanes, 0.0);
    m_fft.run(xr, xi, yr, yi, lanes);
    multiply(m_filter, xr, xi, lanes);
    m_fft.run(xi, xr, yi, yr, lanes);
    multiply(m_chirp, xr, xi, lanes);
  }

 private:
  static constexpr Index longest = 4096;
  Index m_length;
  SelfSortingFft m_fft;
  std::vector<Cx> m_chirp, m_filter;

  static void multiply(const std::vector<Cx>& w, double* xr, double* xi, Index lanes) {
    using V = DoublePacket;
    for (const Cx& z : w) {
      const V c = V::constant(z.real()), s = V::constant(z.imag());
      for (Index b = 0; b < lanes; b += V::size, xr += V::size, xi += V::size) {
        const V r = V::load(xr), i = V::load(xi);
        r.timesMinus(c, i * s).store(xr);
        r.timesPlus(s, i * c).store(xi);
      }
    }
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_Fourier_H
