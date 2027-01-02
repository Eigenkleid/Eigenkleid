// Eigenkleid: members of Interpreter<Config>: names, functions, files and calls.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_InterpreterCall_H
#define Eigenkleid_InterpreterCall_H

#include "Interpreter.h"

namespace Eigenkleid {

template <typename Config>
Array Interpreter<Config>::eval(const std::string& code) {
  struct Depth {
    int& n;
    explicit Depth(int& d) : n(d) { ++n; }
    ~Depth() { --n; }
  } depth(m_evalDepth);
  try {
    try {
      const Array r = guarded([&] { return evalProgram(code); });
      checkExit();
      return r;
    } catch (const Error& e) {
      setLastError(e.message(), e.identifier());
      checkExit();
      throw;
    }
  } catch (const ExitRequest& e) {
    const ExitRequest first = e;
    if (m_evalDepth == 1 && m_frames.size() == 1) endSession();
    m_exit.reset();
    throw first;
  }
}

template <typename Config>
void Interpreter<Config>::endSession() {
  m_end.clear();
  frame().vars.clear();
  frame().links.clear();
  runCleanups();
  m_globals.clear();
  runCleanups();
  for (const auto& f : m_linkedFunctions.alive()) f->persistents.clear();
  runCleanups();
}

template <typename Config>
Array Interpreter<Config>::evalProgram(const std::string& code) {
  CleanupGuard cg(*this);
  const Interposed outer(*this);
  m_last.frame = &frame();
  std::shared_ptr<const syntax::Program> prog = parse(code);
  m_iterations = 0;
  m_errorStack.clear();
  registerFunctions(prog);
  for (const auto& c : prog->classes) defineClass(prog, *c, c->name, "");
  ProgramGuard g(*this, prog);
  Flow f = execBlock(prog->body);
  (void)f;
  if (m_last.held) return *m_last.held;
  const Array* v = m_last.var.empty() ? nullptr : findVar(m_last.var);
  return v ? *v : Array();
}

template <typename Config>
Array Interpreter<Config>::makeCleanup(const Array& task) {
  auto c = std::make_shared<internal::CleanupObject>();
  c->task = task;
  c->queue = m_cleanups;
  return Array::object(c);
}

template <typename Config>
void Interpreter<Config>::runCleanups() {
  if (m_runningCleanups || m_cleanups->tasks.empty()) return;
  // An interrupt waits until the tasks are done, and then stops the program if it still runs.
  struct Running {
    bool& flag;
    internal::EventSignal& signal;
    ~Running() { flag = signal.holding = false; }
  } running{m_runningCleanups, *m_signal};
  m_runningCleanups = m_signal->holding = true;
  const Isolated keep(*this);
  while (!m_cleanups->tasks.empty() || !m_selfOwned.empty()) {
    if (m_cleanups->tasks.empty()) {
      for (const auto& w : std::exchange(m_selfOwned, {}))
        if (const std::shared_ptr<Frame> f = w.lock()) releaseWorkspace(f);
      continue;
    }
    Array task = std::move(m_cleanups->tasks.front());
    m_cleanups->tasks.erase(m_cleanups->tasks.begin());
    try {
      if (task.is(ClassId::Object)) {
        watch(task.object());
        call("delete", {task}, 0);
      } else {
        callValue(task, {}, 0);
      }
    } catch (const Error& e) {
      printError("Warning: The onCleanup task failed: " + e.message() + "\n");
    } catch (const ExitRequest& e) {
      if (!m_exit) m_exit = e;
    } catch (const std::exception& e) {
      printError(std::string("Warning: The onCleanup task failed: ") + e.what() + "\n");
    } catch (const internal::Interrupted&) {
      printError("Warning: The onCleanup task was interrupted\n");
    } catch (...) {  // from a function of the host program
      printError("Warning: The onCleanup task failed: unknown exception\n");
    }
  }
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::builtinNames() const {
  std::vector<std::string> out;
  for (const auto& kv : m_builtins) out.push_back(kv.first);
  std::sort(out.begin(), out.end());
  return out;
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::varNames() const {
  std::set<std::string> n;
  for (const auto& kv : m_frames.back()->vars) n.insert(kv.first);
  for (const auto& kv : m_frames.back()->links) n.insert(kv.first);
  return std::vector<std::string>(n.begin(), n.end());
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::globalNames() const {
  std::set<std::string> n;
  for (const auto& kv : m_globals) n.insert(kv.first);
  return std::vector<std::string>(n.begin(), n.end());
}

template <typename Config>
void Interpreter<Config>::clearGlobal(const std::string& name) {
  const auto g = m_globals.find(name);
  if (g == m_globals.end()) return;
  for (const auto& f : m_frames) {
    const auto link = f->links.find(name);
    if (link != f->links.end() && link->second == &g->second) f->links.erase(link);
  }
  m_oldGlobals.push_back(m_globals.extract(g));
  m_oldGlobals.back().mapped() = Array();
  runCleanups();
}

template <typename Config>
void Interpreter<Config>::addFunction(const std::string& name, Builtin fn, bool sparseAware) {
  if (m_ready) {
    m_hostFunctions[name] = fn;
    ++m_hostVersion;
  }
  m_builtins[name] = std::move(fn);
  if (m_listed) m_listed->emplace_back(name, m_subject);
  m_hidden = m_hidden || m_pathIndex.count(name);
  if (sparseAware)
    m_sparseAware.insert(name);
  else
    m_sparseAware.erase(name);
  lookupChanged();
}

template <typename Config>
std::string Interpreter<Config>::findFile(const std::string& name) const {
  namespace fs = files::fs;
  std::error_code ec;
  if (name.empty()) return "";
  if (fs::exists(name, ec)) return fs::is_directory(name, ec) ? "" : name;
  const fs::path p(name);
  if (p.is_absolute() || *p.begin() == "." || *p.begin() == "..") return "";
  for (const std::string& dir : m_path) {
    const std::string file = dir + "/" + name;
    if (fs::is_regular_file(file, ec)) return file;
  }
  return "";
}

template <typename Config>
std::string Interpreter<Config>::functionFile(const std::string& name, bool shown) {
  Resolved r = resolve(name);
  if (r.kind == Resolved::User) return r.user->library ? libraryFile(name) : r.user->file;
  if (r.kind == Resolved::Class) return m_scriptClasses.count(name) ? libraryFile(name) : r.cls->file;
  if (r.kind == Resolved::Mex) return shown ? r.shown : r.file;
  auto known = m_pathIndex.find(name);
  return known == m_pathIndex.end() ? std::string() : known->second;
}

template <typename Config>
bool Interpreter<Config>::declaredArguments(const Array& f, bool outputs, int& n) {
  if (f.is(ClassId::FunctionHandle) && f.handle()->anon) {
    const auto& p = f.handle()->anon->params;
    n = outputs ? 1 : int(p.size()) * (!p.empty() && p.back() == "varargin" ? -1 : 1);
    return true;
  }
  if (!f.is(ClassId::FunctionHandle) && !internal::Lib<Config>::isText(f))
    internal::raise("The argument must be a function handle or the name of a function", "Eigenkleid:invalidType");
  std::shared_ptr<UserFunction> user;
  if (f.is(ClassId::FunctionHandle) && f.handle()->scope) {
    const auto& locals = static_cast<UserFunction*>(f.handle()->scope.get())->locals;
    const auto it = locals.find(f.handle()->name);
    if (it != locals.end()) user = it->second;
  }
  if (!user) {
    const Resolved r = resolve(f.is(ClassId::FunctionHandle) ? f.handle()->name : f.text());
    if (r.kind == Resolved::Class && !r.cls->ctor) {
      n = outputs ? 1 : 0;
      return true;
    }
    user = r.kind == Resolved::Class ? r.cls->ctor : r.user;
  }
  if (!user) return false;
  const auto& p = outputs ? user->def->outputs : user->def->params;
  n = int(p.size()) * (!p.empty() && p.back() == (outputs ? "varargout" : "varargin") ? -1 : 1);
  return true;
}

template <typename Config>
Array Interpreter<Config>::describeHandle(const Array& f) {
  const FunctionHandle& h = *f.handle();
  std::vector<std::pair<std::string, Array>> parts{{"function", Array::chars(h.text)}};
  const auto add = [&](const char* name, Array v) { parts.emplace_back(name, std::move(v)); };
  const auto make = [](const auto& fields) {
    std::vector<std::string> names;
    std::vector<Array> values;
    for (const auto& p : fields) {
      names.push_back(p.first);
      values.push_back(p.second);
    }
    Array s = Array::structArray({1, 1}, names);
    s.mutableStruct().values = std::move(values);
    return s;
  };
  const auto* scope = static_cast<const UserFunction*>(h.scope.get());
  const std::string within = scope && !scope->library ? scope->file : std::string();
  if (h.anon) {
    add("type", Array::chars("anonymous"));
    add("file", Array::chars(""));
    add("workspace", Array::cellRow({make(h.captured)}));
    add("within_file_path", Array::chars(within));
    return make(parts);
  }
  const std::string main = std::filesystem::path(within).stem().string();
  if (h.outer) {
    const Frame& outer = *static_cast<const Frame*>(h.outer.get());
    add("type", Array::chars("nested"));
    add("file", Array::chars(within));
    add("workspace", Array::cellRow({make(std::map<std::string, Array>(outer.vars.begin(), outer.vars.end()))}));
  } else if (!within.empty() && h.name != main && scope->locals.count(h.name)) {
    add("type", Array::chars("scopedfunction"));
    add("file", Array::chars(within));
    add("parentage", Array::cellRow({Array::chars(h.name), Array::chars(main)}));
  } else {
    add("type", Array::chars("simple"));
    add("file", Array::chars(h.name == main ? within : functionFile(h.name)));
  }
  return make(parts);
}

template <typename Config>
std::vector<typename Interpreter<Config>::StackEntry> Interpreter<Config>::callStack() const {
  std::vector<StackEntry> out;
  for (size_t k = m_frames.size(); k-- > 0;) {
    const Frame& f = *m_frames[k];
    int line = f.line;
    for (size_t j = f.scripts.size(); j-- > 0;) {
      out.push_back({f.scripts[j].name, f.scripts[j].file, line});
      line = f.scripts[j].from;
    }
    if (f.fn) out.push_back({f.fn->def->name, fileOf(*f.fn), line});
  }
  return out;
}

template <typename Config>
std::string Interpreter<Config>::inputName(int n) const {
  const Frame& f = frame();
  if (!f.fn || n < 1 || n > f.nargin)
    internal::raise("inputname: invalid argument number", "Eigenkleid:inputname:badNumber");
  if (f.argSelf && n == 1)
    return f.argSelf->kind == EK::Ident ? static_cast<const syntax::IdentExpr*>(f.argSelf)->name : "";
  const size_t self = f.argSelf ? 1 : 0;
  return argumentName({f.argExprs, f.argSkip, size_t(f.nargin) - self, f.argUneven}, size_t(n) - 1 - self);
}

template <typename Config>
std::string Interpreter<Config>::argumentName(const ArgExprs& a, size_t k) {
  if (!a.exprs || k >= a.count || a.exprs->size() < a.skip) return "";
  const auto& e = *a.exprs;
  const size_t n = e.size() - a.skip;
  // An expression such as c{:} or s.x can give any number of values. The arguments before the first one and after the
  // last one have their places in the call; one between two of them has no certain place.
  const auto many = [&](size_t j) {
    return e[a.skip + j]->kind == EK::Index &&
           static_cast<const syntax::IndexExpr*>(e[a.skip + j].get())->type != syntax::IndexType::Paren;
  };
  size_t j = k;
  if (a.uneven || n != a.count) {
    size_t first = 0, last = n;
    while (first < n && !many(first)) ++first;
    while (last > 0 && !many(last - 1)) --last;
    if (k >= first) {
      if (a.count - k > n - last) return "";
      j = n - (a.count - k);
    }
  }
  const Expr* x = j < n ? e[a.skip + j].get() : nullptr;
  return x && x->kind == EK::Ident ? static_cast<const syntax::IdentExpr*>(x)->name : "";
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::evalString(const std::string& code, int nargout) {
  CleanupGuard cg(*this);
  const NameRule rule(*this);
  syntax::ParseOptions opt = parseOptions();
  if (nargout > 0) {
    auto prog = std::make_shared<syntax::Program>();
    prog->expr = syntax::Parser(opt).parseOnlyStatement(code);
    const syntax::Expr* e = prog->expr.get();
    ProgramGuard g(*this, std::move(prog));
    Values out;
    evalMulti(e, out, nargout);
    return out;
  }
  auto prog = std::make_shared<const syntax::Program>(syntax::Parser(opt).parseProgram(code));
  registerFunctions(prog);
  checkStaticWorkspace(prog->body);
  ProgramGuard g(*this, prog);
  execBlock(prog->body);
  return {};
}

template <typename Config>
Array Interpreter<Config>::makeHandle(const std::string& text) {
  std::string t = text;
  size_t p = t.find_first_not_of(" \t");
  if (p != std::string::npos && t[p] == '@') {
    auto prog = std::make_shared<syntax::Program>();
    prog->expr = syntax::Parser(parseOptions()).parseExpression(t);
    const syntax::Expr* e = prog->expr.get();
    if (e->kind != syntax::ExprKind::AnonFn && e->kind != syntax::ExprKind::FuncHandle)
      internal::raise("Invalid function handle text");
    if (e->kind == syntax::ExprKind::FuncHandle)
      return namedHandle(static_cast<const syntax::FuncHandleExpr*>(e)->name);
    auto h = std::make_shared<FunctionHandle>();
    h->anon = static_cast<const syntax::AnonFnExpr*>(e);
    h->owner = std::move(prog);
    h->text = internal::anonText(h->anon);
    return Array::handle(h);
  }
  return namedHandle(t);
}

template <typename Config>
Array Interpreter<Config>::namedHandle(const std::string& shown) {
  // The handle of an imported name has the full name, since it can run where the import list is another one.
  std::string name = importedName(shown, false);
  if (name.empty() && !(frame().scope && frame().scope->locals.count(shown))) name = importedName(shown, true);
  if (name.empty()) name = shown;
  auto h = std::make_shared<FunctionHandle>();
  h->name = name;
  h->text = name;
  if (frame().scope && (frame().scope->locals.count(name) || !frame().scope->file.empty())) {
    h->scope = frame().scope->shared_from_this();
    auto it = frame().scope->locals.find(name);
    if (it != frame().scope->locals.end()) h->outer = outerFrame(*it->second);
    if (h->outer) m_linkedFrames.add(std::static_pointer_cast<Frame>(h->outer));
  }
  h->library = usesLibraryNames();
  indexPath();
  const auto file = m_pathIndex.find(name);
  const bool local = frame().scope && frame().scope->locals.count(name);
  if (file != m_pathIndex.end() && !h->library && !local) h->file = file->second;
  return Array::handle(h);
}

template <typename Config>
void Interpreter<Config>::clearFunctions(const std::string& name) {
  std::set<const UserFunction*> done;
  for (const auto& f : m_frames)
    if (f->fn) done.insert(&*f->fn);
  std::function<void(UserFunction&)> clear = [&](UserFunction& f) {
    if (f.library || !done.insert(&f).second) return;
    for (auto& p : f.persistents) p.second = Array();
    for (auto& l : f.locals)
      if (l.second) clear(*l.second);
  };
  for (auto& f : m_userFunctions)
    if (f.second && (name.empty() || f.first == name)) clear(*f.second);
  // Functions from files that are not in use after a change of the path.
  for (auto& f : m_fileFunctions)
    if (f.second.fn && (name.empty() || (f.second.name == name && onPath(name, f.first)))) clear(*f.second.fn);
  if (name.empty() || m_fromPath.count(name)) m_pathChanged = true;
}

template <typename Config>
bool Interpreter<Config>::ownsItself(const std::shared_ptr<Frame>& f, std::vector<ObjectPtr>& tasks) {
  struct Node {
    long uses = 0, inner = 0;       // all references, and those from the values that the workspace reaches
    std::vector<const void*> next;  // what it refers to
  };
  std::unordered_map<const void*, Node> nodes;
  std::vector<const Frame*> frames;
  std::vector<std::pair<const void*, const Array*>> values;  // with what holds them
  // True for the first reference to p.
  const auto refer = [&](const void* from, const auto& p) {
    if (from) nodes[from].next.push_back(p.get());
    Node& n = nodes[p.get()];
    if (n.inner++) return false;
    n.uses = p.use_count();
    return true;
  };
  refer(nullptr, f);  // the reference of the caller
  frames.push_back(f.get());
  while (!frames.empty() || !values.empty()) {
    if (!frames.empty()) {
      const Frame* w = frames.back();
      frames.pop_back();
      for (const auto& v : w->vars) values.emplace_back(w, &v.second);
      for (const auto* p : {&w->outer, &w->maker})
        if (*p && refer(w, *p)) frames.push_back(p->get());
      continue;
    }
    const void* from = values.back().first;
    const Array& a = *values.back().second;
    values.pop_back();
    if (!isBound(a) || !a.storage() || !refer(from, a.storage())) continue;
    from = a.storage().get();
    if (a.is(ClassId::Cell)) {
      for (const Array& v : a.template data<Array>()) values.emplace_back(from, &v);
    } else if (a.is(ClassId::Struct)) {
      for (const Array& v : a.structData().values) values.emplace_back(from, &v);
    } else if (a.is(ClassId::FunctionHandle)) {
      for (const HandlePtr& h : a.template data<HandlePtr>()) {
        if (!h || !refer(from, h)) continue;
        for (const auto& c : h->captured) values.emplace_back(h.get(), &c.second);
        if (h->outer && refer(h.get(), h->outer)) frames.push_back(static_cast<const Frame*>(h->outer.get()));
      }
    } else {
      for (const ObjectPtr& p : a.template data<ObjectPtr>()) {
        if (!p || !refer(from, p)) continue;
        if (const auto* c = dynamic_cast<const internal::CleanupObject*>(p.get())) {
          if (!c->cancelled) tasks.push_back(p);
          values.emplace_back(p.get(), &c->task);
        } else if (const auto* o = dynamic_cast<const internal::ClassObject*>(p.get())) {
          for (const Array& v : o->values) values.emplace_back(p.get(), &v);
        }
      }
    }
  }
  // What a reference from another place reaches stays alive.
  std::vector<const void*> alive;
  for (const auto& n : nodes)
    if (n.second.uses > n.second.inner) alive.push_back(n.first);
  std::unordered_set<const void*> seen(alive.begin(), alive.end());
  while (!alive.empty()) {
    const void* p = alive.back();
    alive.pop_back();
    if (p == f.get()) return false;
    for (const void* q : nodes[p].next)
      if (seen.insert(q).second) alive.push_back(q);
  }
  return true;
}

template <typename Config>
void Interpreter<Config>::releaseWorkspace(const std::shared_ptr<Frame>& f) {
  std::vector<ObjectPtr> tasks;
  if (!ownsItself(f, tasks)) return;
  if (tasks.empty()) {
    f->links.clear();
    std::exchange(f->vars, {}).clear();
    return;
  }
  // The tasks can use the workspace, so they run first.
  for (const ObjectPtr& p : tasks) {
    auto& c = static_cast<internal::CleanupObject&>(*p);
    c.cancelled = true;
    m_cleanups->tasks.push_back(c.task);
  }
  m_selfOwned.push_back(f);
}

template <typename Config>
void Interpreter<Config>::unlink() {
  const auto frames = m_linkedFrames.alive();
  const auto functions = m_linkedFunctions.alive();
  const auto classes = m_linkedClasses.alive();
  const auto objects = m_linkedObjects.alive();
  for (const auto& o : objects) o->unlink();
  for (const auto& f : frames) {
    f->vars.clear();
    f->links.clear();
  }
  for (const auto& f : functions) {
    f->locals.clear();
    f->persistents.clear();
  }
  for (const auto& c : classes) {
    c->members.clear();
    for (const auto& q : c->props) q->value = Array();
    for (const auto& q : c->constants) q.second->value = Array();
  }
}

template <typename Config>
Array* Interpreter<Config>::findVarIn(Frame& at, const std::string& name) {
  Frame& f = ownerOf(at, name);
  if (!f.links.empty()) {
    const auto l = f.links.find(name);
    if (l != f.links.end()) return l->second;
  }
  auto it = f.vars.find(name);
  return it == f.vars.end() ? nullptr : &it->second;
}

template <typename Config>
Array& Interpreter<Config>::varRef(const std::string& name) {
  Frame& f = ownerOf(frame(), name);
  if (!f.links.empty()) {
    const auto l = f.links.find(name);
    if (l != f.links.end()) return *l->second;
  }
  const auto v = f.vars.find(name);  // faster than operator[], which always computes the hash
  return v != f.vars.end() ? v->second : f.vars[name];
}

template <typename Config>
syntax::ParseOptions Interpreter<Config>::parseOptions() {
  syntax::ParseOptions opt;
  opt.features = featuresOf<Config>();
  opt.lex.commandSyntax = syntax::CommandSyntax::Auto;
  opt.isVariable = [this](const std::string& n) { return findVar(n) != nullptr; };
  return opt;
}

template <typename Config>
std::shared_ptr<const syntax::Program> Interpreter<Config>::parse(const std::string& code) {
  std::string key;
  if (m_cache) {
    key = code;
    for (const std::string& n : varNames()) key += "\n" + n;
    auto it = m_programCache.find(key);
    if (it != m_programCache.end()) return it->second;
  }
  auto prog = std::make_shared<const syntax::Program>(syntax::Parser(parseOptions()).parseProgram(code));
  if (m_cache) m_programCache[key] = prog;
  return prog;
}

template <typename Config>
void Interpreter<Config>::checkFunctionNames(const std::vector<syntax::FunctionPtr>& list,
                                             std::set<std::string> around) {
  std::set<std::string> names;
  for (const auto& f : list) {
    if (!names.insert(f->name).second || around.count(f->name))
      throw Error("Function '" + f->name + "' is defined twice", f->loc, "Eigenkleid:duplicateFunction");
  }
  for (const auto& f : list) {
    std::set<std::string> inner = around;
    inner.insert(f->name);
    checkFunctionNames(f->nested, inner);
  }
}

template <typename Config>
void Interpreter<Config>::checkStaticWorkspace(const syntax::Block& body) {
  const UserFunction* fn = frame().fn;
  if (!fn || !(fn->parent || !fn->def->nested.empty())) return;
  std::set<std::string> names, allowed;
  collectAssigned(body, names);
  internal::collectNames(fn->def->body, allowed);
  allowed.insert(fn->def->params.begin(), fn->def->params.end());
  allowed.insert(fn->def->outputs.begin(), fn->def->outputs.end());
  for (const std::string& n : names)
    if (n != "ans" && !allowed.count(n) && !findVar(n))
      internal::raise("Attempt to add '" + n + "' to a static workspace", "Eigenkleid:err_static_workspace_violation");
}

template <typename Config>
void Interpreter<Config>::linkNested(const std::vector<std::shared_ptr<UserFunction>>& fns) {
  std::unordered_map<const syntax::FunctionDef*, UserFunction*> byDef;
  for (const auto& u : fns) byDef[u->def] = u.get();
  std::unordered_map<const syntax::FunctionDef*, std::vector<std::shared_ptr<UserFunction>>> nestedOf;
  for (const auto& u : fns)  // a function comes before those nested in it
    for (const auto& n : u->def->nested) {
      auto it = byDef.find(n.get());
      if (it == byDef.end()) continue;
      UserFunction& f = *it->second;
      f.parent = u->def;
      f.shared = u->shared;
      internal::collectNames(u->def->body, f.shared);
      f.shared.insert(u->def->params.begin(), u->def->params.end());
      f.shared.insert(u->def->outputs.begin(), u->def->outputs.end());
      // varargin and varargout are shared only when the nested function has none of its own.
      for (const std::string& v : f.def->params) f.shared.erase(v);
      for (const std::string& v : f.def->outputs) f.shared.erase(v);
      nestedOf[u->def].push_back(it->second->shared_from_this());
    }
  // A function sees the functions nested in it; a nested function also sees what the function around it sees.
  for (const auto& u : fns) {
    for (const auto& n : nestedOf[u->def]) u->locals[n->def->name] = n;
    for (const auto& n : nestedOf[u->def]) n->locals.insert(u->locals.begin(), u->locals.end());
  }
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::Frame> Interpreter<Config>::outerFrame(const UserFunction& fn) const {
  if (!fn.parent) return nullptr;
  for (std::shared_ptr<Frame> f = m_frames.back()->maker ? m_frames.back()->maker : m_frames.back(); f; f = f->outer)
    if (f->fn && f->fn->def == fn.parent) return f;
  return nullptr;
}

template <typename Config>
void Interpreter<Config>::registerFunctions(const std::shared_ptr<const syntax::Program>& prog) {
  if (!(prog->functions.empty() && prog->classes.empty()) &&
      std::find(m_definitions.begin(), m_definitions.end(), prog) == m_definitions.end())
    m_definitions.push_back(prog);
  std::vector<std::shared_ptr<UserFunction>> made;
  std::vector<const syntax::FunctionDef*> all;
  for (const auto& f : prog->functions) collectFunctions(f.get(), all);
  for (const syntax::FunctionDef* f : all) {
    auto u = std::make_shared<UserFunction>();
    m_linkedFunctions.add(u);
    u->def = f;
    u->owner = prog;
    m_userFunctions[f->name] = u;
    made.push_back(u);
  }
  linkNested(made);
  if (!made.empty()) lookupChanged();
}

template <typename Config>
void Interpreter<Config>::import(const std::string& name) {
  const size_t dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == name.size())
    internal::raise("import: '" + name + "' must be the name of a function or class in a package, or package.*",
                    "Eigenkleid:import:badName");
  // The members of a package can be found later; this also loads a class whose static methods are imported.
  const bool wildcard = name.compare(dot + 1, std::string::npos, "*") == 0;
  const bool found = resolve(wildcard ? name.substr(0, dot) : name).kind != Resolved::None;
  if (!found && !wildcard) internal::raise("import: '" + name + "' was not found", "Eigenkleid:import:notFound");
  auto& list = m_frames.back()->imports;
  if (std::find(list.begin(), list.end(), name) == list.end()) list.push_back(name);
}

template <typename Config>
std::string Interpreter<Config>::importedName(const std::string& name, bool wildcard) {
  if (name.find('.') != std::string::npos) return "";
  std::string found;
  const auto known = [this](const std::string& n) {
    return inPackage(n) || m_classes.count(n) || m_userFunctions.count(n);
  };
  // A nested function has the list of its parent also.
  for (const Frame* f = m_frames.back().get(); f; f = f->outer.get())
    for (const std::string& entry : f->imports) {
      const size_t dot = entry.rfind('.');
      const bool all = entry.compare(dot + 1, std::string::npos, "*") == 0;
      if (all != wildcard || (!all && entry.compare(dot + 1, std::string::npos, name) != 0)) continue;
      const std::string from = entry.substr(0, dot), full = from + "." + name;
      if (all && !known(full) && !(known(from) && resolveImported(full).kind != Resolved::None)) continue;
      if (!found.empty() && internal::ownClassName(found) != internal::ownClassName(full))
        internal::raise("The name '" + name + "' is imported as '" + found + "' and as '" + full + "'",
                        "Eigenkleid:import:ambiguous");
      found = full;
    }
  return found;
}

template <typename Config>
typename Interpreter<Config>::Resolved Interpreter<Config>::resolveImported(const std::string& full) {
  struct Plain {
    bool &now, old;
    explicit Plain(bool& b) : now(b), old(std::exchange(b, true)) {}
    ~Plain() { now = old; }
  } plain(m_plainNames);
  return resolve(full);
}

template <typename Config>
typename Interpreter<Config>::Callees* Interpreter<Config>::calleesHere() {
  const Frame& f = frame();
  if (!m_plainNames && (!f.imports.empty() || f.outer)) return nullptr;
  const bool library = usesLibraryNames();
  CalleeSlot& slot = f.scope ? f.scope->callees[library] : m_baseCallees[library];
  if (slot.version != m_lookupVersion)
    slot = {&m_callees[2 * (f.scope ? f.scope->serial : 0) + library], m_lookupVersion};
  return slot.names;
}

template <typename Config>
typename Interpreter<Config>::Resolved Interpreter<Config>::resolve(const std::string& name) {
  Resolved r;
  if (const Callee* t = knownCallee(name)) {
    r.kind = t->kind;
    r.user = t->user;
    r.builtin = t->builtin;
    return r;
  }
  r = searchFunction(name);
  // The use of a static method such as Class.name depends on the code that names it.
  if (r.kind == Resolved::Builtin || (r.kind == Resolved::User && name.find('.') == std::string::npos))
    if (Callees* t = calleesHere()) t->emplace(name, Callee{r.kind, r.builtin, r.user, m_sparseAware.count(name) > 0});
  return r;
}

template <typename Config>
const std::unordered_map<std::string, std::string>* Interpreter<Config>::privateFiles(UserFunction& f) {
  if (f.file.empty()) return nullptr;
  if (f.privates && f.privatesVersion == m_lookupVersion) return f.privates;
  std::string dir = std::filesystem::path(f.file).parent_path().string();
  if (std::filesystem::path(dir).filename() != "private") dir += "/private";
  auto known = m_privateFolders.find(dir);
  if (known == m_privateFolders.end()) {
    known = m_privateFolders.emplace(dir, std::unordered_map<std::string, std::string>()).first;
    std::error_code ec;
    for (host::fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
      const std::string file = dir + "/" + it->path().filename().string(), stem = it->path().stem().string();
      if (it->path().extension() == ".m") known->second.emplace(stem, file);
      if constexpr (internal::mexEnabled<Config>)
        if (it->path().extension() == mex::extension) known->second[stem] = file;  // comes before the .m file
    }
  }
  f.privates = &known->second;
  f.privatesVersion = m_lookupVersion;
  return f.privates;
}

template <typename Config>
bool Interpreter<Config>::inOwnFile(const std::string& name) {
  UserFunction* f = frame().scope;
  if (!f || usesLibraryNames()) return false;
  if (f->locals.count(name)) return true;
  const auto* files = privateFiles(*f);
  return files && files->count(name);
}

template <typename Config>
typename Interpreter<Config>::Resolved Interpreter<Config>::searchFunction(const std::string& name) {
  Resolved r;
  // An imported name comes before local functions, and the names of an imported package after them.
  const bool importing = !m_plainNames && (!frame().imports.empty() || frame().outer);
  if (importing)
    if (const std::string full = importedName(name, false); !full.empty()) return resolveImported(full);
  if (const UserFunction* scope = frame().scope) {
    auto it = scope->locals.find(name);
    if (it != scope->locals.end()) {
      r.kind = Resolved::User;
      r.user = it->second;
      return r;
    }
  }
  if (importing)
    if (const std::string full = importedName(name, true); !full.empty()) return resolveImported(full);
  if (const UserFunction* scope = frame().scope) {
    if (const auto* files = privateFiles(*frame().scope)) {
      if (const auto found = files->find(name); found != files->end()) {
        const std::string dir = std::filesystem::path(found->second).parent_path().string();
        if constexpr (internal::mexEnabled<Config>)
          if (std::filesystem::path(found->second).extension() == mex::extension && asMex(found->second, r)) return r;
        std::shared_ptr<UserFunction>& f = m_methodFunctions[dir + "/" + name];
        if (!f) f = functionFromFile(dir + "/" + name + ".m", name, r);
        if (f) {
          if (!f->cls) f->cls = scope->cls;  // functions in @class/private belong to the class
          r.kind = Resolved::User;
          r.user = f;
          return r;
        }
        if (r.kind == Resolved::Script || r.kind == Resolved::Class) return r;
      }
    }
  }
  const auto fromLibrary = [&] {
    const auto* f = scriptFunction(name);
    if (!f) return false;
    r.kind = Resolved::User;
    r.user = *f;
    return true;
  };
  auto b = m_builtins.end();
  if (usesLibraryNames()) {
    b = m_builtins.find(name);
    if (b != m_builtins.end()) {
      r.kind = Resolved::Builtin;
      r.builtin = &b->second;
      return r;
    }
    if (fromLibrary()) return r;
  }
  auto u = m_userFunctions.find(name);
  if (u != m_userFunctions.end()) {
    r.kind = Resolved::User;
    r.user = u->second;
    return r;
  }
  auto k = m_classes.find(name);
  if (k != m_classes.end()) {
    r.kind = Resolved::Class;
    r.cls = k->second;
    return r;
  }
  auto folder = m_classFolders.find(name);
  if (folder != m_classFolders.end() && loadFunction(folder->second, name, r)) return r;
  // A file on the search path comes before a builtin function, as in GNU Octave.
  b = m_builtins.find(name);
  if (b == m_builtins.end() || m_hidden) {
    auto known = m_pathIndex.find(name);
    if (known != m_pathIndex.end() && loadFunction(known->second, name, r)) return r;
  }
  if (b != m_builtins.end()) {
    r.kind = Resolved::Builtin;
    r.builtin = &b->second;
    return r;
  }
  if (fromLibrary()) return r;
  if (const auto known = scriptIndex().classes.find(name); known != scriptIndex().classes.end()) {
    loadScriptSource(known->second);
    if (const auto sc = m_scriptClasses.find(name); sc != m_scriptClasses.end()) {
      r.kind = Resolved::Class;
      r.cls = defineClass(sc->second.first, *sc->second.first->classes[sc->second.second], name, "");
      return r;
    }
  }
  // Class.method names a static method.
  size_t dot = name.rfind('.');
  if (dot != std::string::npos) {
    Resolved c = resolve(name.substr(0, dot));
    if (c.kind == Resolved::Class)
      if (const Method* m = methodOf(*c.cls, name.substr(dot + 1)))
        if (m->isStatic) {
          requireBody(*m, name);
          checkAccess(m->access, m->fn->cls, "method", name);
          r.kind = Resolved::User;
          r.user = m->fn;
        }
    if (r.kind != Resolved::None) return r;
    const std::string own = internal::ownClassName(name);
    return own == name ? r : resolve(own);
  }
  // A file made after the private folder was listed: the folder is read again. A name with a folder is no such file.
  if (const UserFunction* scope = frame().scope;
      scope && !scope->file.empty() && !std::filesystem::path(name).has_parent_path()) {
    std::filesystem::path dir = std::filesystem::path(scope->file).parent_path();
    if (dir.filename() != "private") dir /= "private";
    std::error_code ec;
    const auto known = m_privateFolders.find(dir.string());
    if (known != m_privateFolders.end() && !known->second.count(name)) {
      const std::string file = dir.string() + "/" + name + ".m";
      if (host::fs::exists(file, ec)) {
        known->second.emplace(name, file);  // found by the next search in any case, so there is only one more
        return searchFunction(name);
      }
    }
  }
  // A file made after the path was listed.
  const auto inFolder = [&](const std::string& dir) {
    if constexpr (internal::mexEnabled<Config>) {
      std::error_code ec;
      if (host::fs::exists(dir + "/" + name + mex::extension, ec)) return asMex(dir + "/" + name + mex::extension, r);
    }
    return loadFunction(dir + "/" + name + ".m", name, r);
  };
  if (!m_folder.empty() && inFolder(m_folder)) return r;
  for (const std::string& dir : m_path)
    if (inFolder(dir)) return r;
  return r;
}

template <typename Config>
bool Interpreter<Config>::asMex(const std::string& path, Resolved& r) {
  if constexpr (internal::mexEnabled<Config>) {
    if (std::filesystem::path(path).extension() != mex::extension) return false;
    std::string& real = m_mexFiles[path];
    if (real.empty()) {
      const std::filesystem::path p(path);
      real = mex::filePath(p.parent_path(), p.filename().string());
    }
    r.kind = Resolved::Mex;
    r.file = real;
    r.shown = path;
    return true;
  }
  return false;
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::namesIn(const std::string& source, bool classes) {
  // Each function of the library starts a line with: function name, function r = name or function [r, s] = name.
  static const std::string ends = " (,;\n%<";
  const std::string word = classes ? "classdef " : "function ";
  std::vector<std::string> out;
  for (size_t at = 0; at != std::string::npos; at = source.find('\n', at)) {
    if (source[at] == '\n') ++at;
    if (source.compare(at, word.size(), word) != 0) continue;
    const size_t end = std::min(source.find('\n', at), source.size());
    size_t from = at + word.size();
    const size_t equal = source.find('=', from), paren = source.find('(', from);
    if (classes && source[from] == '(')
      from = source.find(')', from) + 1;
    else if (equal < end && equal < paren)
      from = equal + 1;
    from = source.find_first_not_of(' ', from);
    out.push_back(source.substr(from, std::min(source.find_first_of(ends, from), source.size()) - from));
  }
  return out;
}

template <typename Config>
void Interpreter<Config>::readScriptNames() {
  ScriptIndex& index = m_scriptIndex;
  for (; index.sources < m_scriptSources.size(); ++index.sources) {
    const auto& source = m_scriptSources[index.sources];
    // An earlier source with the same name does not count any more.
    for (const std::string& n : namesIn(source.first, true)) {
      index.classes[source.second + n] = index.sources;
      m_scriptClasses.erase(source.second + n);
    }
    for (const std::string& n : namesIn(source.first, false)) {
      if (index.functions.count(n)) index.repeated.push_back(n);
      index.functions[n] = index.sources;
      m_scriptFunctions.erase(n);
    }
  }
}

template <typename Config>
internal::Toolbox::Functions Interpreter<Config>::listLibrary() {
  // The functions of a new interpreter, which has none of a host program. They are registered once more for the list.
  Interpreter in;
  internal::Toolbox::Functions out;
  in.m_scriptSources.clear();
  in.m_scriptSubjects.clear();
  in.m_listed = &out;
  registerLibrary(in);
  in.m_listed = nullptr;
  for (size_t k = 0; k < in.m_scriptSources.size(); ++k) {
    const std::string source = in.m_scriptSources[k].first;
    for (std::string& n : namesIn(source, false)) out.emplace_back(std::move(n), in.m_scriptSubjects[k]);
    for (const std::string& n : namesIn(source, true))
      out.emplace_back(in.m_scriptSources[k].second + n, in.m_scriptSubjects[k]);
  }
  for (auto& f : out) f.second = internal::subjectOf(f.first, f.second);
  return out;
}

template <typename Config>
std::vector<std::string> Interpreter<Config>::functionNames() {
  indexPath();
  std::vector<std::string> out = builtinNames();
  for (const auto& f : scriptIndex().functions) out.push_back(f.first);
  for (const auto& f : m_pathIndex) out.push_back(f.first);
  for (const auto& c : m_classFolders) out.push_back(c.first);
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

template <typename Config>
void Interpreter<Config>::loadScriptSource(size_t k) {
  const ScriptIndex& index = scriptIndex();
  m_scriptParsed.resize(m_scriptSources.size());
  if (m_scriptParsed[k]) return;
  const char* const source = m_scriptSources[k].first;
  const auto parsed = [&] {
    syntax::ParseOptions opt;
    opt.features = featuresOf<Config>();
    return std::make_shared<const syntax::Program>(syntax::Parser(opt).parseProgram(source));
  };
  std::shared_ptr<const syntax::Program> prog;
  if constexpr (Config::keepLibrary) {
    static std::mutex mutex;
    static std::unordered_map<const char*, std::shared_ptr<const syntax::Program>> all;
    const std::lock_guard<std::mutex> lock(mutex);
    std::shared_ptr<const syntax::Program>& known = all[source];
    if (!known) known = parsed();
    prog = known;
  } else {
    prog = parsed();
  }
  m_scriptParsed[k] = true;
  // The last source that defines a name counts, in whatever order they are parsed.
  const auto isLast = [k](const auto& names, const std::string& name) {
    const auto it = names.find(name);
    return it == names.end() || it->second == k;
  };
  for (const auto& f : prog->functions) {
    auto u = std::make_shared<UserFunction>();
    m_linkedFunctions.add(u);
    u->def = f.get();
    u->owner = prog;
    u->library = true;
    if (isLast(index.functions, f->name)) m_scriptFunctions[f->name] = u;
  }
  for (size_t c = 0; c < prog->classes.size(); ++c) {
    const std::string name = m_scriptSources[k].second + prog->classes[c]->name;
    if (isLast(index.classes, name)) m_scriptClasses[name] = {prog, c};
  }
}

template <typename Config>
const std::shared_ptr<typename Interpreter<Config>::UserFunction>* Interpreter<Config>::scriptFunction(
    const std::string& name) {
  const ScriptIndex& index = scriptIndex();
  auto f = m_scriptFunctions.find(name);
  if (f == m_scriptFunctions.end()) {
    const auto known = index.functions.find(name);
    if (known == index.functions.end()) return nullptr;
    loadScriptSource(known->second);
    f = m_scriptFunctions.find(name);
  }
  return f == m_scriptFunctions.end() ? nullptr : &f->second;
}

template <typename Config>
void Interpreter<Config>::indexPath() {
  if (!m_pathChanged) return;
  m_pathChanged = false;
  ++m_pathVersion;
  dropChangedFiles();
  lookupChanged();
  m_methods.clear();
  m_methodNames.clear();
  m_privateFolders.clear();
  m_mexFiles.clear();
  m_pathIndex.clear();
  m_classFolders.clear();
  if (!m_folder.empty()) indexFolder(m_folder, "");
  for (const std::string& dir : m_path) indexFolder(dir, "");
  m_hidden =
      std::any_of(m_pathIndex.begin(), m_pathIndex.end(), [&](const auto& f) { return m_builtins.count(f.first); });
  // Functions stay, with their persistent variables, when their name still leads to the same unchanged file.
  const auto leadsTo = [](const auto& index, const std::string& key, const std::string& file) {
    const auto it = index.find(key);
    return it != index.end() && it->second == file;
  };
  for (auto it = m_fromPath.begin(); it != m_fromPath.end();) {
    const auto u = m_userFunctions.find(*it);
    const bool made = u != m_userFunctions.end() && !u->second->file.empty();
    if (made && isCurrent(*u->second) &&
        (m_classFolders.count(*it) ? leadsTo(m_classFolders, *it, u->second->file)
                                   : leadsTo(m_pathIndex, *it, u->second->file))) {
      ++it;
      continue;
    }
    if (made) m_userFunctions.erase(u);
    it = m_fromPath.erase(it);
  }
  for (auto it = m_methodFunctions.begin(); it != m_methodFunctions.end();)
    it = it->second && isCurrent(*it->second) ? std::next(it) : m_methodFunctions.erase(it);
  for (auto it = m_ownFunctions.begin(); it != m_ownFunctions.end();)
    it = it->second->file.empty() || isCurrent(*it->second) ? std::next(it) : m_ownFunctions.erase(it);
  for (const auto& known : m_structClasses)
    for (const auto& c : known.second)
      for (auto it = c->methods.begin(); it != c->methods.end();) {
        const UserFunction& f = *it->second.fn;
        const bool stays = isCurrent(f) && leadsTo(m_methods, c->name + "/" + it->first, f.file);
        it = stays ? std::next(it) : c->methods.erase(it);
      }
  // A classdef class keeps its methods, but one whose file is another one now, such as a new MEX file, is that one.
  for (const auto& known : m_classes) {
    ClassInfo& c = *known.second;
    for (auto& m : c.methods) {
      if (!m.second.fn || m.second.fn->file.empty() || m.second.fn->file == c.file) continue;
      const auto file = m_methods.find(c.name + "/" + m.first);
      if (file == m_methods.end() || file->second == m.second.fn->file || file->second == c.file) continue;
      if (auto f = methodFile(c, m.first)) m.second.fn = f;
    }
  }
}

template <typename Config>
bool Interpreter<Config>::statFile(const std::string& path, SourceFile& f) {
  std::error_code ec;
  f.time = host::fs::last_write_time(path, ec);
  if (ec) return false;
  f.size = host::fs::file_size(path, ec);
  // Some file systems count the time in steps of up to two seconds.
  f.recent = std::filesystem::file_time_type::clock::now() - f.time < std::chrono::seconds(2);
  return !ec;
}

template <typename Config>
bool Interpreter<Config>::readFile(const std::string& path, std::string& text) {
  host::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  text = ss.str();
  return true;
}

template <typename Config>
void Interpreter<Config>::dropChangedFiles() {
  std::set<std::string> files, folders;
  for (const auto& c : m_classes)
    if (!c.second->file.empty()) {
      files.insert(c.second->file);
      folders.insert("@" + c.first.substr(c.first.rfind('.') + 1));
    }
  const auto inUse = [&](const std::string& path) {
    std::filesystem::path dir = std::filesystem::path(path).parent_path();
    if (dir.filename() == "private") dir = dir.parent_path();
    return files.count(path) || folders.count(dir.filename().string());
  };
  for (auto it = m_fileCache.begin(); it != m_fileCache.end();) {
    SourceFile& known = it->second;
    SourceFile now;
    std::string text;
    const bool found = statFile(it->first, now);
    if ((found && !known.recent && now.time == known.time && now.size == known.size) || inUse(it->first)) {
      ++it;
    } else if (found && now.size == known.size && readFile(it->first, text) &&
               std::hash<std::string>()(text) == known.hash) {
      known.time = now.time;
      known.recent = now.recent;
      ++it;
    } else {
      it = m_fileCache.erase(it);
    }
  }
}

template <typename Config>
void Interpreter<Config>::clearClasses() {
  for (auto it = m_classes.begin(); it != m_classes.end();) {
    if (it->second->file.empty()) {
      ++it;
      continue;
    }
    m_oldClasses.push_back(it->second);
    it = m_classes.erase(it);
  }
  for (const auto& known : m_structClasses)
    m_oldClasses.insert(m_oldClasses.end(), known.second.begin(), known.second.end());
  m_structClasses.clear();
  // Constructors, and functions in the private folders of classes, are linked to their class.
  for (auto it = m_fromPath.begin(); it != m_fromPath.end();) {
    const auto u = m_userFunctions.find(*it);
    const bool linked = u != m_userFunctions.end() && u->second->cls;
    if (linked) m_userFunctions.erase(u);
    it = linked ? m_fromPath.erase(it) : std::next(it);
  }
  for (auto it = m_methodFunctions.begin(); it != m_methodFunctions.end();)
    it = it->second && it->second->cls ? m_methodFunctions.erase(it) : std::next(it);
  for (auto it = m_fileFunctions.begin(); it != m_fileFunctions.end();)
    it = it->second.fn && it->second.fn->cls ? m_fileFunctions.erase(it) : std::next(it);
  m_ownFunctions.clear();
  ++m_classClears;
  m_pathChanged = true;
  lookupChanged();
}

// The bit of a builtin class in m_methodNames, or 0 for the name of another class.
template <typename Config>
uint32_t Interpreter<Config>::builtinClassBit(const std::string& cls) {
  if (cls == "inline") return uint32_t(1) << int(ClassId::FunctionHandle);  // Array::className
  for (int k = 0; k < int(ClassId::Object); ++k)
    if (cls == Eigenkleid::className(ClassId(k))) return uint32_t(1) << k;
  return 0;
}

template <typename Config>
void Interpreter<Config>::indexFolder(const std::string& dir, const std::string& prefix) {
  namespace fs = host::fs;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    std::string file = it->path().filename().string();
    if (it->path().extension() == ".m") m_pathIndex.emplace(prefix + it->path().stem().string(), dir + "/" + file);
    if constexpr (internal::mexEnabled<Config>)
      if (it->path().extension() == mex::extension) {
        // A MEX file comes before the .m file of the same folder.
        std::string& known = m_pathIndex[prefix + it->path().stem().string()];
        if (known.empty() || std::filesystem::path(known).parent_path() == dir) known = dir + "/" + file;
      }
    if (file.size() < 2) continue;
    if (file[0] == '+') indexFolder(dir + "/" + file, prefix + file.substr(1) + ".");
    if (file[0] != '@') continue;
    std::string cls = prefix + file.substr(1);
    const uint32_t builtin = builtinClassBit(cls);
    std::error_code ec2;
    for (fs::directory_iterator m(it->path(), ec2); !ec2 && m != end; m.increment(ec2)) {
      if constexpr (internal::mexEnabled<Config>)
        if (m->path().extension() == mex::extension) {
          // Here too, a MEX file comes before the .m file of the same folder.
          const std::string method = m->path().stem().string();
          std::string& known = m_methods[cls + "/" + method];
          if (known.empty() || std::filesystem::path(known).parent_path() == m->path().parent_path())
            known = m->path().string();
          m_methodNames[method] |= builtin;
        }
      if (m->path().extension() == ".m") {
        std::string method = m->path().stem().string();
        m_methods.emplace(cls + "/" + method, m->path().string());
        m_methodNames[method] |= builtin;
        if (method == file.substr(1)) m_classFolders.emplace(cls, m->path().string());
      }
    }
  }
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::UserFunction> Interpreter<Config>::findMethod(const std::string& name,
                                                                                            const Values& args) {
  indexPath();
  ClassInfo* dominant = nullptr;
  bool objects = false;
  for (const Array& a : args)
    if (a.is(ClassId::Object)) {
      objects = true;
      if (ClassInfo* c = classOf(a))
        if (!dominant || dominates(*c, *dominant)) dominant = c;
    }
  if (dominant && name != dominant->name) {
    const Method* m = methodOf(*dominant, name);
    for (size_t k = 0; !m && k < args.size(); ++k)
      if (ClassInfo* c = classOf(args[k])) m = name == c->name ? nullptr : methodOf(*c, name);
    if (m && !m->isStatic) {
      // The private methods of a class of the library do not hide the functions of a program.
      if (isLibraryClass(*m->fn->cls) && !hasAccess(m->access, m->fn->cls)) return nullptr;
      requireBody(*m, name);
      checkAccess(m->access, m->fn->cls, "method", name);
      return m->fn;
    }
  }
  if (m_methods.empty()) return nullptr;
  const auto known = m_methodNames.find(name);
  // Most methods are for classes of the program. Without such a value the search ends here.
  if (known == m_methodNames.end() || (!objects && !known->second)) return nullptr;
  const auto fromFolder = [&](const Array& a) -> std::shared_ptr<UserFunction> {
    auto m = m_methods.find(a.className() + "/" + name);
    if (m == m_methods.end()) return nullptr;
    std::shared_ptr<UserFunction>& f = m_methodFunctions[m->second];
    Resolved r;
    if (!f) f = functionFromFile(m->second, name, r);
    return f;
  };
  for (const Array& a : args) {
    if (!a.is(ClassId::Object) || classOf(a)) continue;
    if (auto f = fromFolder(a)) return f;
  }
  if (objects || args.empty()) return nullptr;
  // Of values of builtin classes only the strongest class decides, and of equal ones the first; the order is that of
  // GNU Octave.
  const auto rank = [](const Array& a) {
    switch (a.classId()) {
      case ClassId::Logical:
        return 0;
      case ClassId::Double:
      case ClassId::Char:
        return 1;
      case ClassId::Single:
        return 2;
      case ClassId::Cell:
      case ClassId::Struct:
      case ClassId::String:
        return 4;
      case ClassId::FunctionHandle:
        return 5;
      default:
        return 3;  // integers
    }
  };
  const Array* strongest = &args[0];
  for (const Array& a : args)
    if (rank(a) > rank(*strongest)) strongest = &a;
  if (!(known->second >> int(strongest->classId()) & 1)) return nullptr;
  return fromFolder(*strongest);
}

template <typename Config>
std::shared_ptr<typename Interpreter<Config>::UserFunction> Interpreter<Config>::functionFromFile(
    const std::string& path, const std::string& name, Resolved& r) {
  std::shared_ptr<const syntax::Program> prog;
  auto c = m_fileCache.find(path);
  if (c != m_fileCache.end()) {
    prog = c->second.program;
  } else {
    SourceFile file;
    std::string text;
    if (!statFile(path, file) || !readFile(path, text)) return nullptr;
    file.size = text.size();
    file.hash = std::hash<std::string>()(text);
    if constexpr (internal::mexEnabled<Config>)
      if (std::filesystem::path(path).extension() == mex::extension) {
        // A method that calls the MEX file
        std::string quoted;
        for (const char ch : path) quoted += ch == '\'' ? "''" : std::string(1, ch);
        text = "function varargout = " + name + "(varargin)\nvarargout = el_mexmethod('" + quoted +
               "', nargout, varargin{:});\nend\n";
      }
    syntax::ParseOptions opt;
    opt.features = featuresOf<Config>();
    opt.lex.commandSyntax = syntax::CommandSyntax::Auto;
    try {
      prog = std::make_shared<const syntax::Program>(syntax::Parser(opt).parseProgram(text));
    } catch (const Error& e) {
      throw Error(path + ": " + e.message(), e.loc(), e.identifier());
    }
    file.program = prog;
    m_fileCache[path] = std::move(file);
  }
  if (!prog->classes.empty()) {
    r.kind = Resolved::Class;
    r.cls = defineClass(prog, *prog->classes[0], name, path);
    return nullptr;
  }
  FileFunction& known = m_fileFunctions[path];
  if (known.fn && known.fn->owner == prog) return known.fn;
  if (prog->functions.empty() || !prog->body.empty()) {
    r.kind = Resolved::Script;
    r.script = prog;
    r.user = m_scriptScopes[path];
    if (r.user && r.user->owner == prog) return nullptr;
    if (prog->functions.empty()) {  // the scope tells the folder, for functions and scripts in a private folder
      r.user = std::make_shared<UserFunction>();
      r.user->owner = prog;
      r.user->file = path;
      m_scriptScopes[path] = r.user;
      return nullptr;
    }
  }
  checkFunctionNames(prog->functions, {});
  std::vector<const syntax::FunctionDef*> all;
  for (const auto& f : prog->functions) collectFunctions(f.get(), all);
  std::vector<std::shared_ptr<UserFunction>> made;
  std::unordered_map<std::string, std::shared_ptr<UserFunction>> top;
  for (const syntax::FunctionDef* f : all) {
    auto u = std::make_shared<UserFunction>();
    m_linkedFunctions.add(u);
    u->def = f;
    u->owner = prog;
    u->file = path;
    made.push_back(u);
    if (std::any_of(prog->functions.begin(), prog->functions.end(), [&](const auto& g) { return g.get() == f; }))
      top.emplace(made.size() == 1 && r.kind != Resolved::Script ? name : f->name, u);
  }
  if (r.kind == Resolved::Script) {
    // The functions in a script file are local to the script.
    for (const auto& u : made) u->locals = top;
    linkNested(made);
    r.user = std::make_shared<UserFunction>();
    r.user->owner = prog;
    r.user->file = path;
    r.user->locals = top;
    m_scriptScopes[path] = r.user;
    return nullptr;
  }
  // A method in an @class folder calls other functions of its own name through dispatch, not as a local function.
  const bool method = std::filesystem::path(path).parent_path().filename().string().substr(0, 1) == "@";
  for (const auto& u : made) {
    u->locals = top;
    if (method || u == made[0]) u->locals.erase(name);
  }
  linkNested(made);
  // A constructor that is loaded again belongs to the class that it made.
  const auto structs = m_structClasses.find(name);
  if (structs != m_structClasses.end() && structs->second.back()->file == path)
    for (const auto& u : made) u->cls = structs->second.back().get();
  known = {name, made[0]};
  return made[0];
}

template <typename Config>
bool Interpreter<Config>::loadFunction(const std::string& path, const std::string& name, Resolved& r) {
  if (asMex(path, r)) return true;
  std::shared_ptr<UserFunction> f = functionFromFile(path, name, r);
  if (r.kind == Resolved::Script || r.kind == Resolved::Class) return true;
  if (!f) return false;
  m_userFunctions[name] = f;
  m_fromPath.insert(name);
  lookupChanged();
  r.kind = Resolved::User;
  r.user = f;
  return true;
}

template <typename Config>
bool Interpreter<Config>::callArrayObject(const std::string& name, Values& args, int nargout, SourceLoc loc,
                                          Values& out) {
  const auto library = [this](const std::string& n, Values v, int want) { return callLibrary(n, v, want); };
  for (const Array& a : args) {
    if (!internal::arrayObject(a)) continue;
    const ObjectPtr self = a.object();  // the arguments can change
    if (!atLoc(loc, [&] { return self->call(name, args, nargout, library, out); })) continue;
    if (out.size() > size_t(std::max(nargout, 1))) out.resize(size_t(std::max(nargout, 1)));
    return true;
  }
  return false;
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::callFunction(const std::string& name, Values& args,
                                                                       int nargout, SourceLoc loc, SearchFrom from) {
  // The value on the right of an assignment does not select the subsasgn method.
  const bool byFirst = name == "subsasgn" && args.size() > 1;
  // A function of the own file comes first. Most calls have no method, so they need no search in the file here.
  const bool own = from == SearchFrom::File &&
                   std::any_of(args.begin(), args.end(), [](const Array& a) { return a.is(ClassId::Object); }) &&
                   inOwnFile(name);
  std::shared_ptr<UserFunction> method;
  if (from != SearchFrom::Functions && !own)
    method = byFirst ? findMethod(name, Values{args[0]}) : findMethod(name, args);
  if (method && !(from == SearchFrom::File && inOwnFile(name))) {
    if (name != "delete") return callUser(*method, args, nargout);
    Array self = args[0];
    Values out = callUser(*method, args, nargout);
    if (auto* o = objectOf(self)) o->deleted = o->cls->handle;
    return out;
  }
  if constexpr (Config::classdef)
    if (args.size() == 2 && (classOf(args[0]) || classOf(args[1]))) {
      static const std::map<std::string, Op> compare = {{"eq", Op::Eq}, {"ne", Op::Ne}, {"lt", Op::Lt},
                                                        {"le", Op::Le}, {"gt", Op::Gt}, {"ge", Op::Ge}};
      const auto op = compare.find(name);
      if (Array r; op != compare.end() && compareObjects(op->second, args[0], args[1], r)) return {r};
    }
  const bool objects = std::any_of(args.begin(), args.end(), [](const Array& a) { return a.is(ClassId::Object); });
  if constexpr (Config::classdef)
    if (Values out; objects && enumCall(name, args, nargout, loc, out)) return out;
  const Callee* known = knownCallee(name);
  Resolved r;
  if (!known) {
    r = resolve(name);
    known = knownCallee(name);
  }
  bool sparseAware = false;
  if (known) {  // the table can change during the call
    r.kind = known->kind;
    r.user = known->user;
    r.builtin = known->builtin;
    sparseAware = known->sparseAware;
  } else {
    sparseAware = m_sparseAware.count(name) > 0;
  }
  // The functions of a class of the library come before a file on the path with the same name, but after a local,
  // nested or private function of the file that calls.
  const bool fromPath = r.kind == Resolved::User && !r.user->library && m_fromPath.count(name) &&
                        m_userFunctions.at(name) == r.user && isLibraryFunction(name);
  if (objects && (r.kind == Resolved::Builtin || (r.kind == Resolved::User && r.user->library) || fromPath))
    if (Values out; callArrayObject(name, args, nargout, loc, out)) return out;
  if constexpr (Config::gpu)
    if (r.kind == Resolved::Builtin || (r.kind == Resolved::User && r.user->library)) {
      if (Gpu::takesDevice(name, args)) return onGpu(callFunction(name, args, nargout, loc));
      if (Gpu::any(args)) {
        const auto kind = Gpu::kindOf(name);
        Values out;
        if (kind != Gpu::Kind::Raw) {
          if (atLoc(loc, [&] { return Gpu::call(name, args, nargout, out); })) return out;
          for (Array& a : args) a = hostValue(a);
          out = callFunction(name, args, nargout, loc);
          return kind == Gpu::Kind::Map ? onGpu(std::move(out)) : out;
        }
      }
    }
  switch (r.kind) {
    case Resolved::User:
      return callUser(*r.user, args, nargout);
    case Resolved::Builtin:
      // feval passes its other arguments on, so that inputname sees them.
      m_builtinArgs = {m_argExprs, m_argSkip, args.size(), m_argUneven};
      if (name == "feval" && m_argExprs && m_argExprs->size() == args.size() && !m_argSkip)
        m_argSkip = 1;
      else
        m_argExprs = nullptr, m_argSkip = 0;
      m_argSelf = nullptr;
      if constexpr (Config::classdef)
        if (objects) {
          static const std::set<std::string> printf = {"sprintf", "fprintf", "error", "warning"};
          if (printf.count(name)) textArguments(args);
          const Array first = args.empty() ? Array() : args[0];
          for (Array& a : args)
            if (ClassInfo* c = classOf(a))
              if (c->hasBase && !(c->wraps ? wrapperBuiltins() : objectBuiltins()).count(name)) a = baseValue(a);
          // Functions that only reorder the elements give an object again.
          static const std::set<std::string> reorder = {"reshape", "permute", "transpose", "ctranspose", "sort"};
          if (wraps(first) && classOf(first)->props.empty() && reorder.count(name)) {
            Values out = atLoc(loc, [&] { return (*r.builtin)(*this, args, nargout); });
            if (out.size() > size_t(std::max(nargout, 1))) out.resize(size_t(std::max(nargout, 1)));
            if (!out.empty()) out[0] = withBase(first, out[0], "this function");
            return out;
          }
        }
      if constexpr (Config::sparse) {
        if (!sparseAware && std::any_of(args.begin(), args.end(), [](const Array& x) { return x.isSparse(); })) {
          Values full;
          for (const Array& x : args) full.push_back(x.full());
          return atLoc(loc, [&] { return (*r.builtin)(*this, full, nargout); });
        }
      }
      return atLoc(loc, [&] {
        Values out = (*r.builtin)(*this, args, nargout);
        if (out.size() > size_t(std::max(nargout, 1))) out.resize(size_t(std::max(nargout, 1)));
        return out;
      });
    case Resolved::Script: {
      if (!args.empty())
        internal::raise("Attempt to execute SCRIPT " + name + " as a function", "Eigenkleid:scriptNotAFunction");
      checkStaticWorkspace(r.script->body);
      const NameRule rule(*this);
      ProgramGuard g(*this, r.script);
      // A script uses the workspace of its caller, but does not see the local functions there.
      struct Scope {
        std::shared_ptr<Frame> f;
        UserFunction* old;
        ~Scope() {
          f->scope = old;
          f->line = f->scripts.back().from;
          f->scripts.pop_back();
        }
      } scope{m_frames.back(), frame().scope};
      frame().scripts.push_back({name, r.user->file, frame().line});
      frame().scope = r.user.get();
      try {
        execBlock(r.script->body);
      } catch (...) {
        if (m_errorStack.empty()) m_errorStack = callStack();
        throw;
      }
      return {};
    }
    case Resolved::Mex:
      if constexpr (internal::mexEnabled<Config>) {
        internal::MexHost<Config> host(*this);
        return atLoc(loc, [&]() -> Values {
          if constexpr (host::mexFiles)
            return mex::call(r.file, host, args, nargout);
          else
            internal::raise("The host does not let a program load a MEX file", "Eigenkleid:host:refused");
        });
      }
      break;
    case Resolved::Class:
      return atLoc(loc, [&] { return construct(*r.cls, args, nargout); });
    default:
      break;
  }
  if (const UserFunction* fn = frame().fn) {
    const auto& p = fn->def->params;
    if (std::find(p.begin(), p.end(), name) - p.begin() >= frame().nargin && std::count(p.begin(), p.end(), name))
      internal::raise("Not enough input arguments: '" + name + "' has no value", "Eigenkleid:minrhs");
  }
  if constexpr (Config::classdef)  // a handle @cls.empty
    if (name.size() > 6 && name.compare(name.size() - 6, 6, ".empty") == 0)
      if (const auto c = classByName(name.substr(0, name.size() - 6))) return {emptyObject(*c, args)};
  internal::raise("Undefined function or variable '" + name + "'", "Eigenkleid:UndefinedFunction");
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::callUser(UserFunction& uf, Values& args, int nargout,
                                                                   std::shared_ptr<Frame> outer, Array* self) {
  const std::shared_ptr<UserFunction> running = uf.shared_from_this();  // it can clear itself
  const syntax::FunctionDef& d = *uf.def;
  const int fewest = std::exchange(m_fewest, -1);
  internal::CallProfile::Call call;
  if (m_profiling) call.begin(m_profile, d.name);
  bool varargin = !d.params.empty() && d.params.back() == "varargin";
  bool varargout = !d.outputs.empty() && d.outputs.back() == "varargout";
  size_t np = d.params.size() - (varargin ? 1 : 0);
  size_t no = d.outputs.size() - (varargout ? 1 : 0);
  if (args.size() > np && !varargin) internal::raise("Too many input arguments", "Eigenkleid:TooManyInputs");
  if (size_t(nargout) > no && !varargout) internal::raise("Too many output arguments", "Eigenkleid:TooManyOutputs");
  auto f = std::make_shared<Frame>();
  f->fn = f->scope = &uf;
  f->outer = outer ? std::move(outer) : outerFrame(uf);
  std::swap(f->argExprs, m_argExprs);
  std::swap(f->argSkip, m_argSkip);
  f->argUneven = m_argUneven;
  std::swap(f->argSelf, m_argSelf);
  f->nargin = int(args.size());
  f->nargout = nargout;
  for (size_t k = 0; k < np && k < args.size(); ++k)
    if (d.params[k] != "~") f->vars[d.params[k]] = std::move(args[k]);
  if (varargin) {
    std::vector<Array> rest;
    for (size_t k = np; k < args.size(); ++k) rest.push_back(std::move(args[k]));
    f->vars["varargin"] = Array::cellRow(std::move(rest));
  }
  if (self) f->vars[d.outputs[0]] = std::move(*self);
  Values out;
  {
    const struct Release {
      Interpreter& in;
      std::shared_ptr<Frame> f;
      ~Release() {
        if (f.use_count() > 1) in.releaseWorkspace(f);
      }
    } release{*this, f};
    FrameGuard g(*this, std::move(f));
    ProgramGuard pg(*this, std::static_pointer_cast<const syntax::Program>(uf.owner));
    try {
      applyArgumentDefaults(d);
      execBlock(d.body);
      collectOutputs(d, nargout, no, varargout, fewest, out);
    } catch (...) {
      if (m_errorStack.empty()) m_errorStack = callStack();
      throw;
    }
  }
  runCleanups();
  checkExit();
  return out;
}

template <typename Config>
void Interpreter<Config>::collectOutputs(const syntax::FunctionDef& d, int nargout, size_t no, bool varargout,
                                         int fewest, Values& out) {
  size_t want = std::max<size_t>(size_t(nargout), 1);
  for (size_t k = 0; k < no && out.size() < want; ++k) {
    Array* v = findVar(d.outputs[k]);
    if (!v) {
      if (k < size_t(nargout))
        internal::raise("Output argument \"" + d.outputs[k] +
                            "\" (and possibly others) not assigned a value in the "
                            "execution with \"" +
                            d.name + "\" function",
                        "Eigenkleid:unassignedOutputs");
      break;
    }
    out.push_back(*v);
  }
  if (varargout && out.size() < want) {
    Array* v = findVar("varargout");
    if (v && v->is(ClassId::Cell))
      for (const Array& x : v->data<Array>()) {
        if (out.size() >= want) break;
        out.push_back(x);
      }
    if (out.size() < size_t(nargout) && (fewest < 0 || int(out.size()) < fewest))
      internal::raise("Insufficient number of outputs from \"" + d.name + "\"", "Eigenkleid:unassignedOutputs");
  }
}

template <typename Config>
void Interpreter<Config>::applyArgumentDefaults(const syntax::FunctionDef& d) {
  for (const auto& block : d.arguments) {
    bool output = false;
    for (const auto& at : block.attrs) output = output || at.name == "Output";
    if (output) continue;
    for (const auto& decl : block.decls) {
      if (decl.name.find('.') != std::string::npos) continue;
      Array* v = findVar(decl.name);
      if (!v && decl.defaultValue) {
        varRef(decl.name) = evalExpr(decl.defaultValue.get());
        v = findVar(decl.name);
      }
      if (!v) continue;
      atLoc(decl.loc, [&] { validateArgument(decl, *v); });
    }
  }
}

template <typename Config>
void Interpreter<Config>::validateArgument(const syntax::Declaration& decl, Array& v) {
  auto fail = [&](const std::string& why, const char* id) {
    internal::raise("Invalid argument '" + decl.name + "'. " + why, id);
  };
  if (!decl.className.empty()) {
    bool ok = false;
    try {
      ok = convertTo(decl.className, v, decl.loc);
    } catch (const Error& e) {
      fail("Value must be convertible to " + decl.className + ": " + e.message(),
           "Eigenkleid:validation:UnableToConvert");
    }
    if (!ok) fail("Value must be of class " + decl.className + ".", "Eigenkleid:validation:UnableToConvert");
  }
  if (decl.hasDims) {
    Dims want;
    for (const auto& e : decl.dims)
      want.push_back(e->kind == EK::Colon ? -1 : Eigen::Index(evalExpr(e.get()).scalarDouble()));
    // A scalar fills the size, with 1 for each free dimension; a vector takes the direction of a declared vector, and
    // [] is empty in the free dimensions.
    Dims exact = want;
    int open = 0;
    for (Eigen::Index& w : exact)
      if (w < 0) {
        w = 1;
        ++open;
      }
    if (v.numel() == 1 && !classOf(v)) {
      if (exact.size() == 1) exact.push_back(1);
      if (exact != v.dims()) {
        Values r{v};
        for (Eigen::Index w : exact) r.push_back(Array::scalar(double(w)));
        v = callFunction("repmat", r, 1, decl.loc)[0];
      }
    } else if (want.size() > 1 && v.numel() > 1 &&
               std::count(v.dims().begin(), v.dims().end(), 1) + 1 == std::ptrdiff_t(v.dims().size())) {
      const auto one = std::count(want.begin(), want.end(), 1);
      if (one + 1 == std::ptrdiff_t(want.size())) {
        for (size_t k = 0; k < want.size(); ++k)
          if (want[k] != 1 && (want[k] < 0 || want[k] == v.numel())) {
            Dims d(want.size(), 1);
            d[k] = v.numel();
            v.reshape(internal::normalized(d));
          }
      }
    } else if (v.numel() == 0 && open > 0 && v.dims() == Dims{0, 0}) {
      for (size_t k = 0; k < want.size(); ++k) exact[k] = want[k] < 0 ? 0 : want[k];
      if (want.size() > 1) v.reshape(internal::normalized(exact));
    }
    bool ok = v.dims().size() <= std::max<size_t>(want.size(), 2);
    for (size_t k = 0; ok && k < want.size(); ++k) ok = want[k] < 0 || v.dim(k) == want[k];
    for (size_t k = want.size(); ok && k < v.dims().size(); ++k) ok = v.dim(k) == 1;
    if (!ok) fail("Value must have the size given in the arguments block.", "Eigenkleid:validation:IncompatibleSize");
  }
  for (const auto& val : decl.validators) {
    Values args;
    // A name, also in a package, is a function of the value; else the expression is a call.
    std::string dotted;
    const Expr* e = val.get();
    while (e->kind == EK::Index && static_cast<const syntax::IndexExpr*>(e)->type == syntax::IndexType::Field) {
      dotted = "." + static_cast<const syntax::IndexExpr*>(e)->field + dotted;
      e = static_cast<const syntax::IndexExpr*>(e)->base.get();
    }
    if (e->kind == EK::Ident && !dotted.empty()) {
      args.push_back(v);
      callFunction(static_cast<const syntax::IdentExpr*>(e)->name + dotted, args, 0, val->loc);
    } else if (val->kind == EK::Ident) {
      args.push_back(v);
      callFunction(static_cast<const syntax::IdentExpr*>(val.get())->name, args, 0, val->loc);
    } else {
      Values out;
      evalMulti(val.get(), out, 0);
    }
  }
}

template <typename Config>
typename Interpreter<Config>::Values Interpreter<Config>::callHandle(const HandlePtr& h, Values& args, int nargout) {
  m_signal->checkInterrupt();
  const NameRule rule(*this, h->library);
  if (!h->anon) {
    if (!h->file.empty() && !onPath(h->name, h->file) &&
        (!m_userFunctions.count(h->name) || m_fromPath.count(h->name))) {
      // The search path has another file now, or none.
      Resolved r;
      if (auto f = functionFromFile(h->file, h->name, r)) return callUser(*f, args, nargout);
    }
    struct ScopeGuard {
      Frame& f;
      UserFunction* old;
      ~ScopeGuard() { f.scope = old; }
    } g{frame(), frame().scope};
    // The name means what it meant to the maker of the handle, and not what it means to the function that calls it. As
    // in GNU Octave, only the private methods of a class of a program that calls the handle come first.
    bool ofLibrary = false, ofProgram = false;
    if (!h->library)
      for (const Array& a : args)
        if (a.is(ClassId::Object))
          if (const ClassInfo* c = classOf(a)) (isLibraryClass(*c) ? ofLibrary : ofProgram) = true;
    bool searchMethods = true;
    if (h->scope) {
      frame().scope = static_cast<UserFunction*>(h->scope.get());
    } else if (!h->library && frame().scope) {
      if (ofProgram && h->name != "delete" && h->name != "subsasgn") {
        if (const auto method = findMethod(h->name, args)) return callUser(*method, args, nargout);
        searchMethods = false;
      }
      if (!ofProgram || !searchMethods) frame().scope = nullptr;
    }
    if (h->outer)
      return callUser(*frame().scope->locals.at(h->name), args, nargout, std::static_pointer_cast<Frame>(h->outer));
    // A function of the program comes before a method that a class of the library happens to have, such as stop.
    if (ofLibrary && !ofProgram)
      if (const Resolved r = resolve(h->name); r.kind == Resolved::User && !r.user->library)
        return callUser(*r.user, args, nargout);
    if constexpr (Config::classdef) {
      // @x.method with an object x that got its value after the handle was made, as in GNU Octave.
      const size_t dot = h->name.find('.');
      Array* x = dot == std::string::npos ? nullptr : findVar(h->name.substr(0, dot));
      if (x && classOf(*x) && resolve(h->name).kind == Resolved::None) {
        const std::string method = h->name.substr(dot + 1);
        if (const Method* m = methodOf(*classOf(*x), method)) {
          if (!m->isStatic) {
            args.insert(args.begin(), Array(*x));
            return callFunction(method, args, nargout, SourceLoc());
          }
          requireBody(*m, method);
          checkAccess(m->access, m->fn->cls, "method", method);
          return callUser(*m->fn, args, nargout);
        }
      }
    }
    return callFunction(h->name, args, nargout, SourceLoc(), searchMethods ? SearchFrom::File : SearchFrom::Functions);
  }
  const syntax::AnonFnExpr* a = h->anon;
  internal::CallProfile::Call call;
  if (m_profiling) {
    std::string n = h->text;
    n.erase(std::remove(n.begin(), n.end(), ' '), n.end());
    call.begin(m_profile, n);
  }
  if (args.size() > a->params.size()) {
    bool varargin = !a->params.empty() && a->params.back() == "varargin";
    if (!varargin) internal::raise("Too many input arguments", "Eigenkleid:TooManyInputs");
  }
  auto f = std::make_shared<Frame>();
  for (const auto& c : h->captured) f->vars[c.first] = c.second;
  for (size_t k = 0; k < a->params.size(); ++k) {
    if (a->params[k] == "varargin" && k + 1 == a->params.size()) {
      std::vector<Array> rest;
      for (size_t j = k; j < args.size(); ++j) rest.push_back(args[j]);
      f->vars["varargin"] = Array::cellRow(std::move(rest));
    } else if (k < args.size() && a->params[k] != "~") {
      f->vars[a->params[k]] = args[k];
    }
  }
  f->nargin = int(args.size());
  f->nargout = nargout;
  f->scope = static_cast<UserFunction*>(h->scope.get());
  f->maker = std::static_pointer_cast<Frame>(h->outer);
  f->imports = h->imports;
  FrameGuard g(*this, std::move(f));
  ProgramGuard pg(*this, std::static_pointer_cast<const syntax::Program>(h->owner));
  Values out;
  evalMulti(a->body.get(), out, nargout);
  if (out.size() > size_t(std::max(nargout, 1))) out.resize(size_t(std::max(nargout, 1)));
  return out;
}

}  // namespace Eigenkleid

#endif  // Eigenkleid_InterpreterCall_H
