// EigenKleid: dense factorizations: chol, lu.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryFactor_H
#define EigenKleid_LibraryFactor_H

#include "LibraryMath.h"

namespace EigenKleid {
namespace internal {

template <typename Config>
void Lib<Config>::registerFactor(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  auto square = [](const Array& x, const char* name) {
    requireFloat(x, name);
    if (x.ndims() > 2 || x.rows() != x.cols()) raise("Matrix must be square", "EigenKleid:square");
  };
  auto floatClass = [](const Array& x) { return x.is(ClassId::Single) ? ClassId::Single : ClassId::Double; };
  // R'*R = A from the upper triangle (or L*L' = A from the lower one); [R, p] gives the leading block when A is not
  // positive definite. Ref: Golub & Van Loan, Matrix Computations, 4th ed. (2013), Alg. 4.2.1.
  // https://doi.org/10.56021/9781421407944
  def("chol", [square, floatClass](In&, Values& a, int nargout) {
    nargs(a, 1, 3);
    if (nargout > 2) raise("chol: three outputs need a sparse matrix", "EigenKleid:chol:notSparse");
    bool lowerForm = false;
    for (size_t k = 1; k < a.size(); ++k) {
      std::string opt = isText(a[k]) ? lower(a[k].text()) : std::string();
      if (opt == "lower" || opt == "upper")
        lowerForm = opt == "lower";
      else if (opt == "vector" || opt == "matrix")
        raise("chol: the '" + opt + "' option needs a sparse matrix", "EigenKleid:chol:notSparse");
      else
        raise("chol: the option must be 'upper', 'lower', 'vector' or 'matrix'", "EigenKleid:chol:badOption");
    }
    const Array& x = a[0];
    square(x, "chol");
    return O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      using Index = Eigen::Index;
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      Index n = x.rows();
      Mat<T> A = Eigen::Map<const Mat<T>>(v.data(), n, n);
      if (lowerForm) A = Mat<T>(A.adjoint());
      Eigen::LLT<Mat<T>, Eigen::Upper> llt(A);
      Index failed = 0;
      Mat<T> R;
      if (llt.info() == Eigen::Success) {
        R = llt.matrixU();
      } else {
        // Row by row, to find the first column where A is not positive definite.
        R = Mat<T>::Zero(n, n);
        for (Index j = 0; j < n && !failed; ++j) {
          T s = A(j, j);
          for (Index i = 0; i < j; ++i) s -= Eigen::numext::conj(R(i, j)) * R(i, j);
          double d = Eigen::numext::real(s);
          if (!(d > 0)) {
            failed = j + 1;
            break;
          }
          R(j, j) = T(std::sqrt(d));
          for (Index c = j + 1; c < n; ++c) {
            T w = A(j, c);
            for (Index i = 0; i < j; ++i) w -= Eigen::numext::conj(R(i, j)) * R(i, c);
            R(j, c) = w / R(j, j);
          }
        }
        if (failed) R = Mat<T>(R.topLeftCorner(failed - 1, failed - 1));
      }
      if (failed && nargout < 2) raise("Matrix must be positive definite", "EigenKleid:posdef");
      if (lowerForm) R = Mat<T>(R.adjoint());
      Values out{Array::make(floatClass(x), {R.rows(), R.cols()}, std::vector<T>(R.data(), R.data() + R.size()),
                             is_complex<T>::value)};
      if (nargout > 1) out.push_back(number(double(failed)));
      return out;
    });
  });
  def("lu", [floatClass](In&, Values& a, int nargout) {
    nargs(a, 1, 2);
    if (nargout > 3) raise("lu: more than three outputs need a sparse matrix", "EigenKleid:lu:notSparse");
    const Array& x = a[0];
    const std::string opt = a.size() > 1 && isText(a[1]) ? lower(a[1].text()) : a.size() > 1 ? "" : "matrix";
    if (opt.empty()) raise("lu: a pivot threshold needs a sparse matrix", "EigenKleid:lu:notSparse");
    if (opt != "vector" && opt != "matrix")
      raise("lu: the option must be 'vector' or 'matrix'", "EigenKleid:lu:badOption");
    if (x.ndims() > 2) raise("lu: A must be a 2-D matrix", "EigenKleid:lu:notMatrix");
    return O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      const Eigen::Index m = x.rows(), n = x.cols(), k = std::min(m, n);
      checkSize({m, nargout > 2 && opt == "matrix" ? m : 1});
      Mat<T> LU = Eigen::Map<const Mat<T>>(v.data(), m, n);
      std::vector<Eigen::Index> row(static_cast<size_t>(m));  // row[i] of A is row i of L * U
      std::iota(row.begin(), row.end(), Eigen::Index(0));
      if (k > 0) {
        // The square part first; the rest of a wide matrix follows from L.
        const Eigen::Index wide = n - k;
        Mat<T> rest = LU.rightCols(wide);
        if (m == n || wide > 0) {
          const Eigen::PartialPivLU<Mat<T>> lu(LU.leftCols(k));
          for (Eigen::Index i = 0; i < m; ++i) row[size_t(lu.permutationP().indices()(i))] = i;
          rest = lu.permutationP() * rest;
          LU.leftCols(k) = lu.matrixLU();
          LU.leftCols(k).template triangularView<Eigen::UnitLower>().solveInPlace(rest);
          LU.rightCols(wide) = rest;
        } else {
          for (Eigen::Index j = 0; j < k; ++j) {
            Eigen::Index p = 0;
            LU.col(j).tail(m - j).cwiseAbs().maxCoeff(&p);
            if (p > 0) {
              LU.row(j).swap(LU.row(j + p));
              std::swap(row[size_t(j)], row[size_t(j + p)]);
            }
            if (LU(j, j) == T(0)) continue;
            LU.col(j).tail(m - j - 1) /= LU(j, j);
            LU.bottomRightCorner(m - j - 1, n - j - 1).noalias() -=
                LU.col(j).tail(m - j - 1) * LU.row(j).tail(n - j - 1);
          }
        }
      }
      Mat<T> L = LU.leftCols(k), U = LU.topRows(k);
      L.template triangularView<Eigen::Upper>().setZero();
      L.diagonal().setOnes();
      U.template triangularView<Eigen::StrictlyLower>().setZero();
      ClassId rc = floatClass(x);
      bool c = is_complex<T>::value;
      auto mk = [&](const Mat<T>& m) {
        return Array::make(rc, {m.rows(), m.cols()}, std::vector<T>(m.data(), m.data() + m.size()), c);
      };
      if (nargout <= 1) return one(mk(LU));
      if (nargout == 2) {
        Mat<T> inOrder(m, k);
        for (Eigen::Index i = 0; i < m; ++i) inOrder.row(row[size_t(i)]) = L.row(i);
        return Values{mk(inOrder), mk(U)};
      }
      if (opt == "vector") {
        std::vector<double> p;
        for (Eigen::Index i : row) p.push_back(double(i + 1));
        return Values{mk(L), mk(U), Array::make(ClassId::Double, {m, 1}, std::move(p))};
      }
      Mat<T> P = Mat<T>::Zero(m, m);
      for (Eigen::Index i = 0; i < m; ++i) P(i, row[size_t(i)]) = T(1);
      return Values{mk(L), mk(U), mk(P)};
    });
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryFactor_H
