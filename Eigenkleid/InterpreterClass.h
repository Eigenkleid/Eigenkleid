// Eigenkleid: members of Interpreter<Config>: classdef classes and objects.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_InterpreterClass_H
#define Eigenkleid_InterpreterClass_H

#include "Interpreter.h"

namespace Eigenkleid {

template <typename Config>
std::vector<std::string> Interpreter<Config>::memberNames(const Array& a, bool methods) {
  ClassInfo* c = classOf(a);
  if (!c && (a.is(ClassId::Char) || a.is(ClassId::String))) c = classByName(a.text()).get();
  const auto& fromHandle = internal::handleMethods();
  if (!c && methods && (a.is(ClassId::Char) || a.is(ClassId::String)) && a.text() == "handle") return fromHandle;
  if (!c) internal::raise("The argument must be an object or the name of a class", "Eigenkleid:class:invalidType");
  std::vector<std::string> out;
  if (!methods) {
    for (const auto& p : orderedProperties(*c))
      if (p.second->get.kind == Access::Public && !p.second->hidden) out.push_back(p.first);
    return out;
  }
  std::set<std::string> names;
  if (c->ctorAccess.kind == Access::Public && !c->ctorHidden) names.insert(c->name);
  collectMethodNames(*c, names);
  if (c->handle) names.insert(fromHandle.begin(), fromHandle.end());
  return std::vector<std::string>(names.begin(), names.end());
}

template <typename Config>
Array Interpreter<Config>::copyObject(const Array& a) {
  internal::ClassObject* o = objectOf(a);
  if (!o) internal::raise("copy: the argument must be an object", "Eigenkleid:class:invalidType");
  if (!classOf(a)->copyable)
    internal::raise("copy: class " + a.className() + " is not copyable", "Eigenkleid:class:notCopyable");
  if (a.isEmpty()) return a;
  // The method copyElement of the class copies each element; that of matlab.mixin.Copyable copies only the values.
  const auto one = [&](const ObjectPtr& p) -> ObjectPtr {
    Values args{Array::object(p)};
    const Method* m = methodOf(*classOf(args[0]), "copyElement");
    if (!m || !m->fn || m->isStatic) return cloneObject(static_cast<internal::ClassObject&>(*p));
    const Values r = callUser(*m->fn, args, 1);
    if (r.empty() || !objectOf(r[0]) || r[0].numel() != 1)
      internal::raise("copy: the method copyElement of class " + a.className() + " must return one object",
                      "Eigenkleid:class:invalidType");
    return r[0].template data<ObjectPtr>()[0];
  };
  const std::vector<ObjectPtr> from = a.template data<ObjectPtr>();
  if (from.size() == 1) return Array::object(one(from[0]));
  std::vector<ObjectPtr> all;
  for (const ObjectPtr& p : from) all.push_back(one(p));
  return classArray(a.dims(), std::move(all));
}

template <typename Config>
Array Interpreter<Config>::structOf(const Array& a) {
  internal::ClassObject* o = objectOf(a);
  const ClassInfo& c = *classOf(a);
  if (c.fromStruct) {
    // Its own fields, and one field for each parent object.
    std::vector<std::string> names;
    Values values;
    for (size_t k = 0; k < c.props.size(); ++k)
      if (c.props[k]->owner == &c) {
        names.push_back(c.propNames[k]);
        values.push_back(o->values[k]);
      }
    for (const auto& p : c.supers) {
      names.push_back(p->name);
      values.push_back(parentPart(a, p));
    }
    Array s = Array::structArray({1, 1}, names);
    s.mutableStruct().values = std::move(values);
    return s;
  }
  Array s = Array::structArray({1, 1}, o->cls->propNames);
  s.mutableStruct().values = o->values;
  return s;
}

template <typename Config>
void Interpreter<Config>::checkAttributes(const std::string& cls, const std::vector<syntax::Attribute>& attrs,
                                          const std::set<std::string>& known, bool strict) {
  std::set<std::string> on;
  for (const syntax::Attribute& a : attrs) {
    if (strict && !known.count(a.name)) badClass(cls, "unknown attribute '" + a.name + "'");
    if (isAccessAttribute(a.name)) {
      if (a.negated || !a.value) badClass(cls, a.name + " needs a value");
      continue;
    }
    if (a.name == "InferiorClasses") {
      for (const Expr* e : listItems(a.value.get()))
        if (!e || e->kind != EK::MetaClass) badClass(cls, "InferiorClasses must be a list of ?Class items");
      continue;
    }
    if (a.value && a.value->kind == EK::Index) badClass(cls, "attribute values must not call functions");
    if (known.count(a.name) && attributeFlag(a)) on.insert(a.name);
  }
  if (on.count("Constant") && on.count("Dependent")) badClass(cls, "a property cannot be Constant and Dependent");
  if (on.count("Abstract") && on.count("Sealed")) badClass(cls, "a member cannot be Abstract and Sealed");
  for (const syntax::Attribute& a : attrs)
    if (isAccessAttribute(a.name) && on.count("Abstract") && accessOf(a).kind == Access::Private)
      badClass(cls, "an abstract member cannot be private");
}

template <typename Config>
std::vector<const syntax::Expr*> Interpreter<Config>::listItems(const Expr* e) {
  std::vector<const Expr*> out;
  if (e && (e->kind == EK::Cell || e->kind == EK::Matrix)) {
    for (const auto& row : static_cast<const syntax::MatrixExpr*>(e)->rows)
      for (const auto& x : row) out.push_back(x.get());
  } else {
    out.push_back(e);
  }
  return out;
}

template <typename Config>
void Interpreter<Config>::checkDefinition(const syntax::ClassDef& d, const std::string& cls, bool inFolder) {
  static const std::set<std::string> classAttrs = {"Abstract",    "AllowedSubclasses",   "ConstructOnLoad",
                                                   "Description", "DetailedDescription", "HandleCompatible",
                                                   "Hidden",      "InferiorClasses",     "Sealed"};
  static const std::set<std::string> propAttrs = {"AbortSet",
                                                  "Abstract",
                                                  "Access",
                                                  "Constant",
                                                  "Dependent",
                                                  "Description",
                                                  "GetAccess",
                                                  "GetObservable",
                                                  "Hidden",
                                                  "NonCopyable",
                                                  "PartialMatchPriority",
                                                  "SetAccess",
                                                  "SetObservable",
                                                  "Transient"};
  static const std::set<std::string> methodAttrs = {"Abstract", "Access", "Description", "Hidden", "Sealed", "Static"};
  // Test frameworks add their own attributes to the classes that derive from them.
  const bool strict = std::all_of(d.superclasses.begin(), d.superclasses.end(), [](const std::string& s) {
    return s == "handle" || s.compare(0, 13, "matlab.mixin.") == 0;
  });
  checkAttributes(cls, d.attrs, classAttrs, strict);
  std::set<std::string> props, methods, immutable;
  for (const auto& b : d.properties) {
    checkAttributes(cls, b.attrs, propAttrs, strict);
    bool fixed = false;
    for (const auto& a : b.attrs) {
      if (!isAccessAttribute(a.name)) continue;
      const bool im = accessOf(a).kind == Access::Immutable;
      if (im && a.name != "SetAccess") badClass(cls, "only SetAccess can be immutable");
      fixed = fixed || im;
    }
    for (const auto& p : b.decls) {
      if (p.name == d.name) badClass(cls, "property '" + p.name + "' has the name of the class");
      if (!props.insert(p.name).second) badClass(cls, "property '" + p.name + "' is defined twice");
      if (fixed) immutable.insert(p.name);
      if (p.hasDims && p.dims.size() < 2) badClass(cls, "the size of property '" + p.name + "' needs two dimensions");
      for (const auto& v : p.validators)
        if (v->kind == EK::AnonFn)
          badClass(cls, "a validator of property '" + p.name + "' must be a function name or a call");
    }
  }
  for (const auto& b : d.methods) {
    checkAttributes(cls, b.attrs, methodAttrs, strict);
    bool abstract = false;
    for (const auto& a : b.attrs) {
      abstract = abstract || (a.name == "Abstract" && attributeFlag(a));
      if (a.name == "Access" && accessOf(a).kind == Access::Immutable) badClass(cls, "a method cannot be immutable");
    }
    for (const auto& f : b.functions) {
      if (!methods.insert(f->name).second) badClass(cls, "method '" + f->name + "' is defined twice");
      if (props.count(f->name)) badClass(cls, "'" + f->name + "' is a property and a method");
      if (f->name.compare(0, 4, "set.") == 0 && immutable.count(f->name.substr(4)))
        badClass(cls, "the immutable property '" + f->name.substr(4) + "' cannot have a set method");
    }
    for (const auto& g : b.signatures) {
      if (g.name.find('.') != std::string::npos) badClass(cls, "'" + g.name + "' must be defined in the class file");
      if (!abstract && !inFolder) badClass(cls, "method '" + g.name + "' is declared but not defined");
    }
  }
  std::set<std::string> members;
  for (const auto& m : d.enumeration)
    if (!members.insert(m.name).second) badClass(cls, "enumeration member '" + m.name + "' is defined twice");
}

template <typename Config>
bool Interpreter<Config>::attributeFlag(const syntax::Attribute& a) {
  if (a.negated) return false;
  if (!a.value) return true;
  if (a.value->kind == EK::Ident) return static_cast<const syntax::IdentExpr*>(a.value.get())->name != "false";
  if (a.value->kind == EK::Number) return static_cast<const syntax::NumberExpr*>(a.value.get())->value != 0;
  return true;
}

template <typename Config>
void Interpreter<Config>::addClassNames(const Expr* e, std::set<std::string>& out) {
  if (!e) return;
  if (e->kind == EK::MetaClass) {
    const std::string& name = static_cast<const syntax::MetaClassExpr*>(e)->className;
    out.insert({name, internal::ownClassName(name)});
  }
  if (e->kind == EK::Cell || e->kind == EK::Matrix)
    for (const auto& row : static_cast<const syntax::MatrixExpr*>(e)->rows)
      for (const auto& x : row) addClassNames(x.get(), out);
}

template <typename Config>
typename Interpreter<Config>::Access Interpreter<Config>::accessOf(const syntax::Attribute& a) {
  Access r;
  std::string n;
  if (a.value && a.value->kind == EK::Ident) n = static_cast<const syntax::IdentExpr*>(a.value.get())->name;
  if (a.value && (a.value->kind == EK::Char || a.value->kind == EK::String))
    n = static_cast<const syntax::StringExpr*>(a.value.get())->value;
  if (n == "private") {
    r.kind = Access::Private;
  } else if (n == "protected") {
    r.kind = Access::Protected;
  } else if (n == "immutable") {
    r.kind = Access::Immutable;
  } else if (n.empty()) {
    r.kind = Access::List;
    for (const Expr* e : listItems(a.value.get())) {
      if (e && e->kind != EK::MetaClass)
        internal::raise("An access list must have ?Class items", "Eigenkleid:class:badAccess");
      addClassNames(e, r.classes);
    }
  } else if (n != "public") {
    internal::raise("Invalid access value '" + n + "'", "Eigenkleid:class:badAccess");
  }
  return r;
}

template <typename Config>
bool Interpreter<Config>::addsProperty(const ClassInfo& c, const std::string& name, const Property& p) {
  for (size_t k = 0; k < c.props.size(); ++k)
    if (c.propNames[k] == name && (c.props[k] == nullptr || c.props[k].get() == &p ||
                                   (c.props[k]->get.kind != Access::Private && p.get.kind != Access::Private)))
      return false;
  return true;
}

template <typename Config>
int Interpreter<Config>::propertyIndex(const ClassInfo& c, const std::string& name) const {
  const ClassInfo* now = currentClass();
  int best = -1;
  for (size_t k = 0; k < c.props.size(); ++k) {
    if (c.propNames[k] != name) continue;
    const bool isPrivate = c.props[k]->get.kind == Access::Private;
    if (isPrivate && now && c.props[k]->owner->name == now->name) return int(k);
    if (best < 0 || !isPrivate) best = int(k);
  }
  return best;
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::ClassInfo> Interpreter<Config>::defineClass(
    std::shared_ptr<const syntax::Program> prog, const syntax::ClassDef& def, const std::string& name,
    const std::string& file) {
  auto old = m_classes.find(name);
  if (old != m_classes.end() && old->second->def == &def) return old->second;
  if (!m_definingClasses.insert(name).second)
    internal::raise("Class '" + name + "' is its own superclass", "Eigenkleid:class:cyclicInheritance");
  struct Done {
    std::set<std::string>& s;
    const std::string& n;
    ~Done() { s.erase(n); }
  } done{m_definingClasses, name};
  const bool inFolder = std::filesystem::path(file).parent_path().filename().string().substr(0, 1) == "@";
  checkDefinition(def, name, inFolder);
  auto c = std::make_shared<ClassInfo>();
  m_linkedClasses.add(c);
  c->name = name;
  c->def = &def;
  c->enumeration = !def.enumeration.empty();
  c->owner = prog;
  c->file = file;
  c->ancestors.insert(name);
  std::set<std::string> abstractNames;
  for (const syntax::Attribute& a : def.attrs) {
    if (a.name == "Abstract") c->abstract = attributeFlag(a);
    if (a.name == "HandleCompatible") continue;
    if (a.name == "InferiorClasses") addClassNames(a.value.get(), c->inferior);
  }
  for (const std::string& s : def.superclasses) {
    if (s == "handle" || s == "dynamicprops" || s == "matlab.mixin.Copyable" || s == "matlab.mixin.SetGet") {
      c->handle = true;
      c->ancestors.insert("handle");
      c->ancestors.insert(s);
      c->copyable = c->copyable || s == "matlab.mixin.Copyable";
      continue;
    }
    if (s.compare(0, 13, "matlab.mixin.") == 0) {
      c->ancestors.insert(s);
      continue;
    }
    ClassId builtin;
    if (internal::Lib<Config>::classFromName(s, builtin) && (isNumericClass(builtin) || builtin == ClassId::Logical ||
                                                             (builtin == ClassId::Char && def.enumeration.empty()))) {
      if (c->hasBase) badClass(name, "only one builtin class can be a superclass");
      c->hasBase = true;
      c->wraps = def.enumeration.empty();
      c->base = builtin;
      c->ancestors.insert(s);
      if (isNumericClass(builtin)) c->ancestors.insert("numeric");
      if (isFloatClass(builtin)) c->ancestors.insert("float");
      if (isIntegerClass(builtin)) c->ancestors.insert("integer");
      continue;
    }
    if (internal::Lib<Config>::classFromName(s, builtin))
      internal::raise("Class '" + name + "' derives from the builtin class " + s + ", which is not supported",
                      "Eigenkleid:class:notSupported");
    std::shared_ptr<ClassInfo> p = classByName(s);
    if (!p)
      internal::raise("The superclass '" + s + "' of class '" + name + "' was not found",
                      "Eigenkleid:class:noSuperclass");
    if (p->fromStruct) badClass(name, "the superclass '" + s + "' is not made with classdef");
    for (const syntax::Attribute& a : p->def->attrs)
      if (a.name == "Sealed" && attributeFlag(a))
        internal::raise("Class '" + s + "' is sealed and cannot be a superclass", "Eigenkleid:class:sealed");
    c->supers.push_back(p);
    if (p->hasBase) {
      if (c->hasBase) badClass(name, "only one superclass can derive from a builtin class");
      c->hasBase = true;
      c->wraps = def.enumeration.empty();
      c->base = p->base;
    }
    c->handle = c->handle || p->handle;
    c->copyable = c->copyable || p->copyable;
    c->ancestors.insert(p->ancestors.begin(), p->ancestors.end());
    for (size_t k = 0; k < p->props.size(); ++k)
      if (addsProperty(*c, p->propNames[k], *p->props[k])) {
        c->propNames.push_back(p->propNames[k]);
        c->props.push_back(p->props[k]);
      } else if (!p->props[k]->abstract) {  // it fills an abstract property of another superclass
        for (size_t j = 0; j < c->props.size(); ++j)
          if (c->propNames[j] == p->propNames[k] && c->props[j]->abstract) c->props[j] = p->props[k];
      }
    c->constants.insert(p->constants.begin(), p->constants.end());
  }
  if (const std::string mixin = "matlab.mixin.Heterogeneous";
      c->ancestors.count(mixin) && !c->wraps && !c->enumeration) {
    std::vector<ClassInfo*> line{c.get()};
    for (size_t k = 0; k < line.size(); ++k)
      for (const std::shared_ptr<ClassInfo>& p : line[k]->supers)
        if (p->ancestors.count(mixin) && std::find(line.begin(), line.end(), p.get()) == line.end())
          line.push_back(p.get());
    c->mixers.assign(line.begin(), line.end());
  }
  for (const auto& block : def.properties) {
    Property proto;
    proto.owner = c.get();
    proto.attrs = &block.attrs;
    for (const syntax::Attribute& a : block.attrs) {
      if (a.name == "Constant") proto.constant = attributeFlag(a);
      if (a.name == "Dependent") proto.dependent = attributeFlag(a);
      if (a.name == "Abstract") proto.abstract = attributeFlag(a);
      if (a.name == "Hidden") proto.hidden = attributeFlag(a);
      if (a.name == "Access") proto.get = proto.set = accessOf(a);
      if (a.name == "GetAccess") proto.get = accessOf(a);
      if (a.name == "SetAccess") proto.set = accessOf(a);
    }
    for (const syntax::Declaration& d : block.decls) {
      auto p = std::make_shared<Property>(proto);
      p->decl = &d;
      if (p->constant) {
        c->constants[d.name] = p;
        continue;
      }
      size_t at = c->props.size();
      for (size_t k = 0; k < c->props.size(); ++k) {
        const Property& q = *c->props[k];
        if (c->propNames[k] != d.name) continue;
        if (q.owner == c.get())
          internal::raise("Property '" + d.name + "' is defined twice", "Eigenkleid:class:duplicateProperty");
        if (q.abstract && p->get.kind != q.get.kind) badClass(name, "property '" + d.name + "' must keep its access");
        if (q.abstract) {
          at = k;
          p->inherited = q.decl;
        }
        if (!q.abstract && q.get.kind != Access::Private)
          internal::raise("Property '" + d.name + "' is already defined in class '" + q.owner->name + "'",
                          "Eigenkleid:class:duplicateProperty");
      }
      if (at == c->props.size()) {
        c->propNames.push_back(d.name);
        c->props.push_back(p);
      } else {
        c->props[at] = p;
      }
    }
  }
  for (size_t k = 0; k < c->props.size(); ++k) {
    if (c->props[k]->get.kind == Access::Public && !c->props[k]->hidden) c->shown.push_back(c->propNames[k]);
    if (c->props[k]->abstract) c->abstract = true;
  }
  if (c->hasBase && c->handle) badClass(name, "a class that derives from a builtin class cannot be a handle class");
  if (c->hasBase && !c->wraps && !c->props.empty())
    badClass(name, "an enumeration based on a builtin class cannot have properties");
  // Local functions of the file, and the methods.
  std::vector<std::shared_ptr<UserFunction>> made;
  std::unordered_map<std::string, std::shared_ptr<UserFunction>> locals;
  auto make = [&](const syntax::FunctionDef* f) {
    std::vector<const syntax::FunctionDef*> all;
    collectFunctions(f, all);
    std::shared_ptr<UserFunction> first;
    for (const syntax::FunctionDef* g : all) {
      auto u = std::make_shared<UserFunction>();
      m_linkedFunctions.add(u);
      u->def = g;
      u->owner = prog;
      u->file = file;
      u->cls = c.get();
      made.push_back(u);
      if (!first) first = u;
    }
    return first;
  };
  for (const auto& f : prog->functions) locals[f->name] = make(f.get());
  for (const auto& block : def.methods) {
    Method proto;
    proto.attrs = &block.attrs;
    for (const syntax::Attribute& a : block.attrs) {
      if (a.name == "Static") proto.isStatic = attributeFlag(a);
      if (a.name == "Abstract") proto.abstract = attributeFlag(a);
      if (a.name == "Hidden") proto.hidden = attributeFlag(a);
      if (a.name == "Access") proto.access = accessOf(a);
    }
    for (const auto& f : block.functions) {
      Method m = proto;
      m.fn = make(f.get());
      if (f->name == def.name) {
        if (f->outputs.empty())
          internal::raise("The constructor of class '" + name + "' must return the object",
                          "Eigenkleid:class:badConstructor");
        c->ctor = m.fn;
        c->ctorAccess = m.access;
        c->ctorHidden = m.hidden;
        std::set<std::string> names;
        internal::collectNames(f->body, names);
        for (const std::string& n : names)
          if (n[0] == '@') c->ctorCalls.insert(n.substr(1));
      } else {
        c->methods[f->name] = m;
      }
    }
    for (const auto& g : block.signatures) c->methods[g.name] = proto;
  }
  for (const auto& u : made)
    for (const auto& l : locals) u->locals.insert(l);
  linkNested(made);
  c->fileFunctions = std::move(locals);
  // Attributes of methods in the @class folder come from their signatures.
  for (auto& kv : c->methods)
    if (!kv.second.fn && !kv.second.abstract) {
      kv.second.fn = methodFile(*c, kv.first);
    }
  checkInheritance(*c);
  if (!c->abstract) c->abstract = hasAbstractMethod(*c);
  m_classes[name] = c;
  lookupChanged();
  return c;
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::ClassInfo> Interpreter<Config>::structClass(
    const std::string& name, const std::vector<std::string>& fields,
    const std::vector<std::shared_ptr<ClassInfo>>& parents, UserFunction& ctor) {
  const auto bind = [&](ClassInfo* c) {
    if (ctor.cls != c) lookupChanged();  // the private functions that it calls belong to the class now
    ctor.cls = c;
    for (auto& l : ctor.locals) l.second->cls = c;
  };
  std::vector<std::shared_ptr<ClassInfo>>& known = m_structClasses[name];
  if (!known.empty() && known.back()->file == ctor.file) {
    const std::shared_ptr<ClassInfo>& c = known.back();
    bool names = c->supers.size() == parents.size(), same = names;
    for (size_t k = 0; names && k < parents.size(); ++k) {
      names = c->supers[k]->name == parents[k]->name;
      same = same && c->supers[k] == parents[k];
    }
    if (ownFields(*c) != fields || !names)
      internal::raise("class: the fields and parents of class '" + name + "' must stay the same until 'clear classes'",
                      "Eigenkleid:class:fieldMismatch");
    if (same) {
      bind(c.get());
      return c;
    }
  }
  auto prog = std::make_shared<syntax::Program>();
  auto def = std::make_unique<syntax::ClassDef>();
  def->name = name;
  def->properties.emplace_back();
  for (const std::string& f : fields) {
    def->properties[0].decls.emplace_back();
    def->properties[0].decls.back().name = f;
  }
  auto c = std::make_shared<ClassInfo>();
  m_linkedClasses.add(c);
  c->name = name;
  c->fromStruct = true;
  c->def = def.get();
  c->file = ctor.file;
  c->ancestors.insert(name);
  for (const auto& p : parents) {
    c->supers.push_back(p);
    c->ancestors.insert(p->ancestors.begin(), p->ancestors.end());
    for (size_t k = 0; k < p->props.size(); ++k)
      if (std::find(c->props.begin(), c->props.end(), p->props[k]) == c->props.end()) {
        c->propNames.push_back(p->propNames[k]);
        c->props.push_back(p->props[k]);
      }
  }
  for (const syntax::Declaration& d : def->properties[0].decls) {
    auto p = std::make_shared<Property>();
    p->decl = &d;
    p->owner = c.get();
    p->get.kind = p->set.kind = Access::Private;
    c->propNames.push_back(d.name);
    c->props.push_back(p);
  }
  const auto order = m_priorities.find(name);
  if (order != m_priorities.end()) {
    c->inferior = order->second.first;
    c->superior = order->second.second;
  }
  prog->classes.push_back(std::move(def));
  c->owner = prog;
  bind(c.get());
  known.push_back(c);
  return c;
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::ownFields(const ClassInfo& c) {
  std::vector<std::string> names;
  for (size_t k = 0; k < c.props.size(); ++k)
    if (c.props[k]->owner == &c) names.push_back(c.propNames[k]);
  return names;
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::ClassInfo> Interpreter<Config>::superOf(const ClassInfo& c,
                                                                                      const std::string& name) {
  for (const auto& s : c.supers) {
    if (s->name == name || s->name == internal::ownClassName(name)) return s;
    if (auto found = superOf(*s, name)) return found;
  }
  return nullptr;
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::ClassInfo> Interpreter<Config>::ownClass(const ClassInfo& c) {
  if (!c.fromStruct) return classByName(c.name);
  indexPath();
  const auto file = m_classFolders.find(c.name);
  if (file == m_classFolders.end()) return nullptr;
  const auto loaded = m_userFunctions.find(c.name);
  std::shared_ptr<UserFunction> ctor;
  Resolved r;
  if (loaded != m_userFunctions.end() && loaded->second->file == file->second)
    ctor = loaded->second;
  else
    ctor = functionFromFile(file->second, c.name, r);
  if (!ctor) return nullptr;
  std::vector<std::shared_ptr<ClassInfo>> parents;
  for (const auto& p : c.supers) {
    parents.push_back(ownClass(*p));
    if (!parents.back()) return nullptr;
  }
  return structClass(c.name, ownFields(c), parents, *ctor);
}

template <typename Config>
Array Interpreter<Config>::objectFromStruct(const Array& s, const std::string& name, const Values& parents) {
  UserFunction* fn = frame().fn;
  if (!fn || !fn->def || fn->def->name != name ||
      std::filesystem::path(fn->file).parent_path().filename().string() != "@" + name)
    internal::raise(
        "class: objects of class '" + name + "' are made only in its constructor @" + name + "/" + name + ".m",
        "Eigenkleid:class:notConstructor");
  if (s.is(ClassId::Struct) && s.numel() != 1 && parents.empty()) {  // a struct array gives an array of objects
    std::vector<ObjectPtr> all;
    for (Eigen::Index k = 0; k < s.numel(); ++k)
      all.push_back(objectFromStruct(I::gather(s, std::vector<Eigen::Index>{k}, {1, 1}), name, parents).object());
    if (!all.empty()) return classArray(s.dims(), std::move(all));
  }
  if (!s.is(ClassId::Struct) || s.numel() != 1)
    internal::raise("class: the first argument must be a scalar struct", "Eigenkleid:class:invalidType");
  for (const Array& p : parents)
    if (!classOf(p) || p.numel() != 1 || !classOf(p)->fromStruct)
      internal::raise("class: a parent must be one object of a class made with class(struct, name)",
                      "Eigenkleid:class:invalidParent");
  std::vector<std::shared_ptr<ClassInfo>> supers;
  for (const Array& p : parents) supers.push_back(std::static_pointer_cast<ClassInfo>(objectOf(p)->cls));
  const std::shared_ptr<ClassInfo> c = structClass(name, s.structData().fields, supers, *fn);
  auto o = std::make_shared<internal::ClassObject>();
  o->cls = c;
  o->values.resize(c->props.size());
  for (size_t k = 0; k < c->props.size(); ++k)
    if (c->props[k]->owner == c.get())
      o->values[k] = s.structData().values[size_t(s.structData().find(c->propNames[k]))];
  Array a = Array::object(o);
  for (size_t k = parents.size(); k-- > 0;) setParentPart(a, *c->supers[k], parents[k]);
  return a;
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::ClassInfo> Interpreter<Config>::parentClass(
    const ClassInfo& c, const std::string& name) const {
  const ClassInfo* now = currentClass();
  if (!c.fromStruct || !now || now->name != c.name) return nullptr;
  for (const auto& p : c.supers)
    if (p->name == name) return p;
  return nullptr;
}

template <typename Config>
Array Interpreter<Config>::parentPart(const Array& a, const std::shared_ptr<ClassInfo>& parent) {
  const ClassInfo& c = *classOf(a);
  auto o = std::make_shared<internal::ClassObject>();
  o->cls = parent;
  for (const auto& p : parent->props) {
    const auto at = std::find(c.props.begin(), c.props.end(), p) - c.props.begin();
    o->values.push_back(objectOf(a)->values[size_t(at)]);
  }
  return Array::object(o);
}

template <typename Config>
void Interpreter<Config>::setParentPart(Array& a, const ClassInfo& parent, const Array& value) {
  if (!sameClass(classOf(value), &parent) || value.numel() != 1)
    internal::raise("The parent part must be one object of class '" + parent.name + "'",
                    "Eigenkleid:class:invalidParent");
  const ClassInfo& c = *classOf(a);
  const std::vector<Array> values = objectOf(value)->values;
  internal::ClassObject& o = ownObject(a);
  for (size_t k = 0; k < parent.props.size(); ++k)
    o.values[size_t(std::find(c.props.begin(), c.props.end(), parent.props[k]) - c.props.begin())] = values[k];
}

template <typename Config>
void Interpreter<Config>::checkInheritance(ClassInfo& c) {
  if (c.supers.size() > 1) {
    std::map<std::string, std::pair<const UserFunction*, const Property*>> seen;
    for (const auto& s : c.supers) {
      std::set<std::string> names;
      collectMethodNames(*s, names);
      for (const std::string& n : names) {
        const Method* m =
            n == s->name || c.methods.count(n) || m_methods.count(c.name + "/" + n) ? nullptr : methodOf(*s, n);
        if (!m || !m->fn) continue;
        auto it = seen.emplace(n, std::make_pair(m->fn.get(), nullptr));
        const Method* now = methodOf(c, n);
        if (!it.second && it.first->second.first != m->fn.get() && !overrides(*now, *m) && now->fn != m->fn)
          badClass(c.name, "method '" + n + "' comes from two superclasses");
      }
      for (size_t k = 0; k < s->props.size(); ++k) {
        const Property& p = *s->props[k];
        if (p.get.kind == Access::Private || p.abstract || p.owner == nullptr) continue;
        auto it = seen.emplace(s->propNames[k], std::make_pair(nullptr, &p));
        if (!it.second && it.first->second.second != &p)
          badClass(c.name, "'" + s->propNames[k] + "' comes from two superclasses");
      }
    }
  }
  if (c.file.empty()) return;
  for (const auto& block : c.def->methods)
    for (const auto& f : block.functions) {
      auto m = m_methods.find(c.name + "/" + f->name);
      if (m != m_methods.end() && m->second != c.file)
        badClass(c.name, "method '" + f->name + "' is defined in the class file and in its own file");
    }
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::UserFunction> Interpreter<Config>::methodFile(ClassInfo& c,
                                                                                            const std::string& name) {
  auto m = m_methods.find(c.name + "/" + name);
  if (m == m_methods.end() || m->second == c.file) return nullptr;
  Resolved r;
  std::shared_ptr<UserFunction> f = functionFromFile(m->second, name, r);
  if (f) {
    f->cls = &c;
    for (auto& l : f->locals) l.second->cls = &c;
  }
  return f;
}

template <typename Config>
const typename Interpreter<Config>::Method* Interpreter<Config>::methodOf(ClassInfo& c, const std::string& name) {
  auto it = c.methods.find(name);
  if (it != c.methods.end()) return &it->second;
  if (auto f = methodFile(c, name)) {
    Method m;
    m.fn = f;
    return &(c.methods[name] = m);
  }
  const Method* found = nullptr;
  for (const auto& s : c.supers)
    if (const Method* m = name == s->name ? nullptr : methodOf(*s, name))
      if (!found || found->abstract || overrides(*m, *found)) found = m;
  return found;
}

template <typename Config>
void Interpreter<Config>::collectMethodNames(ClassInfo& c, std::set<std::string>& names) {
  for (const auto& m : c.methods)
    if (m.second.access.kind == Access::Public && !m.second.hidden && m.first.find('.') == std::string::npos)
      names.insert(m.first);
  for (const auto& m : m_methods)
    if (m.first.compare(0, c.name.size() + 1, c.name + "/") == 0) names.insert(m.first.substr(c.name.size() + 1));
  for (const auto& s : c.supers) collectMethodNames(*s, names);
}

template <typename Config>
bool Interpreter<Config>::hasAbstractMethod(ClassInfo& c) {
  std::function<bool(ClassInfo&)> open = [&](ClassInfo& s) {
    for (const auto& m : s.methods)
      if (m.second.abstract) {
        const Method* now = methodOf(c, m.first);
        if (!now || now->abstract) return true;
      }
    return std::any_of(s.supers.begin(), s.supers.end(), [&](const auto& p) { return open(*p); });
  };
  return open(c);
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::propertiesWith(const Array& a, const std::string& attribute) {
  std::vector<std::string> out;
  if (const ClassInfo* c = classOf(a))
    for (size_t k = 0; k < c->props.size(); ++k)
      if (hasAttribute(c->props[k]->attrs, attribute.c_str())) out.push_back(c->propNames[k]);
  return out;
}

template <typename Config>
Array Interpreter<Config>::baseValue(const Array& a) {
  const ClassInfo& c = *classOf(a);
  if (c.wraps) return objectOf(a)->base;
  std::vector<Array> v;
  if (!a.isEmpty())
    for (const ObjectPtr& p : a.template data<ObjectPtr>()) {
      v.push_back(static_cast<internal::ClassObject&>(*p).base);
      if (v.back().isEmpty()) internal::raise("The object has no value yet", "Eigenkleid:class:enumeration");
    }
  if (v.empty()) return Array::zeros(c.base, a.dims());
  Array r = O::cat(2, v);
  r.reshape(a.dims());
  return r;
}

template <typename Config>
const std::set<std::string>& Interpreter<Config>::objectBuiltins() {
  static const std::set<std::string> names = {
      "class",    "isa",      "isobject", "size",      "numel",       "length",   "ndims",      "isempty",
      "isscalar", "isvector", "isrow",    "iscolumn",  "ismatrix",    "char",     "string",     "cellstr",
      "disp",     "display",  "isequal",  "eq",        "ne",          "struct",   "fieldnames", "properties",
      "methods",  "ismethod", "isprop",   "metaclass", "horzcat",     "vertcat",  "cat",        "repmat",
      "reshape",  "subsref",  "subsasgn", "builtin",   "deal",        "cellfun",  "arrayfun",   "feval",
      "isstruct", "iscell",   "ischar",   "isstring",  "num2cell",    "cell2mat", "isKey",      "dictionary",
      "whos",     "assert",   "end",      "isenum",    "enumeration", "sprintf",  "fprintf",    "error",
      "warning",  "strcmp",   "strcmpi",  "strncmp",   "strncmpi"};
  return names;
}

template <typename Config>
const std::set<std::string>& Interpreter<Config>::wrapperBuiltins() {
  // Questions about the object, functions for its class, and functions that keep or pass on their arguments.
  static const std::set<std::string> names = {"class",      "isa",         "isobject",   "disp",       "display",
                                              "struct",     "fieldnames",  "properties", "methods",    "ismethod",
                                              "isprop",     "metaclass",   "horzcat",    "vertcat",    "cat",
                                              "subsref",    "subsasgn",    "builtin",    "deal",       "feval",
                                              "isstruct",   "iscell",      "isstring",   "whos",       "assignin",
                                              "cellfun",    "cell2struct", "parfeval",   "isKey",      "containers.Map",
                                              "dictionary", "setfield",    "end",        "copy",       "isvalid",
                                              "size",       "numel",       "set",        "setappdata", "inputname"};
  return names;
}

template <typename Config>
Array Interpreter<Config>::withBase(const Array& a, Array value, const char* what) {
  if (!classOf(a)->props.empty())
    internal::raise("Class '" + a.className() + "' has properties, so it must define " + what + " itself",
                    "Eigenkleid:class:notSupported");
  std::shared_ptr<internal::ClassObject> o = cloneObject(*objectOf(a));
  o->base = std::move(value);
  return Array::object(o);
}

template <typename Config>
bool Interpreter<Config>::hasAccess(const Access& a, ClassInfo* owner) {
  if (a.kind == Access::Public) return true;
  ClassInfo* now = currentClass();
  bool ok = now && owner && now->name == owner->name;
  if (a.kind == Access::Protected)
    ok = now && owner && (now->ancestors.count(owner->name) || owner->ancestors.count(now->name));
  if (a.kind == Access::List && now)
    ok = ok || std::any_of(a.classes.begin(), a.classes.end(), [&](const auto& n) { return now->ancestors.count(n); });
  if (a.kind == Access::Immutable) ok = ok && frame().fn && frame().fn == owner->ctor.get();
  return ok;
}
template <typename Config>
void Interpreter<Config>::checkAccess(const Access& a, ClassInfo* owner, const char* what, const std::string& name) {
  if (!hasAccess(a, owner))
    internal::raise(
        std::string("No access to the ") + what + " '" + name + "'" + (owner ? " of class '" + owner->name + "'" : ""),
        "Eigenkleid:class:accessDenied");
}

template <typename Config>
const Array& Interpreter<Config>::defaultValue(Property& p) {
  if (p.state == 2) return p.value;
  if (p.state == 1)
    internal::raise("The default value of property '" + p.decl->name + "' refers to itself",
                    "Eigenkleid:class:defaultCycle");
  p.state = 1;
  struct Reset {
    int& s;
    ~Reset() { s = s == 1 ? 0 : s; }
  } reset{p.state};
  inPropertyFrame(p, nullptr, [&] {
    Array v;
    const syntax::Declaration& d = *p.decl;
    ClassId c = ClassId::Double;
    if (d.defaultValue) {
      v = evalExpr(d.defaultValue.get());
      varRef(d.name) = v;
    } else {
      Dims size{0, 0};
      if (d.hasDims) {
        size.clear();
        for (const auto& e : d.dims) {
          double n = e->kind == EK::Colon ? 0 : evalExpr(e.get()).scalarDouble();
          if (!(n >= 0) || n != std::floor(n) || n >= 9223372036854775808.0)
            badClass(p.owner->name, "the size of property '" + d.name + "' is not valid");
          size.push_back(Eigen::Index(n));
        }
      }
      if (d.className.empty() || internal::Lib<Config>::classFromName(d.className, c)) {
        if (c == ClassId::FunctionHandle && internal::numelOf(size) > 0)
          badClass(p.owner->name, "property '" + d.name + "' needs a default value");
        v = Array::zeros(c == ClassId::FunctionHandle ? ClassId::Double : c, size);
      } else if (std::shared_ptr<ClassInfo> k = classByName(d.className)) {
        if (k->abstract && internal::numelOf(size) > 0)
          badClass(p.owner->name, "property '" + d.name + "' needs a default value");
        if (internal::numelOf(size) == 0) {
          v = Array::objectsLike(std::make_shared<internal::ClassObject>()->withClass(k), size);
        } else {
          std::vector<ObjectPtr> all;
          for (Eigen::Index n = 0; n < internal::numelOf(size); ++n) {
            Values none;
            all.push_back(k->def->enumeration.empty() ? construct(*k, none).object()
                                                      : enumMember(*k, k->def->enumeration[0].name).object());
          }
          v = classArray(size, std::move(all));
        }
      } else if (d.className == "containers.Map" && !d.hasDims) {
        Values none;
        v = callFunction("containers.Map", none, 1, d.loc).at(0);
      } else if (!isKnownClass(d.className)) {
        badClass(p.owner->name, "property '" + d.name + "' has the unknown class '" + d.className + "'");
      }
      varRef(d.name) = v;
    }
    if (d.defaultValue || !d.validators.empty() || p.inherited) validateProperty(p, v);
    p.value = v;
    return 0;
  });
  p.state = 2;
  return p.value;
}

template <typename Config>
std::shared_ptr<internal::ClassObject> Interpreter<Config>::cloneObject(const internal::ClassObject& o) {
  auto n = std::make_shared<internal::ClassObject>();
  n->cls = o.cls;
  n->values = o.values;
  n->base = o.base;
  n->queue = o.queue;
  n->wantsDelete = o.wantsDelete;
  if (n->cls->handle) watch(n);
  return n;
}

template <typename Config>
Array Interpreter<Config>::newObject(const std::shared_ptr<ClassInfo>& c) {
  if (c->abstract)
    internal::raise("Class '" + c->name + "' is abstract and cannot have objects", "Eigenkleid:class:abstract");
  auto o = std::make_shared<internal::ClassObject>();
  o->cls = c;
  if (c->wraps) o->base = Array::zeros(c->base, {0, 0});
  for (const auto& p : c->props) o->values.push_back(p->dependent ? Array() : defaultValue(*p));
  if (c->handle) {
    const Method* d = methodOf(*c, "delete");
    o->wantsDelete = d && d->fn;
    o->queue = m_cleanups;
    watch(o);
  }
  return Array::object(o);
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::construct(ClassInfo& c, Values& args, int nargout) {
  if (c.fromStruct) return callFunction(c.name, args, nargout, {});
  if (!c.def->enumeration.empty() && args.size() == 1) return {enumValues(c, args[0])};
  if (!c.def->enumeration.empty())
    internal::raise("Objects of the enumeration class '" + c.name + "' are its members",
                    "Eigenkleid:class:enumeration");
  if (args.size() == 1 && sameClass(classOf(args[0]), &c) && !c.ctor) return {args[0]};
  checkAccess(c.ctorAccess, &c, "constructor", c.name);
  Array o = newObject(c.shared_from_this());
  Values more;
  runConstructor(c, o, args, nargout, &more);
  more.insert(more.begin(), o);
  if (nargout > int(more.size())) internal::raise("Too many output arguments", "Eigenkleid:TooManyOutputs");
  return more;
}

template <typename Config>
void Interpreter<Config>::runConstructor(ClassInfo& c, Array& o, Values& args, int nargout, Values* more) {
  if (!c.ctor) {
    if (c.wraps && c.supers.empty()) return setBase(c, o, args);
    if (!args.empty() && c.supers.size() != 1)
      internal::raise("Too many input arguments for the constructor of class '" + c.name + "'",
                      "Eigenkleid:TooManyInputs");
    for (const auto& s : c.supers) runConstructor(*s, o, args);
    return;
  }
  Values none;
  for (const auto& s : c.supers)
    if (!c.ctorCalls.count(s->name)) runConstructor(*s, o, none);
  const std::shared_ptr<internal::ClassData> cls = objectOf(o)->cls;
  Values r = callUser(*c.ctor, args, std::max(nargout, 1), nullptr, &o);
  if (r.empty() || !objectOf(r[0]) || objectOf(r[0])->cls->origin() != cls->origin())
    internal::raise("The constructor of class '" + c.name + "' must return an object of the class",
                    "Eigenkleid:class:badConstructor");
  o = std::move(r[0]);
  if (more) more->assign(r.begin() + 1, r.end());
}

template <typename Config>
void Interpreter<Config>::superCall(const syntax::SuperRefExpr* e, Values& args, int nargout, Values& out) {
  ClassInfo* now = currentClass();
  if (now && now->hasBase && e->className == Eigenkleid::className(now->base)) {
    if (frame().fn == now->ctor.get() && frame().fn->def->outputs[0] == e->name) {
      setBase(*now, varRef(e->name), args);
      if (nargout > 0) out.push_back(varRef(e->name));
      return;
    }
    if (!findBuiltin(e->name))
      internal::raise("Class '" + e->className + "' has no method '" + e->name + "'", "Eigenkleid:class:noSuchMethod");
    if (!wrapperBuiltins().count(e->name))
      for (Array& a : args) a = hostValue(a);
    out = superBuiltin(e->name, args, nargout);
    return;
  }
  std::shared_ptr<ClassInfo> s;
  if (now && now->name != e->className &&
      (now->ancestors.count(e->className) || now->ancestors.count(internal::ownClassName(e->className)))) {
    if (e->className == "matlab.mixin.Copyable" && e->name == "copyElement" && args.size() == 1 && objectOf(args[0])) {
      out.push_back(Array::object(cloneObject(*objectOf(args[0]))));
      return;
    }
    if (e->className == "handle" || e->className.compare(0, 13, "matlab.mixin.") == 0) {
      if (Array* v = findVar(e->name)) out.push_back(*v);
      return;
    }
    s = superOf(*now, e->className);
  }
  if (!s)
    internal::raise("'" + e->className + "' is not a superclass of the running class",
                    "Eigenkleid:class:notSuperclass");
  if (frame().fn == now->ctor.get() && frame().fn->def->outputs[0] == e->name) {
    Array& v = varRef(e->name);
    Array o = std::move(v);
    runConstructor(*s, o, args);
    varRef(e->name) = o;
    if (nargout > 0) out.push_back(o);
    return;
  }
  const Method* m = methodOf(*s, e->name);
  if (!m || !m->fn) {
    out = superBuiltin(e->name, args, nargout);
    return;
  }
  checkAccess(m->access, m->fn->cls, "method", e->name);
  out = callUser(*m->fn, args, nargout);
}

template <typename Config>
void Interpreter<Config>::setBase(ClassInfo& c, internal::ClassObject& o, const Array& v) {
  if (!isArithmeticClass(v.classId()) || v.numel() != 1 || v.isComplex() || !o.base.isEmpty())
    internal::raise("The value of an enumeration member must be one real number, given once",
                    "Eigenkleid:class:enumeration");
  o.base = O::convert(v, c.base);
}

template <typename Config>
void Interpreter<Config>::setBase(ClassInfo& c, Array& o, const Values& args) {
  if (!c.wraps) {
    if (args.size() != 1)
      internal::raise("The value of an enumeration member must be one number", "Eigenkleid:class:enumeration");
    return setBase(c, *objectOf(o), args[0]);
  }
  if (args.size() > 1) internal::raise("Too many input arguments", "Eigenkleid:TooManyInputs");
  const Array v = args.empty() ? Array::zeros(c.base, {0, 0}) : hostValue(args[0]);
  if (!isArithmeticClass(v.classId()))
    internal::raise(
        "A value of class " + v.className() + " cannot be converted to " + std::string(Eigenkleid::className(c.base)),
        "Eigenkleid:class:invalidType");
  internal::ClassObject& now = ownObject(o);
  now.base = v.is(c.base) ? v : O::convert(v, c.base);
  o = Array::object(now.shared_from_this());
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::staticMember(
    ClassInfo& c, const std::vector<const syntax::IndexExpr*>& steps, size_t& first, int nargout) {
  const std::string name = steps[first]->field;
  const SourceLoc loc = steps[first]->loc;
  ++first;
  return atLoc(loc, [&]() -> Values {
    for (const auto& m : c.def->enumeration)
      if (m.name == name) return {enumMember(c, name)};
    auto p = c.constants.find(name);
    if (p != c.constants.end()) {
      checkAccess(p->second->get, p->second->owner, "property", name);
      return {defaultValue(*p->second)};
    }
    Values args;
    const auto* call =
        first < steps.size() && steps[first]->type == syntax::IndexType::Paren ? steps[first++] : nullptr;
    if (call) evalArgs(call->args, args);
    const Method* m = methodOf(c, name);
    if (m && m->isStatic) {
      requireBody(*m, name);
      checkAccess(m->access, m->fn->cls, "method", name);
      if (call) m_argExprs = &call->args;
      return callUser(*m->fn, args, first == steps.size() ? nargout : 1);
    }
    if (name == "empty") {
      return {emptyObject(c, args)};
    }
    internal::raise("Class '" + c.name + "' has no constant property or static method '" + name + "'",
                    "Eigenkleid:class:noSuchStatic");
  });
}

template <typename Config>
Array Interpreter<Config>::emptyObject(ClassInfo& c, const Values& args) {
  // An array of objects of classes that derive from c can start empty.
  if (c.abstract && c.mixers.empty())
    internal::raise("Class '" + c.name + "' is abstract", "Eigenkleid:class:abstract");
  std::vector<double> sizes;
  for (const Array& a : args) {
    if (!isArithmeticClass(a.classId()) || a.isComplex() || (args.size() > 1 && a.numel() > 1))
      internal::raise("Sizes must be real numbers", "Eigenkleid:class:emptyMustBeZero");
    if (a.isEmpty() && args.size() > 1) sizes.push_back(0);
    for (double x : a.template convertedTo<double>()) sizes.push_back(x > 0 ? x : x <= 0 ? 0 : x);
  }
  for (double x : sizes)
    if (x != std::floor(x) || x > 9e15)
      internal::raise("Sizes must be finite integers", "Eigenkleid:class:emptyMustBeZero");
  if (sizes.empty()) sizes = {0, 0};
  if (sizes.size() == 1) sizes.push_back(sizes[0]);
  const Dims d = internal::normalized(Dims(sizes.begin(), sizes.end()));
  if (internal::numelOf(d) != 0)
    internal::raise("At least one dimension must be zero", "Eigenkleid:class:emptyMustBeZero");
  auto o = std::make_shared<internal::ClassObject>();
  if (c.wraps) {
    o->base = Array::zeros(c.base, d);
    for (const auto& p : c.props) o->values.push_back(p->dependent ? Array() : defaultValue(*p));
  }
  return Array::objectsLike(o->withClass(c.shared_from_this()), d);
}

template <typename Config>
Array Interpreter<Config>::getProperty(const Array& v, int k) {
  internal::ClassObject& o = *objectOf(v);
  ClassInfo& c = *classOf(v);
  Property& p = *c.props[size_t(k)];
  checkValid(o);
  checkAccess(p.get, p.owner, "property", p.decl->name);
  const Method* g = p.accessorsKnown && !p.getter ? nullptr : methodOf(c, "get." + p.decl->name);
  p.getter = g != nullptr;
  p.accessorsKnown = true;
  if (g && !runningFunction(g->fn.get())) {
    Values args{v};
    Values r = callUser(*g->fn, args, 1);
    if (r.empty()) internal::raise("The get method of '" + p.decl->name + "' does not return a value");
    return r[0];
  }
  if (p.dependent && !g)
    internal::raise("The dependent property '" + p.decl->name + "' has no get method", "Eigenkleid:class:noGetMethod");
  return o.values[size_t(k)];
}

template <typename Config>
Array Interpreter<Config>::withGetters(const Array& v) {
  const internal::ClassObject* o = objectOf(v);
  if (!o || v.isEmpty() || v.template data<ObjectPtr>().size() != 1 || o->cls->wraps || o->cls->enumeration ||
      o->deleted)
    return v;
  ClassInfo& c = *classOf(v);
  std::shared_ptr<internal::ClassObject> shown;
  for (const std::string& name : c.shown) {
    const int k = c.find(name);
    if (k < 0 || !methodOf(c, "get." + name)) continue;
    if (!shown) {
      shown = std::make_shared<internal::ClassObject>();
      shown->cls = o->cls;
      shown->values = o->values;
    }
    try {
      shown->values[size_t(k)] = getProperty(v, k);
    } catch (const Error&) {
    }
  }
  return shown ? Array::object(shown) : v;
}

template <typename Config>
Array Interpreter<Config>::subscriptStruct(const Array& v, const std::vector<const syntax::IndexExpr*>& steps,
                                           size_t k) {
  Array s = Array::structArray({1, Eigen::Index(steps.size() - k)}, {"type", "subs"});
  std::vector<Array> values;
  const Dims dims = v.dims();
  const bool ownEnd = classOf(v) && methodOf(*classOf(v), "end");
  Dims size = dims;
  for (size_t j = k; j < steps.size(); ++j) {
    const syntax::IndexExpr* x = steps[j];
    if (x->type == syntax::IndexType::Field || x->type == syntax::IndexType::DynField) {
      values.push_back(Array::chars("."));
      values.push_back(Array::chars(fieldName(x)));
      continue;
    }
    if (j == k && !ownEnd && !x->args.empty() && classOf(v) && methodOf(*classOf(v), "size")) {
      std::vector<double> d = call("size", {v}).at(0).template convertedTo<double>();
      size.assign(d.begin(), d.end());
    }
    values.push_back(Array::chars(x->type == syntax::IndexType::Paren ? "()" : "{}"));
    std::vector<Array> subs;
    if (j > k && usesEnd(x->args)) {
      // The size of what the steps so far select.
      Array sofar = Array::structArray({1, Eigen::Index(j - k)}, {"type", "subs"});
      sofar.mutableStruct().values.assign(values.begin(), values.end() - 1);
      Values r = call("subsref", {v, sofar});
      if (!r.empty()) size = r[0].dims();
    }
    for (size_t i = 0; i < x->args.size(); ++i) {
      if (x->args[i]->kind == EK::Colon) {
        subs.push_back(Array::chars(":"));
        continue;
      }
      m_end.push_back(EndContext{&size, i, x->args.size(), ownEnd && j == k ? &v : nullptr});
      struct Pop {
        std::vector<EndContext>& e;
        ~Pop() { e.pop_back(); }
      } pop{m_end};
      evalMulti(x->args[i].get(), subs, 1);
    }
    values.push_back(Array::cellRow(std::move(subs)));
  }
  s.mutableStruct().values = std::move(values);
  return s;
}

template <typename Config>
bool Interpreter<Config>::usesEnd(const std::vector<syntax::ExprPtr>& args) {
  std::function<bool(const Expr*)> has = [&](const Expr* e) -> bool {
    if (!e) return false;
    switch (e->kind) {
      case EK::End:
        return true;
      case EK::Unary:
      case EK::Postfix:
        return has(static_cast<const syntax::UnaryExpr*>(e)->operand.get());
      case EK::Binary:
        return has(static_cast<const syntax::BinaryExpr*>(e)->lhs.get()) ||
               has(static_cast<const syntax::BinaryExpr*>(e)->rhs.get());
      case EK::Range: {
        auto r = static_cast<const syntax::RangeExpr*>(e);
        return has(r->start.get()) || has(r->step.get()) || has(r->stop.get());
      }
      case EK::Matrix:
        for (const auto& row : static_cast<const syntax::MatrixExpr*>(e)->rows)
          for (const auto& x : row)
            if (has(x.get())) return true;
        return false;
      case EK::Index:
        return usesEnd(static_cast<const syntax::IndexExpr*>(e)->args);
      default:
        return false;
    }
  };
  return std::any_of(args.begin(), args.end(), [&](const auto& a) { return has(a.get()); });
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::objectStep(const Array& v,
                                                                     const std::vector<const syntax::IndexExpr*>& steps,
                                                                     size_t& k, int nargout) {
  ClassInfo& c = *classOf(v);
  const syntax::IndexExpr* s = steps[k];
  if (!insideClass(c) && !plainStep(steps, k))
    if (const Method* m = methodOf(c, "subsref")) {
      Values args{v, subscriptStruct(v, steps, k)};
      // x{1:n} and x(1:n).field can give n values.
      Eigen::Index want = 1;
      const auto field = [&](size_t j) {
        return steps[j]->type == syntax::IndexType::Field || steps[j]->type == syntax::IndexType::DynField;
      };
      if (nargout < 2 && methodOf(c, "numArgumentsFromSubscript") &&
          (field(steps.size() - 1) || steps.back()->type == syntax::IndexType::Brace)) {
        Values list{v, args[1], Array::chars("Expression")};
        const Values n = call("numArgumentsFromSubscript", list);
        if (!n.empty() && n[0].numel() == 1) want = Eigen::Index(std::max(0.0, n[0].template convertedTo<double>()[0]));
      } else if (s->type == syntax::IndexType::Brace ? k + 1 == steps.size() || (k + 2 == steps.size() && field(k + 1))
                                                     : k + 2 == steps.size() && !field(k) && field(k + 1)) {
        const Array& subs = args[1].structData().values[1];
        if (methodOf(c, "numel")) {  // it gives the number of values for these subscripts
          Values list{v};
          for (const Array& i : subs.template data<Array>()) list.push_back(i);
          const Values n = call("numel", list);
          if (!n.empty() && n[0].numel() == 1)
            want = Eigen::Index(std::max(0.0, n[0].template convertedTo<double>()[0]));
        } else {
          for (const Array& i : subs.template data<Array>()) want *= i.is(ClassId::Char) ? 1 : i.numel();
        }
      }
      const syntax::FunctionDef& d = *m->fn->def;
      if (d.outputs.empty() || d.outputs.back() != "varargout")
        want = std::min<Eigen::Index>(want, Eigen::Index(d.outputs.size()));
      k = steps.size() - 1;
      m_fewest = int(want) > nargout ? std::min(nargout, 1) : -1;
      return callUser(*m->fn, args, std::max(nargout, int(want)));
    }
  if (s->type == syntax::IndexType::Paren) {
    if (s->args.empty()) return {v};
    if (c.wraps) return {withBase(v, I::index(baseValue(v), subscripts(s->args, v.dims())), "indexing")};
    return {I::index(v, subscripts(s->args, v.dims()))};
  }
  if (s->type == syntax::IndexType::Brace)
    internal::raise("Brace indexing is not supported for objects of class '" + c.name + "'",
                    "Eigenkleid:cellRefFromNonCell");
  const std::string name = fieldName(s);
  int at = propertyIndex(c, name);
  // A private property of a superclass is not visible, so a method can have its name.
  if (at >= 0 && c.props[size_t(at)]->get.kind == Access::Private && c.props[size_t(at)]->owner != &c &&
      c.props[size_t(at)]->owner != currentClass() && methodOf(c, name))
    at = -1;
  if (at >= 0) {
    if (v.numel() == 1 || c.wraps) return {getProperty(v, at)};
    Values all;
    if (v.isEmpty()) return all;
    for (const ObjectPtr& p : v.template data<ObjectPtr>()) {
      const Array one = Array::object(p);
      const ClassInfo* k = classOf(one);
      // The objects can have different dynamic properties.
      const int own = k == &c ? at : propertyIndex(*k, name);
      if (own < 0)
        internal::raise("Unrecognized method, property, or field '" + name + "' for class '" + c.name + "'",
                        "Eigenkleid:noSuchMethodOrField");
      all.push_back(getProperty(one, own));
    }
    return all;
  }
  if (auto p = parentClass(c, name)) {
    if (v.numel() == 1) return {parentPart(v, p)};
  }
  auto constant = c.constants.find(name);
  if (constant != c.constants.end()) {
    checkAccess(constant->second->get, constant->second->owner, "property", name);
    return {defaultValue(*constant->second)};
  }
  const Method* m = methodOf(c, name);
  if (!m && name == "empty") {
    Values args;
    if (k + 1 < steps.size() && steps[k + 1]->type == syntax::IndexType::Paren) evalArgs(steps[++k]->args, args);
    return {emptyObject(c, args)};
  }
  // obj.f(...) in the code of a class also calls a function in the private folder of the class. GNU Octave has no such
  // call, but the code generator of the Robotics Toolbox and its tests use it.
  const auto isPrivate = [&] {
    const ClassInfo* now = currentClass();
    if (!now || usesLibraryNames() || !(now == &c || c.ancestors.count(now->name))) return false;
    const auto* files = privateFiles(*frame().scope);
    return files && files->count(name) > 0;
  };
  if (!m && !findBuiltin(name) && isPrivate()) {
    Values args{v};
    if (k + 1 < steps.size() && steps[k + 1]->type == syntax::IndexType::Paren) evalArgs(steps[++k]->args, args);
    const int want = k + 1 == steps.size() ? nargout : 1;
    Values r = callFunction(name, args, want, s->loc, SearchFrom::File);
    if (r.size() > size_t(std::max(want, 1))) r.resize(size_t(std::max(want, 1)));
    return r;
  }
  if (!m && !findBuiltin(name))
    internal::raise("Unrecognized method, property, or field '" + name + "' for class '" + c.name + "'",
                    "Eigenkleid:noSuchMethodOrField");
  Values args;
  if (!m || !m->isStatic) args.push_back(v);
  if (k + 1 < steps.size() && steps[k + 1]->type == syntax::IndexType::Paren) evalArgs(steps[++k]->args, args);
  int want = k + 1 == steps.size() ? nargout : 1;
  if (steps[k]->type == syntax::IndexType::Paren) m_argExprs = &steps[k]->args;
  if (!(m && m->isStatic)) m_argSelf = s == steps[0] ? steps[0]->base.get() : s;
  if (!m || !m->isStatic) {
    std::optional<NameRule> rule;
    if (!m) rule.emplace(*this, true);
    Values r = callFunction(name, args, want, s->loc);
    if (r.size() > size_t(std::max(want, 1))) r.resize(size_t(std::max(want, 1)));
    return r;
  }
  requireBody(*m, name);
  checkAccess(m->access, m->fn->cls, "method", name);
  return callUser(*m->fn, args, want);
}

// The first element of t that can be new after an assignment, when t had the number of elements before: the search for
// elements without an object starts there, so that an array which grows by single elements is not read each time.
template <typename Config>
size_t Interpreter<Config>::firstNew(const Array& t, Eigen::Index before) {
  const bool sameOrder = t.numel() == before || (t.ndims() == 2 && (t.rows() == 1 || t.cols() == 1));
  return sameOrder ? size_t(before) : 0;
}

template <typename Config>
bool Interpreter<Config>::assignPlainObject(Array& t, const syntax::IndexExpr* x, bool element, const Array& rhs) {
  auto plain = [](const Array& a) {
    return a.is(ClassId::Object) && !a.template data<ObjectPtr>().empty() && !objectOf(a) && a.object()->prototype();
  };
  // No other element can exist next to an object that has no prototype.
  if (element && isDeletion(t) && rhs.is(ClassId::Object) && !rhs.isEmpty() && !internal::arrayObject(rhs) &&
      !objectOf(rhs) && !rhs.object()->prototype())
    for (const internal::Subscript& s : subscripts(x->args, t.dims()))
      if (s.idx.size() > 1 || (!s.idx.empty() && s.idx[0] > 0))
        internal::raise("Objects of class " + rhs.className() + " cannot be in an array", "Eigenkleid:class:noArrays");
  if (!element || !plain(rhs) || !(isDeletion(t) || plain(t))) return false;
  if (t.isEmpty()) t = classArray({0, 0}, {});
  const Eigen::Index before = t.numel();
  I::assign(t, subscripts(x->args, t.dims()), rhs);
  for (size_t j = firstNew(t, before); j < t.template data<ObjectPtr>().size(); ++j)
    if (!t.template data<ObjectPtr>()[j]) {
      ObjectPtr fresh = rhs.object()->prototype();
      t.template mutableData<ObjectPtr>()[j] = fresh;
    }
  return true;
}

// Assigns to a handle object that the steps reach from value; value itself does not change. False when there is none.
template <typename Config>
bool Interpreter<Config>::assignBehindHandle(Array value, const std::vector<const syntax::IndexExpr*>& steps, size_t k,
                                             Array& rhs) {
  Array at = value;
  for (size_t j = k; j < steps.size(); ++j) {
    const bool field = steps[j]->type != syntax::IndexType::Paren || j + 1 < steps.size();
    if (field && classOf(at) && classOf(at)->handle) {
      assignPath(value, steps, k, rhs);
      return true;
    }
    Values now{at}, next;
    evalSteps({steps[j]}, 0, now, next, 1);
    if (next.empty()) next = now;
    if (next.size() != 1) break;
    at = next[0];
  }
  return false;
}

template <typename Config>
bool Interpreter<Config>::assignObject(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k,
                                       Array& rhs) {
  const syntax::IndexExpr* x = steps[k];
  const bool last = k + 1 == steps.size();
  ClassInfo* c = classOf(t);
  const bool paren = x->type == syntax::IndexType::Paren;
  if (!c) {
    // For a class made in a folder @name, the subsasgn method of the object gets [] in place of the undefined variable.
    if (paren && last && t.isEmpty() && isDeletion(t))
      if (ClassInfo* v = classOf(rhs); v && v->fromStruct && !insideClass(*v))
        if (const Method* m = methodOf(*v, "subsasgn")) {
          Values args{Array(), subscriptStruct(t, steps, k), rhs};
          Values r = callUser(*m->fn, args, 1);
          if (r.empty()) internal::raise("The subsasgn method does not return a value");
          t = r[0];
          return true;
        }
    // x(n) = object makes an object array from nothing.
    if (assignPlainObject(t, x, paren && last, rhs)) return true;
    const bool none = t.isEmpty() && (t.is(ClassId::Object) || isDeletion(t));
    if (!none || !paren || !last || !classOf(rhs)) return false;
    t = classArray({0, 0}, {});
    c = classOf(rhs);
  } else if (!insideClass(*c) && !plainStep(steps, k)) {
    if (const Method* m = methodOf(*c, "subsasgn")) {
      Values args{t, subscriptStruct(t, steps, k), rhs};
      Values r = callUser(*m->fn, args, 1);
      if (r.empty()) internal::raise("The subsasgn method does not return a value");
      t = r[0];
      return true;
    }
  }
  if (paren && c->wraps && classOf(t)) {
    if (!last)
      internal::raise("Only elements of an object of class '" + c->name + "' can be assigned",
                      "Eigenkleid:class:notSupported");
    const std::vector<internal::Subscript> subs = subscripts(x->args, t.dims());
    Array value = baseValue(t);
    if (erases(rhs))
      I::erase(value, subs);
    else
      I::assign(value, subs, O::convert(hostValue(rhs), c->base));
    t = withBase(t, std::move(value), "indexed assignment");
    return true;
  }
  if (paren && c->wraps) {  // x(k) = object for an empty x
    Array value = Array::zeros(c->base, {0, 0});
    I::assign(value, subscripts(x->args, value.dims()), baseValue(rhs));
    t = withBase(rhs, std::move(value), "indexed assignment");
    return true;
  }
  if (paren) {
    std::vector<internal::Subscript> subs = subscripts(x->args, t.dims());
    if (last && (erases(rhs) || (m_erasesText && rhs.isEmpty()))) {
      ObjectPtr like = t.object()->prototype();
      if (subs.size() == 1 && subs[0].all)
        t = Array::objectsLike(like, {0, 0});
      else
        I::erase(t, subs);
      return true;
    }
    Array part;
    if (last) {
      part = std::move(rhs);
    } else {
      bool inside = true;
      Dims ed = I::effectiveDims(t.dims(), subs.size());
      for (size_t j = 0; j < subs.size(); ++j) inside = inside && subs[j].extent(ed[j]) <= ed[j];
      Values none;
      part = inside ? I::index(t, subs) : construct(*c, none);
      assignPath(part, steps, k + 1, rhs);
    }
    if (t.isEmpty()) t = classArray(t.dims(), {});
    if (!joins(*c, part) && !(classOf(part) && classOf(part)->fromStruct) &&
        !(part.is(ClassId::Object) && !part.isEmpty() && part.object()->isA(c->name)))
      part = asClass(*c, part);
    ClassInfo* p = classOf(part);
    if (!p || (p->name != c->name && !p->sharedWith(*c)))
      internal::raise("An element of an array of class '" + c->name + "' must be an object of that class",
                      "Eigenkleid:class:heterogeneousArray");
    const Eigen::Index before = t.numel();
    // The constructor for the elements between can fail, and then t keeps its value. Growth by one element has none.
    double after = 1;
    const Dims ed = I::effectiveDims(t.dims(), subs.size());
    for (size_t j = 0; j < subs.size(); ++j) after *= double(std::max(subs[j].extent(ed[j]), ed[j]));
    std::optional<Array> old;
    if (after > double(before) + 1) old = t;
    I::assign(t, subs, part);
    try {
      for (size_t j = firstNew(t, before); j < t.template data<ObjectPtr>().size(); ++j)
        if (!t.template data<ObjectPtr>()[j]) {
          Values none;
          if (!c->mixers.empty())
            c = static_cast<ClassInfo*>(internal::ClassObject::commonClass(t.template data<ObjectPtr>()));
          ObjectPtr fresh = c->def->enumeration.empty() ? construct(*c, none).object()
                                                        : enumMember(*c, c->def->enumeration[0].name).object();
          t.template mutableData<ObjectPtr>()[j] = fresh;
        }
    } catch (...) {
      if (old) t = std::move(*old);
      throw;
    }
    return true;
  }
  if (x->type == syntax::IndexType::Brace)
    internal::raise("Brace indexing is not supported for objects of class '" + c->name + "'",
                    "Eigenkleid:cellAssToNonCell");
  if (t.numel() != 1 && !c->wraps)
    internal::raise("Only one object can be changed at a time", "Eigenkleid:class:scalarRequired");
  const std::string name = fieldName(x);
  const int at = propertyIndex(*c, name);
  if (at < 0) {
    if (auto p = parentClass(*c, name)) {
      Array part = last ? std::move(rhs) : parentPart(t, p);
      if (!last) assignPath(part, steps, k + 1, rhs);
      setParentPart(t, *p, part);
      return true;
    }
    auto constant = c->constants.find(name);
    if (constant != c->constants.end() && !last) {
      // The value stays, but a handle object in it can change.
      Array value = defaultValue(*constant->second);
      if (assignBehindHandle(value, steps, k + 1, rhs)) return true;
    }
    if (constant != c->constants.end())
      internal::raise("The constant property '" + name + "' cannot be changed", "Eigenkleid:class:setConstant");
    internal::raise("Unrecognized property '" + name + "' for class '" + c->name + "'",
                    "Eigenkleid:noPublicFieldForClass");
  }
  Property& p = *c->props[size_t(at)];
  checkValid(*objectOf(t));
  if (!c->handle && !objectOf(t)->label.empty())
    internal::raise("The properties of an enumeration member cannot be changed", "Eigenkleid:class:enumeration");
  // Without set access, a handle object in the property can change.
  if (!last && !hasAccess(p.set, p.owner) && hasAccess(p.get, p.owner) &&
      assignBehindHandle(getProperty(t, at), steps, k + 1, rhs))
    return true;
  checkAccess(p.set, p.owner, "property", name);
  const Method* setter = methodOf(*c, "set." + name);
  const bool inSetter = setter && runningFunction(setter->fn.get());
  if (inSetter) setter = nullptr;
  if (p.dependent && !setter)
    internal::raise("The dependent property '" + name + "' has no set method", "Eigenkleid:class:noSetMethod");
  const bool checked =
      !inSetter && (p.decl->hasDims || !p.decl->className.empty() || !p.decl->validators.empty() || p.inherited);
  if (setter || checked) {
    Array value;
    if (last) {
      value = std::move(rhs);
    } else {
      value = getProperty(t, at);
      assignPath(value, steps, k + 1, rhs);
    }
    if (checked) inPropertyFrame(p, &value, [&] { validateProperty(p, value); });
    if (setter) {
      Values args{t, value};
      const bool returns = !setter->fn->def->outputs.empty();
      Values r = callUser(*setter->fn, args, returns ? 1 : 0);
      if (returns && !r.empty()) t = r[0];
      return true;
    }
    if (!sameClass(classOf(t), c))
      internal::raise("The variable changed its class during the assignment", "Eigenkleid:class:changedTarget");
    ownObject(t).values[size_t(at)] = std::move(value);
    return true;
  }
  Array& slot = ownObject(t).values[size_t(at)];
  if (last) {
    slot = std::move(rhs);
    return true;
  }
  // Work on the value itself, so that elements change in place; the subscripts can use the object meanwhile.
  Array value = slot;
  const bool usesValue = mentionsRoot(steps, k + 1);
  if (!usesValue) slot = Array();
  {
    struct Back {
      Interpreter& in;
      Array &t, &value;
      size_t at;
      const ClassInfo* c;
      ~Back() {
        if (sameClass(classOf(t), c)) in.ownObject(t).values[at] = std::move(value);
      }
    } back{*this, t, value, size_t(at), c};
    assignPath(value, steps, k + 1, rhs);
  }
  if (!sameClass(classOf(t), c))  // a function in a subscript assigned the variable
    internal::raise("The variable changed its class during the assignment", "Eigenkleid:class:changedTarget");
  return true;
}

template <typename Config>
internal::ClassObject& Interpreter<Config>::ownObject(Array& t) {
  if (!classOf(t)->handle) {
    ObjectPtr& p = t.template mutableData<ObjectPtr>()[0];
    if (p.use_count() > 1) p = cloneObject(static_cast<internal::ClassObject&>(*p));
  }
  return *objectOf(t);
}

}  // namespace Eigenkleid

#endif  // Eigenkleid_InterpreterClass_H
