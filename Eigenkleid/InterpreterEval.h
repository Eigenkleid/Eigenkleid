// Eigenkleid: members of Interpreter<Config>: expressions and indexing.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_InterpreterEval_H
#define Eigenkleid_InterpreterEval_H

#include "Interpreter.h"

namespace Eigenkleid {

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::applySubscripts(const Array& x, const Array& s,
                                                                          const Array* value, int nargout) {
  if (!s.is(ClassId::Struct) || s.structData().find("type") < 0 || s.structData().find("subs") < 0)
    internal::raise("The subscripts must be a structure with the fields type and subs", "Eigenkleid:subsref:badStruct");
  const StructData& d = s.structData();
  auto f = std::make_shared<Frame>();
  f->fn = frame().fn;
  f->scope = frame().scope;
  f->vars["x"] = x;
  std::string code = "x";
  int n = 0;
  for (size_t k = 0; k < d.values.size(); k += d.fields.size()) {
    std::string type = d.values[k + size_t(d.find("type"))].text();
    const Array& subs = d.values[k + size_t(d.find("subs"))];
    if (type == ".") {
      std::string v = "a" + std::to_string(n++);
      f->vars[v] = subs;
      code += ".(" + v + ")";
      continue;
    }
    if (type != "()" && type != "{}")
      internal::raise("Unknown subscript type '" + type + "'", "Eigenkleid:subsref:badType");
    code += type[0];
    // The first subscript of a map can be the key itself; JSONLab uses this form.
    const bool isKey = !subs.is(ClassId::Cell);
    if (isKey && (k > 0 || type != "()" || x.className() != "containers.Map"))
      internal::raise("The subscripts must be a cell array", "Eigenkleid:subsref:badSubs");
    bool first = true;
    for (const Array& a : isKey ? std::vector<Array>{subs} : subs.template data<Array>()) {
      if (!first) code += ",";
      first = false;
      if (a.is(ClassId::Char) && a.text() == ":") {
        code += ":";
        continue;
      }
      std::string v = "a" + std::to_string(n++);
      f->vars[v] = a;
      code += v;
    }
    code += type[1];
  }
  if (value) f->vars["v"] = *value;
  f->plainIndex = true;
  FrameGuard g(*this, f);
  if (!value) {
    if (code == "x") return {x};
    return evalString(code, std::max(nargout, 1));
  }
  // subsasgn deletes for each 0x0 double value, not only for a literal.
  evalString(code + (isDeletion(*value) ? " = [];" : " = v;"), 0);
  return {f->vars["x"]};
}

template <typename Config>
bool Interpreter<Config>::mentionsRoot(const std::vector<const syntax::IndexExpr*>& steps, size_t k) {
  std::set<std::string> names;
  for (; k < steps.size(); ++k)
    for (const auto& a : steps[k]->args) internal::collectNames(a.get(), names);
  const std::string root = rootName(steps[0]);
  return std::any_of(names.begin(), names.end(), [&](const std::string& n) {
    Array* v = findVar(n);
    return n == root || !v || v->is(ClassId::Object) || v->is(ClassId::FunctionHandle);
  });
}

template <typename Config>
Eigen::Index Interpreter<Config>::rangeCount(double start, double step, double stop, double limit) {
  if (std::isnan(start) || std::isnan(step) || std::isnan(stop)) return -1;
  if (step == 0 || (step > 0 && start > stop) || (step < 0 && start < stop)) return 0;
  if (start == stop) return std::isinf(start) ? -1 : 1;
  if (std::isinf(step)) return std::isinf(start) || std::isinf(stop) ? -1 : 1;
  double q = (stop - start) / step;
  if (!std::isfinite(q))
    internal::raise("Maximum variable size allowed by the program is exceeded", "Eigenkleid:pmaxsize");
  double n = std::floor(q + std::abs(q) * 4 * std::numeric_limits<double>::epsilon() + 1e-10) + 1;
  if (n > limit) internal::raise("Maximum variable size allowed by the program is exceeded", "Eigenkleid:pmaxsize");
  return Eigen::Index(n);
}

template <typename Config>
Array Interpreter<Config>::integerLiteral(const syntax::IntLiteral& lit) {
  if constexpr (!Config::integers) internal::raise("Integer classes are disabled in this build");
  ClassId c = lit.isSigned ? (lit.width == 8    ? ClassId::Int8
                              : lit.width == 16 ? ClassId::Int16
                              : lit.width == 32 ? ClassId::Int32
                                                : ClassId::Int64)
                           : (lit.width == 8    ? ClassId::UInt8
                              : lit.width == 16 ? ClassId::UInt16
                              : lit.width == 32 ? ClassId::UInt32
                                                : ClassId::UInt64);
  Array out = Array::zeros(c, {1, 1});
  out.visitArithmetic([&](auto tag) {
    using T = decltype(tag);
    out.mutableData<T>()[0] = T(lit.bits);
    return 0;
  });
  return out;
}

template <typename Config>
Array Interpreter<Config>::range(const syntax::RangeExpr* r) {
  Array a = evalExpr(r->start.get());
  Array st = r->step ? evalExpr(r->step.get()) : Array::scalar(1);
  Array b = evalExpr(r->stop.get());
  if (hasMethod(a, "colon") || hasMethod(st, "colon") || hasMethod(b, "colon") || internal::arrayObject(a) ||
      internal::arrayObject(b)) {
    Values args = r->step ? Values{a, st, b} : Values{a, b};
    Values out = callFunction("colon", args, 1, r->loc);
    if (!out.empty()) return out[0];
  }
  if (isGpu(a) || isGpu(st) || isGpu(b)) return onGpu({colon(hostValue(a), hostValue(st), hostValue(b))})[0];
  if (wraps(a) || wraps(st) || wraps(b)) return colon(hostValue(a), hostValue(st), hostValue(b));
  return colon(a, st, b);
}

template <typename Config>
template <typename T>
Array Interpreter<Config>::int64Range(const Array& a, const Array& st, const Array& b) {
  const T start = a.elementAs<T>(0), stop = b.elementAs<T>(0);
  internal::Magnitude step;
  bool onlyStart = false;  // the step is larger than every distance
  if (st.is(ClassId::Double) || st.is(ClassId::Single)) {
    const double s = st.elementAs<double>(0);
    step = {internal::castScalar<uint64_t>(std::abs(s)), s < 0, false};
    onlyStart = std::abs(s) >= 18446744073709551616.0;
  } else {
    step = internal::magnitudeOf(st.elementAs<T>(0));
  }
  std::vector<T> v;
  if (step.value != 0 && (step.negative ? start >= stop : start <= stop)) {
    // The distance is right modulo 2^64, and it is less than 2^64.
    const uint64_t distance = step.negative ? uint64_t(start) - uint64_t(stop) : uint64_t(stop) - uint64_t(start);
    const uint64_t last = onlyStart ? 0 : distance / step.value;
    if (double(last) + 1 > maxElements())
      internal::raise("Maximum variable size allowed by the program is exceeded", "Eigenkleid:pmaxsize");
    v.resize(size_t(last) + 1);
    const uint64_t by = step.negative ? uint64_t(0) - step.value : step.value;
    for (uint64_t k = 0; k <= last; ++k) v[size_t(k)] = T(uint64_t(start) + k * by);
  }
  const Eigen::Index n = Eigen::Index(v.size());
  return Array::make(std::is_signed<T>::value ? ClassId::Int64 : ClassId::UInt64, {1, n}, std::move(v));
}

template <typename Config>
Array Interpreter<Config>::colon(const Array& a, const Array& st, const Array& b) {
  for (const Array* v : {&a, &st, &b})
    if (!isArithmeticClass(v->classId()))
      internal::raise(std::string("Colon operands must be numeric, char or logical, not ") + v->className());
  if (a.isEmpty() || st.isEmpty() || b.isEmpty()) return Array::zeros(ClassId::Double, {1, 0});
  double start = a.elementAs<double>(0), step = st.elementAs<double>(0), stop = b.elementAs<double>(0);
  ClassId intClass = ClassId::Double;
  for (const Array* v : {&a, &st, &b})
    if (isIntegerClass(v->classId())) {
      if (intClass != ClassId::Double && intClass != v->classId())
        internal::raise("Colon operands must be all the same type, or mixed with real double scalars",
                        "Eigenkleid:colon:mixedClasses");
      intClass = v->classId();
    }
  if (intClass != ClassId::Double) {
    double lo = 0, hi = 0;
    internal::integerRange(intClass, lo, hi);
    const char* what[] = {"lower bound", "increment", "upper bound"};
    double vals[] = {start, step, stop};
    const Array* operands[] = {&a, &st, &b};
    for (int k = 0; k < 3; ++k)
      if (operands[k]->classId() != intClass &&
          !(k == 1 ? vals[k] == std::floor(vals[k]) : internal::inIntegerRange(intClass, vals[k])))
        internal::raise(std::string("Colon operator ") + what[k] +
                            " is invalid: not an integer or out of range for the integer class",
                        "Eigenkleid:colon:invalidIntegerOperand");
  }
  if constexpr (Config::integers) {
    if (intClass == ClassId::Int64) return int64Range<int64_t>(a, st, b);
    if (intClass == ClassId::UInt64) return int64Range<uint64_t>(a, st, b);
  }
  Eigen::Index n = rangeCount(start, step, stop);
  if (n < 0) return Array::scalar(std::numeric_limits<double>::quiet_NaN());
  Array out = Array::range(start, step, stop, n);
  bool cplx;
  std::vector<const Array*> all{&a, &st, &b};
  ClassId rc = O::concatClass(all, cplx);
  if (a.is(ClassId::Char) && b.is(ClassId::Char)) rc = ClassId::Char;
  if (rc == ClassId::Logical) rc = ClassId::Double;
  if (rc != ClassId::Double) out = O::convert(out, rc);
  return out;
}

template <typename Config>
Array Interpreter<Config>::evalExpr(const Expr* e) {
  switch (e->kind) {
    case EK::Number: {
      auto n = static_cast<const syntax::NumberExpr*>(e);
      if (n->imag) {
        if constexpr (Config::complex) return Array::complexScalar({0, n->value});
        internal::raise("Complex numbers are disabled in this build");
      }
      if (n->integer.width) return integerLiteral(n->integer);
      return Array::scalar(n->value);
    }
    case EK::Char:
      return Array::chars(static_cast<const syntax::StringExpr*>(e)->value);
    case EK::String:
      return Array::string(static_cast<const syntax::StringExpr*>(e)->value);
    case EK::Ident: {
      const std::string& name = static_cast<const syntax::IdentExpr*>(e)->name;
      if (Array* v = findVar(name)) return *v;
      Values args, out = callFunction(name, args, 1, e->loc);
      if (out.empty()) internal::raise("Function '" + name + "' does not return a value", "Eigenkleid:TooManyOutputs");
      return out[0];
    }
    case EK::Colon:
      return Array::chars(":");
    case EK::End: {
      if (m_end.empty()) internal::raise("'end' is only valid inside an index");
      const EndContext c = m_end.back();
      if (c.object) {
        Values args{*c.object, Array::scalar(double(c.k + 1)), Array::scalar(double(c.n))};
        Values r = callFunction("end", args, 1, e->loc);
        if (r.empty()) internal::raise("The end method does not return a value");
        return r[0];
      }
      Eigen::Index n;
      if (c.n == 1)
        n = internal::numelOf(*c.dims);
      else if (c.k + 1 < c.n)
        n = c.k < c.dims->size() ? (*c.dims)[c.k] : 1;
      else {
        n = 1;
        for (size_t d = c.k; d < c.dims->size(); ++d) n *= (*c.dims)[d];
      }
      return Array::scalar(double(n - 1 + Config::indexBase));
    }
    case EK::Unary:
    case EK::Postfix: {
      if (Scalar v; plainScalar(e, v)) return v.array();
      auto u = static_cast<const syntax::UnaryExpr*>(e);
      return unary(u, operandOf(u->operand.get()));
    }
    case EK::Binary:
      if (Scalar v; plainScalar(e, v)) return v.array();
      return binaryChain(static_cast<const syntax::BinaryExpr*>(e));
    case EK::Range:
      return atLoc(e->loc, [&] { return range(static_cast<const syntax::RangeExpr*>(e)); });
    case EK::Matrix:
      return atLoc(e->loc, [&] { return matrix(static_cast<const syntax::MatrixExpr*>(e)); });
    case EK::Cell:
      return atLoc(e->loc, [&] { return cellLiteral(static_cast<const syntax::MatrixExpr*>(e)); });
    case EK::Index: {
      Values out;
      evalIndex(static_cast<const syntax::IndexExpr*>(e), out, 1);
      if (out.empty())
        internal::raise("Indexing expression produced no results",
                        "Eigenkleid:index:expected_one_output_from_expression");
      return std::move(out[0]);
    }
    case EK::AnonFn:
      return anonHandle(static_cast<const syntax::AnonFnExpr*>(e));
    case EK::FuncHandle: {
      const std::string& name = static_cast<const syntax::FuncHandleExpr*>(e)->name;
      const size_t dot = name.find('.');
      if (dot != std::string::npos)
        if (const Array* v = findVar(name.substr(0, dot)); v && v->is(ClassId::Object))
          return evalString("@(varargin) " + name + "(varargin{:})", 1).at(0);
      return namedHandle(name);
    }
    case EK::SuperRef: {
      Values none, out;
      superCall(static_cast<const syntax::SuperRefExpr*>(e), none, 1, out);
      if (out.empty()) internal::raise("The superclass call does not return a value");
      return out[0];
    }
    case EK::MetaClass:
      return metaclass(static_cast<const syntax::MetaClassExpr*>(e)->className);
  }
  internal::raise("Invalid expression");
}

template <typename Config>
Array Interpreter<Config>::unary(const syntax::UnaryExpr* u, const Array& v) {
  if (v.is(ClassId::Object) && classOf(v)) {
    static const std::map<Op, const char*> names = {{Op::Minus, "uminus"},
                                                    {Op::Plus, "uplus"},
                                                    {Op::Not, "not"},
                                                    {Op::CTranspose, "ctranspose"},
                                                    {Op::Transpose, "transpose"}};
    auto n = names.find(u->op);
    Values args{v};
    if (n != names.end())
      if (auto m = findMethod(n->second, args)) {
        Values r = callUser(*m, args, 1);
        if (r.empty()) internal::raise(std::string("Method '") + n->second + "' does not return a value");
        return r[0];
      }
    const bool turned = u->op == Op::CTranspose || u->op == Op::Transpose;
    if (classOf(v)->hasBase && !(turned && !wraps(v))) {
      const Array r = atLoc(u->loc, [&] { return O::unary(u->op, baseValue(v)); });
      return turned && wraps(v) && classOf(v)->props.empty() ? withBase(v, r, "transpose") : r;
    }
  }
  return atLoc(u->loc, [&] {
    if constexpr (Config::gpu)
      if (Gpu::is(v)) return Gpu::unary(u->op, v);
    return O::unary(u->op, v);
  });
}

template <typename Config>
Array Interpreter<Config>::conditionValue(const Expr* e) {
  if (Scalar v; plainScalar(e, v)) return v.array();
  if (e->kind != EK::Binary) return evalExpr(e);
  auto b = static_cast<const syntax::BinaryExpr*>(e);
  const bool both = b->op == Op::AndAnd || b->op == Op::And, whole = b->op == Op::AndAnd || b->op == Op::OrOr;
  if (!whole && b->op != Op::And && b->op != Op::Or) return evalExpr(e);
  auto side = [&](const Expr* x) { return whole || x->kind == EK::Binary ? conditionValue(x) : operandOf(x); };
  const Array l = side(b->lhs.get());
  if (whole || (l.numel() == 1 && isArithmeticClass(l.classId()))) {
    const bool left = O::isTrue(hostValue(l));
    if (left != both) return Array::logical(left);
  }
  const Array r = side(b->rhs.get());
  if (whole) return Array::logical(O::isTrue(hostValue(r)));
  return atLoc(b->loc, [&] { return binary(b->op, l, r); });
}

// The same operations as those of Ops for two real numbers; not inline, so that no compiler joins two of them.
template <typename Config>
EIGEN_DONT_INLINE bool Interpreter<Config>::scalarOp(Op op, double x, double y, Scalar& v) {
  const auto number = [&](double r) {
    v = {r, false};
    return true;
  };
  const auto truth = [&](bool r) {
    v = {double(r), true};
    return true;
  };
  switch (op) {
    case Op::Add:
      return number(x + y);
    case Op::Sub:
      return number(x - y);
    case Op::Mul:
    case Op::EMul:
      return number(x * y);
    case Op::Div:
    case Op::EDiv:
      return number(x / y);
    case Op::Eq:
      return truth(x == y);
    case Op::Ne:
      return truth(x != y);
    case Op::Lt:
      return truth(x < y);
    case Op::Le:
      return truth(x <= y);
    case Op::Gt:
      return truth(x > y);
    case Op::Ge:
      return truth(x >= y);
    default:
      return false;
  }
}

template <typename Config>
bool Interpreter<Config>::scalarValue(const Expr* e, Scalar& v, int& steps, const ScalarEnd& end) {
  if (--steps < 0) return false;
  switch (e->kind) {
    case EK::Number: {
      const auto* n = static_cast<const syntax::NumberExpr*>(e);
      if (n->imag || n->integer.width) return false;
      v = {n->value, false};
      return true;
    }
    case EK::Ident: {
      const Array* a = findVar(static_cast<const syntax::IdentExpr*>(e)->name);
      if (!a || !a->is(ClassId::Double) || a->isComplex() || a->isSparse() || a->isRange() || a->numel() != 1)
        return false;
      v = {a->template data<double>()[0], false};
      return true;
    }
    case EK::End: {
      if (!end.dims) return false;
      Eigen::Index n = 1;
      for (size_t d = end.k; d < end.dims->size() && (d == end.k || end.k + 1 == end.n); ++d) n *= (*end.dims)[d];
      v = {double(n - 1 + Config::indexBase), false};
      return true;
    }
    case EK::Unary: {
      const auto* u = static_cast<const syntax::UnaryExpr*>(e);
      if ((u->op != Op::Minus && u->op != Op::Plus && u->op != Op::Not) ||
          !scalarValue(u->operand.get(), v, steps, end))
        return false;
      if (u->op == Op::Not) {
        if (std::isnan(v.value)) return false;
        v = {double(v.value == 0), true};
      } else {
        v = {u->op == Op::Minus ? -v.value : v.value, false};
      }
      return true;
    }
    case EK::Binary: {
      const auto* b = static_cast<const syntax::BinaryExpr*>(e);
      Scalar x, y;
      return scalarValue(b->lhs.get(), x, steps, end) && scalarValue(b->rhs.get(), y, steps, end) &&
             scalarOp(b->op, x.value, y.value, v);
    }
    case EK::Index: {
      const auto* x = static_cast<const syntax::IndexExpr*>(e);
      if (x->type != syntax::IndexType::Paren || x->base->kind != EK::Ident || x->args.empty() || x->args.size() > 3)
        return false;
      const Array* a = findVar(static_cast<const syntax::IdentExpr*>(x->base.get())->name);
      if (!a || !a->is(ClassId::Double) || a->isComplex() || a->isSparse()) return false;
      const Dims& d = a->dims();
      const size_t n = x->args.size();
      Eigen::Index at = 0, step = 1;
      for (size_t k = 0; k < n; ++k) {
        Scalar s;
        if (!scalarValue(x->args[k].get(), s, steps, {&d, k, n}) || s.logical) return false;
        Eigen::Index size = k < d.size() ? d[k] : 1;
        if (k + 1 == n)
          for (size_t j = k + 1; j < d.size(); ++j) size *= d[j];
        const double p = s.value - Config::indexBase;
        if (!(p >= 0 && p < double(size)) || p != std::floor(p)) return false;
        at += step * Eigen::Index(p);
        step *= size;
      }
      v = {a->isRange() ? a->rangeData().at(at) : a->template data<double>()[size_t(at)], false};
      return true;
    }
    default:
      return false;
  }
}

template <typename Config>
Array Interpreter<Config>::binaryChain(const syntax::BinaryExpr* b) {
  if (b->op == Op::AndAnd || b->op == Op::OrOr) {
    bool l = condition(b->lhs.get());
    if (b->op == Op::AndAnd ? !l : l) return Array::logical(l);
    return Array::logical(condition(b->rhs.get()));
  }
  std::vector<const syntax::BinaryExpr*> chain{b};
  const Expr* first = b->lhs.get();
  while (first->kind == EK::Binary) {
    auto inner = static_cast<const syntax::BinaryExpr*>(first);
    if (inner->op == Op::AndAnd || inner->op == Op::OrOr) break;
    chain.push_back(inner);
    first = inner->lhs.get();
  }
  // The operand of a transpose, or nullptr.
  auto turned = [](const Expr* e) -> const syntax::UnaryExpr* {
    if (e->kind != EK::Postfix) return nullptr;
    auto u = static_cast<const syntax::UnaryExpr*>(e);
    return u->op == Op::CTranspose || u->op == Op::Transpose ? u : nullptr;
  };
  // Whether x and y are the same matrix: they share their data, or are equal complex parts such as A(:, 1:2).
  auto same = [](const Array& x, const Array& y, const Expr* ex, const Expr* ey) {
    if (x.classId() != y.classId() || !isArithmeticClass(x.classId()) || x.ndims() != 2 || x.dims() != y.dims())
      return false;
    if (x.sharesDataWith(y)) return true;
    if (ex->kind != EK::Index || ey->kind != EK::Index || x.isSparse() || y.isSparse() || !x.isComplex() ||
        !y.isComplex())
      return false;
    return x.is(ClassId::Double) ? x.data<std::complex<double>>() == y.data<std::complex<double>>()
                                 : x.data<std::complex<float>>() == y.data<std::complex<float>>();
  };
  const syntax::UnaryExpr *left = chain.back()->op == Op::Mul ? turned(first) : nullptr, *right = nullptr;
  Array source, acc;
  if (left) source = operandOf(left->operand.get());
  // A matrix for the next product is not transposed before its other factor is known. This is no error for 2-D numbers.
  bool later = left && isFloatClass(source.classId()) && !source.isSparse() && source.ndims() == 2;
  if (!later) acc = left ? unary(left, source) : operandOf(first);
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    const Expr* e = (*it)->rhs.get();
    if ((*it)->op == Op::And && acc.isSparse() && e->kind == EK::Binary) {
      auto c = static_cast<const syntax::BinaryExpr*>(e);
      if (c->op == Op::Lt || c->op == Op::Le || c->op == Op::Gt || c->op == Op::Ge || c->op == Op::Eq ||
          c->op == Op::Ne) {
        const Array x = operandOf(c->lhs.get()), y = operandOf(c->rhs.get());
        acc = atLoc(c->loc, [&] {
          Array masked;
          if (internal::SparseOps<Config>::maskedComparison(acc, c->op, x, y, masked)) return masked;
          return binary(Op::And, acc, binary(c->op, x, y));
        });
        continue;
      }
    }
    right = (*it)->op == Op::Mul ? turned(e) : nullptr;
    const Array operand = operandOf(right ? right->operand.get() : e);
    if (later && right) {
      later = false;
      acc = unary(left, source);
    }
    const bool start = it == chain.rbegin();
    const bool own = right ? same(acc, operand, start ? first : e, right->operand.get())
                           : left && start && same(source, operand, left->operand.get(), e);
    const Array rhs = right ? unary(right, operand) : operand;
    if (later) {
      later = false;
      if (!own && O::turnedProduct(source, rhs, left->op == Op::CTranspose, acc)) continue;
      acc = unary(left, source);
    }
    if (own) {
      const Op op = (right ? right : left)->op;
      acc = atLoc((*it)->loc, [&] {
        return O::matmul(acc, rhs, op == Op::CTranspose ? O::Factor::Adjoint : O::Factor::Transpose);
      });
      continue;
    }
    acc = atLoc((*it)->loc, [&] { return binary((*it)->op, acc, rhs); });
  }
  return acc;
}

template <typename Config>
Array Interpreter<Config>::binary(Op op, const Array& a, const Array& b) {
  if ((a.is(ClassId::String) && !classOf(b) && !internal::arrayObject(b)) ||
      (b.is(ClassId::String) && !classOf(a) && !internal::arrayObject(a)))
    return stringBinary(op, a, b);
  if (m_pathChanged) indexPath();
  if ((!m_methods.empty() || a.is(ClassId::Object) || b.is(ClassId::Object)) &&
      !(isArithmeticClass(a.classId()) && isArithmeticClass(b.classId()))) {
    Values args{a, b};
    if (auto m = findMethod(internal::opFunctionName(op), args)) {
      Values out = callUser(*m, args, 1);
      if (!out.empty()) return out[0];
    }
    if (Array r; compareObjects(op, a, b, r)) return r;
    const ClassInfo *ca = classOf(a), *cb = classOf(b);
    if ((ca && ca->wraps && !(cb && !cb->hasBase)) || (cb && cb->wraps && !(ca && !ca->hasBase)))
      return binary(op, hostValue(a), hostValue(b));
    if ((ca && ca->hasBase && !cb) || (cb && cb->hasBase && !ca) ||
        (ca && cb && ca->hasBase && cb->hasBase && op != Op::Eq && op != Op::Ne)) {
      const Array& other = ca ? b : a;
      const bool names = other.is(ClassId::Char) || other.is(ClassId::String) || other.is(ClassId::Cell);
      if (!names) return binary(op, ca ? baseValue(a) : a, cb ? baseValue(b) : b);
    }
    if ((op == Op::Eq || op == Op::Ne) && (ca || cb))
      return callFunction(internal::opFunctionName(op), args, 1, SourceLoc())[0];
    if constexpr (Config::gpu)
      if (Gpu::is(a) || Gpu::is(b))
        return withConditionWarning(op, Gpu::isSingle(a) || Gpu::isSingle(b), [&] { return Gpu::binary(op, a, b); });
  }
  if (a.is(ClassId::String) || b.is(ClassId::String)) return stringBinary(op, a, b);
  return withConditionWarning(op, a.is(ClassId::Single) || b.is(ClassId::Single), [&] { return O::binary(op, a, b); });
}

// Runs an operation, and warns when it was a division by a singular or badly conditioned matrix.
template <typename Config>
template <typename F>
Array Interpreter<Config>::withConditionWarning(Op op, bool single, F&& f) {
  if (op != Op::LDiv && op != Op::Div) return f();
  O::lastCondition() = 1;
  O::lastRank() = -1;
  Array r = f();
  const double c = O::lastCondition();
  if (!(c >= 1))
    warnSingular(c * (single ? std::numeric_limits<float>::epsilon() : std::numeric_limits<double>::epsilon()));
  if (O::lastRank() >= 0)
    warnCondition("Eigenkleid:rankDeficientMatrix",
                  "Matrix does not have full rank. Rank = " + std::to_string(O::lastRank()) + ".");
  return r;
}

// The warning for a division by a matrix with this reciprocal condition number.
template <typename Config>
void Interpreter<Config>::warnSingular(double rcond) {
  std::string id = "Eigenkleid:singularMatrix", text = "Matrix is singular to working precision.";
  if (rcond != 0) {
    char number[40] = "NaN";
    if (rcond > 0) std::snprintf(number, sizeof number, "%.6e", rcond);
    id = "Eigenkleid:nearlySingularMatrix";
    text =
        std::string("Matrix is close to singular or badly scaled. Results may be inaccurate. RCOND = ") + number + ".";
  }
  warnCondition(id, text);
}

template <typename Config>
void Interpreter<Config>::warnCondition(const std::string& id, const std::string& text) {
  if constexpr (Config::strings) {
    Values args{Array::chars(id), Array::chars(text)};
    callFunction("warning", args, 0, SourceLoc());
  } else {
    printError("Warning: " + text + "\n");
  }
}

template <typename Config>
Array Interpreter<Config>::stringBinary(Op op, const Array& a, const Array& b) {
  auto strs = [](const Array& x) -> Array { return O::toConcatClass(x, ClassId::String, false); };
  Array sa = strs(a), sb = strs(b);
  const auto& A = sa.data<std::string>();
  const auto& B = sb.data<std::string>();
  Dims d;
  const char* name = syntax::opName(op);
  switch (op) {
    case Op::Add: {
      std::vector<std::string> r = internal::broadcast<std::string>(A, sa.dims(), B, sb.dims(), d, name,
                                                                    [](const std::string& x, const std::string& y) {
                                                                      internal::checkText(x.size() + y.size());
                                                                      return x + y;
                                                                    });
      return Array::make(ClassId::String, d, std::move(r));
    }
    case Op::Eq:
    case Op::Ne:
    case Op::Lt:
    case Op::Le:
    case Op::Gt:
    case Op::Ge: {
      std::vector<uint8_t> r = internal::broadcast<uint8_t>(A, sa.dims(), B, sb.dims(), d, name,
                                                            [op](const std::string& x, const std::string& y) {
                                                              int c = x.compare(y);
                                                              switch (op) {
                                                                case Op::Eq:
                                                                  return c == 0;
                                                                case Op::Ne:
                                                                  return c != 0;
                                                                case Op::Lt:
                                                                  return c < 0;
                                                                case Op::Le:
                                                                  return c <= 0;
                                                                case Op::Gt:
                                                                  return c > 0;
                                                                default:
                                                                  return c >= 0;
                                                              }
                                                            });
      return Array::make(ClassId::Logical, d, std::move(r));
    }
    default:
      internal::raise(std::string("Operator '") + name + "' is not supported for operands of type 'string'",
                      "Eigenkleid:UndefinedFunction");
  }
}

template <typename Config>
Array Interpreter<Config>::matrix(const syntax::MatrixExpr* m) {
  std::vector<Array> rows;
  for (const auto& row : m->rows) {
    Values items;
    for (const auto& e : row) evalMulti(e.get(), items, 1);
    // A single object in one of several rows is only an argument of the vertical concatenation.
    const bool alone = items.size() == 1 && (m->rows.size() > 1 || !classOf(items[0]));
    rows.push_back(alone ? std::move(items[0]) : concat(2, items));
  }
  if (rows.empty()) return Array();
  if (rows.size() == 1) {
    Array r = std::move(rows[0]);
    return r;
  }
  return concat(1, rows);
}

template <typename Config>
Array Interpreter<Config>::concat(int dim, Values& items) {
  // Numbers that stand for graphics objects become these objects next to others.
  const auto graphics = [](const Array& a) {
    return a.is(ClassId::Object) && !a.template data<ObjectPtr>().empty() && a.object()->family() == "graphics";
  };
  if (std::any_of(items.begin(), items.end(), graphics))
    for (Array& a : items)
      if (a.is(ClassId::Double) && !a.isEmpty()) a = callLibrary("handle", {a}, 1).at(0);
  if (std::any_of(items.begin(), items.end(), [](const Array& a) { return classOf(a) != nullptr; })) {
    if (auto m = findMethod(dim == 2 ? "horzcat" : "vertcat", items)) {
      Values r = callUser(*m, items, 1);
      if (r.empty()) internal::raise("The concatenation method does not return a value");
      return r[0];
    }
    if (items.size() == 1) return items[0];
    // Other values are converted by the constructor of the class of the first object.
    ClassInfo* c = nullptr;
    for (const Array& a : items)
      if (!c || (classOf(a) && dominates(*classOf(a), *c))) c = classOf(a) ? classOf(a) : c;
    if (c->wraps && std::none_of(items.begin(), items.end(), [&](const Array& a) {
          return a.is(ClassId::Cell) || a.is(ClassId::Struct) || (a.is(ClassId::Object) && !wraps(a));
        })) {
      const Array like =
          *std::find_if(items.begin(), items.end(), [&](const Array& a) { return sameClass(classOf(a), c); });
      for (Array& a : items) a = O::convert(hostValue(a), c->base);
      return withBase(like, join(dim, items), "concatenation");
    }
    if (std::none_of(items.begin(), items.end(), [](const Array& a) { return a.is(ClassId::Cell); }))
      for (Array& a : items)
        if (!a.isEmpty() && !joins(*c, a)) a = asClass(*c, a);
  }
  if (std::any_of(items.begin(), items.end(), isGpu) &&
      std::none_of(items.begin(), items.end(), [](const Array& a) { return a.is(ClassId::Cell); })) {
    for (Array& a : items) a = hostValue(a);
    return onGpu({join(dim, items)})[0];
  }
  return join(dim, items);
}

template <typename Config>
Array Interpreter<Config>::join(int dim, const Values& items) {
  O::leftOutEmpty() = false;
  Array r = O::cat(dim, items);
  if (std::exchange(O::leftOutEmpty(), false))
    warnCondition("Eigenkleid:catenate:emptySize",
                  "An empty array with another number of rows or columns was left out of the concatenation.");
  return r;
}

template <typename Config>
Array Interpreter<Config>::cellLiteral(const syntax::MatrixExpr* m) {
  if constexpr (!Config::containers) internal::raise("Cell arrays are disabled in this build");
  std::vector<Array> rows;
  for (const auto& row : m->rows) {
    Values items;
    for (const auto& e : row) evalMulti(e.get(), items, 1);
    std::vector<Array> cells;
    for (Array& v : items) cells.push_back(Array::make(ClassId::Cell, {1, 1}, std::vector<Array>{v}));
    if (!cells.empty()) rows.push_back(O::cat(2, cells));
  }
  if (rows.empty()) return Array::cell({0, 0});
  return rows.size() == 1 ? rows[0] : O::cat(1, rows);
}

template <typename Config>
Array Interpreter<Config>::operandOf(const Expr* e) {
  if (e->kind != EK::Index || static_cast<const syntax::IndexExpr*>(e)->type == syntax::IndexType::Paren)
    return evalExpr(e);
  Values v;
  evalIndex(static_cast<const syntax::IndexExpr*>(e), v, 1);
  if (v.size() != 1)
    throw Error("An operator needs one value, but the indexing expression gives " + std::to_string(v.size()), e->loc,
                "Eigenkleid:index:expected_one_output_from_expression");
  return std::move(v[0]);
}

template <typename Config>
void Interpreter<Config>::evalMulti(const Expr* e, Values& out, int nargout) {
  if (e->kind == EK::Index) return evalIndex(static_cast<const syntax::IndexExpr*>(e), out, nargout);
  if (e->kind == EK::Ident && !e->paren) {
    const std::string& name = static_cast<const syntax::IdentExpr*>(e)->name;
    if (Array* v = findVar(name)) {
      out.push_back(*v);
      return;
    }
    Values args;
    Values r = callFunction(name, args, nargout, e->loc, SearchFrom::File);
    for (Array& v : r) out.push_back(std::move(v));
    return;
  }
  if (nargout > 1 && e->kind == EK::Binary) {
    // An operator method of a class can have several outputs, as in [u, v] = A \ b.
    auto b = static_cast<const syntax::BinaryExpr*>(e);
    if (b->op != Op::AndAnd && b->op != Op::OrOr) {
      Values args{operandOf(b->lhs.get()), operandOf(b->rhs.get())};
      if (args[0].is(ClassId::Object) || args[1].is(ClassId::Object))
        if (auto m = findMethod(internal::opFunctionName(b->op), args)) {
          for (Array& v : callUser(*m, args, nargout)) out.push_back(std::move(v));
          return;
        }
      out.push_back(atLoc(b->loc, [&] { return binary(b->op, args[0], args[1]); }));
      return;
    }
  }
  out.push_back(evalExpr(e));
}

template <typename Config>
void Interpreter<Config>::evalArgs(const std::vector<syntax::ExprPtr>& in, Values& args) {
  bool uneven = false;
  for (const auto& a : in) {
    if (a->kind == EK::Colon)
      throw Error("Invalid use of a colon in a function argument list", a->loc, "Eigenkleid:invalidColon");
    const size_t before = args.size();
    evalMulti(a.get(), args, 1);
    uneven = uneven || args.size() != before + 1;
  }
  m_argUneven = uneven;
}

template <typename Config>
void Interpreter<Config>::exactLiteral(const std::string& name, const std::vector<syntax::ExprPtr>& in, Values& args) {
  if (in.size() != 1 || args.size() != 1 || name.size() < 5 || name.size() > 6) return;
  const bool isSigned = name == "int64";
  if (!isSigned && name != "uint64") return;
  internal::Magnitude m;
  const Expr* e = in[0].get();
  for (; e->kind == EK::Unary; e = static_cast<const syntax::UnaryExpr*>(e)->operand.get()) {
    const Op op = static_cast<const syntax::UnaryExpr*>(e)->op;
    if (op != Op::Minus && op != Op::Plus) return;
    if (op == Op::Minus) m.negative = !m.negative;
  }
  if (e->kind != EK::Number || static_cast<const syntax::NumberExpr*>(e)->imag) return;
  m.value = static_cast<const syntax::NumberExpr*>(e)->whole;
  if (!m.value || resolve(name).kind != Resolved::Builtin) return;
  args[0] = isSigned ? Array::make(ClassId::Int64, {1, 1}, std::vector<int64_t>{internal::saturate<int64_t>(m)})
                     : Array::make(ClassId::UInt64, {1, 1}, std::vector<uint64_t>{internal::saturate<uint64_t>(m)});
}

template <typename Config>
std::vector<internal::Subscript> Interpreter<Config>::subscripts(const std::vector<syntax::ExprPtr>& in,
                                                                 const Dims& dims, const HandleObject* names) {
  std::vector<internal::Subscript> subs;
  size_t n = in.size();
  subs.reserve(n);
  for (size_t k = 0; k < n; ++k) {
    const Expr* a = in[k].get();
    if (a->kind == EK::Colon) {
      subs.push_back(I::colon());
      continue;
    }
    Scalar s;
    if (int steps = 24; scalarValue(a, s, steps, {&dims, k, n}) && !s.logical) {
      const double p = s.value - Config::indexBase;
      if (p >= 0 && p < 9007199254740992.0 && p == std::floor(p)) {
        internal::Subscript one;
        one.idx.assign(1, Eigen::Index(p));
        one.shape = {1, 1};
        subs.push_back(std::move(one));
        continue;
      }
    }
    Values vals;
    m_end.push_back(EndContext{&dims, k, n});
    try {
      evalMulti(a, vals, 1);
    } catch (...) {
      m_end.pop_back();
      throw;
    }
    m_end.pop_back();
    for (Array& v : vals)
      subs.push_back(atLoc(a->loc, [&] {
        Array at;
        if (classOf(v) && !classOf(v)->hasBase && hasMethod(v, "subsindex")) {  // positions from 0
          Values one{v};
          v = O::binary(Op::Add, callFunction("subsindex", one, 1, a->loc).at(0),
                        Array::scalar(double(Config::indexBase)));
        }
        return I::subscript(names && names->named(subs.size(), v, at) ? at : hostValue(v));
      }));
  }
  return subs;
}

template <typename Config>
void Interpreter<Config>::evalIndex(const syntax::IndexExpr* x, Values& out, int nargout) {
  if (Scalar v; x->type == syntax::IndexType::Paren && plainScalar(x, v)) {
    out.push_back(v.array());
    return;
  }
  std::vector<const syntax::IndexExpr*> steps;
  const Expr* base = x;
  while (base->kind == EK::Index) {
    steps.push_back(static_cast<const syntax::IndexExpr*>(base));
    base = static_cast<const syntax::IndexExpr*>(base)->base.get();
  }
  std::reverse(steps.begin(), steps.end());
  Values cur;
  size_t first = 0;
  if (base->kind == EK::Ident && !base->paren) {
    const std::string& name = static_cast<const syntax::IdentExpr*>(base)->name;
    if (Array* v = findVar(name)) {
      cur.push_back(*v);
    } else {
      Values args;
      // A dotted name such as containers.Map is a function in a package.
      indexPath();
      if (steps[0]->type == syntax::IndexType::Field) scriptIndex();
      std::string full = name;
      while (first < steps.size() && steps[first]->type == syntax::IndexType::Field) {
        full += "." + steps[first++]->field;
        // containers.Map.empty is a function too, but containers.Map.name else asks the map.
        const bool more = first < steps.size() && steps[first]->type == syntax::IndexType::Field;
        if (inPackage(full) && !(more && inPackage(full + "." + steps[first]->field))) break;
      }
      if (steps[0]->type == syntax::IndexType::Field) {
        size_t used = 0;
        // When the first name of a function in a package is nothing by itself, a search for it would look for a new
        // file in each folder of the path.
        const auto& own = frame().scope ? frame().scope->locals : m_userFunctions;
        const bool package = first > 0 && inPackage(full) && !inPackage(name) && !m_classes.count(name) &&
                             !m_userFunctions.count(name) && !own.count(name) && frame().imports.empty();
        Resolved c;
        if (!package) c = resolve(name);
        if (c.kind != Resolved::Class && first < steps.size() && steps[first]->type == syntax::IndexType::Field) {
          c = resolve(full);
          used = first;
        }
        if (c.kind == Resolved::Class) {
          first = used;
          cur = staticMember(*c.cls, steps, first, nargout);
          if (first == steps.size()) {
            for (Array& v : cur) out.push_back(std::move(v));
            return;
          }
          return evalSteps(steps, first, cur, out, nargout);
        }
      }
      if (first > 0 && inPackage(full)) {
        if (first < steps.size() && steps[first]->type == syntax::IndexType::Paren) {
          evalArgs(steps[first]->args, args);
          ++first;
        }
      } else {
        full = name;
        first = 0;
        if (steps[0]->type == syntax::IndexType::Paren) {
          evalArgs(steps[0]->args, args);
          if constexpr (Config::integers) exactLiteral(name, steps[0]->args, args);
          first = 1;
        }
      }
      if (first > 0 && steps[first - 1]->type == syntax::IndexType::Paren) m_argExprs = &steps[first - 1]->args;
      cur = callFunction(full, args, first == steps.size() ? nargout : 1, steps[0]->loc, SearchFrom::File);
      if (first == steps.size()) {
        for (Array& v : cur) out.push_back(std::move(v));
        return;
      }
      if (cur.empty()) internal::raise("Function '" + name + "' does not return a value");
    }
  } else if (base->kind == EK::SuperRef) {
    Values args;
    if (steps[0]->type == syntax::IndexType::Paren) {
      evalArgs(steps[0]->args, args);
      first = 1;
    }
    superCall(static_cast<const syntax::SuperRefExpr*>(base), args, first == steps.size() ? nargout : 1, cur);
    if (first == steps.size()) {
      for (Array& v : cur) out.push_back(std::move(v));
      return;
    }
  } else {
    cur.push_back(evalExpr(base));
  }
  evalSteps(steps, first, cur, out, nargout);
}

template <typename Config>
void Interpreter<Config>::evalSteps(const std::vector<const syntax::IndexExpr*>& steps, size_t first, Values& cur,
                                    Values& out, int nargout) {
  for (size_t k = first; k < steps.size(); ++k) {
    const syntax::IndexExpr* s = steps[k];
    bool last = k + 1 == steps.size();
    if (cur.size() != 1)
      throw Error("Expected one output from a curly brace or dot indexing expression, but there were " +
                      std::to_string(cur.size()) + " results",
                  s->loc, "Eigenkleid:index:expected_one_output_from_expression");
    Array v = std::move(cur[0]);
    cur.clear();
    atLoc(s->loc, [&] {
      if (v.is(ClassId::Object) && classOf(v)) {
        cur = objectStep(v, steps, k, nargout);
        return 0;
      }
      switch (s->type) {
        case syntax::IndexType::Paren:
          if (v.is(ClassId::FunctionHandle) && (!v.isEmpty() || s->args.empty())) {
            Values args;
            evalArgs(s->args, args);
            m_argExprs = v.handle()->anon ? nullptr : &s->args;
            m_argSelf = nullptr;
            m_argSkip = 0;
            cur = callHandle(v.handle(), args, last ? nargout : 1);
          } else if (v.is(ClassId::Object) && !s->args.empty()) {
            if (v.object()->keyed()) {
              Values key;
              evalArgs(s->args, key);
              if (key.size() != 1) internal::raise("One key is needed", "Eigenkleid:badsubscript");
              cur.push_back(v.object()->lookup(key[0]));
            } else if (ObjectPtr p = v.object()->select(subscripts(s->args, v.dims(), v.object().get()))) {
              cur.push_back(Array::object(p));
            } else {
              cur.push_back(I::index(v, subscripts(s->args, v.dims())));
            }
          } else {
            cur.push_back(I::index(v, subscripts(s->args, v.dims())));
            if (!s->args.empty()) cur.back().narrowComplex();
          }
          break;
        case syntax::IndexType::Brace: {
          if (v.is(ClassId::Object))
            if (auto c = std::dynamic_pointer_cast<const internal::CompositeObject>(v.object())) {
              Array one = Array::make(ClassId::Cell, c->size(), c->values);
              Array r = I::index(one, subscripts(s->args, one.dims()));
              for (const Array& x : r.data<Array>()) cur.push_back(x);
              break;
            }
          if (v.is(ClassId::Object) && !v.object()->keyed() && !s->args.empty()) {
            Array values;
            ObjectPtr p = v.object()->select(subscripts(s->args, v.dims(), v.object().get()));
            if (p && p->contents(values)) {
              cur.push_back(values);
              break;
            }
          }
          if (v.is(ClassId::String) && !s->args.empty()) {  // the characters of each string
            const Array r = I::index(v, subscripts(s->args, v.dims()));
            for (const std::string& x : r.data<std::string>()) cur.push_back(Array::chars(x));
            break;
          }
          if (!v.is(ClassId::Cell))
            internal::raise("Brace indexing is not supported for variables of this type",
                            "Eigenkleid:cellRefFromNonCell");
          if (s->args.empty())
            internal::raise("Brace indexing needs at least one subscript", "Eigenkleid:badsubscript");
          Array r = I::index(v, subscripts(s->args, v.dims()));
          for (const Array& c : r.data<Array>()) cur.push_back(c);
          break;
        }
        default: {
          const HandleObject* of =
              v.is(ClassId::Object) && !v.template data<ObjectPtr>().empty() ? v.object().get() : nullptr;
          std::string name = fieldName(s, of);
          if (v.is(ClassId::Object)) {
            Array p;
            if (v.numel() > 1 && v.template data<ObjectPtr>().size() > 1) {
              for (const ObjectPtr& o : v.template data<ObjectPtr>()) {
                if (!o || !o->property(name, p))
                  internal::raise("Unrecognized property '" + name + "'", "Eigenkleid:noSuchMethodOrField");
                cur.push_back(p);
              }
              break;
            }
            if (v.object()->property(name, p)) {
              cur.push_back(p);
              break;
            }
            // obj.method(args) calls the builtin method(obj, args).
            if (!findBuiltin(name))
              internal::raise(
                  "Unrecognized method, property, or field '" + name + "' for class '" + v.className() + "'",
                  "Eigenkleid:noSuchMethodOrField");
            Values args{v};
            bool call = k + 1 < steps.size() && steps[k + 1]->type == syntax::IndexType::Paren;
            if (call) {
              evalArgs(steps[k + 1]->args, args);
              ++k;
            }
            {
              const NameRule rule(*this, true);
              cur = callFunction(name, args, k + 1 == steps.size() ? nargout : 1, s->loc);
            }
            break;
          }
          if (!v.is(ClassId::Struct))
            internal::raise("Dot indexing is not supported for variables of this type",
                            "Eigenkleid:structRefFromNonStruct");
          int f = v.structData().find(name);
          if (f < 0) internal::raise("Unrecognized field name \"" + name + "\"", "Eigenkleid:nonExistentField");
          const StructData& d = v.structData();
          for (Eigen::Index e = 0; e < v.numel(); ++e) cur.push_back(d.values[size_t(e) * d.fields.size() + size_t(f)]);
          break;
        }
      }
      return 0;
    });
  }
  for (Array& v : cur) out.push_back(std::move(v));
}

template <typename Config>
Array Interpreter<Config>::anonHandle(const syntax::AnonFnExpr* a) {
  if constexpr (!Config::handles) internal::raise("Function handles are disabled in this build");
  auto h = std::make_shared<FunctionHandle>();
  h->anon = a;
  h->owner = m_program;
  h->text = internal::anonText(a);
  if (frame().scope) h->scope = frame().scope->shared_from_this();
  // Calls of nested functions in the body need the workspace of the maker.
  if (frame().fn && (frame().fn->parent || !frame().fn->def->nested.empty())) h->outer = m_frames.back();
  if (frame().maker) h->outer = frame().maker;
  if (h->outer) m_linkedFrames.add(std::static_pointer_cast<Frame>(h->outer));
  for (const Frame* f = m_frames.back().get(); f; f = f->outer.get())
    h->imports.insert(h->imports.end(), f->imports.begin(), f->imports.end());
  std::set<std::string> names;
  internal::collectNames(a->body.get(), names);
  for (const std::string& p : a->params) names.erase(p);
  for (const std::string& n : names)
    if (Array* v = findVar(n)) h->captured.emplace_back(n, *v);
  return Array::handle(h);
}

}  // namespace Eigenkleid

#endif  // Eigenkleid_InterpreterEval_H
