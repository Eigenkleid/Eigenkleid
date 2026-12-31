// Eigenkleid: eigenvalues and eigenvectors of dense matrices: eig.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryEig_H
#define Eigenkleid_LibraryEig_H

#include "LibraryMath.h"

namespace Eigenkleid {
namespace internal {

// Scales A to inv(D) * A * D with powers of two so that its rows and columns have similar norms; returns the diagonal
// of D. Ref: Parlett & Reinsch, Numer. Math. 13 (1969) 293. https://doi.org/10.1007/BF02165404
template <typename Matrix>
Eigen::Matrix<typename Matrix::RealScalar, Eigen::Dynamic, 1> balance(Matrix& A) {
  using R = typename Matrix::RealScalar;
  const Eigen::Index n = A.rows();
  Eigen::Matrix<R, Eigen::Dynamic, 1> d = Eigen::Matrix<R, Eigen::Dynamic, 1>::Ones(n);
  if (!A.allFinite()) return d;
  const R largest = std::numeric_limits<R>::max() / 16, smallest = std::numeric_limits<R>::min() * 16;
  bool changed = true;
  for (int sweep = 0; changed && sweep < 100; ++sweep) {
    changed = false;
    for (Eigen::Index i = 0; i < n; ++i) {
      // The sums leave out the diagonal; subtracting it instead would leave rounding errors that never balance.
      const Eigen::Index m = n - i - 1;
      R c = A.col(i).head(i).cwiseAbs().sum() + A.col(i).tail(m).cwiseAbs().sum(), f = 1;
      R r = A.row(i).head(i).cwiseAbs().sum() + A.row(i).tail(m).cwiseAbs().sum();
      if (!(c > 0) || !(r > 0) || !std::isfinite(c) || !std::isfinite(r)) continue;
      const R before = c + r;
      for (; c < r / 2 && c < largest && r > smallest && d(i) * f < largest; f *= 2) c *= 2, r /= 2;
      for (; c >= r * 2 && r < largest && c > smallest && d(i) * f > smallest; f /= 2) c /= 2, r *= 2;
      if (f == R(1) || c + r >= R(0.95) * before) continue;
      changed = true;
      d(i) *= f;
      A.col(i) *= f;
      A.row(i) /= f;
    }
  }
  return d;
}

template <typename Config>
void Lib<Config>::registerEig(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  auto square = [](const Array& x, const char* name) {
    requireFloat(x, name);
    if (x.ndims() > 2 || x.rows() != x.cols()) raise("Matrix must be square", "Eigenkleid:square");
  };
  auto floatClass = [](const Array& x) { return x.is(ClassId::Single) ? ClassId::Single : ClassId::Double; };
  def("eig", [square, floatClass](In& in, Values& a, int nargout) {
    nargs(a, 1, 3);
    const bool scaled = !(a.size() == 2 && isText(a[1]) && lower(a[1].text()) == "nobalance");
    if ((a.size() > 1 && scaled) || nargout > 2) return in.callLibrary("el_eig", a, nargout);
    const Array& x = a[0];
    square(x, "eig");
    ClassId rc = floatClass(x);
    Eigen::Index n = x.rows();
    // Hermitian matrices give real eigenvalues in ascending order.
    bool hermitian = Lib::equalValues(x, O::transpose(x, true), false);
    if (hermitian) {
      return O::withFloatType(rc, x.isComplex(), [&](auto tag) -> Values {
        using T = decltype(tag);
        using R = typename real_of<T>::type;
        std::vector<T> t;
        const auto& v = asVector<T>(x, t);
        Eigen::SelfAdjointEigenSolver<Mat<T>> es(Mat<T>(Eigen::Map<const Mat<T>>(v.data(), n, n)));
        requireEigen(es, "eig");
        auto d = es.eigenvalues();
        if (nargout <= 1) return one(Array::make(rc, {n, 1}, std::vector<R>(d.data(), d.data() + d.size())));
        Mat<T> V = es.eigenvectors();
        Mat<R> D = Mat<R>::Zero(n, n);
        for (Eigen::Index k = 0; k < n; ++k) D(k, k) = d(k);
        return Values{Array::make(rc, {n, n}, std::vector<T>(V.data(), V.data() + V.size()), is_complex<T>::value),
                      Array::make(rc, {n, n}, std::vector<R>(D.data(), D.data() + D.size()))};
      });
    }
    if constexpr (!Config::complex) raise("eig: complex results are disabled in this build");
    return O::withFloatType(rc, x.isComplex(), [&](auto tag) -> Values {
      using S = decltype(tag);
      if constexpr (!Config::complex) {
        raise("eig: internal error");
      } else {
        using T = std::complex<typename real_of<S>::type>;
        using Solver =
            std::conditional_t<is_complex<S>::value, Eigen::ComplexEigenSolver<Mat<S>>, Eigen::EigenSolver<Mat<S>>>;
        std::vector<S> t;
        const auto& v = asVector<S>(x, t);
        Mat<S> A = Eigen::Map<const Mat<S>>(v.data(), n, n);
        if (!A.allFinite()) raise("eig: the matrix contains Inf or NaN", "Eigenkleid:eig:notFinite");
        Eigen::Matrix<typename real_of<S>::type, Eigen::Dynamic, 1> scale;
        if (scaled) scale = balance(A);
        const Solver es(std::as_const(A), nargout > 1);
        requireEigen(es, "eig");
        auto d = es.eigenvalues();
        Array dv = Array::make(rc, {n, 1}, std::vector<T>(d.data(), d.data() + d.size()), true);
        dv.narrowComplex();
        if (nargout <= 1) return one(dv);
        Mat<T> V = es.eigenvectors();
        if (scaled) V = scale.template cast<T>().asDiagonal() * V;
        for (Eigen::Index k = 0; k < n; ++k) V.col(k).normalize();
        Mat<T> D = Mat<T>::Zero(n, n);
        for (Eigen::Index k = 0; k < n; ++k) D(k, k) = d(k);
        Array va = Array::make(rc, {n, n}, std::vector<T>(V.data(), V.data() + V.size()), true);
        Array da = Array::make(rc, {n, n}, std::vector<T>(D.data(), D.data() + D.size()), true);
        va.narrowComplex();
        da.narrowComplex();
        return Values{va, da};
      }
    });
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryEig_H
