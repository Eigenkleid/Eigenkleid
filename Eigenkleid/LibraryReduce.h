// Eigenkleid: reductions, searching, sorting and sets.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryReduce_H
#define Eigenkleid_LibraryReduce_H

#include "LibraryMath.h"

namespace Eigenkleid {
namespace internal {

// One saturating step of a sum or product.
template <typename T>
auto saturatingStep(bool product) {
  return [product](T p, T e) {
    using Limits = std::numeric_limits<T>;
    if constexpr (is_int64<T>::value)
      return product ? Exact<T>::mul(p, e) : Exact<T>::add(p, e);
    else if (product)
      return T(std::clamp(double(p) * double(e), double(Limits::min()), double(Limits::max())));
    else
      return T(std::clamp(int64_t(p) + int64_t(e), int64_t(Limits::min()), int64_t(Limits::max())));
  };
}

template <typename Config>
void Lib<Config>::registerReduce(In& in) {
  using B = typename In::Builtin;
  using M = MathHelpers<Config>;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  // ---- reductions ----
  // sum and prod: integer and single inputs keep their class; others become double.
  auto sumLike = [&](const char* name, bool product) {
    def(name, [product](In&, Values& a, int) {
      nargs(a, 1, 4);
      if (!isArithmeticClass(a[0].classId()))
        raise(std::string("Invalid data type. Argument must be numeric, char or logical"));
      ReduceOptions opt = reduceOptions(a, a[0], false);
      const Array x = opt.outType == "double" && a[0].is(ClassId::Single) ? O::convert(a[0], ClassId::Double) : a[0];
      bool zeroByZero = x.ndims() == 2 && x.rows() == 0 && x.cols() == 0 && !opt.haveDim;
      ClassId rc = x.is(ClassId::Single) ? ClassId::Single : ClassId::Double;
      if (opt.outType == "double") rc = ClassId::Double;
      if (opt.outType == "native" && x.classId() != ClassId::Char) rc = x.classId();
      return reduceOver(x, opt.dims, [&](const Array& y, size_t dim) {
        if constexpr (Config::integers)
          if (isIntegerClass(rc) && !zeroByZero)
            return one(O::withIntType(rc, [&](auto tag) {
              Dims out;
              auto r = M::reduce(y.data<decltype(tag)>(), y.dims(), dim, decltype(tag)(product),
                                 saturatingStep<decltype(tag)>(product), out);
              return Array::make(rc, out, std::move(r));
            }));
        return one(O::withFloatType(
            y.is(ClassId::Single) ? ClassId::Single : ClassId::Double, y.isComplex(), [&](auto tag) -> Array {
              using T = decltype(tag);
              std::vector<T> t;
              const auto& v = asVector<T>(y, t);
              bool omit = opt.omitNan;
              Dims out;
              std::vector<T> r = zeroByZero ? std::vector<T>{T(product ? 1 : 0)}
                                 : !product ? M::pairwiseSum(v, y.dims(), dim, omit, out)
                                            : M::reduce(
                                                  v, y.dims(), dim, T(product ? 1 : 0),
                                                  [product, omit](const T& acc, const T& e) {
                                                    if (omit && M::isNaN(e)) return acc;
                                                    return product ? internal::product(acc, e) : T(acc + e);
                                                  },
                                                  out);
              if (zeroByZero) out = {1, 1};
              Array res = Array::make(isFloatClass(rc) ? rc : ClassId::Double, out, std::move(r), is_complex<T>::value);
              res.narrowComplex();
              return isFloatClass(rc) ? res : O::convert(res, rc);
            }));
      });
    });
  };
  sumLike("sum", false);
  sumLike("prod", true);
  def("mean", [](In& in, Values& a, int) {
    nargs(a, 1, 6);
    const Array& x = a[0];
    if (x.is(ClassId::Object) && a.size() < 3) return in.callLibrary("el_objectmean", a, 1);
    if (!isArithmeticClass(x.classId())) raise("Invalid data type. First argument must be numeric or logical");
    ReduceOptions opt = reduceOptions(a, x, true);
    ClassId rc = x.is(ClassId::Single) ? ClassId::Single : ClassId::Double;
    if (opt.outType == "double") rc = ClassId::Double;
    if (opt.outType == "native") {
      if (x.is(ClassId::Char))
        raise("Native output type is not supported for char input", "Eigenkleid:mean:nativeChar");
      if (!x.is(ClassId::Logical)) rc = x.classId();  // the mean of logicals is a double, as in Octave and RunMat
    }
    if (x.ndims() == 2 && x.rows() == 0 && x.cols() == 0 && !opt.haveDim)
      return one(O::convert(number(std::numeric_limits<double>::quiet_NaN()), isFloatClass(rc) ? rc : ClassId::Double));
    Array xd = isFloatClass(x.classId()) ? x : O::convert(x, ClassId::Double);
    Array w = opt.weights;
    if (!w.isEmpty() || opt.haveWeights) {
      if (!isFloatClass(w.classId()) || w.isComplex())
        raise("Weights must be a real double or single array", "Eigenkleid:mean:invalidWeights");
      for (double e : w.convertedTo<double>())
        if (!(e >= 0)) raise("Weights must not be negative or NaN", "Eigenkleid:mean:invalidWeights");
      if (w.dims() != x.dims()) {
        if (opt.dims.size() != 1 || !w.isVector() || w.numel() != x.dim(opt.dims[0]))
          raise("Weights must have the size of the input, or be a vector with the length of the operating dimension",
                "Eigenkleid:mean:invalidWeightsSize");
        Dims wd(std::max(x.dims().size(), opt.dims[0] + 1), 1);
        wd[opt.dims[0]] = w.numel();
        w.reshape(wd);
      }
    }
    Array num = w.isEmpty() ? xd : O::elementwise(syntax::Op::EMul, xd, w);
    std::vector<double> dd;
    for (size_t d : opt.dims) dd.push_back(double(d + 1));
    Array dimsValue = Array::make(ClassId::Double, {1, Eigen::Index(dd.size())}, std::move(dd));
    auto total = [&](const Array& v) {
      Values s{v, dimsValue};
      if (opt.omitNan) s.push_back(Array::charRow("omitnan"));
      return in.callLibrary("sum", s, 1)[0];
    };
    Array den;
    if (opt.omitNan) {
      Array present = O::convert(O::logicalNot(in.callLibrary("isnan", Values{xd}, 1)[0]), ClassId::Double);
      den = total(w.isEmpty() ? present : O::elementwise(syntax::Op::EMul, present, w));
    } else if (!w.isEmpty()) {
      den = total(O::elementwise(syntax::Op::Add, Array::zeros(ClassId::Double, x.dims()), w));
    } else {
      double n = 1;
      for (size_t d : opt.dims) n *= double(x.dim(d));
      den = number(n);
    }
    Array r = O::elementwise(syntax::Op::EDiv, total(num), den);
    if (rc != ClassId::Double && rc != r.classId()) r = O::convert(r, rc);
    return one(r);
  });
  auto anyAll = [&](const char* name, bool isAll) {
    def(name, [isAll](In&, Values& a, int) {
      nargs(a, 1, 2);
      const Array& x = a[0];
      if (!isArithmeticClass(x.classId())) raise("Input must be numeric, char or logical");
      bool zeroByZero = x.ndims() == 2 && x.rows() == 0 && x.cols() == 0 && a.size() == 1;
      if (zeroByZero) return one(boolean(isAll));
      std::vector<size_t> dims = a.size() > 1 ? dimsArg(a[1], x) : std::vector<size_t>{defaultDim(x)};
      return reduceOver(x, dims, [isAll](const Array& y, size_t dim) {
        std::vector<uint8_t> v(static_cast<size_t>(y.numel()));
        if (y.isComplex()) {
          auto c = y.convertedTo<std::complex<double>>();
          for (size_t k = 0; k < c.size(); ++k) v[k] = c[k] != 0.0 && (isAll || c[k] == c[k]);  // any ignores NaN
        } else {
          auto c = y.convertedTo<double>();
          for (size_t k = 0; k < c.size(); ++k) v[k] = c[k] != 0 && (isAll || c[k] == c[k]);
        }
        Dims out;
        std::vector<uint8_t> r = M::reduce(
            v, y.dims(), dim, uint8_t(isAll ? 1 : 0),
            [isAll](uint8_t acc, uint8_t e) { return uint8_t(isAll ? (acc && e) : (acc || e)); }, out);
        return one(Array::make(ClassId::Logical, out, std::move(r)));
      });
    });
  };
  anyAll("any", false);
  anyAll("all", true);
  auto cumLike = [&](const char* name, bool product) {
    def(name, [product, name](In&, Values& a, int) {
      nargs(a, 1, 4);
      Array x = a[0];
      std::vector<size_t> dims{defaultDim(x)};
      bool reverse = false, omit = false;
      for (size_t k = 1; k < a.size(); ++k) {
        const std::string o = isText(a[k]) ? lower(a[k].text()) : "all";
        if (k == 1 && o == "all")
          dims = dimsArg(a[k], x);
        else if (o == "forward" || o == "reverse")
          reverse = o == "reverse";
        else if (o == "omitnan" || o == "omitmissing" || o == "includenan" || o == "includemissing")
          omit = o[0] == 'o';
        else
          raise(std::string(name) + ": invalid option", "Eigenkleid:" + std::string(name) + ":invalidOption");
      }
      const size_t dim = mergeInPlace(x, dims);
      const auto turned = [&](const Array& r) { return one(reverse ? flip(r, dim) : r); };
      if (reverse) x = flip(x, dim);
      ClassId rc = isIntegerClass(x.classId()) || x.is(ClassId::Single) ? x.classId() : ClassId::Double;
      if constexpr (Config::integers)
        if (isIntegerClass(rc))
          return turned(O::withIntType(rc, [&](auto tag) {
            return Array::make(
                rc, x.dims(),
                M::cumulate(x.data<decltype(tag)>(), x.dims(), dim, saturatingStep<decltype(tag)>(product)));
          }));
      return turned(O::withFloatType(
          x.is(ClassId::Single) ? ClassId::Single : ClassId::Double, x.isComplex(), [&](auto tag) -> Array {
            using T = decltype(tag);
            std::vector<T> t;
            const std::vector<T>* v = &asVector<T>(x, t);
            if (omit) {
              if (v != &t) t = *v;
              for (T& e : t)
                if (M::isNaN(e)) e = T(product ? 1 : 0);
              v = &t;
            }
            std::vector<T> r = M::cumulate(*v, x.dims(), dim, [product](const T& p, const T& e) {
              return product ? internal::product(p, e) : T(p + e);
            });
            Array res =
                Array::make(isFloatClass(rc) ? rc : ClassId::Double, x.dims(), std::move(r), is_complex<T>::value);
            return isIntegerClass(rc) ? O::convert(res, rc) : res;
          }));
    });
  };
  cumLike("cumsum", false);
  cumLike("cumprod", true);

  // diff(X, n, dim): differences along dim; without dim, diff(X, n) is diff(diff(X, n - 1)).
  def("diff", [](In&, Values& a, int) {
    nargs(a, 1, 3);
    Array x = a[0];
    if (!isArithmeticClass(x.classId()) || x.is(ClassId::Char))
      raise("diff: X must be numeric or logical", "Eigenkleid:diff:badType");
    Eigen::Index n = 1;
    if (a.size() > 1 && !a[1].isEmpty()) {
      const Array& k = a[1];
      double d = isArithmeticClass(k.classId()) && k.numel() == 1 && !k.isComplex() ? k.elementAs<double>(0) : -1;
      if (!(d >= 0) || d != std::floor(d))
        raise("diff: the order must be a nonnegative integer scalar", "Eigenkleid:diff:badOrder");
      n = Eigen::Index(std::min(d, 9e15));
    }
    const bool fixedDim = a.size() > 2;
    const size_t fixed = fixedDim ? dimArg(a[2]) : 0;
    if (n == 0) return one(x);
    if (x.is(ClassId::Logical)) x = O::convert(x, ClassId::Double);
    for (Eigen::Index step = 0, take = 1; step < n; step += take) {
      if (!fixedDim && x.numel() == 1) return one(Array::zeros(x.classId(), {0, 0}));
      size_t d = fixedDim ? fixed : defaultDim(x);
      Dims dims = x.dims();
      if (dims.size() <= d) dims.resize(d + 1, 1);
      Eigen::Index len = dims[d];
      Eigen::Index inner = 1, outer = 1;
      for (size_t k = 0; k < d; ++k) inner *= dims[k];
      for (size_t k = d + 1; k < dims.size(); ++k) outer *= dims[k];
      Dims out = dims;
      // Without elements, all steps down to the length 1 are one.
      if (x.isEmpty()) take = std::min(n - step, std::max<Eigen::Index>(len - 1, 1));
      out[d] = std::max<Eigen::Index>(len - take, 0);
      if (numelOf(out) == 0) outer = 0;
      std::vector<Eigen::Index> hi, lo;
      hi.reserve(size_t(numelOf(out)));
      lo.reserve(size_t(numelOf(out)));
      for (Eigen::Index o = 0; o < outer; ++o)
        for (Eigen::Index j = 0; j + 1 < len; ++j)
          for (Eigen::Index i = 0; i < inner; ++i) {
            hi.push_back(i + (j + 1) * inner + o * inner * len);
            lo.push_back(i + j * inner + o * inner * len);
          }
      Dims before = x.dims();
      x = O::binary(syntax::Op::Sub, X::gather(x, hi, out), X::gather(x, lo, out));
      if (x.numel() == 0 && x.dims() == before) break;
    }
    return one(x);
  });
  // max and min: reduction with index output, or elementwise with two arrays. Trailing options: the NaN flag ('omitnan'
  // is the default), 'linear' for the index output, and 'ComparisonMethod' with 'auto', 'real' or 'abs'.
  auto extreme = [&](const char* name, bool isMax) {
    def(name, [isMax, name](In&, Values& a, int nargout) {
      nargs(a, 1, 7);
      const std::string id = "Eigenkleid:" + std::string(name);
      const auto isOption = [](const Array& v) {
        static const std::set<std::string> names = {"omitnan",        "omitmissing", "includenan",
                                                    "includemissing", "linear",      "comparisonmethod"};
        return isText(v) && names.count(lower(v.text())) > 0;
      };
      size_t nin = 1;
      while (nin < a.size() && !isOption(a[nin]) && !(nin == 2 && isText(a[nin]) && lower(a[nin].text()) != "all") &&
             nin < 3)
        ++nin;
      bool includeNan = false, linear = false;
      std::string method = "auto";
      for (size_t k = nin; k < a.size(); ++k) {
        if (!isOption(a[k]))
          raise(isText(a[k]) ? "Invalid option '" + a[k].text() + "'" : std::string(name) + ": invalid option",
                id + ":unknownOption");
        const std::string s = lower(a[k].text());
        if (s == "linear") {
          linear = true;
        } else if (s == "comparisonmethod") {
          method = ++k < a.size() && isText(a[k]) ? lower(a[k].text()) : "";
          if (method != "auto" && method != "real" && method != "abs")
            raise(std::string(name) + ": the comparison method must be 'auto', 'real' or 'abs'", id + ":badMethod");
        } else {
          includeNan = s[0] == 'i';
        }
      }
      const Array& x = a[0];
      const bool reduction =
          nin == 1 || (nin > 1 && a[1].is(ClassId::Double) && a[1].dims() == Dims{0, 0} && (nin > 2 || a.size() > nin));
      // Order of complex numbers: by magnitude and then by angle, or by real and then by imaginary part.
      const auto keyOf = [method](const std::complex<double>& z) {
        return method == "real" ? std::make_pair(z.real(), z.imag()) : std::make_pair(std::abs(z), std::arg(z));
      };
      const auto isNaN = [](const std::complex<double>& z) { return std::isnan(z.real()) || std::isnan(z.imag()); };
      if (!reduction && linear)
        raise(std::string("'linear' is not supported with two input arrays"), id + ":linearNotSupported");
      if (!reduction && (x.isComplexInteger() || (nin > 1 && a[1].isComplexInteger())))
        Array::complexIntegerUnsupported();
      if (!reduction && nin == 2) {
        if (nargout > 1)
          raise(std::string(name) + " with two matrices to compare and two output arguments is not supported",
                id + ":TwoInTwoOutCaseNotSupported");
        if (!isArithmeticClass(x.classId()) || !isArithmeticClass(a[1].classId()))
          raise(std::string("Invalid data type. Inputs to ") + name + " must be numeric, char or logical",
                id + ":invalidType");
        const bool logical = x.is(ClassId::Logical) && a[1].is(ClassId::Logical);
        const ClassId rc = logical ? ClassId::Logical : O::arithClass(x, a[1], name);
        if constexpr (Config::complex)
          if (x.isComplex() || a[1].isComplex() || method == "abs") {
            using Cx = std::complex<double>;
            const std::vector<Cx> A = x.convertedTo<Cx>(), Bv = a[1].convertedTo<Cx>();
            Dims d;
            std::vector<Cx> r = broadcast<Cx>(A, x.dims(), Bv, a[1].dims(), d, name, [&](const Cx& p, const Cx& q) {
              if (isNaN(p)) return includeNan ? p : q;
              if (isNaN(q)) return includeNan ? q : p;
              return (isMax ? keyOf(q) > keyOf(p) : keyOf(q) < keyOf(p)) ? q : p;
            });
            Array out = Array::make(ClassId::Double, d, std::move(r), true);
            out.narrowComplex();
            return one(rc == ClassId::Double ? out : O::convert(out, rc));
          }
        if constexpr (Config::integers)
          if (is64BitClass(rc))
            return one(O::int64Op(rc, x, a[1], name, [isMax, includeNan](auto r, auto p, auto q) {
              const int o = order(p, q);
              const bool second = o == 2 ? (p != p) != includeNan : o == (isMax ? -1 : 1);
              return second ? castScalar<decltype(r)>(q) : castScalar<decltype(r)>(p);
            }));
        std::vector<double> A = x.convertedTo<double>(), Bv = a[1].convertedTo<double>();
        Dims d;
        std::vector<double> r = broadcast<double>(A, x.dims(), Bv, a[1].dims(), d, name, [&](double p, double q) {
          if (std::isnan(p)) return includeNan ? p : q;
          if (std::isnan(q)) return includeNan ? q : p;
          return (isMax ? q > p : q < p) ? q : p;
        });
        Array out = Array::make(ClassId::Double, d, std::move(r));
        return one(rc == ClassId::Double ? out : O::convert(out, rc));
      }
      if (!reduction)
        raise(std::string(name) + " with two matrices to compare and a working dimension is not supported",
              id + ":caseNotSupported");
      if (!isArithmeticClass(x.classId()))
        raise(std::string("Invalid data type. Input to ") + name + " must be numeric, char or logical",
              id + ":invalidType");
      std::vector<size_t> dims = nin > 2 ? dimsArg(a[2], x) : std::vector<size_t>{defaultDim(x)};
      if (x.isEmpty() && x.ndims() == 2 && x.rows() == 0 && x.cols() == 0 && nin <= 2) {
        Values out{x.is(ClassId::Logical) ? Array::zeros(ClassId::Logical, {0, 0}) : Array()};
        if (nargout > 1) out.push_back(Array());
        return out;
      }
      // Positions in x of the elements that reduceOver has merged into one dimension.
      std::vector<double> position;
      if (linear && nargout > 1 && dims.size() > 1) {
        position.resize(size_t(x.numel()));
        std::iota(position.begin(), position.end(), 0.0);
        Dims shape;
        const Array at = Array::make(ClassId::Double, x.dims(), std::move(position));
        position = mergedForReduction(at, dims, shape).template convertedTo<double>();
      }
      return reduceOver(x, dims, [&](const Array& x, size_t dim) -> Values {
        Dims d = x.dims();
        while (d.size() <= dim) d.push_back(1);
        Eigen::Index n = d[dim], pre = 1, post = 1;
        for (size_t k = 0; k < dim; ++k) pre *= d[k];
        for (size_t k = dim + 1; k < d.size(); ++k) post *= d[k];
        Dims od = d;
        od[dim] = n ? 1 : 0;
        std::vector<Eigen::Index> src;
        std::vector<double> idx;
        const auto scan = [&](const auto& missing, const auto& better) {
          for (Eigen::Index p = 0; p < post; ++p)
            for (Eigen::Index i = 0; i < pre; ++i) {
              Eigen::Index best = -1;
              for (Eigen::Index j = 0; j < n; ++j) {
                Eigen::Index at = i + j * pre + p * pre * n;
                if (missing(at)) {
                  if (!includeNan) continue;
                  best = at;
                  break;
                }
                if (best < 0 || better(at, best)) best = at;
              }
              if (best < 0) best = i + p * pre * n;
              src.push_back(best);
              idx.push_back(pos(!linear            ? double((best - i - p * pre * n) / pre)
                                : position.empty() ? double(best)
                                                   : position[size_t(best)]));
            }
        };
        if (n > 0 && (x.isComplex() || method == "abs")) {
          const auto v = x.template convertedTo<std::complex<double>>();
          std::vector<std::pair<double, double>> key;
          key.reserve(v.size());
          if (x.isComplexInteger() && method != "real")
            for (double rank : complexIntegerRanks(x)) key.push_back({rank, 0});
          else
            for (const auto& z : v) key.push_back(keyOf(z));
          scan([&](Eigen::Index k) { return isNaN(v[size_t(k)]); },
               [&](Eigen::Index p, Eigen::Index q) {
                 return isMax ? key[size_t(p)] > key[size_t(q)] : key[size_t(p)] < key[size_t(q)];
               });
        } else if (n > 0) {
          withExactVector(x, [&](const auto& v) {
            scan([&](Eigen::Index k) { return v[size_t(k)] != v[size_t(k)]; },
                 [&](Eigen::Index p, Eigen::Index q) {
                   return isMax ? v[size_t(p)] > v[size_t(q)] : v[size_t(p)] < v[size_t(q)];
                 });
            return 0;
          });
        }
        Array r =
            Indexing<Config>::gather(x.is(ClassId::Char) ? O::convert(x, ClassId::Double) : x, src, normalized(od));
        Values out{r};
        if (nargout > 1) out.push_back(Array::make(ClassId::Double, normalized(od), std::move(idx)));
        out[0].narrowComplex();
        return out;
      });
    });
  };
  extreme("max", true);
  extreme("min", false);
  // The bin of each value: k for edges(k) <= x < edges(k+1), and the last bin has its end too.
  // el_bins(x, edges, right): with right the intervals hold their right edges, and the first one its left edge too.
  def("el_bins", [](In& in, Values& a, int) {
    nargs(a, 2, 3);
    const bool right = a.size() == 3 && O::isTrue(a[2]);
    if (!isArithmeticClass(a[0].classId()) || !isArithmeticClass(a[1].classId()) || a[0].isComplex() ||
        a[1].isComplex() || a[0].isSparse())
      return in.callLibrary("el_discretize", {a[0], a[1], Array::logical(right)}, 1);
    const Array edges = a[1].full();
    if (edges.numel() < 2) raise("discretize: two edges or more are needed", "Eigenkleid:discretize:badEdges");
    std::vector<double> bin(static_cast<size_t>(a[0].numel()), std::numeric_limits<double>::quiet_NaN());
    withExactVector(a[0], [&](const auto& x) {
      withExactVector(edges, [&](const auto& e) {
        const auto less = [](const auto& p, const auto& q) { return order(p, q) < 0; };
        for (size_t k = 1; k < e.size(); ++k)
          if (e[k] != e[k] || e[k - 1] != e[k - 1] || less(e[k], e[k - 1]))
            raise("discretize: the edges must not decrease", "Eigenkleid:discretize:badEdges");
        const size_t last = e.size() - 1;
        size_t k = 0;  // neighbors are often in the same bin
        for (size_t j = 0; j < x.size(); ++j) {
          if (j % 65536 == 0) pollInterrupt();
          if (x[j] != x[j] || less(x[j], e[0]) || less(e[last], x[j])) continue;
          if (right)
            k = std::max(size_t(std::lower_bound(e.begin(), e.end(), x[j], less) - e.begin()), size_t(1)) - 1;
          else if (less(x[j], e[k]) || !less(x[j], e[k + 1]))
            k = std::min(size_t(std::upper_bound(e.begin(), e.end(), x[j], less) - e.begin()), last) - 1;
          bin[j] = pos(double(k));
        }
        return 0;
      });
      return 0;
    });
    return one(Array::make(ClassId::Double, a[0].dims(), std::move(bin)));
  });
  def("nnz", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!isArithmeticClass(a[0].classId()))
      raise("Input to nnz must be numeric, char or logical", "Eigenkleid:nnz:invalidType");
    double n = 0;
    if (a[0].isComplex()) {
      for (const auto& v : a[0].convertedTo<std::complex<double>>()) n += v != 0.0;
    } else {
      for (double v : a[0].convertedTo<double>()) n += v != 0;
    }
    return one(number(n));
  });
  def("dot", [](In& in, Values& a, int) {
    nargs(a, 2, 3);
    if (a[0].numel() != a[1].numel()) raise("A and B must be the same size", "Eigenkleid:dot:InputSizeMismatch");
    Array x = a[0], y = a[1];
    if (x.isVector() && y.isVector()) {
      x.reshape({x.numel(), 1});
      y.reshape({y.numel(), 1});
    }
    Array p = O::elementwise(syntax::Op::EMul, x.isComplex() ? O::transpose(O::transpose(x, true), false) : x, y);
    Values s{p};
    if (a.size() > 2) s.push_back(a[2]);
    return in.callLibrary("sum", s, 1);
  });
  def("cross", [](In& in, Values& a, int) {
    nargs(a, 2, 3);
    if (a.size() == 3 || a[0].numel() != 3 || a[1].numel() != 3 || a[0].isComplex() || a[1].isComplex())
      return in.callLibrary("el_cross", a, 1);
    if (a[0].numel() != 3 || a[1].numel() != 3)
      raise("A and B must be of length 3", "Eigenkleid:cross:InvalidDimAorBForCrossProd");
    auto x = a[0].convertedTo<double>(), y = a[1].convertedTo<double>();
    std::vector<double> r{x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]};
    return one(Array::make(ClassId::Double, a[0].dims(), std::move(r)));
  });

  // ---- searching, sorting and sets ----
  def("find", [](In&, Values& a, int nargout) {
    nargs(a, 1, 3);
    const Array& x = a[0];
    Eigen::Index limit = a.size() > 1 ? count(a[1]) : std::numeric_limits<Eigen::Index>::max();
    bool last = a.size() > 2 && text(a[2], "Direction") == "last";
    std::vector<Eigen::Index> hits;
    std::vector<uint8_t> nz(static_cast<size_t>(x.numel()));
    if (x.isComplex()) {
      auto v = x.convertedTo<std::complex<double>>();
      for (size_t k = 0; k < v.size(); ++k) nz[k] = v[k] != 0.0;
    } else {
      auto v = x.convertedTo<double>();
      for (size_t k = 0; k < v.size(); ++k) nz[k] = v[k] != 0;
    }
    if (last) {
      for (Eigen::Index k = x.numel() - 1; k >= 0 && Eigen::Index(hits.size()) < limit; --k)
        if (nz[size_t(k)]) hits.push_back(k);
      std::reverse(hits.begin(), hits.end());
    } else {
      for (Eigen::Index k = 0; k < x.numel() && Eigen::Index(hits.size()) < limit; ++k)
        if (nz[size_t(k)]) hits.push_back(k);
    }
    Eigen::Index n = Eigen::Index(hits.size());
    bool row = x.ndims() == 2 && x.rows() == 1 && x.cols() != 1;
    Dims d = row ? Dims{1, n} : Dims{n, 1};
    if (x.isEmpty() && x.ndims() == 2 && x.rows() == 0 && x.cols() == 0) d = {0, 0};
    if (n == 0 && x.ndims() == 2 && x.numel() == 1) d = {0, 0};
    if (nargout <= 1) {
      std::vector<double> v;
      for (Eigen::Index h : hits) v.push_back(pos(double(h)));
      return one(Array::make(ClassId::Double, d, std::move(v)));
    }
    std::vector<double> r, c;
    Eigen::Index R = std::max<Eigen::Index>(x.rows(), 1);
    for (Eigen::Index h : hits) {
      r.push_back(pos(double(h % R)));
      c.push_back(pos(double(h / R)));
    }
    Values out{Array::make(ClassId::Double, d, std::move(r)), Array::make(ClassId::Double, d, std::move(c))};
    if (nargout > 2) out.push_back(Indexing<Config>::gather(x, hits, d));
    return out;
  });
  def("sort", [](In&, Values& a, int nargout) {
    nargs(a, 1, 3);
    const Array& x = a[0];
    bool descend = false;
    size_t dim = defaultDim(x);
    for (size_t k = 1; k < a.size(); ++k) {
      if (isText(a[k])) {
        std::string m = a[k].text();
        std::transform(m.begin(), m.end(), m.begin(), ::tolower);
        if (m == "descend")
          descend = true;
        else if (m != "ascend")
          raise("Sorting direction must be 'ascend' or 'descend'", "Eigenkleid:sort:sortDirection");
      } else {
        if (k != 1) raise("Sorting direction must be 'ascend' or 'descend'", "Eigenkleid:sort:sortDirection");
        const bool beyond = isArithmeticClass(a[k].classId()) && a[k].numel() == 1 && a[k].isReal() &&
                            a[k].elementAs<double>(0) > double(x.dims().size());
        dim = beyond ? x.dims().size() : dimArg(a[k]);
      }
    }
    std::vector<double> key;
    std::vector<double> key2;
    if (x.is(ClassId::Cell) || x.is(ClassId::String)) {  // text is sorted by its rank among all elements
      const std::vector<std::string> s = cellStrings(x, "Element");
      std::vector<std::string> ranks = s;
      std::sort(ranks.begin(), ranks.end());
      for (const std::string& e : s)
        key.push_back(double(std::lower_bound(ranks.begin(), ranks.end(), e) - ranks.begin()));
    } else if (!isArithmeticClass(x.classId())) {
      raise(std::string("sort: input of type '") + x.className() + "' is not supported");
    } else if (x.isComplexInteger()) {
      key = complexIntegerRanks(x);
    } else if (x.isComplex()) {
      for (const auto& z : x.convertedTo<std::complex<double>>()) {
        key.push_back(std::abs(z));
        key2.push_back(std::atan2(z.imag() + 0.0, z.real()));  // -0 sorts as 0
      }
    } else {
      key = orderKeys(x);
    }
    if (x.isEmpty()) return Values{x, Array::zeros(ClassId::Double, x.dims())};
    Dims d = x.dims();
    while (d.size() <= dim) d.push_back(1);
    Eigen::Index n = d[dim], pre = 1, post = 1;
    for (size_t k = 0; k < dim; ++k) pre *= d[k];
    for (size_t k = dim + 1; k < d.size(); ++k) post *= d[k];
    std::vector<Eigen::Index> src(static_cast<size_t>(x.numel()));
    std::vector<double> idx(static_cast<size_t>(x.numel()));
    std::vector<Eigen::Index> lane(static_cast<size_t>(n));
    auto less = [&](Eigen::Index p, Eigen::Index q) {
      double kp = key[size_t(p)], kq = key[size_t(q)];
      bool np = std::isnan(kp), nq = std::isnan(kq);
      if (np || nq) return descend ? (np && !nq) : (!np && nq);
      if (kp != kq) return descend ? kp > kq : kp < kq;
      if (!key2.empty() && key2[size_t(p)] != key2[size_t(q)])
        return descend ? key2[size_t(p)] > key2[size_t(q)] : key2[size_t(p)] < key2[size_t(q)];
      return false;
    };
    for (Eigen::Index p = 0; p < post; ++p)
      for (Eigen::Index i = 0; i < pre; ++i) {
        for (Eigen::Index j = 0; j < n; ++j) lane[size_t(j)] = i + j * pre + p * pre * n;
        sortPolled(lane, less);
        for (Eigen::Index j = 0; j < n; ++j) {
          size_t at = size_t(i + j * pre + p * pre * n);
          src[at] = lane[size_t(j)];
          idx[at] = pos(double((lane[size_t(j)] - i - p * pre * n) / pre));
        }
      }
    Values out{Indexing<Config>::gather(x, src, x.dims())};
    if (nargout > 1) out.push_back(Array::make(ClassId::Double, x.dims(), std::move(idx)));
    return out;
  });
  def("unique", [](In& in, Values& a, int nargout) {
    nargs(a, 1, 4);
    const Array& x = a[0];
    bool stable = false, last = false;
    int nOrder = 0, occurrence = 0, legacy = 0, rows = 0;
    for (size_t k = 1; k < a.size(); ++k) {
      std::string o = lower(text(a[k], "Option"));
      if (o == "stable" || o == "sorted")
        ++nOrder, stable = o == "stable";
      else if (o == "first" || o == "last")
        ++occurrence, last = o == "last";
      else if (o == "legacy")
        ++legacy, last = true;
      else if (o == "rows")
        ++rows;
      else
        raise("Invalid option '" + a[k].text() + "'", "Eigenkleid:UNIQUE:UnknownInput");
    }
    if (nOrder > 1 || occurrence > 1 || legacy > 1 || rows > 1 || (nOrder && occurrence) || (nOrder && legacy))
      raise("Conflicting options to unique", "Eigenkleid:UNIQUE:SetOrderConflict");
    bool row = x.ndims() == 2 && x.rows() == 1;
    const bool asRow = legacy > 0 && row;  // the index outputs have the shape of the input
    if (rows && !x.is(ClassId::Cell))
      return in.callLibrary("el_unique_rows", {x, boolean(stable), boolean(last)}, nargout);
    if (x.isComplex()) return in.callLibrary("el_unique_complex", {x, boolean(stable), boolean(last)}, nargout);
    bool cells = x.is(ClassId::Cell) || x.is(ClassId::String);
    std::vector<std::string> s;
    std::vector<double> v;
    if (x.is(ClassId::Cell) && !std::all_of(x.data<Array>().begin(), x.data<Array>().end(), isText))
      raise("unique: the elements of a cell array must be text", "Eigenkleid:UNIQUE:InputClass");
    if (cells)
      s = cellStrings(x, "Element");
    else if (isArithmeticClass(x.classId()) && !x.isComplex())
      v = orderKeys(x);
    else
      raise(std::string("unique: input of type '") + x.className() + "' is not supported");
    size_t n = cells ? s.size() : v.size();
    auto lessAt = [&](size_t p, size_t q) {
      if (cells) return s[p] < s[q];
      bool np = std::isnan(v[p]), nq = std::isnan(v[q]);
      if (np || nq) return !np && nq;
      return v[p] < v[q];
    };
    auto equalAt = [&](size_t p, size_t q) { return cells ? s[p] == s[q] : (v[p] == v[q]); };
    std::vector<size_t> order(n);
    std::iota(order.begin(), order.end(), size_t(0));
    sortPolled(order, lessAt);
    std::vector<size_t> firsts;  // representative element of each group, in sorted order
    std::vector<double> j(n);
    for (size_t k = 0; k < n;) {
      size_t e = k + 1;
      while (e < n && equalAt(order[k], order[e])) ++e;
      size_t rep = last ? order[e - 1] : order[k];
      for (size_t t = k; t < e; ++t) j[order[t]] = double(firsts.size());
      firsts.push_back(rep);
      k = e;
    }
    if (stable) {
      std::vector<size_t> pos(firsts.size());
      std::iota(pos.begin(), pos.end(), size_t(0));
      std::sort(pos.begin(), pos.end(), [&](size_t p, size_t q) { return firsts[p] < firsts[q]; });
      std::vector<double> remap(firsts.size());
      std::vector<size_t> f2;
      for (size_t k = 0; k < pos.size(); ++k) {
        remap[pos[k]] = double(k);
        f2.push_back(firsts[pos[k]]);
      }
      for (double& t : j) t = remap[size_t(t)];
      firsts = f2;
    }
    Eigen::Index m = Eigen::Index(firsts.size());
    Dims d = row ? Dims{1, m} : Dims{m, 1};
    if (n == 0) d = {0, x.dims() == Dims{0, 0} && !(stable && !cells) ? 0 : 1};  // 0x1 with "stable", as in RunMat
    std::vector<Eigen::Index> src(firsts.begin(), firsts.end());
    Values out{Indexing<Config>::gather(x, src, d)};
    if (nargout > 1) {
      std::vector<double> i;
      for (size_t f : firsts) i.push_back(Lib::pos(double(f)));
      out.push_back(Array::make(ClassId::Double, asRow ? Dims{1, m} : Dims{m, 1}, std::move(i)));
    }
    for (double& t : j) t = Lib::pos(t);
    if (nargout > 2)
      out.push_back(
          Array::make(ClassId::Double, asRow ? Dims{1, Eigen::Index(n)} : Dims{Eigen::Index(n), 1}, std::move(j)));
    return out;
  });
  def("ismember", [](In& in, Values& a, int nargout) {
    nargs(a, 2, 4);
    bool rows = false, last = false;  // legacy: the index of the last equal element
    for (size_t k = 2; k < a.size(); ++k) {
      std::string o = lower(text(a[k], "Option"));
      if (o != "rows" && o != "legacy")
        raise("Invalid option '" + a[k].text() + "'", "Eigenkleid:ISMEMBER:UnknownInput");
      (o == "rows" ? rows : last) = true;
    }
    if (rows) return in.callLibrary("el_ismember_rows", {a[0], a[1], boolean(last)}, nargout);
    // The rows of a char matrix are the texts to look for.
    if (a[0].is(ClassId::Cell) && a[1].is(ClassId::Char) && a[1].ndims() == 2 && a[1].rows() > 1)
      a[1] = in.callLibrary("cellstr", {a[1]}, 1).at(0);
    const Array &x = a[0], &s = a[1];
    std::vector<uint8_t> tf;
    std::vector<double> loc;
    bool textX = isText(x) || x.is(ClassId::Cell) || x.is(ClassId::String);
    bool textS = s.is(ClassId::Cell) || s.is(ClassId::String) || (isText(s) && textX && !x.is(ClassId::Char));
    if (textX && (s.is(ClassId::Cell) || s.is(ClassId::String) || isText(s)) &&
        !(x.is(ClassId::Char) && s.is(ClassId::Char))) {
      std::vector<std::string> xs = cellStrings(x, "Element"), ss = cellStrings(s, "Element");
      std::map<std::string, size_t> pos;
      for (size_t k = 0; k < ss.size(); ++k)
        if (!pos.emplace(ss[k], k).second && last) pos[ss[k]] = k;
      for (const auto& e : xs) {
        auto it = pos.find(e);
        tf.push_back(it != pos.end());
        loc.push_back(it != pos.end() ? Lib::pos(double(it->second)) : Lib::pos(-1));
      }
      Dims d = x.is(ClassId::Cell) || x.is(ClassId::String) ? x.dims() : Dims{1, 1};
      Values out{Array::make(ClassId::Logical, d, std::move(tf))};
      if (nargout > 1) out.push_back(Array::make(ClassId::Double, d, std::move(loc)));
      return out;
    }
    (void)textS;
    withExactVector(s, [&](const auto& sv) {
      using T = typename std::decay_t<decltype(sv)>::value_type;
      std::map<T, size_t> pos;
      eachPolled(sv.size(), [&](size_t k) {
        if (order(sv[k], sv[k]) == 0 && !pos.emplace(sv[k], k).second && last) pos[sv[k]] = k;
      });
      return withExactVector(x, [&](const auto& xv) {
        eachPolled(xv.size(), [&](size_t k) {
          const auto& e = xv[k];
          const T key = castScalar<T>(e);
          auto it = order(e, key) == 0 ? pos.find(key) : pos.end();
          tf.push_back(it != pos.end());
          loc.push_back(it != pos.end() ? Lib::pos(double(it->second)) : Lib::pos(-1));
        });
        return 0;
      });
    });
    Values out{Array::make(ClassId::Logical, x.dims(), std::move(tf))};
    if (nargout > 1) out.push_back(Array::make(ClassId::Double, x.dims(), std::move(loc)));
    return out;
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryReduce_H
