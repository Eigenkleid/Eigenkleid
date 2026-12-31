// Eigenkleid: linear algebra with symbolic matrices, and C code for expressions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SymbolicArrays_H
#define Eigenkleid_SymbolicArrays_H

#include "SymbolicSolve.h"

namespace Eigenkleid {
namespace internal {
namespace sym {

// A matrix by columns.
struct Matrix {
  size_t rows = 0, cols = 0;
  List v;

  Expr& operator()(size_t i, size_t j) { return v[i + j * rows]; }
  const Expr& operator()(size_t i, size_t j) const { return v[i + j * rows]; }
  static Matrix zeros(size_t m, size_t n) { return {m, n, List(m * n, number(0))}; }

  static Matrix product(const Matrix& a, const Matrix& b) {
    Matrix r = zeros(a.rows, b.cols);
    for (size_t i = 0; i < a.rows; ++i)
      for (size_t j = 0; j < b.cols; ++j) {
        List t;
        for (size_t k = 0; k < a.cols; ++k) t.push_back(sym::product({a(i, k), b(k, j)}));
        r(i, j) = sum(t);
      }
    return r;
  }
  static Matrix kron(const Matrix& a, const Matrix& b) {
    Matrix r = zeros(a.rows * b.rows, a.cols * b.cols);
    for (size_t j = 0; j < r.cols; ++j)
      for (size_t i = 0; i < r.rows; ++i)
        r(i, j) = sym::product({a(i / b.rows, j / b.cols), b(i % b.rows, j % b.cols)});
    return r;
  }

  // The reduced row echelon form; pivots gets the columns of the leading ones. A pivot with symbols counts as not zero.
  Matrix reduced(std::vector<size_t>& pivots) const {
    Matrix a = *this;
    for (Expr& e : a.v) e = simplify(e);
    pivots.clear();
    for (size_t j = 0; j < cols && pivots.size() < rows; ++j) {
      const size_t top = pivots.size();
      // A number is the best pivot, and then the shortest expression.
      size_t best = rows;
      for (size_t i = top; i < rows; ++i) {
        if (isZero(a(i, j))) continue;
        if (best == rows || std::make_pair(!isNumber(a(i, j)), weight(a(i, j))) <
                                std::make_pair(!isNumber(a(best, j)), weight(a(best, j))))
          best = i;
      }
      if (best == rows) continue;
      for (size_t k = 0; k < cols; ++k) std::swap(a(top, k), a(best, k));
      const Expr p = a(top, j);
      for (size_t k = j; k < cols; ++k) a(top, k) = simplify(quotient(a(top, k), p));
      for (size_t i = 0; i < rows; ++i) {
        const Expr f = a(i, j);
        if (i == top || isZero(f)) continue;
        for (size_t k = j; k < cols; ++k) a(i, k) = simplify(minus(a(i, k), sym::product({f, a(top, k)})));
      }
      pivots.push_back(j);
    }
    return a;
  }
  // A basis of the x with A * x = 0, one column for each free column of the echelon form.
  Matrix nullSpace() const {
    std::vector<size_t> pivots;
    const Matrix a = reduced(pivots);
    Matrix r{cols, 0, {}};
    for (size_t j = 0; j < cols; ++j) {
      if (std::count(pivots.begin(), pivots.end(), j)) continue;
      List x(cols, number(0));
      x[j] = number(1);
      for (size_t k = 0; k < pivots.size(); ++k) x[pivots[k]] = negative(a(k, j));
      r.v.insert(r.v.end(), x.begin(), x.end());
      ++r.cols;
    }
    return r;
  }
  // The coefficients of det(x * I - A), the one of x^n first: M1 = A, c1 = -trace(M1), and then M(k + 1) = A * (Mk +
  // ck * I) and c(k + 1) = -trace(M(k + 1)) / (k + 1) (Faddeev & LeVerrier). last gets the matrix before the final
  // step.
  List characteristic(Matrix* last = nullptr) const {
    List c{number(1)};
    Matrix m = zeros(rows, rows);
    for (size_t k = 1; k <= rows; ++k) {
      for (size_t i = 0; i < rows; ++i) m(i, i) = sum({m(i, i), c.back()});
      if (last) *last = m;
      m = product(*this, m);
      List t;
      for (Expr& e : m.v) e = simplify(e);
      for (size_t i = 0; i < rows; ++i) t.push_back(m(i, i));
      c.push_back(simplify(times(Fraction(-1, int64_t(k)), sum(t))));
    }
    return c;
  }
  // The matrix with A * adjoint = det(A) * I
  Matrix adjoint() const {
    Matrix m = zeros(rows, rows);
    characteristic(&m);
    for (Expr& e : m.v) e = simplify(rows % 2 ? e : negative(e));
    return m;
  }
  // The zeros of the characteristic polynomial, each as often as it is there.
  List eigenvalues() const {
    const Expr x = symbol("el_l");
    const List c = characteristic();
    List t, found, r;
    for (size_t k = 0; k < c.size(); ++k)
      t.push_back(sym::product({c[k], power(x, number(int64_t(c.size() - 1 - k)))}));
    if (!Quotient::factors(sum(t), 3000000, found)) fail("tooLarge", "eig: the characteristic polynomial is too large");
    for (const Expr& f : found) {
      if (!contains(f, x)) continue;
      for (const Expr& s : Solver::of(f, x)) r.push_back(s);
    }
    Solver::sort(r);
    return r;
  }
};

// Whole numbers near a number, for functions such as floor; a value with a symbol stays a function.
inline Expr toWhole(const std::string& name, const Expr& e) {
  if (!isNumber(e)) {
    Symbols names;
    symbols(e, names);
    if (names.empty() && isReal(e)) {
      const double v = value(e);
      if (std::abs(v) < 1e15 && std::abs(v - std::round(v)) > 1e-6)
        return number(int64_t(name == "floor"  ? std::floor(v)
                              : name == "ceil" ? std::ceil(v)
                              : name == "fix"  ? std::trunc(v)
                                               : std::round(v)));
    }
    return make(Kind::Function, {}, name, {e});
  }
  const auto whole = [&](const Fraction& f) {
    if (f.isInteger()) return f;
    BigInt q = f.top.abs() / f.bottom;  // towards 0
    const bool below = f.sign() < 0;
    if (name == "round" ? !((f.top.abs() + f.top.abs()) / f.bottom - q - q).isZero()
                        : name == (below ? "floor" : "ceil"))
      q = q + BigInt(1);
    return Fraction(below ? -q : q);
  };
  return number(ComplexFraction(whole(e->number.re), whole(e->number.im)));
}

// An expression as C code for double: pow, sqrt and fabs of math.h, and 1.0/3.0 for a fraction.
class CCode {
 public:
  static std::string of(const Expr& e) { return print(e, 0); }

 private:
  static std::string number(const Fraction& f) {
    const auto whole = [](const BigInt& n) { return n.text() + ".0"; };
    if (f.isInteger()) return whole(f.top);
    return whole(f.top) + "/" + whole(f.bottom);
  }
  // Levels: 1 inside of a sum, 2 of a product, 3 of a denominator.
  static std::string print(const Expr& e, int level) {
    const auto closed = [&](const std::string& s, int own) { return level > own ? "(" + s + ")" : s; };
    static const std::map<std::string, const char*> names = {
        {"sin", "sin"},     {"cos", "cos"},     {"tan", "tan"},   {"asin", "asin"}, {"acos", "acos"},
        {"atan", "atan"},   {"sinh", "sinh"},   {"cosh", "cosh"}, {"tanh", "tanh"}, {"asinh", "asinh"},
        {"acosh", "acosh"}, {"atanh", "atanh"}, {"exp", "exp"},   {"log", "log"},   {"atan2", "atan2"},
        {"abs", "fabs"},    {"floor", "floor"}, {"ceil", "ceil"}, {"fix", "trunc"}, {"round", "round"},
        {"erf", "erf"}};
    switch (e->kind) {
      case Kind::Number: {
        if (!e->number.isReal()) break;
        const std::string s = number(e->number.re);
        return level > 1 && (s[0] == '-' || s.find('/') != std::string::npos) ? "(" + s + ")" : s;
      }
      case Kind::Constant:
        return "M_PI";
      case Kind::Symbol:
        return e->name;
      case Kind::Function: {
        if (e->name == "sign") {
          const std::string x = print(e->args[0], 0);
          return "((" + x + " > 0) - (" + x + " < 0))";
        }
        const auto f = names.find(e->name);
        if (f == names.end()) break;
        std::string s;
        for (const Expr& x : e->args) s += (s.empty() ? "" : ", ") + print(x, 0);
        return f->second + ("(" + s + ")");
      }
      case Kind::Power: {
        const Expr &b = e->args[0], &p = e->args[1];
        if (isRealNumber(p) && p->number.sign() < 0)
          return closed("1.0/" + print(power(b, sym::number(-p->number)), 3), 1);
        if (isRealNumber(p) && p->number == Fraction(1, 2)) return "sqrt(" + print(b, 0) + ")";
        return "pow(" + print(b, 0) + ", " + print(p, 0) + ")";
      }
      case Kind::Product: {
        std::string top, bottom;
        for (const Expr& x : Printer::factors(e)) {
          const bool below = x->kind == Kind::Power && isRealNumber(x->args[1]) && x->args[1]->number.sign() < 0;
          std::string& s = below ? bottom : top;
          if (isNumber(x) && x->number == ComplexFraction(-1))
            s += "-";
          else
            s += (s.empty() || s == "-" ? "" : "*") +
                 print(below ? power(x->args[0], sym::number(-x->args[1]->number)) : x, 2);
        }
        if (top.empty() || top == "-") top += "1.0";
        return closed(bottom.empty() ? top : top + "/(" + bottom + ")", 1);
      }
      case Kind::Sum: {
        std::string s;
        Expr rest;
        for (const Expr& x : Printer::terms(e)) {
          const bool less = coefficient(x, rest).sign() < 0;
          s += s.empty() ? print(x, 1) : (less ? " - " : " + ") + print(less ? negative(x) : x, 1);
        }
        return closed(s, 0);
      }
      default:
        break;
    }
    fail("noCode", "ccode: there is no C code for " + Printer::text(e));
  }
};

}  // namespace sym
}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_SymbolicArrays_H
