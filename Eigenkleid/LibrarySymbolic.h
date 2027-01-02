// Eigenkleid: the class sym and the functions for symbolic expressions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibrarySymbolic_H
#define Eigenkleid_LibrarySymbolic_H

#include "Files.h"
#include "Library.h"
#include "SymbolicIntegral.h"
#include "SymbolicArrays.h"

namespace Eigenkleid {
namespace internal {

// The column has the number of the expression of each element, from 1; the first expression is 0, for elements that got
// no value. An object with the names of arguments is a function such as f(t), of class symfun.
template <typename Config>
struct SymObject : ArrayObject<Config> {
  using Parent = ArrayObject<Config>;
  using Parent::columns;
  using Parent::count;
  using Parent::dims;
  using typename Parent::Base;
  using typename Parent::Index;
  using typename Parent::L;
  using typename Parent::O;
  using typename Parent::Op;
  using Ptr = HandleObject::Ptr;
  using Caller = HandleObject::Caller;
  using Expr = sym::Expr;
  using List = sym::List;

  List table{sym::number(0)};
  std::vector<std::string> arguments;
  Expr collected;  // the expression of collect, so that children gives its powers in order and with their coefficients

  SymObject() : Parent(1) {}
  static const SymObject* of(const Array& a) { return dynamic_cast<const SymObject*>(arrayObject(a)); }
  std::string className() const override { return arguments.empty() ? "sym" : "symfun"; }
  bool isA(const std::string& n) const override { return n == "sym" || n == className(); }

  static std::shared_ptr<SymObject> make(Dims d, List v) {
    auto t = std::make_shared<SymObject>();
    t->dims = normalized(std::move(d));
    t->columns[0].clear();
    for (size_t k = 0; k < v.size(); ++k) t->columns[0].push_back(double(k) + 2);
    t->table.insert(t->table.end(), v.begin(), v.end());
    return t;
  }
  static Array array(Dims d, List v) { return Array::object(make(std::move(d), std::move(v))); }
  static Array scalar(const Expr& e) { return array({1, 1}, {e}); }
  List list() const {
    List v;
    for (const double x : columns[0]) v.push_back(table[size_t(x) - 1]);
    return v;
  }
  Expr at(size_t k) const { return table[size_t(columns[0][k]) - 1]; }

  Base like(Dims d) const override {
    auto t = std::make_shared<SymObject>();
    t->table = table;
    t->collected = collected;
    t->dims = normalized(std::move(d));
    t->columns[0].assign(size_t(numelOf(t->dims)), 1);
    return t;
  }
  Base copied() const override { return std::make_shared<SymObject>(*this); }
  Base converted(const Array& a) const override { return from(a); }
  std::vector<std::vector<double>> adopted(const Parent& other) override {
    const auto& t = static_cast<const SymObject&>(other);
    std::vector<double> v = t.columns[0];
    for (double& x : v) x += double(table.size());
    table.insert(table.end(), t.table.begin(), t.table.end());
    return {v};
  }

  // ---- values of other classes ----

  // The expression that a program means with a number: multiples of pi, and fractions.
  static Expr fromNumber(double x) {
    if (!std::isfinite(x)) sym::fail("notFinite", "Inf and NaN cannot be symbolic");
    if (x != std::floor(x)) {
      const Fraction r = Fraction::near(x / 3.14159265358979323846);
      if (r.bottom.bits() <= 10 && r.top.bits() <= 20 &&
          std::abs(r.value() * 3.14159265358979323846 - x) <= 4e-16 * std::abs(x))
        return sym::times(r, sym::pi());
    }
    return sym::number(Fraction::near(x));
  }
  static std::shared_ptr<SymObject> from(const Array& a) {
    if (const SymObject* s = of(a)) {
      auto t = std::make_shared<SymObject>(*s);
      t->arguments.clear();
      t->collected = nullptr;
      return t;
    }
    List v;
    if (a.is(ClassId::Char) || a.is(ClassId::String) || L::isCellText(a)) {
      for (const std::string& s : L::textRows(a, "Expression")) v.push_back(parse(s));
      const Dims d = a.is(ClassId::Char) ? Dims{Index(v.size()), 1} : a.dims();
      return make(d, std::move(v));
    }
    if (a.is(ClassId::Cell)) {
      for (const Array& x : a.data<Array>()) {
        const auto t = from(x);
        if (t->count() != 1) sym::fail("badInput", "Each cell must have one expression");
        v.push_back(t->at(0));
      }
      return make(a.dims(), std::move(v));
    }
    if (!isArithmeticClass(a.classId()))
      sym::fail("badInput", std::string("A value of class ") + a.className() + " cannot be symbolic");
    if (a.isComplex()) {
      for (const std::complex<double>& z : a.full().template convertedTo<std::complex<double>>())
        v.push_back(sym::sum({fromNumber(z.real()), sym::times(ComplexFraction(0, 1), fromNumber(z.imag()))}));
      return make(a.dims(), std::move(v));
    }
    if (a.is(ClassId::Int64) || a.is(ClassId::UInt64)) {
      const Array whole = a.full();
      if (a.is(ClassId::Int64))
        for (const int64_t x : whole.data<int64_t>()) v.push_back(sym::number(Fraction(BigInt(x))));
      else
        for (const uint64_t x : whole.data<uint64_t>())
          v.push_back(sym::number(Fraction((BigInt(int64_t(x >> 32)) << 32) + BigInt(int64_t(x & 0xffffffff)))));
    } else {
      for (const double x : a.full().template convertedTo<double>()) v.push_back(fromNumber(x));
    }
    return make(a.dims(), std::move(v));
  }

  // ---- texts to expressions ----

  static Expr parse(const std::string& s) {
    try {
      syntax::ParseOptions opt;
      return expression(*syntax::Parser(opt).parseExpression(s), s);
    } catch (const SyntaxError&) {
      sym::fail("badText", "'" + s + "' is not an expression");
    }
  }
  static const char* relationName(Op op) {
    return op == Op::Eq   ? "eq"
           : op == Op::Ne ? "ne"
           : op == Op::Lt ? "lt"
           : op == Op::Le ? "le"
           : op == Op::Gt ? "gt"
           : op == Op::Ge ? "ge"
                          : nullptr;
  }
  static bool isCondition(const Expr& e) {
    return e->kind == sym::Kind::Relation ||
           (e->kind == sym::Kind::Function && (e->name == "and" || e->name == "or" || e->name == "not"));
  }
  static bool hasRelation(const Expr& e, const std::string& name) {
    return (e->kind == sym::Kind::Relation && e->name == name) ||
           std::any_of(e->args.begin(), e->args.end(), [&](const Expr& x) { return hasRelation(x, name); });
  }
  // a & b, a | b and ~a of conditions and numbers. Numbers go away.
  static Expr joint(bool both, const Expr& a, const Expr& b) {
    for (const Expr* x : {&a, &b})
      if (!sym::isNumber(*x) && !isCondition(*x))
        sym::fail("notLogical", "The operators & and | need conditions or numbers");
    for (const bool first : {true, false}) {
      const Expr &x = first ? a : b, &y = first ? b : a;
      if (!sym::isNumber(x)) continue;
      if (sym::isZero(x) == both) return sym::number(both ? 0 : 1);
      return sym::isNumber(y) ? sym::number(sym::isZero(y) ? 0 : 1) : y;
    }
    return sym::equal(a, b) ? a : sym::function(both ? "and" : "or", {a, b});
  }
  static Expr opposite(const Expr& e) {
    static const std::map<std::string, const char*> other = {{"eq", "ne"}, {"ne", "eq"}, {"lt", "ge"},
                                                             {"ge", "lt"}, {"gt", "le"}, {"le", "gt"}};
    if (sym::isNumber(e)) return sym::number(sym::isZero(e) ? 1 : 0);
    if (e->kind == sym::Kind::Relation) return sym::relation(other.at(e->name), e->args[0], e->args[1]);
    if (!isCondition(e)) sym::fail("notLogical", "The operator ~ needs a condition or a number");
    if (e->name == "not") return e->args[0];
    return joint(e->name == "or", opposite(e->args[0]), opposite(e->args[1]));
  }
  static Expr operation(Op op, const Expr& a, const Expr& b) {
    if (const char* name = relationName(op)) return sym::relation(name, a, b);
    if (op == Op::And || op == Op::Or) return joint(op == Op::And, a, b);
    // A term that is added to a relation, or subtracted from it, goes to both sides.
    const bool left = a->kind == sym::Kind::Relation, right = b->kind == sym::Kind::Relation;
    if (left != right && !isCondition(left ? b : a) && (op == Op::Add || (left && op == Op::Sub))) {
      const Expr &r = left ? a : b, &x = left ? b : a;
      return sym::relation(r->name, operation(op, r->args[0], x), operation(op, r->args[1], x));
    }
    if (left || right) sym::fail("relation", "An equation cannot be a part of an expression");
    switch (op) {
      case Op::Add:
        return sym::sum({a, b});
      case Op::Sub:
        return sym::minus(a, b);
      case Op::Mul:
      case Op::EMul:
        return sym::product({a, b});
      case Op::Div:
      case Op::EDiv:
        return sym::quotient(a, b);
      case Op::LDiv:
      case Op::ELDiv:
        return sym::quotient(b, a);
      case Op::Pow:
      case Op::EPow:
        return sym::power(a, b);
      default:
        sym::fail("operator", std::string("Operator '") + syntax::opName(op) + "' is not defined for symbolic values");
    }
  }
  // A number in the text s, with all its digits. The program has only the nearest double.
  static Fraction numberAt(const syntax::NumberExpr& n, const std::string& s) {
    if (n.integer.width) {
      const uint64_t b = n.integer.bits;
      return n.value < 0 ? Fraction::near(n.value)
                         : Fraction((BigInt(int64_t(b >> 32)) << 32) + BigInt(int64_t(b & 0xffffffff)));
    }
    size_t at = 0;
    for (int line = 1; line < n.loc.line && at != std::string::npos; ++line) at = s.find('\n', at) + 1;
    at += size_t(n.loc.col - 1);
    if (at >= s.size() || !(std::isdigit(static_cast<unsigned char>(s[at])) || s[at] == '.'))
      sym::fail("badText", "'" + s + "' has a number that cannot be read");
    return Fraction::read(s, at);
  }
  static Expr expression(const syntax::Expr& x, const std::string& s) {
    using syntax::ExprKind;
    switch (x.kind) {
      case ExprKind::Number: {
        const auto& n = static_cast<const syntax::NumberExpr&>(x);
        return sym::number(n.imag ? ComplexFraction(0, numberAt(n, s)) : numberAt(n, s));
      }
      case ExprKind::Ident: {
        const std::string& n = static_cast<const syntax::IdentExpr&>(x).name;
        return n == "pi" ? sym::pi() : sym::symbol(n);
      }
      case ExprKind::Unary: {
        const auto& u = static_cast<const syntax::UnaryExpr&>(x);
        const Expr e = expression(*u.operand, s);
        if (u.op == Op::Minus) return sym::negative(e);
        if (u.op == Op::Plus) return e;
        break;
      }
      case ExprKind::Binary: {
        const auto& b = static_cast<const syntax::BinaryExpr&>(x);
        return operation(b.op, expression(*b.lhs, s), expression(*b.rhs, s));
      }
      case ExprKind::Index: {
        const auto& f = static_cast<const syntax::IndexExpr&>(x);
        if (f.type != syntax::IndexType::Paren || f.base->kind != ExprKind::Ident || f.args.empty()) break;
        List v;
        for (const auto& a : f.args) v.push_back(expression(*a, s));
        return application(static_cast<const syntax::IdentExpr&>(*f.base).name, v);
      }
      default:
        break;
    }
    sym::fail("badText", "The text has a part that is not a symbolic expression");
  }
  // A function by its name; eq(a, b) and the like are relations.
  static Expr application(const std::string& name, const List& v) {
    static const std::set<std::string> relations = {"eq", "ne", "lt", "le", "gt", "ge"};
    return relations.count(name) && v.size() == 2 ? sym::relation(name, v[0], v[1]) : sym::function(name, v);
  }

  // ---- as a value of the language ----

  bool texts(std::vector<std::string>& out) const override {
    out.clear();
    for (const Expr& e : list()) out.push_back(sym::Printer::text(e));
    return true;
  }
  // One text, as code of the math language.
  std::string text() const {
    if (count() == 1) return sym::Printer::text(at(0));
    if (dims.size() > 2) sym::fail("badInput", "The text of an array with more than two dimensions is not supported");
    std::string s = "[";
    for (Index i = 0; i < dims[0]; ++i) {
      if (i) s += "; ";
      for (Index j = 0; j < dims[1]; ++j) s += (j ? ", " : "") + sym::Printer::text(at(size_t(i + j * dims[0])));
    }
    return s + "]";
  }
  // The layout belongs to Eigenkleid: the words of each expression, and the arguments of a function such as f(t).
  bool saved(HandleObject::Parts& out) const override {
    std::vector<Array> v, names;
    for (const Expr& e : list()) {
      std::string s;
      sym::store(e, s);
      v.push_back(Array::charRow(s));
    }
    for (const std::string& n : arguments) names.push_back(Array::charRow(n));
    const Index n = Index(names.size());
    out = {{"expressions", Array::make(ClassId::Cell, dims, std::move(v))},
           {"arguments", Array::make(ClassId::Cell, {n ? 1 : 0, n}, std::move(names))}};
    return true;
  }
  static Array restored(const Array& expressions, const Array& names) {
    List v;
    for (const std::string& s : L::textRows(expressions, "Expression")) v.push_back(sym::StoredReader::read(s));
    auto t = make(expressions.dims(), std::move(v));
    if (!names.isEmpty()) t->arguments = L::textRows(names, "Arguments");
    return Array::object(t);
  }
  bool asNumbers(Array& out) const override {
    if (!names().empty())
      sym::fail("notNumeric", "An expression with symbols cannot be an element of an array of numbers");
    return out = numeric(), true;
  }
  Array numeric() const {
    std::vector<std::complex<double>> v;
    for (const Expr& e : list()) v.push_back(sym::complexValue(e));
    Array r = Array::make(ClassId::Double, dims, std::move(v), true);
    r.narrowComplex();
    return r;
  }
  sym::Matrix matrix(const std::string& who, bool square = false) const {
    if (dims.size() > 2) sym::fail("badInput", who + ": the input must be a matrix");
    if (square) requireSquare(*this, who.c_str());
    return {size_t(dims[0]), size_t(dims[1]), list()};
  }
  static Array array(sym::Matrix m) { return array({Index(m.rows), Index(m.cols)}, std::move(m.v)); }
  bool compared(Array& out) const override {
    std::vector<std::string> v;
    texts(v);
    out = Array::cellRow({Array::make(ClassId::String, dims, std::move(v))});
    return true;
  }
  // Whether a condition holds: an equation, when both sides have the same expanded form.
  static bool holds(const Expr& e) {
    if (sym::isNumber(e)) return !sym::isZero(e);
    if (!isCondition(e)) sym::fail("notLogical", "The expression has no logical value");
    if (e->name == "not") return !holds(e->args[0]);
    if (e->name == "and") return holds(e->args[0]) && holds(e->args[1]);
    if (e->name == "or") return holds(e->args[0]) || holds(e->args[1]);
    const Expr difference = sym::minus(e->args[0], e->args[1]);
    const bool equation = e->name == "eq" || e->name == "ne";
    if (equation && sym::isZero(difference)) return e->name == "eq";
    if (equation && sym::isNotZero(difference)) return e->name == "ne";
    const Expr d = sym::simplify(sym::expand(difference));
    if (e->name == "eq") return sym::isZero(d);
    if (e->name == "ne") return !sym::isZero(d);
    // Exact numbers can be smaller than a double.
    const double x = sym::isRealNumber(d) ? double(d->number.sign()) : sym::value(d);
    return e->name == "lt" ? x < 0 : e->name == "le" ? x <= 0 : e->name == "gt" ? x > 0 : x >= 0;
  }
  // The value of each condition; for other expressions, whether they are different from zero.
  Array conditions() const {
    std::vector<uint8_t> v;
    for (const Expr& e : list())
      v.push_back(isCondition(e) || sym::isNumber(e) ? holds(e) : !sym::isZero(sym::simplify(e)));
    return Array::make(ClassId::Logical, dims, std::move(v));
  }
  bool truth(bool& t) const override {
    const List v = list();
    t = !v.empty() && std::all_of(v.begin(), v.end(), holds);
    return true;
  }
  // f(x) of a function with one argument.
  bool keyed() const override { return arguments.size() == 1; }
  Array lookup(const Array& key) const override {
    const auto x = from(key);
    List v;
    for (const Expr& e : x->list()) v.push_back(sym::substitute(at(0), {known(sym::symbol(arguments[0]))}, {e}));
    return array(x->dims, std::move(v));
  }

  // ---- operators ----

  static Array elementwise(const SymObject& a, const SymObject& b, const char* name,
                           const std::function<Expr(const Expr&, const Expr&)>& f) {
    List v;
    const Dims d = Parent::paired(
        a.dims, b.dims, name, [&](const Dims& s) { v.resize(size_t(numelOf(s))); },
        [&](size_t i, size_t j, size_t k) { v[k] = f(a.at(i), b.at(j)); });
    return array(d, std::move(v));
  }
  static Array matrixProduct(const SymObject& a, const SymObject& b) {
    if (a.dims.size() > 2 || b.dims.size() > 2 || a.dims[1] != b.dims[0])
      raise("Incorrect dimensions for matrix multiplication", "Eigenkleid:innerdim");
    const Index m = a.dims[0], n = b.dims[1], l = a.dims[1];
    List v;
    for (Index j = 0; j < n; ++j)
      for (Index i = 0; i < m; ++i) {
        List terms;
        for (Index k = 0; k < l; ++k) terms.push_back(sym::product({a.at(size_t(i + k * m)), b.at(size_t(k + j * l))}));
        v.push_back(sym::sum(terms));
      }
    return array({m, n}, std::move(v));
  }
  static void requireSquare(const SymObject& a, const char* who) {
    if (a.dims.size() > 2 || a.dims[0] != a.dims[1])
      raise(std::string(who) + ": the matrix must be square", "Eigenkleid:square");
  }
  // The determinant of the last n rows with the columns in use, by its first row; known keeps the smaller ones.
  static Expr minorOf(const List& m, Index size, Index row, unsigned columnsUsed, std::map<unsigned, Expr>& known) {
    if (row == size) return sym::number(1);
    const auto it = known.find(columnsUsed);
    if (it != known.end()) return it->second;
    List terms;
    int sign = 1;
    for (Index j = 0; j < size; ++j) {
      if (!(columnsUsed >> j & 1)) continue;
      const Expr& x = m[size_t(row + j * size)];
      if (!sym::isZero(x))
        terms.push_back(
            sym::product({sym::number(sign), x, minorOf(m, size, row + 1, columnsUsed & ~(1u << j), known)}));
      sign = -sign;
    }
    return known[columnsUsed] = sym::sum(terms);
  }
  static Expr determinant(const List& m, Index n) {
    if (n > 12) sym::fail("tooLarge", "The matrix is too large for a symbolic determinant");
    std::map<unsigned, Expr> known;
    return minorOf(m, n, 0, (1u << n) - 1, known);
  }
  // By the cofactors, which stay short for the sparse matrices of coordinate transforms.
  static Array inverse(const SymObject& a) {
    requireSquare(a, "inv");
    const Index n = a.dims[0];
    const List m = a.list();
    const Expr d = sym::simplify(determinant(m, n));
    if (sym::isZero(d)) sym::fail("singular", "inv: the matrix is singular");
    List v(m.size());
    for (Index i = 0; i < n; ++i)
      for (Index j = 0; j < n; ++j) {
        List rest;
        for (Index c = 0; c < n; ++c)
          for (Index r = 0; r < n; ++r)
            if (r != i && c != j) rest.push_back(m[size_t(r + c * n)]);
        const Expr cofactor = sym::simplify(determinant(rest, n - 1));
        v[size_t(j + i * n)] = sym::quotient((i + j) % 2 ? sym::negative(cofactor) : cofactor, d);
      }
    return array({n, n}, std::move(v));
  }
  bool unary(Op op, const Array& a, Array& out) const override {
    if (op == Op::Plus) return out = a, true;
    if (op == Op::CTranspose) {
      if (!Parent::unary(op, a, out)) return false;
      return out = of(out)->each(sym::conjugate), true;
    }
    if (op == Op::Not) return out = each(opposite), true;
    if (op != Op::Minus) return Parent::unary(op, a, out);
    List v = list();
    for (Expr& e : v) e = sym::negative(e);
    return out = array(dims, std::move(v)), true;
  }
  bool binary(Op op, const Array& a, const Array& b, Array& out) const override {
    const auto x = from(a), y = from(b);
    const bool scalars = x->count() == 1 || y->count() == 1;
    if (op == Op::Mul && !scalars) return out = matrixProduct(*x, *y), true;
    if (op == Op::Div && y->count() != 1) return out = matrixProduct(*x, *of(inverse(*y))), true;
    if (op == Op::LDiv && x->count() != 1) return out = matrixProduct(*of(inverse(*x)), *y), true;
    if (op == Op::Pow && x->count() != 1) {
      requireSquare(*x, "mpower");
      int64_t n = 0;
      if (y->count() != 1 || !sym::isNumber(y->at(0)) || !y->at(0)->number.isInteger() ||
          !y->at(0)->number.re.top.small(n) || std::abs(n) > 1000)
        sym::fail("badPower", "The power of a symbolic matrix must be an integer");
      const Array base = n < 0 ? inverse(*x) : Array::object(x);
      List one(size_t(numelOf(x->dims)), sym::number(0));
      for (Index k = 0; k < x->dims[0]; ++k) one[size_t(k * (x->dims[0] + 1))] = sym::number(1);
      out = array(x->dims, std::move(one));
      for (int64_t k = 0; k < std::abs(n); ++k) out = matrixProduct(*of(out), *of(base));
      return true;
    }
    out = elementwise(*x, *y, syntax::opName(op), [op](const Expr& p, const Expr& q) { return operation(op, p, q); });
    return true;
  }

  // ---- functions ----

  Array each(const std::function<Expr(const Expr&)>& f) const {
    List v = list();
    for (Expr& e : v) e = f(e);
    return array(dims, std::move(v));
  }
  // Joins the elements along the first dimension that is not 1, or along the given one.
  Array reduced(const std::vector<Array>& args, const std::function<Expr(const List&)>& f) const {
    size_t dim = args.size() > 1 ? L::dimArg(args[1]) : size_t(L::defaultDim(args[0]));
    Dims d = dims;
    while (d.size() <= dim) d.push_back(1);
    Index pre = 1;
    for (size_t k = 0; k < dim; ++k) pre *= d[k];
    const Index n = d[dim], post = numelOf(d) / std::max<Index>(pre * n, 1);
    d[dim] = 1;
    List v;
    for (Index p = 0; p < post; ++p)
      for (Index i = 0; i < pre; ++i) {
        List x;
        for (Index j = 0; j < n; ++j) x.push_back(at(size_t(i + j * pre + p * pre * n)));
        v.push_back(f(x));
      }
    return array(d, std::move(v));
  }
  Expr givenVariable(const Array& a) const {
    const List v = given(a);
    if (v.size() != 1) sym::fail("badInput", "The variable must be one symbol");
    return v[0];
  }
  // The expressions of an argument that can name symbols by texts.
  List given(const Array& a) const {
    List v = from(a)->list();
    const bool cells = a.is(ClassId::Cell);
    for (size_t k = 0; k < v.size(); ++k)
      if (L::isText(cells ? a.data<Array>()[k] : a)) v[k] = known(v[k]);
    return v;
  }

  bool call(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
            std::vector<Array>& out) const override {
    using sym::Expr;
    static const std::map<std::string, Op> operators = {
        {"power", Op::EPow}, {"mpower", Op::Pow}, {"ldivide", Op::ELDiv}, {"mldivide", Op::LDiv}};
    static const std::set<std::string> functions = {
        "sin",   "cos",   "tan",       "asin",      "acos", "atan", "sinh",   "cosh",  "tanh",
        "asinh", "acosh", "atanh",     "exp",       "log",  "sqrt", "abs",    "sign",  "conj",
        "real",  "imag",  "ellipticK", "ellipticE", "erf",  "erfi", "sinint", "cosint"};
    static const std::set<std::string> places = {"diag", "tril", "triu"};
    if (const auto o = operators.find(name); o != operators.end() && args.size() == 2)
      return out = {O::binary(o->second, args[0], args[1])}, true;
    if (name == "atan2" && args.size() == 2) {
      out = {elementwise(*from(args[0]), *from(args[1]), "atan2",
                         [](const Expr& y, const Expr& x) { return sym::function("atan2", {y, x}); })};
      return true;
    }
    if (name == "subs" && (args.size() == 2 || args.size() == 3) && of(args[0])) {
      // Without the old expression it is the default variable.
      const bool two = args.size() == 2;
      const Array& news = args.back();
      List f = two ? List{variableOf(names())} : given(args[1]), t = from(news)->list();
      if (f.size() == 1 && t.size() > 1 && count() == 1) {  // one result for each value
        const Expr e = at(0);
        List v;
        for (const Expr& x : t) v.push_back(sym::substitute(e, f, {x}));
        return out = {array(from(news)->dims, std::move(v))}, true;
      }
      if (t.size() == 1) t.resize(f.size(), t[0]);
      if (f.size() != t.size()) sym::fail("sizeMismatch", "subs: there must be one new value for each old one");
      return out = {each([&](const Expr& e) { return sym::substitute(e, f, t); })}, true;
    }
    if ((name == "isequal" || name == "isequaln") && args.size() > 1 &&
        std::all_of(args.begin(), args.end(),
                    [](const Array& a) { return of(a) || (isArithmeticClass(a.classId()) && !a.is(ClassId::Char)); })) {
      bool same = true;
      const auto first = from(args[0]);
      for (size_t k = 1; same && k < args.size(); ++k) {
        const auto x = from(args[k]);
        same = x->dims == first->dims;
        for (size_t j = 0; same && j < x->count(); ++j)
          same = sym::equal(x->at(j), first->at(j)) && sym::sameNumbers(x->at(j), first->at(j));
      }
      return out = {Array::logical(same)}, true;
    }
    if (name == "ismember" && args.size() == 2) {
      // Equal expressions get equal numbers.
      std::map<Expr, double, sym::Less> places;
      for (Array& a : args) {
        const auto x = from(a);
        std::vector<double> v;
        for (const Expr& e : x->list()) v.push_back(places.emplace(e, double(places.size())).first->second);
        a = Array::make(ClassId::Double, x->dims, std::move(v));
      }
      return out = library(name, args, nargout), true;
    }
    if (Parent::call(name, args, nargout, library, out)) return true;
    if (linearAlgebra(name, args, nargout, library, out)) return true;
    static const std::set<std::string> derivatives = {"jacobian", "hessian", "gradient"};
    if (derivatives.count(name) && args.size() == 2 && !of(args[0]) && isArithmeticClass(args[0].classId())) {
      const auto e = from(args[0]);
      args[0] = Array::object(e);
      return e->call(name, args, nargout, library, out);
    }
    if (args.empty() || arrayObject(args[0]) != this) return false;
    if (name == "string" && args.size() == 1) {
      std::vector<std::string> v;
      texts(v);
      return out = {Array::make(ClassId::String, dims, std::move(v))}, true;
    }
    if (args.size() == 1 && functions.count(name))
      return out = {each([&](const Expr& e) { return sym::function(name, {e}); })}, true;
    if (places.count(name)) {
      std::vector<Array> a = args;
      a[0] = Parent::numbers(dims, 1);
      out = library(name, std::move(a), nargout);
      return out[0] = Array::object(Parent::taken(out[0])), true;
    }
    if (name == "diff") {
      if (args.size() > 3) return false;
      // diff(e), diff(e, x), diff(e, n) and diff(e, x, n)
      Expr x;
      double n = 1;
      for (size_t k = 1; k < args.size(); ++k)
        if (isArithmeticClass(args[k].classId()) && !args[k].is(ClassId::Char))
          n = L::num(args[k]);
        else
          x = givenVariable(args[k]);
      if (!x) {
        x = variableOf(names());
      }
      if (!(n >= 0 && n <= 1000)) sym::fail("badInput", "diff: the order must be a non-negative integer");
      out = {each([&](Expr e) {
        for (double k = 0; k < n; ++k) e = sym::derivative(e, x);
        return e;
      })};
      return true;
    }
    // Of conditions, or of the elements that are not zero.
    if (name == "any" || name == "all" || name == "find") {
      args[0] = conditions();
      return out = library(name, args, nargout), true;
    }
    if (name == "unique" && args.size() == 1) {
      // By name, and other expressions by their texts, as the class string has them.
      std::vector<std::string> texts;
      const List v = list();
      for (const Expr& e : v) texts.push_back(sym::Printer::text(e));
      std::vector<Array> names{Array::make(ClassId::String, dims, std::move(texts))};
      out = library(name, names, 3);
      List r;
      for (const double k : out[1].template convertedTo<double>()) r.push_back(v[size_t(k) - 1]);
      const Dims d = out[0].dims();
      return out[0] = array(d, std::move(r)), true;
    }
    if (name == "sum") return out = {reduced(args, [](const List& v) { return sym::sum(v); })}, true;
    if (name == "prod") return out = {reduced(args, [](const List& v) { return sym::product(v); })}, true;
    // The variable in args[1], else x or the first one.
    const auto variable = [&] { return args.size() > 1 ? givenVariable(args[1]) : variableOf(names()); };
    if (name == "collect" && args.size() < 3) {
      const Expr x = variable();
      auto r = std::make_shared<SymObject>(*of(each([&](const Expr& e) { return sym::collect(e, x); })));
      r->collected = x;
      return out = {Array::object(r)}, true;
    }
    if (name == "jacobian" || name == "gradient" || name == "hessian") {
      if (args.size() > 2) return false;
      List x;
      if (args.size() > 1)
        x = given(args[1]);
      else
        for (const auto& n : names()) x.push_back(n.second);
      const Index m = Index(count()), n = Index(x.size());
      if (name != "jacobian" && m != 1) sym::fail("badInput", name + ": the first input must be one expression");
      List v;
      for (const Expr& p : x)
        for (const Expr& e : list()) v.push_back(sym::derivative(e, p));
      if (name == "jacobian") return out = {array({m, n}, std::move(v))}, true;
      if (name == "gradient") return out = {array({n, 1}, std::move(v))}, true;
      List w;
      for (const Expr& p : x)
        for (const Expr& e : v) w.push_back(sym::derivative(e, p));
      return out = {array({n, n}, std::move(w))}, true;
    }
    if (name == "factor" && args.size() == 1) {
      if (count() != 1) sym::fail("badInput", "factor: one expression is needed");
      const Expr e = at(0);
      List v;
      if (sym::isNumber(e)) {
        if (e->number.digits()) sym::fail("badInput", "factor: decimal numbers have no factors");
        // The prime factors, those of the denominator as fractions, with -1 for a negative number.
        if (!e->number.isReal()) return out = {scalar(e)}, true;
        if (e->number.sign() < 0) v.push_back(sym::number(-1));
        for (const bool below : {false, true}) {
          BigInt n = below ? e->number.re.bottom : e->number.re.top.abs();
          if (n.isOne() && (below || !e->number.re.bottom.isOne() || !v.empty())) continue;
          const auto add = [&](const BigInt& p) {
            v.push_back(sym::number(below ? Fraction(BigInt(1), p) : Fraction(p)));
          };
          // The function for double takes numbers up to 2^53; small primes go out of larger ones first.
          for (int64_t p = 2; n.bits() > 53 && p < 100000; p += p == 2 ? 1 : 2)
            while (n.bits() > 53 && (n % BigInt(p)).isZero()) add(BigInt(p)), n = n / BigInt(p);
          int64_t left = 0;
          if (n.bits() > 53 || !n.small(left)) sym::fail("tooLarge", "factor: the number is too large");
          for (const double p :
               library("factor", {Array::scalar(double(left))}, 1).at(0).template convertedTo<double>())
            if (p != 1 || v.empty()) add(BigInt(int64_t(p)));
        }
      } else if (!sym::Quotient::factors(e, 3000000, v)) {
        sym::fail("tooLarge", "factor: the expression is too large, or has decimal numbers");
      }
      const Index n = Index(v.size());
      return out = {array({1, n}, std::move(v))}, true;
    }
    if (name == "taylor") return out = {taylor(args)}, true;
    if (name == "coeffs") return out = coefficients(args, nargout), true;
    if (name == "sym2poly" && args.size() == 1) {
      const sym::Symbols all = names();
      if (count() != 1 || all.size() > 1) sym::fail("badInput", "sym2poly: a polynomial in one variable is needed");
      bool free = true;
      const auto c = sym::coefficients(at(0), all.empty() ? sym::symbol("x") : all.begin()->second, free);
      if (!free || (!c.empty() && c.begin()->first < 0))
        sym::fail("badInput", "sym2poly: a polynomial in one variable is needed");
      std::vector<std::complex<double>> v(c.empty() ? 1 : size_t(c.rbegin()->first) + 1);
      for (const auto& p : c) v[v.size() - 1 - size_t(p.first)] = sym::complexValue(p.second);
      const Index n = Index(v.size());
      Array r = Array::make(ClassId::Double, {1, n}, std::move(v), true);
      r.narrowComplex();
      return out = {r}, true;
    }
    if (name == "solve" && args.size() > 2 && L::isText(args[args.size() - 2]) &&
        L::lower(args[args.size() - 2].text()) == "returnconditions") {
      // The rules of solve have no conditions, and need no parameters.
      const bool wanted = O::isTrue(args.back());
      args.resize(args.size() - 2);
      try {
        if (!call(name, args, 1, library, out)) return false;
      } catch (const Error& e) {
        // Without a rule there is an empty result with this warning, as programs expect it of this form.
        if (e.identifier().find(":symbolic:notSolved") == std::string::npos) throw;
        library("warning", {Array::chars("Eigenkleid:symbolic:notSolved"), Array::chars("%s"), Array::chars(e.what())},
                0);
        out = {array({0, 0}, {})};
      }
      if (wanted && of(out[0])) {
        const auto solutions = of(out[0]);
        out.push_back(array({solutions->count() ? 1 : 0, 0}, {}));
        out.push_back(solutions->each([](const Expr&) { return sym::number(1); }));
      }
      return true;
    }
    if (name == "solve") return out = solved(args, nargout), true;
    if (name == "int" && args.size() < 5) {
      // int(e), int(e, x), int(e, a, b) and int(e, x, a, b)
      const std::vector<Array> given = args;
      if (args.size() == 3) args.resize(1);
      const Expr x = variable();
      if (given.size() < 3) return out = {each([&](const Expr& e) { return sym::Integral::of(e, x); })}, true;
      const Expr a = from(given[given.size() - 2])->at(0), b = from(given.back())->at(0);
      return out = {each([&](const Expr& e) { return sym::Integral::between(e, x, a, b); })}, true;
    }
    if (name == "has" && args.size() == 2) {
      // Whether each element contains one of the given expressions, in the sense of subs.
      const List parts = from(args[1])->list();
      std::vector<uint8_t> v;
      for (const Expr& e : list())
        v.push_back(std::any_of(parts.begin(), parts.end(), [&](const Expr& x) { return sym::hasPart(e, x); }));
      return out = {Array::make(ClassId::Logical, dims, std::move(v))}, true;
    }
    if (name == "symvar" && args.size() == 2) {
      // The n symbols that are nearest to x.
      const double n = L::num(args[1]);
      if (!(n >= 0 && n == std::floor(n))) sym::fail("badInput", "symvar: the number must be a whole one");
      List v = ordered(names());
      if (double(v.size()) > n) v.resize(size_t(n));
      const Index m = Index(v.size());
      return out = {array({m ? 1 : 0, m}, std::move(v))}, true;
    }
    if (name == "hasSymType" && args.size() == 2) {
      const std::string type = L::text(args[1], "Type");
      static const std::set<std::string> relations = {"eq", "ne", "lt", "le", "gt", "ge"};
      if (!relations.count(type)) sym::fail("badInput", "hasSymType: the type '" + type + "' is not supported");
      std::vector<uint8_t> v;
      for (const Expr& e : list()) v.push_back(hasRelation(e, type));
      return out = {Array::make(ClassId::Logical, dims, std::move(v))}, true;
    }
    if (args.size() != 1) return false;
    if (name == "lhs" || name == "rhs")
      return out = {each([&](const Expr& e) {
               if (e->kind != sym::Kind::Relation) sym::fail("badInput", name + ": the input must be a relation");
               // CORA takes a >= b as b <= a here.
               return e->args[(name == "rhs") != (e->name == "ge" || e->name == "gt")];
             })},
             true;
    if (name == "children") {
      if (count() != 1) sym::fail("badInput", "children: one expression is needed");
      List v = children(at(0));
      const Index n = Index(v.size());
      auto r = make({1, n}, std::move(v));
      r->collected = collected;
      return out = {Array::object(r)}, true;
    }
    if (name == "simplify") return out = {each(sym::simplify)}, true;
    if (name == "expand") return out = {each(sym::expand)}, true;
    if (name == "formula" || name == "full") return out = {array(dims, list())}, true;
    // No symbolic value counts as a real array, as in the symbolic package of GNU Octave.
    if (name == "isreal") return out = {Array::logical(false)}, true;
    if (name == "det") {
      requireSquare(*this, "det");
      return out = {scalar(determinant(list(), dims[0]))}, true;
    }
    if (name == "inv") return out = {inverse(*this)}, true;
    if (name == "trace") {
      requireSquare(*this, "trace");
      List v;
      for (Index k = 0; k < dims[0]; ++k) v.push_back(at(size_t(k * (dims[0] + 1))));
      return out = {scalar(sym::sum(v))}, true;
    }
    if (name == "symvar") {
      List v;
      for (const auto& n : names()) v.push_back(n.second);
      const Index n = Index(v.size());
      return out = {array({n ? 1 : 0, n}, std::move(v))}, true;
    }
    if (name == "char") return out = {Array::charRow(text())}, true;
    if (name == "double" || name == "single") {
      const Array r = numeric();
      return out = {name == "single" ? O::convert(r, ClassId::Single) : r}, true;
    }
    if (name == "logical") return out = {conditions()}, true;
    return false;
  }
  // Functions of vectors and matrices, where one of several inputs can have numbers.
  bool linearAlgebra(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
                     std::vector<Array>& out) const {
    static const std::set<std::string> pairs = {"cross", "dot", "kron", "blkdiag"};
    const auto isValue = [](const Array& a) {
      return of(a) || (isArithmeticClass(a.classId()) && !a.is(ClassId::Char));
    };
    if (pairs.count(name)) {
      const size_t values = name == "cross" || name == "dot" ? std::min<size_t>(args.size(), 2) : args.size();
      if (values < 2 || !std::all_of(args.begin(), args.begin() + std::ptrdiff_t(values), isValue)) return false;
      if (name == "kron" || name == "blkdiag") {
        sym::Matrix r = from(args[0])->matrix(name);
        for (size_t k = 1; k < args.size(); ++k) {
          const sym::Matrix b = from(args[k])->matrix(name);
          if (name == "kron") {
            r = sym::Matrix::kron(r, b);
            continue;
          }
          sym::Matrix all = sym::Matrix::zeros(r.rows + b.rows, r.cols + b.cols);
          for (size_t j = 0; j < r.cols; ++j)
            for (size_t i = 0; i < r.rows; ++i) all(i, j) = r(i, j);
          for (size_t j = 0; j < b.cols; ++j)
            for (size_t i = 0; i < b.rows; ++i) all(r.rows + i, r.cols + j) = b(i, j);
          r = std::move(all);
        }
        return out = {array(std::move(r))}, true;
      }
      // Two vectors can have different directions; the result has the one of the first.
      auto a = from(args[0]), b = from(args[1]);
      const auto isVector = [](const SymObject& x) { return x.dims.size() == 2 && (x.dims[0] == 1 || x.dims[1] == 1); };
      if (a->dims != b->dims) {
        if (!isVector(*a) || !isVector(*b) || a->count() != b->count())
          raise(name + ": the sizes of the inputs must agree", "Eigenkleid:" + name + ":sizeMismatch");
        b->dims = a->dims;
      }
      std::vector<Array> rest{Array::object(a)};
      if (args.size() > 2) rest.push_back(args[2]);
      if (name == "dot") {
        const Array p = elementwise(*of(a->each(sym::conjugate)), *b, "dot",
                                    [](const Expr& x, const Expr& y) { return sym::product({x, y}); });
        rest[0] = p;
        return out = {of(p)->reduced(rest, [](const List& v) { return sym::sum(v); })}, true;
      }
      size_t dim = 0;
      if (args.size() > 2)
        dim = L::dimArg(args[2]);
      else
        while (dim < a->dims.size() && a->dims[dim] != 3) ++dim;
      if (dim >= a->dims.size() || a->dims[dim] != 3)
        raise("cross: both inputs must have 3 elements in one dimension", "Eigenkleid:cross:badSize");
      Index step = 1;
      for (size_t k = 0; k < dim; ++k) step *= a->dims[k];
      List v(a->count());
      for (size_t k = 0; k < v.size(); ++k) {
        const size_t i = k / size_t(step) % 3, base = k - i * size_t(step), p = base + (i + 1) % 3 * size_t(step),
                     q = base + (i + 2) % 3 * size_t(step);
        v[k] = sym::minus(sym::product({a->at(p), b->at(q)}), sym::product({a->at(q), b->at(p)}));
      }
      return out = {array(a->dims, std::move(v))}, true;
    }
    if ((name == "max" || name == "min" || name == "sort" || name == "mod" || name == "rem") && !args.empty()) {
      // The order of numbers; an expression with symbols has none.
      std::vector<Array> a = args;
      for (Array& x : a)
        if (const SymObject* s = of(x)) {
          if (!s->names().empty()) return false;
          x = s->numeric();
        }
      out = library(name, a, nargout);
      return out[0] = Array::object(from(out[0])), true;
    }
    if (args.empty() || arrayObject(args[0]) != this) return false;
    if (name == "norm" && args.size() < 3) {
      const bool text = args.size() > 1 && L::isText(args[1]);
      const std::string kind = text ? L::lower(args[1].text()) : "";
      const double p = args.size() < 2 ? 2 : text ? (kind == "inf" ? HUGE_VAL : 0) : L::num(args[1]);
      const bool vector = dims.size() == 2 && (dims[0] == 1 || dims[1] == 1),
                 whole = kind == "fro" || (vector && p == 2);
      if (dims.size() > 2 || (text && kind != "fro" && kind != "inf") || (!whole && p != 1 && !(p == HUGE_VAL)))
        sym::fail("badInput", "norm: this norm of a symbolic array is not supported");
      if (whole) {
        List v;
        for (const Expr& e : list()) v.push_back(sym::power(sym::function("abs", {e}), sym::number(2)));
        return out = {scalar(sym::root(sym::sum(v)))}, true;
      }
      // The largest sum of the columns or rows
      const sym::Matrix m = matrix(name);
      std::vector<List> sums(vector && p == 1 ? 1 : p == 1 ? m.cols : vector ? m.v.size() : m.rows);
      for (size_t j = 0; j < m.cols; ++j)
        for (size_t i = 0; i < m.rows; ++i)
          sums[sums.size() == 1 ? 0 : p == 1 ? j : vector ? i + j : i].push_back(sym::function("abs", {m(i, j)}));
      List v;
      for (const List& s : sums) v.push_back(sym::sum(s));
      if (v.size() == 1) return out = {scalar(v[0])}, true;
      const Array all = array({1, Index(v.size())}, v);
      if (!of(all)->names().empty())
        sym::fail("badInput", "norm: the largest of several expressions with symbols is not known");
      size_t best = 0;
      for (size_t k = 1; k < v.size(); ++k)
        if (sym::value(v[k]) > sym::value(v[best])) best = k;
      return out = {scalar(v[best])}, true;
    }
    if (name == "cumsum" || name == "cumprod") {
      size_t dim = args.size() > 1 ? L::dimArg(args[1]) : size_t(L::defaultDim(args[0]));
      Index step = 1;
      for (size_t k = 0; k < std::min(dim, dims.size()); ++k) step *= dims[k];
      const Index n = dim < dims.size() ? dims[dim] : 1;
      List v = list();
      for (size_t k = 0; k < v.size(); ++k)
        if (Index(k) / step % n)
          v[k] = name == "cumsum" ? sym::sum({v[k - size_t(step)], v[k]}) : sym::product({v[k - size_t(step)], v[k]});
      return out = {array(dims, std::move(v))}, true;
    }
    if (name == "mean" && args.size() < 3 && (args.size() == 1 || !L::isText(args[1])))
      return out = {reduced(args,
                            [](const List& v) {
                              return sym::product(
                                  {sym::number(Fraction(BigInt(1), BigInt(int64_t(v.size())))), sym::sum(v)});
                            })},
             true;
    if (args.size() != 1) return false;
    if (name == "isnan" || name == "isinf" || name == "isfinite")
      return out = {Array::make(ClassId::Logical, dims, std::vector<uint8_t>(count(), name == "isfinite"))}, true;
    if (name == "floor" || name == "ceil" || name == "round" || name == "fix")
      return out = {each([&](const Expr& e) { return sym::toWhole(name, e); })}, true;
    if (name == "rref" || name == "rank") {
      std::vector<size_t> pivots;
      sym::Matrix r = matrix(name).reduced(pivots);
      return out = {name == "rank" ? Array::scalar(double(pivots.size())) : array(std::move(r))}, true;
    }
    if (name == "null") return out = {array(matrix(name).nullSpace())}, true;
    if (name == "adjoint") return out = {array(matrix(name, true).adjoint())}, true;
    if (name == "charpoly") {
      List c = matrix(name, true).characteristic();
      const Index n = Index(c.size());
      return out = {array({1, n}, std::move(c))}, true;
    }
    if (name == "eig") {
      const sym::Matrix a = matrix(name, true);
      List l = a.eigenvalues();
      if (nargout < 2) {
        const Index n = Index(l.size());
        return out = {array({n, 1}, std::move(l))}, true;
      }
      // The vectors of each value once; a matrix that lacks some has fewer columns.
      sym::Matrix all{a.rows, 0, {}};
      List values;
      for (size_t k = 0; k < l.size(); ++k) {
        if (std::any_of(l.begin(), l.begin() + std::ptrdiff_t(k), [&](const Expr& e) { return sym::equal(e, l[k]); }))
          continue;
        sym::Matrix m = a;
        for (size_t i = 0; i < a.rows; ++i) m(i, i) = sym::minus(m(i, i), l[k]);
        const sym::Matrix own = m.nullSpace();
        all.v.insert(all.v.end(), own.v.begin(), own.v.end());
        all.cols += own.cols;
        values.insert(values.end(), own.cols, l[k]);
      }
      sym::Matrix d = sym::Matrix::zeros(values.size(), values.size());
      for (size_t k = 0; k < values.size(); ++k) d(k, k) = values[k];
      return out = {array(std::move(all)), array(std::move(d))}, true;
    }
    if (name == "numden") {
      List top, bottom;
      for (const Expr& e : list()) {
        Expr n, d;
        if (!sym::Quotient::parts(e, n, d)) sym::fail("tooLarge", "numden: the expression is too large");
        // The numbers of the numerator are whole ones.
        BigInt whole(1);
        for (const Expr& t : n->kind == sym::Kind::Sum ? n->args : List{n}) {
          Expr rest;
          const ComplexFraction c = sym::coefficient(t, rest);
          for (const Fraction& f : {c.re, c.im}) whole = whole / BigInt::gcd(whole, f.bottom) * f.bottom;
        }
        n = sym::expandAll(sym::times(Fraction(whole), n), false),
        d = sym::expandAll(sym::times(Fraction(whole), d), false);
        top.push_back(n), bottom.push_back(d);
      }
      return out = {array(dims, std::move(top)), array(dims, std::move(bottom))}, true;
    }
    return false;
  }
  // taylor(e), taylor(e, x), taylor(e, x, a) and the option 'Order': the terms below that power, 6 without the option.
  Array taylor(std::vector<Array> args) const {
    double order = 6;
    if (args.size() > 2 && L::isText(args[args.size() - 2]) && L::lower(args[args.size() - 2].text()) == "order") {
      order = L::num(args.back());
      args.resize(args.size() - 2);
    }
    if (!(order >= 1 && order <= 100 && order == std::floor(order)) || args.size() > 3)
      sym::fail("badInput", "taylor: the order must be a whole number from 1 to 100");
    const Expr x = args.size() > 1 ? givenVariable(args[1]) : variableOf(names()),
               a = args.size() > 2 ? from(args[2])->at(0) : sym::number(0);
    return each([&](Expr e) {
      List v;
      Fraction factor = 1;
      for (int64_t k = 0; k < int64_t(order); ++k) {
        if (k) e = sym::derivative(e, x), factor = factor / Fraction(k);
        v.push_back(sym::product(
            {sym::number(factor), sym::substitute(e, {x}, {a}), sym::power(sym::minus(x, a), sym::number(k))}));
      }
      return sym::sum(v);
    });
  }
  // solve(e1, e2, ..., x, y, ...): one unknown gives a column of solutions. Several ones give a structure with a column
  // for each, or one output for each.
  static std::vector<Array> solved(const std::vector<Array>& args, int nargout) {
    List equations, unknowns;
    sym::Symbols all;
    for (size_t k = 0; k < args.size(); ++k) {
      const auto s = from(args[k]);
      List v = s->list();
      const bool plain = std::all_of(v.begin(), v.end(), [](const Expr& e) { return e->kind == sym::Kind::Symbol; });
      if (k > 0 && plain && !v.empty()) {
        for (Expr& x : v) {
          const auto known = all.find(x->name);
          if (L::isText(args[k]) && known != all.end()) x = known->second;
          unknowns.push_back(x);
        }
        continue;
      }
      if (!unknowns.empty()) sym::fail("badInput", "solve: the unknowns must come after the equations");
      for (const auto& n : s->names()) all.insert(n);
      equations.insert(equations.end(), v.begin(), v.end());
    }
    if (unknowns.empty()) {
      // Without unknowns, one equation takes the first symbol by name, as in the symbolic package of GNU Octave, and a
      // system all of them.
      for (const auto& n : all)
        if (unknowns.empty() || equations.size() > 1) unknowns.push_back(n.second);
      if (unknowns.empty()) unknowns.push_back(sym::symbol("x"));
    }
    std::vector<List> r;
    if (unknowns.size() == 1 && equations.size() == 1)
      r = {sym::Solver::of(equations[0], unknowns[0])};
    else
      r = sym::SystemSolver::of(equations, unknowns);
    std::vector<Array> out;
    for (List& v : r) {
      const Index n = Index(v.size());
      out.push_back(array({n, n || r.size() > 1 ? 1 : 0}, std::move(v)));
    }
    if (r.size() == 1 || nargout > 1) {
      if (nargout > int(r.size())) sym::fail("badInput", "solve: there are more outputs than unknowns");
      return out;
    }
    std::vector<std::string> fields;
    for (const Expr& x : unknowns) fields.push_back(x->name);
    Array s = Array::structArray({1, 1}, fields);
    s.mutableStruct().values = std::move(out);
    return {s};
  }
  // coeffs(p), coeffs(p, x), coeffs(p, [x y]) and coeffs(p, x, 'all'), as in the symbolic package of GNU Octave: the
  // coefficients by rising powers, but by falling ones together with the terms, or with the zeros.
  std::vector<Array> coefficients(std::vector<Array> args, int nargout) const {
    const bool all = args.size() > 1 && L::isText(args.back()) && L::lower(args.back().text()) == "all";
    if (all) args.pop_back();
    if (count() != 1 || args.size() > 2) sym::fail("badInput", "coeffs: one polynomial is needed");
    List x;
    if (args.size() > 1)
      x = given(args[1]);
    else
      for (const auto& n : names()) x.push_back(n.second);
    if (all && x.size() > 1) sym::fail("badInput", "coeffs: 'all' needs one variable");
    // The powers of each term, and the sum of the terms with these powers.
    std::map<std::vector<int64_t>, List, std::greater<std::vector<int64_t>>> parts{};
    parts[{}] = {at(0)};
    for (const Expr& p : x) {
      std::map<std::vector<int64_t>, List, std::greater<std::vector<int64_t>>> next;
      for (const auto& t : parts) {
        bool free = true;
        for (const auto& c : sym::coefficients(sym::sum(t.second), p, free)) {
          if (!free || c.first < 0) sym::fail("badInput", "coeffs: the expression is not a polynomial");
          std::vector<int64_t> key = t.first;
          key.push_back(c.first);
          next[key].push_back(c.second);
        }
      }
      parts = std::move(next);
    }
    List c, terms;
    for (const auto& t : parts) {
      List f;
      for (size_t k = 0; k < x.size(); ++k) f.push_back(sym::power(x[k], sym::number(t.first[k])));
      terms.push_back(sym::product(f));
      c.push_back(sym::sum(t.second));
    }
    if (c.empty()) c = {sym::number(0)}, terms = {sym::number(1)};
    if (all && !x.empty()) {
      List every, powers;
      const int64_t most = parts.empty() ? 0 : parts.begin()->first[0];
      if (most > 100000) sym::fail("tooLarge", "coeffs: the polynomial has too many coefficients");
      for (int64_t n = most; n >= 0; --n) {
        const auto t = parts.find({n});
        every.push_back(t == parts.end() ? sym::number(0) : sym::sum(t->second));
        powers.push_back(sym::power(x[0], sym::number(n)));
      }
      c = every, terms = powers;
    } else if (nargout < 2) {
      std::reverse(c.begin(), c.end());
    }
    const Index n = Index(c.size());
    return {array({1, n}, std::move(c)), array({1, n}, std::move(terms))};
  }
  // The terms, factors, base and exponent, arguments or sides of an expression, in the order of its text. After collect
  // in x, the terms come by falling powers of x, and a term has two parts: the coefficient and the power of x.
  List children(const Expr& e) const {
    if (collected && sym::contains(e, collected)) {
      bool free = true;
      const auto c = sym::coefficients(e, collected, free);
      List v;
      for (auto p = c.rbegin(); p != c.rend(); ++p) {
        const Expr power = sym::power(collected, sym::number(p->first));
        if (c.size() == 1) return {p->second, power};
        v.push_back(sym::product({p->second, power}));
      }
      return v;
    }
    if (e->kind == sym::Kind::Sum) {
      // A number is the first one, as in the symbolic package of GNU Octave.
      List v = sym::Printer::terms(e);
      std::stable_partition(v.begin(), v.end(), sym::isNumber);
      return v;
    }
    if (e->kind == sym::Kind::Product) return sym::Printer::factors(e);
    return e->args.empty() ? List{e} : e->args;
  }
  sym::Symbols names() const {
    sym::Symbols n;
    for (const Expr& e : list()) sym::symbols(e, n);
    return n;
  }
  // The symbols in the order in which a function takes them when none is given: by the distance of their first letter
  // from x, the later letter first, small letters before others, and then by name.
  static List ordered(const sym::Symbols& all) {
    List v;
    for (const auto& s : all) v.push_back(s.second);
    const auto key = [](const Expr& e) {
      const int c = e->name[0];
      return std::make_tuple(!std::islower(c), std::abs(std::tolower(c) - 'x'), -std::tolower(c), e->name);
    };
    std::sort(v.begin(), v.end(), [&](const Expr& a, const Expr& b) { return key(a) < key(b); });
    return v;
  }
  static Expr variableOf(const sym::Symbols& all) { return all.empty() ? sym::symbol("x") : ordered(all)[0]; }
  // The symbol that the expressions have for a name in a text, which can be a real one.
  Expr known(const Expr& x) const {
    if (x->kind == sym::Kind::Symbol)
      for (const auto& n : names())
        if (n.second->name == x->name) return n.second;
    return x;
  }
};

// Without the switch, src/LibrarySymbolic.cpp compiles nothing of the class.
template <typename Config>
void Lib<Config>::registerSymbolic(In& in) {
  if constexpr (Config::symbolic) defineSymbolic(in);
}

// A function that computes expressions: matlabFunction(e1, e2, ..., 'Vars', {x, [y; z]}, 'File', name, 'Outputs',
// names). Each cell is one input. A vector of symbols is an input in1, in2, ... by its place, whose rows, or columns
// for a row, are the symbols, so that further columns are further points.
template <typename Config>
Array matlabFunction(Interpreter<Config>& in, const std::vector<Array>& a) {
  using S = SymObject<Config>;
  using L = Lib<Config>;
  std::vector<std::shared_ptr<S>> results;
  size_t at = 0;
  for (; at < a.size() && !(L::isText(a[at]) && at > 0); ++at) results.push_back(S::from(a[at]));
  if (results.empty()) sym::fail("badInput", "matlabFunction: an expression is needed");
  std::string file;
  std::vector<std::string> outputs;
  std::vector<std::pair<std::string, std::shared_ptr<S>>> inputs;  // the name of each one, and its symbols
  bool given = false;
  for (; at < a.size(); at += 2) {
    const std::string option = L::lower(L::text(a[at], "Option"));
    if (at + 1 == a.size()) sym::fail("badInput", "matlabFunction: the option " + option + " has no value");
    const Array& value = a[at + 1];
    if (option == "file") {
      file = L::text(value, "File name");
    } else if (option == "outputs") {
      outputs = L::textRows(value, "Outputs");
    } else if (option == "vars") {
      given = true;
      inputs.clear();
      if (value.is(ClassId::Cell)) {
        for (const Array& x : value.data<Array>()) inputs.emplace_back("", S::from(x));
      } else {
        const auto x = S::from(value);
        for (const sym::Expr& e : x->list()) inputs.emplace_back("", S::make({1, 1}, {e}));
      }
    } else if (option != "optimize" && option != "comments" && option != "sparse") {
      sym::fail("badInput", "matlabFunction: the option " + option + " is not supported");
    }
  }
  sym::Symbols used;
  for (const auto& r : results)
    for (const auto& n : r->names()) used.insert(n);
  if (!given)
    for (const auto& n : used) inputs.emplace_back("", S::make({1, 1}, {n.second}));
  // The names of the inputs, and the code for each symbol.
  std::map<std::string, std::string> names;
  std::set<std::string> taken;
  for (const auto& x : inputs)
    for (const sym::Expr& e : x.second->list()) {
      if (e->kind != sym::Kind::Symbol) sym::fail("badInput", "matlabFunction: the inputs must be symbols");
      if (!taken.insert(e->name).second)
        sym::fail("badInput", "matlabFunction: the input " + e->name + " is there twice");
    }
  std::string parameters, body;
  for (size_t k = 0; k < inputs.size(); ++k) {
    const S& x = *inputs[k].second;
    std::string& name = inputs[k].first;
    if (x.count() == 1) {
      name = x.at(0)->name;
      names[name] = name;
    } else {
      name = "in" + std::to_string(k + 1);
      while (taken.count(name)) name += "_";
      const bool column = x.dims.size() == 2 && x.dims[1] == 1, row = x.dims.size() == 2 && x.dims[0] == 1;
      for (size_t j = 0; j < x.count(); ++j) {
        const std::string n = std::to_string(j + 1);
        const std::string code = name + (column ? "(" + n + ",:)" : row ? "(:," + n + ")" : "(" + n + ")");
        const std::string symbol = x.at(j)->name;
        names[symbol] = file.empty() ? code : symbol;
        if (!file.empty() && used.count(symbol)) body += "  " + symbol + " = " + code + ";\n";
      }
    }
    parameters += (k ? "," : "") + name;
  }
  const auto codeOf = [&](const S& r) {
    if (r.count() == 0) {
      std::string d;
      for (const auto n : r.dims) d += (d.empty() ? "" : ",") + std::to_string(n);
      return "zeros(" + d + ")";
    }
    if (r.count() == 1) return sym::Printer::code(r.at(0), names);
    const bool matrix = r.dims.size() == 2;
    const auto rows = matrix ? r.dims[0] : 1, columns = matrix ? r.dims[1] : Eigen::Index(r.count());
    std::string s = "[";
    for (Eigen::Index i = 0; i < rows; ++i)
      for (Eigen::Index j = 0; j < columns; ++j)
        s += (j ? "," : i ? ";" : "") + sym::Printer::code(r.at(size_t(i + j * rows)), names);
    s += "]";
    if (matrix) return s;
    std::string d;
    for (const auto n : r.dims) d += "," + std::to_string(n);
    return "reshape(" + s + d + ")";
  };
  if (file.empty()) {
    std::string code;
    for (const auto& r : results) code += (code.empty() ? "" : ",") + codeOf(*r);
    return in.makeHandle("@(" + parameters + ")" + (results.size() > 1 ? "deal(" + code + ")" : code));
  }
  if (file.size() < 2 || file.compare(file.size() - 2, 2, ".m")) file += ".m";
  const size_t slash = file.find_last_of("/\\");
  std::string name = file.substr(slash == std::string::npos ? 0 : slash + 1);
  name.resize(name.size() - 2);
  if (name.empty() || !std::isalpha(static_cast<unsigned char>(name[0])) ||
      !std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
    sym::fail("badInput", "matlabFunction: '" + name + "' is not a name of a function");
  std::string left;
  for (size_t k = 0; k < results.size(); ++k) {
    std::string own = k < outputs.size() ? outputs[k] : "out" + std::to_string(k + 1);
    while (k >= outputs.size() && taken.count(own)) own += "_";
    left += (k ? "," : "") + own;
    body += "  " + own + " = " + codeOf(*results[k]) + ";\n";
  }
  files::ofstream f(file);
  f << "function " << (results.size() > 1 ? "[" + left + "]" : left) << " = " << name << "(" << parameters << ")\n%"
    << name << "  Made by matlabFunction of Eigenkleid.\n%   The inputs are (" << parameters << ").\n"
    << body << "end\n";
  f.close();
  if (!f) raise("matlabFunction: cannot write '" + file + "'", "Eigenkleid:matlabFunction:file");
  return in.makeHandle(name);
}

template <typename Config>
void Lib<Config>::defineSymbolic(In& in) {
  using S = SymObject<Config>;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f), true); };
  static const std::set<std::string> assumptions = {"real", "positive", "integer", "rational", "clear"};
  static const auto assumption = [](const std::string& s) {
    return s == "clear" ? sym::Assumption::None : s == "positive" ? sym::Assumption::Positive : sym::Assumption::Real;
  };
  static const auto isName = [](const std::string& s) {
    return !s.empty() && (std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_') &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
  };
  // sym(x), sym('a'), and sym('a', 'real'). Only that a symbol is real or positive has an effect; the
  // words integer and rational make it real.
  // The names of the elements of an array of symbols: a1, a2, ... for a vector and a1_2 for a matrix, or the text with
  // numbers for each %d in it, which are the indices, or the number of the element for one %d.
  static const auto symbols = [](const std::string& pattern, Dims d, sym::Assumption as) {
    d = normalized(std::move(d));
    std::vector<std::string> parts{""};
    for (size_t k = 0; k < pattern.size(); ++k)
      if (pattern.compare(k, 2, "%d") == 0)
        parts.emplace_back(), ++k;
      else
        parts.back() += pattern[k];
    const bool vector = d.size() == 2 && (d[0] == 1 || d[1] == 1);
    if (parts.size() == 1) {
      for (size_t k = 0; k < (vector ? 1 : d.size()); ++k) parts.push_back(k ? "" : "");
      for (size_t k = 1; k + 1 < parts.size(); ++k) parts[k] = "_";
    }
    if (parts.size() != 2 && parts.size() != d.size() + 1)
      sym::fail("badInput", "sym: the name needs one %d, or one for each dimension");
    std::string plain;
    for (const std::string& s : parts) plain += s + "1";
    if (!isName(plain)) sym::fail("badInput", "sym: '" + pattern + "' is not a name");
    sym::List v;
    const Eigen::Index n = numelOf(d);
    v.reserve(size_t(n));
    for (Eigen::Index k = 0; k < n; ++k) {
      std::string s = parts[0];
      Eigen::Index left = k;
      for (size_t j = 1; j < parts.size(); ++j) {
        s += std::to_string((parts.size() == 2 ? k : left % d[j - 1]) + 1) + parts[j];
        if (parts.size() > 2) left /= d[j - 1];
      }
      v.push_back(sym::symbol(s, as));
    }
    return S::array(std::move(d), std::move(v));
  };
  static const auto sizeFrom = [](const Array& a) {
    Dims d;
    for (const double x : a.full().template convertedTo<double>()) {
      if (!(x == std::floor(x)) || std::abs(x) > 1e9) sym::fail("badInput", "sym: the size must have whole numbers");
      d.push_back(std::max<Eigen::Index>(Eigen::Index(x), 0));
    }
    if (d.empty()) sym::fail("badInput", "sym: the size must have whole numbers");
    if (d.size() == 1) d.push_back(d[0]);
    double n = 1;
    for (const Eigen::Index x : d) n *= double(x);
    if (n > 1e7) sym::fail("tooLarge", "sym: the array has too many elements");
    return d;
  };
  def("sym", [](In&, Values& a, int) {
    nargs(a, 1, 3);
    if (a.size() > 1 && isText(a[0]) && isArithmeticClass(a[1].classId()) && !a[1].is(ClassId::Char)) {
      if (a.size() > 2 && (!isText(a[2]) || !assumptions.count(a[2].text())))
        sym::fail("badInput", "sym: the third input is not supported");
      return one(symbols(a[0].text(), sizeFrom(a[1]), a.size() > 2 ? assumption(a[2].text()) : sym::Assumption::None));
    }
    nargs(a, 1, 2);
    if (a.size() > 1 && (!isText(a[1]) || !assumptions.count(a[1].text())))
      sym::fail("badInput", "sym: the second input is not supported");
    const auto s = S::from(a[0]);
    if (a.size() < 2) return one(Array::object(s));
    const sym::Assumption as = assumption(a[1].text());
    return one(
        s->each([as](const sym::Expr& e) { return e->kind == sym::Kind::Symbol ? sym::symbol(e->name, as) : e; }));
  });
  def("str2sym", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!isText(a[0]) && !isCellText(a[0]) && !a[0].is(ClassId::String))
      sym::fail("badInput", "str2sym: the input must be text");
    return one(Array::object(S::from(a[0])));
  });
  // syms x y f(t) A [2 3] real
  def("syms", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    std::vector<std::pair<std::string, Array>> made;
    sym::Assumption as = sym::Assumption::None;
    for (; a.size() > 1 && assumptions.count(text(a.back(), "Name")); a.pop_back())
      as = std::max(as, assumption(a.back().text()));
    // As a command, the size comes as the words of its code.
    Values given;
    for (size_t k = 0; k < a.size(); ++k) {
      if (!isText(a[k]) || a[k].text().empty() || a[k].text()[0] != '[') {
        given.push_back(a[k]);
        continue;
      }
      std::string code = a[k].text();
      while (code.back() != ']' && k + 1 < a.size()) code += " " + text(a[++k], "Size");
      const Values size = in.evalString(code, 1);
      if (size.empty()) sym::fail("badInput", "syms: '" + code + "' is not a size");
      given.push_back(size[0]);
    }
    // One size is for all names before it.
    std::vector<const Array*> sizes(given.size());
    const Array* size = nullptr;
    for (size_t k = given.size(); k-- > 0;)
      if (!isText(given[k]))
        size = &given[k];
      else
        sizes[k] = size;
    for (size_t k = 0; k < given.size(); ++k) {
      const Array& x = given[k];
      if (!isText(x)) continue;
      const std::string s = text(x, "Name");
      if (sizes[k]) {
        if (!isName(s)) raise("syms: invalid symbolic variable name '" + s + "'", "Eigenkleid:syms:InvalidName");
        made.emplace_back(s, symbols(s, sizeFrom(*sizes[k]), as));
        continue;
      }
      const size_t open = s.find('(');
      const std::string name = s.substr(0, open);
      std::vector<std::string> arguments;
      bool good = isName(name) && (open == std::string::npos || s.back() == ')');
      if (good && open != std::string::npos) {
        std::istringstream parts(s.substr(open + 1, s.size() - open - 2));
        for (std::string p; std::getline(parts, p, ',');) {
          p.erase(std::remove(p.begin(), p.end(), ' '), p.end());
          good = good && isName(p);
          arguments.push_back(p);
        }
        good = good && !arguments.empty();
      }
      if (!good) raise("syms: invalid symbolic variable name '" + s + "'", "Eigenkleid:syms:InvalidName");
      if (arguments.empty()) {
        made.emplace_back(name, S::scalar(sym::symbol(name, as)));
        continue;
      }
      sym::List v;
      for (const std::string& p : arguments) {
        v.push_back(sym::symbol(p, as));
        made.emplace_back(p, S::scalar(v.back()));
      }
      auto f = S::make({1, 1}, {sym::function(name, v)});
      f->arguments = arguments;
      made.emplace_back(name, Array::object(f));
    }
    for (auto& m : made) in.setVar(m.first, std::move(m.second));
    return {};
  });
  // For values that are not symbolic yet; the class has the functions themselves. The language has
  // symvar and formula for other values.
  for (const char* name :
       {"simplify", "expand", "subs", "collect", "children", "int", "solve", "jacobian", "hessian", "coeffs",
        "sym2poly", "numden", "charpoly", "adjoint", "taylor", "has", "lhs", "rhs", "hasSymType"})
    def(name, [name = std::string(name)](In& in, Values& a, int nargout) {
      nargs(a, 1, size_t(-1));
      if (S::of(a[0])) raise(name + ": the inputs are not supported", "Eigenkleid:" + name + ":badInput");
      a[0] = Array::object(S::from(a[0]));
      return in.callLibrary(name, a, nargout);
    });
  // The numbers c(1), ..., c(n) as c(1) * x^(n - 1) + ... + c(n).
  def("poly2sym", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    const auto c = S::from(a[0]);
    const sym::Expr x = a.size() > 1 ? S::from(a[1])->at(0) : sym::symbol("x");
    sym::List v;
    for (size_t k = 0; k < c->count(); ++k)
      v.push_back(sym::product({c->at(k), sym::power(x, sym::number(int64_t(c->count() - 1 - k)))}));
    return one(S::scalar(sym::sum(v)));
  });
  def("matlabFunction", [](In& in, Values& a, int) { return one(matlabFunction(in, a)); });
  // The complete elliptic integrals of the first and second kind of the parameter m, as ellipke gives them.
  def("ellipticK", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return in.callLibrary("ellipke", a, 1);
  });
  def("ellipticE", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(in.callLibrary("ellipke", a, 2).at(1));
  });
  // For load.
  def("el_sym_restored", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    return one(S::restored(a[0], a[1]));
  });
  // C code: "  t0 = ...;" for one expression, and "  A[0][1] = ...;" for the elements of a matrix that are not zero,
  // with the name of the variable. The Robotics Toolbox replaces t0, and sets all elements to zero before.
  def("ccode", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    const std::string own = in.builtinArgumentName(0);
    const auto e = S::from(a[0]);
    if (e->count() == 1) return one(Array::charRow("  t0 = " + sym::CCode::of(e->at(0)) + ";"));
    const sym::Matrix m = e->matrix("ccode");
    std::string s;
    for (size_t i = 0; i < m.rows; ++i)
      for (size_t j = 0; j < m.cols; ++j)
        if (!sym::isZero(m(i, j)))
          s += (s.empty() ? "  " : "\n  ") + (own.empty() ? "A0" : own) + "[" + std::to_string(i) + "][" +
               std::to_string(j) + "] = " + sym::CCode::of(m(i, j)) + ";";
    return one(Array::charRow(s));
  });
  // An empty array has no variables, as the result of a function that gives [].
  if (const typename In::Builtin* before = in.findBuiltin("symvar"))
    def("symvar", [before = *before](In& in, Values& a, int nargout) {
      if (a.empty() || !isArithmeticClass(a[0].classId()) || a[0].is(ClassId::Char) || !a[0].isEmpty())
        return before(in, a, nargout);
      a[0] = Array::object(S::from(a[0]));
      return in.callLibrary("symvar", a, nargout);
    });
  // piecewise(condition, value, ..., the value for the rest)
  def("piecewise", [](In&, Values& a, int) {
    nargs(a, 2, size_t(-1));
    sym::List v;
    for (const Array& x : a) {
      const auto s = S::from(x);
      if (s->count() != 1) sym::fail("badInput", "piecewise: the conditions and values must be scalar");
      v.push_back(s->at(0));
    }
    return one(S::scalar(sym::function("piecewise", v)));
  });
  // The number of digits of vpa: digits, digits(n)
  static const auto digits = []() -> int& {
    static thread_local int n = 32;
    return n;
  };
  static const auto checked = [](const Array& a) {
    const double n = num(a);
    if (!(n >= 1 && n <= 10000 && n == std::floor(n)))
      sym::fail("badInput", "The number of digits must be an integer from 1 to 10000");
    return int(n);
  };
  def("digits", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    const int before = digits();
    if (!a.empty()) digits() = checked(a[0]);
    return a.empty() || nargout > 0 ? one(number(before)) : Values{};
  });
  def("vpa", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    const int n = a.size() > 1 ? checked(a[1]) : digits();
    return one(S::from(a[0])->each([n](const sym::Expr& e) { return sym::decimal(e, n); }));
  });
  // zeros(2, 3, 'sym')
  for (const char* name : {"zeros", "ones"})
    if (const typename In::Builtin* before = in.findBuiltin(name))
      def(name, [before = *before](In& in, Values& a, int nargout) {
        const bool symbolic = !a.empty() && isText(a.back()) && a.back().text() == "sym";
        if (symbolic) a.pop_back();
        Values r = before(in, a, nargout);
        if (symbolic) r[0] = Array::object(S::from(r[0]));
        return r;
      });
  // An expression as a program, with the values of the variables.
  if (const typename In::Builtin* before = in.findBuiltin("eval"))
    def("eval", [before = *before](In& in, Values& a, int nargout) {
      if (a.size() == 1)
        if (const S* s = S::of(a[0])) a[0] = Array::charRow(s->text());
      return before(in, a, nargout);
    });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibrarySymbolic_H
