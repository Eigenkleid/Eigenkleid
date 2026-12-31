// Eigenkleid: reads MAT-files of version 7.3 with the HDF5 library; compiled only with EIGENKLEID_WITH_HDF5.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_MatFileHdf5_H
#define Eigenkleid_MatFileHdf5_H

#include <hdf5.h>

namespace Eigenkleid {
namespace internal {

template <typename Config>
struct MatFile;

template <typename Config>
class MatFileHdf5 {
 public:
  using Index = Eigen::Index;
  using Vars = std::vector<std::pair<std::string, Array>>;

  // lost gets the places of the values that are not read; without it they are an error.
  static Vars read(Interpreter<Config>& in, const std::string& file,
                   std::vector<std::pair<std::string, std::string>>* lost = nullptr) {
    H5Eset_auto2(H5E_DEFAULT, nullptr, nullptr);
    Id f(H5Fopen(file.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT), H5Fclose);
    Vars out;
    for (const std::string& n : names(f))
      if (n[0] != '#') out.emplace_back(n, value(Id(H5Oopen(f, n.c_str(), H5P_DEFAULT), H5Oclose), 0));
    using Objects = typename MatFile<Config>::ObjectReader;
    std::vector<Array> cells;
    if (H5Lexists(f, "#subsystem#", H5P_DEFAULT) > 0 && H5Lexists(f, "#subsystem#/MCOS", H5P_DEFAULT) > 0)
      cells = references(Id(H5Dopen2(f, "#subsystem#/MCOS", H5P_DEFAULT), H5Dclose), 0);
    const Objects objects = cells.empty() ? Objects(in) : Objects(in, std::move(cells));
    for (auto& v : out) {
      objects.variable = v.first;
      if (objects.holds(v.second)) v.second = objects.resolve(v.second);
    }
    return MatFile<Config>::onlyRead(out, lost, std::move(objects.lost));
  }

 private:
  // An HDF5 identifier that is closed at the end of its scope.
  struct Id {
    hid_t id;
    herr_t (*close)(hid_t);
    Id(hid_t i, herr_t (*c)(hid_t)) : id(i), close(c) {
      if (id < 0) bad();
    }
    Id(const Id&) = delete;
    Id& operator=(const Id&) = delete;
    ~Id() { close(id); }
    operator hid_t() const { return id; }
  };
  [[noreturn]] static void bad() { raise("load: the HDF5 file is damaged", "Eigenkleid:load:corruptFile"); }
  static void check(herr_t e) {
    if (e < 0) bad();
  }

  static std::vector<std::string> names(hid_t g) {
    std::vector<std::string> out;
    H5G_info_t info;
    check(H5Gget_info(g, &info));
    for (hsize_t k = 0; k < info.nlinks; ++k) {
      ssize_t n = H5Lget_name_by_idx(g, ".", H5_INDEX_NAME, H5_ITER_INC, k, nullptr, 0, H5P_DEFAULT);
      if (n <= 0) bad();
      std::string s(size_t(n) + 1, '\0');
      H5Lget_name_by_idx(g, ".", H5_INDEX_NAME, H5_ITER_INC, k, &s[0], s.size(), H5P_DEFAULT);
      s.resize(size_t(n));
      out.push_back(s);
    }
    return out;
  }
  static std::string textAttribute(hid_t o, const char* name) {
    if (H5Aexists(o, name) <= 0) return "";
    Id a(H5Aopen(o, name, H5P_DEFAULT), H5Aclose);
    Id t(H5Aget_type(a), H5Tclose);
    if (H5Tget_class(t) != H5T_STRING || H5Tis_variable_str(t) > 0) bad();
    std::string s(H5Tget_size(t) + 1, '\0');
    check(H5Aread(a, t, &s[0]));
    return s.c_str();
  }
  static double numberAttribute(hid_t o, const char* name, double missing) {
    if (H5Aexists(o, name) <= 0) return missing;
    Id a(H5Aopen(o, name, H5P_DEFAULT), H5Aclose);
    double v = 0;
    check(H5Aread(a, H5T_NATIVE_DOUBLE, &v));
    return v;
  }
  // A dimension that the file has as a number of any size.
  static Index dimension(double x) {
    if (!(x >= 0 && x <= 9e15 && x == std::floor(x))) bad();
    return Index(x);
  }
  // Sizes of a data set; HDF5 stores them in the reverse order.
  static Dims sizeOf(hid_t d) {
    Id s(H5Dget_space(d), H5Sclose);
    int n = H5Sget_simple_extent_ndims(s);
    if (n < 0) bad();
    std::vector<hsize_t> h(size_t(n), 0);
    if (n) check(H5Sget_simple_extent_dims(s, h.data(), nullptr));
    Dims out(h.rbegin(), h.rend());
    while (out.size() < 2) out.push_back(1);
    double total = 1;
    for (Index x : out) total *= double(x);
    if (total > maxElements()) raise("load: the data is too large", "Eigenkleid:array:SizeLimitExceeded");
    return out;
  }
  template <typename T>
  static hid_t native() {
    if (std::is_same<T, double>::value) return H5T_NATIVE_DOUBLE;
    if (std::is_same<T, float>::value) return H5T_NATIVE_FLOAT;
    if (std::is_same<T, int8_t>::value) return H5T_NATIVE_INT8;
    if (std::is_same<T, uint8_t>::value) return H5T_NATIVE_UINT8;
    if (std::is_same<T, int16_t>::value) return H5T_NATIVE_INT16;
    if (std::is_same<T, uint16_t>::value || std::is_same<T, char16_t>::value) return H5T_NATIVE_UINT16;
    if (std::is_same<T, int32_t>::value) return H5T_NATIVE_INT32;
    if (std::is_same<T, uint32_t>::value) return H5T_NATIVE_UINT32;
    return std::is_same<T, int64_t>::value ? H5T_NATIVE_INT64 : H5T_NATIVE_UINT64;
  }
  static bool isCompound(hid_t d) {
    Id t(H5Dget_type(d), H5Tclose);
    return H5Tget_class(t) == H5T_COMPOUND;
  }
  template <typename T>
  static std::vector<T> numbers(hid_t d) {
    std::vector<T> v(size_t(numelOf(sizeOf(d))));
    if (v.empty()) return v;
    if constexpr (is_complex<T>::value) {
      using R = typename T::value_type;
      Id t(H5Tcreate(H5T_COMPOUND, sizeof(T)), H5Tclose);
      check(H5Tinsert(t, "real", 0, native<R>()));
      check(H5Tinsert(t, "imag", sizeof(R), native<R>()));
      check(H5Dread(d, t, H5S_ALL, H5S_ALL, H5P_DEFAULT, v.data()));
    } else {
      check(H5Dread(d, native<T>(), H5S_ALL, H5S_ALL, H5P_DEFAULT, v.data()));
    }
    return v;
  }
  static std::vector<Array> references(hid_t d, int depth) {
    std::vector<hobj_ref_t> r(size_t(numelOf(sizeOf(d))));
    if (!r.empty()) check(H5Dread(d, H5T_STD_REF_OBJ, H5S_ALL, H5S_ALL, H5P_DEFAULT, r.data()));
    std::vector<Array> out;
    for (const hobj_ref_t& x : r)
      out.push_back(value(Id(H5Rdereference2(d, H5P_DEFAULT, H5R_OBJECT, &x), H5Oclose), depth + 1));
    return out;
  }
  static bool holdsReferences(hid_t o) {
    if (H5Iget_type(o) != H5I_DATASET) return false;
    Id t(H5Dget_type(o), H5Tclose);
    return H5Tget_class(t) == H5T_REFERENCE;
  }

  // The names of the fields in their order; the links of a group have the order of the alphabet.
  static std::vector<std::string> fieldNames(hid_t o) {
    std::vector<std::string> out;
    if (H5Aexists(o, "MATLAB_fields") <= 0) return out;
    Id a(H5Aopen(o, "MATLAB_fields", H5P_DEFAULT), H5Aclose), t(H5Aget_type(a), H5Tclose), s(H5Aget_space(a), H5Sclose);
    if (H5Tget_class(t) == H5T_REFERENCE) {  // a long list is a data set
      hobj_ref_t r;
      if (H5Sget_simple_extent_npoints(s) != 1 || H5Tequal(t, H5T_STD_REF_OBJ) <= 0) bad();
      check(H5Aread(a, H5T_STD_REF_OBJ, &r));
      Id d(H5Rdereference2(o, H5P_DEFAULT, H5R_OBJECT, &r), H5Oclose);
      if (H5Iget_type(d) != H5I_DATASET) bad();
      Id type(H5Dget_type(d), H5Tclose), space(H5Dget_space(d), H5Sclose);
      return texts(type, space, [&](void* v) { return H5Dread(d, type, H5S_ALL, H5S_ALL, H5P_DEFAULT, v); });
    }
    return texts(t, s, [&](void* v) { return H5Aread(a, t, v); });
  }
  // Texts that are lists of characters.
  template <typename Read>
  static std::vector<std::string> texts(hid_t type, hid_t space, const Read& read) {
    if (H5Tget_class(type) != H5T_VLEN) bad();
    Id base(H5Tget_super(type), H5Tclose);
    if (H5Tget_class(base) != H5T_STRING || H5Tis_variable_str(base) > 0 || H5Tget_size(base) != 1) bad();
    const hssize_t n = H5Sget_simple_extent_npoints(space);
    if (n < 0 || n > 1000000) bad();
    std::vector<hvl_t> v(static_cast<size_t>(n));
    std::vector<std::string> out;
    if (v.empty()) return out;
    check(read(v.data()));
    for (const hvl_t& x : v) out.emplace_back(static_cast<const char*>(x.p), x.len);
    H5Dvlen_reclaim(type, space, H5P_DEFAULT, v.data());
    return out;
  }

  static Array value(const Id& o, int depth) {
    if (depth > 200) bad();
    std::string cls = textAttribute(o, "MATLAB_class");
    // 1: a function handle, 3: a reference to an object; the members of an enumeration are a structure.
    const double decode = numberAttribute(o, "MATLAB_object_decode", 0);
    if (H5Iget_type(o) == H5I_GROUP && cls == "function_handle")
      return MatFile<Config>::savedHandle(structure(o, depth));
    if (decode == 3) {
      if (H5Iget_type(o) == H5I_GROUP) return structure(o, depth);
      if (holdsReferences(o)) return MatFile<Config>::unread(cls);  // an object of another system
      const Array words = Array::make(ClassId::UInt32, sizeOf(o), numbers<uint32_t>(o));
      return MatFile<Config>::ObjectReader::isReference(words) ? words : MatFile<Config>::unread(cls);
    }
    if (H5Iget_type(o) == H5I_GROUP) {
      double rows = numberAttribute(o, "MATLAB_sparse", -1);
      if (rows < 0 && !cls.empty() && cls != "struct") return MatFile<Config>::unread(cls);
      return rows >= 0 ? sparse(o, dimension(rows), cls) : structure(o, depth);
    }
    if (H5Iget_type(o) != H5I_DATASET) bad();
    if (numberAttribute(o, "MATLAB_empty", 0) != 0) {
      // The data of an empty array are its dimensions.
      Dims d;
      for (double x : numbers<double>(o)) d.push_back(dimension(x));
      if (cls == "struct" && d.size() > 1) return Array::structArray(d, fieldNames(o));  // also one without fields
      if (d.size() < 2 || numelOf(d) != 0) d = {0, 0};
      if (cls == "cell") return Array::make(ClassId::Cell, d, std::vector<Array>());
      ClassId c = ClassId::Double;
      Lib<Config>::classFromName(cls, c);
      return Array::zeros(c, d);
    }
    Dims d = sizeOf(o);
    if (cls == "cell") return Array::make(ClassId::Cell, d, references(o, depth));
    auto dense = [&](auto tag, ClassId c) {
      using T = decltype(tag);
      if constexpr (std::is_floating_point<T>::value)
        if (isCompound(o)) return Array::make(c, d, numbers<std::complex<T>>(o), true);
      return Array::make(c, d, numbers<T>(o));
    };
    if (cls == "double") return dense(double(), ClassId::Double);
    if (cls == "single") return dense(float(), ClassId::Single);
    if (cls == "logical") return dense(uint8_t(), ClassId::Logical);
    if (cls == "char") return dense(char16_t(), ClassId::Char);
    if (cls == "int8") return dense(int8_t(), ClassId::Int8);
    if (cls == "uint8") return dense(uint8_t(), ClassId::UInt8);
    if (cls == "int16") return dense(int16_t(), ClassId::Int16);
    if (cls == "uint16") return dense(uint16_t(), ClassId::UInt16);
    if (cls == "int32") return dense(int32_t(), ClassId::Int32);
    if (cls == "uint32") return dense(uint32_t(), ClassId::UInt32);
    if (cls == "int64") return dense(int64_t(), ClassId::Int64);
    if (cls == "uint64") return dense(uint64_t(), ClassId::UInt64);
    return MatFile<Config>::unread(cls);
  }

  static Array structure(hid_t g, int depth) {
    std::vector<std::string> fields = names(g), ordered = fieldNames(g), sorted = ordered;
    std::sort(sorted.begin(), sorted.end());
    std::sort(fields.begin(), fields.end());
    if (sorted == fields) fields = ordered;
    std::vector<std::vector<Array>> columns;
    Dims d{1, 1};
    // The fields of a struct array are data sets of references without a class.
    bool array = !fields.empty();
    for (const std::string& f : fields) {
      Id o(H5Oopen(g, f.c_str(), H5P_DEFAULT), H5Oclose);
      array = array && holdsReferences(o) && textAttribute(o, "MATLAB_class").empty();
    }
    for (const std::string& f : fields) {
      Id o(H5Oopen(g, f.c_str(), H5P_DEFAULT), H5Oclose);
      if (array) {
        d = sizeOf(o);
        columns.push_back(references(o, depth));
      } else {
        columns.push_back({value(o, depth + 1)});
      }
    }
    Array s = Array::structArray(d, fields);
    auto& v = s.mutableStruct().values;
    for (size_t k = 0; k < v.size(); ++k) {
      const auto& c = columns[k % fields.size()];
      if (k / fields.size() >= c.size()) bad();
      v[k] = c[k / fields.size()];
    }
    return s;
  }

  static Array sparse(hid_t g, Index rows, const std::string& cls) {
    if constexpr (Config::sparse) {
      auto open = [&](const char* n) { return H5Dopen2(g, n, H5P_DEFAULT); };
      Id j(open("jc"), H5Dclose);
      std::vector<int64_t> jc = numbers<int64_t>(j), ir;
      if (jc.empty()) bad();
      const Index cols = Index(jc.size()) - 1;
      bool filled = H5Lexists(g, "ir", H5P_DEFAULT) > 0;
      if (filled) {
        Id i(open("ir"), H5Dclose);
        ir = numbers<int64_t>(i);
      }
      auto build = [&](auto tag, ClassId c) {
        using T = decltype(tag);
        std::vector<T> v;
        if (filled) {
          Id x(open("data"), H5Dclose);
          v = numbers<T>(x);
        }
        Triplets<T> t;
        for (Index col = 0; col < cols; ++col)
          for (Index k = jc[size_t(col)]; k < jc[size_t(col) + 1]; ++k) {
            if (k < 0 || size_t(k) >= v.size() || size_t(k) >= ir.size() || ir[size_t(k)] < 0 || ir[size_t(k)] >= rows)
              bad();
            t.emplace_back(ir[size_t(k)], col, v[size_t(k)]);
          }
        return SparseOps<Config>::template fromTriplets<T>(c, rows, cols, t);
      };
      bool complex = false;
      if (filled) {
        Id x(open("data"), H5Dclose);
        complex = isCompound(x);
      }
      if (complex) return build(std::complex<double>(), ClassId::Double);
      if (cls == "logical") return build(uint8_t(), ClassId::Logical);
      return build(double(), ClassId::Double);
    } else {
      raise("load: sparse arrays are disabled in this build");
    }
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_MatFileHdf5_H
