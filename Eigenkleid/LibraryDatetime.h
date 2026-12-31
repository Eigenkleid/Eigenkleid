// Eigenkleid: the classes datetime, duration and calendarDuration and their functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryDatetime_H
#define Eigenkleid_LibraryDatetime_H

#include "ArrayObject.h"
#include "DateTime.h"

namespace Eigenkleid {
namespace internal {

enum class TimeKind { Datetime, Duration, Calendar };

// An array of one of the three classes: one object holds all elements, because the format and the time zone belong to
// the array. A value class. The columns are
//   datetime: whole seconds since 1970 and the rest of a second (dt::Instant), in UTC when there is a time zone and
//             else as the clock shows it;
//   duration: milliseconds;
//   calendarDuration: months, days and milliseconds.
template <typename Config>
struct TimeObject : ArrayObject<Config> {
  using Parent = ArrayObject<Config>;
  using Parent::columns;
  using Parent::count;
  using Parent::dims;
  using Parent::isPlainNumber;
  using Parent::missing;
  using Parent::paired;
  using typename Parent::Base;
  using typename Parent::Index;
  using typename Parent::L;
  using typename Parent::O;
  using typename Parent::Op;
  using typename Parent::X;
  using Ptr = HandleObject::Ptr;
  using Caller = HandleObject::Caller;
  using Self = std::shared_ptr<TimeObject>;

  TimeKind kind;
  std::string format;  // empty in a datetime without a given format
  dt::Zone::Ptr zone;

  explicit TimeObject(TimeKind k) : Parent(k == TimeKind::Datetime ? 2 : k == TimeKind::Duration ? 1 : 3), kind(k) {
    if (k == TimeKind::Duration) format = "hh:mm:ss";
  }

  static const TimeObject* of(const Array& a) {
    return a.is(ClassId::Object) && a.data<ObjectPtr>().size() == 1
               ? dynamic_cast<const TimeObject*>(a.data<ObjectPtr>()[0].get())
               : nullptr;
  }
  static const TimeObject* of(const Array& a, TimeKind k) {
    const TimeObject* t = of(a);
    return t && t->kind == k ? t : nullptr;
  }
  // An array of missing times or of zero durations, with the format and the zone of this one.
  Self fresh(Dims d) const {
    auto t = std::make_shared<TimeObject>(kind);
    t->format = format, t->zone = zone;
    t->resize(std::move(d));
    return t;
  }
  Base like(Dims d) const override { return fresh(std::move(d)); }
  Base copied() const override { return std::make_shared<TimeObject>(*this); }
  void prepare(const std::vector<Array>& in) override {
    for (const Array& a : in)
      if (const TimeObject* t = of(a, kind); t && !zone) zone = t->zone;
  }
  void resize(Dims d) {
    dims = normalized(std::move(d));
    const size_t n = size_t(numelOf(dims));
    for (auto& c : columns) c.assign(n, 0.0);
    if (kind == TimeKind::Datetime) columns[0].assign(n, dt::nan);
  }
  static Self durations(Dims d, std::vector<double> ms, const std::string& format = "hh:mm:ss") {
    auto t = std::make_shared<TimeObject>(TimeKind::Duration);
    t->dims = normalized(std::move(d));
    t->columns[0] = std::move(ms);
    t->format = format;
    return t;
  }

  dt::Instant at(size_t k) const { return {columns[0][k], columns[1][k]}; }
  void set(size_t k, const dt::Instant& t) { columns[0][k] = t.s, columns[1][k] = t.f; }
  dt::Instant local(size_t k) const { return zone ? zone->toLocal(at(k)) : at(k); }
  // ---- the object ----

  std::string className() const override {
    return kind == TimeKind::Datetime ? "datetime" : kind == TimeKind::Duration ? "duration" : "calendarDuration";
  }
  std::vector<std::string> properties() const override {
    if (kind == TimeKind::Calendar) return {};
    if (kind == TimeKind::Duration) return {"Format"};
    return {"Format", "TimeZone", "Year", "Month", "Day", "Hour", "Minute", "Second"};
  }
  bool property(const std::string& name, Array& out) const override {
    if (kind != TimeKind::Calendar && name == "Format") return out = Array::charRow(shownFormat()), true;
    if (kind != TimeKind::Datetime) return false;
    if (name == "TimeZone") return out = Array::charRow(zone ? zone->name() : ""), true;
    static const char* const parts[] = {"Year", "Month", "Day", "Hour", "Minute", "Second"};
    for (int k = 0; k < 6; ++k)
      if (name == parts[k]) return out = part(k), true;
    return false;
  }
  // Year, month, day, hour, minute or second.
  Array part(int which) const {
    std::vector<double> v(count(), dt::nan);
    for (size_t k = 0; k < v.size(); ++k) {
      const dt::Instant t = local(k);
      if (t.missing()) continue;
      const dt::Parts p = dt::partsOf(t);
      const double all[] = {p.year,         double(p.month),  double(p.day),
                            double(p.hour), double(p.minute), p.second + p.fraction};
      v[k] = all[which];
    }
    return Array::make(ClassId::Double, dims, std::move(v));
  }
  Ptr withProperty(const std::string& name, const Array& v) const override {
    auto t = std::make_shared<TimeObject>(*this);
    if (name == "Format" && kind != TimeKind::Calendar)
      t->setFormat(L::text(v, "Format"));
    else if (name == "TimeZone" && kind == TimeKind::Datetime)
      t->setZone(zoneOf(v));
    else
      raise("The property '" + name + "' of a " + className() + " cannot be set",
            "Eigenkleid:" + className() + ":property");
    return t;
  }
  void setFormat(const std::string& s) {
    const bool good = kind == TimeKind::Datetime ? !s.empty() && dt::DateFormat().set(s) : dt::durationDigits(s) >= 0;
    if (!good) raise(className() + ": unknown format '" + s + "'", "Eigenkleid:" + className() + ":badFormat");
    format = s;
  }
  static dt::Zone::Ptr zoneOf(const Array& v) {
    const std::string name = L::text(v, "TimeZone");
    if (name.empty()) return nullptr;
    dt::Zone::Files files = nullptr;
    if constexpr (Config::files) files = &dt::readZoneFile;
    const dt::Zone::Ptr z = dt::Zone::find(name, files);
    if (!z)
      raise("datetime: unknown time zone '" + name +
                "'; it can be UTC, an offset such as +05:30, or a name in the zone " + "files of the system",
            "Eigenkleid:datetime:unknownTimeZone");
    return z;
  }
  // The clock readings stay when a zone is given to times without one or taken away, and change from zone to zone.
  void setZone(const dt::Zone::Ptr& z) {
    if (!zone || !z)
      for (size_t k = 0; k < count(); ++k) set(k, z ? z->toUtc(at(k)) : local(k));
    zone = z;
  }

  bool texts(std::vector<std::string>& out) const override { return out = texts(shownFormat()), true; }
  std::vector<std::string> texts(const std::string& form) const {
    std::vector<std::string> v(count());
    dt::DateFormat f;
    if (kind == TimeKind::Datetime) f.set(form);
    for (size_t k = 0; k < v.size(); ++k) {
      if (kind == TimeKind::Datetime)
        v[k] = f.write(local(k), zone && !missing(k) ? &zone->at(columns[0][k]) : nullptr);
      else if (kind == TimeKind::Duration)
        v[k] = dt::durationText(columns[0][k], form);
      else
        v[k] = dt::calendarText(columns[0][k], columns[1][k], columns[2][k]);
    }
    return v;
  }

  bool compared(Array& out) const override {
    std::vector<Array> v;
    for (const auto& c : columns) v.push_back(Array::make(ClassId::Double, dims, c));
    v.push_back(Array::logical(zone != nullptr));
    out = Array::cellRow(std::move(v));
    return true;
  }
  static std::vector<const char*> columnNames(TimeKind k) {
    if (k == TimeKind::Datetime) return {"seconds", "fraction"};
    if (k == TimeKind::Duration) return {"milliseconds"};
    return {"months", "days", "milliseconds"};
  }
  // Without a given format, a datetime shows the time of day in all elements when one of them has one.
  std::string shownFormat() const {
    if (kind != TimeKind::Datetime || !format.empty()) return format;
    for (size_t k = 0; k < count(); ++k)
      if (!missing(k)) {
        const dt::Instant t = local(k);
        if (t.f != 0 || t.s != 86400 * std::floor(t.s / 86400)) return "dd-MMM-yyyy HH:mm:ss";
      }
    return "dd-MMM-yyyy";
  }
  // The layout is the one of the test files of matio (foreverallama, BSD-3): milliseconds since 1970, with the rest
  // that a double cannot hold as an imaginary part. A time zone and a given format follow.
  bool saved(HandleObject::Parts& out) const override {
    out.clear();
    const auto numbers = [&](const std::vector<double>& v) { return Array::make(ClassId::Double, dims, v); };
    if (kind == TimeKind::Duration) {
      out = {{"millis", numbers(columns[0])}, {"fmt", Array::charRow(format)}};
      return true;
    }
    if (kind == TimeKind::Calendar) {
      Array s = Array::structArray({1, 1}, {"months", "days", "millis"});
      s.mutableStruct().values = {numbers(columns[0]), numbers(columns[1]), numbers(columns[2])};
      out = {{"components", s}};
      return true;
    }
    std::vector<std::complex<double>> v(count());
    for (size_t k = 0; k < v.size(); ++k) {
      if (missing(k)) {
        v[k] = dt::nan;
        continue;
      }
      // The sum of a = 1000 s, which is exact, and p + e = 1000 f as a double and its rounding error.
      const double a = columns[0][k] * 1000, p = columns[1][k] * 1000, e = std::fma(columns[1][k], 1000.0, -p);
      const double x = a + p, y = x - a;
      v[k] = {x, (a - (x - y)) + (p - y) + e};
    }
    Array data = Array::make(ClassId::Double, dims, std::move(v), true);
    data.narrowComplex();
    out.emplace_back("data", data);
    if (zone) out.emplace_back("tz", Array::charRow(zone->name()));
    if (!format.empty()) out.emplace_back("fmt", Array::charRow(format));
    return true;
  }

  // Another value as an array of this class, for one array with this one.
  Base converted(const Array& a) const override {
    if (const TimeObject* t = of(a, kind)) {
      auto r = std::make_shared<TimeObject>(*t);
      if (!zone != !t->zone) {
        for (size_t k = 0; k < t->count(); ++k)
          if (!t->missing(k))
            raise("Times with and without a time zone cannot be mixed", "Eigenkleid:datetime:mixedTimeZones");
        r->zone = zone;
      }
      return r;
    }
    if (kind == TimeKind::Duration && isPlainNumber(a)) return durations(a.dims(), daysToMs(a), format);
    raise("A " + a.className() + " cannot be an element of a " + className() + " array",
          "Eigenkleid:" + className() + ":mixedClasses");
  }
  // ---- operators ----

  static std::vector<double> daysToMs(const Array& a) {
    std::vector<double> v = a.full().template convertedTo<double>();
    for (double& x : v) x *= dt::dayMs;
    return v;
  }

  bool unary(Op op, const Array& a, Array& out) const override {
    if (Parent::unary(op, a, out)) return true;
    if (kind == TimeKind::Datetime || (op != Op::Minus && op != Op::Plus)) return false;
    auto t = std::make_shared<TimeObject>(*this);
    if (op == Op::Minus)
      for (auto& c : t->columns)
        for (double& x : c) x = x == 0 ? 0 : -x;
    out = Array::object(t);
    return true;
  }

  bool binary(Op op, const Array& a, const Array& b, Array& out) const override {
    const char* name = syntax::opName(op);
    const TimeObject *p = of(a), *q = of(b);
    const bool compares = op == Op::Eq || op == Op::Ne || op == Op::Lt || op == Op::Le || op == Op::Gt || op == Op::Ge;
    const bool adds = op == Op::Add || op == Op::Sub;
    // A number counts days beside a time or a duration.
    Self days;
    const auto daysOf = [&](const Array& x) { return days = durations(x.dims(), daysToMs(x)); };
    if ((compares || adds) && p && !q && p->kind != TimeKind::Calendar && isPlainNumber(b) &&
        !(compares && p->kind == TimeKind::Datetime))
      q = daysOf(b).get();
    else if ((compares || op == Op::Add) && q && !p && q->kind != TimeKind::Calendar && isPlainNumber(a) &&
             !(compares && q->kind == TimeKind::Datetime))
      p = daysOf(a).get();
    if (p && q && compares && compare(op, *p, *q, name, out)) return true;
    if (p && q && adds && add(op, *p, *q, name, out)) return true;
    if (scale(op, a, b, p, q, name, out)) return true;
    raise(std::string("Operator '") + name + "' is not defined for values of class " + a.className() + " and " +
              b.className(),
          "Eigenkleid:UndefinedFunction");
  }

  static bool compare(Op op, const TimeObject& p, const TimeObject& q, const char* name, Array& out) {
    if (p.kind != q.kind || (p.kind == TimeKind::Calendar && op != Op::Eq && op != Op::Ne)) return false;
    if (!p.zone != !q.zone)
      raise("Times with and without a time zone cannot be compared", "Eigenkleid:datetime:mixedTimeZones");
    std::vector<uint8_t> r;
    const Dims d = paired(
        p.dims, q.dims, name, [&](const Dims& s) { r.resize(size_t(numelOf(s))); },
        [&](size_t i, size_t j, size_t k) {
          if (p.missing(i) || q.missing(j)) return void(r[k] = op == Op::Ne);
          int c = 0;
          for (size_t m = 0; m < p.columns.size() && !c; ++m)
            c = (p.columns[m][i] > q.columns[m][j]) - (p.columns[m][i] < q.columns[m][j]);
          r[k] = op == Op::Eq   ? c == 0
                 : op == Op::Ne ? c != 0
                 : op == Op::Lt ? c < 0
                 : op == Op::Le ? c <= 0
                 : op == Op::Gt ? c > 0
                                : c >= 0;
        });
    out = Array::make(ClassId::Logical, d, std::move(r));
    return true;
  }

  static bool add(Op op, const TimeObject& p, const TimeObject& q, const char* name, Array& out) {
    const double sign = op == Op::Sub ? -1 : 1;
    const bool pt = p.kind == TimeKind::Datetime, qt = q.kind == TimeKind::Datetime;
    Self r;
    if (pt && qt) {
      if (op == Op::Add) return false;
      if (!p.zone != !q.zone)
        raise("Times with and without a time zone cannot be subtracted", "Eigenkleid:datetime:mixedTimeZones");
      r = std::make_shared<TimeObject>(TimeKind::Duration);
      paired(
          p.dims, q.dims, name, [&](const Dims& d) { r->resize(d); },
          [&](size_t i, size_t j, size_t k) { r->columns[0][k] = dt::msBetween(p.at(i), q.at(j)); });
    } else if (pt || qt) {
      if (!pt && op == Op::Sub) return false;
      const TimeObject &t = pt ? p : q, &e = pt ? q : p;
      paired(
          p.dims, q.dims, name, [&](const Dims& d) { r = t.fresh(d); },
          [&](size_t i, size_t j, size_t k) { r->set(k, t.moved(pt ? i : j, e, pt ? j : i, sign)); });
    } else {
      const bool calendar = p.kind == TimeKind::Calendar || q.kind == TimeKind::Calendar;
      r = std::make_shared<TimeObject>(calendar ? TimeKind::Calendar : TimeKind::Duration);
      if (!calendar) r->format = p.format;
      paired(
          p.dims, q.dims, name, [&](const Dims& d) { r->resize(d); },
          [&](size_t i, size_t j, size_t k) {
            // The milliseconds are the last column of both classes.
            for (size_t m = 0; m < r->columns.size(); ++m) {
              const auto value = [&](const TimeObject& t, size_t at) {
                const size_t skip = r->columns.size() - t.columns.size();
                return m < skip ? 0 : t.columns[m - skip][at];
              };
              r->columns[m][k] = value(p, i) + sign * value(q, j);
            }
          });
    }
    out = Array::object(r);
    return true;
  }
  // Element k plus or minus element j of a duration or a calendarDuration: months and days go by the calendar of the
  // zone, and the rest is elapsed time.
  dt::Instant moved(size_t k, const TimeObject& e, size_t j, double sign) const {
    if (e.kind == TimeKind::Duration) return missing(k) ? at(k) : dt::shifted(at(k), sign * e.columns[0][j]);
    if (missing(k) || e.missing(j)) return dt::Instant();
    dt::Instant t = at(k);
    if (e.columns[0][j] != 0 || e.columns[1][j] != 0) {
      t = dt::addMonths(local(k), sign * e.columns[0][j]);
      t = dt::instant(t.s + sign * e.columns[1][j] * dt::daySeconds, t.f);
      if (zone) t = zone->toUtc(t);
    }
    return dt::shifted(t, sign * e.columns[2][j]);
  }

  // A duration times or divided by a number, and the ratio of two durations.
  static bool scale(Op op, const Array& a, const Array& b, const TimeObject* p, const TimeObject* q, const char* name,
                    Array& out) {
    const bool times = op == Op::Mul || op == Op::EMul, over = op == Op::Div || op == Op::EDiv;
    if ((!times && !over) || (p && p->kind != TimeKind::Duration) || (q && q->kind != TimeKind::Duration)) return false;
    if ((times && p && q) || (over && !p) || (!p && !isPlainNumber(a)) || (!q && !isPlainNumber(b))) return false;
    // The matrix operators are those of the elements when one operand is a scalar.
    if ((op == Op::Mul && a.numel() != 1 && b.numel() != 1) || (op == Op::Div && b.numel() != 1))
      raise(std::string("Operator '") + name + "' needs a scalar beside a duration; use the operator for elements",
            "Eigenkleid:duration:matrixOperator");
    const auto values = [](const Array& x, const TimeObject* t) {
      return t ? t->columns[0] : x.full().template convertedTo<double>();
    };
    Dims d;
    std::vector<double> r = broadcast<double>(values(a, p), a.dims(), values(b, q), b.dims(), d, name,
                                              [times](double x, double y) { return times ? x * y : x / y; });
    out = p && q ? Array::make(ClassId::Double, d, std::move(r))
                 : Array::object(durations(d, std::move(r), p ? p->format : q->format));
    return true;
  }

  // ---- functions of the library ----

  bool call(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
            std::vector<Array>& out) const override {
    static const std::set<std::string> sums = {"sum", "mean", "median", "cumsum", "abs"};
    if (Parent::call(name, args, nargout, library, out)) return true;
    const bool alone = this->alone(args);
    if (alone && (name == "char" || name == "string" || name == "cellstr")) return convertToText(name, args, out);
    if (kind == TimeKind::Calendar) return false;
    if (Parent::isOrder(name)) return Parent::ordered(name, args, nargout, library, out);
    if (name == "colon") return range(args, library, out);
    if (!alone) return false;
    if (name == "isnan" && kind == TimeKind::Duration) return out = {this->missingMask()}, true;
    const bool time = kind == TimeKind::Datetime;
    if (name == "diff" || (time ? name == "mean" || name == "median" : sums.count(name) > 0)) {
      // Times count from the first one that exists.
      size_t k = 0;
      while (time && k < count() && missing(k)) ++k;
      const dt::Instant origin = time && k < count() ? at(k) : dt::Instant();
      args[0] = Array::make(ClassId::Double, dims, millisecondsFrom(origin));
      out = library(name, args, nargout);
      if (out.empty()) return true;
      const std::vector<double> ms = out[0].template convertedTo<double>();
      if (!time || name == "diff") {
        out[0] = Array::object(durations(out[0].dims(), ms, time ? "hh:mm:ss" : format));
      } else {
        Self t = fresh(out[0].dims());
        for (size_t j = 0; j < ms.size(); ++j) t->set(j, dt::shifted(origin, ms[j]));
        out[0] = Array::object(t);
      }
      return true;
    }
    if (!time) return false;
    if (name == "datenum") {
      L::nargs(args, 1, 1);
      out = {dayNumbers()};
      return true;
    }
    if (name == "datevec" || name == "datestr" || name == "weekday" || name == "calendar") {
      if (name == "weekday" || name == "calendar") {
        args[0] = dayNumbers();
      } else {
        std::vector<double> v;
        for (int k = 0; k < 6; ++k) {
          const std::vector<double> x = part(k).template convertedTo<double>();
          v.insert(v.end(), x.begin(), x.end());
        }
        args[0] = Array::make(ClassId::Double, {Index(count()), 6}, std::move(v));
        if (name == "datevec") {
          L::nargs(args, 1, 1);
          if (nargout < 2) return out = {args[0]}, true;
          for (int k = 0; k < 6; ++k) out.push_back(part(k));
          return true;
        }
      }
      out = library(name, args, nargout);
      return true;
    }
    return false;
  }

  std::vector<double> millisecondsFrom(const dt::Instant& origin) const {
    if (kind == TimeKind::Duration) return columns[0];
    std::vector<double> v(count());
    for (size_t k = 0; k < v.size(); ++k) v[k] = dt::msBetween(at(k), origin);
    return v;
  }
  Array dayNumbers() const {
    std::vector<double> v(count());
    for (size_t k = 0; k < v.size(); ++k) {
      const dt::Instant t = local(k);
      const double day = std::floor(t.s / dt::daySeconds);
      v[k] = day + dt::epochDay + (t.s - day * dt::daySeconds + t.f) / dt::daySeconds;
    }
    return Array::make(ClassId::Double, dims, std::move(v));
  }

  bool convertToText(const std::string& name, const std::vector<Array>& args, std::vector<Array>& out) const {
    L::nargs(args, 1, 2);
    std::string form = shownFormat();
    if (args.size() > 1) {
      TimeObject t(kind);
      if (kind == TimeKind::Calendar) return false;
      t.setFormat(L::text(args[1], "Format"));
      form = t.format;
    }
    std::vector<std::string> v = texts(form);
    if (name == "char")
      out = {v.size() == 1 ? Array::charRow(v[0]) : L::charRows(v)};
    else if (name == "string")
      out = {Array::make(ClassId::String, dims, std::move(v))};
    else
      out = {L::cellOfStrings(v, dims)};
    return true;
  }

  // start:step:stop with a step that is a duration or a number of days.
  bool range(const std::vector<Array>& args, const Caller& library, std::vector<Array>& out) const {
    if (args.size() < 2 || args.size() > 3) return false;
    for (const Array& a : args)
      if (a.numel() != 1) raise("The start, step and stop of a range must be scalars", "Eigenkleid:colon:notScalar");
    const TimeObject *a = of(args[0]), *b = of(args.back());
    if (!a || !b || a->kind != b->kind || a->kind == TimeKind::Calendar || !a->zone != !b->zone) return false;
    double step = dt::dayMs;
    if (args.size() == 3) {
      const TimeObject* s = of(args[1], TimeKind::Duration);
      if (!s && !isPlainNumber(args[1])) return false;
      step = s ? s->columns[0][0] : daysToMs(args[1])[0];
    }
    const bool time = a->kind == TimeKind::Datetime;
    const double start = time ? 0 : a->columns[0][0];
    const double stop = time ? dt::msBetween(b->at(0), a->at(0)) : b->columns[0][0];
    const Array r = library("colon", {Array::scalar(start), Array::scalar(step), Array::scalar(stop)}, 1).at(0);
    const std::vector<double> ms = r.convertedTo<double>();
    if (!time) return out = {Array::object(durations(r.dims(), ms, a->format))}, true;
    Self t = a->fresh(r.dims());
    for (size_t k = 0; k < ms.size(); ++k) t->set(k, dt::shifted(a->at(0), ms[k]));
    out = {Array::object(t)};
    return true;
  }
};

template <typename Config>
void Lib<Config>::registerDatetime(In& in) {
  using T = TimeObject<Config>;
  using Self = typename T::Self;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };

  static const auto realNumbers = [](const Array& a, const char* who) {
    if (!T::isPlainNumber(a))
      raise(std::string(who) + ": the inputs must be real numbers", std::string("Eigenkleid:") + who + ":badInput");
    return a.full().template convertedTo<double>();
  };
  // Calls f with the values of the inputs for each element; the inputs have one size or are scalars. One matrix gives
  // one element for each row.
  static const auto eachElement = [](const Values& a, size_t n, const char* who, auto start, auto f) {
    std::vector<std::vector<double>> x;
    Dims d{1, 1};
    bool scalar = true;
    std::vector<double> v(std::max(n, n == 1 ? size_t(a[0].cols()) : 0));
    if (n == 1) {
      const std::vector<double> m = realNumbers(a[0], who);
      const size_t rows = size_t(a[0].rows());
      start(Dims{a[0].rows(), 1});
      for (size_t k = 0; k < rows; ++k) {
        for (size_t j = 0; j < size_t(a[0].cols()); ++j) v[j] = m[k + j * rows];
        f(k, v);
      }
      return;
    }
    for (size_t j = 0; j < n; ++j) {
      x.push_back(realNumbers(a[j], who));
      if (a[j].numel() == 1) continue;
      if (!scalar && d != a[j].dims())
        raise(std::string(who) + ": the inputs must have the same size or be scalars",
              std::string("Eigenkleid:") + who + ":sizeMismatch");
      scalar = false;
      d = a[j].dims();
    }
    start(d);
    for (size_t k = 0; k < size_t(numelOf(d)); ++k) {
      for (size_t j = 0; j < n; ++j) v[j] = x[j].size() == 1 ? x[j][0] : x[j][k];
      f(k, v);
    }
  };
  static const auto requireInteger = [](double x, const char* who) {
    if (std::isfinite(x) && x != std::floor(x))
      raise(std::string(who) + ": only the last of the inputs can have a fraction",
            std::string("Eigenkleid:") + who + ":notInteger");
  };

  // Reads a text with the given format, or with the first of the known ones that fits.
  static const auto readDate = [](const std::string& s, const std::vector<dt::DateFormat>& formats,
                                  const dt::Zone::Ptr& zone) {
    if (s.empty() || lower(s) == "nat") return dt::Instant();
    dt::DateFormat::Reading r;
    for (const dt::DateFormat& f : formats) {
      if (!f.read(s, r)) continue;
      // An offset in the text decides on the time; without a zone the result is the clock reading in UTC.
      if (r.hasOffset) return dt::Instant{r.local.s - r.offset, r.local.f};
      return zone ? zone->toUtc(r.local) : r.local;
    }
    raise("datetime: the text '" + s + "' is not a date in " +
              (formats.size() == 1 ? "the format of the input" : "a known form"),
          "Eigenkleid:datetime:badDate");
  };
  static const auto knownFormats = [] {
    std::vector<dt::DateFormat> v;
    const auto add = [&](const std::string& s) {
      v.emplace_back();
      v.back().set(s);
    };
    for (const std::string d : {"dd-MMM-yyyy", "yyyy-MM-dd", "yyyy/MM/dd", "MM/dd/yyyy"})
      for (const char* t : {"", " HH:mm:ss", " HH:mm:ss.SSS", " HH:mm"}) add(d + t);
    for (const char* t : {"HH:mm:ss", "HH:mm:ss.SSS", "HH:mm"})
      for (const char* z : {"", "XXX"}) add(std::string("yyyy-MM-dd'T'") + t + z);
    return v;
  };

  // datetime(), datetime(text), datetime(y, m, d, h, mi, s, ms), datetime(matrix), datetime(number, 'ConvertFrom',
  // kind)
  def("datetime", [](In&, Values& a, int) {
    static const std::set<std::string> options = {"format", "inputformat", "convertfrom", "timezone"};
    size_t n = 0;
    while (n < a.size() && !((a.size() - n) % 2 == 0 && isText(a[n]) && options.count(lower(a[n].text())))) ++n;
    std::map<std::string, Array> given;
    for (size_t k = n; k < a.size(); k += 2) {
      const std::string name = isText(a[k]) ? lower(a[k].text()) : "";
      if (!options.count(name)) raise("datetime: unknown option", "Eigenkleid:datetime:badOption");
      given[name] = a[k + 1];
    }
    const auto has = [&](const char* o) { return given.count(o) > 0; };
    auto t = std::make_shared<T>(TimeKind::Datetime);
    if (has("timezone")) t->zone = T::zoneOf(given["timezone"]);
    const auto put = [&](size_t k, const dt::Instant& x) { t->set(k, t->zone ? t->zone->toUtc(x) : x); };
    if (has("inputformat") && (n != 1 || T::of(a[0]) || isArithmeticClass(a[0].classId()) == !a[0].is(ClassId::Char)))
      raise("datetime: InputFormat is for dates in texts", "Eigenkleid:datetime:badOption");
    if (has("convertfrom")) {
      if (n != 1) raise("datetime: ConvertFrom needs one array of numbers", "Eigenkleid:datetime:badInput");
      const std::string from = lower(text(given["convertfrom"], "ConvertFrom"));
      const std::vector<double> x = realNumbers(a[0], "datetime");
      t->resize(a[0].dims());
      for (size_t k = 0; k < x.size(); ++k) {
        if (from == "posixtime")  // always UTC
          t->set(k, dt::instant(0, x[k]));
        else if (from == "datenum")
          put(k, dt::ofDayNumber(x[k]));
        else
          raise("datetime: ConvertFrom can be posixtime or datenum, not '" + from + "'",
                "Eigenkleid:datetime:badOption");
      }
    } else if (n == 0 || (n == 1 && isText(a[0]) && lower(a[0].text()) == "now")) {
      t->resize({1, 1});
      t->set(0, dt::now(!t->zone));
    } else if (n == 1 && T::of(a[0], TimeKind::Datetime)) {
      const dt::Zone::Ptr zone = t->zone;
      *t = *T::of(a[0]);
      if (has("timezone")) t->setZone(zone);
    } else if (n == 1 && isText(a[0]) && a[0].text().size() > 4 &&
               std::set<std::string>{"today", "yesterday", "tomorrow"}.count(lower(a[0].text()))) {
      const std::string day = lower(a[0].text());
      dt::Instant x = dt::now(!t->zone);
      if (t->zone) x = t->zone->toLocal(x);
      x = {dt::daySeconds * (std::floor(x.s / dt::daySeconds) + (day == "tomorrow") - (day == "yesterday")), 0};
      t->resize({1, 1});
      put(0, x);
    } else if (n == 1 && (a[0].is(ClassId::Char) || a[0].is(ClassId::String) || a[0].is(ClassId::Cell))) {
      std::vector<dt::DateFormat> formats(1);
      if (!has("inputformat"))
        formats = knownFormats();
      else if (!formats[0].set(text(given["inputformat"], "InputFormat")))
        raise("datetime: unknown format '" + given["inputformat"].text() + "'", "Eigenkleid:datetime:badFormat");
      const std::vector<std::string> s = a[0].numel() == 0 ? std::vector<std::string>() : textRows(a[0], "Date");
      t->resize(a[0].is(ClassId::Char) && a[0].numel() ? Dims{Eigen::Index(s.size()), 1} : a[0].dims());
      for (size_t k = 0; k < s.size(); ++k) t->set(k, readDate(s[k], formats, t->zone));
    } else if (n == 1 && T::isPlainNumber(a[0]) && (a[0].ndims() > 2 || (a[0].cols() != 3 && a[0].cols() != 6))) {
      const std::vector<double> x = realNumbers(a[0], "datetime");
      t->resize(a[0].dims());
      for (size_t k = 0; k < x.size(); ++k) put(k, dt::ofDayNumber(x[k]));
    } else if (n == 1 || n == 3 || n == 6 || n == 7) {
      const size_t parts = n == 1 ? size_t(a[0].cols()) : n;
      eachElement(
          a, n, "datetime", [&](const Dims& d) { t->resize(d); },
          [&](size_t k, const std::vector<double>& v) {
            for (size_t j = 0; j < std::min(parts, size_t(5)); ++j) requireInteger(v[j], "datetime");
            const bool time = parts > 3;
            const double s = time ? v[5] + (parts > 6 ? v[6] / 1000 : 0) : 0;
            put(k, dt::fromParts(v[0], v[1], v[2], time ? v[3] : 0, time ? v[4] : 0, s));
          });
    } else {
      raise("datetime: the inputs must be texts, or 3, 6 or 7 parts of a date", "Eigenkleid:datetime:badInput");
    }
    if (has("format")) t->setFormat(text(given["format"], "Format"));
    return one(Array::object(t));
  });
  def("NaT", [](In&, Values& a, int) {
    ClassId c = ClassId::Double;
    bool cplx = false;
    const Dims d = sizeArgs(a, 0, c, cplx);
    double n = 1;
    for (Eigen::Index x : d) n *= double(x);
    X::checkCount(n);
    auto t = std::make_shared<T>(TimeKind::Datetime);
    t->resize(d);
    return one(Array::object(t));
  });
  // duration(h, m, s), duration(h, m, s, ms) or duration(matrix with the columns h, m and s)
  def("duration", [](In&, Values& a, int) {
    std::string format = "hh:mm:ss";
    if (a.size() > 2 && isText(a[a.size() - 2]) && lower(a[a.size() - 2].text()) == "format") {
      format = text(a.back(), "Format");
      a.resize(a.size() - 2);
    }
    const size_t n = a.size();
    if (n != 3 && n != 4 && !(n == 1 && a[0].ndims() == 2 && a[0].cols() == 3))
      raise("duration: the inputs must be the hours, minutes and seconds", "Eigenkleid:duration:badInput");
    Self t;
    eachElement(
        a, n, "duration", [&](const Dims& d) { t = T::durations(d, std::vector<double>(size_t(numelOf(d)))); },
        [&](size_t k, const std::vector<double>& v) {
          t->columns[0][k] = v[0] * 3600000 + v[1] * 60000 + v[2] * 1000 + (n == 4 ? v[3] : 0);
        });
    t->setFormat(format);
    return one(Array::object(t));
  });
  // calendarDuration(y, m, d) or calendarDuration(y, m, d, h, mi, s)
  def("calendarDuration", [](In&, Values& a, int) {
    if (a.size() != 3 && a.size() != 6)
      raise("calendarDuration: the inputs must be 3 or 6 parts", "Eigenkleid:calendarDuration:badInput");
    auto t = std::make_shared<T>(TimeKind::Calendar);
    eachElement(
        a, a.size(), "calendarDuration", [&](const Dims& d) { t->resize(d); },
        [&](size_t k, const std::vector<double>& v) {
          for (size_t j = 0; j < 3; ++j) requireInteger(v[j], "calendarDuration");
          t->columns[0][k] = 12 * v[0] + v[1], t->columns[1][k] = v[2];
          if (a.size() == 6) t->columns[2][k] = v[3] * 3600000 + v[4] * 60000 + v[5] * 1000;
        });
    return one(Array::object(t));
  });

  static const auto isKind = [](const Array& a, TimeKind k) { return one(boolean(T::of(a, k) != nullptr)); };
  def("isdatetime", [](In&, Values& a, int) { return nargs(a, 1, 1), isKind(a[0], TimeKind::Datetime); });
  def("isduration", [](In&, Values& a, int) { return nargs(a, 1, 1), isKind(a[0], TimeKind::Duration); });
  def("iscalendarduration", [](In&, Values& a, int) { return nargs(a, 1, 1), isKind(a[0], TimeKind::Calendar); });
  static const auto datetimeOf = [](const Values& a, const char* who) -> const T& {
    const T* t = a.empty() ? nullptr : T::of(a[0], TimeKind::Datetime);
    if (!t)
      raise(std::string(who) + ": the input must be a datetime array", std::string("Eigenkleid:") + who + ":badInput");
    return *t;
  };
  def("isnat", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(datetimeOf(a, "isnat").missingMask());
  });
  // Seconds since 1970 in UTC; a time without a zone counts as UTC.
  def("posixtime", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const T& t = datetimeOf(a, "posixtime");
    std::vector<double> r(t.count());
    for (size_t k = 0; k < r.size(); ++k) r[k] = t.columns[0][k] + t.columns[1][k];
    return one(Array::make(ClassId::Double, t.dims, std::move(r)));
  });

  // Durations of numbers, and the numbers of durations.
  static constexpr std::pair<const char*, double> units[] = {{"milliseconds", 1}, {"seconds", 1000},
                                                             {"minutes", 60000},  {"hours", 3600000},
                                                             {"days", dt::dayMs}, {"years", 365.2425 * dt::dayMs}};
  for (const auto& u : units)
    def(u.first, [u](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (const T* t = T::of(a[0], TimeKind::Duration)) {
        std::vector<double> v = t->columns[0];
        for (double& x : v) x /= u.second;
        return one(Array::make(ClassId::Double, t->dims, std::move(v)));
      }
      std::vector<double> v = realNumbers(a[0], u.first);
      for (double& x : v) x *= u.second;
      return one(Array::object(T::durations(a[0].dims(), std::move(v))));
    });
  struct CalendarUnit {
    const char* name;
    size_t column;
    double factor;
  };
  static constexpr CalendarUnit calendarUnits[] = {
      {"calyears", 0, 12}, {"calquarters", 0, 3}, {"calmonths", 0, 1}, {"calweeks", 1, 7}, {"caldays", 1, 1}};
  for (const CalendarUnit& u : calendarUnits)
    def(u.name, [u](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (const T* t = T::of(a[0], TimeKind::Calendar); t && u.factor == 1)
        return one(Array::make(ClassId::Double, t->dims, t->columns[u.column]));
      std::vector<double> v = realNumbers(a[0], u.name);
      auto t = std::make_shared<T>(TimeKind::Calendar);
      t->resize(a[0].dims());
      for (size_t k = 0; k < v.size(); ++k) {
        requireInteger(v[k], u.name);
        t->columns[u.column][k] = u.factor * v[k];
      }
      return one(Array::object(t));
    });

  // The parts of datetime arrays, of texts with dates and of day numbers.
  static constexpr const char* partNames[] = {"year", "month", "day", "hour", "minute", "second"};
  for (int which = 0; which < 6; ++which)
    def(partNames[which], [which](In& in, Values& a, int) {
      nargs(a, 1, which == 1 || which == 2 ? 2 : 1);
      if (!T::of(a[0])) a[0] = in.callLibrary("datetime", {a[0]}, 1).at(0);
      const T& t = datetimeOf(a, partNames[which]);
      const std::string form = a.size() > 1 ? lower(text(a[1], "Form")) : "";
      if (form.empty() || form == (which == 1 ? "monthofyear" : "dayofmonth")) return one(t.part(which));
      std::vector<double> v(t.count(), dt::nan);
      std::vector<std::string> names(t.count(), "NaT");
      const bool texts = form == "name" || form == "shortname";
      if (!texts && (which == 1 || (form != "dayofweek" && form != "dayofyear")))
        raise(std::string(partNames[which]) + ": unknown form '" + form + "'",
              std::string("Eigenkleid:") + partNames[which] + ":badForm");
      for (size_t k = 0; k < v.size(); ++k) {
        const dt::Instant x = t.local(k);
        if (x.missing()) continue;
        const dt::Parts p = dt::partsOf(x);
        v[k] = form == "dayofyear" ? dt::dayOfYear(p) : dt::dayOfWeek(x) + 1;
        names[k] = which == 1 ? dt::monthNames()[p.month - 1] : dt::dayNames()[dt::dayOfWeek(x)];
        if (form == "shortname") names[k].resize(3);
      }
      return one(texts ? cellOfStrings(names, t.dims) : Array::make(ClassId::Double, t.dims, std::move(v)));
    });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryDatetime_H
