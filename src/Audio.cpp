// Eigenkleid: the audio backend for Core Audio, PulseAudio, ALSA and WASAPI, with miniaudio.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/Audio.h"

#include <algorithm>
#include <fstream>
#include <mutex>

#define MA_API static
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_COREAUDIO
#define MA_ENABLE_PULSEAUDIO
#define MA_ENABLE_ALSA
#define MA_ENABLE_WASAPI
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MA_NO_ENCODING
#define MINIAUDIO_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "miniaudio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace Eigenkleid {
namespace audio {
namespace {

// The connection to the audio system, kept open while a stream uses it.
struct Context {
  ma_context context;
  bool open = false;
  std::string error;
  Context() {
    const ma_backend order[] = {ma_backend_coreaudio, ma_backend_wasapi, ma_backend_pulseaudio, ma_backend_alsa};
    ma_context_config c = ma_context_config_init();
    c.pulse.pApplicationName = "Eigenkleid";
    const ma_result r = ma_context_init(order, 4, &c, &context);
    open = r == MA_SUCCESS;
    if (!open) error = ma_result_description(r);
  }
  ~Context() {
    if (open) ma_context_uninit(&context);
  }
  Context(const Context&) = delete;
  Context& operator=(const Context&) = delete;
};

struct DeviceStream : Stream {
  std::shared_ptr<Context> context;
  Render render;
  Capture capture;
  ma_device device;
  bool open = false;

  ~DeviceStream() override {
    if (open) ma_device_uninit(&device);
  }
  static void onData(ma_device* d, void* out, const void* in, ma_uint32 frames) {
    DeviceStream& s = *static_cast<DeviceStream*>(d->pUserData);
    if (s.render && out) s.render(static_cast<float*>(out), frames, s.latency());
    if (s.capture && in) s.capture(static_cast<const float*>(in), frames);
  }
  double latency() const override {
    return double(device.playback.internalPeriodSizeInFrames) * device.playback.internalPeriods /
           std::max<double>(device.playback.internalSampleRate, 1);
  }
  bool alive() const override {
    const ma_device_state s = ma_device_get_state(&device);
    return s == ma_device_state_started || s == ma_device_state_starting;
  }
};

class DeviceBackend : public Backend {
 public:
  std::string api() const override {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_context && m_context->open ? ma_get_backend_name(m_context->context.backend) : "none";
  }
  std::vector<Device> outputs() override { return list(false); }
  std::vector<Device> inputs() override { return list(true); }
  StreamPtr play(const Format& f, Render render) override {
    auto s = std::make_unique<DeviceStream>();
    s->render = std::move(render);
    return start(std::move(s), f, false);
  }
  StreamPtr record(const Format& f, Capture capture) override {
    auto s = std::make_unique<DeviceStream>();
    s->capture = std::move(capture);
    return start(std::move(s), f, true);
  }
  bool decode(const std::string& path, uint64_t first, uint64_t last, FileData& out) override {
    struct Decoder {
      ma_decoder d;
      bool open = false;
      ~Decoder() {
        if (open) ma_decoder_uninit(&d);
      }
    } d;
    const std::pair<ma_encoding_format, const char*> formats[] = {{ma_encoding_format_flac, "FLAC"},
                                                                  {ma_encoding_format_mp3, "MP3"}};
    for (const auto& format : formats) {
      ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 0, 0);
      c.encodingFormat = format.first;
      if (ma_decoder_init_file(path.c_str(), &c, &d.d) != MA_SUCCESS) continue;
      d.open = true;
      out.format = format.second;
      break;
    }
    if (!d.open) return false;
    ma_uint32 channels = 0, rate = 0;
    ma_uint64 frames = 0;
    ma_decoder_get_data_format(&d.d, nullptr, &channels, &rate, nullptr, 0);
    ma_decoder_get_length_in_pcm_frames(&d.d, &frames);
    out.channels = int(channels);
    out.rate = rate;
    out.frames = frames;
    out.bits = out.format == "FLAC" ? flacBits(path) : 0;
    last = std::min<uint64_t>(last, frames);
    first = std::min(first, last);
    out.samples.resize(size_t(last - first) * channels);
    if (first > 0) ma_decoder_seek_to_pcm_frame(&d.d, first);
    ma_uint64 done = 0;
    if (last > first) ma_decoder_read_pcm_frames(&d.d, out.samples.data(), last - first, &done);
    out.samples.resize(size_t(done) * channels);
    return true;
  }

 private:
  mutable std::mutex m_mutex;
  std::shared_ptr<Context> m_context;

  // The sample size in the STREAMINFO block at the start of a FLAC file. Ref: van Beurden & Weaver, RFC 9639
  // (2024) 8.2. https://doi.org/10.17487/RFC9639
  static int flacBits(const std::string& path) {
    unsigned char b[22] = {};
    std::ifstream f(path, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(b), sizeof b) || std::string(b, b + 4) != "fLaC") return 0;
    return ((b[20] & 1) << 4 | b[21] >> 4) + 1;
  }
  // Called with the lock. A failed connection is tried again the next time.
  std::shared_ptr<Context> context() {
    if (!m_context || !m_context->open) m_context = std::make_shared<Context>();
    return m_context;
  }
  static std::vector<ma_device_info> find(Context& c, bool input) {
    ma_device_info *out = nullptr, *in = nullptr;
    ma_uint32 nout = 0, nin = 0;
    if (!c.open || ma_context_get_devices(&c.context, &out, &nout, &in, &nin) != MA_SUCCESS) return {};
    return input ? std::vector<ma_device_info>(in, in + nin) : std::vector<ma_device_info>(out, out + nout);
  }
  std::vector<Device> list(bool input) {
    std::lock_guard<std::mutex> lock(m_mutex);
    Context& c = *context();
    std::vector<Device> v;
    for (const ma_device_info& d : find(c, input))
      v.push_back({d.name, ma_get_backend_name(c.context.backend), d.isDefault != 0});
    return v;
  }
  StreamPtr start(std::unique_ptr<DeviceStream> s, const Format& f, bool input) {
    std::lock_guard<std::mutex> lock(m_mutex);
    s->context = context();
    if (!s->context->open) noDevice(s->context->error);
    const char* kind = input ? "input" : "output";
    // The list of the devices takes time, so the default device is opened without it.
    std::vector<ma_device_info> all;
    if (f.device >= 0) all = find(*s->context, input);
    if (f.device >= int(all.size())) noDevice(std::string("the ") + kind + " was removed");
    ma_device_config c = ma_device_config_init(input ? ma_device_type_capture : ma_device_type_playback);
    c.sampleRate = ma_uint32(f.rate);
    c.dataCallback = &DeviceStream::onData;
    c.pUserData = s.get();
    if (input) {
      c.capture.format = ma_format_f32;
      c.capture.channels = ma_uint32(f.channels);
      c.capture.pDeviceID = f.device < 0 ? nullptr : &all[size_t(f.device)].id;
    } else {
      c.playback.format = ma_format_f32;
      c.playback.channels = ma_uint32(f.channels);
      c.playback.pDeviceID = f.device < 0 ? nullptr : &all[size_t(f.device)].id;
    }
    ma_result r = ma_device_init(&s->context->context, &c, &s->device);
    s->open = r == MA_SUCCESS;
    if (s->open) r = ma_device_start(&s->device);
    if (r != MA_SUCCESS && find(*s->context, input).empty()) noDevice(std::string("the computer has no ") + kind);
    if (r != MA_SUCCESS)
      throw Error(std::string("The audio ") + kind + " cannot be opened: " + ma_result_description(r), SourceLoc(),
                  "Eigenkleid:audio:deviceError");
    return s;
  }
};

}  // namespace

BackendPtr deviceBackend() {
  static const BackendPtr backend = std::make_shared<DeviceBackend>();
  return backend;
}

}  // namespace audio
}  // namespace Eigenkleid
