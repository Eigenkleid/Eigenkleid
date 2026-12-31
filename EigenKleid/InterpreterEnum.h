// EigenKleid: members of Interpreter<Config>: enumerations, and comparisons of objects.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_InterpreterEnum_H
#define EigenKleid_InterpreterEnum_H

#include "Interpreter.h"

namespace EigenKleid {

template <typename Config>
bool Interpreter<Config>::isEnumeration(const Array& a) {
  const ClassInfo* c = classOf(a);
  return c && !c->fromStruct && !c->def->enumeration.empty();
}

template <typename Config>
Array Interpreter<Config>::enumMember(ClassInfo& c, const std::string& name) {
  const auto& list = c.def->enumeration;
  auto known = c.members.find(name);
  if (known != c.members.end()) return known->second;
  if (std::none_of(list.begin(), list.end(), [&](const auto& m) { return m.name == name; }))
    internal::raise("'" + name + "' is not a member of the enumeration '" + c.name + "'",
                    "EigenKleid:class:noSuchMember");
  // A constructor can use other members, which are made then.
  if (!c.making.empty()) return makeMember(c, name);
  struct Clear {
    ClassInfo& c;
    bool ok = false;
    ~Clear() {
      if (!ok) c.members.clear();
    }
  } clear{c};
  for (const auto& m : list) makeMember(c, m.name);
  // Of members with equal numbers the later ones are other names of the first.
  if (c.hasBase)
    for (size_t k = 1; k < list.size(); ++k)
      for (size_t j = 0; j < k; ++j)
        if (internal::Lib<Config>::equalValues(objectOf(c.members[list[j].name])->base,
                                               objectOf(c.members[list[k].name])->base, true)) {
          c.members[list[k].name] = c.members[list[j].name];
          break;
        }
  clear.ok = true;
  return c.members.at(name);
}

template <typename Config>
Array Interpreter<Config>::makeMember(ClassInfo& c, const std::string& name) {
  auto known = c.members.find(name);
  if (known != c.members.end()) return known->second;
  if (!c.making.insert(name).second)
    internal::raise("Enumeration member '" + name + "' of class '" + c.name + "' is used before it is defined",
                    "EigenKleid:class:enumeration");
  struct Done {
    ClassInfo& c;
    const std::string& name;
    ~Done() { c.making.erase(name); }
  } done{c, name};
  const auto& list = c.def->enumeration;
  const auto& m = *std::find_if(list.begin(), list.end(), [&](const auto& e) { return e.name == name; });
  Values args;
  for (const auto& a : m.args) args.push_back(evalExpr(a.get()));
  Array o = newObject(c.shared_from_this());
  if (c.hasBase && !c.ctor) {
    if (args.size() != 1)
      internal::raise("Enumeration member '" + name + "' needs one value", "EigenKleid:class:enumeration");
    setBase(c, *objectOf(o), args[0]);
    args.clear();
  }
  runConstructor(c, o, args);
  if (o.numel() != 1 || !objectOf(o)->label.empty() || (c.hasBase && objectOf(o)->base.isEmpty()))
    internal::raise("The constructor of '" + c.name + "' does not make the member '" + name + "'",
                    "EigenKleid:class:enumeration");
  objectOf(o)->label = name;
  c.members[name] = o;
  return o;
}

template <typename Config>
Array Interpreter<Config>::enumValues(ClassInfo& c, const Array& v, bool anyCase) {
  if (sameClass(classOf(v), &c)) return v;
  const auto& list = c.def->enumeration;
  std::vector<ObjectPtr> out;
  const auto none = [&](const std::string& what) {
    internal::raise(what + " is not a member of the enumeration '" + c.name + "'", "EigenKleid:class:noSuchMember");
  };
  if (v.is(ClassId::Char) || v.is(ClassId::String) || v.is(ClassId::Cell)) {
    const std::vector<std::string> names = internal::Lib<Config>::cellStrings(v, "The name of a member");
    for (const std::string& n : names) {
      std::string found;
      for (const auto& m : list)
        if (m.name == n ||
            (anyCase && found.empty() && internal::Lib<Config>::lower(m.name) == internal::Lib<Config>::lower(n)))
          found = m.name;
      if (found.empty()) none("'" + n + "'");
      out.push_back(enumMember(c, found).object());
    }
    return classArray(v.is(ClassId::Char) ? Dims{1, 1} : v.dims(), std::move(out));
  }
  if (!c.hasBase || !isArithmeticClass(v.classId()))
    internal::raise("A value of class " + v.className() + " cannot be converted to the enumeration '" + c.name + "'",
                    "EigenKleid:class:enumeration");
  const Array n = O::convert(v.full(), c.base);
  std::vector<Array> base;
  for (const auto& m : list) base.push_back(objectOf(enumMember(c, m.name))->base);
  for (Eigen::Index k = 0; k < n.numel(); ++k) {
    const Array x = I::gather(n, std::vector<Eigen::Index>{k}, {1, 1});
    size_t j = 0;
    while (j < base.size() && !internal::Lib<Config>::equalValues(base[j], x, true)) ++j;
    if (j == base.size()) none(internal::Lib<Config>::num2str(x));
    out.push_back(enumMember(c, list[j].name).object());
  }
  return classArray(v.dims(), std::move(out));
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::enumNames(const Array& a) {
  std::vector<std::string> out;
  if (!a.isEmpty())
    for (const ObjectPtr& p : a.template data<ObjectPtr>())
      out.push_back(static_cast<internal::ClassObject&>(*p).label);
  return out;
}

template <typename Config>
Array Interpreter<Config>::enumText(const Array& a, bool cell) {
  if (!isEnumeration(a)) return a;
  std::vector<std::string> names = enumNames(a);
  if (!cell && names.size() == 1) return Array::chars(names[0]);
  return internal::Lib<Config>::cellOfStrings(names, a.dims());
}

template <typename Config>
Array Interpreter<Config>::enumCodes(const ClassInfo& c, const Array& a) {
  if (c.hasBase) return hostValue(a);
  const auto& list = c.def->enumeration;
  std::vector<double> out;
  for (const std::string& n : enumNames(a))
    out.push_back(
        double(std::find_if(list.begin(), list.end(), [&](const auto& m) { return m.name == n; }) - list.begin()));
  return Array::make(ClassId::Double, a.dims(), std::move(out));
}

template <typename Config>
Array Interpreter<Config>::enumFromCodes(ClassInfo& c, const Array& a) {
  if (a.isEmpty())
    return Array::objectsLike(std::make_shared<internal::ClassObject>()->withClass(c.shared_from_this()), a.dims());
  if (c.hasBase) {
    try {
      return enumValues(c, a);
    } catch (const Error&) {
      return a;  // such as a median between two members
    }
  }
  std::vector<ObjectPtr> out;
  for (double x : a.template convertedTo<double>())
    out.push_back(enumMember(c, c.def->enumeration.at(size_t(x)).name).object());
  return classArray(a.dims(), std::move(out));
}

template <typename Config>
bool Interpreter<Config>::enumCall(const std::string& name, Values& args, int nargout, SourceLoc loc, Values& out) {
  if (std::none_of(args.begin(), args.end(), [](const Array& a) { return isEnumeration(a); })) return false;
  const auto text = [](const Array& a) { return a.is(ClassId::Char) || a.is(ClassId::String) || a.is(ClassId::Cell); };
  static const std::set<std::string> names = {"strcmp", "strcmpi", "strncmp", "strncmpi"};
  if (names.count(name)) {
    if (std::none_of(args.begin(), args.end(), text)) return false;
    for (Array& a : args) a = enumText(a, false);
    out = callFunction(name, args, nargout, loc);
    return true;
  }
  if (name == "isequal" || name == "isequaln") {
    // Members of two enumerations are different.
    const ClassInfo* c = nullptr;
    for (const Array& a : args)
      if (isEnumeration(a)) {
        if (c && !sameClass(c, classOf(a)) && !(c->hasBase && classOf(a)->hasBase)) {
          out = {Array::logical(false)};
          return true;
        }
        c = classOf(a);
      }
    if (std::any_of(args.begin(), args.end(), text)) {
      for (Array& a : args) {
        Values one{enumText(a, true)};
        a = callFunction("string", one, 1, loc)[0];
      }
    } else if (std::none_of(args.begin(), args.end(),
                            [](const Array& a) { return classOf(a) && classOf(a)->hasBase; })) {
      return false;
    } else {
      for (Array& a : args) a = hostValue(a);
    }
    out = callFunction(name, args, nargout, loc);
    return true;
  }
  if (name == "issorted" && classOf(args[0]) && !classOf(args[0])->hasBase)
    internal::raise("issorted: not defined for members of the enumeration '" + args[0].className() + "'",
                    "EigenKleid:class:enumeration");
  static const std::set<std::string> ordered = {"sort",    "sortrows", "unique", "union", "intersect",
                                                "setdiff", "setxor",   "median", "mode"};
  const bool member = name == "ismember";
  if (!member && !ordered.count(name)) return false;
  static const std::set<std::string> two = {"union", "intersect", "setdiff", "setxor", "ismember"};
  if (!two.count(name) && !isEnumeration(args[0])) {
    for (Array& a : args) a = hostValue(a);
    out = callFunction(name, args, nargout, loc);
    return true;
  }
  if (two.count(name) && args.size() > 1 && (text(args[0]) || text(args[1]))) {
    // With names the result has names.
    for (size_t k = 0; k < 2; ++k) args[k] = enumText(args[k], !(member && k == 0));
    out = callFunction(name, args, nargout, loc);
    return true;
  }
  ClassInfo& c = *classOf(isEnumeration(args[0]) ? args[0] : args[1]);
  const std::shared_ptr<ClassInfo> keep = c.shared_from_this();
  for (size_t k = 0; k < args.size(); ++k) {
    Array& a = args[k];
    if (two.count(name) && k < 2 && !isEnumeration(a)) {  // numbers of members
      if (member && c.hasBase && isArithmeticClass(a.classId())) continue;
      a = enumValues(c, a);
    }
    if (!isEnumeration(a)) continue;
    if (two.count(name) && !sameClass(classOf(a), &c))
      internal::raise(name + ": the members must be of one enumeration", "EigenKleid:class:enumeration");
    a = k < 2 && (k == 0 || two.count(name)) ? enumCodes(c, a) : hostValue(a);
  }
  const Array codes = args[0];
  const bool plain = std::any_of(args.begin() + 1, args.end(), [](const Array& a) {
    return (a.is(ClassId::Char) || a.is(ClassId::String)) && a.text() == "double";
  });
  out = callFunction(name, args, nargout, loc);
  if (member || out.empty() || plain) return true;
  if (name == "median" && !out[0].isEmpty()) {  // the mean of two members is a number
    Values from{out[0], codes};
    const Array known = callFunction("ismember", from, 1, loc)[0];
    for (size_t k = 0; k < size_t(known.numel()); ++k)
      if (!known.template data<uint8_t>()[k] && !std::isnan(out[0].template elementAs<double>(Eigen::Index(k))))
        return true;
  }
  out[0] = enumFromCodes(c, out[0]);
  if (name == "mode" && out.size() > 2 && out[2].is(ClassId::Cell))
    for (Array& a : out[2].template mutableData<Array>()) a = enumFromCodes(c, a);
  return true;
}

template <typename Config>
void Interpreter<Config>::textArguments(Values& args) {
  Values out;
  for (const Array& a : args) {
    if (!classOf(a) || wraps(a) || !hasMethod(a, "char")) {
      out.push_back(a);
      continue;
    }
    if (a.isEmpty()) out.push_back(Array::chars(""));
    if (!a.isEmpty())
      for (const ObjectPtr& p : a.template data<ObjectPtr>()) {
        // An object with the text as its label, which a conversion to a number rejects.
        Values one{Array::object(p)};
        const Array text = callFunction("char", one, 1, SourceLoc()).at(0);
        if (!text.is(ClassId::Char) || text.rows() > 1)
          internal::raise("The char method of class '" + a.className() + "' must give one row of text",
                          "EigenKleid:printf:invalidInputType");
        auto o = std::make_shared<internal::ClassObject>();
        o->cls = objectOf(a)->cls;
        o->label = text.text();
        out.push_back(Array::object(o));
      }
  }
  args = std::move(out);
}

template <typename Config>
void Interpreter<Config>::setPriority(bool superior, const std::vector<std::string>& others) {
  UserFunction* fn = frame().fn;
  if (fn && fn->def) {  // In another method of the class the constructor has set the priority already.
    const std::string folder = std::filesystem::path(fn->file).parent_path().filename().string();
    if (folder.size() > 1 && folder[0] == '@' && folder != "@" + fn->def->name &&
        m_structClasses.count(folder.substr(1)))
      return;
  }
  if (!fn || !fn->def || std::filesystem::path(fn->file).parent_path().filename().string() != "@" + fn->def->name)
    internal::raise("This function can be called only in the constructor of a class in a folder @name",
                    "EigenKleid:class:notConstructor");
  // The class exists after the first call of class in the constructor.
  auto& order = m_priorities[fn->def->name];
  for (const std::string& n : others)
    if ((superior ? order.second : order.first).count(n))
      internal::raise("The priority of class '" + fn->def->name + "' over '" + n + "' cannot change",
                      "EigenKleid:class:priority");
  (superior ? order.first : order.second).insert(others.begin(), others.end());
  const auto known = m_structClasses.find(fn->def->name);
  if (known != m_structClasses.end())
    for (const auto& c : known->second) {
      c->inferior.insert(order.first.begin(), order.first.end());
      c->superior.insert(order.second.begin(), order.second.end());
    }
}

template <typename Config>
bool Interpreter<Config>::convertTo(const std::string& name, Array& v, SourceLoc loc) {
  ClassId c = ClassId::Double;
  Values one{v};
  const bool builtin = internal::Lib<Config>::classFromName(name, c);
  if (builtin && v.classId() == c) return true;
  if (!builtin && (v.className() == name ||
                   (v.is(ClassId::Object) && !v.isEmpty() && v.object()->allAre(v.template data<ObjectPtr>(), name))))
    return true;
  if (classOf(v)) {  // a method with the name of the class, or the value of the builtin superclass
    if (!hasMethod(v, name) && !(builtin && classOf(v)->hasBase)) return false;
    v = callFunction(name, one, 1, loc).at(0);
    return builtin ? v.classId() == c : v.className() == name;
  }
  if (!builtin) {
    const std::shared_ptr<ClassInfo> k = classByName(name);
    if (!k || k->abstract || v.is(ClassId::Object)) return false;
    try {
      v = k->def && !k->def->enumeration.empty() ? enumValues(*k, v, true) : construct(*k, one);
    } catch (const Error&) {
      return false;
    }
    return true;
  }
  const bool number = isArithmeticClass(v.classId()) || v.is(ClassId::Char);
  if (c == ClassId::String) {
    if (!number) return false;
    v = callFunction("string", one, 1, loc).at(0);
  } else if (c == ClassId::Char) {
    if (v.is(ClassId::String)) {
      v = Array::chars(v.text());
    } else if (v.is(ClassId::Cell) && v.numel() == 1 && v.template data<Array>()[0].is(ClassId::Char)) {
      const Array text = v.template data<Array>()[0];
      v = text;
    } else if (number && !v.isComplex()) {
      v = O::convert(v.full(), c);
    } else {
      return false;
    }
  } else if (isArithmeticClass(c)) {
    if (!number || (isIntegerClass(c) && v.isComplex())) return false;
    if (c == ClassId::Logical && !v.isComplex())
      for (double x : v.template convertedTo<double>())
        if (std::isnan(x)) return false;
    v = O::convert(v, c);
  } else if ((c == ClassId::Cell || c == ClassId::Struct) && number && v.isEmpty()) {
    v = c == ClassId::Cell ? Array::cell(v.dims()) : Array::structArray(v.dims(), {});
  } else {
    return false;
  }
  return true;
}

template <typename Config>
bool Interpreter<Config>::compareObjects(syntax::Op op, const Array& a, const Array& b, Array& out) {
  const bool equality = op == Op::Eq || op == Op::Ne;
  if (!equality && op != Op::Lt && op != Op::Le && op != Op::Gt && op != Op::Ge) return false;
  const bool ea = isEnumeration(a), eb = isEnumeration(b);
  const auto isText = [](const Array& x) {
    return x.is(ClassId::Char) || x.is(ClassId::String) || x.is(ClassId::Cell);
  };
  if (equality && ((ea && isText(b)) || (eb && isText(a)))) {
    const auto strings = [&](const Array& x, bool names) {
      if (names) return Array::make(ClassId::String, x.dims(), enumNames(x));
      return x.is(ClassId::String) ? x
             : x.is(ClassId::Cell)
                 ? Array::make(ClassId::String, x.dims(), internal::Lib<Config>::cellStrings(x, "The names"))
                 : Array::string(x.text());
    };
    out = stringBinary(op, strings(a, ea), strings(b, eb));
    return true;
  }
  const ClassInfo *ca = classOf(a), *cb = classOf(b);
  const auto counted = [](const ClassInfo* c, const Array& x) {
    return c ? c->hasBase : isArithmeticClass(x.classId());
  };
  if (((ca && ca->hasBase) || (cb && cb->hasBase)) && counted(ca, a) && counted(cb, b)) {
    out = binary(op, hostValue(a), hostValue(b));
    return true;
  }
  if (!(ca && ca->handle) && !(cb && cb->handle)) return false;
  // Handles are ordered by the time at which their objects were made; other values are never equal to one.
  const auto order = [](const ClassInfo* c, const Array& x) {
    std::vector<double> v(size_t(x.numel()), std::numeric_limits<double>::quiet_NaN());
    if (c && !x.isEmpty())
      for (size_t k = 0; k < v.size(); ++k)
        v[k] = double(static_cast<internal::ClassObject&>(*x.template data<ObjectPtr>()[k]).serial);
    return Array::make(ClassId::Double, x.dims(), std::move(v));
  };
  if (a.numel() != 1 && b.numel() != 1 && a.dims() != b.dims())
    internal::raise("Array dimensions must match", "EigenKleid:dimagree");
  out = O::binary(op, order(ca, a), order(cb, b));
  return true;
}

}  // namespace EigenKleid

#endif  // EigenKleid_InterpreterEnum_H
