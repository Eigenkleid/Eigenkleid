// Eigenkleid: tests of big integers, fractions, and symbolic expressions.
// SPDX-License-Identifier: MPL-2.0
//
// Octave has no class sym without a package, so that the expected values come from arithmetic, from RunMat 0.7.8 (the
// texts of relations) and from the tests of the Spatial Math toolbox.
#include "InterpTest.h"

namespace {

using Eigenkleid::internal::BigInt;
using Eigenkleid::internal::Fraction;
namespace sym = Eigenkleid::internal::sym;

BigInt digits(const std::string& s) { return s[0] == '-' ? -BigInt::fromDigits(s.substr(1)) : BigInt::fromDigits(s); }

TEST(BigInt, Arithmetic) {
  const BigInt a = digits("340282366920938463463374607431768211456"), b = digits("-18446744073709551617");
  EXPECT_EQ((a + b).text(), "340282366920938463444927863358058659839");
  EXPECT_EQ((b - a).text(), "-340282366920938463481821351505477763073");
  EXPECT_EQ((a * b).text(), "-6277101735386680764176071790128604879565730051895802724352");
  EXPECT_EQ((a / b).text(), "-18446744073709551615");
  EXPECT_EQ((a % b).text(), "1");
  EXPECT_EQ(BigInt::gcd(digits("-1234567890123456789012"), digits("9876543210987654321")).text(), "3");
  EXPECT_EQ(BigInt::power(BigInt(-3), 101).text(), "-1546132562196033993109383389296863818106322566003");
  EXPECT_EQ(BigInt::root(digits("1000000000000000000000000000000"), 3).text(), "10000000000");
  EXPECT_EQ(BigInt(std::numeric_limits<int64_t>::min()).text(), "-9223372036854775808");
  EXPECT_THROW(a / BigInt(0), Eigenkleid::Error);
  EXPECT_THROW(BigInt::power(BigInt(10), 1u << 30), Eigenkleid::Error);
  std::mt19937_64 g(7);
  const auto random = [&](int words) {
    BigInt r;
    for (int k = 0; k < words; ++k)  // words of only zeros or ones are the hard cases of a division
      r = (r << 32) + BigInt(int64_t(g() % 4 == 0 ? (g() % 2 ? 0 : 0xffffffff) : uint32_t(g())));
    return g() % 2 ? -r : r;
  };
  for (int k = 0; k < 2000; ++k) {
    const BigInt x = random(1 + int(g() % 7)), y = random(1 + int(g() % 4));
    if (y.isZero()) continue;
    BigInt q, r;
    BigInt::divide(x, y, q, r);
    EXPECT_TRUE(q * y + r == x && r.abs() < y.abs() && r.sign() * x.sign() >= 0) << x.text() << " / " << y.text();
    EXPECT_TRUE(digits(x.text()) == x && ((x << 77) >> 77) == x);
  }
}

TEST(BigInt, FractionsAndDoubles) {
  const auto text = [](const Fraction& f) { return f.top.text() + "/" + f.bottom.text(); };
  EXPECT_EQ(text(Fraction(BigInt(6), BigInt(-4))), "-3/2");
  EXPECT_EQ(text(Fraction::exact(0.1)), "3602879701896397/36028797018963968");
  EXPECT_EQ(text(Fraction::near(0.1)), "1/10");
  EXPECT_EQ(text(Fraction::near(-1.0 / 3)), "-1/3");
  EXPECT_EQ(text(Fraction::near(0.1 + 0.2)), "3/10");
  EXPECT_EQ(text(Fraction::near(4.13e-7)), "413/1000000000");
  EXPECT_EQ(text(Fraction::near(1e25)), "10000000000000000905969664/1");
  const double odd = 0.12345678901234567;
  EXPECT_EQ(text(Fraction::near(odd)), text(Fraction::exact(odd)));
  std::mt19937_64 g(8);
  for (int k = 0; k < 2000; ++k) {
    const double x = std::ldexp(double(int64_t(g())), int(g() % 200) - 160);
    EXPECT_EQ(Fraction::exact(x).value(), x);
    const int64_t p = int64_t(g() >> 12), q = int64_t(g() >> 12) + 1;  // both are doubles, and p / q rounds once
    EXPECT_EQ(Fraction(BigInt(p), BigInt(q)).value(), double(p) / double(q));
  }
  EXPECT_EQ(Fraction(BigInt(1), BigInt(1) << 1074).value(), 0x1p-1074);
  EXPECT_EQ(Fraction(BigInt(1) << 1100).value(), std::numeric_limits<double>::infinity());
}

// Random expressions of x, y and z keep their value when they change their form.
TEST(Symbolic, FormsHaveTheSameValue) {
  std::mt19937 g(9);
  const sym::Expr v[] = {sym::symbol("x"), sym::symbol("y"), sym::symbol("z")};
  const std::function<sym::Expr(int)> random = [&](int depth) -> sym::Expr {
    if (depth == 0)
      return g() % 3 ? v[g() % 3] : sym::number(Fraction(BigInt(int(g() % 9) - 4), BigInt(1 + int(g() % 3))));
    const sym::Expr a = random(depth - 1), b = random(int(g() % unsigned(depth)));
    switch (g() % 7) {
      case 0:
      case 1:
        return sym::sum({a, b});
      case 2:
      case 3:
        return sym::product({a, b});
      case 4:
        return sym::power(a, sym::number(int(1 + g() % 3)));
      case 5:
        return sym::power(sym::function(g() % 2 ? "sin" : "cos", {a}), sym::number(int(1 + g() % 2)));
      default:
        return sym::minus(a, b);
    }
  };
  const auto at = [&](const sym::Expr& e, double h) {
    // Exact numbers near 0.7, -0.4 and 1.1.
    return sym::value(sym::substitute(e, {v[0], v[1], v[2]},
                                      {sym::number(Fraction::exact(0.7 + h)), sym::number(Fraction::exact(-0.4)),
                                       sym::number(Fraction::exact(1.1))}));
  };
  int shorter = 0;
  for (int k = 0; k < 150; ++k) {
    const sym::Expr e = random(4);
    const std::string text = sym::Printer::text(e);
    const double x = at(e, 0), size = 1e-9 * (1 + std::abs(x));
    if (!(std::abs(x) < 1e6)) continue;
    const sym::Expr s = sym::simplify(e);
    EXPECT_NEAR(at(sym::expand(e), 0), x, size) << text;
    EXPECT_NEAR(at(s, 0), x, size) << text << " and " << sym::Printer::text(s);
    EXPECT_LE(sym::operations(s), sym::operations(e)) << text;
    shorter += sym::operations(s) < sym::operations(e);
    const double h = 1e-5, slope = (at(e, h) - at(e, -h)) / (2 * h);
    EXPECT_NEAR(at(sym::derivative(e, v[0]), 0), slope, 1e-4 * (1 + std::abs(slope) + std::abs(x))) << text;
    EXPECT_TRUE(sym::equal(Eigenkleid::internal::SymObject<Eigenkleid::DefaultConfig>::parse(text), e)) << text;
  }
  EXPECT_GT(shorter, 3);
}

// The text of an expression, read again, is the same expression, with all digits of its numbers.
TEST(Symbolic, TextsKeepTheExpression) {
  std::mt19937_64 g(10);
  using S = Eigenkleid::internal::SymObject<Eigenkleid::DefaultConfig>;
  const sym::Expr v[] = {sym::symbol("x"), sym::symbol("y"), sym::pi()};
  const auto whole = [&](int words) {
    BigInt n(int64_t(g() % 1000));
    for (int k = int(g() % unsigned(words)); k > 0; --k) n = (n << 32) + BigInt(int64_t(g() & 0xffffffff));
    return n;
  };
  const auto number = [&] {
    const Fraction r(whole(6), whole(4) + BigInt(1));
    return sym::number(g() % 2 ? r : -r);
  };
  const std::function<sym::Expr(int)> random = [&](int depth) -> sym::Expr {
    if (depth == 0) return g() % 2 ? v[g() % 3] : number();
    const sym::Expr a = random(depth - 1), b = random(int(g() % unsigned(depth)));
    static const char* const functions[] = {"sin", "cos", "tan", "exp", "log", "abs", "sqrt", "atan", "f"};
    switch (g() % 6) {
      case 0:
        return sym::sum({a, b});
      case 1:
        return sym::product({a, b});
      case 2:
        return sym::power(a, sym::number(Fraction(BigInt(int64_t(g() % 5) - 2), BigInt(int64_t(1 + g() % 2)))));
      case 3:
        return sym::function(functions[g() % 9], {a});
      case 4:
        return sym::power(a, sym::sum({v[g() % 2], sym::number(int(g() % 3))}));
      default:
        return sym::minus(a, b);
    }
  };
  int compared = 0;
  for (int k = 0; k < 2000; ++k) {
    sym::Expr e;
    try {
      e = random(3);
      if (k % 10 == 0) e = sym::relation("eq", e, random(2));
    } catch (const Eigenkleid::Error&) {
      continue;  // a division by zero, or a number that is too large
    }
    const std::string text = sym::Printer::text(e);
    EXPECT_TRUE(sym::equal(S::parse(text), e)) << text << " and " << sym::Printer::text(S::parse(text));
    ++compared;
  }
  EXPECT_GT(compared, 1500);
}

// Random expressions with complex numbers and with symbols that are complex (x), real (y) and complex (z).
TEST(Symbolic, ComplexFormsHaveTheSameValue) {
  using C = std::complex<double>;
  using Eigenkleid::internal::ComplexFraction;
  std::mt19937 g(11);
  const sym::Expr v[] = {sym::symbol("x"), sym::symbol("y", sym::Assumption::Real), sym::symbol("z")};
  const auto number = [&] {
    const auto r = [&] { return Fraction(BigInt(int(g() % 9) - 4), BigInt(1 + int(g() % 3))); };
    return ComplexFraction(r(), g() % 4 ? r() : Fraction(0));
  };
  const std::function<sym::Expr(int)> random = [&](int depth) -> sym::Expr {
    if (depth == 0) return g() % 2 ? v[g() % 3] : sym::number(number());
    const sym::Expr a = random(depth - 1), b = random(int(g() % unsigned(depth)));
    static const char* const functions[] = {"sin", "exp", "conj", "real", "imag", "abs", "sqrt"};
    switch (g() % 7) {
      case 0:
      case 1:
        return sym::sum({a, b});
      case 2:
      case 3:
        return sym::product({a, b});
      case 4:
        return sym::power(a, sym::number(int(1 + g() % 3)));
      case 5:
        return sym::function(functions[g() % 7], {a});
      default:
        return sym::minus(a, b);
    }
  };
  const sym::List at = {sym::number(ComplexFraction(Fraction(7, 10), Fraction(1, 3))), sym::number(Fraction(-2, 5)),
                        sym::number(ComplexFraction(Fraction(-11, 10), Fraction(-4, 7)))};
  const auto value = [&](const sym::Expr& e) { return sym::complexValue(sym::substitute(e, {v[0], v[1], v[2]}, at)); };
  int compared = 0;
  for (int k = 0; k < 600; ++k) {
    const sym::Expr e = random(4);
    const std::string text = sym::Printer::text(e);
    const C x = value(e);
    const double size = 1e-9 * (1 + std::abs(x));
    if (!(std::abs(x) < 1e6)) continue;
    ++compared;
    EXPECT_LT(std::abs(value(sym::expand(e)) - x), size) << text;
    const sym::Expr s = sym::simplify(e);
    EXPECT_LT(std::abs(value(s) - x), size) << text << " and " << sym::Printer::text(s);
    EXPECT_LT(std::abs(value(sym::conjugate(e)) - std::conj(x)), size) << text;
    EXPECT_TRUE(sym::equal(sym::conjugate(sym::conjugate(e)), e)) << text;
    EXPECT_LT(std::abs(value(sym::function("real", {e})) - x.real()), size) << text;
    EXPECT_LT(std::abs(value(sym::function("imag", {e})) - x.imag()), size) << text;
    EXPECT_TRUE(sym::equal(Eigenkleid::internal::SymObject<Eigenkleid::DefaultConfig>::parse(text), e)) << text;
    // A number in front of a sum in a product has one form.
    const ComplexFraction c = number();
    if (c.isZero()) continue;
    const sym::Expr p = sym::product({e, v[0], sym::number(c)}), q = sym::product({sym::times(c, e), v[0]});
    EXPECT_TRUE(sym::equal(p, q)) << sym::Printer::text(p) << " and " << sym::Printer::text(q);
  }
  EXPECT_GT(compared, 450);
}

// The common divisor of a * g and b * g has the divisor g, and divides both.
TEST(Symbolic, CommonDivisorsOfPolynomials) {
  using Eigenkleid::internal::ComplexFraction;
  using Eigenkleid::internal::Polynomial;
  std::mt19937 g(12);
  int compared = 0;
  for (int k = 0; k < 300; ++k) try {
      const size_t n = 1 + g() % 3;
      const bool complex = k % 4 == 0;
      Eigenkleid::internal::PolynomialWork w{300000};
      const auto random = [&] {
        Polynomial p;
        for (int terms = 1 + int(g() % 4); terms > 0; --terms) {
          Polynomial::Exponents e(n);
          for (int& x : e) x = int(g() % 4);
          const auto r = [&] { return Fraction(BigInt(int(g() % 19) - 9), BigInt(1 + int(g() % 4))); };
          p.add(e, complex ? ComplexFraction(r(), r()) : ComplexFraction(r()));
        }
        return p;
      };
      const Polynomial a = random(), b = random(), c = random();
      if (a.isZero() || b.isZero() || c.isZero()) continue;
      const Polynomial p = Polynomial::product(a, c, w), q = Polynomial::product(b, c, w), d = Polynomial::gcd(p, q, w);
      Polynomial x, y, rest;
      ASSERT_TRUE(Polynomial::divide(p, d, x, w) && Polynomial::divide(q, d, y, w)) << k;
      EXPECT_TRUE(Polynomial::divide(d, c, rest, w)) << k;
      EXPECT_TRUE(Polynomial::product(x, d, w) == p && Polynomial::product(y, d, w) == q) << k;
      EXPECT_TRUE(Polynomial::gcd(x, y, w).isNumber()) << k;
      EXPECT_TRUE(Polynomial::gcd(q, p, w) == d) << k;
      ++compared;
    } catch (const Eigenkleid::internal::PolynomialWork::Exceeded&) {
      continue;  // a few of these need more steps, and the compiler decides which cases there are
    }
  EXPECT_GT(compared, 250);
}

// The factors of random products give the product again, and each has only itself as a factor.
TEST(Symbolic, FactorsOfPolynomials) {
  using Eigenkleid::internal::ComplexFraction;
  using Eigenkleid::internal::Polynomial;
  using Eigenkleid::internal::PolynomialFactors;
  using Eigenkleid::internal::PolynomialWork;
  std::mt19937 g(15);
  int counted = 0, stopped = 0;
  for (int k = 0; k < 200; ++k) {
    const size_t n = 1 + g() % 3;
    PolynomialWork w{100000};
    try {
      Polynomial p(1, n);
      int made = 0;
      for (int parts = 1 + int(g() % 3); parts > 0; --parts) {
        Polynomial q;
        for (int terms = 2 + int(g() % 3); terms > 0; --terms) {
          Polynomial::Exponents e(n);
          for (int& x : e) x = int(g() % (n == 1 ? 5 : n == 2 ? 3 : 2));
          q.add(e, ComplexFraction(Fraction(BigInt(int(g() % 21) - 10), BigInt(1 + int(g() % 3)))));
        }
        if (q.isZero()) continue;
        const int times = 1 + (g() % 4 == 0);
        if (!q.isNumber()) made += times;
        p = Polynomial::product(p, Polynomial::power(q, times, w), w);
      }
      Polynomial all(1, n);
      int found = 0;
      for (const auto& f : PolynomialFactors::of(p, w)) {
        all = Polynomial::product(all, Polynomial::power(f.first, f.second, w), w);
        found += f.second;
        const auto again = PolynomialFactors::of(f.first, w);
        EXPECT_TRUE(again.size() == 1 && again[0].second == 1 && again[0].first == f.first) << k;
      }
      EXPECT_TRUE(all.normal() == p.normal()) << k;
      EXPECT_GE(found, made) << k;
      ++counted;
    } catch (const PolynomialWork::Exceeded&) {
      ++stopped;
    }
  }
  EXPECT_GT(counted, 140) << stopped;
  // Polynomials without factors that have many of them modulo each prime, and the cyclotomic ones.
  const auto parts = [](const std::vector<std::pair<int, int64_t>>& terms) {
    Polynomial p;
    for (const auto& t : terms) p.add({t.first}, ComplexFraction(t.second));
    PolynomialWork w{3000000};
    return PolynomialFactors::of(p, w).size();
  };
  EXPECT_EQ(parts({{4, 1}, {0, 1}}), 1u);
  EXPECT_EQ(parts({{8, 1}, {6, -40}, {4, 352}, {2, -960}, {0, 576}}), 1u);
  EXPECT_EQ(parts({{105, 1}, {0, -1}}), 8u);
}

// Random quotients with trigonometric and hyperbolic functions, exponentials and roots.
TEST(Symbolic, SimplifiedQuotientsHaveTheSameValue) {
  using C = std::complex<double>;
  std::mt19937 g(13);
  const sym::Expr v[] = {sym::symbol("x", sym::Assumption::Real), sym::symbol("y", sym::Assumption::Real)};
  static const char* const functions[] = {"sin", "cos", "tan", "sinh", "cosh", "tanh", "exp", "sqrt"};
  const std::function<sym::Expr(int)> random = [&](int depth) -> sym::Expr {
    if (depth == 0) {
      const sym::Expr x = v[g() % 2], n = sym::number(int(1 + g() % 3));
      switch (g() % 5) {
        case 0:
          return x;
        case 1:
          return n;
        case 2:
          return sym::function("exp", {sym::product({sym::imaginaryUnit(), n, x})});
        default:
          return sym::function(functions[g() % 8], {g() % 4 ? x : sym::product({n, x})});
      }
    }
    const sym::Expr a = random(depth - 1), b = random(int(g() % unsigned(depth)));
    switch (g() % 6) {
      case 0:
      case 1:
        return sym::sum({a, b});
      case 2:
        return sym::minus(a, b);
      case 3:
        return sym::product({a, b});
      case 4:
        return sym::power(a, sym::number(2));
      default:
        return sym::isZero(b) ? a : sym::quotient(a, b);
    }
  };
  const auto value = [&](const sym::Expr& e, const Fraction& x) {
    return sym::complexValue(sym::substitute(e, {v[0], v[1]}, {sym::number(x), sym::number(Fraction(4, 9))}));
  };
  int compared = 0, shorter = 0;
  for (int k = 0; k < 300; ++k) {
    sym::Expr e;
    try {
      e = random(3);
    } catch (const Eigenkleid::Error&) {
      continue;  // a division by zero
    }
    const sym::Expr s = sym::simplify(e);
    const std::string text = sym::Printer::text(e) + " and " + sym::Printer::text(s);
    EXPECT_LE(sym::operations(s), sym::operations(e)) << text;
    shorter += sym::operations(s) < sym::operations(e);
    for (const Fraction& x : {Fraction(7, 10), Fraction(13, 11)}) {
      const C p = value(e, x), q = value(s, x);
      if (!(std::abs(p) < 1e6) || !(std::abs(p) > 1e-6)) continue;  // near a zero of a denominator, or a zero
      EXPECT_LT(std::abs(p - q), 1e-7 * (1 + std::abs(p))) << text;
      ++compared;
    }
  }
  EXPECT_GT(compared, 380);
  EXPECT_GT(shorter, 8);
}

// The derivative of each integral has the values of the integrand, for a list and for random functions.
TEST(Symbolic, IntegralsHaveTheirDerivatives) {
  using C = std::complex<double>;
  using S = Eigenkleid::internal::SymObject<Eigenkleid::DefaultConfig>;
  const sym::Expr x = sym::symbol("x", sym::Assumption::Real), a = sym::symbol("a", sym::Assumption::Real);
  // The number of places where both have the same finite value, or -1.
  const auto checked = [&](const sym::Expr& e, const sym::Expr& f) {
    const sym::Expr d = sym::derivative(f, x);
    int good = 0;
    for (const Fraction& t : {Fraction(3, 7), Fraction(9, 11), Fraction(-5, 13), Fraction(17, 10)}) {
      const auto value = [&](const sym::Expr& u) {
        return sym::complexValue(sym::substitute(u, {x, a}, {sym::number(t), sym::number(Fraction(13, 10))}));
      };
      try {
        const C p = value(e), q = value(d);
        if (!(std::abs(p) < 1e6)) continue;
        if (!(std::abs(p - q) < 1e-7 * (1 + std::abs(p)))) return -1;
        ++good;
      } catch (const Eigenkleid::Error&) {
      }
    }
    return good;
  };
  for (const char* code : {"tan(2*x + 1)",
                           "tan(x)^2",
                           "1/cos(x)^2",
                           "1/sin(x)^2",
                           "1/cos(x)",
                           "1/sin(x)",
                           "tanh(x)",
                           "cos(x)/sin(x)",
                           "log(2*x + 1)",
                           "x^2*log(x)",
                           "log(x)^2",
                           "log(x)/x",
                           "1/(x*log(x))",
                           "sqrt(x)*log(x)",
                           "1/(x^2 + 4)",
                           "1/(x^2 + x + 1)",
                           "1/(x^2 - 2)",
                           "(x + 3)/(x^2 + 1)",
                           "1/(x^3 + 1)",
                           "1/(x^4 - 1)",
                           "1/(x^2 + 1)^3",
                           "(x^3 + 1)/(x^2 - 3*x + 2)^2",
                           "1/(a^2 + x^2)",
                           "1/(a*x^2 + 2)",
                           "1/sqrt(4 - x^2)",
                           "1/sqrt(3*x^2 + x + 1)",
                           "1/sqrt(x^2 - 1)",
                           "x^3*sqrt(1 + x^2)",
                           "(4 - x^2)^(3/2)",
                           "x*sqrt(x + 1)",
                           "exp(-x^2)",
                           "x^4*exp(-a*x^2 + x)",
                           "exp(x^2)",
                           "x*sin(x^2)",
                           "sin(x)*exp(cos(x))",
                           "cos(x)*sin(x)^3",
                           "cos(x)/(1 + sin(x)^2)",
                           "1/(1 + exp(x))",
                           "x*atan(x)",
                           "asin(x/2)",
                           "acos(x/2)",
                           "x^2*asinh(x)",
                           "x*atanh(x/2)",
                           "erf(x)",
                           "abs(x)",
                           "sign(2*x - 1)",
                           "x*2^x",
                           "a^x",
                           "exp(sqrt(x + 1))",
                           "1/(sqrt(x) + 1)",
                           "1/(x*sqrt(x + 1))",
                           "1/(1 + cos(x))",
                           "1/(2 + cos(3*x))",
                           "sin(x)/(1 + sin(x) + cos(x))",
                           "x^a*log(x)",
                           "sinh(x)/(1 + cosh(x))",
                           "x*cos(a*x)*exp(-x)"}) {
    const sym::Expr e = sym::substitute(S::parse(code), {sym::symbol("x"), sym::symbol("a")}, {x, a});
    const sym::Expr f = sym::Integral::of(e, x);
    EXPECT_GE(checked(e, f), code == std::string("1/sqrt(x^2 - 1)") ? 1 : 2) << code << ": " << sym::Printer::text(f);
  }
  std::mt19937 g(16);
  const std::function<sym::Expr(int)> random = [&](int depth) -> sym::Expr {
    const auto number = [&] { return sym::number(int(1 + g() % 4) * (g() % 3 ? 1 : -1)); };
    if (depth == 0) return g() % 3 ? sym::sum({sym::product({number(), x}), number()}) : x;
    static const char* const functions[] = {"sin", "cos", "exp", "log", "sqrt", "atan", "tan", "sinh"};
    const sym::Expr p = random(depth - 1);
    switch (g() % 6) {
      case 0:
        return sym::function(functions[g() % 8], {p});
      case 1:
        return sym::power(p, sym::number(int(2 + g() % 2)));
      case 2:
        return sym::power(p, sym::number(-1));
      case 3:
        return sym::sum({p, random(int(g() % unsigned(depth)))});
      default:
        return sym::product({p, random(int(g() % unsigned(depth)))});
    }
  };
  int found = 0, compared = 0;
  for (int k = 0; k < 400; ++k) {
    sym::Expr e, f;
    try {
      e = random(int(1 + g() % 3));
      f = sym::Integral::of(e, x);
    } catch (const Eigenkleid::Error&) {
      continue;  // no rule, or a division by zero
    }
    ++found;
    const int good = checked(e, f);
    EXPECT_GE(good, 0) << sym::Printer::text(e) << ": " << sym::Printer::text(f);
    compared += good > 0;
  }
  EXPECT_GT(found, 200);
  EXPECT_GT(compared, found * 9 / 10);
}

struct Symbols : ::testing::Test {
  Quiet q;
  Symbols() { q.in.eval("syms x y z q real; syms a b c"); }
  std::string text(const std::string& code) {
    try {
      return q.in.eval("char(" + code + ")").text();
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  }
  void yes(const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; }
};

TEST_F(Symbols, CanonicalForm) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"y + x", "x + y"},
      {"x - y", "x - y"},
      {"-(x + y)", "-x - y"},
      {"1 + x + x^2", "x^2 + x + 1"},
      {"x + x", "2*x"},
      {"x*x^2/x", "x^2"},
      {"0*x + 1*y", "y"},
      {"2*(x + y)", "2*x + 2*y"},
      {"(x + y)*(x - y)", "(x + y)*(x - y)"},
      {"(-2*(x + y))*z - (-2)*((x + y)*z)", "0"},
      {"(x - y)/(y - x)", "-1"},
      {"(2*x + 2)^2/(x + 1)", "4*x + 4"},
      {"x/3 - 1/2", "x/3 - 1/2"},
      {"x/(3*y)", "x/(3*y)"},
      {"(x*y)^2", "x^2*y^2"},
      {"(x^2)^3", "x^6"},
      {"x^y*x", "x^(y + 1)"},
      {"sqrt(x)*sqrt(x)", "x"},
      {"sqrt(x^2)", "abs(x)"},
      {"sqrt(a^2)", "sqrt(a^2)"},
      {"sqrt(sym(12))", "2*sqrt(3)"},
      {"1/sqrt(sym(2))", "sqrt(2)/2"},
      {"sym(8)^sym(1/3)", "2"},
      {"cos(-x) + sin(-y)", "-sin(y) + cos(x)"},
      {"sin(y - x)", "-sin(x - y)"},
      {"sin(sym(pi)/3)", "sqrt(3)/2"},
      {"cos(sym(pi/2)) + tan(sym(pi/4))", "1"},
      {"exp(x*0) + log(sym(1)) + abs(sym(-3))", "4"},
      {"atan2(sym(0), sym(-1))", "pi"},
      {"sym(0.1) + 0.2", "3/10"},
      {"sym(2)^100", "1267650600228229401496703205376"},
      {"[x y; 1 2]*[x; y]", "[x^2 + y^2; x + 2*y]"},
      {"x == 2", "x == 2"},
      {"abs(x) < 2", "lt(abs(x), 2)"},
      {"str2sym('a1*sin(q1)^2 + 0.5')", "a1*sin(q1)^2 + 1/2"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
}

TEST_F(Symbols, ComplexNumbers) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"sym(1i)", "1i"},
      {"sym(1i)^2", "-1"},
      {"(1 + sym(1i))*(1 - sym(1i))", "2"},
      {"1/(1 + sym(1i))", "1/2 - 1i/2"},
      {"1i*x", "1i*x"},
      {"(2 + 3i)*x", "(2 + 3i)*x"},
      {"x*1i/2", "1i*x/2"},
      {"-3i*x", "-3i*x"},
      {"x + 2 - 3i", "x + 2 - 3i"},
      {"sym([1 2i])", "[1, 2i]"},
      {"sym(pi*1i)", "1i*pi"},
      {"sqrt(sym(-4))", "2i"},
      {"sqrt(sym(-2))", "1i*sqrt(2)"},
      {"abs(sym(3 + 4i))", "5"},
      {"str2sym('3 + 2i') - 3", "2i"},
      {"expand((x + 1i)*(x - 1i))", "x^2 + 1"},
      {"solve(a^2 == -4, a)", "[-2i; 2i]"},
      {"diff(exp(1i*x)*x, x)", "1i*x*exp(1i*x) + exp(1i*x)"},
      {"int(exp(2i*x), x)", "-1i*exp(2i*x)/2"},
      {"vpa(sym(1)/3 + 1i/7, 5)", "0.33333 + 0.14286i"},
      // x is real, and a is not.
      {"conj(a)", "conj(a)"},
      {"conj(conj(a))", "a"},
      {"conj(x)", "x"},
      {"[a x; 1i 2]'", "[conj(a), -1i; x, 2]"},
      {"[a x].'", "[a; x]"},
      {"conj(1i*a*x + sin(a))", "-1i*x*conj(a) + sin(conj(a))"},
      {"conj(sqrt(x^2 + y^2))", "sqrt(x^2 + y^2)"},
      {"conj(sqrt(x))", "conj(sqrt(x))"},
      {"real((2 + 3i)*x + 1i)", "2*x"},
      {"imag((2 + 3i)*x + 1i)", "3*x + 1"},
      {"real(1i*a)", "-imag(a)"},
      {"abs(conj(a))", "abs(a)"},
      {"subs(conj(a) + a, a, 2 + 1i)", "4"},
      {"conj(sym('b', 'real'))", "b"},
      {"conj(sym(x, 'clear'))", "conj(x)"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("isequal(double(sym([1 2i])), [1 2i]) && isreal(double(sym(2))) && ~isreal(sym(1i)) && ~isreal(x)");
  yes("abs(double(log(sym(-1))) - pi*1i) < 1e-15 && double(subs(x*1i, x, 3)) == 3i");
  yes("isequal(str2sym(char(1i*b + a)), 1i*b + a) && logical((x + 1i)^2 == x^2 + 2i*x - 1)");
  yes("isequal(sym(2), 2) && isequal([1 2i], sym([1 2i])) && ~isequal(sym(2), 3) && ~isequal(x, 'x')");
}

// Each value here is that of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0), apart from the notation.
TEST_F(Symbols, RulesForRealSymbols) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"sqrt(x^4)", "x^2"},
      {"sqrt(4*x^2*y)", "2*sqrt(y)*abs(x)"},
      {"(x^2)^a", "abs(x)^(2*a)"},
      {"(x^2)^(3/2)", "x^2*abs(x)"},
      {"sqrt(x*y)", "sqrt(x*y)"},
      {"abs(x)^2", "x^2"},
      {"abs(a)^2", "abs(a)^2"},
      {"abs(-2i*a)", "2*abs(a)"},
      {"abs(1/x)", "1/abs(x)"},
      {"abs(x + 1i*y)", "sqrt(x^2 + y^2)"},
      {"abs(exp(a))", "exp(real(a))"},
      {"real(exp(1i*x))", "cos(x)"},
      {"real(a*x)", "x*real(a)"},
      {"sign(1i*x)", "1i*sign(x)"},
      {"log(exp(2*x))", "2*x"},
      {"log(exp(a))", "log(exp(a))"},
      {"log(sym(-4))", "log(4) + 1i*pi"},
      {"log(sym(1)/2)", "-log(2)"},
      {"log(sym(1 + 1i))", "log(sqrt(2)) + 1i*pi/4"},
      {"exp(log(x) + y)", "x*exp(y)"},
      {"sqrt(sym(3 + 4i))", "2 + 1i"},
      {"sym(-8)^(2/sym(3))", "4*(-1)^(2/3)"},
      {"asin(sym(-1)/2)", "-pi/6"},
      {"acos(sym(-1)/2)", "2*pi/3"},
      {"atan(1/sqrt(sym(3)))", "pi/6"},
      {"atan2(sym(2), sym(-3))", "pi - atan(2/3)"},
      {"atan2(sqrt(sym(3)), sym(1))", "pi/3"},
      {"sin(sym(pi)/12)", "-sqrt(2)/4 + sqrt(6)/4"},
      {"tan(sym(pi)/12)", "2 - sqrt(3)"},
      {"tan(7*sym(pi)/12)", "-2 - sqrt(3)"},
      {"sin(x + sym(pi)/2)", "cos(x)"},
      {"cos(x - sym(pi)/2)", "sin(x)"},
      {"tan(x + sym(pi))", "tan(x)"},
      {"sin(1i*x)", "1i*sinh(x)"},
      {"cos(asin(x))", "sqrt(1 - x^2)"},
      {"diff(a*b)", "a"},
      {"diff(w*y)", "w"},
      {"int(b*z)", "b*z^2/2"},
      {"solve(a + b == 0)", "-b"},
      {"solve(z*x == y)", "y/z"},
      {"subs(x + y, 'x', 1)", "y + 1"},
      {"sqrt(sym('p', 'positive')^2)", "p"},
      {"abs(sym('p', 'positive'))", "p"},
  };
  q.in.eval("syms w");
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  // Here the package has two symbols; the Robotics toolbox needs one.
  yes("isequal(sym('x'), x) && isequal(sym('x') - x, 0) && isequal(diff(sym('x')*x, x), 2*x)");
  yes("isequal(subs(x + a, {}, {}), x + a) && isequal(subs(x + a, sym([]), sym([])), x + a)");
  yes("isempty(solve(x^2 == -4, x)) && numel(solve(a^2 == -4, a)) == 2 && isempty(solve(x - 1i == 0, x))");
}

// As in the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0).
TEST_F(Symbols, ProductsOfExponentials) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"exp(x)*exp(y)", "exp(x)*exp(y)"},
      {"exp(x)*exp(2*x)", "exp(3*x)"},
      {"exp(x)*exp(-x)", "1"},
      {"exp(x)*exp(y)*exp(-x)", "exp(y)"},
      {"exp(x + y)*exp(x + y)", "exp(2*x + 2*y)"},
      {"exp(x)*exp(1i*x)*exp(1i*x)", "exp(x)*exp(2i*x)"},
      {"exp(a*b)*exp(a)", "exp(a)*exp(a*b)"},
      {"exp(a)^2", "exp(2*a)"},
      {"sqrt(exp(x))", "exp(x/2)"},
      {"sqrt(exp(a))", "sqrt(exp(a))"},
      {"exp(x)^a", "exp(a*x)"},
      {"exp(a)^b*exp(a)^c", "exp(a)^b*exp(a)^c"},
      {"exp(sym(1))*exp(sym(2))", "exp(3)"},
      {"expand(exp(x + 2))", "exp(2)*exp(x)"},
      {"expand(exp(a*(b + 1)))", "exp(a)*exp(a*b)"},
      {"expand((exp(x) + 1)^2)", "exp(2*x) + 2*exp(x) + 1"},
      {"simplify(exp(x)*exp(y) + 1)", "exp(x + y) + 1"},
      {"simplify(exp(x + y)*exp(-x))", "exp(y)"},
      {"exp(1i*sym(pi))", "-1"},
      {"exp(x + 1i*sym(pi)/2)", "1i*exp(x)"},
      {"exp(9i*sym(pi)/4)", "exp(1i*pi/4)"},
      {"exp(-5i*sym(pi)/4)", "exp(3i*pi/4)"},
      {"exp(4i*sym(pi)/3)", "exp(-2i*pi/3)"},
      {"exp(x + 2i*sym(pi))", "exp(x)"},
      {"subs(exp(3i*x), x, 2*sym(pi))", "1"},
      {"diff(exp(x)*exp(2*x), x)", "3*exp(3*x)"},
      {"int(exp(2*x + 1), x)", "exp(2*x + 1)/2"},
      {"int(exp(x)*exp(y), x)", "exp(x)*exp(y)"},
      {"int(x*exp(x), x)", "x*exp(x) - exp(x)"},
      {"int(x^2*exp(-x), x, 0, 1)", "2 - 5*exp(-1)"},
      {"int(x*sin(2*x), x)", "-x*cos(2*x)/2 + sin(2*x)/4"},
      {"int(x^2*cos(x), x, 0, sym(pi))", "-2*pi"},
      {"int(x*exp(1i*x), x, 0, 2*sym(pi))", "-2i*pi"},
      {"int(exp(1i*x)*exp(-1i*x), x)", "x"},
      {"int(x*sqrt(x + 1), x)", "2*(x + 1)^(5/2)/5 - 2*(x + 1)^(3/2)/3"},
      {"int(exp(x)*sin(x), x)", "exp(x)*sin(x)/2 - exp(x)*cos(x)/2"},
      {"int(x*exp(x)*sin(x), x)", "x*exp(x)*sin(x)/2 - x*exp(x)*cos(x)/2 + exp(x)*cos(x)/2"},
      {"int(exp(1i*x)*sin(x), x)", "1i*x/2 - exp(2i*x)/4"},
      {"int(sin(x)^2, x, 0, sym(pi))", "pi/2"},
      {"int(tan(x), x)", "-log(cos(x))"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  // The derivative of an integral is the integrand.
  for (const char* e :
       {"x^3*exp(2*x + a)", "x^4*sin(b*x)", "x^2*cos(3*x - 1) + x*exp(1i*x)*exp(-x)", "exp(1i*a*x)*x",
        "exp(-x)*sin(2*x)", "sin(x)^3", "x^2*sin(x)^2", "sin(2*x)*cos(3*x)", "sinh(x)^2*x", "sinh(x)*exp(x)",
        "exp(2*x)*cos(x)*y", "cos(x)^4", "sin(a*x)*cos(b*x)", "x*exp(a*x)*sin(b*x)^2", "cosh(x)*sin(x)"})
    yes(std::string("isequal(simplify(diff(int(") + e + ", x), x) - expand(" + e + ")), sym(0))");
  // Exponentials with different whole numbers are orthogonal over a period.
  yes("ok = true; for m = -2:2, for n = -2:2, ok = ok && isequal(int(exp(1i*m*x)*exp(-1i*n*x), x, 0, 2*sym(pi)), "
      "2*sym(pi)*(m == n)); end, end, ok");
}

TEST_F(Symbols, NumbersInTexts) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"str2sym('9007199254740993')", "9007199254740993"},
      {"sym('9007199254740993')", "9007199254740993"},
      {"str2sym('123456789012345678901234567890*x')", "123456789012345678901234567890*x"},
      {"sym('0.1')", "1/10"},
      {"sym('0.3333333333333333')", "3333333333333333/10000000000000000"},
      {"sym(0.3333333333333333)", "1/3"},
      {"str2sym('.5 + 2. + 1.50e1 + 25D-2')", "71/4"},
      {"str2sym('1e30')", "1000000000000000000000000000000"},
      {"str2sym('0e999999999')", "0"},
      {"str2sym('0xffffffffffffffff')", "18446744073709551615"},
      {"str2sym('2.*x + 3.^2')", "2*x + 9"},
      {"str2sym(sprintf('x + ...\\n  12345678901234567891'))", "x + 12345678901234567891"},
      {"sym('1e999999999')", "error Eigenkleid:symbolic:tooLarge"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("isequal(sym('1e400'), sym(10)^400) && isequal(str2sym(char(sym(3)^50)), sym(3)^50)");
  yes("e = vpa(sym(1)/7, 40); logical(str2sym(char(e)) == e) && ~isequal(e, sym(1)/7)");
  yes("e = vpa(a/3 + sqrt(sym(2)), 20); logical(str2sym(char(e)) == e) && ~isequal(vpa(a/2), a/2)");
}

TEST_F(Symbols, Functions) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"expand((x + y)^2)", "x^2 + 2*x*y + y^2"},
      {"expand((x + 1)*(x - 1))", "x^2 - 1"},
      {"simplify(sin(q)^2 + cos(q)^2)", "1"},
      {"simplify(a*sin(q)^2 + a*cos(q)^2 + b)", "a + b"},
      {"simplify(1 - cos(q)^2)", "sin(q)^2"},
      {"simplify((x + 1)^2 - x^2 - 2*x)", "1"},
      {"subs(x + y, x, 3)", "y + 3"},
      {"subs(x + y, {x, 'y'}, {y, x})", "x + y"},
      {"subs(x/y, [x y], [1 2])", "1/2"},
      {"subs(sin(q)^2 + cos(q)^2 + x, sin(q)^2 + cos(q)^2, 1)", "x + 1"},
      {"subs(2*a + 2*b + c, a + b, z)", "c + 2*z"},
      {"subs(a*b*c, a*c, z)", "b*z"},
      {"diff(x^3)", "3*x^2"},
      {"diff(sin(x)*x, x)", "x*cos(x) + sin(x)"},
      {"diff(x^4, x, 2)", "12*x^2"},
      {"diff(exp(2*x) + log(y), y)", "1/y"},
      {"det([a b; c x])", "a*x - b*c"},
      {"inv([cos(q) -sin(q); sin(q) cos(q)])", "[cos(q), sin(q); -sin(q), cos(q)]"},
      {"inv(sym([2 1; 1 1]))", "[1, -1; -1, 2]"},
      {"[a b; 0 1]^2", "[a^2, a*b + b; 0, 1]"},
      {"sum([x y; 1 2])", "[x + 1, y + 2]"},
      {"prod([x y 3])", "3*x*y"},
      {"trace([a b; c x])", "a + x"},
      {"diag([a b])", "[a, 0; 0, b]"},
      {"symvar(b*x + a)", "[a, b, x]"},
      {"zeros(1, 2, 'sym')", "[0, 0]"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("double(sym(1)/3 + pi) == 1/3 + pi && isequal(double([sym(1) 2; 3 4]), [1 2; 3 4])");
  yes("x = 3; y = 4; r = eval(str2sym('sqrt(x^2 + y^2)')) == 5; syms x y; r");
  yes("if x - x == 0, r = true; else, r = false; end, r");
  yes("if x == y, r = false; else, r = true; end, r");
  yes("logical(sym(1) < 2) && logical((x + 1)^2 == x^2 + 2*x + 1)");
}

// The first cases are those of RunMat's tests, with their texts.
TEST_F(Symbols, IntegralsAndEquations) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"int(x^2)", "x^3/3"},
      {"int(sin(x), 0, pi)", "2"},
      {"int(exp(x), x)", "exp(x)"},
      {"int(3*x^2 + y*cos(2*x + 1), x)", "x^3 + y*sin(2*x + 1)/2"},
      {"int(1/(2*x + 3))", "log(2*x + 3)/2"},
      {"int((x + 1)*(x - 1), x, 0, 1)", "-2/3"},
      {"int(sqrt(x))", "2*x^(3/2)/3"},
      {"int(y, x)", "x*y"},
      {"int(sin(x)^2)", "x/2 - sin(2*x)/4"},
      {"int(x*sin(x))", "-x*cos(x) + sin(x)"},
      {"solve(2*x == 4, x)", "2"},
      {"solve(x^2 == 4)", "[-2; 2]"},
      {"solve(a*x + b == 0, x)", "-b/a"},
      {"solve(x^2 - 2*x + 1)", "1"},
      {"solve(1/x == 3)", "1/3"},
      {"solve(sin(x) + x == 3, x)", "error Eigenkleid:symbolic:notSolved"},
      {"solve(x == x, x)", "error Eigenkleid:symbolic:notSolved"},
      {"collect(x*y + x*a + 3, x)", "x*(a + y) + 3"},
      {"children(collect(a*cos(q) + b*sin(q) - y*cos(q) + 2, cos(q)))", "[(a - y)*cos(q), b*sin(q) + 2]"},
      {"children(collect(a*b*x^2 + x, x))", "[a*b*x^2, x]"},
      {"children(3*x*y + 1)", "[1, 3*x*y]"},
      {"children(x^2)", "[x, 2]"},
      {"children(x == y)", "[x, y]"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  // The coefficient of a power, as the inverse kinematics of the Robotics toolbox takes it.
  yes("z = children(collect(a*b*cos(q) + sin(q), cos(q))); w = children(z(1)); isequal(w, [a*b, cos(q)])");
}

// With numbers as limits, an integral has its value or an error, also when the antiderivative has poles or jumps.
TEST_F(Symbols, DefiniteIntegrals) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"1/(1 + x^2), x, 0, 1", "pi/4"},
      {"tan(x), x, 0, 1", "-log(cos(1))"},
      {"log(x), x, 0, 1", "-1"},
      {"x*log(x)^2, x, 0, 1", "1/4"},
      {"1/sqrt(x), x, 0, 1", "2"},
      {"exp(-x^2), x, -1, 1", "sqrt(pi)*erf(1)"},
      {"sqrt(1 - x^2), x, -1, 1", "pi/2"},
      {"abs(x), x, -1, 2", "5/2"},
      {"x*exp(x), x, 1, 0", "-1"},
      {"sin(100*x), x, 0, 1", "1/100 - cos(100)/100"},
      {"1/x^2, x, 1, 1e8", "99999999/100000000"},
      {"x^2, x, 0, a", "a^3/3"},
      {"1/x, x, -1, 1", "error Eigenkleid:symbolic:notFinite"},
      {"1/x^2, x, -1, 1", "error Eigenkleid:symbolic:notFinite"},
      {"tan(x), x, 0, 2", "error Eigenkleid:symbolic:notFinite"},
      {"1/(x - 0.3), x, 0, 1", "error Eigenkleid:symbolic:notFinite"},
      {"1/(2 + cos(x)), x, 0, 2*pi", "error Eigenkleid:symbolic:notIntegrated"},
      {"exp(x)/x, x, 1, 2", "error Eigenkleid:symbolic:notIntegrated"},
      {"sin(3*x)/x, x, 0, 1", "sinint(3)"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(std::string("int(") + c.first + ")"), c.second) << c.first;
}

// The solutions are those of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0), some in another form.
TEST_F(Symbols, Equations) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"x^3 == 1, x", "1"},
      {"a^3 == 1, a", "[1; -1/2 - 1i*sqrt(3)/2; -1/2 + 1i*sqrt(3)/2]"},
      {"a^4 == 1, a", "[-1; 1; -1i; 1i]"},
      {"x^3 - 6*x^2 + 11*x - 6, x", "[1; 2; 3]"},
      {"x^4 - 5*x^2 + 4, x", "[-2; -1; 1; 2]"},
      {"x^5 - x, x", "[-1; 0; 1]"},
      {"x^2 + x*y + 1, x", "[-y/2 - sqrt(y^2 - 4)/2; -y/2 + sqrt(y^2 - 4)/2]"},
      {"sin(x) == 0, x", "[0; pi]"},
      {"sin(x) == 1/2, x", "[pi/6; 5*pi/6]"},
      {"cos(x) == 0, x", "[pi/2; 3*pi/2]"},
      {"sin(x)^2 == 1, x", "[-pi/2; pi/2; 3*pi/2]"},
      {"sin(x) == cos(x), x", "pi/4"},
      {"exp(x) == 2, x", "log(2)"},
      {"exp(x) == -1, x", "[]"},
      {"exp(a) == -1, a", "1i*pi"},
      {"exp(2*x) - 3*exp(x) + 2, x", "[0; log(2)]"},
      {"2^x == 8, x", "3"},
      {"a^x == b, x", "log(b)/log(a)"},
      {"log(x) + log(x + 1) == 0, x", "-1/2 + sqrt(5)/2"},
      {"sqrt(x) == -2, x", "[]"},
      {"sqrt(x + 1) == x - 1, x", "3"},
      {"abs(x - 1) == 2, x", "[-1; 3]"},
      {"(x^2 - 1)/(x - 1), x", "-1"},
      {"1/(x - 1) == 1/(x^2 - 1), x", "0"},
      {"atan(x) == 1, x", "tan(1)"},
      {"x^5 - x + 1, x", "error Eigenkleid:symbolic:notSolved"},
      {"x < 1, x", "error Eigenkleid:symbolic:badInput"},
      // One unknown and two equations
      {"x^2 == 4, x == 2, x", "2"},
      {"x == 1, x == 2, x", "[]"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(std::string("solve(") + c.first + ")"), c.second) << c.first;
  // Cubic equations with one and with three real solutions
  yes("v = double(solve(x^3 + x + 1, x)); numel(v) == 1 && abs(v^3 + v + 1) < 1e-14");
  yes("v = double(solve(x^3 - 3*x + 1, x)); numel(v) == 3 && issorted(v) && max(abs(v.^3 - 3*v + 1)) < 1e-14");
  yes("v = double(solve(2*a^3 - 7*a^2 + a + 5, a)); numel(v) == 3 && max(abs(2*v.^3 - 7*v.^2 + v + 5)) < 1e-12");
  yes("v = double(solve(a^3 + a^2 + 3, a)); numel(v) == 3 && max(abs(v.^3 + v.^2 + 3)) < 1e-13");
  yes("v = solve(a^3 + b*a + c, a); w = double(subs(v, {b, c}, {2, 5})); max(abs(w.^3 + 2*w + 5)) < 1e-13");
}

// A structure with a column for each unknown. CORA (TU Munich) reads the sizes of these fields, where the package has a
// cell array of structures.
TEST_F(Symbols, SystemsOfEquations) {
  const auto fields = [&](const std::string& code) {
    try {
      return q.in
          .eval("s = solve(" + code +
                "); f = fieldnames(s)'; r = ''; for k = 1:numel(f), r = [r f{k} '=' "
                "char(s.(f{k})) ';']; end, r")
          .text();
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  };
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"x + y == 3, x - y == 1", "x=2;y=1;"},
      {"[x + y == 3; x - y == 1], [y x]", "y=1;x=2;"},
      {"a*x + b*y == 1, x - y == 0, x, y", "x=1/(a + b);y=1/(a + b);"},
      {"x^2 + y^2 == 1, x == y, x, y", "x=[-sqrt(2)/2; sqrt(2)/2];y=[-sqrt(2)/2; sqrt(2)/2];"},
      {"[x^2 - 1, y^2 - 4], [x, y]", "x=[-1; -1; 1; 1];y=[-2; 2; -2; 2];"},
      {"x == y^2, y == x^2, x, y", "x=[0; 1];y=[0; 1];"},
      {"x^2 + y^2 + z^2 == 14, x + y + z == 6, x*y*z == 6",
       "x=[1; 1; 2; 2; 3; 3];y=[2; 3; 1; 3; 1; 2];z=[3; 2; 3; 1; 2; 1];"},
      {"x + y == 1, 2*x + 2*y == 3, x, y", "x=[];y=[];"},
      {"x + y == 1, x, y", "x=1 - y;y=y;"},
      {"sin(x) == 0, y == 1, x, y", "error Eigenkleid:symbolic:notSolved"},
  };
  for (const auto& c : cases) EXPECT_EQ(fields(c.first), c.second) << c.first;
  yes("[u, v] = solve(x + y == 3, x - y == 1, x, y); isequal(u, sym(2)) && isequal(v, sym(1))");
  // The gain of an observer that needs three steps: the third power of A + M * C is zero.
  yes("A = [0.9 0.2 0; 0.1 0.8 0.3; 0 0.1 0.7]; C = [1 0 0]; syms M [3 1]; r = solve((A + M*C)^3 == zeros(3), M); "
      "G = double([r.M1; r.M2; r.M3]); isequal(size(r.M1), [1 1]) && norm((A + G*C)^3) < 1e-12");
  yes("r = solve((A + M*C)^2 == zeros(3), M); isequal(size(r.M1), [0 1])");
}

TEST_F(Symbols, DecimalNumbers) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"vpa(sym('1/3'), 20)", "0.33333333333333333333"},
      {"vpa(pi, 50)", "3.1415926535897932384626433832795028841971693993751"},
      {"vpa(sym(1)/3)", "0.33333333333333333333333333333333"},
      {"vpa(sqrt(sym(2)), 40)", "1.414213562373095048801688724209698078570"},
      {"vpa(x/3 + pi, 5)", "0.33333*x + 3.1416"},
      {"vpa(sym(3))", "3.0000000000000000000000000000000"},
      {"vpa(sym(99.96), 3)", "100.0"},
      {"vpa(sym(-1)/8, 5)", "-0.12500"},
      {"vpa(sym(1e-20), 5)", "1.0000e-20"},
      {"vpa(sym(123456789), 4)", "1.235e+8"},
      {"vpa(sym(1)/3, 5) + sym(1)/7", "0.47619"},
      {"vpa(sin(x), 5)", "sin(x)"},
      // The digits of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0).
      {"vpa(sin(sym(1)), 10)", "0.8414709848"},
      {"vpa(tan(sym(1)), 20)", "1.5574077246549022305"},
      {"vpa(acos(sym(1)/3), 20)", "1.2309594173407746821"},
      {"vpa(atan(sym(2)), 40)", "1.107148717794090503017065460178537040070"},
      {"vpa(exp(sym(1)), 50)", "2.7182818284590452353602874713526624977572470937000"},
      {"vpa(log(sym(2)), 40)", "0.6931471805599453094172321214581765680755"},
      {"vpa(acosh(sym(2)), 20)", "1.3169578969248167086"},
      {"vpa(atanh(sym(1)/2), 20)", "0.54930614433405484570"},
      {"vpa(sym(2)^sym(pi), 20)", "8.8249778270762876239"},
      {"vpa(sin(sym(10)^20), 20)", "-0.64525128526578084421"},
      {"vpa(sin(sym(1)) - sin(sym(1) + sym(10)^-30), 10)", "-5.403023059e-31"},
      {"vpa(exp(sym(1)*1i), 20)", "0.5403023058681397174 + 0.84147098480789650665i"},
      {"vpa(log(sym(-2)), 10)", "0.6931471806 + 3.141592654i"},
      {"vpa(atan2(sym(1), sym(-2)), 20)", "2.6779450445889871222"},
      {"vpa(ellipticK(sym(1)/2), 20)", "1.8540746773013719184"},
      {"vpa(exp(sym(-100)), 10)", "3.720075976e-44"},
      {"vpa(x*sin(sym(1)) + exp(sym(1)), 6)", "0.841471*x + 2.71828"},
      {"vpa(sin(x + sym(1)/3), 5)", "sin(x + 1/3)"},
      {"vpa(sin(sym(1))^2 + cos(sym(1))^2 - 1, 20)", "0.0"},
      {"vpa(erf(sym(1)), 40)", "0.8427007929497148693412206350826092592961"},
      {"vpa(sinint(sym(1)))", "error Eigenkleid:symbolic:noDecimals"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("old = digits(20); s = char(vpa(sym(2)/3)); digits(old); strcmp(s, '0.66666666666666666667') && old == 32");
  yes("double(vpa(sym(1)/3)) == 1/3 && double(vpa(pi)) == pi");
  // The digits 991 to 1000 of pi, from tables.
  const std::string p = text("vpa(pi, 1010)");
  EXPECT_EQ(p.substr(992, 10), "2164201989");
}

// The forms of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0), apart from the notation and the last three.
TEST_F(Symbols, SimplifiedForms) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"(x^2 - 1)/(x - 1)", "x + 1"},
      {"(x^2 + 3*x + 2)/(x^2 - 1)", "(x + 2)/(x - 1)"},
      {"1/x + 1/y", "(x + y)/(x*y)"},
      {"1/(x + 1) + 1/(x - 1)", "2*x/(x^2 - 1)"},
      {"(a*b + a*c)/(a*b*c)", "(b + c)/(b*c)"},
      {"(x^2 - 4)/(2*x + 4)", "x/2 - 1"},
      {"1 + 1/x", "(x + 1)/x"},
      {"1/(1 + 1/(1 + 1/x))", "(x + 1)/(2*x + 1)"},
      {"(x^2 + 1)/(x + 1i)", "x - 1i"},
      {"(x + 1)*(x - 1)", "x^2 - 1"},
      {"(x + 1)^2", "(x + 1)^2"},
      {"sin(x)/cos(x)", "tan(x)"},
      {"cos(x)/sin(x)", "1/tan(x)"},
      {"2*sin(x)*cos(x)", "sin(2*x)"},
      {"cos(x)^2 - sin(x)^2", "cos(2*x)"},
      {"sin(x)*cos(y) + cos(x)*sin(y)", "sin(x + y)"},
      {"cos(x)*cos(y) + sin(x)*sin(y)", "cos(x - y)"},
      {"sin(x + y) - sin(x)*cos(y)", "sin(y)*cos(x)"},
      {"tan(x)^2 + 1", "1/cos(x)^2"},
      {"1/cos(x)^2 - tan(x)^2", "1"},
      {"sin(2*x)/sin(x)", "2*cos(x)"},
      {"sin(x)/(1 + cos(x)) + (1 + cos(x))/sin(x)", "2/sin(x)"},
      {"a*sin(q)*cos(y) + a*cos(q)*sin(y) + b*cos(q)", "a*sin(q + y) + b*cos(q)"},
      {"cosh(x)^2 - sinh(x)^2", "1"},
      {"(exp(x) - exp(-x))/2", "sinh(x)"},
      {"(exp(2*x) - 1)/(exp(x) - 1)", "exp(x) + 1"},
      {"(exp(1i*x) + exp(-1i*x))/2", "cos(x)"},
      {"cos(x) + 1i*sin(x)", "exp(1i*x)"},
      {"1/(sqrt(sym(2)) + 1)", "-1 + sqrt(2)"},
      {"sin((x^2 - 1)/(x - 1))", "sin(x + 1)"},
      {"vpa(x/3, 5) + vpa(x/7, 5)", "0.47619*x"},
      {"(x^3 - y^3)/(x - y)", "x^2 + x*y + y^2"},
      {"(x - 1)/(sqrt(x) - 1)", "sqrt(x) + 1"},
      {"(1/x - 1/y)/(1/x + 1/y)", "-(x - y)/(x + y)"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(std::string("simplify(") + c.first + ")"), c.second) << c.first;
}

// The texts of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0), apart from the notation.
TEST_F(Symbols, OrderInTexts) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"1 - x", "1 - x"},
      {"y - x", "-x + y"},
      {"exp(x) + sin(x) + x", "x + exp(x) + sin(x)"},
      {"-x*y + 1", "-x*y + 1"},
      {"sqrt(sym(2))*sqrt(sym(3))", "sqrt(6)"},
      {"sqrt(sym(6))*sqrt(sym(3))*x", "3*sqrt(2)*x"},
      {"3 - 3*sqrt(sym(2))*sqrt(sym(3))/5", "3 - 3*sqrt(6)/5"},
      {"exp(sym(-1)) + sqrt(sym(3)) - sin(sym(1))/2 - 2", "-2 - sin(1)/2 + exp(-1) + sqrt(3)"},
      {"3*abs(y)^2 + exp(-x*y)/2", "3*y^2 + exp(-x*y)/2"},
      {"vpa(sym(1)/4, 5)", "0.25000"},
      {"vpa(x/4, 5)", "0.25*x"},
      {"vpa(sym(1)/4 + 1i*sym(1)/2, 5)", "0.25 + 0.5i"},
      {"vpa(sym(10)^20, 5)", "1.0000e+20"},
      {"subs(x, x, [1 2])", "[1, 2]"},
      {"subs(x + y, x, [1; 2])", "[y + 1; y + 2]"},
      {"subs(x + y, y)", "2*y"},
      {"subs(x^2 + 1, 2)", "5"},
      {"symvar(a*x*z*b, 1)", "x"},
      {"symvar(y*b, 2)", "[y, b]"},
      {"symvar(x*y*z*a, 3)", "[x, y, z]"},
      {"children(x + y + 2)", "[2, x, y]"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("isempty(symvar(sym(2), 1))");
  // Terms that have no value, or none that a double can hold.
  yes("syms f(t); isequal(str2sym(char(f(sym(2)) + sqrt(sym(3)) + 1)), f(sym(2)) + sqrt(sym(3)) + 1)");
  yes("e = sym(10)^400*sqrt(sym(3)) - sym(10)^400*pi + 1; isequal(str2sym(char(e)), e)");
}

// The names of vectors and matrices are those that CORA (TU Munich) relies on: x1, x2, ... and M_sym1_2. The symbolic
// package of GNU Octave has x11, x21, ..., where x111 has two meanings.
TEST_F(Symbols, ArraysOfSymbols) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"sym('x', [3 1])", "[x1; x2; x3]"},
      {"sym('x', [1 2])", "[x1, x2]"},
      {"sym('p', 1)", "p1"},
      {"sym('A', [2 2])", "[A1_1, A1_2; A2_1, A2_2]"},
      {"sym('A', 2)", "[A1_1, A1_2; A2_1, A2_2]"},
      {"sym('xL%dR', [2 1], 'real')", "[xL1R; xL2R]"},
      {"sym('b%d_%dc', [1 2])", "[b1_1c, b1_2c]"},
      {"sym('T', [1 1 2])(2)", "T1_1_2"},
      {"sym('x%d%d%d', [2 2])", "error Eigenkleid:symbolic:badInput"},
      {"sym('2x', [2 1])", "error Eigenkleid:symbolic:badInput"},
      {"sym('x', [2 0.5])", "error Eigenkleid:symbolic:badInput"},
      {"sym('x', [1e6 1e6])", "error Eigenkleid:symbolic:tooLarge"},
      {"sym('x', [2 1], 'odd')", "error Eigenkleid:symbolic:badInput"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("isequal(size(sym('y', [0 1])), [0 1]) && isequal(size(sym('H', [0 0 0])), [0 0 0])");
  yes("r = sym('r', [2 1], 'real'); s = sym('s', [2 1]); isequal(conj(r), r) && ~isequal(conj(s), s)");
  yes("n = 2; syms M [n 3] real; isequal(M, sym('M', [2 3])) && isequal(conj(M), M)");
  yes("syms u v [2 1] w; isequal(u, sym('u', [2 1])) && isequal(v, sym('v', [2 1])) && isequal(size(w), [1 1])");
}

TEST_F(Symbols, GeneratedFunctions) {
  q.in.eval("p = sym('p', [3 1]); w = sym('w', [1 2]); f = @(e, varargin) func2str(matlabFunction(e, varargin{:}));");
  const auto code = [&](const std::string& c) { return q.in.eval("f(" + c + ")").text(); };
  EXPECT_EQ(code("x^2*y + 1/x - y/3"), "@(x,y)x.^2.*y-y/3+1./x");
  EXPECT_EQ(code("x^2 + y, 'Vars', {y, x}"), "@(y,x)x.^2+y");
  EXPECT_EQ(code("x^2 + y, 'vars', [y x]"), "@(y,x)x.^2+y");
  EXPECT_EQ(code("[x; 2], 'Vars', {x, 'z'}"), "@(x,z)[x;2]");
  EXPECT_EQ(code("p(1)*w(2) + x, 'Vars', {p, x, w}"), "@(in1,x,in3)in1(1,:).*in3(:,2)+x");
  EXPECT_EQ(code("sym(2)"), "@()2");
  EXPECT_EQ(code("sym([])"), "@()zeros(0,0)");
  EXPECT_EQ(code("x*sym(2)^70/3"), "@(x)3.935305402391371e+20.*x");
  EXPECT_EQ(text("matlabFunction(x + y, 'Vars', {x})"), "error Eigenkleid:symbolic:badInput");
  EXPECT_EQ(text("matlabFunction(x, 'Vars', {x, x})"), "error Eigenkleid:symbolic:badInput");
  EXPECT_EQ(text("matlabFunction(x, 'Vars', {x + 1})"), "error Eigenkleid:symbolic:badInput");
  EXPECT_EQ(text("matlabFunction(x, 'Colour', 1)"), "error Eigenkleid:symbolic:badInput");
  EXPECT_EQ(text("matlabFunction(piecewise(x < 0, 1, 2))"), "error Eigenkleid:symbolic:badInput");
  // As a function and as a file, with the values of subs. A further column of an input is a further point.
  q.in.eval(R"(
folder = tempname; mkdir(folder); addpath(folder); rng(3);
E = {p(1)^2*sin(p(2))/p(3) - x/7, sqrt(p(1))*exp(-x*p(2)) + abs(p(3)), [p(1) + x, 2; p(2)*p(3), x^p(1)], ...
     conj((2 + 1i)*p(1))*x, (p(1) + x)^3/(p(2) - 5)^2, reshape([p; x; 1; p(1)*p(2)], [1 3 2]), atan2(p(1), p(2)) + pi};
worst = 0;
for k = 1:numel(E)
  g = matlabFunction(E{k}, 'Vars', {p, x}); name = sprintf('made%d', k);
  h = matlabFunction(E{k}, 'File', fullfile(folder, name), 'Vars', {p, x});
  for n = 1:5
    a = rand(3, 1); b = rand; v = double(subs(E{k}, [p; x], [a; b]));
    worst = max([worst; abs(g(a, b) - v)(:); abs(h(a, b) - v)(:); abs(feval(name, a, b) - v)(:)]);
  end
end
g = matlabFunction(E{1}, 'Vars', {p, x}); a = rand(3, 4); b = rand(1, 4); many = g(a, b); one = zeros(1, 4);
for n = 1:4, one(n) = g(a(:, n), b(n)); end
[s, t] = matlabFunction(x + 1, x*y)(2, 3);
matlabFunction(x + 1, [x; y], 'File', fullfile(folder, 'two.m'), 'Outputs', {'s', 'q'}); [c, d] = two(4, 5);
rmpath(folder); rmdir(folder, 's');)");
  yes("worst < 1e-13 && isequal(many, one)");
  yes("s == 3 && t == 6 && c == 5 && isequal(d, [4; 5])");
}

// As in the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0).
TEST_F(Symbols, DerivativesAndCoefficients) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"jacobian([x*y; x^2], [x y])", "[y, x; 2*x, 0]"},
      {"jacobian([x*y, x^2], [x; y])", "[y, x; 2*x, 0]"},
      {"jacobian(x*y)", "[y, x]"},
      {"jacobian(3, x)", "0"},
      {"jacobian([1; 2], [x y])", "[0, 0; 0, 0]"},
      {"hessian(x^2*y, [x y])", "[2*y, 2*x; 2*x, 0]"},
      {"hessian(x^2*y)", "[2*y, 2*x; 2*x, 0]"},
      {"gradient(x^2*y, [x y])", "[2*x*y; x^2]"},
      {"coeffs(x^2 + 3*x + 2)", "[2, 3, 1]"},
      {"coeffs(x^2*y + 3*x*y + 2, x)", "[2, 3*y, y]"},
      {"coeffs(x^2*y + 3*x*y + 2)", "[2, 3, 1]"},
      {"coeffs(x^2 + 2, x, 'All')", "[1, 0, 2]"},
      {"coeffs(sym(0))", "0"},
      {"coeffs(sin(x), x)", "error Eigenkleid:symbolic:badInput"},
      {"hessian([x; y], x)", "error Eigenkleid:symbolic:badInput"},
      {"poly2sym([1 0 -2])", "x^2 - 2"},
      {"poly2sym([y 1], z)", "y*z + 1"},
      {"unique([y x x*2 - x y])", "[x, y]"},
      {"symvar([])", "[]"},
      {"(x > 0) & (x < 3)", "and(gt(x, 0), lt(x, 3))"},
      {"~((x > 0) | (y < 1))", "and(le(x, 0), ge(y, 1))"},
      {"(x == y) & true", "x == y"},
      {"(x == y) | true", "1"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("[c, t] = coeffs(x^2*y + 3*x*y + 2, x); isequal(c, [y, 3*y, 2]) && isequal(t, [x^2, x, 1])");
  yes("[c, t] = coeffs(x^2*y + 3*x*y + 2, [x y]); isequal(c, [1, 3, 2]) && isequal(t, [x^2*y, x*y, 1])");
  yes("isequal(size(jacobian([x; y], sym([]))), [2 0]) && isequal(sym2poly(x^3 - 2*x + 5), [1 0 -2 5])");
  yes("[t, k] = ismember([x y; 1 z], [z x]); isequal(t, logical([1 0; 0 1])) && isequal(k, [2 0; 0 1])");
  yes("all([x - x, 0] == zeros(1, 2)) && any([0 x]) && isequal(find([x 0 y] ~= 0), [1 3])");
  yes("any(logical([x y] == [x x] & [true false])) && ~any(logical([x y] == [x x] & [false true]))");
  yes("isequal(string([x x + 1]), [\"x\", \"x + 1\"]) && abs(ellipticK(0.5) - ellipke(0.5)) < 1e-15");
  // Without a rule, this form gives an empty result and a warning.
  yes("lastwarn(''); [s, p, c] = solve(sin(x) + x == 3, x, 'ReturnConditions', true); [~, id] = lastwarn; "
      "isempty(s) && isempty(c) && strcmp(id, 'Eigenkleid:symbolic:notSolved')");
  yes("[s, p, c] = solve(x^2 == 4, x, 'ReturnConditions', true); isequal(s, [-2; 2]) && all(logical(c)) && isempty(p)");
}

// The factors are those of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0), which gives them as one product. As
// a vector, CORA (TU Munich) takes them one by one.
TEST_F(Symbols, Factors) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"x^2 - 1", "[x - 1, x + 1]"},
      {"x^3 - y^3", "[x - y, x^2 + x*y + y^2]"},
      {"x^4 + 4", "[x^2 - 2*x + 2, x^2 + 2*x + 2]"},
      {"x^2 - 2", "x^2 - 2"},
      {"6*x^2 - 6", "[6, x - 1, x + 1]"},
      {"x^2/4 - 1", "[1/4, x - 2, x + 2]"},
      {"1 - x^2", "[-1, x - 1, x + 1]"},
      {"x^2 + 2*x*y + y^2", "[x + y, x + y]"},
      {"x^10 - 1", "[x - 1, x + 1, x^4 - x^3 + x^2 - x + 1, x^4 + x^3 + x^2 + x + 1]"},
      {"(x^2 - 1)/(x^2 + 3*x + 2)", "[x - 1, 1/(x + 2)]"},
      {"sin(x)^2 - 1", "[sin(x) - 1, sin(x) + 1]"},
      {"x*sqrt(x) - x", "[x, sqrt(x) - 1]"},
      {"x^3 + y^3 + z^3 - 3*x*y*z", "[x + y + z, x^2 - x*y - x*z + y^2 - y*z + z^2]"},
      {"sym(-12)", "[-1, 2, 2, 3]"},
      {"sym(3)/4", "[3, 1/2, 1/2]"},
      {"sym(1)", "1"},
      {"sym(6)^30/6^30*97", "97"},
      {"vpa(x/3, 5) + 1", "error Eigenkleid:symbolic:tooLarge"},
      {"[x y]", "error Eigenkleid:symbolic:badInput"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(std::string("factor(") + c.first + ")"), c.second) << c.first;
  yes("f = factor(sym(2)^70*3); numel(f) == 71 && isequal(prod(f), sym(2)^70*3)");
  yes("isequal(expand(5), sym(5)) && isequal(factor(12), [2 2 3])");
}

// Values of the symbolic package 3.2.2 of GNU Octave (SymPy 1.14.0) as far as it has the function; it has no mean and
// blkdiag, and gives round(5/2) = 2.
TEST_F(Symbols, LinearAlgebra) {
  const std::vector<std::pair<const char*, const char*>> cases = {
      {"cross([x y z], [1 0 0])", "[0, z, -y]"},
      {"cross([x; y; z], [1 2 3])", "[3*y - 2*z; -3*x + z; 2*x - y]"},
      {"cross([x 1; y 2; z 3], [1 x; 0 y; 0 z])", "[0, -3*y + 2*z; z, 3*x - z; -y, -2*x + y]"},
      {"cross([1 2 3], [x y z]')", "[-3*y + 2*z, 3*x - z, -2*x + y]"},
      {"dot([1i*x y], [1 2])", "-1i*x + 2*y"},
      {"dot([x y; 1 2], [1 2; 3 4])", "[x + 3, 2*y + 8]"},
      {"kron([x y], [1; 2])", "[x, y; 2*x, 2*y]"},
      {"norm([x y])", "sqrt(x^2 + y^2)"},
      {"norm([x 3; 4 y], 'fro')", "sqrt(x^2 + y^2 + 25)"},
      {"norm([x y], 1)", "abs(x) + abs(y)"},
      {"norm(sym([1 -5; 3 1]), 1)", "6"},
      {"norm(sym([1 -5; 3 1]), inf)", "6"},
      {"norm(sym([1 -5]), inf)", "5"},
      {"cumsum([x y; 1 2])", "[x, y; x + 1, y + 2]"},
      {"cumprod([x y 3])", "[x, x*y, 3*x*y]"},
      {"mean([x y; 1 2])", "[x/2 + 1/2, y/2 + 1]"},
      {"blkdiag([x y], z)", "[x, y, 0; 0, 0, z]"},
      {"rref([x y; 2*x 3*y])", "[1, 0; 0, 1]"},
      {"rref([1 x 2; 2 2*x 5])", "[1, x, 0; 0, 0, 1]"},
      {"null([x y; 2*x 2*y])", "[-y/x; 1]"},
      {"charpoly([x 1; 1 y])", "[1, -x - y, x*y - 1]"},
      {"adjoint([x y; z 1])", "[1, -y; -z, x]"},
      {"eig([x 0; 0 x])", "[x; x]"},
      {"eig(sym([2 1; 1 2]))", "[1; 3]"},
      {"eig(sym([0 1; -1 0]))", "[-1i; 1i]"},
      {"floor(sym(-5)/2)", "-3"},
      {"[ceil(sym(-5)/2), fix(sym(-5)/2), round(sym(-5)/2), round(sym(5)/2)]", "[-2, -2, -3, 3]"},
      {"floor(sym(pi))", "3"},
      {"max(sym([1 5 2]))", "5"},
      {"mod(sym(7), 3)", "1"},
      {"numden(x/y + 1)", "x + y"},
      {"taylor(exp(x), x, 0, 'Order', 4)", "x^3/6 + x^2/2 + x + 1"},
      {"taylor(sin(x))", "x^5/120 - x^3/6 + x"},
      {"taylor(log(x), x, 1, 'Order', 3)", "x - (x - 1)^2/2 - 1"},
      {"norm([x y; 1 2])", "error Eigenkleid:symbolic:badInput"},
      {"cross([x y], [1 2])", "error Eigenkleid:cross:badSize"},
      {"dot([x y], [1 2 3])", "error Eigenkleid:dot:sizeMismatch"},
  };
  for (const auto& c : cases) EXPECT_EQ(text(c.first), c.second) << c.first;
  yes("rank([x y; 2*x 2*y]) == 1 && rank([x y; y x]) == 2 && ~any(isnan([x y])) && all(isfinite([x y]))");
  yes("[n, d] = numden([x/y + 1, sym(3)/4]); isequal(n, [x + y, 3]) && isequal(d, [y, 4])");
  yes("A = [x 1 0; 1 y 2; 0 1 x]; isequal(simplify(A*adjoint(A) - det(A)*eye(3)), sym(zeros(3)))");
  yes("A = sym([2 0 0; 1 2 1; -1 0 1]); [V, D] = eig(A); isequal(A*V, V*D) && isequal(size(V), [3 3])");
  yes("A = sym([2 1; 0 2]); [V, D] = eig(A); isequal(A*V, V*D) && isequal(size(V), [2 1])");
}

// The tests of the Robotics Toolbox put symbolic numbers into arrays of numbers.
TEST_F(Symbols, NumbersInNumericArrays) {
  yes("J = zeros(2); J(:, 1) = [sym(1)/2; sym(pi)]; isa(J, 'double') && isequal(J, [0.5 0; pi 0])");
  yes("J = int8([1 2]); J(1) = sym(5)/2; isa(J, 'int8') && isequal(J, [3 2])");
  yes("J = []; J(:, 1) = [x; 1]; isa(J, 'sym') && isequal(J, [x; 1])");
  EXPECT_EQ(interp::repr(q.in.eval("J = zeros(2); try, J(1) = x; id = ''; catch e, id = e.identifier; end, "
                                   "strcmp(id, 'Eigenkleid:symbolic:notNumeric') && isequal(J, zeros(2))")),
            "logical 1x1 1");
}

// The form that the code generator of the Robotics Toolbox takes: t0 for one expression, else the name of the variable,
// without the zeros.
TEST_F(Symbols, CCode) {
  const auto code = [&](const std::string& c) { return q.in.eval("ccode(" + c + ")").text(); };
  EXPECT_EQ(code("x^2*sin(a) + 1/sym(3)"), "  t0 = pow(x, 2.0)*sin(a) + 1.0/3.0;");
  EXPECT_EQ(code("-x/(2*y) + sqrt(x)*pi"), "  t0 = M_PI*sqrt(x) - (1.0/2.0)*x/(y);");
  EXPECT_EQ(code("1/(x + y)^2 - abs(x)"), "  t0 = -fabs(x) + 1.0/pow(x + y, 2.0);");
  EXPECT_EQ(q.in.eval("T = [x 0; y^a 1]; ccode(T)").text(), "  T[0][0] = x;\n  T[1][0] = pow(y, a);\n  T[1][1] = 1.0;");
  EXPECT_EQ(text("ccode(x + 1i)"), "error Eigenkleid:symbolic:noCode");
}

TEST_F(Symbols, SavedValues) {
  q.in.eval(R"(
syms t real; syms f(t); n = [tempname '.mat'];
v = {sym('x', [2 2]), [sin(x)^2/3 - 1i*pi == t, piecewise(t < 2, t^a, 7)], f, vpa(sym(1)/3, 5)*x, sym([]), ...
     sym('q', 'positive'), sym(10)^60/7, atan2(x, y) + abs(a)};
w = struct('e', x*y); save(n, 'v', 'w'); r = load(n); delete(n); ok = numel(r.v) == numel(v);
for k = 1:numel(v)
  ok = ok && isequal(r.v{k}, v{k}) && isequal(char(r.v{k}), char(v{k})) && strcmp(class(r.v{k}), class(v{k}));
end)");
  yes("ok && isequal(r.w.e, x*y) && isequal(sqrt(r.v{6}^2), r.v{6}) && isequal(char(r.v{3}(2)), 'f(2)')");
  // Damaged words give an error, whatever they are.
  std::string s;
  sym::store(sym::sum({sym::power(sym::symbol("x"), sym::number(Fraction(BigInt(-2), BigInt(3)))), sym::pi(),
                       sym::function("sin", {sym::symbol("y", sym::Assumption::Real)}), sym::number(7)}),
             s);
  EXPECT_EQ(sym::Printer::text(sym::StoredReader::read(s)), "sin(y) + pi + 7 + 1/x^(2/3)") << s;
  std::mt19937 g(14);
  int bad = 0;
  for (int k = 0; k < 3000; ++k) {
    std::string d = s;
    d[g() % d.size()] = "NCSFRWPU 0123456789-/x"[g() % 22];
    if (g() % 4 == 0) d.resize(g() % d.size());
    try {
      sym::StoredReader::read(d);
    } catch (const Eigenkleid::Error&) {
      ++bad;
    }
  }
  EXPECT_GT(bad, 1000);
}

// The functions with many digits have the values of the numeric ones, also on the cuts of complex functions.
TEST_F(Symbols, DecimalFunctions) {
  q.in.eval(R"(
names = {'asin', 'acos', 'atan', 'sinh', 'cosh', 'asinh', 'acosh', 'atanh', 'sqrt', 'log', 'tan', 'tanh', 'exp', 'sin', ...
         'cos', 'abs', 'sign'};
points = {2, -2, 0.3, -0.3, 1.5, 0.5i, -2i, 2i, 1 + 2i, -1 + 2i, -1 - 2i, 3 - 0.2i, -0.7, 20, 1e-8, -1e-8, 355};
worst = 0;
for k = 1:numel(names)
  for j = 1:numel(points)
    v = double(vpa(feval(names{k}, sym(points{j})), 25)); w = feval(names{k}, points{j});
    if isequal(points{j}, -2) && k == 8, w = conj(w); end  % the symbolic form is -atanh(2), as in the package
    if isfinite(w), worst = max(worst, abs(v - w) / (abs(w) + 1e-12)); end
  end
end
a = vpa(exp(vpa(log(sym(3)), 400)), 390); r = abs(a - 3) < sym(10)^-380;)");
  EXPECT_LT(q.in.eval("worst").elementAs<double>(0), 1e-11);
  yes("logical(r)");
}

TEST_F(Symbols, Piecewise) {
  yes("syms t; f = piecewise(abs(t) < 2, 1, abs(t) > 2, 0); s = char(f); "
      "strcmp(s, 'piecewise(lt(abs(t), 2), 1, gt(abs(t), 2), 0)')");
  yes("isequal([subs(f, t, 1), subs(f, t, -3)], sym([1 0]))");
  yes("isequal(subs(piecewise(t < 2, t, 7), t, 5), sym(7))");
  EXPECT_EQ(text("subs(f, t, 2)"), "error Eigenkleid:symbolic:noValue");
  EXPECT_EQ(text("piecewise(t, 1)"), "error Eigenkleid:symbolic:badInput");
}

TEST_F(Symbols, ArraysAndFunctionsOfOneArgument) {
  yes("strcmp(class(x), 'sym') && isa([x 1], 'sym') && isequal(size([x y; 1 2]), [2 2]) && numel([x; y]) == 2");
  yes("A = [x y]; A(3) = 5; isequal(A, [x y 5]) && isequal(A(2), y) && isequal(A', [x; y; 5])");
  yes("isequal([x 95 0], [x, sym(95), sym(0)]) && length([x 1 2]) == 3 && ~isequal(x, y)");
  yes("isempty(symvar(sym(1))) && isequal(unique([1 1]), 1) && ~isnumeric(x)");
  yes("syms f(t); strcmp(class(f), 'symfun') && isa(f, 'sym') && isequal(formula(f), f(t))");
  yes("syms f(t); isequal(char(f(2)), 'f(2)') && isequal(char(diff(f(t)*t, t)), 't*diff(f(t), t) + f(t)')");
}

// CORA asks this to find the states that an output depends on.
TEST_F(Symbols, PartsOfExpressions) {
  yes("has(x^2 + y, x) && has(x^2 + y, x^2) && ~has(x^2 + y, sym('z')) && ~has(sym(3), x) && ~has(3, x)");
  yes("has(x + y + 1, x + y) && has(sin(x + y), x + y) && ~has(x + 2*y, x + y) && has(x, x)");
  yes("r = has([x y; x*y 2], x); islogical(r) && isequal(r, [true false; true false])");
  yes("isequal(has([x y 1], [x y]), [true true false]) && isequal(size(has(sym(zeros(0, 2)), x)), [0 2])");
}

// The converter of CORA for SpaceEx models moves all terms of a relation to one side.
TEST_F(Symbols, SidesOfRelations) {
  yes("e = x <= y + 2; isequal(lhs(e), x) && isequal(rhs(e), y + 2) && isequal(lhs([x == 1, y == 2]), [x y])");
  yes("e = (x == y) - y; isequal(lhs(e), x - y) && isequal(rhs(e), sym(0)) && isequal(1 + (x < y), x + 1 < y + 1)");
  yes("e = x >= 100; isequal(lhs(e), sym(100)) && isequal(rhs(e), x) && isequal(lhs(e - rhs(e)), 100 - x)");
  yes("isequal(hasSymType([x == 1, x <= 1, x], 'eq'), [true false false])");
  yes("isequal(str2sym([\"x + 1\"; \"-981/100\"]), [x + 1; sym(-981)/100])");
  EXPECT_EQ(text("lhs(x + 1)"), "error Eigenkleid:symbolic:badInput");
  EXPECT_EQ(text("2*(x == y)"), "error Eigenkleid:symbolic:relation");
  EXPECT_EQ(text("(x == 1) - (x == y)"), "error Eigenkleid:symbolic:relation");
}

TEST_F(Symbols, Errors) {
  EXPECT_EQ(text("sym(1)/0"), "error Eigenkleid:symbolic:divideByZero");
  EXPECT_EQ(text("sym(NaN)"), "error Eigenkleid:symbolic:notFinite");
  EXPECT_EQ(text("sym(1i) < 2 && true"), "error Eigenkleid:symbolic:notReal");
  EXPECT_EQ(text("str2sym('1 +')"), "error Eigenkleid:symbolic:badText");
  EXPECT_EQ(text("double(x)"), "error Eigenkleid:symbolic:notNumeric");
  EXPECT_EQ(text("inv([x x; 1 1])"), "error Eigenkleid:symbolic:singular");
  EXPECT_EQ(text("[x y]*[x y]"), "error Eigenkleid:innerdim");
  EXPECT_EQ(text("sym(10)^(sym(10)^10)"), "error Eigenkleid:symbolic:tooLarge");
  EXPECT_THROW(q.in.eval("if x, end"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("if x < y, end"), Eigenkleid::Error);
  for (const char* bad : {"syms 1", "syms('a b')", "syms f()", "syms f(1)"})
    EXPECT_THROW(q.in.eval(bad), Eigenkleid::Error) << bad;
}

}  // namespace
