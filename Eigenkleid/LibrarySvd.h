// Eigenkleid: singular values and the functions that use them: norm, rank, pinv, svd.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibrarySvd_H
#define Eigenkleid_LibrarySvd_H

#include "LibraryMath.h"

namespace Eigenkleid {
namespace internal {

// Divide and conquer: faster than Jacobi rotations for large matrices, and more accurate. The options for U and V are
// chosen at run time, so that only one decomposition is compiled for each scalar type.
template <typename T>
struct DenseSvd : Eigen::BDCSVD<Mat<T>> {
  static constexpr unsigned thin = Eigen::ComputeThinU | Eigen::ComputeThinV;
  static constexpr unsigned full = Eigen::ComputeFullU | Eigen::ComputeFullV;
  explicit DenseSvd(const Mat<T>& m, unsigned options = 0) {
    this->Eigen::SVDBase<Eigen::BDCSVD<Mat<T>>>::m_computationOptions = options;
    if (m.size() == 0)
      empty(m.rows(), m.cols(), options);
    else
      this->compute(m);
  }

 private:
  // Eigen 5.0.1 cannot decompose an empty matrix.
  void empty(Eigen::Index rows, Eigen::Index cols, unsigned options) {
    Eigen::SVDBase<Eigen::BDCSVD<Mat<T>>>::allocate(rows, cols, options);
    this->m_matrixU.setIdentity();
    this->m_matrixV.setIdentity();
    this->m_nonzeroSingularValues = 0;
    this->m_isInitialized = true;
  }
};

template <typename Config>
void Lib<Config>::registerSvd(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  auto floatClass = [](const Array& x) { return x.is(ClassId::Single) ? ClassId::Single : ClassId::Double; };
  def("norm", [floatClass](In& in, Values& a, int) {
    nargs(a, 1, 3);
    const Array& x = a[0];
    requireFloat(x, "norm");
    if (x.ndims() > 2) raise("Input must be 2-D", "Eigenkleid:norm:inputMustBe2D");
    // The norm of each row or column.
    const std::string part = a.size() > 1 && isText(a.back()) ? lower(a.back().text()) : "";
    if (part == "rows" || part == "columns" || part == "cols") {
      if (a.size() > 2 && isText(a[1]) && lower(a[1].text()) != "fro" && lower(a[1].text()) != "inf")
        raise("norm: invalid combination of options", "Eigenkleid:norm:unknownNorm");
      const Eigen::Index m = x.rows(), n = x.cols(), lines = part == "rows" ? m : n;
      std::vector<double> r;
      for (Eigen::Index k = 0; k < lines; ++k) {
        std::vector<Eigen::Index> at;
        for (Eigen::Index j = 0; j < (part == "rows" ? n : m); ++j)
          at.push_back(part == "rows" ? k + j * m : j + k * m);
        Values v(a.size() > 2 && !a[1].isEmpty() ? 2 : 1);
        v[0] = X::gather(x, at, {Eigen::Index(at.size()), 1});
        if (v.size() > 1) v[1] = a[1];
        r.push_back(in.callLibrary("norm", v, 1)[0].template elementAs<double>(0));
      }
      const Dims d = part == "rows" ? Dims{lines, 1} : Dims{1, lines};
      const Array out = Array::make(ClassId::Double, d, std::move(r));
      return one(floatClass(x) == ClassId::Single ? O::convert(out, ClassId::Single) : out);
    }
    nargs(a, 1, 2);
    std::string kind = a.size() > 1 && isText(a[1]) ? lower(a[1].text()) : "";
    if (!kind.empty() && kind != "fro" && kind != "inf" && kind != "-inf")
      raise("The only matrix norms available are 1, 2, inf, and 'fro'", "Eigenkleid:norm:unknownNorm");
    if (a.size() > 1 && !isText(a[1]) && (a[1].numel() != 1 || a[1].isComplex()))
      raise("The second argument must be a real scalar or 'fro'", "Eigenkleid:norm:unknownNorm");
    double p = a.size() > 1 && !isText(a[1]) ? num(a[1]) : 2;
    if (kind == "inf") p = std::numeric_limits<double>::infinity();
    if (kind == "-inf") p = -std::numeric_limits<double>::infinity();
    std::vector<double> mag;
    mag.reserve(size_t(x.numel()));
    std::vector<std::complex<double>> tz;
    std::vector<double> td;
    if (x.isComplex())
      for (const auto& z : asVector<std::complex<double>>(x, tz)) mag.push_back(std::abs(z));
    else
      for (double v : asVector<double>(x, td)) mag.push_back(std::abs(v));
    double r = 0;
    bool vector = x.rows() == 1 || x.cols() == 1 || x.isEmpty();
    if (std::any_of(mag.begin(), mag.end(), [](double m) { return std::isnan(m); })) {
      r = std::numeric_limits<double>::quiet_NaN();
    } else if (kind == "fro" || (vector && p == 2)) {
      double scale = 0;
      for (double m : mag) scale = std::max(scale, m);
      if (scale > 0 && std::isfinite(scale)) {
        // Only squares that could overflow or underflow need a factor, a power of two that changes no digits.
        // Ref: Blue, ACM Trans. Math. Softw. 4 (1978) 15. https://doi.org/10.1145/355769.355771
        const int shift = scale > 1e130 || scale < 1e-130 ? -std::ilogb(scale) : 0;
        // The rounding errors of the squares and of their sum are kept, so the result is almost correctly rounded.
        // Ref: Dekker, Numer. Math. 18 (1971) 224. https://doi.org/10.1007/BF01397083
        double sum = 0, rest = 0;
        const auto add = [&](double v) {
          if (shift) v = std::ldexp(v, shift);
          const double t = 134217729.0 * v, high = t - (t - v), low = v - high, square = v * v;
          const double next = sum + square, part = next - sum;
          rest += ((high * high - square) + 2 * high * low + low * low) + ((sum - (next - part)) + (square - part));
          sum = next;
        };
        if (x.isComplex())
          for (const auto& z : asVector<std::complex<double>>(x, tz)) {
            add(z.real());
            add(z.imag());
          }
        else
          for (double m : mag) add(m);
        r = std::sqrt(sum + rest);
        if (shift) r = std::ldexp(r, -shift);
      } else {
        r = scale;
      }
    } else if (vector) {
      if (std::isinf(p)) {
        r = p > 0 ? 0 : std::numeric_limits<double>::infinity();
        for (double m : mag) r = p > 0 ? std::max(r, m) : std::min(r, m);
      } else if (p == 0) {
        for (double m : mag) r += m != 0;
      } else if (p == 1) {
        for (double m : mag) r += m;
      } else {
        for (double m : mag) r += std::pow(m, p);
        r = std::pow(r, 1 / p);
      }
    } else if (p == 1 || (std::isinf(p) && p > 0)) {
      Eigen::Index R = x.rows(), C = x.cols();
      if (p == 1)
        for (Eigen::Index c = 0; c < C; ++c) {
          double s = 0;
          for (Eigen::Index i = 0; i < R; ++i) s += mag[size_t(i + c * R)];
          r = std::max(r, s);
        }
      else
        for (Eigen::Index i = 0; i < R; ++i) {
          double s = 0;
          for (Eigen::Index c = 0; c < C; ++c) s += mag[size_t(i + c * R)];
          r = std::max(r, s);
        }
    } else if (p == 2) {
      r = O::withFloatType(ClassId::Double, x.isComplex(), [&](auto tag) -> Array {
            using T = decltype(tag);
            std::vector<T> t;
            const auto& v = asVector<T>(x, t);
            const Mat<T> m = Eigen::Map<const Mat<T>>(v.data(), x.rows(), x.cols());
            // The length of A * v has an error of second order in the error of the singular vector v.
            DenseSvd<T> svd(m, DenseSvd<T>::thin);
            const auto& s = svd.singularValues();
            if (!s.size() || !std::isfinite(double(s(0))) || double(s(0)) > 1e150 || double(s(0)) < 1e-150)
              return number(s.size() ? double(s(0)) : 0.0);
            const Mat<T> u = svd.matrixV().col(0);
            return number(double((m * u).norm() / u.norm()));
          }).scalarDouble();
    } else {
      raise("Only p = 1, 2, Inf and 'fro' are supported for matrices", "Eigenkleid:norm:unknownNorm");
    }
    Array out = number(r);
    return one(floatClass(x) == ClassId::Single ? O::convert(out, ClassId::Single) : out);
  });
  def("rank", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    const Array& x = a[0];
    return one(O::withFloatType(ClassId::Double, x.isComplex(), [&](auto tag) -> Array {
      using T = decltype(tag);
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      if (x.isEmpty()) return number(0);
      // A row or a column of zeros gives a singular value that is exactly 0, also with a tolerance of 0.
      Mat<T> m = Eigen::Map<const Mat<T>>(v.data(), x.rows(), x.cols());
      std::vector<Eigen::Index> rows, cols;
      for (Eigen::Index k = 0; k < m.rows(); ++k)
        if (!(m.row(k).array() == T(0)).all()) rows.push_back(k);
      for (Eigen::Index k = 0; k < m.cols(); ++k)
        if (!(m.col(k).array() == T(0)).all()) cols.push_back(k);
      if (rows.empty()) return number(0);
      if (rows.size() < size_t(m.rows()) || cols.size() < size_t(m.cols())) m = Mat<T>(m(rows, cols));
      DenseSvd<T> svd(m);
      auto s = svd.singularValues();
      double tol = a.size() > 1
                       ? num(a[1])
                       : double(std::max(x.rows(), x.cols())) * double(s(0)) * std::numeric_limits<double>::epsilon();
      double r = 0;
      for (Eigen::Index k = 0; k < s.size(); ++k) r += double(s(k)) > tol;
      return number(r);
    }));
  });
  def("pinv", [floatClass](In&, Values& a, int) {
    nargs(a, 1, 2);
    const Array& x = a[0];
    requireFloat(x, "pinv");
    if (x.ndims() > 2) raise("pinv: input must be 2-D");
    return one(O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Array {
      using T = decltype(tag);
      using R = typename real_of<T>::type;
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      DenseSvd<T> svd(Mat<T>(Eigen::Map<const Mat<T>>(v.data(), x.rows(), x.cols())), DenseSvd<T>::thin);
      auto s = svd.singularValues();
      R tol = a.size() > 1
                  ? R(num(a[1]))
                  : R(std::max(x.rows(), x.cols())) * (s.size() ? s(0) : R(0)) * std::numeric_limits<R>::epsilon();
      Eigen::Matrix<R, Eigen::Dynamic, 1> inv(s.size());
      for (Eigen::Index k = 0; k < s.size(); ++k) inv(k) = s(k) > tol ? R(1) / s(k) : R(0);
      Mat<T> r = svd.matrixV() * inv.template cast<T>().asDiagonal() * svd.matrixU().adjoint();
      return Array::make(floatClass(x), {r.rows(), r.cols()}, std::vector<T>(r.data(), r.data() + r.size()),
                         is_complex<T>::value);
    }));
  });
  def("svd", [floatClass](In&, Values& a, int nargout) {
    nargs(a, 1, 3);
    const Array& x = a[0];
    bool econ = false, vector = nargout <= 1;
    for (size_t k = 1; k < a.size(); ++k) {
      if (!isText(a[k]) && a.size() > 2)
        raise("svd: the options must be 'econ', 'vector' or 'matrix'", "Eigenkleid:svd:badOption");
      const std::string o = isText(a[k]) ? lower(a[k].text()) : "0";
      if (o == "0")  // the economy size only for more rows than columns
        econ = x.rows() > x.cols();
      else if (o == "econ")
        econ = true;
      else if (o == "vector" || o == "matrix")
        vector = o == "vector";
      else
        raise("svd: unknown option '" + o + "'", "Eigenkleid:svd:badOption");
    }
    return O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      using R = typename real_of<T>::type;
      std::vector<T> t;
      const auto& v = asVector<T>(x, t);
      const Mat<T> m = Eigen::Map<const Mat<T>>(v.data(), x.rows(), x.cols());
      ClassId rc = floatClass(x);
      if (nargout <= 1) {
        DenseSvd<T> svd(m);
        auto s = svd.singularValues();
        if (vector) return one(Array::make(rc, {s.size(), 1}, std::vector<R>(s.data(), s.data() + s.size())));
        Mat<R> S = Mat<R>::Zero(econ ? s.size() : x.rows(), econ ? s.size() : x.cols());
        for (Eigen::Index k = 0; k < s.size(); ++k) S(k, k) = s(k);
        return one(Array::make(rc, {S.rows(), S.cols()}, std::vector<R>(S.data(), S.data() + S.size())));
      }
      if (!econ) {
        checkSize({x.rows(), x.rows()});
        checkSize({x.cols(), x.cols()});
      }
      DenseSvd<T> svd(m, econ ? DenseSvd<T>::thin : DenseSvd<T>::full);
      const Mat<T>&U = svd.matrixU(), &V = svd.matrixV();
      auto s = svd.singularValues();
      Eigen::Index sr = econ ? s.size() : x.rows(), sc = econ ? s.size() : x.cols();
      Mat<R> S = Mat<R>::Zero(sr, sc);
      for (Eigen::Index k = 0; k < s.size(); ++k) S(k, k) = s(k);
      if (vector) S = Mat<R>(s);
      bool c = is_complex<T>::value;
      return Values{Array::make(rc, {U.rows(), U.cols()}, std::vector<T>(U.data(), U.data() + U.size()), c),
                    Array::make(rc, {S.rows(), S.cols()}, std::vector<R>(S.data(), S.data() + S.size())),
                    Array::make(rc, {V.rows(), V.cols()}, std::vector<T>(V.data(), V.data() + V.size()), c)};
    });
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibrarySvd_H
