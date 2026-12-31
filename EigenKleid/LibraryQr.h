// EigenKleid: the orthogonal factorization of dense matrices: qr.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryQr_H
#define EigenKleid_LibraryQr_H

#include "LibraryMath.h"

namespace EigenKleid {
namespace internal {

// The size up to which the column of a sparse m x n matrix counts as dependent on the others: the tolerance that GNU
// Octave shows.
template <typename Derived>
double dependentBelow(const Eigen::MatrixBase<Derived>& A) {
  using Real = typename Eigen::NumTraits<typename Derived::Scalar>::Real;
  if (A.size() == 0) return 0;
  return 20 * double(A.rows() + A.cols()) * double(Eigen::NumTraits<Real>::epsilon()) *
         double(A.colwise().norm().maxCoeff());
}
// The QR factorization of R by Householder reflections, without an exchange of columns. A column that depends on those
// before it, up to rounding errors, gets no pivot, so that the rows of zeros are the last ones of R. Q gets the product
// with the reflections.
template <typename T>
void staircase(Mat<T>& R, Mat<T>& Q) {
  using Real = typename Eigen::NumTraits<T>::Real;
  const Eigen::Index m = R.rows(), n = R.cols();
  const double tol = dependentBelow(R);
  std::vector<T> work(static_cast<size_t>(std::max(m, n)));
  for (Eigen::Index c = 0, r = 0; c < n && r < m; ++c) {
    auto x = R.col(c).tail(m - r);
    if (double(x.norm()) <= tol) {
      x.setZero();
      continue;
    }
    if (r + 1 < m && !x.tail(m - r - 1).isZero(0)) {
      // H = I - tau * v * v' with H * x = beta * e1; R becomes H * R, and Q becomes Q * H'.
      T tau;
      Real beta;
      x.makeHouseholderInPlace(tau, beta);
      const Eigen::Matrix<T, Eigen::Dynamic, 1> v = x.tail(m - r - 1);
      R.bottomRightCorner(m - r, n - c - 1).applyHouseholderOnTheLeft(v, tau, work.data());
      if (Q.size()) Q.rightCols(m - r).applyHouseholderOnTheRight(v, Eigen::numext::conj(tau), work.data());
      x.setZero();
      x(0) = beta;
    }
    ++r;
  }
}

template <typename Config>
void Lib<Config>::registerQr(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };

  auto floatClass = [](const Array& x) { return x.is(ClassId::Single) ? ClassId::Single : ClassId::Double; };
  // [Q, R, P] = qr(A) with column pivoting gives A*P = Q*R and decreasing |diag(R)|. Ref: Businger & Golub, Numer.
  // Math. 7 (1965); Golub & Van Loan (2013), Alg. 5.4.1.
  // https://doi.org/10.1007/bf01436084
  // [C, R] = qr(A, B, 'econ' or 0) gives C = Q' * B.
  def("qr", [floatClass](In& in, Values& a, int nargout) {
    nargs(a, 1, 3);
    const bool zero = a.size() > 1 && !isText(a[1]) && isArithmeticClass(a[1].classId()) && a[1].numel() == 1 &&
                      !a[1].isComplex() && a[1].elementAs<double>(0) == 0;
    if (a.size() > 1 && isFloatClass(a[1].classId()) && !zero && a[1].ndims() == 2 && a[1].rows() == a[0].rows() &&
        a[0].ndims() == 2) {
      Values f{a[0]};
      if (a.size() > 2) f.push_back(a[2]);
      const Values q = in.callLibrary("qr", f, 2);
      if (nargout > 2) raise("qr: too many output arguments", "EigenKleid:TooManyOutputs");
      Array c = O::binary(syntax::Op::Mul, O::transpose(q[0], true), a[1].full());
      return nargout < 2 ? one(c) : Values{c, q[1]};
    }
    if (nargout > 3) raise("Too many output arguments", "EigenKleid:maxlhs");
    const bool sparse = a[0].isSparse();
    const Array x = a[0].full();
    if (x.ndims() > 2) raise("qr: A must be a 2-D matrix", "EigenKleid:qr:notMatrix");
    bool econ = false, vectorOut = false;
    for (size_t k = 1; k < a.size(); ++k) {
      if (isText(a[k])) {
        std::string opt = lower(a[k].text());
        if (opt == "econ")
          econ = true;
        else if (opt == "vector" || opt == "matrix")
          vectorOut = opt == "vector";
        else
          raise("qr: the option must be 'econ', 'matrix' or 'vector'", "EigenKleid:qr:badOption");
      } else if (isArithmeticClass(a[k].classId()) && a[k].numel() == 1 && !a[k].isComplex() &&
                 a[k].elementAs<double>(0) == 0) {
        econ = vectorOut = true;
      } else {
        raise("qr: the form qr(A, B) is not supported yet", "EigenKleid:qr:notSupported");
      }
    }
    return O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      using Index = Eigen::Index;
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      Index m = x.rows(), n = x.cols(), k = std::min(m, n), qc = econ ? k : m;
      ClassId rc = floatClass(x);
      bool c = is_complex<T>::value;
      auto mk = [&](const Mat<T>& M) {
        return Array::make(rc, {M.rows(), M.cols()}, std::vector<T>(M.data(), M.data() + M.size()), c);
      };
      Eigen::Map<const Mat<T>> A(v.data(), m, n);
      if (nargout > 1) checkSize({m, qc});
      if (nargout > 2 && !vectorOut) checkSize({n, n});
      checkSize({n, 1});
      Mat<T> Q, R;
      std::vector<Index> p(static_cast<size_t>(n));
      std::iota(p.begin(), p.end(), Index(0));
      if (m == 0 || n == 0) {
        if (nargout > 1) Q = Mat<T>::Identity(m, qc);
        R = Mat<T>::Zero(qc, n);
      } else if (nargout == 3) {
        Eigen::ColPivHouseholderQR<Mat<T>> qr(A);
        Q = qr.householderQ() * Mat<T>::Identity(m, qc);
        R = qr.matrixQR().topRows(qc).template triangularView<Eigen::Upper>();
        if (sparse) {
          Index rank = 0;
          for (const double tol = dependentBelow(A); rank<k&& double(std::abs(R(rank, rank)))> tol;) ++rank;
          R.bottomRows(qc - rank).setZero();
        }
        for (Index j = 0; j < n; ++j) p[size_t(j)] = qr.colsPermutation().indices()(j);
      } else if (sparse) {
        R = A;
        if (nargout > 1) Q = Mat<T>::Identity(m, m);
        staircase(R, Q);
        if (qc < m) {
          Q = Q.leftCols(nargout > 1 ? qc : 0).eval();
          R = R.topRows(qc).eval();
        }
      } else {
        Eigen::HouseholderQR<Mat<T>> qr(A);
        if (nargout > 1) Q = qr.householderQ() * Mat<T>::Identity(m, qc);
        R = qr.matrixQR().topRows(qc).template triangularView<Eigen::Upper>();
      }
      Array upper = mk(R);
      if constexpr (Config::sparse)
        if (sparse) {
          upper.narrowComplex();
          upper = SparseOps<Config>::fromDense(upper);
        }
      if (nargout <= 1) return one(upper);
      Values out{mk(Q), upper};
      if (nargout == 3) {
        if (vectorOut) {
          std::vector<T> pv;
          for (Index j : p) pv.push_back(T(double(j + 1)));
          Array pa = Array::make(rc, {1, n}, std::move(pv), c);
          pa.narrowComplex();
          out.push_back(pa);
        } else {
          std::vector<double> P(static_cast<size_t>(n * n), 0.0);
          for (Index j = 0; j < n; ++j) P[size_t(p[size_t(j)] + j * n)] = 1;
          out.push_back(Array::make(ClassId::Double, {n, n}, std::move(P)));
        }
      }
      return out;
    });
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryQr_H
