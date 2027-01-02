// Eigenkleid: matrix functions (expm, logm, sqrtm, schur), discrete Fourier transforms and special functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryMatrix_H
#define Eigenkleid_LibraryMatrix_H

#include <Eigen/Eigenvalues>
#include <memory>
#include <numeric>
#include <unsupported/Eigen/FFT>
#include <unsupported/Eigen/MatrixFunctions>

#include "Fourier.h"

namespace Eigenkleid {
namespace internal {

template <typename Config>
struct MatrixFns {
  using Index = Eigen::Index;
  using Cx = std::complex<double>;
  using O = Ops<Config>;
  template <typename T>
  using Mat = Eigen::Matrix<T, Eigen::Dynamic, Eigen::Dynamic>;

  static void requireSquare(const Array& a, const char* name) {
    if (!isFloatClass(a.classId()) && !a.is(ClassId::Logical))
      raise(std::string(name) + ": input must be single or double", "Eigenkleid:" + std::string(name) + ":inputType");
    if (a.ndims() != 2 || a.rows() != a.cols())
      raise(std::string(name) + ": input must be a square matrix",
            "Eigenkleid:" + std::string(name) + ":inputMustBeSquare");
  }
  template <typename T>
  static Mat<T> matrixOf(const Array& a) {
    std::vector<T> v = a.convertedTo<T>();
    return Eigen::Map<const Mat<T>>(v.data(), a.rows(), a.cols());
  }
  template <typename T>
  static Array arrayOf(const Mat<T>& m, const Array& like) {
    Array r = Array::make(ClassId::Double, {m.rows(), m.cols()}, std::vector<T>(m.data(), m.data() + m.size()),
                          is_complex<T>::value);
    if constexpr (Config::integers)
      if (like.is(ClassId::Single)) r = O::convert(r, ClassId::Single);
    return r;
  }

  template <typename T>
  static bool onlyDiagonal(const Mat<T>& A) {
    for (Index j = 0; j < A.cols(); ++j)
      for (Index i = 0; i < A.rows(); ++i)
        if (i != j && A(i, j) != T(0)) return false;
    return true;
  }

  // Scaling and squaring with Pade approximants. Ref: Higham, SIAM J. Matrix Anal. Appl. 26 (2005).
  // https://doi.org/10.1137/04061101x
  template <typename T>
  static Mat<T> expDense(const Mat<T>& A) {
    if (A.size() == 0) return A;
    if (A.rows() == 1) return Mat<T>::Constant(1, 1, std::exp(A(0, 0)));
    if (!A.allFinite()) {
      if (onlyDiagonal(A)) return A.diagonal().unaryExpr([](const T& x) { return std::exp(x); }).asDiagonal();
      return Mat<T>::Constant(A.rows(), A.cols(), T(std::numeric_limits<double>::quiet_NaN()));
    }
    return A.exp();
  }

  // exp of a sparse matrix, one dense exponential for each connected component of its graph; the result is sparse.
  template <typename T>
  static Array expSparse(const Array& a) {
    SparseStorage<T> S = SparseOps<Config>::template storageAs<T>(a);
    const Index n = S.rows();
    std::vector<Index> root(static_cast<size_t>(n));
    std::iota(root.begin(), root.end(), Index(0));
    auto find = [&](Index i) {
      while (root[size_t(i)] != i) i = root[size_t(i)] = root[size_t(root[size_t(i)])];
      return i;
    };
    for (Index c = 0; c < n; ++c)
      for (typename SparseStorage<T>::InnerIterator it(S, c); it; ++it) {
        Index x = find(it.row()), y = find(c);
        if (x != y) root[size_t(std::max(x, y))] = std::min(x, y);
      }
    std::vector<std::vector<Index>> members(static_cast<size_t>(n));
    std::vector<Index> local(static_cast<size_t>(n));
    double stored = 0;
    for (Index i = 0; i < n; ++i) {
      auto& m = members[size_t(find(i))];
      local[size_t(i)] = Index(m.size());
      m.push_back(i);
    }
    for (const auto& m : members) stored += double(m.size()) * double(m.size());
    if (stored > maxElements())
      raise("expm: the exponential of this sparse matrix is too large", "Eigenkleid:array:SizeLimitExceeded");
    Triplets<T> t;
    for (const auto& m : members) {
      if (m.empty()) continue;
      const Index k = Index(m.size());
      Mat<T> B = Mat<T>::Zero(k, k);
      for (Index j = 0; j < k; ++j)
        for (typename SparseStorage<T>::InnerIterator it(S, m[size_t(j)]); it; ++it)
          B(local[size_t(it.row())], j) = it.value();
      B = expDense<T>(B);
      for (Index j = 0; j < k; ++j)
        for (Index i = 0; i < k; ++i)
          if (B(i, j) != T(0)) t.emplace_back(m[size_t(i)], m[size_t(j)], B(i, j));
    }
    return SparseOps<Config>::template fromTriplets<T>(ClassId::Double, n, n, t);
  }

  static Array expm(const Array& a) {
    requireSquare(a, "expm");
    if constexpr (Config::complex)
      if (a.isComplex()) {
        if constexpr (Config::sparse)
          if (a.isSparse()) return expSparse<Cx>(a);
        return arrayOf<Cx>(expDense<Cx>(matrixOf<Cx>(a)), a);
      }
    if constexpr (Config::sparse)
      if (a.isSparse()) return expSparse<double>(a);
    return arrayOf<double>(expDense<double>(matrixOf<double>(a)), a);
  }

  // Discrete Fourier transform of one long line of any length. Each prime factor above 5 is a stage of its own: direct
  // sums that use the symmetry of the odd lengths, or the chirp transform for a large prime. The rest has the factors
  // 2, 3 and 5. The chirp transform has two to three times the rounding error of the other stages. Ref: Cooley & Tukey,
  // Math. Comp. 19 (1965) 297. https://doi.org/10.1090/s0025-5718-1965-0178586-1 Ref: Singleton, IEEE Trans. Audio
  // Electroacoust. 17 (1969) 93. https://doi.org/10.1109/TAU.1969.1162042 Ref: Bluestein, IEEE Trans. Audio
  // Electroacoust. 18 (1970) 451. https://doi.org/10.1109/tau.1970.1162132 Accuracy. Ref: Schatzman, SIAM J. Sci.
  // Comput. 17 (1996) 1150. https://doi.org/10.1137/S1064827593247023
  struct Dft {
    static constexpr Index largestDirect = 200;
    Index n, p = 1, rest, m = 0;  // n = p * rest; m is the length of the chirp transform
    bool inverse;
    Eigen::FFT<double> fft;
    std::unique_ptr<Dft> inner;           // transform of length rest
    std::vector<Cx> root, chirp, filter;  // root: exp(-2 pi i k / n), or its conjugate for the inverse
    std::vector<double> cosines, sines;   // of 2 pi k / p
    std::vector<Cx> sum, difference;      // work space of prime()

    Dft(Index len, bool inv) : n(len), rest(len), inverse(inv) {
      fft.SetFlag(Eigen::FFT<double>::Unscaled);
      Index r = n;
      for (Index f : {2, 3, 5})
        while (r > 1 && r % f == 0) r /= f;
      if (r <= 1) return;
      for (Index f = 7; r > 1; f += 2)
        while (r % f == 0 || f * f > r) {
          if (f * f > r) f = r;
          p = f;
          r /= f;
          if (r == 1) break;
        }
      rest = n / p;
      if (rest > 1) {
        inner = std::make_unique<Dft>(rest, inverse);
        for (Index k = 0; k < n; ++k) root.push_back(inverse ? unitRoot(k, n) : std::conj(unitRoot(k, n)));
      }
      if (p <= largestDirect) {
        for (Index k = 0; k < p; ++k) {
          const Cx z = unitRoot(k, p);
          cosines.push_back(z.real());
          sines.push_back(inverse ? z.imag() : -z.imag());
        }
        sum.resize(static_cast<size_t>((p - 1) / 2));
        difference = sum;
        return;
      }
      for (m = 1; m < 2 * p - 1;) m *= 2;
      eachPolled(size_t(p), [&](size_t k) {
        const Cx z = unitRoot(Index(k) * Index(k) % (2 * p), 2 * p);
        chirp.push_back(inverse ? z : std::conj(z));
      });
      std::vector<Cx> b(static_cast<size_t>(m), Cx(0));
      for (Index k = 0; k < p; ++k) b[size_t(k)] = b[size_t((m - k) % m)] = std::conj(chirp[size_t(k)]);
      fft.fwd(filter, b);
    }
    // The transform of p values in place.
    void prime(Cx* x) {
      const Index half = (p - 1) / 2;
      if (m == 0) {
        for (Index j = 1; j <= half; ++j) {
          sum[size_t(j - 1)] = x[j] + x[p - j];
          difference[size_t(j - 1)] = x[j] - x[p - j];
        }
        // Eight partial sums for each sum have smaller rounding errors than one.
        constexpr Index parts = 8;
        const Cx first = x[0];
        for (Index k = 0; k <= half; ++k) {
          double t[parts][4] = {}, r[4];
          for (Index j = 0, i = k; j < half; ++j) {
            const Cx &u = sum[size_t(j)], &v = difference[size_t(j)];
            const double c = cosines[size_t(i)], s = sines[size_t(i)];
            double* w = t[j % parts];
            w[0] += c * u.real();
            w[1] += c * u.imag();
            w[2] += s * v.real();
            w[3] += s * v.imag();
            if ((i += k) >= p) i -= p;
          }
          for (int l = 0; l < 4; ++l)
            r[l] = ((t[0][l] + t[1][l]) + (t[2][l] + t[3][l])) + ((t[4][l] + t[5][l]) + (t[6][l] + t[7][l]));
          const Cx a = first + Cx(r[0], r[1]), b(-r[3], r[2]);
          if (k == 0) {
            x[0] = a;
            continue;
          }
          x[k] = a + b;
          x[p - k] = a - b;
        }
        return;
      }
      std::vector<Cx> a(static_cast<size_t>(m), Cx(0)), A;
      for (Index k = 0; k < p; ++k) a[size_t(k)] = x[k] * chirp[size_t(k)];
      fft.fwd(A, a);
      pollInterrupt();
      for (size_t k = 0; k < A.size(); ++k) A[k] *= filter[k];
      fft.inv(a, A);
      for (Index k = 0; k < p; ++k) x[k] = a[size_t(k)] * chirp[size_t(k)] / double(m);
    }
    void transform(std::vector<Cx>& x) {
      if (n <= 1) return;
      if (p == 1) {
        std::vector<Cx> y;
        if (inverse)
          fft.inv(y, x);
        else
          fft.fwd(y, x);
        x = std::move(y);
        return;
      }
      if (rest == 1) return prime(x.data());
      std::vector<Cx> y(static_cast<size_t>(n)), part(static_cast<size_t>(rest));
      for (Index j = 0; j < p; ++j) {
        for (Index k = 0; k < rest; ++k) part[size_t(k)] = x[size_t(j + p * k)];
        pollInterrupt();
        inner->transform(part);
        for (Index k = 0; k < rest; ++k) y[size_t(j + p * k)] = part[size_t(k)] * root[size_t(j * k)];
      }
      for (Index k = 0; k < rest; ++k) {
        prime(&y[size_t(p * k)]);
        for (Index j = 0; j < p; ++j) x[size_t(k + rest * j)] = y[size_t(j + p * k)];
      }
    }
    void run(std::vector<Cx>& x) {
      transform(x);
      if (inverse)
        for (Cx& z : x) z /= double(n);
    }
  };

  // The transform along dim; with realPart, only the real part of the result.
  static Array dft(const Array& x, Index n, size_t dim, bool inverse, bool realPart) {
    if constexpr (Config::sparse)
      if (x.isSparse()) return dft(x.full(), n, dim, inverse, realPart);
    if constexpr (Config::integers)
      if (x.is(ClassId::Single)) return dftAs<float>(x, n, dim, inverse, realPart);
    return dftAs<double>(x, n, dim, inverse, realPart);
  }

  // Works on a few lines at a time, in double precision. The output is real while all lines have real results.
  template <typename R>
  static Array dftAs(const Array& x, Index n, size_t dim, bool inverse, bool realPart) {
    Dims d = x.dims();
    while (d.size() <= dim) d.push_back(1);
    const Index len = d[dim];
    if (n < 0) n = len;
    Index stride = 1, outer = 1;
    for (size_t k = 0; k < dim; ++k) stride *= d[k];
    for (size_t k = dim + 1; k < d.size(); ++k) outer *= d[k];
    d[dim] = n;
    checkSize(d);
    const size_t total = size_t(numelOf(d));
    const ClassId rc = std::is_same<R, float>::value ? ClassId::Single : ClassId::Double;
    if (total == 0) return Array::zeros(rc, d);
    // Element k of line b is at [b + pitch * k] of the real parts vr and the imaginary parts vi. Several short lines
    // use all elements of a cache line and of a packet; a long line is an array of complex values.
    const std::shared_ptr<const FourierPlan> plan = FourierPlan::get(n);
    const std::unique_ptr<Dft> single = plan ? nullptr : std::make_unique<Dft>(n, inverse);
    const Index count = stride * outer, used = std::min(n, len), pack = SelfSortingFft::packetSize;
    const Index lanes = plan ? (std::min<Index>(plan->size() <= 512 ? 16 : 8, count) + pack - 1) / pack * pack : 1;
    const Index pitch = plan ? lanes : 2;
    const Index step = plan ? lanes * plan->size() + 48 : 0;  // a distance of a power of 2 makes many cache misses
    std::vector<double> work(size_t(4 * step));
    std::vector<Cx> line(size_t(plan ? 0 : n));
    double *vr = work.data(), *vi = vr + step, *wr = vi + step, *wi = wr + step;
    const bool real = !x.isComplex();
    std::vector<Index> from(static_cast<size_t>(lanes)), to(static_cast<size_t>(lanes));
    std::vector<R> re;
    std::vector<std::complex<R>> cx;
    for (Index first = 0; first < count; first += lanes) {
      pollInterrupt();
      const Index m = std::min(lanes, count - first);
      for (Index b = 0; b < m; ++b) {
        const Index s = (first + b) % stride, o = (first + b) / stride;
        from[size_t(b)] = s + stride * len * o;
        to[size_t(b)] = s + stride * n * o;
      }
      if (single) {
        vr = reinterpret_cast<double*>(line.data());
        vi = vr + 1;
        std::fill(line.begin(), line.end(), Cx(0));
      } else {
        std::fill(vr, vr + lanes * n, 0.0);
        std::fill(vi, vi + lanes * n, 0.0);
      }
      const auto read = [&](auto at) {
        for (Index k = 0; k < used; ++k)
          for (Index b = 0; b < m; ++b) {
            auto z = at(from[size_t(b)] + stride * k);
            vr[b + pitch * k] = std::real(z);
            if constexpr (is_complex<decltype(z)>::value) vi[b + pitch * k] = std::imag(z);
          }
      };
      if (x.isRange()) {
        read([&](Index k) { return x.rangeData().at(k); });
      } else {
        x.visitArithmetic([&](auto tag) {
          using T = decltype(tag);
          const T* p = x.template data<T>().data();
          read([p](Index k) { return castScalar<std::conditional_t<is_complex<T>::value, Cx, double>>(p[k]); });
          return 0;
        });
      }
      const std::vector<Symmetry> symmetry = symmetryOf(vr, vi, n, pitch, m, real);
      if (single) {
        single->run(line);
        vr = reinterpret_cast<double*>(line.data());
        vi = vr + 1;
      } else if (inverse) {
        plan->run(vi, vr, wi, wr, lanes);
        for (Index k = 0; k < lanes * n; ++k) vr[k] /= double(n), vi[k] /= double(n);
      } else {
        plan->run(vr, vi, wr, wi, lanes);
      }
      makeSymmetric(symmetry, vr, vi, n, pitch, real);
      // An imaginary part of -0 also needs the complex output, until all lines are known.
      bool imaginary = false;
      for (Index k = 0; !realPart && !imaginary && k < n; ++k)
        for (Index b = 0; b < m; ++b) {
          const R i = castScalar<R>(vi[b + pitch * k]);
          imaginary = imaginary || i != 0 || std::signbit(i);
        }
      if (imaginary && cx.empty()) {
        if (re.empty())
          cx.resize(total);
        else
          cx.assign(re.begin(), re.end());
        std::vector<R>().swap(re);
      } else if (cx.empty() && re.empty()) {
        re.resize(total);
      }
      for (Index k = 0; k < n; ++k)
        for (Index b = 0; b < m; ++b) {
          const size_t j = size_t(to[size_t(b)] + stride * k);
          if (cx.empty())
            re[j] = castScalar<R>(vr[b + pitch * k]);
          else
            cx[j] = castScalar<std::complex<R>>(Cx(vr[b + pitch * k], vi[b + pitch * k]));
        }
    }
    if (cx.empty()) return Array::make(rc, d, std::move(re));
    Array r = Array::make(rc, d, std::move(cx), true);
    r.narrowComplex();
    return r;
  }

  // Lines with v(k) == conj(v(n - k)) have a real transform, and those with v(k) == -conj(v(n - k)) an imaginary one.
  struct Symmetry {
    bool same = true, opposite = true;
  };
  static std::vector<Symmetry> symmetryOf(const double* vr, const double* vi, Index n, Index pitch, Index lines,
                                          bool real) {
    std::vector<Symmetry> r(static_cast<size_t>(lines), Symmetry{true, !real});
    bool any = true;
    for (Index k = 0; any && k <= n / 2; ++k) {
      const Index p = pitch * k, q = pitch * ((n - k) % n);
      any = false;
      for (Index b = 0; b < lines; ++b) {
        Symmetry& s = r[size_t(b)];
        s.same = s.same && vr[p + b] == vr[q + b] && vi[p + b] == -vi[q + b];
        s.opposite = s.opposite && vr[p + b] == -vr[q + b] && vi[p + b] == vi[q + b];
        any = any || s.same || s.opposite;
      }
    }
    return r;
  }
  // Makes the symmetry of the results exact. Real values have a conjugate symmetric transform.
  static void makeSymmetric(const std::vector<Symmetry>& lines, double* vr, double* vi, Index n, Index pitch,
                            bool real) {
    const Index m = Index(lines.size());
    for (Index k = 0; real && k <= n / 2; ++k) {
      const Index p = pitch * k, q = pitch * ((n - k) % n);
      for (Index b = 0; b < m; ++b) {
        vr[q + b] = vr[p + b];
        vi[q + b] = p == q ? 0 : -vi[p + b];
      }
    }
    for (Index b = 0; b < m; ++b)
      if (lines[size_t(b)].same)
        for (Index k = 0; k < n; ++k) vi[b + pitch * k] = 0;
      else if (lines[size_t(b)].opposite)
        for (Index k = 0; k < n; ++k) vr[b + pitch * k] = 0;
  }
};

// The square root by the Schur form. A zero over a zero gives zero, so singular matrices with a root have one.
// Ref: Bjorck & Hammarling, Linear Algebra Appl. 52/53 (1983) 127.
// https://doi.org/10.1016/0024-3795(83)80010-x
template <typename M>
M squareRoot(const M& a) {
  using T = typename M::Scalar;
  const Eigen::Index n = a.rows();
  if (!a.allFinite()) return M::Constant(n, n, T(std::numeric_limits<double>::quiet_NaN()));
  const double size = a.cwiseAbs().maxCoeff(), tiny = double(n) * std::numeric_limits<double>::epsilon() * size;
  if (size == 0) return M::Zero(n, n);
  if (a == a.adjoint()) {  // orthogonal eigenvectors
    const Eigen::SelfAdjointEigenSolver<M> e(a);
    requireEigen(e, "sqrtm");
    Eigen::VectorXcd d(n);
    for (Eigen::Index k = 0; k < n; ++k) {
      const double v = e.eigenvalues()(k);
      d(k) = std::abs(v) <= tiny ? std::complex<double>(0) : std::sqrt(std::complex<double>(v));
    }
    return e.eigenvectors() * d.asDiagonal() * e.eigenvectors().adjoint();
  }
  const Eigen::ComplexSchur<M> schur(a);
  requireEigen(schur, "sqrtm");
  const M& t = schur.matrixT();
  M r = M::Zero(n, n);
  for (Eigen::Index j = 0; j < n; ++j) {
    r(j, j) = std::sqrt(t(j, j));
    for (Eigen::Index i = j - 1; i >= 0; --i) {
      T s = t(i, j);
      for (Eigen::Index k = i + 1; k < j; ++k) s -= r(i, k) * r(k, j);
      const T d = r(i, i) + r(j, j);
      r(i, j) = d == T(0) && std::abs(s) <= tiny ? T(0) : s / d;
    }
  }
  return schur.matrixU() * r * schur.matrixU().adjoint();
}

template <typename Config>
void Lib<Config>::registerMatrix(In& in) {
  using F = MatrixFns<Config>;
  using Cx = std::complex<double>;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };
  in.addFunction(
      "expm",
      [](In&, Values& a, int) {
        nargs(a, 1, 1);
        return one(F::expm(a[0]));
      },
      true);
  // Special functions of real arguments, element by element.
  auto real1 = [&](const char* name, double (*f)(double)) {
    std::string n = name;
    def(name, [n, f](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (!isFloatClass(a[0].classId()) || a[0].isComplex())
        raise(n + ": input must be real and single or double", "Eigenkleid:" + n + ":inputType");
      std::vector<double> v = a[0].template convertedTo<double>();
      for (double& x : v) x = f(x);
      Array r = Array::make(ClassId::Double, a[0].dims(), std::move(v));
      if constexpr (Config::integers)
        if (a[0].is(ClassId::Single)) r = O::convert(r, ClassId::Single);
      return one(r);
    });
  };
  real1("erf", [](double x) { return std::erf(x); });
  real1("erfc", [](double x) { return std::erfc(x); });
  if constexpr (!Config::complex) return;
  // Ref: Al-Mohy & Higham, SIAM J. Sci. Comput. 34 (2012).
  // https://doi.org/10.1137/110852553
  def("logm", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    F::requireSquare(a[0], "logm");
    typename F::template Mat<Cx> X = F::template matrixOf<Cx>(a[0]);
    if (X.size() && F::onlyDiagonal(X)) {  // zeros on the diagonal give -Inf
      const auto d = X.diagonal().eval();
      X.setZero();
      for (Eigen::Index k = 0; k < d.size(); ++k) X(k, k) = d(k) == Cx(0) ? Cx(-INFINITY) : std::log(d(k));
      Array r = F::template arrayOf<Cx>(X, a[0]);
      r.narrowComplex();
      return one(r);
    }
    if (X.size()) X = typename F::template Mat<Cx>(X.log());
    Array r = F::template arrayOf<Cx>(X, a[0]);
    if (!a[0].isComplex() && X.size() && X.imag().cwiseAbs().maxCoeff() <= 1e-14 * X.cwiseAbs().maxCoeff())
      r = F::template arrayOf<double>(X.real(), a[0]);
    r.narrowComplex();
    return one(r);
  });
  def("sqrtm", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    F::requireSquare(a[0], "sqrtm");
    typename F::template Mat<Cx> X = F::template matrixOf<Cx>(a[0]);
    if (X.size()) X = squareRoot<typename F::template Mat<Cx>>(X);
    Array r = F::template arrayOf<Cx>(X, a[0]);
    if (!a[0].isComplex() && X.size() && X.imag().cwiseAbs().maxCoeff() <= 1e-14 * X.cwiseAbs().maxCoeff())
      r = F::template arrayOf<double>(X.real(), a[0]);
    r.narrowComplex();
    return one(r);
  });
  def("schur", [](In&, Values& a, int nargout) {
    nargs(a, 1, 2);
    F::requireSquare(a[0], "schur");
    bool cplx = a[0].isComplex();
    if (a.size() > 1) {
      std::string o = lower(text(a[1], "Option"));
      if (o == "complex")
        cplx = true;
      else if (o != "real")
        raise("schur: the option must be 'real' or 'complex'", "Eigenkleid:schur:badOption");
    }
    if (a[0].isEmpty()) return Values(size_t(std::max(nargout, 1)), a[0]);
    Array U, T;
    const auto M = F::template matrixOf<Cx>(a[0]);
    if (!M.allFinite()) {
      typename F::template Mat<double> t = F::template Mat<double>::Constant(M.rows(), M.cols(), NAN);
      t.template triangularView<Eigen::StrictlyLower>().setZero();
      U = F::template arrayOf<double>(F::template Mat<double>::Identity(M.rows(), M.cols()), a[0]);
      T = F::template arrayOf<double>(t, a[0]);
    } else if (cplx) {
      Eigen::ComplexSchur<typename F::template Mat<Cx>> s(M);
      requireEigen(s, "schur");
      U = F::template arrayOf<Cx>(s.matrixU(), a[0]);
      T = F::template arrayOf<Cx>(typename F::template Mat<Cx>(s.matrixT().template triangularView<Eigen::Upper>()),
                                  a[0]);
    } else {
      Eigen::RealSchur<typename F::template Mat<double>> s(F::template matrixOf<double>(a[0]));
      requireEigen(s, "schur");
      U = F::template arrayOf<double>(s.matrixU(), a[0]);
      T = F::template arrayOf<double>(s.matrixT(), a[0]);
    }
    if (nargout <= 1) return one(T);
    return Values{U, T};
  });
  for (bool inverse : {false, true})
    def(inverse ? "ifft" : "fft", [inverse](In&, Values& a, int) {
      nargs(a, 1, 4);
      bool symmetric = false;
      if (a.size() > 1 && isText(a.back())) {
        std::string o = lower(a.back().text());
        if (!inverse || (o != "symmetric" && o != "nonsymmetric"))
          raise("Invalid option '" + a.back().text() + "'", "Eigenkleid:fft:invalidOption");
        symmetric = o == "symmetric";
        a.pop_back();
      }
      if (a.size() > 3) raise("Too many input arguments", "Eigenkleid:maxrhs");
      if (!isArithmeticClass(a[0].classId()) || a[0].is(ClassId::Char))
        raise("fft: input must be numeric or logical", "Eigenkleid:fft:inputType");
      Eigen::Index n = a.size() > 1 && !a[1].isEmpty() ? count(a[1], "Length") : -1;
      size_t dim = a.size() > 2 ? dimArg(a[2]) : defaultDim(a[0]);
      if (dim + 1 == size_t(mostDims) && n >= 0)
        raise("fft: the dimension is too large", "Eigenkleid:fft:badDimension");
      return one(F::dft(a[0], n, dim, inverse, symmetric));
    });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryMatrix_H
