// EigenKleid: builtins for objects of classdef classes.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryClass_H
#define EigenKleid_LibraryClass_H

namespace EigenKleid {
namespace internal {

template <typename Config>
void Lib<Config>::registerClass(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  auto original = [&](const char* name) {
    const B* b = in.findBuiltin(name);
    return b ? *b : B();
  };
  // A builtin function that f replaces when the first argument is an object of a class.
  auto extend = [&](const char* name, B f) {
    const B plain = original(name);
    const bool aware = in.isSparseAware(name);
    std::string n = name;
    in.addFunction(
        name,
        [plain, f, n](In& in, Values& a, int nargout) {
          if (!a.empty() && In::objectOf(a[0])) return f(in, a, nargout);
          if (!plain) raise(n + ": the argument must be an object", "EigenKleid:" + n + ":invalidType");
          return plain(in, a, nargout);
        },
        aware || !plain);
  };
  for (bool equal : {true, false}) {
    const B plain = original(equal ? "eq" : "ne");
    in.addFunction(
        equal ? "eq" : "ne",
        [plain, equal](In& in, Values& a, int nargout) {
          if (a.size() != 2 || !(In::objectOf(a[0]) || In::objectOf(a[1]))) return plain(in, a, nargout);
          // Two handles are equal when they refer to the same object; members of an enumeration by their name.
          for (const Array& x : a) {
            const ClassObject* o = In::objectOf(x);
            if (o && !o->cls->handle && o->label.empty())
              raise(std::string("Undefined operator '") + (equal ? "==" : "~=") + "' for objects of class '" +
                        x.className() + "'",
                    "EigenKleid:UndefinedFunction");
          }
          const Array& big = a[0].numel() == 1 ? a[1] : a[0];
          if (a[0].numel() != 1 && a[1].numel() != 1 && a[0].dims() != a[1].dims())
            raise("Array dimensions must match", "EigenKleid:dimagree");
          std::vector<uint8_t> r;
          for (Eigen::Index k = 0; k < big.numel(); ++k) {
            auto at = [&](const Array& x) -> HandleObject* {
              if (!x.is(ClassId::Object)) return nullptr;
              return x.data<ObjectPtr>()[x.numel() == 1 ? 0 : size_t(k)].get();
            };
            HandleObject *p = at(a[0]), *q = at(a[1]);
            bool same = p == q;
            const auto *cp = dynamic_cast<ClassObject*>(p), *cq = dynamic_cast<ClassObject*>(q);
            if (cp && !cp->label.empty()) {
              if (cq)
                same = cp->cls == cq->cls && cp->label == cq->label;
              else
                same = isText(a[1]) && a[1].text() == cp->label;
            } else if (cq && !cq->label.empty()) {
              same = isText(a[0]) && a[0].text() == cq->label;
            }
            r.push_back(same == equal);
          }
          return one(Array::make(ClassId::Logical, big.dims(), std::move(r)));
        },
        true);
  }
  extend("delete", [](In&, Values& a, int) -> Values {
    for (const ObjectPtr& p : a[0].data<ObjectPtr>()) {
      auto* o = dynamic_cast<ClassObject*>(p.get());
      if (!o->cls->handle) raise("delete: the argument must be a handle object", "EigenKleid:delete:invalidType");
      o->deleted = true;
    }
    return {};
  });
  def("isvalid", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!a[0].is(ClassId::Object))
      raise("isvalid: the argument must be a handle object", "EigenKleid:isvalid:invalidType");
    std::vector<uint8_t> r;
    if (a[0].isEmpty()) return one(Array::zeros(ClassId::Logical, a[0].dims()));
    for (const ObjectPtr& p : a[0].data<ObjectPtr>()) {
      auto* o = dynamic_cast<ClassObject*>(p.get());
      r.push_back(!o || !o->deleted);
    }
    return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
  });
  for (const char* name : {"horzcat", "vertcat", "cat"}) {
    const B plain = original(name);
    const int fixed = name[0] == 'h' ? 2 : name[0] == 'v' ? 1 : 0;
    in.addFunction(
        name,
        [plain, fixed](In& in, Values& a, int nargout) {
          const size_t from = fixed ? 0 : 1;
          if (a.size() <= from || std::none_of(a.begin() + std::ptrdiff_t(from), a.end(), &In::holdsBuiltin))
            return plain(in, a, nargout);
          const int dim = fixed ? fixed : int(dimArg(a[0])) + 1;
          return one(in.joined(dim, Values(a.begin() + std::ptrdiff_t(from), a.end())));
        },
        in.isSparseAware(name));
  }
  extend("struct", [](In& in, Values& a, int nargout) {
    if (a.size() != 1) raise("struct: one object is needed", "EigenKleid:struct:invalidType");
    (void)nargout;
    return one(in.structOf(a[0]));
  });
  // The names of enumeration members.
  const B plainChar = original("char");
  extend("char", [plainChar](In& in, Values& a, int nargout) {
    if (!In::isEnumeration(a[0]))
      raise("Conversion to char from " + a[0].className() + " is not possible", "EigenKleid:invalidConversion");
    for (Array& x : a) x = In::enumText(x, true);
    return plainChar(in, a, nargout);
  });
  extend("string", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!In::isEnumeration(a[0]))
      raise("Conversion to string from " + a[0].className() + " is not possible", "EigenKleid:invalidConversion");
    return one(Array::make(ClassId::String, a[0].dims(), In::enumNames(a[0])));
  });
  for (bool superior : {true, false})
    def(superior ? "superiorto" : "inferiorto", [superior](In& in, Values& a, int) -> Values {
      nargs(a, 1, size_t(-1));
      std::vector<std::string> names;
      for (const Array& x : a) names.push_back(text(x, "Class name"));
      in.setPriority(superior, names);
      return {};
    });
  def("isenum", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(In::isEnumeration(a[0])));
  });
  // [m, s] = enumeration(name or member): the members in a column, and their names.
  def("enumeration", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, 1);
    std::vector<std::string> names;
    const std::string cls = In::objectOf(a[0]) ? a[0].className() : text(a[0], "Class name");
    if (!in.hasClass(cls) && !in.hasFunction(cls))
      raise("enumeration: there is no class '" + cls + "'", "EigenKleid:enumeration:noClass");
    const Array m = in.enumMembers(cls, names);
    if (nargout == 0) {
      in.print("Enumeration members for class '" + cls + "':\n\n");
      for (const std::string& n : names) in.print("    " + n + "\n");
      in.print("\n");
      return {};
    }
    const Eigen::Index n = Eigen::Index(names.size());
    return {m, cellOfStrings(names, n ? Dims{n, 1} : Dims{0, 0})};
  });
  extend("fieldnames", [](In& in, Values& a, int) {
    std::vector<std::string> n = in.memberNames(a[0], false);
    Eigen::Index m = Eigen::Index(n.size());
    return one(cellOfStrings(n, {m, 1}));
  });
  // These questions about an object use the size method of its class; isempty, length and numel do not.
  using Shape = std::function<Array(const Dims&)>;
  auto shape = [&](const char* name, Shape f) {
    const B plain = original(name);
    if (!plain) return;
    in.addFunction(
        name,
        [plain, f](In& in, Values& a, int nargout) {
          if (a.size() != 1 || !In::objectOf(a[0]) || !in.hasMethod(a[0], "size")) return plain(in, a, nargout);
          std::vector<double> d = in.callLibrary("size", {a[0]}).at(0).template convertedTo<double>();
          Dims size(d.begin(), d.end());
          while (size.size() < 2) size.push_back(1);
          return one(f(size));
        },
        in.isSparseAware(name));
  };
  shape("isscalar", [](const Dims& d) { return boolean(numelOf(d) == 1); });
  shape("isvector", [](const Dims& d) { return boolean(d.size() == 2 && (d[0] == 1 || d[1] == 1)); });
  shape("isrow", [](const Dims& d) { return boolean(d.size() == 2 && d[0] == 1); });
  shape("iscolumn", [](const Dims& d) { return boolean(d.size() == 2 && d[1] == 1); });
  shape("ismatrix", [](const Dims& d) { return boolean(d.size() == 2); });
  shape("ndims", [](const Dims& d) { return number(double(d.size())); });
  def("copy", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(in.copyObject(a[0]));
  });
  for (bool methods : {false, true})
    def(methods ? "methods" : "properties", [methods](In& in, Values& a, int nargout) -> Values {
      nargs(a, 1, 1);
      // A value that is not an object, and text that is not the name of a class, have no properties; a built-in object
      // names its own.
      const bool none = !methods && !In::objectOf(a[0]) && !(isText(a[0]) && in.hasClass(a[0].text()));
      std::vector<std::string> n = none ? std::vector<std::string>() : in.memberNames(a[0], methods);
      if (none && a[0].is(ClassId::Object) && !a[0].data<ObjectPtr>().empty()) n = a[0].object()->properties();
      if (nargout == 0) {
        const auto& all = handleMethods();  // these are in the output but are not shown
        for (const std::string& s : n)
          if (!methods || std::find(all.begin(), all.end(), s) == all.end()) in.print("    " + s + "\n");
        return {};
      }
      Eigen::Index m = Eigen::Index(n.size());
      return one(cellOfStrings(n, {m, 1}));
    });
  // el_propertieswith(object, attribute): a row of names
  def("el_propertieswith", [](In& in, Values& a, int) {
    nargs(a, 2, 2);
    const std::vector<std::string> n = in.propertiesWith(a[0], text(a[1], "Attribute"));
    return one(cellOfStrings(n, {n.empty() ? 0 : 1, Eigen::Index(n.size())}));
  });
  def("ismethod", [](In& in, Values& a, int) {
    nargs(a, 2, 2);
    const std::string wanted = text(a[1], "Method name");
    if (in.hasMethod(a[0], wanted)) return one(boolean(true));
    if (!In::objectOf(a[0])) return one(boolean(false));
    const std::string cls = a[0].className();  // the constructor has the last part of the name
    return one(boolean(wanted == cls.substr(cls.rfind('.') + 1)));
  });
  def("isprop", [](In& in, Values& a, int) {
    nargs(a, 2, 2);
    std::string wanted = text(a[1], "Property name");
    if (a[0].className() == "containers.Map")
      return one(boolean(wanted == "Count" || wanted == "KeyType" || wanted == "ValueType"));
    if (!In::objectOf(a[0])) return one(boolean(false));
    std::vector<std::string> n = in.memberNames(a[0], false);
    return one(boolean(std::find(n.begin(), n.end(), wanted) != n.end()));
  });
  def("addprop", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, 2);
    Array p = in.addProperty(a[0], text(a[1], "Property name"));
    return nargout > 0 ? one(p) : Values{};
  });
  def("metaclass", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(in.metaclass(a[0].className()));
  });
  def("meta.class.fromName", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(in.metaclass(text(a[0], "Class name")));
  });
  def("meta.package.fromName", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(in.metaPackage(text(a[0], "Package name")));
  });
  extend("cellstr", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    std::vector<std::string> v;
    if (!a[0].isEmpty())
      for (const ObjectPtr& p : a[0].data<ObjectPtr>()) v.push_back(static_cast<ClassObject&>(*p).label);
    return one(cellOfStrings(v, a[0].dims()));
  });
  // ---- indexing without the methods of the class ----
  auto subsref = [](In& in, Values& a, int nargout) {
    nargs(a, 2, 2);
    return in.applySubscripts(a[0], a[1], nullptr, nargout);
  };
  auto subsasgn = [](In& in, Values& a, int) {
    nargs(a, 3, 3);
    return in.applySubscripts(a[0], a[1], &a[2], 1);
  };
  def("subsref", subsref);
  def("subsasgn", subsasgn);
  def("substruct", [](In&, Values& a, int) {
    if (a.empty() || a.size() % 2)
      raise("substruct: types and subscripts must come in pairs", "EigenKleid:substruct:badInput");
    for (size_t k = 0; k < a.size(); k += 2) {
      std::string t = text(a[k], "Type");
      bool ok =
          t == "." ? isText(a[k + 1]) : a[k + 1].is(ClassId::Cell) || (isText(a[k + 1]) && a[k + 1].text() == ":");
      if ((t != "()" && t != "{}" && t != ".") || !ok)
        raise("substruct: invalid type or subscripts", "EigenKleid:substruct:badInput");
    }
    Array s = Array::structArray({1, Eigen::Index(a.size() / 2)}, {"type", "subs"});
    s.mutableStruct().values = a;
    return one(s);
  });
  def("builtin", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, size_t(-1));
    std::string name = text(a[0], "Function name");
    a.erase(a.begin());
    if (name == "numArgumentsFromSubscript") return one(number(1));
    const B* b = in.findBuiltin(name);
    if (!b && in.isLibraryFunction(name)) return in.callLibrary(name, a, nargout);
    if (!b) raise("builtin: there is no builtin function '" + name + "'", "EigenKleid:builtin:notFound");
    if (!in.isSparseAware(name))
      for (Array& x : a) x = x.full();
    return (*b)(in, a, nargout);
  });
  // ---- events ----
  // end(x, k, n) of a value that is not indexed by its own end method.
  def("end", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    size_t k = size_t(count(a[1])), n = size_t(count(a[2]));
    Eigen::Index r = 1;
    for (size_t d = k - 1; d < std::max(a[0].dims().size(), k) && (d < k || k == n); ++d) r *= a[0].dim(d);
    return one(number(double(r)));
  });
  def("addlistener", [](In&, Values& a, int) -> Values {
    nargs(a, 3, 3);
    ClassObject* o = In::objectOf(a[0]);
    if (!o || !o->cls->handle || !a[2].is(ClassId::FunctionHandle))
      raise("addlistener: a handle object, an event name and a function handle are needed",
            "EigenKleid:addlistener:badInput");
    o->listeners[text(a[1], "Event name")].push_back(a[2]);
    return {};
  });
  def("notify", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 3);
    ClassObject* o = In::objectOf(a[0]);
    if (!o || !o->cls->handle)
      raise("notify: the first argument must be a handle object", "EigenKleid:notify:badInput");
    std::string event = text(a[1], "Event name");
    Array data = a.size() > 2 ? a[2] : Array::structArray({1, 1}, {"Source", "EventName"});
    if (a.size() < 3) data.mutableStruct().values = {a[0], Array::chars(event)};
    const std::vector<Array> list = o->listeners[event];
    for (const Array& f : list) in.callValue(f, {a[0], data}, 0);
    return {};
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryClass_H
