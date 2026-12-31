// EigenKleid: how other threads wake the interpreter when it has events to handle.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_EventSignal_H
#define EigenKleid_EventSignal_H

#include <Eigen/Core>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace internal {

// Ends a program. It is not an exception of the program, so that its try statements do not catch it.
struct Interrupted {};

// One for each interpreter. The interpreter reads pending after each statement, so that events cost one load there.
struct EventSignal {
  static constexpr unsigned audio = 1, ui = 2, interrupt = 4, cleanup = 8, timer = 16;
  std::mutex mutex;
  std::condition_variable changed;
  std::atomic<unsigned> pending{0};     // the sources that have events
  std::atomic<unsigned> interrupts{0};  // counts them; a sound stops when it is older than the last one
  std::atomic<bool> running{false};     // whether a program runs
  std::atomic<bool> holding{false};     // whether cleanup tasks run, which only interruptCleanups stops

  void raise(unsigned source) {
    if (source) pending |= source;
    {
      std::lock_guard<std::mutex> lock(mutex);
    }
    changed.notify_all();
  }
  // Only sets flags, so that a signal handler can call it. False when no program runs, or when it did not yet answer to
  // the last request.
  bool requestInterrupt() {
    ++interrupts;
    return running && !(pending.fetch_or(interrupt) & interrupt);
  }
  // The same, and stops the cleanup task that runs. False when none runs, or when it did not yet answer.
  bool interruptCleanups() {
    ++interrupts;
    return running && holding && !(pending.fetch_or(interrupt | cleanup) & cleanup);
  }
  void checkInterrupt() {
    if (pending.load(std::memory_order_relaxed) & (interrupt | cleanup)) stop();
  }
  EIGEN_DONT_INLINE void stop() {
    if (take(holding ? cleanup : interrupt | cleanup)) throw Interrupted();
  }
  // Whether the source has events; forgets it.
  bool take(unsigned source) { return (pending.fetch_and(~source) & source) != 0; }
  // Sleeps until something changes, or for the given time. Does not sleep when the source already has events.
  void sleep(double seconds, unsigned source) {
    std::unique_lock<std::mutex> lock(mutex);
    if (pending & source) return;
    changed.wait_for(lock, std::chrono::duration<double>(seconds));
  }
};

// The signal of the interpreter whose program runs on this thread, for the long loops of builtin functions.
inline EventSignal*& currentSignal() {
  static thread_local EventSignal* s = nullptr;
  return s;
}
struct UseSignal {
  EventSignal* const before = currentSignal();
  explicit UseSignal(EventSignal& s) { currentSignal() = &s; }
  ~UseSignal() { currentSignal() = before; }
  UseSignal(const UseSignal&) = delete;
  UseSignal& operator=(const UseSignal&) = delete;
};
// Ends the builtin function when the program must end. For loops that can take more than a moment.
inline void pollInterrupt() {
  if (EventSignal* s = currentSignal()) s->checkInterrupt();
}
// f(0), ..., f(n - 1), with a poll after each block, so that the inner loop stays simple.
template <typename F>
void eachPolled(size_t n, F&& f) {
  for (size_t k = 0; k < n; pollInterrupt())
    for (const size_t end = std::min(n, k + 65536); k < end; ++k) f(k);
}
// std::stable_sort, with polls. Sorts blocks, and merges them.
template <typename T, typename Less>
void sortPolled(std::vector<T>& v, Less less) {
  constexpr size_t block = size_t(1) << 17;
  const size_t n = v.size();
  for (size_t k = 0; k < n; k += block, pollInterrupt())
    std::stable_sort(v.data() + k, v.data() + std::min(n, k + block), less);
  if (n <= block) return;
  std::vector<T> other(n);
  for (size_t width = block; width < n; width *= 2, v.swap(other)) {
    T* out = other.data();
    for (size_t from = 0; from < n; from += 2 * width) {
      T *a = v.data() + from, *b = v.data() + std::min(n, from + width);
      T *const middle = b, *const end = v.data() + std::min(n, from + 2 * width);
      while (a < middle && b < end) {
        // Neither part can end within this many steps.
        for (auto left = std::min<std::ptrdiff_t>(65536, std::min(middle - a, end - b)); left > 0; --left)
          *out++ = std::move(less(*b, *a) ? *b++ : *a++);
        pollInterrupt();
      }
      out = std::move(b, end, std::move(a, middle, out));
    }
  }
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_EventSignal_H
