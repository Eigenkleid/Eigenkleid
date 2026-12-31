// EigenKleid: the operators of linear algebra for full matrices: * \ / ^.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_OpsMatrix_H
#define EigenKleid_OpsMatrix_H

#include "Ops.h"

namespace EigenKleid {
namespace internal {

// Raises an error when an eigenvalue solver did not end, as for a matrix with NaN.
template <typename Solver>
void requireEigen(const Solver& es, const char* name) {
  if (es.info() != Eigen::Success)
    raise(std::string(name) + ": the eigenvalues do not converge, or the matrix contains Inf or NaN",
          "EigenKleid:eig:notConverged");
}

// Copies the lower triangle of a square matrix to the upper one; with conjugate, the result is Hermitian.
template <typename M>
void mirrorLower(M&& R, bool conjugate) {
  using T = typename std::decay_t<M>::Scalar;
  constexpr Eigen::Index block = 32;
  const Eigen::Index n = R.rows();
  for (Eigen::Index q = 0; q < n; q += block)
    for (Eigen::Index p = q; p < n; p += block)
      for (Eigen::Index j = q; j < std::min(q + block, n); ++j)
        for (Eigen::Index i = std::max(p, j); i < std::min(p + block, n); ++i)
          if constexpr (is_complex<T>::value) {
            if (i == j && conjugate) R(i, i) = T(R(i, i).real());
            R(j, i) = conjugate ? std::conj(R(i, j)) : R(i, j);
          } else {
            R(j, i) = R(i, j);
          }
}

// Whether B = s * A.', or s * A' with conjugate, with s = 2^k or -2^k: exact arithmetic gives a symmetric or Hermitian
// A * B.
template <typename MA, typename MB>
bool isTransposed(const MA& A, const MB& B, bool conjugate) {
  using T = typename MA::Scalar;
  PowerOf2Ratio<typename Eigen::NumTraits<T>::Real> ratio;
  for (Eigen::Index j = 0; j < A.cols(); ++j)
    for (Eigen::Index i = 0; i < A.rows(); ++i)
      if (!ratio.holds(conjugate ? Eigen::numext::conj(A(i, j)) : A(i, j), B(j, i))) return false;
  return true;
}

// R = A * B. The product of a matrix with its own transpose is exactly symmetric, or Hermitian.
template <typename MR, typename MA, typename MB>
void multiply(MR&& R, const MA& A, const MB& B, bool transposed, bool conjugate) {
  using T = typename MA::Scalar;
  if (!transposed && A.rows() == B.cols() && (A.rows() > 1 || is_complex<T>::value)) {
    conjugate = is_complex<T>::value && isTransposed(A, B, true);
    transposed = conjugate || isTransposed(A, B, false);
  }
  if (transposed && A.rows() >= 96)  // half of the work, but slower for small matrices
    R.template triangularView<Eigen::Lower>() = A * B;
  else
    R.noalias() = A * B;
  if (transposed) mirrorLower(R, conjugate);
}

// r = A * B for one real and one complex factor, by products of real numbers: they are fewer, and a real Inf does not
// multiply an imaginary part that is not there.
template <typename Real>
void multiplyMixed(std::vector<std::complex<Real>>& r, const std::vector<std::complex<Real>>& A,
                   const std::vector<Real>& B, Eigen::Index m, Eigen::Index n, Eigen::Index k) {
  // The parts of a column of A are a column of twice the length.
  Eigen::Map<Mat<Real>>(reinterpret_cast<Real*>(r.data()), 2 * m, k).noalias() =
      Eigen::Map<const Mat<Real>>(reinterpret_cast<const Real*>(A.data()), 2 * m, n) *
      Eigen::Map<const Mat<Real>>(B.data(), n, k);
}
template <typename Real, typename MA>
void multiplyMixed(std::vector<std::complex<Real>>& r, const MA& A, const std::vector<std::complex<Real>>& B,
                   Eigen::Index k) {
  const Eigen::Index m = A.rows(), n = A.cols();
  const Eigen::Map<const Mat<std::complex<Real>>> b(B.data(), n, k);
  Mat<Real> parts(n, 2 * k), p(m, 2 * k);
  parts.leftCols(k) = b.real();
  parts.rightCols(k) = b.imag();
  if (k == 1)
    for (Eigen::Index j = 0; j < 2; ++j) p.col(j).noalias() = A * parts.col(j);
  else
    p.noalias() = A * parts;
  Eigen::Map<Mat<std::complex<Real>>> out(r.data(), m, k);
  out.real() = p.leftCols(k);
  out.imag() = p.rightCols(k);
}

template <typename Config>
bool MatrixOps<Config>::turnedProduct(const Array& a, const Array& b, bool conjugate, Array& out) {
  const auto plain = [](const Array& x) { return isFloatClass(x.classId()) && !x.isSparse() && x.ndims() == 2; };
  if (!plain(a) || !plain(b) || a.classId() != b.classId() || b.cols() != 1 || a.rows() != b.rows() || b.rows() < 2 ||
      a.cols() < 2)
    return false;
  checkSize({a.cols(), 1});
  out = Ops<Config>::withFloatType(a.classId(), a.isComplex() || b.isComplex(), [&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> r(size_t(a.cols())), ta, tb;
    const auto whole = [&] {
      const auto& A = asVector<T>(a, ta);
      const auto& B = asVector<T>(b, tb);
      const Eigen::Map<const Mat<T>> MA(A.data(), a.rows(), a.cols());
      const Eigen::Map<const Eigen::Matrix<T, Eigen::Dynamic, 1>> x(B.data(), b.rows());
      Eigen::Map<Eigen::Matrix<T, Eigen::Dynamic, 1>> y(r.data(), a.cols());
      if (conjugate)
        y.noalias() = MA.adjoint() * x;
      else
        y.noalias() = MA.transpose() * x;
    };
    if constexpr (is_complex<T>::value) {
      using Real = typename T::value_type;
      if (a.isComplex()) {
        whole();
      } else {
        std::vector<Real> t;
        const auto& A = asVector<Real>(a, t);
        multiplyMixed<Real>(r, Eigen::Map<const Mat<Real>>(A.data(), a.rows(), a.cols()).transpose(),
                            asVector<T>(b, tb), 1);
      }
    } else {
      whole();
    }
    Array y = Array::make(a.classId(), {a.cols(), 1}, std::move(r), is_complex<T>::value);
    y.narrowComplex();
    return y;
  });
  return true;
}

template <typename Config>
Array MatrixOps<Config>::matmul(const Array& a, const Array& b, Factor factor) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return SparseOps<Config>::matmul(a, b);
  if (a.isScalar() || b.isScalar()) return Ops<Config>::elementwise(syntax::Op::EMul, a, b);
  ClassId rc = Ops<Config>::arithClass(a, b, "*");
  if (isIntegerClass(rc))
    raise("MTIMES (*) is not fully supported for integer data types. Use '.*' instead",
          "EigenKleid:mtimes:integerNotSupported");
  Ops<Config>::require2D(a, b);
  if (a.cols() != b.rows())
    raise("Incorrect dimensions for matrix multiplication: " + dimsText(a.dims()) + " and " + dimsText(b.dims()),
          "EigenKleid:innerdim");
  checkSize({a.rows(), b.cols()});
  return Ops<Config>::withFloatType(rc, a.isComplex() || b.isComplex(), [&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> ta, tb;
    std::vector<T> r(static_cast<size_t>(a.rows() * b.cols()));
    if constexpr (is_complex<T>::value)
      if (a.isComplex() != b.isComplex() && a.cols() > 0) {
        using Real = typename T::value_type;
        std::vector<Real> t;
        if (a.isComplex()) {
          multiplyMixed<Real>(r, asVector<T>(a, ta), asVector<Real>(b, t), a.rows(), a.cols(), b.cols());
        } else {
          const auto& A = asVector<Real>(a, t);
          multiplyMixed<Real>(r, Eigen::Map<const Mat<Real>>(A.data(), a.rows(), a.cols()), asVector<T>(b, tb),
                              b.cols());
        }
        Array out = Array::make(rc, {a.rows(), b.cols()}, std::move(r), true);
        out.narrowComplex();
        return out;
      }
    const auto& A = asVector<T>(a, ta);
    const auto& B = asVector<T>(b, tb);
    multiply(Eigen::Map<Mat<T>>(r.data(), a.rows(), b.cols()), Eigen::Map<const Mat<T>>(A.data(), a.rows(), a.cols()),
             Eigen::Map<const Mat<T>>(B.data(), b.rows(), b.cols()), factor != Factor::Unknown,
             factor == Factor::Adjoint);
    Array out = Array::make(rc, {a.rows(), b.cols()}, std::move(r), is_complex<T>::value);
    out.narrowComplex();
    return out;
  });
}

template <typename Config>
Array MatrixOps<Config>::mldivide(const Array& a, const Array& b) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return SparseOps<Config>::mldivide(a, b);
  if (a.isScalar()) return Ops<Config>::elementwise(syntax::Op::ELDiv, a, b);
  ClassId rc = Ops<Config>::arithClass(a, b, "\\");
  if (isIntegerClass(rc)) raise("Matrix division is not supported for integer types; use './' or '.\\'");
  Ops<Config>::require2D(a, b);
  if (a.rows() != b.rows())
    raise("Matrix dimensions must agree: " + dimsText(a.dims()) + " and " + dimsText(b.dims()), "EigenKleid:dimagree");
  checkSize({a.cols(), b.cols()});
  if (a.isEmpty() && a.rows() != a.cols()) return Array::zeros(rc, {a.cols(), b.cols()});
  return Ops<Config>::withFloatType(rc, a.isComplex() || b.isComplex(), [&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> ta, tb;
    const auto& A = asVector<T>(a, ta);
    const auto& B = asVector<T>(b, tb);
    Eigen::Map<const Mat<T>> MA(A.data(), a.rows(), a.cols()), MB(B.data(), b.rows(), b.cols());
    Mat<T> X;
    if (a.rows() == a.cols()) {
      const auto lu = MA.partialPivLu();
      X = lu.solve(MB);
      lastCondition() = a.rows() == 0 ? 1 : double(lu.rcond()) / double(Eigen::NumTraits<T>::epsilon());
    } else {
      const auto qr = MA.colPivHouseholderQr();
      // The factorization counts the pivots of a matrix of zeros as good ones.
      const bool zero = (MA.array() == T(0)).all();
      const Eigen::Index rank = zero ? 0 : qr.nonzeroPivots();
      if (rank)
        X = qr.solve(MB);
      else
        X = Mat<T>::Zero(a.cols(), b.cols());
      if (rank < std::min(a.rows(), a.cols())) lastRank() = rank;
    }
    Array out =
        Array::make(rc, {X.rows(), X.cols()}, std::vector<T>(X.data(), X.data() + X.size()), is_complex<T>::value);
    out.narrowComplex();
    return out;
  });
}

template <typename Config>
Array MatrixOps<Config>::mrdivide(const Array& a, const Array& b) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return SparseOps<Config>::mrdivide(a, b);
  if (b.isScalar()) return Ops<Config>::elementwise(syntax::Op::EDiv, a, b);
  if (a.ndims() > 2 || b.ndims() > 2) Ops<Config>::require2D(a, b);
  if (a.cols() != b.cols())
    raise("Matrix dimensions must agree: " + dimsText(a.dims()) + " and " + dimsText(b.dims()), "EigenKleid:dimagree");
  return Ops<Config>::transpose(mldivide(Ops<Config>::transpose(b), Ops<Config>::transpose(a)));
}

template <typename Config>
Array MatrixOps<Config>::mpower(const Array& a, const Array& b) {
  if constexpr (Config::sparse)
    if (a.isSparse() || b.isSparse()) return SparseOps<Config>::mpower(a, b);
  if (a.isScalar() && b.isScalar()) return Ops<Config>::elementwise(syntax::Op::EPow, a, b);
  ClassId rc = Ops<Config>::arithClass(a, b, "^");
  if (isIntegerClass(rc)) raise("Matrix power is not supported for integer types; use '.^'");
  const Array& m = a.isScalar() ? b : a;
  if (!a.isScalar() && !b.isScalar())
    raise("Incorrect dimensions for raising a matrix to a power", "EigenKleid:square");
  if (m.ndims() > 2 || m.rows() != m.cols())
    raise(
        "Incorrect dimensions for raising a matrix to a power. Check that the matrix is square and the power is a "
        "scalar",
        "EigenKleid:square");
  bool integerPower = false;
  if (!a.isScalar() && !b.isComplex()) {
    double p = b.scalarDouble();
    integerPower = p == std::floor(p) && std::abs(p) < 1e15;
  }
  bool cplx = a.isComplex() || b.isComplex() || !integerPower;
  if (!integerPower && !Config::complex) raise("Complex numbers are disabled in this build");
  return Ops<Config>::withFloatType(rc, cplx, [&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> tm;
    const auto& M = asVector<T>(m, tm);
    Eigen::Index n = m.rows();
    Mat<T> X;
    if (integerPower) {
      double p = b.scalarDouble();
      Mat<T> base = Eigen::Map<const Mat<T>>(M.data(), n, n);
      if (p < 0) {
        base = base.inverse().eval();
        p = -p;
      }
      X = Mat<T>::Identity(n, n);
      for (unsigned long long e = static_cast<unsigned long long>(p); e; e >>= 1) {
        pollInterrupt();
        if (e & 1) X = (X * base).eval();
        if (e > 1) {
          Mat<T> square(n, n);
          multiply(square, base, base, false, false);
          base = std::move(square);
        }
      }
    } else {
      if constexpr (is_complex<T>::value) {
        Eigen::ComplexEigenSolver<Mat<T>> es(Mat<T>(Eigen::Map<const Mat<T>>(M.data(), n, n)));
        requireEigen(es, "mpower");
        Mat<T> V = es.eigenvectors();
        Eigen::Matrix<T, Eigen::Dynamic, 1> d = es.eigenvalues();
        std::vector<T> ts;
        const Array& s = a.isScalar() ? a : b;
        T sv = asVector<T>(s, ts)[0];
        for (Eigen::Index k = 0; k < n; ++k) d(k) = a.isScalar() ? powScalar(sv, d(k)) : powScalar(d(k), sv);
        X = V * d.asDiagonal() * V.inverse();
      }
    }
    Array out = Array::make(rc, {n, n}, std::vector<T>(X.data(), X.data() + X.size()), is_complex<T>::value);
    out.narrowComplex();
    return out;
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_OpsMatrix_H
