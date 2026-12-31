// EigenKleid: members of Interpreter<Config>: statements and assignment.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_InterpreterExec_H
#define EigenKleid_InterpreterExec_H

#include "Interpreter.h"

namespace EigenKleid {

template <typename Config>
typename Interpreter<Config>::Flow Interpreter<Config>::execBlock(const syntax::Block& b) {
  for (const auto& s : b) {
    frame().line = s->loc.line;
    Flow f = atLoc(s->loc, [&] { return exec(*s); });
    if (!m_cleanups->tasks.empty()) runCleanups();
    checkExit();
    if (m_signal->pending.load(std::memory_order_relaxed)) handleEvents(false);
    if constexpr (Config::parallel)
      if (m_pool) checkWorker();
    if (f != Flow::Normal) return f;
  }
  if (b.empty() && m_signal->pending.load(std::memory_order_relaxed)) handleEvents(false);
  return Flow::Normal;
}

template <typename Config>
void Interpreter<Config>::show(const std::string& name, const Array& v) {
  if (v.is(ClassId::Object) && classOf(v)) {
    Values args{v};
    if (auto m = findMethod("display", args)) {
      const syntax::IdentExpr shown(SourceLoc(), name);  // for inputname
      m_argExprs = nullptr;
      m_argSelf = &shown;
      callUser(*m, args, 0);
      return;
    }
    if (auto m = findMethod("disp", args)) {
      print(name + " =\n\n");
      callUser(*m, args, 0);
      print("\n");
      return;
    }
  }
  print(display(name, v));
}

template <typename Config>
typename Interpreter<Config>::Flow Interpreter<Config>::exec(const syntax::Stmt& s) {
  using syntax::StmtKind;
  switch (s.kind) {
    case StmtKind::Expr: {
      const Expr* e = static_cast<const syntax::ExprStmt&>(s).expr.get();
      if (e->kind == EK::Ident && !e->paren) {
        const std::string& name = static_cast<const syntax::IdentExpr*>(e)->name;
        if (Array* v = findVar(name)) {
          noteLast(name);
          if (s.print) show(name, *v);
          return Flow::Normal;
        }
      }
      Values out;
      evalMulti(e, out, 0);
      for (const Array& v : out) setAns(v, s.print);
      return Flow::Normal;
    }
    case StmtKind::Assign:
      execAssign(static_cast<const syntax::AssignStmt&>(s));
      return Flow::Normal;
    case StmtKind::If: {
      auto& x = static_cast<const syntax::IfStmt&>(s);
      for (const auto& c : x.clauses)
        if (O::isTrue(hostValue(conditionValue(c.first.get())))) return execBlock(c.second);
      return execBlock(x.elseBody);
    }
    case StmtKind::For:
      return execFor(static_cast<const syntax::ForStmt&>(s));
    case StmtKind::While: {
      auto& x = static_cast<const syntax::WhileStmt&>(s);
      while (O::isTrue(hostValue(conditionValue(x.cond.get())))) {
        tick(x.loc);
        Flow f = execBlock(x.body);
        if (f == Flow::Break) break;
        if (f == Flow::Return) return f;
      }
      return Flow::Normal;
    }
    case StmtKind::Switch:
      return execSwitch(static_cast<const syntax::SwitchStmt&>(s));
    case StmtKind::Try: {
      auto& x = static_cast<const syntax::TryStmt&>(s);
      // An index expression in a caller can be in work, so its contexts of 'end' stay.
      const size_t depth = m_frames.size(), ends = m_end.size();
      try {
        return execBlock(x.body);
      } catch (const Error& e) {
        while (m_frames.size() > depth) m_frames.pop_back();
        m_end.erase(m_end.begin() + std::ptrdiff_t(ends), m_end.end());
        if (m_errorStack.empty()) m_errorStack = callStack();
        setLastError(e.message(), e.identifier());
        const Array caught = errorValue(e.message(), e.identifier());
        runCleanups();
        checkExit();
        if (!x.ident.empty()) varRef(x.ident) = caught;
        return execBlock(x.catchBody);
      } catch (const std::bad_alloc&) {
        while (m_frames.size() > depth) m_frames.pop_back();
        m_end.erase(m_end.begin() + std::ptrdiff_t(ends), m_end.end());
        setLastError("Out of memory", "EigenKleid:nomem");
        if (!x.ident.empty()) varRef(x.ident) = errorValue("Out of memory", internal::visibleId("EigenKleid:nomem"));
        return execBlock(x.catchBody);
      }
    }
    case StmtKind::Spmd:
      return execSpmd(static_cast<const syntax::SpmdStmt&>(s));
    case StmtKind::Break:
      return Flow::Break;
    case StmtKind::Continue:
      return Flow::Continue;
    case StmtKind::Return:
      return Flow::Return;
    case StmtKind::Global:
      for (const std::string& n : static_cast<const syntax::DeclStmt&>(s).names) {
        Array& g = m_globals[n];
        auto local = frame().vars.find(n);
        if (local != frame().vars.end()) dropVar(frame().vars.extract(local));
        frame().links[n] = &g;
      }
      return Flow::Normal;
    case StmtKind::Persistent: {
      if (!frame().fn) internal::raise("persistent is only valid in a function");
      for (const std::string& n : static_cast<const syntax::DeclStmt&>(s).names) {
        const syntax::FunctionDef* d = frame().fn->def;
        if (d && (std::find(d->params.begin(), d->params.end(), n) != d->params.end() ||
                  std::find(d->outputs.begin(), d->outputs.end(), n) != d->outputs.end()))
          internal::raise("The PERSISTENT declaration cannot be used on the input or output variable " + n,
                          "EigenKleid:persistentArgument");
        frame().links[n] = &frame().fn->persistents[n];
      }
      return Flow::Normal;
    }
    case StmtKind::Command: {
      auto& x = static_cast<const syntax::CommandStmt&>(s);
      Values args;
      for (const std::string& a : x.args) args.push_back(Array::chars(a));
      Values out = callFunction(x.name, args, 0, x.loc, SearchFrom::File);
      for (const Array& v : out) setAns(v, s.print);
      return Flow::Normal;
    }
  }
  return Flow::Normal;
}

template <typename Config>
Array Interpreter<Config>::stackValue(const std::vector<StackEntry>& stack) {
  Array st = Array::structArray({Eigen::Index(stack.size()), 1}, {"file", "name", "line"});
  size_t k = 0;
  for (const StackEntry& x : stack) {
    st.mutableStruct().values[k++] = Array::chars(x.file);
    st.mutableStruct().values[k++] = Array::chars(x.name);
    st.mutableStruct().values[k++] = Array::scalar(x.line);
  }
  return st;
}

template <typename Config>
Array Interpreter<Config>::errorValue(const std::string& msg, const std::string& id) {
  Array e = Array::structArray({1, 1}, {"message", "identifier", "stack"});
  StructData& d = e.mutableStruct();
  d.values[0] = Array::chars(msg);
  d.values[1] = Array::chars(id);
  d.values[2] = stackValue(m_errorStack);
  m_errorStack.clear();
  return e;
}

template <typename Config>
typename Interpreter<Config>::Flow Interpreter<Config>::execSpmd(const syntax::SpmdStmt& s) {
  std::set<std::string> used, assigned;
  internal::collectNames(s.body, used);
  collectAssigned(s.body, assigned);
  if constexpr (Config::parallel)
    if (m_pool && parallelSpmd(s, used, assigned)) return Flow::Normal;
  for (const std::string& n : used)
    if (Array* v = findVar(n))
      if (v->is(ClassId::Object))
        if (auto c = std::dynamic_pointer_cast<const internal::CompositeObject>(v->object())) {
          Array value = c->values.empty() ? Array() : c->values[0];
          *v = value;
        }
  Flow f = execBlock(s.body);
  for (const std::string& n : assigned)
    if (Array* v = findVar(n)) {
      auto c = std::make_shared<internal::CompositeObject>();
      c->values.push_back(*v);
      c->has.push_back(true);
      *v = Array::object(c);
    }
  return f;
}

template <typename Config>
void Interpreter<Config>::collectAssigned(const syntax::Block& b, std::set<std::string>& names) {
  using syntax::StmtKind;
  for (const auto& p : b) {
    if (p->kind == StmtKind::Assign) {
      for (const auto& l : static_cast<const syntax::AssignStmt&>(*p).lhs)
        if (l) names.insert(rootName(l.get()));
    } else if (p->kind == StmtKind::If) {
      for (const auto& c : static_cast<const syntax::IfStmt&>(*p).clauses) collectAssigned(c.second, names);
      collectAssigned(static_cast<const syntax::IfStmt&>(*p).elseBody, names);
    } else if (p->kind == StmtKind::For) {
      auto& f = static_cast<const syntax::ForStmt&>(*p);
      names.insert(rootName(f.var.get()));
      collectAssigned(f.body, names);
    } else if (p->kind == StmtKind::While) {
      collectAssigned(static_cast<const syntax::WhileStmt&>(*p).body, names);
    } else if (p->kind == StmtKind::Switch) {
      for (const auto& c : static_cast<const syntax::SwitchStmt&>(*p).cases) collectAssigned(c.second, names);
      collectAssigned(static_cast<const syntax::SwitchStmt&>(*p).otherwise, names);
    } else if (p->kind == StmtKind::Try) {
      collectAssigned(static_cast<const syntax::TryStmt&>(*p).body, names);
      collectAssigned(static_cast<const syntax::TryStmt&>(*p).catchBody, names);
    }
  }
}

template <typename Config>
void Interpreter<Config>::execAssign(const syntax::AssignStmt& a) {
  struct Restore {
    bool &erases, &text;
    bool oldErases, oldText;
    ~Restore() { erases = oldErases, text = oldText; }
  } restore{m_erases, m_erasesText, m_erases, m_erasesText};
  m_erases = m_erasesText = false;
  // The subscripts on the left use the values that global and persistent variables have before the right side runs.
  std::vector<std::pair<std::string, Array>> held;
  if (!frame().links.empty()) {
    std::set<std::string> names;
    for (const auto& l : a.lhs)
      for (const Expr* e = l.get(); e && e->kind == EK::Index; e = static_cast<const syntax::IndexExpr*>(e)->base.get())
        for (const auto& x : static_cast<const syntax::IndexExpr*>(e)->args) internal::collectNames(x.get(), names);
    for (const auto& l : a.lhs)
      if (l) names.erase(rootName(l.get()));
    for (const std::string& n : names)
      if (frame().links.count(n)) held.emplace_back(n, *frame().links[n]);
  }
  const auto swapHeld = [&] {
    for (auto& h : held) std::swap(*frame().links[h.first], h.second);
  };
  struct Swapped {  // the old values during the assignment
    const decltype(swapHeld)& f;
    explicit Swapped(const decltype(swapHeld)& g) : f(g) { f(); }
    ~Swapped() { f(); }
  };
  if (!a.multi && a.lhs.size() == 1) {
    Array value = [&] {
      if (a.rhs->kind != EK::Index && a.rhs->kind != EK::Ident) return evalExpr(a.rhs.get());
      Values out;
      evalMulti(a.rhs.get(), out, 1);
      if (out.empty())
        internal::raise("Insufficient number of outputs from right hand side of equal sign to satisfy assignment",
                        "EigenKleid:needMoreRhsOutputs");
      return std::move(out[0]);
    }();
    m_erases = isLiteralEmpty(a.rhs.get());
    m_erasesText = m_erases && a.rhs->kind != EK::Matrix;
    const Swapped s(swapHeld);
    assignTo(a.lhs[0].get(), std::move(value), a.print);
    return;
  }
  // [c{:}] = f(...) and [s.f] = f(...) assign one value to each element.
  std::vector<syntax::ExprPtr> parts, once;
  std::vector<Target> targets;
  // Functions in the targets run one time each, from left to right and before the right side.
  for (size_t k = 0; k < a.lhs.size(); ++k)
    if (syntax::ExprPtr ready = evaluatedTarget(a.lhs[k].get())) {
      once.resize(a.lhs.size());
      once[k] = std::move(ready);
    }
  const auto target = [&](size_t k) { return !once.empty() && once[k] ? once[k].get() : a.lhs[k].get(); };
  bool expanded = false;
  for (size_t k = 0; k < a.lhs.size(); ++k) expanded = expandTarget(target(k), targets, parts) || expanded;
  if (expanded) {
    Values vals;
    evalMulti(a.rhs.get(), vals, int(targets.size()));
    if (vals.size() < targets.size())
      internal::raise("Insufficient number of outputs from right hand side of equal sign to satisfy assignment",
                      "EigenKleid:needMoreRhsOutputs");
    // [c{1:0}] = f() keeps the value of f in an empty c, as [varargout{1:nargout}] = f() needs without outputs.
    const Expr* only = a.lhs.size() == 1 && targets.empty() && !vals.empty() ? a.lhs[0].get() : nullptr;
    if (only && static_cast<const syntax::IndexExpr*>(only)->type == syntax::IndexType::Brace) {
      const auto* x = static_cast<const syntax::IndexExpr*>(only);
      Array* c = x->base->kind == EK::Ident ? &varRef(rootName(only)) : nullptr;
      if (c && c->isEmpty() && (c->is(ClassId::Cell) || isDeletion(*c)))
        *c = Array::make(ClassId::Cell, {1, 1}, std::vector<Array>{vals[0]});
      return;
    }
    const Swapped s(swapHeld);
    for (size_t k = 0; k < targets.size(); ++k) {
      if (targets[k].steps.empty()) {
        if (targets[k].lhs) assignTo(targets[k].lhs, std::move(vals[k]), a.print);
        continue;
      }
      const std::string name = rootName(targets[k].lhs);
      assignVar(name, targets[k].steps, vals[k]);
      noteLast(name);
    }
    return;
  }
  Values out;
  evalMulti(a.rhs.get(), out, int(a.lhs.size()));
  size_t need = 0;
  for (size_t k = 0; k < a.lhs.size(); ++k)
    if (a.lhs[k]) need = k + 1;
  if (out.size() < need) {
    if (out.size() == 0 || a.rhs->kind == EK::Index || a.rhs->kind == EK::Ident)
      internal::raise(out.empty()
                          ? "Insufficient number of outputs from right hand side of equal sign to satisfy assignment"
                          : "Too many output arguments",
                      "EigenKleid:needMoreRhsOutputs");
    internal::raise("Too many output arguments", "EigenKleid:TooManyOutputs");
  }
  const Swapped s(swapHeld);
  for (size_t k = 0; k < a.lhs.size(); ++k)
    if (a.lhs[k]) assignTo(target(k), std::move(out[k]), a.print);
}

template <typename Config>
syntax::ExprPtr Interpreter<Config>::evaluatedTarget(const Expr* lhs) {
  using IT = syntax::IndexType;
  std::vector<const syntax::IndexExpr*> steps;
  bool calls = false;
  for (const Expr* e = lhs; e && e->kind == EK::Index; e = static_cast<const syntax::IndexExpr*>(e)->base.get()) {
    steps.push_back(static_cast<const syntax::IndexExpr*>(e));
    for (const auto& x : steps.back()->args) calls = calls || !callsNothing(x.get());
  }
  if (!calls) return nullptr;
  std::reverse(steps.begin(), steps.end());
  const std::string root = rootName(lhs);
  syntax::ExprPtr made = std::make_unique<syntax::IdentExpr>(steps[0]->loc, root);
  for (const syntax::IndexExpr* x : steps) {
    const bool field = x->type == IT::Field || x->type == IT::DynField;
    auto next = std::make_unique<syntax::IndexExpr>(x->loc, nullptr, field ? IT::Field : x->type);
    if (field) {
      Array name = x->type == IT::Field ? Array() : evalExpr(x->args[0].get());
      if (x->type == IT::DynField && !name.is(ClassId::Char) && !name.is(ClassId::String)) return nullptr;
      next->field = x->type == IT::Field ? x->field : name.text();
    } else {
      Array container;
      try {
        if (findVar(root)) container = evalExpr(made.get());
      } catch (const Error&) {
        container = Array();
      }
      if (container.is(ClassId::Object)) return nullptr;  // its subscripts can be keys
      for (const internal::Subscript& s : subscripts(x->args, container.dims())) {
        const auto number = [&](Eigen::Index i) {
          return std::make_unique<syntax::NumberExpr>(x->loc, double(i + Config::indexBase), false);
        };
        if (s.all) {
          next->args.push_back(std::make_unique<Expr>(EK::Colon, x->loc));
        } else if (s.idx.size() == 1) {
          next->args.push_back(number(s.idx[0]));
        } else {
          auto list = std::make_unique<syntax::MatrixExpr>(EK::Matrix, x->loc);
          if (!s.idx.empty()) list->rows.emplace_back();
          for (Eigen::Index i : s.idx) list->rows[0].push_back(number(i));
          next->args.push_back(std::move(list));
        }
      }
    }
    next->base = std::move(made);
    made = std::move(next);
  }
  return made;
}

template <typename Config>
bool Interpreter<Config>::expandTarget(const Expr* lhs, std::vector<Target>& out, std::vector<syntax::ExprPtr>& parts) {
  using IT = syntax::IndexType;
  if (!lhs || lhs->kind != EK::Index) {
    out.push_back({lhs, {}});
    return false;
  }
  std::vector<const syntax::IndexExpr*> steps;
  for (const Expr* e = lhs; e->kind == EK::Index; e = static_cast<const syntax::IndexExpr*>(e)->base.get())
    steps.push_back(static_cast<const syntax::IndexExpr*>(e));
  std::reverse(steps.begin(), steps.end());
  size_t at = steps.size() - 1;  // the step whose subscripts are expanded
  bool field = steps[at]->type == IT::Field || steps[at]->type == IT::DynField, insert = false;
  if (steps[at]->type == IT::Paren) {
    out.push_back({lhs, {}});
    return false;
  }
  if (field) {
    if (at > 0 && steps[at - 1]->type == IT::Paren)
      --at;
    else
      insert = true;
  }
  Array container;
  const Expr* base = steps[at]->base.get();
  try {
    if (findVar(rootName(lhs))) container = evalExpr(base);
  } catch (const Error&) {
    container = Array();
  }
  std::vector<internal::Subscript> subs;
  if (insert) {
    if (!(container.is(ClassId::Struct) || classOf(container)) || container.numel() == 1) {
      out.push_back({lhs, {}});
      return false;
    }
    subs.push_back(I::colon());
  } else {
    subs = subscripts(steps[at]->args, container.dims());
  }
  Dims ed = I::effectiveDims(container.dims(), subs.size());
  Eigen::Index total = 1;
  for (size_t k = 0; k < subs.size(); ++k) total *= subs[k].count(ed[k]);
  if (total == 1) {
    out.push_back({lhs, {}});
    return false;
  }
  if (insert) steps.push_back(steps.back());  // makes room for the new subscripts before the last step
  for (Eigen::Index t = 0; t < total; ++t) {
    auto x = std::make_unique<syntax::IndexExpr>(steps[at]->loc, nullptr, insert ? IT::Paren : steps[at]->type);
    Eigen::Index rest = t;
    for (size_t k = 0; k < subs.size(); ++k) {
      Eigen::Index n = subs[k].count(ed[k]), i = rest % n;
      rest /= n;
      if (!subs[k].all) i = subs[k].idx[size_t(i)];
      x->args.push_back(std::make_unique<syntax::NumberExpr>(steps[at]->loc, double(i + Config::indexBase), false));
    }
    Target target{lhs, steps};
    target.steps[at] = x.get();
    parts.push_back(std::move(x));
    out.push_back(std::move(target));
  }
  return true;
}

template <typename Config>
void Interpreter<Config>::assignTo(const Expr* lhs, Array rhs, bool printIt) {
  std::string name = rootName(lhs);
  if (lhs->kind == EK::Ident) {
    varRef(name) = std::move(rhs);
  } else {
    std::vector<const syntax::IndexExpr*> steps;
    for (const Expr* e = lhs; e->kind == EK::Index; e = static_cast<const syntax::IndexExpr*>(e)->base.get())
      steps.push_back(static_cast<const syntax::IndexExpr*>(e));
    std::reverse(steps.begin(), steps.end());
    Array* const known = findVar(name);
    const bool existed = known != nullptr;
    // x(:) = v makes a new variable x a row, as x(1:n) = v does.
    if (!existed && steps.size() == 1 && steps[0]->type == syntax::IndexType::Paren && steps[0]->args.size() == 1 &&
        steps[0]->args[0]->kind == EK::Colon && rhs.numel() > 1 && !rhs.isSparse() && !rhs.is(ClassId::Object)) {
      rhs.reshape({1, rhs.numel()});
      varRef(name) = std::move(rhs);
      noteLast(name);
      if (printIt) show(name, varRef(name));
      return;
    }
    try {
      assignVar(name, steps, rhs, known);
    } catch (...) {
      if (!existed) clearVar(name);
      throw;
    }
  }
  noteLast(name);
  if (printIt) show(name, varRef(name));
}

template <typename Config>
std::string Interpreter<Config>::fieldName(const syntax::IndexExpr* x, const HandleObject* of) {
  if (x->type == syntax::IndexType::Field) return x->field;
  Array n = evalExpr(x->args[0].get());
  if (std::string name; of && n.numel() == 1 && isNumericClass(n.classId())) {
    const double k = n.scalarDouble() - Config::indexBase;
    if (k >= 0 && k == std::floor(k) && k < 9e15 && of->nameAt(size_t(k), name)) return name;
  }
  if (!n.is(ClassId::Char) && !n.is(ClassId::String))
    internal::raise("Dynamic field names must be text", "EigenKleid:badFieldName");
  return n.text();
}

template <typename Config>
Array& Interpreter<Config>::fieldSlot(Array& s, size_t elem, const std::string& name) {
  int f = s.structData().find(name);
  if (f < 0) {
    I::addField(s, name);
    f = int(s.structData().fields.size()) - 1;
  }
  StructData& d = s.mutableStruct();
  return d.values[elem * d.fields.size() + size_t(f)];
}

template <typename Config>
size_t Interpreter<Config>::elementFor(Array& t, const std::vector<internal::Subscript>& subs, const Array& filler) {
  Dims ed = I::effectiveDims(t.dims(), subs.size());
  bool inside = true;
  for (size_t k = 0; k < subs.size(); ++k) {
    if (subs[k].count(ed[k]) != 1)
      internal::raise("Only one element can be indexed before '.' or '{}' in an assignment");
    if (subs[k].at(0) >= ed[k]) inside = false;
  }
  if (!inside) {
    I::assign(t, subs, filler);
    ed = I::effectiveDims(t.dims(), subs.size());
  }
  Dims counts;
  return size_t(I::positions(subs, ed, counts)[0]);
}

template <typename Config>
void Interpreter<Config>::eraseRows(Array& x, std::vector<internal::Subscript> subs) {
  if (subs.size() != 2 || !subs[1].all)
    internal::raise("Only whole rows can be deleted", "EigenKleid:object:assignment");
  std::set<Eigen::Index> gone;
  for (Eigen::Index k = 0; k < subs[0].count(x.dim(0)); ++k) gone.insert(subs[0].at(k));
  internal::Subscript keep;
  for (Eigen::Index k = 0; k < x.dim(0); ++k)
    if (!gone.count(k)) keep.idx.push_back(k);
  keep.shape = {Eigen::Index(keep.idx.size()), 1};
  ObjectPtr p = x.object()->select({keep, subs[1]});
  if (!p) internal::raise("Rows cannot be deleted from this object", "EigenKleid:object:assignment");
  x = Array::object(p);
}

// Whether the value of a subscript needs no function or method of the program.
template <typename Config>
bool Interpreter<Config>::callsNothing(const Expr* e) {
  const auto number = [&](const Expr* x) {
    if (x->kind != EK::Ident) return false;
    const Array* v = findVar(static_cast<const syntax::IdentExpr*>(x)->name);
    return v && isArithmeticClass(v->classId());
  };
  switch (e->kind) {
    case EK::Number:
    case EK::Char:
    case EK::Colon:
    case EK::End:
      return true;
    case EK::Ident:
      return number(e);
    case EK::Unary:
      return callsNothing(static_cast<const syntax::UnaryExpr*>(e)->operand.get());
    case EK::Binary: {
      const auto* b = static_cast<const syntax::BinaryExpr*>(e);
      return callsNothing(b->lhs.get()) && callsNothing(b->rhs.get());
    }
    case EK::Index: {
      const auto* x = static_cast<const syntax::IndexExpr*>(e);
      return x->type == syntax::IndexType::Paren && number(x->base.get()) &&
             std::all_of(x->args.begin(), x->args.end(), [&](const auto& a) { return callsNothing(a.get()); });
    }
    default:
      return false;
  }
}

template <typename Config>
typename Interpreter<Config>::ReadySteps Interpreter<Config>::readySteps(
    const std::string& name, const std::vector<const syntax::IndexExpr*>& steps, const Array& rhs) {
  using IT = syntax::IndexType;
  ReadySteps out;
  if (std::all_of(steps.begin(), steps.end(), [&](const syntax::IndexExpr* x) {
        return std::all_of(x->args.begin(), x->args.end(), [&](const auto& a) { return callsNothing(a.get()); });
      }))
    return out;
  out.steps.resize(steps.size());
  Array at = varRef(name);  // the value that a step changes, for 'end' in it
  const auto isField = [](const syntax::IndexExpr* x) { return x->type == IT::Field || x->type == IT::DynField; };
  const auto fieldOf = [&](size_t k, size_t element) {
    out.steps[k].name = fieldName(steps[k]);
    out.steps[k].done = true;
    const int f = at.is(ClassId::Struct) ? at.structData().find(out.steps[k].name) : -1;
    const StructData* d = f < 0 ? nullptr : &at.structData();
    at = d && Eigen::Index(element) < at.numel() ? Array(d->values[element * d->fields.size() + size_t(f)]) : Array();
  };
  for (size_t k = 0; k < steps.size(); ++k) {
    const syntax::IndexExpr* x = steps[k];
    const bool last = k + 1 == steps.size(), none = isDeletion(at);
    if (at.is(ClassId::Object) || (last && rhs.is(ClassId::Object) && at.isEmpty())) break;
    if (isField(x)) {
      if (!none && !(at.is(ClassId::Struct) && at.numel() == 1)) break;
      fieldOf(k, 0);
      continue;
    }
    const bool brace = x->type == IT::Brace, element = brace || (!last && isField(steps[k + 1]));
    if (x->args.empty() || at.is(ClassId::FunctionHandle)) break;
    if (element && !none && !at.is(brace ? ClassId::Cell : ClassId::Struct)) break;
    out.steps[k].subs = subscripts(x->args, at.dims());
    out.steps[k].done = true;
    if (last || !element) break;
    const std::vector<internal::Subscript>& subs = out.steps[k].subs;
    const Dims ed = I::effectiveDims(at.dims(), subs.size());
    bool one = !subs.empty(), inside = !none;
    for (size_t j = 0; j < subs.size() && one; ++j) {
      one = subs[j].count(ed[j]) == 1;
      inside = inside && one && subs[j].at(0) < ed[j];
    }
    if (!one) break;
    Dims counts;
    const size_t e = inside ? size_t(I::positions(subs, ed, counts)[0]) : size_t(at.numel());
    if (brace)
      at = inside ? Array(at.template data<Array>()[e]) : Array();
    else
      fieldOf(++k, e);
  }
  return out;
}

template <typename Config>
void Interpreter<Config>::assignVar(const std::string& name, const std::vector<const syntax::IndexExpr*>& steps,
                                    Array& rhs, Array* known) {
  ReadySteps ready;
  if (steps.size() > 1) ready = readySteps(name, steps, rhs);
  struct Assigning {
    Interpreter& in;
    ~Assigning() {
      if (--in.m_assigning == 0 && !in.m_oldVars.empty()) in.m_oldVars.clear();
    }
  } assigning{*this};
  ++m_assigning;
  // The place of the variable is still the same when no function ran.
  assignPath(known && ready.steps.empty() ? *known : varRef(name), steps, 0, rhs, &ready);
}

template <typename Config>
bool Interpreter<Config>::assignArrayObject(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k,
                                            Array& rhs, ReadySteps* ready) {
  const bool last = k + 1 == steps.size(), brace = steps[k]->type == syntax::IndexType::Brace;
  ObjectPtr self = internal::arrayObject(t) ? t.object() : nullptr;
  // x(k) = value makes such an array from nothing.
  const bool fresh = !self && last && !brace && isDeletion(t) && internal::arrayObject(rhs);
  // Symbolic numbers become usual ones in an array of numbers, as the tests of the Robotics Toolbox have it.
  if (!self && !fresh && last && !brace && internal::arrayObject(rhs) && isArithmeticClass(t.classId()) &&
      !t.is(ClassId::Char)) {
    Array numbers;
    if (rhs.object()->asNumbers(numbers)) rhs = numbers;
  }
  if (!self && !fresh) return false;
  const std::vector<internal::Subscript> subs =
      ready && ready->ready(k) ? std::move(ready->steps[k].subs) : subscripts(steps[k]->args, t.dims(), self.get());
  // Functions in the subscripts can change the variable; the assignment then changes the new value.
  if (self && internal::arrayObject(t)) self = t.object();
  ObjectPtr changed;
  if (fresh) {
    if (const ObjectPtr empty = rhs.object()->select({internal::Subscript()})) changed = empty->assigned(subs, rhs);
  } else if (brace) {
    Array part;
    if (last) {
      part = std::move(rhs);
    } else {
      const ObjectPtr p = self->select(subs);
      if (!p || !p->contents(part))
        internal::raise("Brace indexing is not supported for variables of this type", "EigenKleid:cellRefFromNonCell");
      assignPath(part, steps, k + 1, rhs);
    }
    changed = self->assignedContents(subs, part);
  } else if (!last) {
    Array part = I::index(Array::object(self), subs);
    assignPath(part, steps, k + 1, rhs);
    changed = self->assigned(subs, part);
  } else if (erases(rhs)) {
    changed = self->erased(subs);
  } else {
    // Without another reference the object itself changes; here t and self refer to it.
    const bool alone = t.ownsData() && internal::arrayObject(t) == self.get() && self.use_count() == 2;
    changed = alone && self->assignHere(subs, rhs) ? self : self->assigned(subs, rhs);
  }
  if (!changed)
    internal::raise("This assignment is not supported for values of class " + (self ? self : rhs.object())->className(),
                    "EigenKleid:object:assignment");
  t = Array::object(changed);
  return true;
}

// An assignment in which functions can run. A second reference to the data of the containers keeps t in place, and the
// assignment replaces what the functions change in the variable.
template <typename Config>
void Interpreter<Config>::assignPinned(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k,
                                       Array& rhs, ReadySteps* ready, const Container* outer) {
  std::vector<Array> pins;
  for (const Container* c = outer; c; c = c->outer) pins.push_back(c->value);
  assignPath(t, steps, k, rhs, ready);
  size_t j = 0;
  for (const Container* c = outer; c; c = c->outer, ++j)
    if (!c->value.sharesDataWith(pins[j])) c->value = pins[j];
}

template <typename Config>
void Interpreter<Config>::assignPath(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k, Array& rhs,
                                     ReadySteps* ready, const Container* outer) {
  const syntax::IndexExpr* x = steps[k];
  bool last = k + 1 == steps.size();
  if (outer && (t.is(ClassId::Object) || rhs.is(ClassId::Object) || (!ready->steps.empty() && !ready->ready(k))))
    return assignPinned(t, steps, k, rhs, ready, outer);
  const Container self{t, outer};
  const auto subsOf = [&]() -> std::vector<internal::Subscript> {
    if (ready && ready->ready(k)) return std::move(ready->steps[k].subs);
    return subscripts(x->args, t.dims());
  };
  const auto nameOf = [&](size_t j) {
    return ready && ready->ready(j) ? std::move(ready->steps[j].name) : fieldName(steps[j]);
  };
  if (x->type != syntax::IndexType::Field && x->type != syntax::IndexType::DynField && x->args.empty())
    internal::raise("Invalid empty index list in an assignment", "EigenKleid:badsubscript");
  if (assignObject(t, steps, k, rhs)) return;
  if ((t.is(ClassId::Object) || rhs.is(ClassId::Object)) &&
      (x->type == syntax::IndexType::Paren || x->type == syntax::IndexType::Brace) &&
      assignArrayObject(t, steps, k, rhs, ready))
    return;
  if (x->type == syntax::IndexType::Brace && t.is(ClassId::Object))
    if (auto old = std::dynamic_pointer_cast<const internal::CompositeObject>(t.object())) {
      auto c = std::make_shared<internal::CompositeObject>(*old);
      const std::vector<internal::Subscript> subs = subscripts(x->args, t.object()->size());
      if (subs.size() != 1 || subs[0].idx.size() != 1 || size_t(subs[0].idx[0]) >= c->values.size())
        internal::raise("The index of a Composite must be the number of a worker", "EigenKleid:spmd:badIndex");
      const size_t w = size_t(subs[0].idx[0]);
      if (last)
        c->values[w] = std::move(rhs);
      else
        assignPath(c->values[w], steps, k + 1, rhs);
      c->has[w] = true;
      t = Array::object(c);
      return;
    }
  if constexpr (Config::gpu)
    if (x->type == syntax::IndexType::Paren && last &&
        (Gpu::is(t) || (Gpu::is(rhs) && isArithmeticClass(t.classId())))) {
      const std::vector<internal::Subscript> subs = subsOf();
      Array h = Gpu::is(t) ? internal::GpuArrayObject<Config>::take(t) : std::move(t);
      // The variable gets its value back when the assignment fails.
      struct Restore {
        Array &t, &h;
        ~Restore() { t = internal::GpuArrayObject<Config>::wrap(std::move(h)); }
      } restore{t, h};
      if (erases(rhs))
        I::erase(h, subs);
      else
        I::assign(h, subs, hostValue(rhs));
      return;
    }
  if (t.is(ClassId::Object) && x->type == syntax::IndexType::Paren && !t.isEmpty() && t.object()->prototype() &&
      !(last && !rhs.is(ClassId::Object))) {
    // Elements of an array of handles: the array gets new handles, or the selected objects change in place.
    std::vector<internal::Subscript> subs = subscripts(x->args, t.dims());
    if (last) {
      I::assign(t, subs, rhs);
    } else {
      Array part = I::index(t, subs);
      assignPath(part, steps, k + 1, rhs);
    }
    return;
  }
  if (t.is(ClassId::Object) && !(last && x->type == syntax::IndexType::Paren && erases(rhs) && !t.object()->keyed())) {
    const ObjectPtr self = t.object();
    ObjectPtr changed;
    if (x->type == syntax::IndexType::Field || x->type == syntax::IndexType::DynField) {
      std::string name = fieldName(x, self.get());
      Array value;
      if (last) {
        value = std::move(rhs);
      } else {
        const bool known = self->property(name, value);
        assignPath(value, steps, k + 1, rhs);
        if (!known) value = self->startedProperty(value, steps[k + 1]->args.size() == 1);
      }
      changed = self->withProperty(name, value);
    } else if (x->type == syntax::IndexType::Paren && self->keyed()) {
      Values key;
      evalArgs(x->args, key);
      if (key.size() != 1) internal::raise("One key is needed", "EigenKleid:badsubscript");
      Array value;
      if (last) {
        value = std::move(rhs);
      } else {
        value = self->lookup(key[0]);
        assignPath(value, steps, k + 1, rhs);
      }
      changed = self->withElement(key[0], value, self);
    }
    if (!changed)
      internal::raise("This assignment is not supported for values of class " + t.className(),
                      "EigenKleid:object:assignment");
    t = Array::object(changed);
    return;
  }
  switch (x->type) {
    case syntax::IndexType::Paren: {
      if (t.is(ClassId::FunctionHandle)) internal::raise("Function handles cannot be indexed in an assignment");
      const bool erasesText = m_erasesText && !t.is(ClassId::Object) && !t.is(ClassId::String);
      std::vector<internal::Subscript> subs = subsOf();
      if (last) {
        if (erasesText) rhs = Array();  // x(k) = '' deletes as x(k) = [] does
        if (t.is(ClassId::Cell) && isDeletion(rhs) && !m_erases)
          rhs = Array::make(ClassId::Cell, {1, 1}, std::vector<Array>{Array()});
        if (erases(rhs) && t.is(ClassId::Object) && !t.object()->prototype())
          eraseRows(t, subs);
        else if (erases(rhs))
          I::erase(t, subs);
        else if (classOf(rhs) && isArithmeticClass(t.classId()))
          I::assign(t, subs, convertedObject(rhs, t.className()));
        else
          I::assign(t, subs, rhs);
        return;
      }
      const syntax::IndexExpr* next = steps[k + 1];
      if (next->type == syntax::IndexType::Field || next->type == syntax::IndexType::DynField) {
        if constexpr (!Config::containers) internal::raise("Structs are disabled in this build");
        if (isDeletion(t)) t = Array::structArray({0, 0}, {});
        if (!t.is(ClassId::Struct))
          internal::raise(
              "Unable to perform assignment because dot indexing is not supported for variables of this type");
        size_t elem = elementFor(t, subs, Array::structArray({1, 1}, t.structData().fields));
        std::string name = nameOf(k + 1);
        Array& slot = fieldSlot(t, elem, name);
        if (k + 2 == steps.size())
          slot = std::move(rhs);
        else
          assignPath(slot, steps, k + 2, rhs, ready, ready ? &self : nullptr);
        return;
      }
      Array sub = I::index(t, subs);
      assignPath(sub, steps, k + 1, rhs, ready, outer);
      I::assign(t, subs, sub);
      return;
    }
    case syntax::IndexType::Brace: {
      if constexpr (!Config::containers) internal::raise("Cell arrays are disabled in this build");
      if (isDeletion(t)) t = Array::cell({0, 0});
      if (t.is(ClassId::String) && k + 1 == steps.size() && internal::Lib<Config>::isText(rhs)) {
        I::assign(t, subscripts(x->args, t.dims()), Array::string(rhs.text()));
        return;
      }
      if (!t.is(ClassId::Cell))
        internal::raise(
            "Unable to perform assignment because brace indexing is not supported for variables of this type",
            "EigenKleid:cellAssToNonCell");
      std::vector<internal::Subscript> subs = subsOf();
      if (last) {
        I::assign(t, subs, Array::make(ClassId::Cell, {1, 1}, std::vector<Array>{std::move(rhs)}));
        return;
      }
      size_t elem = elementFor(t, subs, Array::make(ClassId::Cell, {1, 1}, std::vector<Array>{Array()}));
      assignPath(t.mutableData<Array>()[elem], steps, k + 1, rhs, ready, ready ? &self : nullptr);
      return;
    }
    default: {
      if constexpr (!Config::containers) internal::raise("Structs are disabled in this build");
      if (isDeletion(t) || (t.is(ClassId::Cell) && t.isEmpty())) t = Array::structArray({1, 1}, {});
      if (!t.is(ClassId::Struct))
        internal::raise("Unable to perform assignment because dot indexing is not supported for variables of this type",
                        "EigenKleid:dotAssToNonStruct");
      if (t.numel() != 1)
        internal::raise("Scalar structure required for this assignment", "EigenKleid:scalarStructRequired");
      std::string name = nameOf(k);
      Array& slot = fieldSlot(t, 0, name);
      if (last)
        slot = std::move(rhs);
      else
        assignPath(slot, steps, k + 1, rhs, ready, ready ? &self : nullptr);
      return;
    }
  }
}

template <typename Config>
typename Interpreter<Config>::Flow Interpreter<Config>::execFor(const syntax::ForStmt& x) {
  if constexpr (Config::parallel)
    if (x.parfor && m_pool && parallelFor(x)) return Flow::Normal;
  const Expr* r = x.range.get();
  auto body = [&]() {
    tick(x.loc);
    return execBlock(x.body);
  };
  if (r->kind == EK::Range && !r->paren) {
    auto range = static_cast<const syntax::RangeExpr*>(r);
    Array a = evalExpr(range->start.get());
    Array st = range->step ? evalExpr(range->step.get()) : Array::scalar(1);
    Array b = evalExpr(range->stop.get());
    if (holdsBuiltin(a)) a = hostValue(a);
    if (holdsBuiltin(b)) b = hostValue(b);
    if (a.is(ClassId::Double) && st.is(ClassId::Double) && b.is(ClassId::Double) && !a.isComplex() && !st.isComplex() &&
        !b.isComplex() && a.numel() == 1 && st.numel() == 1 && b.numel() == 1) {
      const double start = a.scalarDouble(), step = st.scalarDouble(), stop = b.scalarDouble();
      const Eigen::Index n = rangeCount(start, step, stop, 9007199254740992.0);
      const bool exact = internal::exactSteps(step, std::abs(n));
      for (Eigen::Index k = 0; k < std::abs(n); ++k) {
        assignTo(x.var.get(), Array::scalar(internal::rangeElement(start, step, stop, n, k, exact)), false);
        Flow f = body();
        if (f == Flow::Break) break;
        if (f == Flow::Return) return f;
      }
      return Flow::Normal;
    }
  }
  const Array range = evalExpr(r), m = hostValue(range);
  Eigen::Index rows = m.rows(), n = m.isEmpty() ? 0 : m.cols();
  for (Eigen::Index j = 0; j < n; ++j) {
    std::vector<internal::Subscript> subs(2);
    subs[0].all = true;
    subs[1].idx = {j};
    subs[1].shape = {1, 1};
    Array col = I::index(m, subs);
    col.narrowComplex();
    if constexpr (Config::gpu)
      if (Gpu::is(range)) col = onGpu({col})[0];
    (void)rows;
    assignTo(x.var.get(), std::move(col), false);
    Flow f = body();
    if (f == Flow::Break) break;
    if (f == Flow::Return) return f;
  }
  return Flow::Normal;
}

template <typename Config>
Array Interpreter<Config>::convertedObject(const Array& a, const std::string& name) {
  Values args{a};
  if (!classOf(a)->hasBase && !hasMethod(a, name)) return a;
  Values r = callFunction(name, args, 1, SourceLoc());
  if (r.empty()) internal::raise("The conversion to " + name + " does not return a value");
  return r[0];
}

template <typename Config>
bool Interpreter<Config>::caseMatches(const Array& subject, const Array& c) {
  if (isGpu(subject) || isGpu(c) || wraps(subject) || wraps(c)) return caseMatches(hostValue(subject), hostValue(c));
  if (classOf(subject) || classOf(c)) {
    if (c.is(ClassId::Cell)) {
      for (const Array& e : c.template data<Array>())
        if (!e.is(ClassId::Cell) && caseMatches(subject, e)) return true;
      return false;
    }
    const auto text = [](const Array& a) { return a.is(ClassId::Char) || a.is(ClassId::String); };
    if ((subject.numel() != 1 && !text(subject)) || (c.numel() != 1 && !text(c))) return false;
    return O::isTrue(hostValue(binary(Op::Eq, subject, c)));
  }
  if (c.is(ClassId::Cell)) {
    for (const Array& e : c.data<Array>())
      if (caseMatches(subject, e)) return true;
    return false;
  }
  bool subjectText = subject.is(ClassId::Char) || subject.is(ClassId::String);
  bool caseText = c.is(ClassId::Char) || c.is(ClassId::String);
  if (subject.is(ClassId::String) || c.is(ClassId::String) || (subjectText && caseText))
    return subjectText && caseText && subject.text() == c.text() &&
           (!subject.is(ClassId::Char) || !c.is(ClassId::Char) || subject.isEmpty() || subject.dims() == c.dims());
  if (internal::arrayObject(subject) && internal::arrayObject(c))
    return subject.numel() == 1 && c.numel() == 1 && internal::Lib<Config>::equalValues(subject, c, false);
  const auto comparable = [](const Array& a) { return isArithmeticClass(a.classId()) || a.is(ClassId::Char); };
  if (!comparable(subject) || !comparable(c) || subject.dims() != c.dims()) return false;
  return subject.isEmpty() || O::isTrue(O::compare(Op::Eq, subject, c));
}

template <typename Config>
typename Interpreter<Config>::Flow Interpreter<Config>::execSwitch(const syntax::SwitchStmt& x) {
  Array subject = evalExpr(x.subject.get());
  for (const auto& c : x.cases)
    if (caseMatches(subject, evalExpr(c.first.get()))) return execBlock(c.second);
  return execBlock(x.otherwise);
}

}  // namespace EigenKleid

#endif  // EigenKleid_InterpreterExec_H
