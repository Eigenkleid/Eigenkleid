// EigenKleid: Array, the dynamically typed value of Interpreter<Config>.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Array_H
#define EigenKleid_Array_H

#include "Ast.h"
#include "EventSignal.h"
#include <array>
#include <atomic>
#include <functional>
#include <initializer_list>
#include <Eigen/Dense>
#include <Eigen/SparseCore>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef EIGENKLEID_MAXMATRIX
#define EIGENKLEID_MAXMATRIX ((unsigned long)512 * 1024 * 1024)  // default maximum number of matrix elements
#endif

namespace EigenKleid {

namespace internal {
inline std::atomic<double> maxElementsValue{double(EIGENKLEID_MAXMATRIX)};
inline std::atomic<int> defaultWorkersValue{0};
}  // namespace internal
// The maximum number of elements of one array, for all interpreters of the program.
inline double maxElements() { return internal::maxElementsValue.load(std::memory_order_relaxed); }
inline void setMaxElements(double n) { internal::maxElementsValue.store(n, std::memory_order_relaxed); }
// The workers of a parallel pool without a number, for all interpreters of the program; 0 for the number of hardware
// threads. The environment variable EIGENKLEID_WORKERS goes first.
inline void setDefaultWorkers(int n) { internal::defaultWorkersValue.store(n, std::memory_order_relaxed); }

enum class ClassId : unsigned char {
  Double,
  Single,
  Logical,
  Char,
  Int8,
  UInt8,
  Int16,
  UInt16,
  Int32,
  UInt32,
  Int64,
  UInt64,
  Cell,
  Struct,
  FunctionHandle,
  String,
  Object,  // a handle object of a builtin class, such as onCleanup
};

inline const char* className(ClassId c) {
  static const char* names[] = {"double", "single", "logical",         "char",   "int8",  "uint8",
                                "int16",  "uint16", "int32",           "uint32", "int64", "uint64",
                                "cell",   "struct", "function_handle", "string", "object"};
  return names[static_cast<int>(c)];
}
inline bool isIntegerClass(ClassId c) { return c >= ClassId::Int8 && c <= ClassId::UInt64; }
inline bool isFloatClass(ClassId c) { return c == ClassId::Double || c == ClassId::Single; }
inline bool isNumericClass(ClassId c) { return isFloatClass(c) || isIntegerClass(c); }
// Classes that arithmetic accepts: numeric, logical and char.
inline bool isArithmeticClass(ClassId c) { return c <= ClassId::UInt64; }

// The size of an array in each dimension: a vector of numbers that holds up to three of them without memory of its own,
// because an array is copied for each use of a variable.
class Dims {
 public:
  using value_type = Eigen::Index;
  using size_type = size_t;
  using difference_type = std::ptrdiff_t;
  using iterator = Eigen::Index*;
  using const_iterator = const Eigen::Index*;
  using reference = Eigen::Index&;
  using const_reference = const Eigen::Index&;

  Dims() noexcept {}
  explicit Dims(size_t n, Eigen::Index value = 0) {
    reserve(n);
    std::fill_n(data(), n, value);
    m_size = uint32_t(n);
  }
  Dims(std::initializer_list<Eigen::Index> v) {
    reserve(v.size());
    std::copy(v.begin(), v.end(), data());
    m_size = uint32_t(v.size());
  }
  template <typename It, typename = typename std::iterator_traits<It>::iterator_category>
  Dims(It first, It last) {
    assign(first, last);
  }
  Dims(const std::vector<Eigen::Index>& v) { assign(v.begin(), v.end()); }
  Dims(const Dims& o) { copy(o); }
  Dims(Dims&& o) noexcept { take(o); }
  ~Dims() { release(); }
  Dims& operator=(const Dims& o) {
    if (this != &o) {
      if (o.m_size > m_capacity) return *this = Dims(o);
      std::copy(o.begin(), o.end(), data());
      m_size = o.m_size;
    }
    return *this;
  }
  Dims& operator=(Dims&& o) noexcept {
    if (this != &o) {
      release();
      take(o);
    }
    return *this;
  }
  operator std::vector<Eigen::Index>() const { return {begin(), end()}; }

  size_t size() const { return m_size; }
  bool empty() const { return m_size == 0; }
  Eigen::Index* data() { return isSmall() ? m_own : m_heap; }
  const Eigen::Index* data() const { return isSmall() ? m_own : m_heap; }
  iterator begin() { return data(); }
  iterator end() { return data() + m_size; }
  const_iterator begin() const { return data(); }
  const_iterator end() const { return data() + m_size; }
  Eigen::Index& operator[](size_t k) { return data()[k]; }
  const Eigen::Index& operator[](size_t k) const { return data()[k]; }
  Eigen::Index& front() { return data()[0]; }
  const Eigen::Index& front() const { return data()[0]; }
  Eigen::Index& back() { return data()[m_size - 1]; }
  const Eigen::Index& back() const { return data()[m_size - 1]; }

  void reserve(size_t n) {
    if (n <= m_capacity) return;
    if (n > maxCount) throw std::length_error("too many dimensions");
    const size_t room = std::max<size_t>(n, 2 * size_t(m_capacity));
    Eigen::Index* p = new Eigen::Index[room];
    std::copy(begin(), end(), p);
    release();
    m_heap = p;
    m_capacity = uint32_t(room);
  }
  void push_back(Eigen::Index x) {
    reserve(size_t(m_size) + 1);
    data()[m_size++] = x;
  }
  void pop_back() { --m_size; }
  void clear() { m_size = 0; }
  void resize(size_t n, Eigen::Index value = 0) {
    reserve(n);
    if (n > m_size) std::fill(end(), data() + n, value);
    m_size = uint32_t(n);
  }
  void assign(size_t n, Eigen::Index value) {
    clear();
    resize(n, value);
  }
  template <typename It, typename = typename std::iterator_traits<It>::iterator_category>
  void assign(It first, It last) {
    clear();
    for (; first != last; ++first) push_back(static_cast<Eigen::Index>(*first));
  }
  iterator erase(const_iterator first, const_iterator last) {
    iterator at = begin() + (first - begin());
    std::copy(last, const_iterator(end()), at);
    m_size -= uint32_t(last - first);
    return at;
  }
  iterator erase(const_iterator at) { return erase(at, at + 1); }
  iterator insert(const_iterator at, Eigen::Index x) {
    const difference_type k = at - begin();
    push_back(x);
    std::rotate(begin() + k, end() - 1, end());
    return begin() + k;
  }
  template <typename It, typename = typename std::iterator_traits<It>::iterator_category>
  iterator insert(const_iterator at, It first, It last) {
    const difference_type k = at - begin();
    const size_t old = m_size;
    for (; first != last; ++first) push_back(static_cast<Eigen::Index>(*first));
    std::rotate(begin() + k, begin() + difference_type(old), end());
    return begin() + k;
  }

  friend bool operator==(const Dims& a, const Dims& b) {
    return a.m_size == b.m_size && std::equal(a.begin(), a.end(), b.begin());
  }
  friend bool operator!=(const Dims& a, const Dims& b) { return !(a == b); }
  friend bool operator<(const Dims& a, const Dims& b) {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end());
  }

 private:
  static constexpr uint32_t small = 3;
  bool isSmall() const { return m_capacity == small; }
  static constexpr size_t maxCount = size_t(1) << 30;  // so that the capacity fits into 32 bits
  void copy(const Dims& o) {
    if (o.isSmall()) {
      std::memcpy(static_cast<void*>(this), static_cast<const void*>(&o), sizeof *this);
      return;
    }
    reserve(o.m_size);
    std::copy(o.begin(), o.end(), data());
    m_size = o.m_size;
  }
  void take(Dims& o) noexcept {
    std::memcpy(static_cast<void*>(this), static_cast<const void*>(&o), sizeof *this);
    o.m_size = 0;
    o.m_capacity = small;
  }
  void release() noexcept {
    if (!isSmall()) delete[] m_heap;
    m_capacity = small;
  }

  uint32_t m_size = 0, m_capacity = small;
  union {
    Eigen::Index m_own[small];
    Eigen::Index* m_heap;
  };
};

class Array;
struct FunctionHandle;

namespace internal {
// A function with EIGENKLEID_TWO_ROUNDINGS before it, and EIGENKLEID_NO_FUSION as its first statement, rounds a + b * c
// two times on every processor, also where the compiler has a fused multiply-add.
#if defined(__clang__)
#define EIGENKLEID_TWO_ROUNDINGS
#define EIGENKLEID_NO_FUSION _Pragma("clang fp contract(off)")
#elif defined(__GNUC__)
#define EIGENKLEID_TWO_ROUNDINGS [[gnu::optimize("fp-contract=off")]]
#define EIGENKLEID_NO_FUSION
#else
#define EIGENKLEID_TWO_ROUNDINGS
#define EIGENKLEID_NO_FUSION
#endif
// A product that the compiler does not fuse with the operation around it. GCC can put a function with this into others,
// which it cannot do with EIGENKLEID_TWO_ROUNDINGS.
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 12
#define EIGENKLEID_ROUNDED(x) __builtin_assoc_barrier(x)
#else
#define EIGENKLEID_ROUNDED(x) (x)
#endif

// out[k] = start + (first + k) * step
EIGENKLEID_TWO_ROUNDINGS inline void addSteps(double start, double step, Eigen::Index first, Eigen::Index n,
                                              double* out) {
  EIGENKLEID_NO_FUSION
  for (Eigen::Index k = 0; k < n; ++k) out[k] = start + double(first + k) * step;
}
EIGENKLEID_TWO_ROUNDINGS inline double addStep(double start, double step, Eigen::Index k) {
  EIGENKLEID_NO_FUSION
  return start + double(k) * step;
}
// Whether k * step is exact for all k up to n, so that the compiler can fuse the operations.
inline bool exactSteps(double step, Eigen::Index n) {
  return step == std::trunc(step) && std::abs(step) * double(n) < 9007199254740992.0;
}

// Element k of start:step:stop with n elements; a negative n stands for a range that is NaN.
inline double rangeElement(double start, double step, double stop, Eigen::Index n, Eigen::Index k, bool exact) {
  if (n < 0) return std::numeric_limits<double>::quiet_NaN();
  if (k == 0) return start;
  const double x = exact ? start + double(k) * step : addStep(start, step, k);
  if (k != n - 1 || step == std::floor(step)) return x;
  // The last element is the limit itself when it would pass it, or falls short of it by rounding: in random ranges that
  // was at most 2 eps max(|start|, |stop|). RunMat gives the limit too, and CORA compares it exactly; GNU Octave stops
  // short.
  const double near = 4 * std::numeric_limits<double>::epsilon() * std::max(std::abs(start), std::abs(stop));
  return (step > 0 ? x > stop : x < stop) || std::abs(x - stop) <= near ? stop : x;
}

// A range whose elements are stored only when they are needed as a vector.
struct RangeStorage {
  double start, step, stop;
  Eigen::Index n;
  bool exact;
  mutable std::once_flag once;
  mutable std::vector<double> stored;

  RangeStorage(double a, double s, double b, Eigen::Index count)
      : start(a), step(s), stop(b), n(count), exact(exactSteps(s, count)) {}
  double at(Eigen::Index k) const { return rangeElement(start, step, stop, n, k, exact); }
  template <typename T, typename Convert>
  std::vector<T> make(Convert convert) const {
    std::vector<T> v(static_cast<size_t>(n));
    if (exact) {
      for (Eigen::Index k = 0; k < n; ++k) v[size_t(k)] = convert(start + double(k) * step);
    } else if constexpr (std::is_same<T, double>::value) {
      addSteps(start, step, 0, n, v.data());
    } else {
      std::array<double, 256> part;
      for (Eigen::Index k = 0; k < n; k += Eigen::Index(part.size())) {
        const Eigen::Index count = std::min(n - k, Eigen::Index(part.size()));
        addSteps(start, step, k, count, part.data());
        for (Eigen::Index j = 0; j < count; ++j) v[size_t(k + j)] = convert(part[size_t(j)]);
      }
    }
    if (n > 0) v.front() = convert(at(0)), v.back() = convert(at(n - 1));
    return v;
  }
  std::vector<double> make() const {
    return make<double>([](double x) { return x; });
  }
  const std::vector<double>& values() const {
    std::call_once(once, [this] { stored = make(); });
    return stored;
  }
};
}  // namespace internal

// Field names and values of a struct array; values[k * fields.size() + f] is field f of element k.
// The names of the fields of a structure, in order. Copies share them until one changes. More than a few names have an
// index, because programs use structures as tables with thousands of names.
class FieldNames {
 public:
  FieldNames() = default;
  FieldNames(std::initializer_list<std::string> names) : FieldNames(std::vector<std::string>(names)) {}
  FieldNames(std::vector<std::string> names) {
    if (names.empty()) return;
    m_data = std::make_shared<Data>();
    m_data->names = std::move(names);
    m_data->makeIndex();
  }
  operator const std::vector<std::string>&() const { return names(); }
  size_t size() const { return m_data ? m_data->names.size() : 0; }
  bool empty() const { return size() == 0; }
  std::vector<std::string>::const_iterator begin() const { return names().begin(); }
  std::vector<std::string>::const_iterator end() const { return names().end(); }
  const std::string& operator[](size_t k) const { return m_data->names[k]; }
  // The first position of the name, or -1.
  int find(const std::string& name) const {
    if (!m_data) return -1;
    if (m_data->names.size() > small) {
      const auto it = m_data->index.find(name);
      return it == m_data->index.end() ? -1 : int(it->second);
    }
    for (size_t f = 0; f < m_data->names.size(); ++f)
      if (m_data->names[f] == name) return int(f);
    return -1;
  }
  void push_back(std::string name) {  // a copy, because the name can be one of this list
    Data& d = change();
    d.names.push_back(std::move(name));
    if (d.index.empty())
      d.makeIndex();
    else
      d.index.emplace(d.names.back(), uint32_t(d.names.size() - 1));
  }
  void erase(size_t k) {
    Data& d = change();
    d.names.erase(d.names.begin() + std::ptrdiff_t(k));
    d.makeIndex();
  }
  friend bool operator==(const FieldNames& a, const FieldNames& b) {
    return a.m_data == b.m_data || a.names() == b.names();
  }
  friend bool operator!=(const FieldNames& a, const FieldNames& b) { return !(a == b); }

 private:
  static constexpr size_t small = 12;
  struct Data {
    std::vector<std::string> names;
    std::unordered_map<std::string, uint32_t> index;  // empty up to the number small
    void makeIndex() {
      index.clear();
      if (names.size() > small)
        for (size_t k = 0; k < names.size(); ++k) index.emplace(names[k], uint32_t(k));
    }
  };
  const std::vector<std::string>& names() const {
    static const std::vector<std::string> none;
    return m_data ? m_data->names : none;
  }
  Data& change() {
    if (!m_data)
      m_data = std::make_shared<Data>();
    else if (m_data.use_count() > 1)
      m_data = std::make_shared<Data>(*m_data);
    std::atomic_thread_fence(std::memory_order_acquire);  // data that another thread released is complete
    return *m_data;
  }
  std::shared_ptr<Data> m_data;
};

struct StructData {
  FieldNames fields;
  std::vector<Array> values;
  int find(const std::string& name) const { return fields.find(name); }
};

using HandlePtr = std::shared_ptr<const FunctionHandle>;

namespace internal {
struct Subscript;
struct DisplayFormat;
}  // namespace internal

// A handle object: copies refer to the same object, which is destroyed with the last copy.
struct HandleObject : std::enable_shared_from_this<HandleObject> {
  using Ptr = std::shared_ptr<HandleObject>;
  virtual ~HandleObject() = default;
  virtual Dims size() const { return {1, 1}; }
  // The size that programs see, when it can change while arrays refer to the object; false when it cannot.
  virtual bool changingSize(Dims&) const { return false; }
  // An object without values that stands for the class in empty arrays; null when that is not needed.
  virtual Ptr prototype() const { return nullptr; }
  // Objects of one family can be in one array.
  virtual std::string family() const { return className(); }
  // A copy with a changed property or with the selected elements; null when that is not supported.
  virtual Ptr withProperty(const std::string&, const Array&) const { return nullptr; }
  // The value of a new property of which o.name(k) = x set the first elements; list tells that it has one subscript.
  virtual Array startedProperty(const Array& v, bool list) const;
  virtual Ptr select(const std::vector<internal::Subscript>&) const { return nullptr; }
  virtual Ptr concat(const std::vector<Array>&, int) const { return nullptr; }
  // Whether one object holds the elements of an array of any size, and not each element is an object. Then these
  // functions give a new object, or null when that is not supported: the elements src in an array of size d, and the
  // object after x(subs) = rhs, after x(subs) = [] and after x{subs} = rhs.
  virtual bool holdsArray() const { return false; }
  virtual Ptr picked(const std::vector<Eigen::Index>&, const Dims&) const { return nullptr; }
  virtual Ptr assigned(const std::vector<internal::Subscript>&, const Array&) const { return nullptr; }
  virtual Ptr erased(const std::vector<internal::Subscript>&) const { return nullptr; }
  virtual Ptr assignedContents(const std::vector<internal::Subscript>&, const Array&) const { return nullptr; }
  // Changes this object to the one after x(subs) = rhs, when nothing else refers to it; false when it did not change.
  virtual bool assignHere(const std::vector<internal::Subscript>&, const Array&) { return false; }
  // The names and values of the properties that a file holds; false when the object cannot be saved in this way.
  using Parts = std::vector<std::pair<std::string, Array>>;
  virtual bool saved(Parts&) const { return false; }
  // One text for each element, as display shows them; false without them.
  virtual bool texts(std::vector<std::string>&) const { return false; }
  // The lines that disp prints, for an array that is not shown by the texts of its elements.
  virtual bool printed(const internal::DisplayFormat&, std::string&) const { return false; }
  // Runs a function of the library with this object as one of the arguments; false when the function has no special
  // meaning for the class. The object calls other functions of the library with the last input.
  using Caller = std::function<std::vector<Array>(const std::string&, std::vector<Array>, int)>;
  virtual bool call(const std::string&, std::vector<Array>&, int, const Caller&, std::vector<Array>&) const {
    return false;
  }
  // The positions of named rows (dimension 0) or variables, and the values that braces give; false without names.
  virtual bool named(size_t, const Array&, Array&) const { return false; }
  virtual bool contents(Array&) const { return false; }
  // The name of variable k, counted from 0, for x.(k); false without one.
  virtual bool nameAt(size_t, std::string&) const { return false; }
  // The values that isequal compares, as a cell array; false when it compares the bytes.
  virtual bool compared(Array&) const { return false; }
  // The value for an assignment to elements of an array of numbers; false when the object cannot be one.
  virtual bool asNumbers(Array&) const { return false; }
  // The value that is displayed in place of the properties; false when there is none.
  virtual bool shown(Array&) const { return false; }
  // Objects with x(key) access: the value for a key, and the object after x(key) = value.
  virtual bool keyed() const { return false; }
  virtual Array lookup(const Array&) const;
  virtual Ptr withElement(const Array&, const Array&, const Ptr&) const { return nullptr; }
  // A copy for another thread with f applied to the arrays in it; null when the object cannot be sent.
  virtual Ptr ported(const std::function<Array(const Array&)>&) const { return nullptr; }
  // The same in two steps, for an object that can refer to itself: a copy with the same arrays, and f applied to them.
  virtual Ptr portedShell() const { return nullptr; }
  virtual void remap(const std::function<Array(const Array&)>&) {}
  // Drops the values that can refer to other objects, and keeps plain data. The interpreter calls it at its end for the
  // objects that are still alive, so that objects in a cycle are freed.
  virtual void unlink() {}
  // The contents as bytes, for comparison and hashing.
  virtual void bytes(std::string& s) const { s += std::to_string(reinterpret_cast<uintptr_t>(this)); }
  // The number that stands for the object in an array of doubles, as of a graphics handle; false without one.
  virtual bool numericHandle(double&) const { return false; }
  // The logical value in a condition; false without one.
  virtual bool truth(bool&) const { return false; }
  // An operator with this object as an operand; false when the object does not have it.
  virtual bool unary(syntax::Op, const Array&, Array&) const { return false; }
  virtual bool binary(syntax::Op, const Array&, const Array&, Array&) const { return false; }
  virtual std::string className() const = 0;
  virtual bool isA(const std::string& name) const { return name == className() || name == "handle"; }
  // The same for an array of objects, of which this one is the first. Its elements can have different classes when
  // these derive from one class that allows it.
  virtual std::string classNameOf(const std::vector<Ptr>&) const { return className(); }
  virtual bool allAre(const std::vector<Ptr>&, const std::string& name) const { return isA(name); }
  // Whether the class allows other classes next to it in an array, and whether all these objects can be in one.
  virtual bool mixes() const { return false; }
  virtual bool canJoin(const std::vector<Ptr>&) const { return false; }
  virtual std::vector<std::string> properties() const { return {}; }
  // The value of a property; false when there is no such property.
  virtual bool property(const std::string&, Array&) const { return false; }
};
using ObjectPtr = std::shared_ptr<HandleObject>;

namespace internal {

// The product of sizes from first on; the largest index when it is larger.
[[gnu::noinline]] inline Eigen::Index productOf(const Dims& d, size_t first) {
  constexpr Eigen::Index most = std::numeric_limits<Eigen::Index>::max();
  Eigen::Index n = 1;
  for (size_t k = first; k < d.size(); ++k) {
    if ((uint64_t(n | d[k]) >> 31) != 0 && d[k] > 0 && n > most / d[k])
      return std::find(d.begin() + std::ptrdiff_t(first), d.end(), 0) == d.end() ? most : 0;
    n *= d[k];
  }
  return n;
}
inline Eigen::Index numelOf(const Dims& d) {
  // The product of two sizes below 2^31 always fits.
  if (d.size() == 2 && (uint64_t(d[0] | d[1]) >> 31) == 0) return d[0] * d[1];
  return productOf(d, 0);
}
void checkSize(const Dims& d);
[[noreturn]] void sizeMismatch(const Dims& d);

// At least two dimensions; trailing singleton dimensions after the second are removed.
inline Dims normalized(Dims d) {
  while (d.size() < 2) d.push_back(d.empty() ? 0 : 1);
  while (d.size() > 2 && d.back() == 1) d.pop_back();
  return d;
}

// A complex number with integer parts. std::complex is only for floating types. It has no arithmetic: such values can
// be stored, moved and compared.
template <typename T>
struct ComplexInteger {
  using value_type = T;
  T re = 0, im = 0;
  ComplexInteger() = default;
  explicit ComplexInteger(T r, T i = 0) : re(r), im(i) {}
  T real() const { return re; }
  T imag() const { return im; }
  bool operator==(const ComplexInteger& o) const { return re == o.re && im == o.im; }
  bool operator!=(const ComplexInteger& o) const { return !(*this == o); }
};

template <typename T>
struct is_complex : std::false_type {};
template <typename T>
struct is_complex<std::complex<T>> : std::true_type {};
template <typename T>
struct is_complex<ComplexInteger<T>> : std::true_type {};

template <typename T>
struct real_of {
  using type = T;
};
template <typename T>
struct real_of<std::complex<T>> {
  using type = T;
};
template <typename T>
struct real_of<ComplexInteger<T>> {
  using type = T;
};

// The range of an integer class.
inline void integerRange(ClassId c, double& lo, double& hi) {
  switch (c) {
    case ClassId::Int8:
      lo = -128, hi = 127;
      return;
    case ClassId::UInt8:
      lo = 0, hi = 255;
      return;
    case ClassId::Int16:
      lo = -32768, hi = 32767;
      return;
    case ClassId::UInt16:
      lo = 0, hi = 65535;
      return;
    case ClassId::Int32:
      lo = -2147483648.0, hi = 2147483647.0;
      return;
    case ClassId::UInt32:
      lo = 0, hi = 4294967295.0;
      return;
    case ClassId::Int64:
      lo = -9223372036854775808.0, hi = 9223372036854775807.0;
      return;
    default:
      lo = 0, hi = 18446744073709551615.0;
  }
}

// True when d is an integer value that class c holds exactly.
inline bool inIntegerRange(ClassId c, double d) {
  double lo, hi;
  integerRange(c, lo, hi);
  if (c == ClassId::Int64) return d >= lo && d < 9223372036854775808.0 && d == std::floor(d);
  if (c == ClassId::UInt64) return d >= 0 && d < 18446744073709551616.0 && d == std::floor(d);
  return d >= lo && d <= hi && d == std::floor(d);
}

template <typename T>
T roundSaturate(double d) {
  if (std::isnan(d)) return T(0);
  d = std::round(d);
  if (d <= double(std::numeric_limits<T>::min())) return std::numeric_limits<T>::min();
  if (d >= double(std::numeric_limits<T>::max())) return std::numeric_limits<T>::max();
  return T(d);
}

// Converts one element: integers round and saturate, complex to real keeps the real part.
template <typename To, typename From>
To castScalar(const From& x) {
  if constexpr (is_complex<From>::value) {
    using R = typename real_of<To>::type;
    if constexpr (is_complex<To>::value && std::is_integral<R>::value)
      return To(castScalar<R>(x.real()), castScalar<R>(x.imag()));
    else if constexpr (is_complex<To>::value)
      return To(typename To::value_type(x.real()), typename To::value_type(x.imag()));
    else
      return castScalar<To>(x.real());
  } else if constexpr (is_complex<To>::value) {
    return To(castScalar<typename To::value_type>(x), typename To::value_type(0));
  } else if constexpr (std::is_integral<To>::value && !std::is_same<To, char16_t>::value) {
    if constexpr (std::is_floating_point<From>::value) {
      return roundSaturate<To>(double(x));
    } else if constexpr (std::is_signed<From>::value) {
      int64_t w = int64_t(x);  // exact integer saturation, compared in 64 bits
      if (w < 0) {
        if constexpr (!std::is_signed<To>::value)
          return To(0);
        else
          return w < int64_t(std::numeric_limits<To>::min()) ? std::numeric_limits<To>::min() : To(w);
      }
      return uint64_t(w) > uint64_t(std::numeric_limits<To>::max()) ? std::numeric_limits<To>::max() : To(w);
    } else {
      uint64_t w = uint64_t(x);
      return w > uint64_t(std::numeric_limits<To>::max()) ? std::numeric_limits<To>::max() : To(w);
    }
  } else if constexpr (std::is_same<To, char16_t>::value) {
    double d = double(x);  // out-of-range character codes become 0, as in GNU Octave
    return d >= 0 && d <= 65535 ? To(std::round(d)) : To(0);
  } else if constexpr (std::is_same<To, float>::value && std::is_same<From, double>::value) {
    if (x > double(std::numeric_limits<float>::max())) return std::numeric_limits<float>::infinity();
    if (x < -double(std::numeric_limits<float>::max())) return -std::numeric_limits<float>::infinity();
    return To(x);
  } else {
    return To(x);
  }
}

inline std::u16string utf8To16(const std::string& s) {
  std::u16string out;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    char32_t cp;
    int len;
    if (c < 0x80) {
      cp = c;
      len = 1;
    } else if ((c >> 5) == 6) {
      cp = c & 0x1f;
      len = 2;
    } else if ((c >> 4) == 14) {
      cp = c & 0x0f;
      len = 3;
    } else if ((c >> 3) == 30) {
      cp = c & 0x07;
      len = 4;
    } else {
      out.push_back(u'\ufffd');
      ++i;
      continue;
    }
    if (i + size_t(len) > s.size()) {
      out.push_back(u'\ufffd');
      break;
    }
    for (int k = 1; k < len; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3f);
    i += size_t(len);
    if (cp >= 0x10000) {
      cp -= 0x10000;
      out.push_back(char16_t(0xd800 + (cp >> 10)));
      out.push_back(char16_t(0xdc00 + (cp & 0x3ff)));
    } else {
      out.push_back(char16_t(cp));
    }
  }
  return out;
}

inline void appendUtf8(std::string& out, char32_t cp) {
  if (cp < 0x80) {
    out.push_back(char(cp));
  } else if (cp < 0x800) {
    out.push_back(char(0xc0 | (cp >> 6)));
    out.push_back(char(0x80 | (cp & 0x3f)));
  } else if (cp < 0x10000) {
    out.push_back(char(0xe0 | (cp >> 12)));
    out.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
    out.push_back(char(0x80 | (cp & 0x3f)));
  } else {
    out.push_back(char(0xf0 | (cp >> 18)));
    out.push_back(char(0x80 | ((cp >> 12) & 0x3f)));
    out.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
    out.push_back(char(0x80 | (cp & 0x3f)));
  }
}

inline std::string utf16To8(const char16_t* p, size_t n) {
  std::string out;
  for (size_t i = 0; i < n; ++i) {
    char32_t cp = p[i];
    if (cp >= 0xd800 && cp < 0xdc00 && i + 1 < n && p[i + 1] >= 0xdc00 && p[i + 1] < 0xe000) {
      cp = 0x10000 + ((cp - 0xd800) << 10) + (p[i + 1] - 0xdc00);
      ++i;
    }
    appendUtf8(out, cp);
  }
  return out;
}

}  // namespace internal

// Storage of a sparse array: double, complex double, or logical (uint8_t) values.
template <typename T>
using SparseStorage = Eigen::SparseMatrix<T, Eigen::ColMajor, Eigen::Index>;

namespace internal {
// Fills m from triplets in O(n log n + columns); values at the same position combine with dup, in order.
template <typename T, typename Dup>
void assembleSparse(SparseStorage<T>& m, std::vector<Eigen::Triplet<T, Eigen::Index>>& t, Dup dup) {
  sortPolled(
      t, [](const auto& a, const auto& b) { return a.col() < b.col() || (a.col() == b.col() && a.row() < b.row()); });
  m.setFromSortedTriplets(t.begin(), t.end(), dup);
}
template <typename T>
void assembleSparse(SparseStorage<T>& m, std::vector<Eigen::Triplet<T, Eigen::Index>>& t) {
  assembleSparse(m, t, [](const T& a, const T& b) { return T(a + b); });
}
}  // namespace internal

namespace internal {
// Drops a reference to the data of a container. Deeply nested values wait in a list, so that the stack does not
// overflow. Not inline, so that the destructor of Array stays small enough to be inline.
[[gnu::noinline]] inline void release(std::shared_ptr<void> p) {
  constexpr int most = 100;
  static thread_local int depth = 0;
  static thread_local std::vector<std::shared_ptr<void>>* waiting = nullptr;
  if (waiting && depth >= most) {
    waiting->push_back(std::move(p));
    return;
  }
  if (++depth < most) {
    p.reset();
  } else {
    std::vector<std::shared_ptr<void>> list{std::move(p)};
    waiting = &list;
    while (!list.empty()) {
      p = std::move(list.back());
      list.pop_back();
      p.reset();
    }
    waiting = nullptr;
  }
  --depth;
}
// Raises an error when a function for nested values is too deep in its recursion.
struct Nested {
  static int& depth() {
    static thread_local int n = 0;
    return n;
  }
  Nested() {
    if (depth() >= 2000)
      throw Error("The value has too many nested levels for this operation", SourceLoc(), "EigenKleid:nesting");
    ++depth();
  }
  ~Nested() { --depth(); }
  Nested(const Nested&) = delete;
  Nested& operator=(const Nested&) = delete;
};
}  // namespace internal

// One value: an N-dimensional array of one class. Copies share the data until one is changed.
class Array {
 public:
  Array() : m_dims{0, 0} {}
  Array(const Array&) = default;
  Array(Array&&) = default;
  Array& operator=(const Array&) = default;
  Array& operator=(Array&&) = default;
  ~Array() {
    if (m_data && (is(ClassId::Cell) || is(ClassId::Struct) || is(ClassId::Object) || is(ClassId::FunctionHandle)))
      internal::release(std::move(m_data));
  }

  // ---- construction ----
  // The data is taken by reference, so that make(c, {n(v), 1}, std::move(v)) is correct in any evaluation order.
  template <typename T>
  static Array make(ClassId c, Dims d, const std::vector<T>& v, bool isComplex = false) {
    return make(c, std::move(d), std::vector<T>(v), isComplex);
  }
  template <typename T>
  static Array make(ClassId c, Dims d, std::vector<T>&& v, bool isComplex = false) {
    Array a;
    a.m_class = c;
    a.m_complex = isComplex;
    a.m_dims = internal::normalized(std::move(d));
    if (Eigen::Index(v.size()) != internal::numelOf(a.m_dims)) internal::sizeMismatch(a.m_dims);
    assert(storageMatches<T>(c, isComplex));
    a.m_data = std::make_shared<std::vector<T>>(std::move(v));
    return a;
  }
  // True when std::vector<T> is the storage of class c.
  template <typename T>
  static constexpr bool storageMatches(ClassId c, bool isComplex) {
    using R = typename internal::real_of<T>::type;
    if (internal::is_complex<T>::value != isComplex) return false;
    switch (c) {
      case ClassId::Double:
        return std::is_same<R, double>::value;
      case ClassId::Single:
        return std::is_same<R, float>::value;
      case ClassId::Logical:
        return std::is_same<T, uint8_t>::value;
      case ClassId::UInt8:
        return std::is_same<R, uint8_t>::value;
      case ClassId::Char:
        return std::is_same<T, char16_t>::value;
      case ClassId::Int8:
        return std::is_same<R, int8_t>::value;
      case ClassId::Int16:
        return std::is_same<R, int16_t>::value;
      case ClassId::UInt16:
        return std::is_same<R, uint16_t>::value;
      case ClassId::Int32:
        return std::is_same<R, int32_t>::value;
      case ClassId::UInt32:
        return std::is_same<R, uint32_t>::value;
      case ClassId::Int64:
        return std::is_same<R, int64_t>::value;
      case ClassId::UInt64:
        return std::is_same<R, uint64_t>::value;
      case ClassId::Cell:
        return std::is_same<T, Array>::value;
      case ClassId::String:
        return std::is_same<T, std::string>::value;
      case ClassId::FunctionHandle:
        return std::is_same<T, std::shared_ptr<const FunctionHandle>>::value;
      case ClassId::Object:
        return std::is_same<T, ObjectPtr>::value;
      default:
        return false;
    }
  }
  static Array scalar(double v) {
    Array a;
    a.m_dims[0] = a.m_dims[1] = 1;
    a.m_data = std::make_shared<std::vector<double>>(size_t(1), v);
    return a;
  }
  // The row start:step:stop with n >= 0 elements.
  static Array range(double start, double step, double stop, Eigen::Index n) {
    constexpr Eigen::Index smallRange = 16;  // a stored vector is as good
    if (n < smallRange) return make(ClassId::Double, {1, n}, internal::RangeStorage(start, step, stop, n).make());
    Array a;
    a.m_dims = {1, n};
    a.m_range = true;
    a.m_data = std::make_shared<internal::RangeStorage>(start, step, stop, n);
    return a;
  }
  static Array complexScalar(std::complex<double> v) {
    return make(ClassId::Double, {1, 1}, std::vector<std::complex<double>>{v}, true);
  }
  static Array logical(bool b) { return make(ClassId::Logical, {1, 1}, std::vector<uint8_t>{uint8_t(b)}); }
  static Array empty(ClassId c = ClassId::Double, Dims d = {0, 0}) { return zeros(c, std::move(d)); }
  static Array zeros(ClassId c, Dims d, bool isComplex = false);
  static Array chars(const std::string& utf8) {
    std::u16string s = internal::utf8To16(utf8);
    return make(ClassId::Char, {s.empty() ? 0 : 1, Eigen::Index(s.size())}, std::vector<char16_t>(s.begin(), s.end()));
  }
  // A 1xN char row, also for empty text.
  static Array charRow(const std::string& utf8) {
    std::u16string s = internal::utf8To16(utf8);
    return make(ClassId::Char, {1, Eigen::Index(s.size())}, std::vector<char16_t>(s.begin(), s.end()));
  }
  static Array string(const std::string& s) { return make(ClassId::String, {1, 1}, std::vector<std::string>{s}); }
  static Array cell(Dims d) { return zeros(ClassId::Cell, std::move(d)); }
  static Array cellRow(std::vector<Array> v) {
    Eigen::Index n = Eigen::Index(v.size());
    return make(ClassId::Cell, {1, n}, std::move(v));
  }
  static Array structArray(Dims d, FieldNames fields) {
    Array a;
    a.m_class = ClassId::Struct;
    a.m_dims = internal::normalized(std::move(d));
    internal::checkSize(a.m_dims);
    auto s = std::make_shared<StructData>();
    s->fields = std::move(fields);
    s->values.resize(size_t(internal::numelOf(a.m_dims)) * s->fields.size());
    a.m_data = std::move(s);
    return a;
  }
  static Array handle(HandlePtr h) {
    return make(ClassId::FunctionHandle, {1, 1}, std::vector<HandlePtr>{std::move(h)});
  }
  // An object; its dimensions are those the object reports, while the storage is one pointer.
  static Array object(ObjectPtr p) {
    Dims d = p->size();
    return objectsLike(std::move(p), std::move(d));
  }
  // The dimensions d with the one pointer p, also for an empty array of the class of p.
  static Array objectsLike(ObjectPtr p, Dims d) {
    Array a = make(ClassId::Object, {1, 1}, std::vector<ObjectPtr>{std::move(p)});
    a.m_dims = std::move(d);
    return a;
  }
  // A 2-D sparse array of class Double (T double or std::complex<double>) or Logical (T uint8_t), without zeros.
  template <typename T>
  static Array sparse(ClassId c, SparseStorage<T> m) {
    assert(((c == ClassId::Logical) == std::is_same<T, uint8_t>::value));
    assert(c == ClassId::Logical || c == ClassId::Double);
    Array a;
    a.m_class = c;
    a.m_complex = internal::is_complex<T>::value;
    a.m_sparse = true;
    a.m_dims = {Eigen::Index(m.rows()), Eigen::Index(m.cols())};
    m.prune([](Eigen::Index, Eigen::Index, const T& v) { return !(v == T(0)); });
    // Much free space goes back, and all of it without nonzeros: nzmax shows it for an empty matrix of spalloc.
    if (m.nonZeros() == 0 || m.data().allocatedSize() / 4 > m.nonZeros() / 3 + 256) m.data().squeeze();
    a.m_data = std::make_shared<SparseStorage<T>>(std::move(m));
    return a;
  }
  // The result of a MEX function, which can store zeros. A sparse array never has them in its data, so all functions of
  // the library work without them. But the next MEX function can need their places, and find gives them (SeDuMi uses
  // both). So the matrix with them stays beside the data, in its deleter, while the value is passed on. Each new value,
  // and each change of an element, leaves it behind. Only sparseForMex and withStoredZeros look for it.
  template <typename T>
  static Array sparseFromMex(ClassId c, SparseStorage<T> m) {
    m.makeCompressed();
    const T* const x = m.valuePtr();
    if (std::none_of(x, x + m.nonZeros(), [](const T& v) { return v == T(0); })) return sparse(c, std::move(m));
    Array a = sparse(c, m);
    auto* data = new SparseStorage<T>(std::move(*static_cast<SparseStorage<T>*>(a.m_data.get())));
    a.m_data = std::shared_ptr<SparseStorage<T>>(data, WithZeros<T>{std::move(m)});
    return a;
  }
  // The same array without the places of stored zeros, for sparse(x).
  Array withoutStoredZeros() const;
  // The same array with these zeros in its data, for find.
  Array withStoredZeros() const;
  // The matrix of a sparse array with the zeros that a MEX function stored, or without zeros.
  template <typename T>
  const SparseStorage<T>& sparseForMex() const {
    const SparseStorage<T>& own = sparseData<T>();
    const auto* kept = std::get_deleter<WithZeros<T>>(m_data);
    if (!kept) return own;
    // The array can have changed in place since then.
    const SparseStorage<T>& all = kept->stored;
    if (all.rows() != own.rows() || all.cols() != own.cols()) return own;
    for (Eigen::Index c = 0; c < all.outerSize(); ++c) {
      typename SparseStorage<T>::InnerIterator x(own, c);
      for (typename SparseStorage<T>::InnerIterator y(all, c); y; ++y) {
        if (y.value() == T(0)) continue;
        if (!x || x.row() != y.row() || std::memcmp(&x.value(), &y.value(), sizeof(T)) != 0) return own;
        ++x;
      }
      if (x) return own;
    }
    return all;
  }

  // ---- shape and class ----
  ClassId classId() const { return m_class; }
  std::string className() const;
  bool isComplex() const { return m_complex; }
  const Dims& dims() const { return m_dims; }
  Eigen::Index dim(size_t k) const { return k < m_dims.size() ? m_dims[k] : 1; }
  Eigen::Index rows() const { return m_dims[0]; }
  // Columns of the array seen as a matrix: the product of all dimensions after the first.
  Eigen::Index cols() const { return m_dims.size() == 2 ? m_dims[1] : internal::productOf(m_dims, 1); }
  Eigen::Index numel() const { return internal::numelOf(m_dims); }
  int ndims() const { return int(m_dims.size()); }
  bool isEmpty() const { return numel() == 0; }
  bool isScalar() const { return numel() == 1; }
  bool isVector() const { return m_dims.size() == 2 && (m_dims[0] == 1 || m_dims[1] == 1) && numel() >= 1; }
  bool isMatrix() const { return m_dims.size() == 2; }
  bool is(ClassId c) const { return m_class == c; }

  // Changes the dimensions; the number of elements must stay the same. Sparse arrays stay 2-D.
  void reshape(Dims d) {
    d = internal::normalized(std::move(d));
    if (internal::numelOf(d) != numel()) internal::sizeMismatch(d);
    if (m_sparse && d != m_dims) reshapeSparse(d);
    m_dims = std::move(d);
  }

  // Appends new elements (zeros, [] or empty text) so that the array gets the dimensions d, and gives false when old
  // elements would have to move. The storage grows by a factor, so that n steps in a loop take O(n) time.
  bool extend(Dims d);

  // ---- sparse data ----
  bool isSparse() const { return m_sparse; }
  template <typename T>
  const SparseStorage<T>& sparseData() const {
    assert(m_sparse && m_data);
    return *static_cast<const SparseStorage<T>*>(m_data.get());
  }
  template <typename T>
  SparseStorage<T>& mutableSparse() {
    assert(m_sparse && m_data);
    if (m_data.use_count() > 1)
      m_data = std::make_shared<SparseStorage<T>>(*static_cast<const SparseStorage<T>*>(m_data.get()));
    std::atomic_thread_fence(std::memory_order_acquire);
    return *static_cast<SparseStorage<T>*>(m_data.get());
  }
  // Calls f(T()) with the element type of sparse storage.
  template <typename F>
  decltype(auto) visitSparse(F&& f) const {
    if (m_class == ClassId::Logical) return f(uint8_t());
    if (m_complex) return f(std::complex<double>());
    return f(double());
  }
  // Changes the size of a sparse array; elements outside the new size are dropped.
  void sparseResize(Eigen::Index rows, Eigen::Index cols) {
    internal::checkSize({cols, 1});
    visitSparse([&](auto tag) {
      mutableSparse<decltype(tag)>().conservativeResize(rows, cols);
      return 0;
    });
    m_dims = {rows, cols};
  }
  void reshapeSparse(const Dims& d) {
    if (d.size() > 2) sparseNotND();
    visitSparse([&](auto tag) {
      using T = decltype(tag);
      const SparseStorage<T>& m = sparseData<T>();
      std::vector<Eigen::Triplet<T, Eigen::Index>> t;
      t.reserve(size_t(m.nonZeros()));
      for (Eigen::Index c = 0; c < m.outerSize(); ++c)
        for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it) {
          Eigen::Index lin = it.row() + it.col() * m_dims[0];
          t.emplace_back(lin % d[0], lin / d[0], it.value());
        }
      internal::checkSize({d[1], 1});
      SparseStorage<T> r(d[0], d[1]);
      internal::assembleSparse(r, t);
      m_data = std::make_shared<SparseStorage<T>>(std::move(r));
      return 0;
    });
  }
  // Number of stored nonzero elements of a sparse array.
  Eigen::Index nnz() const {
    return visitSparse([&](auto tag) -> Eigen::Index { return sparseData<decltype(tag)>().nonZeros(); });
  }
  // The same values in dense storage.
  Array full() const;

  // ---- ranges ----
  // True for a double range without stored elements; it can be used as any other array.
  bool isRange() const { return m_range; }
  const internal::RangeStorage& rangeData() const { return *static_cast<const internal::RangeStorage*>(m_data.get()); }

  // ---- data ----
  template <typename T>
  const std::vector<T>& data() const {
    if (m_sparse) sparseUnsupported();
    if constexpr (std::is_integral<T>::value)
      if (m_complex) complexIntegerUnsupported();
    if constexpr (std::is_same<T, double>::value)
      if (m_range) return rangeData().values();
    if (!m_data) return emptyVector<T>();
    return *static_cast<const std::vector<T>*>(m_data.get());
  }
  template <typename T>
  std::vector<T>& mutableData() {
    if (m_sparse) sparseUnsupported();
    if constexpr (std::is_integral<T>::value)
      if (m_complex) complexIntegerUnsupported();
    if constexpr (std::is_same<T, double>::value)
      if (m_range) {
        m_data = std::make_shared<std::vector<double>>(rangeData().make());
        m_range = false;
      }
    if (!m_data)
      m_data = std::make_shared<std::vector<T>>();
    else if (m_data.use_count() > 1)
      m_data = std::make_shared<std::vector<T>>(*static_cast<const std::vector<T>*>(m_data.get()));
    std::atomic_thread_fence(std::memory_order_acquire);  // data that another thread released is complete
    return *static_cast<std::vector<T>*>(m_data.get());
  }
  const StructData& structData() const {
    assert(m_class == ClassId::Struct);
    if (!m_data) return emptyStruct();
    return *static_cast<const StructData*>(m_data.get());
  }
  StructData& mutableStruct() {
    assert(m_class == ClassId::Struct);
    if (!m_data)
      m_data = std::make_shared<StructData>();
    else if (m_data.use_count() > 1)
      m_data = std::make_shared<StructData>(*static_cast<const StructData*>(m_data.get()));
    std::atomic_thread_fence(std::memory_order_acquire);  // data that another thread released is complete
    return *static_cast<StructData*>(m_data.get());
  }
  // The function of a handle. An empty array of handles has none, which is an error.
  const HandlePtr& handle() const {
    const std::vector<HandlePtr>& all = data<HandlePtr>();
    if (all.empty())
      throw Error("A function handle is needed, but the array of function handles is empty", SourceLoc(),
                  "EigenKleid:emptyHandle");
    return all[0];
  }
  bool isInline() const;
  // The first object, or null when the array has none.
  const ObjectPtr& object() const {
    static const ObjectPtr none;
    const std::vector<ObjectPtr>& all = data<ObjectPtr>();
    return all.empty() ? none : all[0];
  }
  const std::shared_ptr<void>& storage() const { return m_data; }
  // Two arrays that share data, as after a copy.
  bool sharesDataWith(const Array& o) const { return m_data && m_data == o.m_data; }
  // Whether no other array has the same data.
  bool ownsData() const { return m_data.use_count() == 1; }

  // Complex values of an integer class, which most functions do not support.
  bool isComplexInteger() const { return m_complex && isIntegerClass(m_class); }
  // Calls f(T()) for a complex integer class, with T = internal::ComplexInteger<...>.
  template <typename F>
  decltype(auto) visitComplexInteger(F&& f) const {
    switch (m_class) {
      case ClassId::Int8:
        return f(internal::ComplexInteger<int8_t>());
      case ClassId::UInt8:
        return f(internal::ComplexInteger<uint8_t>());
      case ClassId::Int16:
        return f(internal::ComplexInteger<int16_t>());
      case ClassId::UInt16:
        return f(internal::ComplexInteger<uint16_t>());
      case ClassId::Int32:
        return f(internal::ComplexInteger<int32_t>());
      case ClassId::UInt32:
        return f(internal::ComplexInteger<uint32_t>());
      case ClassId::Int64:
        return f(internal::ComplexInteger<int64_t>());
      default:
        return f(internal::ComplexInteger<uint64_t>());
    }
  }
  [[noreturn]] static void complexIntegerUnsupported() {
    throw Error("Complex integer values are not supported by this operation", SourceLoc(),
                "EigenKleid:complexInteger:notSupported");
  }

  // As visitStorage, for functions that also take complex integers.
  template <typename F>
  decltype(auto) visitAllStorage(F&& f) const {
    if (isComplexInteger()) return visitComplexInteger(std::forward<F>(f));
    return visitStorage(std::forward<F>(f));
  }
  // visitArithmetic for the operations that take complex integers too.
  template <typename F>
  decltype(auto) visitAllArithmetic(F&& f) const {
    if (isComplexInteger()) return visitComplexInteger(std::forward<F>(f));
    return visitArithmetic(std::forward<F>(f));
  }
  // Calls f(T()) with the element type of the storage; complex storage passes std::complex. Not for structs,
  // and complex integers are an error.
  template <typename F>
  decltype(auto) visitStorage(F&& f) const {
    if (isComplexInteger()) complexIntegerUnsupported();
    switch (m_class) {
      case ClassId::Double:
        if (m_complex) return f(std::complex<double>());
        return f(double());
      case ClassId::Single:
        if (m_complex) return f(std::complex<float>());
        return f(float());
      case ClassId::Logical:
      case ClassId::UInt8:
        return f(uint8_t());
      case ClassId::Char:
        return f(char16_t());
      case ClassId::Int8:
        return f(int8_t());
      case ClassId::Int16:
        return f(int16_t());
      case ClassId::UInt16:
        return f(uint16_t());
      case ClassId::Int32:
        return f(int32_t());
      case ClassId::UInt32:
        return f(uint32_t());
      case ClassId::Int64:
        return f(int64_t());
      case ClassId::UInt64:
        return f(uint64_t());
      case ClassId::Cell:
        return f(Array());
      case ClassId::String:
        return f(std::string());
      case ClassId::Object:
        return f(ObjectPtr());
      case ClassId::FunctionHandle:
      case ClassId::Struct:
        break;
    }
    return f(HandlePtr());
  }

  // Calls f(T()) for arithmetic classes (numeric, logical, char) only, without complex integers.
  template <typename F>
  decltype(auto) visitArithmetic(F&& f) const {
    if (isComplexInteger()) complexIntegerUnsupported();
    switch (m_class) {
      case ClassId::Double:
        if (m_complex) return f(std::complex<double>());
        return f(double());
      case ClassId::Single:
        if (m_complex) return f(std::complex<float>());
        return f(float());
      case ClassId::Logical:
      case ClassId::UInt8:
        return f(uint8_t());
      case ClassId::Char:
        return f(char16_t());
      case ClassId::Int8:
        return f(int8_t());
      case ClassId::Int16:
        return f(int16_t());
      case ClassId::UInt16:
        return f(uint16_t());
      case ClassId::Int32:
        return f(int32_t());
      case ClassId::UInt32:
        return f(uint32_t());
      case ClassId::Int64:
        return f(int64_t());
      case ClassId::UInt64:
        return f(uint64_t());
      default:
        throw Error(std::string("Operation is not defined for values of class ") + EigenKleid::className(m_class),
                    SourceLoc(), "EigenKleid:UndefinedFunction");
    }
  }

  // Element k converted to T as castScalar does. Arithmetic classes only.
  template <typename T>
  T elementAs(Eigen::Index k) const {
    if (m_sparse)
      return visitSparse([&](auto tag) -> T {
        using S = decltype(tag);
        return internal::castScalar<T>(sparseData<S>().coeff(k % rows(), k / rows()));
      });
    if (m_range) return internal::castScalar<T>(rangeData().at(k));
    const auto at = [&](auto tag) -> T {
      using S = decltype(tag);
      return internal::castScalar<T>(data<S>()[size_t(k)]);
    };
    if constexpr (internal::is_complex<T>::value)
      if (isComplexInteger()) return visitComplexInteger(at);
    return visitArithmetic(at);
  }
  // All elements converted to T. Shares no data with this array. Complex integers do not lose their imaginary parts
  // here: a real T is an error for them.
  template <typename T>
  std::vector<T> convertedTo() const {
    if (m_sparse) return full().convertedTo<T>();
    if (m_range) return rangeData().template make<T>([](double x) { return internal::castScalar<T>(x); });
    const auto all = [&](auto tag) -> std::vector<T> {
      using S = decltype(tag);
      const std::vector<S>& src = data<S>();
      if constexpr (std::is_same<S, T>::value) {
        return src;
      } else {
        std::vector<T> out(src.size());
        for (size_t k = 0; k < src.size(); ++k) out[k] = internal::castScalar<T>(src[k]);
        return out;
      }
    };
    if constexpr (internal::is_complex<T>::value)
      if (isComplexInteger()) return visitComplexInteger(all);
    return visitArithmetic(all);
  }
  double scalarDouble() const { return elementAs<double>(0); }
  // The real or the imaginary parts of complex integers, with their class.
  Array integerPart(bool imaginary) const {
    return visitComplexInteger([&](auto tag) -> Array {
      using S = decltype(tag);
      const std::vector<S>& d = data<S>();
      std::vector<typename S::value_type> r(d.size());
      for (size_t k = 0; k < d.size(); ++k) r[k] = imaginary ? d[k].im : d[k].re;
      return make(m_class, m_dims, std::move(r));
    });
  }
  // Complex integers from parts of one class and one size.
  static Array complexInteger(const Array& re, const Array& im) {
    return re.visitComplexInteger([&](auto tag) -> Array {
      using S = decltype(tag);
      const auto& x = re.data<typename S::value_type>();
      const auto& y = im.data<typename S::value_type>();
      std::vector<S> r(x.size());
      for (size_t k = 0; k < x.size(); ++k) r[k] = S(x[k], y[k]);
      return make(re.m_class, re.m_dims, std::move(r), true);
    });
  }

  // True when there is no nonzero imaginary part.
  bool isReal() const {
    if (!m_complex) return true;
    if (m_sparse) {
      const auto& m = sparseData<std::complex<double>>();
      for (Eigen::Index c = 0; c < m.outerSize(); ++c)
        for (SparseStorage<std::complex<double>>::InnerIterator it(m, c); it; ++it)
          if (it.value().imag() != 0) return false;
      return true;
    }
    return visitAllStorage([&](auto tag) -> bool {
      using S = decltype(tag);
      if constexpr (internal::is_complex<S>::value) {
        for (const S& x : data<S>())
          if (x.imag() != 0) return false;
      }
      return true;
    });
  }
  // Drops a zero imaginary part, as most operations do.
  void narrowComplex() {
    if (!m_complex || !isReal()) return;
    if (m_sparse) {
      SparseStorage<double> r = sparseData<std::complex<double>>().real();
      *this = sparse(ClassId::Double, std::move(r));
      return;
    }
    if (isComplexInteger()) {
      *this = integerPart(false);
      return;
    }
    if (m_class == ClassId::Double) dropImag<double>();
    if (m_class == ClassId::Single) dropImag<float>();
  }

  // The number of characters in char and string arrays, 0 for other classes.
  size_t textSize() const {
    if (m_class == ClassId::Char) return size_t(numel());
    size_t n = 0;
    if (m_class == ClassId::String)
      for (const std::string& s : data<std::string>()) n += s.size();
    return n;
  }
  // Text of a char array (rows joined) or of a scalar string, as UTF-8.
  std::string text() const {
    if (m_class == ClassId::String) return numel() ? data<std::string>()[0] : std::string();
    if (m_class != ClassId::Char || isEmpty()) return std::string();
    const auto& d = data<char16_t>();
    if (rows() <= 1) return internal::utf16To8(d.data(), d.size());
    std::u16string s;
    for (Eigen::Index r = 0; r < rows(); ++r)
      for (Eigen::Index c = 0; c < numel() / rows(); ++c) s.push_back(d[size_t(r + c * rows())]);
    return internal::utf16To8(s.data(), s.size());
  }

 private:
  ClassId m_class = ClassId::Double;
  bool m_complex = false;
  bool m_sparse = false;
  bool m_range = false;
  Dims m_dims;
  // The deleter of the data of a sparse array from a MEX function; it holds the matrix with the stored zeros.
  template <typename T>
  struct WithZeros {
    SparseStorage<T> stored;
    void operator()(SparseStorage<T>* p) const { delete p; }
  };
  std::shared_ptr<void> m_data;

  [[noreturn]] static void sparseUnsupported() {
    throw Error("This operation does not support sparse arrays; use full first", SourceLoc(),
                "EigenKleid:sparse:unsupported");
  }
  [[noreturn]] static void sparseNotND() {
    throw Error("Sparse arrays must be 2-D", SourceLoc(), "EigenKleid:sparse:ndims");
  }
  template <typename T>
  static const std::vector<T>& emptyVector() {
    static const std::vector<T> e;
    return e;
  }
  static const StructData& emptyStruct() {
    static const StructData e;
    return e;
  }
  template <typename R>
  void dropImag() {
    const auto& c = data<std::complex<R>>();
    std::vector<R> r(c.size());
    for (size_t k = 0; k < c.size(); ++k) r[k] = c[k].real();
    m_data = std::make_shared<std::vector<R>>(std::move(r));
    m_complex = false;
  }
};

namespace internal {
// The object that holds all elements of a, or null when a has another class or one object for each element.
inline const HandleObject* arrayObject(const Array& a) {
  if (!a.is(ClassId::Object) || a.data<ObjectPtr>().size() != 1) return nullptr;
  const HandleObject* p = a.data<ObjectPtr>()[0].get();
  return p && p->holdsArray() ? p : nullptr;
}
}  // namespace internal

// A function handle: a named function ("@sin") or an anonymous function with its captured variables.
struct FunctionHandle {
  std::string name;
  std::string text;
  std::string file;                   // of a function on the search path, for when the path changes
  std::shared_ptr<const void> owner;  // the syntax::Program that holds the anonymous function
  const syntax::AnonFnExpr* anon = nullptr;
  std::shared_ptr<void> outer;  // the workspace that a nested function shares
  std::shared_ptr<void> scope;  // the function that made the handle; its file's local functions are visible
  std::vector<std::pair<std::string, Array>> captured;
  std::vector<std::string> imports;  // the import list where an anonymous function was made
  bool library = false;              // made by a function of the library, whose names it uses
  bool isInline = false;             // made by inline(); the text is the expression only
};

inline Array Array::withoutStoredZeros() const {
  if (!m_sparse) return *this;
  return visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    if (!std::get_deleter<WithZeros<T>>(m_data)) return *this;
    return sparse(m_class, SparseStorage<T>(sparseData<T>()));
  });
}

inline Array Array::withStoredZeros() const {
  if (!m_sparse) return *this;
  return visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    const SparseStorage<T>& all = sparseForMex<T>();
    Array a = *this;
    if (&all != &sparseData<T>())
      a.m_data = std::shared_ptr<void>(m_data, const_cast<void*>(static_cast<const void*>(&all)));
    return a;
  });
}

inline bool Array::extend(Dims d) {
  d = internal::normalized(std::move(d));
  if (m_sparse || isRange()) return false;
  // An empty array of objects can have an object that stands for the class, and one object can hold many elements.
  if (is(ClassId::Object)) {
    if (!m_data || isEmpty() || data<ObjectPtr>().size() != size_t(numel())) return false;
    if (const ObjectPtr& p = data<ObjectPtr>()[0]; !p || p->holdsArray() || p->size() != Dims{1, 1}) return false;
  }
  size_t last = d.size();
  while (last > 0 && d[last - 1] == 1) --last;
  for (size_t k = 0; k < std::max(d.size(), m_dims.size()); ++k)
    if (k + 1 == last ? dim(k) > d[k] : dim(k) != (k < d.size() ? d[k] : 1)) return false;
  const size_t n = size_t(internal::numelOf(d));
  if (is(ClassId::Struct)) {
    StructData& s = mutableStruct();
    s.values.resize(n * s.fields.size());
  } else {
    visitAllStorage([&](auto tag) {
      mutableData<decltype(tag)>().resize(n);
      return 0;
    });
  }
  m_dims = std::move(d);
  return true;
}

inline Array HandleObject::lookup(const Array&) const { return Array(); }
inline Array HandleObject::startedProperty(const Array& v, bool) const { return v; }

inline bool Array::isInline() const {
  return m_class == ClassId::FunctionHandle && !data<HandlePtr>().empty() && handle() && handle()->isInline;
}

inline std::string Array::className() const {
  if (m_class == ClassId::Object && m_data && !data<ObjectPtr>().empty())
    return object()->classNameOf(data<ObjectPtr>());
  if (isInline()) return "inline";
  return EigenKleid::className(m_class);
}

namespace internal {
// The name of a class of EigenKleid for a name of matlab.unittest, which is a second name of eigenkleid.unittest.
inline std::string ownClassName(const std::string& name) {
  return name.compare(0, 16, "matlab.unittest.") == 0 ? "eigenkleid" + name.substr(6) : name;
}
// A number of elements for an error text; it can be larger than an integer type allows.
inline std::string countText(double n) {
  char text[32];
  std::snprintf(text, sizeof text, n < 1e15 ? "%.0f" : "%.4g", n);
  return text;
}
// Raises an error when an array of this number of elements, or of this size, is over the limit.
inline void checkCount(double total) {
  if (total > maxElements()) {
    throw Error("Requested " + countText(total) +
                    " elements exceed the maximum array size; call setMaxElements, or set max_elements in "
                    "the settings file, to allow larger arrays",
                SourceLoc(), "EigenKleid:array:SizeLimitExceeded");
  }
}
inline void checkSize(const Dims& d) {
  double total = 1;
  for (Eigen::Index x : d) total *= double(x);
  checkCount(total);
}
// The same for a text that grows to n characters.
inline void checkText(size_t n) { checkCount(double(n)); }
[[noreturn]] inline void sizeMismatch(const Dims& d) {
  checkSize(d);
  throw Error("The sizes do not match the number of elements", SourceLoc(), "EigenKleid:internal:sizeMismatch");
}
}  // namespace internal

inline Array Array::zeros(ClassId c, Dims d, bool isComplex) {
  d = internal::normalized(std::move(d));
  for (Eigen::Index x : d)
    if (x < 0)
      throw Error("Size inputs must be nonnegative integers", SourceLoc(), "EigenKleid:getReshapeDims:notRealInt");
  internal::checkSize(d);
  size_t n = size_t(internal::numelOf(d));
  if (c == ClassId::Struct) return structArray(std::move(d), {});
  Array a;
  a.m_class = c;
  a.m_complex = isComplex;
  a.m_dims = d;
  a.visitAllStorage([&](auto tag) {
    using T = decltype(tag);
    a.m_data = std::make_shared<std::vector<T>>(n);
    return 0;
  });
  return a;
}

inline Array Array::full() const {
  if (!m_sparse) return *this;
  Array r = zeros(m_class, m_dims, m_complex);
  visitSparse([&](auto tag) {
    using T = decltype(tag);
    const SparseStorage<T>& m = sparseData<T>();
    std::vector<T>& d = r.mutableData<T>();
    for (Eigen::Index c = 0; c < m.outerSize(); ++c)
      for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it)
        d[size_t(it.row() + it.col() * m_dims[0])] = it.value();
    return 0;
  });
  return r;
}

}  // namespace EigenKleid

#endif
