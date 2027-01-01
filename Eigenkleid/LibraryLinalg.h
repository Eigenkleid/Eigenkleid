// Eigenkleid: inverses, determinants and matrix structure.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryLinalg_H
#define Eigenkleid_LibraryLinalg_H

#include "LibraryMath.h"

namespace Eigenkleid {
namespace internal {

// The reciprocal of the condition number in the 1-norm of a matrix without NaN, from an estimate; exactly 0 for a pivot
// of zero. Infinite elements can give NaN in Eigen 5.0.1.
template <typename T>
double reciprocalCondition(const Eigen::PartialPivLU<Mat<T>>& lu) {
  const double r = (lu.matrixLU().diagonal().array() == T(0)).any() ? 0 : double(lu.rcond());
  return std::isnan(r) ? 0 : r;
}

template <typename Config>
void Lib<Config>::registerLinalg(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  auto square = [](const Array& x, const char* name) {
    requireFloat(x, name);
    if (x.ndims() > 2 || x.rows() != x.cols()) raise("Matrix must be square", "Eigenkleid:square");
  };
  auto floatClass = [](const Array& x) { return x.is(ClassId::Single) ? ClassId::Single : ClassId::Double; };
  // [X, r] = inv(A), where r is the reciprocal of the condition number in the 1-norm.
  def("inv", [square, floatClass](In& in, Values& a, int nargout) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    square(x, "inv");
    double rcond = std::numeric_limits<double>::infinity();
    Values out{O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Array {
      using T = decltype(tag);
      using R = typename real_of<T>::type;
      constexpr R inf = std::numeric_limits<R>::infinity(), nan = std::numeric_limits<R>::quiet_NaN();
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      const Eigen::Index n = x.rows();
      const Eigen::Map<const Mat<T>> m(v.data(), n, n);
      const auto make = [&](const Mat<T>& r) {
        Array o =
            Array::make(floatClass(x), {n, n}, std::vector<T>(r.data(), r.data() + r.size()), is_complex<T>::value);
        if (rcond == 0) o.narrowComplex();
        return o;
      };
      if (n == 0) return make(m);
      if (m.hasNaN()) {
        rcond = std::numeric_limits<double>::quiet_NaN();
        if (n > 1 && nargout < 2) in.warnSingular(rcond);
        if constexpr (is_complex<T>::value)
          return make(Mat<T>::Constant(n, n, T(nan, nan)));
        else
          return make(Mat<T>::Constant(n, n, nan));
      }
      if (n == 1 && v[0] != T(0)) {
        const bool finite = std::isfinite(double(std::abs(v[0])));
        rcond = finite ? 1 : 0;
        return make(Mat<T>::Constant(1, 1, finite ? T(1) / v[0] : T(0)));
      }
      Mat<T> r;
      // As in GNU Octave: the limit is half of that for a division.
      const auto check = [&] {
        if (nargout < 2 && R(1) + R(rcond) == R(1)) in.warnSingular(rcond);
      };
      if (m.isDiagonal(R(0)) && (m.diagonal().array() != T(0)).all() && m.allFinite()) {
        r = m.diagonal().cwiseInverse().asDiagonal();
        rcond = double(m.diagonal().cwiseAbs().minCoeff()) / double(m.diagonal().cwiseAbs().maxCoeff());
        check();
        return make(r);
      }
      const bool hermitian = m == m.adjoint();
      if (hermitian && (m.diagonal().real().array() > R(0)).all()) {
        // A positive definite matrix needs less work, and the result is exactly Hermitian.
        const Eigen::LLT<Mat<T>> llt(m);
        if (llt.info() == Eigen::Success && (rcond = double(llt.rcond())) > 0) {
          check();
          const Mat<T> w = llt.matrixL().solve(Mat<T>::Identity(n, n));
          r = Mat<T>::Zero(n, n);
          r.template selfadjointView<Eigen::Lower>().rankUpdate(w.adjoint());
          r = Mat<T>(r.template selfadjointView<Eigen::Lower>());
        }
      }
      if (r.size() == 0) {
        const Eigen::PartialPivLU<Mat<T>> lu(m);
        rcond = reciprocalCondition<T>(lu);
        check();
        if (rcond == 0) return make(Mat<T>::Constant(n, n, T(inf)));
        r = lu.inverse();
        if (hermitian) r = (r + r.adjoint().eval()) / T(2);  // as the inverse of a Hermitian matrix is
      }
      if (nargout > 1) {  // no estimate is needed now
        const auto norm = [](const auto& q) { return double(q.cwiseAbs().colwise().sum().maxCoeff()); };
        rcond = 1 / (norm(m) * norm(r));
      }
      return make(r);
    })};
    if (nargout > 1) out.push_back(O::convert(number(rcond), floatClass(x)));
    return out;
  });
  // GNU Octave gives 0 for a matrix with NaN, but NaN as the second output of inv.
  def("rcond", [square, floatClass](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array x = a[0].is(ClassId::Logical) ? O::convert(a[0], ClassId::Double) : a[0];
    square(x, "rcond");
    double r = std::numeric_limits<double>::infinity();
    if (!x.isEmpty())
      O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Array {
        using T = decltype(tag);
        std::vector<T> t;
        const Eigen::Map<const Mat<T>> m(asVector<T>(x, t).data(), x.rows(), x.cols());
        r = m.hasNaN() ? std::numeric_limits<double>::quiet_NaN()
                       : reciprocalCondition<T>(Eigen::PartialPivLU<Mat<T>>(m));
        return Array();
      });
    return one(O::convert(number(r), floatClass(x)));
  });
  // [d, r] = det(A), where r is the reciprocal of the condition number.
  def("det", [square, floatClass](In& in, Values& a, int nargout) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    square(x, "det");
    Values out{O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Array {
      using T = decltype(tag);
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      Eigen::Index n = x.rows();
      T d = n == 0 ? T(1) : Eigen::Map<const Mat<T>>(v.data(), n, n).partialPivLu().determinant();
      Array r = Array::make(floatClass(x), {1, 1}, std::vector<T>{d}, is_complex<T>::value);
      r.narrowComplex();
      return r;
    })};
    if (nargout > 1) out.push_back(O::convert(in.callLibrary("rcond", Values{x}, 1)[0], floatClass(x)));
    return out;
  });
  def("magic", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (a[0].numel() != 1 || num(a[0], "N") < 0)
      raise("N must be a non-negative integer scalar", "Eigenkleid:magic:invalidN");
    const Eigen::Index n = count(Array::scalar(std::floor(num(a[0], "N"))));
    checkSize({n, n});
    std::vector<double> m(size_t(n * n));
    auto at = [&](Eigen::Index i, Eigen::Index j) -> double& { return m[size_t(i + j * n)]; };
    if (n == 2) {
      m = {1, 4, 3, 2};  // as RunMat; Octave has the rows exchanged
    } else if (n % 2 == 1) {
      for (Eigen::Index i = 0; i < n; ++i)
        for (Eigen::Index j = 0; j < n; ++j) {
          Eigen::Index I = i + 1, J = j + 1;
          Eigen::Index A = (I + J - (n + 3) / 2 + 2 * n) % n, B = (I + 2 * J - 2 + 2 * n) % n;
          at(i, j) = double(n * A + B + 1);
        }
    } else if (n % 4 == 0) {
      for (Eigen::Index i = 0; i < n; ++i)
        for (Eigen::Index j = 0; j < n; ++j) {
          double v = double(i * n + j + 1);
          bool keep = (((i + 1) % 4) / 2) == (((j + 1) % 4) / 2);
          at(i, j) = keep ? double(n * n) + 1 - v : v;
        }
    } else if (n > 0) {
      Eigen::Index p = n / 2, k = (n - 2) / 4;
      std::vector<double> q(size_t(p * p));
      for (Eigen::Index i = 0; i < p; ++i)
        for (Eigen::Index j = 0; j < p; ++j) {
          Eigen::Index I = i + 1, J = j + 1;
          Eigen::Index A = (I + J - (p + 3) / 2 + 2 * p) % p, B = (I + 2 * J - 2 + 2 * p) % p;
          q[size_t(i + j * p)] = double(p * A + B + 1);
        }
      double pp = double(p * p);
      for (Eigen::Index i = 0; i < p; ++i)
        for (Eigen::Index j = 0; j < p; ++j) {
          double v = q[size_t(i + j * p)];
          at(i, j) = v;
          at(i + p, j + p) = v + pp;
          at(i, j + p) = v + 2 * pp;
          at(i + p, j) = v + 3 * pp;
        }
      std::vector<Eigen::Index> cols;
      for (Eigen::Index j = 0; j < k; ++j) cols.push_back(j);
      for (Eigen::Index j = n - k + 1; j < n; ++j) cols.push_back(j);
      for (Eigen::Index i = 0; i < p; ++i)
        for (Eigen::Index c : cols) std::swap(at(i, c), at(i + p, c));
      std::swap(at(k, 0), at(k + p, 0));
      std::swap(at(k, k), at(k + p, k));
    }
    return one(Array::make(ClassId::Double, {n, n}, std::move(m)));
  });
  def("trace", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    if (a[0].ndims() > 2 || a[0].rows() != a[0].cols()) raise("Matrix must be square", "Eigenkleid:square");
    Values d{a[0]};
    Array diagonal = in.callLibrary("diag", d, 1)[0];
    Values s{diagonal};
    return in.callLibrary("sum", s, 1);
  });
  // diag(v, k), diag(A, k), and diag(v, m, n) for an m-by-n matrix.
  def("diag", [](In&, Values& a, int) {
    nargs(a, 1, 3);
    const Array& x = a[0];
    if (a.size() == 3) {
      if (!x.isVector()) raise("diag: V must be a vector", "Eigenkleid:diag:badInput");
      if (num(a[1]) < 0 || num(a[2]) < 0) raise("diag: the size must not be negative", "Eigenkleid:diag:badInput");
      const Eigen::Index m = count(a[1]), n = count(a[2]);
      Array r = Array::zeros(x.classId(), {m, n}, x.isComplex());
      std::vector<Eigen::Index> dst, src;
      for (Eigen::Index i = 0; i < std::min({x.numel(), m, n}); ++i) {
        src.push_back(i);
        dst.push_back(i * (m + 1));
      }
      if (!src.empty()) Indexing<Config>::scatter(r, dst, X::gather(x, src, {Eigen::Index(src.size()), 1}));
      return one(r);
    }
    Eigen::Index k = a.size() > 1 ? diagonal(a[1]) : 0;
    requireZero(x, "diag");
    if (x.ndims() > 2) raise("First input must be 2-D", "Eigenkleid:diag:firstInputMustBe2D");
    if (x.rows() == 1 || x.cols() == 1) {
      Eigen::Index n = x.numel(), m = n + std::abs(k);
      Array r = Array::zeros(x.classId(), {m, m}, x.isComplex());
      std::vector<Eigen::Index> dst;
      for (Eigen::Index i = 0; i < n; ++i) dst.push_back(k >= 0 ? i + (i + k) * m : (i - k) + i * m);
      Indexing<Config>::scatter(r, dst, x);
      return one(r);
    }
    std::vector<Eigen::Index> src;
    for (Eigen::Index i = std::max<Eigen::Index>(-k, 0); i < std::min(x.rows(), x.cols() - k); ++i)
      src.push_back(i + (i + k) * x.rows());
    Array d = Indexing<Config>::gather(x, src, {Eigen::Index(src.size()), 1});
    d.narrowComplex();
    return one(d);
  });
  auto triangle = [&](const char* name, bool upper) {
    def(name, [name, upper](In&, Values& a, int) {
      nargs(a, 1, 2);
      Array x = a[0];
      Eigen::Index k = a.size() > 1 ? diagonal(a[1]) : 0;
      requireZero(x, name);
      if (x.ndims() > 2) raise("First input must be 2-D");
      std::vector<Eigen::Index> dst;
      const Eigen::Index cols = x.isEmpty() ? 0 : x.cols();
      for (Eigen::Index j = 0; j < cols; ++j)
        for (Eigen::Index i = 0; i < x.rows(); ++i)
          if (upper ? (j - i < k) : (j - i > k)) dst.push_back(i + j * x.rows());
      Indexing<Config>::scatter(x, dst, Array::zeros(x.classId(), {1, 1}, x.isComplex()));
      return one(x);
    });
  };
  triangle("triu", true);
  triangle("tril", false);
  // True when all nonzeros lie in the band lo below and up above the diagonal; false for N-D, char, cell and the like.
  auto inBand = [](const Array& x, double lo, double up) {
    if (!(isNumericClass(x.classId()) || x.is(ClassId::Logical)) || x.ndims() > 2) return false;
    Eigen::Index m = x.rows(), n = x.cols();
    auto ok = [&](Eigen::Index k) {
      return double(k / m) - double(k % m) <= up && double(k % m) - double(k / m) <= lo;
    };
    if (x.isSparse()) {
      const std::vector<SparsePos> p = SparseOps<Config>::pattern(x);
      return std::all_of(p.begin(), p.end(), [&](const SparsePos& q) {
        return double(q.second - q.first) <= up && double(q.first - q.second) <= lo;
      });
    }
    if (x.isComplex()) {
      std::vector<std::complex<double>> v = x.convertedTo<std::complex<double>>();
      for (Eigen::Index k = 0; k < m * n; ++k)
        if (v[size_t(k)] != 0.0 && !ok(k)) return false;
    } else {
      std::vector<double> v = x.convertedTo<double>();
      for (Eigen::Index k = 0; k < m * n; ++k)
        if (v[size_t(k)] != 0 && !ok(k)) return false;
    }
    return true;
  };
  const double inf = std::numeric_limits<double>::infinity();
  def("istriu", [inBand, inf](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (isIntegerClass(a[0].classId()))
      raise("istriu: integer input is not supported", "Eigenkleid:istriu:integerInput");
    return one(Array::logical(inBand(a[0], 0, inf)));
  });
  def("istril", [inBand, inf](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (isIntegerClass(a[0].classId()))
      raise("istril: integer input is not supported", "Eigenkleid:istril:integerInput");
    return one(Array::logical(inBand(a[0], inf, 0)));
  });
  def("isdiag", [inBand](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (isIntegerClass(a[0].classId()))
      raise("isdiag: integer input is not supported", "Eigenkleid:isdiag:integerInput");
    return one(Array::logical(inBand(a[0], 0, 0)));
  });
  def("isbanded", [inBand](In&, Values& a, int) {
    nargs(a, 3, 3);
    if (isIntegerClass(a[0].classId()))
      raise("isbanded: integer input is not supported", "Eigenkleid:isbanded:integerInput");
    double b[2];
    for (int k = 0; k < 2; ++k) {
      const Array& v = a[size_t(k + 1)];
      if (!isArithmeticClass(v.classId()) || v.numel() != 1 || v.isComplex() || !(v.elementAs<double>(0) >= 0) ||
          v.elementAs<double>(0) != std::floor(v.elementAs<double>(0)))
        raise("isbanded: lower and upper must be nonnegative integers", "Eigenkleid:isbanded:badBandwidth");
      b[k] = v.elementAs<double>(0);
    }
    return one(Array::logical(inBand(a[0], b[0], b[1])));
  });
  def("kron", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    const Array &x = a[0], &y = a[1];
    if (x.ndims() > 2 || y.ndims() > 2) raise("kron: inputs must be 2-D");
    checkSize({x.rows(), y.rows(), x.cols(), y.cols()});
    const Eigen::Index R = numelOf({x.rows(), y.rows()}), C = numelOf({x.cols(), y.cols()});
    std::vector<Eigen::Index> si, sj;
    std::vector<double> out;
    Array xr, yr;
    std::vector<Array> pieces;
    Array prod =
        O::elementwise(syntax::Op::EMul, Array::zeros(ClassId::Double, {0, 0}), Array::zeros(ClassId::Double, {0, 0}));
    (void)prod;
    // Each element of the result is x(i1,j1) * y(i2,j2).
    std::vector<Eigen::Index> ix, iy;
    for (Eigen::Index c = 0; R > 0 && c < C; ++c, pollInterrupt())
      for (Eigen::Index r = 0; r < R; ++r) {
        ix.push_back(r / y.rows() + (c / y.cols()) * x.rows());
        iy.push_back(r % y.rows() + (c % y.cols()) * y.rows());
      }
    Array gx = Indexing<Config>::gather(x, ix, {R, C}), gy = Indexing<Config>::gather(y, iy, {R, C});
    return one(O::elementwise(syntax::Op::EMul, gx, gy));
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryLinalg_H
