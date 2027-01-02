// Eigenkleid: whether the stack of the running thread has room for one more function of a program.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_StackRoom_H
#define Eigenkleid_StackRoom_H

#include <algorithm>
#include <cstddef>
#include <cstdint>

#if defined(_WIN32)
// Not with windows.h, whose macros would reach each program that includes this library.
#ifdef _WIN64
using EigenkleidStackAddress = unsigned long long;
#else
using EigenkleidStackAddress = unsigned long;
#endif
extern "C"
    __declspec(dllimport) void __stdcall GetCurrentThreadStackLimits(EigenkleidStackAddress*, EigenkleidStackAddress*);
#ifdef _MSC_VER
#include <intrin.h>
#endif
#elif defined(__EMSCRIPTEN__)
#include <emscripten/stack.h>
#elif defined(__APPLE__) || defined(__linux__)
#include <pthread.h>
#endif

namespace Eigenkleid {
namespace internal {

// The lowest address and the size of the stack of this thread; the size is 0 when the system does not tell it. Stacks
// grow to lower addresses on all these systems.
struct StackRange {
  std::uintptr_t low = 0;
  size_t size = 0;

  static StackRange ofThread() {
    StackRange r;
#if defined(_WIN32)
    EigenkleidStackAddress low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    r.low = low;
    r.size = size_t(high - low);
#elif defined(__EMSCRIPTEN__)
    r.low = emscripten_stack_get_end();
    r.size = size_t(emscripten_stack_get_base() - r.low);
#elif defined(__APPLE__)
    r.size = pthread_get_stacksize_np(pthread_self());
    r.low = reinterpret_cast<std::uintptr_t>(pthread_get_stackaddr_np(pthread_self())) - r.size;  // gives the top
#elif defined(__linux__)
    pthread_attr_t a;
    if (pthread_getattr_np(pthread_self(), &a) != 0) return r;
    void* low = nullptr;
    if (pthread_attr_getstack(&a, &low, &r.size) != 0) r.size = 0;
    r.low = reinterpret_cast<std::uintptr_t>(low);
    pthread_attr_destroy(&a);
#endif
    return r;
  }
};

#if defined(__SANITIZE_ADDRESS__) || (!defined(__OPTIMIZE__) && !defined(_MSC_VER)) || defined(_DEBUG)
#define EIGENKLEID_LARGE_FRAMES 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(memory_sanitizer) || __has_feature(thread_sanitizer)
#define EIGENKLEID_LARGE_FRAMES 1
#endif
#endif
// What one function can use before it calls the next one, with room to spare. An expression with 180 nested operators
// needed 115 kB in an optimized build and 450 kB with sanitizers. A thread with a small stack keeps half of it.
#ifdef EIGENKLEID_LARGE_FRAMES
inline constexpr size_t stackReserve = size_t(1536) << 10;
#undef EIGENKLEID_LARGE_FRAMES
#else
inline constexpr size_t stackReserve = size_t(512) << 10;
#endif

// Whether less than the reserve is left. False on a stack that is not that of the thread, as in a coroutine.
inline bool stackIsLow() {
  static thread_local const StackRange range = StackRange::ofThread();
  // The address of a variable does not tell it, because sanitizers keep variables in other memory.
#if defined(_MSC_VER) && !defined(__clang__)
  const std::uintptr_t here = reinterpret_cast<std::uintptr_t>(_AddressOfReturnAddress());
#else
  const std::uintptr_t here = reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
#endif
  return here >= range.low && here - range.low < std::min(stackReserve, range.size / 2);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_StackRoom_H
