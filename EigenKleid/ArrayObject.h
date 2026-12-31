// EigenKleid: the base of the classes whose one object holds all elements of an array, such as datetime and
// categorical.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_ArrayObject_H
#define EigenKleid_ArrayObject_H

#include <numeric>

namespace EigenKleid {
namespace internal {

// The elements are in columns of numbers; an element with a NaN is missing. The derived classes give the meaning, and
// what does not belong to one element, such as a format. Value classes.
//
// Indexing, assignment and concatenation work on an array with the numbers 1, 2, ... of the elements, and the elements
// are taken by the resulting numbers; 0 stands for an element that has no value yet.
template <typename Config>
struct ArrayObject : HandleObject {
  using L = Lib<Config>;
  using O = Ops<Config>;
  using X = Indexing<Config>;
  using Index = Eigen::Index;
  using Op = syntax::Op;
  using Base = std::shared_ptr<ArrayObject>;

  Dims dims{0, 0};
  std::vector<std::vector<double>> columns;

  explicit ArrayObject(size_t n) : columns(n) {}

  // ---- what a derived class gives ----

  // An array of elements without a value, with everything else as here.
  virtual Base like(Dims d) const = 0;
  virtual Base copied() const = 0;
  // Another value as an array of this class, for one array with this one; an error when that is not possible.
  virtual Base converted(const Array& a) const = 0;
  // The columns of t with their meaning here; this object can change so that it has a place for them.
  virtual std::vector<std::vector<double>> adopted(const ArrayObject& t) { return t.columns; }
  // Takes what the result of a concatenation needs from the parts.
  virtual void prepare(const std::vector<Array>&) {}
  // Whether functions such as ismember take a value of another class next to this one.
  virtual bool accepts(const Array&) const { return false; }
  // An array without elements that can adopt all values to compare them.
  virtual Base comparable() const { return like({0, 0}); }

  // ---- the object ----

  bool isA(const std::string& n) const override { return n == className(); }
  Dims size() const override { return dims; }
  bool holdsArray() const override { return true; }
  Ptr ported(const std::function<Array(const Array&)>&) const override { return copied(); }
  void bytes(std::string& s) const override {
    Array a;
    compared(a);
    serialize(a, s);
  }

  // The object of a value that has the class of this one; null for others.
  const ArrayObject* sameClass(const Array& a) const {
    const HandleObject* p = arrayObject(a);
    return p && p->className() == className() ? static_cast<const ArrayObject*>(p) : nullptr;
  }
  static bool isNothing(const Array& a) {
    return a.is(ClassId::Double) && a.ndims() == 2 && a.rows() == 0 && a.cols() == 0;
  }
  static bool isPlainNumber(const Array& a) {
    return isArithmeticClass(a.classId()) && !a.is(ClassId::Char) && !a.isComplex();
  }

  size_t count() const { return columns[0].size(); }
  bool missing(size_t k) const {
    return std::any_of(columns.begin(), columns.end(), [&](const auto& c) { return std::isnan(c[k]); });
  }
  Array missingMask() const {
    std::vector<uint8_t> r(count());
    for (size_t k = 0; k < r.size(); ++k) r[k] = missing(k);
    return Array::make(ClassId::Logical, dims, std::move(r));
  }

  // ---- elements ----

  static Array numbers(const Dims& d, double first) {
    std::vector<double> v(static_cast<size_t>(numelOf(d)));
    std::iota(v.begin(), v.end(), first);
    return Array::make(ClassId::Double, d, std::move(v));
  }
  Base taken(const Array& which) const {
    const std::vector<double> n = which.convertedTo<double>();
    Base t = like(which.dims());
    for (size_t k = 0; k < n.size(); ++k)
      if (n[k] >= 1)
        for (size_t c = 0; c < columns.size(); ++c) t->columns[c][k] = columns[c][size_t(n[k]) - 1];
    return t;
  }
  Ptr picked(const std::vector<Index>& src, const Dims& d) const override {
    Base t = like(d);
    for (size_t k = 0; k < src.size(); ++k)
      for (size_t c = 0; c < columns.size(); ++c) t->columns[c][k] = columns[c][size_t(src[k])];
    return t;
  }
  // The position k when the subscripts select one element that exists; without the numbers of all elements.
  bool oneElement(const std::vector<Subscript>& subs, Index& k) const {
    const Dims d = X::effectiveDims(dims, subs.size());
    Index step = 1;
    k = 0;
    for (size_t j = 0; j < subs.size(); ++j) {
      if (subs[j].all || subs[j].idx.size() != 1 || numelOf(subs[j].shape) != 1 || subs[j].idx[0] >= d[j]) return false;
      k += step * subs[j].idx[0];
      step *= d[j];
    }
    return !subs.empty();
  }
  Ptr select(const std::vector<Subscript>& subs) const override {
    if (subs.empty()) return copied();
    if (Index k; oneElement(subs, k)) return picked({k}, {1, 1});
    return taken(X::index(numbers(dims, 1), subs));
  }
  void append(const ArrayObject& t) {
    const std::vector<std::vector<double>> v = adopted(t);
    for (size_t c = 0; c < columns.size(); ++c) columns[c].insert(columns[c].end(), v[c].begin(), v[c].end());
  }
  Ptr concat(const std::vector<Array>& in, int dim) const override {
    if (std::any_of(in.begin(), in.end(), [](const Array& a) { return a.is(ClassId::Cell); })) return nullptr;
    Base all = like({0, 0});
    all->prepare(in);
    std::vector<Array> parts;
    for (const Array& a : in) {
      if (isNothing(a)) continue;
      const Base t = all->converted(a);
      parts.push_back(numbers(t->dims, 1 + double(all->count())));
      all->append(*t);
    }
    return all->taken(O::cat(dim, parts));
  }
  Ptr assigned(const std::vector<Subscript>& subs, const Array& rhs) const override {
    Base all = copied();
    if (all->assignHere(subs, rhs)) return all;
    const Base t = converted(rhs);
    Array which = numbers(dims, 1);
    X::assign(which, subs, numbers(t->dims, 1 + double(count())));
    all->append(*t);
    return all->taken(which);
  }
  // One element that exists, or the next one of a vector.
  bool assignHere(const std::vector<Subscript>& subs, const Array& rhs) override {
    if (rhs.numel() != 1 && !rhs.is(ClassId::Char)) return false;
    Index k = 0;
    const bool next = subs.size() == 1 && !subs[0].all && subs[0].idx.size() == 1 && numelOf(subs[0].shape) == 1 &&
                      subs[0].idx[0] == Index(count()) && dims.size() == 2 && count() > 0 &&
                      (dims[0] == 1 || dims[1] == 1);
    if (!next && !oneElement(subs, k)) return false;
    const Base t = converted(rhs);
    if (t->count() != 1) return false;
    if (next) {
      append(*t);
      ++dims[dims[0] == 1 ? 1 : 0];
      return true;
    }
    const std::vector<std::vector<double>> v = adopted(*t);
    for (size_t c = 0; c < columns.size(); ++c) columns[c][size_t(k)] = v[c][0];
    return true;
  }
  Ptr erased(const std::vector<Subscript>& subs) const override {
    Array which = numbers(dims, 1);
    X::erase(which, subs);
    return taken(which);
  }
  bool unary(Op op, const Array&, Array& out) const override {
    if (op != Op::CTranspose && op != Op::Transpose) return false;
    out = Array::object(taken(O::transpose(numbers(dims, 1), false)));
    return true;
  }

  // f(i, j, k) for the elements i and j of the operands that belong to element k of the result.
  template <typename F>
  static Dims paired(const Dims& a, const Dims& b, const char* name, const std::function<void(const Dims&)>& start,
                     F f) {
    std::vector<double> x(size_t(numelOf(a))), y(size_t(numelOf(b)));
    std::iota(x.begin(), x.end(), 0.0), std::iota(y.begin(), y.end(), 0.0);
    Dims d;
    const std::vector<double> i = broadcast<double>(x, a, y, b, d, name, [](double p, double) { return p; });
    const std::vector<double> j = broadcast<double>(x, a, y, b, d, name, [](double, double q) { return q; });
    start(d);
    for (size_t k = 0; k < i.size(); ++k) f(size_t(i[k]), size_t(j[k]), k);
    return d;
  }

  // ---- functions of the library ----

  bool call(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
            std::vector<Array>& out) const override {
    static const std::map<std::string, Op> operators = {{"uminus", Op::Minus},
                                                        {"uplus", Op::Plus},
                                                        {"ctranspose", Op::CTranspose},
                                                        {"transpose", Op::Transpose},
                                                        {"plus", Op::Add},
                                                        {"minus", Op::Sub},
                                                        {"times", Op::EMul},
                                                        {"mtimes", Op::Mul},
                                                        {"rdivide", Op::EDiv},
                                                        {"mrdivide", Op::Div},
                                                        {"eq", Op::Eq},
                                                        {"ne", Op::Ne},
                                                        {"lt", Op::Lt},
                                                        {"le", Op::Le},
                                                        {"gt", Op::Gt},
                                                        {"ge", Op::Ge}};
    // Functions that only move elements.
    static const std::set<std::string> moves = {"reshape",   "permute", "ipermute", "squeeze", "repmat",
                                                "circshift", "flip",    "fliplr",   "flipud",  "rot90"};
    if (const auto o = operators.find(name); o != operators.end()) {
      const bool one =
          o->second == Op::Minus || o->second == Op::Plus || o->second == Op::CTranspose || o->second == Op::Transpose;
      if (args.size() != (one ? 1 : 2)) return false;
      out = {one ? O::unary(o->second, args[0]) : O::binary(o->second, args[0], args[1])};
      return true;
    }
    if (!alone(args) || (name != "ismissing" && !moves.count(name))) return false;
    if (name == "ismissing") return out = {missingMask()}, true;
    const Array self = args[0];
    args[0] = numbers(dims, 1);
    out = library(name, args, nargout);
    if (!out.empty()) out[0] = Array::object(taken(out[0]));
    return true;
  }
  // Whether this object is the first argument, and no other argument has its class.
  bool alone(const std::vector<Array>& args) const {
    return !args.empty() && arrayObject(args[0]) == this &&
           std::none_of(args.begin() + 1, args.end(), [&](const Array& a) { return sameClass(a); });
  }

  // A function of the order of the elements. They get their places in the common order as numbers, so that all their
  // digits count, and the elements of the first output are taken by these places.
  bool ordered(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
               std::vector<Array>& out) const {
    const bool question = name == "issorted" || name == "ismember";
    Base all = question ? comparable() : like({0, 0});
    std::vector<size_t> at;
    for (size_t k = 0; k < args.size(); ++k) {
      if (!sameClass(args[k])) {
        // Two arrays are compared with each other: both must be of this class.
        if (k > 1 || isNothing(args[k]) || (name != "min" && name != "max" && name != "ismember")) continue;
        if (!accepts(args[k]))
          raise(name + ": a value of class " + args[k].className() + " cannot be compared with one of class " +
                    className(),
                "EigenKleid:" + className() + ":mixedClasses");
        args[k] = Array::object(all->converted(args[k]));
      }
      all->append(*all->converted(args[k]));
      at.push_back(k);
    }
    const auto less = [&](size_t i, size_t j) {
      for (const auto& c : all->columns)
        if (c[i] != c[j]) return c[i] < c[j];
      return false;
    };
    std::vector<size_t> sorted;
    for (size_t k = 0; k < all->count(); ++k)
      if (!all->missing(k)) sorted.push_back(k);
    std::sort(sorted.begin(), sorted.end(), less);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> place(all->count(), nan), holder;
    for (size_t k = 0; k < sorted.size(); ++k) {
      if (k == 0 || less(sorted[k - 1], sorted[k])) holder.push_back(double(sorted[k]) + 1);
      place[sorted[k]] = double(holder.size());
    }
    size_t from = 0;
    for (size_t k : at) {
      const Dims d = args[k].dims();
      const size_t n = size_t(numelOf(d));
      args[k] = Array::make(
          ClassId::Double, d,
          std::vector<double>(place.begin() + std::ptrdiff_t(from), place.begin() + std::ptrdiff_t(from + n)));
      from += n;
    }
    out = library(name, args, nargout);
    if (out.empty() || question) return true;
    std::vector<double> which = out[0].template convertedTo<double>();
    for (double& x : which) x = std::isnan(x) ? 0 : holder[size_t(x) - 1];
    Base r = all->taken(Array::make(ClassId::Double, out[0].dims(), which));
    for (size_t k = 0; k < which.size(); ++k)
      if (which[k] == 0) r->columns[0][k] = nan;
    out[0] = Array::object(r);
    return true;
  }
  static bool isOrder(const std::string& name) {
    static const std::set<std::string> names = {"sort", "min", "max", "unique", "issorted", "ismember"};
    return names.count(name) > 0;
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_ArrayObject_H
