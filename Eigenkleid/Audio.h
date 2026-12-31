// Eigenkleid: the interface of an audio backend, and the choice of the default backend.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Audio_H
#define Eigenkleid_Audio_H

#include "Host.h"
#include "Token.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ThreadSafe.h"

namespace Eigenkleid {
namespace audio {

struct Device {
  std::string name, driver;
  bool isDefault = false;
};

// The data that a program plays or records; the backend converts it to the format of the device.
struct Format {
  double rate = 44100;
  int channels = 1;
  int device = -1;  // position in outputs() or inputs(), or -1 for the default device
};

// The device calls these functions on a thread of its own with interleaved samples from -1 to 1. latency is the time
// in seconds until the first of these samples is heard, or a little more.
using Render = std::function<void(float* out, size_t frames, double latency)>;
using Capture = std::function<void(const float* in, size_t frames)>;

// A running stream. The destructor stops it; after that, no callback runs.
struct Stream {
  virtual ~Stream() = default;
  // The latency that the render callback gets.
  virtual double latency() const { return 0; }
  // False when the device stopped by itself, for example because it was removed.
  virtual bool alive() const { return true; }
};
using StreamPtr = std::unique_ptr<Stream>;

// Samples of a file with their format.
struct FileData {
  std::string format;  // "WAV", "FLAC" or "MP3"
  double rate = 0;
  int channels = 0, bits = 0;  // bits is 0 for a compressed format without a sample size
  uint64_t frames = 0;
  std::vector<float> samples;  // interleaved, frames first ... last
};

// play and record start at once, or raise an error. Each stream mixes with the others.
struct Backend {
  virtual ~Backend() = default;
  virtual std::string api() const = 0;
  // Both functions look for the devices again.
  virtual std::vector<Device> outputs() = 0;
  virtual std::vector<Device> inputs() = 0;
  virtual StreamPtr play(const Format& format, Render render) = 0;
  virtual StreamPtr record(const Format& format, Capture capture) = 0;
  // Frames first ... last - 1 of a file that is not WAV, or false when the format is unknown.
  virtual bool decode(const std::string& path, uint64_t first, uint64_t last, FileData& out) {
    (void)path, (void)first, (void)last, (void)out;
    return false;
  }
};
using BackendPtr = std::shared_ptr<Backend>;

[[noreturn]] inline void noDevice(const std::string& why) {
  throw Error("There is no audio device: " + why, SourceLoc(), "Eigenkleid:audio:noDevice");
}

// A computer without audio devices.
struct NullBackend : Backend {
  std::string why;
  explicit NullBackend(std::string w = "audio is off") : why(std::move(w)) {}
  std::string api() const override { return "none"; }
  std::vector<Device> outputs() override { return {}; }
  std::vector<Device> inputs() override { return {}; }
  StreamPtr play(const Format&, Render) override { noDevice(why); }
  StreamPtr record(const Format&, Capture) override { noDevice(why); }
};

#ifdef EIGENKLEID_WITH_AUDIO
BackendPtr deviceBackend();  // src/Audio.cpp
#endif

// The backend of an interpreter without a backend of its own. The environment variable EIGENKLEID_AUDIO=none gives a
// computer without devices.
inline BackendPtr defaultBackend() {
  if (internal::Environment::get("EIGENKLEID_AUDIO") == "none")
    return std::make_shared<NullBackend>("EIGENKLEID_AUDIO is 'none'");
#ifdef EIGENKLEID_WITH_AUDIO
  if constexpr (host::audioDevices) return deviceBackend();
#endif
  return std::make_shared<NullBackend>("this build does not have EIGENKLEID_WITH_AUDIO");
}

}  // namespace audio
}  // namespace Eigenkleid

#endif  // Eigenkleid_Audio_H
