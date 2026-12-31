// Eigenkleid: gpuArray, gather, gpuDevice and related functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryGpu_H
#define Eigenkleid_LibraryGpu_H

#include "Library.h"

namespace Eigenkleid {
namespace internal {

// The one device; all values of this class refer to it.
struct GpuDeviceObject : HandleObject {
  static std::string& cachePolicy() {
    static std::string policy = "balanced";
    return policy;
  }
  static std::mutex& mutex() {
    static std::mutex m;
    return m;
  }
  std::string className() const override { return "parallel.gpu.GPUDevice"; }
  std::vector<std::string> properties() const override {
    return {"Name",        "Index",           "ComputeCapability", "SupportsDouble", "TotalMemory", "AvailableMemory",
            "CachePolicy", "DeviceAvailable", "DeviceSupported",   "DeviceSelected", "Backend"};
  }
  bool property(const std::string& name, Array& out) const override {
    const gpu::Backend& b = gpu::device();
    if (name == "Name")
      out = Array::chars(b.deviceName());
    else if (name == "Index")
      out = Array::scalar(1);
    else if (name == "ComputeCapability")
      out = Array::chars(b.computeCapability());
    else if (name == "SupportsDouble")
      out = Array::logical(b.supportsDouble());
    else if (name == "TotalMemory")
      out = Array::scalar(double(b.totalMemory()));
    else if (name == "AvailableMemory")
      out = Array::scalar(double(b.availableMemory()));
    else if (name == "DeviceAvailable" || name == "DeviceSupported" || name == "DeviceSelected")
      out = Array::logical(true);
    else if (name == "Backend")
      out = Array::chars(b.api());
    else if (name == "CachePolicy") {
      std::lock_guard<std::mutex> lock(mutex());
      out = Array::chars(cachePolicy());
    } else
      return false;
    return true;
  }
  Ptr withProperty(const std::string& name, const Array& v) const override {
    if (name != "CachePolicy")
      raise("The property '" + name + "' of a GPUDevice cannot be set", "Eigenkleid:gpuDevice:readOnly");
    const std::string p = v.is(ClassId::Char) || v.is(ClassId::String) ? v.text() : "";
    if (p != "balanced" && p != "minimum" && p != "maximum")
      raise("The cache policy must be 'balanced', 'minimum' or 'maximum'", "Eigenkleid:gpuDevice:badPolicy");
    std::lock_guard<std::mutex> lock(mutex());
    cachePolicy() = p;
    return std::const_pointer_cast<HandleObject>(shared_from_this());
  }
  bool compared(Array& out) const override { return out = Array::scalar(1), true; }
  Ptr ported(const std::function<Array(const Array&)>&) const override {
    return std::const_pointer_cast<HandleObject>(shared_from_this());
  }
};

static constexpr const char gpuFunctions[] = R"EL(
function r = pagefun(f, varargin)
  if ~isa(f, 'function_handle'), f = str2func(f); end, a = varargin; n = cellfun(@ndims, a); s = ones(numel(a), max([n 3])); for k = 1:numel(a), s(k, 1:n(k)) = size(a{k}); end
  s = s(:, 3:end); p = max(s, [], 1); if any(s(:) == 0), p = min(s, [], 1); end, el_check(all(all(s == p | s == 1)), 'pagefun', 'the page dimensions must match'); c = cell(1, prod(p)); i = cell(1, numel(p));
  for q = 1:prod(p), [i{:}] = ind2sub([p 1], q); b = a; for k = 1:numel(a), w = num2cell(min([i{:}], s(k, :))); b{k} = a{k}(:, :, w{:}); end, c{q} = f(b{:}); end
  if isempty(c), r = f(zeros(size(a{1}, 1), size(a{1}, 2), 'like', a{1})); r = reshape(r([]), 0, 0); return; end, r = cat(3, c{:}); r = reshape(r, [size(r, 1) size(r, 2) p]);
end
function t = gputimeit(f, varargin), el_check(isa(f, 'function_handle'), 'gputimeit', 'a function handle is needed'); t = timeit(@() el_gpurun(f)); end
function r = el_gpurun(f), f(); el_gpuwait(); r = 0; end
function tf = isUnderlyingType(x, type), tf = strcmp(underlyingType(x), type); end
)EL";

template <typename Config>
void Lib<Config>::registerGpu(In& in) {
  using B = typename In::Builtin;
  using G = GpuArrayObject<Config>;
  auto def = [&](const std::string& name, B f) { in.addFunction(name, std::move(f), true); };
  auto device = [] {
    gpu::device();
    return Array::object(std::make_shared<GpuDeviceObject>());
  };
  def("gpuArray", [](In&, Values& a, int) {
    nargs(a, 0, 1);
    if (a.empty()) return one(G::wrap(Array()));
    if (G::of(a[0])) return one(a[0]);
    if (!G::canHold(a[0]))
      raise("A gpuArray cannot hold a value of class " + a[0].className(), "Eigenkleid:gpuArray:badClass");
    const Array r = G::wrap(a[0]);
    G::of(r)->upload();
    return one(r);
  });
  def("gather", [](In&, Values& a, int nargout) {
    nargs(a, 1, size_t(-1));
    if (nargout > int(a.size())) raise("gather: too many output arguments", "Eigenkleid:TooManyOutputs");
    for (Array& x : a) x = G::host(x);
    return a;
  });
  def("existsOnGPU", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(G::of(a[0]) != nullptr && gpu::backend()));
  });
  // Where the values of an array are: "cpu", "device" or "both".
  def("el_gpuplace", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const G* g = G::of(a[0]);
    return one(Array::chars(!g || !g->onDevice() ? "cpu" : g->onHost() ? "both" : "device"));
  });
  def("underlyingType", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    const G* g = G::of(a[0]);
    if (g) return one(Array::chars(className(g->cls)));
    return in.callLibrary("classUnderlying", a, 1);
  });
  for (const char* name : {"zeros", "ones", "eye", "rand", "randn", "randi", "randperm", "Inf", "NaN", "true", "false",
                           "speye", "linspace", "logspace", "colon"}) {
    const std::string plain = name;
    def("gpuArray." + plain, [plain](In& in, Values& a, int) {
      for (Array& x : a) x = G::host(x);
      Values r = in.callLibrary(plain, a, 1);
      const Array x = G::wrap(G::host(r.at(0)));
      G::of(x)->upload();
      return one(x);
    });
  }
  def("gpuDeviceCount", [](In&, Values& a, int) {
    nargs(a, 0, 1);
    return one(number(gpu::backend() ? 1 : 0));
  });
  def("canUseGPU", [](In&, Values& a, int) {
    nargs(a, 0, 0);
    return one(boolean(gpu::backend() != nullptr));
  });
  def("gpuDevice", [device](In&, Values& a, int) {
    nargs(a, 0, 1);
    if (!a.empty() && a[0].isEmpty()) return one(Array());
    if (!a.empty() && !a[0].is(ClassId::Object) && num(a[0]) != 1)
      raise("The index of the GPU device must be 1", "Eigenkleid:gpuDevice:badIndex");
    return one(device());
  });
  def("el_gpuwait", [](In&, Values&, int) -> Values {
    if (gpu::backend()) gpu::device().wait();
    return {};
  });
  def("parallel.gpu.enableCUDAForwardCompatibility", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    if (nargout == 0 && !a.empty()) return {};
    return one(boolean(false));
  });
  auto isDevice = [](const Values& a) {
    return !a.empty() && a[0].is(ClassId::Object) && !a[0].isEmpty() &&
           dynamic_cast<const GpuDeviceObject*>(a[0].object().get());
  };
  B futures;
  if (const B* w = in.findBuiltin("wait")) futures = *w;
  def("wait", [futures, isDevice](In& in, Values& a, int nargout) -> Values {
    if (isDevice(a)) return gpu::device().wait(), Values{};
    if (futures) return futures(in, a, nargout);
    raise("wait: the argument must be a GPU device", "Eigenkleid:wait:badInput");
  });
  B streams;
  if (const B* r = in.findBuiltin("reset")) streams = *r;
  def("reset", [streams, isDevice](In& in, Values& a, int nargout) -> Values {
    if (!isDevice(a) && streams) return streams(in, a, nargout);
    nargs(a, 1, 1);
    if (!isDevice(a)) raise("reset: the argument must be a GPU device", "Eigenkleid:reset:badInput");
    gpu::device().wait();
    return {};
  });
  if constexpr (Config::indexBase == 1) in.addScriptFunctions(gpuFunctions);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
