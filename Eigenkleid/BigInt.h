// Eigenkleid: integers without a limit of their size, and exact fractions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_BigInt_H
#define Eigenkleid_BigInt_H

#include "Array.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace Eigenkleid {
namespace internal {

// Sign and magnitude, with the methods of written calculation: the numbers here seldom have more than some words.
class BigInt {
 public:
  BigInt() = default;
  BigInt(int64_t v) : m_negative(v < 0) {  // NOLINT: numbers convert
    uint64_t u = v < 0 ? uint64_t(0) - uint64_t(v) : uint64_t(v);
    for (; u; u >>= 32) m_words.push_back(uint32_t(u));
  }
  // The integer x * 2^shift for an integer x.
  static BigInt fromDouble(double x, int shift = 0) {
    BigInt r;
    int e = 0;
    const double m = std::frexp(std::abs(x), &e);  // x = m * 2^e with 53 bits in m
    r = BigInt(int64_t(std::ldexp(m, 53)));
    r = e - 53 + shift >= 0 ? r << size_t(e - 53 + shift) : r >> size_t(53 - e - shift);
    r.m_negative = x < 0 && !r.isZero();
    return r;
  }
  static BigInt fromDigits(const std::string& s) {
    BigInt r;
    // Nine digits at a time.
    for (size_t k = 0; k < s.size();) {
      int64_t part = 0, tens = 1;
      for (; k < s.size() && tens < 1000000000; ++k, tens *= 10) part = 10 * part + (s[k] - '0');
      r = r * BigInt(tens) + BigInt(part);
    }
    return r;
  }

  bool isZero() const { return m_words.empty(); }
  bool isOne() const { return !m_negative && m_words.size() == 1 && m_words[0] == 1; }
  bool isOdd() const { return !m_words.empty() && (m_words[0] & 1); }
  int sign() const { return m_words.empty() ? 0 : m_negative ? -1 : 1; }
  size_t bits() const {
    size_t n = m_words.empty() ? 0 : 32 * (m_words.size() - 1);
    for (uint32_t w = m_words.empty() ? 0 : m_words.back(); w; w >>= 1) ++n;
    return n;
  }
  // Whether the value is in the range of int64_t without its limits, and the value then.
  bool small(int64_t& v) const {
    if (bits() > 62) return false;
    uint64_t u = 0;
    for (size_t k = m_words.size(); k-- > 0;) u = u << 32 | m_words[k];
    v = m_negative ? -int64_t(u) : int64_t(u);
    return true;
  }

  BigInt operator-() const {
    BigInt r = *this;
    r.m_negative = !m_negative && !isZero();
    return r;
  }
  BigInt abs() const { return m_negative ? -*this : *this; }
  friend BigInt operator+(const BigInt& a, const BigInt& b) {
    BigInt r;
    if (a.m_negative == b.m_negative) {
      uint64_t carry = 0;
      for (size_t k = 0; k < std::max(a.m_words.size(), b.m_words.size()) || carry; ++k) {
        carry += uint64_t(a.word(k)) + b.word(k);
        r.m_words.push_back(uint32_t(carry));
        carry >>= 32;
      }
      r.m_negative = a.m_negative;
      return r.trimmed();
    }
    const int c = compareSizes(a, b);
    if (c == 0) return r;
    const BigInt &x = c > 0 ? a : b, &y = c > 0 ? b : a;
    int64_t borrow = 0;
    for (size_t k = 0; k < x.m_words.size(); ++k) {
      int64_t d = int64_t(x.word(k)) - int64_t(y.word(k)) - borrow;
      borrow = d < 0;
      if (d < 0) d += int64_t(1) << 32;
      r.m_words.push_back(uint32_t(d));
    }
    r.m_negative = x.m_negative;
    return r.trimmed();
  }
  friend BigInt operator-(const BigInt& a, const BigInt& b) { return a + -b; }
  friend BigInt operator*(const BigInt& a, const BigInt& b) {
    BigInt r;
    r.m_words.assign(a.m_words.size() + b.m_words.size(), 0);
    for (size_t i = 0; i < a.m_words.size(); ++i) {
      uint64_t carry = 0;
      for (size_t j = 0; j < b.m_words.size() || carry; ++j) {
        carry += uint64_t(a.m_words[i]) * b.word(j) + r.m_words[i + j];
        r.m_words[i + j] = uint32_t(carry);
        carry >>= 32;
      }
    }
    r.m_negative = a.m_negative != b.m_negative;
    return r.trimmed();
  }
  BigInt operator<<(size_t n) const {
    BigInt r;
    if (isZero()) return r;
    r.m_words.assign(n / 32, 0);
    uint64_t carry = 0;
    for (const uint32_t w : m_words) {
      carry |= uint64_t(w) << (n % 32);
      r.m_words.push_back(uint32_t(carry));
      carry >>= 32;
    }
    r.m_words.push_back(uint32_t(carry));
    r.m_negative = m_negative;
    return r.trimmed();
  }
  // Toward zero.
  BigInt operator>>(size_t n) const {
    BigInt r;
    for (size_t k = n / 32; k < m_words.size(); ++k)
      r.m_words.push_back(uint32_t((uint64_t(word(k + 1)) << 32 | word(k)) >> (n % 32)));
    r.m_negative = m_negative;
    return r.trimmed();
  }
  // a = q * b + r with |r| < |b|, where r has the sign of a.
  static void divide(const BigInt& a, const BigInt& b, BigInt& q, BigInt& r) {
    if (b.isZero()) throw Error("Division by zero", SourceLoc(), "Eigenkleid:symbolic:divideByZero");
    BigInt quotient, rest;
    if (compareSizes(a, b) < 0) {
      rest = a.abs();
    } else if (b.m_words.size() == 1) {
      uint64_t left = 0;
      quotient.m_words.assign(a.m_words.size(), 0);
      for (size_t k = a.m_words.size(); k-- > 0;) {
        left = left << 32 | a.m_words[k];
        quotient.m_words[k] = uint32_t(left / b.m_words[0]);
        left %= b.m_words[0];
      }
      rest = BigInt(int64_t(left));
    } else {
      // Each word of the quotient comes from the first words, and is corrected. The divisor has its first bit set, so
      // that the first guess is at most 2 too large.
      const size_t shift = 32 * b.m_words.size() - b.bits();
      const BigInt d = b.abs() << shift;
      rest = a.abs() << shift;
      const size_t n = d.m_words.size();
      const uint64_t top = d.m_words[n - 1];
      const size_t steps = rest.m_words.size() >= n ? rest.m_words.size() - n + 1 : 0;
      quotient.m_words.assign(steps, 0);
      for (size_t k = steps; k-- > 0;) {
        const uint64_t high = uint64_t(rest.word(k + n)) << 32 | rest.word(k + n - 1);
        uint64_t guess = std::min(high / top, uint64_t(0xffffffff));
        BigInt part = (d * BigInt(int64_t(guess))) << (32 * k);
        while (compareSizes(part, rest) > 0) {
          --guess;
          part = part - (d << (32 * k));
        }
        rest = rest - part;
        quotient.m_words[k] = uint32_t(guess);
      }
      rest = rest >> shift;
    }
    quotient.trimmed();
    rest.trimmed();
    quotient.m_negative = !quotient.isZero() && a.m_negative != b.m_negative;
    rest.m_negative = !rest.isZero() && a.m_negative;
    q = std::move(quotient);
    r = std::move(rest);
  }
  friend BigInt operator/(const BigInt& a, const BigInt& b) {
    BigInt q, r;
    divide(a, b, q, r);
    return q;
  }
  friend BigInt operator%(const BigInt& a, const BigInt& b) {
    BigInt q, r;
    divide(a, b, q, r);
    return r;
  }
  static BigInt gcd(BigInt a, BigInt b) {
    while (!b.isZero()) {
      BigInt r = a % b;
      a = std::move(b);
      b = std::move(r);
    }
    return a.abs();
  }
  // a^n, with a limit of the size of the result.
  static BigInt power(BigInt a, uint64_t n) {
    if (a.bits() > 1 && double(a.bits()) * double(n) > 4e6)
      throw Error("A number has too many digits", SourceLoc(), "Eigenkleid:symbolic:tooLarge");
    if (a.bits() <= 1) return a.sign() < 0 && n % 2 == 0 ? -a : n == 0 ? BigInt(1) : a;
    BigInt r(1);
    for (; n; n >>= 1) {
      if (n & 1) r = r * a;
      if (n > 1) a = a * a;
    }
    return r;
  }
  // The largest integer whose n-th power is not above a, for a >= 0 and n >= 1.
  static BigInt root(const BigInt& a, uint64_t n) {
    if (n == 2 && a.bits() > 200) {
      // The root of the first half of the digits is a start with half of the digits right.
      const size_t half = a.bits() / 4;
      BigInt r = (root(a >> (2 * half), 2) + BigInt(1)) << half;
      while (true) {
        BigInt next = (r + a / r) >> 1;
        if (!(next < r)) return r;
        r = std::move(next);
      }
    }
    if (n == 1 || a.bits() <= 1) return a;
    if (n > a.bits()) return BigInt(1);
    // Newton's method from above.
    BigInt x = BigInt(1) << (a.bits() / size_t(n) + 1);
    while (true) {
      BigInt next = (x * BigInt(int64_t(n - 1)) + a / power(x, n - 1)) / BigInt(int64_t(n));
      if (!(next < x)) return x;
      x = std::move(next);
    }
  }
  // The integer nearest to 2^n * pi, with an error of some units.
  // Ref: Brent, J. ACM 23 (1976) 242, Sec. 5. https://doi.org/10.1145/321941.321944
  static BigInt scaledPi(size_t n) {
    const BigInt one = BigInt(1) << n;
    BigInt a = one, b = root(one * one >> 1, 2), t = one >> 2;
    for (size_t x = 0; (a - b).bits() > 2; ++x) {
      const BigInt y = a;
      a = (a + b) >> 1;
      b = root(b * y, 2);
      t = t - (((a - y) * (a - y) >> n) << x);
    }
    return (a + b) * (a + b) / (t << 2);
  }

  static int compare(const BigInt& a, const BigInt& b) {
    if (a.sign() != b.sign()) return a.sign() < b.sign() ? -1 : 1;
    return a.m_negative ? -compareSizes(a, b) : compareSizes(a, b);
  }
  friend bool operator==(const BigInt& a, const BigInt& b) { return compare(a, b) == 0; }
  friend bool operator!=(const BigInt& a, const BigInt& b) { return compare(a, b) != 0; }
  friend bool operator<(const BigInt& a, const BigInt& b) { return compare(a, b) < 0; }
  friend bool operator>(const BigInt& a, const BigInt& b) { return compare(a, b) > 0; }

  std::string text() const {
    if (isZero()) return "0";
    std::string s;
    BigInt left = abs(), nine;
    while (!left.isZero()) {
      divide(left, BigInt(1000000000), left, nine);
      std::string part = std::to_string(nine.word(0));
      if (!left.isZero()) part = std::string(9 - part.size(), '0') + part;
      s = part + s;
    }
    return m_negative ? "-" + s : s;
  }
  size_t hash() const {
    size_t h = m_negative ? 7 : 3;
    for (const uint32_t w : m_words) h = h * 1000003 ^ w;
    return h;
  }

 private:
  std::vector<uint32_t> m_words;  // the lowest first, without zeros at the end
  bool m_negative = false;

  uint32_t word(size_t k) const { return k < m_words.size() ? m_words[k] : 0; }
  BigInt& trimmed() {
    while (!m_words.empty() && m_words.back() == 0) m_words.pop_back();
    if (m_words.empty()) m_negative = false;
    return *this;
  }
  static int compareSizes(const BigInt& a, const BigInt& b) {
    if (a.m_words.size() != b.m_words.size()) return a.m_words.size() < b.m_words.size() ? -1 : 1;
    for (size_t k = a.m_words.size(); k-- > 0;)
      if (a.m_words[k] != b.m_words[k]) return a.m_words[k] < b.m_words[k] ? -1 : 1;
    return 0;
  }
};

// A fraction in lowest terms with a positive denominator; with digits > 0 a decimal number that is rounded to so many
// digits after each operation.
struct Fraction {
  BigInt top, bottom{1};
  int digits = 0;

  Fraction() = default;
  Fraction(int64_t v) : top(v) {}            // NOLINT: numbers convert
  Fraction(BigInt v) : top(std::move(v)) {}  // NOLINT
  Fraction(BigInt a, BigInt b) : top(std::move(a)), bottom(std::move(b)) {
    if (bottom.isZero()) throw Error("Division by zero", SourceLoc(), "Eigenkleid:symbolic:divideByZero");
    if (bottom.sign() < 0) top = -top, bottom = -bottom;
    const BigInt g = BigInt::gcd(top, bottom);
    if (!g.isOne()) top = top / g, bottom = bottom / g;
  }
  // The exact value of a finite number.
  static Fraction exact(double x) {
    int e = 0;
    std::frexp(x, &e);
    const int shift = std::max(0, 53 - e);
    return Fraction(BigInt::fromDouble(x, shift), BigInt(1) << size_t(shift));
  }
  // The exact value of the number that a text has at a position: digits, a point, and an exponent with e or d.
  static Fraction read(const std::string& s, size_t at) {
    const auto isDigit = [&](size_t k) { return k < s.size() && s[k] >= '0' && s[k] <= '9'; };
    std::string digits;
    for (; isDigit(at); ++at) digits += s[at];
    double shift = 0;
    if (at < s.size() && s[at] == '.')
      for (++at; isDigit(at); ++at, --shift) digits += s[at];
    if (at < s.size() && std::string("eEdD").find(s[at]) != std::string::npos) {
      const bool down = at + 1 < s.size() && s[at + 1] == '-';
      double e = 0;
      for (at += down || (at + 1 < s.size() && s[at + 1] == '+') ? 2 : 1; isDigit(at); ++at) e = 10 * e + (s[at] - '0');
      shift += down ? -e : e;
    }
    const BigInt n = BigInt::fromDigits(digits);
    if (n.isZero()) return Fraction(n);
    const BigInt tens = BigInt::power(BigInt(10), uint64_t(std::min(std::abs(shift), 1e9)));
    return shift < 0 ? Fraction(n, tens) : Fraction(n * tens);
  }
  // The number that a program means with x: a fraction with a small denominator that is as near to x as rounding errors
  // allow, else a decimal number of at most 15 digits, else the exact value.
  static Fraction near(double x) {
    if (x == std::floor(x)) return Fraction(BigInt::fromDouble(x));
    // The convergents of the continued fraction.
    double rest = std::abs(x);
    BigInt a0(0), a1(1), b0(1), b1(0);
    for (int k = 0; k < 40; ++k) {
      const double whole = std::floor(rest);
      const BigInt q = BigInt::fromDouble(whole);
      BigInt a = q * a1 + a0, b = q * b1 + b0;
      a0 = std::move(a1), a1 = std::move(a), b0 = std::move(b1), b1 = std::move(b);
      if (b1.bits() > 20) break;
      const Fraction r(x < 0 ? -a1 : a1, b1);
      if (std::abs(r.value() - x) <= 1e-15 * std::abs(x)) return r;
      if (rest == whole) break;
      rest = 1 / (rest - whole);
    }
    char text[40];
    std::snprintf(text, sizeof text, "%.14e", x);
    if (std::strtod(text, nullptr) != x) return exact(x);
    std::string digits;
    const char* c = text;
    for (; *c && *c != 'e'; ++c)
      if (*c >= '0' && *c <= '9') digits += *c;
    const int e = std::atoi(c + 1) - 14;
    const BigInt n = x < 0 ? -BigInt::fromDigits(digits) : BigInt::fromDigits(digits),
                 tens = BigInt::power(BigInt(10), uint64_t(std::abs(e)));
    return e < 0 ? Fraction(n, tens) : Fraction(n * tens);
  }

  // The nearest decimal number with n digits; a tie goes away from 0.
  Fraction rounded(int n) const {
    Fraction r = *this;
    r.digits = n;
    if (n <= 0 || isZero()) return r;
    // Scaled by a power of 10 so that the integer part has n digits.
    int e = n - int(std::floor((double(top.bits()) - double(bottom.bits())) * 0.30102999566398120)) - 1;
    while (true) {
      const BigInt tens = BigInt::power(BigInt(10), uint64_t(std::abs(e)));
      const BigInt p = e >= 0 ? top.abs() * tens : top.abs(), q = e >= 0 ? bottom : bottom * tens;
      const BigInt m = (p + p + q) / (q + q);
      const int have = int(m.text().size());
      // 99.96 with 3 digits is 100, which also has 3 digits after the division by 10.
      if (have != n && !(have == n + 1 && m == BigInt::power(BigInt(10), uint64_t(n)))) {
        e += n - have;
        continue;
      }
      r = e >= 0 ? Fraction(top.sign() < 0 ? -m : m, tens) : Fraction((top.sign() < 0 ? -m : m) * tens);
      r.digits = n;
      return r;
    }
  }
  static Fraction piWith(int n) {
    const size_t bits = size_t(n * 3.33) + 40;
    return Fraction(BigInt::scaledPi(bits), BigInt(1) << bits).rounded(n);
  }
  // Rounds a result to the smaller number of digits of the operands that have one.
  Fraction from(const Fraction& a, const Fraction& b) const {
    const int n = a.digits && b.digits ? std::min(a.digits, b.digits) : a.digits + b.digits;
    return n ? rounded(n) : *this;
  }

  bool isInteger() const { return bottom.isOne(); }
  bool isZero() const { return top.isZero(); }
  bool isOne() const { return isInteger() && top.isOne(); }
  int sign() const { return top.sign(); }
  Fraction operator-() const {
    Fraction r = *this;
    r.top = -r.top;
    return r;
  }
  friend Fraction operator+(const Fraction& a, const Fraction& b) {
    return (a.isInteger() && b.isInteger() ? Fraction(a.top + b.top)
                                           : Fraction(a.top * b.bottom + b.top * a.bottom, a.bottom * b.bottom))
        .from(a, b);
  }
  friend Fraction operator-(const Fraction& a, const Fraction& b) { return a + -b; }
  friend Fraction operator*(const Fraction& a, const Fraction& b) {
    return (a.isInteger() && b.isInteger() ? Fraction(a.top * b.top) : Fraction(a.top * b.top, a.bottom * b.bottom))
        .from(a, b);
  }
  friend Fraction operator/(const Fraction& a, const Fraction& b) {
    return Fraction(a.top * b.bottom, a.bottom * b.top).from(a, b);
  }
  static int compare(const Fraction& a, const Fraction& b) {
    return BigInt::compare(a.top * b.bottom, b.top * a.bottom);
  }
  friend bool operator==(const Fraction& a, const Fraction& b) { return a.top == b.top && a.bottom == b.bottom; }
  friend bool operator!=(const Fraction& a, const Fraction& b) { return !(a == b); }
  friend bool operator<(const Fraction& a, const Fraction& b) { return compare(a, b) < 0; }

  // As a decimal number, for digits > 0; without the zeros at its end unless all digits are wanted.
  std::string decimal(bool all = false) const {
    if (isZero()) return "0.0";
    // The digits and the position of the point, from a value that is a decimal fraction.
    int e = 0;
    BigInt m = top.abs();
    for (BigInt q = bottom; !q.isOne(); ++e) {
      const BigInt g = BigInt::gcd(q, BigInt(10));
      m = m * (BigInt(10) / g);
      q = q / g;
    }
    std::string s = m.text();
    while (int(s.size()) < digits) s += '0', ++e;
    const int point = int(s.size()) - e;  // digits before the point
    std::string r;
    if (point > digits || point < -4) {
      // More digits than wanted are the zeros of a whole number.
      while (s.size() > (all ? size_t(digits) : 2) && s.back() == '0') s.pop_back();
      r = s.substr(0, 1) + "." + (s.size() > 1 ? s.substr(1) : "0") + "e" + (point > 0 ? "+" : "-") +
          std::to_string(std::abs(point - 1));
    } else if (point <= 0) {
      r = "0." + std::string(size_t(-point), '0') + s;
    } else {
      r = s.substr(0, size_t(point)) + "." + (s.size() > size_t(point) ? s.substr(size_t(point)) : "0");
    }
    if (!all && r.find('e') == std::string::npos)
      while (r.back() == '0' && r[r.size() - 2] != '.') r.pop_back();
    return top.sign() < 0 ? "-" + r : r;
  }
  // The nearest double.
  double value() const {
    if (isZero()) return 0;
    // 62 bits of the quotient, the last one also set when a rest is left, so that only the conversion rounds.
    const int64_t shift = 62 - (int64_t(top.bits()) - int64_t(bottom.bits()));
    BigInt q, r;
    BigInt::divide(shift > 0 ? top.abs() << size_t(shift) : top.abs(), shift < 0 ? bottom << size_t(-shift) : bottom, q,
                   r);
    int64_t v = 0;
    if (!q.small(v)) {
      const bool odd = q.isOdd();
      q = q >> 1;
      q.small(v);
      if (odd || !r.isZero()) v |= 1;
      return std::ldexp(sign() * double(v), int(std::max<int64_t>(-shift, -5000)) + 1);
    }
    if (!r.isZero()) v |= 1;
    return std::ldexp(sign() * double(v), int(std::min<int64_t>(std::max<int64_t>(-shift, -5000), 5000)));
  }
  size_t hash() const { return top.hash() * 31 + bottom.hash(); }
};

// An exact complex number.
struct ComplexFraction {
  Fraction re, im;

  ComplexFraction() = default;
  ComplexFraction(int64_t v) : re(v) {}              // NOLINT: numbers convert
  ComplexFraction(Fraction v) : re(std::move(v)) {}  // NOLINT
  ComplexFraction(Fraction a, Fraction b) : re(std::move(a)), im(std::move(b)) {}

  int digits() const { return std::max(re.digits, im.digits); }
  ComplexFraction rounded(int n) const {
    return isReal() ? re.rounded(n) : ComplexFraction(re.rounded(n), im.rounded(n));
  }
  bool isReal() const { return im.isZero(); }
  bool isZero() const { return re.isZero() && im.isZero(); }
  bool isInteger() const { return isReal() && re.isInteger(); }
  bool isOne() const { return isReal() && re.isOne(); }
  // The sign of the first part that is not 0. Of z and -z, one has the sign 1.
  int sign() const { return re.isZero() ? im.sign() : re.sign(); }
  ComplexFraction conjugate() const { return isReal() ? *this : ComplexFraction(re, -im); }
  Fraction squaredSize() const { return re * re + im * im; }
  ComplexFraction operator-() const { return isReal() ? ComplexFraction(-re) : ComplexFraction(-re, -im); }
  friend ComplexFraction operator+(const ComplexFraction& a, const ComplexFraction& b) {
    return a.isReal() && b.isReal() ? ComplexFraction(a.re + b.re) : ComplexFraction(a.re + b.re, a.im + b.im);
  }
  friend ComplexFraction operator-(const ComplexFraction& a, const ComplexFraction& b) { return a + -b; }
  friend ComplexFraction operator*(const ComplexFraction& a, const ComplexFraction& b) {
    if (a.isReal() && b.isReal()) return a.re * b.re;
    if (a.isReal()) return {a.re * b.re, a.re * b.im};
    if (b.isReal()) return {a.re * b.re, a.im * b.re};
    return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
  }
  friend ComplexFraction operator/(const ComplexFraction& a, const ComplexFraction& b) {
    if (b.isReal()) return a.isReal() ? ComplexFraction(a.re / b.re) : ComplexFraction(a.re / b.re, a.im / b.re);
    return a * b.conjugate() * ComplexFraction(Fraction(1) / b.squaredSize());
  }
  static int compare(const ComplexFraction& a, const ComplexFraction& b) {
    const int c = Fraction::compare(a.re, b.re);
    return c ? c : Fraction::compare(a.im, b.im);
  }
  friend bool operator==(const ComplexFraction& a, const ComplexFraction& b) { return a.re == b.re && a.im == b.im; }
  friend bool operator!=(const ComplexFraction& a, const ComplexFraction& b) { return !(a == b); }
  size_t hash() const { return isReal() ? re.hash() : re.hash() * 1000003 ^ im.hash(); }

  // The greatest common divisor of two complex numbers with integer parts, by the algorithm of Euclid. It is unique up
  // to a factor 1, -1, i or -i.
  static ComplexFraction gcd(ComplexFraction a, ComplexFraction b) {
    const auto nearest = [](const Fraction& x) {
      const BigInt n = x.top + x.top + x.bottom, d = x.bottom + x.bottom, q = n / d;
      return n.sign() < 0 && !(n % d).isZero() ? q - BigInt(1) : q;
    };
    while (!b.isZero()) {
      const ComplexFraction q = a / b;
      ComplexFraction r = a - b * ComplexFraction(Fraction(nearest(q.re)), Fraction(nearest(q.im)));
      a = std::exchange(b, std::move(r));
    }
    return a;
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_BigInt_H
