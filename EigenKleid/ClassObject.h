// EigenKleid: objects of classes defined with classdef; the interpreter supplies the class data.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_ClassObject_H
#define EigenKleid_ClassObject_H

#include "Array.h"
#include <atomic>
#include <set>

namespace EigenKleid {
namespace internal {

struct CleanupQueue;
void serialize(const Array& a, std::string& s);

// Whether a value can refer to an object: it has an object or a function handle in it.
inline bool refersToObjects(const Array& a) {
  std::vector<const Array*> open{&a};
  while (!open.empty()) {
    const Array& v = *open.back();
    open.pop_back();
    if (v.is(ClassId::Object) || v.is(ClassId::FunctionHandle)) return true;
    if (v.is(ClassId::Cell))
      for (const Array& x : v.data<Array>()) open.push_back(&x);
    if (v.is(ClassId::Struct))
      for (const Array& x : v.structData().values) open.push_back(&x);
  }
  return false;
}

// What an object needs to know of its class.
struct ClassData {
  std::string name;
  bool handle = false;
  bool wraps = false;  // derives from a builtin class and is no enumeration: one object holds an array of that class
  bool enumeration = false;
  std::set<std::string> ancestors;  // the class itself and all its superclasses
  // The class itself and its superclasses that derive from matlab.mixin.Heterogeneous, nearest first: an array can have
  // elements of different classes when they share one of these. Empty for other classes.
  std::vector<ClassData*> mixers;
  std::vector<std::string> propNames;  // in the order of the stored values
  std::vector<std::string> shown;      // the properties that display lists
  // An object with dynamic properties has its own copy of the description. plain is the class itself, and before the
  // copy that this one replaces, which running functions can still use.
  std::shared_ptr<ClassData> plain, before;
  const ClassData* origin() const { return plain ? plain.get() : this; }
  bool same(const ClassData& c) const { return origin() == c.origin() && propNames == c.propNames; }
  // The nearest class that allows objects of both classes in one array, or null.
  ClassData* sharedWith(const ClassData& c) const {
    for (ClassData* m : mixers)
      if (!c.mixers.empty() && c.ancestors.count(m->name)) return m;
    return nullptr;
  }
  virtual ~ClassData() = default;
  int find(const std::string& prop) const {
    for (size_t k = propNames.size(); k-- > 0;)
      if (propNames[k] == prop) return int(k);
    return -1;
  }
};

inline uint64_t nextSerial() {
  static std::atomic<uint64_t> n{0};
  return ++n;
}

struct ClassObject : HandleObject {
  std::shared_ptr<ClassData> cls;
  std::vector<Array> values;
  std::map<std::string, std::vector<Array>> listeners;
  std::weak_ptr<CleanupQueue> queue;
  std::string label;  // the name of an enumeration member
  Array base;         // the value of the builtin superclass: one number for a member of an enumeration, else an array
  bool deleted = false, wantsDelete = false;
  const uint64_t serial = nextSerial();  // the order in which objects are made

  ~ClassObject() override;
  std::string className() const override { return cls->name; }
  Dims size() const override { return cls && cls->wraps ? base.dims() : Dims{1, 1}; }
  bool isA(const std::string& n) const override {
    return cls->ancestors.count(n) || cls->ancestors.count(ownClassName(n));
  }
  std::string classNameOf(const std::vector<Ptr>& all) const override { return classOf(all)->name; }
  bool allAre(const std::vector<Ptr>& all, const std::string& n) const override {
    const ClassData* c = classOf(all);
    return c->ancestors.count(n) || c->ancestors.count(ownClassName(n));
  }
  bool mixes() const override { return !cls->mixers.empty(); }
  bool canJoin(const std::vector<Ptr>& all) const override { return commonClass(all) != nullptr; }
  // The class of an array of objects: the class of the elements when it is the same, or else the nearest superclass
  // that allows them together. Null when there is none. Elements without an object do not count.
  static ClassData* commonClass(const std::vector<Ptr>& all) {
    ClassData* c = nullptr;
    for (const Ptr& p : all) {
      if (!p) continue;
      const auto* o = dynamic_cast<const ClassObject*>(p.get());
      if (!o) return nullptr;
      if (!c) c = o->cls.get();
      if (c->origin() == o->cls->origin()) continue;
      c = c->sharedWith(*o->cls);
      if (!c) return nullptr;
    }
    return c;
  }
  // The class of an array that starts with this object. Only classes that mix need a look at the other elements.
  ClassData* classOf(const std::vector<Ptr>& all) const {
    if (all.size() < 2 || cls->mixers.empty()) return cls.get();
    ClassData* c = commonClass(all);
    return c ? c : cls.get();
  }
  std::vector<std::string> properties() const override { return cls->shown; }
  bool property(const std::string& name, Array& out) const override {
    int k = cls->find(name);
    if (k < 0 || size_t(k) >= values.size()) return false;
    out = values[size_t(k)];
    return true;
  }
  Ptr withClass(std::shared_ptr<ClassData> c) {
    cls = std::move(c);
    return shared_from_this();
  }
  Ptr prototype() const override {
    auto p = std::make_shared<ClassObject>();
    p->cls = cls;
    return p;
  }
  void bytes(std::string& s) const override {
    // Handle objects can refer to themselves.
    static thread_local std::set<const ClassObject*> active;
    if (!active.insert(this).second) return;
    struct Leave {
      const ClassObject* self;
      ~Leave() { active.erase(self); }
    } leave{this};
    if (cls->wraps) serialize(base, s);
    for (const Array& v : values) serialize(v, s);
  }
  void unlink() override {
    listeners.clear();
    for (Array& v : values)
      if (refersToObjects(v)) v = Array();
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_ClassObject_H
