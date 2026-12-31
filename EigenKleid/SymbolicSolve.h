// EigenKleid: solutions of symbolic equations.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_SymbolicSolve_H
#define EigenKleid_SymbolicSolve_H

#include "PolynomialBasis.h"
#include "Symbolic.h"

namespace EigenKleid {
namespace internal {
namespace sym {

// The solutions of one equation in x. The numerator is a product of factors; each one is a polynomial in x, or in one
// function of x whose inverse is known. The solutions are tried in the equation at the end, because a square or an
// inverse function can add some.
class Solver {
 public:
  // For a real x, without the solutions that are known to be not real. Functions with a period give those of one.
  static List of(const Expr& equation, const Expr& x) {
    const Expr e = difference(equation);
    int calls = 200;
    List all, good;
    if (!Solver(x, 0, calls).zeros(e, all))
      fail("notSolved", "solve: there is no rule for the equation " + Printer::text(e) + " == 0");
    for (const Expr& given : all) {
      const Expr s = simplify(given);
      if (!isAllowed(s, x) || std::any_of(good.begin(), good.end(), [&](const Expr& g) { return equal(g, s); }))
        continue;
      if (fits(e, {x}, {s})) good.push_back(s);
    }
    sort(good);
    return good;
  }
  static Expr difference(const Expr& e) {
    if (e->kind != Kind::Relation) return e;
    if (e->name != "eq") fail("badInput", "solve: only equations can be solved");
    return minus(e->args[0], e->args[1]);
  }
  static bool isAllowed(const Expr& s, const Expr& x) {
    if (x->kind != Kind::Symbol || x->assumption == Assumption::None) return true;
    Symbols names;
    symbols(s, names);
    if (!names.empty()) return true;
    try {
      const std::complex<double> v = complexValue(s);
      if (std::abs(v.imag()) > 1e-9 * (1 + std::abs(v))) return false;
      return x->assumption != Assumption::Positive || v.real() > 0;
    } catch (const Error&) {
      return isReal(s);
    }
  }
  // Whether nothing speaks against these values.
  static bool fits(const Expr& e, const List& x, const List& values) {
    try {
      return !isNotZero(substitute(e, x, values));
    } catch (const Error&) {
      return false;  // a division by zero, or a logarithm of 0
    }
  }
  // Real numbers first, by their value, and then the complex ones; solutions with symbols keep their order.
  static void sort(List& v) {
    std::vector<std::pair<std::complex<double>, Expr>> all;
    for (const Expr& s : v) {
      Symbols names;
      symbols(s, names);
      if (!names.empty()) return;
      try {
        all.emplace_back(complexValue(s), s);
      } catch (const Error&) {
        return;
      }
    }
    const auto isPlain = [](const std::complex<double>& z) { return std::abs(z.imag()) < 1e-12 * (1 + std::abs(z)); };
    std::stable_sort(all.begin(), all.end(), [&](const auto& a, const auto& b) {
      const bool p = isPlain(a.first), q = isPlain(b.first);
      if (p != q) return p;
      if (std::abs(a.first.real() - b.first.real()) > 1e-12 * (1 + std::abs(a.first)))
        return a.first.real() < b.first.real();
      return !p && a.first.imag() < b.first.imag();
    });
    for (size_t k = 0; k < v.size(); ++k) v[k] = all[k].second;
  }

 private:
  using Row = std::vector<Expr>;  // the coefficients of 1, x, x^2, ...

  Solver(const Expr& x, int depth, int& calls) : m_x(x), m_depth(depth), m_calls(calls) {}
  bool has(const Expr& e) const { return contains(e, m_x); }
  bool inner(const Expr& e, const Expr& x, List& out) const { return Solver(x, m_depth + 1, m_calls).zeros(e, out); }

  // Adds candidates for the zeros of e; false when there is no rule.
  bool zeros(const Expr& e, List& out) const {
    if (m_depth > 8 || --m_calls < 0) return false;
    Expr top, bottom;
    if (!Quotient::parts(e, top, bottom)) top = e;
    if (isZero(top)) fail("notSolved", "solve: the equation holds for each value");
    if (!has(top)) return true;
    List found;
    if (!Quotient::factors(top, 300000, found)) found = {top};
    for (size_t k = 0; k < found.size(); ++k) {
      const Expr& f = found[k];
      if (!has(f) ||
          std::any_of(found.begin(), found.begin() + std::ptrdiff_t(k), [&](const Expr& g) { return equal(f, g); }))
        continue;
      if (!factor(f, out)) return false;
    }
    return true;
  }
  bool factor(const Expr& f, List& out) const {
    Row r;
    if (rowOf(f, r)) return polynomial(r, out);
    return logarithms(f, out) || function(f, out) || circle(f, out) || linearRoot(f, out) || sizes(f, out);
  }
  bool rowOf(const Expr& e, Row& r) const {
    bool free = true;
    const auto c = coefficients(e, m_x, free);
    if (!free || c.empty() || c.begin()->first < 0 || c.rbegin()->first > 400) return false;
    r.assign(size_t(c.rbegin()->first) + 1, number(0));
    for (const auto& p : c) r[size_t(p.first)] = p.second;
    return true;
  }

  // ---- polynomials ----

  bool polynomial(const Row& r, List& out) const {
    const size_t n = r.size() - 1;
    if (isZero(r[0])) {
      out.push_back(number(0));
      Row left(r.begin() + 1, r.end());
      while (left.size() > 1 && isZero(left[0])) left.erase(left.begin());
      return left.size() < 2 || polynomial(left, out);
    }
    if (n == 0) return true;
    if (n == 1) return out.push_back(simplify(quotient(negative(r[0]), r[1]))), true;
    if (n == 2) {
      const Expr twice = times(2, r[2]),
                 d = root(simplify(minus(power(r[1], number(2)), product({number(4), r[2], r[0]}))));
      out.push_back(simplify(quotient(minus(negative(r[1]), d), twice)));
      if (!isZero(d)) out.push_back(simplify(quotient(minus(d, r[1]), twice)));
      return true;
    }
    // In u = x^k
    size_t k = 0;
    for (size_t j = 1; j <= n; ++j)
      if (!isZero(r[j])) k = std::gcd(k, j);
    if (k > 1) {
      List values;
      if (n == k) {
        values.push_back(simplify(quotient(negative(r[0]), r[n])));
      } else {
        Row u;
        for (size_t j = 0; j <= n; j += k) u.push_back(r[j]);
        if (!polynomial(u, values)) return false;
      }
      for (const Expr& v : values) roots(v, int64_t(k), out);
      return true;
    }
    return n == 3 && cubic(r, out);
  }
  // exp(2 * pi * i * k / n), with roots for multiples of pi / 6 and pi / 4
  static Expr turn(int64_t k, int64_t n) {
    return function2("exp", product({number(ComplexFraction(0, Fraction(BigInt(2 * k), BigInt(n)))), pi()}));
  }
  static Expr function2(const std::string& name, const Expr& angle) {
    if (name != "exp") return sym::function(name, {angle});
    const Expr v = expandAll(product({number(ComplexFraction(0, -1)), angle}), false);
    int k = 0;
    if (twelfths(v, k)) return sum({sym::function("cos", {v}), product({imaginaryUnit(), sym::function("sin", {v})})});
    return sym::function("exp", {angle});
  }
  // All x with x^n = v.
  static void roots(const Expr& v, int64_t n, List& out) {
    Symbols names;
    symbols(v, names);
    if (isZero(v)) return out.push_back(v);
    const Fraction part(BigInt(1), BigInt(n));
    const bool known = names.empty() && isReal(v), below = known && value(v) < 0;
    Expr first = power(below ? negative(v) : v, number(part));
    if (below) first = n % 2 ? negative(first) : product({first, turn(1, 2 * n)});
    for (int64_t k = 0; k < n; ++k) out.push_back(expandAll(product({first, turn(k, n)}), false));
  }
  // x = t - b / (3 * a) with t^3 + p * t + q = 0. Three real solutions come from the cosine of a third of an angle, and
  // the others from t = u - p / (3 * u) with u^3 = -q / 2 + sqrt(q^2 / 4 + p^3 / 27) (Cardano).
  static bool cubic(const Row& r, List& out) {
    const Expr b = quotient(r[2], r[3]), c = quotient(r[1], r[3]), d = quotient(r[0], r[3]);
    const Expr move = negative(quotient(b, number(3)));
    const Expr p = simplify(minus(c, quotient(power(b, number(2)), number(3)))),
               q = simplify(
                   sum({times(Fraction(2, 27), power(b, number(3))), times(Fraction(-1, 3), product({b, c})), d})),
               s = simplify(
                   sum({times(Fraction(1, 4), power(q, number(2))), times(Fraction(1, 27), power(p, number(3)))}));
    Symbols names;
    symbols(s, names);
    const bool known = names.empty() && isReal(p) && isReal(q);
    if (known && value(s) < 0) {
      const Expr size = root(simplify(times(Fraction(-1, 3), p)));
      const Expr angle = sym::function("acos", {simplify(quotient(times(Fraction(-1, 2), q), power(size, number(3))))});
      for (int64_t k = 0; k < 3; ++k)
        out.push_back(
            sum({product({number(2), size,
                          sym::function("cos", {sum({quotient(angle, number(3)), times(Fraction(2 * k, 3), pi())})})}),
                 move}));
      return true;
    }
    if (isZero(p)) {
      List t;
      roots(negative(q), 3, t);
      for (const Expr& v : t) out.push_back(sum({v, move}));
      return true;
    }
    // The sign of the root that adds to -q / 2, so that no digits go away and u is not 0.
    const bool turned = known && value(q) > 0;
    const Expr half = times(Fraction(-1, 2), q), w = simplify(sum({half, turned ? negative(root(s)) : root(s)}));
    List u;
    roots(w, 3, u);
    for (const Expr& v : u) out.push_back(sum({v, negative(quotient(p, times(3, v))), move}));
    return true;
  }

  // ---- functions of x ----

  // A polynomial in one function of x: its values first, and then x from each of them.
  bool function(const Expr& f, List& out) const {
    Expr kernel;
    bool good = true;
    Fraction least = 0;
    const auto place = [&](const Expr& k, const Fraction& n) {
      good = good && (!kernel || equal(kernel, k));
      kernel = k;
      if (least.isZero() || n < least) least = n;
    };
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (!has(p) || !good) return;
      if (equal(p, m_x)) {
        good = false;
      } else if (isExp(p)) {
        const Expr u = p->args[0];
        const Expr moving = part(u, true);
        Expr unit;
        Fraction n = multiple(moving, unit);
        if (n.sign() < 0) n = -n;
        place(expOf(unit), n);
      } else if (p->kind == Kind::Power && isRealNumber(p->args[1]) && !p->args[1]->number.isInteger()) {
        Fraction n = p->args[1]->number.re;
        if (n.sign() < 0) n = -n;
        place(make(Kind::Power, {}, "root", {p->args[0]}), Fraction(BigInt(1), n.bottom));
      } else if (p->kind == Kind::Function || (p->kind == Kind::Power && !isRealNumber(p->args[1]))) {
        place(p, 1);
      } else {
        for (const Expr& a : p->args) find(a);
      }
    };
    find(f);
    if (!good || !kernel) return false;
    const Expr u = symbol("el_s" + std::to_string(m_depth));
    const std::function<Expr(const Expr&)> change = [&](const Expr& p) -> Expr {
      if (!has(p)) return p;
      if (isExp(p)) {
        Expr unit;
        const Fraction n = multiple(part(p->args[0], true), unit);
        const Expr sign = equal(expOf(unit), kernel) ? number(1) : number(-1);
        return product({power(u, times(n / least, sign)), sym::function("exp", {part(p->args[0], false)})});
      }
      if (kernel->name == "root") {
        if (p->kind == Kind::Power && isRealNumber(p->args[1]) && equal(p->args[0], kernel->args[0]))
          return power(u, number(p->args[1]->number.re / least));
        if (equal(p, kernel->args[0])) return power(u, number(Fraction(1) / least));
      } else if (equal(p, kernel)) {
        return u;
      }
      return mapped(p, change);
    };
    const Expr g = change(f);
    if (has(g)) return false;
    List values;
    if (!inner(g, u, values)) return false;
    for (const Expr& given : values) {
      const Expr v = simplify(given);
      if (kernel->name == "root") {
        // u = b^(1 / n)
        if (!inner(minus(kernel->args[0], power(v, number(Fraction(1) / least))), m_x, out)) return false;
      } else if (isExp(kernel)) {
        if (isZero(v)) continue;
        if (!inner(minus(times(least, kernel->args[0]), sym::function("log", {v})), m_x, out)) return false;
      } else if (!inverse(kernel, v, out)) {
        return false;
      }
    }
    return true;
  }
  // The terms of a sum that have x, or the others.
  Expr part(const Expr& u, bool moving) const {
    const Expr wide = expandAll(u, false);
    List v;
    for (const Expr& t : wide->kind == Kind::Sum ? wide->args : List{wide})
      if (has(t) == moving) v.push_back(t);
    return sum(v);
  }
  // Solves f(u) = v for one function f.
  bool inverse(const Expr& f, const Expr& v, List& out) const {
    const auto with = [&](const Expr& u, const List& values) {
      return std::all_of(values.begin(), values.end(), [&](const Expr& c) { return inner(minus(u, c), m_x, out); });
    };
    const auto of = [](const char* name, const Expr& a) { return sym::function(name, {a}); };
    if (f->kind == Kind::Power) {
      const Expr &b = f->args[0], &p = f->args[1];
      if (!has(p)) return with(b, {power(v, power(p, number(-1)))});
      if (has(b) || isZero(v)) return isZero(v);
      return with(p, {exponentOf(b, v)});
    }
    if (f->args.size() != 1) return false;
    const Expr& u = f->args[0];
    const std::string& n = f->name;
    if (n == "sin") return with(u, {of("asin", v), minus(pi(), of("asin", v))});
    if (n == "cos") return with(u, {of("acos", v), minus(times(2, pi()), of("acos", v))});
    if (n == "tan") return with(u, {of("atan", v)});
    if (n == "asin") return with(u, {of("sin", v)});
    if (n == "acos") return with(u, {of("cos", v)});
    if (n == "atan") return with(u, {of("tan", v)});
    if (n == "sinh") return with(u, {of("asinh", v)});
    if (n == "cosh") return with(u, {of("acosh", v), negative(of("acosh", v))});
    if (n == "tanh") return with(u, {of("atanh", v)});
    if (n == "asinh") return with(u, {of("sinh", v)});
    if (n == "acosh") return with(u, {of("cosh", v)});
    if (n == "atanh") return with(u, {of("tanh", v)});
    if (n == "log") return with(u, {of("exp", v)});
    if (n == "abs" && isReal(u)) return with(u, {negative(v), v});
    if (n == "conj") return with(u, {conjugate(v)});
    return false;
  }
  // The p with b^p = v: a fraction for numbers such as 2^p = 8, else log(v) / log(b).
  static Expr exponentOf(const Expr& b, const Expr& v) {
    if (isRealNumber(b) && isRealNumber(v) && b->number.sign() > 0 && v->number.sign() > 0) {
      const Fraction p = Fraction::near(std::log(v->number.re.value()) / std::log(b->number.re.value()));
      if (p.bottom.bits() < 8 && p.top.bits() < 20 && equal(power(b, number(p)), v)) return number(p);
    }
    return quotient(sym::function("log", {v}), sym::function("log", {b}));
  }
  // c1 * log(p1) + c2 * log(p2) + d = 0 with whole numbers c: the product of the powers is exp(-d).
  bool logarithms(const Expr& f, List& out) const {
    List left{number(1)}, rest;
    int logs = 0;
    for (const Expr& t : f->kind == Kind::Sum ? f->args : List{f}) {
      Expr l;
      const ComplexFraction c = coefficient(t, l);
      if (!has(t)) {
        rest.push_back(t);
      } else if (l->kind == Kind::Function && l->name == "log" && c.isInteger()) {
        left.push_back(power(l->args[0], number(c)));
        ++logs;
      } else {
        return false;
      }
    }
    return logs > 1 && inner(minus(product(left), sym::function("exp", {negative(sum(rest))})), m_x, out);
  }
  // Polynomials in sin(v) and cos(v): in one of them, or in tan(v), or in t = tan(v / 2).
  bool circle(const Expr& f, List& out) const {
    Expr angle;
    bool good = true;
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (!has(p)) return;
      if (equal(p, m_x)) good = false;
      if (p->kind == Kind::Function) {
        good =
            good && (p->name == "sin" || p->name == "cos" || p->name == "tan") && (!angle || equal(angle, p->args[0]));
        angle = p->args[0];
        return;
      }
      if (p->kind == Kind::Power && !isRealNumber(p->args[1])) good = false;
      for (const Expr& a : p->args) find(a);
    };
    find(f);
    if (!good || !angle) return false;
    const Expr s = sym::function("sin", {angle}), c = sym::function("cos", {angle}),
               t = symbol("el_c" + std::to_string(m_depth)), one = number(1), square = power(t, number(2));
    // a * sin(v) + b * cos(v) = 0
    const Expr q = Quotient::parts(quotient(f, c), m_top, m_bottom)
                       ? substitute(quotient(m_top, m_bottom), {s}, {product({t, c})})
                       : f;
    Expr top, bottom;
    if (Quotient::parts(q, top, bottom) && !has(top) && !has(bottom)) {
      List values;
      if (!inner(top, t, values)) return false;
      for (const Expr& v : values)
        if (!inner(minus(angle, sym::function("atan", {v})), m_x, out)) return false;
      return true;
    }
    // Even powers of one of them.
    for (const bool sine : {true, false}) {
      const std::function<Expr(const Expr&)> change = [&](const Expr& p) -> Expr {
        if (p->kind == Kind::Power && isRealNumber(p->args[1]) && equal(p->args[0], sine ? c : s) &&
            (p->args[1]->number.re / Fraction(2)).isInteger())
          return power(minus(one, power(sine ? s : c, number(2))), number(p->args[1]->number.re / Fraction(2)));
        return mapped(p, change);
      };
      const Expr g = change(f);
      if (!contains(g, sine ? c : s) && !equal(g, f)) return inner(g, m_x, out);
    }
    const Expr h =
        substitute(f, {s, c, sym::function("tan", {angle})},
                   {quotient(times(2, t), sum({one, square})), quotient(minus(one, square), sum({one, square})),
                    quotient(times(2, t), minus(one, square))});
    List values;
    if (has(h) || !inner(h, t, values)) return false;
    for (const Expr& v : values)
      if (!inner(minus(angle, times(2, sym::function("atan", {v}))), m_x, out)) return false;
    return inner(minus(angle, pi()), m_x, out);  // where the tangent has no value; it is tried like the others
  }
  // u = (a * x + b)^(1 / n), also with x at other places.
  bool linearRoot(const Expr& f, List& out) const {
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
    find(f);
    if (!base || !good || parts > 60) return false;
    Row line;
    const Expr u = symbol("el_v" + std::to_string(m_depth));
    if (!rowOf(base, line) || line.size() != 2) {
      // One root alone goes to the other side: a * sqrt(p) + q = 0 has the zeros of a^2 * p - q^2 among its own.
      const Expr r = power(base, number(Fraction(BigInt(1), BigInt(parts)))), g = substitute(f, {r}, {u});
      bool free = true;
      const auto c = coefficients(g, u, free);
      if (!free || c.empty() || c.rbegin()->first != 1 || c.begin()->first < 0) return false;
      const Expr q = c.count(0) ? c.at(0) : number(0);
      return inner(minus(product({power(c.at(1), number(parts)), base}), power(negative(q), number(parts))), m_x, out);
    }
    // power(u^n, 1 / n) is not u for each u, so that the root is replaced first.
    const std::function<Expr(const Expr&)> change = [&](const Expr& p) -> Expr {
      if (p->kind == Kind::Power && isRealNumber(p->args[1]) && equal(p->args[0], base))
        return power(u, number(p->args[1]->number.re * Fraction(parts)));
      return mapped(p, change);
    };
    const Expr back = quotient(minus(power(u, number(parts)), line[0]), line[1]);
    List values;
    if (!inner(substitute(change(f), {m_x}, {back}), u, values)) return false;
    for (const Expr& v : values) out.push_back(substitute(back, {u}, {v}));
    return true;
  }
  // |u| is u or -u.
  bool sizes(const Expr& f, List& out) const {
    Expr size;
    const std::function<void(const Expr&)> find = [&](const Expr& p) {
      if (!size && p->kind == Kind::Function && p->name == "abs" && has(p) && isReal(p->args[0])) size = p;
      for (const Expr& a : p->args) find(a);
    };
    find(f);
    if (!size) return false;
    for (const int sign : {1, -1})
      if (!inner(substitute(f, {size}, {times(sign, size->args[0])}), m_x, out)) return false;
    return true;
  }

  const Expr m_x;
  int m_depth;
  int& m_calls;
  mutable Expr m_top, m_bottom;
};

// The solutions of polynomial equations in several unknowns: result[k] has the values of the unknown k. An unknown that
// the equations do not fix stands for itself.
class SystemSolver {
 public:
  static std::vector<List> of(const List& equations, const List& unknowns) {
    SystemSolver s(unknowns);
    List e;
    for (const Expr& q : equations) {
      const Expr d = simplify(Solver::difference(q));
      if (!isZero(d)) e.push_back(d);
    }
    std::vector<List> found = s.solutions(e);
    std::vector<List> r(unknowns.size());
    std::vector<List> kept;
    for (List& v : found) {
      for (Expr& x : v) x = simplify(x);
      bool good = std::none_of(kept.begin(), kept.end(),
                               [&](const List& k) { return std::equal(k.begin(), k.end(), v.begin(), equal); });
      for (size_t k = 0; good && k < v.size(); ++k) good = Solver::isAllowed(v[k], unknowns[k]);
      for (size_t k = 0; good && k < e.size(); ++k) good = Solver::fits(e[k], unknowns, v);
      if (good) kept.push_back(v);
    }
    sort(kept);
    for (const List& v : kept)
      for (size_t k = 0; k < v.size(); ++k) r[k].push_back(v[k]);
    return r;
  }

 private:
  explicit SystemSolver(const List& unknowns) : m_unknowns(unknowns), m_kernels(unknowns) {}

  // By the values of the first unknown, then of the second one, and so on, when all solutions are real numbers.
  static void sort(std::vector<List>& v) {
    std::vector<std::pair<std::vector<double>, List>> all;
    for (const List& s : v) {
      std::vector<double> key;
      for (const Expr& x : s) {
        Symbols names;
        symbols(x, names);
        if (!names.empty() || !isReal(x)) return;
        key.push_back(value(x));
      }
      all.emplace_back(key, s);
    }
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) {
      for (size_t k = 0; k < a.first.size(); ++k)
        if (std::abs(a.first[k] - b.first[k]) > 1e-12 * (1 + std::abs(a.first[k]))) return a.first[k] < b.first[k];
      return false;
    });
    for (size_t k = 0; k < v.size(); ++k) v[k] = all[k].second;
  }
  std::vector<List> solutions(const List& equations) {
    // The unknowns are the first variables, and all other parts come after them.
    std::vector<std::vector<std::pair<std::map<size_t, int>, ComplexFraction>>> all;
    for (const Expr& e : equations) {
      Expr top, bottom;
      if (!Quotient::parts(e, top, bottom)) tooLong();
      std::vector<std::pair<std::map<size_t, int>, ComplexFraction>> terms;
      for (const Expr& t : top->kind == Kind::Sum ? top->args : List{top}) terms.push_back(termOf(t));
      all.push_back(terms);
    }
    if (m_kernels.size() > 16) tooLong();
    std::vector<Polynomial> p;
    for (const auto& terms : all) {
      p.emplace_back();
      for (const auto& t : terms) {
        Polynomial::Exponents x(m_kernels.size());
        for (const auto& f : t.first) x[f.first] = f.second;
        p.back().add(x, t.second);
      }
    }
    PolynomialWork w{3000000};
    try {
      p = PolynomialBasis::of(p, w);
    } catch (const PolynomialWork::Exceeded&) {
      tooLong();
    }
    List basis;
    for (const Polynomial& q : p) {
      basis.push_back(textOf(q));
      // A number, or a condition for the other symbols alone, that is not 0.
      if (std::none_of(m_unknowns.begin(), m_unknowns.end(), [&](const Expr& x) { return contains(basis.back(), x); }))
        return {};
    }
    std::vector<List> r;
    follow(basis, m_unknowns, m_unknowns.size(), r);
    return r;
  }
  // Gives values to the unknowns below n, the last one first.
  void follow(const List& basis, const List& values, size_t n, std::vector<List>& out) {
    if (out.size() > 500) tooLong();
    if (n == 0) return out.push_back(values);
    const Expr& x = m_unknowns[n - 1];
    // Of the polynomials in x alone, the one of the lowest degree has the solutions that fit to the values so far.
    Expr best;
    int64_t least = 0;
    for (const Expr& p : basis) {
      if (!contains(p, x) || std::any_of(m_unknowns.begin(), m_unknowns.begin() + std::ptrdiff_t(n) - 1,
                                         [&](const Expr& u) { return contains(p, u); }))
        continue;
      bool free = true;
      const auto c = coefficients(p, x, free);
      if (!free || c.empty() || c.rbegin()->first == 0) continue;
      if (!best || c.rbegin()->first < least) best = p, least = c.rbegin()->first;
    }
    if (!best) return follow(basis, values, n - 1, out);
    // Symbols without an assumption, so that no value goes away before all are known.
    const Expr free = symbol("el_x");
    for (const Expr& s : Solver::of(substitute(best, {x}, {free}), free)) {
      List left, next;
      for (const Expr& p : basis) {
        const Expr q = simplify(substitute(p, {x}, {s}));
        if (!isZero(q)) left.push_back(q);
      }
      for (const Expr& v : values) next.push_back(substitute(v, {x}, {s}));
      follow(left, next, n - 1, out);
    }
  }
  [[noreturn]] static void tooLong() { fail("notSolved", "solve: there is no rule for this system of equations"); }

  std::pair<std::map<size_t, int>, ComplexFraction> termOf(const Expr& t) {
    std::map<size_t, int> f;
    Expr rest;
    const ComplexFraction c = coefficient(t, rest);
    for (const Expr& x : rest->kind == Kind::Product ? rest->args : List{rest}) {
      if (isOne(x)) continue;
      int64_t n = 1;
      Expr b = x;
      if (x->kind == Kind::Power && isNumber(x->args[1]) && x->args[1]->number.isInteger() &&
          x->args[1]->number.re.top.small(n) && n > 0 && n < 100)
        b = x->args[0];
      else
        n = 1;
      size_t k = 0;
      while (k < m_kernels.size() && !equal(m_kernels[k], b)) ++k;
      if (k == m_kernels.size()) {
        for (const Expr& u : m_unknowns)
          if (contains(b, u)) tooLong();  // such as sin(x)
        m_kernels.push_back(b);
      }
      f[k] += int(n);
    }
    return {f, c};
  }
  Expr textOf(const Polynomial& p) const {
    List v;
    for (const auto& t : p.terms()) {
      List f{number(t.second)};
      for (size_t k = 0; k < t.first.size(); ++k)
        if (t.first[k]) f.push_back(power(m_kernels[k], number(t.first[k])));
      v.push_back(product(f));
    }
    return sum(v);
  }

  List m_unknowns, m_kernels;
};

}  // namespace sym
}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_SymbolicSolve_H
