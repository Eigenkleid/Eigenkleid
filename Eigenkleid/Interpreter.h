// Eigenkleid: Interpreter<Config>, the program interpreter over dynamically typed Array values.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Interpreter_H
#define Eigenkleid_Interpreter_H

#include "AudioEngine.h"
#include "Network.h"
#include "Files.h"
#include "ProgramFolder.h"
#include "Release.h"
#include "StackRoom.h"
#include "ClassObject.h"
#include "Display.h"
#include "GpuArray.h"
#include "Indexing.h"
#include "Mex.h"
#include "SyntaxParser.h"
#include "Ui.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace Eigenkleid {

template <typename Config>
class Interpreter;
template <typename Config>
void registerLibrary(Interpreter<Config>& interp);
namespace internal {
template <typename Config>
struct Lib;
template <typename Config>
struct MexHost;
template <typename Config>
constexpr bool mexEnabled = mex::available && Config::mex && Config::files && Config::strings && Config::containers &&
                            Config::integers && Config::complex;

// A folder that the search path has at the start of the program: from the host program, or from the user's settings.
struct StartFolder {
  std::string dir;
  bool ofUser = false;
};

struct Diary {
  std::function<void(const std::string&)> writer;  // empty when the diary is off
  std::string name = "diary";
  void write(const std::string& s) {
    if (writer) writer(s);
  }
};

// The calls of functions as a tree, with their times.
class CallProfile {
 public:
  struct Node {
    size_t function = 0, parent = 0;
    double calls = 0, total = 0;
    std::vector<size_t> children;
  };
  std::vector<std::string> names;
  std::vector<Node> nodes{Node()};  // the first one stands for the program

  void clear() { *this = CallProfile(); }
  // Counts a call until it goes out of scope.
  struct Call {
    CallProfile* p = nullptr;
    size_t node = 0, version = 0;
    std::chrono::steady_clock::time_point start;
    Call() = default;
    Call(const Call&) = delete;
    Call& operator=(const Call&) = delete;
    ~Call() {
      if (!p || p->m_version != version) return;
      p->nodes[node].total += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
      p->m_now = p->nodes[node].parent;
    }
    void begin(CallProfile& profile, const std::string& name) {
      p = &profile;
      node = profile.enter(name);
      version = profile.m_version;
      start = std::chrono::steady_clock::now();
    }
  };

 private:
  std::unordered_map<std::string, size_t> m_index;
  size_t m_now = 0, m_version = nextVersion();
  static size_t nextVersion() {
    static std::atomic<size_t> count{0};
    return ++count;
  }
  size_t enter(const std::string& name) {
    const size_t f = m_index.emplace(name, names.size()).first->second;
    if (f == names.size()) names.push_back(name);
    for (const size_t c : nodes[m_now].children)
      if (nodes[c].function == f) {
        ++nodes[c].calls;
        return m_now = c;
      }
    Node n;
    n.function = f;
    n.parent = m_now;
    n.calls = 1;
    nodes.push_back(n);
    nodes[m_now].children.push_back(nodes.size() - 1);
    return m_now = nodes.size() - 1;
  }
};

// Files opened by fopen; identifiers 0, 1 and 2 are the standard streams.
struct FileTable {
  struct File {
    std::FILE* f = nullptr;
    std::string name, mode;
    bool bigEndian = false;
  };
  std::map<int, File> open;
  FileTable() = default;
  FileTable(const FileTable&) = delete;
  FileTable& operator=(const FileTable&) = delete;
  ~FileTable() { closeAll(); }
  void closeAll() {
    for (auto& kv : open) std::fclose(kv.second.f);
    open.clear();
  }
  int add(std::FILE* f, const std::string& name, const std::string& mode, bool bigEndian) {
    int id = 3;
    while (open.count(id)) ++id;
    open[id] = {f, name, mode, bigEndian};
    return id;
  }
};

// Tasks of destroyed onCleanup objects, run by the interpreter at the next safe point.
struct CleanupQueue {
  bool closed = false;
  std::vector<Array> tasks;
};
struct MetaObject;
// What a file has for one object: the properties with values that differ from the default ones, and those that do
// not; or the one value that the method saveobj gave.
// What a file has for one object: the properties with values that differ from the default ones, and those that do not;
// or the one value that the method saveobj gave.
struct SavedObject {
  bool whole = false;
  Array value;
  std::vector<std::pair<std::string, Array>> props, defaults;
};
// The methods that every handle class has.
inline const std::vector<std::string>& handleMethods() {
  static const std::vector<std::string> names = {"delete", "eq", "ge", "gt", "le", "lt", "ne"};
  return names;
}
// The value of an spmd variable after the spmd block.
struct CompositeObject : HandleObject {
  std::vector<Array> values;  // one for each worker
  std::vector<bool> has;      // whether the worker set the variable
  Dims size() const override { return {1, Eigen::Index(values.size())}; }
  std::string className() const override { return "Composite"; }
  Ptr ported(const std::function<Array(const Array&)>& f) const override {
    auto c = std::make_shared<CompositeObject>(*this);
    for (Array& v : c->values) v = f(v);
    return c;
  }
};
template <typename Config>
class WorkerPool;
template <typename Config>
struct WorkerContext;
template <typename Config>
struct WorkerSetup;
struct DataQueueState;
struct ClusterObject;
#ifdef EIGENKLEID_HOME_OF_OBJECTS
EIGENKLEID_HOME ClassObject::~ClassObject() {
  if (!wantsDelete || deleted) return;
  auto q = queue.lock();
  if (!q || q->closed) return;
  // The delete method runs at the next safe point, on a new object with the same values.
  auto o = std::make_shared<ClassObject>();
  o->cls = cls;
  o->values = std::move(values);
  q->tasks.push_back(Array::object(o));
}
#endif

struct CleanupObject : HandleObject {
  Array task;
  std::weak_ptr<CleanupQueue> queue;
  bool cancelled = false;
  ~CleanupObject() override {
    if (cancelled) return;
    if (auto q = queue.lock())
      if (!q->closed) q->tasks.push_back(std::move(task));
  }
  std::string className() const override { return "onCleanup"; }
  std::vector<std::string> properties() const override { return {"task"}; }
  bool property(const std::string& name, Array& out) const override {
    if (name != "task") return false;
    out = task;
    return true;
  }
};

// The function name of a binary operator.
inline const char* opFunctionName(syntax::Op op) {
  using syntax::Op;
  switch (op) {
    case Op::Add:
      return "plus";
    case Op::Sub:
      return "minus";
    case Op::Mul:
      return "mtimes";
    case Op::EMul:
      return "times";
    case Op::Div:
      return "mrdivide";
    case Op::EDiv:
      return "rdivide";
    case Op::LDiv:
      return "mldivide";
    case Op::ELDiv:
      return "ldivide";
    case Op::Pow:
      return "mpower";
    case Op::EPow:
      return "power";
    case Op::Eq:
      return "eq";
    case Op::Ne:
      return "ne";
    case Op::Lt:
      return "lt";
    case Op::Le:
      return "le";
    case Op::Gt:
      return "gt";
    case Op::Ge:
      return "ge";
    case Op::And:
      return "and";
    case Op::Or:
      return "or";
    default:
      return "";
  }
}
}  // namespace internal

template <typename Config = DefaultConfig>
class Interpreter {
  static_assert(Config::indexBase == 0 || Config::indexBase == 1, "Config::indexBase must be 0 or 1");

 public:
  using Values = std::vector<Array>;
  using Builtin = std::function<Values(Interpreter&, Values& args, int nargout)>;
  using Output = std::function<void(const std::string& text, bool error)>;
  using O = internal::Ops<Config>;
  using I = internal::Indexing<Config>;

  Interpreter() {
    m_format.indexBase = Config::indexBase;
    m_frames.push_back(std::make_shared<Frame>());
    m_output = [](const std::string& s, bool err) { (err ? std::cerr : std::cout) << s << std::flush; };
    if constexpr (Config::audio) m_audio = std::make_unique<audio::Engine>(m_signal);
    if constexpr (Config::files) internal::Toolbox::setLister(&Interpreter::listLibrary);
    registerLibrary(*this);
    m_ready = true;
  }
  ~Interpreter() {
    if (m_audio) m_audio->close();
    if constexpr (Config::parallel) closePool();
    m_cleanups->closed = true;
    m_uiQueue->close();
    unlink();
  }
  Interpreter(const Interpreter&) = delete;
  Interpreter& operator=(const Interpreter&) = delete;

  // Runs statements in the current workspace and returns the value of the last expression or assignment.
  // exit and quit end it with an ExitRequest: the workspace and the global and persistent variables are cleared then,
  // and their onCleanup tasks and delete methods have run. Other functions, such as call, only pass the request on.
  Array eval(const std::string& code);

  // ---- workspace ----
  bool hasVar(const std::string& name) const { return const_cast<Interpreter*>(this)->findVar(name) != nullptr; }
  Array& var(const std::string& name) { return varRef(name); }
  void setVar(const std::string& name, Array v) { varRef(name) = std::move(v); }
  void clearVar(const std::string& name) {
    const auto v = frame().vars.find(name);
    if (v != frame().vars.end()) dropVar(frame().vars.extract(v));
    frame().links.erase(name);
    runCleanups();
  }
  std::vector<std::string> globalNames() const;
  // Whether the name is a global variable in the current workspace.
  bool isGlobal(const std::string& name) const {
    const auto link = frame().links.find(name), end = frame().links.end();
    const auto g = m_globals.find(name);
    return link != end && g != m_globals.end() && link->second == &g->second;
  }
  // Removes a global variable from all workspaces.
  void clearGlobal(const std::string& name);
  // A global variable, or null when there is none and make is false.
  Array* globalVar(const std::string& name, bool make) {
    auto g = m_globals.find(name);
    if (g == m_globals.end() && make) g = m_globals.emplace(name, Array()).first;
    return g == m_globals.end() ? nullptr : &g->second;
  }
  void clearVars() {
    while (!frame().vars.empty()) dropVar(frame().vars.extract(frame().vars.begin()));
    frame().links.clear();
    runCleanups();
  }

  // An onCleanup object: task runs when the last copy of the object is destroyed.
  Array makeCleanup(const Array& task);
  // Runs the tasks of destroyed onCleanup objects; an error in a task is printed as a warning.
  // A task that calls exit does not stop the others; checkExit ends the run after them.
  void runCleanups();
  void checkExit() {
    if (m_exit && !m_runningCleanups) throw *m_exit;
  }
  std::vector<std::string> builtinNames() const;
  std::vector<std::string> varNames() const;

  // ---- functions ----
  // A builtin function; one that is not sparseAware gets sparse arguments as full arrays.
  void addFunction(const std::string& name, Builtin fn, bool sparseAware = false);
  // A function of the host program that must run on the thread of this interpreter, for example because it uses the
  // user interface of the host: the workers of a parallel pool give the error Eigenkleid:parallel:clientOnly instead.
  void setClientOnly(const std::string& name) {
    m_clientOnly.insert(name);
    ++m_hostVersion;
  }
  // How long, in seconds, parfor and spmd wait for one call of a function of the host program on a worker. After that
  // they give the error Eigenkleid:parallel:hostFunction, and the worker goes on alone until the call returns. Usually
  // there is no limit.
  void setHostFunctionLimit(double seconds) {
    m_hostLimit = seconds;
    ++m_hostVersion;
  }
  // The builtin function name, or nullptr.
  const Builtin* findBuiltin(const std::string& name) const {
    auto b = m_builtins.find(name);
    return b == m_builtins.end() ? nullptr : &b->second;
  }
  bool isSparseAware(const std::string& name) const { return m_sparseAware.count(name) > 0; }
  void setSparseAware(const std::string& name) {
    if (m_builtins.count(name)) m_sparseAware.insert(name);
    lookupChanged();
  }
  // The import list of the function that runs: package.name, or package.* for all names of a package or class.
  void import(const std::string& name);
  const std::vector<std::string>& imports() const { return m_frames.back()->imports; }
  void clearImports() { m_frames.back()->imports.clear(); }
  bool hasFunction(const std::string& name) { return resolve(name).kind != Resolved::None; }
  bool hasClass(const std::string& name) { return classByName(name) != nullptr; }
  // Whether the library has the class name, with a function of this name, for objects such as tables and times.
  bool hasObjectClass(const std::string& name) {
    ClassId c;
    return isBuiltinObjectClass(name) && !internal::Lib<Config>::classFromName(name, c) && findBuiltin(name);
  }
  bool isMex(const std::string& name) { return resolve(name).kind == Resolved::Mex; }
  bool isBuiltin(const std::string& name) { return resolve(name).kind == Resolved::Builtin; }
  // The first file, by class name, of a method in an @class folder, or "" when there is none.
  std::string methodFileOf(const std::string& name) {
    indexPath();
    std::pair<std::string, std::string> first;
    for (const auto& m : m_methods)
      if (m.first.size() > name.size() &&
          m.first.compare(m.first.size() - name.size() - 1, std::string::npos, "/" + name) == 0)
        if (first.first.empty() || m.first < first.first) first = m;
    return first.second;
  }
  // Whether the running function is one of the library that is written in the math language.
  bool calledFromLibrary() const { return usesLibraryNames(); }
  // Whether a function or class comes with the interpreter and is written in the math language.
  bool isLibrary(const std::string& name) {
    const Resolved r = resolve(name);
    return (r.kind == Resolved::User && r.user->library) ||
           (r.kind == Resolved::Class && scriptIndex().classes.count(name));
  }
  // The same for functions, also when a file on the search path has the name.
  bool isLibraryFunction(const std::string& name) {
    return m_builtins.count(name) || scriptIndex().functions.count(name);
  }
  // The names of the functions of the library that are written in the math language, without parsing them.
  std::unordered_set<std::string> scriptFunctionNames() {
    std::unordered_set<std::string> names;
    for (const auto& f : scriptIndex().functions) names.insert(f.first);
    return names;
  }
  // The names of the functions of the library and of the files on the search path, with their packages.
  std::vector<std::string> functionNames();
  // The same names, after parsing.
  std::unordered_set<std::string> parsedScriptFunctions() {
    loadScriptFunctions();
    std::unordered_set<std::string> names;
    for (const auto& f : m_scriptFunctions) names.insert(f.first);
    return names;
  }
  void removeFunction(const std::string& name) {
    m_builtins.erase(name);
    m_sparseAware.erase(name);
    m_userFunctions.erase(name);
    lookupChanged();
  }
  // True when the search path gives this file for the function name.
  bool onPath(const std::string& name, const std::string& file) {
    indexPath();
    auto k = m_pathIndex.find(name);
    return k != m_pathIndex.end() && k->second == file;
  }
  // Empties the persistent variables of a function, or of all functions; running functions keep theirs.
  void clearFunctions(const std::string& name = std::string());
  // Directories searched for name.m when a function is not defined.
  // The virtual toolbox folder has only functions of the library, so it does not go into the path.
  void addPath(const std::string& dir, bool front = false) {
    if constexpr (Config::files)
      if (internal::Toolbox::holds(dir)) return;
    removePath(dir);
    m_path.insert(front ? m_path.begin() : m_path.end(), dir);
    m_pathChanged = true;
  }
  void removePath(const std::string& dir) {
    m_path.erase(std::remove(m_path.begin(), m_path.end(), dir), m_path.end());
    m_pathChanged = true;
  }
  const std::vector<std::string>& path() const { return m_path; }
  // Adds a folder at the end of the search path that belongs to the start of the program. restoreDefaultPath keeps the
  // folders of the host program, for example those of its command line, but not those of the user's settings.
  void addStartPath(const std::string& dir, bool ofUser = false) {
    addPath(dir);
    m_startPath.erase(std::remove_if(m_startPath.begin(), m_startPath.end(),
                                     [&](const internal::StartFolder& f) { return f.dir == dir; }),
                      m_startPath.end());
    m_startPath.push_back({dir, ofUser});
  }
  // The folders at the start of the program, with or without those of the user.
  std::vector<std::string> startPath(bool withUser) const {
    std::vector<std::string> out;
    for (const internal::StartFolder& f : m_startPath)
      if (withUser || !f.ofUser) out.push_back(f.dir);
    return out;
  }
  void restoreDefaultPath() {
    m_path = startPath(false);
    m_pathChanged = true;
  }
  // The folder of the installation, for matlabroot; without one it follows from the place of the running program.
  // Packages take files in this folder for parts of the language, so it must not be above the folders of the user.
  void setInstallFolder(const std::string& dir) {
    m_installFolder = dir;
    if (!dir.empty()) internal::Toolbox::addRoot(dir);
  }
  std::string installFolder() const {
    if (!m_installFolder.empty()) return m_installFolder;
    static const std::string folder = [] {
      const std::string f = internal::programFolder();
      internal::Toolbox::addRoot(f);
      return f;
    }();
    return folder;
  }
  // For functions that the library registers next: their folder below "toolbox" in the folder of the installation.
  void setSubject(const char* folder) { m_subject = folder; }
  // The path of a function or class of the library in the virtual toolbox folder, or "".
  std::string libraryFile(const std::string& name) const {
    if constexpr (!Config::files) return "";
    const std::string file = internal::Toolbox::fileOf(name);
    if (file.empty()) return "";
    const std::string root = installFolder();
    return root.back() == '/' ? root + file : root + "/" + file;
  }
  // Keeps folders for the next start of the program, and returns an error text or "". Programs that read settings set
  // the function; without one, nothing can be kept.
  void setPathSaver(std::function<std::string(const std::vector<std::string>&)> f) { m_savePath = std::move(f); }
  std::string savePath() {
    if (!m_savePath) return "this program keeps no settings";
    std::vector<internal::StartFolder> start;
    std::vector<std::string> own;
    const std::vector<std::string> host = startPath(false);
    for (const std::string& d : m_path) {
      const bool ofUser = std::find(host.begin(), host.end(), d) == host.end();
      if (ofUser) own.push_back(d);
      start.push_back({d, ofUser});
    }
    for (const std::string& d : host)
      if (std::find(m_path.begin(), m_path.end(), d) == m_path.end()) start.push_back({d, false});
    const std::string error = m_savePath(own);
    if (error.empty()) m_startPath = std::move(start);
    return error;
  }
  // Before the next call, reads the folders of the search path and the changed files again, except classdef files.
  void rehash() { m_pathChanged = true; }
  // Forgets the classes that come from files; existing objects keep the class that they have.
  void clearClasses();
  // The functions in the current folder come before the search path.
  void setFolder(const std::string& dir) {
    m_folder = dir;
    m_pathChanged = true;
  }
  // The name of an existing file to read: as given, or else in a folder of the search path; "" when there is none.
  std::string findFile(const std::string& name) const;
  // The file that defines function name, or "" when there is none. For a MEX file it has no symbolic links, except when
  // shown is true: then its folder is written as in the search path.
  std::string functionFile(const std::string& name, bool shown = false);
  // Whether the name is a function that only the running program or the prompt defined, without a file of its own.
  bool definedWithoutFile(const std::string& name) {
    const Resolved r = resolve(name);
    return r.kind == Resolved::User && !r.user->library && r.user->file.empty();
  }
  // Counts the calls of user functions and function handles by name.
  void setProfiling(bool on) { m_profiling = on; }
  bool isProfiling() const { return m_profiling; }
  internal::CallProfile& profile() { return m_profile; }
  // Declared inputs (or outputs) of a user function, negative with varargin (varargout); false for other functions.
  bool declaredArguments(const Array& f, bool outputs, int& n);
  // What the function functions gives: the name, type, file and workspace of a function handle.
  Array describeHandle(const Array& f);
  // ---- objects of classdef classes, for builtins ----
  static internal::ClassObject* objectOf(const Array& a) {
    if (!a.is(ClassId::Object) || a.template data<ObjectPtr>().empty()) return nullptr;
    return dynamic_cast<internal::ClassObject*>(a.object().get());
  }
  bool hasMethod(const Array& a, const std::string& name) {
    ClassInfo* c = classOf(a);
    const Method* m = c && name != c->name ? methodOf(*c, name) : nullptr;
    return m && !m->abstract;
  }
  // Names of the public properties, or of the public methods, of an object or of a class given by its name.
  std::vector<std::string> memberNames(const Array& a, bool methods);
  // Names of the properties of an object whose block has this attribute, for example Learnable of a layer.
  std::vector<std::string> propertiesWith(const Array& a, const std::string& attribute);
  // A new object with the same values; for handle classes that derive from matlab.mixin.Copyable.
  Array copyObject(const Array& a);
  // For the test framework: the members of a class by their test attributes, and a copy of any object.
  Array testClass(const std::string& name);
  Array testCopy(const Array& a) { return Array::object(cloneObject(*objectOf(a))); }
  Array structOf(const Array& a);
  // class(struct, name, parents...)
  Array objectFromStruct(const Array& s, const std::string& name, const Values& parents);
  // A structure that describes a class, with its properties, methods, enumeration members and superclasses.
  // [items] or [items; ...] with the rules for objects.
  Array joined(int dim, Values items) { return concat(dim, items); }
  static bool isEnumeration(const Array& a);
  // The names in an array of members, as text or a cell array; other values stay as they are.
  static std::vector<std::string> enumNames(const Array& a);
  static Array enumText(const Array& a, bool cell);
  // The members of an enumeration that are not hidden; empty for other classes.
  Array enumMembers(const std::string& name, std::vector<std::string>& names) {
    std::shared_ptr<ClassInfo> c = classByName(name);
    std::vector<ObjectPtr> out;
    if (c && c->def)
      for (const auto& m : c->def->enumeration)
        if (!m.hidden) {
          names.push_back(m.name);
          out.push_back(enumMember(*c, m.name).object());
        }
    const Eigen::Index n = Eigen::Index(out.size());
    return n ? classArray({n, 1}, std::move(out)) : Array();
  }
  // superiorto and inferiorto, called in the constructor of a class made with class(struct, name).
  void setPriority(bool superior, const std::vector<std::string>& others);
  static bool holdsBuiltin(const Array& a) {
    const ClassInfo* c = classOf(a);
    return c && c->hasBase;
  }
  // The meta.class object for a class, or an empty array of that class.
  Array metaclass(const std::string& name);
  // Adds a property to each object, whose class must derive from dynamicprops; gives its descriptions.
  Array addProperty(const Array& objects, const std::string& name);
  Array metaPackage(const std::string& name);

  // For save and load of objects, in InterpreterSave.h.
  static bool savesAsObject(const Array& a);
  internal::SavedObject partsOf(const Array& object);
  Array savedShell(const std::string& name);
  Array fromParts(Array object, const internal::SavedObject& parts);
  // A member of an enumeration, or an empty array when the class does not have it.
  Array savedMember(const std::string& cls, const std::string& name);
  // An array of objects; without objects an empty array of the class.
  Array arrayOfClass(const std::string& cls, const Dims& d, std::vector<ObjectPtr> all);
  // subsref(x, s) and subsasgn(x, s, v) without the methods of the class of x; s is a struct array with type and subs.
  Values applySubscripts(const Array& x, const Array& s, const Array* value, int nargout);

  // Name, file and line of the running functions, innermost first.
  struct StackEntry {
    std::string name, file;
    int line;
  };
  std::vector<StackEntry> callStack() const;
  static Array stackValue(const std::vector<StackEntry>& stack);
  // The variable name of input argument n (from 1) of the running function, or "" for another expression.
  std::string inputName(int n) const;
  // For builtins, before they call other functions: the name of the variable that is argument k, counted from 0, or "".
  std::string builtinArgumentName(size_t k) const { return argumentName(m_builtinArgs, k); }
  // The file of the running function; an anonymous function has the file of the function that made it.
  std::string currentFile() const {
    if (!frame().scripts.empty()) return frame().scripts.back().file;
    const UserFunction* f = frame().fn ? frame().fn : frame().scope;
    return f ? fileOf(*f) : std::string();
  }
  // Handles of the local functions of the running file, in their order in the file.
  std::vector<Array> localFunctions() {
    std::vector<const UserFunction*> all;
    if (const UserFunction* f = frame().fn ? frame().fn : frame().scope)
      for (const auto& l : f->locals)
        if (l.second && l.second->def && l.second->file == f->file && !l.second->parent) all.push_back(l.second.get());
    std::sort(all.begin(), all.end(), [](const auto* a, const auto* b) { return a->def->loc.line < b->def->loc.line; });
    std::vector<Array> out;
    for (const UserFunction* f : all) out.push_back(namedHandle(f->def->name));
    return out;
  }
  internal::FileTable& files() { return m_files; }
  Output swapOutput(Output o) {
    std::swap(o, m_output);
    return o;
  }
  // Runs f in the workspace of the caller of the current function, or in the base workspace.
  template <typename F>
  auto inWorkspace(bool base, F&& f) -> decltype(f()) {
    struct Restore {
      std::vector<std::shared_ptr<Frame>>& frames;
      bool& paused;
      bool before;
      std::vector<std::shared_ptr<Frame>> saved;
      ~Restore() {
        for (auto& x : saved) frames.push_back(std::move(x));
        paused = before;
      }
    } r{m_frames, m_last.paused, m_last.paused, {}};
    size_t keep = base ? 1 : std::max<size_t>(m_frames.size() - 1, 1);
    if (keep < m_frames.size()) m_last.paused = true;
    for (size_t k = keep; k < m_frames.size(); ++k) r.saved.push_back(std::move(m_frames[k]));
    m_frames.resize(keep);
    return f();
  }
  // Remembers an object that can refer to itself, to cut its references at the end of the interpreter.
  void watch(const ObjectPtr& p) { m_linkedObjects.add(p); }
  // ---- audio (LibraryAudio.h) ----
  // The devices for this interpreter, in place of audio::defaultBackend(); running sounds stop.
  void setAudioBackend(audio::BackendPtr b) {
    if (m_audio) m_audio->setBackend(std::move(b));
  }
  // The same as requestInterrupt.
  bool stopAudio() { return requestInterrupt(); }
  // Whether something plays or records.
  bool audioRuns() { return m_audio && m_audio->running(); }
  // Runs the callbacks of players and recorders that are due. A program that waits for input can call it.
  void runAudioEvents() {
    if (!m_audio || !m_audioEvents || m_inAudioEvents || !m_audio->takePending()) return;
    struct Running {
      bool& flag;
      ~Running() { flag = false; }
    } running{m_inAudioEvents = true};
    const Isolated keep(*this);
    m_audioEvents(*this);
  }
  audio::Engine* audioEngine() { return m_audio.get(); }
  void setAudioEvents(std::function<void(Interpreter&)> f) { m_audioEvents = std::move(f); }

  // ---- network (Network.h, LibraryNetwork.h) ----
  // What sends the requests of this interpreter and of its pool, in place of net::defaultBackend().
  void setNetworkBackend(net::BackendPtr b);
  // False gives an error for every request, also in the workers of the pool. Local files stay readable.
  void setNetworkAllowed(bool on) {
    setNetworkBackend(on ? net::defaultBackend() : std::make_shared<net::NullBackend>("the host program forbids it"));
  }
  net::BackendPtr network();
  // Takes the addresses of web(address); without it they are printed.
  void setBrowser(std::function<void(const std::string&)> f) { m_browser = std::move(f); }
  bool openAddress(const std::string& address) {
    if (m_browser) m_browser(address);
    return bool(m_browser);
  }

  // ---- figures and controls (Ui.h, LibraryUi.h) ----
  // The program that shows figures and controls; without one, functions that wait for the user give an error.
  void setUiBackend(ui::BackendPtr b) { m_uiBackend = std::move(b); }
  ui::Backend& uiBackend() const { return *m_uiBackend; }
  // The queue for what the user does. Other threads can keep it and post to it.
  const std::shared_ptr<ui::Queue>& uiQueue() const { return m_uiQueue; }
  void setUiEvents(std::function<void(Interpreter&, bool)> f) { m_uiEvents = std::move(f); }

  // ---- keys ----
  // What pause without an argument waits for. open starts to look for a key and returns a function that is true after
  // one was pressed, or no function when no key can come; pause then returns at once.
  using KeyWait = std::function<std::function<bool()>()>;
  void setKeyWait(KeyWait open) { m_keyWait = std::move(open); }
  void waitForKey() {
    const std::function<bool()> pressed = m_keyWait ? m_keyWait() : nullptr;
    if (pressed) waitUntil(pressed, std::numeric_limits<double>::infinity());
  }

  // Reads one line of the user for input and keyboard, with a text before it; false at the end of the input. Without
  // the function there is no user to ask.
  void setLineReader(std::function<bool(const std::string& prompt, std::string& line)> f) {
    m_lineReader = std::move(f);
  }
  bool canReadLine() const { return bool(m_lineReader); }
  bool readLine(const std::string& prompt, std::string& line) {
    if (!m_lineReader(prompt, line)) return false;
    toDiary(prompt + line + "\n");
    checkInterrupt();
    return true;
  }

  // The clipboard: f(true, text) copies the text, and f(false, text) sets it. Without the function the text stays in
  // this interpreter.
  void setClipboard(std::function<void(bool copy, std::string& text)> f) { m_clipboardOf = std::move(f); }
  void clipboard(bool copy, std::string& text) {
    if (m_clipboardOf) return m_clipboardOf(copy, text);
    (copy ? m_clipboard : text) = copy ? text : m_clipboard;
  }

  // ---- diary ----
  // Everything that is printed also goes to a writer, for example of a file. A program with a prompt adds the commands
  // itself.
  bool diaryIsOn() const { return m_diary && m_diary->writer; }
  std::string diaryFile() const { return m_diary ? m_diary->name : "diary"; }
  void startDiary(const std::string& name, std::function<void(const std::string&)> writer) {
    if (!m_diary) {
      m_diary = std::make_shared<internal::Diary>();
      // The output function stays in place, also when evalc puts another one before it for some time.
      m_output = [diary = m_diary, before = std::move(m_output)](const std::string& s, bool error) {
        diary->write(s);
        before(s, error);
      };
    }
    m_diary->name = name;
    m_diary->writer = std::move(writer);
  }
  void stopDiary() {
    if (m_diary) m_diary->writer = nullptr;
  }
  void toDiary(const std::string& s) {
    if (m_diary) m_diary->write(s);
  }

  // ---- recursion ----
  // How many functions can run inside of each other, as get(0, 'RecursionLimit'). Before the stack of the thread is
  // full, the program stops with the same error at any limit.
  int recursionLimit() const { return *m_recursionLimit; }
  void setRecursionLimit(int n) {
    if (n < 1) throw std::invalid_argument("The recursion limit must be a positive number");
    *m_recursionLimit = n;
  }
  const std::shared_ptr<int>& sharedRecursionLimit() const { return m_recursionLimit; }

  // ---- interrupt ----
  // Stops the running program with the error Eigenkleid:interrupted, which try does not catch, and all sounds and
  // recordings. Other threads and signal handlers can call it. False when there is nothing to stop, or when the program
  // did not yet answer to the last request. A library function without callbacks or waits runs to its end first.
  bool requestInterrupt() {
    const bool sounds = m_audio && m_audio->active();
    return m_signal->requestInterrupt() || (sounds && !m_signal->running);
  }
  // requestInterrupt waits for onCleanup tasks and delete methods that run on their own; this stops the one that runs,
  // too. For a second request of the user, not for a repeated one. False when no such task runs, or when it did not yet
  // answer.
  bool interruptCleanups() { return m_signal->interruptCleanups(); }

  // ---- events ----
  // Runs the callbacks of all events that came. A program that waits for input calls it, on the interpreter's thread.
  // After a statement, waiting is false: then the events of figures wait for the end of a callback.
  void runEvents(bool waiting = true) {
    guarded([&] { handleEvents(waiting); });
  }
  // Runs f, a callback, at any place of a program. An error in it goes to failed and does not end the program, except
  // for the errors that stop the program itself.
  template <typename F, typename G>
  void runCallback(F&& f, G&& failed) {
    struct Restore {
      Interpreter& in;
      size_t depth = in.m_frames.size();
      std::vector<EndContext> end = std::exchange(in.m_end, {});
      const std::vector<syntax::ExprPtr>* exprs = std::exchange(in.m_argExprs, nullptr);
      int fewest = std::exchange(in.m_fewest, -1);
      ~Restore() {
        while (in.m_frames.size() > depth) in.m_frames.pop_back();
        in.m_end = std::move(end);
        in.m_argExprs = exprs;
        in.m_fewest = fewest;
      }
    } restore{*this};
    const Isolated keep(*this);
    try {
      f();
    } catch (const Error& e) {
      if (e.identifier() == internal::visibleId("Eigenkleid:interrupted") ||
          e.identifier() == internal::visibleId("Eigenkleid:parallel:cancelled"))
        throw;
      failed(e.message());
    }
  }
  internal::EventSignal& signal() { return *m_signal; }
  const std::shared_ptr<internal::EventSignal>& sharedSignal() const { return m_signal; }
  // The seconds until a timer of the program is due, Inf without one. A program with an event loop calls runEvents()
  // then, because timers run only between statements, in waits and in runEvents().
  double secondsToTimer() const { return m_nextTimer ? m_nextTimer() : std::numeric_limits<double>::infinity(); }
  // For LibraryTimer.h: runs the timers that are due, and gives the seconds to the next one.
  void setTimerEvents(std::function<void(Interpreter&)> run, std::function<double()> next) {
    m_timerEvents = std::move(run);
    m_nextTimer = std::move(next);
  }
  // For long loops of builtin functions: ends the program when the user asked for it.
  void checkInterrupt() { m_signal->checkInterrupt(); }
  // Waits until ready() holds, or for some seconds; callbacks run meanwhile. False when the time is over.
  template <typename Pred>
  bool waitUntil(Pred ready, double seconds) {
    const auto begin = std::chrono::steady_clock::now();
    while (true) {
      runEvents();
      if constexpr (Config::parallel)
        if (m_pool) checkWorker();
      m_signal->checkInterrupt();
      if (ready()) return true;
      const double left = seconds - std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
      if (!(left > 0)) return false;
      m_signal->sleep(std::min(left, 0.01), m_uiEvents ? internal::EventSignal::ui : 0);
    }
  }

  // ---- worker threads (Parallel.h) ----
  // Values move between interpreters with exportValue in the one and importValue in the other. Functions added by the
  // host program run on the workers too and must be safe to call from several threads, except after setClientOnly.
  const std::shared_ptr<internal::WorkerPool<Config>>& pool() const { return m_pool; }
  internal::WorkerContext<Config>* worker() const { return m_worker; }
  void openPool(int workers, bool threads, std::shared_ptr<internal::ClusterObject> cluster);
  void closePool();
  // The threads of workers that did not answer when their pool closed. While there are some, a program must end with
  // std::_Exit, because they can use static objects.
  static int lostWorkers();
  void joinPool(internal::WorkerContext<Config>* w);
  void endTask();
  void checkWorker();  // handles the output and the data of the workers
  // The error of a task comes in message and identifier; the result is false then. An interrupt of a nested task goes
  // on to the task that called it.
  template <typename F>
  bool runTask(F&& f, std::string& message, std::string& identifier, bool nested = false);
  void applySetup(const internal::WorkerSetup<Config>& s);
  std::shared_ptr<const internal::WorkerSetup<Config>> currentSetup();
  void deliver(const std::shared_ptr<internal::DataQueueState>& q, const Array& v);
  Array exportValue(const Array& a);
  Array importValue(const Array& a);

  // Library functions written in the interpreted language; a source is parsed when one of its names is used.
  // Functions and classes in the interpreted language; prefix is the package of the classes, with a dot at its end.
  // They use subscripts from 1, so an interpreter with another index base has only the builtins.
  template <typename Config_ = Config>
  void addScriptFunctions(const char* source, const char* prefix = "") {
    static_assert(Config_::indexBase == 1, "Library functions in the interpreted language need Config::indexBase == 1");
    m_scriptSources.emplace_back(source, prefix);
    m_scriptSubjects.push_back(m_subject);
    lookupChanged();
  }
  // The names that more than one definition in these sources has; the last definition replaces the others.
  const std::vector<std::string>& repeatedScriptFunctions() { return scriptIndex().repeated; }

  Values call(const std::string& name, Values args, int nargout = 1) {
    const NameRule rule(*this, false);
    return guarded([&] { return callFunction(name, args, nargout, SourceLoc(), SearchFrom::File); });
  }
  // For functions of the library: calls the function that comes with the interpreter, also when a file on the search
  // path has the same name.
  Values callLibrary(const std::string& name, Values args, int nargout = 1) {
    const NameRule rule(*this, true);
    return guarded([&] { return callFunction(name, args, nargout, SourceLoc()); });
  }
  // Calls a function handle or a function named by a char array or string.
  Values callValue(const Array& f, Values args, int nargout = 1) {
    if (f.is(ClassId::FunctionHandle)) return guarded([&] { return callHandle(f.handle(), args, nargout); });
    if (f.is(ClassId::Char) || f.is(ClassId::String)) return call(f.text(), std::move(args), nargout);
    internal::raise("Argument must be a function handle or a function name");
  }

  // ---- options and output ----
  void setOutput(Output out) { m_output = std::move(out); }
  void print(const std::string& s) { m_output(s, false); }
  void printError(const std::string& s) { m_output(s, true); }
  void warnSingular(double rcond);
  void warnCondition(const std::string& id, const std::string& text);
  // Joins arrays, and warns when an empty one of another size was left out.
  Array join(int dim, const Values& items);
  // The workers of a pool have the same limit, each for itself.
  void setMaxLoopIterations(size_t n) {
    m_maxIterations = n;
    ++m_hostVersion;
  }
  bool formatLong() const { return m_format.longFormat; }
  void setFormatLong(bool b) { m_format.longFormat = b; }
  const internal::DisplayFormat& displayFormat() const { return m_format; }
  void setCacheExpressions(bool b) {
    m_cache = b;
    m_programCache.clear();
  }

  // ---- helpers for builtins ----
  int nargin() const {
    return frame().fn ? frame().nargin : internal::raiseInt("'nargin' is only valid in a function");
  }
  int nargout() const {
    return frame().fn ? frame().nargout : internal::raiseInt("'nargout' is only valid in a function");
  }
  bool inFunction() const { return frame().fn != nullptr; }
  std::string display(const std::string& name, const Array& v) {
    return internal::displayText(name, withGetters(v), m_format);
  }
  std::string displayBody(const Array& v) { return internal::dispText(withGetters(v), m_format); }
  // For display: a copy of one object with the values that its get methods give. A property whose method fails keeps
  // its stored value.
  Array withGetters(const Array& v);

  // Message and identifier of the last error that a try statement or the end of the program caught.
  const std::pair<std::string, std::string>& lastError() const { return m_lastError; }
  void setLastError(const std::string& message, const std::string& id) {
    m_lastError = {message, internal::visibleId(id)};
    m_lastStack = m_errorStack;
  }
  void clearLastError() {
    m_lastError = {};
    m_lastStack.clear();
  }
  // The functions that ran when the last error was raised, as a struct array.
  Array lastErrorStack() const { return stackValue(m_lastStack); }
  // The next error keeps this stack, a struct array as in MException, instead of the functions that run now.
  void setErrorStack(const Array& stack) {
    m_errorStack.clear();
    if (!stack.is(ClassId::Struct)) return;
    const StructData& d = stack.structData();
    const int file = d.find("file"), name = d.find("name"), line = d.find("line");
    if (file < 0 || name < 0 || line < 0) return;
    for (Eigen::Index k = 0; k < stack.numel(); ++k) {
      const Array* const v = d.values.data() + size_t(k) * d.fields.size();
      if (!v[file].is(ClassId::Char) || !v[name].is(ClassId::Char) || !isArithmeticClass(v[line].classId()) ||
          v[line].numel() != 1) {
        m_errorStack.clear();
        return;
      }
      m_errorStack.push_back({v[name].text(), v[file].text(), int(v[line].elementAs<int32_t>(0))});
    }
  }

  // Runs code in the current workspace, as eval(code) does.
  Values evalString(const std::string& code, int nargout);

  // A function handle for "@(x) ..." source text or a function name.
  Array makeHandle(const std::string& text);
  Array namedHandle(const std::string& name);

 private:
  enum class Flow { Normal, Break, Continue, Return };
  using Expr = syntax::Expr;
  using EK = syntax::ExprKind;
  using Op = syntax::Op;

  struct ClassInfo;
  struct Callee;
  using Callees = std::unordered_map<std::string, Callee>;
  // The known callees in a function, valid while the version is that of the interpreter.
  struct CalleeSlot {
    Callees* names = nullptr;
    uint64_t version = 0;
  };
  struct UserFunction : std::enable_shared_from_this<UserFunction> {
    const uint64_t serial = internal::nextSerial();
    CalleeSlot callees[2];  // for the names of a program and those of the library
    const syntax::FunctionDef* def = nullptr;
    std::shared_ptr<const void> owner;
    std::unordered_map<std::string, Array> persistents;
    std::unordered_map<std::string, std::shared_ptr<UserFunction>> locals;  // subfunctions of its file
    std::string file;
    const syntax::FunctionDef* parent = nullptr;  // the function around a nested function
    std::set<std::string> shared;                 // variables a nested function shares with it
    ClassInfo* cls = nullptr;                     // the class of a method, or of a function in a class file
    bool library = false;                         // a function of the script library
    const std::unordered_map<std::string, std::string>* privates = nullptr;  // of its folder
    uint64_t privatesVersion = 0;                                            // of the names when they were found
  };
  // Who may use a member of a class.
  struct Access {
    enum Kind { Public, Protected, Private, Immutable, List } kind = Public;
    std::set<std::string> classes;
  };
  struct Property {
    const syntax::Declaration* decl = nullptr;
    const std::vector<syntax::Attribute>* attrs = nullptr;  // of its block
    const syntax::Declaration* inherited = nullptr;         // the abstract declaration, whose checks also hold
    ClassInfo* owner = nullptr;
    Access get, set;
    bool constant = false, dependent = false, abstract = false, hidden = false;
    bool accessorsKnown = false, getter = false;
    int state = 0;  // of the default value: 0 not computed, 1 being computed, 2 ready
    Array value;
    virtual ~Property() = default;
  };
  struct DynamicProperty : Property {
    syntax::Declaration declaration;
    std::vector<syntax::Attribute> attributes;
  };
  struct Method {
    std::shared_ptr<UserFunction> fn;
    const std::vector<syntax::Attribute>* attrs = nullptr;  // of its block
    Access access;
    bool isStatic = false, abstract = false, hidden = false;
  };
  struct ClassInfo : internal::ClassData, std::enable_shared_from_this<ClassInfo> {
    const syntax::ClassDef* def = nullptr;
    std::shared_ptr<const syntax::Program> owner;
    std::string file;
    std::vector<std::shared_ptr<ClassInfo>> supers;
    std::vector<std::shared_ptr<Property>> props;  // stored and dependent properties, in the order of propNames
    std::map<std::string, std::shared_ptr<Property>> constants;
    std::map<std::string, Method> methods;  // also the get.x and set.x functions
    std::shared_ptr<UserFunction> ctor;
    Access ctorAccess;
    bool ctorHidden = false;
    std::set<std::string> inferior, superior;  // the classes over which this one has priority, and the reverse
    std::set<std::string> ctorCalls;
    std::map<std::string, Array> members;  // enumeration members
    std::set<std::string> making;          // the members that are being made
    bool abstract = false, copyable = false;
    bool hasBase = false;  // derives from the builtin class base
    ClassId base = ClassId::Double;
    std::shared_ptr<UserFunction> fileScope;                                       // names visible to default values
    std::unordered_map<std::string, std::shared_ptr<UserFunction>> fileFunctions;  // the local functions
    bool fromStruct = false;  // made with class(struct, name, parents...) in @name/name.m
  };
  // A parsed file, with what tells whether the file changed.
  struct SourceFile {
    std::shared_ptr<const syntax::Program> program;
    std::filesystem::file_time_type time;
    uintmax_t size = 0;
    size_t hash = 0;      // of the text
    bool recent = false;  // read so soon after a change that a later one can have the same time
  };
  struct Frame {
    std::unordered_map<std::string, Array> vars;
    std::unordered_map<std::string, Array*> links;  // global and persistent variables
    UserFunction* fn = nullptr;
    UserFunction* scope = nullptr;  // whose local functions are visible: fn, or the maker of an anonymous function
    std::shared_ptr<Frame> outer;   // the workspace that a nested function shares
    std::shared_ptr<Frame> maker;   // the workspace in which an anonymous function was made, for its nested functions
    // The argument expressions of the call, and the object expression in obj.method(...), for inputname.
    const std::vector<syntax::ExprPtr>* argExprs = nullptr;
    const Expr* argSelf = nullptr;
    size_t argSkip = 0;  // the arguments of feval that come before those of the function
    bool argUneven = false;
    bool plainIndex = false;  // the first object of a chain is used without its subsref and subsasgn methods
    int nargin = 0, nargout = 0, line = 0;
    // The scripts that run in this workspace, the innermost last, and the line in the code that started each one.
    struct Script {
      std::string name, file;
      int from = 0;
    };
    std::vector<Script> scripts;
    std::vector<std::string> imports;  // package.name or package.*, by import
  };
  // Objects that can refer to each other in a cycle; the list does not own them.
  template <typename T>
  struct Linked {
    std::vector<std::weak_ptr<T>> items;
    size_t limit = 64;
    void add(const std::shared_ptr<T>& p) {
      if (!items.empty() && items.back().lock() == p) return;
      if (items.size() >= limit) {
        items.erase(std::remove_if(items.begin(), items.end(), [](const auto& w) { return w.expired(); }), items.end());
        limit = std::max<size_t>(64, 2 * items.size());
      }
      items.push_back(p);
    }
    std::vector<std::shared_ptr<T>> alive() const {
      std::vector<std::shared_ptr<T>> v;
      for (const auto& w : items)
        if (auto p = w.lock()) v.push_back(std::move(p));
      return v;
    }
  };
  // Cuts the cycles between functions, classes, workspaces and handle objects, so that they are freed with the
  // interpreter. A handle object that the host program still has keeps only its plain data.
  void unlink();
  struct Resolved {
    enum Kind { None, User, Builtin, Script, Class, Mex } kind = None;
    std::string file, shown;  // of a MEX function: the real path, and the one from the search path
    std::shared_ptr<ClassInfo> cls;
    std::shared_ptr<UserFunction> user;
    const Interpreter::Builtin* builtin = nullptr;
    std::shared_ptr<const syntax::Program> script;
  };
  // A function that a name stands for, with what a call needs to know of it.
  struct Callee {
    typename Resolved::Kind kind = Resolved::None;
    const Interpreter::Builtin* builtin = nullptr;
    std::shared_ptr<UserFunction> user;
    bool sparseAware = false;
  };
  // The user functions and builtins that names were resolved to, for each function that calls them (by its serial
  // number) and each rule of names. Everything that can change the meaning of a name calls lookupChanged.
  std::unordered_map<uint64_t, Callees> m_callees;
  CalleeSlot m_baseCallees[2];
  uint64_t m_lookupVersion = 1;
  void lookupChanged() {
    ++m_lookupVersion;
    m_callees.clear();
  }
  // The table for the function that runs, or null when its names depend on more, such as imports.
  Callees* calleesHere();
  const Callee* knownCallee(const std::string& name) {
    indexPath();
    const Callees* t = calleesHere();
    if (!t) return nullptr;
    const auto it = t->find(name);
    return it == t->end() ? nullptr : &it->second;
  }
  // Whether names in the workspace that runs are those of a program, where a file on the search path comes before a
  // builtin function of the same name, or those of the library, which finds its own functions first. Without a rule for
  // the workspace, the function that runs in it decides.
  struct NameRule {
    Interpreter& in;
    std::pair<const Frame*, bool> old;
    NameRule(Interpreter& i, bool library) : in(i), old(i.m_nameRule) {
      in.m_nameRule = {in.m_frames.back().get(), library};
    }
    ~NameRule() { in.m_nameRule = old; }
    // The code of a program or script starts without a rule.
    explicit NameRule(Interpreter& i) : in(i), old(std::exchange(i.m_nameRule, {nullptr, false})) {}
    NameRule(const NameRule&) = delete;
    NameRule& operator=(const NameRule&) = delete;
  };
  std::pair<const Frame*, bool> m_nameRule{nullptr, false};
  bool usesLibraryNames() const {
    const Frame& f = *m_frames.back();
    return m_nameRule.first == &f ? m_nameRule.second : f.scope && f.scope->library;
  }
  struct EndContext {
    const Dims* dims;
    size_t k, n;
    const Array* object = nullptr;  // an object with an end method
  };
  struct ProgramGuard {
    Interpreter& in;
    std::shared_ptr<const syntax::Program> prev;
    ProgramGuard(Interpreter& i, std::shared_ptr<const syntax::Program> p) : in(i), prev(i.m_program) {
      in.m_program = std::move(p);
    }
    ~ProgramGuard() { in.m_program = prev; }
  };
  struct FrameGuard {
    Interpreter& in;
    FrameGuard(Interpreter& i, std::shared_ptr<Frame> f) : in(i) {
      if (in.m_frames.size() > size_t(*in.m_recursionLimit))
        internal::raise("Maximum recursion limit of " + std::to_string(*in.m_recursionLimit) + " reached",
                        "Eigenkleid:recursionLimit");
      if (internal::stackIsLow())
        internal::raise("The functions are nested too deeply for the stack of this thread, at a depth of " +
                            std::to_string(in.m_frames.size()),
                        "Eigenkleid:recursionLimit");
      in.m_frames.push_back(std::move(f));
    }
    ~FrameGuard() { in.m_frames.pop_back(); }
  };
  // The value of eval: that of the last statement in the workspace of eval, not in a function that runs.
  struct LastValue {
    Frame* frame = nullptr;
    bool paused = false;        // a function runs code in this workspace
    std::string var;            // the value is this variable; no copy keeps its data shared
    std::optional<Array> held;  // the value itself, when other code ran after the statement
  };
  void noteLast(const std::string& name) {
    if (m_last.paused || m_last.frame != &frame()) return;
    m_last.var = name;
    m_last.held.reset();
  }
  // Keeps the last value while code runs that is not part of the program of eval: callbacks and cleanup tasks.
  struct Interposed {
    Interpreter& in;
    LastValue last;
    explicit Interposed(Interpreter& i) : in(i), last(std::exchange(i.m_last, {})) {
      if (last.held || last.var.empty()) return;
      if (const Array* v = findVarIn(*last.frame, last.var)) last.held = *v;
    }
    ~Interposed() {
      const Array* v = last.held && !last.var.empty() ? findVarIn(*last.frame, last.var) : nullptr;
      if (v && v->sharesDataWith(*last.held) && v->dims() == last.held->dims())
        last.held.reset();
      else
        last.var.clear();
      in.m_last = std::move(last);
    }
  };
  // The same, and the state of the last error, which such code must not change.
  struct Isolated : Interposed {
    std::vector<StackEntry> stack, lastStack;
    std::pair<std::string, std::string> error;
    explicit Isolated(Interpreter& i)
        : Interposed(i), stack(std::exchange(i.m_errorStack, {})), lastStack(i.m_lastStack), error(i.m_lastError) {}
    ~Isolated() {
      this->in.m_errorStack = std::move(stack);
      this->in.m_lastStack = std::move(lastStack);
      this->in.m_lastError = std::move(error);
    }
  };
  Array evalProgram(const std::string& code);
  // Clears all variables and runs the tasks that this leaves.
  void endSession();
  struct CleanupGuard {
    Interpreter& in;
    explicit CleanupGuard(Interpreter& i) : in(i) {}
    ~CleanupGuard() { in.runCleanups(); }
  };

  std::map<std::string, std::pair<std::weak_ptr<ClassInfo>, std::weak_ptr<HandleObject>>> m_metaclasses;
  std::shared_ptr<internal::CleanupQueue> m_cleanups = std::make_shared<internal::CleanupQueue>();
  bool m_runningCleanups = false;
  std::optional<ExitRequest> m_exit;  // from an onCleanup task or a delete method
  int m_evalDepth = 0;
  std::vector<std::shared_ptr<Frame>> m_frames;
  std::unordered_map<std::string, Array> m_globals;
  std::list<typename std::unordered_map<std::string, Array>::node_type> m_oldGlobals;  // workspaces can refer to them
  int m_assigning = 0;
  std::list<typename std::unordered_map<std::string, Array>::node_type> m_oldVars;  // an assignment can refer to them
  // Keeps the place of a cleared variable while an assignment runs, since a method that it calls can clear the target.
  void dropVar(typename std::unordered_map<std::string, Array>::node_type v) {
    if (!m_assigning) return;
    m_oldVars.push_back(std::move(v));
    m_oldVars.back().mapped() = Array();
  }
  std::vector<std::weak_ptr<Frame>> m_selfOwned;  // workspaces that wait for the cleanup tasks in them
  // Frees a workspace that only handles in its own variables keep alive.
  void releaseWorkspace(const std::shared_ptr<Frame>& f);
  static bool ownsItself(const std::shared_ptr<Frame>& f, std::vector<ObjectPtr>& tasks);
  std::unordered_map<std::string, Builtin> m_builtins;
  // The functions and classes of the library sources, with the last source that defines each.
  struct ScriptIndex {
    std::unordered_map<std::string, size_t> functions, classes;
    std::vector<std::string> repeated;
    size_t sources = 0;  // the number of sources read
  };
  ScriptIndex m_scriptIndex;
  bool m_hidden = false;  // a file on the search path has the name of a builtin function
  std::unordered_set<std::string> m_sparseAware;
  std::unordered_map<std::string, std::shared_ptr<UserFunction>> m_userFunctions;
  Linked<UserFunction> m_linkedFunctions;
  Linked<ClassInfo> m_linkedClasses;
  Linked<Frame> m_linkedFrames;
  Linked<HandleObject> m_linkedObjects;
  std::map<std::string, std::shared_ptr<const syntax::Program>> m_programCache;
  std::map<std::string, SourceFile> m_fileCache;
  std::vector<std::string> m_path;
  std::vector<internal::StartFolder> m_startPath;
  std::string m_installFolder;
  std::function<std::string(const std::vector<std::string>&)> m_savePath;
  int m_fewest = -1;          // the outputs that the next user function must give, when that is less than nargout
  bool m_erases = false;      // the value of the current assignment is a literal [], '' or ""
  bool m_erasesText = false;  // it is '' or ""
  std::unordered_map<std::string, std::vector<std::shared_ptr<ClassInfo>>> m_structClasses;  // the last one is in use
  // The classes named in superiorto and inferiorto in the constructor of a class.
  std::map<std::string, std::pair<std::set<std::string>, std::set<std::string>>> m_priorities;
  std::unordered_map<std::string, std::shared_ptr<ClassInfo>> m_classes;
  std::vector<std::shared_ptr<ClassInfo>> m_oldClasses;  // forgotten, but functions can still refer to them
  std::set<std::string> m_definingClasses;
  struct FileFunction {
    std::string name;
    std::shared_ptr<UserFunction> fn;
  };
  std::unordered_map<std::string, FileFunction> m_fileFunctions;        // by path; keeps persistent variables
  std::map<std::string, std::shared_ptr<UserFunction>> m_scriptScopes;  // the local functions of script files
  bool m_ready = false, m_pumping = false;
  size_t m_received = 0;                           // definitions taken from the client
  std::map<std::string, Builtin> m_hostFunctions;  // added after the library
  std::set<std::string> m_clientOnly;
  size_t m_hostVersion = 0;                                             // counts the changes of m_hostFunctions
  double m_hostLimit = std::numeric_limits<double>::infinity();         // seconds, on the workers
  std::vector<std::shared_ptr<const syntax::Program>> m_definitions;    // programs with functions or classes
  std::map<std::string, std::shared_ptr<UserFunction>> m_ownFunctions;  // for functions of other interpreters
  std::shared_ptr<internal::WorkerPool<Config>> m_pool;
  internal::WorkerContext<Config>* m_worker = nullptr;
  std::shared_ptr<const internal::WorkerSetup<Config>> m_setup;
  const std::vector<syntax::ExprPtr>* m_argExprs = nullptr;  // set between a call expression and its function
  struct ArgExprs {
    const std::vector<syntax::ExprPtr>* exprs = nullptr;
    size_t skip = 0, count = 0;  // count: the number of values
    bool uneven = false;
  };
  static std::string argumentName(const ArgExprs& a, size_t k);
  ArgExprs m_builtinArgs;
  bool m_argUneven = false;  // an argument such as c{:} did not give exactly one value
  size_t m_argSkip = 0;      // the first arguments of m_argExprs that do not belong to the function
  const Expr* m_argSelf = nullptr;
  std::unordered_map<std::string, std::string> m_classFolders;  // class name to the file @class/class.m
  std::unordered_map<std::string, std::string> m_methods;       // "class/name" to the file in an @class folder
  std::unordered_map<std::string, std::shared_ptr<UserFunction>> m_methodFunctions, m_scriptFunctions;
  // The files in a private folder by the names of their functions; empty when there is no such folder.
  std::unordered_map<std::string, std::unordered_map<std::string, std::string>> m_privateFolders;
  // The names in m_methods without their class, each with a bit for each builtin class (ClassId) that has the method.
  std::unordered_map<std::string, uint32_t> m_methodNames;
  std::unordered_map<std::string, std::string> m_mexFiles;   // MEX file to its path without symbolic links
  std::unordered_map<std::string, std::string> m_pathIndex;  // function name to the first file on the path
  std::unordered_set<std::string> m_fromPath;                // names in m_userFunctions that came from the path
  bool m_pathChanged = false;
  size_t m_pathVersion = 0;                        // counts how often the path was listed
  size_t m_classClears = 0, m_receivedClears = 0;  // calls of clearClasses, here and on the client
  std::vector<std::pair<const char*, const char*>> m_scriptSources;
  std::vector<const char*> m_scriptSubjects;  // for each source
  const char* m_subject = "matlab";
  internal::Toolbox::Functions* m_listed = nullptr;  // gets the builtin functions that are registered
  std::unordered_map<std::string, std::pair<std::shared_ptr<const syntax::Program>, size_t>> m_scriptClasses;
  std::vector<bool> m_scriptParsed;  // for each source
  internal::FileTable m_files;
  std::shared_ptr<internal::EventSignal> m_signal = std::make_shared<internal::EventSignal>();
  std::shared_ptr<int> m_recursionLimit = std::make_shared<int>(Config::maxRecursion);
  std::shared_ptr<ui::Queue> m_uiQueue = std::make_shared<ui::Queue>(m_signal);
  ui::BackendPtr m_uiBackend = std::make_shared<ui::NullBackend>();
  std::function<void(Interpreter&, bool)> m_uiEvents;
  std::function<void(Interpreter&)> m_timerEvents;
  std::function<double()> m_nextTimer;
  KeyWait m_keyWait;
  std::unique_ptr<audio::Engine> m_audio;
  net::BackendPtr m_network;
  std::function<void(const std::string&)> m_browser;
  std::function<void(Interpreter&)> m_audioEvents;
  bool m_inAudioEvents = false;
  std::vector<StackEntry> m_errorStack;  // the running functions when the current error was raised
  std::pair<std::string, std::string> m_lastError;
  std::vector<StackEntry> m_lastStack;
  std::shared_ptr<const syntax::Program> m_program;
  std::vector<EndContext> m_end;
  Output m_output;
  internal::DisplayFormat m_format;
  LastValue m_last;
  bool m_cache = false;
  size_t m_maxIterations = 0, m_iterations = 0;
  std::string m_folder;
  bool m_profiling = false;
  internal::CallProfile m_profile;
  std::shared_ptr<internal::Diary> m_diary;
  std::string m_clipboard;
  std::function<void(bool, std::string&)> m_clipboardOf;
  std::function<bool(const std::string&, std::string&)> m_lineReader;

  Frame& frame() { return *m_frames.back(); }
  const Frame& frame() const { return *m_frames.back(); }

  // The frame that holds a variable: for a shared variable of a nested function, that of the function around it.
  static Frame& ownerOf(Frame& at, const std::string& name) {
    Frame* f = &at;
    while (f->outer && f->fn->shared.count(name)) f = f->outer.get();
    return *f;
  }
  static Array* findVarIn(Frame& at, const std::string& name);
  Array* findVar(const std::string& name) { return findVarIn(frame(), name); }
  Array& varRef(const std::string& name);

  syntax::ParseOptions parseOptions();

  std::shared_ptr<const syntax::Program> parse(const std::string& code);

  // Functions side by side must have different names, and a nested function not the name of one around it.
  static void checkFunctionNames(const std::vector<syntax::FunctionPtr>& list, std::set<std::string> around);
  // A function with nested functions, or nested itself, has a fixed set of variables.
  void checkStaticWorkspace(const syntax::Block& body);
  // Marks the nested functions among fns and lists the variables they share.
  static void linkNested(const std::vector<std::shared_ptr<UserFunction>>& fns);
  // The workspace of the running function that fn is nested in.
  std::shared_ptr<Frame> outerFrame(const UserFunction& fn) const;

  static void collectFunctions(const syntax::FunctionDef* f, std::vector<const syntax::FunctionDef*>& out) {
    out.push_back(f);
    for (const auto& n : f->nested) collectFunctions(n.get(), out);
  }

  void registerFunctions(const std::shared_ptr<const syntax::Program>& prog);

  // ---- function resolution ----

  Resolved resolve(const std::string& name);
  Resolved searchFunction(const std::string& name);
  // The full name that the import list gives to a name, from its entries with or without a wildcard; "" without one.
  std::string importedName(const std::string& name, bool wildcard);
  // Resolves a name of the import list, without use of the list for its parts.
  Resolved resolveImported(const std::string& full);
  bool m_plainNames = false;  // names are resolved without the import list

  // Finds the names in the library sources without parsing them.
  const ScriptIndex& scriptIndex() {
    if (m_scriptIndex.sources < m_scriptSources.size()) readScriptNames();
    return m_scriptIndex;
  }
  void readScriptNames();
  void loadScriptSource(size_t k);
  void loadScriptFunctions() {
    for (size_t k = 0; k < m_scriptSources.size(); ++k) loadScriptSource(k);
  }
  // The function of the library sources with this name, or null.
  const std::shared_ptr<UserFunction>* scriptFunction(const std::string& name);
  // True for the name of a MEX file; r then refers to it.
  bool asMex(const std::string& path, Resolved& r);

  bool inPackage(const std::string& name) const {
    return m_builtins.count(name) || m_pathIndex.count(name) || m_classFolders.count(name) ||
           m_scriptIndex.classes.count(internal::ownClassName(name));
  }

  // Lists the function files and the methods in the @class folders of the search path; the first folder wins.
  void indexPath();
  // Reads the time and size of a file; false when there is none.
  static bool statFile(const std::string& path, SourceFile& f);
  static bool readFile(const std::string& path, std::string& text);
  // Forgets the parsed files that changed, except those of the classdef classes in use.
  void dropChangedFiles();
  bool isCurrent(const UserFunction& f) const {
    const auto c = m_fileCache.find(f.file);
    return c != m_fileCache.end() && c->second.program == f.owner;
  }
  // prefix is "pkg." inside a +pkg folder.
  static uint32_t builtinClassBit(const std::string& cls);
  void indexFolder(const std::string& dir, const std::string& prefix);
  // The method name for the class of one of the arguments, or null.
  std::shared_ptr<UserFunction> findMethod(const std::string& name, const Values& args);

  // The main function of a file with its subfunctions; r receives the program when the file is a script.
  std::shared_ptr<UserFunction> functionFromFile(const std::string& path, const std::string& name, Resolved& r);

  bool loadFunction(const std::string& path, const std::string& name, Resolved& r);

  // Runs f, which starts a program when none runs, and reports an interrupt as an error at the end of the program.
  template <typename F>
  auto guarded(F&& f) -> decltype(f()) {
    if (m_signal->running.load(std::memory_order_relaxed)) return f();
    struct Running {
      internal::EventSignal& s;
      const internal::UseSignal use;
      explicit Running(internal::EventSignal& x) : s(x), use(x) {
        s.take(s.interrupt | s.cleanup);
        s.running = true;
      }
      ~Running() { s.running = false; }
    } running(*m_signal);
    try {
      return f();
    } catch (const internal::Interrupted&) {
      throw Error("Interrupted", SourceLoc(), "Eigenkleid:interrupted");
    }
  }
  // Not inlined, because the statements that call it seldom need it.
  EIGEN_DONT_INLINE void handleEvents(bool waiting) {
    m_signal->checkInterrupt();
    runAudioEvents();
    // A library function must not find its objects changed in the middle.
    if (!waiting && frame().fn && frame().fn->library) return;
    if (m_timerEvents && (m_signal->take(internal::EventSignal::timer) || (waiting && secondsToTimer() <= 0))) {
      const Isolated keep(*this);
      m_timerEvents(*this);
    }
    if (!m_uiEvents) return;
    const Isolated keep(*this);
    m_uiEvents(*this, waiting);
  }

  template <typename F>
  static auto atLoc(SourceLoc loc, F&& f) -> decltype(f()) {
    try {
      return f();
    } catch (Error& e) {
      if (e.loc().valid() || !loc.valid()) throw;
      throw Error(e.message(), loc, e.identifier());
    } catch (const std::logic_error& e) {
      throw Error(e.what(), loc, "Eigenkleid:internal:unexpected");
    } catch (const std::system_error& e) {
      throw Error(e.what(), loc, "Eigenkleid:system:failed");
    }
  }

  using Gpu = internal::GpuDispatch<Config>;
  static bool isGpu(const Array& a) {
    if constexpr (Config::gpu) return Gpu::is(a);
    return false;
  }
  // The value of a gpuArray on the CPU; other values stay as they are.
  // The same for an object of a class that derives from a builtin class: its value of that class.
  static Array hostValue(const Array& a) {
    if constexpr (Config::classdef)
      if (const ClassInfo* c = classOf(a))
        if (c->hasBase) return baseValue(a);
    if constexpr (Config::gpu) return internal::GpuArrayObject<Config>::host(a);
    return a;
  }
  static Values onGpu(Values v) {
    for (Array& a : v)
      if (isArithmeticClass(a.classId()) && !a.is(ClassId::Char)) a = internal::GpuArrayObject<Config>::wrap(a);
    return v;
  }

  // Where the search for a function starts: for a call in the code of a program with the functions of its file and its
  // private folder, and for obj.method() and conversions with the methods.
  enum class SearchFrom { File, Methods, Functions };
  Values callFunction(const std::string& name, Values& args, int nargout, SourceLoc loc,
                      SearchFrom from = SearchFrom::Methods);
  // Whether the running function has a local, nested or private function with this name.
  bool inOwnFile(const std::string& name);
  // The files in the private folder of a function by their names, or null when it has no file.
  const std::unordered_map<std::string, std::string>* privateFiles(UserFunction& f);
  // A function of the library with an argument whose object holds an array; false when the object leaves the call to
  // it.
  bool callArrayObject(const std::string& name, Values& args, int nargout, SourceLoc loc, Values& out);

  // ---- classes ----

  static ClassInfo* classOf(const Array& a) {
    internal::ClassObject* o = objectOf(a);
    return o ? static_cast<ClassInfo*>(o->classOf(a.template data<ObjectPtr>())) : nullptr;
  }
  // Objects with dynamic properties have a description of their own, but still the same class.
  static bool sameClass(const ClassInfo* a, const ClassInfo* b) {
    return a == b || (a && b && a->origin() == b->origin());
  }
  // Whether the object a can be in an array of class c as it is. Raises an error when one of the two classes allows
  // other classes in an array, but not this one, and a has no method that converts it.
  bool joins(const ClassInfo& c, const Array& a) {
    const ClassInfo* k = classOf(a);
    if (k && (sameClass(k, &c) || k->sharedWith(c))) return true;
    if (a.is(ClassId::Object) && !a.isEmpty() && (!c.mixers.empty() || (k && !k->mixers.empty())) &&
        !(k && hasMethod(a, c.name)))
      internal::raise("Objects of class " + c.name + " and " + a.className() + " cannot be in one array",
                      "Eigenkleid:class:heterogeneousArray");
    return false;
  }
  static Array classArray(Dims d, std::vector<ObjectPtr> v) {
    return Array::make(ClassId::Object, std::move(d), std::move(v));
  }

  [[noreturn]] static void badClass(const std::string& cls, const std::string& why) {
    internal::raise("Invalid definition of class '" + cls + "': " + why, "Eigenkleid:class:invalidDefinition");
  }
  static bool isAccessAttribute(const std::string& n) { return n == "Access" || n == "GetAccess" || n == "SetAccess"; }
  // Attribute names, flag values and combinations.
  static void checkAttributes(const std::string& cls, const std::vector<syntax::Attribute>& attrs,
                              const std::set<std::string>& known, bool strict);
  static std::vector<const Expr*> listItems(const Expr* e);
  // Rules for the definition as a whole that do not need the superclasses.
  static void checkDefinition(const syntax::ClassDef& d, const std::string& cls, bool inFolder);

  static bool attributeFlag(const syntax::Attribute& a);
  static bool hasAttribute(const std::vector<syntax::Attribute>* attrs, const char* name);

  static std::vector<std::string> savedNames(const ClassInfo& c);
  void setSaved(Array& object, size_t k, const Array& value);

  // Descriptions of classes, in InterpreterMeta.h.
  std::shared_ptr<internal::MetaObject> metaObject(const char* kind, const std::string& name,
                                                   const std::vector<syntax::Attribute>* attrs);
  static Array metaArray(const char* kind, std::vector<ObjectPtr> items);
  static bool isBuiltinObjectClass(const std::string& name);
  // The names of the functions, or of the classes, that a source of the library defines, without parsing it.
  static std::vector<std::string> namesIn(const std::string& source, bool classes);
  static internal::Toolbox::Functions listLibrary();
  // The file of a function; one of the library has a virtual file.
  std::string fileOf(const UserFunction& f) const {
    if (f.cls && f.file.empty()) return m_scriptClasses.count(f.cls->name) ? libraryFile(f.cls->name) : "";
    return f.library ? libraryFile(f.def->name) : f.file;
  }
  Array metaclass(const std::string& name, const std::shared_ptr<ClassInfo>& c);
  Array metaAccess(const Access& a);
  std::vector<ObjectPtr> metaProperties(const std::shared_ptr<ClassInfo>& c);
  std::vector<ObjectPtr> metaProperties(const ObjectPtr& example);
  std::vector<ObjectPtr> metaMethods(const std::string& name, const std::shared_ptr<ClassInfo>& c);
  std::vector<ObjectPtr> metaEvents(const std::shared_ptr<ClassInfo>& c);
  Array metaPackageOf(const std::string& name);
  static std::vector<std::pair<std::string, std::shared_ptr<Property>>> orderedProperties(const ClassInfo& c);
  static void addClassNames(const Expr* e, std::set<std::string>& out);
  static Access accessOf(const syntax::Attribute& a);

  std::shared_ptr<ClassInfo> classByName(const std::string& name) {
    Resolved r = resolve(name);
    if (r.kind == Resolved::Class) return r.cls;
    auto s = m_structClasses.find(name);
    return s == m_structClasses.end() ? nullptr : s->second.back();
  }
  // The class of class(struct, name, parents...), called in the constructor @name/name.m.
  std::shared_ptr<ClassInfo> structClass(const std::string& name, const std::vector<std::string>& fields,
                                         const std::vector<std::shared_ptr<ClassInfo>>& parents, UserFunction& ctor);
  static std::vector<std::string> ownFields(const ClassInfo& c);
  // The superclass with this name, also an indirect one.
  static std::shared_ptr<ClassInfo> superOf(const ClassInfo& c, const std::string& name);
  // The class of this interpreter that corresponds to one of another interpreter.
  std::shared_ptr<ClassInfo> ownClass(const ClassInfo& c);
  // The part of an object that belongs to a parent made with class(struct, name).
  std::shared_ptr<ClassInfo> parentClass(const ClassInfo& c, const std::string& name) const;
  static Array parentPart(const Array& a, const std::shared_ptr<ClassInfo>& parent);
  void setParentPart(Array& a, const ClassInfo& parent, const Array& value);

  // Whether an inherited property gets its own place: a private property never hides one of another class.
  static bool addsProperty(const ClassInfo& c, const std::string& name, const Property& p);
  // The position of a property for the running code: a private property of its own class comes first.
  int propertyIndex(const ClassInfo& c, const std::string& name) const;

  // Builds the data of a class from its definition; superclasses are loaded first.
  std::shared_ptr<ClassInfo> defineClass(std::shared_ptr<const syntax::Program> prog, const syntax::ClassDef& def,
                                         const std::string& name, const std::string& file);

  // Two superclasses must not give different members of one name, unless the class has its own.
  void checkInheritance(ClassInfo& c);

  std::shared_ptr<UserFunction> methodFile(ClassInfo& c, const std::string& name);
  // The method of a class or of its superclasses, or nullptr.
  const Method* methodOf(ClassInfo& c, const std::string& name);
  // Whether method a belongs to a class that derives from the class of method b.
  static bool overrides(const Method& a, const Method& b) {
    return a.fn && b.fn && a.fn->cls && b.fn->cls && a.fn->cls != b.fn->cls &&
           a.fn->cls->ancestors.count(b.fn->cls->name) > 0;
  }
  void collectMethodNames(ClassInfo& c, std::set<std::string>& names);
  bool hasAbstractMethod(ClassInfo& c);

  // Whether methods of class a have priority over those of class b.
  static bool dominates(const ClassInfo& a, const ClassInfo& b) {
    return a.inferior.count(b.name) || b.superior.count(a.name);
  }
  // The value of the builtin superclass: of an object, or the values of the members in an array of an enumeration.
  static Array baseValue(const Array& a);
  // An object as a value of a builtin class, by the method with its name or from the builtin superclass.
  Array convertedObject(const Array& a, const std::string& name);
  // An object like a with another value of the builtin superclass. A class with properties must define this itself.
  Array withBase(const Array& a, Array value, const char* what);
  // Whether a is one object that holds an array of a builtin class.
  static bool wraps(const Array& a) {
    const ClassInfo* c = classOf(a);
    return c && c->wraps;
  }
  // Builtin functions that get an enumeration member itself instead of its numeric value.
  static const std::set<std::string>& objectBuiltins();
  // The same for an object that holds an array of a builtin class.
  static const std::set<std::string>& wrapperBuiltins();
  static void requireBody(const Method& m, const std::string& name) {
    if (m.abstract) internal::raise("Method '" + name + "' is abstract", "Eigenkleid:class:abstractMethod");
    if (!m.fn) internal::raise("Method '" + name + "' is declared but not defined", "Eigenkleid:class:noMethodBody");
  }
  // The class whose code is running, or nullptr.
  ClassInfo* currentClass() const { return frame().scope ? frame().scope->cls : nullptr; }
  // Whether a method of the class of an object, or of one of its superclasses, is running. Such code indexes the object
  // without its subsref and subsasgn methods.
  bool insideClass(const ClassInfo& c) const {
    ClassInfo* now = currentClass();
    return now && c.ancestors.count(now->name);
  }
  bool hasAccess(const Access& a, ClassInfo* owner);
  bool isLibraryClass(const ClassInfo& c) const { return c.file.empty() && m_scriptClasses.count(c.name) > 0; }
  void checkAccess(const Access& a, ClassInfo* owner, const char* what, const std::string& name);
  bool runningFunction(const UserFunction* f) const { return frame().fn == f; }

  bool isKnownClass(const std::string& n) {
    return n.compare(0, 7, "matlab.") == 0 || n == "numeric" || n == "float" || n == "integer" || n == "handle" ||
           n == "datetime" || n == "duration" || n == "onCleanup" || n == "any" || hasFunction(n);
  }
  // The value a property has before it is assigned; computed once for each class.
  const Array& defaultValue(Property& p);
  void validateProperty(Property& p, Array& v) {
    validateArgument(*p.decl, v);
    if (p.inherited) validateArgument(*p.inherited, v);
  }
  // Runs f in a new workspace with the names of the class file, for default values and validation.
  template <typename F>
  void inPropertyFrame(Property& p, const Array* value, F&& f) {
    if (!p.owner->fileScope) {
      p.owner->fileScope = std::make_shared<UserFunction>();
      p.owner->fileScope->cls = p.owner;
      p.owner->fileScope->file = p.owner->file;
      p.owner->fileScope->owner = p.owner->owner;
      p.owner->fileScope->locals = p.owner->fileFunctions;
      lookupChanged();
    }
    auto w = std::make_shared<Frame>();
    w->scope = p.owner->fileScope.get();
    if (value) w->vars[p.decl->name] = *value;
    FrameGuard g(*this, w);
    ProgramGuard pg(*this, p.owner->owner);
    f();
  }

  std::shared_ptr<internal::ClassObject> cloneObject(const internal::ClassObject& o);
  // An object with the default values, before its constructor runs.
  Array newObject(const std::shared_ptr<ClassInfo>& c);
  Array construct(ClassInfo& c, Values& args) { return construct(c, args, 1)[0]; }
  // The object, followed by the other outputs of the constructor.
  Values construct(ClassInfo& c, Values& args, int nargout);
  void runConstructor(ClassInfo& c, Array& o, Values& args, int nargout = 1, Values* more = nullptr);
  // obj@Super(args) in a constructor, or method@Super(obj, args) in a method.
  void superCall(const syntax::SuperRefExpr* e, Values& args, int nargout, Values& out);
  Values superBuiltin(const std::string& name, Values& args, int nargout) {
    const Builtin* b = findBuiltin(name);
    if (!b) internal::raise("The superclass has no method '" + name + "'", "Eigenkleid:class:noSuchMethod");
    return (*b)(*this, args, nargout);
  }
  // The members are made together, in the order of the definition, when the class is first used.
  Array enumMember(ClassInfo& c, const std::string& name);
  Array makeMember(ClassInfo& c, const std::string& name);
  // An object or another value as an object of class c, by its method with the name of c or by the constructor.
  Array asClass(ClassInfo& c, const Array& a) {
    Values from{a};
    if (classOf(a) && hasMethod(a, c.name)) return callFunction(c.name, from, 1, SourceLoc()).at(0);
    return construct(c, from);
  }
  // The members with these names or numbers.
  Array enumValues(ClassInfo& c, const Array& v, bool anyCase = false);
  // The number of each member, or its position in the definition, and the members for such codes.
  static Array enumCodes(const ClassInfo& c, const Array& a);
  Array enumFromCodes(ClassInfo& c, const Array& a);
  // Functions that compare members by name or order; false when the call is another one.
  bool enumCall(const std::string& name, Values& args, int nargout, SourceLoc loc, Values& out);
  // Objects with a char method as text, for the conversions of sprintf.
  void textArguments(Values& args);
  // Comparisons of members and of handles; false for other operands.
  bool compareObjects(syntax::Op op, const Array& a, const Array& b, Array& out);
  static void setBase(ClassInfo& c, internal::ClassObject& o, const Array& v);
  // obj@double(args) for the object o that a constructor makes.
  void setBase(ClassInfo& c, Array& o, const Values& args);

  // Class.member: a constant property, a static method or an enumeration member; first moves past the used steps.
  Values staticMember(ClassInfo& c, const std::vector<const syntax::IndexExpr*>& steps, size_t& first, int nargout);

  void checkValid(const internal::ClassObject& o) {
    if (o.deleted) internal::raise("Invalid or deleted object", "Eigenkleid:class:invalidHandle");
  }
  Array getProperty(const Array& v, int k);
  // Class.empty(sizes...)
  Array emptyObject(ClassInfo& c, const Values& args);

  // The steps from k on as the subscript structure of subsref and subsasgn.
  Array subscriptStruct(const Array& v, const std::vector<const syntax::IndexExpr*>& steps, size_t k);

  static bool usesEnd(const std::vector<syntax::ExprPtr>& args);
  // One or more index steps on an object; k moves to the last step used.
  // True when step k of a chain still applies to the object that subsref or subsasgn got.
  bool plainStep(const std::vector<const syntax::IndexExpr*>& steps, size_t k) const {
    return frame().plainIndex && std::all_of(steps.begin(), steps.begin() + std::ptrdiff_t(k),
                                             [](const auto* s) { return s->type == syntax::IndexType::Paren; });
  }
  Values objectStep(const Array& v, const std::vector<const syntax::IndexExpr*>& steps, size_t& k, int nargout);

  // x(n) = object for builtin objects that can be in arrays, such as futures.
  static size_t firstNew(const Array& t, Eigen::Index before);
  bool assignPlainObject(Array& t, const syntax::IndexExpr* x, bool element, const Array& rhs);
  // Assigns through the steps from k on to an object of a class; false when t and rhs are not such objects.
  bool assignObject(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k, Array& rhs);
  bool assignBehindHandle(Array value, const std::vector<const syntax::IndexExpr*>& steps, size_t k, Array& rhs);
  // True when the subscripts from step k on mention the assigned variable, or call a function that could reach it.
  bool mentionsRoot(const std::vector<const syntax::IndexExpr*>& steps, size_t k);
  // The object in t for changing its values: a handle object itself, else an object that nothing else refers to.
  internal::ClassObject& ownObject(Array& t);

  // self is the object that a constructor starts with.
  Values callUser(UserFunction& uf, Values& args, int nargout, std::shared_ptr<Frame> outer = nullptr,
                  Array* self = nullptr);

  void collectOutputs(const syntax::FunctionDef& d, int nargout, size_t no, bool varargout, int fewest, Values& out);

  // Input arguments blocks: default values, then the class, size and validator checks of each positional argument.
  void applyArgumentDefaults(const syntax::FunctionDef& d);

  // The value as one of the class with this name; false when there is no conversion.
  bool convertTo(const std::string& name, Array& v, SourceLoc loc);
  void validateArgument(const syntax::Declaration& decl, Array& v);

  Values callHandle(const HandlePtr& h, Values& args, int nargout);

  void tick(SourceLoc loc) {
    if (m_maxIterations && ++m_iterations > m_maxIterations)
      throw Error("Loop iteration limit exceeded", loc, "Eigenkleid:iterationLimit");
  }

  // ---- statements ----

  Flow execBlock(const syntax::Block& b);

  void show(const std::string& name, const Array& v);

  void setAns(const Array& v, bool printIt) {
    varRef("ans") = v;
    noteLast("ans");
    if (printIt) show("ans", v);
  }

  Flow exec(const syntax::Stmt& s);

  Array errorValue(const std::string& msg, const std::string& id);

  // True when the value is not empty and all elements are nonzero, for if, while, && and ||.
  bool condition(const Expr* e) {
    if (Scalar v; plainScalar(e, v) && !std::isnan(v.value)) return v.value != 0;
    return O::isTrue(hostValue(evalExpr(e)));
  }
  // The value of an expression that has only real scalars, elements of real arrays, and operators of arithmetic and
  // comparison, without arrays in between. False when it has anything else, also when it would be an error: then
  // nothing happened, and the general evaluation does it. The number of steps has a limit, because the general
  // evaluation tries this again for the parts of an expression.
  struct Scalar {
    double value = 0;
    bool logical = false;
    Array array() const { return logical ? Array::logical(value != 0) : Array::scalar(value); }
  };
  struct ScalarEnd {
    const Dims* dims = nullptr;  // of the array around, for 'end'
    size_t k = 0, n = 0;
  };
  bool plainScalar(const Expr* e, Scalar& v) {
    if (e->kind != EK::Binary && e->kind != EK::Index && e->kind != EK::Unary) return false;
    int steps = 24;
    return scalarValue(e, v, steps, ScalarEnd());
  }
  bool scalarValue(const Expr* e, Scalar& v, int& steps, const ScalarEnd& end);
  static bool scalarOp(Op op, double x, double y, Scalar& v);
  // The value of the condition of if or while, where & and | skip the right side when a scalar on the left decides.
  Array conditionValue(const Expr* e);

  // One worker runs the body. Variables set in it are Composite values afterwards: x{1} is the value of worker 1.
  // The code of a parfor or spmd body with the variables it needs.
  struct RemoteCode {
    const syntax::Block* body = nullptr;
    std::shared_ptr<const syntax::Program> program;
    const UserFunction* scope = nullptr;
    bool inFunction = false;
    int nargin = 0, nargout = 0;
    std::map<std::string, Array> vars;
    std::vector<std::string> imports;
  };
  static bool isBound(const Array& a) {
    return a.is(ClassId::Cell) || a.is(ClassId::Struct) || a.is(ClassId::Object) || a.is(ClassId::FunctionHandle);
  }
  struct Port {
    bool import = false, cyclic = false;
    std::map<const HandleObject*, ObjectPtr> seen;  // the copies
    std::set<const HandleObject*> open;             // objects whose values are being copied
    std::vector<ObjectPtr> nodes;                   // copies that can refer to themselves
  };
  Array portValue(const Array& a, Port& port);
  std::shared_ptr<UserFunction> ownFunction(const UserFunction& f);
  RemoteCode remoteCode(const syntax::Block& body, const std::set<std::string>& names);
  template <typename F>
  void inRemoteFrame(const RemoteCode& c, F&& f);
  void finishOnPool(std::atomic<int>& left, const std::shared_ptr<std::atomic<bool>>& stop);
  bool canRunRemotely(const std::set<std::string>& used) const;
  bool parallelFor(const syntax::ForStmt& x);
  bool parallelSpmd(const syntax::SpmdStmt& x, const std::set<std::string>& used,
                    const std::set<std::string>& assigned);
  static void mergeSlice(Array& target, Array& slice, const std::vector<std::vector<Eigen::Index>>& at);

  Flow execSpmd(const syntax::SpmdStmt& s);
  static void collectAssigned(const syntax::Block& b, std::set<std::string>& names);

  void execAssign(const syntax::AssignStmt& a);

  // One element of a multiple assignment; steps is empty when lhs is assigned as a whole.
  struct Target {
    const Expr* lhs;
    std::vector<const syntax::IndexExpr*> steps;
  };
  // Adds the targets of lhs. A comma-separated list target gives one target for each element and returns true; parts
  // owns the index expressions made for them.
  bool expandTarget(const Expr* lhs, std::vector<Target>& out, std::vector<syntax::ExprPtr>& parts);

  // The target with the values of its subscripts and field names, when functions can run in them; else null.
  syntax::ExprPtr evaluatedTarget(const Expr* lhs);

  static std::string rootName(const Expr* e) {
    while (e->kind == EK::Index) e = static_cast<const syntax::IndexExpr*>(e)->base.get();
    if (e->kind != EK::Ident) internal::raise("Invalid assignment target");
    return static_cast<const syntax::IdentExpr*>(e)->name;
  }

  void assignTo(const Expr* lhs, Array rhs, bool printIt);

  // The name in x.name or x.(name); for some objects, such as tables, a number stands for the name at that place.
  std::string fieldName(const syntax::IndexExpr* x, const HandleObject* of = nullptr);

  static bool isDeletion(const Array& v) {
    return v.is(ClassId::Double) && v.ndims() == 2 && v.rows() == 0 && v.cols() == 0;
  }

  // Only a literal empty value deletes elements: x(k) = [], but not x(k) = y with an empty y.
  bool erases(const Array& v) const { return m_erases && isDeletion(v); }

  static bool isLiteralEmpty(const Expr* e) {
    if (e->kind == EK::Char || e->kind == EK::String) return static_cast<const syntax::StringExpr*>(e)->value.empty();
    return e->kind == EK::Matrix && static_cast<const syntax::MatrixExpr*>(e)->rows.empty();
  }

  static Array& fieldSlot(Array& s, size_t elem, const std::string& name);

  // Linear position of the single element that subs select, growing t with an empty element when needed.
  size_t elementFor(Array& t, const std::vector<internal::Subscript>& subs, const Array& filler);

  // x(rows, :) = [] for an object with rows.
  static void eraseRows(Array& x, std::vector<internal::Subscript> subs);

  // The subscripts and field names of an assignment. When they can call functions, they are evaluated before the
  // variable changes, because a function can change the same variable; the steps from an object on are not ready.
  struct ReadySteps {
    struct Step {
      bool done = false;
      std::vector<internal::Subscript> subs;
      std::string name;
    };
    std::vector<Step> steps;
    bool ready(size_t k) const { return k < steps.size() && steps[k].done; }
  };
  // The values that contain the target of an assignment.
  struct Container {
    Array& value;
    const Container* outer;
  };
  bool callsNothing(const Expr* e);
  ReadySteps readySteps(const std::string& name, const std::vector<const syntax::IndexExpr*>& steps, const Array& rhs);
  // known is the variable when it exists.
  void assignVar(const std::string& name, const std::vector<const syntax::IndexExpr*>& steps, Array& rhs,
                 Array* known = nullptr);
  void assignPath(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k, Array& rhs,
                  ReadySteps* ready = nullptr, const Container* outer = nullptr);
  void assignPinned(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k, Array& rhs,
                    ReadySteps* ready, const Container* outer);
  // x(subs) = rhs, where one object holds all elements of x or of rhs; false for other values.
  bool assignArrayObject(Array& t, const std::vector<const syntax::IndexExpr*>& steps, size_t k, Array& rhs,
                         ReadySteps* ready);

  Flow execFor(const syntax::ForStmt& x);

  bool caseMatches(const Array& subject, const Array& c);

  Flow execSwitch(const syntax::SwitchStmt& x);

  // ---- expressions ----

  static Eigen::Index rangeCount(double start, double step, double stop, double limit = maxElements());

  static Array integerLiteral(const syntax::IntLiteral& lit);

  Array range(const syntax::RangeExpr* r);
  static Array colon(const Array& a, const Array& st, const Array& b);
  // The range a:st:b of class int64 or uint64.
  template <typename T>
  static Array int64Range(const Array& a, const Array& st, const Array& b);

  Array evalExpr(const Expr* e);
  // An operand of an operator: a list of values, as c{:} can give, is an error.
  Array operandOf(const Expr* e);
  Array unary(const syntax::UnaryExpr* u, const Array& v);

  Array binaryChain(const syntax::BinaryExpr* b);

  // Operators with strings: concatenation with '+' and comparisons.
  Array binary(Op op, const Array& a, const Array& b);

  template <typename F>
  Array withConditionWarning(Op op, bool single, F&& f);
  Array stringBinary(Op op, const Array& a, const Array& b);

  Array matrix(const syntax::MatrixExpr* m);
  // Concatenation, by the horzcat or vertcat method when an item is an object that has it.
  Array concat(int dim, Values& items);

  Array cellLiteral(const syntax::MatrixExpr* m);

  // Evaluates an expression that may produce a comma-separated list and appends its values.
  void evalMulti(const Expr* e, Values& out, int nargout);

  // Function arguments: comma-separated lists expand; 'end' refers to the enclosing index, if any.
  void evalArgs(const std::vector<syntax::ExprPtr>& in, Values& args);
  // Gives int64(...) and uint64(...) the exact value of a literal that double cannot hold.
  void exactLiteral(const std::string& name, const std::vector<syntax::ExprPtr>& in, Values& args);

  std::vector<internal::Subscript> subscripts(const std::vector<syntax::ExprPtr>& in, const Dims& dims,
                                              const HandleObject* names = nullptr);

  void evalIndex(const syntax::IndexExpr* x, Values& out, int nargout);

  // Applies the index steps from first on to the value in cur.
  void evalSteps(const std::vector<const syntax::IndexExpr*>& steps, size_t first, Values& cur, Values& out,
                 int nargout);

  Array anonHandle(const syntax::AnonFnExpr* a);

  friend void registerLibrary<Config>(Interpreter<Config>&);
};

using InterpreterXd = Interpreter<DefaultConfig>;

}  // namespace Eigenkleid

#include "InterpreterCall.h"
#include "InterpreterClass.h"
#include "InterpreterEnum.h"
#include "InterpreterMeta.h"
#include "InterpreterSave.h"
#include "InterpreterExec.h"
#include "InterpreterEval.h"
#include "Library.h"

#endif
