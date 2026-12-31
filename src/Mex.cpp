// Eigenkleid: the C interface for MEX files, on arrays that are converted at the start and the end of each call.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/Mex.h"

#include "Eigenkleid/mex/mex.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <mutex>
#include <unordered_set>
#include <dlfcn.h>

using Eigenkleid::Array;
using Eigenkleid::ClassId;
using Eigenkleid::Error;
using Dims = std::vector<mwSize>;

// The data is in re and im (separate), or in ic (interleaved) after a function of that layout asked for it.
struct mxArray_tag {
  enum Kind { Dense, Sparse, Cell, Struct, Opaque } kind = Dense;
  ClassId cls = ClassId::Double;
  bool complex = false;
  Dims dims{0, 0};
  void *re = nullptr, *im = nullptr, *ic = nullptr;
  bool borrowed = false;  // re belongs to source
  Array source;           // an input array, or the value of an opaque array
  mwIndex *ir = nullptr, *jc = nullptr;
  mwSize nzmax = 0;
  std::vector<mxArray*> items;  // cells, or fields.size() values for each element
  std::vector<std::string> fields;
  bool attached = false;  // an input, or an element of another array
  std::string name;       // of an opaque class
};

namespace {

[[noreturn]] void fail(const std::string& msg, const std::string& id) {
  throw Error(msg, Eigenkleid::SourceLoc(), "Eigenkleid:mex:" + id);
}

struct Module {
  std::string path, name;
  void* library = nullptr;
  void (*entry)(int, mxArray**, int, const mxArray**) = nullptr;
  std::vector<void (*)()> atExit;
  int locks = 0, running = 0;
  bool closed = false;
  std::recursive_mutex mutex;
};

// The memory and the arrays that one call made and did not give away.
struct Context {
  Eigenkleid::mex::Host* host;
  Module* module;
  Context* outer;
  std::unordered_set<void*> blocks;
  std::unordered_set<mxArray*> arrays;
  bool trap = false;
};
thread_local Context* t_context = nullptr;

Context& context() {
  if (!t_context) fail("This function can be called only from a running MEX function", "noContext");
  return *t_context;
}

void* allocate(size_t n, size_t size) {
  if (size && n > std::numeric_limits<size_t>::max() / size) fail("Out of memory", "noMemory");
  void* p = std::calloc(std::max<size_t>(n, 1), std::max<size_t>(size, 1));
  if (!p) fail("Out of memory", "noMemory");
  return p;
}

mwSize count(const Dims& d) {
  mwSize n = 1;
  for (mwSize x : d) n *= x;
  return n;
}
Dims normalized(const mwSize* d, mwSize n) {
  Dims r(d, d + n);
  while (r.size() < 2) r.push_back(1);
  while (r.size() > 2 && r.back() == 1) r.pop_back();
  return r;
}

size_t realSize(ClassId c) {
  switch (c) {
    case ClassId::Double:
    case ClassId::Int64:
    case ClassId::UInt64:
      return 8;
    case ClassId::Single:
    case ClassId::Int32:
    case ClassId::UInt32:
      return 4;
    case ClassId::Char:
    case ClassId::Int16:
    case ClassId::UInt16:
      return 2;
    case ClassId::Logical:
    case ClassId::Int8:
    case ClassId::UInt8:
      return 1;
    default:
      return sizeof(void*);
  }
}
// Elements in the data of a: the stored ones of a sparse matrix.
mwSize storedCount(const mxArray* a) { return a->kind == mxArray::Sparse ? a->nzmax : count(a->dims); }

mxArray* track(mxArray* a) {
  if (t_context) t_context->arrays.insert(a);
  return a;
}
void untrack(mxArray* a) {
  if (t_context) t_context->arrays.erase(a);
}
void giveAway(void* p) {
  if (t_context) t_context->blocks.erase(p);
}

void destroy(mxArray* a) {
  if (!a) return;
  if (!a->borrowed) std::free(a->re);
  std::free(a->im);
  std::free(a->ic);
  std::free(a->ir);
  std::free(a->jc);
  for (mxArray* x : a->items) destroy(x);
  delete a;
}

// ---- layout of complex data ----

template <typename R>
void split(mxArray* a) {
  const mwSize n = storedCount(a);
  auto *re = static_cast<R*>(allocate(n, sizeof(R))), *im = static_cast<R*>(allocate(n, sizeof(R)));
  const R* z = static_cast<const R*>(a->ic);
  for (mwSize k = 0; z && k < n; ++k) {
    re[k] = z[2 * k];
    im[k] = z[2 * k + 1];
  }
  std::free(a->ic);
  a->ic = nullptr;
  a->re = re;
  a->im = im;
}
template <typename R>
void join(mxArray* a) {
  const mwSize n = storedCount(a);
  R* z = static_cast<R*>(allocate(2 * n, sizeof(R)));
  const R *re = static_cast<const R*>(a->re), *im = static_cast<const R*>(a->im);
  for (mwSize k = 0; k < n; ++k) {
    z[2 * k] = re ? re[k] : R(0);
    z[2 * k + 1] = im ? im[k] : R(0);
  }
  if (!a->borrowed) std::free(a->re);
  std::free(a->im);
  a->borrowed = false;
  a->re = a->im = nullptr;
  a->ic = z;
}
void toSplit(const mxArray* c) {
  mxArray* a = const_cast<mxArray*>(c);
  if (!a->complex || !a->ic) return;
  a->cls == ClassId::Single ? split<float>(a) : split<double>(a);
}
void toInterleaved(const mxArray* c) {
  mxArray* a = const_cast<mxArray*>(c);
  if (!a->complex || a->ic) return;
  a->cls == ClassId::Single ? join<float>(a) : join<double>(a);
}

// ---- conversion ----

mxArray* fromArray(const Array& v) {
  auto* a = new mxArray_tag;
  a->cls = v.classId();
  a->dims.assign(v.dims().begin(), v.dims().end());
  a->complex = v.isComplex();
  if (v.isSparse()) {
    a->kind = mxArray::Sparse;
    v.visitSparse([&](auto tag) {
      using T = decltype(tag);
      const auto& m = v.sparseForMex<T>();
      a->nzmax = std::max<mwSize>(mwSize(m.nonZeros()), 1);
      a->ir = static_cast<mwIndex*>(allocate(a->nzmax, sizeof(mwIndex)));
      a->jc = static_cast<mwIndex*>(allocate(size_t(m.cols()) + 1, sizeof(mwIndex)));
      T* x = static_cast<T*>(allocate(a->nzmax, sizeof(T)));
      mwIndex k = 0;
      for (Eigen::Index c = 0; c < m.outerSize(); ++c) {
        for (typename Eigenkleid::SparseStorage<T>::InnerIterator it(m, c); it; ++it, ++k) {
          a->ir[k] = mwIndex(it.row());
          x[k] = it.value();
        }
        a->jc[c + 1] = k;
      }
      (a->complex ? a->ic : a->re) = x;
      return 0;
    });
    return a;
  }
  switch (v.classId()) {
    case ClassId::Cell:
      a->kind = mxArray::Cell;
      for (const Array& x : v.data<Array>()) a->items.push_back(fromArray(x));
      break;
    case ClassId::Struct:
      a->kind = mxArray::Struct;
      a->fields = v.structData().fields;
      for (const Array& x : v.structData().values) a->items.push_back(fromArray(x));
      break;
    case ClassId::FunctionHandle:
    case ClassId::String:
    case ClassId::Object:
      a->kind = mxArray::Opaque;
      a->source = v;
      a->name = v.className();
      break;
    default:
      v.visitArithmetic([&](auto tag) {
        using T = decltype(tag);
        const std::vector<T>& d = v.data<T>();
        if constexpr (Eigenkleid::internal::is_complex<T>::value) {
          a->ic = allocate(d.size(), sizeof(T));
          std::memcpy(a->ic, d.data(), d.size() * sizeof(T));
        } else if (!d.empty()) {
          a->source = v;
          a->re = const_cast<T*>(v.data<T>().data());
          a->borrowed = true;
        }
        return 0;
      });
  }
  for (mxArray* x : a->items)
    if (x) x->attached = true;
  if (!a->re && !a->ic && a->kind == mxArray::Dense) a->re = allocate(0, 0);
  return a;
}

Array toArray(const mxArray* a) {
  if (!a) return Array();
  Eigenkleid::Dims dims(a->dims.begin(), a->dims.end());
  const size_t n = count(a->dims);
  switch (a->kind) {
    case mxArray::Opaque:
      return a->source;
    case mxArray::Cell: {
      std::vector<Array> v(n);
      for (size_t k = 0; k < n && k < a->items.size(); ++k) v[k] = toArray(a->items[k]);
      return Array::make(ClassId::Cell, dims, std::move(v));
    }
    case mxArray::Struct: {
      Array s = Array::structArray(dims, a->fields);
      auto& v = s.mutableStruct().values;
      for (size_t k = 0; k < v.size() && k < a->items.size(); ++k) v[k] = toArray(a->items[k]);
      return s;
    }
    case mxArray::Sparse: {
      toInterleaved(a);
      const auto build = [&](auto tag) {
        using T = decltype(tag);
        const T* x = static_cast<const T*>(a->complex ? a->ic : a->re);
        std::vector<Eigen::Triplet<T, Eigen::Index>> t;
        for (mwSize c = 0; c < a->dims[1]; ++c)
          for (mwIndex k = a->jc[c]; k < a->jc[c + 1]; ++k) {
            if (k >= a->nzmax || a->ir[k] >= a->dims[0]) fail("The sparse output has invalid indices", "badSparse");
            t.emplace_back(Eigen::Index(a->ir[k]), Eigen::Index(c), x[k]);
          }
        Eigenkleid::SparseStorage<T> m(dims[0], dims[1]);
        Eigenkleid::internal::assembleSparse(m, t);
        return Array::sparseFromMex(a->cls, std::move(m));
      };
      if (a->cls == ClassId::Logical) return build(uint8_t());
      return a->complex ? build(std::complex<double>()) : build(double());
    }
    default:
      break;
  }
  if (a->borrowed && a->source.dims() == dims && a->re == a->source.visitArithmetic([&](auto tag) {
        return static_cast<const void*>(a->source.data<decltype(tag)>().data());
      }))
    return a->source;
  toInterleaved(a);
  Array r = Array::zeros(a->cls, dims, a->complex);
  r.visitArithmetic([&](auto tag) {
    using T = decltype(tag);
    const void* p = a->complex ? a->ic : a->re;
    if (p && n) std::memcpy(static_cast<void*>(r.mutableData<T>().data()), p, n * sizeof(T));
    return 0;
  });
  return r;
}

mxArray* duplicate(const mxArray* a) {
  auto* b = new mxArray_tag(*a);
  const auto copy = [](const void* p, size_t n, size_t size) -> void* {
    if (!p) return nullptr;
    void* q = allocate(n, size);
    if (n) std::memcpy(q, p, n * size);
    return q;
  };
  const size_t n = storedCount(a), size = realSize(a->cls);
  if (a->kind == mxArray::Dense || a->kind == mxArray::Sparse) {
    b->re = copy(a->re, n, size);
    b->im = copy(a->im, n, size);
    b->ic = copy(a->ic, n, 2 * size);
    b->ir = static_cast<mwIndex*>(copy(a->ir, n, sizeof(mwIndex)));
    b->jc = static_cast<mwIndex*>(copy(a->jc, a->dims[1] + 1, sizeof(mwIndex)));
    b->borrowed = false;
    b->source = Array();
  }
  for (mxArray*& x : b->items)
    if (x) {
      x = duplicate(x);
      x->attached = true;
    }
  b->attached = false;
  return b;
}

// ---- modules ----

struct Registry {
  std::mutex mutex;
  std::map<std::string, std::shared_ptr<Module>> modules;
};
// Never destroyed, because exit functions use it at the end of the program.
Registry& registry() {
  static Registry* r = new Registry;
  return *r;
}

void runExitFunctions(Module& m) {
  std::vector<void (*)()> f;
  f.swap(m.atExit);
  for (size_t k = f.size(); k-- > 0;) {
    try {
      f[k]();
    } catch (const std::exception& e) {
      std::fprintf(stderr, "Error in the exit function of %s: %s\n", m.name.c_str(), e.what());
    }
  }
}
void atProgramEnd() {
  for (auto& m : registry().modules) runExitFunctions(*m.second);
}

std::shared_ptr<Module> load(const std::string& path) {
  std::lock_guard<std::mutex> lock(registry().mutex);
  std::shared_ptr<Module>& m = registry().modules[path];
  if (m) return m;
  auto n = std::make_shared<Module>();
  n->path = path;
  n->name = std::filesystem::path(path).stem().string();
  n->library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!n->library) {
    const char* why = dlerror();
    registry().modules.erase(path);
    fail("Invalid MEX file '" + path + "': " + (why ? why : "unknown error"), "invalidFile");
  }
  n->entry = reinterpret_cast<decltype(n->entry)>(dlsym(n->library, "mexFunction"));
  if (!n->entry) {
    dlclose(n->library);
    registry().modules.erase(path);
    fail("Invalid MEX file '" + path + "': it has no function mexFunction", "noFunction");
  }
  // Registered after each load, so that it runs before the destructors of the library.
  std::atexit(atProgramEnd);
  m = n;
  return n;
}

std::string formatted(const char* fmt, va_list args) {
  va_list again;
  va_copy(again, args);
  const int n = std::vsnprintf(nullptr, 0, fmt, args);
  std::string s(size_t(std::max(n, 0)) + 1, '\0');
  std::vsnprintf(&s[0], s.size(), fmt, again);
  va_end(again);
  s.pop_back();
  return s;
}

}  // namespace

namespace Eigenkleid {
namespace mex {

std::vector<Array> call(const std::string& file, Host& host, const std::vector<Array>& args, int nargout) {
  std::shared_ptr<Module> m;
  std::unique_lock<std::recursive_mutex> lock;
  do {
    m = load(file);
    lock = std::unique_lock<std::recursive_mutex>(m->mutex);
  } while (m->closed);
  struct Running {
    Context c;
    std::vector<mxArray*> inputs;
    explicit Running(Eigenkleid::mex::Host& h, Module& mod) : c{&h, &mod, t_context, {}, {}, false} {
      t_context = &c;
      ++mod.running;
    }
    ~Running() {
      --c.module->running;
      t_context = c.outer;
      for (mxArray* a : c.arrays) destroy(a);
      for (mxArray* a : inputs) destroy(a);
      for (void* p : c.blocks) std::free(p);
    }
  } r(host, *m);
  for (const Array& a : args) {
    r.inputs.push_back(fromArray(a));
    r.inputs.back()->attached = true;
  }
  std::vector<const mxArray*> in(r.inputs.begin(), r.inputs.end());
  in.push_back(nullptr);
  // Some functions write outputs that the caller did not ask for; spare places keep this harmless.
  const size_t wanted = size_t(std::max(nargout, 1));
  std::vector<mxArray*> out(wanted + 64, nullptr);
  m->entry(nargout, out.data(), int(args.size()), in.data());
  std::vector<Array> result;
  for (size_t k = 0; k < wanted && out[k]; ++k) result.push_back(toArray(out[k]));
  if (int(result.size()) < nargout)
    fail("One or more output arguments were not assigned during the call of '" + m->name + "'", "outputNotAssigned");
  return result;
}

bool isLoaded(const std::string& file) {
  std::lock_guard<std::mutex> lock(registry().mutex);
  return registry().modules.count(file) > 0;
}
bool isLocked(const std::string& file) {
  std::lock_guard<std::mutex> lock(registry().mutex);
  auto m = registry().modules.find(file);
  return m != registry().modules.end() && m->second->locks > 0;
}
std::vector<std::string> loadedFiles() {
  std::lock_guard<std::mutex> lock(registry().mutex);
  std::vector<std::string> v;
  for (const auto& m : registry().modules) v.push_back(m.first);
  return v;
}

bool unload(const std::string& file) {
  std::shared_ptr<Module> m;
  {
    std::lock_guard<std::mutex> lock(registry().mutex);
    auto it = registry().modules.find(file);
    if (it == registry().modules.end()) return true;
    m = it->second;
  }
  std::unique_lock<std::recursive_mutex> lock(m->mutex, std::try_to_lock);
  if (!lock || m->running || m->locks) return false;
  if (m->closed) return true;
  runExitFunctions(*m);
  std::lock_guard<std::mutex> guard(registry().mutex);
  m->closed = true;
  dlclose(m->library);
  registry().modules.erase(file);
  return true;
}

}  // namespace mex
}  // namespace Eigenkleid

// ---- the C interface ----

namespace {

ClassId classOf(mxClassID id) {
  switch (id) {
    case mxDOUBLE_CLASS:
      return ClassId::Double;
    case mxSINGLE_CLASS:
      return ClassId::Single;
    case mxLOGICAL_CLASS:
      return ClassId::Logical;
    case mxCHAR_CLASS:
      return ClassId::Char;
    case mxINT8_CLASS:
      return ClassId::Int8;
    case mxUINT8_CLASS:
      return ClassId::UInt8;
    case mxINT16_CLASS:
      return ClassId::Int16;
    case mxUINT16_CLASS:
      return ClassId::UInt16;
    case mxINT32_CLASS:
      return ClassId::Int32;
    case mxUINT32_CLASS:
      return ClassId::UInt32;
    case mxINT64_CLASS:
      return ClassId::Int64;
    case mxUINT64_CLASS:
      return ClassId::UInt64;
    default:
      fail("A numeric array of this class cannot be made", "badClass");
  }
}

mxArray* newArray(mxArray::Kind kind, ClassId cls, Dims dims, bool complex) {
  if (complex && !Eigenkleid::isFloatClass(cls)) fail("Complex integer arrays are not supported", "complexInteger");
  double total = 1;
  for (mwSize d : dims) total *= double(d);
  if (total > Eigenkleid::maxElements() && kind != mxArray::Sparse)
    fail("The array exceeds the maximum array size", "sizeLimit");
  auto* a = new mxArray_tag;
  a->kind = kind;
  a->cls = cls;
  a->dims = std::move(dims);
  a->complex = complex;
  return track(a);
}
mxArray* newDense(ClassId cls, Dims dims, bool complex) {
  mxArray* a = newArray(mxArray::Dense, cls, std::move(dims), complex);
  a->re = allocate(count(a->dims), realSize(cls));
  if (complex) a->im = allocate(count(a->dims), realSize(cls));
  return a;
}
mxArray* newSparse(ClassId cls, mwSize m, mwSize n, mwSize nzmax, bool complex) {
  mxArray* a = newArray(mxArray::Sparse, cls, {m, n}, complex);
  a->nzmax = std::max<mwSize>(nzmax, 1);
  a->re = allocate(a->nzmax, realSize(cls));
  if (complex) a->im = allocate(a->nzmax, realSize(cls));
  a->ir = static_cast<mwIndex*>(allocate(a->nzmax, sizeof(mwIndex)));
  a->jc = static_cast<mwIndex*>(allocate(n + 1, sizeof(mwIndex)));
  return a;
}

mxArray* checked(const mxArray* a) {
  if (!a) fail("A null array was given to an mx function", "nullArray");
  return const_cast<mxArray*>(a);
}
// The array that a container keeps: v itself, or a copy when v already belongs to something.
mxArray* adopt(mxArray* v) {
  if (!v) return nullptr;
  if (v->attached) v = duplicate(v);
  untrack(v);
  v->attached = true;
  return v;
}
void replaceItem(mxArray* a, size_t k, mxArray* v) {
  if (k >= a->items.size()) fail("The index of a cell or a field is out of range", "badIndex");
  mxArray* old = a->items[k];
  if (old == v) return;
  a->items[k] = adopt(v);
  if (old) {
    old->attached = false;
    track(old);
  }
}
void setBlock(mxArray* a, void*& slot, void* p) {
  if (&slot == &a->re && a->borrowed) {
    a->borrowed = false;
    a->source = Array();
  }
  slot = p;
  giveAway(p);
}

template <ClassId C>
void* realData(const mxArray* a) {
  checked(a);
  return a->cls == C && !a->complex && (a->kind == mxArray::Dense || a->kind == mxArray::Sparse) ? a->re : nullptr;
}
template <ClassId C>
void* complexData(const mxArray* a) {
  checked(a);
  if (a->cls != C || !a->complex) return nullptr;
  toInterleaved(a);
  return a->ic;
}
int setReal(mxArray* a, ClassId c, void* p) {
  if (checked(a)->cls != c || a->complex) return 0;
  setBlock(a, a->re, p);
  return 1;
}
int setComplex(mxArray* a, ClassId c, void* p) {
  if (checked(a)->cls != c || !a->complex) return 0;
  if (!a->ic) toInterleaved(a);
  setBlock(a, a->ic, p);
  return 1;
}

std::vector<Array> callHost(int nlhs, int nrhs, mxArray* prhs[], const char* name) {
  std::vector<Array> args;
  for (int k = 0; k < nrhs; ++k) args.push_back(toArray(prhs[k]));
  std::vector<Array> r = context().host->call(name, std::move(args), nlhs);
  if (int(r.size()) < nlhs) fail(std::string("Too many output arguments for ") + name, "tooManyOutputs");
  return r;
}
mxArray* exceptionOf(const Error& e) {
  const std::string id =
      e.identifier().empty() ? Eigenkleid::internal::visibleId("Eigenkleid:mex:error") : e.identifier();
  return track(fromArray(
      context().host->call("MException", {Array::chars(id), Array::chars("%s"), Array::chars(e.message())}, 1)[0]));
}

}  // namespace

extern "C" {

void* mxMalloc(size_t n) { return mxCalloc(n, 1); }
void* mxCalloc(size_t n, size_t size) {
  void* p = allocate(n, size);
  if (t_context) t_context->blocks.insert(p);
  return p;
}
void* mxRealloc(void* p, size_t n) {
  const bool known = t_context && (!p || t_context->blocks.erase(p));
  void* q = std::realloc(p, std::max<size_t>(n, 1));
  if (!q) {
    if (known && p) t_context->blocks.insert(p);
    fail("Out of memory", "noMemory");
  }
  if (known) t_context->blocks.insert(q);
  return q;
}
void mxFree(void* p) {
  giveAway(p);
  std::free(p);
}

mxArray* mxCreateDoubleMatrix(mwSize m, mwSize n, mxComplexity c) {
  return newDense(ClassId::Double, {m, n}, c == mxCOMPLEX);
}
mxArray* mxCreateDoubleScalar(double v) {
  mxArray* a = newDense(ClassId::Double, {1, 1}, false);
  *static_cast<double*>(a->re) = v;
  return a;
}
mxArray* mxCreateNumericMatrix(mwSize m, mwSize n, mxClassID id, mxComplexity c) {
  return newDense(classOf(id), {m, n}, c == mxCOMPLEX);
}
mxArray* mxCreateNumericArray(mwSize ndim, const mwSize* dims, mxClassID id, mxComplexity c) {
  return newDense(classOf(id), normalized(dims, ndim), c == mxCOMPLEX);
}
mxArray* mxCreateUninitNumericMatrix(mwSize m, mwSize n, mxClassID id, mxComplexity c) {
  return mxCreateNumericMatrix(m, n, id, c);
}
mxArray* mxCreateUninitNumericArray(mwSize ndim, const mwSize* dims, mxClassID id, mxComplexity c) {
  return mxCreateNumericArray(ndim, dims, id, c);
}
mxArray* mxCreateLogicalScalar(mxLogical v) {
  mxArray* a = newDense(ClassId::Logical, {1, 1}, false);
  *static_cast<uint8_t*>(a->re) = v;
  return a;
}
mxArray* mxCreateLogicalMatrix(mwSize m, mwSize n) { return newDense(ClassId::Logical, {m, n}, false); }
mxArray* mxCreateLogicalArray(mwSize ndim, const mwSize* dims) {
  return newDense(ClassId::Logical, normalized(dims, ndim), false);
}
mxArray* mxCreateString(const char* s) { return mxCreateCharMatrixFromStrings(1, &s); }
mxArray* mxCreateCharArray(mwSize ndim, const mwSize* dims) {
  return newDense(ClassId::Char, normalized(dims, ndim), false);
}
mxArray* mxCreateCharMatrixFromStrings(mwSize m, const char** s) {
  std::vector<std::u16string> rows;
  size_t n = 0;
  for (mwSize k = 0; k < m; ++k) {
    rows.push_back(Eigenkleid::internal::utf8To16(s[k] ? s[k] : ""));
    n = std::max(n, rows.back().size());
  }
  mxArray* a = newDense(ClassId::Char, {m == 1 && n == 0 ? 0 : m, n}, false);
  char16_t* p = static_cast<char16_t*>(a->re);
  for (size_t c = 0; c < n; ++c)
    for (size_t r = 0; r < m; ++r) p[r + c * m] = c < rows[r].size() ? rows[r][c] : u' ';
  return a;
}
mxArray* mxCreateCellMatrix(mwSize m, mwSize n) {
  const mwSize d[2] = {m, n};
  return mxCreateCellArray(2, d);
}
mxArray* mxCreateCellArray(mwSize ndim, const mwSize* dims) {
  mxArray* a = newArray(mxArray::Cell, ClassId::Cell, normalized(dims, ndim), false);
  a->items.resize(count(a->dims));
  return a;
}
mxArray* mxCreateStructMatrix(mwSize m, mwSize n, int nfields, const char** names) {
  const mwSize d[2] = {m, n};
  return mxCreateStructArray(2, d, nfields, names);
}
mxArray* mxCreateStructArray(mwSize ndim, const mwSize* dims, int nfields, const char** names) {
  mxArray* a = newArray(mxArray::Struct, ClassId::Struct, normalized(dims, ndim), false);
  for (int k = 0; k < nfields; ++k) a->fields.push_back(names[k]);
  a->items.resize(count(a->dims) * a->fields.size());
  return a;
}
mxArray* mxCreateSparse(mwSize m, mwSize n, mwSize nzmax, mxComplexity c) {
  return newSparse(ClassId::Double, m, n, nzmax, c == mxCOMPLEX);
}
mxArray* mxCreateSparseLogicalMatrix(mwSize m, mwSize n, mwSize nzmax) {
  return newSparse(ClassId::Logical, m, n, nzmax, false);
}
mxArray* mxDuplicateArray(const mxArray* a) { return track(duplicate(checked(a))); }
void mxDestroyArray(mxArray* a) {
  if (!a || a->attached) return;
  untrack(a);
  destroy(a);
}

mxClassID mxGetClassID(const mxArray* a) {
  static const mxClassID ids[] = {mxDOUBLE_CLASS,  mxSINGLE_CLASS, mxLOGICAL_CLASS, mxCHAR_CLASS,   mxINT8_CLASS,
                                  mxUINT8_CLASS,   mxINT16_CLASS,  mxUINT16_CLASS,  mxINT32_CLASS,  mxUINT32_CLASS,
                                  mxINT64_CLASS,   mxUINT64_CLASS, mxCELL_CLASS,    mxSTRUCT_CLASS, mxFUNCTION_CLASS,
                                  mxUNKNOWN_CLASS, mxUNKNOWN_CLASS};
  return ids[size_t(checked(a)->cls)];
}
const char* mxGetClassName(const mxArray* a) {
  return checked(a)->kind == mxArray::Opaque ? a->name.c_str() : Eigenkleid::className(a->cls);
}
bool mxIsClass(const mxArray* a, const char* name) { return std::strcmp(mxGetClassName(a), name) == 0; }
bool mxIsNumeric(const mxArray* a) { return Eigenkleid::isNumericClass(checked(a)->cls); }
bool mxIsDouble(const mxArray* a) { return checked(a)->cls == ClassId::Double; }
bool mxIsSingle(const mxArray* a) { return checked(a)->cls == ClassId::Single; }
bool mxIsInt8(const mxArray* a) { return checked(a)->cls == ClassId::Int8; }
bool mxIsUint8(const mxArray* a) { return checked(a)->cls == ClassId::UInt8; }
bool mxIsInt16(const mxArray* a) { return checked(a)->cls == ClassId::Int16; }
bool mxIsUint16(const mxArray* a) { return checked(a)->cls == ClassId::UInt16; }
bool mxIsInt32(const mxArray* a) { return checked(a)->cls == ClassId::Int32; }
bool mxIsUint32(const mxArray* a) { return checked(a)->cls == ClassId::UInt32; }
bool mxIsInt64(const mxArray* a) { return checked(a)->cls == ClassId::Int64; }
bool mxIsUint64(const mxArray* a) { return checked(a)->cls == ClassId::UInt64; }
bool mxIsChar(const mxArray* a) { return checked(a)->cls == ClassId::Char; }
bool mxIsLogical(const mxArray* a) { return checked(a)->cls == ClassId::Logical; }
bool mxIsLogicalScalar(const mxArray* a) { return mxIsLogical(a) && count(a->dims) == 1; }
bool mxIsLogicalScalarTrue(const mxArray* a) { return mxIsLogicalScalar(a) && mxGetScalar(a) != 0; }
bool mxIsCell(const mxArray* a) { return checked(a)->kind == mxArray::Cell; }
bool mxIsStruct(const mxArray* a) { return checked(a)->kind == mxArray::Struct; }
bool mxIsFunctionHandle(const mxArray* a) { return checked(a)->cls == ClassId::FunctionHandle; }
bool mxIsSparse(const mxArray* a) { return checked(a)->kind == mxArray::Sparse; }
bool mxIsComplex(const mxArray* a) { return checked(a)->complex; }
bool mxIsEmpty(const mxArray* a) { return count(checked(a)->dims) == 0; }
bool mxIsScalar(const mxArray* a) { return count(checked(a)->dims) == 1; }
size_t mxGetM(const mxArray* a) { return checked(a)->dims[0]; }
size_t mxGetN(const mxArray* a) {
  size_t n = 1;
  for (size_t k = 1; k < checked(a)->dims.size(); ++k) n *= a->dims[k];
  return n;
}
mwSize mxGetNumberOfDimensions(const mxArray* a) { return checked(a)->dims.size(); }
const mwSize* mxGetDimensions(const mxArray* a) { return checked(a)->dims.data(); }
size_t mxGetNumberOfElements(const mxArray* a) { return count(checked(a)->dims); }

// The caller gives new data when the number of elements grows.
int mxSetDimensions(mxArray* a, const mwSize* dims, mwSize ndim) {
  toSplit(checked(a));
  a->dims = normalized(dims, ndim);
  if (a->kind == mxArray::Cell) a->items.resize(count(a->dims));
  if (a->kind == mxArray::Struct) a->items.resize(count(a->dims) * a->fields.size());
  return 0;
}
void mxSetM(mxArray* a, mwSize m) {
  const mwSize d[2] = {m, mxGetN(a)};
  mxSetDimensions(a, d, 2);
}
void mxSetN(mxArray* a, mwSize n) {
  const mwSize d[2] = {mxGetM(a), n}, old = a->dims[1];
  mxSetDimensions(a, d, 2);
  if (a->kind != mxArray::Sparse || n <= old) return;
  a->jc = static_cast<mwIndex*>(std::realloc(a->jc, (n + 1) * sizeof(mwIndex)));
  if (!a->jc) fail("Out of memory", "noMemory");
  for (mwSize k = old + 1; k <= n; ++k) a->jc[k] = a->jc[old];
}
mwIndex mxCalcSingleSubscript(const mxArray* a, mwSize nsubs, const mwIndex* subs) {
  mwIndex k = 0, step = 1;
  for (mwSize d = 0; d < nsubs; ++d) {
    k += subs[d] * step;
    step *= d < checked(a)->dims.size() ? a->dims[d] : 1;
  }
  return k;
}

double mxGetScalar(const mxArray* a) {
  if (checked(a)->kind != mxArray::Dense && a->kind != mxArray::Sparse)
    fail("mxGetScalar: the array has no numeric data", "badScalar");
  if (storedCount(a) == 0) return 0;
  const void* p = a->ic ? a->ic : a->re;
  switch (a->cls) {
    case ClassId::Double:
      return *static_cast<const double*>(p);
    case ClassId::Single:
      return double(*static_cast<const float*>(p));
    case ClassId::Char:
    case ClassId::UInt16:
      return *static_cast<const uint16_t*>(p);
    case ClassId::Int16:
      return *static_cast<const int16_t*>(p);
    case ClassId::Int8:
      return *static_cast<const int8_t*>(p);
    case ClassId::Int32:
      return *static_cast<const int32_t*>(p);
    case ClassId::UInt32:
      return *static_cast<const uint32_t*>(p);
    case ClassId::Int64:
      return double(*static_cast<const int64_t*>(p));
    case ClassId::UInt64:
      return double(*static_cast<const uint64_t*>(p));
    default:
      return *static_cast<const uint8_t*>(p);
  }
}

void* mxGetImagData(const mxArray* a) {
  toSplit(checked(a));
  return a->im;
}
void mxSetImagData(mxArray* a, void* p) {
  toSplit(checked(a));
  a->complex = p != nullptr;
  setBlock(a, a->im, p);
}
#undef mxGetData
#undef mxSetData
#undef mxGetElementSize
void* mxGetData(const mxArray* a) {
  toSplit(checked(a));
  return a->re;
}
void mxSetData(mxArray* a, void* p) {
  toSplit(checked(a));
  setBlock(a, a->re, p);
}
size_t mxGetElementSize(const mxArray* a) { return realSize(checked(a)->cls); }
void* mxGetDataInterleaved(const mxArray* a) {
  toInterleaved(checked(a));
  return a->complex ? a->ic : a->re;
}
void mxSetDataInterleaved(mxArray* a, void* p) {
  toInterleaved(checked(a));
  setBlock(a, a->complex ? a->ic : a->re, p);
}
size_t mxGetElementSizeInterleaved(const mxArray* a) { return realSize(checked(a)->cls) * (a->complex ? 2 : 1); }

double* mxGetPr(const mxArray* a) { return static_cast<double*>(mxGetData(a)); }
void mxSetPr(mxArray* a, double* p) { mxSetData(a, p); }
double* mxGetPi(const mxArray* a) { return static_cast<double*>(mxGetImagData(a)); }
void mxSetPi(mxArray* a, double* p) { mxSetImagData(a, p); }
mxLogical* mxGetLogicals(const mxArray* a) { return static_cast<mxLogical*>(realData<ClassId::Logical>(a)); }
mxChar* mxGetChars(const mxArray* a) { return static_cast<mxChar*>(realData<ClassId::Char>(a)); }

double* mxGetDoubles(const mxArray* a) { return static_cast<double*>(realData<ClassId::Double>(a)); }
float* mxGetSingles(const mxArray* a) { return static_cast<float*>(realData<ClassId::Single>(a)); }
int8_t* mxGetInt8s(const mxArray* a) { return static_cast<int8_t*>(realData<ClassId::Int8>(a)); }
uint8_t* mxGetUint8s(const mxArray* a) { return static_cast<uint8_t*>(realData<ClassId::UInt8>(a)); }
int16_t* mxGetInt16s(const mxArray* a) { return static_cast<int16_t*>(realData<ClassId::Int16>(a)); }
uint16_t* mxGetUint16s(const mxArray* a) { return static_cast<uint16_t*>(realData<ClassId::UInt16>(a)); }
int32_t* mxGetInt32s(const mxArray* a) { return static_cast<int32_t*>(realData<ClassId::Int32>(a)); }
uint32_t* mxGetUint32s(const mxArray* a) { return static_cast<uint32_t*>(realData<ClassId::UInt32>(a)); }
int64_t* mxGetInt64s(const mxArray* a) { return static_cast<int64_t*>(realData<ClassId::Int64>(a)); }
uint64_t* mxGetUint64s(const mxArray* a) { return static_cast<uint64_t*>(realData<ClassId::UInt64>(a)); }
mxComplexDouble* mxGetComplexDoubles(const mxArray* a) {
  return static_cast<mxComplexDouble*>(complexData<ClassId::Double>(a));
}
mxComplexSingle* mxGetComplexSingles(const mxArray* a) {
  return static_cast<mxComplexSingle*>(complexData<ClassId::Single>(a));
}
int mxSetDoubles(mxArray* a, double* p) { return setReal(a, ClassId::Double, p); }
int mxSetSingles(mxArray* a, float* p) { return setReal(a, ClassId::Single, p); }
int mxSetComplexDoubles(mxArray* a, mxComplexDouble* p) { return setComplex(a, ClassId::Double, p); }
int mxSetComplexSingles(mxArray* a, mxComplexSingle* p) { return setComplex(a, ClassId::Single, p); }
int mxMakeArrayReal(mxArray* a) {
  if (!checked(a)->complex) return 1;
  toSplit(a);
  std::free(a->im);
  a->im = nullptr;
  a->complex = false;
  return 1;
}
int mxMakeArrayComplex(mxArray* a) {
  if (!Eigenkleid::isFloatClass(checked(a)->cls)) return 0;
  a->complex = true;
  toInterleaved(a);
  return 1;
}

int mxGetString(const mxArray* a, char* buf, mwSize n) {
  if (!n) return 1;
  buf[0] = '\0';
  if (!mxIsChar(a)) return 1;
  const std::string s = Eigenkleid::internal::utf16To8(static_cast<const char16_t*>(a->re), count(a->dims));
  const size_t k = std::min(s.size(), n - 1);
  std::memcpy(buf, s.data(), k);
  buf[k] = '\0';
  return s.size() >= n;
}
char* mxArrayToString(const mxArray* a) {
  if (!mxIsChar(a)) return nullptr;
  const std::string s = Eigenkleid::internal::utf16To8(static_cast<const char16_t*>(a->re), count(a->dims));
  char* p = static_cast<char*>(mxMalloc(s.size() + 1));
  std::memcpy(p, s.c_str(), s.size() + 1);
  return p;
}
char* mxArrayToUTF8String(const mxArray* a) { return mxArrayToString(a); }

mxArray* mxGetCell(const mxArray* a, mwIndex k) {
  if (!mxIsCell(a)) fail("mxGetCell: the array is not a cell array", "notCell");
  return k < a->items.size() ? a->items[k] : nullptr;
}
void mxSetCell(mxArray* a, mwIndex k, mxArray* v) {
  if (!mxIsCell(a)) fail("mxSetCell: the array is not a cell array", "notCell");
  replaceItem(a, k, v);
}
int mxGetNumberOfFields(const mxArray* a) { return int(checked(a)->fields.size()); }
const char* mxGetFieldNameByNumber(const mxArray* a, int f) {
  return f >= 0 && f < mxGetNumberOfFields(a) ? a->fields[size_t(f)].c_str() : nullptr;
}
int mxGetFieldNumber(const mxArray* a, const char* name) {
  for (size_t f = 0; f < checked(a)->fields.size(); ++f)
    if (a->fields[f] == name) return int(f);
  return -1;
}
mxArray* mxGetField(const mxArray* a, mwIndex k, const char* name) {
  return mxGetFieldByNumber(a, k, mxGetFieldNumber(a, name));
}
mxArray* mxGetFieldByNumber(const mxArray* a, mwIndex k, int f) {
  if (f < 0 || f >= mxGetNumberOfFields(a) || k >= count(a->dims)) return nullptr;
  return a->items[k * a->fields.size() + size_t(f)];
}
void mxSetField(mxArray* a, mwIndex k, const char* name, mxArray* v) {
  mxSetFieldByNumber(a, k, mxGetFieldNumber(a, name), v);
}
void mxSetFieldByNumber(mxArray* a, mwIndex k, int f, mxArray* v) {
  if (f < 0 || f >= mxGetNumberOfFields(a)) fail("mxSetField: there is no such field", "noField");
  replaceItem(a, k * a->fields.size() + size_t(f), v);
}
int mxAddField(mxArray* a, const char* name) {
  if (!mxIsStruct(a)) return -1;
  const int known = mxGetFieldNumber(a, name);
  if (known >= 0) return known;
  const size_t old = a->fields.size(), n = count(a->dims);
  std::vector<mxArray*> items((old + 1) * n);
  for (size_t k = 0; k < n; ++k)
    for (size_t f = 0; f < old; ++f) items[k * (old + 1) + f] = a->items[k * old + f];
  a->items = std::move(items);
  a->fields.push_back(name);
  return int(old);
}
void mxRemoveField(mxArray* a, int f) {
  if (f < 0 || f >= mxGetNumberOfFields(a)) return;
  const size_t old = a->fields.size();
  std::vector<mxArray*> items;
  for (size_t k = 0; k < a->items.size(); ++k) {
    if (k % old != size_t(f)) {
      items.push_back(a->items[k]);
    } else if (a->items[k]) {
      a->items[k]->attached = false;
      track(a->items[k]);
    }
  }
  a->items = std::move(items);
  a->fields.erase(a->fields.begin() + f);
}

mwIndex* mxGetIr(const mxArray* a) { return checked(a)->ir; }
mwIndex* mxGetJc(const mxArray* a) { return checked(a)->jc; }
void mxSetIr(mxArray* a, mwIndex* p) {
  checked(a)->ir = p;
  giveAway(p);
}
void mxSetJc(mxArray* a, mwIndex* p) {
  checked(a)->jc = p;
  giveAway(p);
}
mwSize mxGetNzmax(const mxArray* a) { return checked(a)->nzmax; }
void mxSetNzmax(mxArray* a, mwSize n) { checked(a)->nzmax = std::max<mwSize>(n, 1); }

double mxGetInf(void) { return std::numeric_limits<double>::infinity(); }
double mxGetNaN(void) { return std::numeric_limits<double>::quiet_NaN(); }
double mxGetEps(void) { return std::numeric_limits<double>::epsilon(); }
bool mxIsInf(double v) { return std::isinf(v); }
bool mxIsNaN(double v) { return std::isnan(v); }
bool mxIsFinite(double v) { return std::isfinite(v); }

void mxAssertFailed(const char* expr, const char* file, int line, const char* msg) {
  fail("Assertion failed: " + std::string(expr) + " at " + file + ":" + std::to_string(line) + ". " + (msg ? msg : ""),
       "assertion");
}

void mexErrMsgTxt(const char* msg) { throw Error(msg ? msg : ""); }
void mexErrMsgIdAndTxt(const char* id, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  const std::string s = formatted(fmt, args);
  va_end(args);
  throw Error(s, Eigenkleid::SourceLoc(), id);
}
void mexWarnMsgTxt(const char* msg) { context().host->call("warning", {Array::chars("%s"), Array::chars(msg)}, 0); }
void mexWarnMsgIdAndTxt(const char* id, const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  const std::string s = formatted(fmt, args);
  va_end(args);
  context().host->call("warning", {Array::chars(id), Array::chars("%s"), Array::chars(s)}, 0);
}
int mexPrintf(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  const std::string s = formatted(fmt, args);
  va_end(args);
  if (t_context)
    t_context->host->print(s);
  else
    std::fputs(s.c_str(), stdout);
  return int(s.size());
}

int mexCallMATLAB(int nlhs, mxArray* plhs[], int nrhs, mxArray* prhs[], const char* name) {
  try {
    const std::vector<Array> r = callHost(nlhs, nrhs, prhs, name);
    for (size_t k = 0; k < r.size() && k < size_t(std::max(nlhs, 0)); ++k) plhs[k] = track(fromArray(r[k]));
  } catch (const Error&) {
    if (!context().trap) throw;
    return 1;
  }
  return 0;
}
mxArray* mexCallMATLABWithTrap(int nlhs, mxArray* plhs[], int nrhs, mxArray* prhs[], const char* name) {
  try {
    const std::vector<Array> r = callHost(nlhs, nrhs, prhs, name);
    for (size_t k = 0; k < r.size() && k < size_t(std::max(nlhs, 0)); ++k) plhs[k] = track(fromArray(r[k]));
  } catch (const Error& e) {
    return exceptionOf(e);
  }
  return nullptr;
}
void mexSetTrapFlag(int flag) { context().trap = flag != 0; }
int mexEvalString(const char* code) { return mexEvalStringWithTrap(code) ? 1 : 0; }
mxArray* mexEvalStringWithTrap(const char* code) {
  try {
    context().host->eval(code);
  } catch (const Error& e) {
    return exceptionOf(e);
  }
  return nullptr;
}
mxArray* mexGetVariable(const char* workspace, const char* name) {
  Array v;
  return context().host->getVariable(workspace, name, v) ? track(fromArray(v)) : nullptr;
}
const mxArray* mexGetVariablePtr(const char* workspace, const char* name) { return mexGetVariable(workspace, name); }
int mexPutVariable(const char* workspace, const char* name, const mxArray* v) {
  context().host->setVariable(workspace, name, toArray(checked(v)));
  return 0;
}
const char* mexFunctionName(void) { return context().module->name.c_str(); }

int mexAtExit(void (*f)(void)) {
  auto& v = context().module->atExit;
  if (std::find(v.begin(), v.end(), f) == v.end()) v.push_back(f);
  return 0;
}
void mexLock(void) { ++context().module->locks; }
void mexUnlock(void) {
  if (context().module->locks > 0) --context().module->locks;
}
bool mexIsLocked(void) { return context().module->locks > 0; }
void mexMakeArrayPersistent(mxArray* a) { untrack(checked(a)); }
void mexMakeMemoryPersistent(void* p) { giveAway(p); }

}  // extern "C"
