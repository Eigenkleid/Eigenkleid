// Eigenkleid: symbolic expressions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Symbolic_H
#define Eigenkleid_Symbolic_H

#include "BigFloat.h"
#include "PolynomialFactors.h"
#include "SpecialFunctions.h"
#include <complex>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <tuple>

namespace Eigenkleid {
namespace internal {
namespace sym {

// An expression is a constant tree, whose nodes are shared. The functions below that make nodes bring each one to one
// form, so that expressions are equal when their trees are:
// - The terms of a sum and the factors of a product are flat and sorted. Equal terms are added, and powers of one base
//   are joined. A number is the first one.
// - A number multiplies a sum term by term, but in a product with other factors, or in a power, a sum has no common
//   number and starts with a positive one: that number is in front of the product. For complex numbers the common
//   number is a greatest common divisor, and the first number of the sum has a positive real part and no negative other
//   one.
// - Products of exp(a) and exp(b) are joined when b is a rational multiple of a, as in the symbolic package of GNU
//   Octave: exp(x) * exp(2 * x) is exp(3 * x), but exp(x) * exp(y) stays. simplify joins all of them.
// - Numbers are calculated. The sign of an odd or even function goes out of its argument.
// - A symbol can be complex unless it was made as a real or a positive one. Symbols of one name are equal, also with
//   other assumptions: the Robotics toolbox makes a symbol as a real one and uses it later by its name alone.
// Nothing else happens on its own: products of sums stay, and there are no rules for sin^2 + cos^2.
enum class Assumption { None, Real, Positive };
enum class Kind { Number, Constant, Symbol, Function, Power, Product, Sum, Relation };

struct Node;
using Expr = std::shared_ptr<const Node>;
using List = std::vector<Expr>;

struct Node {
  Kind kind;
  ComplexFraction number;  // of Number
  std::string name;        // of Constant (pi), Symbol, Function, Relation (eq, ne, lt, le, gt, ge)
  List args;               // terms, factors, (base, exponent), arguments, or the two sides
  size_t hash = 0;
  Assumption assumption = Assumption::None;  // of Symbol
};

[[noreturn]] inline void fail(const std::string& reason, const std::string& text) {
  throw Error(text, SourceLoc(), "Eigenkleid:symbolic:" + reason);
}

inline Expr make(Kind kind, ComplexFraction number, std::string name, List args) {
  auto n = std::make_shared<Node>(Node{kind, std::move(number), std::move(name), std::move(args)});
  size_t h = size_t(kind) * 7919 + (kind == Kind::Number ? n->number.hash() : std::hash<std::string>()(n->name));
  for (const Expr& e : n->args) h = h * 1000003 ^ e->hash;
  n->hash = h;
  return n;
}
inline Expr number(ComplexFraction r) { return make(Kind::Number, std::move(r), "", {}); }
inline Expr symbol(const std::string& name, Assumption a = Assumption::None) {
  auto n = std::make_shared<Node>(*make(Kind::Symbol, {}, name, {}));
  n->assumption = a;
  return n;
}
inline Expr imaginaryUnit() { return number(ComplexFraction(0, 1)); }
inline Expr pi() { return make(Kind::Constant, {}, "pi", {}); }

inline bool isNumber(const Expr& e) { return e->kind == Kind::Number; }
inline bool isRealNumber(const Expr& e) { return isNumber(e) && e->number.isReal(); }
inline bool isZero(const Expr& e) { return isNumber(e) && e->number.isZero(); }
inline bool isOne(const Expr& e) { return isNumber(e) && e->number.isOne(); }

// A total order, which has no meaning for a reader.
inline int compare(const Expr& a, const Expr& b) {
  if (a == b) return 0;
  if (a->kind != b->kind) return a->kind < b->kind ? -1 : 1;
  if (a->kind == Kind::Number) return ComplexFraction::compare(a->number, b->number);
  if (const int c = a->name.compare(b->name)) return c < 0 ? -1 : 1;
  if (a->args.size() != b->args.size()) return a->args.size() < b->args.size() ? -1 : 1;
  for (size_t k = 0; k < a->args.size(); ++k)
    if (const int c = compare(a->args[k], b->args[k])) return c;
  return 0;
}
inline bool equal(const Expr& a, const Expr& b) { return a->hash == b->hash && compare(a, b) == 0; }
// Whether equal expressions also have their decimal numbers at the same places.
inline bool sameNumbers(const Expr& a, const Expr& b) {
  if (isNumber(a)) return (a->number.digits() > 0) == (b->number.digits() > 0);
  return std::equal(a->args.begin(), a->args.end(), b->args.begin(), sameNumbers);
}
struct Less {
  bool operator()(const Expr& a, const Expr& b) const { return compare(a, b) < 0; }
};
using Terms = std::map<Expr, ComplexFraction, Less>;  // the coefficient of each term without its number
using Factors = std::map<Expr, List, Less>;           // the exponents of each base

Expr sum(const List& terms);
Expr product(const List& factors);
Expr power(const Expr& base, const Expr& exponent);
Expr numberPower(const Fraction& b, const Fraction& e);
Expr function(const std::string& name, const List& args);
Expr conjugate(const Expr& e);
bool isNonNegative(const Expr& e);

// Whether e is known to have only real values.
inline bool isReal(const Expr& e) { return equal(conjugate(e), e); }
inline Expr times(const ComplexFraction& c, const Expr& e) { return product({number(c), e}); }
inline Expr negative(const Expr& e) { return times(-1, e); }
inline Expr minus(const Expr& a, const Expr& b) { return sum({a, negative(b)}); }
inline Expr quotient(const Expr& a, const Expr& b) {
  if (isZero(b)) fail("divideByZero", "Division by zero");
  return product({a, power(b, number(-1))});
}
inline Expr root(const Expr& e) { return power(e, number(Fraction(1, 2))); }

// The number and the rest of a term.
inline ComplexFraction coefficient(const Expr& e, Expr& rest) {
  if (isNumber(e)) {
    rest = number(1);
    return e->number;
  }
  if (e->kind == Kind::Product && isNumber(e->args[0])) {
    List left(e->args.begin() + 1, e->args.end());
    rest = left.size() == 1 ? left[0] : make(Kind::Product, {}, "", std::move(left));
    return e->args[0]->number;
  }
  rest = e;
  return 1;
}
inline Expr withCoefficient(const ComplexFraction& c, const Expr& rest) {
  if (c.isZero()) return number(0);
  if (isNumber(rest)) return number(c * rest->number);
  if (c.isOne()) return rest;
  List f{number(c)};
  if (rest->kind == Kind::Product)
    f.insert(f.end(), rest->args.begin(), rest->args.end());
  else
    f.push_back(rest);
  return make(Kind::Product, {}, "", std::move(f));
}

inline Expr scaled(const ComplexFraction& c, const Expr& e) {
  Expr rest;
  const ComplexFraction own = coefficient(e, rest);
  return withCoefficient(c * own, rest);
}

inline void addTerms(Terms& t, const Expr& e, const ComplexFraction& c) {
  pollInterrupt();
  if (e->kind == Kind::Sum) {
    for (const Expr& x : e->args) addTerms(t, x, c);
    return;
  }
  Expr rest;
  const ComplexFraction own = coefficient(e, rest) * c;
  auto at = t.emplace(rest, own);
  if (!at.second) at.first->second = at.first->second + own;
}
inline Expr fromTerms(const Terms& t) {
  List v;
  for (const auto& p : t)
    if (!p.second.isZero()) v.push_back(withCoefficient(p.second, p.first));
  if (v.empty()) return number(0);
  return v.size() == 1 ? v[0] : make(Kind::Sum, {}, "", std::move(v));
}
inline Expr sum(const List& terms) {
  Terms t;
  for (const Expr& e : terms) addTerms(t, e, 1);
  return fromTerms(t);
}

// Whether the first term has a negative number, so that e or -e has one form.
inline bool startsNegative(const Expr& e) {
  Expr rest;
  if (e->kind == Kind::Sum) {
    const size_t k = isNumber(e->args[0]) && e->args.size() > 1 ? 1 : 0;
    return coefficient(e->args[k], rest).sign() < 0;
  }
  return coefficient(e, rest).sign() < 0;
}
// The common number of the terms of a sum, so that the rest has the form for a product; with positive, only a positive
// real one.
inline ComplexFraction content(const Expr& e, Expr& rest, bool positive = false) {
  BigInt top(0), bottom(1);
  bool real = true;
  std::vector<ComplexFraction> all;
  for (const Expr& x : e->args) {
    all.push_back(coefficient(x, rest));
    all.back().re.digits = all.back().im.digits = 0;  // the divisor is exact
    for (const Fraction& f : {all.back().re, all.back().im}) {
      top = BigInt::gcd(top, f.top);
      bottom = bottom / BigInt::gcd(bottom, f.bottom) * f.bottom;
    }
    real = real && all.back().isReal();
  }
  ComplexFraction c = Fraction(top, bottom);
  if (!positive && real && startsNegative(e)) c = -c;
  if (!positive && !real) {
    ComplexFraction g;
    for (const ComplexFraction& x : all) g = ComplexFraction::gcd(g, x * Fraction(bottom));
    c = g / Fraction(bottom);
    const size_t first = isNumber(e->args[0]) && all.size() > 1 ? 1 : 0;
    // One of the four quarter turns brings the first number to the right place.
    for (ComplexFraction a = all[first] / c; !(a.re.sign() > 0 && a.im.sign() >= 0); a = all[first] / c)
      c = c * ComplexFraction(0, 1);
  }
  rest = e;
  if (c.isOne()) return c;
  Terms t;
  addTerms(t, e, ComplexFraction(1) / c);
  rest = fromTerms(t);
  return c;
}

inline bool isExp(const Expr& e) { return e->kind == Kind::Function && e->name == "exp"; }
inline Expr expOf(const Expr& e) { return make(Kind::Function, {}, "exp", {e}); }
// The rational number c and the expression u with e = c * u, where u has one form for all multiples.
inline Fraction multiple(const Expr& e, Expr& u) {
  Fraction c;
  if (e->kind == Kind::Sum) {
    c = content(e, u, true).re;
  } else {
    const ComplexFraction own = coefficient(e, u);
    if (own.digits()) return u = e, 1;
    c = own.isReal()      ? own.re
        : own.re.isZero() ? own.im
                          : Fraction(BigInt::gcd(own.re.top * own.im.bottom, own.im.top * own.re.bottom),
                                     own.re.bottom * own.im.bottom);
    u = withCoefficient(own / c, u);
    return c;
  }
  if (startsNegative(u)) c = -c, u = negative(u);
  return c;
}
inline void addFactors(Factors& f, ComplexFraction& c, const Expr& e) {
  if (e->kind == Kind::Sum) {
    Expr rest;
    c = c * content(e, rest);
    f[rest].push_back(number(1));
  } else if (isNumber(e)) {
    c = c * e->number;
  } else if (e->kind == Kind::Product) {
    for (const Expr& x : e->args) addFactors(f, c, x);
  } else if (e->kind == Kind::Power && !isExp(e->args[0])) {
    f[e->args[0]].push_back(e->args[1]);
  } else if (isExp(e)) {
    Expr u;
    const Fraction own = multiple(e->args[0], u);
    f[expOf(u)].push_back(number(own));
  } else {
    f[e].push_back(number(1));
  }
}
inline List sorted(List v) {
  std::sort(v.begin(), v.end(), Less());
  return v;
}
inline Expr product(const List& factors) {
  pollInterrupt();
  ComplexFraction c = 1;
  List left = factors, done;
  // A joined power can give a number or a product, which joins the others in the next round.
  for (bool again = true; again;) {
    again = false;
    Factors f;
    for (const Expr& e : left) addFactors(f, c, e);
    if (c.isZero()) return number(0);
    left.clear();
    for (const auto& p : f) {
      // A single power has its form already.
      const Expr e = isExp(p.first)        ? function("exp", {product({sum(p.second), p.first->args[0]})})
                     : p.second.size() > 1 ? power(p.first, sum(p.second))
                     : isOne(p.second[0])  ? p.first
                                           : make(Kind::Power, {}, "", {p.first, p.second[0]});
      again = again || isNumber(e) || e->kind == Kind::Product;
      left.push_back(e);
    }
    // Roots of positive numbers with the same exponent are one: sqrt(2) * sqrt(3) = sqrt(6).
    std::map<Expr, size_t, Less> roots;
    for (size_t k = 0; k < left.size();) {
      const Expr e = left[k];
      if (e->kind != Kind::Power || !isRealNumber(e->args[0]) || e->args[0]->number.sign() < 0 ||
          !isRealNumber(e->args[1])) {
        ++k;
        continue;
      }
      const auto at = roots.emplace(e->args[1], k);
      if (at.second) {
        ++k;
        continue;
      }
      Expr& first = left[at.first->second];
      const Expr both = numberPower(first->args[0]->number.re * e->args[0]->number.re, e->args[1]->number.re);
      left.erase(left.begin() + std::ptrdiff_t(k));
      again = true;
      first = both;
      if (both->kind != Kind::Power) roots.erase(at.first);  // the next round takes it apart
    }
  }
  std::sort(left.begin(), left.end(), Less());
  if (left.empty()) return number(c);
  if (left.size() == 1) {
    if (left[0]->kind != Kind::Sum) return withCoefficient(c, left[0]);
    Terms t;
    addTerms(t, left[0], c);
    return fromTerms(t);
  }
  return withCoefficient(c, make(Kind::Product, {}, "", std::move(left)));
}

// n^(p / q) for a positive integer n and 0 < p / q < 1: the largest q-th power of small primes goes out.
inline Expr rootOf(const BigInt& n, const Fraction& exponent) {
  int64_t p = 0, q = 0;
  const auto plain = [&](const BigInt& m) {
    return make(Kind::Power, {}, "", {number(Fraction(m)), number(exponent)});
  };
  if (!exponent.top.small(p) || !exponent.bottom.small(q) || q > 64) return plain(n);
  const BigInt all = BigInt::root(n, uint64_t(q));
  if (BigInt::power(all, uint64_t(q)) == n) return number(Fraction(BigInt::power(all, uint64_t(p))));
  BigInt rest = n, out(1);
  for (int64_t d = 2; d < 1000; ++d) {
    const BigInt big = BigInt::power(BigInt(d), uint64_t(q));
    if (big > rest) break;
    while ((rest % big).isZero()) rest = rest / big, out = out * BigInt(d);
  }
  return withCoefficient(Fraction(BigInt::power(out, uint64_t(p))), plain(rest));
}
inline Expr numberPower(const Fraction& b, const Fraction& e) {
  int64_t n = 0;
  if (b.digits && b.sign() > 0 && !e.isInteger()) {
    // The root of a decimal number: b^(p / q) = (b^p * 2^(k * q))^(1 / q) / 2^k.
    int64_t p = 0, q = 0;
    if (e.top.small(p) && e.bottom.small(q) && std::abs(p) < 1000 && q <= 64) {
      Fraction x = numberPower(Fraction(b.top, b.bottom), Fraction(p))->number.re;
      const size_t k = size_t(4 * b.digits + 8) + x.bottom.bits() / size_t(q);
      const BigInt r = BigInt::root((x.top << (k * size_t(q))) / x.bottom, uint64_t(q));
      return number(Fraction(r, BigInt(1) << k).rounded(b.digits));
    }
  }
  if (e.isInteger()) {
    if (!e.top.small(n)) fail("tooLarge", "An exponent is too large");
    if (b.isZero() && n < 0) fail("divideByZero", "Division by zero");
    const uint64_t m = uint64_t(std::abs(n));
    const BigInt top = BigInt::power(b.top, m), bottom = BigInt::power(b.bottom, m);
    const Fraction r = n < 0 ? Fraction(bottom, top) : Fraction(top, bottom);
    return number(b.digits ? r.rounded(b.digits) : r);
  }
  if (b.isZero()) {
    if (e.sign() < 0) fail("divideByZero", "Division by zero");
    return number(0);
  }
  if (b.sign() < 0) {
    // (-b)^e = b^e * (-1)^k * (-1)^r with the whole part k of e; the square root of -1 is i.
    BigInt k, left;
    BigInt::divide(e.top, e.bottom, k, left);
    if (left.sign() < 0) k = k - BigInt(1), left = left + e.bottom;
    const ComplexFraction sign = k.isOdd() ? -1 : 1;
    if (e.bottom == BigInt(2)) return times(sign * ComplexFraction(0, 1), numberPower(-b, e));
    const Expr turned = make(Kind::Power, {}, "", {number(-1), number(Fraction(left, e.bottom))});
    return product({number(sign), numberPower(-b, e), turned});
  }
  // b^e = b^whole * (top * bottom^(q - 1))^(p / q) / bottom^p with the fraction p / q of the exponent.
  BigInt whole, part;
  BigInt::divide(e.top, e.bottom, whole, part);
  if (part.sign() < 0) whole = whole - BigInt(1), part = part + e.bottom;
  const Fraction fraction(part, e.bottom);
  const Expr out = numberPower(b, Fraction(whole));
  if (b.bottom.isOne()) return scaled(out->number, rootOf(b.top, fraction));
  int64_t p = 0, q = 0;
  if (!fraction.top.small(p) || !fraction.bottom.small(q) || q > 64)
    return times(out->number, make(Kind::Power, {}, "", {number(b), number(fraction)}));
  const Fraction scale = out->number.re / Fraction(BigInt::power(b.bottom, uint64_t(p)));
  return times(scale, rootOf(b.top * BigInt::power(b.bottom, uint64_t(q - 1)), fraction));
}

inline Expr numberPower(const ComplexFraction& b, const Fraction& e) {
  if (b.isReal()) return numberPower(b.re, e);
  if (e == Fraction(1, 2) && !b.digits()) {
    // sqrt(a + i * c) = sqrt((r + a) / 2) + i * sqrt((r - a) / 2) with r = |a + i * c|, when these roots are exact.
    const Expr r = numberPower(b.squaredSize(), e);
    if (isNumber(r)) {
      const Expr x = numberPower((r->number.re + b.re) / 2, e), y = numberPower((r->number.re - b.re) / 2, e);
      if (isNumber(x) && isNumber(y)) return number(ComplexFraction(x->number.re, b.im.sign() * y->number.re));
    }
  }
  if (!e.isInteger()) return make(Kind::Power, {}, "", {number(b), number(e)});
  int64_t n = 0;
  const size_t bits = std::max({b.re.top.bits(), b.re.bottom.bits(), b.im.top.bits(), b.im.bottom.bits()});
  if (!e.top.small(n) || double(bits) * std::abs(double(n)) > 4e6) fail("tooLarge", "A number has too many digits");
  ComplexFraction r = 1, x = n < 0 ? ComplexFraction(1) / b : b;
  for (uint64_t m = uint64_t(std::abs(n)); m; m >>= 1) {
    if (m & 1) r = r * x;
    if (m > 1) x = x * x;
  }
  return number(r);
}

inline Expr power(const Expr& base, const Expr& exponent) {
  if (isZero(exponent)) return number(1);
  if (isOne(exponent) || isOne(base)) return base;
  // exp(u)^n = exp(n * u) for a whole n, and for each n when u is real.
  if (isExp(base) && (isReal(base->args[0]) || (isNumber(exponent) && exponent->number.isInteger())))
    return function("exp", {product({base->args[0], exponent})});
  const auto isEven = [](const Expr& e) {
    return isNumber(e) && e->number.isInteger() && !e->number.re.top.isOdd() && !e->number.isZero();
  };
  if (base->kind == Kind::Function && base->name == "abs" && isNumber(exponent) && exponent->number.isInteger() &&
      isReal(base->args[0])) {
    // |u|^n = u^n for an even n, and u^(n - 1) * |u| for others, with a real u.
    if (isEven(exponent)) return power(base->args[0], exponent);
    const Expr even = number(exponent->number + (exponent->number.sign() > 0 ? -1 : 1));
    if (!isZero(even))
      return make(Kind::Product, {}, "", sorted({power(base->args[0], even), power(base, minus(exponent, even))}));
  }
  if (base->kind == Kind::Power && !(isRealNumber(exponent) && exponent->number.isInteger())) {
    // (u^2)^p = |u|^(2 * p) for a real u, and (u^a)^p = u^(a * p) for u >= 0 and a real a.
    const Expr &u = base->args[0], &a = base->args[1];
    if (isEven(a) && isReal(u)) return power(function("abs", {u}), product({a, exponent}));
    if (isNonNegative(u) && isReal(a)) return power(u, product({a, exponent}));
  }
  if (!isRealNumber(exponent)) return make(Kind::Power, {}, "", {base, exponent});
  const Fraction& e = exponent->number.re;
  if (isNumber(base)) return numberPower(base->number, e);
  if (base->kind == Kind::Power &&
      (e.isInteger() || (isRealNumber(base->args[0]) && base->args[0]->number.sign() > 0 && isReal(base->args[1]))))
    return power(base->args[0], product({base->args[1], exponent}));
  if (base->kind == Kind::Product) {
    if (e.isInteger()) {
      List f;
      for (const Expr& x : base->args) f.push_back(power(x, exponent));
      return product(f);
    }
    // The factors that are not negative go out of a root.
    List out, inside;
    for (const Expr& x : base->args) (isNonNegative(x) ? out : inside).push_back(x);
    if (!out.empty()) {
      for (Expr& x : out) x = power(x, exponent);
      if (!inside.empty()) out.push_back(power(product(inside), exponent));
      return product(out);
    }
  }
  if (base->kind == Kind::Sum) {
    Expr rest;
    const ComplexFraction c = content(base, rest, !e.isInteger());
    if (!c.isOne()) return product({numberPower(c, e), make(Kind::Power, {}, "", {rest, exponent})});
  }
  return make(Kind::Power, {}, "", {base, exponent});
}

// sin(k * pi / 12).
inline Expr sineOfTwelfth(int k) {
  k = ((k % 24) + 24) % 24;
  if (k > 12) return negative(sineOfTwelfth(k - 12));
  if (k > 6) k = 12 - k;
  const auto part = [](int64_t n, int64_t d) { return times(Fraction(1, d), root(number(n))); };
  return k == 0   ? number(0)
         : k == 1 ? minus(part(6, 4), part(2, 4))
         : k == 2 ? number(Fraction(1, 2))
         : k == 3 ? part(2, 2)
         : k == 4 ? part(3, 2)
         : k == 5 ? sum({part(6, 4), part(2, 4)})
                  : number(1);
}
// tan(k * pi / 12) for k from 0 to 5.
inline Expr tangentOfTwelfth(int k) {
  if (k == 1) return minus(number(2), root(number(3)));
  if (k == 5) return sum({number(2), root(number(3))});
  return quotient(sineOfTwelfth(k), sineOfTwelfth(k + 6));
}
// The k with u = sin(k * pi / 12) or tan(k * pi / 12), or -1.
inline int twelfthOf(const Expr& u, bool tangent) {
  for (int k = 0; k <= (tangent ? 5 : 6); ++k)
    if (equal(u, tangent ? tangentOfTwelfth(k) : sineOfTwelfth(k))) return k;
  return -1;
}
inline Expr twelfthsOfPi(int k) { return times(Fraction(k, 12), pi()); }
// The number of twelfths when e is such a multiple of pi.
inline bool twelfths(const Expr& e, int& k) {
  Expr rest;
  const ComplexFraction c = coefficient(e, rest) * 12;
  if (isZero(e)) return k = 0, true;
  if (rest->kind != Kind::Constant || !c.isInteger()) return false;
  int64_t n = 0;
  (c.re.top % BigInt(24)).small(n);
  return k = int(n), true;
}
Expr part(const Expr& e, bool imaginary);
Expr simplify(const Expr& e);
double value(const Expr& e);
using Symbols = std::map<std::string, Expr>;
void symbols(const Expr& e, Symbols& names);

// asin, acos and atan of the values that sin and tan have at multiples of pi / 12, and functions of their own inverse
// ones; null for others.
inline Expr ofInverse(const std::string& name, const Expr& x) {
  if (name == "asin" || name == "acos" || name == "atan") {
    int k = twelfthOf(x, name == "atan");
    if (k >= 0) return twelfthsOfPi(name == "acos" ? 6 - k : k);
    k = twelfthOf(negative(x), name == "atan");
    if (k >= 0) return twelfthsOfPi(name == "acos" ? 6 + k : -k);
    return nullptr;
  }
  if (x->kind != Kind::Function || x->args.size() != 1) return nullptr;
  const Expr& u = x->args[0];
  const auto square = [&] { return power(u, number(2)); };
  const std::string pair = name + " " + x->name;
  if (pair == "sin asin" || pair == "cos acos" || pair == "tan atan") return u;
  if (pair == "sin acos" || pair == "cos asin") return root(minus(number(1), square()));
  if (pair == "cos atan") return power(sum({square(), number(1)}), number(Fraction(-1, 2)));
  if (pair == "sin atan") return quotient(u, root(sum({square(), number(1)})));
  return nullptr;
}
// sin, cos and tan of u + k * pi / 2, and the functions of i * u; null for others.
inline Expr turned(const std::string& name, const Expr& x) {
  static const std::map<std::string, std::string> other = {{"sin", "sinh"}, {"cos", "cosh"}, {"tan", "tanh"},
                                                           {"sinh", "sin"}, {"cosh", "cos"}, {"tanh", "tan"}};
  const auto o = other.find(name);
  if (o == other.end()) return nullptr;
  Expr rest;
  const ComplexFraction c = coefficient(x, rest);
  if (c.re.isZero() && !c.im.isZero()) {
    const Expr r = function(o->second, {times(c.im, rest)});
    return name == "cos" || name == "cosh" ? r : times(ComplexFraction(0, 1), r);
  }
  if (x->kind != Kind::Sum || name.size() > 3) return nullptr;
  for (const Expr& t : x->args) {
    const ComplexFraction twice = coefficient(t, rest) * 2;
    if (rest->kind != Kind::Constant || !twice.isInteger()) continue;
    int64_t k = 0;
    (((twice.re.top % BigInt(4)) + BigInt(4)) % BigInt(4)).small(k);
    const Expr u = minus(x, t);
    if (name == "tan") return k % 2 ? negative(quotient(number(1), function(name, {u}))) : function(name, {u});
    if (name == "cos") ++k;  // cos(u) = sin(u + pi / 2)
    const Expr r = function(k % 2 ? "cos" : "sin", {u});
    return k % 4 < 2 ? r : negative(r);
  }
  return nullptr;
}
// The absolute value when it has another form.
inline Expr size(const Expr& x) {
  if (isNumber(x)) return root(number(x->number.squaredSize()));
  Expr rest;
  const ComplexFraction c = coefficient(x, rest);
  if (!c.isOne()) return product({size(number(c)), function("abs", {rest})});
  if (isNonNegative(x)) return x;
  if (x->kind == Kind::Function && x->name == "conj") return function("abs", x->args);
  if (x->kind == Kind::Function && x->name == "exp") return function("exp", {part(x->args[0], false)});
  if (x->kind == Kind::Power && isRealNumber(x->args[1]) && x->args[1]->number.isInteger() && isReal(x->args[0]))
    return power(function("abs", {x->args[0]}), x->args[1]);
  if (x->kind == Kind::Sum && !isReal(x)) {
    const Expr re = part(x, false), im = part(x, true);
    if (equal(sum({re, times(ComplexFraction(0, 1), im)}), x))
      return root(sum({power(re, number(2)), power(im, number(2))}));
  }
  return nullptr;
}
// The logarithm when it has another form.
inline Expr logarithm(const Expr& x) {
  if (x->kind == Kind::Function && x->name == "exp" && isReal(x->args[0])) return x->args[0];
  if (!isNumber(x) || x->number.digits()) return nullptr;
  const Fraction &re = x->number.re, &im = x->number.im;
  if (im.isZero() && re.sign() > 0)
    return re.top.isOne() ? negative(function("log", {number(Fraction(re.bottom))})) : nullptr;
  const Expr angle = function("atan2", {number(im), number(re)});
  if (angle->kind == Kind::Function || angle->kind == Kind::Sum) return nullptr;
  return sum({function("log", {size(x)}), times(ComplexFraction(0, 1), angle)});
}
// exp(u + i * pi * r) with -1 < r <= 1, or i^(2 * r) * exp(u) for a whole 2 * r; null when it is so already.
inline Expr withoutTurns(const Expr& e) {
  for (const Expr& x : e->kind == Kind::Sum ? e->args : List{e}) {
    Expr rest;
    const ComplexFraction c = coefficient(x, rest);
    if (rest->kind != Kind::Constant || c.isReal() || c.digits()) continue;
    const Fraction quarters = c.im + c.im;
    if (quarters.isInteger()) {
      int64_t k = 0;
      (((quarters.top % BigInt(4)) + BigInt(4)) % BigInt(4)).small(k);
      const Expr left = minus(e, times(ComplexFraction(0, c.im), rest));
      return times(numberPower(ComplexFraction(0, 1), Fraction(k))->number, function("exp", {left}));
    }
    // The whole number k of turns with -1 < c - 2 * k < 1.
    BigInt k, left;
    BigInt::divide(c.im.top + c.im.bottom, c.im.bottom + c.im.bottom, k, left);
    if (left.sign() < 0) k = k - BigInt(1);
    if (k.isZero()) return nullptr;
    return function("exp", {minus(e, times(ComplexFraction(0, Fraction(k + k)), rest))});
  }
  return nullptr;
}
// exp(u + c * log(v)) = v^c * exp(u) for a number c; null when there is no logarithm.
inline Expr withoutLogarithms(const Expr& x) {
  List left, out;
  for (const Expr& t : x->kind == Kind::Sum ? x->args : List{x}) {
    Expr rest;
    const ComplexFraction c = coefficient(t, rest);
    if (rest->kind == Kind::Function && rest->name == "log")
      out.push_back(power(rest->args[0], number(c)));
    else
      left.push_back(t);
  }
  if (out.empty()) return nullptr;
  if (!left.empty()) out.push_back(function("exp", {sum(left)}));
  return product(out);
}
inline Expr function(const std::string& name, const List& args) {
  static const std::set<std::string> odd = {"sin",   "tan",   "asin", "atan", "sinh", "tanh",
                                            "asinh", "atanh", "sign", "erf",  "erfi", "sinint"};
  static const std::set<std::string> even = {"cos", "cosh", "abs"};
  if (args.size() == 1) {
    const Expr& x = args[0];
    int k = 0;
    if (name == "sqrt") return root(x);
    if (name == "conj") return conjugate(x);
    if (name == "real" || name == "imag") return part(x, name == "imag");
    if ((odd.count(name) || even.count(name)) && startsNegative(x)) {
      const Expr r = function(name, {negative(x)});
      return odd.count(name) ? negative(r) : r;
    }
    if ((name == "sin" || name == "cos" || name == "tan") && twelfths(x, k)) {
      if (name != "tan") return sineOfTwelfth(name == "sin" ? k : k + 6);
      k %= 12;
      if (k > 6) return negative(tangentOfTwelfth(12 - k));
      if (k < 6) return tangentOfTwelfth(k);
    }
    if (const Expr r = ofInverse(name, x)) return r;
    if (const Expr r = turned(name, x)) return r;
    if (isZero(x)) {
      if (odd.count(name) || name == "abs") return x;
      if (name == "exp" || name == "cosh") return number(1);
      if (name == "log") fail("divideByZero", "The logarithm of 0 is not finite");
    }
    if (isOne(x) && name == "log") return number(0);
    if (isRealNumber(x) && name == "sign") return number(x->number.sign());
    if (name == "sign") {
      // The number of a product goes out.
      Expr rest;
      const ComplexFraction c = coefficient(x, rest);
      if (c.isReal() && !c.isOne()) return times(c.sign(), function(name, {rest}));
      if (c.re.isZero()) return times(ComplexFraction(0, c.sign()), isOne(rest) ? rest : function(name, {rest}));
    }
    if (name == "abs")
      if (const Expr r = size(x)) return r;
    if (name == "log")
      if (const Expr r = logarithm(x)) return r;
    if (name == "exp") {
      if (const Expr r = withoutLogarithms(x)) return r;
      if (const Expr r = withoutTurns(x)) return r;
    }
  }
  if (name == "atan2" && args.size() == 2) {
    Symbols names;
    symbols(args[0], names);
    symbols(args[1], names);
    // Of numbers, also of roots and pi.
    if (names.empty() && isReal(args[0]) && isReal(args[1])) {
      const double y = value(args[0]), x = value(args[1]);
      if (isZero(args[0])) return x < 0 ? pi() : number(0);
      if (isZero(args[1])) return times(Fraction(y < 0 ? -1 : 1, 2), pi());
      const Expr a = function("atan", {simplify(quotient(args[0], args[1]))});
      return x > 0 ? a : y > 0 ? sum({pi(), a}) : minus(a, pi());
    }
  }
  if (name == "piecewise") {
    // Conditions between numbers are decided.
    List left;
    for (size_t k = 0; k + 1 < args.size(); k += 2) {
      const Expr& c = args[k];
      if (c->kind != Kind::Relation) fail("badInput", "piecewise: each condition must compare two expressions");
      if (!isNumber(c->args[0]) || !isNumber(c->args[1])) {
        left.push_back(c);
        left.push_back(args[k + 1]);
        continue;
      }
      const int d = ComplexFraction::compare(c->args[0]->number, c->args[1]->number);
      if (c->name != "eq" && c->name != "ne" && !(isRealNumber(c->args[0]) && isRealNumber(c->args[1])))
        fail("notReal", "Complex numbers have no order");
      const std::string& r = c->name;
      if (!(r == "eq"   ? d == 0
            : r == "ne" ? d != 0
            : r == "lt" ? d < 0
            : r == "le" ? d <= 0
            : r == "gt" ? d > 0
                        : d >= 0))
        continue;
      if (left.empty()) return args[k + 1];
      left.push_back(args[k + 1]);  // the value for the rest
      return make(Kind::Function, {}, name, left);
    }
    if (args.size() % 2) left.push_back(args.back());
    if (left.size() == 1) return left[0];
    if (left.empty()) fail("noValue", "piecewise: no condition holds");
    return make(Kind::Function, {}, name, left);
  }
  return make(Kind::Function, {}, name, args);
}
inline Expr relation(const std::string& name, const Expr& a, const Expr& b) {
  return make(Kind::Relation, {}, name, {a, b});
}
// The same node with other arguments, in the form that they need.
inline Expr rebuilt(const Expr& e, const List& args) {
  switch (e->kind) {
    case Kind::Sum:
      return sum(args);
    case Kind::Product:
      return product(args);
    case Kind::Power:
      return power(args[0], args[1]);
    case Kind::Function:
      return function(e->name, args);
    case Kind::Relation:
      return relation(e->name, args[0], args[1]);
    default:
      return e;
  }
}
inline Expr mapped(const Expr& e, const std::function<Expr(const Expr&)>& f) {
  if (e->args.empty()) return e;
  List a;
  bool same = true;
  for (const Expr& x : e->args) {
    a.push_back(f(x));
    same = same && a.back() == x;
  }
  return same ? e : rebuilt(e, a);
}

// The symbols by their names.
inline void symbols(const Expr& e, Symbols& names) {
  if (e->kind == Kind::Symbol) names.emplace(e->name, e);
  for (const Expr& x : e->args) symbols(x, names);
}

// ---- complex values ----

// Whether e is known to have no value that is negative or not real.
inline bool isNonNegative(const Expr& e) {
  const auto all = [&] { return std::all_of(e->args.begin(), e->args.end(), isNonNegative); };
  switch (e->kind) {
    case Kind::Number:
      return e->number.isReal() && e->number.sign() >= 0;
    case Kind::Constant:
      return true;
    case Kind::Symbol:
      return e->assumption == Assumption::Positive;
    case Kind::Sum:
    case Kind::Product:
      return all();
    case Kind::Power: {
      const Expr& p = e->args[1];
      if (isRealNumber(p) && p->number.isInteger() && !p->number.re.top.isOdd() && isReal(e->args[0])) return true;
      return isNonNegative(e->args[0]) && isReal(p);
    }
    case Kind::Function:
      return e->name == "abs" || (e->name == "exp" && isReal(e->args[0]));
    default:
      return false;
  }
}
// The complex conjugate. It goes to the symbols, except through roots, logarithms and the like of values that can be
// negative or complex, whose conjugate is another one there.
inline Expr conjugate(const Expr& e) {
  const auto stays = [&] { return make(Kind::Function, {}, "conj", {e}); };
  switch (e->kind) {
    case Kind::Number:
      return e->number.isReal() ? e : number(e->number.conjugate());
    case Kind::Constant:
      return e;
    case Kind::Symbol:
      return e->assumption != Assumption::None ? e : stays();
    case Kind::Sum:
    case Kind::Product:
    case Kind::Relation:
      return mapped(e, conjugate);
    case Kind::Power: {
      const Expr &b = e->args[0], &p = e->args[1];
      if (isRealNumber(p) && (p->number.isInteger() || (isNumber(b) && !b->number.isReal())))
        return power(conjugate(b), p);
      if (isNonNegative(b)) return power(b, conjugate(p));
      if (!isRealNumber(p) || p->number.re.top.isOne()) return stays();
      // b^(n / q) = (b^(1 / q))^n, so that there is one form.
      return power(conjugate(power(b, number(Fraction(BigInt(1), p->number.re.bottom)))),
                   number(Fraction(p->number.re.top)));
    }
    case Kind::Function: {
      static const std::set<std::string> through = {"sin", "cos", "tan", "sinh", "cosh", "tanh", "exp", "sign"};
      static const std::set<std::string> real = {"abs", "real", "imag"};
      static const std::set<std::string> realOfReal = {"atan", "asinh", "atan2"};
      if (e->name == "conj") return e->args[0];
      if (through.count(e->name)) return mapped(e, conjugate);
      if (real.count(e->name) || (e->name == "log" && isNonNegative(e->args[0])) ||
          (realOfReal.count(e->name) && std::all_of(e->args.begin(), e->args.end(), isReal)))
        return e;
      return stays();
    }
  }
  return e;
}
// The real or the imaginary part.
inline Expr part(const Expr& e, bool imaginary) {
  if (isNumber(e)) return number(imaginary ? e->number.im : e->number.re);
  if (e->kind == Kind::Sum) return mapped(e, [&](const Expr& x) { return part(x, imaginary); });
  Expr rest;
  const ComplexFraction c = coefficient(e, rest);
  if (isReal(rest)) return times(imaginary ? c.im : c.re, rest);
  if (rest->kind == Kind::Product) {
    List real, others;
    for (const Expr& x : rest->args) (isReal(x) ? real : others).push_back(x);
    if (!real.empty()) {
      others.push_back(number(c));
      real.push_back(part(product(others), imaginary));
      return product(real);
    }
  }
  if (rest->kind == Kind::Function && rest->name == "exp") {
    // exp(u + i * v) = exp(u) * (cos(v) + i * sin(v))
    const Expr u = part(rest->args[0], false), v = part(rest->args[0], true);
    const Expr re = product({function("exp", {u}), function("cos", {v})}),
               im = product({function("exp", {u}), function("sin", {v})});
    return imaginary ? sum({times(c.re, im), times(c.im, re)}) : sum({times(c.re, re), times(-c.im, im)});
  }
  const auto of = [&](bool second) {
    const bool turned = rest->kind == Kind::Function && rest->name == "conj";
    const Expr r = make(Kind::Function, {}, second ? "imag" : "real", {turned ? rest->args[0] : rest});
    return turned && second ? negative(r) : r;
  };
  if (c.isReal()) return times(c, of(imaginary));
  return imaginary ? sum({times(c.re, of(true)), times(c.im, of(false))})
                   : sum({times(c.re, of(false)), times(-c.im, of(true))});
}

// ---- values ----

[[noreturn]] inline void noValue(const Expr& e) {
  Symbols names;
  symbols(e, names);
  fail("notNumeric",
       names.empty() ? "The expression has no value as a number"
                     : "The expression has the variable '" + names.begin()->second->name + "', so it is not a number");
}
inline double value(const Expr& e) {
  const auto arg = [&](size_t k) { return value(e->args.at(k)); };
  switch (e->kind) {
    case Kind::Number:
      if (!e->number.isReal()) fail("notReal", "The expression has a complex value");
      return e->number.re.value();
    case Kind::Constant:
      return 3.14159265358979323846;
    case Kind::Sum: {
      double s = 0;
      for (const Expr& x : e->args) s += value(x);
      return s;
    }
    case Kind::Product: {
      // A quotient has one rounding error, as in the program that it stands for.
      double top = 1, bottom = 1;
      for (const Expr& x : e->args) {
        if (isRealNumber(x)) {
          top *= Fraction(x->number.re.top).value();
          bottom *= Fraction(x->number.re.bottom).value();
        } else if (x->kind == Kind::Power && isRealNumber(x->args[1]) && x->args[1]->number.sign() < 0) {
          bottom *= value(power(x->args[0], number(-x->args[1]->number)));
        } else {
          top *= value(x);
        }
      }
      return top / bottom;
    }
    case Kind::Power:
      if (isNumber(e->args[1]) && e->args[1]->number == Fraction(1, 2)) return std::sqrt(arg(0));
      return std::pow(arg(0), arg(1));
    case Kind::Function: {
      static const std::map<std::string, double (*)(double)> known = {
          {"sin", std::sin},     {"cos", std::cos},   {"tan", std::tan},     {"asin", std::asin},
          {"acos", std::acos},   {"atan", std::atan}, {"sinh", std::sinh},   {"cosh", std::cosh},
          {"tanh", std::tanh},   {"exp", std::exp},   {"asinh", std::asinh}, {"acosh", std::acosh},
          {"atanh", std::atanh}, {"log", std::log},   {"abs", std::fabs},    {"erf", std::erf}};
      const auto f = known.find(e->name);
      if (f != known.end() && e->args.size() == 1) return f->second(arg(0));
      if (e->name == "atan2" && e->args.size() == 2) return std::atan2(arg(0), arg(1));
      if (e->args.size() == 1) {
        if (e->name == "erfi") return special::erfi(arg(0));
        if (e->name == "sinint") return special::sinint(arg(0)).real();
        if (e->name == "cosint" && arg(0) > 0) return special::cosint(arg(0)).real();
      }
      break;
    }
    default:
      break;
  }
  noValue(e);
}
// Whether a part of e has an imaginary part, or is a function for complex numbers.
inline bool isImaginary(const Expr& e) {
  if (isNumber(e)) return !e->number.isReal();
  if (e->kind == Kind::Function && (e->name == "conj" || e->name == "real" || e->name == "imag")) return true;
  return std::any_of(e->args.begin(), e->args.end(), isImaginary);
}
inline std::complex<double> complexValue(const Expr& e) {
  using C = std::complex<double>;
  if (!isImaginary(e)) {
    const double x = value(e);
    if (!std::isnan(x)) return x;  // else a root or logarithm of a negative number
  }
  const auto arg = [&](size_t k) { return complexValue(e->args.at(k)); };
  switch (e->kind) {
    case Kind::Number:
      return {e->number.re.value(), e->number.im.value()};
    case Kind::Sum: {
      C s = 0;
      for (const Expr& x : e->args) s += complexValue(x);
      return s;
    }
    case Kind::Product: {
      C p = 1;
      for (const Expr& x : e->args) p *= complexValue(x);
      return p;
    }
    case Kind::Power: {
      const C b = arg(0);
      if (isRealNumber(e->args[1])) {
        const Fraction& p = e->args[1]->number.re;
        int64_t n = 0;
        if (p == Fraction(1, 2)) return std::sqrt(b);
        if (p.isInteger() && p.top.small(n) && std::abs(n) <= 64) {
          C r = 1;
          for (int64_t k = 0; k < std::abs(n); ++k) r *= b;
          return n < 0 ? 1.0 / r : r;
        }
        return std::pow(b, p.value());
      }
      return std::pow(b, arg(1));
    }
    case Kind::Function: {
      static const std::map<std::string, C (*)(const C&)> known = {
          {"sin", std::sin<double>},     {"cos", std::cos<double>},     {"tan", std::tan<double>},
          {"asin", std::asin<double>},   {"acos", std::acos<double>},   {"atan", std::atan<double>},
          {"sinh", std::sinh<double>},   {"cosh", std::cosh<double>},   {"tanh", std::tanh<double>},
          {"asinh", std::asinh<double>}, {"acosh", std::acosh<double>}, {"atanh", std::atanh<double>},
          {"exp", std::exp<double>},     {"log", std::log<double>}};
      if (e->args.size() != 1) break;
      const auto f = known.find(e->name);
      if (f != known.end()) return f->second(arg(0));
      if (e->name == "abs") return std::abs(arg(0));
      if (e->name == "conj") return std::conj(arg(0));
      if (e->name == "real") return arg(0).real();
      if (e->name == "imag") return arg(0).imag();
      if (e->name == "sign") return arg(0) == 0.0 ? C(0) : arg(0) / std::abs(arg(0));
      break;
    }
    default:
      break;
  }
  noValue(e);
}

// ---- changes ----

// Products of sums, and positive integer powers of sums, as sums; with exponents also exp of a sum as a product.
inline Expr expandAll(const Expr& given, bool exponents) {
  const Expr e = mapped(given, [exponents](const Expr& x) { return expandAll(x, exponents); });
  if (exponents && isExp(e) && e->args[0]->kind == Kind::Sum) {
    List f;
    for (const Expr& x : e->args[0]->args) f.push_back(function("exp", {x}));
    return product(f);
  }
  const auto multiplied = [](const Expr& a, const Expr& b) {
    const List x = a->kind == Kind::Sum ? a->args : List{a}, y = b->kind == Kind::Sum ? b->args : List{b};
    Terms t;
    for (const Expr& p : x)
      for (const Expr& q : y) addTerms(t, product({p, q}), 1);
    if (t.size() > 200000) fail("tooLarge", "The expanded expression has too many terms");
    return fromTerms(t);
  };
  int64_t n = 0;
  if (e->kind == Kind::Power && e->args[0]->kind == Kind::Sum && isNumber(e->args[1]) &&
      e->args[1]->number.isInteger() && e->args[1]->number.re.top.small(n) && n > 1) {
    Expr r = e->args[0];
    for (int64_t k = 1; k < n; ++k) r = multiplied(r, e->args[0]);
    return r;
  }
  if (e->kind != Kind::Product) return e;
  Expr r = number(1);
  for (const Expr& x : e->args) r = multiplied(r, x);
  return r;
}

inline Expr expand(const Expr& e) { return expandAll(e, true); }

// Replaces the expressions from by to, all at the same time: whole subtrees, some terms of a sum, also with a common
// number, and some factors of a product.
inline Expr substitute(const Expr& e, const List& from, const List& to) {
  for (size_t k = 0; k < from.size(); ++k)
    if (equal(e, from[k])) return to[k];
  if (e->args.empty()) return e;
  for (size_t k = 0; k < from.size(); ++k) {
    const Expr& f = from[k];
    if (f->kind != e->kind || f->args.size() >= e->args.size()) continue;
    if (e->kind == Kind::Sum) {
      Terms all, part;
      addTerms(all, e, 1);
      addTerms(part, f, 1);
      const auto first = all.find(part.begin()->first);
      if (first == all.end()) continue;
      const ComplexFraction c = first->second / part.begin()->second;
      bool inside = true;
      for (const auto& p : part) {
        const auto at = all.find(p.first);
        inside = inside && at != all.end() && at->second == c * p.second;
        if (inside) all.erase(at);
      }
      if (inside) return sum({substitute(fromTerms(all), from, to), times(c, to[k])});
    } else if (e->kind == Kind::Product) {
      List left = e->args;
      bool inside = true;
      for (const Expr& x : f->args) {
        const auto at = std::find_if(left.begin(), left.end(), [&](const Expr& y) { return equal(x, y); });
        inside = inside && at != left.end();
        if (inside) left.erase(at);
      }
      if (inside) return product({substitute(product(left), from, to), to[k]});
    }
  }
  return mapped(e, [&](const Expr& x) { return substitute(x, from, to); });
}

// Whether substitute finds x in e.
inline bool hasPart(const Expr& e, const Expr& x) { return !equal(substitute(e, {x}, {symbol("el_other")}), e); }

inline Expr derivative(const Expr& e, const Expr& x) {
  if (equal(e, x)) return number(1);
  const auto d = [&](size_t k) { return derivative(e->args[k], x); };
  switch (e->kind) {
    case Kind::Sum: {
      List v;
      for (const Expr& t : e->args) v.push_back(derivative(t, x));
      return sum(v);
    }
    case Kind::Product: {
      List v;
      for (size_t k = 0; k < e->args.size(); ++k) {
        List f = e->args;
        f[k] = d(k);
        v.push_back(product(f));
      }
      return sum(v);
    }
    case Kind::Power: {
      const Expr &b = e->args[0], &p = e->args[1], db = d(0), dp = d(1);
      const Expr first = product({p, power(b, minus(p, number(1))), db});
      return isZero(dp) ? first : sum({first, product({e, function("log", {b}), dp})});
    }
    case Kind::Function: {
      Symbols names;
      symbols(e, names);
      if (std::none_of(names.begin(), names.end(), [&](const auto& n) { return equal(n.second, x); }) &&
          x->kind == Kind::Symbol)
        return number(0);
      if (e->args.size() == 1) {
        const Expr& u = e->args[0];
        const std::string& f = e->name;
        const auto one = number(1), square = power(u, number(2));
        Expr r;
        if (f == "sin") r = function("cos", {u});
        if (f == "cos") r = negative(function("sin", {u}));
        if (f == "tan") r = sum({one, power(e, number(2))});
        if (f == "exp") r = e;
        if (f == "log") r = power(u, number(-1));
        if (f == "sinh") r = function("cosh", {u});
        if (f == "cosh") r = function("sinh", {u});
        if (f == "tanh") r = minus(one, power(e, number(2)));
        if (f == "asin") r = power(minus(one, square), number(Fraction(-1, 2)));
        if (f == "acos") r = negative(power(minus(one, square), number(Fraction(-1, 2))));
        if (f == "atan") r = power(sum({one, square}), number(-1));
        if (f == "asinh") r = power(sum({one, square}), number(Fraction(-1, 2)));
        if (f == "acosh")
          r = product({power(minus(u, one), number(Fraction(-1, 2))), power(sum({u, one}), number(Fraction(-1, 2)))});
        if (f == "atanh") r = power(minus(one, square), number(-1));
        if (f == "erf" || f == "erfi")
          r = product({number(2), power(pi(), number(Fraction(-1, 2))),
                       function("exp", {f == "erf" ? negative(square) : square})});
        if (f == "abs" && isReal(u)) r = function("sign", {u});
        // Along a real variable, these parts can be taken before or after the derivative.
        if ((f == "conj" || f == "real" || f == "imag") && isReal(x)) return function(f, {d(0)});
        if (r) return product({r, d(0)});
      }
      if (e->name == "atan2") {
        const Expr &a = e->args[0], &b = e->args[1];
        return quotient(minus(product({b, d(0)}), product({a, d(1)})), sum({power(a, number(2)), power(b, number(2))}));
      }
      return make(Kind::Function, {}, "diff", {e, x});  // of a function without a formula
    }
    case Kind::Relation:
      return relation(e->name, d(0), d(1));
    default:
      return number(0);
  }
}

// ---- simplify ----

inline size_t weight(const Expr& e) {
  size_t w = 1;
  if (isNumber(e)) w = size_t(e->number.re.isInteger() ? 1 : 2) + size_t(e->number.isReal() ? 0 : 1);
  for (const Expr& x : e->args) w += weight(x);
  return w;
}
// The factor name(u)^2 of a term goes out; u is its argument, for each factor of the term in turn.
inline bool takeSquare(const Expr& term, const std::string& name, size_t& from, Expr& u, Expr& rest) {
  const List f = term->kind == Kind::Product ? term->args : List{term};
  for (; from < f.size(); ++from) {
    const Expr& x = f[from];
    if (x->kind != Kind::Power || x->args[0]->kind != Kind::Function || x->args[0]->name != name) continue;
    if (!isNumber(x->args[1]) || !x->args[1]->number.isInteger() || x->args[1]->number.re < 2) continue;
    List left = f;
    left[from] = power(x->args[0], number(x->args[1]->number - 2));
    u = x->args[0]->args[0];
    rest = product(left);
    ++from;
    return true;
  }
  return false;
}
// a * sin(u)^2 * r + b * cos(u)^2 * r = a * r + (b - a) * cos(u)^2 * r, as long as terms go away.
inline Expr joinSquares(const Expr& given) {
  const Expr e = mapped(given, joinSquares);
  if (e->kind != Kind::Sum) return e;
  Terms t;
  addTerms(t, e, 1);
  for (bool again = true; again;) {
    again = false;
    for (const char* name : {"sin", "cos"}) {
      const std::string other = name[0] == 's' ? "cos" : "sin";
      for (auto p = t.begin(); p != t.end() && !again; ++p) {
        Expr u, rest;
        for (size_t from = 0; !again && takeSquare(p->first, name, from, u, rest);) {
          const Expr partner = product({rest, power(function(other, {u}), number(2))});
          const ComplexFraction a = p->second;
          Terms next = t;
          next.erase(p->first);
          if (const auto q = t.find(partner); q != t.end()) {
            // The terms of the square with the smaller number go away.
            next.erase(q->first);
            addTerms(next, rest, a);
            addTerms(next, partner, q->second - a);
          } else if (const auto r = t.find(rest); r != t.end() && r->second == -a) {
            next.erase(r->first);  // r - r * sin(u)^2 = r * cos(u)^2
            addTerms(next, partner, -a);
          } else {
            continue;
          }
          for (auto q = next.begin(); q != next.end();) q = q->second.isZero() ? next.erase(q) : std::next(q);
          if (next.size() >= t.size()) continue;
          t = std::move(next);
          again = true;
        }
        if (again) break;
      }
      if (again) break;
    }
  }
  return fromTerms(t);
}
// The factors that all terms of a sum have go in front of it.
inline Expr commonFactors(const Expr& given) {
  const Expr e = mapped(given, commonFactors);
  if (e->kind != Kind::Sum) return e;
  std::map<Expr, Fraction, Less> common;
  bool first = true;
  for (const Expr& term : e->args) {
    std::map<Expr, Fraction, Less> own;
    for (const Expr& x : term->kind == Kind::Product ? term->args : List{term}) {
      if (isNumber(x)) continue;
      const bool p = x->kind == Kind::Power && isRealNumber(x->args[1]);
      own[p ? x->args[0] : x] = p ? x->args[1]->number.re : Fraction(1);
    }
    if (first) {
      common = own;
    } else {
      for (auto c = common.begin(); c != common.end();) {
        const auto o = own.find(c->first);
        if (o == own.end() || o->second.sign() != c->second.sign()) {
          c = common.erase(c);
          continue;
        }
        if ((o->second < c->second) == (c->second.sign() > 0)) c->second = o->second;
        ++c;
      }
    }
    first = false;
  }
  if (common.empty()) return e;
  List outside, inverse;
  for (const auto& c : common) {
    outside.push_back(power(c.first, number(c.second)));
    inverse.push_back(power(c.first, number(-c.second)));
  }
  List inside;
  for (const Expr& term : e->args) {
    List f = inverse;
    f.push_back(term);
    inside.push_back(product(f));
  }
  outside.push_back(sum(inside));
  return product(outside);
}
// One exp for all in a product.
inline Expr joinExponentials(const Expr& given) {
  const Expr e = mapped(given, joinExponentials);
  if (e->kind != Kind::Product) return e;
  List u, others;
  for (const Expr& x : e->args) isExp(x) ? u.push_back(x->args[0]) : others.push_back(x);
  if (u.size() < 2) return e;
  others.push_back(function("exp", {sum(u)}));
  return product(others);
}
// The number of operations in the text of e.
inline size_t operations(const Expr& e) {
  size_t n = 0;
  const auto ofNumber = [](const ComplexFraction& c) {
    const auto part = [](const Fraction& f) { return size_t(f.isInteger() ? 0 : 1); };
    return part(c.re) + part(c.im) + size_t(c.isReal() ? 0 : c.re.isZero() ? 1 : 2);
  };
  switch (e->kind) {
    case Kind::Number:
      return ofNumber(e->number) + size_t(e->number.sign() < 0);
    case Kind::Constant:
    case Kind::Symbol:
      return 0;
    case Kind::Sum: {
      size_t negatives = 0;
      for (const Expr& x : e->args) {
        const bool below = startsNegative(x) && x->kind != Kind::Sum;
        negatives += below;
        n += 1 + operations(below ? negative(x) : x);
      }
      return n - 1 + size_t(negatives == e->args.size());
    }
    case Kind::Product: {
      Expr rest;
      const ComplexFraction c = coefficient(e, rest);
      const Fraction size = c.isReal() && c.sign() < 0 ? -c.re : c.re;
      if (c.sign() < 0) ++n;
      if (!c.isReal())
        n += ofNumber(c) + 1;
      else if (!size.isOne())
        n += size.top.isOne() || size.isInteger() ? 1 : 2;
      size_t top = 0;
      for (const Expr& x : rest->kind == Kind::Product ? rest->args : List{rest}) {
        const bool below = x->kind == Kind::Power && isRealNumber(x->args[1]) && x->args[1]->number.sign() < 0;
        top += !below;
        n += operations(x) + size_t(below ? 0 : 1);
      }
      if (top) return n - 1;
      return c.isReal() && !size.top.isOne() ? n - 1 : n;  // a whole numerator needs no product
    }
    case Kind::Power: {
      const Expr& p = e->args[1];
      n = operations(e->args[0]);
      if (!isRealNumber(p)) return n + 1 + operations(p);
      const Fraction f = p->number.sign() < 0 ? -p->number.re : p->number.re;
      return n + size_t(p->number.sign() < 0) + size_t(f.isOne() ? 0 : f.isInteger() ? 1 : f == Fraction(1, 2) ? 1 : 2);
    }
    default:
      n = 1;
      for (const Expr& x : e->args) n += operations(x);
      return n;
  }
}

inline size_t functions(const Expr& e) {
  size_t n = e->kind == Kind::Function;
  for (const Expr& x : e->args) n += functions(x);
  return n;
}

// An expression as a quotient of two polynomials without a common divisor. Their variables are symbols, functions,
// roots, and exponentials: all roots of one base are powers of one of them, and so are all exp(c * u) with rational
// numbers c. With trigonometric set, the functions sin, cos, tan, sinh, cosh and tanh are exponentials too (Euler's
// formula), so that all their identities hold on their own.
class Quotient {
 public:
  static constexpr int MaxPower = 200;

  // The forms of e as a quotient, for the caller to compare.
  static List forms(const Expr& e, bool trigonometric) {
    try {
      return Quotient(e, trigonometric).all();
    } catch (const PolynomialWork::Exceeded&) {
      return {};
    }
  }
  // The numerator and the denominator of e as sums of powers, or false when they are too long.
  static bool parts(const Expr& e, Expr& top, Expr& bottom) {
    try {
      Quotient q(e, false);
      top = q.plain(q.m_value.top), bottom = q.plain(q.m_value.bottom);
      return true;
    } catch (const PolynomialWork::Exceeded&) {
      return false;
    }
  }
  // The factors of e, each as often as it is there: a number that is not 1, those of the numerator, and the inverse
  // ones of the denominator. Null when they need too many steps.
  static bool factors(const Expr& e, int64_t limit, List& out) {
    try {
      Quotient q(e, false, limit);
      out.clear();
      if (q.m_value.top.isZero()) return out = {number(0)}, true;
      ComplexFraction c = q.m_value.top.terms().begin()->second / q.m_value.bottom.terms().begin()->second;
      List all;
      for (const bool below : {false, true}) {
        const Polynomial& p = below ? q.m_value.bottom : q.m_value.top;
        PolynomialFactors::List f = PolynomialFactors::of(p, q.m_work);
        // By degree, and then by the numbers of the terms: x - 1, x + 1, x^2 + 1.
        const auto degree = [](const Polynomial& x) {
          int d = 0;
          for (const auto& t : x.terms()) d = std::max(d, std::accumulate(t.first.begin(), t.first.end(), 0));
          return d;
        };
        std::sort(f.begin(), f.end(), [&](const auto& a, const auto& b) {
          const int m = degree(a.first), n = degree(b.first);
          if (m != n) return m < n;
          const auto &s = a.first.terms(), &t = b.first.terms();
          for (auto i = s.begin(), j = t.begin(); i != s.end() && j != t.end(); ++i, ++j) {
            if (i->first != j->first) return i->first > j->first;
            if (const int k = ComplexFraction::compare(i->second, j->second)) return k < 0;
          }
          return s.size() < t.size();
        });
        for (const auto& x : f) {
          ComplexFraction first = x.first.terms().begin()->second;
          Expr own = q.plain(x.first), rest;
          // The first term of the text is a positive one.
          if (own->kind == Kind::Sum && coefficient(firstTerm(own), rest).sign() < 0)
            own = negative(own), first = -first;
          int count = x.second;
          if (x.first.terms().size() == 1)  // sqrt(x) * sqrt(x) is one factor x
            for (size_t v = 0; v < q.m_variables.size(); ++v)
              if (const Variable& own = q.m_variables[v]; x.first.degree(v) && !own.exponential && own.parts > 1)
                for (; count >= own.parts; count -= int(own.parts))
                  all.push_back(below ? sym::power(own.base, number(-1)) : own.base);
          for (int k = 0; k < count; ++k) {
            c = below ? c * first : c / first;
            all.push_back(below ? sym::power(own, number(-1)) : own);
          }
        }
      }
      if (!c.isOne() || all.empty()) out.push_back(number(c));
      out.insert(out.end(), all.begin(), all.end());
      return true;
    } catch (const PolynomialWork::Exceeded&) {
      return false;
    }
  }
  // The expression with exponentials for these functions, or with functions of sums of angles for exponentials; null
  // when it is too long.
  static Expr withExponentials(const Expr& e) {
    return written(e, [](Quotient& q, const Polynomial& p, const Polynomial::Exponents&) { return q.plain(p); });
  }
  static Expr withAngles(const Expr& e) {
    return written(e, [](Quotient& q, const Polynomial& p, const Polynomial::Exponents& middle) {
      return q.inAngles(q.shifted(p, middle));
    });
  }

 private:
  template <typename F>
  static Expr written(const Expr& e, const F& write) {
    try {
      Quotient q(e, true);
      if (q.m_value.top.isZero()) return number(0);
      const Polynomial::Exponents middle = q.middle();
      const Expr bottom = write(q, q.m_value.bottom, middle);
      return isZero(bottom) ? nullptr : quotient(write(q, q.m_value.top, middle), bottom);
    } catch (const PolynomialWork::Exceeded&) {
      return nullptr;
    }
  }
  struct Variable {
    Expr base;         // u of exp(u / parts), or the base of base^(1 / parts)
    bool exponential;  // of exp(u / parts)
    int64_t parts = 1;
  };
  struct Value {
    Polynomial top, bottom;
  };
  enum class Form { Angles, Cosines, Sines };

  static Expr firstTerm(const Expr& sum);  // of its text
  Quotient(const Expr& e, bool trigonometric, int64_t limit = 40000) : m_trigonometric(trigonometric), m_work{limit} {
    find(e);
    if (m_variables.size() > 40) throw PolynomialWork::Exceeded();
    m_value = convert(e);
  }

  // ---- the variables ----

  size_t place(const Expr& base, bool exponential, const BigInt& parts) {
    const auto at = m_places.emplace(std::make_pair(exponential, base), m_variables.size());
    if (at.second) m_variables.push_back({base, exponential});
    Variable& v = m_variables[at.first->second];
    int64_t n = 0;
    if (!(BigInt(v.parts) / BigInt::gcd(BigInt(v.parts), parts) * parts).small(n) || n > MaxPower)
      throw PolynomialWork::Exceeded();
    v.parts = n;
    return at.first->second;
  }
  // The function as exponentials: the exponent for exp, or i * u for sin(u), cos(u) and tan(u).
  bool isExponential(const Expr& e, Expr& exponent) const {
    if (e->kind != Kind::Function || e->args.size() != 1) return false;
    const std::string& f = e->name;
    if (f == "exp") return exponent = e->args[0], true;
    if (!m_trigonometric) return false;
    if (f == "sin" || f == "cos" || f == "tan") return exponent = product({imaginaryUnit(), e->args[0]}), true;
    if (f == "sinh" || f == "cosh" || f == "tanh") return exponent = e->args[0], true;
    return false;
  }
  static List termsOf(const Expr& e) {
    const Expr wide = expandAll(e, false);
    return wide->kind == Kind::Sum ? wide->args : List{wide};
  }
  void find(const Expr& e) {
    Expr u;
    if (isNumber(e)) {
      if (e->number.digits()) throw PolynomialWork::Exceeded();  // decimal numbers have no common divisors
    } else if (e->kind == Kind::Sum || e->kind == Kind::Product) {
      for (const Expr& x : e->args) find(x);
    } else if (e->kind == Kind::Power && isRealNumber(e->args[1])) {
      if (e->args[1]->number.isInteger())
        find(e->args[0]);
      else
        place(e->args[0], false, e->args[1]->number.re.bottom);
    } else if (isExponential(e, u)) {
      for (const Expr& x : termsOf(u)) {
        Expr own;
        const Fraction c = multiple(x, own);
        place(own, true, c.bottom);
      }
    } else {
      place(e, false, BigInt(1));
    }
  }

  // ---- arithmetic ----

  Polynomial constant(const ComplexFraction& c) const { return Polynomial(c, m_variables.size()); }
  Polynomial monomial(const Polynomial::Exponents& e) const {
    Polynomial p;
    p.add(e, 1);
    return p;
  }
  Value plus(const Value& a, const Value& b) {
    if (a.bottom == b.bottom) return reduced(Polynomial::sum(a.top, b.top, 1, m_work), a.bottom, a.bottom);
    const Polynomial g = Polynomial::gcd(a.bottom, b.bottom, m_work), p = Polynomial::quotient(a.bottom, g, m_work),
                     q = Polynomial::quotient(b.bottom, g, m_work);
    return reduced(
        Polynomial::sum(Polynomial::product(a.top, q, m_work), Polynomial::product(b.top, p, m_work), 1, m_work),
        Polynomial::product(a.bottom, q, m_work), g);
  }
  // A divisor of both can only be one of part.
  Value reduced(const Polynomial& top, const Polynomial& bottom, const Polynomial& part) {
    if (top.isZero()) return {top, constant(1)};
    const Polynomial g = Polynomial::gcd(top, part, m_work);
    return {Polynomial::quotient(top, g, m_work), Polynomial::quotient(bottom, g, m_work)};
  }
  Value times(const Value& a, const Value& b) {
    const Value p = reduced(a.top, b.bottom, b.bottom), q = reduced(b.top, a.bottom, a.bottom);
    return {Polynomial::product(p.top, q.top, m_work), Polynomial::product(p.bottom, q.bottom, m_work)};
  }
  // exp(sign * u).
  Value exponential(const Expr& u, int sign) {
    Polynomial::Exponents top(m_variables.size()), bottom(m_variables.size());
    for (const Expr& x : termsOf(u)) {
      Expr own;
      const Fraction c = multiple(x, own);
      shift(m_places.at({true, own}), c * Fraction(sign), top, bottom);
    }
    return {monomial(top), monomial(bottom)};
  }
  void shift(size_t v, const Fraction& c, Polynomial::Exponents& top, Polynomial::Exponents& bottom) const {
    int64_t n = 0;
    const Fraction m = c * Fraction(m_variables[v].parts);
    if (!m.isInteger() || !m.top.small(n) || std::abs(n) > MaxPower) throw PolynomialWork::Exceeded();
    (n < 0 ? bottom : top)[v] += int(std::abs(n));
  }
  Value convert(const Expr& e) {
    Expr u;
    if (isNumber(e)) return {constant(e->number), constant(1)};
    if (e->kind == Kind::Sum) {
      Value r{Polynomial(), constant(1)};
      for (const Expr& x : e->args) r = plus(r, convert(x));
      return r;
    }
    if (e->kind == Kind::Product) {
      Value r{constant(1), constant(1)};
      for (const Expr& x : e->args) r = times(r, convert(x));
      return r;
    }
    if (e->kind == Kind::Power && isRealNumber(e->args[1])) {
      const Fraction& p = e->args[1]->number.re;
      int64_t n = 0;
      if (p.isInteger()) {
        if (!p.top.small(n) || std::abs(n) > MaxPower) throw PolynomialWork::Exceeded();
        Value r = convert(e->args[0]);
        if (n < 0) std::swap(r.top, r.bottom);
        if (r.bottom.isZero()) fail("divideByZero", "Division by zero");
        return {Polynomial::power(r.top, int(std::abs(n)), m_work),
                Polynomial::power(r.bottom, int(std::abs(n)), m_work)};
      }
      Polynomial::Exponents top(m_variables.size()), bottom(m_variables.size());
      shift(m_places.at({false, e->args[0]}), p, top, bottom);
      return {monomial(top), monomial(bottom)};
    }
    if (isExponential(e, u)) {
      Value a = exponential(u, 1);
      if (e->name == "exp") return a;
      const Value b = exponential(u, -1);
      const bool circle = e->name.size() == 3;  // sin, cos and tan
      const ComplexFraction i = circle ? ComplexFraction(0, 1) : ComplexFraction(1), half(Fraction(1, 2));
      Value minus = b;
      minus.top = minus.top.scaled(-1);
      Value sine = plus(a, minus), cosine = plus(a, b);
      sine.top = sine.top.scaled(half / i);
      cosine.top = cosine.top.scaled(half);
      if (e->name[0] == 's') return sine;
      if (e->name[0] == 'c') return cosine;
      if (cosine.top.isZero()) fail("divideByZero", "Division by zero");
      std::swap(cosine.top, cosine.bottom);
      return times(sine, cosine);
    }
    Polynomial::Exponents top(m_variables.size()), bottom(m_variables.size());
    const size_t v = m_places.at({false, e});
    top[v] = int(m_variables[v].parts);
    return {monomial(top), constant(1)};
  }

  // ---- back to expressions ----

  // Variable v to the power n / 2.
  Expr powerOf(size_t v, int n) const {
    const Variable& x = m_variables[v];
    const Fraction p(BigInt(n), BigInt(2 * x.parts));
    return x.exponential ? function("exp", {sym::times(p, x.base)}) : sym::power(x.base, number(p));
  }
  Expr plain(const Polynomial& p) const {
    List terms;
    for (const auto& t : p.terms()) {
      List f{number(t.second)};
      for (size_t v = 0; v < t.first.size(); ++v)
        if (t.first[v]) f.push_back(powerOf(v, 2 * t.first[v]));
      terms.push_back(sym::product(f));
    }
    return sym::sum(terms);
  }
  // The terms with doubled exponents of the exponentials, moved so that the exponents of the denominator are symmetric.
  using Shifted = std::vector<std::pair<Polynomial::Exponents, ComplexFraction>>;
  Shifted shifted(const Polynomial& p, const Polynomial::Exponents& middle) const {
    Shifted r;
    for (const auto& t : p.terms()) {
      Polynomial::Exponents e = t.first;
      for (size_t v = 0; v < e.size(); ++v) e[v] = 2 * e[v] - middle[v];
      r.emplace_back(std::move(e), t.second);
    }
    return r;
  }
  // The angle for the exponent u: u = i * angle when circle is set.
  static Expr angle(const Expr& u, bool& circle) {
    const auto imaginary = [](const Expr& x) {
      Expr rest;
      const ComplexFraction c = coefficient(x, rest);
      return c.re.isZero() && !c.im.isZero();
    };
    const List t = u->kind == Kind::Sum ? u->args : List{u};
    circle = std::all_of(t.begin(), t.end(), imaginary);
    return circle ? expandAll(sym::product({number(ComplexFraction(0, -1)), u}), false) : u;
  }
  Expr back(const Shifted& terms, const Polynomial::Exponents& units, Form form) {
    return form == Form::Angles ? inAngles(terms) : inPowers(terms, units, form == Form::Sines);
  }
  // Pairs of exp(u) and exp(-u) as functions of u: a * exp(u) + b * exp(-u) = (a + b) * cosh(u) + (a - b) * sinh(u);
  // also pairs of exp(v + i * w) and exp(v - i * w), with the factor exp(v).
  Expr inAngles(const Shifted& terms) const {
    std::vector<char> circles(m_variables.size());
    for (size_t v = 0; v < circles.size(); ++v) {
      bool circle = false;
      if (m_variables[v].exponential) angle(m_variables[v].base, circle);
      circles[v] = circle;
    }
    std::map<Polynomial::Exponents, ComplexFraction> left(terms.begin(), terms.end());
    List r;
    while (!left.empty()) {
      const auto a = *left.begin();
      left.erase(left.begin());
      List others, exponents, real, turns;
      Polynomial::Exponents opposite = a.first, conjugate = a.first;
      for (size_t v = 0; v < opposite.size(); ++v) {
        if (!opposite[v]) continue;
        if (!m_variables[v].exponential) {
          others.push_back(powerOf(v, opposite[v]));
          continue;
        }
        const Expr u = sym::times(Fraction(BigInt(opposite[v]), BigInt(2 * m_variables[v].parts)), m_variables[v].base);
        exponents.push_back(u);
        (circles[v] ? turns : real).push_back(u);
        opposite[v] = -opposite[v];
        if (circles[v]) conjugate[v] = -conjugate[v];
      }
      auto b = exponents.empty() ? left.end() : left.find(opposite);
      Expr u = sym::sum(exponents);
      if (b == left.end() && !turns.empty() && !real.empty()) {
        b = left.find(conjugate);
        if (b != left.end()) u = sym::sum(turns), others.push_back(function("exp", {sym::sum(real)}));
      }
      const Expr rest = sym::product(others);
      if (b == left.end()) {
        r.push_back(sym::product({number(a.second), rest, function("exp", {u})}));
        continue;
      }
      bool circle = false;
      const Expr x = angle(u, circle);
      const ComplexFraction i = circle ? ComplexFraction(0, 1) : ComplexFraction(1);
      r.push_back(sym::product({number(a.second + b->second), rest, function(circle ? "cos" : "cosh", {x})}));
      r.push_back(sym::product({number(i * (a.second - b->second)), rest, function(circle ? "sin" : "sinh", {x})}));
      left.erase(b);
    }
    return sym::sum(r);
  }
  // As powers of the functions of single angles: exp(n * u) = (cosh(u) + sinh(u))^n, where the squares of sinh, or of
  // cosh with sines set, go away.
  Expr inPowers(const Shifted& terms, const Polynomial::Exponents& units, bool sines) {
    const size_t n = m_variables.size();
    std::vector<Expr> angles(n);
    std::vector<char> circles(n);
    for (size_t v = 0; v < n; ++v)
      if (m_variables[v].exponential && units[v]) {
        bool circle = false;
        angles[v] = angle(sym::times(Fraction(BigInt(units[v]), BigInt(2 * m_variables[v].parts)), m_variables[v].base),
                          circle);
        circles[v] = circle;
      }
    // The variables n + v are the sines, and v the cosines.
    std::map<std::pair<size_t, int>, Polynomial> powers;
    const std::function<const Polynomial&(size_t, int)> powerFor = [&](size_t v, int k) -> const Polynomial& {
      const auto at = powers.find({v, k});
      if (at != powers.end()) return at->second;
      Polynomial r;
      if (k == 0) {
        r = Polynomial(1, 2 * n);
      } else {
        const ComplexFraction i = circles[v] ? ComplexFraction(0, 1) : ComplexFraction(1);
        Polynomial::Exponents c(2 * n), s(2 * n);
        c[v] = 1, s[n + v] = 1;
        Polynomial step;
        step.add(c, 1);
        step.add(s, k > 0 ? i : -i);
        r = withoutSquares(Polynomial::product(powerFor(v, k > 0 ? k - 1 : k + 1), step, m_work), v, circles[v], sines);
      }
      return powers[{v, k}] = r;
    };
    Polynomial all;
    for (const auto& t : terms) {
      Polynomial::Exponents e(2 * n);
      for (size_t v = 0; v < n; ++v)
        if (!m_variables[v].exponential) e[v] = t.first[v] / 2;
      Polynomial p;
      p.add(e, t.second);
      for (size_t v = 0; v < n; ++v)
        if (m_variables[v].exponential && t.first[v])
          p = Polynomial::product(p, powerFor(v, t.first[v] / units[v]), m_work);
      all = Polynomial::sum(all, p, 1, m_work);
    }
    List r;
    for (const auto& t : all.terms()) {
      List f{number(t.second)};
      for (size_t v = 0; v < 2 * n; ++v) {
        if (!t.first[v]) continue;
        const size_t k = v % n;
        f.push_back(!m_variables[k].exponential ? powerOf(k, 2 * t.first[v])
                                                : sym::power(function(v < n        ? circles[k] ? "cos" : "cosh"
                                                                      : circles[k] ? "sin"
                                                                                   : "sinh",
                                                                      {angles[k]}),
                                                             number(t.first[v])));
      }
      r.push_back(sym::product(f));
    }
    return sym::sum(r);
  }
  // cos^2 = 1 - sin^2 and cosh^2 = 1 + sinh^2, or the other way.
  Polynomial withoutSquares(const Polynomial& p, size_t v, bool circle, bool sines) {
    const size_t n = m_variables.size(), away = sines ? v : n + v, kept = sines ? n + v : v;
    Polynomial left = p, r;
    while (!left.isZero()) {
      Polynomial next;
      m_work.use(left.terms().size());
      for (const auto& t : left.terms()) {
        if (t.first[away] < 2) {
          r.add(t.first, t.second);
          continue;
        }
        Polynomial::Exponents e = t.first;
        e[away] -= 2;
        const ComplexFraction one = circle || sines ? t.second : -t.second;
        next.add(e, one);
        e[kept] += 2;
        next.add(e, circle ? -t.second : t.second);
      }
      left = std::move(next);
    }
    return r;
  }

  // Twice the middle of the exponents of each exponential in the denominator.
  Polynomial::Exponents middle() const {
    Polynomial::Exponents r(m_variables.size());
    for (size_t v = 0; v < r.size(); ++v) {
      if (!m_variables[v].exponential) continue;
      int least = m_value.bottom.terms().begin()->first[v], most = least;
      for (const auto& t : m_value.bottom.terms()) {
        least = std::min(least, t.first[v]);
        most = std::max(most, t.first[v]);
      }
      r[v] = least + most;
    }
    return r;
  }
  List all() {
    List r;
    if (m_value.top.isZero()) return {number(0)};
    if (!m_trigonometric) {
      const Expr p = plain(m_value.top), q = plain(m_value.bottom);
      if (!isZero(q)) r.push_back(quotient(p, q));
      withoutRoots(r);
      return r;
    }
    const size_t n = m_variables.size();
    const Polynomial::Exponents middle = this->middle();
    Polynomial::Exponents units(n);
    const Shifted top = shifted(m_value.top, middle), bottom = shifted(m_value.bottom, middle);
    for (const Shifted* p : {&top, &bottom})
      for (const auto& t : *p)
        for (size_t v = 0; v < n; ++v)
          if (m_variables[v].exponential) units[v] = std::gcd(units[v], t.first[v]);
    List tops, bottoms;
    const auto both = [&](Form f) {
      tops.push_back(back(top, units, f));
      bottoms.push_back(back(bottom, units, f));
    };
    for (const Form f : {Form::Angles, Form::Cosines, Form::Sines}) both(f);
    if (std::any_of(units.begin(), units.end(), [](int u) { return u > 0 && u % 4 == 0; })) {
      // Also with squares of the functions of half the angle.
      for (int& u : units) u = u % 4 == 0 ? u / 2 : u;
      for (const Form f : {Form::Cosines, Form::Sines}) both(f);
    }
    for (const Expr& p : tops)
      for (const Expr& q : bottoms)
        if (!isZero(q)) r.push_back(quotient(p, q));
    return r;
  }

  // A denominator of numbers with square roots times its conjugates: 1 / (sqrt(2) + 1) = sqrt(2) - 1.
  void withoutRoots(List& r) {
    std::vector<size_t> roots;
    for (size_t v = 0; v < m_variables.size(); ++v) {
      if (m_value.bottom.degree(v) == 0) continue;
      if (m_variables[v].exponential || !isRealNumber(m_variables[v].base) || m_variables[v].parts != 2) return;
      roots.push_back(v);
    }
    if (roots.empty()) return;
    Polynomial top = m_value.top, bottom = m_value.bottom;
    for (const size_t v : roots) {
      const auto reduced = [&](const Polynomial& p) {
        Polynomial q;
        for (const auto& t : p.terms()) {
          Polynomial::Exponents e = t.first;
          ComplexFraction c = t.second;
          for (; e[v] > 1; e[v] -= 2) c = c * m_variables[v].base->number;
          q.add(e, c);
        }
        return q;
      };
      bottom = reduced(bottom);
      Polynomial other;
      for (const auto& t : bottom.terms()) other.add(t.first, t.first[v] ? -t.second : t.second);
      top = Polynomial::product(top, other, m_work);
      bottom = reduced(Polynomial::product(bottom, other, m_work));
    }
    const Expr q = plain(bottom);
    if (!isZero(q)) r.push_back(quotient(plain(top), q));
  }

  bool m_trigonometric;
  PolynomialWork m_work;
  std::vector<Variable> m_variables;
  struct Before {
    bool operator()(const std::pair<bool, Expr>& a, const std::pair<bool, Expr>& b) const {
      return a.first != b.first ? a.first < b.first : compare(a.second, b.second) < 0;
    }
  };
  std::map<std::pair<bool, Expr>, size_t, Before> m_places;
  Value m_value;
};

// sin(u)^n / cos(u)^n = tan(u)^n in products, and tanh in the same way.
inline Expr joinTangents(const Expr& given) {
  const Expr e = mapped(given, joinTangents);
  if (e->kind != Kind::Product) return e;
  List f = e->args;
  for (const char* name : {"sin", "sinh"}) {
    const std::string sine = name, cosine = "cos" + sine.substr(3), tangent = "tan" + sine.substr(3);
    const auto parts = [](const Expr& x, const std::string& own, Expr& u, Fraction& n) {
      const Expr b = x->kind == Kind::Power && isRealNumber(x->args[1]) ? x->args[0] : x;
      if (b->kind != Kind::Function || b->name != own) return false;
      n = b == x ? Fraction(1) : x->args[1]->number.re;
      return u = b->args[0], true;
    };
    for (Expr& a : f)
      for (Expr& b : f) {
        Expr u, v;
        Fraction n, m;
        if (!parts(a, sine, u, n) || !parts(b, cosine, v, m) || !equal(u, v) || m != -n || !n.isInteger()) continue;
        a = power(function(tangent, {u}), number(n));
        b = number(1);
      }
  }
  return product(f);
}

// The form with the fewest operations, and then with the fewest functions. The arguments of functions are simplified
// first.
inline Expr simplify(const Expr& given) {
  const std::function<Expr(const Expr&)> inner = [&](const Expr& x) {
    return x->kind == Kind::Function ? mapped(x, simplify) : mapped(x, inner);
  };
  const Expr e = inner(given);
  if (e->kind == Kind::Relation) return mapped(e, simplify);
  Expr best = e;
  const auto cost = [](const Expr& x) { return std::make_tuple(operations(x), functions(x), weight(x)); };
  auto least = cost(e);
  const auto offer = [&](const Expr& x) {
    const auto own = cost(x);
    if (own < least) best = x, least = own;
    return x;
  };
  const Expr wide = offer(expand(e));
  for (const Expr& x : {e, wide}) {
    const Expr joined = offer(joinSquares(x));
    const Expr again = offer(joinSquares(expand(joined)));
    offer(commonFactors(joined));
    offer(joinSquares(commonFactors(again)));
    offer(joinExponentials(joined));
    offer(joinExponentials(again));
  }
  for (const bool trigonometric : {false, true})
    for (const Expr& x : Quotient::forms(e, trigonometric))
      for (const Expr& y : {x, commonFactors(x)}) {
        offer(y);
        offer(joinTangents(y));
        offer(joinExponentials(y));
      }
  // A sum with fractions of expressions becomes one fraction when that is not longer.
  if (best->kind == Kind::Sum)
    for (const Expr& x : Quotient::forms(best, false))
      if (x->kind == Kind::Product && operations(x) <= std::get<0>(least)) return x;
  return best;
}

// ---- polynomials in one expression ----

inline bool contains(const Expr& e, const Expr& x) {
  return equal(e, x) || std::any_of(e->args.begin(), e->args.end(), [&](const Expr& a) { return contains(a, x); });
}
// The coefficients of the powers of x in the expanded e; exponents are integers. A term with x at another place, such
// as in sin(x), counts as a coefficient of x^0, and free is false then.
inline std::map<int64_t, Expr> coefficients(const Expr& e, const Expr& x, bool& free) {
  std::map<int64_t, List> parts;
  const Expr wide = expand(e);
  free = true;
  for (const Expr& term : wide->kind == Kind::Sum ? wide->args : List{wide}) {
    int64_t n = 0;
    List rest;
    for (const Expr& f : term->kind == Kind::Product ? term->args : List{term}) {
      int64_t own = 0;
      if (equal(f, x))
        ++n;
      else if (f->kind == Kind::Power && equal(f->args[0], x) && isNumber(f->args[1]) &&
               f->args[1]->number.isInteger() && f->args[1]->number.re.top.small(own))
        n += own;
      else
        rest.push_back(f);
    }
    const Expr c = product(rest);
    free = free && !contains(c, x);
    parts[n].push_back(c);
  }
  std::map<int64_t, Expr> r;
  for (const auto& p : parts) {
    const Expr c = sum(p.second);
    if (!isZero(c)) r[p.first] = c;
  }
  return r;
}
inline Expr collect(const Expr& e, const Expr& x) {
  bool free = true;
  List v;
  for (const auto& c : coefficients(e, x, free)) v.push_back(product({c.second, power(x, number(c.first))}));
  return sum(v);
}
// The value of an expression without symbols, calculated with so many bits.
class BigValue {
 public:
  explicit BigValue(size_t bits) : m(bits) {}

  BigComplex of(const Expr& e) const {
    using C = BigComplex;
    pollInterrupt();
    switch (e->kind) {
      case Kind::Number:
        return {m.r.from(e->number.re), m.r.from(e->number.im)};
      case Kind::Constant:
        return {m.r.pi(), 0};
      case Kind::Sum: {
        C v{0, 0};
        for (const Expr& x : e->args) v = m.add(v, of(x));
        return v;
      }
      case Kind::Product: {
        C v{1, 0};
        for (const Expr& x : e->args) v = m.mul(v, of(x));
        return v;
      }
      case Kind::Power:
        return power(of(e->args[0]), e->args[1]);
      case Kind::Function:
        return function(e);
      default:
        break;
    }
    none(e);
  }

 private:
  using C = BigComplex;
  [[noreturn]] static void none(const Expr& e) {
    fail("noDecimals",
         "vpa: " + (e->name.empty() ? "this expression" : "the function " + e->name) + " is not supported");
  }
  C power(const C& b, const Expr& p) const {
    if (isRealNumber(p)) {
      const Fraction& n = p->number.re;
      int64_t k = 0;
      if (n.sign() < 0) {
        if (b.re.isZero() && b.im.isZero()) fail("divideByZero", "Division by zero");
        return m.div({1, 0}, power(b, number(-p->number)));
      }
      if (n.isInteger() && n.top.small(k) && k < 100000) {
        C r{1, 0}, x = b;
        for (; k; k >>= 1) {
          if (k & 1) r = m.mul(r, x);
          if (k > 1) x = m.mul(x, x);
        }
        return r;
      }
      if (n == Fraction(1, 2)) return m.sqrt(b);
    }
    if (b.re.isZero() && b.im.isZero()) return b;
    return m.exp(m.mul(of(p), m.log(b)));
  }
  C function(const Expr& e) const {
    using F = C (BigComplexMath::*)(const C&) const;
    static const std::map<std::string, F> known = {
        {"sin", &BigComplexMath::sin},     {"cos", &BigComplexMath::cos},     {"exp", &BigComplexMath::exp},
        {"sinh", &BigComplexMath::sinh},   {"cosh", &BigComplexMath::cosh},   {"asin", &BigComplexMath::asin},
        {"acos", &BigComplexMath::acos},   {"atan", &BigComplexMath::atan},   {"asinh", &BigComplexMath::asinh},
        {"acosh", &BigComplexMath::acosh}, {"atanh", &BigComplexMath::atanh}, {"sqrt", &BigComplexMath::sqrt}};
    const std::string& f = e->name;
    if (f == "atan2" && e->args.size() == 2) {
      const C y = of(e->args[0]), x = of(e->args[1]);
      if (!x.isReal() || !y.isReal()) none(e);
      return {m.r.atan2(y.re, x.re), 0};
    }
    if (e->args.size() != 1) none(e);
    const C x = of(e->args[0]);
    if (const auto at = known.find(f); at != known.end()) return (m.*at->second)(x);
    const bool zero = x.re.isZero() && x.im.isZero();
    if (f == "tan") return m.div(m.sin(x), m.cos(x));
    if (f == "tanh") return m.div(m.sinh(x), m.cosh(x));
    if (f == "log") {
      if (zero) fail("divideByZero", "The logarithm of 0 is not finite");
      return m.log(x);
    }
    if (f == "abs") return {m.size(x), 0};
    if (f == "sign") return zero ? x : m.div(x, {m.size(x), 0});
    if (f == "conj") return {x.re, -x.im};
    if (f == "real") return {x.re, 0};
    if (f == "imag") return {x.im, 0};
    if (f == "ellipticK" && x.isReal() && m.r.sub(1, x.re).sign() > 0) return m.ellipticK(x);
    if ((f == "erf" || f == "erfi") && x.isReal() && x.re.size() < 6) return errorFunction(x.re, f == "erfi");
    none(e);
  }
  // 2 / sqrt(pi) * (x -+ x^3 / 3 + x^5 / (2! * 5) -+ ...). The largest term is below exp(x^2).
  C errorFunction(const BigFloat& x, bool imaginary) const {
    const double size = x.value();
    const BigMath more(m.r.bits() + size_t(3 * size * size) + 16);
    const BigFloat square = more.mul(x, x);
    BigFloat s = x, term = x;
    for (int64_t n = 1; n < 1000000; ++n) {
      term = more.div(more.mul(term, imaginary ? square : -square), n);
      const BigFloat own = more.div(term, 2 * n + 1);
      s = more.add(s, own);
      if (own.isZero() || (n > size * size && own.size() < s.size() - int64_t(m.r.bits()) - 4)) break;
    }
    return {m.r.div(s.scaled(1), more.sqrt(more.pi())), 0};
  }

  BigComplexMath m;
};
// The value with so many digits: with more and more bits until two values agree. A part that goes on to shrink is 0.
inline Expr valueWith(const Expr& e, int digits) {
  const int64_t wanted = int64_t(digits * 3.3219281) + 6;
  size_t bits = size_t(wanted) + 32;
  BigComplex last = BigValue(bits).of(e);
  for (int k = 0;; ++k) {
    bits += bits / 2 + 32;
    const BigComplex next = BigValue(bits).of(e);
    const BigMath m(bits);
    bool good = true, small = false;
    BigComplex r = next;
    for (const bool imaginary : {false, true}) {
      const BigFloat &a = imaginary ? last.im : last.re, &b = imaginary ? next.im : next.re;
      if (m.sub(a, b).size() <= b.size() - wanted || (a.isZero() && b.isZero())) continue;
      good = false;
      if (b.size() < a.size() - 24) (imaginary ? r.im : r.re) = 0, small = true;
    }
    // After some tries, what still shrinks has the value 0.
    if (good || (k >= 5 && small))
      return number(ComplexFraction(r.re.fraction().rounded(digits),
                                    r.im.isZero() ? Fraction() : r.im.fraction().rounded(digits)));
    if (k >= 8) fail("noDecimals", "vpa: the value needs too many digits");
    last = next;
  }
}
// All numbers with so many digits. Functions that have symbols stay as they are.
inline Expr decimal(const Expr& e, int digits) {
  if (isNumber(e)) return number(e->number.rounded(digits));
  if (e->kind == Kind::Constant) return number(Fraction::piWith(digits));
  Symbols names;
  symbols(e, names);
  if (names.empty() && e->kind != Kind::Relation) return valueWith(e, digits);
  if (e->kind == Kind::Function || e->args.empty()) return e;
  if (e->kind == Kind::Power) {  // the exponents stay exact
    const Expr p = isRealNumber(e->args[1]) ? e->args[1] : decimal(e->args[1], digits);
    return power(decimal(e->args[0], digits), p);
  }
  if (e->kind == Kind::Relation) return mapped(e, [&](const Expr& x) { return decimal(x, digits); });
  // The part without symbols has one value.
  List fixed, open;
  for (const Expr& x : e->args) {
    Symbols own;
    symbols(x, own);
    if (own.empty())
      fixed.push_back(x);
    else
      open.push_back(decimal(x, digits));
  }
  const bool isSum = e->kind == Kind::Sum;
  if (!fixed.empty()) open.push_back(decimal(isSum ? sum(fixed) : product(fixed), digits));
  return isSum ? sum(open) : product(open);
}

// Whether a value at one place shows that e is not zero everywhere; false says nothing.
inline bool isNotZero(const Expr& e) {
  Symbols names;
  symbols(e, names);
  List from, to;
  for (const auto& n : names) {
    from.push_back(n.second);  // positive numbers without a pattern
    to.push_back(number(Fraction(BigInt(int64_t(7919 + 1009 * from.size() % 5003)), BigInt(6007))));
  }
  try {
    const Expr at = substitute(e, from, to);
    double size = 0;
    for (const Expr& x : at->kind == Kind::Sum ? at->args : List{at}) size += std::abs(complexValue(x));
    const double v = std::abs(complexValue(at));
    return std::isfinite(size) && v > 1e-3 * size && v > 1e-3;
  } catch (const Error&) {
    return false;  // it has no value there
  }
}

// ---- files ----

// The whole expression as words, each node before its parts, for a file: N and the parts of a number with their digits,
// C, S, F or R and a name, F and R with the number of arguments, S with the assumption, W for a power, and P or U with
// the number of factors or terms.
inline void store(const Expr& e, std::string& s) {
  const auto word = [&](const std::string& w) { s += (s.empty() ? "" : " ") + w; };
  switch (e->kind) {
    case Kind::Number:
      word("N");
      for (const Fraction* f : {&e->number.re, &e->number.im})
        word(f->top.text() + " " + f->bottom.text() + " " + std::to_string(f->digits));
      break;
    case Kind::Constant:
      word("C " + e->name);
      break;
    case Kind::Symbol:
      word("S " + e->name + " " + std::to_string(int(e->assumption)));
      break;
    case Kind::Function:
      word("F " + e->name + " " + std::to_string(e->args.size()));
      break;
    case Kind::Relation:
      word("R " + e->name + " 2");
      break;
    case Kind::Power:
      word("W");
      break;
    case Kind::Product:
      word("P " + std::to_string(e->args.size()));
      break;
    case Kind::Sum:
      word("U " + std::to_string(e->args.size()));
      break;
  }
  for (const Expr& x : e->args) store(x, s);
}
// The expression that store wrote. A damaged text gives an error.
class StoredReader {
 public:
  static Expr read(const std::string& s) {
    StoredReader r(s);
    const Expr e = r.next(0);
    if (r.m_at < s.size()) bad();
    return e;
  }

 private:
  explicit StoredReader(const std::string& s) : m_text(s) {}
  [[noreturn]] static void bad() { fail("badFile", "The file has a symbolic expression that cannot be read"); }
  std::string word() {
    if (m_at >= m_text.size()) bad();
    const size_t end = std::min(m_text.find(' ', m_at), m_text.size());
    const std::string w = m_text.substr(m_at, end - m_at);
    m_at = end + 1;
    if (w.empty()) bad();
    return w;
  }
  BigInt whole() {
    std::string w = word();
    const bool negative = w[0] == '-';
    if (negative) w.erase(0, 1);
    if (w.empty() || w.find_first_not_of("0123456789") != std::string::npos) bad();
    const BigInt n = BigInt::fromDigits(w);
    return negative ? -n : n;
  }
  int64_t count(int64_t most) {
    int64_t n = 0;
    if (!whole().small(n) || n < 0 || n > most) bad();
    return n;
  }
  List parts(int64_t n, int depth) {
    List v;
    for (int64_t k = 0; k < n; ++k) v.push_back(next(depth + 1));
    return v;
  }
  std::string name() {
    const std::string w = word();
    if (std::isdigit(static_cast<unsigned char>(w[0])) ||
        !std::all_of(w.begin(), w.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
      bad();
    return w;
  }
  Fraction fraction() {
    const BigInt top = whole(), bottom = whole();
    if (bottom.sign() <= 0) bad();
    Fraction f(top, bottom);
    f.digits = int(count(10000));
    return f;
  }
  Expr next(int depth) {
    if (depth > 2000) bad();
    const std::string kind = word();
    const int64_t most = int64_t(m_text.size());
    if (kind == "N") {
      const Fraction re = fraction(), im = fraction();
      return number(im.isZero() ? ComplexFraction(re) : ComplexFraction(re, im));
    }
    if (kind == "C") return name() == "pi" ? pi() : (bad(), nullptr);
    if (kind == "S") {
      const std::string n = name();
      return symbol(n, Assumption(count(2)));
    }
    if (kind == "F") {
      const std::string n = name();
      return function(n, parts(count(most), depth));
    }
    if (kind == "R") {
      static const std::set<std::string> names = {"eq", "ne", "lt", "le", "gt", "ge"};
      const std::string n = name();
      if (!names.count(n) || count(2) != 2) bad();
      const List v = parts(2, depth);
      return relation(n, v[0], v[1]);
    }
    if (kind == "W") {
      const List v = parts(2, depth);
      return power(v[0], v[1]);
    }
    if (kind == "P") return product(parts(count(most), depth));
    if (kind == "U") return sum(parts(count(most), depth));
    bad();
  }

  const std::string& m_text;
  size_t m_at = 0;
};

// ---- texts ----

// The text of an expression, as code of the math language. The order of the terms and factors is that of the symbolic
// package of GNU Octave; it does not depend on the order in the tree.
class Printer {
 public:
  static std::string text(const Expr& e) {
    // A decimal number alone has all its digits, and one in an expression no zeros at its end.
    if (isRealNumber(e) && e->number.digits()) return e->number.re.decimal(true);
    return Printer().print(e, 0);
  }
  // The expression as code that computes with arrays, with elementwise operators and the given texts for symbols.
  static std::string code(const Expr& e, const std::map<std::string, std::string>& names) {
    Printer p;
    p.m_names = &names;
    return p.print(e, 0);
  }
  // The order of factors, and of the bases whose exponents decide the order of terms: numbers, symbols by name, sums,
  // functions by kind and name, and others. A root comes before its base.
  static int before(const Expr& a, const Expr& b) {
    const auto base = [](const Expr& e) { return e->kind == Kind::Power ? e->args[0] : e; };
    const Expr p = base(a), q = base(b);
    const int r = rank(p), s = rank(q);
    if (r != s) return r < s ? -1 : 1;
    if (const int c = p->name.compare(q->name)) return c < 0 ? -1 : 1;
    if (!equal(p, q)) {
      if (p->kind == Kind::Sum) {
        // Terms without symbols go by their value here too: x - sqrt(2) before x + sqrt(2).
        const List v = terms(p), w = terms(q);
        for (size_t k = 0; k < std::min(v.size(), w.size()); ++k) {
          if (isNumeric(v[k]) && isNumeric(w[k]) && !equal(v[k], w[k])) {
            const auto x = place(v[k]), y = place(w[k]);
            if (x != y) return x < y ? -1 : 1;
          }
          if (const int c = before(v[k], w[k])) return c;
        }
        return v.size() == w.size() ? 0 : v.size() < w.size() ? -1 : 1;
      }
      if (p->kind == Kind::Product) return inOrder(factors(p), factors(q));
      if (isNumber(p)) return ComplexFraction::compare(p->number, q->number);
      return inOrder(p->args, q->args);
    }
    const Expr one = number(1), x = a->kind == Kind::Power ? a->args[1] : one,
               y = b->kind == Kind::Power ? b->args[1] : one;
    if (equal(x, y)) return 0;
    if (isRealNumber(x) && isRealNumber(y)) return ComplexFraction::compare(x->number, y->number);
    return compare(x, y);
  }
  static int inOrder(const List& a, const List& b) {
    for (size_t k = 0; k < std::min(a.size(), b.size()); ++k)
      if (const int c = before(a[k], b[k])) return c;
    return a.size() == b.size() ? 0 : a.size() < b.size() ? -1 : 1;
  }
  static int rank(const Expr& e) {
    // The first ones have this order in the package, and the others come after them by name.
    static const std::map<std::string, int> functions = {{"exp", 10},  {"log", 11},  {"sin", 20},  {"cos", 21},
                                                         {"tan", 22},  {"sinh", 30}, {"cosh", 31}, {"tanh", 32},
                                                         {"conj", 40}, {"real", 41}, {"imag", 42}};
    switch (e->kind) {
      case Kind::Number:
        return 0;
      case Kind::Constant:
        return 1;
      case Kind::Symbol:
        return 2;
      case Kind::Sum:
        return 4;
      case Kind::Function: {
        const auto f = functions.find(e->name);
        return f == functions.end() ? 100 : f->second;
      }
      default:
        return 3;
    }
  }
  static bool isNumeric(const Expr& e) {
    return isNumber(e) || e->kind == Kind::Constant ||
           (e->kind != Kind::Symbol && std::all_of(e->args.begin(), e->args.end(), isNumeric));
  }
  // The place of a term without symbols: real ones by their value, then others by their imaginary part, and then those
  // without a finite value, as f(2).
  static std::pair<int, double> place(const Expr& e) {
    try {
      const std::complex<double> v = complexValue(e);
      if (std::isfinite(v.real()) && std::isfinite(v.imag()))
        return v.imag() == 0 ? std::make_pair(0, v.real()) : std::make_pair(1, v.imag());
    } catch (const Error&) {
    }
    return {2, 0};
  }
  // The terms of a sum in the order of the text, which is that of the symbolic package of GNU Octave: by falling
  // exponents of the first base, then of the second one, and so on.
  static List terms(const Expr& e) {
    struct Later {
      bool operator()(const Expr& a, const Expr& b) const { return before(a, b) < 0; }
    };
    // The exponents of each term with the numbers of their bases, which have the order of the bases.
    using Exponents = std::vector<std::pair<size_t, double>>;
    std::map<Expr, size_t, Later> bases;
    std::vector<std::vector<std::pair<Expr, double>>> found;
    for (const Expr& t : e->args) {
      found.emplace_back();
      for (const Expr& f : t->kind == Kind::Product ? t->args : List{t}) {
        if (isNumeric(f)) continue;
        Expr b = f;
        double n = 1;
        if (f->kind == Kind::Power && isRealNumber(f->args[1])) {
          // x^(p / q) counts as (x^(1 / q))^p.
          const Fraction& p = f->args[1]->number.re;
          b = p.isInteger() ? f->args[0]
                            : make(Kind::Power, {}, "", {f->args[0], number(Fraction(BigInt(1), p.bottom))});
          n = Fraction(p.top).value();
        } else if (isExp(f)) {
          Expr u;
          n = multiple(f->args[0], u).value();
          b = expOf(u);
        }
        bases[b] = 0;
        found.back().emplace_back(b, n);
      }
    }
    size_t next = 0;
    for (auto& b : bases) b.second = next++;
    struct Term {
      Expr e;
      Exponents exponents;
      std::pair<int, double> place;
    };
    std::vector<Term> v;
    for (size_t k = 0; k < found.size(); ++k) {
      Exponents x;
      for (const auto& f : found[k]) x.emplace_back(bases.at(f.first), f.second);
      std::sort(x.begin(), x.end());
      const bool numeric = x.empty();
      v.push_back({e->args[k], std::move(x), numeric ? place(e->args[k]) : std::make_pair(0, 0.0)});
    }
    std::stable_sort(v.begin(), v.end(), [](const Term& a, const Term& b) {
      const Exponents &p = a.exponents, &q = b.exponents;
      for (size_t k = 0;; ++k) {
        // At the first difference, a base that a term does not have counts as exponent 0.
        if (k == p.size() && k == q.size()) return a.place < b.place;
        if (k == q.size() || (k < p.size() && p[k].first < q[k].first)) return p[k].second > 0;
        if (k == p.size() || q[k].first < p[k].first) return q[k].second < 0;
        if (p[k].second != q[k].second) return p[k].second > q[k].second;
      }
    });
    List r;
    for (const Term& t : v) r.push_back(t.e);
    // One positive number comes before one term that is a negative number, or a negative number times one factor.
    if (r.size() == 2) {
      Expr rest;
      const bool number = (isRealNumber(r[1]) && r[1]->number.sign() > 0) || r[1]->kind == Kind::Constant ||
                          (isExp(r[1]) && isOne(r[1]->args[0]));
      if (number && coefficient(r[0], rest).sign() < 0 && rest->kind != Kind::Product && !isNumber(r[0]))
        std::swap(r[0], r[1]);
    }
    return r;
  }
  // The factors of a product: the number, symbols, sums, and then functions.
  static List factors(const Expr& e) {
    List v = e->args;
    std::stable_sort(v.begin(), v.end(), [](const Expr& a, const Expr& b) { return before(a, b) < 0; });
    return v;
  }

 private:
  static bool isDivisor(const Expr& e) {
    return e->kind == Kind::Power && isRealNumber(e->args[1]) && e->args[1]->number.sign() < 0;
  }
  // Levels: 1 inside of a sum, 2 of a product, 3 of a power.
  std::string print(const Expr& e, int level) const {
    const auto closed = [&](const std::string& s, int own) { return level > own ? "(" + s + ")" : s; };
    switch (e->kind) {
      case Kind::Number: {
        const Fraction &re = e->number.re, &im = e->number.im;
        const std::string s = part(im.isZero() ? re : im, im.isZero() ? "" : "i");
        if (!re.isZero() && !im.isZero())
          return closed(part(re, "") + (im.sign() < 0 ? " - " + part(-im, "i") : " + " + s), 0);
        const bool simple = s.find_first_of("-/") == std::string::npos || (s[0] != '-' && e->number.digits());
        return level > 1 && !simple ? "(" + s + ")" : s;
      }
      case Kind::Symbol:
        if (m_names) {
          const auto own = m_names->find(e->name);
          if (own == m_names->end())
            fail("badInput", "matlabFunction: the variable " + e->name + " is not one of the inputs");
          return own->second;
        }
        return e->name;
      case Kind::Constant:
        return e->name;
      case Kind::Function:
        if (m_names && (e->name == "piecewise" || e->name == "diff"))
          fail("badInput", "matlabFunction: " + e->name + " has no code");
        return e->name + "(" + arguments(e->args) + ")";
      case Kind::Relation: {
        if (e->name == "eq") return closed(print(e->args[0], 1) + " == " + print(e->args[1], 1), 0);
        return e->name + "(" + arguments(e->args) + ")";
      }
      case Kind::Power: {
        if (isNumber(e->args[1]) && e->args[1]->number == Fraction(1, 2)) return "sqrt(" + print(e->args[0], 0) + ")";
        if (isDivisor(e))
          return closed((m_names ? "1./" : "1/") + print(power(e->args[0], number(-e->args[1]->number)), 3), 1);
        return closed(print(e->args[0], 4) + (m_names ? ".^" : "^") + print(e->args[1], 4), 3);
      }
      case Kind::Product:
        return closed(printProduct(e), 1);
      case Kind::Sum: {
        List v = terms(e);
        // The two parts of a complex number are two terms.
        for (size_t k = 0; k < v.size(); ++k)
          if (isNumber(v[k]) && !v[k]->number.isReal() && !v[k]->number.re.isZero()) {
            v.insert(v.begin() + std::ptrdiff_t(k) + 1, number(ComplexFraction(0, v[k]->number.im)));
            v[k] = number(v[k]->number.re);
          }
        Expr rest;
        std::string s;
        for (const Expr& x : v) {
          const bool less = coefficient(x, rest).sign() < 0;
          if (s.empty())
            s = print(x, 1);
          else
            s += (less ? " - " : " + ") + print(less ? negative(x) : x, 1);
        }
        return closed(s, 0);
      }
    }
    return "";
  }
  // A real number, or an imaginary one with the letter i.
  std::string part(const Fraction& r, const char* unit) const {
    int64_t n = 0;
    if (m_names && (r.digits || !r.top.small(n) || !r.bottom.small(n) || r.top.bits() > 53 || r.bottom.bits() > 53)) {
      char s[40];  // the nearest double
      std::snprintf(s, sizeof s, "%.17g", r.value());
      return s + std::string(unit);
    }
    if (r.digits) return r.decimal() + unit;
    return r.top.text() + unit + (r.isInteger() ? "" : "/" + r.bottom.text());
  }
  std::string arguments(const List& v) const {
    std::string s;
    for (const Expr& x : v) s += (s.empty() ? "" : ", ") + print(x, 0);
    return s;
  }
  std::string printProduct(const Expr& e) const {
    ComplexFraction c = 1;
    std::vector<std::string> top, bottom;
    bool array = false;  // whether the denominator has more than a number
    for (const Expr& x : factors(e)) {
      if (isNumber(x))
        c = x->number;
      else if (isDivisor(x))
        array = true, bottom.push_back(print(power(x->args[0], number(-x->args[1]->number)), 3));
      else
        top.push_back(print(x, 2));
    }
    const bool two = !c.re.isZero() && !c.im.isZero();
    const Fraction& r = c.isReal() ? c.re : c.im;
    const std::string unit = c.isReal() ? "" : "i";
    std::string s = !two && r.sign() < 0 ? "-" : "", t;
    const BigInt n = r.top.abs();
    if (two) {
      top.insert(top.begin(), print(number(c), 2));
    } else if (r.digits || (m_names && (r.top.bits() > 53 || r.bottom.bits() > 53))) {
      top.insert(top.begin(), part(r.sign() < 0 ? -r : r, unit.c_str()));
    } else {
      if (!n.isOne() || !c.isReal() || top.empty()) top.insert(top.begin(), n.text() + unit);
      if (!r.isInteger()) bottom.insert(bottom.begin(), r.bottom.text());
    }
    const char *const times = m_names ? ".*" : "*", *const over = m_names && array ? "./" : "/";
    for (size_t k = 0; k < top.size(); ++k) s += (k ? times : "") + top[k];
    for (size_t k = 0; k < bottom.size(); ++k) t += (k ? times : "") + bottom[k];
    return bottom.empty() ? s : s + over + (bottom.size() > 1 ? "(" + t + ")" : t);
  }

  const std::map<std::string, std::string>* m_names = nullptr;  // for code
};

inline Expr Quotient::firstTerm(const Expr& sum) { return Printer::terms(sum)[0]; }

}  // namespace sym
}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_Symbolic_H
