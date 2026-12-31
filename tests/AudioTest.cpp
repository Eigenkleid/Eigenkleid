// Tests of the audio functions with a backend in memory; no test makes a sound or needs a device.
// SPDX-License-Identifier: MPL-2.0
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "Eigenkleid.h"
#include "Eigenkleid/AudioMemory.h"
#include "EvalValue.h"

namespace {

using Eigenkleid::Array;
using Eigenkleid::audio::MemoryBackend;
using Interp = Eigenkleid::Interpreter<>;

// No interpreter of this test program uses a real device.
const bool g_noDevice = [] {
#ifdef _WIN32
  _putenv_s("EIGENKLEID_AUDIO", "none");
#else
  setenv("EIGENKLEID_AUDIO", "none", 1);
#endif
  return true;
}();

double seconds(std::chrono::steady_clock::time_point begin) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
}

class Audio : public ::testing::Test {
 protected:
  std::shared_ptr<MemoryBackend> backend = std::make_shared<MemoryBackend>(20);
  std::string shown;
  Interp in;

  void SetUp() override {
    in.setOutput([this](const std::string& s, bool) { shown += s; });
    in.setAudioBackend(backend);
  }
  // The time of the sounds then only moves with backend->advance.
  void useManualClock(double latency = 0) {
    backend = std::make_shared<MemoryBackend>(0, latency);
    in.setAudioBackend(backend);
  }
  // Runs code that must still wait at the time before, and that must end at the time after that.
  void endsBetween(const std::string& code, double before, double after) {
    const size_t streams = backend->count() + 1;
    std::atomic<bool> ended{false};
    bool early = false;
    std::thread clock([&] {
      if (!soon([&] { return backend->count() >= streams; })) return;
      backend->advance(before);
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      early = ended;
      backend->advance(after - before);
    });
    in.eval(code);
    ended = true;
    clock.join();
    EXPECT_FALSE(early) << code;
  }
  bool holds(const std::string& code) { return truthOf(in.eval(code + ";"), code); }
  std::string errorOf(const std::string& code) {
    try {
      in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return "";
  }
  template <typename Pred>
  bool soon(Pred ready) {
    const auto begin = std::chrono::steady_clock::now();
    while (!ready() && seconds(begin) < 100) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    return ready();
  }
  void finishSounds() {
    ASSERT_TRUE(soon([&] { return !in.audioRuns() && backend->openStreams() == 0; }));
  }
};

TEST_F(Audio, SoundPlaysTheSamples) {
  in.eval("sound([0 0.5 -0.5 0.25 2 -3 NaN], 1000);");
  finishSounds();
  ASSERT_EQ(backend->count(), 1u);
  EXPECT_EQ(backend->format(0).rate, 1000);
  EXPECT_EQ(backend->format(0).channels, 1);
  const std::vector<float> s = backend->samples(0);
  const std::vector<float> expected = {0, 0.5f, -0.5f, 0.25f, 32767.f / 32768, -1, 0, 0};
  ASSERT_GE(s.size(), expected.size());
  for (size_t k = 0; k < expected.size(); ++k) EXPECT_EQ(s[k], expected[k]) << k;
}

TEST_F(Audio, SoundChannelsRatesBitsAndClasses) {
  in.eval("sound([0.1 -0.1; 0.2 -0.2; 0.3 -0.3], 22050, 8);");
  in.eval("sound(int16([16384; -32768]));");
  in.eval("sound(uint8([128; 255; 0]), [], []);");
  in.eval("sound([1 2 3; -1 -2 -3] / 8, 8000, 24);");
  finishSounds();
  ASSERT_EQ(backend->count(), 4u);
  EXPECT_EQ(backend->format(0).channels, 2);
  EXPECT_EQ(backend->format(0).rate, 22050);
  const std::vector<float> s = backend->samples(0);
  EXPECT_EQ(s[0], 13.f / 128);
  EXPECT_EQ(s[1], -13.f / 128);
  EXPECT_EQ(s[4], 38.f / 128);
  EXPECT_EQ(backend->format(1).rate, 8192);
  EXPECT_EQ(backend->samples(1)[0], 0.5f);
  EXPECT_EQ(backend->samples(1)[1], -1.f);
  EXPECT_EQ(backend->samples(2)[1], 127.f / 128);
  EXPECT_EQ(backend->samples(2)[2], -1.f);
  EXPECT_EQ(backend->format(3).channels, 2);
  EXPECT_EQ(backend->samples(3)[2], 0.25f);
  EXPECT_EQ(backend->samples(3)[3], -0.25f);
}

TEST_F(Audio, SoundscScales) {
  in.eval("soundsc([1 -4 2], 8000); soundsc([0 5 10], 8000, [0 10]); soundsc([0 1], [0 4]);");
  in.eval("soundsc([0 1], 8000, 16, [-2 2]); soundsc([0 0 0]);");
  finishSounds();
  ASSERT_EQ(backend->count(), 5u);
  EXPECT_EQ(backend->samples(0)[0], 0.25f);
  EXPECT_EQ(backend->samples(0)[1], -1.f);
  EXPECT_EQ(backend->samples(0)[2], 0.5f);
  EXPECT_EQ(backend->samples(1)[0], -1.f);
  EXPECT_EQ(backend->samples(1)[1], 0.f);
  EXPECT_EQ(backend->samples(2)[1], -0.5f);
  EXPECT_EQ(backend->format(2).rate, 8192);
  EXPECT_EQ(backend->samples(3)[1], 0.5f);
  EXPECT_EQ(backend->samples(4)[0], 0.f);
}

TEST_F(Audio, ArgumentErrors) {
  for (const char* code : {"sound(1, 0)",
                           "sound(1, -1)",
                           "sound(1, [1 2])",
                           "sound(1, 1e7)",
                           "sound(1, [], 9)",
                           "sound([])",
                           "sound('a')",
                           "sound(ones(3))",
                           "sound(1i)",
                           "soundsc(1, [2 1])",
                           "soundsc(1, [1 2 3])",
                           "soundsc(1, 8000, 8, [2 1])",
                           "audioplayer([])",
                           "audioplayer(1)",
                           "audioplayer([])",
                           "audioplayer(1, 8000, 32)",
                           "audioplayer(1, 8000, 8, 7)",
                           "audiorecorder(8000)",
                           "audiorecorder(8000, 8)",
                           "audiorecorder(8000, 8, 3)",
                           "audiorecorder(8000, 8, 1, 1)",
                           "play(audioplayer(ones(10, 1), 8000), 11)",
                           "play(audioplayer(ones(10, 1), 8000), [3 2])",
                           "record(audiorecorder, -1)",
                           "recordblocking(audiorecorder)",
                           "getaudiodata(audiorecorder)",
                           "audiodevinfo(2)",
                           "audiodevinfo(0, 5)",
                           "p = audioplayer(1, 8000); p.TotalSamples = 2;",
                           "p = audioplayer(1, 8000); p.StopFcn = 3;",
                           "beep('x')"})
    EXPECT_NE(errorOf(code), "") << code;
  EXPECT_EQ(backend->count(), 0u);
}

TEST_F(Audio, SoundReturnsAtOnceAndMixes) {
  // The clock stands still, so a call that waits for the end of its sound does not return.
  useManualClock();
  in.eval("sound(zeros(80000, 1), 8000); sound(zeros(80000, 1), 8000);");
  EXPECT_EQ(backend->openStreams(), 2u);
  in.eval("clear sound");
  EXPECT_EQ(backend->openStreams(), 0u);
  EXPECT_FALSE(in.audioRuns());
}

TEST_F(Audio, InterruptStopsAndEndsTheWait) {
  useManualClock();
  in.eval("p = audioplayer(zeros(80000, 1), 8000); sound(zeros(80000, 1), 8000);");
  std::thread other([&] {
    if (soon([&] { return backend->count() == 2; })) in.requestInterrupt();
  });
  EXPECT_EQ(errorOf("playblocking(p)"), "Eigenkleid:interrupted");
  other.join();
  finishSounds();
  // An interrupt from before does not stop a new sound.
  in.eval("play(p); pause(0.2);");
  EXPECT_TRUE(holds("isplaying(p)"));
}

TEST_F(Audio, StreamsCloseWithTheInterpreter) {
  useManualClock();
  {
    Interp local;
    local.setAudioBackend(backend);
    local.eval("sound(zeros(80000, 1), 8000); p = audioplayer(zeros(80000, 1), 8000); play(p);");
    local.eval("p.StopFcn = @(~, ~) isplaying(p);");
    EXPECT_EQ(backend->openStreams(), 2u);
  }
  EXPECT_EQ(backend->openStreams(), 0u);
  in.eval("p = audioplayer(zeros(80000, 1), 8000); play(p);");
  EXPECT_EQ(backend->openStreams(), 1u);
  in.eval("clear p");
  EXPECT_EQ(backend->openStreams(), 0u);
  in.eval("p = audioplayer(zeros(80000, 1), 8000); play(p); delete(p);");
  EXPECT_EQ(backend->openStreams(), 0u);
}

// The end of the interpreter closes the streams and frees objects that refer to each other through callbacks.
TEST_F(Audio, CyclesCloseWithTheInterpreter) {
  const std::string play = "a = audioplayer(zeros(1, 50000), 1000); ", rec = "r = audiorecorder(8000, 16, 1); ";
  for (const std::string& code : std::vector<std::string>{
           play + "a.StopFcn = @(varargin) disp(a.Tag); play(a);",
           play + "a.UserData = {a}; play(a); pause(a); resume(a);",
           play + "b = audioplayer(zeros(1, 50000), 1000); a.StopFcn = @(varargin) play(b); "
                  "b.StopFcn = @(varargin) play(a); play(a); play(b); clear b",
           play + rec +
               "a.TimerFcn = @(varargin) stop(r); r.StopFcn = @(varargin) play(a); r.UserData = a; "
               "a.TimerPeriod = 1000; play(a); record(r); clear r",
           rec + "r.TimerFcn = @(varargin) r.TotalSamples; record(r); a = r; clear r",
       }) {
    auto device = std::make_shared<MemoryBackend>(0);
    std::weak_ptr<Eigenkleid::HandleObject> object;
    {
      Interp other;
      other.setAudioBackend(device);
      ASSERT_NO_THROW(other.eval(code)) << code;
      object = handleIn(other.var("a"), code);
      EXPECT_FALSE(object.expired()) << code;
      EXPECT_GT(device->openStreams(), 0u) << code;
    }
    EXPECT_EQ(device->openStreams(), 0u) << code;
    EXPECT_TRUE(object.expired()) << code;
  }
  // The host program keeps a player longer than the interpreter.
  auto device = std::make_shared<MemoryBackend>(0);
  Array kept;
  {
    Interp other;
    other.setAudioBackend(device);
    kept = other.eval(play + "a.StopFcn = @(varargin) play(a); a.Tag = 'x'; play(a); a;");
  }
  EXPECT_EQ(device->openStreams(), 0u);
  Array tag;
  const Eigenkleid::ObjectPtr player = handleIn(kept, "a");
  ASSERT_TRUE(player);
  EXPECT_TRUE(player->property("Tag", tag) && tag.text() == "x");
}

// A callback after the last statement does not change the value of eval.
TEST_F(Audio, ValueOfEvalWithCallbacks) {
  useManualClock();
  in.eval(
      "ticks = 0; a = audioplayer(zeros(1, 50000), 1000); a.TimerFcn = @tick; play(a);\n"
      "function tick(varargin), local = -1; assignin('base', 'ticks', evalin('base', 'ticks') + 1); end");
  for (int k = 0; k < 5; ++k) {
    const double before = numberOf(in.var("ticks"), "ticks");
    backend->advance(0.2);
    EXPECT_TRUE(handleIn(in.eval("a;"), "a"));
    EXPECT_GT(numberOf(in.var("ticks"), "ticks"), before);
    backend->advance(0.2);
    EXPECT_EQ(numberOf(in.eval("6 * 7;"), "6 * 7"), 42);
  }
}

TEST_F(Audio, PlayerProperties) {
  EXPECT_TRUE(
      holds("p = audioplayer([-1 1; 0 0; 1 1], 44100, 8); isequal({p.SampleRate p.BitsPerSample p.NumChannels "
            "p.TotalSamples p.CurrentSample p.Running p.DeviceID p.Type}, "
            "{44100 8 2 3 1 'off' -1 'audioplayer'})"));
  EXPECT_TRUE(
      holds("p.Tag = 'a'; p.UserData = {1}; p.SampleRate = 8000; isequal({p.Tag p.UserData p.SampleRate}, "
            "{'a' {1} 8000})"));
  EXPECT_TRUE(holds("isequal(get(p, 'sampleRATE'), 8000) && isequal(get(p, {'Tag', 'Running'}), {'a', 'off'})"));
  EXPECT_TRUE(holds("set(p, 'tag', 'b', 'UserData', 4); q = p; strcmp(q.Tag, 'b') && q.UserData == 4"));
  EXPECT_TRUE(holds("s = set(p); s.Tag = 'c'; set(p, s); s = get(p); strcmp(s.Tag, 'c') && s.TotalSamples == 3"));
  EXPECT_TRUE(holds("set(p, {'Tag', 'UserData'}, {'d', 5}); strcmp(p.Tag, 'd') && p.UserData == 5"));
  EXPECT_TRUE(holds("p.NumberOfChannels == 2 && isa(p, 'audioplayer') && isa(p, 'handle') && isvalid(p)"));
  EXPECT_EQ(errorOf("set(p, 'Running', 'on')"), "Eigenkleid:audio:readOnly");
  EXPECT_EQ(errorOf("get(p, 'nothing')"), "Eigenkleid:audio:badProperty");
  shown.clear();
  in.eval("p");
  EXPECT_NE(shown.find("SampleRate: 8000"), std::string::npos) << shown;
}

TEST_F(Audio, PlayblockingTakesTheTimeOfTheSound) {
  useManualClock();
  in.eval("p = audioplayer(0.5 * ones(2400, 1), 8000);");
  // The last of the blocks of 8 ms starts at 0.296 s.
  endsBetween("playblocking(p);", 0.295, 0.297);
  EXPECT_TRUE(holds("~isplaying(p) && p.CurrentSample == 1"));
  endsBetween("playblocking(p, [801 1200]);", 0.047, 0.049);
  const std::vector<float> s = backend->samples(1);
  EXPECT_EQ(std::count(s.begin(), s.end(), 0.5f), 400);
}

TEST_F(Audio, LatencyKeepsTheStreamOpen) {
  useManualClock(0.2);
  // 80 samples and the latency are 0.21 s; the last block starts at 0.208 s.
  endsBetween("playblocking(audioplayer(ones(80, 1), 8000));", 0.207, 0.209);
  EXPECT_EQ(backend->samples(0).size(), 27u * 64);
}

TEST_F(Audio, PauseResumeStop) {
  useManualClock();
  in.eval("y = (1:16000)' / 32768; p = audioplayer(y, 8000); play(p);");
  backend->advance(0.15);
  EXPECT_TRUE(holds("isplaying(p) && strcmp(p.Running, 'on') && p.CurrentSample == 19 * 64 + 1"));
  in.eval("pause(p); n = p.CurrentSample;");
  backend->advance(0.05);
  EXPECT_TRUE(holds("~isplaying(p) && p.CurrentSample == n && n == 19 * 64 + 1"));
  EXPECT_EQ(backend->openStreams(), 0u);
  in.eval("resume(p);");
  EXPECT_TRUE(holds("isplaying(p)"));
  backend->advance(0.02);
  // The second stream goes on with the next sample.
  EXPECT_EQ(backend->samples(1)[0], float(numberOf(in.eval("n;"), "n") / 32768));
  EXPECT_TRUE(holds("stop(p); ~isplaying(p) && p.CurrentSample == 1"));
  in.eval("resume(p);");
  backend->advance(0);
  in.eval("play(p); p.stop(); p.play(); p.pause();");
  EXPECT_EQ(backend->samples(2)[0], 1.f / 32768);
  EXPECT_EQ(backend->openStreams(), 0u);
}

TEST_F(Audio, Callbacks) {
  useManualClock();
  in.eval("global log; log = {}; p = audioplayer(zeros(8000, 1), 8000);");
  in.eval(
      "p.StartFcn = 'global log; log{end+1} = ''start'';'; p.TimerPeriod = 0.1; n = containers.Map('KeyType', "
      "'char', 'ValueType', 'any'); n('t') = 0;");
  in.eval("p.TimerFcn = @(q, e) n.keys(); p.StopFcn = {@(q, e, t, m) set(q, 'UserData', [t e.Type]), 'end', 1};");
  endsBetween("playblocking(p);", 0.99, 1);
  EXPECT_TRUE(holds("isequal(log, {'start'}) && strcmp(p.UserData, 'endStopFcn')"));
  // Callbacks also run between statements, and an error in one is only a warning.
  in.eval(
      "p.UserData = 0; p.StartFcn = []; p.StopFcn = @(q, e) error('no'); p.TimerFcn = @(q, e) set(q, 'UserData', "
      "q.UserData + 1);");
  in.eval("play(p);");
  for (int k = 1; k <= 3; ++k) {
    backend->advance(0.1);
    EXPECT_TRUE(holds("k = 1; p.UserData == " + std::to_string(k)));
  }
  EXPECT_EQ(shown.find("StopFcn"), std::string::npos) << shown;
  backend->advance(1);
  EXPECT_TRUE(holds("k = 1; ~isplaying(p) && p.UserData == 4"));
  EXPECT_NE(shown.find("StopFcn"), std::string::npos) << shown;
  // stop runs the callback once, before it returns.
  EXPECT_TRUE(
      holds("p.TimerFcn = []; p.UserData = 0; p.StopFcn = @(q, e) set(q, 'UserData', q.UserData + 1); play(p); "
            "stop(p); a = p.UserData; stop(p); pause(0.05); a == 1 && p.UserData == 1"));
}

TEST_F(Audio, Recorder) {
  std::vector<float> input;
  for (int k = 0; k < 4000; ++k) input.push_back(float(k % 256 - 128) / 128);
  backend->setInput(input);
  EXPECT_TRUE(
      holds("r = audiorecorder; isequal({r.SampleRate r.BitsPerSample r.NumChannels r.TotalSamples "
            "r.CurrentSample r.Running}, {8000 8 1 0 1 'off'}) && ~isrecording(r)"));
  EXPECT_EQ(errorOf("getaudiodata(r)"), "Eigenkleid:audiorecorder:empty");
  EXPECT_TRUE(
      holds("recordblocking(r, 0.25); x = getaudiodata(r); isequal(size(x), [2000 1]) && isa(x, 'double') && "
            "isequal(x, (mod(0:1999, 256)' - 128) / 128) && r.TotalSamples == 2000 && ~isrecording(r)"));
  EXPECT_TRUE(holds("u = getaudiodata(r, 'uint8'); isa(u, 'uint8') && isequal(u, uint8(mod(0:1999, 256)'))"));
  EXPECT_TRUE(holds("u = getaudiodata(r, 'int8'); isa(u, 'int8') && u(1) == -128 && u(256) == 127"));
  EXPECT_TRUE(holds("u = getaudiodata(r, 'int16'); isa(u, 'int16') && u(1) == -32768 && u(193) == 16384"));
  EXPECT_TRUE(holds("isa(getaudiodata(r, 'single'), 'single')"));
  EXPECT_NE(errorOf("getaudiodata(r, 'int32')"), "");
  EXPECT_TRUE(
      holds("p = getplayer(r); isa(p, 'audioplayer') && p.SampleRate == 8000 && p.BitsPerSample == 8 && "
            "p.TotalSamples == 2000"));
  EXPECT_TRUE(holds("p = play(r); isa(p, 'audioplayer')"));
  finishSounds();
  EXPECT_EQ(backend->samples(0)[1], -127.f / 128);
}

TEST_F(Audio, RecorderStates) {
  useManualClock();
  backend->setInput({0.5f, -0.5f});
  in.eval("r = audiorecorder(8000, 16, 2); record(r);");
  backend->advance(0.1);
  EXPECT_TRUE(holds("isrecording(r) && r.TotalSamples == 13 * 64"));
  in.eval("pause(r);");
  backend->advance(0.05);
  EXPECT_TRUE(holds("~isrecording(r) && r.TotalSamples == 13 * 64"));
  in.eval("resume(r);");
  backend->advance(0.1);
  EXPECT_TRUE(
      holds("stop(r); x = getaudiodata(r); isequal(size(x), [26 * 64, 2]) && size(x, 1) == r.TotalSamples && "
            "all(x(:, 1) == 0.5) && all(x(:, 2) == -0.5)"));
}

TEST_F(Audio, RemovedDeviceEndsTheWait) {
  useManualClock();
  std::thread other([&] {
    if (soon([&] { return backend->count() == 1; })) backend->unplug();
  });
  in.eval("playblocking(audioplayer(zeros(80000, 1), 8000));");
  other.join();
  finishSounds();
}

TEST_F(Audio, DeviceInformation) {
  EXPECT_TRUE(holds("d = audiodevinfo; strcmp(d.output.Name, 'Memory output') && d.input.ID == 0 && d.output.ID == 1"));
  EXPECT_TRUE(holds("audiodevinfo(0) == 1 && audiodevinfo(1) == 1"));
  EXPECT_TRUE(holds("strcmp(audiodevinfo(0, 1), 'Memory output') && audiodevinfo(1, 'Memory input') == 0"));
  EXPECT_TRUE(holds("strcmp(audiodevinfo(0, 1, 'DriverVersion'), 'memory')"));
  EXPECT_TRUE(holds("audiodevinfo(0, 44100, 16, 2) == 1 && audiodevinfo(0, 44100, 7, 2) == -1"));
  EXPECT_TRUE(holds("audiodevinfo(0, 1, 44100, 16, 1) && ~audiodevinfo(0, 1, 44100, 16, 9)"));
  EXPECT_TRUE(holds("p = audioplayer(zeros(8, 1), 8000, 16, 1); playblocking(p); p.DeviceID == 1"));
  EXPECT_EQ(backend->format(0).device, 0);
}

TEST_F(Audio, NoDevice) {
  Interp none;
  auto errorIn = [&](const char* code) {
    try {
      none.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return std::string();
  };
  EXPECT_EQ(errorIn("sound([0 1])"), "Eigenkleid:audio:noDevice");
  EXPECT_EQ(errorIn("p = audioplayer([0 1], 8000); play(p)"), "Eigenkleid:audio:noDevice");
  EXPECT_EQ(errorIn("record(audiorecorder)"), "Eigenkleid:audio:noDevice");
  EXPECT_EQ(errorIn("beep; clear sound; clear all"), "");
  EXPECT_EQ(numberOf(none.eval("audiodevinfo(0) + audiodevinfo(1);"), "audiodevinfo"), 0);
  EXPECT_EQ(numberOf(none.eval("d = audiodevinfo; isempty(d.input) && isempty(d.output);"), "audiodevinfo"), 1);
}

TEST_F(Audio, Beep) {
  EXPECT_TRUE(holds("beep; s = beep; beep off; beep; t = beep; beep on; strcmp(s, 'on') && strcmp(t, 'off')"));
  EXPECT_EQ(backend->count(), 1u);
}

TEST_F(Audio, WorkersHaveNoDevice) {
  in.eval("q = parpool(1); f = parfeval(@() sound([0 1]), 0); wait(f); e = f.Error; delete(q);");
  EXPECT_TRUE(holds("contains(e.message, 'worker')"));
  EXPECT_EQ(backend->count(), 0u);
}

TEST_F(Audio, PauseWaits) {
  const auto begin = std::chrono::steady_clock::now();
  in.eval("pause(0.1)");
  EXPECT_GE(seconds(begin), 0.09);
  in.eval("pause('off'); pause(inf); s = pause('on');");
  EXPECT_TRUE(holds("strcmp(s, 'off')"));
}

class AudioFile : public Audio {
 protected:
  std::string dir;
  void SetUp() override {
    Audio::SetUp();
    dir = in.eval("d = tempname; mkdir(d); f = fullfile(d, 'a.wav'); d;").text();
  }
  void TearDown() override {
    std::error_code e;
    std::filesystem::remove_all(dir, e);
  }
  void write(const std::string& bytes) { std::ofstream(dir + "/a.wav", std::ios::binary) << bytes; }
};

TEST_F(AudioFile, RoundTrip) {
  in.eval("y = [0 0.5; -0.5 0.25; -1 0.75; 0.125 -0.125; 3/128 5/128];");
  for (const char* bits : {"8", "16", "24", "32", "64"})
    EXPECT_TRUE(
        holds("audiowrite(f, y, 22050, 'BitsPerSample', " + std::string(bits) +
              "); [z, fs] = audioread(f); i = audioinfo(f); isequal(z, y) && isa(z, 'double') && fs == 22050 && "
              "i.BitsPerSample == " +
              bits +
              " && i.NumChannels == 2 && i.TotalSamples == 5 && "
              "abs(i.Duration - 5 / 22050) < 1e-12 && strcmp(i.CompressionMethod, 'Uncompressed')"))
        << bits;
  EXPECT_TRUE(holds("isequal(audioread(f, [2 3]), y(2:3, :)) && isequal(audioread(f, [4 inf]), y(4:5, :))"));
  EXPECT_EQ(errorOf("audioread(f, [2 9])"), "Eigenkleid:audioread:badRange");
  EXPECT_EQ(errorOf("audioread(f, [3 2])"), "Eigenkleid:audioread:badRange");
}

TEST_F(AudioFile, NativeClassesAndClipping) {
  EXPECT_TRUE(
      holds("audiowrite(f, [1; -1; 0.5], 8000); isequal(audioread(f, 'native'), int16([32767; -32768; 16384]))"));
  EXPECT_EQ(shown.find("clipped"), std::string::npos);
  EXPECT_TRUE(holds("audiowrite(f, [2; -2], 8000); isequal(audioread(f, 'native'), int16([32767; -32768]))"));
  EXPECT_NE(shown.find("clipped"), std::string::npos);
  EXPECT_TRUE(
      holds("x = uint8([0; 128; 255]); audiowrite(f, x, 8000); isequal(audioread(f, 'native'), x) && "
            "isequal(audioread(f), [-1; 0; 127 / 128])"));
  EXPECT_TRUE(holds("x = int32([-2^31; 5; 2^31 - 1]); audiowrite(f, x, 8000); isequal(audioread(f, 'native'), x)"));
  EXPECT_TRUE(
      holds("audiowrite(f, [0.5; -1], 8000, 'BitsPerSample', 24); isequal(audioread(f, 'native'), "
            "int32([2^30; -2^31]))"));
  EXPECT_TRUE(
      holds("audiowrite(f, single([0.1; 7]), 8000, 'BitsPerSample', 32); isequal(audioread(f, 'native'), "
            "single([0.1; 7]))"));
}

TEST_F(AudioFile, Texts) {
  EXPECT_TRUE(
      holds("audiowrite(f, zeros(3, 1), 8000, 'Title', 'abc', 'Artist', 'me', 'BitsPerSample', 8); i = "
            "audioinfo(f); strcmp(i.Title, 'abc') && strcmp(i.Artist, 'me') && isempty(i.Comment) && "
            "i.TotalSamples == 3 && strcmp(i.Filename, f)"));
}

TEST_F(AudioFile, Errors) {
  EXPECT_EQ(errorOf("audioread('nothing.wav')"), "Eigenkleid:audioread:fileNotFound");
  EXPECT_EQ(errorOf("audioinfo('nothing.wav')"), "Eigenkleid:audioinfo:fileNotFound");
  for (const char* code : {"audiowrite('a.mp3', 0, 8000)", "audiowrite(f, 1i, 8000)", "audiowrite(f, 0, 0)",
                           "audiowrite(f, 0, 8000, 'BitsPerSample', 12)", "audiowrite(f, 0, 8000, 'x', 1)",
                           "audiowrite(f, zeros(1, 300), 8000)", "audiowrite(fullfile(d, 'no', 'a.wav'), 0, 8000)"})
    EXPECT_NE(errorOf(code), "") << code;
  write("this is not a sound");
  EXPECT_EQ(errorOf("audioread(f)"), "Eigenkleid:audioread:badFormat");
}

// Headers that are damaged or not usual.
TEST_F(AudioFile, Headers) {
  auto n = [](uint64_t v, int bytes) {
    std::string s;
    for (int k = 0; k < bytes; ++k) s.push_back(char(v >> 8 * k & 0xff));
    return s;
  };
  auto format = [&](int code, int channels, int bits, int align) {
    return "fmt " + n(16, 4) + n(uint64_t(code), 2) + n(uint64_t(channels), 2) + n(8000, 4) + n(0, 4) +
           n(uint64_t(align), 2) + n(uint64_t(bits), 2);
  };
  const std::string start = "RIFF" + n(1000, 4) + "WAVE", data = n(1, 2) + n(0xffff, 2);
  // An unknown chunk of odd length, and a data size that is larger than the file.
  write(start + "junk" + n(3, 4) + "abc" + '\0' + format(1, 1, 16, 2) + "data" + n(0xfffffff0u, 4) + data);
  EXPECT_TRUE(holds("isequal(audioread(f, 'native'), int16([1; -1]))"));
  const std::string extended = "fmt " + n(40, 4) + n(0xfffe, 2) + n(2, 2) + n(8000, 4) + n(32000, 4) + n(4, 2) +
                               n(16, 2) + n(22, 2) + n(16, 2) + n(3, 4) + n(1, 2) + std::string(14, 'x');
  write(start + extended + "data" + n(4, 4) + data);
  EXPECT_TRUE(holds("isequal(audioread(f, 'native'), int16([1 -1]))"));
  write("RF64" + n(0xffffffffu, 4) + "WAVE" + "ds64" + n(28, 4) + n(0, 8) + n(4, 8) + n(2, 8) + n(0, 4) +
        format(1, 1, 16, 2) + "data" + n(0xffffffffu, 4) + data);
  EXPECT_TRUE(holds("isequal(audioread(f, 'native'), int16([1; -1]))"));
  for (const std::string& bad :
       {start, start + format(1, 1, 16, 2), start + "data" + n(4, 4) + data,
        start + format(1, 0, 16, 0) + "data" + n(4, 4) + data, start + format(1, 1, 16, 4) + "data" + n(4, 4) + data,
        start + format(85, 1, 0, 1) + "data" + n(4, 4) + data, start + "fmt " + n(4, 4) + data,
        start + format(1, 1, 16, 2).substr(0, 14)}) {
    write(bad);
    EXPECT_NE(errorOf("audioread(f)"), "") << bad.size();
  }
}

}  // namespace
