// EigenKleid: builtins for text values: number bases, encodings, comparison, search, splitting, joining and sscanf.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryStrings_H
#define EigenKleid_LibraryStrings_H

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace EigenKleid {
namespace internal {

inline bool isBlankChar(char16_t c) { return c == u' ' || (c >= 9 && c <= 13); }

// Lower and upper case of ASCII, Latin, Greek and Cyrillic letters.
inline char16_t lowerChar(char16_t c) {
  if (c < 0x80) return c >= u'A' && c <= u'Z' ? char16_t(c + 32) : c;
  if ((c >= 0xc0 && c <= 0xde && c != 0xd7) || (c >= 0x391 && c <= 0x3a9) || (c >= 0x410 && c <= 0x42f))
    return char16_t(c + 32);
  if (c >= 0x400 && c <= 0x40f) return char16_t(c + 80);
  if ((c >= 0x100 && c <= 0x137 && c != 0x130) || (c >= 0x14a && c <= 0x177)) return char16_t(c | 1);
  if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17e)) return char16_t(c + (c & 1));
  return c == 0x178 ? char16_t(0xff) : c;
}
inline char16_t upperChar(char16_t c) {
  if (c < 0x80) return c >= u'a' && c <= u'z' ? char16_t(c - 32) : c;
  if ((c >= 0xe0 && c <= 0xfe && c != 0xf7) || (c >= 0x3b1 && c <= 0x3c9 && c != 0x3c2) || (c >= 0x430 && c <= 0x44f))
    return char16_t(c - 32);
  if (c >= 0x450 && c <= 0x45f) return char16_t(c - 80);
  if ((c >= 0x100 && c <= 0x137 && c != 0x131) || (c >= 0x14a && c <= 0x177)) return char16_t(c & ~1);
  if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17e)) return char16_t(c - !(c & 1));
  return c == 0xff ? char16_t(0x178) : c;
}

// ---- number bases ----

// A finite number as sign, integer m * 2^e and fraction.
struct BaseNumber {
  bool negative = false;
  uint64_t m = 0;
  int e = 0;
  double part = 0;

  static BaseNumber of(double x) {
    BaseNumber r;
    r.negative = x < 0;
    const double a = std::abs(x), w = std::floor(a);
    r.part = a - w;
    if (w < 18446744073709551616.0) {
      r.m = uint64_t(w);
    } else {
      r.m = uint64_t(std::ldexp(std::frexp(w, &r.e), 53));
      r.e -= 53;
    }
    return r;
  }

  // Digits of the integer in a base, the last one first; zero has one digit.
  std::vector<int> digits(int base) const {
    std::vector<int> d;
    for (uint64_t v = m; v || d.empty(); v /= uint64_t(base)) d.push_back(int(v % uint64_t(base)));
    for (int k = 0; k < e; ++k) {
      int carry = 0;
      for (int& x : d) {
        x = 2 * x + carry;
        carry = x / base;
        x %= base;
      }
      if (carry) d.push_back(carry);
    }
    return d;
  }
};

// ---- encodings ----

// Code points and bytes of the encodings that native2unicode and unicode2native know.
class TextEncoding {
 public:
  // False for an unknown name; no name is UTF-8.
  bool find(const std::string& name) {
    std::string n;
    for (char c : name)
      if (std::isalnum(static_cast<unsigned char>(c))) n += char(std::tolower(static_cast<unsigned char>(c)));
    static const std::map<std::string, Kind> kinds = {
        {"", Kind::Utf8},           {"utf8", Kind::Utf8},        {"usascii", Kind::Ascii},
        {"ascii", Kind::Ascii},     {"iso88591", Kind::Latin1},  {"latin1", Kind::Latin1},
        {"iso88595", Kind::Latin5}, {"iso885915", Kind::Latin9}, {"windows1252", Kind::Cp1252},
        {"cp1252", Kind::Cp1252},   {"utf16", Kind::Utf16be},    {"utf16be", Kind::Utf16be},
        {"utf16le", Kind::Utf16le}, {"utf32", Kind::Utf32be},    {"utf32be", Kind::Utf32be},
        {"utf32le", Kind::Utf32le}};
    const auto it = kinds.find(n);
    if (it == kinds.end()) return false;
    m_kind = it->second;
    return true;
  }

  std::string encode(const std::u16string& s) const {
    std::string utf8 = utf16To8(s.data(), s.size());
    if (m_kind == Kind::Utf8) return utf8;
    std::string out;
    const auto put = [&](uint32_t x, int bytes, bool little) {
      for (int k = 0; k < bytes; ++k) out += char(x >> (8 * (little ? k : bytes - 1 - k)));
    };
    for (size_t k = 0; k < s.size(); ++k) {
      if (m_kind == Kind::Utf16be || m_kind == Kind::Utf16le) {
        put(s[k], 2, m_kind == Kind::Utf16le);
        continue;
      }
      uint32_t c = s[k];
      if (c >= 0xd800 && c < 0xdc00 && k + 1 < s.size()) c = 0x10000 + ((c - 0xd800) << 10) + (s[++k] - 0xdc00u);
      if (m_kind == Kind::Utf32be || m_kind == Kind::Utf32le) {
        put(c, 4, m_kind == Kind::Utf32le);
        continue;
      }
      int byte = '?';
      for (int b = 0; b < 256; ++b)
        if (codeOf(b) == c && (b != 0 || c == 0)) byte = b;
      out += char(byte);
    }
    return out;
  }

  std::u16string decode(const std::string& s) const {
    if (m_kind == Kind::Utf8) return utf8To16(s);
    std::u16string out;
    const bool wide = m_kind == Kind::Utf32be || m_kind == Kind::Utf32le;
    const bool little = m_kind == Kind::Utf16le || m_kind == Kind::Utf32le;
    const size_t bytes = wide ? 4 : m_kind == Kind::Utf16be || little ? 2 : 1;
    for (size_t k = 0; k + bytes <= s.size(); k += bytes) {
      uint32_t c = 0;
      for (size_t j = 0; j < bytes; ++j) c = (c << 8) | static_cast<unsigned char>(s[k + (little ? bytes - 1 - j : j)]);
      if (bytes == 1) c = codeOf(int(c)) || c == 0 ? codeOf(int(c)) : 0xfffd;
      if (c >= 0x10000) {
        out += char16_t(0xd800 + ((c - 0x10000) >> 10));
        c = 0xdc00 + ((c - 0x10000) & 0x3ff);
      }
      out += char16_t(c);
    }
    return out;
  }

 private:
  enum class Kind { Utf8, Ascii, Latin1, Latin5, Latin9, Cp1252, Utf16be, Utf16le, Utf32be, Utf32le };

  // The code point of a byte in an encoding with one byte per character, or 0.
  uint32_t codeOf(int b) const {
    static constexpr uint16_t cp1252[] = {0x20ac, 0,      0x201a, 0x192,  0x201e, 0x2026, 0x2020, 0x2021,
                                          0x2c6,  0x2030, 0x160,  0x2039, 0x152,  0,      0x17d,  0,
                                          0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                          0x2dc,  0x2122, 0x161,  0x203a, 0x153,  0,      0x17e,  0x178};
    const uint32_t c = uint32_t(b);
    if (c < 0x80) return c;
    switch (m_kind) {
      case Kind::Ascii:
        return 0;
      case Kind::Cp1252:
        return c < 0xa0 ? cp1252[c - 0x80] : c;
      case Kind::Latin5:
        if (c <= 0xa0 || c == 0xad) return c;
        return c == 0xf0 ? 0x2116 : c == 0xfd ? 0xa7 : c + 0x360;
      case Kind::Latin9: {
        static constexpr uint16_t changed[][2] = {{0xa4, 0x20ac}, {0xa6, 0x160}, {0xa8, 0x161}, {0xb4, 0x17d},
                                                  {0xb8, 0x17e},  {0xbc, 0x152}, {0xbd, 0x153}, {0xbe, 0x178}};
        for (const auto& p : changed)
          if (p[0] == c) return p[1];
        return c;
      }
      default:
        return c;
    }
  }

  Kind m_kind = Kind::Utf8;
};

// ---- sscanf ----

// Reads values from text with a format of conversions such as %d, %5f, %*s and %[a-z].
class TextScanner {
 public:
  struct Item {
    enum class Kind { Blank, Literal, Conversion } kind;
    char c = 0;  // the literal or the conversion
    size_t width = 0;
    bool drop = false, wide = false;
    std::bitset<256> set{};
  };
  // One converted value: a number, or a text.
  struct Value {
    bool isText;
    double x;
    std::string s;
  };

  // False when the format has a conversion that is not known.
  bool parse(const std::string& f) {
    for (size_t k = 0; k < f.size(); ++k) {
      Item it{Item::Kind::Literal, f[k]};
      if (blank(f[k])) {
        it.kind = Item::Kind::Blank;
      } else if (f[k] == '%' && k + 1 < f.size() && f[k + 1] == '%') {
        ++k;
      } else if (f[k] == '%') {
        it.kind = Item::Kind::Conversion;
        ++k;
        if (k < f.size() && f[k] == '*') {
          it.drop = true;
          ++k;
        }
        while (k < f.size() && digit(f[k])) it.width = it.width * 10 + size_t(f[k++] - '0');
        for (; k < f.size() && (f[k] == 'l' || f[k] == 'h' || f[k] == 'L'); ++k) it.wide = f[k] == 'l';
        if (k >= f.size() || !std::strchr("diuoxXfegEGsc[", f[k])) return false;
        it.c = f[k];
        if (it.c == '[' && !parseSet(f, k, it.set)) return false;
      }
      m_items.push_back(it);
    }
    return true;
  }

  // Applies the format again and again until the text or the limit on the number of elements ends.
  void scan(const std::string& s, double limit, bool once) {
    m_text = &s;
    double n = 0;
    while (n < limit) {
      pollInterrupt();
      const size_t start = m_pos;
      bool converted = false;
      for (const Item& it : m_items) {
        if (it.kind == Item::Kind::Conversion) {
          if (!(n < limit)) return;
          if (it.c != 'c' && it.c != '[') skip();
          if (m_pos >= s.size()) return;
          Value v{false, 0, ""};
          if (!convert(it, v)) {
            m_failed = true;
            return;
          }
          converted = true;
          if (it.drop) continue;
          n += v.isText ? double(v.s.size()) : 1;
          m_values.push_back(std::move(v));
        } else if (it.kind == Item::Kind::Blank) {
          skip();
        } else {
          skip();
          if (m_pos >= s.size()) return;
          if (s[m_pos] != it.c) {
            m_failed = true;
            return;
          }
          ++m_pos;
        }
      }
      if (once || !converted || m_pos == start) return;
      // Blanks before the end of the text are values only for a format that starts with characters.
      const Item& first = m_items.front();
      if (first.kind == Item::Kind::Conversion && (first.c == 'c' || first.c == '[')) continue;
      const size_t p = m_pos;
      skip();
      if (m_pos >= s.size()) return;
      m_pos = p;
    }
  }

  const std::vector<Value>& values() const { return m_values; }
  bool failed() const { return m_failed; }
  size_t position() const { return m_pos; }
  size_t conversions() const {
    return size_t(std::count_if(m_items.begin(), m_items.end(),
                                [](const Item& i) { return i.kind == Item::Kind::Conversion && !i.drop; }));
  }

  // The characters between brackets; f[k] is the first bracket, and becomes the last one.
  static bool parseSet(const std::string& f, size_t& k, std::bitset<256>& set) {
    size_t p = k + 1;
    const bool negate = p < f.size() && f[p] == '^';
    p += negate;
    const size_t first = p;
    for (; p < f.size() && (f[p] != ']' || p == first); ++p) {
      const auto lo = static_cast<unsigned char>(f[p]);
      if (p + 2 < f.size() && f[p + 1] == '-' && f[p + 2] != ']') {
        for (int c = lo; c <= static_cast<unsigned char>(f[p + 2]); ++c) set.set(size_t(c));
        p += 2;
      } else {
        set.set(lo);
      }
    }
    if (p >= f.size()) return false;
    if (negate) set.flip();
    k = p;
    return true;
  }

 private:
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static bool blank(char c) { return c == ' ' || (c >= 9 && c <= 13); }
  void skip() {
    while (m_pos < m_text->size() && blank((*m_text)[m_pos])) ++m_pos;
  }

  bool convert(const Item& it, Value& v) {
    const std::string& s = *m_text;
    const size_t most = it.width ? std::min(s.size(), m_pos + it.width) : s.size();
    if (it.c == 's' || it.c == 'c' || it.c == '[') {
      const size_t start = m_pos, end = it.c == 'c' && !it.width ? m_pos + 1 : most;
      while (m_pos < end &&
             (it.c == 'c' || (it.c == 's' ? !blank(s[m_pos]) : it.set[static_cast<unsigned char>(s[m_pos])])))
        ++m_pos;
      v.isText = true;
      v.s = s.substr(start, m_pos - start);
      return m_pos > start;
    }
    return std::strchr("fegEG", it.c) ? real(most, v.x) : integer(it, most, v.x);
  }

  bool word(size_t p, size_t end, const char* w) const {
    for (; *w; ++w, ++p)
      if (p >= end || std::tolower(static_cast<unsigned char>((*m_text)[p])) != *w) return false;
    return true;
  }

  bool real(size_t end, double& x) {
    const std::string& s = *m_text;
    size_t p = m_pos;
    const bool negative = p < end && s[p] == '-';
    if (p < end && (s[p] == '-' || s[p] == '+')) ++p;
    if (word(p, end, "inf") || word(p, end, "nan")) {
      const bool inf = word(p, end, "inf");
      x = inf ? std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
      if (negative) x = -x;
      m_pos = p + 3;
      return true;
    }
    size_t digits = 0;
    for (; p < end && digit(s[p]); ++p) ++digits;
    if (p < end && s[p] == '.')
      for (++p; p < end && digit(s[p]); ++p) ++digits;
    if (!digits) return false;
    if (p < end && (s[p] == 'e' || s[p] == 'E')) {
      size_t q = p + 1;
      if (q < end && (s[q] == '-' || s[q] == '+')) ++q;
      if (q < end && digit(s[q])) {
        while (q < end && digit(s[q])) ++q;
        p = q;
      }
    }
    x = std::strtod(s.substr(m_pos, p - m_pos).c_str(), nullptr);
    m_pos = p;
    return true;
  }

  // Integers have 32 bits, or 64 bits with the modifier l; a larger number gives the limit.
  bool integer(const Item& it, size_t end, double& x) {
    const std::string& s = *m_text;
    size_t p = m_pos;
    const bool negative = p < end && s[p] == '-';
    if (p < end && (s[p] == '-' || s[p] == '+')) ++p;
    uint64_t base = it.c == 'o' ? 8 : it.c == 'x' || it.c == 'X' ? 16 : 10;
    const bool hex = p + 2 < end && s[p] == '0' && (s[p + 1] == 'x' || s[p + 1] == 'X') &&
                     std::isxdigit(static_cast<unsigned char>(s[p + 2]));
    if (it.c == 'i') base = hex ? 16 : p < end && s[p] == '0' ? 8 : 10;
    if (base == 16 && hex) p += 2;
    const size_t start = p;
    uint64_t v = 0;
    bool full = false;
    for (; p < end; ++p) {
      const char c = s[p];
      const uint64_t d = digit(c)                                      ? uint64_t(c - '0')
                         : std::isalpha(static_cast<unsigned char>(c)) ? uint64_t((c | 32) - 'a' + 10)
                                                                       : 99;
      if (d >= base) break;
      full = full || v > (std::numeric_limits<uint64_t>::max() - d) / base;
      v = v * base + d;
    }
    if (p == start) return false;
    m_pos = p;
    const bool isSigned = it.c == 'd' || it.c == 'i';
    const uint64_t top = it.wide ? (isSigned ? uint64_t(std::numeric_limits<int64_t>::max()) + negative
                                             : std::numeric_limits<uint64_t>::max())
                                 : (isSigned ? uint64_t(std::numeric_limits<int32_t>::max()) + negative
                                             : uint64_t(std::numeric_limits<uint32_t>::max()));
    if (full || v > top) v = top;
    x = double(v);
    if (negative && v) x = isSigned ? -x : double(top - v) + 1;  // an integer has no negative zero
    return true;
  }

  std::vector<Item> m_items;
  std::vector<Value> m_values;
  const std::string* m_text = nullptr;
  size_t m_pos = 0;
  bool m_failed = false;
};

// Calls scan(text) with the rest of a file, and moves the file to the position that it returns. Without all, the text
// grows until the position is not near its end, so that a few values of a large file are read quickly.
template <typename Scan>
void scanStream(std::FILE* f, bool all, Scan scan) {
  const long start = std::ftell(f);
  std::string s;
  for (size_t chunk = 4096;; chunk *= 2) {
    const size_t before = s.size();
    s.resize(before + chunk);
    const size_t got = std::fread(&s[before], 1, chunk, f);
    s.resize(before + got);
    const bool end = got < chunk;
    if (all && !end) continue;
    const size_t p = scan(static_cast<const std::string&>(s));
    if (!end && p + 512 >= s.size()) continue;
    std::fseek(f, start + long(p), SEEK_SET);
    return;
  }
}

// ---- rational approximation ----

// Continued fraction with the nearest integers, until the error is below tol.
struct Rational {
  std::vector<double> steps;
  double n = 0, d = 1;

  static Rational of(double x, double tol) {
    Rational r;
    if (!std::isfinite(x)) {
      r.n = std::isnan(x) ? x : std::copysign(1.0, x);
      r.d = std::isnan(x) ? 1 : 0;
      r.steps = {x};
      return r;
    }
    double lastN = 1, lastD = 0, step = std::round(x), rest = x - step;
    r.n = step;
    r.steps = {step};
    while (rest != 0 && std::abs(x - r.n / r.d) >= tol && r.steps.size() < 40) {
      const double flip = 1 / rest;
      step = std::round(flip);
      rest = flip - step;
      const double n = r.n * step + lastN, d = r.d * step + lastD;
      if (std::abs(n) > 9007199254740992.0 || std::abs(d) > 9007199254740992.0) break;
      lastN = r.n;
      lastD = r.d;
      r.n = n;
      r.d = d;
      r.steps.push_back(step);
    }
    if (r.d < 0) {
      r.n = -r.n;
      r.d = -r.d;
    }
    return r;
  }

  static std::string text(double x) {
    if (!std::isfinite(x)) return std::isnan(x) ? "NaN" : x > 0 ? "Inf" : "-Inf";
    char buf[400];
    std::snprintf(buf, sizeof buf, "%.0f", x == 0 ? 0.0 : x);
    return buf;
  }
  // Such as '3 + 1/(7 + 1/16)'.
  std::string expansion() const {
    std::string s = text(steps.back());
    if (steps.size() > 1 && steps.back() < 0) s = "(" + s + ")";
    for (size_t k = steps.size() - 1; k-- > 0;) {
      s = text(steps[k]) + " + 1/" + s;
      if (k) s = "(" + s + ")";
    }
    return s;
  }
};

template <typename Config>
void Lib<Config>::registerStrings(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  static const auto charText = [](const std::u16string& s, bool column = false) {
    const Eigen::Index n = Eigen::Index(s.size());
    return Array::make(ClassId::Char, column ? Dims{n, 1} : Dims{n ? 1 : 0, n},
                       std::vector<char16_t>(s.begin(), s.end()));
  };
  // The characters of a char array in column order, or of a string scalar.
  static const auto charsOf = [](const Array& a) {
    if (a.is(ClassId::String)) return utf8To16(a.data<std::string>().at(0));
    const auto& d = a.data<char16_t>();
    return std::u16string(d.begin(), d.end());
  };
  static const auto isColumn = [](const Array& a) {
    return a.is(ClassId::Char) && a.ndims() == 2 && a.cols() == 1 && a.rows() > 1;
  };
  static const auto toText = [](const std::u16string& s) { return utf16To8(s.data(), s.size()); };

  // ---- number bases ----

  // The finite real numbers of an array or of a cell array of numbers.
  using Numbers = std::vector<BaseNumber>;
  static const std::function<void(const Array&, const std::string&, Numbers&)> numbersOf =
      [](const Array& a, const std::string& who, Numbers& out) {
        if (a.is(ClassId::Cell)) {
          for (const Array& e : a.data<Array>()) numbersOf(e, who, out);
          return;
        }
        if (!isArithmeticClass(a.classId()) || a.isComplex() || (a.is(ClassId::Char) && who == "dec2base"))
          raise(who + ": the input must be real numbers", "EigenKleid:" + who + ":invalidInput");
        if (a.is(ClassId::Int64) || a.is(ClassId::UInt64)) {
          for (Eigen::Index k = 0; k < a.numel(); ++k) {
            BaseNumber b;
            const int64_t v = a.is(ClassId::Int64) ? a.data<int64_t>()[size_t(k)] : 0;
            b.negative = v < 0;
            b.m = a.is(ClassId::UInt64) ? a.data<uint64_t>()[size_t(k)] : v < 0 ? 0 - uint64_t(v) : uint64_t(v);
            out.push_back(b);
          }
          return;
        }
        for (double x : a.convertedTo<double>()) {
          if (!std::isfinite(x)) raise(who + ": the numbers must be finite", "EigenKleid:" + who + ":invalidInput");
          out.push_back(BaseNumber::of(x));
        }
      };
  static const auto wholeOption = [](const Values& a, size_t k, const std::string& who) -> size_t {
    if (a.size() <= k) return 0;
    if (a[k].numel() != 1 || !isNumericClass(a[k].classId()) || a[k].isComplex() || !(num(a[k]) >= 0) ||
        num(a[k]) != std::floor(num(a[k])) || num(a[k]) > 1e6)
      raise(who + ": the length must be a non-negative integer", "EigenKleid:" + who + ":invalidLength");
    return size_t(num(a[k]));
  };
  // Negative numbers are two's complements with 8, 16, 32 or 64 bits, the least length that holds all numbers.
  auto twoBase = [&](const char* name, int base, size_t bitsPerDigit) {
    def(name, [name, base, bitsPerDigit](In&, Values& a, int) {
      nargs(a, 1, 2);
      Numbers v;
      numbersOf(a[0], name, v);
      const size_t len = wholeOption(a, 1, name);
      size_t bits = 0;
      for (const BaseNumber& b : v)
        if (b.negative && b.m > 0) bits = 8;
      if (bits)
        for (const BaseNumber& b : v)
          while (b.e || b.m > (uint64_t(1) << (bits - 1)) - !b.negative) {
            if (bits == 64)
              raise(std::string(name) + ": the numbers need more than 64 bits", "EigenKleid:invalidInput");
            bits *= 2;
          }
      std::vector<std::string> rows;
      size_t w = len;
      for (BaseNumber b : v) {
        const bool negative = b.negative && b.m > 0;
        if (negative) b.m = (0 - b.m) & (~uint64_t(0) >> (64 - bits));
        std::string s;
        for (int d : b.digits(base)) s.insert(s.begin(), "0123456789ABCDEF"[d]);
        if (bits) s.insert(0, bits / bitsPerDigit - s.size(), '0');
        if (negative && s.size() < len) s.insert(0, len - s.size(), base == 2 ? '1' : 'F');
        w = std::max(w, s.size());
        rows.push_back(s);
      }
      for (auto& s : rows) s.insert(0, w - s.size(), '0');
      return one(charRows(rows));
    });
  };
  twoBase("dec2bin", 2, 1);
  twoBase("dec2hex", 16, 4);

  // The symbols of a base: a number from 2 to 36, or a text with one character per digit.
  static const auto symbolsOf = [](const Array& b, const std::string& who) {
    if (isText(b)) {
      const std::u16string s = utf8To16(b.text());
      if (s.size() < 2) raise(who + ": at least two symbols are needed", "EigenKleid:" + who + ":badBase");
      for (size_t k = 0; k < s.size(); ++k) {
        if (isBlankChar(s[k])) raise(who + ": blanks are not valid symbols", "EigenKleid:" + who + ":badBase");
        if (s.find(s[k], k + 1) != std::u16string::npos)
          raise(who + ": the symbols must be different", "EigenKleid:" + who + ":badBase");
      }
      return s;
    }
    if (b.numel() != 1 || !isNumericClass(b.classId()) || b.isComplex() || num(b) != std::floor(num(b)) ||
        !(num(b) >= 2 && num(b) <= 36))
      raise(who + ": the base must be an integer from 2 to 36", "EigenKleid:" + who + ":badBase");
    return std::u16string(u"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ", size_t(num(b)));
  };
  // dec2base(d, base, length, decimals); a negative number is the complement in the digits of the result.
  def("dec2base", [](In&, Values& a, int) {
    nargs(a, 2, 4);
    Numbers v;
    numbersOf(a[0], "dec2base", v);
    const std::u16string symbols = symbolsOf(a[1], "dec2base");
    const int base = int(symbols.size());
    const size_t decimals = wholeOption(a, 3, "dec2base");
    size_t w = wholeOption(a, 2, "dec2base");
    std::vector<std::vector<int>> d;
    for (const BaseNumber& b : v) {
      std::vector<int> whole = b.digits(base), all(decimals);
      double f = b.part;
      for (size_t k = decimals; k-- > 0;) {
        f *= base;
        all[k] = int(f);
        f -= all[k];
      }
      w = std::max(w, whole.size());
      const double size = std::ldexp(double(b.m), b.e) + b.part;
      if (b.negative && size >= 1) w = std::max(w, size_t(std::round(std::log(size) / std::log(base))) + 1);
      all.insert(all.end(), whole.begin(), whole.end());
      d.push_back(std::move(all));
    }
    std::vector<std::u16string> rows;
    for (size_t k = 0; k < d.size(); ++k) {
      d[k].resize(w + decimals, 0);
      if (v[k].negative) {
        int carry = 1;
        for (int& x : d[k]) {
          x = base - 1 - x + carry;
          carry = x == base;
          if (carry) x = 0;
        }
      }
      std::u16string s;
      for (size_t j = d[k].size(); j-- > 0;) {
        s += symbols[size_t(d[k][j])];
        if (decimals && j == decimals) s += u'.';
      }
      rows.push_back(s);
    }
    return one(charRows(rows));
  });
  // The numbers of texts; a text with another symbol gives NaN, and spaces are ignored.
  static const auto baseValues = [](const Array& x, const std::u16string& symbols, bool anyCase, char16_t prefix,
                                    const std::string& who) {
    if (!x.is(ClassId::Char) && !x.is(ClassId::String) && !isCellText(x))
      raise(who + ": the input must be text", "EigenKleid:" + who + ":invalidInput");
    std::vector<double> v;
    if (!(x.is(ClassId::Char) && x.numel() == 0))
      for (const std::string& t : textRows(x)) {
        std::u16string s;
        for (char16_t c : utf8To16(t))
          if (c != u' ') s += anyCase ? upperChar(c) : c;
        if (prefix && s.size() > 2 && s[0] == u'0' && s[1] == prefix) s.erase(0, 2);
        double r = s.empty() ? std::numeric_limits<double>::quiet_NaN() : 0;
        for (char16_t c : s) {
          const size_t d = symbols.find(c);
          r = d == std::u16string::npos ? std::numeric_limits<double>::quiet_NaN()
                                        : r * double(symbols.size()) + double(d);
        }
        v.push_back(r);
      }
    const Eigen::Index n = Eigen::Index(v.size());
    return one(Array::make(ClassId::Double, {n, 1}, std::move(v)));
  };
  def("base2dec", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    return baseValues(a[0], symbolsOf(a[1], "base2dec"), !isText(a[1]), 0, "base2dec");
  });
  def("bin2dec", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return baseValues(a[0], u"01", true, u'B', "bin2dec");
  });
  def("hex2dec", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return baseValues(a[0], u"0123456789ABCDEF", true, u'X', "hex2dec");
  });

  // ---- encodings ----

  static const auto encodingOf = [](const Values& a, const std::string& who) {
    TextEncoding e;
    if (a.size() > 1 && !isText(a[1])) raise(who + ": the encoding must be text", "EigenKleid:" + who + ":badEncoding");
    if (!e.find(a.size() > 1 ? a[1].text() : ""))
      raise(who + ": unknown encoding '" + a[1].text() + "'", "EigenKleid:" + who + ":badEncoding");
    return e;
  };
  def("native2unicode", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    const TextEncoding e = encodingOf(a, "native2unicode");
    if (a[0].is(ClassId::Char)) return one(a[0]);
    const bool vector = a[0].ndims() == 2 && (a[0].rows() == 1 || a[0].cols() == 1 || a[0].numel() == 0);
    if (!isNumericClass(a[0].classId()) || a[0].isComplex() || !vector)
      raise("native2unicode: the bytes must be a numeric vector", "EigenKleid:native2unicode:badInput");
    std::string bytes;
    for (double x : a[0].convertedTo<double>()) bytes += char(uint8_t(std::min(std::max(0.0, std::round(x)), 255.0)));
    return one(charText(e.decode(bytes), a[0].cols() == 1 && a[0].rows() > 1));
  });
  if constexpr (Config::integers)
    def("unicode2native", [](In&, Values& a, int) {
      nargs(a, 1, 2);
      if (!isText(a[0]) && !isColumn(a[0]))
        raise("unicode2native: the text must be a character vector", "EigenKleid:unicode2native:badInput");
      const std::string s = encodingOf(a, "unicode2native").encode(charsOf(a[0]));
      const Eigen::Index n = Eigen::Index(s.size());
      return one(Array::make(ClassId::UInt8, isColumn(a[0]) ? Dims{n, 1} : Dims{n ? 1 : 0, n},
                             std::vector<uint8_t>(s.begin(), s.end())));
    });

  // ---- parts of texts ----

  // [token, remainder] = strtok(text, delimiters)
  def("strtok", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 2);
    std::u16string delims = u" \t\n\v\f\r";
    if (a.size() > 1 && a[1].numel() > 0) {
      if (!isArithmeticClass(a[1].classId()) && !isText(a[1]))
        raise("strtok: the delimiters must be text", "EigenKleid:strtok:badDelimiter");
      delims = isArithmeticClass(a[1].classId()) ? charsOf(O::convert(a[1], ClassId::Char)) : charsOf(a[1]);
    }
    const auto split = [&](const std::u16string& s, std::u16string& rest) {
      const size_t b = std::min(s.find_first_not_of(delims), s.size());
      const size_t e = std::min(s.find_first_of(delims, b), s.size());
      rest = s.substr(e);
      return s.substr(b, e - b);
    };
    std::u16string rest;
    const Array& x = a[0];
    if (x.is(ClassId::Cell) || x.is(ClassId::String)) {
      if (x.is(ClassId::Cell) && !isCellText(x))
        raise("strtok: the cells must contain texts", "EigenKleid:strtok:badInput");
      std::vector<std::string> t, r;
      for (const std::string& s : cellStrings(x, "Element")) {
        t.push_back(toText(split(utf8To16(s), rest)));
        r.push_back(toText(rest));
      }
      if (x.is(ClassId::Cell)) return {cellOfStrings(t, x.dims()), cellOfStrings(r, x.dims())};
      return {Array::make(ClassId::String, x.dims(), std::move(t)),
              Array::make(ClassId::String, x.dims(), std::move(r))};
    }
    if (!isText(x) && !isColumn(x))
      raise("strtok: the first input must be a character vector or a cell array of texts",
            "EigenKleid:strtok:badInput");
    const std::u16string token = split(charsOf(x), rest);
    if (token.empty() && x.numel() > 0) return {Array::charRow(""), charText(rest)};
    return {charText(token, isColumn(x)), charText(rest, isColumn(x) && !rest.empty())};
  });
  // Removes all occurrences of the patterns, from the left; the first pattern in the list goes first.
  def("erase", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    const Array& x = a[0];
    if (!x.is(ClassId::Char) && !x.is(ClassId::String) && !isCellText(x))
      raise("erase: the first input must be text", "EigenKleid:erase:badInput");
    if (!a[1].is(ClassId::Char) && !a[1].is(ClassId::String) && !isCellText(a[1]))
      raise("erase: the pattern must be text", "EigenKleid:erase:badPattern");
    std::vector<std::u16string> pats;
    for (const std::string& p : textRows(a[1])) pats.push_back(utf8To16(p));
    const auto strip = [&](const std::u16string& s) {
      std::u16string out;
      for (size_t k = 0; k < s.size();) {
        const auto p = std::find_if(pats.begin(), pats.end(),
                                    [&](const auto& t) { return !t.empty() && s.compare(k, t.size(), t) == 0; });
        if (p == pats.end())
          out += s[k++];
        else
          k += p->size();
      }
      return out;
    };
    if (x.is(ClassId::Char) && x.rows() > 1) {
      std::vector<std::u16string> rows = charMatrixRows(x);
      for (auto& r : rows) r = strip(r);
      return one(charRows(rows));
    }
    if (x.is(ClassId::Char)) return one(charText(strip(charsOf(x))));
    std::vector<std::string> v;
    for (const std::string& s : cellStrings(x, "Element")) v.push_back(toText(strip(utf8To16(s))));
    if (x.is(ClassId::Cell)) return one(cellOfStrings(v, x.dims()));
    return one(Array::make(ClassId::String, x.dims(), std::move(v)));
  });

  // Applies f to a text, or to each text of a cell array (also in nested cells) or string array.
  using Mapper = std::function<Array(const Array&)>;
  static const std::function<Array(const Array&, const Mapper&)> mapCells = [](const Array& x, const Mapper& f) {
    if (!x.is(ClassId::Cell)) return f(x);
    std::vector<Array> v;
    for (const Array& e : x.data<Array>()) v.push_back(mapCells(e, f));
    return Array::make(ClassId::Cell, x.dims(), std::move(v));
  };
  auto changeCase = [&](const char* name, char16_t (*f)(char16_t)) {
    def(name, [f](In&, Values& a, int) {
      nargs(a, 1, 1);
      return one(mapCells(a[0], [f](const Array& x) {
        Array r = x;
        if (x.is(ClassId::Char)) {
          for (char16_t& c : r.mutableData<char16_t>()) c = f(c);
        } else if (x.is(ClassId::String)) {
          for (std::string& s : r.mutableData<std::string>()) {
            std::u16string t = utf8To16(s);
            std::transform(t.begin(), t.end(), t.begin(), f);
            s = toText(t);
          }
        }
        return r;
      }));
    });
  };
  changeCase("lower", lowerChar);
  changeCase("upper", upperChar);
  // Removes blanks at the end, and at the start for strtrim; a char matrix loses the columns that are blank in all
  // rows.
  auto trimmer = [&](const char* name, bool front) {
    def(name, [name, front](In&, Values& a, int) {
      nargs(a, 1, 1);
      const auto range = [front](const std::u16string& s) {
        const auto blank = [front](char16_t c) { return isBlankChar(c) || (c == 0 && !front); };
        size_t b = 0, e = s.size();
        while (e > 0 && blank(s[e - 1])) --e;
        while (front && b < e && blank(s[b])) ++b;
        return std::make_pair(b, e);
      };
      return one(mapCells(a[0], [&](const Array& x) {
        if (x.is(ClassId::String)) {
          Array r = x;
          for (std::string& s : r.mutableData<std::string>()) {
            const std::u16string t = utf8To16(s);
            const auto p = range(t);
            s = toText(t.substr(p.first, p.second - p.first));
          }
          return r;
        }
        if (!front && x.is(ClassId::Double) && x.numel() == 0) return x;
        if (!x.is(ClassId::Char) || x.ndims() > 2)
          raise(std::string("Input to ") + name + " must be a string array, character array or cell array of text",
                "EigenKleid:" + std::string(name) + ":invalidInputType");
        std::vector<std::u16string> rows = x.rows() == 1 ? std::vector<std::u16string>{charsOf(x)} : charMatrixRows(x);
        size_t b = std::u16string::npos, e = 0;
        for (const auto& r : rows) {
          const auto p = range(r);
          if (p.first == p.second) continue;
          b = std::min(b, p.first);
          e = std::max(e, p.second);
        }
        if (e == 0) return charText(u"");
        for (auto& r : rows) r = r.substr(b, e - b);
        return charRows(rows);
      }));
    });
  };
  trimmer("strtrim", true);
  trimmer("deblank", false);

  // ---- comparison ----

  auto compare = [&](const char* name, bool ci, bool n) {
    def(name, [ci, n](In&, Values& a, int) {
      nargs(a, n ? 3 : 2, n ? 3 : 2);
      if (n && (a[2].numel() != 1 || !isArithmeticClass(a[2].classId()) || !(num(a[2]) >= 0)))
        raise("N must be a non-negative integer scalar", "EigenKleid:strncmp:invalidN");
      const size_t len = n ? size_t(count(a[2])) : 0;
      const auto sameChars = [&](const char16_t* s, size_t ns, const char16_t* t, size_t nt) {
        if (n && (ns < len || nt < len) && ns != nt) return false;
        if (!n && ns != nt) return false;
        for (size_t k = 0; k < (n ? std::min(ns, len) : ns); ++k)
          if (ci ? lowerChar(s[k]) != lowerChar(t[k]) : s[k] != t[k]) return false;
        return true;
      };
      const auto isChars = [](const Array& x) {
        return x.is(ClassId::Char) || (x.is(ClassId::String) && x.numel() == 1);
      };
      // Elements of cells and strings with no characters are equal, but two char arrays need the same size.
      const auto eq = [&](const Array& x, const Array& y, bool element) {
        if (!isChars(x) || !isChars(y)) return false;
        const bool chars = x.is(ClassId::Char) && y.is(ClassId::Char);
        if (chars) {
          const bool sized = (n && x.rows() == y.rows()) || x.dims() == y.dims();
          if (!sized && !(element && x.numel() == 0 && y.numel() == 0)) return false;
          const auto &s = x.data<char16_t>(), &t = y.data<char16_t>();
          return sameChars(s.data(), s.size(), t.data(), t.size());
        }
        const std::u16string s = charsOf(x), t = charsOf(y);
        return sameChars(s.data(), s.size(), t.data(), t.size());
      };
      auto elems = [](const Array& x, std::vector<Array>& out) -> bool {
        if (x.is(ClassId::Cell)) {
          out = x.data<Array>();
          return true;
        }
        if (x.is(ClassId::String) && x.numel() != 1) {
          for (const auto& s : x.data<std::string>()) out.push_back(Array::string(s));
          return true;
        }
        return false;
      };
      std::vector<Array> ea, eb;
      const bool ca = elems(a[0], ea), cb = elems(a[1], eb);
      if (!ca && !cb) return one(boolean(eq(a[0], a[1], false)));
      std::vector<uint8_t> r;
      if (ca && cb) {
        if (a[0].numel() == 1 || a[1].numel() == 1) {
          const auto& many = a[0].numel() == 1 ? eb : ea;
          const Array& single = a[0].numel() == 1 ? ea[0] : eb[0];
          for (const Array& e : many) r.push_back(eq(e, single, true));
          return one(Array::make(ClassId::Logical, a[0].numel() == 1 ? a[1].dims() : a[0].dims(), std::move(r)));
        }
        if (a[0].dims() != a[1].dims())
          raise("Inputs must be the same size or either one can be a scalar", "EigenKleid:strcmp:InputsSizeMismatch");
        for (size_t k = 0; k < ea.size(); ++k) r.push_back(eq(ea[k], eb[k], true));
        return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
      }
      const auto& many = ca ? ea : eb;
      const Array& single = ca ? a[1] : a[0];
      const Dims d = ca ? a[0].dims() : a[1].dims();
      if (single.is(ClassId::Char) && single.rows() > 1 && single.ndims() == 2) {
        // The rows of a char matrix are compared with one cell or with as many cells.
        const std::vector<std::u16string> rows = charMatrixRows(single);
        if (many.size() != 1 && many.size() != rows.size()) return one(boolean(false));
        for (size_t k = 0; k < rows.size(); ++k)
          r.push_back(eq(many[many.size() == 1 ? 0 : k], charText(rows[k]), true));
        return one(
            Array::make(ClassId::Logical, many.size() == 1 ? Dims{Eigen::Index(rows.size()), 1} : d, std::move(r)));
      }
      for (const Array& e : many) r.push_back(eq(e, single, true));
      return one(Array::make(ClassId::Logical, d, std::move(r)));
    });
  };
  compare("strcmp", false, false);
  compare("strcmpi", true, false);
  compare("strncmp", false, true);
  compare("strncmpi", true, true);

  // ---- joining and splitting ----

  // Char inputs lose their blanks at the end, also beside string arrays.
  def("strcat", [](In&, Values& a, int) {
    bool anyCell = false, anyString = false;
    for (Array& x : a) {
      if (isNumericClass(x.classId())) x = O::convert(x, ClassId::Char);
      anyCell = anyCell || x.is(ClassId::Cell);
      anyString = anyString || x.is(ClassId::String);
    }
    Dims d{1, 1};
    bool sized = false;
    std::vector<std::vector<std::u16string>> parts;
    for (const Array& x : a) {
      std::vector<std::u16string> p;
      Dims dx{1, 1};
      if (x.is(ClassId::Char) && x.rows() > 1 && x.ndims() == 2) {
        p = charMatrixRows(x);
        dx = {x.rows(), 1};
      } else if (x.is(ClassId::Cell)) {
        for (const Array& e : x.data<Array>())
          p.push_back(isArithmeticClass(e.classId()) && !e.is(ClassId::Char) ? charsOf(O::convert(e, ClassId::Char))
                                                                             : utf8To16(text(e, "Element")));
        dx = x.dims();
      } else {
        for (const std::string& s : cellStrings(x, "Input")) p.push_back(utf8To16(s));
        dx = x.is(ClassId::String) ? x.dims() : dx;
      }
      if (x.is(ClassId::Char))
        for (auto& s : p)
          while (!s.empty() && (isBlankChar(s.back()) || s.back() == 0)) s.pop_back();
      if (p.size() != 1) {
        if (sized && d != dx) raise("strcat: the inputs must have the same size", "EigenKleid:strcat:InvalidInputSize");
        d = dx;
        sized = true;
      }
      parts.push_back(std::move(p));
    }
    std::vector<std::u16string> rows(size_t(numelOf(d)));
    for (const auto& p : parts)
      for (size_t k = 0; k < rows.size(); ++k) rows[k] += p[p.size() == 1 ? 0 : k];
    if (!anyCell && !anyString) return one(rows.size() == 1 ? charText(rows[0]) : charRows(rows));
    std::vector<std::string> out;
    for (const auto& s : rows) out.push_back(toText(s));
    if (anyString) return one(Array::make(ClassId::String, d, std::move(out)));
    return one(cellOfStrings(out, d));
  });
  // The delimiters in a cell array are used as they are, one between each pair of texts.
  def("strjoin", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    if (!isCellText(a[0]) && !a[0].is(ClassId::String))
      raise("strjoin: the first input must be a cell array of texts", "EigenKleid:strjoin:badInput");
    const std::vector<std::string> parts = cellStrings(a[0], "Element");
    std::vector<std::string> d{" "};
    if (a.size() > 1 && isCellText(a[1]))
      d = cellStrings(a[1], "Delimiter");
    else if (a.size() > 1)
      d = {escapes(text(a[1], "Delimiter"))};
    if (d.size() != 1 && d.size() + 1 != parts.size() && !(d.empty() && parts.empty()))
      raise("strjoin: one delimiter is needed between each pair of texts", "EigenKleid:strjoin:badDelimiter");
    std::string s;
    for (size_t k = 0; k < parts.size(); ++k) {
      s += (k ? d[d.size() == 1 ? 0 : k - 1] : "") + parts[k];
      checkText(s.size());
    }
    return one(a[0].is(ClassId::String) ? Array::string(s) : Array::chars(s));
  });
  // [parts, matches] = strsplit(text, delimiters, collapse, name, value, ...). A string gives strings.
  def("strsplit", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 7);
    if (!isText(a[0])) raise("strsplit: the first input must be a character vector", "EigenKleid:strsplit:badInput");
    const auto row = [strings = a[0].is(ClassId::String)](std::vector<std::string> v) {
      const Dims d{1, Eigen::Index(v.size())};
      return strings ? Array::make(ClassId::String, d, std::move(v)) : cellOfStrings(v, d);
    };
    bool collapse = true, regular = false;
    for (size_t k = 1; k < std::min<size_t>(a.size(), 3); ++k)
      if (a[k].numel() == 1 && (a[k].is(ClassId::Logical) || isNumericClass(a[k].classId()))) {
        collapse = O::isTrue(a[k]);
        a.erase(a.begin() + long(k));
        break;
      }
    for (size_t k = a.size() % 2 ? 1 : 2; k + 1 < a.size(); k += 2) {
      const std::string o = lower(text(a[k], "Option"));
      if (o == "collapsedelimiters") {
        if (a[k + 1].numel() != 1)
          raise("strsplit: CollapseDelimiters must be a scalar", "EigenKleid:strsplit:badOption");
        collapse = O::isTrue(a[k + 1]);
      } else if (o == "delimitertype") {
        const std::string t = lower(text(a[k + 1], "Option"));
        regular = !t.empty() && std::string("regularexpression").compare(0, t.size(), t) == 0;
        if (!regular && (t.empty() || std::string("simple").compare(0, t.size(), t) != 0))
          raise("strsplit: the delimiter type must be Simple or RegularExpression", "EigenKleid:strsplit:badOption");
      } else {
        raise("strsplit: unsupported option '" + o + "'", "EigenKleid:strsplit:badOption");
      }
    }
    if (a.size() % 2) a.resize(1);
    std::vector<std::string> delims = a.size() > 1 ? cellStrings(a[1], "Delimiter") : std::vector<std::string>{" "};
    if (delims.empty()) raise("strsplit: a delimiter is needed", "EigenKleid:strsplit:badDelimiter");
    if (a.size() == 1 && regular) delims = {"\\s"};
    if (a.size() == 1 && !regular) delims = {" ", "\f", "\n", "\r", "\t", "\v"};
    if (regular) {
      std::string p;
      for (const std::string& d : delims) p += (p.empty() ? "" : "|") + d;
      Values r = in.callLibrary("regexp",
                                {Array::chars(a[0].text()), Array::chars(collapse ? "(?:" + p + ")+" : p),
                                 Array::chars("split"), Array::chars("match")},
                                2);
      for (Array& e : r) e = row(cellStrings(e, "Part"));
      return r;
    }
    const std::string s = a[0].text();
    for (auto& d : delims) d = escapes(d);
    std::vector<std::string> parts, matches;
    size_t p = 0;
    std::vector<size_t> next(delims.size(), 0);
    bool afterDelimiter = false;
    while (true) {
      size_t best = std::string::npos, blen = 0;
      for (size_t k = 0; k < delims.size(); ++k) {
        const std::string& d = delims[k];
        if (d.empty()) continue;
        if (next[k] != std::string::npos && (next[k] < p || p == 0)) next[k] = s.find(d, p);
        const size_t q = next[k];
        if (q < best || (q == best && q != std::string::npos && d.size() > blen)) {
          best = q;
          blen = d.size();
        }
      }
      if (best == std::string::npos) break;
      if (collapse && afterDelimiter && best == p) {
        matches.back() += s.substr(best, blen);
      } else {
        parts.push_back(s.substr(p, best - p));
        matches.push_back(s.substr(best, blen));
      }
      afterDelimiter = true;
      p = best + blen;
    }
    parts.push_back(s.substr(p));
    return {row(std::move(parts)), row(std::move(matches))};
  });

  // ---- search ----

  // The 0-based positions of p in s.
  static const auto positions = [](const std::u16string& s, const std::u16string& p, bool overlaps) {
    std::vector<size_t> v;
    if (!p.empty())
      for (size_t q = s.find(p); q != std::u16string::npos; q = s.find(p, q + (overlaps ? 1 : p.size())))
        v.push_back(q), pollInterrupt();
    return v;
  };
  def("strfind", [](In&, Values& a, int) {
    nargs(a, 2, 6);
    if (a.size() % 2) raise("Options must be name-value pairs", "EigenKleid:strfind:invalidOption");
    bool overlaps = true, cells = false;
    for (size_t k = 2; k < a.size(); k += 2) {
      const std::string o = lower(text(a[k], "Option name"));
      if (o != "forcecelloutput" && o != "overlaps")
        raise("Invalid option '" + a[k].text() + "'", "EigenKleid:strfind:invalidOption");
      (o == "overlaps" ? overlaps : cells) = O::isTrue(a[k + 1]);
    }
    const auto find = [&](const Array& t, const std::string& pattern) {
      std::vector<double> v;
      for (size_t q : positions(charsOf(t), utf8To16(pattern), overlaps)) v.push_back(pos(double(q)));
      const Eigen::Index n = Eigen::Index(v.size());
      return n ? Array::make(ClassId::Double, {1, n}, std::move(v)) : Array();
    };
    std::vector<Array> v;
    if (a[1].is(ClassId::Cell)) {
      if (!isText(a[0])) raise("Text must be a character vector or a string scalar", "EigenKleid:invalidType");
      for (const std::string& p : cellStrings(a[1], "Pattern")) v.push_back(find(a[0], p));
      return one(Array::make(ClassId::Cell, a[1].dims(), std::move(v)));
    }
    const std::string p = text(a[1], "Pattern");
    if (a[0].is(ClassId::Cell) || (a[0].is(ClassId::String) && a[0].numel() != 1)) {
      for (const std::string& e : cellStrings(a[0], "Element")) v.push_back(find(Array::string(e), p));
      return one(Array::make(ClassId::Cell, a[0].dims(), std::move(v)));
    }
    if (!isText(a[0])) raise("Text must be a character vector or a string scalar", "EigenKleid:invalidType");
    const Array r = find(a[0], p);
    return one(cells ? Array::cellRow({r}) : r);
  });
  // Each occurrence is replaced, also one that overlaps the occurrence before it.
  def("strrep", [](In&, Values& a, int) {
    nargs(a, 3, 5);
    if (a.size() == 4 || (a.size() == 5 && lower(text(a[3], "Option name")) != "overlaps"))
      raise("strrep: the only option is 'overlaps' with a value", "EigenKleid:strrep:invalidOption");
    const bool overlaps = a.size() < 5 || O::isTrue(a[4]);
    const std::u16string from = utf8To16(text(a[1], "Pattern")), to = utf8To16(text(a[2], "Replacement"));
    const auto rep = [&](const std::u16string& s) {
      std::u16string out;
      size_t p = 0;
      for (size_t q : positions(s, from, overlaps)) {
        pollInterrupt();
        if (q > p) out += s.substr(p, q - p);
        out += to;
        checkText(out.size());
        p = q + from.size();
      }
      return out + s.substr(p);
    };
    const Array& x = a[0];
    if (x.is(ClassId::Char) && x.rows() > 1) {
      std::vector<std::u16string> rows = charMatrixRows(x);
      for (auto& r : rows) r = rep(r);
      return one(charRows(rows));
    }
    if (x.is(ClassId::Cell) || x.is(ClassId::String)) {
      std::vector<std::string> v;
      for (const std::string& s : cellStrings(x, "Element")) v.push_back(toText(rep(utf8To16(s))));
      if (x.is(ClassId::Cell)) return one(cellOfStrings(v, x.dims()));
      return one(Array::make(ClassId::String, x.dims(), std::move(v)));
    }
    return one(charText(rep(utf8To16(text(x, "Text")))));
  });
  // Numbers count as character codes.
  def("isstrprop", [](In&, Values& a, int) {
    nargs(a, 2, 4);
    if (a.size() > 2 && !(a.size() == 4 && isText(a[2]) && lower(a[2].text()) == "forcecelloutput"))
      raise("isstrprop: the only option is 'ForceCellOutput' with a value", "EigenKleid:isstrprop:invalidOption");
    if (a.size() == 4 && (a[3].numel() != 1 || !isArithmeticClass(a[3].classId()) || a[3].isComplex()))
      raise("isstrprop: the value of ForceCellOutput must be a real scalar", "EigenKleid:isstrprop:invalidOption");
    using Test = int (*)(int);
    static const std::map<std::string, Test> tests = {{"alpha", [](int c) { return std::isalpha(c); }},
                                                      {"digit", [](int c) { return std::isdigit(c); }},
                                                      {"xdigit", [](int c) { return std::isxdigit(c); }},
                                                      {"alphanum", [](int c) { return std::isalnum(c); }},
                                                      {"alnum", [](int c) { return std::isalnum(c); }},
                                                      {"wspace", [](int c) { return std::isspace(c); }},
                                                      {"space", [](int c) { return std::isspace(c); }},
                                                      {"upper", [](int c) { return std::isupper(c); }},
                                                      {"lower", [](int c) { return std::islower(c); }},
                                                      {"punct", [](int c) { return std::ispunct(c); }},
                                                      {"cntrl", [](int c) { return std::iscntrl(c); }},
                                                      {"graphic", [](int c) { return std::isgraph(c); }},
                                                      {"graph", [](int c) { return std::isgraph(c); }},
                                                      {"print", [](int c) { return std::isprint(c); }},
                                                      {"ascii", [](int) { return 1; }}};
    const auto t = tests.find(text(a[1], "Category"));
    if (t == tests.end())
      raise("isstrprop: unknown category '" + a[1].text() + "'", "EigenKleid:isstrprop:invalidCategory");
    const Mapper check = [&](const Array& x) {
      if (!isArithmeticClass(x.classId()) && !x.is(ClassId::Char) && !(x.is(ClassId::String) && x.numel() == 1))
        raise("isstrprop: the input must be text or numbers", "EigenKleid:isstrprop:invalidInput");
      std::vector<uint8_t> r;
      if (x.is(ClassId::String) || x.is(ClassId::Char)) {
        for (char16_t c : charsOf(x)) r.push_back(c < 128 && t->second(int(c)));
      } else {
        for (double c : x.convertedTo<double>()) r.push_back(c >= 0 && c < 128 && t->second(int(c)));
      }
      const Eigen::Index n = Eigen::Index(r.size());
      return Array::make(ClassId::Logical, x.is(ClassId::String) ? Dims{1, n} : x.dims(), std::move(r));
    };
    if (a[0].is(ClassId::String) && a[0].numel() != 1) {
      std::vector<Array> v;
      for (const std::string& s : a[0].data<std::string>()) v.push_back(check(Array::string(s)));
      return one(Array::make(ClassId::Cell, a[0].dims(), std::move(v)));
    }
    const Array r = mapCells(a[0], check);
    return one(a.size() == 4 && O::isTrue(a[3]) && !r.is(ClassId::Cell) ? Array::cellRow({r}) : r);
  });

  // ---- sscanf ----

  // [values, count, message, position] = sscanf(text, format, size), or one output per conversion with the size 'C'.
  // The function read(limit, scan) calls scan with the text.
  using Scan = std::function<size_t(const std::string&)>;
  static const auto scanValues = [](const Values& a, const std::string& who,
                                    const std::function<void(double, const Scan&)>& read) -> Values {
    TextScanner format;
    if (!format.parse(escapes(text(a[1], "Format"))))
      raise(who + ": unsupported format", "EigenKleid:" + who + ":badFormat");
    const bool separate = a.size() > 2 && isText(a[2]);
    if (separate && a[2].text() != "C")
      raise(who + ": the size must be numeric or 'C'", "EigenKleid:" + who + ":badSize");
    double limit = std::numeric_limits<double>::infinity();
    Eigen::Index m = 0;
    if (a.size() > 2 && !separate && a[2].numel() > 0) {
      limit = num(a[2]);
      if (a[2].numel() > 1) {
        m = count(a[2].numel() > 0 ? number(limit) : Array());
        limit *= a[2].template elementAs<double>(1);
        if (std::isnan(limit)) limit = 0;
      }
      if (!(limit >= 0)) raise(who + ": the size must not be negative", "EigenKleid:" + who + ":badSize");
    }
    TextScanner scanner;
    read(separate ? 0 : limit, [&](const std::string& s) {
      scanner = format;
      scanner.scan(s, limit, separate);
      return scanner.position();
    });
    const Array message = Array::chars(scanner.failed() ? who + ": format failed to match" : std::string());
    const Array items = number(double(scanner.values().size()));
    if (separate) {
      Values out;
      for (const auto& v : scanner.values()) out.push_back(v.isText ? Array::chars(v.s) : number(v.x));
      out.resize(scanner.conversions());
      out.push_back(items);
      out.push_back(message);
      return out;
    }
    std::vector<double> v;
    bool chars = !scanner.values().empty();
    for (const auto& x : scanner.values()) {
      chars = chars && x.isText;
      if (x.isText)
        for (char16_t c : utf8To16(x.s)) v.push_back(double(c));
      else
        v.push_back(x.x);
    }
    if (double(v.size()) > limit) v.resize(m ? size_t(limit) : v.size());
    Eigen::Index n = Eigen::Index(v.size());
    Dims d = n ? (chars ? Dims{1, n} : Dims{n, 1}) : Dims{0, 0};
    if (m && n) {
      checkSize({m, (n - 1) / m + 1});
      v.resize(size_t(((n - 1) / m + 1) * m));
      d = {m, Eigen::Index(v.size()) / m};
    }
    Array r = Array::make(ClassId::Double, d, std::move(v));
    if (chars) r = O::convert(r, ClassId::Char);
    return {r, items, message, number(double(scanner.position() + 1))};
  };
  def("sscanf", [](In&, Values& a, int) -> Values {
    nargs(a, 2, 3);
    if (!a[0].is(ClassId::Char) && !isText(a[0]))
      raise("sscanf: the first input must be text", "EigenKleid:invalidType");
    return scanValues(a, "sscanf", [&](double, const Scan& scan) { scan(toText(charsOf(a[0]))); });
  });
  // The same for the rest of a file, without the position.
  def("fscanf", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 3);
    auto it = isText(a[0]) ? in.files().open.end() : in.files().open.find(toInt(a[0], "File identifier"));
    if (it == in.files().open.end())
      raise("Invalid file identifier. Use fopen to generate a valid file identifier", "EigenKleid:FileIO:InvalidFid");
    Values r = scanValues(a, "fscanf",
                          [&](double limit, const Scan& scan) { scanStream(it->second.f, std::isinf(limit), scan); });
    if (a.size() < 3 || !isText(a[2])) r.resize(3);
    return r;
  });

  // ---- rational approximation ----

  // [n, d] = rat(x, tol), or the continued fractions as text.
  def("rat", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    const Array& x = a[0];
    if (!isFloatClass(x.classId())) raise("rat: the input must be a single or double array", "EigenKleid:rat:badInput");
    if (a.size() > 1 && (a[1].numel() != 1 || !isNumericClass(a[1].classId()) || a[1].isComplex() || !(num(a[1]) > 0)))
      raise("rat: the tolerance must be a positive scalar", "EigenKleid:rat:badTolerance");
    std::vector<std::complex<double>> z;
    if constexpr (Config::complex) z = x.convertedTo<std::complex<double>>();
    if constexpr (!Config::complex)
      for (double v : x.convertedTo<double>()) z.emplace_back(v);
    double tol = 0;
    for (const auto& v : z)
      if (std::isfinite(v.real()) && std::isfinite(v.imag())) tol += std::abs(v);
    tol = a.size() > 1 ? num(a[1]) : 1e-6 * tol;
    std::vector<Rational> re, im;
    for (const auto& v : z) {
      re.push_back(Rational::of(v.real(), tol));
      if (x.isComplex()) im.push_back(Rational::of(v.imag(), tol));
    }
    if (nargout < 2) {
      std::vector<std::string> s, t;
      size_t ws = 0, wt = 0;
      for (const Rational& r : re) ws = std::max(ws, (s.push_back(r.expansion()), s.back().size()));
      for (const Rational& r : im) wt = std::max(wt, (t.push_back(r.expansion()), t.back().size()));
      for (size_t k = 0; k < t.size(); ++k) {
        s[k].resize(ws, ' ');
        t[k].resize(wt, ' ');
        s[k] = "complex (" + s[k] + ", " + t[k] + ")";
      }
      return one(s.empty() ? Array::chars("") : charRows(s));
    }
    std::vector<double> n, d;
    for (const Rational& r : re) {
      n.push_back(r.n);
      d.push_back(r.d);
    }
    Array numerator;
    if constexpr (Config::complex)
      if (x.isComplex()) {
        // Both parts get their common denominator; a part that is not finite keeps the denominator 1.
        std::vector<std::complex<double>> c;
        for (size_t k = 0; k < re.size(); ++k) {
          Rational p = re[k], q = im[k];
          for (Rational* r : {&p, &q})
            if (r->d == 0 || std::isnan(r->n)) {
              r->n = r->steps[0];
              r->d = 1;
            }
          double g = p.d, h = q.d;
          while (h != 0) {
            g = std::fmod(g, h);
            std::swap(g, h);
          }
          d[k] = p.d / g * q.d;
          c.emplace_back(p.d == d[k] ? p.n : p.n * (d[k] / p.d), q.d == d[k] ? q.n : q.n * (d[k] / q.d));
        }
        numerator = Array::make(ClassId::Double, x.dims(), std::move(c), true);
      }
    if (!x.isComplex()) numerator = Array::make(ClassId::Double, x.dims(), std::move(n));
    return {O::convert(numerator, x.classId()),
            O::convert(Array::make(ClassId::Double, x.dims(), std::move(d)), x.classId())};
  });
  // Fractions as text with a width for each number; the accuracy is that of half the digits.
  def("rats", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    if (!isArithmeticClass(a[0].classId()) || a[0].is(ClassId::Char) || a[0].isComplex())
      raise("rats: the input must be real numbers", "EigenKleid:rats:badInput");
    const size_t len = a.size() > 1 ? wholeOption(a, 1, "rats") : 13;
    const std::vector<double> x = a[0].convertedTo<double>();
    if (x.empty()) return one(Array::chars(""));
    const size_t rows = size_t(a[0].rows()), width = len + (x.size() > 1 ? 2 : 0);
    std::vector<std::string> out(rows);
    for (size_t k = 0; k < x.size(); ++k) {
      const Rational r = Rational::of(x[k], std::pow(10.0, -(double(len) - 1) / 2) * std::abs(x[k]));
      std::string s = !std::isfinite(x[k]) ? Rational::text(x[k]) : Rational::text(r.n);
      if (std::isfinite(x[k]) && r.d != 1) s += "/" + Rational::text(r.d);
      if (s.size() > len || (r.n == 0 && x[k] != 0)) s = "*";
      out[k % rows] += std::string(width - std::min(width, s.size()), ' ') + s;
    }
    return one(charRows(out));
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryStrings_H
