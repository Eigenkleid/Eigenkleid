// EigenKleid: indexing, indexed assignment, growth and deletion for Array.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Indexing_H
#define EigenKleid_Indexing_H

#include "Sparse.h"
#include <numeric>
#include <optional>

namespace EigenKleid {
namespace internal {

// One evaluated subscript: ':' or a list of 0-based positions with the shape of the index value.
struct Subscript {
  bool all = false;
  std::vector<Eigen::Index> idx;
  Dims shape{0, 0};
  Eigen::Index count(Eigen::Index n) const { return all ? n : Eigen::Index(idx.size()); }
  Eigen::Index at(Eigen::Index k) const { return all ? k : idx[size_t(k)]; }
  Eigen::Index extent(Eigen::Index n) const {
    if (all) return n;
    Eigen::Index m = 0;
    for (Eigen::Index x : idx) m = std::max(m, x + 1);
    return m;
  }
};

template <typename Config>
struct Indexing {
  using O = Ops<Config>;

  static Subscript colon() {
    Subscript s;
    s.all = true;
    return s;
  }

  // Converts an index value: positive integers, a logical mask, or ':' as text.
  static Subscript subscript(const Array& v);

  // Dimensions seen by n subscripts: the last subscript spans all remaining dimensions.
  static Dims effectiveDims(const Dims& d, size_t n) {
    if (n == 1) return {numelOf(d)};
    Dims e(n, 1);
    for (size_t k = 0; k < n; ++k) e[k] = k < d.size() ? d[k] : 1;
    for (size_t k = n; k < d.size(); ++k) e[n - 1] *= d[k];
    return e;
  }

  // Linear positions in an array of dimensions ed for the cartesian product of subscripts.
  static std::vector<Eigen::Index> positions(const std::vector<Subscript>& subs, const Dims& ed, Dims& counts);

  // The dimension of a vector, which can be any one; -1 for other shapes and scalars.
  static int vectorDim(const Dims& d) {
    int w = -1;
    for (size_t k = 0; k < d.size(); ++k)
      if (d[k] != 1) {
        if (w >= 0) return -1;
        w = int(k);
      }
    return w;
  }
  // The dimensions of a(s): a vector with a vector index keeps its direction, otherwise the index gives the shape.
  static Dims indexedDims(const Array& a, const Subscript& s) {
    const Dims shape = normalized(s.shape);
    const int w = vectorDim(a.dims());
    if (w < 0 || vectorDim(shape) < 0) return shape;
    Dims d(a.dims().size(), 1);
    d[size_t(w)] = Eigen::Index(s.idx.size());
    return d;
  }

  static void checkCount(double total) {
    if (total > maxElements())
      raise("Requested " + countText(total) +
                " elements exceed the maximum array size; call setMaxElements, or set max_elements in "
                "the settings file, to allow larger arrays",
            "EigenKleid:array:SizeLimitExceeded");
  }

  static void checkBounds(const Subscript& s, Eigen::Index n, size_t pos, size_t nsubs);

  // The elements of a at linear positions src, as an array of dimensions out.
  static Array gather(const Array& a, const std::vector<Eigen::Index>& src, const Dims& out);

  // a(subs...)
  static Array index(const Array& a, const std::vector<Subscript>& subs);

  static bool textFor(const Array& a, const Array& rhs, Array& r);
  // Class of a after a(...) = rhs.
  static ClassId assignClass(const Array& a, const Array& rhs, bool& cplx);

  // A new array of class c and dimensions d with the elements of a at the same subscripts; the rest are zero.
  static Array resized(const Array& a, const Dims& d);
  static void resize(Array& a, const Dims& d) {
    internal::checkSize(d);
    if (!a.extend(d)) a = resized(a, d);
  }

  // r(dst[k]) = rhs(k), or rhs(0) when rhs is scalar. r and rhs have the same class.
  static void scatter(Array& r, const std::vector<Eigen::Index>& dst, const Array& rhs);

  static void addField(Array& s, const std::string& name) {
    StructData& d = s.mutableStruct();
    size_t nf = d.fields.size(), n = size_t(s.numel());
    if (n == 1) {
      d.values.emplace_back();
      d.fields.push_back(name);
      return;
    }
    std::vector<Array> v(n * (nf + 1));
    for (size_t k = 0; k < n; ++k)
      for (size_t f = 0; f < nf; ++f) v[k * (nf + 1) + f] = std::move(d.values[k * nf + f]);
    d.fields.push_back(name);
    d.values = std::move(v);
  }

  // Converts a to class c (and complex storage) so that elements of rhs can be stored in it.
  static Array promote(const Array& a, ClassId c, bool cplx) {
    if (a.classId() == c && a.isComplex() == cplx) return a;
    if (a.isEmpty() && a.is(ClassId::Double)) return Array::zeros(c, a.dims(), cplx);
    return O::toConcatClass(a, c, cplx);
  }

  // a(subs...) = rhs, with growth.
  static void assign(Array& a, const std::vector<Subscript>& subs, const Array& rhsIn);
  static bool matchesDims(const std::vector<Subscript>& subs, const Dims& d, const Array& rhs);

  // a(subs...) = []
  static void erase(Array& a, const std::vector<Subscript>& subs);

  // The dimension that a(subs...) = [] deletes along; raises when more than one subscript selects a part.
  static size_t deletionDim(const std::vector<Subscript>& subs, const Dims& ed);

  // ---- sparse arrays ----

  using Sp = SparseOps<Config>;

  [[noreturn]] static void sparseND() { raise("Sparse arrays must be 2-D", "EigenKleid:sparse:ndims"); }

  static Array sparseIndex(const Array& a, const std::vector<Subscript>& subs);

  // a(subs...) = rhs for a sparse a: the result stays sparse.
  static void sparseAssign(Array& a, const std::vector<Subscript>& subs, const Array& rhsIn);

  // Stores rhs at rows I x columns J of a after growing it to needR x needC; paired stores at (I(k), J(k)).
  static void setSparse(Array& a, Eigen::Index needR, Eigen::Index needC, const Subscript& I, const Subscript& J,
                        bool paired, const Array& rhs);

  // a(subs...) = [] for a sparse a.
  static void sparseErase(Array& a, const std::vector<Subscript>& subs);

  static Array resizedEmpty(const Array& a, const Dims& d) {
    if (a.is(ClassId::Struct)) return Array::structArray(d, a.structData().fields);
    return Array::zeros(a.classId(), d, a.isComplex());
  }
};

template <typename Config>
Subscript Indexing<Config>::subscript(const Array& v) {
  Subscript s;
  if (Config::sparse && v.isSparse()) {
    if (!v.is(ClassId::Logical)) return subscript(v.full());
    for (const SparsePos& p : SparseOps<Config>::pattern(v)) s.idx.push_back(p.first + p.second * v.rows());
    Eigen::Index n = Eigen::Index(s.idx.size());
    s.shape = v.rows() == 1 && (v.cols() > 1 || n > 0) ? Dims{1, n} : Dims{n, 1};
    return s;
  }
  if (v.is(ClassId::Char) && v.numel() == 1 && v.data<char16_t>()[0] == u':') return colon();
  if (v.is(ClassId::Logical)) {
    const auto& d = v.data<uint8_t>();
    for (size_t k = 0; k < d.size(); ++k)
      if (d[k]) s.idx.push_back(Eigen::Index(k));
    Eigen::Index n = Eigen::Index(s.idx.size());
    const int w = vectorDim(v.dims());
    s.shape = v.numel() == 1 && n == 0 ? Dims{0, 0} : Dims{n, 1};
    if (w > 0) {
      s.shape.assign(v.dims().size(), 1);
      s.shape[size_t(w)] = n;
    }
    return s;
  }
  if (!isArithmeticClass(v.classId()))
    raise(std::string("Unable to use a value of type ") + v.className() + " as an index", "EigenKleid:badsubscript");
  if (v.isComplex()) raise("Array indices must be real integers or logical values", "EigenKleid:badsubscript");
  s.shape = v.dims();
  const Eigen::Index n = v.numel();
  s.idx.reserve(size_t(n));
  std::vector<double> t;
  constexpr double base = Config::indexBase;
  auto add = [&](double d) {
    if (!(d >= base) || d != std::floor(d) || !std::isfinite(d))
      raise(base ? "Array indices must be positive integers or logical values"
                 : "Array indices must be nonnegative integers or logical values",
            "EigenKleid:badsubscript");
    if (d > 9e15) raise("Array index is too large", "EigenKleid:badsubscript");
    s.idx.push_back(Eigen::Index(d - base));
  };
  if (v.isRange()) {
    // When the step is an integer and both ends are correct, the elements between them are correct too.
    const RangeStorage& r = v.rangeData();
    const bool whole = n > 2 && std::abs(r.step) < 9e15 && r.step == std::floor(r.step);
    for (Eigen::Index k = 0; k < n; k += whole ? n - 1 : 1) add(r.at(k));
    if (whole) {
      const Eigen::Index first = s.idx[0], step = Eigen::Index(r.step);
      s.idx.resize(size_t(n));
      for (Eigen::Index k = 1; k < n; ++k) s.idx[size_t(k)] = first + k * step;
    }
  } else {
    for (double d : asVector<double>(v, t)) add(d);
  }
  return s;
}

template <typename Config>
std::vector<Eigen::Index> Indexing<Config>::positions(const std::vector<Subscript>& subs, const Dims& ed,
                                                      Dims& counts) {
  size_t n = subs.size();
  counts.resize(n);
  for (size_t k = 0; k < n; ++k) counts[k] = subs[k].count(ed[k]);
  const Eigen::Index total = numelOf(counts);
  checkCount(total);
  std::vector<Eigen::Index> out;
  out.reserve(size_t(total));
  if (total == 0) return out;
  std::vector<Eigen::Index> stride(n, 1), sub(n, 0);
  for (size_t k = 1; k < n; ++k) stride[k] = stride[k - 1] * ed[k - 1];
  for (Eigen::Index t = 0; t < total; ++t) {
    Eigen::Index lin = 0;
    for (size_t k = 0; k < n; ++k) lin += subs[k].at(sub[k]) * stride[k];
    out.push_back(lin);
    for (size_t k = 0; k < n; ++k) {
      if (++sub[k] < counts[k]) break;
      sub[k] = 0;
    }
  }
  return out;
}

template <typename Config>
void Indexing<Config>::checkBounds(const Subscript& s, Eigen::Index n, size_t pos, size_t nsubs) {
  if (s.all) return;
  for (Eigen::Index x : s.idx)
    if (x >= n) {
      if (nsubs == 1)
        raise("Index exceeds the number of array elements. Index must not exceed " +
                  std::to_string(n - 1 + Config::indexBase),
              "EigenKleid:badsubscript");
      raise("Index in position " + std::to_string(pos + 1) + " exceeds array bounds. Index must not exceed " +
                std::to_string(n - 1 + Config::indexBase),
            "EigenKleid:badsubscript");
    }
}

template <typename Config>
Array Indexing<Config>::gather(const Array& a, const std::vector<Eigen::Index>& src, const Dims& out) {
  if (const HandleObject* o = arrayObject(a))
    if (ObjectPtr p = o->picked(src, out)) return Array::object(p);
  if (a.is(ClassId::Object) && src.empty() && !a.data<ObjectPtr>().empty() && a.data<ObjectPtr>()[0]) {
    const ObjectPtr p = a.object()->prototype();
    return Array::objectsLike(p ? p : a.object(), out);
  }
  if (a.is(ClassId::Object) && a.numel() > 0 && a.data<ObjectPtr>()[0] && a.object()->size() != Dims{1, 1})
    raise("This operation is not supported for values of class " + a.className(), "EigenKleid:UndefinedFunction");
  if (a.is(ClassId::Struct)) {
    const StructData& s = a.structData();
    Array r = Array::structArray(out, s.fields);
    StructData& o = r.mutableStruct();
    size_t nf = s.fields.size();
    for (size_t k = 0; k < src.size(); ++k)
      for (size_t f = 0; f < nf; ++f) o.values[k * nf + f] = s.values[size_t(src[k]) * nf + f];
    return r;
  }
  if (a.isRange()) {
    std::vector<double> v(src.size());
    const RangeStorage& r = a.rangeData();
    for (size_t k = 0; k < src.size(); ++k) v[k] = r.at(src[k]);
    return Array::make(ClassId::Double, out, std::move(v));
  }
  Array r;
  a.visitAllStorage([&](auto tag) {
    using T = decltype(tag);
    const auto& d = a.data<T>();
    if constexpr (std::is_same<T, std::string>::value) {
      size_t total = 0;
      for (Eigen::Index k : src) checkText(total += d[size_t(k)].size());
    }
    std::vector<T> v(src.size());
    for (size_t k = 0; k < src.size(); ++k) v[k] = d[size_t(src[k])];
    r = Array::make(a.classId(), out, std::move(v), a.isComplex());
    return 0;
  });
  return r;
}

template <typename Config>
Array Indexing<Config>::index(const Array& a, const std::vector<Subscript>& subs) {
  if (subs.empty()) return a;
  if constexpr (Config::sparse)
    if (a.isSparse()) return sparseIndex(a, subs);
  if (const HandleObject* o = arrayObject(a))
    if (ObjectPtr p = o->select(subs)) return Array::object(p);
  if (subs.size() == 1) {
    const Subscript& s = subs[0];
    Eigen::Index n = a.numel();
    checkBounds(s, n, 0, 1);
    if (s.all && !a.is(ClassId::Object) && !a.isRange()) {  // a(:) shares the elements of a
      Array r = a;
      r.reshape({n, 1});
      return r;
    }
    if (s.all) {
      std::vector<Eigen::Index> src(static_cast<size_t>(n));
      std::iota(src.begin(), src.end(), Eigen::Index(0));
      return gather(a, src, {n, 1});
    }
    return gather(a, s.idx, indexedDims(a, s));
  }
  Dims ed = effectiveDims(a.dims(), subs.size());
  for (size_t k = 0; k < subs.size(); ++k) checkBounds(subs[k], ed[k], k, subs.size());
  bool allColon = std::all_of(subs.begin(), subs.end(), [](const Subscript& s) { return s.all; });
  if (allColon) {
    Array r = a;
    r.reshape(ed);
    return r;
  }
  Dims counts;
  std::vector<Eigen::Index> src = positions(subs, ed, counts);
  return gather(a, src, counts);
}

// The right side r for an array of texts: a string goes as characters into a char array, and a cell array of texts as
// strings into a string array, as in RunMat. An error for a string into an array of numbers. False when r is not
// needed.
template <typename Config>
bool Indexing<Config>::textFor(const Array& a, const Array& rhs, Array& r) {
  if (a.is(ClassId::Char) && !a.isEmpty() && rhs.is(ClassId::String) && rhs.numel() == 1) {
    r = Array::chars(rhs.text());
    return true;
  }
  if (a.is(ClassId::String) && rhs.is(ClassId::Cell)) {
    std::vector<std::string> v;
    for (const Array& e : rhs.template data<Array>()) {
      if (!(e.is(ClassId::Char) && e.rows() <= 1) && !(e.is(ClassId::String) && e.numel() == 1)) return false;
      v.push_back(e.text());
    }
    r = Array::make(ClassId::String, rhs.dims(), std::move(v));
    return true;
  }
  // A number becomes text in a string array, but a string does not become a number.
  if (rhs.is(ClassId::String) && isArithmeticClass(a.classId()) && !a.is(ClassId::Char) && !a.isEmpty())
    raise(std::string("Conversion to ") + className(a.classId()) + " from string is not possible",
          "EigenKleid:invalidConversion");
  return false;
}

template <typename Config>
ClassId Indexing<Config>::assignClass(const Array& a, const Array& rhs, bool& cplx) {
  bool fresh = a.is(ClassId::Double) && a.isEmpty() && a.ndims() == 2 && a.rows() == 0 && a.cols() == 0;
  if (fresh) {
    cplx = rhs.isComplex();
    return rhs.classId();
  }
  ClassId ca = a.classId(), cr = rhs.classId();
  for (ClassId special : {ClassId::Cell, ClassId::Struct, ClassId::FunctionHandle})
    if ((ca == special) != (cr == special)) {
      bool rhsEmpty = rhs.is(ClassId::Double) && rhs.isEmpty();
      if (ca == special && rhsEmpty) continue;
      raise(std::string("Conversion to ") + className(ca) + " from " + className(cr) + " is not possible",
            "EigenKleid:invalidConversion");
    }
  if (isArithmeticClass(ca) && isArithmeticClass(cr)) {
    cplx = (a.isComplex() || rhs.isComplex()) && isNumericClass(ca);
    return ca;
  }
  std::vector<const Array*> both{&a, &rhs};
  return O::concatClass(both, cplx);
}

template <typename Config>
Array Indexing<Config>::resized(const Array& a, const Dims& d) {
  Dims nd = normalized(d);
  if (nd == a.dims()) return a;
  Array r = a.is(ClassId::Struct) ? Array::structArray(nd, a.structData().fields)
                                  : Array::zeros(a.classId(), nd, a.isComplex());
  if (a.isEmpty()) return r;
  // Positions of the old elements in the new array.
  size_t n = std::max(nd.size(), a.dims().size());
  std::vector<Subscript> subs(n);
  Dims ed(n);
  for (size_t k = 0; k < n; ++k) {
    Eigen::Index len = a.dim(k);
    subs[k].idx.resize(size_t(len));
    std::iota(subs[k].idx.begin(), subs[k].idx.end(), Eigen::Index(0));
    ed[k] = k < nd.size() ? nd[k] : 1;
  }
  Dims counts;
  std::vector<Eigen::Index> dst = positions(subs, ed, counts);
  scatter(r, dst, a);
  return r;
}

template <typename Config>
void Indexing<Config>::scatter(Array& r, const std::vector<Eigen::Index>& dst, const Array& rhs) {
  bool scalar = rhs.numel() == 1;
  if (r.is(ClassId::Struct)) {
    const StructData& s = rhs.structData();
    StructData& o = r.mutableStruct();
    for (const std::string& f : s.fields)
      if (o.find(f) < 0) addField(r, f);
    size_t nf = o.fields.size();
    for (size_t k = 0; k < dst.size(); ++k) {
      size_t sk = scalar ? 0 : k;
      for (size_t f = 0; f < nf; ++f) {
        int sf = s.find(o.fields[f]);
        o.values[size_t(dst[k]) * nf + f] = sf < 0 ? Array() : s.values[sk * s.fields.size() + size_t(sf)];
      }
    }
    return;
  }
  r.visitAllStorage([&](auto tag) {
    using T = decltype(tag);
    auto& d = r.mutableData<T>();
    const auto& v = rhs.data<T>();
    if (scalar)
      for (Eigen::Index x : dst) d[size_t(x)] = v[0];
    else
      for (size_t k = 0; k < dst.size(); ++k) d[size_t(dst[k])] = v[k];
    return 0;
  });
}

// Whether the right side has the dimensions of the left side, where a ':' over an empty dimension fits each length:
// x = []; x(:, 1:2) = [1 2] gives one row.
template <typename Config>
bool Indexing<Config>::matchesDims(const std::vector<Subscript>& subs, const Dims& d, const Array& rhs) {
  if (rhs.numel() == 1 || rhs.dims().size() != subs.size()) return false;
  for (size_t k = 0; k < subs.size(); ++k)
    if (subs[k].all ? d[k] != 0 && d[k] != rhs.dim(k) : subs[k].count(d[k]) != rhs.dim(k)) return false;
  return true;
}

template <typename Config>
void Indexing<Config>::assign(Array& a, const std::vector<Subscript>& subs, const Array& rhsIn) {
  if (subs.empty()) raise("Invalid empty index list in an assignment", "EigenKleid:badsubscript");
  if constexpr (Config::sparse) {
    if (a.isSparse()) return sparseAssign(a, subs, rhsIn);
    if (rhsIn.isSparse()) return assign(a, subs, rhsIn.full());
  }
  if (rhsIn.is(ClassId::String) != a.is(ClassId::String) || (a.is(ClassId::String) && rhsIn.is(ClassId::Cell)))
    if (Array r; textFor(a, rhsIn, r)) return assign(a, subs, r);
  // A graphics handle in an array of doubles is its number.
  if (double n; rhsIn.is(ClassId::Object) && !rhsIn.isEmpty() && a.is(ClassId::Double) && !a.isEmpty() &&
                rhsIn.object()->numericHandle(n))
    return assign(a, subs, O::convert(rhsIn, ClassId::Double));
  bool cplx = false;
  ClassId rc = assignClass(a, rhsIn, cplx);
  cplx = cplx && isNumericClass(rc);
  // A copy when the right side is a itself or can be an element of a, because a changes.
  std::optional<Array> copy;
  const bool direct =
      &rhsIn != &a && isArithmeticClass(a.classId()) && rhsIn.classId() == rc && rhsIn.isComplex() == cplx;
  if (!direct) copy = promote(rhsIn, rc, cplx);
  const Array& rhs = direct ? rhsIn : *copy;
  if (a.classId() != rc || a.isComplex() != cplx) a = promote(a, rc, cplx);
  if (rc == ClassId::Struct && rhs.is(ClassId::Struct) && a.numel() > 0) {
    const auto& fa = a.structData().fields;
    const auto& fr = rhs.structData().fields;
    bool same = fa.size() == fr.size() &&
                std::all_of(fr.begin(), fr.end(), [&](const std::string& f) { return a.structData().find(f) >= 0; });
    if (!same) raise("Subscripted assignment between dissimilar structures", "EigenKleid:heterogeneousStrucAssignment");
  }
  if (subs.size() == 1) {
    const Subscript& s = subs[0];
    Eigen::Index n = a.numel();
    Eigen::Index cnt = s.count(n);
    if (rhs.numel() != 1 && rhs.numel() != cnt)
      raise("Unable to perform assignment because the left and right sides have a different number of elements",
            "EigenKleid:index:lhsrhsmismatch");
    Eigen::Index need = s.extent(n);
    if (need > n) {
      if (a.ndims() == 2 && a.rows() <= 1)
        resize(a, {1, need});
      else if (a.ndims() == 2 && a.cols() == 1)
        resize(a, {need, 1});
      else
        raise("Attempt to grow array along ambiguous dimension", "EigenKleid:indexed_matrix_cannot_be_resized");
    }
    if (s.all) {
      std::vector<Eigen::Index> dst(static_cast<size_t>(n));
      std::iota(dst.begin(), dst.end(), Eigen::Index(0));
      scatter(a, dst, rhs);
    } else {
      scatter(a, s.idx, rhs);
    }
    if (rc == ClassId::Double || rc == ClassId::Single) a.narrowComplex();
    return;
  }
  size_t n = subs.size();
  Dims ed = effectiveDims(a.dims(), n);
  // A ':' over an empty dimension takes its length from the right side: one to one when there are at least as
  // many such ':' as right-side dimensions, otherwise from the non-singleton right-side dimensions in order.
  bool wholeEmpty = a.numel() == 0;
  const bool fresh = a.ndims() == 2 && a.rows() == 0 && a.cols() == 0;
  auto fillable = [&](size_t k) { return subs[k].all && (ed[k] == 0 || wholeEmpty); };
  size_t emptyColons = 0;
  for (size_t k = 0; k < n; ++k) emptyColons += fillable(k);
  bool oneToOne = emptyColons >= rhs.dims().size();
  Dims rdims;
  for (Eigen::Index x : rhs.dims())
    if (x != 1 || oneToOne) rdims.push_back(x);
  size_t rpos = 0;
  Dims need(n);
  const bool matched = matchesDims(subs, ed, rhs);
  for (size_t k = 0; k < n; ++k) {
    const Subscript& s = subs[k];
    if (matched) {
      need[k] = s.all ? rhs.dim(k) : std::max(ed[k], s.extent(ed[k]));
    } else if (s.all) {
      need[k] = ed[k];
      if (fillable(k) && rhs.numel() != 1) need[k] = rpos < rdims.size() ? rdims[rpos] : 1;
      if (fresh && rhs.numel() == 1) need[k] = 1;
      if (oneToOne ? fillable(k) : (need[k] != 1 || ed[k] != 0)) ++rpos;
    } else if (oneToOne) {
      need[k] = std::max(ed[k], s.extent(ed[k]));
    } else {
      need[k] = std::max(ed[k], s.extent(ed[k]));
      if (s.idx.size() != 1) ++rpos;
    }
  }
  bool grow = false;
  for (size_t k = 0; k < n; ++k) grow = grow || need[k] > ed[k];
  if (grow) {
    if (n < a.dims().size()) {
      bool trailing = true;
      for (size_t k = n; k < a.dims().size(); ++k) trailing = trailing && a.dims()[k] == 1;
      if (!trailing)
        raise("Attempt to grow array along ambiguous dimension", "EigenKleid:indexed_matrix_cannot_be_resized");
    }
    resize(a, need);
    ed = effectiveDims(a.dims(), n);
  }
  std::vector<Subscript> full = subs;
  Dims counts;
  std::vector<Eigen::Index> dst = positions(full, ed, counts);
  if (rhs.numel() != 1) {
    Dims lhsShape, rhsShape;
    for (Eigen::Index x : counts)
      if (x != 1) lhsShape.push_back(x);
    for (Eigen::Index x : rhs.dims())
      if (x != 1) rhsShape.push_back(x);
    if (lhsShape != rhsShape && !(dst.empty() && rhs.isEmpty())) {
      if (Eigen::Index(dst.size()) != rhs.numel())
        raise("Unable to perform assignment because the size of the left side is " + dimsText(counts) +
                  " and the size of the right side is " + dimsText(rhs.dims()),
              "EigenKleid:subsassigndimmismatch");
      raise("Unable to perform assignment because the size of the left side is " + dimsText(counts) +
                " and the size of the right side is " + dimsText(rhs.dims()),
            "EigenKleid:subsassigndimmismatch");
    }
  }
  scatter(a, dst, rhs);
  if (rc == ClassId::Double || rc == ClassId::Single) a.narrowComplex();
}

// Deletes elements. A complex array becomes real when only real values are left, as after an assignment.
template <typename Config>
void Indexing<Config>::erase(Array& a, const std::vector<Subscript>& subs) {
  if (subs.empty()) raise("Invalid empty index list in an assignment", "EigenKleid:badsubscript");
  if constexpr (Config::sparse)
    if (a.isSparse()) return sparseErase(a, subs);
  if (subs.size() == 1) {
    const Subscript& s = subs[0];
    Eigen::Index n = a.numel();
    if (s.all) {
      a = resizedEmpty(a, {0, 0});
      return;
    }
    for (Eigen::Index x : s.idx)
      if (x >= n) raise("Matrix index is out of range for deletion", "EigenKleid:index:outOfRangeForDeletion");
    std::vector<bool> drop(static_cast<size_t>(n), false);
    for (Eigen::Index x : s.idx) drop[size_t(x)] = true;
    std::vector<Eigen::Index> keep;
    for (Eigen::Index k = 0; k < n; ++k)
      if (!drop[size_t(k)]) keep.push_back(k);
    if (s.idx.empty()) return;
    Eigen::Index m = Eigen::Index(keep.size());
    Dims out = (a.ndims() == 2 && a.cols() == 1 && a.rows() != 1) ? Dims{m, 1} : Dims{1, m};
    a = gather(a, keep, out);
    a.narrowComplex();
    return;
  }
  size_t n = subs.size();
  Dims ed = effectiveDims(a.dims(), n);
  if (std::any_of(subs.begin(), subs.end(), [](const Subscript& s) { return !s.all && s.idx.empty(); })) {
    // Nothing is deleted, but at most one of the other subscripts can select a part of its dimension.
    int partial = 0;
    for (size_t k = 0; k < n; ++k) {
      const std::set<Eigen::Index> used(subs[k].idx.begin(), subs[k].idx.end());
      partial += !subs[k].all && !used.empty() && !(*used.rbegin() < ed[k] && Eigen::Index(used.size()) == ed[k]);
    }
    if (partial > 1) raise("A null assignment can have only one non-colon index", "EigenKleid:subsdeldimmismatch");
    return;
  }
  size_t w = deletionDim(subs, ed);
  if (a.isEmpty()) {
    const std::set<Eigen::Index> gone(subs[w].idx.begin(), subs[w].idx.end());
    ed[w] = subs[w].all ? 0 : ed[w] - Eigen::Index(gone.size());
    a = gather(a, {}, ed);
    return;
  }
  std::vector<bool> drop(static_cast<size_t>(ed[w]), subs[w].all);
  for (Eigen::Index x : subs[w].idx) drop[size_t(x)] = true;
  std::vector<Subscript> keep(n, colon());
  keep[w].all = false;
  for (Eigen::Index k = 0; k < ed[w]; ++k)
    if (!drop[size_t(k)]) keep[w].idx.push_back(k);
  Dims counts;
  std::vector<Eigen::Index> src = positions(keep, ed, counts);
  a = gather(a, src, counts);
  a.narrowComplex();
}

template <typename Config>
size_t Indexing<Config>::deletionDim(const std::vector<Subscript>& subs, const Dims& ed) {
  size_t n = subs.size();
  int which = -1;
  // Nothing is deleted when one subscript selects nothing.
  const bool none = std::any_of(subs.begin(), subs.end(), [](const Subscript& s) { return !s.all && s.idx.empty(); });
  for (size_t k = 0; k < n; ++k) {
    const Subscript& s = subs[k];
    bool covers = s.all;
    if (!covers)
      for (Eigen::Index x : s.idx)
        if (x >= ed[k]) raise("Matrix index is out of range for deletion", "EigenKleid:index:outOfRangeForDeletion");
    if (!covers && Eigen::Index(s.idx.size()) >= ed[k]) {
      std::vector<bool> seen(static_cast<size_t>(ed[k]), false);
      for (Eigen::Index x : s.idx) seen[size_t(x)] = true;
      covers = std::all_of(seen.begin(), seen.end(), [](bool b) { return b; });
    }
    if (!covers && !(none && !s.idx.empty())) {
      if (which >= 0 && !none)
        raise("A null assignment can have only one non-colon index", "EigenKleid:subsdeldimmismatch");
      which = int(k);
    }
  }
  // When every subscript covers its dimension, the first explicit (non-':') subscript selects the dimension.
  for (size_t k = 0; which < 0 && k < n; ++k)
    if (!subs[k].all) which = int(k);
  if (which < 0) which = 0;
  return size_t(which);
}

template <typename Config>
Array Indexing<Config>::sparseIndex(const Array& a, const std::vector<Subscript>& subs) {
  if (subs.size() == 1) {
    const Subscript& s = subs[0];
    Eigen::Index n = a.numel();
    checkBounds(s, n, 0, 1);
    if (s.all) {
      Array r = a;
      r.reshape({n, 1});
      return r;
    }
    const Dims out = normalized(indexedDims(a, s));
    if (out.size() > 2) sparseND();
    return a.visitSparse([&](auto tag) -> Array {
      using T = decltype(tag);
      const SparseStorage<T>& m = a.sparseData<T>();
      Triplets<T> t;
      for (size_t k = 0; k < s.idx.size(); ++k) {
        Eigen::Index x = s.idx[k];
        T v = m.coeff(x % a.rows(), x / a.rows());
        if (!(v == T(0))) t.emplace_back(Eigen::Index(k) % out[0], Eigen::Index(k) / out[0], v);
      }
      return Sp::fromTriplets(a.classId(), out[0], out[1], t);
    });
  }
  size_t n = subs.size();
  if (n > 2) raise("Sparse indexing needs 1 or 2 subscripts", "EigenKleid:sparse:ndims");
  Dims ed = effectiveDims(a.dims(), n);
  for (size_t k = 0; k < n; ++k) checkBounds(subs[k], ed[k], k, n);
  const Subscript &I = subs[0], &J = subs[1];
  Eigen::Index R = I.count(ed[0]), C = J.count(ed[1]);
  return a.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    using It = typename SparseStorage<T>::InnerIterator;
    const SparseStorage<T>& m = a.sparseData<T>();
    Triplets<T> t;
    if (I.all) {
      for (Eigen::Index q = 0; q < C; ++q)
        for (It it(m, J.at(q)); it; ++it) t.emplace_back(it.row(), q, it.value());
    } else if (I.idx.size() <= 8) {
      for (Eigen::Index q = 0; q < C; ++q)
        for (size_t p = 0; p < I.idx.size(); ++p) {
          T v = m.coeff(I.idx[p], J.at(q));
          if (!(v == T(0))) t.emplace_back(Eigen::Index(p), q, v);
        }
    } else {
      // Output rows of each source row, grouped by source row.
      std::vector<Eigen::Index> start(size_t(ed[0]) + 1, 0), rows(I.idx.size());
      for (Eigen::Index x : I.idx) ++start[size_t(x) + 1];
      std::partial_sum(start.begin(), start.end(), start.begin());
      std::vector<Eigen::Index> fill(start.begin(), start.end() - 1);
      for (size_t p = 0; p < I.idx.size(); ++p) rows[size_t(fill[size_t(I.idx[p])]++)] = Eigen::Index(p);
      for (Eigen::Index q = 0; q < C; ++q)
        for (It it(m, J.at(q)); it; ++it)
          for (Eigen::Index u = start[size_t(it.row())]; u < start[size_t(it.row()) + 1]; ++u)
            t.emplace_back(rows[size_t(u)], q, it.value());
    }
    return Sp::fromTriplets(a.classId(), R, C, t);
  });
}

template <typename Config>
void Indexing<Config>::sparseAssign(Array& a, const std::vector<Subscript>& subs, const Array& rhsIn) {
  bool cplx = false;
  ClassId rc = assignClass(a, rhsIn, cplx);
  if (rc != ClassId::Double && rc != ClassId::Logical)
    raise(std::string("Sparse arrays of class ") + className(rc) + " are not supported", "EigenKleid:sparse:class");
  // A sparse block stays sparse: only its nonzeros are visited.
  const bool block =
      rhsIn.isSparse() && subs.size() == 2 && rhsIn.numel() != 1 && (rc == ClassId::Double || rhsIn.is(rc));
  Array rhs = block ? rhsIn : O::convert(rhsIn.full(), rc);
  if (cplx && !a.isComplex()) a = Array::sparse(ClassId::Double, Sp::template storageAs<std::complex<double>>(a));
  // Target rows, columns, and the size after growth.
  Subscript I, J;
  Eigen::Index needR = a.rows(), needC = a.cols();
  Dims counts;
  if (subs.size() == 1) {
    const Subscript& s = subs[0];
    Eigen::Index n = a.numel(), cnt = s.count(n);
    if (rhs.numel() != 1 && rhs.numel() != cnt)
      raise("Unable to perform assignment because the left and right sides have a different number of elements",
            "EigenKleid:index:lhsrhsmismatch");
    Eigen::Index need = s.extent(n);
    if (need > n) {
      if (a.rows() <= 1)
        needR = 1, needC = std::max(need, a.cols());
      else if (a.cols() == 1)
        needR = need, needC = 1;
      else if (a.cols() == 0)
        needC = (need + a.rows() - 1) / a.rows();
      else
        raise("Attempt to grow array along ambiguous dimension", "EigenKleid:indexed_matrix_cannot_be_resized");
    }
    checkCount(double(cnt));
    // Linear positions as (row, column) pairs: a column of rows when the array is a column.
    I.idx.resize(size_t(cnt));
    J.idx.resize(size_t(cnt));
    for (Eigen::Index k = 0; k < cnt; ++k) {
      Eigen::Index x = s.at(k);
      I.idx[size_t(k)] = x % needR;
      J.idx[size_t(k)] = x / needR;
    }
    return setSparse(a, needR, needC, I, J, true, rhs);
  }
  size_t n = subs.size();
  Dims ed = effectiveDims(a.dims(), n);
  for (size_t k = 2; k < n; ++k)
    for (Eigen::Index k2 = 0; k2 < subs[k].count(ed[k]); ++k2)
      if (subs[k].at(k2) != 0) sparseND();
  I = subs[0];
  J = subs[1];
  bool wholeEmpty = a.numel() == 0;
  bool fillR = I.all && (ed[0] == 0 || wholeEmpty), fillC = J.all && (ed[1] == 0 || wholeEmpty);
  needR = I.all ? ed[0] : std::max(ed[0], I.extent(ed[0]));
  needC = J.all ? ed[1] : std::max(ed[1], J.extent(ed[1]));
  if (rhs.numel() != 1) {
    Dims rd;
    for (Eigen::Index x : rhs.dims())
      if (x != 1) rd.push_back(x);
    if ((fillR && fillC) || (n == 2 && matchesDims(subs, ed, rhs))) {
      if (I.all) needR = rhs.dim(0);
      if (J.all) needC = rhs.dim(1);
    } else if (fillR) {
      needR = rd.empty() ? 1 : rd[0];
    } else if (fillC) {
      size_t pos = I.idx.size() != 1 ? 1 : 0;
      needC = pos < rd.size() ? rd[pos] : 1;
    }
  } else if (a.rows() == 0 && a.cols() == 0) {
    if (I.all) needR = 1;
    if (J.all) needC = 1;
  }
  counts.assign(n, 1);
  counts[0] = I.count(needR);
  counts[1] = J.count(needC);
  for (size_t k = 2; k < n; ++k) counts[k] = subs[k].count(ed[k]);
  if (rhs.numel() != 1) {
    Dims lhsShape, rhsShape;
    for (Eigen::Index x : counts)
      if (x != 1) lhsShape.push_back(x);
    for (Eigen::Index x : rhs.dims())
      if (x != 1) rhsShape.push_back(x);
    if (lhsShape != rhsShape && !(numelOf(counts) == 0 && rhs.isEmpty()))
      raise("Unable to perform assignment because the size of the left side is " + dimsText(counts) +
                " and the size of the right side is " + dimsText(rhs.dims()),
            "EigenKleid:subsassigndimmismatch");
  }
  const bool zero = rhs.numel() == 1 && rhs.convertedTo<std::complex<double>>()[0] == 0.0;
  if (!block && !zero) checkCount(double(counts[0]) * double(counts[1]));
  setSparse(a, needR, needC, I, J, false, rhs);
}

template <typename Config>
void Indexing<Config>::setSparse(Array& a, Eigen::Index needR, Eigen::Index needC, const Subscript& I,
                                 const Subscript& J, bool paired, const Array& rhs) {
  if (needR != a.rows() || needC != a.cols()) a.sparseResize(needR, needC);
  Eigen::Index R = paired ? Eigen::Index(I.idx.size()) : I.count(needR), C = paired ? 1 : J.count(needC);
  bool scalar = rhs.numel() == 1;
  a.visitSparse([&](auto tag) {
    using T = decltype(tag);
    std::vector<T> v;
    if (!rhs.isSparse()) v = rhs.convertedTo<T>();
    auto value = [&](Eigen::Index p, Eigen::Index q) -> const T& { return v[scalar ? 0 : size_t(p + q * R)]; };
    if (R == 1 && C == 1) {
      Eigen::Index r = I.at(0), c = J.at(0);
      const T& x = value(0, 0);
      SparseStorage<T>& m = a.mutableSparse<T>();
      if (!(x == T(0)))
        m.coeffRef(r, c) = x;
      else if (!(m.coeff(r, c) == T(0)))
        m.prune([&](Eigen::Index i, Eigen::Index j, const T&) { return i != r || j != c; });
      return 0;
    }
    const SparseStorage<T>& m = a.sparseData<T>();
    Triplets<T> t;
    t.reserve(size_t(m.nonZeros()));
    if (paired) {
      std::vector<Eigen::Index> lin(I.idx.size());
      for (size_t k = 0; k < lin.size(); ++k) lin[k] = I.idx[k] + J.idx[k] * needR;
      std::sort(lin.begin(), lin.end());
      forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, const T& x) {
        if (!std::binary_search(lin.begin(), lin.end(), r + c * needR)) t.emplace_back(r, c, x);
      });
      for (Eigen::Index k = 0; k < R; ++k)
        if (!(value(k, 0) == T(0))) t.emplace_back(I.idx[size_t(k)], J.idx[size_t(k)], value(k, 0));
    } else {
      checkSize({std::max(needR, needC), 1});
      std::vector<char> rowSel(size_t(needR), I.all), colSel(size_t(needC), J.all);
      for (Eigen::Index x : I.idx) rowSel[size_t(x)] = 1;
      for (Eigen::Index x : J.idx) colSel[size_t(x)] = 1;
      forEachNonzero(m, [&](Eigen::Index r, Eigen::Index c, const T& x) {
        if (!(rowSel[size_t(r)] && colSel[size_t(c)])) t.emplace_back(r, c, x);
      });
      if (rhs.isSparse()) {
        // The shapes differ only for vectors, such as a row that is stored in a column.
        const bool same = rhs.rows() == R && rhs.cols() == C;
        forEachNonzero(Sp::template storageAs<T>(rhs), [&](Eigen::Index r, Eigen::Index c, const T& x) {
          const Eigen::Index p = same ? r : (r + c * rhs.rows()) % R, q = same ? c : (r + c * rhs.rows()) / R;
          if (!(x == T(0))) t.emplace_back(I.at(p), J.at(q), x);
        });
      } else if (!(scalar && value(0, 0) == T(0))) {
        for (Eigen::Index q = 0; q < C; ++q)
          for (Eigen::Index p = 0; p < R; ++p)
            if (!(value(p, q) == T(0))) t.emplace_back(I.at(p), J.at(q), value(p, q));
      }
    }
    SparseStorage<T> r(needR, needC);
    assembleSparse(r, t, [](const T&, const T& later) { return later; });
    a = Array::sparse(a.classId(), std::move(r));
    return 0;
  });
  if (a.is(ClassId::Double)) a.narrowComplex();
}

template <typename Config>
void Indexing<Config>::sparseErase(Array& a, const std::vector<Subscript>& subs) {
  if (subs.size() == 1) {
    const Subscript& s = subs[0];
    Eigen::Index n = a.numel();
    if (s.all) {
      a = Sp::zeros(a.classId(), 0, 0, a.isComplex());
      return;
    }
    for (Eigen::Index x : s.idx)
      if (x >= n) raise("Matrix index is out of range for deletion", "EigenKleid:index:outOfRangeForDeletion");
    if (s.idx.empty()) return;
    std::vector<Eigen::Index> drop = s.idx;
    std::sort(drop.begin(), drop.end());
    drop.erase(std::unique(drop.begin(), drop.end()), drop.end());
    Eigen::Index len = n - Eigen::Index(drop.size());
    bool column = a.cols() == 1 && a.rows() != 1;
    a = a.visitSparse([&](auto tag) -> Array {
      using T = decltype(tag);
      Triplets<T> t;
      forEachNonzero(a.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T& x) {
        Eigen::Index lin = r + c * a.rows();
        auto pos = std::lower_bound(drop.begin(), drop.end(), lin);
        if (pos != drop.end() && *pos == lin) return;
        Eigen::Index k = lin - Eigen::Index(pos - drop.begin());
        t.emplace_back(column ? k : 0, column ? 0 : k, x);
      });
      return Sp::fromTriplets(a.classId(), column ? len : 1, column ? 1 : len, t);
    });
    a.narrowComplex();
    return;
  }
  size_t n = subs.size();
  Dims ed = effectiveDims(a.dims(), n);
  for (size_t k = 0; k < n; ++k)
    for (Eigen::Index x : subs[k].idx)
      if (x >= ed[k]) raise("Matrix index is out of range for deletion", "EigenKleid:index:outOfRangeForDeletion");
  size_t w = deletionDim(subs, ed);
  if (w >= 2) sparseND();
  std::vector<Eigen::Index> map(size_t(ed[w]), subs[w].all ? -1 : 0);
  for (Eigen::Index x : subs[w].idx) map[size_t(x)] = -1;
  Eigen::Index kept = 0;
  for (Eigen::Index& m : map)
    if (m >= 0) m = kept++;
  a = a.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    Triplets<T> t;
    forEachNonzero(a.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T& x) {
      Eigen::Index k = map[size_t(w == 0 ? r : c)];
      if (k >= 0) t.emplace_back(w == 0 ? k : r, w == 0 ? c : k, x);
    });
    return Sp::fromTriplets(a.classId(), w == 0 ? kept : a.rows(), w == 0 ? a.cols() : kept, t);
  });
  a.narrowComplex();
}

}  // namespace internal
}  // namespace EigenKleid

#endif
