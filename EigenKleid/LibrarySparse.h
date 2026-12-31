// EigenKleid: builtins for sparse matrices; registered after the other builtins, some of which they extend.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibrarySparse_H
#define EigenKleid_LibrarySparse_H

#include <Eigen/OrderingMethods>
#include "SparseChol.h"
#include "Random.h"
#include "SparseIlu.h"
#include <random>
#include <set>

namespace EigenKleid {
namespace internal {

// P * S * Q = L * U of a sparse matrix, one column at a time, with threshold partial pivoting.
// Ref: Gilbert & Peierls, SIAM J. Sci. Stat. Comput. 9 (1988) 862. https://doi.org/10.1137/0909058
template <typename T>
struct SparseLuFactors {
  using Index = Eigen::Index;
  using Column = std::vector<std::pair<Index, T>>;
  std::vector<Column> lower, upper;  // lower: rows of S below the unit diagonal; upper: rows of U
  std::vector<Index> p;              // row p[k] of S is row k of the factors
  Index rows, cols;

  // q is the order of the columns. The diagonal entry of S(q, q) is the pivot when its size is at least threshold
  // times the largest one.
  SparseLuFactors(const SparseStorage<T>& s, const std::vector<Index>& q, double threshold)
      : rows(s.rows()), cols(s.cols()) {
    const size_t m = size_t(rows), n = size_t(cols), steps = std::min(m, n);
    lower.resize(steps);
    upper.resize(n);
    std::vector<Index> position(m, -1), mark(m, -1), order;
    std::vector<T> x(m, T(0));
    std::vector<std::pair<Index, size_t>> stack;
    for (size_t k = 0; k < n; ++k) {
      pollInterrupt();
      // The rows that the solution of L * x = S(:, q(k)) can reach, in reverse topological order.
      order.clear();
      const Index c = q[k];
      for (typename SparseStorage<T>::InnerIterator it(s, c); it; ++it) {
        if (mark[size_t(it.row())] != Index(k)) {
          mark[size_t(it.row())] = Index(k);
          stack.emplace_back(it.row(), 0);
        }
        while (!stack.empty()) {
          const Index row = stack.back().first, at = position[size_t(row)];
          const size_t next = stack.back().second;
          if (at < 0 || next == lower[size_t(at)].size()) {
            order.push_back(row);
            stack.pop_back();
            continue;
          }
          ++stack.back().second;
          const Index child = lower[size_t(at)][next].first;
          if (mark[size_t(child)] != Index(k)) {
            mark[size_t(child)] = Index(k);
            stack.emplace_back(child, 0);
          }
        }
      }
      for (typename SparseStorage<T>::InnerIterator it(s, c); it; ++it) x[size_t(it.row())] = it.value();
      for (size_t i = order.size(); i-- > 0;) {
        const Index at = position[size_t(order[i])];
        const T value = x[size_t(order[i])];
        if (at < 0 || value == T(0)) continue;
        upper[k].emplace_back(at, value);
        for (const auto& e : lower[size_t(at)]) x[size_t(e.first)] -= e.second * value;
      }
      if (k < steps) {
        const Index pivot = choose(x, order, position, c, threshold);
        const T d = x[size_t(pivot)];
        position[size_t(pivot)] = Index(k);
        p.push_back(pivot);
        if (d != T(0)) upper[k].emplace_back(Index(k), d);
        for (const Index row : order)
          if (position[size_t(row)] < 0 && x[size_t(row)] != T(0)) lower[k].emplace_back(row, x[size_t(row)] / d);
      }
      for (const Index row : order) x[size_t(row)] = T(0);
    }
    for (Index i = 0; i < rows; ++i)
      if (position[size_t(i)] < 0) {
        position[size_t(i)] = Index(p.size());
        p.push_back(i);
      }
    for (Column& column : lower)
      for (auto& e : column) e.first = position[size_t(e.first)];
  }

 private:
  Index m_free = 0;  // no row before this one is without a pivot

  Index choose(const std::vector<T>& x, const std::vector<Index>& order, const std::vector<Index>& position,
               Index diagonal, double threshold) {
    Index best = -1;
    double largest = 0;
    for (const Index row : order) {
      const double size = std::abs(x[size_t(row)]);
      if (position[size_t(row)] >= 0) continue;
      if (size > largest || (size == largest && size > 0 && row < best)) {
        largest = size;
        best = row;
      }
    }
    const bool free = diagonal < rows && position[size_t(diagonal)] < 0;
    if (best >= 0) {
      const double size = free ? std::abs(x[size_t(diagonal)]) : 0;
      return size > 0 && size >= threshold * largest ? diagonal : best;
    }
    if (free) return diagonal;
    while (position[size_t(m_free)] >= 0) ++m_free;
    return m_free;
  }
};

template <typename Config>
void Lib<Config>::registerSparse(In& in) {
  using B = typename In::Builtin;
  using Sp = SparseOps<Config>;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  auto original = [&](const char* name) -> B {
    const B* b = in.findBuiltin(name);
    return b ? *b : B();
  };
  auto anySparse = [](const Values& a) {
    return std::any_of(a.begin(), a.end(), [](const Array& x) { return x.isSparse(); });
  };
  auto dense = [](const Values& a) {
    Values d;
    for (const Array& x : a) d.push_back(x.full());
    return d;
  };
  // 0-based row or column subscripts of sparse(i, j, v).
  struct Indices {
    std::vector<double> tmp;
    const std::vector<double>& v;
    Eigen::Index extent = 0;  // the largest index, counted from 1
    explicit Indices(const Array& a) : v(asVector<double>(a, tmp)) {
      for (double d : v) {
        if (!(d >= Config::indexBase) || d != std::floor(d) || d > 9e15)
          raise("Sparse matrix indices must be positive integers", "EigenKleid:sparse:badIndex");
        extent = std::max(extent, Eigen::Index(d) - Config::indexBase + 1);
      }
    }
    Indices(const Indices&) = delete;
    // The function k -> index, counted from 0; a scalar stands for all entries.
    auto at() const {
      return [d = v.data(), step = size_t(v.size() != 1)](size_t k) {
        return Eigen::Index(d[k * step]) - Config::indexBase;
      };
    }
  };
  auto indexArray = [](const Array& a) {
    if (!isArithmeticClass(a.classId()) || !a.isReal())
      raise("Sparse matrix indices must be positive integers", "EigenKleid:sparse:badIndex");
    return a.full();
  };
  // A size argument that must be a nonnegative integer.
  auto strictSize = [](const Array& a) {
    double d = num(a, "Size");
    if (!(d >= 0) || d != std::floor(d))
      raise("Size inputs must be nonnegative integers", "EigenKleid:invalidSizeInput");
    return count(a);
  };
  // m, n from (n), (m, n) or ([m n]).
  auto sizePair = [](const Values& a, Eigen::Index& m, Eigen::Index& n) {
    nargs(a, 1, 2);
    if (a.size() == 2) {
      m = count(a[0]);
      n = count(a[1]);
    } else if (a[0].numel() == 2) {
      m = count(Array::scalar(a[0].elementAs<double>(0)));
      n = count(Array::scalar(a[0].elementAs<double>(1)));
    } else {
      m = n = count(a[0]);
    }
  };

  // Builtins that only read class and size, or that pass sparse values on to operators.
  for (const char* name :
       {"size",      "numel",     "ndims",      "isempty",  "isscalar",  "isvector", "isrow",     "iscolumn",
        "ismatrix",  "issquare",  "class",      "isa",      "isnumeric", "isreal",   "islogical", "isfloat",
        "isinteger", "ischar",    "iscell",     "isstruct", "isstring",  "length",   "iscellstr", "isfield",
        "reshape",   "feval",     "deal",       "struct",   "cell",      "setfield", "getfield",  "double",
        "logical",   "transpose", "ctranspose", "uminus",   "uplus",     "not",      "plus",      "minus",
        "times",     "rdivide",   "ldivide",    "mtimes",   "mrdivide",  "mldivide", "power",     "mpower",
        "eq",        "ne",        "lt",         "le",       "gt",        "ge",       "and",       "or",
        "horzcat",   "vertcat",   "cat",        "squeeze",  "disp",      "display",  "single",    "int8",
        "uint8",     "int16",     "uint16",     "int32",    "uint32",    "int64",    "uint64",    "isequal",
        "isequaln",  "istriu",    "istril",     "isdiag",   "isbanded"})
    in.setSparseAware(name);

  // Elementwise functions: when f(0) is 0 only the stored values are computed.
  for (const char* name :
       {"abs",   "sqrt", "sign",  "floor", "ceil",  "round", "fix",   "real",     "imag",  "conj",    "angle",  "sin",
        "cos",   "tan",  "asin",  "acos",  "atan",  "sinh",  "cosh",  "tanh",     "asinh", "acosh",   "atanh",  "exp",
        "expm1", "log",  "log1p", "log2",  "log10", "isnan", "isinf", "isfinite", "gamma", "deg2rad", "rad2deg"}) {
    B f = original(name);
    if (!f) continue;
    def(name, [f, dense](In& in, Values& a, int nargout) -> Values {
      if (a.size() != 1 || !a[0].isSparse() || nargout > 1) {
        Values d = dense(a);
        return f(in, d, nargout);
      }
      Values z{Sp::zeroLike(a[0])};
      Values fz = f(in, z, 1);
      if (!fz.empty() && Sp::isZeroScalar(fz[0])) {
        return one(Sp::mapValues(a[0], [&](const Array& v) {
          Values part{v};
          return f(in, part, 1)[0];
        }));
      }
      Values d{a[0].full()};
      Values r = f(in, d, nargout);
      if (!r.empty()) r[0] = Sp::asSparseResult(r[0]);
      return r;
    });
  }

  // Functions computed on full arrays whose first result is sparse when an input is sparse.
  for (const char* name : {"max", "min", "prod", "cumsum", "cumprod", "mean", "inv", "repmat", "circshift", "flip",
                           "fliplr", "flipud", "rot90", "diff", "xor"}) {
    B f = original(name);
    if (!f) continue;
    def(name, [f, dense, anySparse](In& in, Values& a, int nargout) -> Values {
      bool sp = anySparse(a);
      Values d = dense(a);
      Values r = f(in, d, nargout);
      if (sp && !r.empty()) r[0] = Sp::asSparseResult(r[0]);
      return r;
    });
  }

  // The value of max and min of a real matrix along dimension 1 or 2, in O(nnz).
  for (const bool greatest : {true, false}) {
    const char* name = greatest ? "max" : "min";
    B f = original(name);
    if (!f) continue;
    def(name, [f, greatest](In& in, Values& a, int nargout) -> Values {
      const bool one1 = a.size() == 1,
                 along = a.size() == 3 && a[1].isEmpty() && isArithmeticClass(a[2].classId()) && a[2].numel() == 1;
      if (nargout > 1 || !(one1 || along) || !a[0].isSparse() || a[0].isComplex() || !a[0].is(ClassId::Double) ||
          a[0].numel() == 0)
        return f(in, a, nargout);
      const Eigen::Index dim = Eigen::Index(one1 ? defaultDim(a[0]) : dimArg(a[2]));
      if (dim > 1) return f(in, a, nargout);
      const SparseStorage<double>& m = a[0].template sparseData<double>();
      const Eigen::Index n = dim ? m.rows() : m.cols(), length = dim ? m.cols() : m.rows();
      const double nan = std::numeric_limits<double>::quiet_NaN();
      std::vector<double> best(size_t(n), nan);
      std::vector<Eigen::Index> stored(size_t(n), 0);
      const auto take = [&](double& b, double v) {
        if (std::isnan(b) || (greatest ? v > b : v < b)) b = v;
      };
      forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, double v) {
        const size_t k = size_t(dim ? r : c);
        ++stored[k];
        if (!std::isnan(v)) take(best[k], v);
      });
      Triplets<double> t;
      for (Eigen::Index k = 0; k < n; ++k) {
        double& b = best[size_t(k)];
        if (stored[size_t(k)] < length) take(b, 0);
        if (b != 0) t.emplace_back(dim ? k : 0, dim ? 0 : k, b);
      }
      return one(dim ? Sp::fromTriplets(ClassId::Double, n, 1, t) : Sp::fromTriplets(ClassId::Double, 1, n, t));
    });
  }

  if (B atan2Dense = original("atan2"))
    def("atan2", [atan2Dense, dense](In& in, Values& a, int nargout) -> Values {
      const bool sparse = !a.empty() && a[0].isSparse();
      Values d = dense(a);
      Values r = atan2Dense(in, d, nargout);
      if (sparse) r[0] = Sp::asSparseResult(r[0]);
      return r;
    });

  // Elementwise functions of two arrays: when two zeros, or a zero and the scalar, give 0, only the stored values are
  // computed.
  for (const char* name : {"mod", "rem", "hypot", "atan2", "xor", "max", "min"}) {
    B f = original(name);
    if (!f) continue;
    def(name, [f, dense, anySparse, first = std::string(name) == "atan2"](In& in, Values& a, int nargout) -> Values {
      if (a.size() != 2 || !anySparse(a) || nargout > 1) return f(in, a, nargout);
      const auto apply = [&](Array x, Array y) {
        Values v{std::move(x), std::move(y)};
        return f(in, v, 1)[0];
      };
      const auto plain = [](const Array& x) { return Sp::sparseClass(x) && x.isReal(); };
      if (plain(a[0]) && plain(a[1]) && (a[0].isSparse() || !first)) {
        const auto scalar = [](const Array& x) { return x.numel() == 1 ? x.full() : Sp::zeroLike(x); };
        const bool both = a[0].isSparse() && a[1].isSparse() && a[0].dims() == a[1].dims();
        const int k = a[1].numel() == 1 ? 0 : a[0].numel() == 1 ? 1 : -1;  // the matrix next to a scalar
        if ((both && a[0].numel() != 1) || (!both && k >= 0 && a[size_t(k)].isSparse())) {
          const Array z0 = both || k == 0 ? Sp::zeroLike(a[0]) : scalar(a[0]);
          const Array z1 = both || k == 1 ? Sp::zeroLike(a[1]) : scalar(a[1]);
          if (Sp::isZeroScalar(apply(z0, z1))) {
            if (!both)
              return one(k == 0 ? Sp::withValues(a[0], apply(Sp::values(a[0]), z1))
                                : Sp::withValues(a[1], apply(z0, Sp::values(a[1]))));
            const std::vector<SparsePos> p = Sp::pattern(a[0]), q = Sp::pattern(a[1]);
            std::vector<SparsePos> pos;
            std::set_union(p.begin(), p.end(), q.begin(), q.end(), std::back_inserter(pos),
                           [](const SparsePos& x, const SparsePos& y) {
                             return x.second < y.second || (x.second == y.second && x.first < y.first);
                           });
            return one(Sp::fromPattern(a[0].rows(), a[0].cols(), pos,
                                       apply(Sp::valuesAt(a[0], pos), Sp::valuesAt(a[1], pos))));
          }
        }
      }
      const bool sparse = !first || a[0].isSparse();
      Values d = dense(a), r = f(in, d, nargout);
      if (sparse && !r.empty()) r[0] = Sp::asSparseResult(r[0]);
      return r;
    });
  }

  // sum, any and all along dimension 1 or 2 in O(nnz).
  for (int kind = 0; kind < 3; ++kind) {
    const char* name = kind == 0 ? "sum" : kind == 1 ? "any" : "all";
    B f = original(name);
    if (!f) continue;
    def(name, [f, kind, dense](In& in, Values& a, int nargout) -> Values {
      if (a.empty() || !a[0].isSparse()) {
        Values d = dense(a);
        return f(in, d, nargout);
      }
      int dim = -1;
      if (kind > 0 && a.size() == 2 && isText(a[1]) && a[1].text() == "all" && a[0].numel() > 0)
        return one(Sp::anyAll(Sp::anyAll(a[0], 1, kind == 2), 2, kind == 2));
      if (a.size() == 1 && a[0].numel() > 0)
        dim = int(defaultDim(a[0])) + 1;
      else if (a.size() == 2 && isText(a[1]) && kind == 0 && a[1].text() == "all")
        dim = 0;
      else if (a.size() == 2 && isArithmeticClass(a[1].classId()) && a[1].numel() == 1)
        dim = int(dimArg(a[1])) + 1;
      if (dim < 0) {
        Values d = dense(a);
        Values r = f(in, d, nargout);
        if (!r.empty()) r[0] = Sp::asSparseResult(r[0]);
        return r;
      }
      if (kind == 0) return one(Sp::sum(a[0], dim));
      return one(Sp::anyAll(a[0], dim, kind == 2));
    });
  }

  B nnzDense = original("nnz");
  def("nnz", [nnzDense](In& in, Values& a, int nargout) -> Values {
    if (a.size() == 1 && a[0].isSparse()) return one(number(double(a[0].nnz())));
    return nnzDense(in, a, nargout);
  });

  // With 'rows' these work on the pattern.
  for (const char* name : {"unique", "ismember"}) {
    B f = original(name);
    if (!f) continue;
    def(name, [f, dense, anySparse, set = std::string(name) == "ismember"](In& in, Values& a, int nargout) -> Values {
      if (!anySparse(a)) return f(in, a, nargout);
      const bool rows =
          std::any_of(a.begin() + 1, a.end(), [](const Array& x) { return isText(x) && lower(x.text()) == "rows"; });
      if (rows && a[0].isReal() && (!set || a[1].isReal())) return f(in, a, nargout);
      if (!set && a.size() == 1 && nargout < 2 && a[0].isReal() && a[0].nnz() < a[0].numel()) {
        // One zero stands for all elements without a stored value.
        const bool row = a[0].rows() == 1;
        const Array stored = Sp::values(a[0]);
        Values v{
            O::cat(row ? 2 : 1, {Array::zeros(a[0].classId(), {1, 1}), row ? O::transpose(stored, false) : stored})};
        return f(in, v, nargout);
      }
      // As in Octave, unique without 'rows' gives a sparse result only together with the indices.
      Values d = dense(a), r = f(in, d, nargout);
      if (!set && a[0].isSparse() && (rows || nargout > 1) && !r.empty()) r[0] = Sp::asSparseResult(r[0]);
      return r;
    });
  }
  if (B sortDense = original("sort"))
    def("sort", [sortDense, dense](In& in, Values& a, int nargout) -> Values {
      Values d = dense(a), r = sortDense(in, d, nargout);
      if (!a.empty() && a[0].isSparse() && !r.empty()) r[0] = Sp::asSparseResult(r[0]);
      return r;
    });
  // The order of the rows of a real sparse matrix; equal rows keep their order, and NaN is the largest.
  def("el_sparse_roworder", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array t = Sp::transpose(a[0], false);
    const std::vector<SparsePos> p = Sp::pattern(t);
    const std::vector<double> v = Sp::values(t).template convertedTo<double>();
    const size_t n = size_t(t.cols());
    std::vector<size_t> start(n + 1, 0), order(n);
    for (const SparsePos& q : p) ++start[size_t(q.second) + 1];
    std::partial_sum(start.begin(), start.end(), start.begin());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(), [&](size_t x, size_t y) {
      size_t i = start[x], j = start[y];
      const size_t iEnd = start[x + 1], jEnd = start[y + 1];
      while (i < iEnd || j < jEnd) {
        const bool useX = j == jEnd || (i < iEnd && p[i].first <= p[j].first);
        const bool useY = i == iEnd || (j < jEnd && p[j].first <= p[i].first);
        const double r = useX ? v[i++] : 0, s = useY ? v[j++] : 0;
        if (std::isnan(r) || std::isnan(s)) {
          if (std::isnan(r) != std::isnan(s)) return std::isnan(s);
        } else if (r != s) {
          return r < s;
        }
      }
      return false;
    });
    std::vector<double> out;
    for (size_t k : order) out.push_back(pos(double(k)));
    return one(Array::make(ClassId::Double, {Eigen::Index(n), 1}, std::move(out)));
  });

  B findDense = original("find");
  def("find", [findDense](In& in, Values& a, int nargout) -> Values {
    if (a.empty() || !a[0].isSparse()) return findDense(in, a, nargout);
    nargs(a, 1, 3);
    // The functions of the library that use find work with matrices without stored zeros.
    const Array x = in.calledFromLibrary() ? a[0] : a[0].withStoredZeros();
    Eigen::Index limit = a.size() > 1 ? count(a[1]) : std::numeric_limits<Eigen::Index>::max();
    bool last = a.size() > 2 && text(a[2], "Direction") == "last";
    std::vector<SparsePos> p = Sp::pattern(x);
    Array v = Sp::values(x);
    size_t n = std::min<size_t>(p.size(), size_t(std::min<Eigen::Index>(limit, Eigen::Index(p.size()))));
    size_t first = last ? p.size() - n : 0;
    bool row = x.rows() == 1 && x.cols() != 1;
    Dims d = row ? Dims{1, Eigen::Index(n)} : Dims{Eigen::Index(n), 1};
    if (x.rows() == 0 && x.cols() == 0) d = {0, 0};
    if (n == 0 && x.numel() == 1) d = {0, 0};
    std::vector<double> lin, r, c;
    std::vector<Eigen::Index> take;
    for (size_t k = first; k < first + n; ++k) {
      lin.push_back(pos(double(p[k].first + p[k].second * x.rows())));
      r.push_back(pos(double(p[k].first)));
      c.push_back(pos(double(p[k].second)));
      take.push_back(Eigen::Index(k));
    }
    if (nargout <= 1) return one(Array::make(ClassId::Double, d, std::move(lin)));
    Values out{Array::make(ClassId::Double, d, std::move(r)), Array::make(ClassId::Double, d, std::move(c))};
    if (nargout > 2) out.push_back(Indexing<Config>::gather(v, take, d));
    return out;
  });

  B kronDense = original("kron");
  def("kron", [kronDense, anySparse](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, 2);
    if (anySparse(a)) return one(Sp::kron(a[0], a[1]));
    return kronDense(in, a, nargout);
  });

  B diagDense = original("diag");
  def("diag", [diagDense, dense](In& in, Values& a, int nargout) -> Values {
    if (a.empty() || !a[0].isSparse()) return diagDense(in, a, nargout);
    if (a.size() == 3) {
      Values d = dense(a);
      return one(Sp::fromDense(diagDense(in, d, 1)[0]));
    }
    nargs(a, 1, 2);
    return one(Sp::diag(a[0], a.size() > 1 ? diagonal(a[1]) : 0));
  });
  for (int lower = 0; lower < 2; ++lower) {
    const char* name = lower ? "tril" : "triu";
    B f = original(name);
    if (!f) continue;
    def(name, [f, lower](In& in, Values& a, int nargout) -> Values {
      if (a.empty() || !a[0].isSparse()) return f(in, a, nargout);
      nargs(a, 1, 2);
      return one(Sp::triangle(a[0], a.size() > 1 ? diagonal(a[1]) : 0, lower));
    });
  }

  // ---- construction ----

  def("sparse", [indexArray](In&, Values& a, int) -> Values {
    nargs(a, 1, 6);
    if (a.size() == 1) {
      const Array x = a[0].is(ClassId::Single) ? O::convert(a[0], ClassId::Double) : a[0];
      if (x.isSparse()) return one(x.withoutStoredZeros());
      if (!x.is(ClassId::Double) && !x.is(ClassId::Logical))
        raise(std::string("Undefined function 'sparse' for input arguments of type '") + x.className() + "'",
              "EigenKleid:UndefinedFunction");
      return one(Sp::fromDense(x));
    }
    if (a.size() == 2) return one(Sp::zeros(ClassId::Double, count(a[0]), count(a[1])));
    if (a.size() == 4) raise("Not enough input arguments", "EigenKleid:minrhs");
    const Array rows = indexArray(a[0]), cols = indexArray(a[1]);
    const Indices I(rows), J(cols);
    Array V = a[2].full();
    if (V.is(ClassId::Single)) V = O::convert(V, ClassId::Double);
    if (!V.is(ClassId::Double) && !V.is(ClassId::Logical))
      raise(std::string("Undefined function 'sparse' for input arguments of type '") + V.className() + "'",
            "EigenKleid:UndefinedFunction");
    size_t n = std::max({I.v.size(), J.v.size(), size_t(V.numel())});
    if (I.v.empty() || J.v.empty() || V.isEmpty()) n = 0;
    for (size_t len : {I.v.size(), J.v.size(), size_t(V.numel())})
      if (len != n && len != 1) raise("Vectors must be the same length", "EigenKleid:samelen");
    Eigen::Index m = n ? I.extent : 0, c = n ? J.extent : 0;
    if (a.size() >= 5) {
      Eigen::Index mm = count(a[3]), cc = count(a[4]);
      if ((n && m > mm) || (n && c > cc))
        raise("Sparse matrix index exceeds the matrix dimensions", "EigenKleid:sparse:indexTooLarge");
      m = mm;
      c = cc;
    }
    auto run = [&](auto tag, ClassId cls) -> Array {
      using T = decltype(tag);
      std::vector<T> tmp;
      const std::vector<T>& v = asVector<T>(V, tmp);
      return Sp::template fromEntries<T>(
          cls, m, c, n, I.at(), J.at(), [d = v.data(), step = size_t(v.size() != 1)](size_t k) { return d[k * step]; });
    };
    if (V.is(ClassId::Logical)) return one(run(uint8_t(), ClassId::Logical));
    if (V.isComplex()) {
      Array r = run(std::complex<double>(), ClassId::Double);
      r.narrowComplex();
      return one(r);
    }
    return one(run(double(), ClassId::Double));
  });
  def("full", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(a[0].full());
  });
  def("issparse", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(a[0].isSparse()));
  });
  def("speye", [sizePair](In&, Values& a, int) {
    Eigen::Index m = 1, n = 1;
    if (!a.empty()) sizePair(a, m, n);
    checkSize({std::min(m, n), 1});
    Triplets<double> t;
    for (Eigen::Index k = 0; k < std::min(m, n); ++k) t.emplace_back(k, k, 1.0);
    return one(Sp::fromTriplets(ClassId::Double, m, n, t));
  });
  def("spzeros", [sizePair](In&, Values& a, int) {
    Eigen::Index m, n;
    sizePair(a, m, n);
    return one(Sp::zeros(ClassId::Double, m, n));
  });
  def("spalloc", [strictSize](In&, Values& a, int) {
    nargs(a, 2, 3);
    Array s = Sp::zeros(ClassId::Double, strictSize(a[0]), strictSize(a[1]));
    if (a.size() == 3) {  // a very large reserve would only cost memory
      const Eigen::Index n = std::min<Eigen::Index>(strictSize(a[2]), Eigen::Index(1) << 24);
      if (n > 0) s.template mutableSparse<double>().data().reserve(n);
    }
    return one(s);
  });

  // zeros(..., 'like', S) and ones(..., 'like', S) are sparse.
  for (const char* name : {"zeros", "ones"}) {
    B f = original(name);
    def(name, [f, dense](In& in, Values& a, int nargout) -> Values {
      bool like = a.size() >= 2 && a.back().isSparse() && isText(a[a.size() - 2]) && a[a.size() - 2].text() == "like";
      Values d = dense(a);
      Values r = f(in, d, nargout);
      if (like) {
        if (r[0].ndims() > 2) raise("Sparse arrays must be 2-D", "EigenKleid:sparse:ndims");
        r[0] = Sp::fromDense(r[0]);
      }
      return r;
    });
  }
  if constexpr (Config::complex) {
    if (B f = original("complex")) {
      def("complex", [f, dense, anySparse](In& in, Values& a, int nargout) -> Values {
        Triplets<double> none;
        if (a.size() == 1 && a[0].isSparse() && a[0].isComplex()) return one(a[0]);
        if (a.size() == 1 && a[0].isSparse())
          a.push_back(Sp::fromTriplets(ClassId::Double, a[0].rows(), a[0].cols(), none));
        const bool sp = anySparse(a);
        if (sp && a.size() == 2 && a[0].dims() == a[1].dims() && !a[0].isComplex() && !a[1].isComplex() &&
            a[0].is(ClassId::Double) && a[1].is(ClassId::Double)) {
          Triplets<std::complex<double>> t;
          for (int part = 0; part < 2; ++part) {
            const Array s = a[size_t(part)].isSparse() ? a[size_t(part)] : Sp::fromDense(a[size_t(part)]);
            forEachNonzero(s.template sparseData<double>(), [&](Eigen::Index r, Eigen::Index c, double v) {
              t.emplace_back(r, c, part == 0 ? std::complex<double>(v, 0) : std::complex<double>(0, v));
            });
          }
          return one(Sp::fromTriplets(ClassId::Double, a[0].rows(), a[0].cols(), t));
        }
        Values d = dense(a);
        Values r = f(in, d, nargout);
        if (sp && !r.empty()) r[0] = Sp::asSparseResult(r[0]);
        return r;
      });
    }
  }
  def("spones", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    Array s = a[0].isSparse() ? a[0] : Sp::fromDense(Sp::asSparseResult(a[0]));
    Triplets<double> t;
    for (const SparsePos& p : Sp::pattern(s)) t.emplace_back(p.first, p.second, 1.0);
    return one(Sp::fromTriplets(ClassId::Double, s.rows(), s.cols(), t));
  });
  def("nonzeros", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    if (x.isSparse()) return one(Sp::values(x));
    if (!isArithmeticClass(x.classId())) raise("Input must be numeric or logical", "EigenKleid:nonzeros:invalidInput");
    std::vector<Eigen::Index> take;
    std::vector<std::complex<double>> v = x.convertedTo<std::complex<double>>();
    for (size_t k = 0; k < v.size(); ++k)
      if (v[k] != 0.0) take.push_back(Eigen::Index(k));
    return one(Indexing<Config>::gather(x, take, {Eigen::Index(take.size()), 1}));
  });
  def("nzmax", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (a[0].isSparse()) {
      // An empty matrix from spalloc has its reserved space; other results have no spare elements to report.
      const Eigen::Index n = a[0].nnz();
      const Eigen::Index room = n > 0 ? 0 : a[0].visitSparse([&](auto t) -> Eigen::Index {
        return a[0].template sparseData<decltype(t)>().data().allocatedSize();
      });
      return one(number(double(std::max<Eigen::Index>({n, room, 1}))));
    }
    return one(number(double(a[0].numel())));
  });
  def("spfun", [](In& in, Values& a, int) {
    nargs(a, 2, 2);
    Array s = a[1].isSparse() ? a[1] : Sp::fromDense(a[1]);
    Array v = in.callValue(a[0], Values{Sp::values(s)}, 1).at(0);
    if (v.numel() != s.nnz())
      raise("The function must return one value for each nonzero element", "EigenKleid:spfun:size");
    return one(Sp::withValues(s, v));
  });

  // sprand and sprandn: random values at round(density * m * n) different random positions, or at the positions of S.
  for (int normal = 0; normal < 2; ++normal) {
    def(normal ? "sprandn" : "sprand", [normal, strictSize](In&, Values& a, int) -> Values {
      nargs(a, 1, 3);
      auto& g = MathHelpers<Config>::rng();
      rnd::Normal gauss;
      auto draw = [&]() { return normal ? gauss(g) : rnd::uniform(g); };
      Triplets<double> t;
      if (a.size() == 1) {
        Array s = a[0].isSparse() ? a[0] : Sp::fromDense(a[0]);
        for (const SparsePos& p : Sp::pattern(s)) t.emplace_back(p.first, p.second, draw());
        return one(Sp::fromTriplets(ClassId::Double, s.rows(), s.cols(), t));
      }
      nargs(a, 3, 4);
      Eigen::Index m = strictSize(a[0]), n = strictSize(a[1]);
      double density = num(a[2], "Density");
      if (!(density >= 0 && density <= 1)) raise("Density must be between 0 and 1", "EigenKleid:sprand:density");
      double total = double(m) * double(n);
      checkSize({n, 1});
      const double filled = std::round(density * total);
      if (std::min(filled, total - filled) > maxElements()) checkSize({m, n});
      Eigen::Index k = Eigen::Index(filled);
      // The positions to fill, or the positions to leave empty when more than half are filled; sorted by column.
      const bool invert = 2 * double(k) > total;
      const size_t count = size_t(invert ? Eigen::Index(total) - k : k);
      std::vector<SparsePos> chosen;
      const auto byColumn = [](const SparsePos& a, const SparsePos& b) {
        return std::make_pair(a.second, a.first) < std::make_pair(b.second, b.first);
      };
      while (chosen.size() < count) {
        for (size_t i = chosen.size(); i < count; ++i) {
          const auto row = Eigen::Index(rnd::below(uint64_t(m), g));
          chosen.emplace_back(row, Eigen::Index(rnd::below(uint64_t(n), g)));
        }
        std::sort(chosen.begin(), chosen.end(), byColumn);
        chosen.erase(std::unique(chosen.begin(), chosen.end()), chosen.end());
      }
      t.reserve(size_t(k));
      if (invert) {
        auto next = chosen.begin();
        for (Eigen::Index j = 0; j < n; ++j)
          for (Eigen::Index i = 0; i < m; ++i) {
            if (next != chosen.end() && *next == SparsePos(i, j))
              ++next;
            else
              t.emplace_back(i, j, draw());
          }
      } else {
        for (const SparsePos& p : chosen) t.emplace_back(p.first, p.second, draw());
      }
      SparseStorage<double> r(m, n);
      assembleSparse(r, t, [](double, double later) { return later; });
      return one(Array::sparse(ClassId::Double, std::move(r)));
    });
  }

  // spdiags: B = spdiags(A, d), [B, d] = spdiags(A), S = spdiags(B, d, m, n), S = spdiags(B, d, A).
  def("spdiags", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 4);
    // Position of element j of diagonal k in an m x n matrix: by column when m >= n, else by row.
    auto at = [](Eigen::Index m, Eigen::Index n, Eigen::Index k, Eigen::Index j, Eigen::Index& r, Eigen::Index& c) {
      if (m >= n) {
        c = j;
        r = j - k;
      } else {
        r = j;
        c = j + k;
      }
      return r >= 0 && r < m && c >= 0 && c < n;
    };
    auto diagonals = [&](const Array& v) {
      std::vector<Eigen::Index> d;
      Array f = v.full();
      for (Eigen::Index k = 0; k < f.numel(); ++k) d.push_back(diagonal(Array::scalar(f.elementAs<double>(k))));
      return d;
    };
    if (a.size() <= 2) {
      Array A = a[0].isSparse() ? a[0] : Sp::fromDense(Sp::asSparseResult(a[0]));
      Eigen::Index m = A.rows(), n = A.cols(), len = std::min(m, n);
      std::vector<Eigen::Index> d;
      if (a.size() == 2) {
        d = diagonals(a[1]);
      } else {
        std::set<Eigen::Index> found;
        for (const SparsePos& p : Sp::pattern(A)) found.insert(p.second - p.first);
        d.assign(found.begin(), found.end());
      }
      auto extract = [&](auto tag) -> Array {
        using T = decltype(tag);
        SparseStorage<T> s = Sp::template storageAs<T>(A);
        checkSize({len, Eigen::Index(d.size())});
        std::vector<T> out(size_t(len) * d.size(), T(0));
        for (size_t k = 0; k < d.size(); ++k)
          for (Eigen::Index j = 0; j < len; ++j) {
            Eigen::Index r, c;
            if (at(m, n, d[k], j, r, c)) out[size_t(j + Eigen::Index(k) * len)] = s.coeff(r, c);
          }
        return Array::make(ClassId::Double, {len, Eigen::Index(d.size())}, std::move(out), is_complex<T>::value);
      };
      Array B = A.isComplex() ? extract(std::complex<double>()) : extract(double());
      if (nargout > 1) {
        std::vector<double> dv;
        for (Eigen::Index k : d) dv.push_back(double(k));
        return Values{B, Array::make(ClassId::Double, {Eigen::Index(dv.size()), 1}, std::move(dv))};
      }
      return one(B);
    }
    Array Bv = a[0].full();
    std::vector<Eigen::Index> d = diagonals(a[1]);
    Eigen::Index m, n;
    Array base;
    if (a.size() == 3) {
      base = a[2].isSparse() ? a[2] : Sp::fromDense(Sp::asSparseResult(a[2]));
      m = base.rows();
      n = base.cols();
    } else {
      m = count(a[2]);
      n = count(a[3]);
      base = Sp::zeros(ClassId::Double, m, n);
    }
    Eigen::Index rowsB = Bv.rows(), colsB = Bv.cols();
    if (Bv.ndims() == 2 && d.size() == 1 && colsB != 1 && rowsB == 1) std::swap(rowsB, colsB);
    if (Eigen::Index(d.size()) != colsB && !(Bv.numel() == 1))
      raise("The number of diagonals must match the number of columns of B", "EigenKleid:spdiags:sizeMismatch");
    auto run = [&](auto tag) -> Array {
      using T = decltype(tag);
      std::vector<T> bv = Bv.convertedTo<T>();
      std::set<Eigen::Index> replaced(d.begin(), d.end());
      Triplets<T> t;
      SparseStorage<T> s = Sp::template storageAs<T>(base);
      forEachNonzero(s, [&](Eigen::Index r, Eigen::Index c, const T& x) {
        if (!replaced.count(c - r)) t.emplace_back(r, c, x);
      });
      for (size_t k = 0; k < d.size(); ++k)
        for (Eigen::Index j = 0; j < std::min(m, n); ++j) {
          Eigen::Index r, c;
          if (!at(m, n, d[k], j, r, c)) continue;
          size_t src = Bv.numel() == 1 ? 0 : size_t(j + Eigen::Index(k) * rowsB);
          if (j < rowsB || Bv.numel() == 1) t.emplace_back(r, c, bv[src]);
        }
      SparseStorage<T> out(m, n);
      assembleSparse(out, t);
      return Sp::sparseArray(std::move(out));
    };
    if (Bv.isComplex() || base.isComplex()) return one(run(std::complex<double>()));
    return one(run(double()));
  });

  // mustBeNonsparse sees its argument before conversion to full.
  B mustDense = original("mustBeNonsparse");
  def("mustBeNonsparse", [mustDense](In& in, Values& a, int nargout) -> Values {
    if (a.size() == 1 && a[0].isSparse()) raise("Value must be nonsparse", "EigenKleid:validators:mustBeNonsparse");
    return mustDense(in, a, nargout);
  });

  def("mustBeSparse", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    if (!a[0].isSparse() && !a[0].isEmpty()) raise("Value must be sparse", "EigenKleid:validators:mustBeSparse");
    return {};
  });

  // norm of a sparse array from its stored values; the matrix 2-norm uses a full copy.
  B normDense = original("norm");
  def("norm", [normDense, dense](In& in, Values& a, int nargout) -> Values {
    if (a.empty() || a.size() > 2 || !a[0].isSparse() || a[0].ndims() != 2) {
      Values d = dense(a);
      return normDense(in, d, nargout);
    }
    const Array& S = a[0];
    std::string kind = a.size() > 1 && isText(a[1]) ? a[1].text() : "";
    for (char& ch : kind) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    bool numericP =
        a.size() > 1 && !isText(a[1]) && isArithmeticClass(a[1].classId()) && a[1].numel() == 1 && !a[1].isComplex();
    if (a.size() > 1 && !numericP && kind != "fro" && kind != "inf") {
      Values d = dense(a);
      return normDense(in, d, nargout);
    }
    double p = numericP ? a[1].elementAs<double>(0) : 2;
    if (kind == "inf") p = std::numeric_limits<double>::infinity();
    const bool vector = S.rows() == 1 || S.cols() == 1;
    if (!vector && (p == 1 || p == std::numeric_limits<double>::infinity())) return one(number(Sp::norm(S, p == 1)));
    std::vector<double> mag;
    Array vals = Sp::values(S);
    if (vals.isComplex())
      for (const auto& z : vals.convertedTo<std::complex<double>>()) mag.push_back(std::abs(z));
    else
      for (double x : vals.convertedTo<double>()) mag.push_back(std::abs(x));
    if (std::any_of(mag.begin(), mag.end(), [](double m) { return std::isnan(m); }))
      return one(number(std::numeric_limits<double>::quiet_NaN()));
    if (kind == "fro" || (vector && p == 2)) {
      double scale = 0, r = 0;
      for (double m : mag) scale = std::max(scale, m);
      if (scale > 0 && std::isfinite(scale)) {
        for (double m : mag) r += (m / scale) * (m / scale);
        return one(number(scale * std::sqrt(r)));
      }
      return one(number(scale));
    }
    if (vector && p > 0) {
      double r = 0;
      if (std::isinf(p))
        for (double m : mag) r = std::max(r, m);
      else if (p == 1)
        for (double m : mag) r += m;
      else {
        for (double m : mag) r += std::pow(m, p);
        r = std::pow(r, 1 / p);
      }
      return one(number(r));
    }
    Values d = dense(a);
    return normDense(in, d, nargout);
  });

  // spconvert([i j v]) or spconvert([i j re im]): the largest indices give the size.
  def("spconvert", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    const Array& D = a[0];
    if (D.isSparse()) return one(D);
    if (!isArithmeticClass(D.classId()) || D.is(ClassId::Char) || D.isComplex() || D.ndims() != 2 ||
        (D.cols() != 3 && D.cols() != 4))
      raise("spconvert: the argument must be a real matrix with 3 or 4 columns", "EigenKleid:spconvert:badInput");
    std::vector<double> v = D.convertedTo<double>();
    const Eigen::Index r = D.rows();
    const bool cplx = D.cols() == 4;
    Eigen::Index m = 0, n = 0;
    std::vector<Eigen::Index> I(static_cast<size_t>(r)), J(static_cast<size_t>(r));
    for (Eigen::Index k = 0; k < r; ++k) {
      double i = v[size_t(k)], j = v[size_t(k + r)];
      if (!(i >= 1) || !(j >= 1) || i != std::floor(i) || j != std::floor(j) || i > 9e15 || j > 9e15)
        raise("spconvert: indices must be positive integers", "EigenKleid:spconvert:badIndex");
      I[size_t(k)] = Eigen::Index(i) - 1;
      J[size_t(k)] = Eigen::Index(j) - 1;
      m = std::max(m, I[size_t(k)] + 1);
      n = std::max(n, J[size_t(k)] + 1);
    }
    if (cplx) {
      if constexpr (Config::complex) {
        Triplets<std::complex<double>> t;
        for (Eigen::Index k = 0; k < r; ++k)
          t.emplace_back(I[size_t(k)], J[size_t(k)], std::complex<double>(v[size_t(k + 2 * r)], v[size_t(k + 3 * r)]));
        SparseStorage<std::complex<double>> S(m, n);
        assembleSparse(S, t);
        return one(Sp::template sparseArray<std::complex<double>>(std::move(S)));
      } else {
        raise("spconvert: complex values are disabled in this build", "EigenKleid:spconvert:complexDisabled");
      }
    }
    Triplets<double> t;
    for (Eigen::Index k = 0; k < r; ++k) t.emplace_back(I[size_t(k)], J[size_t(k)], v[size_t(k + 2 * r)]);
    SparseStorage<double> S(m, n);
    assembleSparse(S, t);
    return one(Sp::template sparseArray<double>(std::move(S)));
  });

  // chol of a sparse matrix; [R, p, Q] = chol(S) orders S by approximate minimum degree so that R'*R = Q'*S*Q.
  // Ref (ordering): Amestoy, Davis & Duff, SIAM J. Matrix Anal. Appl. 17 (1996).
  B cholDense = original("chol");
  def("chol", [cholDense, dense](In& in, Values& a, int nargout) -> Values {
    if (a.empty() || !a[0].isSparse()) {
      Values d = dense(a);
      return cholDense(in, d, nargout);
    }
    nargs(a, 1, 3);
    if (nargout > 3) raise("Too many output arguments", "EigenKleid:maxlhs");
    bool lowerForm = false, vectorOut = false;
    for (size_t k = 1; k < a.size(); ++k) {
      std::string opt = isText(a[k]) ? a[k].text() : std::string();
      for (char& ch : opt) ch = char(std::tolower(static_cast<unsigned char>(ch)));
      if (opt == "lower" || opt == "upper")
        lowerForm = opt == "lower";
      else if (opt == "vector" || opt == "matrix")
        vectorOut = opt == "vector";
      else
        raise("chol: the option must be 'upper', 'lower', 'vector' or 'matrix'", "EigenKleid:chol:badOption");
    }
    const Array& A = a[0];
    if (A.rows() != A.cols()) raise("chol: the matrix must be square", "EigenKleid:chol:notSquare");
    auto run = [&](auto tag) -> Values {
      using T = decltype(tag);
      using Index = Eigen::Index;
      using Chol = SparseChol<T>;
      const Index n = A.rows();
      SparseStorage<T> S = Sp::template storageAs<T>(A);
      Triplets<T> tc;
      for (Index c = 0; c < n; ++c)
        for (typename SparseStorage<T>::InnerIterator it(S, c); it; ++it) {
          if (!lowerForm && it.row() <= c) tc.emplace_back(it.row(), c, it.value());
          if (lowerForm && it.row() >= c) tc.emplace_back(c, it.row(), Chol::conjOf(it.value()));
        }
      SparseStorage<T> C(n, n);
      assembleSparse(C, tc);
      std::vector<Index> q(static_cast<size_t>(n));
      std::iota(q.begin(), q.end(), Index(0));
      if (nargout == 3) {
        Eigen::PermutationMatrix<Eigen::Dynamic, Eigen::Dynamic, Index> perm;
        Eigen::AMDOrdering<Index> amd;
        amd(C, perm);
        for (Index i = 0; i < n; ++i) q[size_t(i)] = perm.indices()(i);
        std::vector<Index> pinv(static_cast<size_t>(n));
        for (Index i = 0; i < n; ++i) pinv[size_t(q[size_t(i)])] = i;
        Triplets<T> tp;
        for (const auto& e : tc) {
          Index r = pinv[size_t(e.row())], c = pinv[size_t(e.col())];
          if (r <= c)
            tp.emplace_back(r, c, e.value());
          else
            tp.emplace_back(c, r, Chol::conjOf(e.value()));
        }
        C.setZero();
        assembleSparse(C, tp);
      }
      Chol f;
      f.factor(C);
      if (f.failed && nargout < 2) raise("Matrix must be positive definite", "EigenKleid:posdef");
      SparseStorage<T> R = f.result(n);
      Values out;
      if (lowerForm) {
        SparseStorage<T> L = R.adjoint();
        out.push_back(Sp::template sparseArray<T>(std::move(L)));
      } else {
        out.push_back(Sp::template sparseArray<T>(std::move(R)));
      }
      if (nargout > 1) out.push_back(number(double(f.failed)));
      if (nargout > 2) {
        if (vectorOut) {
          std::vector<double> qv;
          for (Index i : q) qv.push_back(double(i + 1));
          out.push_back(Array::make(ClassId::Double, {1, n}, std::move(qv)));
        } else {
          Triplets<double> tq;
          for (Index i = 0; i < n; ++i) tq.emplace_back(q[size_t(i)], i, 1.0);
          SparseStorage<double> Q(n, n);
          assembleSparse(Q, tq);
          out.push_back(Sp::template sparseArray<double>(std::move(Q)));
        }
      }
      return out;
    };
    if constexpr (Config::complex)
      if (A.isComplex()) return run(std::complex<double>());
    return run(double());
  });

  // [L, U, P, Q, R] = lu(S, threshold, 'vector') with P * (R \ S) * Q = L * U.
  B luDense = original("lu");
  def("lu", [luDense](In& in, Values& a, int nargout) -> Values {
    if (a.empty() || !a[0].isSparse()) return luDense(in, a, nargout);
    nargs(a, 1, 3);
    if (nargout > 5) raise("Too many output arguments", "EigenKleid:maxlhs");
    const Array& A = a[0];
    bool vectorOut = false, given = false;
    // With a fourth output, the order of the columns also keeps L and U sparse.
    double threshold = nargout > 3 ? num(in.callLibrary("spparms", {Array::charRow("piv_tol")}, 1)[0]) : 1;
    for (size_t k = 1; k < a.size(); ++k) {
      if (isText(a[k])) {
        std::string opt = a[k].text();
        for (char& ch : opt) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        if (opt != "vector" && opt != "matrix")
          raise("lu: the option must be 'vector' or 'matrix'", "EigenKleid:lu:badOption");
        vectorOut = opt == "vector";
        continue;
      }
      const bool real = isArithmeticClass(a[k].classId()) && !a[k].isComplex();
      if (given || !real || a[k].numel() < 1 || a[k].numel() > 2)
        raise("lu: the threshold must have one or two real numbers", "EigenKleid:lu:badThreshold");
      given = true;
      threshold = a[k].template convertedTo<double>()[0];
      if (!(threshold >= 0 && threshold <= 1))
        raise("lu: the threshold must be from 0 to 1", "EigenKleid:lu:badThreshold");
    }
    auto run = [&](auto tag) -> Values {
      using T = decltype(tag);
      using Index = Eigen::Index;
      SparseStorage<T> S = Sp::template storageAs<T>(A);
      S.makeCompressed();
      const Index m = S.rows(), n = S.cols(), steps = std::min(m, n);
      std::vector<double> scale(size_t(m), 0);
      if (nargout == 5) {
        for (Index c = 0; c < n; ++c)
          for (typename SparseStorage<T>::InnerIterator it(S, c); it; ++it)
            scale[size_t(it.row())] += std::abs(it.value());
        for (double& x : scale)
          if (x == 0) x = 1;
        for (Index c = 0; c < n; ++c)
          for (typename SparseStorage<T>::InnerIterator it(S, c); it; ++it) it.valueRef() /= scale[size_t(it.row())];
      }
      std::vector<Index> q(static_cast<size_t>(n));
      std::iota(q.begin(), q.end(), Index(0));
      if (nargout > 3 && m > 0 && n > 0 && S.nonZeros() > 0) {
        Eigen::PermutationMatrix<Eigen::Dynamic, Eigen::Dynamic, Index> perm;
        Eigen::COLAMDOrdering<Index>()(S, perm);
        for (Index i = 0; i < n; ++i) q[size_t(perm.indices()(i))] = i;
      }
      const SparseLuFactors<T> f(S, q, threshold);
      const auto make = [](Index r, Index c, auto& triplets) {
        using V = std::decay_t<decltype(triplets.front().value())>;
        SparseStorage<V> M(r, c);
        assembleSparse(M, triplets);
        return Sp::template sparseArray<V>(std::move(M));
      };
      Triplets<T> lower, upper;
      const auto rowOf = [&](Index i) { return nargout == 2 ? f.p[size_t(i)] : i; };
      if (nargout > 1)
        for (Index k = 0; k < steps; ++k) lower.emplace_back(rowOf(k), k, T(1));
      for (Index k = 0; k < steps; ++k)
        for (const auto& e : f.lower[size_t(k)]) lower.emplace_back(rowOf(e.first), k, e.second);
      for (Index k = 0; k < n; ++k)
        for (const auto& e : f.upper[size_t(k)]) (nargout > 1 ? upper : lower).emplace_back(e.first, k, e.second);
      if (nargout <= 1) return one(make(m, n, lower));
      Values out{make(m, steps, lower), make(steps, n, upper)};
      const auto permutation = [&](const std::vector<Index>& v, bool ofRows) {
        const Index size = Index(v.size());
        if (vectorOut) {
          std::vector<double> d;
          for (const Index i : v) d.push_back(double(i + 1));
          return Array::make(ClassId::Double, {size, 1}, std::move(d));
        }
        Triplets<double> e;
        for (Index i = 0; i < size; ++i)
          ofRows ? e.emplace_back(i, v[size_t(i)], 1.0) : e.emplace_back(v[size_t(i)], i, 1.0);
        return make(size, size, e);
      };
      if (nargout > 2) out.push_back(permutation(f.p, true));
      if (nargout > 3) out.push_back(permutation(q, false));
      if (nargout > 4) {
        Triplets<double> e;
        for (Index i = 0; i < m; ++i) e.emplace_back(i, i, scale[size_t(i)]);
        out.push_back(make(m, m, e));
      }
      return out;
    };
    if constexpr (Config::complex)
      if (A.isComplex()) return run(std::complex<double>());
    return run(double());
  });

  // p = amd(S): an order of the rows and columns of S + S' that keeps the factors of S(p, p) sparse.
  // Ref: Amestoy, Davis & Duff, SIAM J. Matrix Anal. Appl. 17 (1996) 886. https://doi.org/10.1137/S0895479894278952
  def("amd", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    using Index = Eigen::Index;
    const Array& A = a[0];
    if (!(isArithmeticClass(A.classId()) || A.is(ClassId::Logical)) || A.ndims() != 2)
      raise("amd: S must be a numeric matrix", "EigenKleid:amd:badInput");
    if (A.rows() != A.cols()) raise("amd: S must be a square matrix", "EigenKleid:amd:notSquare");
    if (a.size() > 1 && !a[1].is(ClassId::Struct))
      raise("amd: the options must be a struct", "EigenKleid:amd:badOptions");
    const Index n = A.rows();
    std::vector<double> p(static_cast<size_t>(n));
    if (n > 0) {
      Triplets<double> t;
      const auto add = [&](Index i, Index j) { t.emplace_back(i, j, 1.0); };
      if (A.isSparse()) {
        A.visitSparse([&](auto tag) {
          using T = decltype(tag);
          const SparseStorage<T>& s = A.sparseData<T>();
          for (Index c = 0; c < n; ++c)
            for (typename SparseStorage<T>::InnerIterator it(s, c); it; ++it) add(it.row(), c);
          return 0;
        });
      } else {
        const Array nonzero = O::compare(syntax::Op::Ne, A, number(0));
        const std::vector<uint8_t>& v = nonzero.data<uint8_t>();
        for (size_t k = 0; k < v.size(); ++k)
          if (v[k]) add(Index(k) % n, Index(k) / n);
      }
      SparseStorage<double> S(n, n);
      assembleSparse(S, t);
      Eigen::PermutationMatrix<Eigen::Dynamic, Eigen::Dynamic, Index> perm;
      Eigen::AMDOrdering<Index>()(S, perm);
      for (Index i = 0; i < n; ++i) p[size_t(i)] = double(perm.indices()(i) + 1);
    }
    return one(Array::make(ClassId::Double, {1, n}, std::move(p)));
  });

  def("ilu", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    if (nargout > 3) raise("Too many output arguments", "EigenKleid:maxlhs");
    const Array& A = a[0];
    if (!A.isSparse() || A.rows() != A.cols() || A.ndims() != 2)
      raise("ilu: A must be a sparse square matrix", "EigenKleid:ilu:notSparseSquare");
    IluOptions o;
    if (a.size() > 1 && !(a[1].isEmpty() && !a[1].is(ClassId::Struct))) {
      if (!a[1].is(ClassId::Struct) || a[1].numel() != 1)
        raise("ilu: options must be a scalar struct", "EigenKleid:ilu:badOptions");
      const StructData& sd = a[1].structData();
      auto lower = [](std::string t) {
        for (char& ch : t) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        return t;
      };
      for (size_t f = 0; f < sd.fields.size(); ++f) {
        std::string name = lower(sd.fields[f]);
        const Array& v = sd.values[f];
        auto real = [&](const char* what) {
          if (!isNumericClass(v.classId()) || v.numel() != 1 || v.isComplex())
            raise(std::string("ilu: ") + what + " must be a real scalar", "EigenKleid:ilu:badOptions");
          return v.elementAs<double>(0);
        };
        if (name == "type") {
          std::string t = lower(text(v, "type"));
          if (t == "nofill")
            o.type = IluOptions::NoFill;
          else if (t == "crout")
            o.type = IluOptions::Crout;
          else if (t == "ilutp")
            o.type = IluOptions::IluTP;
          else
            raise("ilu: type must be 'nofill', 'crout' or 'ilutp'", "EigenKleid:ilu:badType");
        } else if (name == "droptol") {
          o.droptol = real("droptol");
          if (!(o.droptol >= 0)) raise("ilu: droptol must be nonnegative", "EigenKleid:ilu:badDroptol");
        } else if (name == "milu") {
          std::string t = lower(text(v, "milu"));
          if (t == "off")
            o.milu = IluOptions::Off;
          else if (t == "row")
            o.milu = IluOptions::Row;
          else if (t == "col")
            o.milu = IluOptions::Col;
          else
            raise("ilu: milu must be 'off', 'row' or 'col'", "EigenKleid:ilu:badMilu");
        } else if (name == "udiag") {
          double u = real("udiag");
          if (u != 0 && u != 1) raise("ilu: udiag must be 0 or 1", "EigenKleid:ilu:badUdiag");
          o.udiag = u == 1;
        } else if (name == "thresh") {
          o.thresh = real("thresh");
          if (!(o.thresh >= 0 && o.thresh <= 1))
            raise("ilu: thresh must be between 0 and 1", "EigenKleid:ilu:badThresh");
        } else {
          raise("ilu: unknown option '" + sd.fields[f] + "'", "EigenKleid:ilu:badOptions");
        }
      }
    }
    auto run = [&](auto tag) -> Values {
      using T = decltype(tag);
      using Index = Eigen::Index;
      using RowMat = typename IluRows<T>::RowMat;
      const Index n = A.rows();
      SparseStorage<T> S = Sp::template storageAs<T>(A);
      std::vector<double> colNorm(size_t(n), 0.0);
      for (Index c = 0; c < n; ++c) colNorm[size_t(c)] = S.col(c).norm();
      // The transposed form factors A' with unit upper factor: MILU 'col' and row pivoting P*A.
      const bool transposed = o.milu == IluOptions::Col || (o.type == IluOptions::IluTP && o.milu == IluOptions::Off);
      RowMat M = transposed ? RowMat(S.transpose()) : RowMat(S);
      IluRows<T> f;
      Index bad = transposed ? f.factor(M, o, [&](Index i, Index) { return colNorm[size_t(i)]; })
                             : f.factor(M, o, [&](Index, Index c) { return colNorm[size_t(c)]; });
      if (bad) raise("ilu: encountered a zero pivot at row " + std::to_string(bad), "EigenKleid:ilu:zeroPivot");
      Triplets<T> tl, tu, tp;
      const bool permuted = nargout == 3;
      for (Index i = 0; i < n; ++i) {
        const auto& lo = f.lower[size_t(i)];
        const auto& up = f.upper[size_t(i)];
        T d = f.pivot[size_t(i)];
        if (!transposed) {
          // A*Q = L*U; with fewer than three outputs U*Q' is returned.
          tl.emplace_back(i, i, T(1));
          for (size_t e = 0; e < lo.cols.size(); ++e) {
            Index k = f.qinv[size_t(lo.cols[e])];
            tl.emplace_back(i, k, lo.vals[e] / f.pivot[size_t(k)]);
          }
          tu.emplace_back(i, permuted ? i : f.q[size_t(i)], d);
          for (size_t e = 0; e < up.cols.size(); ++e)
            tu.emplace_back(i, permuted ? f.qinv[size_t(up.cols[e])] : up.cols[e], up.vals[e]);
        } else {
          // Q'*A = L*U with L = Um', U = Lm'; with fewer than three outputs Q*L is returned.
          tl.emplace_back(permuted ? i : f.q[size_t(i)], i, T(1));
          for (size_t e = 0; e < up.cols.size(); ++e)
            tl.emplace_back(permuted ? f.qinv[size_t(up.cols[e])] : up.cols[e], i, up.vals[e] / d);
          tu.emplace_back(i, i, d);
          for (size_t e = 0; e < lo.cols.size(); ++e) tu.emplace_back(f.qinv[size_t(lo.cols[e])], i, lo.vals[e]);
        }
        if (permuted) {
          if (transposed)
            tp.emplace_back(i, f.q[size_t(i)], T(1));
          else
            tp.emplace_back(f.q[size_t(i)], i, T(1));
        }
      }
      SparseStorage<T> L(n, n), U(n, n);
      assembleSparse(L, tl);
      assembleSparse(U, tu);
      if (nargout <= 1) {
        SparseStorage<T> W = L + U;
        for (Index i = 0; i < n; ++i) W.coeffRef(i, i) -= T(1);
        W.prune(T(0));
        return one(Sp::template sparseArray<T>(std::move(W)));
      }
      Values out{Sp::template sparseArray<T>(std::move(L)), Sp::template sparseArray<T>(std::move(U))};
      if (permuted) {
        SparseStorage<double> P(n, n);
        Triplets<double> td;
        for (const auto& t : tp) td.emplace_back(t.row(), t.col(), 1.0);
        assembleSparse(P, td);
        out.push_back(Sp::template sparseArray<double>(std::move(P)));
      }
      return out;
    };
    if constexpr (Config::complex)
      if (A.isComplex()) return run(std::complex<double>());
    return run(double());
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif
