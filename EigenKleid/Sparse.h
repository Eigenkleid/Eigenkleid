// EigenKleid: sparse double and logical matrices of Interpreter<Config>.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Sparse_H
#define EigenKleid_Sparse_H

#include "ExactSum.h"
#include "Ops.h"
#include <Eigen/OrderingMethods>
#include <Eigen/SparseLU>

namespace EigenKleid {
namespace internal {

template <typename T>
using Triplets = std::vector<Eigen::Triplet<T, Eigen::Index>>;

// Calls f(row, col, value) for each stored element of m in column-major order.
template <typename T, typename F>
void forEachNonzero(const SparseStorage<T>& m, F&& f) {
  for (Eigen::Index c = 0; c < m.outerSize(); ++c)
    for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it) f(it.row(), it.col(), it.value());
}

// Row and column of a stored element.
using SparsePos = std::pair<Eigen::Index, Eigen::Index>;

template <typename Config>
struct SparseOps {
  using O = Ops<Config>;
  using Op = syntax::Op;

  // ---- conversion ----

  // A dense double or logical 2-D array as sparse.
  static Array fromDense(const Array& a);

  template <typename T>
  static Array build(ClassId c, const Array& a) {
    const std::vector<T>& d = a.data<T>();
    Eigen::Index R = a.rows(), C = a.cols();
    checkSize({C, 1});
    Triplets<T> t;
    for (Eigen::Index j = 0; j < C; ++j)
      for (Eigen::Index i = 0; i < R; ++i) {
        const T& x = d[size_t(i + j * R)];
        if (!(x == T(0))) t.emplace_back(i, j, x);
      }
    return fromTriplets(c, R, C, t);
  }

  // Sparse array of class c from triplets; values at the same position are added (logical: or).
  template <typename T>
  static Array fromTriplets(ClassId c, Eigen::Index R, Eigen::Index C, Triplets<T>& t) {
    checkSize({C, 1});
    SparseStorage<T> m(R, C);
    if constexpr (std::is_same<T, uint8_t>::value)
      assembleSparse(m, t, [](uint8_t x, uint8_t y) { return uint8_t(x || y); });
    else
      assembleSparse(m, t);
    return Array::sparse(c, std::move(m));
  }

  // Sparse array of class c from n entries of a program: value(k) at (row(k), col(k)). Entries at the same position are
  // added (logical: or), and a sum does not depend on their order. The entries go to their columns directly, so that
  // apart from the result only the longest column that is not in order needs memory.
  template <typename T, typename Row, typename Col, typename Value>
  static Array fromEntries(ClassId c, Eigen::Index R, Eigen::Index C, size_t n, Row row, Col col, Value value) {
    checkSize({C, 1});
    SparseStorage<T> m(R, C);
    m.resizeNonZeros(Eigen::Index(n));
    Eigen::Index *const next = m.outerIndexPtr(), *const inner = m.innerIndexPtr();
    T* const values = m.valuePtr();
    // next[j] is the place of the next entry of column j; at the end this is the start of column j + 1.
    eachPolled(n, [&](size_t k) { ++next[col(k) + 1]; });
    for (Eigen::Index j = 0; j < C; ++j) next[j + 1] += next[j];
    eachPolled(n, [&](size_t k) {
      const Eigen::Index to = next[col(k)]++;
      inner[to] = row(k);
      values[to] = value(k);
    });
    std::vector<std::pair<Eigen::Index, T>> part;
    Eigen::Index from = 0, out = 0;
    for (Eigen::Index j = 0; j < C; ++j) {
      if (j % 65536 == 0) pollInterrupt();
      const Eigen::Index end = next[j];
      next[j] = out;
      if (std::adjacent_find(inner + from, inner + end, std::greater_equal<Eigen::Index>()) == inner + end) {
        if (out != from) {
          std::copy(inner + from, inner + end, inner + out);
          std::copy(values + from, values + end, values + out);
        }
        out += end - from;
      } else {
        part.clear();
        for (Eigen::Index k = from; k < end; ++k) part.emplace_back(inner[k], values[k]);
        sortPolled(part, [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t k = 0, last; k < part.size(); k = last, ++out) {
          for (last = k + 1; last < part.size() && part[last].first == part[k].first;) ++last;
          inner[out] = part[k].first;
          values[out] = sum(&part[k], last - k);
        }
      }
      from = end;
    }
    next[C] = out;
    m.data().resize(out);
    return Array::sparse(c, std::move(m));
  }
  static uint8_t sum(const std::pair<Eigen::Index, uint8_t>* t, size_t n) {
    return std::any_of(t, t + n, [](const auto& x) { return x.second != 0; });
  }
  static double sum(const std::pair<Eigen::Index, double>* t, size_t n) {
    if (n <= 2) return n == 1 ? t[0].second : t[0].second + t[1].second;  // only one rounding
    return ExactSum::of(n, [t](size_t k) { return t[k].second; });
  }
  static std::complex<double> sum(const std::pair<Eigen::Index, std::complex<double>>* t, size_t n) {
    if (n <= 2) return n == 1 ? t[0].second : t[0].second + t[1].second;
    return {ExactSum::of(n, [t](size_t k) { return t[k].second.real(); }),
            ExactSum::of(n, [t](size_t k) { return t[k].second.imag(); })};
  }

  // An empty (all zero) sparse array.
  static Array zeros(ClassId c, Eigen::Index R, Eigen::Index C, bool cplx = false) {
    checkSize({C, 1});
    if (c == ClassId::Logical) return Array::sparse(c, SparseStorage<uint8_t>(R, C));
    if (cplx) return Array::sparse(ClassId::Double, SparseStorage<std::complex<double>>(R, C));
    return Array::sparse(ClassId::Double, SparseStorage<double>(R, C));
  }

  // The storage of s converted to element type T.
  template <typename T>
  static SparseStorage<T> storageAs(const Array& s) {
    return s.visitSparse([&](auto tag) -> SparseStorage<T> {
      using S = decltype(tag);
      if constexpr (std::is_same<S, T>::value)
        return s.sparseData<T>();
      else if constexpr (is_complex<S>::value && !is_complex<T>::value)
        return s.sparseData<S>().real().template cast<T>();
      else
        return s.sparseData<S>().template cast<T>();
    });
  }

  // A dense array as an Eigen matrix of T.
  template <typename T>
  static Mat<T> denseMatrix(const Array& a) {
    if (a.isSparse()) return Mat<T>(storageAs<T>(a));
    std::vector<T> tmp;
    const std::vector<T>& v = asVector<T>(a, tmp);
    return Eigen::Map<const Mat<T>>(v.data(), a.rows(), a.cols());
  }

  template <typename T>
  static Array denseArray(const Mat<T>& m) {
    Array out = Array::make(ClassId::Double, {m.rows(), m.cols()}, std::vector<T>(m.data(), m.data() + m.size()),
                            is_complex<T>::value);
    out.narrowComplex();
    return out;
  }

  template <typename T>
  static Array sparseArray(SparseStorage<T> m) {
    Array out = Array::sparse(ClassId::Double, std::move(m));
    out.narrowComplex();
    return out;
  }

  // P = A * B, made exactly symmetric when B is A.', or Hermitian when B is A', also with a factor 2^k or -2^k.
  template <typename T>
  static SparseStorage<T> symmetricProduct(SparseStorage<T> P, const SparseStorage<T>& A, const SparseStorage<T>& B) {
    if (A.rows() != B.cols() || A.nonZeros() != B.nonZeros() || P.nonZeros() == 0) return P;
    auto matches = [&](const SparseStorage<T>& C) {
      PowerOf2Ratio<double> ratio;
      for (Eigen::Index j = 0; j < B.outerSize(); ++j) {
        typename SparseStorage<T>::InnerIterator c(C, j), b(B, j);
        for (; c && b; ++c, ++b) {
          if (c.row() != b.row()) return false;
          if (!ratio.holds(c.value(), b.value())) return false;
        }
        if (c || b) return false;
      }
      return true;
    };
    bool conjugate = false;
    if constexpr (is_complex<T>::value) conjugate = matches(SparseStorage<T>(A.adjoint()));
    if (!conjugate && !matches(SparseStorage<T>(A.transpose()))) return P;
    SparseStorage<T> L = P.template triangularView<Eigen::Lower>(),
                     S = P.template triangularView<Eigen::StrictlyLower>();
    if constexpr (is_complex<T>::value) {
      if (conjugate) {
        for (Eigen::Index j = 0; j < L.outerSize(); ++j)
          for (typename SparseStorage<T>::InnerIterator it(L, j); it; ++it)
            if (it.row() == j) it.valueRef() = T(it.value().real());
        return L + SparseStorage<T>(S.adjoint());
      }
    }
    return L + SparseStorage<T>(S.transpose());
  }

  // Positions of the stored elements of s, in column-major order.
  static std::vector<SparsePos> pattern(const Array& s);

  // The stored values of s as a dense column in column-major order.
  static Array values(const Array& s);

  // op of a sparse matrix a and a vector b that is repeated for each row or column; false when the result is not
  // sparse.
  static bool repeatVector(Op op, const Array& a, const Array& b, bool swap, Array& out);

  // The element of a real vector for the row or the column of each stored value of s, as a dense column.
  static Array vectorAtPattern(const Array& s, const Array& v, bool byRow);

  // The values of s at sorted positions pos (zero where s has no element), as a dense column of the class of s.
  static Array valuesAt(const Array& s, const std::vector<SparsePos>& pos);

  // A sparse R x C array with the values v (a dense double or logical column); zeros are dropped. each(f) calls
  // f(row, col) for the position of each value, in column-major order and without repeats.
  template <typename Each>
  static Array fromPositions(Eigen::Index R, Eigen::Index C, const Array& v, Each&& each);

  // The same with the positions in a list.
  static Array fromPattern(Eigen::Index R, Eigen::Index C, const std::vector<SparsePos>& pos, const Array& v) {
    assert(size_t(v.numel()) == pos.size());
    return fromPositions(R, C, v, [&](auto&& f) {
      for (const SparsePos& p : pos) f(p.first, p.second);
    });
  }

  // A sparse array with the pattern of s and the values v.
  static Array withValues(const Array& s, const Array& v) {
    assert(v.numel() == s.nnz());
    return fromPositions(s.rows(), s.cols(), v, [&](auto&& f) {
      s.visitSparse([&](auto tag) {
        using T = decltype(tag);
        forEachNonzero(s.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T&) { f(r, c); });
        return 0;
      });
    });
  }

  // withValues(s, f(values(s))) for a function f of each value alone. Works in blocks, so that only the result needs
  // memory. f gets and gives dense columns, whose class does not depend on the values.
  template <typename F>
  static Array mapValues(const Array& s, F&& f) {
    constexpr Eigen::Index block = 65536;
    if (s.nnz() == 0) return withValues(s, f(values(s)));
    return s.visitSparse([&](auto tag) -> Array {
      using T = decltype(tag);
      const SparseStorage<T>& m = s.sparseData<T>();
      if (!m.isCompressed()) return withValues(s, f(values(s)));
      const Eigen::Index n = m.nonZeros();
      const auto part = [&](Eigen::Index k) {
        const T *const from = m.valuePtr() + k, *const to = from + std::min(block, n - k);
        return Array(f(Array::make(s.classId(), {to - from, 1}, std::vector<T>(from, to), s.isComplex())));
      };
      // The result from value k on, whose block is v; r has the values before it.
      const auto fill = [&](auto& r, Eigen::Index& k, Array& v) {
        using U = typename std::decay_t<decltype(r)>::Scalar;
        while (true) {
          if (v.isComplex() && !is_complex<U>::value) return false;
          std::vector<U> tmp;
          const std::vector<U>& x = asVector<U>(v, tmp);
          std::copy(x.begin(), x.end(), r.valuePtr() + k);
          if ((k += block) >= n) return true;
          pollInterrupt();
          v = part(k);
        }
      };
      const auto start = [&](auto& r) {
        r.resizeNonZeros(n);
        std::copy_n(m.outerIndexPtr(), m.cols() + 1, r.outerIndexPtr());
        std::copy_n(m.innerIndexPtr(), n, r.innerIndexPtr());
      };
      Eigen::Index k = 0;
      Array v = part(0);
      if (!v.is(ClassId::Logical) && !v.is(ClassId::Double)) return withValues(s, f(values(s)));  // an error
      if (v.is(ClassId::Logical)) {
        SparseStorage<uint8_t> r(m.rows(), m.cols());
        start(r);
        fill(r, k, v);
        return Array::sparse(ClassId::Logical, std::move(r));
      }
      SparseStorage<double> r(m.rows(), m.cols());
      if (!v.isComplex()) {
        start(r);
        if (fill(r, k, v)) return Array::sparse(ClassId::Double, std::move(r));
      }
      // The first block with complex values.
      SparseStorage<std::complex<double>> z(m.rows(), m.cols());
      start(z);
      std::copy_n(r.valuePtr(), k, z.valuePtr());
      r = SparseStorage<double>();
      fill(z, k, v);
      return sparseArray(std::move(z));
    });
  }

  // A 1x1 dense zero of the class of a.
  static Array zeroLike(const Array& a) { return Array::zeros(a.classId(), {1, 1}); }

  static bool isZeroScalar(const Array& r) {
    if (r.numel() != 1 || !isArithmeticClass(r.classId())) return false;
    return r.elementAs<std::complex<double>>(0) == std::complex<double>(0);
  }

  // A dense result of an operation that has a sparse result as sparse when the class allows it.
  static Array asSparseResult(const Array& r) {
    if ((r.is(ClassId::Double) || r.is(ClassId::Logical)) && r.ndims() == 2) return fromDense(r);
    return r;
  }

  // ---- elementwise operators ----

  // True when op on these operands gives a sparse result.
  static bool sparseResult(Op op, bool as, bool bs);

  // +, -, .*, ./, .\, .^, comparisons, & and | with at least one sparse operand.
  static Array elementwise(Op op, const Array& a, const Array& b);
  // mask & (a op b) for a column and a row of the size of the sparse mask: only the elements in its pattern.
  static bool maskedComparison(const Array& mask, Op op, const Array& a, const Array& b, Array& out);

  // op on two sparse arrays of the same size when op(0, 0) is 0: only the union of their patterns is computed.
  static Array unionOp(Op op, const Array& a, const Array& b);

  static Array negate(const Array& a) {
    return mapValues(a, [](const Array& v) { return O::negate(v); });
  }

  static Array logicalNot(const Array& a) { return fromDense(O::logicalNot(a.full())); }

  static bool isTrue(const Array& a) {
    if (a.isEmpty()) return false;
    O::checkNoNaN(values(a));
    return a.nnz() == a.numel();
  }

  static Array transpose(const Array& a, bool conjugate);

  // double(S) and logical(S) stay sparse; other classes give a dense result.
  static Array convert(const Array& a, ClassId to);

  // ---- matrix operators ----

  static bool sparseClass(const Array& a) { return a.is(ClassId::Double) || a.is(ClassId::Logical); }

  static Array matmul(const Array& a, const Array& b);

  // A \ B for a square sparse A by sparse LU; otherwise through dense matrices.
  static Array mldivide(const Array& a, const Array& b);

  static Array mrdivide(const Array& a, const Array& b) {
    if (b.isScalar()) return elementwise(Op::EDiv, a, b);
    if (a.ndims() > 2 || b.ndims() > 2) O::require2D(a, b);
    if (a.cols() != b.cols())
      raise("Matrix dimensions must agree: " + dimsText(a.dims()) + " and " + dimsText(b.dims()),
            "EigenKleid:dimagree");
    return O::transpose(O::mldivide(O::transpose(b), O::transpose(a)));
  }

  // S^p by repeated squaring for a square sparse S and an integer p >= 0; otherwise through a dense matrix.
  static Array mpower(const Array& a, const Array& b);

  // ---- concatenation ----

  static Array cat(int dim, const std::vector<Array>& in);

  // ---- reductions and structure ----

  // sum along dimension 1 or 2, or of all elements; a sparse double result.
  static Array sum(const Array& a, int dim);

  // any (allTrue false) or all (allTrue true) along dimension 1 or 2; a sparse logical result.
  static Array anyAll(const Array& a, int dim, bool allTrue);

  // The largest sum of magnitudes in a column (the 1-norm) or in a row (the infinity norm).
  static double norm(const Array& a, bool byColumn);
  static bool allFinite(const Array& a);

  // kron(a, b) with sparse storage.
  static Array kron(const Array& a, const Array& b);

  // Elements on or below diagonal k (lower true), or on or above it (lower false).
  static Array triangle(const Array& a, Eigen::Index k, bool lower);

  // diag(v, k) for a sparse vector v, or the k-th diagonal of a sparse matrix as a sparse column.
  static Array diag(const Array& a, Eigen::Index k);
};

template <typename Config>
Array SparseOps<Config>::fromDense(const Array& a) {
  if (a.isSparse()) return a;
  if (a.ndims() > 2) raise("Sparse arrays must be 2-D", "EigenKleid:sparse:ndims");
  if (a.is(ClassId::Logical)) return build<uint8_t>(ClassId::Logical, a);
  if (!a.is(ClassId::Double))
    raise(std::string("Sparse arrays of class ") + a.className() + " are not supported", "EigenKleid:sparse:class");
  if (a.isComplex()) return build<std::complex<double>>(ClassId::Double, a);
  return build<double>(ClassId::Double, a);
}

template <typename Config>
std::vector<SparsePos> SparseOps<Config>::pattern(const Array& s) {
  std::vector<SparsePos> p;
  p.reserve(size_t(s.nnz()));
  s.visitSparse([&](auto tag) {
    using T = decltype(tag);
    forEachNonzero(s.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T&) { p.emplace_back(r, c); });
    return 0;
  });
  return p;
}

template <typename Config>
Array SparseOps<Config>::values(const Array& s) {
  return s.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> v;
    v.reserve(size_t(s.nnz()));
    forEachNonzero(s.sparseData<T>(), [&](Eigen::Index, Eigen::Index, const T& x) { v.push_back(x); });
    Eigen::Index n = Eigen::Index(v.size());
    return Array::make(s.classId(), {n, 1}, std::move(v), s.isComplex());
  });
}

template <typename Config>
Array SparseOps<Config>::vectorAtPattern(const Array& s, const Array& v, bool byRow) {
  const std::vector<double> x = v.full().template convertedTo<double>();
  std::vector<double> out;
  out.reserve(size_t(s.nnz()));
  s.visitSparse([&](auto tag) {
    using T = decltype(tag);
    forEachNonzero(s.sparseData<T>(),
                   [&](Eigen::Index r, Eigen::Index c, const T&) { out.push_back(x[size_t(byRow ? r : c)]); });
    return 0;
  });
  const Eigen::Index n = Eigen::Index(out.size());
  return Array::make(ClassId::Double, {n, 1}, std::move(out));
}

template <typename Config>
Array SparseOps<Config>::valuesAt(const Array& s, const std::vector<SparsePos>& pos) {
  return s.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    const SparseStorage<T>& m = s.sparseData<T>();
    std::vector<T> v(pos.size(), T(0));
    size_t k = 0;
    for (Eigen::Index c = 0; c < m.outerSize() && k < pos.size(); ++c)
      for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it) {
        SparsePos p(it.row(), it.col());
        auto less = [](const SparsePos& a, const SparsePos& b) {
          return a.second < b.second || (a.second == b.second && a.first < b.first);
        };
        while (k < pos.size() && less(pos[k], p)) ++k;
        while (k < pos.size() && pos[k] == p) v[k++] = it.value();
      }
    Eigen::Index n = Eigen::Index(v.size());
    return Array::make(s.classId(), {n, 1}, std::move(v), s.isComplex());
  });
}

template <typename Config>
template <typename Each>
Array SparseOps<Config>::fromPositions(Eigen::Index R, Eigen::Index C, const Array& v, Each&& each) {
  auto make = [&](auto tag, ClassId c) -> Array {
    using T = decltype(tag);
    std::vector<T> tmp;
    const std::vector<T>& d = asVector<T>(v, tmp);
    SparseStorage<T> m(R, C);
    m.resizeNonZeros(Eigen::Index(d.size()) - Eigen::Index(std::count(d.begin(), d.end(), T(0))));
    size_t k = 0;
    Eigen::Index n = 0, col = 0;
    each([&](Eigen::Index row, Eigen::Index column) {
      const T& x = d[k++];
      if (x == T(0)) return;
      while (col < column) m.outerIndexPtr()[++col] = n;
      m.innerIndexPtr()[n] = row;
      m.valuePtr()[n++] = x;
    });
    while (col < C) m.outerIndexPtr()[++col] = n;
    return Array::sparse(c, std::move(m));
  };
  if (v.is(ClassId::Logical)) return make(uint8_t(), ClassId::Logical);
  if (!v.is(ClassId::Double))
    raise(std::string("Sparse arrays of class ") + v.className() + " are not supported", "EigenKleid:sparse:class");
  if (v.isComplex()) {
    Array r = make(std::complex<double>(), ClassId::Double);
    r.narrowComplex();
    return r;
  }
  return make(double(), ClassId::Double);
}

template <typename Config>
bool SparseOps<Config>::sparseResult(Op op, bool as, bool bs) {
  switch (op) {
    case Op::Add:
    case Op::Sub:
    case Op::Or:
      return as && bs;
    case Op::EDiv:
    case Op::EPow:
      return as;
    case Op::ELDiv:
      return bs;
    default:
      return as || bs;
  }
}

template <typename Config>
bool SparseOps<Config>::repeatVector(Op op, const Array& a, const Array& b, bool swap, Array& out) {
  if (!a.isSparse() || b.ndims() != 2 || !sparseClass(b) || a.dims() == b.dims()) return false;
  auto apply = [&](const Array& x, const Array& y) { return swap ? O::binary(op, y, x) : O::binary(op, x, y); };
  const bool byRow = b.cols() == 1 && b.rows() == a.rows();
  if ((byRow || (b.rows() == 1 && b.cols() == a.cols())) && !b.isComplex() &&
      fromDense(apply(zeroLike(a), b.full())).nnz() == 0) {
    out = withValues(a, apply(values(a), vectorAtPattern(a, b, byRow)));
    return true;
  }
  if (byRow) {
    if (!repeatVector(op, transpose(a, false), b.isSparse() ? transpose(b, false) : O::transpose(b, false), swap, out))
      return false;
    out = transpose(out, false);
    return true;
  }
  if (b.rows() != 1 || b.cols() != a.cols()) return false;
  // The columns in which the zeros of a give another value, such as 0 * Inf, are full.
  const std::vector<SparsePos> full = pattern(fromDense(apply(zeroLike(a), b.full())));
  if (double(full.size()) > double(a.cols()) / 2) return false;
  std::vector<SparsePos> filled, pos;
  for (const SparsePos& p : full)
    for (Eigen::Index r = 0; r < a.rows(); ++r) filled.emplace_back(r, p.second);
  const std::vector<SparsePos> stored = pattern(a);
  std::set_union(stored.begin(), stored.end(), filled.begin(), filled.end(), std::back_inserter(pos),
                 [](const SparsePos& x, const SparsePos& y) {
                   return x.second < y.second || (x.second == y.second && x.first < y.first);
                 });
  std::vector<SparsePos> columns = pos;
  for (SparsePos& p : columns) p.first = 0;
  out = fromPattern(a.rows(), a.cols(), pos, apply(valuesAt(a, pos), valuesAt(fromDense(b), columns)));
  return true;
}

template <typename Config>
Array SparseOps<Config>::elementwise(Op op, const Array& a, const Array& b) {
  bool as = a.isSparse(), bs = b.isSparse();
  if (sparseResult(op, as, bs)) {
    if (as && bs && a.dims() == b.dims() && isZeroScalar(O::binary(op, zeroLike(a), zeroLike(b))))
      return unionOp(op, a, b);
    if (as && b.numel() == 1 && !(bs && a.numel() == 1)) {
      Array s = b.full();
      if (isZeroScalar(O::binary(op, zeroLike(a), s)))
        return mapValues(a, [&](const Array& v) { return O::binary(op, v, s); });
    }
    if (bs && a.numel() == 1 && !(as && b.numel() == 1)) {
      Array s = a.full();
      if (isZeroScalar(O::binary(op, s, zeroLike(b))))
        return mapValues(b, [&](const Array& v) { return O::binary(op, s, v); });
    }
    Array r;
    if (repeatVector(op, a, b, false, r) || repeatVector(op, b, a, true, r)) return r;
    return asSparseResult(O::binary(op, a.full(), b.full()));
  }
  return O::binary(op, a.full(), b.full());
}

template <typename Config>
bool SparseOps<Config>::maskedComparison(const Array& mask, Op op, const Array& a, const Array& b, Array& out) {
  if (!mask.isSparse() || !sparseClass(a) || !sparseClass(b) || a.ndims() != 2 || b.ndims() != 2) return false;
  const Eigen::Index R = mask.rows(), C = mask.cols();
  const bool columnFirst = a.cols() == 1;
  const Array &column = columnFirst ? a : b, &row = columnFirst ? b : a;
  if (a.isComplex() || b.isComplex() || R < 2 || C < 2 || column.cols() != 1 || row.rows() != 1 || column.rows() != R ||
      row.cols() != C)
    return false;
  const Array u = vectorAtPattern(mask, a, columnFirst), v = vectorAtPattern(mask, b, !columnFirst);
  out = withValues(mask, O::binary(Op::And, values(mask), O::binary(op, u, v)));
  return true;
}

template <typename Config>
Array SparseOps<Config>::unionOp(Op op, const Array& a, const Array& b) {
  std::vector<SparsePos> pa = pattern(a), pb = pattern(b), pos;
  pos.reserve(pa.size() + pb.size());
  auto less = [](const SparsePos& x, const SparsePos& y) {
    return x.second < y.second || (x.second == y.second && x.first < y.first);
  };
  std::set_union(pa.begin(), pa.end(), pb.begin(), pb.end(), std::back_inserter(pos), less);
  Array r = O::binary(op, valuesAt(a, pos), valuesAt(b, pos));
  return fromPattern(a.rows(), a.cols(), pos, r);
}

template <typename Config>
Array SparseOps<Config>::transpose(const Array& a, bool conjugate) {
  checkSize({a.rows(), 1});
  return a.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    const SparseStorage<T>& m = a.sparseData<T>();
    SparseStorage<T> r;
    if constexpr (is_complex<T>::value)
      r = conjugate ? SparseStorage<T>(m.adjoint()) : SparseStorage<T>(m.transpose());
    else
      r = m.transpose();
    return Array::sparse(a.classId(), std::move(r));
  });
}

template <typename Config>
Array SparseOps<Config>::convert(const Array& a, ClassId to) {
  if (a.classId() == to) return a;
  if (to == ClassId::Double || to == ClassId::Logical)
    return mapValues(a, [&](const Array& v) { return O::convert(v, to); });
  if (to == ClassId::Single || isIntegerClass(to))
    raise(std::string("Conversion of a sparse array to ") + className(to) + " is not supported",
          "EigenKleid:sparse:class");
  return O::convert(a.full(), to);
}

template <typename Config>
Array SparseOps<Config>::matmul(const Array& a, const Array& b) {
  if (a.isScalar() || b.isScalar()) return elementwise(Op::EMul, a, b);
  if (!sparseClass(a) || !sparseClass(b)) return O::matmul(a.full(), b.full());
  O::require2D(a, b);
  if (a.cols() != b.rows())
    raise("Incorrect dimensions for matrix multiplication: " + dimsText(a.dims()) + " and " + dimsText(b.dims()),
          "EigenKleid:innerdim");
  if (!a.isSparse() || !b.isSparse()) checkSize({a.rows(), b.cols()});
  auto run = [&](auto tag) -> Array {
    using T = decltype(tag);
    if (a.isSparse() && b.isSparse()) {
      const SparseStorage<T>&A = storageAs<T>(a), &B = storageAs<T>(b);
      return sparseArray<T>(symmetricProduct<T>(SparseStorage<T>(A * B), A, B));
    }
    if (a.isSparse()) return denseArray<T>(Mat<T>(storageAs<T>(a) * denseMatrix<T>(b)));
    return denseArray<T>(Mat<T>(denseMatrix<T>(a) * storageAs<T>(b)));
  };
  if (a.isComplex() || b.isComplex()) return run(std::complex<double>());
  return run(double());
}

// The estimate of the reciprocal condition number for dense matrices, from the factors of a square sparse matrix.
template <typename T, typename Factors>
double reciprocalCondition(const SparseStorage<T>& A, Factors& lu) {
  struct Dense {
    using Scalar [[maybe_unused]] = T;
    using RealScalar [[maybe_unused]] = double;
    using MatrixType [[maybe_unused]] = Mat<T>;
    using Vector = Eigen::Matrix<T, Eigen::Dynamic, 1>;
    struct Adjoint {
      Factors& lu;
      Vector solve(const Vector& b) const { return lu.adjoint().solve(b); }
    };
    Factors& lu;
    Eigen::Index rows() const { return lu.rows(); }
    Eigen::Index cols() const { return lu.cols(); }
    Vector solve(const Vector& b) const { return lu.solve(b); }
    Adjoint adjoint() const { return {lu}; }
  };
  Eigen::VectorXd sums(A.cols());
  for (Eigen::Index c = 0; c < A.cols(); ++c) sums[c] = A.col(c).cwiseAbs().sum();
  const double norm = A.cols() ? sums.maxCoeff<Eigen::PropagateNaN>() : 0;
  return Eigen::internal::rcond_estimate_helper(norm, Dense{lu});
}

template <typename Config>
Array SparseOps<Config>::mldivide(const Array& a, const Array& b) {
  if (a.isScalar()) return elementwise(Op::ELDiv, a, b);
  bool both = a.isSparse() && b.isSparse();
  if (!a.isSparse() || a.rows() != a.cols() || !sparseClass(a) || !sparseClass(b)) {
    Array r = O::mldivide(a.full(), b.full());
    return both ? asSparseResult(r) : r;
  }
  O::require2D(a, b);
  if (a.rows() != b.rows())
    raise("Matrix dimensions must agree: " + dimsText(a.dims()) + " and " + dimsText(b.dims()), "EigenKleid:dimagree");
  auto run = [&](auto tag) -> Array {
    using T = decltype(tag);
    SparseStorage<T> A = storageAs<T>(a);
    A.makeCompressed();
    Eigen::SparseLU<SparseStorage<T>, Eigen::COLAMDOrdering<Eigen::Index>> lu;
    lu.compute(A);
    if (lu.info() != Eigen::Success) {
      if (double(a.numel()) > maxElements())
        raise("Matrix is singular to working precision", "EigenKleid:singularMatrix");
      Array r = O::mldivide(a.full(), b.full());
      return both ? asSparseResult(r) : r;
    }
    checkSize({a.cols(), b.cols()});
    Mat<T> X = lu.solve(denseMatrix<T>(b));
    O::lastCondition() = reciprocalCondition(A, lu) / std::numeric_limits<double>::epsilon();
    Array r = denseArray<T>(X);
    return both ? fromDense(r) : r;
  };
  if (a.isComplex() || b.isComplex()) return run(std::complex<double>());
  return run(double());
}

template <typename Config>
Array SparseOps<Config>::mpower(const Array& a, const Array& b) {
  if (a.isScalar() && b.isScalar()) return elementwise(Op::EPow, a, b);
  if (a.isSparse() && !b.isSparse() && b.isScalar() && !b.isComplex() && isArithmeticClass(b.classId()) &&
      a.rows() == a.cols()) {
    double p = b.scalarDouble();
    if (p >= 0 && p == std::floor(p) && p < 2147483648.0) {
      auto run = [&](auto tag) -> Array {
        using T = decltype(tag);
        SparseStorage<T> base = storageAs<T>(a), r(a.rows(), a.cols());
        r.setIdentity();
        for (uint64_t e = uint64_t(p); e; e >>= 1) {
          if (e & 1) r = SparseStorage<T>(r * base);
          if (e > 1) base = SparseStorage<T>(base * base);
        }
        return sparseArray<T>(std::move(r));
      };
      if (a.isComplex()) return run(std::complex<double>());
      return run(double());
    }
  }
  Array r = O::mpower(a.full(), b.full());
  return a.isSparse() ? asSparseResult(r) : r;
}

template <typename Config>
Array SparseOps<Config>::cat(int dim, const std::vector<Array>& in) {
  std::vector<const Array*> all;
  for (const Array& a : in) all.push_back(&a);
  bool cplx;
  ClassId rc = O::concatClass(all, cplx);
  if (dim > 2 || (rc != ClassId::Double && rc != ClassId::Logical)) {
    std::vector<Array> dense;
    for (const Array& a : in) dense.push_back(a.full());
    return O::cat(dim, dense);
  }
  std::vector<const Array*> items;
  for (const Array& a : in)
    if (!(a.ndims() == 2 && a.rows() == 0 && a.cols() == 0)) items.push_back(&a);
  if (items.empty()) return zeros(rc, 0, 0, cplx);
  size_t d = size_t(dim - 1), o = 1 - d;
  // An empty array of another size does not count; one of the right size does, as 0 x 1 beside 0 x 7.
  if (std::any_of(items.begin(), items.end(), [&](const Array* a) { return a->dim(o) != items[0]->dim(o); })) {
    std::vector<const Array*> keep;
    const bool elements = std::any_of(items.begin(), items.end(), [](const Array* a) { return !a->isEmpty(); });
    for (const Array* a : items)
      if (!O::leavesOut(*a, rc, elements)) keep.push_back(a);
    if (!keep.empty()) items.swap(keep);
  }
  Eigen::Index other = items[0]->dim(o), total = 0;
  for (const Array* a : items) {
    if (a->ndims() > 2 || a->dim(o) != other)
      raise("Dimensions of arrays being concatenated are not consistent", "EigenKleid:catenate:dimensionMismatch");
    total += a->dim(d);
  }
  auto run = [&](auto tag) -> Array {
    using T = decltype(tag);
    Triplets<T> t;
    Eigen::Index offset = 0;
    for (const Array* a : items) {
      Array s = a->isSparse() ? *a : fromDense(O::toConcatClass(*a, rc, false));
      SparseStorage<T> m = storageAs<T>(s);
      forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, const T& x) {
        if (d == 0)
          t.emplace_back(r + offset, c, x);
        else
          t.emplace_back(r, c + offset, x);
      });
      offset += a->dim(d);
    }
    return d == 0 ? fromTriplets(rc, total, other, t) : fromTriplets(rc, other, total, t);
  };
  if (rc == ClassId::Logical) return run(uint8_t());
  if (cplx) return run(std::complex<double>());
  return run(double());
}

template <typename Config>
Array SparseOps<Config>::sum(const Array& a, int dim) {
  auto run = [&](auto tag) -> Array {
    using T = decltype(tag);
    SparseStorage<T> m = storageAs<T>(a);
    Triplets<T> t;
    Eigen::Index R = dim == 1 ? 1 : a.rows(), C = dim == 2 ? 1 : a.cols();
    if (dim == 0) R = C = 1;
    forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, const T& x) {
      t.emplace_back(dim == 1 || dim == 0 ? 0 : r, dim == 2 || dim == 0 ? 0 : c, x);
    });
    SparseStorage<T> r(R, C);
    assembleSparse(r, t);
    return sparseArray<T>(std::move(r));
  };
  if (dim > 2) return convert(a, ClassId::Double);
  if (a.isComplex()) return run(std::complex<double>());
  return run(double());
}

template <typename Config>
double SparseOps<Config>::norm(const Array& a, bool byColumn) {
  std::vector<double> sums(size_t(byColumn ? a.cols() : a.rows()), 0.0);
  a.visitSparse([&](auto tag) {
    using T = decltype(tag);
    forEachNonzero(a.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T& x) {
      if constexpr (is_complex<T>::value)
        sums[size_t(byColumn ? c : r)] += std::abs(x);
      else
        sums[size_t(byColumn ? c : r)] += std::abs(double(x));
    });
    return 0;
  });
  double r = 0;
  for (double x : sums) {
    if (std::isnan(x)) return x;
    r = std::max(r, x);
  }
  return r;
}

template <typename Config>
bool SparseOps<Config>::allFinite(const Array& a) {
  return a.visitSparse([&](auto tag) -> bool {
    using T = decltype(tag);
    bool r = true;
    forEachNonzero(a.sparseData<T>(), [&](Eigen::Index, Eigen::Index, const T& x) {
      if constexpr (is_complex<T>::value)
        r = r && std::isfinite(x.real()) && std::isfinite(x.imag());
      else
        r = r && std::isfinite(double(x));
    });
    return r;
  });
}

template <typename Config>
Array SparseOps<Config>::anyAll(const Array& a, int dim, bool allTrue) {
  if (dim > 2) return convert(a, ClassId::Logical);
  Eigen::Index R = dim == 1 ? 1 : a.rows(), C = dim == 2 ? 1 : a.cols();
  Eigen::Index len = dim == 1 ? a.rows() : a.cols();
  std::vector<Eigen::Index> count(size_t(dim == 1 ? C : R), 0);
  for (const SparsePos& p : pattern(a)) ++count[size_t(dim == 1 ? p.second : p.first)];
  Triplets<uint8_t> t;
  for (size_t k = 0; k < count.size(); ++k)
    if (allTrue ? count[k] == len : count[k] > 0)
      t.emplace_back(dim == 1 ? 0 : Eigen::Index(k), dim == 1 ? Eigen::Index(k) : 0, 1);
  return fromTriplets(ClassId::Logical, R, C, t);
}

template <typename Config>
Array SparseOps<Config>::kron(const Array& a, const Array& b) {
  if (a.ndims() > 2 || b.ndims() > 2) raise("Sparse arrays must be 2-D", "EigenKleid:sparse:ndims");
  auto run = [&](auto tag) -> Array {
    using T = decltype(tag);
    SparseStorage<T> A = storageAs<T>(fromDense(O::convert(a.isSparse() ? a : a.full(), ClassId::Double)));
    SparseStorage<T> B = storageAs<T>(fromDense(O::convert(b.isSparse() ? b : b.full(), ClassId::Double)));
    Eigen::Index mb = B.rows(), nb = B.cols();
    Triplets<T> t;
    checkSize({A.nonZeros(), B.nonZeros()});
    checkSize({A.cols(), nb});
    t.reserve(size_t(A.nonZeros() * B.nonZeros()));
    forEachNonzero(A, [&](Eigen::Index i, Eigen::Index j, const T& x) {
      forEachNonzero(
          B, [&](Eigen::Index k, Eigen::Index l, const T& y) { t.emplace_back(i * mb + k, j * nb + l, x * y); });
    });
    SparseStorage<T> m(A.rows() * mb, A.cols() * nb);
    assembleSparse(m, t);
    return sparseArray<T>(std::move(m));
  };
  if (a.isComplex() || b.isComplex()) return run(std::complex<double>());
  return run(double());
}

template <typename Config>
Array SparseOps<Config>::triangle(const Array& a, Eigen::Index k, bool lower) {
  return a.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    Triplets<T> t;
    forEachNonzero(a.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T& x) {
      if (lower ? c - r <= k : c - r >= k) t.emplace_back(r, c, x);
    });
    return fromTriplets(a.classId(), a.rows(), a.cols(), t);
  });
}

template <typename Config>
Array SparseOps<Config>::diag(const Array& a, Eigen::Index k) {
  return a.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    Triplets<T> t;
    const SparseStorage<T>& m = a.sparseData<T>();
    if (a.rows() == 1 || a.cols() == 1) {
      Eigen::Index n = a.numel(), size = n + (k < 0 ? -k : k);
      forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, const T& x) {
        Eigen::Index i = r + c;
        t.emplace_back(k < 0 ? i - k : i, k < 0 ? i : i + k, x);
      });
      return fromTriplets(a.classId(), size, size, t);
    }
    Eigen::Index len = k >= 0 ? std::max<Eigen::Index>(0, std::min(a.rows(), a.cols() - k))
                              : std::max<Eigen::Index>(0, std::min(a.rows() + k, a.cols()));
    forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, const T& x) {
      if (c - r == k) t.emplace_back(k >= 0 ? r : c, 0, x);
    });
    return fromTriplets(a.classId(), len, 1, t);
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif
