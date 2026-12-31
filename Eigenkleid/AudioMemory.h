// Eigenkleid: an audio backend that keeps what is played and gives recorded data from memory, for tests.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_AudioMemory_H
#define Eigenkleid_AudioMemory_H

#include "Audio.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace Eigenkleid {
namespace audio {

// Each stream runs on a thread, speed times faster than the real time. With the speed 0, the time of the streams only
// moves in advance, so that a test does not depend on the load of the computer.
class MemoryBackend : public Backend {
 public:
  struct Track {
    Format format;
    std::vector<float> samples;  // interleaved, with the silence after the end
    std::mutex mutex;            // held while a block is made, so that a sound that ended has all its samples
  };
  explicit MemoryBackend(double speed = 1, double latency = 0) : m_speed(speed), m_latency(latency) {}

  std::string api() const override { return "memory"; }
  std::vector<Device> outputs() override { return {{"Memory output", "memory", true}}; }
  std::vector<Device> inputs() override { return {{"Memory input", "memory", true}}; }
  StreamPtr play(const Format& f, Render render) override {
    auto t = std::make_shared<Track>();
    t->format = f;
    const double latency = m_latency;
    StreamPtr s = std::make_unique<Worker>(*this, f.rate, [t, render, latency](size_t n) {
      std::vector<float> block(n * size_t(t->format.channels));
      std::lock_guard<std::mutex> lock(t->mutex);
      render(block.data(), n, latency);
      t->samples.insert(t->samples.end(), block.begin(), block.end());
    });
    std::lock_guard<std::mutex> lock(m_mutex);
    m_tracks.push_back(t);
    return s;
  }
  // Records the samples of setInput again and again, or silence.
  StreamPtr record(const Format& f, Capture capture) override {
    const size_t channels = size_t(f.channels);
    return std::make_unique<Worker>(*this, f.rate, [this, channels, capture](size_t n) {
      std::vector<float> block(n * channels);
      {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_input.empty())
          for (float& x : block) x = m_input[m_next++ % m_input.size()];
      }
      capture(block.data(), n);
    });
  }

  void setInput(std::vector<float> samples) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_input = std::move(samples);
    m_next = 0;
  }
  // All streams stop by themselves, as when a device is removed.
  void unplug() {
    {
      std::lock_guard<std::mutex> lock(m_clock);
      m_unplugged = true;
    }
    m_changed.notify_all();
  }
  // Moves the clock of a backend with the speed 0, and returns when the streams did all blocks that start until then.
  void advance(double seconds) {
    std::unique_lock<std::mutex> lock(m_clock);
    m_time += seconds;
    m_changed.notify_all();
    m_changed.wait(lock, [this] {
      return std::all_of(m_workers.begin(), m_workers.end(), [](const Worker* w) { return w->idle(); });
    });
  }
  size_t count() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_tracks.size();
  }
  Format format(size_t k) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_tracks.at(k)->format;
  }
  std::vector<float> samples(size_t k) const {
    std::shared_ptr<Track> t;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      t = m_tracks.at(k);
    }
    std::lock_guard<std::mutex> lock(t->mutex);
    return t->samples;
  }
  // Playing and recording streams.
  size_t openStreams() const { return m_open; }

 private:
  struct Worker : Stream {
    MemoryBackend& backend;
    double rate, born;
    std::function<void(size_t)> step;
    size_t blocks = 0;
    bool stop = false, over = false;
    std::thread thread;

    Worker(MemoryBackend& b, double r, std::function<void(size_t)> f) : backend(b), rate(r), step(std::move(f)) {
      {
        std::lock_guard<std::mutex> lock(backend.m_clock);
        born = backend.now();
        backend.m_workers.push_back(this);
      }
      ++backend.m_open;
      thread = std::thread([this] { run(); });
    }
    ~Worker() override {
      {
        std::lock_guard<std::mutex> lock(backend.m_clock);
        stop = true;
      }
      backend.m_changed.notify_all();
      thread.join();
      std::lock_guard<std::mutex> lock(backend.m_clock);
      auto& w = backend.m_workers;
      w.erase(std::remove(w.begin(), w.end(), this), w.end());
      --backend.m_open;
    }
    // The time until the next block, on the clock of the streams.
    double left() const { return born + double(blocks * frames) / rate - backend.now(); }
    bool idle() const { return over || left() > 1e-9; }
    void run() {
      std::unique_lock<std::mutex> lock(backend.m_clock);
      while (!stop && !backend.m_unplugged) {
        const double wait = left();
        if (wait <= 1e-9) {
          lock.unlock();
          step(frames);
          lock.lock();
          ++blocks;
          if (backend.m_speed > 0) continue;
          backend.m_changed.notify_all();
        } else if (backend.m_speed > 0) {
          backend.m_changed.wait_for(lock, std::chrono::duration<double>(wait / backend.m_speed));
        } else {
          backend.m_changed.wait(lock);
        }
      }
      over = true;
      backend.m_changed.notify_all();
    }
    double latency() const override { return backend.m_latency; }
    bool alive() const override { return !backend.m_unplugged; }
  };

  // The clock of the streams in seconds.
  double now() const {
    if (m_speed <= 0) return m_time;
    return m_speed * std::chrono::duration<double>(std::chrono::steady_clock::now() - m_begin).count();
  }

  static constexpr size_t frames = 64;  // of a block
  const std::chrono::steady_clock::time_point m_begin = std::chrono::steady_clock::now();
  std::mutex m_clock;
  std::condition_variable m_changed;
  double m_time = 0;
  std::vector<Worker*> m_workers;
  double m_speed, m_latency;
  std::atomic<bool> m_unplugged{false};
  std::atomic<size_t> m_open{0};
  mutable std::mutex m_mutex;
  std::vector<std::shared_ptr<Track>> m_tracks;
  std::vector<float> m_input;
  size_t m_next = 0;
};

}  // namespace audio
}  // namespace Eigenkleid

#endif  // Eigenkleid_AudioMemory_H
