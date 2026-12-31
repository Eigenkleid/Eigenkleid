// Eigenkleid: integrals of symbolic expressions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SymbolicIntegral_H
#define Eigenkleid_SymbolicIntegral_H

#include "Symbolic.h"

namespace Eigenkleid {
namespace internal {
namespace sym {

// An antiderivative in x. Each term of a sum goes through these methods until one has a result: rules for powers and
// for x^n with sin, cos and exp; partial fractions; Gaussian functions; roots of linear and quadratic polynomials; a
// substitution u = g(x) for a part g of the term; the tangent of half the angle; and integration by parts. The methods
// call each other, with a limit of the depth and of the number of calls.
class Integral {
 public:
  static Expr of(const Expr& e, const Expr& x) {
    int calls = 400;
    const Expr r = Integral(x, 0, calls).sumOf(e);
    if (!r) fail("notIntegrated", "int: there is no rule for the integral of " + Printer::text(e));
    return r;
  }
  // The integral from a to b. With numbers, it is compared with a numerical one, because an antiderivative can have
  // jumps or poles between the limits.
  static Expr between(const Expr& e, const Expr& x, const Expr& a, const Expr& b) {
    const Expr f = of(e, x);
    const Expr r = minus(at(f, x, b), at(f, x, a));
    Symbols names;
    for (const Expr* p : {&e, &a, &b}) symbols(*p, names);
    for (const auto& n : names)
      if (!equal(n.second, x)) return r;
    if (!isReal(a) || !isReal(b)) return r;
    const Check c(e, x, value(a), value(b));
    if (c.state == Check::Unknown) return r;
    std::complex<double> own;
    try {
      own = complexValue(r);
    } catch (const Error&) {
      return r;
    }
    if (c.state == Check::Infinite) fail("notFinite", "int: the integral has no finite value");
    if (std::abs(own - c.sum) > 1e-5 * (1 + std::abs(c.sum)))
      fail("notIntegrated", "int: the antiderivative has a jump between the limits");
    return r;
  }

 private:
  // f(a), where terms such as x * log(x) are 0 at x = 0.
  static Expr at(const Expr& f, const Expr& x, const Expr& a) {
    if (!isZero(a)) return substitute(f, {x}, {a});
    const Expr e = expandAll(f, false);
    List v;
    for (const Expr& term : e->kind == Kind::Sum ? e->args : List{e}) {
      bool power = false, logarithm = false, other = false;
      for (const Expr& p : term->kind == Kind::Product ? term->args : List{term}) {
        const bool powered = p->kind == Kind::Power && isRealNumber(p->args[1]) && p->args[1]->number.sign() > 0;
        const Expr b = powered ? p->args[0] : p;
        if (equal(b, x))
          power = true;
        else if (b->kind == Kind::Function && b->name == "log" && equal(b->args[0], x))
          logarithm = true;
        else
          other = other || contains(b, x);
      }
      v.push_back(power && logarithm && !other ? number(0) : substitute(term, {x}, {a}));
    }
    return sum(v);
  }

  using Row = std::vector<Expr>;  // the coefficients of 1, x, x^2, ..., which do not have x

  // A numerical integral by the rule of Simpson in intervals that are halved where it is not exact enough.
  struct Check {
    enum State { Finite, Infinite, Unknown } state = Finite;
    std::complex<double> sum = 0;

    Check(const Expr& e, const Expr& x, double a, double b) : m_e(e), m_x(x) {
      if (a == b) return;
      // Limits that are no simple part of the interval, so that a pole at one is not hit by chance.
      const double cuts[] = {0, 0.1390625, 0.3171875, 0.5078125, 0.7421875, 0.8796875, 1};
      for (int k = 0; k < 6 && state == Finite; ++k) {
        const double l = a + (b - a) * cuts[k], r = a + (b - a) * cuts[k + 1];
        const C p = at(l, r - l), q = at((l + r) / 2, r - l), s = at(r, l - r);
        part(l, r, p, q, s, 0);
      }
    }

   private:
    using C = std::complex<double>;
    C at(double t, double inside) {
      try {
        ++m_calls;
        const C v = complexValue(substitute(m_e, {m_x}, {number(Fraction::exact(t))}));
        if (std::isfinite(v.real()) && std::isfinite(v.imag())) return v;
      } catch (const Error&) {
      }
      if (m_again) {
        state = Unknown;
        return 0;
      }
      m_again = true;  // a limit where the function has no value, as log at 0
      const C v = at(t + inside * 1e-9, inside);
      m_again = false;
      return v;
    }
    void part(double l, double r, C p, C q, C s, int depth) {
      if (state != Finite) return;
      const double m = (l + r) / 2;
      const C u = at((l + m) / 2, r - l), v = at((m + r) / 2, r - l);
      if (state != Finite) return;
      const C whole = (p + 4.0 * q + s) * (r - l) / 6.0,
              halves = (p + 4.0 * u + 2.0 * q + 4.0 * v + s) * (r - l) / 12.0;
      if (std::abs(whole - halves) <= 1e-9 * (1 + std::abs(sum + halves))) {
        sum += halves;
        return;
      }
      if (depth > 45) {
        // The parts at a pole that has no integral do not become small.
        if (std::abs(halves) > 1e-7) state = Infinite;
        return;
      }
      if (m_calls > 20000) {
        state = Unknown;
        return;
      }
      part(l, m, p, u, q, depth + 1);
      part(m, r, q, v, s, depth + 1);
    }

    const Expr& m_e;
    const Expr& m_x;
    int m_calls = 0;
    bool m_again = false;
  };

  Integral(const Expr& x, int depth, int& calls) : m_x(x), m_depth(depth), m_calls(calls) {}

  Expr inner(const Expr& e, const Expr& x) const { return Integral(x, m_depth + 1, m_calls).sumOf(e); }
  Expr inner(const Expr& e) const { return inner(e, m_x); }
  bool has(const Expr& e) const { return contains(e, m_x); }
  static Expr tidy(const Expr& e) {
    const List f = Quotient::forms(e, false);
    return f.empty() ? e : f[0];
  }

  Expr sumOf(const Expr& given) const {
    if (!has(given)) return product({given, m_x});
    if (m_depth > 6 || --m_calls < 0) return nullptr;
    const Expr e = expandAll(given, false);
    List v;
    for (const Expr& t : e->kind == Kind::Sum ? e->args : List{e}) {
      const Expr r = termOf(t);
      if (r) {
        v.push_back(r);
        continue;
      }
      // Terms that have no integral alone can have one together.
      return e->kind == Kind::Sum || !equal(e, given) ? hard(given) : nullptr;
    }
    return sum(v);
  }
  Expr termOf(const Expr& term) const {
    List fixed, open;
    for (const Expr& f : term->kind == Kind::Product ? term->args : List{term}) (has(f) ? open : fixed).push_back(f);
    const Expr f = product(open);
    if (open.empty()) return product({term, m_x});
    Expr r = simple(f);
    if (!r) r = hard(f);
    return r ? product({product(fixed), r}) : nullptr;
  }

  // ---- rules ----

  // x^n * f(a * x + b), where f is sin, cos or exp, by parts, and powers of a * x + b.
  Expr simple(const Expr& term) const {
    const Expr& x = m_x;
    List open, exponents;
    int64_t n = 0;  // of x^n
    for (const Expr& f : term->kind == Kind::Product ? term->args : List{term}) {
      int64_t own = 0;
      if (equal(f, x))
        ++n;
      else if (f->kind == Kind::Power && equal(f->args[0], x) && isNumber(f->args[1]) &&
               f->args[1]->number.isInteger() && f->args[1]->number.re.top.small(own) && own > 0 && own < 1000)
        n += own;
      else if (isExp(f))
        exponents.push_back(f->args[0]);
      else
        open.push_back(f);
    }
    if (!exponents.empty()) open.push_back(function("exp", {expandAll(sum(exponents), false)}));
    const Expr f = product(open);
    if (open.empty() || !has(f)) return quotient(product({f, power(x, number(n + 1))}), number(n + 1));
    const bool isPower = f->kind == Kind::Power && !has(f->args[1]);
    const Expr u = isPower ? f->args[0] : f->kind == Kind::Function && f->args.size() == 1 ? f->args[0] : f;
    Row line;
    if (!rowOf(u, line) || line.size() != 2) return nullptr;
    const Expr& a = line[1];
    if (isPower) {
      if (n) return nullptr;
      const Expr& p = f->args[1];
      return quotient(isNumber(p) && p->number == Fraction(-1)
                          ? logarithmOf(u)
                          : quotient(power(u, sum({p, number(1)})), sum({p, number(1)})),
                      a);
    }
    if (n == 0 && isReal(u) && f->name == "abs") return quotient(product({u, f}), sym::times(2, a));
    if (n == 0 && isReal(u) && f->name == "sign") return quotient(function("abs", {u}), a);
    if (f->name != "sin" && f->name != "cos" && f->name != "exp") return nullptr;
    // x^n * F1 - n * x^(n - 1) * F2 + n * (n - 1) * x^(n - 2) * F3 - ..., with the integrals F1, F2, ... of f.
    List parts, whole;  // the factors of exp as the integrand has them
    for (const Expr& e : exponents) whole.push_back(function("exp", {e}));
    std::string name = f->name;
    int sign = 1;
    Fraction factor = 1;
    for (int64_t k = n; k >= 0; --k) {
      if (name != "exp") {
        if (name == "sin") sign = -sign;
        name = name == "sin" ? "cos" : "sin";
      }
      parts.push_back(product({number(factor * Fraction(sign)), power(x, number(k)),
                               name == "exp" ? product(whole) : function(name, {u}), power(a, number(k - n - 1))}));
      factor = factor * Fraction(-k);
    }
    return sum(parts);
  }
  // log(u) or log(-u), whose text starts with a positive term. Both have the derivative u' / u.
  static Expr logarithmOf(const Expr& u) {
    Expr rest;
    const Expr p = u->kind == Kind::Sum && coefficient(Printer::terms(u)[0], rest).sign() < 0 ? negative(u) : u;
    return function("log", {p});
  }
  // An s with s^2 = e, for a formula where its sign has no effect: a for a^2, where the root is sqrt(a^2).
  static Expr eitherRoot(const Expr& e) {
    List v;
    for (const Expr& f : e->kind == Kind::Product ? e->args : List{e}) {
      const bool even =
          f->kind == Kind::Power && isRealNumber(f->args[1]) && (f->args[1]->number.re / Fraction(2)).isInteger();
      v.push_back(even ? power(f->args[0], number(f->args[1]->number.re / Fraction(2))) : root(f));
    }
    return product(v);
  }
  Expr hard(const Expr& e) const {
    if (--m_calls < 0) return nullptr;
    if (const Expr r = rational(e)) return r;
    if (const Expr r = overX(e)) return r;
    if (const Expr r = gaussian(e)) return r;
    if (const Expr r = withPowersOf(e)) return r;
    if (const Expr r = quadraticRoot(e)) return r;
    if (const Expr r = substituted(e)) return r;
    if (const Expr r = linearRoot(e)) return r;
    if (const Expr r = exponentials(e)) return r;
    if (const Expr r = halfAngle(e)) return r;
    return byParts(e);
  }

  // sin(a * x) / x and cos(a * x) / x
  Expr overX(const Expr& e) const {
    if (e->kind != Kind::Product || e->args.size() != 2) return nullptr;
    for (const size_t k : {0, 1}) {
      const Expr &f = e->args[k], &d = e->args[1 - k];
      if (f->kind != Kind::Function || (f->name != "sin" && f->name != "cos") || !equal(d, power(m_x, number(-1))) ||
          has(quotient(f->args[0], m_x)))
        continue;
      return function(f->name + "int", {f->args[0]});
    }
    return nullptr;
  }

  // ---- polynomials in x whose coefficients are expressions ----

  bool rowOf(const Expr& e, Row& r) const {
    bool free = true;
    const auto c = coefficients(e, m_x, free);
    if (!free || (!c.empty() && (c.begin()->first < 0 || c.rbegin()->first > 200))) return false;
    r.assign(c.empty() ? 0 : size_t(c.rbegin()->first) + 1, number(0));
    for (const auto& p : c) r[size_t(p.first)] = tidy(p.second);
    trim(r);
    return true;
  }
  static void trim(Row& r) {
    while (!r.empty() && isZero(r.back())) r.pop_back();
  }
  Expr textOf(const Row& r) const {
    List v;
    for (size_t k = 0; k < r.size(); ++k) v.push_back(product({r[k], power(m_x, number(int64_t(k)))}));
    return sum(v);
  }
  static Row plus(Row a, const Row& b, const Expr& c) {
    a.resize(std::max(a.size(), b.size()), number(0));
    for (size_t k = 0; k < b.size(); ++k) a[k] = tidy(sum({a[k], product({c, b[k]})}));
    trim(a);
    return a;
  }
  static Row times(const Row& a, const Row& b) {
    if (a.empty() || b.empty()) return {};
    std::vector<List> all(a.size() + b.size() - 1);
    for (size_t i = 0; i < a.size(); ++i)
      for (size_t j = 0; j < b.size(); ++j) all[i + j].push_back(product({a[i], b[j]}));
    Row r;
    for (const List& v : all) r.push_back(tidy(sum(v)));
    trim(r);
    return r;
  }
  static Row divide(Row& a, const Row& b) {  // a becomes the rest
    Row q(a.size() < b.size() ? 0 : a.size() - b.size() + 1, number(0));
    while (a.size() >= b.size()) {
      const size_t from = a.size() - b.size();
      const Expr c = tidy(quotient(a.back(), b.back()));
      q[from] = c;
      a.pop_back();
      for (size_t k = 0; k + 1 < b.size(); ++k) a[from + k] = tidy(minus(a[from + k], product({c, b[k]})));
      trim(a);
    }
    return q;
  }
  static Row rest(Row a, const Row& b) {
    divide(a, b);
    return a;
  }
  static Row slope(const Row& a) {
    Row r;
    for (size_t k = 1; k < a.size(); ++k) r.push_back(sym::times(int64_t(k), a[k]));
    return r;
  }
  // The s with s * a = 1 modulo b, or nothing.
  static Row inverse(const Row& a, const Row& b) {
    Row r = b, t = rest(a, b), s, u{number(1)};
    while (t.size() > 1) {
      const Row q = divide(r, t);
      std::swap(r, t);
      const Row next = plus(s, times(q, u), number(-1));
      s = std::exchange(u, next);
    }
    if (t.empty()) return {};
    return plus({}, u, power(t[0], number(-1)));
  }

  // ---- rational functions ----

  // The denominator is a product of f^m. The numerator is a sum of parts r / f^m, and each r of terms s * f^k.
  Expr rational(const Expr& e) const {
    Expr top, bottom;
    Row n, d;
    if (!Quotient::parts(e, top, bottom) || !has(bottom) || !rowOf(top, n) || !rowOf(bottom, d)) return nullptr;
    List found;
    if (!Quotient::factors(bottom, 200000, found)) return nullptr;
    std::vector<std::pair<Row, int>> factors;
    std::vector<Expr> known;
    for (const Expr& f : found) {
      if (!has(f)) continue;
      const auto at = std::find_if(known.begin(), known.end(), [&](const Expr& g) { return equal(f, g); });
      if (at != known.end()) {
        ++factors[size_t(at - known.begin())].second;
        continue;
      }
      known.push_back(f);
      factors.emplace_back(Row{}, 1);
      if (!rowOf(f, factors.back().first)) return nullptr;
    }
    // The product of the factors has another number in front.
    Row all{number(1)};
    for (const auto& f : factors)
      for (int k = 0; k < f.second; ++k) all = times(all, f.first);
    const Expr c = tidy(quotient(all.back(), d.back()));
    n = plus({}, n, c);
    List v{inner(textOf(divide(n, all)))};
    if (!v[0]) return nullptr;
    for (const auto& f : factors) {
      Row whole{number(1)}, others{number(1)};
      for (const auto& g : factors)
        for (int k = 0; k < g.second; ++k) (&g == &f ? whole : others) = times(&g == &f ? whole : others, g.first);
      const Row turned = inverse(others, whole);
      if (turned.empty()) return nullptr;
      Row r = rest(times(rest(n, whole), turned), whole);
      // r / f^m = (s0 + s1 * f + ...) / f^m
      std::vector<Row> above(size_t(f.second) + 1);  // above[k] / f^k
      for (int k = f.second; k > 0; --k) {
        const Row q = divide(r, f.first);
        above[size_t(k)] = r;
        r = q;
      }
      // With s = A * f + B * f', the part s / f^k is -B / ((k - 1) * f^(k - 1)) and an integral with f^(k - 1).
      for (int k = f.second; k > 1; --k) {
        const Row& s = above[size_t(k)];
        if (s.empty()) continue;
        const Row df = slope(f.first), turnedSlope = inverse(df, f.first);
        if (turnedSlope.empty()) return nullptr;
        const Row b = rest(times(s, turnedSlope), f.first);
        Row a = plus(s, times(b, df), number(-1));
        a = divide(a, f.first);
        const Expr by = number(Fraction(1, k - 1));
        v.push_back(product({negative(by), textOf(b), power(textOf(f.first), number(1 - k))}));
        above[size_t(k) - 1] = plus(plus(above[size_t(k) - 1], a, number(1)), slope(b), by);
      }
      const Expr last = overOne(above[1], f.first);
      if (!last) return nullptr;
      v.push_back(last);
    }
    return sum(v);
  }
  // The integral of r / f, where f has no factors and the degree 1 or 2, or no term but the first and the last.
  Expr overOne(const Row& r, const Row& f) const {
    if (r.empty()) return number(0);
    const Expr all = textOf(f);
    if (f.size() == 2) return product({quotient(r[0], f[1]), logarithmOf(all)});
    if (f.size() != 3) return nullptr;
    const Expr &c = f[0], &b = f[1], &a = f[2], p = r.size() > 1 ? r[1] : number(0);
    const Expr twice = sym::times(2, a), first = tidy(quotient(p, twice)),
               left = tidy(minus(r[0], product({first, b})));
    List v{product({first, logarithmOf(all)})};
    if (isZero(left)) return v[0];
    const Expr d = tidy(minus(product({number(4), a, c}), power(b, number(2)))), line = sum({product({twice, m_x}), b});
    Symbols names;
    symbols(d, names);
    if (names.empty() && isReal(d) && value(d) < 0) {
      const Expr s = root(negative(d));
      for (const int sign : {1, -1}) {
        // The zero of f with this sign.
        const Expr at = simplify(quotient(sum({negative(b), sym::times(sign, s)}), twice));
        v.push_back(product({number(sign), left, power(s, number(-1)), logarithmOf(minus(m_x, at))}));
      }
    } else {
      const Expr s = eitherRoot(d);
      v.push_back(product({number(2), left, power(s, number(-1)),
                           function("atan", {expandAll(simplify(product({line, power(s, number(-1))})), false)})}));
    }
    return sum(v);
  }

  // ---- functions of quadratic polynomials ----

  // The Q and the number l with P * g = (Q * g)' + l * g0, where (Q * g)' = (Q' * q + h * q' * Q) * g0; the first
  // number of h * q' * Q + Q' * q is not zero. With g = exp(q), g0 = g and q is 1 in the first product.
  static bool reduced(Row p, const Row& q, const Expr& h, const Row& dq, Row& result) {
    result.clear();
    for (int turns = 0; p.size() > 1; ++turns) {
      const size_t n = p.size() - 1, m = n - 1;  // the term c * x^m of Q
      if (turns > 200) return false;
      Row unit(m + 1, number(0));
      unit[m] = number(1);
      const Row image = plus(times(slope(unit), q), times(unit, dq), h);
      if (image.size() != p.size()) return false;
      const Expr c = tidy(quotient(p.back(), image.back()));
      result = plus(result, unit, c);
      p = plus(p, image, negative(c));
      if (p.size() > n) return false;
    }
    result.insert(result.begin(), p.empty() ? number(0) : p[0]);  // l comes first
    return true;
  }
  // P(x) * exp(a * x^2 + b * x + c)
  Expr gaussian(const Expr& e) const {
    List others, exponents;
    for (const Expr& f : e->kind == Kind::Product ? e->args : List{e})
      if (isExp(f))
        exponents.push_back(f->args[0]);
      else
        others.push_back(f);
    Row q, p;
    if (exponents.empty() || !rowOf(sum(exponents), q) || q.size() != 3 || !rowOf(product(others), p)) return nullptr;
    Row r;
    if (!reduced(p, {number(1)}, number(1), slope(q), r)) return nullptr;
    const Expr g = product([&] {
      List v;
      for (const Expr& u : exponents) v.push_back(function("exp", {u}));
      return v;
    }());
    const Expr l = r[0];
    r.erase(r.begin());
    List v{product({textOf(r), g})};
    if (!isZero(l)) {
      // exp(q) = exp(c - b^2 / (4 * a)) * exp(a * (x + b / (2 * a))^2)
      Symbols names;
      symbols(q[2], names);
      Expr rest;
      const bool grows = names.empty() && isReal(q[2]) ? value(q[2]) > 0 : coefficient(q[2], rest).sign() > 0;
      const Expr s = root(grows ? q[2] : negative(q[2])),
                 moved = simplify(minus(q[0], quotient(power(q[1], number(2)), sym::times(4, q[2])))),
                 u = expandAll(product({s, sum({m_x, quotient(q[1], sym::times(2, q[2]))})}), false);
      v.push_back(product({l, number(Fraction(1, 2)), root(pi()), power(s, number(-1)), function("exp", {moved}),
                           function(grows ? "erfi" : "erf", {u})}));
    }
    return sum(v);
  }
  // P(x) * (a * x^2 + b * x + c)^(k / 2) with an odd k from -1.
  Expr quadraticRoot(const Expr& e) const {
    List others;
    Expr under;
    Fraction h;
    for (const Expr& f : e->kind == Kind::Product ? e->args : List{e})
      if (!under && f->kind == Kind::Power && isRealNumber(f->args[1]) && has(f->args[0]) &&
          f->args[1]->number.re.bottom == BigInt(2))
        under = f->args[0], h = f->args[1]->number.re;
      else
        others.push_back(f);
    Row q, p;
    if (!under || h < Fraction(-1, 2) || !rowOf(under, q) || q.size() != 3) return nullptr;
    // Factors of the other sign that belong to the quadratic polynomial, such as 1 / x^2, are not handled here.
    if (!rowOf(product(others), p)) return nullptr;
    for (; Fraction(-1, 2) < h; h = h - Fraction(1)) p = times(p, q);
    if (p.size() > 60) return nullptr;
    // (Q * sqrt(q))' = (Q' * q + Q * q' / 2) / sqrt(q)
    Row r;
    if (!reduced(p, q, number(Fraction(1, 2)), slope(q), r)) return nullptr;
    const Expr l = r[0], s = root(under);
    r.erase(r.begin());
    List v{product({textOf(r), s})};
    if (isZero(l)) return v[0];
    const Expr &a = q[2], d = tidy(minus(product({number(4), a, q[0]}), power(q[1], number(2)))),
               line = sum({product({number(2), a, m_x}), q[1]});
    Symbols names;
    symbols(a, names);
    symbols(d, names);
    const bool known = names.empty() && isReal(a) && isReal(d);
    const auto over = [&](const Expr& size) { return expandAll(simplify(quotient(line, root(size))), false); };
    if (known && value(a) < 0 && value(d) < 0)
      v.push_back(product({negative(l), power(root(negative(a)), number(-1)), function("asin", {over(negative(d))})}));
    else if (known && value(a) > 0 && value(d) > 0)
      v.push_back(product({l, power(root(a), number(-1)), function("asinh", {over(d)})}));
    else
      v.push_back(product(
          {l, power(root(a), number(-1)),
           function("log", {sum({s, expandAll(simplify(quotient(line, product({number(2), root(a)}))), false)})})}));
    return sum(v);
  }

  // ---- substitutions ----

  // b^(p(x)) with a constant b is exp(p(x) * log(b)); the result gets the power again.
  Expr withPowersOf(const Expr& e) const {
    List from, to;
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (p->kind == Kind::Power && !has(p->args[0]) && has(p->args[1])) {
        from.push_back(p);
        to.push_back(make(Kind::Function, {}, "exp", {product({p->args[1], function("log", {p->args[0]})})}));
      }
      for (const Expr& a : p->args) find(a);
    };
    find(e);
    if (from.empty()) return nullptr;
    const Expr r = inner(substitute(e, from, to));
    return r ? substitute(r, to, from) : nullptr;
  }
  // u = g(x) for the parts g of e, when e / g' has x only in g.
  Expr substituted(const Expr& e) const {
    std::map<Expr, size_t, Less> parts;
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (!has(p) || equal(p, m_x)) return;
      for (const Expr& a : p->args) find(a);
      // sin(v) can be the better part when only cos(v) is there, and the other way.
      static const std::map<std::string, const char*> other = {
          {"sin", "cos"}, {"cos", "sin"}, {"sinh", "cosh"}, {"cosh", "sinh"}};
      if (p->kind == Kind::Function && other.count(p->name))
        parts.emplace(function(other.at(p->name), p->args), weight(p));
      const bool whole = p->kind == Kind::Power && isRealNumber(p->args[1]);
      if (p->kind == Kind::Function || p->kind == Kind::Sum || (p->kind == Kind::Product && !equal(p, e)))
        parts.emplace(p, weight(p));
      if (whole) {
        Fraction n = p->args[1]->number.re;
        if (n.sign() < 0) n = -n;
        if (equal(p->args[0], m_x))
          for (int64_t k = 2; k <= 6; ++k)
            if ((n / Fraction(k)).isInteger()) parts.emplace(power(m_x, number(k)), 3);
        if (n < Fraction(1)) parts.emplace(power(p->args[0], number(n)), weight(p));
      }
    };
    find(e);
    // sin and cos are there in tan, and in each other's squares.
    const Expr plain = mapsTangents(e);
    find(plain);
    std::vector<std::pair<size_t, Expr>> order;
    for (const auto& p : parts) order.emplace_back(p.second, p.first);
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) {
      return a.first != b.first ? a.first > b.first : compare(a.second, b.second) < 0;
    });
    if (order.size() > 14) order.resize(14);
    const Expr u = symbol("el_u" + std::to_string(m_depth), isReal(m_x) ? Assumption::Real : Assumption::None);
    // The substitution with the simplest integrand comes first.
    std::vector<std::pair<size_t, std::pair<Expr, Expr>>> changed;
    for (const auto& p : order) {
      const Expr& g = p.second;
      const Expr dg = tidy(derivative(g, m_x));
      if (isZero(dg) || (!has(dg) && g->kind != Kind::Function)) continue;
      const Expr q = tidy(inTermsOf(tidy(quotient(mapsTangents(plain), mapsTangents(dg))), g, u));
      if (!has(q)) changed.push_back({weight(q), {g, q}});
    }
    std::stable_sort(changed.begin(), changed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& c : changed)
      if (const Expr r = inner(c.second.second, u)) return substitute(r, {u}, {c.second.first});
    return nullptr;
  }
  Expr mapsTangents(const Expr& e) const {
    if (e->kind == Kind::Function && e->args.size() == 1 && has(e)) {
      if (e->name == "tan") return quotient(function("sin", e->args), function("cos", e->args));
      if (e->name == "tanh") return quotient(function("sinh", e->args), function("cosh", e->args));
    }
    return mapped(e, [&](const Expr& p) { return mapsTangents(p); });
  }
  // e with u for g, also in powers of g, and with 1 - u^2 for the square of the function that belongs to g.
  Expr inTermsOf(const Expr& e, const Expr& g, const Expr& u) const {
    if (equal(e, g)) return u;
    const auto isRealPower = [](const Expr& p) { return p->kind == Kind::Power && isRealNumber(p->args[1]); };
    if (isRealPower(e)) {
      const Expr &b = e->args[0], own = isRealPower(g) ? g->args[0] : g;
      const Fraction n = e->args[1]->number.re, m = isRealPower(g) ? g->args[1]->number.re : Fraction(1);
      if (equal(b, own) && (n / m).isInteger()) return power(u, number(n / m));
      if (g->kind == Kind::Function && b->kind == Kind::Function && (n / Fraction(2)).isInteger() &&
          b->args.size() == 1 && g->args.size() == 1 && equal(b->args[0], g->args[0])) {
        const std::string pair = g->name + b->name;
        const Expr one = number(1), square = power(u, number(2));
        const Expr s = pair == "sincos" || pair == "cossin" ? minus(one, square)
                       : pair == "sinhcosh"                 ? sum({one, square})
                       : pair == "coshsinh"                 ? minus(square, one)
                                                            : nullptr;
        if (s) return power(s, number(n / Fraction(2)));
      }
    }
    if (isRealPower(g) && equal(e, g->args[0]) && g->args[1]->number.re < Fraction(1) &&
        (Fraction(1) / g->args[1]->number.re).isInteger())
      return power(u, number(Fraction(1) / g->args[1]->number.re));
    if (isExp(e) && isExp(g)) {
      Expr p, q;
      const Fraction a = multiple(e->args[0], p), b = multiple(g->args[0], q);
      if (equal(p, q) && (a / b).isInteger()) return power(u, number(a / b));
    }
    if (e->args.empty()) return e;
    const Expr s = e->kind == Kind::Sum || e->kind == Kind::Product ? substitute(e, {g}, {u}) : e;
    if (!equal(s, e)) return inTermsOf(s, g, u);
    return mapped(e, [&](const Expr& p) { return inTermsOf(p, g, u); });
  }
  // u = (a * x + b)^(1 / n)
  Expr linearRoot(const Expr& e) const {
    Expr base;
    int64_t parts = 1;
    bool good = true;
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (p->kind == Kind::Power && isRealNumber(p->args[1]) && !p->args[1]->number.isInteger() && has(p->args[0])) {
        int64_t n = 0;
        good = good && (!base || equal(base, p->args[0])) && p->args[1]->number.re.bottom.small(n) && n < 20;
        base = p->args[0];
        if (good) parts = std::lcm(parts, n);
      }
      for (const Expr& a : p->args) find(a);
    };
    find(e);
    Row line;
    if (!base || !good || parts > 60 || !rowOf(base, line) || line.size() != 2) return nullptr;
    const Expr u = symbol("el_r" + std::to_string(m_depth), Assumption::Positive);
    const Expr x = quotient(minus(power(u, number(parts)), line[0]), line[1]);
    const Expr changed = substitute(e, {base}, {power(u, number(parts))});
    const Expr q = tidy(product(
        {substitute(changed, {m_x}, {x}), sym::times(parts, power(u, number(parts - 1))), power(line[1], number(-1))}));
    const Expr r = inner(q, u);
    return r ? substitute(r, {u}, {power(base, number(Fraction(1, parts)))}) : nullptr;
  }
  // Products and powers of sin, cos, sinh, cosh and exp with x^n are sums of exponentials.
  Expr exponentials(const Expr& e) const {
    const Expr wide = Quotient::withExponentials(e);
    if (!wide || equal(wide, e)) return nullptr;
    const Expr sums = expandAll(wide, false);
    List v;
    for (const Expr& t : sums->kind == Kind::Sum ? sums->args : List{sums}) {
      List fixed, open;
      for (const Expr& f : t->kind == Kind::Product ? t->args : List{t}) (has(f) ? open : fixed).push_back(f);
      bool powers = false;
      for (const Expr& f : open) powers = powers || (!isExp(f) && !equal(f, m_x) && f->kind != Kind::Power);
      const Expr r = powers ? nullptr : simple(product(open));
      if (!r) return nullptr;
      v.push_back(product({product(fixed), r}));
    }
    const Expr all = sum(v), r = Quotient::withAngles(all);
    return r ? r : all;
  }
  // t = tan(v / 2) for a rational function of exp(i * v), where v is a multiple of x: exp(i * v) = (1 + i * t) /
  // (1 - i * t).
  Expr halfAngle(const Expr& e) const {
    const Expr wide = Quotient::withExponentials(e);
    if (!wide) return nullptr;
    Expr angle;
    bool good = true;
    BigInt parts(1), common(0);
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (isExp(p) && has(p)) {
        Expr u;
        const Fraction c = multiple(p->args[0], u);
        good = good && (!angle || equal(angle, u));
        angle = u;
        common = BigInt::gcd(common * c.bottom, c.top * parts);
        parts = parts * c.bottom;
        return;
      }
      for (const Expr& a : p->args) find(a);
    };
    find(wide);
    if (!angle || !good) return nullptr;
    const Expr unit = sym::times(Fraction(common, parts), angle);  // i * v
    const Expr v = expandAll(product({number(ComplexFraction(0, -1)), unit}), false);
    Row line;
    if (!isReal(product({v, power(m_x, number(-1))})) || !rowOf(v, line) || line.size() != 2) return nullptr;
    const Expr t = symbol("el_t" + std::to_string(m_depth), Assumption::Real), i = imaginaryUnit(), one = number(1);
    const Expr turn = quotient(sum({one, product({i, t})}), minus(one, product({i, t})));
    const std::function<Expr(const Expr&)> change = [&](const Expr& p) -> Expr {
      if (!isExp(p) || !has(p)) return mapped(p, change);
      Expr u, w;
      const Fraction n = multiple(p->args[0], u) / multiple(unit, w);
      return power(turn, number(n));
    };
    const Expr q = tidy(product(
        {change(wide), number(2), power(line[1], number(-1)), power(sum({one, power(t, number(2))}), number(-1))}));
    if (has(q)) return nullptr;
    const Expr r = inner(q, t);
    if (!r) return nullptr;
    // atan(tan(v / 2)) has jumps, and v / 2 has none.
    const Expr half = quotient(v, number(2));
    return substitute(r, {function("atan", {t}), t}, {half, function("tan", {half})});
  }

  // ---- by parts ----

  // L^n * p with a function L whose derivative is simpler: V * L^n - (integral of V * (L^n)') with V' = p.
  Expr byParts(const Expr& e) const {
    static const std::set<std::string> known = {"log",   "asin",  "acos", "atan", "asinh",
                                                "acosh", "atanh", "erf",  "erfi"};
    const List f = e->kind == Kind::Product ? e->args : List{e};
    for (size_t k = 0; k < f.size(); ++k) {
      const bool powered = f[k]->kind == Kind::Power && isRealNumber(f[k]->args[1]) &&
                           f[k]->args[1]->number.isInteger() && f[k]->args[1]->number.sign() > 0;
      const Expr l = powered ? f[k]->args[0] : f[k];
      if (l->kind != Kind::Function || !known.count(l->name)) continue;
      List others = f;
      others.erase(others.begin() + std::ptrdiff_t(k));
      const Expr whole = inner(product(others));
      if (!whole) continue;
      const Expr left = inner(tidy(product({whole, derivative(f[k], m_x)})));
      if (left) return minus(product({whole, f[k]}), left);
    }
    return nullptr;
  }

  const Expr m_x;
  int m_depth;
  int& m_calls;
};

}  // namespace sym
}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_SymbolicIntegral_H
