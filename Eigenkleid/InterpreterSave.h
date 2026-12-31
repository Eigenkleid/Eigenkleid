// Eigenkleid: the parts of objects that save writes, and objects made from such parts by load.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_InterpreterSave_H
#define Eigenkleid_InterpreterSave_H

#include "Interpreter.h"

namespace Eigenkleid {

template <typename Config>
bool Interpreter<Config>::savesAsObject(const Array& a) {
  const ClassInfo* c = classOf(a);
  return c && !c->fromStruct;
}

// The names under which the properties of a class are saved. A private property of a superclass can have the name of
// another property; it is saved with the name of its class before it.
template <typename Config>
std::vector<std::string> Interpreter<Config>::savedNames(const ClassInfo& c) {
  std::vector<std::string> names = c.propNames;
  for (size_t k = 0; k < names.size(); ++k)
    if (std::count(c.propNames.begin(), c.propNames.end(), names[k]) > 1 && c.props[k]->owner != &c)
      names[k] = c.props[k]->owner->name + "." + names[k];
  return names;
}

template <typename Config>
internal::SavedObject Interpreter<Config>::partsOf(const Array& object) {
  internal::SavedObject out;
  Array a = object;
  ClassInfo* c = classOf(a);
  if (c->handle) checkValid(*objectOf(a));
  if (const Method* m = methodOf(*c, "saveobj")) {
    requireBody(*m, "saveobj");
    Values args{a};
    Values r;
    const std::vector<std::string>& outputs = m->fn->def->outputs;
    if (!outputs.empty()) {
      // A method without a value for its output gives a warning, as the language does for other missing values.
      try {
        r = callUser(*m->fn, args, 1);
      } catch (const Error& e) {
        if (e.identifier() != internal::visibleId("Eigenkleid:unassignedOutputs")) throw;
      }
    } else {
      callUser(*m->fn, args, 0);
    }
    if (r.empty()) {
      printError("Warning: The method saveobj of class '" + c->name + "' does not return a value\n");
      return out;
    }
    if (!sameClass(classOf(r[0]), c) || r[0].numel() != 1) {
      out.whole = true;
      out.value = r[0];
      return out;
    }
    a = r[0];
  }
  const internal::ClassObject& o = *objectOf(a);
  const std::vector<std::string> names = savedNames(*c);
  for (size_t k = 0; k < c->props.size(); ++k) {
    Property& p = *c->props[k];
    if (p.dependent || p.abstract || hasAttribute(p.attrs, "Transient")) continue;
    const Array& initial = defaultValue(p);
    std::string now, before;
    // The default of a handle object can change with the object, so it is always saved.
    const bool plain = !internal::refersToObjects(o.values[k]) && !internal::refersToObjects(initial);
    if (plain) {
      internal::serialize(o.values[k], now);
      internal::serialize(initial, before);
      out.defaults.emplace_back(names[k], initial);
    }
    if (!plain || now != before) out.props.emplace_back(names[k], o.values[k]);
  }
  if (c->wraps) out.props.emplace_back(std::string(Eigenkleid::className(c->base)) + ".Data", o.base);
  return out;
}

// An object of the class before its saved values are known, or an empty array when the class cannot have it.
template <typename Config>
Array Interpreter<Config>::savedShell(const std::string& name) {
  const std::shared_ptr<ClassInfo> c = classByName(name);
  if (!c || c->fromStruct || c->abstract || !c->def->enumeration.empty()) return Array();
  if (!hasAttribute(&c->def->attrs, "ConstructOnLoad")) return newObject(c);
  Values none;
  return construct(*c, none, 1).at(0);
}

template <typename Config>
void Interpreter<Config>::setSaved(Array& object, size_t k, const Array& value) {
  ClassInfo& c = *classOf(object);
  Property& p = *c.props[k];
  if (const Method* setter = methodOf(c, "set." + p.decl->name)) {
    Values args{object, value};
    const bool returns = !setter->fn->def->outputs.empty();
    Values r = callUser(*setter->fn, args, returns ? 1 : 0);
    if (returns && !r.empty() && sameClass(classOf(r[0]), &c)) object = r[0];
    return;
  }
  // The object stays the same one, because other loaded values can refer to it.
  objectOf(object)->values[k] = value;
}

template <typename Config>
Array Interpreter<Config>::fromParts(Array object, const internal::SavedObject& parts) {
  ClassInfo& c = *classOf(object);
  const Method* loader = methodOf(c, "loadobj");
  if (loader && !loader->isStatic) loader = nullptr;
  const auto warn = [&](const std::string& why) { printError("Warning: load: class '" + c.name + "': " + why + "\n"); };
  const auto load = [&](const Array& value) -> Array {
    Values args{value};
    try {
      Values r = callUser(*loader->fn, args, 1);
      if (!r.empty()) return r[0];
      warn("the method loadobj does not return a value");
    } catch (const Error& e) {
      warn(std::string("the method loadobj failed: ") + e.what());
    }
    return object;
  };
  if (parts.whole) {
    if (loader) return load(parts.value);
    warn("the value that saveobj gave needs a static method loadobj; the object has its default values");
    return object;
  }
  const std::vector<std::string> names = savedNames(c);
  // The defaults of the file come first, then the values that were different from them.
  std::vector<std::pair<std::string, Array>> all;
  for (const auto& d : parts.defaults)
    if (std::none_of(parts.props.begin(), parts.props.end(), [&](const auto& p) { return p.first == d.first; }))
      all.push_back(d);
  all.insert(all.end(), parts.props.begin(), parts.props.end());
  std::vector<std::string> missing;
  for (const auto& v : all) {
    if (c.wraps && v.first == std::string(Eigenkleid::className(c.base)) + ".Data") {
      objectOf(object)->base = v.second;
      continue;
    }
    const auto at = std::find(names.begin(), names.end(), v.first);
    if (at == names.end() && c.ancestors.count("dynamicprops")) {
      addProperty(object, v.first);
      objectOf(object)->values.back() = v.second;
      continue;
    }
    if (at == names.end() || c.props[size_t(at - names.begin())]->dependent) {
      missing.push_back(v.first);
      continue;
    }
    if (loader && !missing.empty()) continue;
    try {
      setSaved(object, size_t(at - names.begin()), v.second);
    } catch (const Error& e) {
      warn("property '" + v.first + "' keeps its default value: " + e.what());
    }
  }
  if (!missing.empty() && loader) {  // loadobj gets the values of a class with other properties as a structure
    std::vector<std::string> fields;
    Values values;
    for (const auto& v : all) {
      fields.push_back(v.first);
      values.push_back(v.second);
    }
    Array s = Array::structArray({1, 1}, fields);
    s.mutableStruct().values = std::move(values);
    return load(s);
  }
  for (const std::string& n : missing) warn("the saved property '" + n + "' does not exist");
  return loader ? load(object) : object;
}

template <typename Config>
Array Interpreter<Config>::savedMember(const std::string& cls, const std::string& name) {
  const std::shared_ptr<ClassInfo> c = classByName(cls);
  if (!c || !c->def) return Array();
  const auto& list = c->def->enumeration;
  if (std::none_of(list.begin(), list.end(), [&](const auto& m) { return m.name == name; })) return Array();
  return enumMember(*c, name);
}

template <typename Config>
Array Interpreter<Config>::arrayOfClass(const std::string& cls, const Dims& d, std::vector<ObjectPtr> all) {
  if (!all.empty()) return all.size() == 1 ? Array::object(all[0]) : classArray(d, std::move(all));
  const std::shared_ptr<ClassInfo> c = classByName(cls);
  if (!c) return Array();
  auto o = std::make_shared<internal::ClassObject>();
  o->cls = c;
  return Array::objectsLike(o, d);
}

}  // namespace Eigenkleid

#endif  // Eigenkleid_InterpreterSave_H
