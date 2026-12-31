// Eigenkleid: the class categorical and its functions, and the values of array classes in files.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryCategorical_H
#define Eigenkleid_LibraryCategorical_H

#include "LibraryDatetime.h"
#include <unordered_map>

namespace Eigenkleid {
namespace internal {

// The column has the number of the category of each element, from 1, or NaN for an element that is undefined.
template <typename Config>
struct CategoricalObject : ArrayObject<Config> {
  using Parent = ArrayObject<Config>;
  using Parent::columns;
  using Parent::count;
  using Parent::dims;
  using typename Parent::Base;
  using typename Parent::Index;
  using typename Parent::L;
  using typename Parent::O;
  using typename Parent::Op;
  using Ptr = HandleObject::Ptr;
  using Caller = HandleObject::Caller;
  using Self = std::shared_ptr<CategoricalObject>;
  static constexpr double nan = std::numeric_limits<double>::quiet_NaN();
  static constexpr const char* undefinedText = "<undefined>";

  std::vector<std::string> names;
  bool ordinal = false, guarded = false;  // guarded: an assignment does not add categories
  bool loose = false;                     // takes categories of every array, to compare values

  CategoricalObject() : Parent(1) {}
  static const CategoricalObject* of(const Array& a) { return dynamic_cast<const CategoricalObject*>(arrayObject(a)); }
  std::string className() const override { return "categorical"; }

  Self fresh(Dims d) const {
    auto t = std::make_shared<CategoricalObject>();
    t->names = names, t->ordinal = ordinal, t->guarded = guarded, t->loose = loose;
    t->dims = normalized(std::move(d));
    t->columns[0].assign(size_t(numelOf(t->dims)), nan);
    return t;
  }
  Base like(Dims d) const override { return fresh(std::move(d)); }
  Base copied() const override { return std::make_shared<CategoricalObject>(*this); }
  Base comparable() const override {
    Self t = fresh({0, 0});
    t->ordinal = t->guarded = false;
    t->loose = true;
    return t;
  }

  static bool isTexts(const Array& a) { return a.is(ClassId::Char) || a.is(ClassId::String) || L::isCellText(a); }
  bool accepts(const Array& a) const override { return isTexts(a); }
  static std::unordered_map<std::string, double> places(const std::vector<std::string>& v) {
    std::unordered_map<std::string, double> m;
    for (size_t k = 0; k < v.size(); ++k) m.emplace(v[k], double(k) + 1);
    return m;
  }
  static std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
  }
  // The texts of a value, with its size as an array of texts.
  static std::vector<std::string> textsOf(const Array& a, Dims& d) {
    std::vector<std::string> v =
        a.numel() == 0 && !a.is(ClassId::Char) ? std::vector<std::string>() : L::textRows(a, "Value");
    d = a.is(ClassId::Char) ? Dims{Index(v.size()), 1} : a.dims();
    for (std::string& s : v) s = trimmed(s);
    return v;
  }
  // Texts get the categories that they name; new ones are added, but not to an array that is ordinal or protected.
  Base converted(const Array& a) const override {
    if (of(a)) return std::make_shared<CategoricalObject>(*of(a));
    if (!isTexts(a))
      raise("A " + a.className() + " cannot be an element of a categorical array",
            "Eigenkleid:categorical:mixedClasses");
    Self t = fresh({0, 0});
    const std::vector<std::string> v = textsOf(a, t->dims);
    t->columns[0].assign(v.size(), nan);
    std::unordered_map<std::string, double> at = places(names);
    for (size_t k = 0; k < v.size(); ++k) {
      if (v[k].empty()) continue;
      const auto it = at.find(v[k]);
      if (it != at.end()) {
        t->columns[0][k] = it->second;
        continue;
      }
      if (ordinal || guarded)
        raise("'" + v[k] + "' is not a category of this " + (ordinal ? "ordinal" : "protected") + " array",
              "Eigenkleid:categorical:notCategory");
      t->names.push_back(v[k]);
      at[v[k]] = t->columns[0][k] = double(t->names.size());
    }
    return t;
  }
  std::vector<std::vector<double>> adopted(const Parent& other) override {
    const auto& t = static_cast<const CategoricalObject&>(other);
    if (t.names == names && (loose || t.ordinal == ordinal)) return t.columns;
    const bool empty = std::all_of(t.columns[0].begin(), t.columns[0].end(), [](double x) { return std::isnan(x); });
    if (empty && (ordinal || guarded)) return t.columns;
    if (!loose && (ordinal || t.ordinal))
      raise("Ordinal arrays in one array need the same categories in the same order",
            "Eigenkleid:categorical:mixedCategories");
    std::unordered_map<std::string, double> at = places(names);
    std::vector<double> to;
    for (const std::string& n : t.names) {
      const auto it = at.find(n);
      if (it == at.end()) {
        if (guarded)
          raise("'" + n + "' is not a category of this protected array", "Eigenkleid:categorical:notCategory");
        names.push_back(n);
      }
      to.push_back(it == at.end() ? double(names.size()) : it->second);
    }
    std::vector<double> v = t.columns[0];
    for (double& x : v)
      if (!std::isnan(x)) x = to[size_t(x) - 1];
    return {v};
  }

  bool texts(std::vector<std::string>& out) const override {
    out.clear();
    for (double x : columns[0]) out.push_back(std::isnan(x) ? undefinedText : names[size_t(x) - 1]);
    return true;
  }
  // Categories without an order are equal when their names are; elements that are undefined are not equal.
  bool compared(Array& out) const override {
    std::vector<std::string> v;
    texts(v);
    std::vector<double> defined;
    for (double x : columns[0]) defined.push_back(std::isnan(x) ? nan : 0);
    std::vector<Array> all{Array::make(ClassId::String, dims, std::move(v)),
                           Array::make(ClassId::Double, dims, std::move(defined)), Array::logical(ordinal)};
    if (ordinal) all.push_back(categories());
    out = Array::cellRow(std::move(all));
    return true;
  }
  Array categories() const { return L::cellOfStrings(names, {Index(names.size()), 1}); }

  bool binary(Op op, const Array& a, const Array& b, Array& out) const override {
    const char* name = syntax::opName(op);
    const bool order = op == Op::Lt || op == Op::Le || op == Op::Gt || op == Op::Ge;
    const auto usable = [](const Array& x) { return of(x) || isTexts(x); };
    if ((op != Op::Eq && op != Op::Ne && !order) || !usable(a) || !usable(b))
      raise(std::string("Operator '") + name + "' is not defined for values of class " + a.className() + " and " +
                b.className(),
            "Eigenkleid:UndefinedFunction");
    const CategoricalObject *p = of(a), *q = of(b);
    if (order && ((p && !p->ordinal) || (q && !q->ordinal)))
      raise(std::string("Operator '") + name + "' needs ordinal categorical arrays",
            "Eigenkleid:categorical:notOrdinal");
    if (order && p && q && p->names != q->names)
      raise("Ordinal arrays can only be compared when they have the same categories",
            "Eigenkleid:categorical:mixedCategories");
    // The numbers of the categories of the first operand of this class; -1 for a name that it does not have.
    const std::vector<std::string>& known = p ? p->names : q->names;
    const std::unordered_map<std::string, double> at = places(known);
    const auto numbersOf = [&](const Array& x, Dims& d) {
      std::vector<double> v;
      const auto find = [&](const std::string& s) {
        const auto it = at.find(s);
        return it == at.end() ? -1.0 : it->second;
      };
      if (const CategoricalObject* c = of(x)) {
        d = c->dims;
        std::vector<double> to;
        for (const std::string& n : c->names) to.push_back(find(n));
        for (double y : c->columns[0]) v.push_back(std::isnan(y) ? nan : to[size_t(y) - 1]);
      } else {
        for (const std::string& s : textsOf(x, d)) v.push_back(s.empty() ? nan : find(s));
      }
      return v;
    };
    Dims da, db, d;
    const std::vector<double> x = numbersOf(a, da), y = numbersOf(b, db);
    std::vector<uint8_t> r = broadcast<uint8_t>(x, da, y, db, d, name, [op](double i, double j) -> uint8_t {
      const bool both = !std::isnan(i) && !std::isnan(j) && i > 0 && j > 0;
      switch (op) {
        case Op::Eq:
          return both && i == j;
        case Op::Ne:
          return !(both && i == j);
        case Op::Lt:
          return both && i < j;
        case Op::Le:
          return both && i <= j;
        case Op::Gt:
          return both && i > j;
        default:
          return both && i >= j;
      }
    });
    out = Array::make(ClassId::Logical, d, std::move(r));
    return true;
  }

  bool call(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
            std::vector<Array>& out) const override {
    if (Parent::call(name, args, nargout, library, out)) return true;
    if (Parent::isOrder(name)) {
      if ((name == "min" || name == "max") && !ordinal)
        raise(name + ": the categorical array must be ordinal", "Eigenkleid:categorical:notOrdinal");
      return Parent::ordered(name, args, nargout, library, out);
    }
    if (!this->alone(args)) return false;
    std::vector<std::string> v;
    if (name == "char" || name == "string" || name == "cellstr") {
      L::nargs(args, 1, 1);
      texts(v);
      out = {name == "char"     ? (v.size() == 1 ? Array::charRow(v[0]) : L::charRows(v))
             : name == "string" ? Array::make(ClassId::String, dims, std::move(v))
                                : L::cellOfStrings(v, dims)};
      return true;
    }
    if (name == "double") return out = {Array::make(ClassId::Double, dims, columns[0])}, true;
    if (ClassId c; L::classFromName(name, c) && isIntegerClass(c)) {  // 0 for an element that is undefined
      std::vector<double> n = columns[0];
      for (double& x : n) x = std::isnan(x) ? 0 : x;
      if (double(names.size()) > O::convert(Array::scalar(1e300), c).template elementAs<double>(0))
        raise("The categories have too many numbers for the class " + name, "Eigenkleid:categorical:badInput");
      return out = {O::convert(Array::make(ClassId::Double, dims, std::move(n)), c)}, true;
    }
    if (name == "histcounts") {  // in one row, for all categories or the given ones
      L::nargs(args, 1, 2);
      const std::vector<std::string> wanted = args.size() > 1 ? L::cellStrings(args[1], "Category") : names;
      const std::unordered_map<std::string, double> at = places(names);
      std::vector<double> all(names.size() + 1, 0), n;
      for (double x : columns[0]) all[std::isnan(x) ? 0 : size_t(x)] += 1;
      for (const std::string& s : wanted) n.push_back(at.count(s) ? all[size_t(at.at(s))] : 0);
      const Index m = Index(n.size());
      out = {Array::make(ClassId::Double, {1, m}, std::move(n)), L::cellOfStrings(wanted, {1, m})};
      return true;
    }
    return false;
  }
  // The number of elements of each category along the first dimension that is not 1.
  Array counts() const {
    size_t k = 0;
    while (k < dims.size() && dims[k] == 1) ++k;
    if (k == dims.size()) k = 0;
    Dims d = dims;
    const Index n = dims[k], m = Index(names.size());
    d[k] = m;
    std::vector<double> r(size_t(numelOf(d)), 0);
    Index below = 1;
    for (size_t j = 0; j < k; ++j) below *= dims[j];
    for (size_t j = 0; j < count(); ++j) {
      const double x = columns[0][j];
      if (std::isnan(x)) continue;
      const Index low = Index(j) % below, high = Index(j) / below / std::max<Index>(n, 1);
      r[size_t(low + below * (Index(x) - 1 + m * high))] += 1;
    }
    return Array::make(ClassId::Double, d, std::move(r));
  }

  // The layout is that of a file in the package FieldTrip. The numbers have the smallest class that has them all.
  bool saved(HandleObject::Parts& out) const override {
    std::vector<double> v = columns[0];
    for (double& x : v)
      if (std::isnan(x)) x = 0;
    const size_t n = names.size();
    const ClassId c = n < 256 ? ClassId::UInt8 : n < 65536 ? ClassId::UInt16 : ClassId::UInt32;
    out = {{"categoryNames", categories()},
           {"codes", O::convert(Array::make(ClassId::Double, dims, std::move(v)), c)},
           {"isProtected", Array::logical(guarded)},
           {"isOrdinal", Array::logical(ordinal)}};
    return true;
  }
};

// Fills a time from the parts that a file has. The unit is a millisecond, and an imaginary part holds more digits.
template <typename Config>
bool restoredTime(TimeObject<Config>& t, const Array& data, const Array& millis, const Array& components,
                  const Array& tz, const Array& fmt, bool hasMillis) {
  const auto real = [](const Array& a) { return a.is(ClassId::Double) && !a.isComplex(); };
  if (t.kind == TimeKind::Calendar) {
    if (components.isEmpty()) return t.resize({0, 0}), true;
    if (!components.is(ClassId::Struct) || components.numel() != 1) return false;
    const StructData& d = components.structData();
    std::vector<Array> v;
    for (const char* n : {"months", "days", "millis"}) {
      const int k = d.find(n);
      if (k < 0 || !real(d.values[size_t(k)])) return false;
      v.push_back(d.values[size_t(k)]);
    }
    Dims dims = v[0].dims();
    for (const Array& a : v)
      if (a.numel() != 1) dims = a.dims();
    t.resize(dims);
    for (size_t c = 0; c < 3; ++c) {
      if (v[c].numel() != 1 && v[c].dims() != t.dims) return false;
      const std::vector<double> x = v[c].full().template convertedTo<double>();
      for (size_t k = 0; k < t.count(); ++k) t.columns[c][k] = x[x.size() == 1 ? 0 : k];
    }
    return true;
  }
  const bool time = t.kind == TimeKind::Datetime;
  if (time) {
    if (!data.is(ClassId::Double)) return false;
    t.resize(data.dims());
    const auto v = data.full().template convertedTo<std::complex<double>>();
    for (size_t k = 0; k < v.size(); ++k) {
      if (std::isnan(v[k].real())) continue;
      if (!std::isfinite(v[k].real()) || !std::isfinite(v[k].imag())) return false;
      const double s = std::floor(v[k].real() / 1000);
      // The quotient f and what its product with 1000 leaves, so that a saved fraction comes back with each bit.
      const double r = v[k].real() - s * 1000, f = (r + v[k].imag()) / 1000, p = f * 1000;
      const double left = ((r - p) + v[k].imag()) - std::fma(f, 1000.0, -p);
      t.set(k, dt::instant(s, f + left / 1000));
    }
    if (!tz.isEmpty()) {
      if (!Lib<Config>::isText(tz)) return false;
      try {
        t.zone = TimeObject<Config>::zoneOf(tz);
      } catch (const Error&) {
        return false;  // a zone that this system does not know: the values stay visible in a structure
      }
    }
  } else {
    const Array v = hasMillis ? millis : Array::scalar(0.0);
    if (!real(v)) return false;
    t.resize(v.dims());
    t.columns[0] = v.full().template convertedTo<double>();
  }
  if (fmt.isEmpty()) return true;
  if (!Lib<Config>::isText(fmt)) return false;
  try {
    t.setFormat(fmt.text());
  } catch (const Error&) {
    // A format that only the other program knows: the time keeps the default.
  }
  return true;
}

// The timetable that a structure in a file describes, or null when the structure is not known. The times are an object,
// or a start with a step or a rate. The layout is the one of the test files of matio (foreverallama, BSD-3).
template <typename Config>
ObjectPtr restoredTimetable(const Array& s) {
  using T = TimeObject<Config>;
  const auto field = [](const Array& a, const char* name) -> const Array* {
    if (!a.is(ClassId::Struct) || a.numel() != 1) return nullptr;
    const int k = a.structData().find(name);
    return k < 0 ? nullptr : &a.structData().values[size_t(k)];
  };
  const Array *data = field(s, "data"), *names = field(s, "varNames"), *whole = field(s, "varNames2048"),
              *rows = field(s, "numRows"), *when = field(s, "rowTimes"), *dims = field(s, "dimNames");
  if (!data || !names || !rows || !when || !data->is(ClassId::Cell) || !rows->is(ClassId::Double) || rows->numel() != 1)
    return nullptr;
  if (whole && !whole->isEmpty()) names = whole;  // names of more than 63 letters are cut in varNames
  const double count = rows->scalarDouble();
  if (!(count >= 0 && count <= 9e15 && count == std::floor(count)) || names->numel() != data->numel()) return nullptr;
  auto t = std::make_shared<TableObject<Config>>();
  t->nrows = Eigen::Index(count);
  const std::vector<std::string> n = TableObject<Config>::textList(*names, "Variable name");
  for (size_t k = 0; k < n.size(); ++k) t->add(n[k], data->template data<Array>()[k]);
  if (t->nrows != Eigen::Index(count)) return nullptr;
  Array times = *when;
  if (times.is(ClassId::Struct)) {
    const Array *origin = field(times, "origin"), *step = field(times, "stepSize"), *rate = field(times, "sampleRate"),
                *byRate = field(times, "specifiedAsRate");
    if (!origin || !step || !rate || !byRate || !byRate->is(ClassId::Logical) || byRate->numel() != 1) return nullptr;
    const T *first = T::of(*origin), *one = T::of(*step);
    auto moved = std::make_shared<T>(TimeKind::Duration);
    if (byRate->template data<uint8_t>()[0]) {
      if (!rate->is(ClassId::Double) || rate->numel() != 1 || !(rate->scalarDouble() > 0)) return nullptr;
      moved->resize({t->nrows, 1});
      for (size_t k = 0; k < moved->count(); ++k) moved->columns[0][k] = double(k) / rate->scalarDouble() * 1000;
    } else {
      if (!one || one->count() != 1 || one->kind == TimeKind::Datetime) return nullptr;
      moved = std::make_shared<T>(one->kind);
      moved->resize({t->nrows, 1});
      for (size_t c = 0; c < moved->columns.size(); ++c)
        for (size_t k = 0; k < moved->count(); ++k) moved->columns[c][k] = one->columns[c][0] * double(k);
    }
    if (!first || first->count() != 1 || !first->binary(syntax::Op::Add, *origin, Array::object(moved), times))
      return nullptr;
  }
  if (!T::of(times) || times.numel() != t->nrows) return nullptr;
  t->setTimes(times);
  if (dims && dims->is(ClassId::Cell) && dims->numel() == 2) t->timeName = dims->template data<Array>()[0].text();
  Array known = Array::structArray({1, 1}, {});
  const auto take = [&](const char* name, const Array* value) {
    if (!value || value->isEmpty()) return;
    known.mutableStruct().fields.push_back(name);
    known.mutableStruct().values.push_back(*value);
  };
  if (const Array* p = field(s, "arrayProps"))
    take("Description", field(*p, "Description")), take("UserData", field(*p, "UserData"));
  take("VariableDescriptions", field(s, "varDescriptions"));
  take("VariableUnits", field(s, "varUnits"));
  t->setProperties(known);
  return t;
}

// The object of a class for the properties in a file, or null for another class or a layout that is not known.
template <typename Config>
ObjectPtr restoredObject(const std::string& cls, const HandleObject::Parts& parts) {
  using T = TimeObject<Config>;
  const Array none;
  const auto part = [&](const char* name) -> const Array& {
    for (const auto& p : parts)
      if (p.first == name) return p.second;
    return none;
  };
  const auto flag = [&](const char* name) {
    const Array& a = part(name);
    return isArithmeticClass(a.classId()) && a.numel() == 1 && a.template elementAs<double>(0) != 0;
  };
  if (cls == "categorical") {
    auto t = std::make_shared<CategoricalObject<Config>>();
    const Array &names = part("categoryNames"), &codes = part("codes");
    if (parts.empty()) return t->dims = {0, 0}, t;  // only usual values: an empty array
    if (!Lib<Config>::isCellText(names) || !isIntegerClass(codes.classId())) return nullptr;
    t->names = Lib<Config>::cellStrings(names, "Category");
    t->dims = codes.dims();
    t->columns[0] = codes.template convertedTo<double>();
    for (double& x : t->columns[0]) {
      if (x < 0 || x > double(t->names.size())) return nullptr;
      if (x == 0) x = t->nan;
    }
    t->guarded = flag("isProtected"), t->ordinal = flag("isOrdinal");
    return t;
  }
  const bool time = cls == "datetime", calendar = cls == "calendarDuration";
  if (!time && !calendar && cls != "duration") return nullptr;
  std::shared_ptr<T> t = std::make_shared<T>(time       ? TimeKind::Datetime
                                             : calendar ? TimeKind::Calendar
                                                        : TimeKind::Duration);
  const auto has = [&](const char* name) {
    return std::any_of(parts.begin(), parts.end(), [&](const auto& p) { return p.first == name; });
  };
  const std::vector<const char*> columns = T::columnNames(t->kind);
  // Two layouts have no name in common. Files that Eigenkleid wrote before have the names of columnNames, always all of
  // them; the other one leaves out what has the usual value.
  if (!has(columns[0]))
    return restoredTime<Config>(*t, part("data"), part("millis"), part("components"), part("tz"), part("fmt"),
                                has("millis"))
               ? t
               : nullptr;
  for (size_t c = 0; c < columns.size(); ++c) {
    const Array& a = part(columns[c]);
    if (!a.is(ClassId::Double) || a.isComplex() || (c > 0 && a.dims() != t->dims)) return nullptr;
    t->dims = a.dims();
    t->columns[c] = a.full().template convertedTo<double>();
  }
  for (size_t k = 0; time && k < t->count(); ++k) {
    if (t->missing(k)) continue;
    if (!(t->columns[1][k] >= 0 && t->columns[1][k] < 1) || t->columns[0][k] != std::floor(t->columns[0][k]))
      return nullptr;
    t->set(k, dt::instant(t->columns[0][k], t->columns[1][k]));
  }
  if (calendar) return t;
  if (!Lib<Config>::isText(part("format"))) return nullptr;
  // Those files have a format also when none was given; it is then one of these two.
  const std::string format = part("format").text();
  if (!time || (format != "dd-MMM-yyyy" && format != "dd-MMM-yyyy HH:mm:ss")) t->setFormat(format);
  try {
    if (time) t->zone = T::zoneOf(part("timeZone"));
  } catch (const Error&) {
    return nullptr;  // as above
  }
  return t;
}

template <typename Config>
void Lib<Config>::registerCategorical(In& in) {
  using C = CategoricalObject<Config>;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };

  // The categories of values that are not texts: the values without repetition in order, and the place of each value.
  static const auto placesOf = [](In& in, const Array& x, const Array& set, bool hasSet, Array& distinct) {
    if (!isArithmeticClass(x.classId()) || x.is(ClassId::Char) || x.isComplex())
      raise("categorical: the values must be texts, real numbers or logical", "Eigenkleid:categorical:badInput");
    const Array values = x.full();
    if (hasSet) {
      distinct = set.full();
      if (in.callLibrary("unique", {distinct}, 1).at(0).numel() != distinct.numel())
        raise("categorical: a value is in the set more than one time", "Eigenkleid:categorical:repeatedValue");
    } else {
      Subscript all;
      all.all = true;
      const Array column = X::index(values, {all});
      const Array u = in.callLibrary("unique", {column}, 1).at(0);
      distinct = u;
      if (isFloatClass(u.classId())) {  // NaN has no category
        std::vector<double> v = u.template convertedTo<double>();
        v.erase(std::remove_if(v.begin(), v.end(), [](double y) { return std::isnan(y); }), v.end());
        const Eigen::Index n = Eigen::Index(v.size());
        distinct = Array::make(ClassId::Double, {n, 1}, std::move(v));
      }
    }
    std::vector<double> at = in.callLibrary("ismember", {values, distinct}, 2).at(1).template convertedTo<double>();
    for (double& y : at) y = y == 0 ? C::nan : y - Config::indexBase + 1;
    return at;
  };
  static const auto nameOf = [](const Array& v, Eigen::Index k) -> std::string {
    if (v.is(ClassId::Logical)) return v.template elementAs<double>(k) != 0 ? "true" : "false";
    char buf[40];
    if (v.is(ClassId::UInt64))
      std::snprintf(buf, sizeof buf, "%llu", static_cast<unsigned long long>(v.template data<uint64_t>()[size_t(k)]));
    else if (v.is(ClassId::Int64))
      std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(v.template data<int64_t>()[size_t(k)]));
    else
      std::snprintf(buf, sizeof buf, isIntegerClass(v.classId()) ? "%.0f" : "%.5g", v.template elementAs<double>(k));
    return buf;
  };
  static const auto make = [](In& in, const Values& a, const char* who) {
    const bool hasSet = a.size() > 1 && a[1].numel() > 0, hasNames = a.size() > 2;
    auto t = std::make_shared<C>();
    std::vector<std::string> names;
    if (const C* c = C::of(a[0]); c && !hasSet) {
      *t = *c;
      names = c->names;
    } else if (c || C::isTexts(a[0]) || (a[0].is(ClassId::Cell) && a[0].isEmpty())) {
      Dims ignored;
      std::vector<std::string> v;
      if (c)
        c->texts(v), t->dims = c->dims;
      else
        v = C::textsOf(a[0], t->dims);
      if (hasSet) {
        if (const C* s = C::of(a[1]))
          s->texts(names);
        else if (C::isTexts(a[1]))
          names = C::textsOf(a[1], ignored);
        else
          raise(std::string(who) + ": the set of values must have texts, as the values",
                "Eigenkleid:categorical:badInput");
        if (std::set<std::string>(names.begin(), names.end()).size() != names.size())
          raise(std::string(who) + ": a value is in the set more than one time",
                "Eigenkleid:categorical:repeatedValue");
      } else {
        const std::set<std::string> all(v.begin(), v.end());
        std::copy_if(all.begin(), all.end(), std::back_inserter(names),
                     [](const std::string& s) { return !s.empty() && s != C::undefinedText; });
      }
      const auto at = C::places(names);
      for (const std::string& s : v) t->columns[0].push_back(at.count(s) ? at.at(s) : C::nan);
    } else {
      Array distinct;
      t->columns[0] = placesOf(in, a[0], hasSet ? a[1] : Array(), hasSet, distinct);
      t->dims = a[0].dims();
      for (Eigen::Index k = 0; k < distinct.numel(); ++k) names.push_back(nameOf(distinct, k));
    }
    if (hasNames) {
      Dims ignored;
      const std::vector<std::string> given = C::textsOf(a[2], ignored);
      if (given.size() != names.size())
        raise(std::string(who) + ": the numbers of values and names must match", "Eigenkleid:categorical:sizeMismatch");
      names = given;
    }
    // Values with the same name are in one category.
    std::vector<double> to;
    std::unordered_map<std::string, double> at;
    t->names.clear();
    for (const std::string& n : names) {
      const auto it = at.emplace(n, double(t->names.size()) + 1);
      if (it.second) t->names.push_back(n);
      to.push_back(it.first->second);
    }
    for (double& x : t->columns[0])
      if (!std::isnan(x)) x = to[size_t(x) - 1];
    return t;
  };

  // categorical(values, set, names, 'Ordinal', true, 'Protected', true)
  def("categorical", [](In& in, Values& a, int) {
    size_t n = 0;
    const auto option = [&](size_t k) {
      const std::string s = isText(a[k]) ? lower(a[k].text()) : "";
      return (a.size() - k) % 2 == 0 && (s == "ordinal" || s == "protected");
    };
    while (n < a.size() && !(n > 0 && option(n))) ++n;
    if (n < 1 || n > 3)
      raise("categorical: values, a set of values and names are needed", "Eigenkleid:categorical:badInput");
    const auto t = make(in, Values(a.begin(), a.begin() + std::ptrdiff_t(n)), "categorical");
    for (size_t k = n; k < a.size(); k += 2) {
      if (!option(k)) raise("categorical: unknown option", "Eigenkleid:categorical:badOption");
      (lower(a[k].text()) == "ordinal" ? t->ordinal : t->guarded) = num(a[k + 1], "Option") != 0;
    }
    return one(Array::object(t));
  });
  // ordinal(values, names, set, edges): the older form; with edges the numbers go to intervals, the last one closed.
  def("ordinal", [](In& in, Values& a, int) {
    nargs(a, 1, 4);
    std::shared_ptr<C> t;
    if (a.size() == 4) {
      const Array& e = a[3];
      if (!isArithmeticClass(a[0].classId()) || !isArithmeticClass(e.classId()) || e.numel() < 2)
        raise("ordinal: the values and the edges must be numbers", "Eigenkleid:ordinal:badInput");
      const Eigen::Index m = e.numel() - 1;
      t = std::make_shared<C>();
      t->dims = a[0].dims();
      t->columns[0].assign(size_t(a[0].numel()), C::nan);
      for (Eigen::Index k = 0; k <= m; ++k) {
        const Array edge = X::gather(e, std::vector<Eigen::Index>{k}, {1, 1});
        const Array in = O::binary(k < m ? syntax::Op::Ge : syntax::Op::Gt, a[0], edge);
        const auto& yes = in.template data<uint8_t>();
        for (size_t j = 0; j < yes.size(); ++j)
          if (yes[j]) t->columns[0][j] = k < m ? double(k) + 1 : C::nan;
      }
      Dims ignored;
      t->names = C::textsOf(a[1], ignored);
      if (Eigen::Index(t->names.size()) != m)
        raise("ordinal: the numbers of intervals and names must match", "Eigenkleid:ordinal:sizeMismatch");
    } else {
      Values b{a[0]};
      if (a.size() > 1) b.push_back(a.size() > 2 ? a[2] : Array());
      if (a.size() > 1 && a[1].numel() > 0) b.push_back(a[1]);
      t = make(in, b, "ordinal");
    }
    t->ordinal = true;
    return one(Array::object(t));
  });
  static const auto given = [](const Values& a, const char* who) -> const C& {
    nargs(a, 1, 1);
    if (!C::of(a[0]))
      raise(std::string(who) + ": the input must be a categorical array",
            std::string("Eigenkleid:") + who + ":badInput");
    return *C::of(a[0]);
  };
  def("iscategorical", [](In&, Values& a, int) { return nargs(a, 1, 1), one(boolean(C::of(a[0]) != nullptr)); });
  def("isordinal", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(C::of(a[0]) && C::of(a[0])->ordinal));
  });
  def("categories", [](In&, Values& a, int) { return one(given(a, "categories").categories()); });
  def("countcats", [](In&, Values& a, int) { return one(given(a, "countcats").counts()); });
  def("isundefined", [](In&, Values& a, int) { return one(given(a, "isundefined").missingMask()); });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryCategorical_H
