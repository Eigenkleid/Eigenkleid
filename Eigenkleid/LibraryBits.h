// Eigenkleid: bit functions, and the bytes and hexadecimal digits of numbers.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryBits_H
#define Eigenkleid_LibraryBits_H

#include "LibraryMath.h"

namespace Eigenkleid {
namespace internal {

// Numbers of a class as bits: real numbers of class double stand for integers of the class `domain`, uint64 by default.
template <typename Config>
struct BitFns {
  using L = Lib<Config>;
  using O = typename L::O;
  using Values = typename L::Values;

  [[noreturn]] static void fail(const std::string& name, const std::string& reason, const std::string& why) {
    raise(name + ": " + why, "Eigenkleid:" + name + ":" + reason);
  }
  static int width(ClassId c) {
    return int(8 * Array::zeros(c, {1, 1}).visitArithmetic([](auto tag) { return sizeof(tag); }));
  }
  static bool isSigned(ClassId c) {
    return c == ClassId::Int8 || c == ClassId::Int16 || c == ClassId::Int32 || c == ClassId::Int64;
  }
  static uint64_t lowBits(int n) { return n >= 64 ? ~uint64_t(0) : (uint64_t(1) << n) - 1; }

  static void checkClass(const Array& x, const std::string& name, bool allowLogical) {
    const ClassId c = x.classId();
    if (x.isComplex() || !(c == ClassId::Double || isIntegerClass(c) || (allowLogical && c == ClassId::Logical)))
      fail(name, "invalidType",
           "inputs must be real double, " + std::string(allowLogical ? "logical or " : "or ") + "integer arrays, not " +
               x.className());
  }
  // The class whose bits are used for x: that of x, or for doubles the assumed type a[at].
  static ClassId domainOf(const Array& x, const Values& a, size_t at, const std::string& name) {
    ClassId t = ClassId::UInt64;
    if (a.size() > at) {
      if (!isText(a[at]) || !L::classFromName(a[at].text(), t) || !isIntegerClass(t))
        fail(name, "invalidAssumedType", "invalid ASSUMEDTYPE");
      for (size_t k = 0; k < at; ++k)
        if (isIntegerClass(a[k].classId()) && a[k].classId() != t)
          fail(name, "assumedTypeMismatch", "ASSUMEDTYPE must match integer type of inputs");
    }
    return isIntegerClass(x.classId()) ? x.classId() : t;
  }
  static bool isText(const Array& a) { return L::isText(a); }

  // Two's complement of the elements, extended to 64 bits with the sign.
  static std::vector<uint64_t> bits(const Array& x, ClassId domain, const std::string& name) {
    std::vector<uint64_t> v;
    v.reserve(size_t(x.numel()));
    if (isIntegerClass(x.classId())) {
      const Array y = x.is(domain) ? x : O::convert(x, domain);
      for (Eigen::Index k = 0; k < y.numel(); ++k)
        v.push_back(domain == ClassId::UInt64 ? y.elementAs<uint64_t>(k) : uint64_t(y.elementAs<int64_t>(k)));
      return v;
    }
    for (double d : x.convertedTo<double>()) {
      if (!inIntegerRange(domain, d))
        fail(name, "inputOutOfRange",
             std::string("double inputs must have integer values in the range of ") + className(domain));
      v.push_back(d < 0 ? uint64_t(int64_t(d)) : uint64_t(d));
    }
    return v;
  }
  // Numbers of class rc whose bits in the class `domain` are r.
  static Array fromBits(ClassId rc, ClassId domain, const Dims& d, const std::vector<uint64_t>& r) {
    Array res;
    Array::zeros(domain, {0, 0}).visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      std::vector<T> out;
      out.reserve(r.size());
      for (uint64_t e : r) out.push_back(T(e));
      res = Array::make(domain, d, std::move(out));
      return 0;
    });
    return rc == domain ? res : O::convert(res, rc);
  }
  // Numbers of bits as integers.
  static std::vector<double> counts(const Array& k, const std::string& name) {
    if (k.isComplex() || !(k.is(ClassId::Double) || isIntegerClass(k.classId())))
      fail(name, "badInput", "the number of bits must be a real integer");
    return k.convertedTo<double>();
  }

  // Bytes of a real or complex array, and an array of class c with these bytes.
  static std::vector<unsigned char> bytes(const Array& x, const std::string& name) {
    std::vector<unsigned char> b;
    if (x.is(ClassId::Char)) {
      for (char16_t c : x.data<char16_t>()) {
        if (c > 255) fail(name, "badInput", "a character needs more than one byte");
        b.push_back(static_cast<unsigned char>(c));
      }
      return b;
    }
    x.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      const auto copy = [&](const auto& v) {
        b.resize(v.size() * sizeof(v[0]));
        if (!b.empty()) std::memcpy(b.data(), v.data(), b.size());
      };
      if constexpr (std::is_same<T, double>::value || std::is_same<T, float>::value)
        if (x.isComplex()) {
          copy(x.convertedTo<std::complex<T>>());
          return 0;
        }
      copy(x.convertedTo<T>());
      return 0;
    });
    return b;
  }
  static size_t sizeOf(ClassId c) { return c == ClassId::Char || c == ClassId::Logical ? 1 : size_t(width(c)) / 8; }
  static Array fromBytes(ClassId c, bool complex, const Dims& d, const std::vector<unsigned char>& b) {
    if (c == ClassId::Char) return Array::make(c, d, std::vector<char16_t>(b.begin(), b.end()));
    if (c == ClassId::Logical) return Array::make(c, d, std::vector<uint8_t>(b.begin(), b.end()));
    Array r;
    Array::zeros(c, {0, 0}).visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      const auto fill = [&](auto element, bool cplx) {
        std::vector<decltype(element)> v(b.size() / sizeof(element));
        if (!v.empty()) std::memcpy(v.data(), b.data(), v.size() * sizeof(element));
        r = Array::make(c, d, std::move(v), cplx);
      };
      if constexpr (Config::complex && (std::is_same<T, double>::value || std::is_same<T, float>::value))
        if (complex) {
          fill(std::complex<T>(), true);
          return 0;
        }
      fill(T(), false);
      return 0;
    });
    return r;
  }
  static bool bigEndian() {
    const uint16_t one = 1;
    unsigned char first;
    std::memcpy(&first, &one, 1);
    return first == 0;
  }
};

template <typename Config>
void Lib<Config>::registerBits(In& in) {
  using B = typename In::Builtin;
  using F = BitFns<Config>;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  auto bitwise = [&](const char* name, auto f) {
    def(name, [=](In&, Values& a, int) {
      nargs(a, 2, 3);
      F::checkClass(a[0], name, true);
      F::checkClass(a[1], name, true);
      const ClassId rc = O::arithClass(a[0], a[1], name);
      ClassId domain = F::domainOf(a[0], a, 2, name);
      if (isIntegerClass(rc)) domain = rc;
      const std::vector<uint64_t> A = F::bits(a[0], domain, name), C = F::bits(a[1], domain, name);
      Dims d;
      std::vector<uint64_t> r = broadcast<uint64_t>(A, a[0].dims(), C, a[1].dims(), d, name, f);
      return one(F::fromBits(isIntegerClass(rc) ? rc : ClassId::Double, domain, d, r));
    });
  };
  bitwise("bitand", [](uint64_t x, uint64_t y) { return x & y; });
  bitwise("bitor", [](uint64_t x, uint64_t y) { return x | y; });
  bitwise("bitxor", [](uint64_t x, uint64_t y) { return x ^ y; });

  // bitshift(A, k), bitshift(A, k, type), and bitshift(A, k, n), which keeps the n lowest bits.
  def("bitshift", [](In&, Values& a, int) {
    nargs(a, 2, 3);
    F::checkClass(a[0], "bitshift", false);
    F::checkClass(a[1], "bitshift", false);
    int keep = 64;
    if (a.size() > 2 && !isText(a[2])) {
      const std::vector<double> n = F::counts(a[2], "bitshift");
      if (n.size() != 1 || !(n[0] >= 1 && n[0] <= 64) || n[0] != std::floor(n[0]))
        F::fail("bitshift", "badMask", "the number of bits to keep must be an integer from 1 to 64");
      keep = int(n[0]);
      a.pop_back();
    }
    const ClassId domain = F::domainOf(a[0], a, 2, "bitshift"), rc = a[0].classId();
    const std::vector<uint64_t> A = F::bits(a[0], domain, "bitshift");
    const std::vector<double> K = a[1].convertedTo<double>();
    for (double k : K)
      if (k != std::floor(k)) F::fail("bitshift", "nonIntegerN", "N must be an integer");
    const int width = F::width(domain);
    const bool negative = F::isSigned(domain);
    const uint64_t kept = keep >= width ? ~uint64_t(0) : F::lowBits(keep), mask = F::lowBits(width);
    Dims d;
    std::vector<uint64_t> r =
        broadcast<uint64_t>(A, a[0].dims(), K, a[1].dims(), d, "bitshift", [=](uint64_t x, double k) -> uint64_t {
          if (k >= width || k <= -64) return negative && k < 0 && int64_t(x) < 0 ? kept : 0;
          if (k >= 0) return (x << int(k)) & kept;
          return (negative ? uint64_t(int64_t(x) >> int(-k)) : (x & mask) >> int(-k)) & kept;
        });
    return one(F::fromBits(rc, domain, d, r));
  });
  // bitcmp(A), bitcmp(A, type), and bitcmp(A, k) and bitcmp(A, k, type) for the k lowest bits.
  def("bitcmp", [](In&, Values& a, int) {
    nargs(a, 1, 3);
    F::checkClass(a[0], "bitcmp", false);
    double k = 64;
    const bool given = a.size() > 1 && !isText(a[1]);
    if (given) {
      const std::vector<double> n = F::counts(a[1], "bitcmp");
      if (n.size() != 1 || !(n[0] >= 1) || n[0] != std::floor(n[0]))
        F::fail("bitcmp", "badBit", "the number of bits must be a positive integer scalar");
      k = n[0];
      a.erase(a.begin() + 1);
    }
    nargs(a, 1, 2);
    const ClassId domain = F::domainOf(a[0], a, 1, "bitcmp"), rc = a[0].classId();
    const int width = F::width(domain);
    if (given && k > width) F::fail("bitcmp", "badBit", "the number of bits must not exceed " + std::to_string(width));
    const uint64_t kept = k >= width ? ~uint64_t(0) : F::lowBits(int(k));
    std::vector<uint64_t> r = F::bits(a[0], domain, "bitcmp");
    for (uint64_t& e : r) e = ~e & kept;
    return one(F::fromBits(rc, domain, a[0].dims(), r));
  });
  const auto positions = [](const Array& k, int width, const char* name) {
    std::vector<double> n = F::counts(k, name);
    for (double b : n) {
      if (!(b >= 1) || b != std::floor(b)) F::fail(name, "badBit", "the bit number must be a positive integer");
      if (b > width) F::fail(name, "badInput", "the bit number is out of range");
    }
    return n;
  };
  def("bitget", [positions](In&, Values& a, int) {
    nargs(a, 2, 3);
    F::checkClass(a[0], "bitget", false);
    const ClassId domain = F::domainOf(a[0], a, 2, "bitget");
    const std::vector<double> K = positions(a[1], F::width(domain), "bitget");
    const std::vector<uint64_t> A = F::bits(a[0], domain, "bitget");
    Dims d;
    std::vector<uint64_t> r = broadcast<uint64_t>(A, a[0].dims(), K, a[1].dims(), d, "bitget",
                                                  [](uint64_t x, double k) { return x >> (int(k) - 1) & 1; });
    return one(F::fromBits(a[0].classId(), domain, d, r));
  });
  // bitset(A, k, v, type): v and type are optional.
  def("bitset", [positions](In&, Values& a, int) {
    nargs(a, 2, 4);
    F::checkClass(a[0], "bitset", false);
    Array v = Array::scalar(1);
    if (a.size() > 2 && !isText(a[2])) {
      v = a[2];
      a.erase(a.begin() + 2);
      if (v.isComplex() || !(v.is(ClassId::Double) || v.is(ClassId::Logical) || isIntegerClass(v.classId())))
        F::fail("bitset", "badInput", "the bit values must be real");
    }
    nargs(a, 2, 3);
    const ClassId domain = F::domainOf(a[0], a, 2, "bitset");
    const std::vector<double> K = positions(a[1], F::width(domain), "bitset"), V = v.convertedTo<double>();
    if (std::any_of(V.begin(), V.end(), [](double x) { return std::isnan(x); }))
      F::fail("bitset", "badInput", "the bit values must not be NaN");
    const std::vector<uint64_t> A = F::bits(a[0], domain, "bitset");
    // The sign of a position is that of its bit value.
    Dims dk, d;
    std::vector<double> P = broadcast<double>(K, a[1].dims(), V, v.dims(), dk, "bitset",
                                              [](double k, double x) { return x != 0 ? k : -k; });
    std::vector<uint64_t> r = broadcast<uint64_t>(A, a[0].dims(), P, dk, d, "bitset", [](uint64_t x, double p) {
      const uint64_t bit = uint64_t(1) << (int(std::abs(p)) - 1);
      return p > 0 ? x | bit : x & ~bit;
    });
    return one(F::fromBits(a[0].classId(), domain, d, r));
  });

  // The bytes of a vector as numbers of another class.
  def("typecast", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    const Array& x = a[0];
    std::string type = text(a[1], "Class name");
    bool complex = false;
    const size_t at = type.find(" complex");
    if (Config::complex && (type == "single complex" || type == "double complex")) {
      complex = true;
      type.resize(at);
    }
    ClassId c;
    if (!classFromName(type, c) || !(isNumericClass(c) || c == ClassId::Char || c == ClassId::Logical))
      F::fail("typecast", "badClass", "unknown class '" + type + "'");
    if (!isArithmeticClass(x.classId()) || x.isSparse())
      F::fail("typecast", "badInput", "the input must be a full numeric, char or logical vector");
    if (!x.isEmpty() && !x.isVector()) F::fail("typecast", "badInput", "the input must be a vector");
    const std::vector<unsigned char> b = F::bytes(x, "typecast");
    const size_t size = F::sizeOf(c) * (complex ? 2 : 1);
    if (b.size() % size != 0)
      F::fail("typecast", "badSize", "the input does not have the bytes of a whole number of elements");
    const Eigen::Index n = Eigen::Index(b.size() / size);
    if (c == ClassId::Logical && std::any_of(b.begin(), b.end(), [](unsigned char e) { return e > 1; }))
      F::fail("typecast", "badInput", "a byte is not the value of a logical");
    Dims d = x.ndims() == 2 && x.cols() == 1 && x.rows() != 1 ? Dims{n, 1} : Dims{1, n};
    if (x.isEmpty()) d = x.dims();
    Array r = F::fromBytes(c, complex, d, b);
    if (complex) r.narrowComplex();
    return one(r);
  });
  def("swapbytes", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    if (!isNumericClass(x.classId()) || x.isSparse() || x.isComplex())
      F::fail("swapbytes", "badInput", "the input must be a full real numeric array");
    std::vector<unsigned char> b = F::bytes(x, "swapbytes");
    const auto size = std::ptrdiff_t(F::sizeOf(x.classId()));
    for (auto e = b.begin(); e != b.end(); e += size) std::reverse(e, e + size);
    return one(F::fromBytes(x.classId(), false, x.dims(), b));
  });
  // One row of digits for each number, the highest digit first.
  def("num2hex", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    const Array& x = a[0];
    if (!isArithmeticClass(x.classId()) || x.isComplex() || x.isSparse())
      F::fail("num2hex", "badInput", "the input must be a full real array");
    const bool cell = a.size() > 1;
    if (cell && (!isText(a[1]) || lower(a[1].text()) != "cell"))
      F::fail("num2hex", "badOption", "the only option is 'cell'");
    std::vector<unsigned char> b = F::bytes(x, "num2hex");
    const size_t size = F::sizeOf(x.classId()), n = b.size() / size;
    std::vector<std::string> rows(n);
    for (size_t k = 0; k < n; ++k)
      for (size_t j = 0; j < size; ++j) {
        const unsigned char e = b[k * size + (F::bigEndian() ? j : size - 1 - j)];
        rows[k] += "0123456789abcdef"[e >> 4];
        rows[k] += "0123456789abcdef"[e & 15];
      }
    if constexpr (Config::containers)
      if (cell) return one(cellOfStrings(rows, x.isVector() ? x.dims() : Dims{Eigen::Index(n), 1}));
    std::vector<char16_t> v(n * 2 * size);
    for (size_t k = 0; k < n; ++k)
      for (size_t j = 0; j < 2 * size; ++j) v[k + j * n] = char16_t(rows[k][j]);
    return one(Array::make(ClassId::Char, {Eigen::Index(n), Eigen::Index(2 * size)}, std::move(v)));
  });
  // Missing digits at the end of a row are zeros.
  def("hex2num", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    ClassId c = ClassId::Double;
    if (a.size() > 1) {
      const std::string type = text(a[1], "Class name");
      if (!classFromName(type, c) || !(isNumericClass(c) || c == ClassId::Char || c == ClassId::Logical))
        F::fail("hex2num", "badClass", "unknown class '" + type + "'");
    }
    std::vector<std::string> rows;
    if (a[0].is(ClassId::Char) && a[0].ndims() == 2) {
      const auto& v = a[0].data<char16_t>();
      const size_t n = size_t(a[0].rows());
      rows.resize(n);
      for (size_t k = 0; k < v.size(); ++k) rows[k % n] += v[k] < 128 ? char(v[k]) : '?';
    } else if (a[0].is(ClassId::Cell) || a[0].is(ClassId::String)) {
      rows = cellStrings(a[0], "Element");
    } else {
      F::fail("hex2num", "badInput", "the input must be a char matrix or a cell array of character vectors");
    }
    const size_t size = F::sizeOf(c);
    std::vector<unsigned char> b;
    for (std::string s : rows) {
      while (!s.empty() && s.back() == ' ') s.pop_back();
      if (s.size() > 2 * size)
        F::fail("hex2num", "badInput", "a row can have at most " + std::to_string(2 * size) + " digits");
      s.resize(2 * size, '0');
      std::vector<unsigned char> e(size);
      for (size_t j = 0; j < s.size(); ++j) {
        const int h = std::tolower(static_cast<unsigned char>(s[j]));
        if (!std::isxdigit(h)) F::fail("hex2num", "badInput", "the input has a character that is not a digit");
        auto& t = e[F::bigEndian() ? j / 2 : size - 1 - j / 2];
        t = static_cast<unsigned char>(t * 16 + (h <= '9' ? h - '0' : h - 'a' + 10));
      }
      b.insert(b.end(), e.begin(), e.end());
    }
    const Dims d = a[0].is(ClassId::Char) ? Dims{Eigen::Index(rows.size()), 1} : a[0].dims();
    return one(F::fromBytes(c, false, d, b));
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryBits_H
