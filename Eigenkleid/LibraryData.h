// Eigenkleid: save and load (MAT-file version 5), byte serialization and MD5.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryData_H
#define Eigenkleid_LibraryData_H

#include "Archive.h"
// HDF5 opens files itself, which the host of EIGENKLEID_HOST_HEADER cannot replace.
#if defined(EIGENKLEID_WITH_HDF5) && !defined(EIGENKLEID_HOST_HEADER)
#define EIGENKLEID_READS_HDF5
#include "MatFileHdf5.h"
#endif

namespace Eigenkleid {
namespace internal {

// MAT-file version 5, little endian; written without compression.
template <typename Config>
ObjectPtr restoredObject(const std::string& cls, const HandleObject::Parts& parts);
template <typename Config>
ObjectPtr restoredTimetable(const Array& s);
template <typename Config>
struct TableObject;
template <typename Config>
struct DictionaryObject;

template <typename Config>
struct MatFile {
  // The data of a compressed part of the file.
  static std::string unpacked(const std::string& s) {
    try {
      return archive::inflateZlib(s, size_t(maxElements()) * 8);
    } catch (const Error& e) {
      if (e.identifier() != visibleId("Eigenkleid:archive:badData")) throw;
      raise("load: the compressed data is damaged", "Eigenkleid:load:corruptFile");
    }
  }
  using In = Interpreter<Config>;
  using Index = Eigen::Index;
  static constexpr int maxNesting = 2000;
  using Vars = std::vector<std::pair<std::string, Array>>;
  enum Type {
    Int8 = 1,
    UInt8,
    Int16,
    UInt16,
    Int32,
    UInt32,
    Single,
    Double = 9,
    Int64 = 12,
    UInt64,
    Matrix,
    Compressed,
    Utf8,
    Utf16
  };

  template <typename T>
  static void raw(std::string& s, T v) {
    s.append(reinterpret_cast<const char*>(&v), sizeof v);
  }
  static void element(std::string& s, Type t, const void* data, size_t bytes) {
    raw(s, uint32_t(t));
    raw(s, uint32_t(bytes));
    s.append(static_cast<const char*>(data), bytes);
    s.append((8 - bytes % 8) % 8, '\0');
  }
  template <typename T>
  static Type typeOf() {
    if (std::is_same<T, double>::value) return Double;
    if (std::is_same<T, float>::value) return Single;
    if (std::is_same<T, int8_t>::value) return Int8;
    if (std::is_same<T, uint8_t>::value) return UInt8;
    if (std::is_same<T, int16_t>::value) return Int16;
    if (std::is_same<T, uint16_t>::value || std::is_same<T, char16_t>::value) return UInt16;
    if (std::is_same<T, int32_t>::value) return Int32;
    if (std::is_same<T, uint32_t>::value) return UInt32;
    return std::is_same<T, int64_t>::value ? Int64 : UInt64;
  }
  template <typename T>
  static void values(std::string& s, const std::vector<T>& v) {
    if constexpr (is_complex<T>::value) {
      using R = typename T::value_type;
      std::vector<R> re, im;
      for (const T& z : v) {
        re.push_back(z.real());
        im.push_back(z.imag());
      }
      values(s, re);
      values(s, im);
    } else {
      element(s, typeOf<T>(), v.data(), v.size() * sizeof(T));
    }
  }
  // String arrays and tables are objects in a section of their own at the end of the file; the variables and cells
  // refer to them by number.
  static constexpr uint32_t objectMark = 0xDD000000u;
  // A value of a class outside of the section of the objects.
  struct Opaque : HandleObject {
    std::string cls;
    Array value;
    std::string className() const override { return cls; }
  };
  // A value of a file that is not read; it does not leave this class.
  struct Unread : HandleObject {
    std::string cls;
    explicit Unread(std::string c) : cls(std::move(c)) {}
    std::string className() const override { return cls; }
  };
  static Array unread(const std::string& cls) { return Array::object(std::make_shared<Unread>(cls)); }
  static const Unread* unreadIn(const Array& a) {
    return a.is(ClassId::Object) ? dynamic_cast<const Unread*>(a.object().get()) : nullptr;
  }
  // The places and the classes of values that were not read.
  using Lost = std::vector<std::pair<std::string, std::string>>;
  static bool holdsUnread(const Array& a) {
    if (a.is(ClassId::Cell)) {
      const auto& v = a.template data<Array>();
      return std::any_of(v.begin(), v.end(), holdsUnread);
    }
    if (a.is(ClassId::Struct)) {
      const auto& v = a.structData().values;
      return std::any_of(v.begin(), v.end(), holdsUnread);
    }
    return unreadIn(a);
  }
  // The value with [] for the parts that were not read.
  static Array withoutUnread(const Array& a, const std::string& path, Lost& lost) {
    if (const Unread* u = unreadIn(a)) {
      lost.emplace_back(path, u->cls);
      return Array();
    }
    if (!holdsUnread(a)) return a;
    Array r = a;
    if (a.is(ClassId::Cell)) {
      auto& v = r.template mutableData<Array>();
      for (size_t k = 0; k < v.size(); ++k) v[k] = withoutUnread(v[k], path + "{" + std::to_string(k + 1) + "}", lost);
      return r;
    }
    StructData& d = r.mutableStruct();
    const size_t nf = d.fields.size();
    for (size_t k = 0; k < d.values.size(); ++k) {
      const std::string element = a.numel() == 1 ? "" : "(" + std::to_string(k / nf + 1) + ")";
      d.values[k] = withoutUnread(d.values[k], path + element + "." + d.fields[k % nf], lost);
    }
    return r;
  }
  // Leaves out the variables that were not read. Without a list for the places such a value is an error.
  static Vars onlyRead(const Vars& all, Lost* lost, Lost found = {}) {
    Vars out;
    for (const auto& v : all) {
      const Array x = withoutUnread(v.second, v.first, found);
      if (!unreadIn(v.second)) out.emplace_back(v.first, x);
    }
    if (!lost && !found.empty())
      raise("load: '" + found[0].first + "' has a value of class " + found[0].second + ", which is not supported here",
            "Eigenkleid:load:notSupported");
    if (lost) *lost = std::move(found);
    return out;
  }
  struct ObjectWriter {
    In& in;
    std::vector<std::string> names, classes;
    std::vector<Array> defaults;                  // for each class, a structure of default values
    std::map<const HandleObject*, uint32_t> ids;  // of the objects that have a number
    std::vector<ObjectPtr> kept;
    int depth = 0;
    std::vector<std::array<uint32_t, 3>> objects;  // class, block of the string or of the other properties
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> stringProps, otherProps;  // name, position in values
    std::vector<Array> values;

    static bool takes(const Array& a) {
      return a.is(ClassId::String) || In::savesAsObject(a) ||
             (a.is(ClassId::Object) &&
              (arrayObject(a) || a.className() == "table" || (a.className() == "containers.Map" && !a.isEmpty())));
    }
    static std::string classOf(const Array& a) { return a.is(ClassId::String) ? "string" : a.className(); }
    uint32_t nameOf(const std::string& n) {
      auto it = std::find(names.begin(), names.end(), n);
      if (it != names.end()) return uint32_t(it - names.begin()) + 1;
      names.push_back(n);
      return uint32_t(names.size());
    }
    uint32_t classNumber(const std::string& cls) {
      auto it = std::find(classes.begin(), classes.end(), cls);
      if (it != classes.end()) return uint32_t(it - classes.begin()) + 1;
      classes.push_back(cls);
      defaults.push_back(Array::structArray({1, 0}, {}));
      nameOf(cls.substr(cls.rfind('.') + 1));
      return uint32_t(classes.size());
    }
    static Array words(const Dims& d, std::vector<uint32_t> v) { return Array::make(ClassId::UInt32, d, std::move(v)); }
    using Props = std::vector<std::pair<std::string, Array>>;
    // Stores the properties; the one value of an object that has no properties goes to another list of blocks.
    void setBlock(uint32_t id, const Props& props, bool whole) {
      std::vector<std::pair<uint32_t, uint32_t>> block;
      for (const auto& x : props) {
        const Array stored = refer(x.second, true);
        block.emplace_back(nameOf(x.first), uint32_t(values.size()));
        values.push_back(stored);
      }
      auto& blocks = whole ? stringProps : otherProps;
      blocks.push_back(std::move(block));
      objects[id - 1][whole ? 1 : 2] = uint32_t(blocks.size());
    }
    // The number of one object; an object that is met again keeps its number.
    uint32_t numberOf(const ObjectPtr& p, uint32_t c) {
      const auto known = ids.find(p.get());
      if (known != ids.end()) return known->second;
      objects.push_back({c, 0, 0});
      const uint32_t id = ids[p.get()] = uint32_t(objects.size());
      kept.push_back(p);
      const Array a = Array::object(p);
      if (!In::savesAsObject(a)) {  // containers.Map
        Array key, value;
        p->property("KeyType", key);
        p->property("ValueType", value);
        Array s = Array::structArray({1, 1}, {"keys", "values", "uniformity", "keyType", "valueType"});
        s.mutableStruct().values = {in.callLibrary("keys", {a}, 1).at(0), in.callLibrary("values", {a}, 1).at(0),
                                    Array::logical(value.text() != "any"), key, value};
        setBlock(id, {{"serialization", s}}, false);
        return id;
      }
      const SavedObject parts = in.partsOf(a);
      Array& d = defaults[c - 1];
      if (!parts.defaults.empty() && d.isEmpty()) {
        std::vector<std::string> fields;
        std::vector<Array> v;
        for (const auto& x : parts.defaults) {
          fields.push_back(x.first);
          v.push_back(x.second);
        }
        d = Array::structArray({1, 1}, fields);
        d.mutableStruct().values = std::move(v);
      }
      setBlock(id, parts.whole ? Props{{"any", parts.value}} : parts.props, parts.whole);
      return id;
    }
    // The members of an enumeration are saved by their names.
    Array addMembers(const Array& a) {
      const uint32_t c = classNumber(a.className());
      std::vector<std::string> labels;
      std::vector<uint32_t> text, index;
      std::vector<Array> inner;
      uint32_t builtin = 0;
      if (!a.isEmpty())
        for (const ObjectPtr& p : a.data<ObjectPtr>()) {
          const auto& m = static_cast<const ClassObject&>(*p);
          const auto at = std::find(labels.begin(), labels.end(), m.label);
          index.push_back(uint32_t(at - labels.begin()));
          if (at != labels.end()) continue;
          labels.push_back(m.label);
          text.push_back(nameOf(m.label));
          if (!In::holdsBuiltin(a)) continue;
          const std::string base = m.base.className();
          builtin = classNumber(base);
          objects.push_back({c, 0, 0});
          const uint32_t id = uint32_t(objects.size());
          setBlock(id, {{base + ".Data", m.base}}, false);
          inner.push_back(words({6, 1}, {objectMark, 2, 1, 1, id, c}));
        }
      const Index n = Index(labels.size()), held = Index(inner.size());
      Array s = Array::structArray(
          {1, 1}, {"EnumerationInstanceTag", "ClassName", "ValueNames", "Values", "ValueIndices", "BuiltinClassName"});
      s.mutableStruct().values = {words({1, 1}, {objectMark}), words({1, 1}, {c}),
                                  words({n, 1}, text),         Array::make(ClassId::Cell, {held, 1}, std::move(inner)),
                                  words(a.dims(), index),      words({1, 1}, {builtin})};
      return s;
    }
    // Stores the object and gives the array that refers to it.
    Array add(const Array& a) {
      const std::string cls = classOf(a);
      if (In::isEnumeration(a)) return addMembers(a);
      const uint32_t c = classNumber(cls);
      std::vector<std::pair<std::string, Array>> props;
      const HandleObject* whole =
          cls == "table" ? nullptr : arrayObject(a);  // one object with its elements in the properties
      if (whole && !whole->saved(props))
        raise("save: values of class " + cls + " are not supported", "Eigenkleid:save:notSupported");
      if (cls != "string" && cls != "table" && !whole) {
        const auto* first = dynamic_cast<const ClassObject*>(a.object().get());
        const bool wrapped = first && first->cls->wraps;  // one object that holds an array
        const Dims d = wrapped ? Dims{1, 1} : a.dims();
        std::vector<uint32_t> v{objectMark, uint32_t(d.size())};
        for (Index x : d) v.push_back(uint32_t(x));
        if (wrapped || !a.isEmpty())  // an empty array has an object that only stands for the class
          for (const ObjectPtr& p : a.data<ObjectPtr>()) v.push_back(numberOf(p, classNumber(p->className())));
        v.push_back(c);
        const Index n = Index(v.size());
        return words({n, 1}, std::move(v));
      }
      const size_t id = objects.size();
      objects.push_back({c, 0, 0});
      if (cls == "string") {
        props.emplace_back("any", packed(a));
      } else if (!whole) {
        const auto& t = static_cast<const TableObject<Config>&>(*a.object());
        Array q;
        t.property("Properties", q);
        StructData& d = q.mutableStruct();
        auto take = [&](const char* n) {
          const size_t k = size_t(d.find(n));
          Array v = d.values[k];
          d.fields.erase(k);
          d.values.erase(d.values.begin() + std::ptrdiff_t(k));
          return v;
        };
        const Array rowNames = take("RowNames"), varNames = take("VariableNames");
        props = {{"data", Array::cellRow(t.columns)},
                 {"ndims", Array::scalar(2.0)},
                 {"nrows", Array::scalar(double(t.nrows))},
                 {"rownames", rowNames},
                 {"nvars", Array::scalar(double(t.columns.size()))},
                 {"varnames", varNames},
                 {"props", q}};
      }
      setBlock(uint32_t(id) + 1, props, cls == "string" || cls == "timetable");
      return words({6, 1}, {objectMark, 2, 1, 1, uint32_t(id) + 1, c});
    }
    static Array handleParts(const std::vector<std::pair<std::string, Array>>& parts) {
      std::vector<std::string> fields;
      std::vector<Array> v;
      for (const auto& x : parts) fields.push_back(x.first), v.push_back(x.second);
      Array s = Array::structArray({1, 1}, fields);
      s.mutableStruct().values = std::move(v);
      return s;
    }
    // The structure that describes the handle of a named or an anonymous function, or nothing for another handle.
    // ObjectReader::handleOf reads it. The number after "sf%" seems to count the anonymous functions of a file; files
    // of the prompt have 0.
    std::optional<Array> describedHandle(const Array& a, bool inside) {
      if (!a.is(ClassId::FunctionHandle) || a.isEmpty() || a.isInline()) return std::nullopt;
      const std::string root = in.callLibrary("matlabroot", {}, 1).at(0).text();
      Array f;
      if (a.handle()->anon) {
        const uint32_t c = classNumber("function_handle_workspace"), id = uint32_t(objects.size()) + 1;
        objects.push_back({c, 0, 0});
        // The workspace around it, which is none, and the captured variables.
        setBlock(id,
                 {{"any", Array::make(ClassId::Cell, {2, 1},
                                      std::vector<Array>{words({6, 1}, {objectMark, 2, 1, 1, 0, c}),
                                                         handleParts(a.handle()->captured)})}},
                 true);
        Array w = words({6, 1}, {objectMark, 2, 1, 1, id, c});
        if (!inside) {
          auto o = std::make_shared<Opaque>();
          o->cls = "function_handle_workspace";
          o->value = w;
          w = Array::object(o);
        }
        f = handleParts({{"function", Array::chars("sf%0" + a.handle()->text)},
                         {"type", Array::chars("anonymous")},
                         {"file", Array::chars("")},
                         {"within_file_path", Array::chars("")},
                         {"workspace", w}});
      } else {
        f = in.describeHandle(a);
        StructData& d = f.mutableStruct();
        if (d.values[size_t(d.find("type"))].text() != "simple" || in.definedWithoutFile(a.handle()->name))
          return std::nullopt;
        // The files of library functions exist only in answers; GNU Octave does not load a handle whose file is
        // missing.
        Array& file = d.values[size_t(d.find("file"))];
        if (!root.empty() && file.text().compare(0, root.size(), root) == 0) file = Array::chars("");
      }
      Array s = Array::structArray({1, 1}, {"matlabroot", "separator", "sentinel", "function_handle"});
      s.mutableStruct().values = {Array::chars(root),
                                  Array::chars(std::string(1, char(std::filesystem::path::preferred_separator))),
                                  Array::chars("@"), f};
      return s;
    }
    // The value with all objects in it replaced by references. Inside of the section of the objects a reference is a
    // plain array; elsewhere it has the class of the object.
    Array refer(const Array& a, bool inside) {
      struct Level {
        int& d;
        explicit Level(int& n) : d(n) {
          if (++d > maxNesting) raise("save: the objects are nested too deeply", "Eigenkleid:save:notSupported");
        }
        ~Level() { --d; }
      } level(depth);
      if (const std::optional<Array> f = describedHandle(a, inside)) {
        if (!inside) {
          auto o = std::make_shared<Opaque>();
          o->cls = "function_handle";
          o->value = *f;
          return Array::object(o);
        }
        const uint32_t c = classNumber("function_handle_object"), id = uint32_t(objects.size()) + 1;
        objects.push_back({c, 0, 0});
        setBlock(id, {{"any", *f}}, true);
        return words({6, 1}, {objectMark, 2, 1, 1, id, c});
      }
      if (takes(a)) {
        const Array r = add(a);
        if (inside) return r;
        auto o = std::make_shared<Opaque>();
        o->cls = classOf(a);
        o->value = r;
        return Array::object(o);
      }
      if (!a.is(ClassId::Cell) && !a.is(ClassId::Struct)) return a;
      Array r = a;
      auto& v = a.is(ClassId::Cell) ? r.template mutableData<Array>() : r.mutableStruct().values;
      for (Array& x : v) x = refer(x, inside);
      return r;
    }
    static Array packed(const Array& a) {
      const auto& text = a.template data<std::string>();
      std::vector<uint64_t> v{1, uint64_t(a.dims().size())};
      for (Index d : a.dims()) v.push_back(uint64_t(d));
      std::u16string all;
      for (const std::string& t : text) {
        const Array u = Array::chars(t);
        const auto& c = u.template data<char16_t>();
        v.push_back(c.size());
        all.append(c.begin(), c.end());
      }
      const size_t head = v.size();
      v.resize(head + (all.size() + 3) / 4, 0);
      std::memcpy(v.data() + head, all.data(), 2 * all.size());
      const Index n = Index(v.size());
      return Array::make(ClassId::UInt64, {1, n}, std::move(v));
    }
    // The section: a version 5 matrix of bytes that holds the property table and the values.
    std::string section() {
      std::string m, body;
      std::vector<uint32_t> at;
      std::vector<std::pair<uint32_t, uint32_t>> parts;  // of the class names: the package and the name in it
      for (const std::string& c : classes) {
        const size_t dot = c.rfind('.');
        parts.emplace_back(dot == std::string::npos ? 0 : nameOf(c.substr(0, dot)),
                           nameOf(c.substr(dot == std::string::npos ? 0 : dot + 1)));
      }
      std::vector<Array> initial{Array::structArray({1, 0}, {})};
      for (const Array& d : defaults) initial.push_back(refer(d, true));
      for (const std::string& n : names) body += n + '\0';
      body.append((8 - body.size() % 8) % 8, '\0');
      auto here = [&] { at.push_back(uint32_t(40 + body.size())); };
      auto put = [&](std::initializer_list<uint32_t> v) {
        for (uint32_t x : v) raw(body, x);
      };
      auto blocks = [&](const auto& list) {
        put({0, 0});
        for (const auto& b : list) {
          put({uint32_t(b.size())});
          for (const auto& x : b) put({x.first, 1, x.second});
          body.append((8 - body.size() % 8) % 8, '\0');
        }
      };
      here();
      put({0, 0, 0, 0});
      for (const auto& c : parts) put({c.first, c.second, 0, 0});
      here();
      blocks(stringProps);
      here();
      put({0, 0, 0, 0, 0, 0});
      for (const auto& o : objects) put({o[0], 0, 0, o[1], o[2], o[2]});
      here();
      blocks(otherProps);
      here();
      for (size_t k = 0; k <= std::max(otherProps.size(), objects.size()); ++k) put({0, 0});
      here();
      here();
      put({0, 0});
      here();
      put({0, 0, 0, 0});
      raw(m, uint32_t(4));
      raw(m, uint32_t(names.size()));
      for (uint32_t x : at) raw(m, x);
      m += body;
      const Index n = Index(classes.size()) + 1;
      auto column = [](ClassId c, Index rows, auto v) { return Array::make(c, {rows, 1}, std::move(v)); };
      std::vector<Array> cells{column(ClassId::UInt8, Index(m.size()), std::vector<uint8_t>(m.begin(), m.end())),
                               Array()};
      cells.insert(cells.end(), values.begin(), values.end());
      const std::vector<Array> none(size_t(n), Array::structArray({1, 0}, {}));
      cells.push_back(column(ClassId::Cell, n, none));
      cells.push_back(column(ClassId::Int32, n, std::vector<int32_t>(size_t(n), 0)));
      cells.push_back(column(ClassId::Cell, n, initial));
      const Index count = Index(cells.size());
      const std::string wrapper = opaque("", "FileWrapper__", column(ClassId::Cell, count, std::move(cells)));
      // A structure with the one field MCOS.
      std::string st;
      const uint32_t flags[2] = {2, 0}, one[2] = {1, 1};
      element(st, UInt32, flags, 8);
      element(st, Int32, one, 8);
      element(st, Int8, "", 0);
      raw(st, uint32_t(4u << 16 | Int32));
      raw(st, uint32_t(5));
      element(st, Int8, "MCOS", 5);
      st += wrapper;
      std::string z("\0\1IM\0\0\0\0", 8);
      raw(z, uint32_t(Matrix));
      raw(z, uint32_t(st.size()));
      z += st;
      return matrix("", Array::make(ClassId::UInt8, {1, Index(z.size())}, std::vector<uint8_t>(z.begin(), z.end())));
    }
  };
  // A value of a class: the kind of class system, the class name and the reference.
  static std::string opaque(const std::string& name, const std::string& cls, const Array& value) {
    std::string s, out;
    const uint32_t flags[2] = {17, 0};
    element(s, UInt32, flags, 8);
    element(s, Int8, name.data(), name.size());
    element(s, Int8, "MCOS", 4);
    element(s, Int8, cls.data(), cls.size());
    s += matrix("", value);
    raw(out, uint32_t(Matrix));
    raw(out, uint32_t(s.size()));
    return out + s;
  }
  static std::string functionHandle(const std::string& name, const Array& description, const Dims& dims = {1, 1}) {
    std::string s;
    const uint32_t flags[2] = {16, 0};
    const std::vector<int32_t> d(dims.begin(), dims.end());
    element(s, UInt32, flags, 8);
    element(s, Int32, d.data(), 4 * d.size());
    element(s, Int8, name.data(), name.size());
    s += matrix("", description);
    std::string out;
    raw(out, uint32_t(Matrix));
    raw(out, uint32_t(s.size()));
    return out + s;
  }
  // An empty array of handles. Its size is enough for load. GNU Octave needs a description to read the file; with this
  // one it makes a handle without a name, so that the other values of a cell array keep their places.
  static std::string emptyHandles(const std::string& name, const Dims& dims) {
    const auto parts = ObjectWriter::handleParts;
    const Array f =
        parts({{"function", Array::chars("")}, {"type", Array::chars("simple")}, {"file", Array::chars("")}});
    return functionHandle(name,
                          parts({{"matlabroot", Array::chars("")},
                                 {"separator", Array::chars("/")},
                                 {"sentinel", Array::chars("@")},
                                 {"function_handle", f}}),
                          dims);
  }
  static std::string matrix(const std::string& name, const Array& a) {
    const Nested nested;
    if (a.is(ClassId::FunctionHandle) && a.isEmpty()) return emptyHandles(name, a.dims());
    Array inner;
    if (a.is(ClassId::Object) && !a.data<ObjectPtr>().empty())
      if (const auto* o = dynamic_cast<const Opaque*>(a.object().get()))
        return o->cls == "function_handle" ? functionHandle(name, o->value) : opaque(name, o->cls, o->value);
    if (a.is(ClassId::Object) && !a.data<ObjectPtr>().empty() && a.object() && a.object()->shown(inner))
      return matrix(name, inner);
    static const ClassId ids[] = {ClassId::Double, ClassId::Single, ClassId::Int8,   ClassId::UInt8, ClassId::Int16,
                                  ClassId::UInt16, ClassId::Int32,  ClassId::UInt32, ClassId::Int64, ClassId::UInt64};
    uint32_t cls = 0;
    for (uint32_t k = 0; k < 10; ++k)
      if (a.is(ids[k])) cls = 6 + k;
    if (a.is(ClassId::Cell)) cls = 1;
    if (a.is(ClassId::Struct)) cls = 2;
    if (a.is(ClassId::Char)) cls = 4;
    if (a.is(ClassId::Logical)) cls = 9;
    if (a.isSparse()) cls = 5;
    if (!cls) raise("save: values of class " + a.className() + " are not supported", "Eigenkleid:save:notSupported");
    std::string s;
    uint32_t flags[2] = {cls | (a.isComplex() ? 0x800u : 0u) | (a.is(ClassId::Logical) ? 0x200u : 0u),
                         a.isSparse() ? uint32_t(std::max<Index>(a.nnz(), 1)) : 0u};
    element(s, UInt32, flags, 8);
    std::vector<int32_t> d(a.dims().begin(), a.dims().end());
    element(s, Int32, d.data(), 4 * d.size());
    element(s, Int8, name.data(), name.size());
    if (a.isSparse()) {
      a.visitSparse([&](auto tag) {
        using T = decltype(tag);
        const SparseStorage<T>& m = a.sparseData<T>();
        std::vector<int32_t> ir, jc{0};
        std::vector<T> v;
        for (Index c = 0; c < m.outerSize(); ++c) {
          for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it) {
            ir.push_back(int32_t(it.row()));
            v.push_back(it.value());
          }
          jc.push_back(int32_t(ir.size()));
        }
        values(s, ir);
        values(s, jc);
        values(s, v);
        return 0;
      });
    } else if (a.is(ClassId::Cell)) {
      for (const Array& x : a.data<Array>()) s += matrix("", x);
    } else if (a.is(ClassId::Struct)) {
      const StructData& sd = a.structData();
      size_t w = 32;
      for (const std::string& f : sd.fields) w = std::max(w, f.size() + 1);
      raw(s, uint32_t(4u << 16 | Int32));
      raw(s, uint32_t(w));
      std::string names;
      for (std::string f : sd.fields) {
        f.resize(w, '\0');
        names += f;
      }
      element(s, Int8, names.data(), names.size());
      for (const Array& x : sd.values) s += matrix("", x);
    } else {
      a.visitAllArithmetic([&](auto tag) {
        values(s, a.data<decltype(tag)>());
        return 0;
      });
    }
    if (s.size() > 0xFFFFFFF0u)
      raise("save: the variable is too large for a version 5 MAT-file", "Eigenkleid:save:tooLarge");
    std::string out;
    raw(out, uint32_t(Matrix));
    raw(out, uint32_t(s.size()));
    return out + s;
  }
  // Whether write takes the value; it can be a cell array or a structure with values that have no form in the file.
  static bool writable(In& in, const Array& a) {
    if (a.numel() < (1 << 26) && !a.isSparse() && (isArithmeticClass(a.classId()) || a.is(ClassId::Char))) return true;
    std::string bytes;
    return written(in, {{"x", a}}, bytes);
  }
  // The file as bytes, or false when a value has no form in the file.
  static bool written(In& in, const Vars& vars, std::string& bytes) {
    try {
      bytes = write(in, vars);
      return true;
    } catch (const Error& e) {
      if (e.identifier() == visibleId("Eigenkleid:save:notSupported") ||
          e.identifier() == visibleId("Eigenkleid:save:tooLarge"))
        return false;
      throw;
    }
  }
  static std::string write(In& in, const Vars& vars) {
    std::string s = "MATLAB 5.0 MAT-file, written by Eigenkleid";
    s.resize(124, ' ');
    raw(s, uint16_t(0x0100));
    s += "IM";
    ObjectWriter objects{in, {}, {}, {}, {}, {}, 0, {}, {}, {}, {}};
    for (const auto& v : vars) s += matrix(v.first, objects.refer(v.second, false));
    if (!objects.classes.empty()) {
      const uint64_t at = s.size();
      std::memcpy(&s[116], &at, sizeof at);
      s += objects.section();
    }
    return s;
  }

  struct Reader {
    const std::string& s;
    size_t p, end;
    [[noreturn]] static void bad() { raise("load: the file is damaged", "Eigenkleid:load:corruptFile"); }
    template <typename T>
    T get() {
      if (p + sizeof(T) > end) bad();
      T v;
      std::memcpy(&v, s.data() + p, sizeof v);
      p += sizeof v;
      return v;
    }
    // The next element: its type and the position and size of its data.
    uint32_t next(size_t& at, size_t& bytes) {
      uint32_t t = get<uint32_t>();
      if (t >> 16) {
        bytes = t >> 16;
        at = p;
        p += 4;
        t &= 0xFFFF;
      } else {
        bytes = get<uint32_t>();
        at = p;
        p += bytes;
        if (t != Compressed) p += (8 - bytes % 8) % 8;
      }
      if (at + bytes > end) bad();
      p = std::min(p, end);
      return t;
    }
    template <typename T>
    std::vector<T> numbers() {
      size_t at = 0, n = 0;
      uint32_t t = next(at, n);
      std::vector<T> out;
      auto read = [&](auto tag) {
        using S = decltype(tag);
        out.resize(n / sizeof(S));
        for (size_t k = 0; k < out.size(); ++k) {
          S v;
          std::memcpy(&v, s.data() + at + k * sizeof v, sizeof v);
          if constexpr (std::is_floating_point<S>::value && std::is_integral<T>::value)
            out[k] = castScalar<T>(v);
          else
            out[k] = T(v);
        }
      };
      switch (t) {
        case Int8:
          read(int8_t());
          break;
        case UInt8:
        case Utf8:
          read(uint8_t());
          break;
        case Int16:
          read(int16_t());
          break;
        case UInt16:
        case Utf16:
          read(uint16_t());
          break;
        case Int32:
          read(int32_t());
          break;
        case UInt32:
          read(uint32_t());
          break;
        case Single:
          read(float());
          break;
        case Double:
          read(double());
          break;
        case Int64:
          read(int64_t());
          break;
        case UInt64:
          read(uint64_t());
          break;
        default:
          bad();
      }
      return out;
    }
  };

  // A function handle of a file by the structure that describes it; ObjectReader makes the handle.
  static Array savedHandle(const Array& description) {
    auto f = std::make_shared<Opaque>();
    f->cls = "function_handle";
    f->value = description;
    return Array::object(f);
  }
  static Array readMatrix(Reader r, std::string& name, int depth = 0) {
    if (depth > 200) Reader::bad();
    if (r.p == r.end) return Array();
    std::vector<uint32_t> flags = r.template numbers<uint32_t>();
    if (flags.empty()) Reader::bad();
    uint32_t cls = flags[0] & 0xFF;
    if (cls == 17) {
      size_t at = 0, bytes = 0;
      r.next(at, bytes);
      name = r.s.substr(at, bytes);
      r.next(at, bytes);
      const bool known = r.s.compare(at, bytes, "MCOS") == 0;
      r.next(at, bytes);
      if (!known) return unread(r.s.substr(at, bytes));
      if (r.next(at, bytes) != Matrix) Reader::bad();
      std::string ignored;
      return readMatrix(Reader{r.s, at, at + bytes}, ignored, depth + 1);
    }
    bool cplx = flags[0] & 0x800, logical = flags[0] & 0x200;
    if (cls < 1 || cls > 16) raise("load: the file has a value of an unknown class", "Eigenkleid:load:notSupported");
    Dims d;
    double total = 1;
    for (int32_t x : r.template numbers<int32_t>()) {
      if (x < 0) Reader::bad();
      d.push_back(x);
      total *= x;
    }
    if (d.size() < 2) Reader::bad();
    if (cls != 5 && total > maxElements()) Reader::bad();
    size_t at = 0, bytes = 0;
    r.next(at, bytes);
    name = r.s.substr(at, bytes);
    auto child = [&]() {
      size_t a2 = 0, n2 = 0;
      if (r.next(a2, n2) != Matrix) Reader::bad();
      std::string ignored;
      return readMatrix(Reader{r.s, a2, a2 + n2}, ignored, depth + 1);
    };
    if (cls == 16 && total == 0) return Array::make(ClassId::FunctionHandle, d, std::vector<HandlePtr>());
    if (cls == 16) return savedHandle(child());
    if (cls == 1) {
      if (total > double(r.end - r.p)) Reader::bad();
      std::vector<Array> v;
      for (Index k = 0; k < numelOf(d); ++k) v.push_back(child());
      return Array::make(ClassId::Cell, d, std::move(v));
    }
    std::string kind;
    if (cls == 3) {  // an object of a class without classdef; after the name of the class it is as a structure
      r.next(at, bytes);
      kind = r.s.substr(at, bytes).c_str();
      if (kind != "inline") return unread(kind);
    }
    if (cls == 2 || cls == 3) {
      std::vector<int32_t> w = r.template numbers<int32_t>();
      r.next(at, bytes);
      if (w.empty() || w[0] <= 0 || total > double(r.end)) Reader::bad();
      std::vector<std::string> fields;
      for (size_t k = 0; k + size_t(w[0]) <= bytes; k += size_t(w[0]))
        fields.push_back(r.s.substr(at + k, size_t(w[0])).c_str());
      Array a = Array::structArray(d, fields);
      for (Array& x : a.mutableStruct().values) x = child();
      if (cls == 2) return a;
      auto f = std::make_shared<Opaque>();
      f->cls = kind;
      f->value = a;
      return Array::object(f);
    }
    if (cls == 5) {
      if constexpr (Config::sparse) {
        std::vector<Index> ir = r.template numbers<Index>(), jc = r.template numbers<Index>();
        std::vector<double> re = r.template numbers<double>(), im;
        if (cplx) im = r.template numbers<double>();
        if (Index(jc.size()) != d[1] + 1) Reader::bad();
        auto build = [&](auto tag, ClassId c) {
          using T = decltype(tag);
          Triplets<T> t;
          for (Index j = 0; j < d[1]; ++j)
            for (Index k = jc[size_t(j)]; k < jc[size_t(j) + 1]; ++k) {
              if (k < 0 || size_t(k) >= re.size() || size_t(k) >= ir.size() || ir[size_t(k)] < 0 ||
                  ir[size_t(k)] >= d[0])
                Reader::bad();
              if constexpr (is_complex<T>::value)
                t.emplace_back(ir[size_t(k)], j, T(re[size_t(k)], size_t(k) < im.size() ? im[size_t(k)] : 0));
              else if constexpr (std::is_same<T, uint8_t>::value)  // a logical value, also in a damaged file
                t.emplace_back(ir[size_t(k)], j, T(re[size_t(k)] != 0));
              else
                t.emplace_back(ir[size_t(k)], j, T(re[size_t(k)]));
            }
          return SparseOps<Config>::template fromTriplets<T>(c, d[0], d[1], t);
        };
        if (cplx) return build(std::complex<double>(), ClassId::Double);
        if (logical) return build(uint8_t(), ClassId::Logical);
        return build(double(), ClassId::Double);
      } else {
        raise("load: sparse arrays are disabled in this build");
      }
    }
    auto dense = [&](auto tag, ClassId c) {
      using T = decltype(tag);
      std::vector<T> v = r.template numbers<T>();
      if (Index(v.size()) != numelOf(d)) Reader::bad();
      if constexpr (!std::is_same<T, char16_t>::value)
        if (cplx && c != ClassId::Logical) {
          std::vector<T> im = r.template numbers<T>();
          if (im.size() != v.size()) Reader::bad();
          if constexpr (std::is_integral<T>::value) {
            return Array::complexInteger(Array::make(c, d, std::move(v)), Array::make(c, d, std::move(im)));
          } else {
            std::vector<std::complex<T>> z;
            for (size_t k = 0; k < v.size(); ++k) z.emplace_back(v[k], im[k]);
            return Array::make(c, d, std::move(z), true);
          }
        }
      return Array::make(c, d, std::move(v));
    };
    switch (cls) {
      case 4:
        return dense(char16_t(), ClassId::Char);
      case 6:
        return logical ? dense(uint8_t(), ClassId::Logical) : dense(double(), ClassId::Double);
      case 7:
        return dense(float(), ClassId::Single);
      case 8:
        return dense(int8_t(), ClassId::Int8);
      case 9:
        return dense(uint8_t(), logical ? ClassId::Logical : ClassId::UInt8);
      case 10:
        return dense(int16_t(), ClassId::Int16);
      case 11:
        return dense(uint16_t(), ClassId::UInt16);
      case 12:
        return dense(int32_t(), ClassId::Int32);
      case 13:
        return dense(uint32_t(), ClassId::UInt32);
      case 14:
        return dense(int64_t(), ClassId::Int64);
      default:
        return dense(uint64_t(), ClassId::UInt64);
    }
  }
  // The objects in the last section of a file.
  struct ObjectReader {
    In& in;
    mutable std::map<uint32_t, Array> done;  // the objects by their numbers
    mutable std::vector<size_t> places[4];   // of the blocks of properties, for each region
    std::vector<Array> cells;
    std::string meta;
    std::vector<std::string> names;
    uint32_t at[8] = {};
    mutable Lost lost;                                           // the parts of objects that were not read
    mutable std::string variable;                                // the one that is read now
    mutable std::set<std::pair<uint32_t, std::string>> reading;  // variables of function handles, by their workspaces

    uint32_t word(size_t p) const {
      if (p + 4 > meta.size()) Reader::bad();
      uint32_t v;
      std::memcpy(&v, meta.data() + p, 4);
      return v;
    }
    explicit ObjectReader(In& interpreter) : in(interpreter) {}  // for a file without objects
    ObjectReader(In& interpreter, std::vector<Array> parts) : in(interpreter), cells(std::move(parts)) { readNames(); }
    ObjectReader(In& interpreter, const Array& section) : in(interpreter) {
      if (!section.is(ClassId::UInt8) || section.numel() < 16) Reader::bad();
      const auto& b = section.template data<uint8_t>();
      const std::string z(b.begin(), b.end());
      Reader q{z, 8, z.size()};
      size_t p = 0, n = 0;
      std::string ignored;
      if (q.next(p, n) != Matrix) Reader::bad();
      const Array outer = readMatrix(Reader{z, p, p + n}, ignored);
      if (!outer.is(ClassId::Struct) || outer.numel() != 1) Reader::bad();
      if (outer.structData().find("MCOS") < 0) return;  // only objects of other systems
      const Array inner = outer.structData().values[size_t(outer.structData().find("MCOS"))];
      if (!inner.is(ClassId::Cell) || inner.isEmpty()) Reader::bad();
      cells = inner.template data<Array>();
      readNames();
    }
    void readNames() {
      if (cells.empty() || !cells[0].is(ClassId::UInt8)) Reader::bad();
      const auto& m = cells[0].template data<uint8_t>();
      meta.assign(m.begin(), m.end());
      if (word(0) < 2 || word(0) > 4) raise("load: unknown version of the object data", "Eigenkleid:load:notSupported");
      for (size_t k = 0; k < 8; ++k) at[k] = word(8 + 4 * k);
      for (size_t k = 40; names.size() < word(4) && k < meta.size(); k += names.back().size() + 1)
        names.emplace_back(meta.c_str() + k);
    }
    static bool isReference(const Array& a) {
      return a.is(ClassId::UInt32) && a.numel() >= 5 && a.template data<uint32_t>()[0] == objectMark;
    }
    // Whether resolve changes the value.
    bool holds(const Array& a) const {
      const auto some = [this](const std::vector<Array>& v) {
        return std::any_of(v.begin(), v.end(), [this](const Array& x) { return holds(x); });
      };
      if (a.is(ClassId::Cell)) return some(a.template data<Array>());
      if (a.is(ClassId::Struct)) return some(a.structData().values);
      return a.is(ClassId::Object) ? dynamic_cast<const Opaque*>(a.object().get()) != nullptr
                                   : !meta.empty() && a.is(ClassId::UInt32);
    }
    std::string nameOf(uint32_t k) const {
      if (k < 1 || k > names.size()) Reader::bad();
      return names[k - 1];
    }
    // The full name of class number k.
    std::string className(uint32_t k) const {
      const uint32_t package = word(at[0] + 16 * size_t(k));
      return (package ? nameOf(package) + "." : std::string()) + nameOf(word(at[0] + 16 * size_t(k) + 4));
    }
    // The properties in block number k of a region. Without resolved the references in them stay.
    std::vector<std::pair<std::string, Array>> properties(size_t region, uint32_t k, int depth,
                                                          bool resolved = true) const {
      // The blocks have different sizes; the places that are known already are kept.
      std::vector<size_t>& place = places[region];
      if (place.empty()) place.push_back(at[region]);
      while (place.size() <= k) place.push_back(place.back() + (4 + 12 * size_t(word(place.back())) + 7) / 8 * 8);
      const size_t p = place[k];
      std::vector<std::pair<std::string, Array>> out;
      const uint32_t n = word(p);
      for (uint32_t j = 0; j < n; ++j) {
        const uint32_t name = word(p + 4 + 12 * size_t(j)), kind = word(p + 8 + 12 * size_t(j)),
                       v = word(p + 12 + 12 * size_t(j));
        if (kind == 1 && size_t(v) + 2 >= cells.size()) Reader::bad();
        out.emplace_back(nameOf(name), kind == 0   ? Array::chars(nameOf(v))
                                       : kind == 1 ? (resolved ? withoutUnread(resolve(cells[size_t(v) + 2], depth + 1),
                                                                               variable + "." + nameOf(name), lost)
                                                               : cells[size_t(v) + 2])
                                                   : Array::logical(v != 0));
      }
      return out;
    }
    static Array structOf(const std::vector<std::pair<std::string, Array>>& p) {
      std::vector<std::string> fields;
      std::vector<Array> v;
      for (const auto& x : p) {
        fields.push_back(x.first);
        v.push_back(x.second);
      }
      Array s = Array::structArray({1, 1}, fields);
      s.mutableStruct().values = std::move(v);
      return s;
    }
    void warn(const std::string& s) const { in.printError("Warning: load: " + s + "\n"); }
    // Object number k, which has class number c.
    Array objectOf(uint32_t k, uint32_t c, int depth) const {
      try {
        return objectFrom(k, c, depth);
      } catch (const Error& e) {
        const std::string cls = className(c);
        // The layout is not known, or the variables of a table do not fit together because of such values.
        if (e.identifier() != visibleId("Eigenkleid:load:notSupported") &&
            (cls != "table" || e.identifier() == visibleId("Eigenkleid:load:corruptFile")))
          throw;
        return done[k] = unread(cls);
      }
    }
    Array objectFrom(uint32_t k, uint32_t c, int depth) const {
      const auto known = done.find(k);
      if (known != done.end()) return known->second;
      const size_t object = at[2] + 24 * size_t(k);
      const std::string cls = className(c);
      const uint32_t whole = word(object + 12), normal = word(object + 16);
      if (cls == "function_handle_object") {
        const auto p = whole ? properties(1, whole, depth, false) : properties(3, normal, depth, false);
        return done[k] = p.size() == 1 ? handleOf(p[0].second, depth) : unread("function_handle");
      }
      if (cls == "string" || cls == "table" || cls == "containers.Map") {
        if (cls == "containers.Map")
          done[k] = in.callLibrary("containers.Map", {}, 1).at(0);  // its values can refer to it
        const auto p = whole ? properties(1, whole, depth) : properties(3, normal, depth);
        const auto get = [&](const char* n) -> const Array& {
          for (const auto& x : p)
            if (x.first == n) return x.second;
          static const Array none = Array::cellRow({});  // a table without variables does not have it
          if (cls == "table" && std::string(n) == "data") return none;
          raise("load: the " + cls + " has an unknown layout", "Eigenkleid:load:notSupported");
        };
        if (cls == "containers.Map") return fillMap(done[k], get("serialization")), done[k];
        return done[k] = cls == "string" ? unpacked(get("any")) : table(get);
      }
      static const std::set<std::string> arrays = {"datetime", "duration", "calendarDuration", "categorical"};
      if (!whole && arrays.count(cls))
        if (const ObjectPtr p = restoredObject<Config>(cls, properties(3, normal, depth)))
          return done[k] = Array::object(p);
      if (!whole && (cls == "sym" || cls == "symfun") && in.isLibraryFunction("el_sym_restored")) {
        const Array *expressions = nullptr, *names = nullptr;
        const auto p = properties(3, normal, depth);
        for (const auto& x : p) (x.first == "expressions" ? expressions : names) = &x.second;
        if (p.size() == 2 && expressions && names && expressions->is(ClassId::Cell) && names->is(ClassId::Cell))
          return done[k] = in.callLibrary("el_sym_restored", {*expressions, *names}, 1).at(0);
      }
      if (cls == "timetable") {
        const auto p = whole ? properties(1, whole, depth) : properties(3, normal, depth);
        const ObjectPtr t = p.size() == 1 ? restoredTimetable<Config>(p[0].second) : nullptr;
        return done[k] = t ? Array::object(t) : unread(cls);
      }
      const Array shell = in.savedShell(cls);
      if (shell.is(ClassId::Object)) done[k] = shell;  // its own values can refer to it
      SavedObject parts;
      if (whole) {
        const auto p = properties(1, whole, depth);
        parts.whole = p.size() == 1 && p[0].first == "any";
        if (parts.whole)
          parts.value = p[0].second;
        else
          parts.props = p;
      } else {
        parts.props = properties(3, normal, depth);
        const Array& initial = cells.back();
        if (initial.is(ClassId::Cell) && Index(c) < initial.numel())
          if (const Array& d = initial.template data<Array>()[size_t(c)]; d.is(ClassId::Struct) && d.numel() == 1)
            parts.defaults = fieldsOf(resolve(d, depth + 1));
      }
      if (shell.is(ClassId::Object)) return done[k] = in.fromParts(shell, parts);
      warn("class '" + cls + "' is not found or cannot have this object; the values are in a structure");
      if (parts.whole) return done[k] = parts.value;
      for (const auto& d : parts.defaults)
        if (std::none_of(parts.props.begin(), parts.props.end(), [&](const auto& p) { return p.first == d.first; }))
          parts.props.push_back(d);
      return done[k] = structOf(parts.props);
    }
    // The value of the field of a structure with one element, or null.
    static const Array* fieldOf(const Array& s, const char* name) {
      if (!s.is(ClassId::Struct) || s.numel() != 1) return nullptr;
      const int k = s.structData().find(name);
      return k < 0 ? nullptr : &s.structData().values[size_t(k)];
    }
    // The function that inline() made: its expression and the names of its arguments, one in each row.
    Array inlineOf(const Array& s) const {
      const Array *expr = fieldOf(s, "expr"), *args = fieldOf(s, "args");
      if (!expr || !args || !expr->is(ClassId::Char) || !args->is(ClassId::Char) || expr->isEmpty())
        return unread("inline");
      std::vector<Array> v{*expr};
      for (const std::string& row : Lib<Config>::textRows(*args))
        v.push_back(Array::chars(row.substr(0, row.find_first_of(" \0", 0, 2))));
      try {
        return in.callLibrary("inline", v, 1).at(0);
      } catch (const Error&) {
        return unread("inline");
      }
    }
    // The function handle that a structure describes. A named function is searched when the handle is called; the path
    // of its file belongs to another computer. The text of an anonymous one starts with "sf%", a number and "@"; its
    // workspace is an object with two values: the workspace around it, and a structure of variables. The other fields
    // and kinds of handles are not known. The meaning of the fields comes from files in packages, read with SciPy.
    Array handleOf(const Array& s, int depth) const {
      const Array unknown = unread("function_handle"), *f = fieldOf(s, "function_handle");
      const Array *type = f ? fieldOf(*f, "type") : nullptr, *text = f ? fieldOf(*f, "function") : nullptr;
      if (!type || !text || !type->is(ClassId::Char) || !text->is(ClassId::Char)) return unknown;
      std::string t = text->text();
      auto h = std::make_shared<FunctionHandle>();
      if (type->text() == "simple") {
        const auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_' || c == '.'; };
        if (t.empty() || !std::isalpha((unsigned char)t[0]) || !std::all_of(t.begin(), t.end(), word)) return unknown;
        h->name = h->text = t;
        return Array::handle(h);
      }
      if (type->text() != "anonymous") return unknown;
      if (t.compare(0, 3, "sf%") == 0) t.erase(0, t.find_first_not_of("0123456789", 3));
      if (t.empty() || t[0] != '@') return unknown;
      try {
        const Array made = in.makeHandle(t);
        if (!made.handle()->anon) return unknown;
        *h = *made.handle();
      } catch (const Error&) {
        return unknown;
      }
      std::set<std::string> used;
      collectNames(h->anon->body.get(), used);
      for (const std::string& p : h->anon->params) used.erase(p);
      const Array* w = fieldOf(*f, "workspace");
      const Array none;
      if (!w) w = &none;
      std::vector<std::pair<uint32_t, Array>> spaces;  // of this function first
      while (!w->isEmpty()) {
        if (!isReference(*w) || w->numel() != 6 || meta.empty()) return unknown;
        const auto& v = w->template data<uint32_t>();
        const uint32_t k = v[4];
        if (k == 0) break;
        if (className(v[5]) != "function_handle_workspace" || spaces.size() > 1000) return unknown;
        const size_t object = at[2] + 24 * size_t(k);
        const auto p = word(object + 12) ? properties(1, word(object + 12), depth, false)
                                         : properties(3, word(object + 16), depth, false);
        if (p.size() != 1 || !p[0].second.is(ClassId::Cell) || p[0].second.numel() != 2) return unknown;
        spaces.emplace_back(k, p[0].second);
        const auto& parts = spaces.back().second.template data<Array>();
        if (!parts[1].is(ClassId::Struct) || parts[1].numel() != 1) return unknown;
        w = &parts[0];
      }
      // Only the variables that the function uses: the workspace around it can hold everything, also this handle.
      for (const std::string& name : used)
        for (const auto& space : spaces)
          if (const Array* x = fieldOf(space.second.template data<Array>()[1], name.c_str())) {
            if (!reading.emplace(space.first, name).second) return unknown;
            Array value = resolve(*x, depth + 1);
            reading.erase({space.first, name});
            if (holdsUnread(value)) return unknown;
            h->captured.emplace_back(name, std::move(value));
            break;
          }
      return Array::handle(h);
    }
    static std::vector<std::pair<std::string, Array>> fieldsOf(const Array& s) {
      std::vector<std::pair<std::string, Array>> out;
      const StructData& d = s.structData();
      for (size_t j = 0; j < d.fields.size(); ++j) out.emplace_back(d.fields[j], d.values[j]);
      return out;
    }
    void fillMap(const Array& target, const Array& s) const {
      if (!s.is(ClassId::Struct) || s.numel() != 1) Reader::bad();
      const StructData& d = s.structData();
      const auto field = [&](const char* n) {
        const int k = d.find(n);
        if (k < 0) raise("load: the containers.Map has an unknown layout", "Eigenkleid:load:notSupported");
        return d.values[size_t(k)];
      };
      auto& m = static_cast<DictionaryObject<Config>&>(*target.object());
      m.charKeys = field("keyType").text() == "char";
      if (DictionaryObject<Config>::isNumberType(field("keyType").text())) m.numberType = field("keyType").text();
      m.valueType = field("valueType").text();
      const Array keys = field("keys"), values = field("values");
      if (keys.isEmpty()) return;
      const std::vector<Array> k = DictionaryObject<Config>::split(keys);
      if (!values.is(ClassId::Cell) || size_t(values.numel()) != k.size()) Reader::bad();
      for (size_t j = 0; j < k.size(); ++j) m.put(k[j], values.template data<Array>()[j]);
    }
    static bool isMembers(const Array& a) {
      return a.is(ClassId::Struct) && a.numel() == 1 && a.structData().fields.size() == 6 &&
             a.structData().fields[0] == "EnumerationInstanceTag" && a.structData().values[0].is(ClassId::UInt32);
    }
    // The number of a member of an enumeration that derives from a builtin class.
    Array memberValue(const Array& a, int depth) const {
      if (!isReference(a) || a.numel() != 6) return resolve(a, depth + 1);
      const auto p = properties(3, word(at[2] + 24 * size_t(a.template data<uint32_t>()[4]) + 16), depth);
      if (p.size() != 1) Reader::bad();
      return p[0].second;
    }
    // Members of an enumeration, or a structure that describes them when the class does not have them.
    Array members(const Array& a, int depth) const {
      const std::vector<Array>& v = a.structData().values;
      for (size_t k : {size_t(1), size_t(2), size_t(4), size_t(5)})
        if (!v[k].is(ClassId::UInt32)) Reader::bad();
      if (v[1].numel() != 1) Reader::bad();
      const std::string cls = className(v[1].template data<uint32_t>()[0]);
      std::vector<Array> found, names;
      if (!v[3].is(ClassId::Cell)) Reader::bad();
      std::vector<Array> values;  // of the builtin class
      for (const Array& x : v[3].template data<Array>()) values.push_back(memberValue(x, depth));
      std::string lost, changed;
      for (uint32_t n : v[2].template data<uint32_t>()) {
        const std::string name = nameOf(n);
        names.push_back(Array::chars(name));
        found.push_back(in.savedMember(cls, name));
        if (!found.back().is(ClassId::Object)) {
          if (lost.empty()) lost = name;
        } else if (names.size() <= values.size() && In::holdsBuiltin(found.back()) &&
                   !Lib<Config>::equalValues(static_cast<const ClassObject&>(*found.back().object()).base,
                                             values[names.size() - 1], true)) {
          changed = name;
        }
      }
      const Array none = in.arrayOfClass(cls, {0, 0}, {});
      if (lost.empty() && In::isEnumeration(none)) {
        if (!changed.empty())
          warn("the member '" + changed + "' of the enumeration '" + cls +
               "' has another value now than in the file; it is loaded with the present value");
        std::vector<ObjectPtr> all;
        for (uint32_t k : v[4].template data<uint32_t>()) {
          if (k >= found.size()) Reader::bad();
          all.push_back(found[k].object());
        }
        return in.arrayOfClass(cls, v[4].dims(), std::move(all));
      }
      if (lost.empty() || !In::isEnumeration(none))
        warn("the enumeration '" + cls + "' is not found; its members are in a structure");
      else
        warn("the enumeration '" + cls + "' has no member '" + lost + "'; the members are in a structure");
      std::vector<uint32_t> index = v[4].template data<uint32_t>();
      for (uint32_t& k : index) ++k;
      const uint32_t builtin = v[5].numel() ? v[5].template data<uint32_t>()[0] : 0;
      const Index n = Index(names.size());
      Array s = a;
      s.mutableStruct().values = {v[0],
                                  Array::chars(cls),
                                  Array::make(ClassId::Cell, {n, 1}, std::move(names)),
                                  values.empty() ? Array::structArray({n, 1}, {}) : Ops<Config>::cat(1, values),
                                  Array::make(ClassId::UInt32, v[4].dims(), std::move(index)),
                                  Array::chars(builtin ? className(builtin) : "")};
      return s;
    }
    Array resolve(const Array& a, int depth = 0) const {
      if (depth > maxNesting) Reader::bad();
      if (isMembers(a)) return members(a, depth);
      if (a.is(ClassId::Cell) || a.is(ClassId::Struct)) {
        Array r = a;
        auto& v = a.is(ClassId::Cell) ? r.template mutableData<Array>() : r.mutableStruct().values;
        for (Array& x : v) x = resolve(x, depth + 1);
        return r;
      }
      if (a.is(ClassId::Object))
        if (const auto* f = dynamic_cast<const Opaque*>(a.object().get()))
          return f->cls == "inline" ? inlineOf(f->value) : handleOf(f->value, depth);
      if (!isReference(a) || meta.empty()) return a;
      const auto& w = a.template data<uint32_t>();
      const size_t nd = w[1];
      if (nd > w.size() || w.size() < nd + 3) Reader::bad();
      const Dims d(w.begin() + 2, w.begin() + 2 + std::ptrdiff_t(nd));
      const uint32_t c = w.back();
      if (w.size() == nd + 4) return objectOf(w[nd + 2], c, depth);
      double total = 1;
      for (Index x : d) total *= double(x);
      if (nd < 2 || total != double(w.size() - nd - 3)) Reader::bad();
      std::vector<Array> items;
      bool objects = true;
      for (size_t k = nd + 2; k + 1 < w.size(); ++k) {
        // An element can have a class of its own, which its record gives.
        const uint32_t own = word(at[2] + 24 * size_t(w[k]));
        items.push_back(objectOf(w[k], own ? own : c, depth));
        objects = objects && In::savesAsObject(items.back()) && items.back().template data<ObjectPtr>().size() == 1;
      }
      if (!objects) return Array::make(ClassId::Cell, d, std::move(items));
      std::vector<ObjectPtr> all;
      for (const Array& x : items) all.push_back(x.object());
      const Array r = in.arrayOfClass(className(c), d, std::move(all));
      if (!r.is(ClassId::Object)) warn("class '" + className(c) + "' is not found");
      return r;
    }
    static Array unpacked(const Array& a) {
      if (!a.is(ClassId::UInt64)) Reader::bad();
      const auto& v = a.template data<uint64_t>();
      if (v.size() < 2 || v[0] != 1 || v[1] > v.size() - 2) Reader::bad();
      Dims d(v.begin() + 2, v.begin() + 2 + std::ptrdiff_t(v[1]));
      double total = 1;
      for (Index x : d) total *= double(x);
      size_t p = 2 + size_t(v[1]);
      if (d.size() < 2 || !(total <= double(v.size() - p))) Reader::bad();
      const size_t n = size_t(total), text = p + n, all = (v.size() - text) * 4;
      const char* from = reinterpret_cast<const char*>(v.data() + text);
      std::vector<std::string> out;
      size_t at = 0;
      for (size_t k = 0; k < n; ++k) {
        const uint64_t len = v[p + k];
        if (len == ~uint64_t(0)) {  // a missing string
          out.emplace_back();
          continue;
        }
        if (len > all - at) Reader::bad();
        std::vector<char16_t> c(static_cast<size_t>(len));
        if (len > 0) std::memcpy(c.data(), from + 2 * at, 2 * c.size());
        at += c.size();
        out.push_back(Array::make(ClassId::Char, {1, Index(len)}, std::move(c)).text());
      }
      return Array::make(ClassId::String, d, std::move(out));
    }
    template <typename Get>
    static Array table(const Get& get) {
      const Array &data = get("data"), &names = get("varnames");
      if (!data.is(ClassId::Cell) || !names.is(ClassId::Cell) || data.numel() != names.numel()) Reader::bad();
      auto t = std::make_shared<TableObject<Config>>();
      const Array& rows = get("nrows");
      if (!isArithmeticClass(rows.classId()) || rows.numel() != 1) Reader::bad();
      const double nrows = rows.template elementAs<double>(0);
      if (!(nrows >= 0 && nrows <= 9e15)) Reader::bad();
      t->nrows = Index(nrows);
      for (size_t k = 0; k < size_t(data.numel()); ++k)
        t->add(names.template data<Array>()[k].text(), data.template data<Array>()[k]);
      t->setRowNames(TableObject<Config>::textList(get("rownames"), "Row name"));
      const Array& q = get("props");
      if (q.is(ClassId::Struct) && q.numel() == 1) {
        Array known = Array::structArray({1, 1}, {});
        const StructData& d = q.structData();
        for (const char* f : {"Description", "UserData", "VariableDescriptions", "VariableUnits"})
          if (d.find(f) >= 0) {
            known.mutableStruct().fields.push_back(f);
            known.mutableStruct().values.push_back(d.values[size_t(d.find(f))]);
          }
        t->setProperties(known);
      }
      return Array::object(t);
    }
  };

  // Version 4: for each matrix five int32 (type, rows, columns, complex, length of the name), the name and the values.
  // The type has the digits MOPT: byte order, 0, number format, and kind (full, text or sparse).
  static bool readVersion4(const std::string& s, Vars& out) {
    size_t at = 0;
    while (at < s.size()) {
      bool swap = false;
      auto number = [&](size_t p, size_t bytes) {
        uint64_t u = 0;
        for (size_t k = 0; k < bytes; ++k) u |= uint64_t((unsigned char)s[p + (swap ? bytes - 1 - k : k)]) << (8 * k);
        return u;
      };
      if (s.size() - at < 20) return false;
      swap = number(at, 4) > 9999;
      const uint64_t type = number(at, 4), format = type / 10 % 10, kind = type % 10;
      if (type > 9999 || type / 1000 != (swap ? 1 : 0) || type / 100 % 10 != 0 || format > 5 || kind > 2) return false;
      const uint64_t rows = number(at + 4, 4), cols = number(at + 8, 4), imaginary = number(at + 12, 4),
                     length = number(at + 16, 4);
      at += 20;
      if (rows > INT32_MAX || cols > INT32_MAX || imaginary > 1 || length < 2 || length > s.size() - at) return false;
      const std::string name = s.substr(at, length - 1);
      const auto word = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
      if (s[at + length - 1] != '\0' || !std::isalpha((unsigned char)name[0]) ||
          !std::all_of(name.begin(), name.end(), word))
        return false;
      at += length;
      const size_t bytes = format == 0 ? 8 : format < 3 ? 4 : format < 5 ? 2 : 1, left = (s.size() - at) / bytes;
      const uint64_t n = rows * cols;
      if (n > left || (imaginary && n > left / 2)) return false;
      std::vector<std::vector<double>> part(size_t(imaginary) + 1, std::vector<double>(size_t(n)));
      for (std::vector<double>& v : part)
        for (double& x : v) {
          const uint64_t u = number(at, bytes);
          const uint32_t w = uint32_t(u);
          float f;
          std::memcpy(&f, &w, 4);
          if (format == 0)
            std::memcpy(&x, &u, 8);
          else
            x = format == 1   ? double(f)
                : format == 2 ? double(int32_t(w))
                : format == 3 ? double(int16_t(uint16_t(u)))
                              : double(u);
          at += bytes;
        }
      const Eigen::Index R = Eigen::Index(rows), C = Eigen::Index(cols);
      Array value;
      if (kind == 2) {
        // The rows are (row, column, value) or (row, column, real, imaginary); the last one holds the size.
        const std::vector<double>& v = part[0];
        if (rows < 1 || (cols != 3 && cols != 4)) return false;
        const auto size = [&](size_t k) {
          const double d = v[size_t(rows) * (k + 1) - 1];
          return d >= 0 && d <= INT32_MAX && d == std::floor(d) ? Eigen::Index(d) : -1;
        };
        const Eigen::Index m = size(0), c = size(1);
        if (m < 0 || c < 0) return false;
        const double *const i = v.data(), *const j = i + rows, *const re = j + rows, *const im = re + rows;
        for (size_t k = 0; k + 1 < rows; ++k)
          if (!(i[k] >= 1 && i[k] <= double(m) && j[k] >= 1 && j[k] <= double(c)) || i[k] != std::floor(i[k]) ||
              j[k] != std::floor(j[k]))
            return false;
        value = SparseOps<Config>::template fromEntries<std::complex<double>>(
            ClassId::Double, m, c, size_t(rows) - 1, [&](size_t k) { return Eigen::Index(i[k]) - 1; },
            [&](size_t k) { return Eigen::Index(j[k]) - 1; },
            [&](size_t k) { return std::complex<double>(re[k], cols == 4 ? im[k] : 0); });
        if (cols == 3) value.narrowComplex();
      } else if (kind == 1) {
        value = Ops<Config>::convert(Array::make(ClassId::Double, {R, C}, std::move(part[0])), ClassId::Char);
      } else if (imaginary) {
        std::vector<std::complex<double>> z(static_cast<size_t>(n));
        for (size_t k = 0; k < z.size(); ++k) z[k] = {part[0][k], part[1][k]};
        value = Array::make(ClassId::Double, {R, C}, std::move(z), true);
      } else {
        value = Array::make(ClassId::Double, {R, C}, std::move(part[0]));
      }
      out.emplace_back(name, value);
    }
    return !out.empty();
  }

  static bool holdsHandles(const Array& a) {
    if (a.is(ClassId::Cell)) {
      const auto& v = a.template data<Array>();
      return std::any_of(v.begin(), v.end(), holdsHandles);
    }
    if (a.is(ClassId::Struct)) {
      const auto& v = a.structData().values;
      return std::any_of(v.begin(), v.end(), holdsHandles);
    }
    return a.is(ClassId::Object) && dynamic_cast<const Opaque*>(a.object().get());
  }

  // The variables of a file. lost gets the places of the values that are not read; without it they are an error.
  static Vars read(In& in, const std::string& s, Lost* lost = nullptr) {
    if (s.size() >= 128 && s.compare(0, 10, "MATLAB 7.3") == 0)
      raise(
          "load: MAT-files of version 7.3 need a build with the HDF5 library. Install its package (hdf5 with Homebrew, "
          "hdf5-devel on Fedora, libhdf5-dev on Debian) and build again with -DEIGENKLEID_WITH_HDF5=ON",
          "Eigenkleid:load:notSupported");
    Vars old;
    if (readVersion4(s, old)) return old;
    if (s.size() < 128 || s.compare(126, 2, "IM") != 0)
      raise("load: not a MAT-file of version 4 or a little-endian one of version 5", "Eigenkleid:load:notMatFile");
    Vars out;
    Reader r{s, 128, s.size()};
    auto add = [&](const std::string& from, size_t at, size_t n) {
      std::string name;
      Array a = readMatrix(Reader{from, at, at + n}, name);
      if (!name.empty()) out.emplace_back(name, a);
    };
    while (r.p + 8 <= r.end) {
      size_t at = 0, n = 0;
      uint32_t t = r.next(at, n);
      if (t == Compressed) {
        std::string z = unpacked(s.substr(at, n));
        Reader q{z, 0, z.size()};
        size_t a2 = 0, n2 = 0;
        if (q.next(a2, n2) == Matrix) add(z, a2, n2);
      } else if (t == Matrix) {
        add(s, at, n);
      }
    }
    uint64_t section = 0;
    std::memcpy(&section, s.data() + 116, sizeof section);
    if (section >= 128 && section < s.size()) {
      size_t at = 0, n = 0;
      std::string z, name;
      const bool packed = Reader{s, size_t(section), s.size()}.next(at, n) == Compressed;
      if (packed) {
        z = unpacked(s.substr(at, n));
        if (Reader{z, 0, z.size()}.next(at, n) != Matrix) Reader::bad();
      }
      const ObjectReader objects(in, readMatrix(Reader{packed ? z : s, at, at + n}, name));
      for (auto& v : out) {
        objects.variable = v.first;
        v.second = objects.resolve(v.second);
      }
      return onlyRead(out, lost, std::move(objects.lost));
    }
    const ObjectReader objects(in);
    for (auto& v : out)
      if (holdsHandles(v.second)) v.second = objects.resolve(v.second);
    return onlyRead(out, lost);
  }
};

// The blocks of 64 bytes of a message: the data, a one bit, zeros and the number of bits in 8 bytes.
template <typename Block>
void hashBlocks(const uint8_t* data, size_t size, bool bigEndian, const Block& block) {
  size_t at = 0;
  for (; at + 64 <= size; at += 64) block(data + at);
  uint8_t last[128] = {};
  const size_t rest = size - at, length = rest < 56 ? 64 : 128;
  if (rest) std::memcpy(last, data + at, rest);
  last[rest] = 0x80;
  for (size_t k = 0; k < 8; ++k) last[length - 8 + k] = uint8_t(uint64_t(size) * 8 >> (8 * (bigEndian ? 7 - k : k)));
  for (size_t k = 0; k < length; k += 64) block(last + k);
}

// Ref: Rivest, RFC 1321 (1992).
// https://doi.org/10.17487/rfc1321
inline std::vector<uint8_t> md5(const uint8_t* data, size_t size) {
  static const std::array<uint32_t, 64> table = [] {
    std::array<uint32_t, 64> t{};
    for (size_t k = 0; k < 64; ++k) t[k] = uint32_t(std::floor(std::abs(std::sin(double(k + 1))) * 4294967296.0));
    return t;
  }();
  uint32_t h[4] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u};
  const auto block = [&](const uint8_t* p) {
    uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3];
    for (size_t k = 0; k < 16; ++k)
      w[k] = uint32_t(p[4 * k]) | uint32_t(p[4 * k + 1]) << 8 | uint32_t(p[4 * k + 2]) << 16 |
             uint32_t(p[4 * k + 3]) << 24;
    const auto step = [&](uint32_t f, size_t i, size_t word, unsigned shift) {
      f += a + table[i] + w[word % 16];
      a = d;
      d = c;
      c = b;
      b += (f << shift) | (f >> (32 - shift));
    };
    static constexpr unsigned shifts[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
    for (size_t i = 0; i < 16; ++i) step((b & c) | (~b & d), i, i, shifts[0][i % 4]);
    for (size_t i = 16; i < 32; ++i) step((d & b) | (~d & c), i, 5 * i + 1, shifts[1][i % 4]);
    for (size_t i = 32; i < 48; ++i) step(b ^ c ^ d, i, 3 * i + 5, shifts[2][i % 4]);
    for (size_t i = 48; i < 64; ++i) step(c ^ (b | ~d), i, 7 * i, shifts[3][i % 4]);
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
  };
  hashBlocks(data, size, false, block);
  std::vector<uint8_t> out;
  for (uint32_t x : h)
    for (int k = 0; k < 4; ++k) out.push_back(uint8_t(x >> (8 * k)));
  return out;
}

// SHA-1 and SHA-256. Ref: NIST, FIPS 180-4 (2015), 4-6.
// https://doi.org/10.6028/NIST.FIPS.180-4
inline std::vector<uint8_t> sha(const uint8_t* data, size_t size, bool sha256) {
  const auto left = [](uint32_t x, unsigned n) { return (x << n) | (x >> (32 - n)); };
  const auto right = [](uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); };
  std::vector<uint32_t> h{0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};
  // The first 32 bits of the fractions of the cube roots and the square roots of the first prime numbers.
  static const std::array<std::array<uint32_t, 64>, 2> roots = [] {
    std::array<std::array<uint32_t, 64>, 2> t{};
    size_t n = 0;
    for (unsigned p = 2; n < 64; ++p) {
      bool prime = true;
      for (unsigned q = 2; q * q <= p; ++q) prime = prime && p % q != 0;
      if (!prime) continue;
      const double c = std::cbrt(double(p)), s = std::sqrt(double(p));
      t[0][n] = uint32_t((c - std::floor(c)) * 4294967296.0);
      t[1][n++] = uint32_t((s - std::floor(s)) * 4294967296.0);
    }
    return t;
  }();
  if (sha256) h.assign(roots[1].begin(), roots[1].begin() + 8);
  const auto block = [&](const uint8_t* p) {
    uint32_t w[80];
    for (size_t k = 0; k < 16; ++k)
      w[k] = uint32_t(p[4 * k]) << 24 | uint32_t(p[4 * k + 1]) << 16 | uint32_t(p[4 * k + 2]) << 8 | p[4 * k + 3];
    std::vector<uint32_t> v = h;
    if (sha256) {
      for (size_t k = 16; k < 64; ++k) {
        const uint32_t x = w[k - 15], y = w[k - 2];
        w[k] =
            w[k - 16] + (right(x, 7) ^ right(x, 18) ^ (x >> 3)) + w[k - 7] + (right(y, 17) ^ right(y, 19) ^ (y >> 10));
      }
      for (size_t k = 0; k < 64; ++k) {
        const uint32_t a = v[0], e = v[4];
        const uint32_t t =
            v[7] + (right(e, 6) ^ right(e, 11) ^ right(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + roots[0][k] + w[k];
        const uint32_t u = (right(a, 2) ^ right(a, 13) ^ right(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
        v = {t + u, a, v[1], v[2], v[3] + t, e, v[5], v[6]};
      }
    } else {
      for (size_t k = 16; k < 80; ++k) w[k] = left(w[k - 3] ^ w[k - 8] ^ w[k - 14] ^ w[k - 16], 1);
      static constexpr uint32_t steps[4] = {0x5a827999u, 0x6ed9eba1u, 0x8f1bbcdcu, 0xca62c1d6u};
      for (size_t k = 0; k < 80; ++k) {
        const uint32_t b = v[1], c = v[2], d = v[3];
        const uint32_t f = k < 20 ? (b & c) ^ (~b & d) : k >= 40 && k < 60 ? (b & c) ^ (b & d) ^ (c & d) : b ^ c ^ d;
        v = {left(v[0], 5) + f + v[4] + steps[k / 20] + w[k], v[0], left(b, 30), c, d};
      }
    }
    for (size_t k = 0; k < h.size(); ++k) h[k] += v[k];
  };
  hashBlocks(data, size, true, block);
  std::vector<uint8_t> out;
  for (uint32_t x : h)
    for (int k = 3; k >= 0; --k) out.push_back(uint8_t(x >> (8 * k)));
  return out;
}

// The class, size and data of a value as bytes; different values give different bytes.
inline void serialize(const Array& a, std::string& s) {
  const Nested nested;
  auto put = [&](const std::string& t) { s += std::to_string(t.size()) + ":" + t; };
  put(a.className() + (a.isSparse() ? " sparse" : "") + (a.isComplex() ? " complex" : ""));
  for (Eigen::Index d : a.dims()) s += std::to_string(d) + ",";
  if (a.is(ClassId::Object)) {
    a.object()->bytes(s);
  } else if (a.isSparse()) {
    a.visitSparse([&](auto tag) {
      using T = decltype(tag);
      forEachNonzero(a.sparseData<T>(), [&](Eigen::Index r, Eigen::Index c, const T& v) {
        s += std::to_string(r) + "," + std::to_string(c) + ",";
        s.append(reinterpret_cast<const char*>(&v), sizeof v);
      });
      return 0;
    });
  } else if (a.is(ClassId::Cell)) {
    for (const Array& x : a.data<Array>()) serialize(x, s);
  } else if (a.is(ClassId::Struct)) {
    for (const std::string& f : a.structData().fields) put(f);
    for (const Array& x : a.structData().values) serialize(x, s);
  } else if (a.is(ClassId::String)) {
    for (const std::string& x : a.data<std::string>()) put(x);
  } else if (a.is(ClassId::FunctionHandle)) {
    if (a.isEmpty()) return;
    put(a.handle()->text);
    for (const auto& c : a.handle()->captured) {
      put(c.first);
      serialize(c.second, s);
    }
  } else {
    a.visitAllArithmetic([&](auto tag) {
      using T = decltype(tag);
      const auto& d = a.data<T>();
      s.append(reinterpret_cast<const char*>(d.data()), d.size() * sizeof(T));
      return 0;
    });
  }
}

template <typename Config>
void Lib<Config>::registerData(In& in) {
  using Mat = MatFile<Config>;
  // One value as the bytes of a MAT-file, and back.
  in.addFunction("getByteStreamFromArray", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    const std::string s = Mat::write(in, {{"x", a[0]}});
    return one(Array::make(ClassId::UInt8, {1, Eigen::Index(s.size())}, std::vector<uint8_t>(s.begin(), s.end())));
  });
  in.addFunction("getArrayFromByteStream", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    if (!a[0].is(ClassId::UInt8)) raise("getArrayFromByteStream: the bytes must be uint8", "Eigenkleid:load:badBytes");
    const auto& b = a[0].data<uint8_t>();
    const auto vars = Mat::read(in, std::string(b.begin(), b.end()));
    if (vars.size() != 1) raise("getArrayFromByteStream: the bytes do not hold one value", "Eigenkleid:load:badBytes");
    return one(vars[0].second);
  });
  static const auto fileName = [](std::string n) { return std::filesystem::path(n).has_extension() ? n : n + ".mat"; };
  static const auto slurp = [](const std::string& n, bool& ok) {
    files::ifstream f(n, std::ios::binary);
    ok = bool(f);
    std::stringstream ss;
    if (ok) ss << f.rdbuf();
    return ss.str();
  };
  // Reads rows of numbers of the same length into m; '%' and '#' start a comment.
  static const auto numberTable = [](const std::string& data, Array& m) {
    std::vector<std::vector<double>> rows;
    std::istringstream lines(data);
    for (std::string line; std::getline(lines, line);) {
      pollInterrupt();
      line.resize(std::min(line.find_first_of("%#"), line.size()));
      std::vector<double> row;
      const char* const separators = " \t\r,;";
      for (size_t k = line.find_first_not_of(separators); k != std::string::npos;) {
        const size_t end = std::min(line.find_first_of(separators, k), line.size());
        const std::string word = line.substr(k, end - k);
        char* rest = nullptr;
        row.push_back(std::strtod(word.c_str(), &rest));
        if (rest != word.c_str() + word.size() || word.find_first_of("xX(") != std::string::npos) return false;
        k = line.find_first_not_of(separators, end);
      }
      if (row.empty()) continue;
      if (!rows.empty() && row.size() != rows[0].size()) return false;
      rows.push_back(std::move(row));
    }
    if (rows.empty()) return false;
    const size_t r = rows.size(), c = rows[0].size();
    std::vector<double> v(r * c);
    for (size_t i = 0; i < r; ++i)
      for (size_t j = 0; j < c; ++j) v[i + j * r] = rows[i][j];
    m = Array::make(ClassId::Double, {Eigen::Index(r), Eigen::Index(c)}, std::move(v));
    return true;
  };
  // save(file, names..., options): the version options are accepted, the file always has version 5.
  // skipped = save(..., '-skipunsupported') leaves out the variables that have a value without a form in the file, such
  // as function handles and objects, also inside of a cell array or a structure, and returns their names.
  // The value without the function handles that save does not write, or none when nothing is left: those of local and
  // nested functions and of functions of a script, which no other program could find, and of inline. A field that has
  // only such handles is left out; another one in a cell or a field becomes []. left gets the places.
  static const std::function<std::optional<Array>(In&, const Array&, const std::string&, std::vector<std::string>&)>
      withoutHandles =
          [](In& in, const Array& a, const std::string& path, std::vector<std::string>& left) -> std::optional<Array> {
    const Nested nested;
    if ((a.is(ClassId::FunctionHandle) || In::objectOf(a)) && !Mat::writable(in, a)) {
      left.push_back(path);
      return std::nullopt;
    }
    const auto place = [&](Eigen::Index k) {
      return a.numel() == 1 ? std::string() : "(" + std::to_string(k + 1) + ")";
    };
    if (a.is(ClassId::Cell)) {
      std::vector<Array> v = a.data<Array>();
      const size_t before = left.size();
      for (size_t k = 0; k < v.size(); ++k)
        v[k] = withoutHandles(in, v[k], path + "{" + std::to_string(k + 1) + "}", left).value_or(Array());
      return left.size() == before ? a : Array::make(ClassId::Cell, a.dims(), std::move(v));
    }
    if (!a.is(ClassId::Struct)) return a;
    const StructData& s = a.structData();
    const size_t nf = s.fields.size(), n = size_t(a.numel()), before = left.size();
    std::vector<std::optional<Array>> v(s.values.size());
    std::vector<std::string> kept;
    std::vector<size_t> from;
    for (size_t f = 0; f < nf; ++f) {
      bool any = n == 0;
      for (size_t k = 0; k < n; ++k) {
        v[k * nf + f] =
            withoutHandles(in, s.values[k * nf + f], path + place(Eigen::Index(k)) + "." + s.fields[f], left);
        any = any || v[k * nf + f];
      }
      if (any) kept.push_back(s.fields[f]), from.push_back(f);
    }
    if (left.size() == before) return a;
    Array out = Array::structArray(a.dims(), kept);
    auto& to = out.mutableStruct().values;
    for (size_t k = 0; k < n; ++k)
      for (size_t f = 0; f < kept.size(); ++f) to[k * kept.size() + f] = v[k * nf + from[f]].value_or(Array());
    return out;
  };
  in.addFunction(
      "save",
      [](In& in, Values& a, int nargout) -> Values {
        std::string file, other;
        std::vector<std::string> names, skipped, left;
        bool append = false, fromStruct = false, skip = false;
        for (const Array& x : a) {
          std::string t = text(x, "Argument");
          if (t == "-append")
            append = true;
          else if (t == "-struct")
            fromStruct = true;
          else if (t == "-skipunsupported")
            skip = true;
          else if (t == "-v7.3" || t == "-v4")
            other = t;
          else if (t.compare(0, 2, "-v") == 0 || t == "-mat" || t == "-nocompression")
            continue;
          else if (!t.empty() && t[0] == '-')
            raise("save: the option '" + t + "' is not supported", "Eigenkleid:save:badOption");
          else if (file.empty())
            file = t;
          else
            names.push_back(t);
        }
        if (nargout > 0 && !skip)
          raise("save: only the option '-skipunsupported' gives an output", "Eigenkleid:save:tooManyOutputs");
        if (file.empty()) file = "matlab";
        file = fileName(file);
        typename Mat::Vars vars;
        bool ok = false;
        if (append) {
          std::string old = slurp(file, ok);
          if (ok) vars = Mat::read(in, old);
          // The new file could not hold them.
          if (std::string all; !Mat::written(in, vars, all))
            for (const auto& v : vars)
              if (std::vector<std::string> gone; withoutHandles(in, v.second, v.first, gone), !gone.empty())
                raise("save: '" + gone[0] + "' in the file is a function handle that save does not write",
                      "Eigenkleid:save:notSupported");
        }
        typename Mat::Vars wanted;
        const auto put = [&](const std::string& n, const Array& value) { wanted.emplace_back(n, value); };
        // The variables of the file. With search, those without the values that have no form in the file.
        const auto merged = [&](bool search) {
          typename Mat::Vars out = vars;
          for (const auto& variable : wanted) {
            const std::string& n = variable.first;
            std::optional<Array> rest = variable.second;
            const size_t before = left.size();
            try {
              if (search && !skip) rest = withoutHandles(in, variable.second, n, left);
            } catch (const Error& e) {  // too many levels: the error of the file follows
              if (e.identifier() != visibleId("Eigenkleid:nesting")) throw;
              left.resize(before);
              rest = variable.second;
            }
            if (!rest) continue;
            if (skip && !Mat::writable(in, *rest)) {
              if (std::find(skipped.begin(), skipped.end(), n) == skipped.end()) skipped.push_back(n);
              continue;
            }
            const auto at = std::find_if(out.begin(), out.end(), [&](const auto& p) { return p.first == n; });
            if (at == out.end())
              out.emplace_back(n, *rest);
            else
              at->second = *rest;
          }
          return out;
        };
        if (fromStruct) {
          if (names.empty() || !in.hasVar(names[0]) || !in.var(names[0]).is(ClassId::Struct) ||
              in.var(names[0]).numel() != 1)
            raise("save: '-struct' must be followed by the name of a scalar structure", "Eigenkleid:save:notStruct");
          const StructData& sd = in.var(names[0]).structData();
          for (size_t k = 0; k < sd.fields.size(); ++k)
            if (names.size() == 1 || std::find(names.begin() + 1, names.end(), sd.fields[k]) != names.end())
              put(sd.fields[k], sd.values[k]);
        } else if (names.empty()) {
          for (const std::string& n : in.varNames()) put(n, in.var(n));
        } else {
          for (const std::string& n : names) {
            bool any = false;
            for (const std::string& v : in.varNames())
              if (globMatch(n, v)) {
                put(v, in.var(v));
                any = true;
              }
            if (!any) raise("save: variable '" + n + "' not found", "Eigenkleid:save:couldNotFindVariable");
          }
        }
        std::string data;
        // The search tries each object alone, so it follows only when the whole file cannot be written.
        if (skip || !Mat::written(in, merged(false), data)) {
          vars = merged(true);
          if (vars.empty() && !left.empty() && !names.empty())
            raise("save: this kind of function handle cannot be saved", "Eigenkleid:save:notSupported");
          data = Mat::write(in, vars);
        }
        files::ofstream f(file, std::ios::binary);
        f.write(data.data(), std::streamsize(data.size()));
        if (!f) raise("save: cannot write " + file, "Eigenkleid:save:cannotOpenFile");
        if (!other.empty())
          in.callLibrary("warning",
                         {Array::chars("Eigenkleid:save:otherVersion"),
                          Array::chars("save cannot write a file for %s; the file has version 5"), Array::chars(other)},
                         0);
        if (!left.empty()) {
          std::string list;
          for (const std::string& p : left) list += (list.empty() ? "" : ", ") + p;
          in.callLibrary(
              "warning",
              {Array::chars("Eigenkleid:save:functionHandle"),
               Array::chars("save does not write handles of local, nested, script or inline functions; left out: %s"),
               Array::chars(list)},
              0);
        }
        if (!skip) return {};
        if (nargout == 0) {
          std::string list;
          for (const std::string& n : skipped) list += (list.empty() ? "" : ", ") + n;
          if (!skipped.empty()) in.printError("Warning: save left out: " + list + "\n");
          return {};
        }
        return one(cellOfStrings(skipped, {1, Eigen::Index(skipped.size())}));
      },
      true);
  in.addFunction("load", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, size_t(-1));
    std::string file;
    std::vector<std::string> names;
    bool asText = false, asMat = false;
    for (const Array& x : a) {
      std::string t = text(x, "Argument");
      if (lower(t) == "-mat" || lower(t) == "-ascii") {
        (lower(t) == "-mat" ? asMat : asText) = true;
        continue;
      }
      if (file.empty())
        file = t;
      else
        names.push_back(t);
    }
    bool ok = false;
    std::string found = in.findFile(file);
    if (found.empty()) found = in.findFile(file = fileName(file));
    if (!found.empty()) file = found;
    std::string data = slurp(file, ok);
    if (!ok) raise("Unable to read file '" + file + "': no such file", "Eigenkleid:load:couldNotReadFile");
    const std::filesystem::path path(file);
    if (asText || (!asMat && path.extension() != ".mat")) {
      Array m;
      if (numberTable(data, m)) {
        if (nargout > 0) return one(m);
        // The variable has the name of the file.
        std::string name = path.stem().string();
        for (char& c : name)
          if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
        if (name.empty() || !std::isalpha(static_cast<unsigned char>(name[0]))) name = "X" + name;
        in.setVar(name, m);
        return {};
      }
      if (asText || data.compare(0, 6, "MATLAB") != 0)
        raise("load: '" + file + "' is not a MAT-file or a table of numbers", "Eigenkleid:load:badFile");
    }
    typename Mat::Vars vars;
    typename Mat::Lost lost;
#ifdef EIGENKLEID_READS_HDF5
    if (data.compare(0, 10, "MATLAB 7.3") == 0)
      vars = MatFileHdf5<Config>::read(in, file, &lost);
    else
#endif
      vars = Mat::read(in, data, &lost);
    const auto wants = [&](const std::string& v) {
      return names.empty() || std::any_of(names.begin(), names.end(), [&](const auto& n) { return globMatch(n, v); });
    };
    std::string list;
    std::set<std::string> gone;
    for (const auto& x : lost) {
      const std::string variable = x.first.substr(0, x.first.find_first_of(".({"));
      gone.insert(variable);
      if (wants(variable)) list += (list.empty() ? "" : ", ") + x.first + " (" + x.second + ")";
    }
    if (!list.empty())
      in.callLibrary("warning",
                     {Array::chars("Eigenkleid:load:notSupported"),
                      Array::chars("load cannot read values of these classes; left out: %s"), Array::chars(list)},
                     0);
    std::vector<std::string> fields;
    std::vector<Array> values;
    for (const auto& v : vars) {
      if (!wants(v.first)) continue;
      fields.push_back(v.first);
      values.push_back(v.second);
    }
    for (const std::string& n : names)
      if (std::none_of(fields.begin(), fields.end(), [&](const std::string& f) { return globMatch(n, f); }) &&
          std::none_of(gone.begin(), gone.end(), [&](const std::string& f) { return globMatch(n, f); }))
        in.printError("Warning: Variable '" + n + "' not found.\n");
    if (nargout == 0) {
      for (size_t k = 0; k < fields.size(); ++k) in.setVar(fields[k], values[k]);
      return {};
    }
    Array s = Array::structArray({1, 1}, fields);
    s.mutableStruct().values = values;
    return one(s);
  });
  in.addFunction(
      "serializeToBytes",
      [](In&, Values& a, int) {
        nargs(a, 1, 1);
        std::string s;
        serialize(a[0], s);
        Eigen::Index n = Eigen::Index(s.size());
        return one(Array::make(ClassId::UInt8, {1, n}, std::vector<uint8_t>(s.begin(), s.end())));
      },
      true);
  // The hash of bytes: el_digest(uint8 bytes, 'MD5', 'SHA-1' or 'SHA-256')
  in.addFunction(
      "el_digest",
      [](In&, Values& a, int) {
        nargs(a, 2, 2);
        const std::vector<uint8_t> v = a[0].template convertedTo<uint8_t>();
        const std::string name = text(a[1], "Algorithm");
        const std::vector<uint8_t> h =
            name == "MD5" ? md5(v.data(), v.size()) : sha(v.data(), v.size(), name == "SHA-256");
        return one(Array::make(ClassId::UInt8, {Eigen::Index(h.size()), 1}, h));
      },
      true);
  in.addFunction("digestMD5", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const auto digest = [](const uint8_t* p, size_t n) { return one(Array::make(ClassId::UInt8, {1, 16}, md5(p, n))); };
    if (isText(a[0])) {
      const std::string s = a[0].text();
      return digest(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    }
    if (a[0].is(ClassId::UInt8) && !a[0].isComplex()) {
      const auto& v = a[0].template data<uint8_t>();
      return digest(v.data(), v.size());
    }
    const std::vector<uint8_t> v = a[0].template convertedTo<uint8_t>();
    return digest(v.data(), v.size());
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryData_H
