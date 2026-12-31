// EigenKleid: the sounds and recordings of one interpreter.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_AudioEngine_H
#define EigenKleid_AudioEngine_H

#include "Audio.h"
#include "EventSignal.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace EigenKleid {
namespace audio {

// Samples to play, interleaved.
struct Clip {
  std::vector<float> samples;
  int channels = 1;
  size_t frames() const { return samples.size() / size_t(channels); }
};
using ClipPtr = std::shared_ptr<const Clip>;

using Signal = internal::EventSignal;

// One sound or one recording. The device thread changes only the atomic members and the recorded samples.
class Voice {
 public:
  Voice(std::shared_ptr<Signal> signal, BackendPtr backend, Format format, size_t period)
      : m_signal(std::move(signal)), m_backend(std::move(backend)), m_format(format), m_period(period) {}
  virtual ~Voice() = default;
  Voice(const Voice&) = delete;
  Voice& operator=(const Voice&) = delete;

  bool running() const { return m_running; }
  bool paused() const { return m_paused; }
  // How often the timer period passed.
  size_t ticks() const { return m_ticks; }
  // Frames played or recorded since the start of the data.
  size_t position() const { return m_position; }
  // True once after the voice ended by itself or by stop.
  bool takeEnd() { return !m_running && m_open.exchange(false); }

  // Whether a stream is open, and the number of interrupts when it was opened.
  bool streaming() const { return m_streaming; }
  unsigned born() const { return m_born; }

  void start(unsigned interrupts) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_running) return;
    m_stream = nullptr;
    m_born = interrupts;
    m_paused = m_ended = false;
    m_running = m_open = m_streaming = true;
    try {
      m_stream = open();
    } catch (...) {
      m_running = m_open = m_streaming = false;
      throw;
    }
  }
  void pause() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_running) return;
    const double latency = m_stream ? m_stream->latency() : 0;
    closeStream();
    if (!m_running) return;
    rewind(size_t(latency * m_format.rate));
    m_paused = true;
    m_running = false;
    m_signal->raise(Signal::audio);
  }
  void stop() {
    std::lock_guard<std::mutex> lock(m_mutex);
    closeStream();
    const bool ran = m_running.exchange(false);
    m_paused = false;
    if (ran) m_signal->raise(Signal::audio);
  }
  // Closes the stream of a voice that ended, or whose device stopped.
  void tidy() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_stream) return;
    if (!m_ended && m_stream->alive()) return;
    closeStream();
    if (m_running.exchange(false)) m_signal->raise(Signal::audio);
  }

 protected:
  // Opens the stream; called with the lock.
  virtual StreamPtr open() = 0;
  virtual void rewind(size_t) {}
  // Called by the device thread.
  void advance(size_t frames) {
    m_position += frames;
    if (m_period == 0) return;
    m_sinceTick += frames;
    if (m_sinceTick < m_period) return;
    m_ticks += m_sinceTick / m_period;
    m_sinceTick %= m_period;
    m_signal->raise(Signal::audio);
  }
  void finish() {
    if (m_ended.exchange(true)) return;
    m_running = false;
    m_signal->raise(Signal::audio);
  }

  void closeStream() {
    m_stream = nullptr;
    m_streaming = false;
  }

  std::shared_ptr<Signal> m_signal;
  BackendPtr m_backend;
  Format m_format;
  std::atomic<size_t> m_position{0}, m_ticks{0};
  size_t m_period, m_sinceTick = 0;
  std::atomic<bool> m_running{false}, m_paused{false}, m_ended{false}, m_open{false}, m_streaming{false};
  std::atomic<unsigned> m_born{0};
  std::mutex m_mutex;
  StreamPtr m_stream;
};
using VoicePtr = std::shared_ptr<Voice>;

// Plays the frames first ... last - 1 of a clip.
class Player : public Voice {
 public:
  Player(std::shared_ptr<Signal> signal, BackendPtr backend, ClipPtr clip, double rate, int device, size_t first,
         size_t last, size_t period)
      : Voice(std::move(signal), std::move(backend), Format{rate, clip->channels, device}, period),
        m_clip(std::move(clip)),
        m_first(first),
        m_last(last) {
    m_position = first;
  }
  ~Player() override { m_stream = nullptr; }

 protected:
  StreamPtr open() override {
    m_draining = false;
    return m_backend->play(m_format,
                           [this](float* out, size_t frames, double latency) { render(out, frames, latency); });
  }
  void rewind(size_t frames) override { m_position -= std::min<size_t>(frames, m_position - m_first); }

 private:
  void render(float* out, size_t frames, double latency) {
    const size_t channels = size_t(m_clip->channels), at = m_position;
    const size_t n = m_ended ? 0 : std::min(frames, m_last - at);
    std::copy_n(m_clip->samples.data() + at * channels, n * channels, out);
    std::fill(out + n * channels, out + frames * channels, 0.f);
    if (m_ended) return;
    if (n > 0) advance(n);
    if (m_position < m_last) return;
    // The last samples are still in the buffer of the device.
    m_tail = (m_draining ? m_tail : latency * m_format.rate + double(n)) - double(frames);
    m_draining = true;
    if (m_tail <= 0) finish();
  }

  ClipPtr m_clip;
  size_t m_first, m_last;
  double m_tail = 0;  // frames of silence that remain after the last sample
  bool m_draining = false;
};

// Records until stop, or until it has limit frames.
class Recording : public Voice {
 public:
  Recording(std::shared_ptr<Signal> signal, BackendPtr backend, Format format, size_t limit, size_t period)
      : Voice(std::move(signal), std::move(backend), format, period), m_limit(limit) {}
  ~Recording() override { m_stream = nullptr; }
  std::vector<float> samples() const {
    std::lock_guard<std::mutex> lock(m_data);
    return m_samples;
  }

 protected:
  StreamPtr open() override {
    return m_backend->record(m_format, [this](const float* in, size_t frames) { take(in, frames); });
  }

 private:
  void take(const float* in, size_t frames) {
    if (m_ended) return;
    const size_t n = std::min(frames, m_limit - m_position);
    {
      std::lock_guard<std::mutex> lock(m_data);
      m_samples.insert(m_samples.end(), in, in + n * size_t(m_format.channels));
    }
    if (n > 0) advance(n);
    if (m_position >= m_limit) finish();
  }

  mutable std::mutex m_data;
  std::vector<float> m_samples;
  size_t m_limit;
};

// Starts voices and closes their streams when they end. Only active can be called from other threads.
class Engine {
 public:
  explicit Engine(std::shared_ptr<Signal> signal) : m_signal(std::move(signal)) {}
  ~Engine() { close(); }
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  Backend& backend() { return *shared(); }
  void setBackend(BackendPtr b) {
    stopAll();
    m_backend = std::move(b);
  }

  VoicePtr player(ClipPtr clip, double rate, int device, size_t first, size_t last, size_t period) {
    return std::make_shared<Player>(m_signal, shared(), std::move(clip), rate, device, first, last, period);
  }
  std::shared_ptr<Recording> recorder(const Format& f, size_t limit, size_t period) {
    return std::make_shared<Recording>(m_signal, shared(), f, limit, period);
  }
  void start(const VoicePtr& v) {
    if (m_closed) noDevice("the interpreter ends");
    v->start(m_signal->interrupts);
    {
      std::lock_guard<std::mutex> lock(m_signal->mutex);
      const bool known = std::any_of(m_voices.begin(), m_voices.end(), [&](const auto& w) { return same(w, v); });
      if (!known) m_voices.push_back(v);
      m_active = true;
      if (!m_keeper.joinable()) m_keeper = std::thread([this] { keep(); });
    }
    m_signal->changed.notify_all();
  }
  // Plays a sound that nothing refers to; it mixes with the other sounds.
  void sound(ClipPtr clip, double rate) {
    const size_t n = clip->frames();
    const VoicePtr v = player(std::move(clip), rate, -1, 0, n, 0);
    start(v);
    std::lock_guard<std::mutex> lock(m_signal->mutex);
    m_sounds.push_back(v);
  }
  size_t sounds() const {
    std::lock_guard<std::mutex> lock(m_signal->mutex);
    return size_t(std::count_if(m_sounds.begin(), m_sounds.end(), [](const VoicePtr& v) { return v->running(); }));
  }
  void stopSounds() {
    std::vector<VoicePtr> v;
    {
      std::lock_guard<std::mutex> lock(m_signal->mutex);
      v.swap(m_sounds);
    }
    for (const VoicePtr& x : v) x->stop();
  }
  void stopAll() {
    stopSounds();
    for (const VoicePtr& x : voices()) x->stop();
  }
  bool running() {
    const std::vector<VoicePtr> v = voices();
    return std::any_of(v.begin(), v.end(), [](const VoicePtr& p) { return p->running(); });
  }
  // Whether a voice plays or records. A signal handler can call it.
  bool active() const { return m_active; }

  // Whether callbacks of players or recorders are due; forgets it.
  bool takePending() { return m_signal->take(Signal::audio); }
  void close() {
    stopAll();
    {
      std::lock_guard<std::mutex> lock(m_signal->mutex);
      m_closed = true;
    }
    m_signal->changed.notify_all();
    if (m_keeper.joinable()) m_keeper.join();
  }

 private:
  const BackendPtr& shared() {
    if (!m_backend) m_backend = defaultBackend();
    return m_backend;
  }
  std::vector<VoicePtr> voices() {
    std::lock_guard<std::mutex> lock(m_signal->mutex);
    std::vector<VoicePtr> v;
    for (const auto& w : m_voices)
      if (VoicePtr p = w.lock()) v.push_back(std::move(p));
    return v;
  }
  // Compares without a new reference: the last reference must not go away while the mutex is locked.
  static bool same(const std::weak_ptr<Voice>& a, const VoicePtr& b) {
    return !a.owner_before(b) && !b.owner_before(a);
  }
  // The thread that closes streams, because a device thread cannot close its own stream.
  void keep() {
    while (true) {
      std::vector<VoicePtr> ended, all = voices();
      for (const VoicePtr& v : all) {
        if (v->born() != m_signal->interrupts) v->stop();
        v->tidy();
      }
      std::unique_lock<std::mutex> lock(m_signal->mutex);
      const auto over = [](const auto& p) { return !p || !p->running(); };
      for (VoicePtr& v : m_sounds)
        if (over(v)) ended.push_back(std::move(v));
      m_sounds.erase(std::remove(m_sounds.begin(), m_sounds.end(), nullptr), m_sounds.end());
      const auto silent = [&](const std::weak_ptr<Voice>& w) {
        return w.expired() ||
               std::any_of(all.begin(), all.end(), [&](const auto& v) { return same(w, v) && !v->streaming(); });
      };
      m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), silent), m_voices.end());
      m_active = !m_voices.empty();
      if (m_closed) break;
      if (m_voices.empty())
        m_signal->changed.wait(lock, [&] { return m_closed || !m_voices.empty(); });
      else
        m_signal->changed.wait_for(lock, std::chrono::milliseconds(50));
      lock.unlock();
    }
  }

  std::shared_ptr<Signal> m_signal;
  BackendPtr m_backend;
  std::vector<std::weak_ptr<Voice>> m_voices;  // those with a stream; guarded by the mutex of the signal, as m_sounds
  std::vector<VoicePtr> m_sounds;
  std::thread m_keeper;
  std::atomic<bool> m_active{false};
  bool m_closed = false;
};

}  // namespace audio
}  // namespace EigenKleid

#endif  // EigenKleid_AudioEngine_H
