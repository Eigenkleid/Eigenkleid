// EigenKleid: descriptions of classes: meta.class, meta.property, meta.method, meta.event and meta.package.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_InterpreterMeta_H
#define EigenKleid_InterpreterMeta_H

#include "Interpreter.h"

namespace EigenKleid {
namespace internal {

// An object that describes a class or a member of one. Lists and links to other descriptions are made when they are
// read, so that classes can refer to each other.
struct MetaObject : HandleObject {
  using Maker = std::function<Array()>;
  std::string kind;
  std::vector<std::pair<std::string, Array>> values;
  std::vector<std::pair<std::string, Maker>> made;
  std::set<std::string> hidden;  // properties that are not listed
  std::string name;
  std::set<std::string> ancestors;                               // of the class that a meta.class describes
  std::weak_ptr<CleanupQueue> source;                            // of the interpreter that made the object
  std::function<bool(const std::string&, const Array&)> change;  // of a dynamic property: false for a fixed attribute
  mutable std::map<std::string, Array> known;

  std::string className() const override { return kind; }
  Ptr prototype() const override {
    auto p = std::make_shared<MetaObject>();
    p->kind = kind;
    return p;
  }
  std::vector<std::string> properties() const override {
    std::vector<std::string> out;
    for (const auto& v : values) out.push_back(v.first);
    for (const auto& m : made)
      if (!hidden.count(m.first)) out.push_back(m.first);
    return out;
  }
  bool property(const std::string& prop, Array& out) const override {
    for (const auto& v : values)
      if (v.first == prop) return out = v.second, true;
    for (const auto& m : made)
      if (m.first == prop) {
        const auto k = known.find(prop);
        if (k != known.end()) return out = k->second, true;
        const auto s = source.lock();
        if (!s || s->closed)
          raise("The interpreter that made this " + kind + " object has ended", "EigenKleid:class:noInterpreter");
        out = m.second();
        // The lists of members do not refer to the class again; links to classes would make a cycle.
        if (prop == "PropertyList" || prop == "MethodList" || prop == "EventList" || prop == "EnumerationMemberList")
          known[prop] = out;
        return true;
      }
    return false;
  }
  Ptr withProperty(const std::string& prop, const Array& v) const override {
    if (!change || !change(prop, v)) return nullptr;
    auto o = std::const_pointer_cast<HandleObject>(shared_from_this());
    for (auto& p : static_cast<MetaObject&>(*o).values)
      if (p.first == prop) p.second = v;
    return o;
  }
  // a < b: class a derives from class b.
  bool binary(syntax::Op op, const Array& a, const Array& b, Array& out) const override {
    using syntax::Op;
    const auto side = [](const Array& x) {
      return x.is(ClassId::Object) && x.numel() == 1 ? dynamic_cast<const MetaObject*>(x.object().get()) : nullptr;
    };
    const MetaObject *l = side(a), *r = side(b);
    if (!l || !r) return false;
    if (op == Op::Eq || op == Op::Ne) return out = Array::logical((l == r) == (op == Op::Eq)), true;
    if (l->kind != "meta.class" || r->kind != "meta.class") return false;
    const bool same = l->name == r->name;
    switch (op) {
      case Op::Lt:
        return out = Array::logical(!same && l->ancestors.count(r->name) > 0), true;
      case Op::Le:
        return out = Array::logical(same || l->ancestors.count(r->name) > 0), true;
      case Op::Gt:
        return out = Array::logical(!same && r->ancestors.count(l->name) > 0), true;
      case Op::Ge:
        return out = Array::logical(same || r->ancestors.count(l->name) > 0), true;
      default:
        return false;
    }
  }
};

}  // namespace internal

template <typename Config>
bool Interpreter<Config>::hasAttribute(const std::vector<syntax::Attribute>* attrs, const char* name) {
  return attrs &&
         std::any_of(attrs->begin(), attrs->end(), [&](const auto& a) { return a.name == name && attributeFlag(a); });
}

template <typename Config>
std::shared_ptr<internal::MetaObject> Interpreter<Config>::metaObject(const char* kind, const std::string& name,
                                                                      const std::vector<syntax::Attribute>* attrs) {
  auto o = std::make_shared<internal::MetaObject>();
  o->kind = kind;
  o->name = name;
  o->source = m_cleanups;
  const auto text = [attrs](const char* attribute) {
    if (attrs)
      for (const syntax::Attribute& a : *attrs)
        if (a.name == attribute && a.value && (a.value->kind == EK::String || a.value->kind == EK::Char))
          return Array::chars(static_cast<const syntax::StringExpr*>(a.value.get())->value);
    return Array::chars("");
  };
  o->values = {{"Name", Array::chars(name)},
               {"Description", text("Description")},
               {"DetailedDescription", text("DetailedDescription")}};
  return o;
}

template <typename Config>
Array Interpreter<Config>::metaArray(const char* kind, std::vector<ObjectPtr> items) {
  const Eigen::Index n = Eigen::Index(items.size());
  if (n > 0) return Array::make(ClassId::Object, {n, 1}, std::move(items));
  auto o = std::make_shared<internal::MetaObject>();
  o->kind = kind;
  return Array::objectsLike(o, {0, 1});
}

template <typename Config>
Array Interpreter<Config>::metaclass(const std::string& name) {
  std::shared_ptr<ClassInfo> c;
  ClassId builtin = ClassId::Double;
  if (name != "handle") {
    c = classByName(name);
    if (!c && !internal::Lib<Config>::classFromName(name, builtin) && !isBuiltinObjectClass(name)) {
      auto none = std::make_shared<internal::MetaObject>();
      none->kind = "meta.class";
      return Array::objectsLike(none, {0, 0});
    }
  }
  return metaclass(c ? c->name : name, c);
}

template <typename Config>
bool Interpreter<Config>::isBuiltinObjectClass(const std::string& name) {
  static const std::set<std::string> names = {
      "containers.Map",   "table",           "dictionary", "datetime", "duration",
      "calendarDuration", "categorical",     "gpuArray",   "cell",     "struct",
      "string",           "function_handle", "char",       "logical",  "MException"};
  return names.count(name) > 0 || name == "dynamicprops" || name.compare(0, 13, "matlab.mixin.") == 0 ||
         name.compare(0, 5, "meta.") == 0;
}

template <typename Config>
Array Interpreter<Config>::metaclass(const std::string& name, const std::shared_ptr<ClassInfo>& c) {
  // One class has one description while it is in use, so that two of them are equal.
  std::pair<std::weak_ptr<ClassInfo>, std::weak_ptr<HandleObject>>& last = m_metaclasses[name];
  if (ObjectPtr p = last.second.lock())
    if (last.first.lock() == c) return Array::object(p);
  const std::vector<syntax::Attribute>* attrs = c && c->def ? &c->def->attrs : nullptr;
  auto o = metaObject("meta.class", name, attrs);
  const bool meta = name.compare(0, 5, "meta.") == 0, handle = meta || name == "handle" || name == "containers.Map";
  const auto flag = [&](const char* prop, bool value) { o->values.emplace_back(prop, Array::logical(value)); };
  flag("Hidden", hasAttribute(attrs, "Hidden"));
  flag("Sealed", meta || hasAttribute(attrs, "Sealed"));
  flag("Abstract", c ? c->abstract : name == "handle");
  flag("Enumeration", c && c->def && !c->def->enumeration.empty());
  flag("ConstructOnLoad", hasAttribute(attrs, "ConstructOnLoad"));
  flag("HandleCompatible", c ? c->handle || hasAttribute(attrs, "HandleCompatible") : handle);
  if (c) o->ancestors = c->ancestors;
  const auto many = [this](const std::vector<std::string>& names) {
    std::vector<ObjectPtr> v;
    for (const std::string& n : names) {
      const Array m = metaclass(n);
      if (!m.isEmpty()) v.push_back(m.object());
    }
    return metaArray("meta.class", std::move(v));
  };
  using Maker = internal::MetaObject::Maker;
  const auto cellColumn = [](const Array& a) {
    std::vector<Array> v;
    if (!a.isEmpty())
      for (const ObjectPtr& p : a.template data<ObjectPtr>()) v.push_back(Array::object(p));
    return Array::make(ClassId::Cell, {Eigen::Index(v.size()), 1}, std::move(v));
  };
  const Maker inferior = [many, c] {
    return many(c ? std::vector<std::string>(c->inferior.begin(), c->inferior.end()) : std::vector<std::string>());
  };
  const Maker supers = [many, c] { return many(c && c->def ? c->def->superclasses : std::vector<std::string>()); };
  const Maker props = [this, c, name] {
    if (!c && name == "meta.class") return metaArray("meta.property", metaProperties(metaclass("handle").object()));
    return metaArray("meta.property", c ? metaProperties(c) : std::vector<ObjectPtr>());
  };
  const Maker methods = [this, c, name] { return metaArray("meta.method", metaMethods(name, c)); };
  o->made = {{"InferiorClasses", inferior},
             {"ContainingPackage", [this, name] { return metaPackageOf(name); }},
             {"PropertyList", props},
             {"MethodList", methods},
             {"EventList", [this, c] { return metaArray("meta.event", c ? metaEvents(c) : std::vector<ObjectPtr>()); }},
             {"EnumerationMemberList",
              [this, c] {
                std::vector<ObjectPtr> v;
                if (c && c->def)
                  for (const auto& m : c->def->enumeration) {
                    auto e = metaObject("meta.EnumeratedValue", m.name, nullptr);
                    e->values.emplace_back("Hidden", Array::logical(m.hidden));
                    e->made = {{"DefiningClass", [this, c] { return metaclass(c->name, c); }}};
                    v.push_back(e);
                  }
                return metaArray("meta.EnumeratedValue", std::move(v));
              }},
             {"SuperclassList", supers},
             {"Properties", [props, cellColumn] { return cellColumn(props()); }},  // older names
             {"Methods", [methods, cellColumn] { return cellColumn(methods()); }},
             {"SuperClasses", supers},
             {"SuperClassList", supers},
             {"Superclasses", supers}};
  o->hidden = {"Properties", "Methods", "SuperClasses", "SuperClassList", "Superclasses"};
  last = {c, o};
  return Array::object(o);
}

// Text for a kind of access, or a cell array of the classes that have access.
template <typename Config>
Array Interpreter<Config>::metaAccess(const Access& a) {
  static const char* names[] = {"public", "protected", "private", "immutable"};
  if (a.kind != Access::List) return Array::chars(names[int(a.kind)]);
  std::vector<Array> classes;
  for (const std::string& n : a.classes) {
    const Array m = metaclass(n);
    if (!m.isEmpty()) classes.push_back(m);
  }
  return Array::cellRow(std::move(classes));
}

template <typename Config>
std::vector<ObjectPtr> Interpreter<Config>::metaProperties(const std::shared_ptr<ClassInfo>& c) {
  std::vector<ObjectPtr> out;
  const auto add = [&](const std::string& name, const std::shared_ptr<Property>& p) {
    // The private properties of a superclass are not members of the class.
    if (p->owner != c.get() && p->get.kind == Access::Private && p->set.kind == Access::Private) return;
    auto o = metaObject("meta.property", name, p->attrs);
    const auto flag = [&](const char* n, bool value) { o->values.emplace_back(n, Array::logical(value)); };
    flag("Constant", p->constant);
    flag("Dependent", p->dependent);
    flag("Abstract", p->abstract);
    for (const char* n : {"Transient", "Hidden", "GetObservable", "SetObservable", "AbortSet", "NonCopyable"})
      flag(n, hasAttribute(p->attrs, n));
    flag("HasDefault", p->decl->defaultValue != nullptr);
    const std::shared_ptr<ClassInfo> owner = p->owner ? p->owner->shared_from_this() : c;
    const auto accessor = [this, owner](const std::string& method) {
      const auto m = owner->methods.find(method);
      if (m == owner->methods.end() || !m->second.fn) return Array();
      // The method has a name that no expression can use, so the handle brings its own scope.
      auto scope = std::make_shared<UserFunction>(*m->second.fn);
      scope->locals = {{method, m->second.fn}};
      auto h = std::make_shared<FunctionHandle>();
      h->name = h->text = method;
      h->scope = scope;
      return Array::handle(h);
    };
    const bool hasDefault = p->decl->defaultValue != nullptr;
    o->made = {{"GetAccess", [this, p] { return metaAccess(p->get); }},
               {"SetAccess", [this, p] { return metaAccess(p->set); }},
               {"GetMethod", [accessor, name] { return accessor("get." + name); }},
               {"SetMethod", [accessor, name] { return accessor("set." + name); }},
               {"DefaultValue",
                [this, p, name, owner, hasDefault]() -> Array {
                  if (!hasDefault)
                    internal::raise("Property '" + name + "' of class '" + owner->name + "' has no default value",
                                    "EigenKleid:class:noDefaultDefined");
                  return defaultValue(*p);
                }},
               {"DefiningClass", [this, owner] { return metaclass(owner->name, owner); }}};
    if (!hasDefault) o->hidden = {"DefaultValue"};
    out.push_back(o);
  };
  for (const auto& p : orderedProperties(*c)) add(p.first, p.second);
  return out;
}

// The properties of the description of a class itself.
template <typename Config>
std::vector<ObjectPtr> Interpreter<Config>::metaProperties(const ObjectPtr& example) {
  const auto m = std::static_pointer_cast<internal::MetaObject>(example);
  std::vector<ObjectPtr> out;
  const auto add = [&](const std::string& name) {
    auto o = metaObject("meta.property", name, nullptr);
    o->values.emplace_back("GetAccess", Array::chars("public"));
    o->values.emplace_back("SetAccess", Array::chars("private"));
    for (const char* n : {"Constant", "Dependent", "Abstract", "Transient"})
      o->values.emplace_back(n, Array::logical(false));
    o->values.emplace_back("Hidden", Array::logical(m->hidden.count(name) > 0));
    o->values.emplace_back("HasDefault", Array::logical(false));
    const std::string kind = m->kind;
    o->made = {{"DefiningClass", [this, kind] { return metaclass(kind); }}};
    out.push_back(o);
  };
  for (const auto& v : m->values) add(v.first);
  for (const auto& v : m->made) add(v.first);
  return out;
}

// The properties in the order of their declarations, those of the class itself before those of its superclasses.
template <typename Config>
std::vector<std::pair<std::string, std::shared_ptr<typename Interpreter<Config>::Property>>>
Interpreter<Config>::orderedProperties(const ClassInfo& c) {
  std::vector<std::pair<std::string, std::shared_ptr<Property>>> out;
  std::set<const ClassInfo*> done;
  std::function<void(const ClassInfo&)> list = [&](const ClassInfo& k) {
    if (!done.insert(&k).second) return;
    if (k.def)
      for (const auto& block : k.def->properties)
        for (const syntax::Declaration& d : block.decls) {
          for (size_t j = 0; j < c.props.size(); ++j)
            if (c.props[j]->decl == &d) out.emplace_back(c.propNames[j], c.props[j]);
          const auto at = c.constants.find(d.name);
          if (at != c.constants.end() && at->second->decl == &d) out.emplace_back(d.name, at->second);
        }
    for (const auto& s : k.supers) list(*s);
  };
  list(c);
  for (size_t j = 0; c.plain && j < c.props.size(); ++j)
    if (std::dynamic_pointer_cast<DynamicProperty>(c.props[j])) out.emplace_back(c.propNames[j], c.props[j]);
  return out;
}

template <typename Config>
Array Interpreter<Config>::testClass(const std::string& name) {
  const std::shared_ptr<ClassInfo> c = classByName(name);
  if (!c || !c->def) internal::raise("There is no class '" + name + "'", "EigenKleid:testsuite:notFound");
  // The superclasses come before the classes that derive from them.
  std::vector<const ClassInfo*> order;
  const std::function<void(const ClassInfo&)> visit = [&](const ClassInfo& k) {
    for (const auto& s : k.supers) visit(*s);
    if (k.def && std::find(order.begin(), order.end(), &k) == order.end()) order.push_back(&k);
  };
  visit(*c);
  const auto list = [](std::vector<Array> v) {
    const Eigen::Index n = Eigen::Index(v.size());
    return Array::make(ClassId::Cell, {n ? 1 : 0, n}, std::move(v));
  };
  const auto texts = [&](const std::vector<std::string>& names) {
    std::vector<Array> v;
    for (const std::string& n : names) v.push_back(Array::chars(n));
    return list(std::move(v));
  };
  std::vector<std::string> fields;
  Values values;
  const auto add = [&](const char* field, Array v) {
    fields.push_back(field);
    values.push_back(std::move(v));
  };
  const auto with = [&](const char* attribute, const auto& blocks, const auto& namesOf) {
    std::vector<std::string> found;
    const bool teardown = std::string(attribute).find("Teardown") != std::string::npos;
    std::vector<const ClassInfo*> classes = order;
    if (teardown) std::reverse(classes.begin(), classes.end());
    for (const ClassInfo* k : classes)
      for (const auto& b : blocks(*k->def))
        if (hasAttribute(&b.attrs, attribute))
          for (const std::string& n : namesOf(b))
            if (std::find(found.begin(), found.end(), n) == found.end()) found.push_back(n);
    return found;
  };
  const auto methods = [](const syntax::ClassDef& d) -> const auto& { return d.methods; };
  const auto properties = [](const syntax::ClassDef& d) -> const auto& { return d.properties; };
  const auto methodNames = [](const auto& b) {
    std::vector<std::string> n;
    for (const auto& f : b.functions) n.push_back(f->name);
    for (const auto& g : b.signatures) n.push_back(g.name);
    return n;
  };
  const auto propertyNames = [](const auto& b) {
    std::vector<std::string> n;
    for (const auto& p : b.decls) n.push_back(p.name);
    return n;
  };
  for (const char* a : {"TestClassSetup", "TestMethodSetup", "TestMethodTeardown", "TestClassTeardown"})
    add(a, texts(with(a, methods, methodNames)));
  add("TestParameter", texts(with("TestParameter", properties, propertyNames)));
  const std::vector<std::string> tests = with("Test", methods, methodNames);
  std::vector<Array> inputs;
  for (const std::string& t : tests) {
    const Method* m = methodOf(*c, t);
    inputs.push_back(texts(m && m->fn ? m->fn->def->params : std::vector<std::string>()));
  }
  add("Test", texts(tests));
  add("Inputs", list(std::move(inputs)));
  // Parts of the framework that are not supported, which would change the meaning of the tests.
  std::vector<std::string> unknown;
  for (const ClassInfo* k : order) {
    for (const auto& a : k->def->attrs)
      if (a.name == "SharedTestFixtures") unknown.push_back(a.name);
    for (const auto& b : k->def->methods)
      for (const auto& a : b.attrs)
        if (a.name == "ParameterCombination") unknown.push_back(a.name);
    for (const auto& b : k->def->properties)
      for (const auto& a : b.attrs)
        if (a.name == "ClassSetupParameter" || a.name == "MethodSetupParameter") unknown.push_back(a.name);
  }
  add("Unsupported", texts(unknown));
  add("Abstract", Array::logical(c->abstract));
  add("IsTest", Array::logical(c->ancestors.count("eigenkleid.unittest.TestCase") > 0));
  add("File", Array::chars(c->file));
  Array s = Array::structArray({1, 1}, fields);
  s.mutableStruct().values = std::move(values);
  return s;
}

template <typename Config>
std::vector<ObjectPtr> Interpreter<Config>::metaMethods(const std::string& name, const std::shared_ptr<ClassInfo>& c) {
  std::vector<ObjectPtr> out;
  std::set<std::string> seen;
  const auto add = [&](const std::string& method, const std::vector<syntax::Attribute>* attrs, const Access& access,
                       bool isStatic, bool abstract, bool hidden, const std::string& cls,
                       const std::shared_ptr<ClassInfo>& owner, const syntax::FunctionDef* def) {
    if (!seen.insert(method).second) return;
    auto o = metaObject("meta.method", method, attrs);
    const auto flag = [&](const char* n, bool value) { o->values.emplace_back(n, Array::logical(value)); };
    flag("Static", isStatic);
    flag("Abstract", abstract);
    flag("Sealed", hasAttribute(attrs, "Sealed"));
    flag("Hidden", hidden);
    const auto texts = [](const std::vector<std::string>& v) {
      std::vector<Array> t;
      for (const std::string& s : v) t.push_back(Array::chars(s));
      const Eigen::Index n = Eigen::Index(t.size());
      return Array::make(ClassId::Cell, {n, 1}, std::move(t));
    };
    std::vector<std::string> in, res;
    if (def) {
      in = def->params;
      res = def->outputs;
    }
    o->values.emplace_back("InputNames", texts(in));
    o->values.emplace_back("OutputNames", texts(res));
    o->made = {{"Access", [this, access] { return metaAccess(access); }},
               {"DefiningClass", [this, cls, owner] { return metaclass(cls, owner); }}};
    out.push_back(o);
  };
  std::function<void(const std::shared_ptr<ClassInfo>&)> list = [&](const std::shared_ptr<ClassInfo>& k) {
    for (const auto& m : m_methods)  // the files in the class folder
      if (m.first.compare(0, k->name.size() + 1, k->name + "/") == 0) methodOf(*k, m.first.substr(k->name.size() + 1));
    for (const auto& m : k->methods)
      if (m.first.find('.') == std::string::npos && (k == c || m.second.access.kind != Access::Private))
        add(m.first, m.second.attrs, m.second.access, m.second.isStatic, m.second.abstract, m.second.hidden, k->name, k,
            m.second.fn ? m.second.fn->def : nullptr);
    for (const auto& s : k->supers) list(s);
  };
  if (c) {
    const size_t dot = name.rfind('.');
    add(dot == std::string::npos ? name : name.substr(dot + 1), nullptr, c->ctorAccess, false, false, c->ctorHidden,
        name, c, c->ctor ? c->ctor->def : nullptr);
  }
  if (c) list(c);
  if (!c || !seen.count("empty")) add("empty", nullptr, Access(), true, false, true, name, c, nullptr);
  if (c ? c->handle : name == "handle") {
    for (const std::string& m : internal::handleMethods())
      add(m, nullptr, Access(), false, false, false, "handle", nullptr, nullptr);
    for (const char* m : {"addlistener", "isvalid", "notify"})
      add(m, nullptr, Access(), false, false, true, "handle", nullptr, nullptr);
  }
  return out;
}

template <typename Config>
std::vector<ObjectPtr> Interpreter<Config>::metaEvents(const std::shared_ptr<ClassInfo>& c) {
  std::vector<ObjectPtr> out;
  std::function<void(const std::shared_ptr<ClassInfo>&)> list = [&](const std::shared_ptr<ClassInfo>& k) {
    if (k->def)
      for (const auto& block : k->def->events) {
        Access notify, listen;
        for (const syntax::Attribute& a : block.attrs) {
          if (a.name == "NotifyAccess") notify = accessOf(a);
          if (a.name == "ListenAccess") listen = accessOf(a);
        }
        for (const std::string& n : block.names) {
          auto o = metaObject("meta.event", n, &block.attrs);
          o->values.emplace_back("Hidden", Array::logical(hasAttribute(&block.attrs, "Hidden")));
          o->made = {{"NotifyAccess", [this, notify] { return metaAccess(notify); }},
                     {"ListenAccess", [this, listen] { return metaAccess(listen); }},
                     {"DefiningClass", [this, k] { return metaclass(k->name, k); }}};
          out.push_back(o);
        }
      }
    for (const auto& s : k->supers) list(s);
  };
  list(c);
  if (c->handle) {
    auto o = metaObject("meta.event", "ObjectBeingDestroyed", nullptr);
    o->values.emplace_back("Hidden", Array::logical(false));
    o->made = {{"NotifyAccess", [this] { return metaAccess({Access::Private, {}}); }},
               {"ListenAccess", [this] { return metaAccess({}); }},
               {"DefiningClass", [this] { return metaclass("handle"); }}};
    out.push_back(o);
  }
  return out;
}

template <typename Config>
Array Interpreter<Config>::metaPackageOf(const std::string& name) {
  const size_t dot = name.rfind('.');
  return metaPackage(dot == std::string::npos ? std::string() : name.substr(0, dot));
}

template <typename Config>
Array Interpreter<Config>::metaPackage(const std::string& name) {
  indexPath();
  // The names after the package: functions and classes, and the packages in it.
  std::set<std::string> items, packages;
  const auto look = [&](const auto& index) {
    for (const auto& f : index)
      if (!name.empty() && f.first.compare(0, name.size() + 1, name + ".") == 0) {
        const std::string rest = f.first.substr(name.size() + 1);
        const size_t dot = rest.find('.');
        (dot == std::string::npos ? items : packages).insert(name + "." + rest.substr(0, dot));
      }
  };
  look(m_pathIndex);
  look(m_classFolders);
  if (items.empty() && packages.empty()) {
    auto none = std::make_shared<internal::MetaObject>();
    none->kind = "meta.package";
    return Array::objectsLike(none, {0, 0});
  }
  auto o = metaObject("meta.package", name, nullptr);
  const auto pick = [this, items](bool classes) {
    std::vector<ObjectPtr> v;
    for (const std::string& n : items) {
      const std::shared_ptr<ClassInfo> c = classByName(n);
      if (bool(c) != classes) continue;
      if (classes)
        v.push_back(metaclass(n, c).object());
      else
        v.push_back(metaObject("meta.function", n.substr(n.rfind('.') + 1), nullptr));
    }
    return metaArray(classes ? "meta.class" : "meta.function", std::move(v));
  };
  o->made = {{"ClassList", [pick] { return pick(true); }},
             {"FunctionList", [pick] { return pick(false); }},
             {"PackageList",
              [this, packages] {
                std::vector<ObjectPtr> v;
                for (const std::string& n : packages) v.push_back(metaPackage(n).object());
                return metaArray("meta.package", std::move(v));
              }},
             {"ContainingPackage", [this, name] { return metaPackageOf(name); }}};
  return Array::object(o);
}

template <typename Config>
Array Interpreter<Config>::addProperty(const Array& objects, const std::string& name) {
  std::vector<ObjectPtr> made;
  const auto fail = [&](const std::string& why, const char* id) {
    internal::raise("addprop: " + why, std::string("EigenKleid:class:") + id);
  };
  if (!internal::Lib<Config>::isName(name))
    fail("'" + name + "' is not a valid name of a property", "invalidPropertyName");
  if (!objectOf(objects)) fail("an object whose class derives from dynamicprops is needed", "noDynamicProperties");
  for (const ObjectPtr& p : objects.template data<ObjectPtr>()) {
    auto& o = static_cast<internal::ClassObject&>(*p);
    checkValid(o);
    const auto c = std::static_pointer_cast<ClassInfo>(o.cls);
    if (!c->ancestors.count("dynamicprops"))
      fail("class '" + c->name + "' does not derive from dynamicprops", "noDynamicProperties");
    if (c->find(name) >= 0 || c->constants.count(name) || methodOf(*c, name))
      fail("class '" + c->name + "' already has a member '" + name + "'", "propertyInUse");
    auto d = std::make_shared<ClassInfo>(*c);
    d->plain = c->plain ? c->plain : c;
    d->before = c;
    auto property = std::make_shared<DynamicProperty>();
    property->declaration.name = name;
    property->decl = &property->declaration;
    property->attrs = &property->attributes;
    property->owner = static_cast<ClassInfo*>(d->plain.get());
    property->state = 2;
    d->propNames.push_back(name);
    d->shown.push_back(name);
    d->props.push_back(property);
    o.values.push_back(Array());
    o.cls = d;
    auto m = metaObject("meta.DynamicProperty", name, nullptr);
    m->values.emplace_back("GetAccess", Array::chars("public"));
    m->values.emplace_back("SetAccess", Array::chars("public"));
    m->values.emplace_back("Hidden", Array::logical(false));
    const std::weak_ptr<ClassInfo> own = d;
    m->change = [property, own, name](const std::string& what, const Array& v) {
      if (what == "Description" || what == "DetailedDescription") return true;
      if (what == "Hidden") {
        property->hidden = internal::Ops<Config>::isTrue(v);
        if (const auto k = own.lock()) {
          auto& s = k->shown;
          s.erase(std::remove(s.begin(), s.end(), name), s.end());
          if (!property->hidden) s.push_back(name);
        }
        return true;
      }
      if (what != "GetAccess" && what != "SetAccess") return false;
      const std::string kind = v.is(ClassId::Char) || v.is(ClassId::String) ? v.text() : "";
      if (kind != "public" && kind != "protected" && kind != "private")
        internal::raise("The access must be public, protected or private", "EigenKleid:class:badAccess");
      (what == "GetAccess" ? property->get : property->set).kind = kind == "public"    ? Access::Public
                                                                   : kind == "private" ? Access::Private
                                                                                       : Access::Protected;
      return true;
    };
    made.push_back(m);
  }
  return metaArray("meta.DynamicProperty", std::move(made));
}

}  // namespace EigenKleid

#endif  // EigenKleid_InterpreterMeta_H
