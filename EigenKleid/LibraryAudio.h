// EigenKleid: sound, audioplayer, audiorecorder, audiodevinfo, beep and audio files.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryAudio_H
#define EigenKleid_LibraryAudio_H

#include "Library.h"
#include "WavFile.h"

namespace EigenKleid {
namespace internal {

// The samples of an audioplayer.
struct AudioClipObject : HandleObject {
  audio::ClipPtr clip;
  std::string className() const override { return "audioclip"; }
};
// The sound or the recording of an audioplayer or audiorecorder; it stops with the object.
struct AudioVoiceObject : HandleObject {
  audio::VoicePtr voice;
  explicit AudioVoiceObject(audio::VoicePtr v) : voice(std::move(v)) {}
  ~AudioVoiceObject() override { close(); }
  void close() {
    voice->stop();
    voice->takeEnd();
  }
  std::string className() const override { return "audiovoice"; }
};

template <typename Config>
struct AudioLib {
  using L = Lib<Config>;
  using In = Interpreter<Config>;
  using Values = std::vector<Array>;

  // An object whose callbacks depend on a voice.
  struct Watch {
    std::weak_ptr<HandleObject> object;
    std::weak_ptr<audio::Voice> voice;
    size_t ticks;
  };
  std::vector<Watch> watches;
  bool beeps = true;

  void runCallbacks(In& in) {
    watches.erase(std::remove_if(watches.begin(), watches.end(),
                                 [](const Watch& w) { return w.object.expired() || w.voice.expired(); }),
                  watches.end());
    std::vector<std::pair<ObjectPtr, const char*>> due;
    for (Watch& w : watches) {
      const ObjectPtr object = w.object.lock();
      const audio::VoicePtr voice = w.voice.lock();
      if (!object || !voice) continue;
      const size_t ticks = voice->ticks();
      if (ticks != w.ticks) due.emplace_back(object, "TimerFcn");
      w.ticks = ticks;
      if (voice->takeEnd()) due.emplace_back(object, "StopFcn");
    }
    for (const auto& d : due) in.callLibrary("el_audiocall", {Array::object(d.first), Array::chars(d.second)}, 0);
  }

  static double checkRate(const Array& a, const std::string& fn) {
    if (!isNumericClass(a.classId()) || a.isComplex() || a.numel() != 1 || !(L::num(a) > 0))
      raise(fn + ": the sample rate must be a positive number", "EigenKleid:" + fn + ":badRate");
    const double r = L::num(a);
    if (r < 80 || r > 1e6)
      raise(fn + ": the sample rate must be from 80 to 1000000 Hz", "EigenKleid:" + fn + ":badRate");
    return std::round(r);
  }
  static int checkBits(const Array& a, const std::string& fn) {
    const double b = isNumericClass(a.classId()) && !a.isComplex() && a.numel() == 1 ? L::num(a) : 0;
    if (b != 8 && b != 16 && b != 24)
      raise(fn + ": the number of bits must be 8, 16 or 24", "EigenKleid:" + fn + ":badBits");
    return int(b);
  }
  // The factor and the offset between the values of an integer class and the range from -1 to 1.
  static std::pair<double, double> scaleOf(ClassId c) {
    double lo = -1, hi = 1;
    if (isIntegerClass(c)) integerRange(c, lo, hi);
    return c == ClassId::UInt8 ? std::make_pair(128.0, 128.0) : std::make_pair(isIntegerClass(c) ? -lo : 1.0, 0.0);
  }
  // The nearest value with so many bits; values outside of the range are clipped.
  static double quantized(double x, int bits) {
    const double n = std::ldexp(1.0, bits - 1);
    return std::isnan(x) ? 0 : std::min(std::max(std::round(x * n), -n), n - 1) / n;
  }
  // A matrix with one column for each channel, from data with one column or one row for each channel.
  static audio::ClipPtr clipOf(const Array& y, int bits, const std::string& fn) {
    const ClassId c = y.classId();
    const bool known = c == ClassId::Double || c == ClassId::Single || c == ClassId::Int8 || c == ClassId::UInt8 ||
                       c == ClassId::Int16 || c == ClassId::Int32;
    if (!known || y.isComplex() || y.isEmpty() || y.ndims() != 2)
      raise(fn + ": the audio data must be a non-empty real matrix of a floating-point class, int8, uint8 or int16",
            "EigenKleid:" + fn + ":badData");
    const bool rows = y.rows() == 1 || (y.rows() == 2 && y.cols() > 2);
    const size_t m = size_t(rows ? y.cols() : y.rows()), n = size_t(rows ? y.rows() : y.cols());
    if (n > 2) raise(fn + ": the audio data must have one or two channels", "EigenKleid:" + fn + ":badChannels");
    const std::vector<double> x = y.template convertedTo<double>();
    const auto scale = scaleOf(c);
    auto clip = std::make_shared<audio::Clip>();
    clip->channels = int(n);
    clip->samples.resize(m * n);
    for (size_t k = 0; k < m; ++k)
      for (size_t j = 0; j < n; ++j)
        clip->samples[k * n + j] =
            float(quantized((x[rows ? k * n + j : j * m + k] - scale.second) / scale.first, bits));
    return clip;
  }

  static void playSound(In& in, const Array& y, const Array* rate, const Array* bits, const std::string& fn) {
    const double fs = rate && !rate->isEmpty() ? checkRate(*rate, fn) : 8192;
    const int b = bits && !bits->isEmpty() ? checkBits(*bits, fn) : 16;
    audio::ClipPtr clip = clipOf(y, b, fn);
    audio::Engine& engine = *in.audioEngine();
    // Each sound has a stream of its own, so their number has a limit.
    in.waitUntil([&] { return engine.sounds() < 32; }, std::numeric_limits<double>::infinity());
    engine.sound(std::move(clip), fs);
  }

  // Device numbers count the inputs from 0, and then the outputs; -1 is the default device.
  static int position(In& in, bool input, const Array& a, const std::string& fn) {
    const double id = isNumericClass(a.classId()) && a.numel() == 1 ? L::num(a) : -2;
    if (id == -1) return -1;
    audio::Backend& b = in.audioEngine()->backend();
    const double nin = double(b.inputs().size()), n = input ? nin : double(b.outputs().size());
    const double k = input ? id : id - nin;
    if (!(k >= 0 && k < n && k == std::floor(k)))
      raise(fn + ": there is no audio " + (input ? "input" : "output") + " with this number",
            "EigenKleid:" + fn + ":badDevice");
    return int(k);
  }
  static Values deviceInfo(In& in, const Values& a) {
    const std::string fn = "audiodevinfo";
    L::nargs(a, 0, 5);
    audio::Backend& b = in.audioEngine()->backend();
    if (a.empty()) {
      const std::vector<audio::Device> inputs = b.inputs(), outputs = b.outputs();
      auto list = [](const std::vector<audio::Device>& v, size_t first) {
        Array s = Array::structArray({v.empty() ? 0 : 1, Eigen::Index(v.size())}, {"Name", "DriverVersion", "ID"});
        std::vector<Array> values;
        for (size_t k = 0; k < v.size(); ++k)
          for (const Array& x : {Array::chars(v[k].name), Array::chars(v[k].driver), Array::scalar(double(first + k))})
            values.push_back(x);
        s.mutableStruct().values = std::move(values);
        return s;
      };
      Array s = Array::structArray({1, 1}, {"input", "output"});
      s.mutableStruct().values = {list(inputs, 0), list(outputs, inputs.size())};
      return L::one(s);
    }
    const double io = isArithmeticClass(a[0].classId()) && a[0].numel() == 1 ? L::num(a[0]) : -1;
    if (io != 0 && io != 1)
      raise(fn + ": the first argument must be 0 (output) or 1 (input)", "EigenKleid:" + fn + ":badIO");
    const bool input = io == 1;
    const std::vector<audio::Device> v = input ? b.inputs() : b.outputs();
    const double first = input ? 0 : double(b.inputs().size());
    if (a.size() == 1) return L::one(L::number(double(v.size())));
    if (a.size() == 2 && L::isText(a[1])) {
      for (size_t k = 0; k < v.size(); ++k)
        if (v[k].name == a[1].text()) return L::one(L::number(first + double(k)));
      raise(fn + ": there is no device with the name '" + a[1].text() + "'", "EigenKleid:" + fn + ":badDevice");
    }
    if (a.size() <= 3) {
      int k = position(in, input, a[1], fn);
      if (k < 0) {
        k = 0;
        for (size_t j = 0; j < v.size(); ++j)
          if (v[j].isDefault) k = int(j);
        if (v.empty()) raise(fn + ": there is no audio device", "EigenKleid:audio:noDevice");
      }
      if (a.size() == 2) return L::one(Array::chars(v.at(size_t(k)).name));
      if (!L::isText(a[2]) || a[2].text() != "DriverVersion")
        raise(fn + ": the third argument must be 'DriverVersion'", "EigenKleid:" + fn + ":badOption");
      return L::one(Array::chars(v.at(size_t(k)).driver));
    }
    // The backend converts rates, sample sizes and channels, so each device supports all valid ones.
    const size_t at = a.size() - 3;
    const double rate = L::num(a[at]), bits = L::num(a[at + 1]), channels = L::num(a[at + 2]);
    const bool supported = rate >= 80 && rate <= 1e6 && (bits == 8 || bits == 16 || bits == 24) &&
                           (channels == 1 || channels == 2) && !v.empty();
    if (a.size() == 5) return position(in, input, a[1], fn), L::one(L::boolean(supported));
    return L::one(L::number(supported ? first : -1));
  }

  // The samples of a recording as a matrix of the class with the name type.
  static Array recorded(const audio::Voice* v, int channels, int bits, const std::string& type) {
    const auto* r = dynamic_cast<const audio::Recording*>(v);
    const std::vector<float> s = r ? r->samples() : std::vector<float>();
    ClassId c = ClassId::Double;
    if ((type != "double" && type != "single" && type != "int16" && type != "int8" && type != "uint8") ||
        !L::classFromName(type, c))
      raise("getaudiodata: the data type must be 'double', 'single', 'int16', 'int8' or 'uint8'",
            "EigenKleid:audiorecorder:badType");
    const size_t n = size_t(channels), m = s.size() / n;
    const auto scale = scaleOf(c);
    std::vector<double> x(m * n);
    for (size_t k = 0; k < m; ++k)
      for (size_t j = 0; j < n; ++j) x[j * m + k] = quantized(s[k * n + j], bits) * scale.first + scale.second;
    return typed(c, {Eigen::Index(m), Eigen::Index(n)}, x);
  }
  static Array typed(ClassId c, const Dims& d, const std::vector<double>& x) {
    Array a = Array::zeros(c, d);
    a.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      T* p = a.mutableData<T>().data();
      for (size_t k = 0; k < x.size(); ++k) p[k] = castScalar<T>(x[k]);
      return 0;
    });
    return a;
  }

  // ---- files ----
  static std::string existing(In& in, const Array& a, const std::string& fn) {
    const std::string name = L::text(a, "File name"), path = in.findFile(name);
    if (path.empty()) raise(fn + ": the file '" + name + "' was not found", "EigenKleid:" + fn + ":fileNotFound");
    return path;
  }
  [[noreturn]] static void badFormat(const std::string& path, const std::string& fn) {
    raise(fn + ": the format of the file '" + path + "' is not supported", "EigenKleid:" + fn + ":badFormat");
  }
  static Values readFile(In& in, const Values& a) {
    const std::string fn = "audioread";
    L::nargs(a, 1, 3);
    double from = 1, to = std::numeric_limits<double>::infinity();
    bool native = false;
    for (size_t k = 1; k < a.size(); ++k) {
      if (L::isText(a[k]) && k + 1 == a.size()) {
        const std::string t = L::lower(a[k].text());
        if (t != "native" && t != "double")
          raise(fn + ": the data type must be 'double' or 'native'", "EigenKleid:audioread:badType");
        native = t == "native";
        continue;
      }
      const bool pair = k == 1 && isNumericClass(a[k].classId()) && !a[k].isComplex() && a[k].numel() == 2;
      if (pair) from = a[k].template elementAs<double>(0), to = a[k].template elementAs<double>(1);
      if (!pair || !(from >= 1) || from != std::floor(from) || !(to >= from) || to != std::floor(to))
        raise(fn + ": the range must be two positive integers [first last]", "EigenKleid:audioread:badRange");
    }
    const std::string path = existing(in, a[0], fn);
    const auto checkRange = [&](uint64_t frames) {
      if ((from > 1 || to < std::numeric_limits<double>::infinity()) &&
          (from > double(frames) || (std::isfinite(to) && to > double(frames))))
        raise(fn + ": the file has only " + std::to_string(frames) + " samples", "EigenKleid:audioread:badRange");
      return std::isfinite(to) ? uint64_t(to) : frames;
    };
    const uint64_t first = uint64_t(std::min(from, 1.8e19)) - 1;
    files::ifstream f(path, std::ios::binary);
    audio::WavInfo w;
    if (audio::readWavHeader(f, w)) {
      const uint64_t last = checkRange(w.frames);
      const size_t m = size_t(last - first), n = size_t(w.channels);
      if (double(m) * double(n) > maxElements())
        raise(fn + ": the file is too large for one array", "EigenKleid:audioread:tooLarge");
      const ClassId c = !native       ? ClassId::Double
                        : w.isFloat   ? (w.bits == 32 ? ClassId::Single : ClassId::Double)
                        : w.bits == 8 ? ClassId::UInt8
                                      : (w.bits == 16 ? ClassId::Int16 : ClassId::Int32);
      std::vector<double> x(m * n);
      const double scale = w.isFloat ? 1 : native ? (w.bits == 24 ? 256 : 1) : std::ldexp(1.0, 1 - w.bits);
      const double zero = w.bits == 8 && !native ? 128 : 0;
      audio::readWavSamples(f, w, first, last,
                            [&](size_t k, auto v) { x[k % n * m + k / n] = (double(v) - zero) * scale; });
      return {typed(c, {Eigen::Index(m), Eigen::Index(n)}, x), L::number(w.rate)};
    }
    audio::FileData d;
    f.close();
    uint64_t last = to < 1.8e19 ? uint64_t(to) : std::numeric_limits<uint64_t>::max();
    if (!in.audioEngine()->backend().decode(path, first, last, d) || d.channels < 1) badFormat(path, fn);
    if (d.frames > 0) checkRange(d.frames);
    const size_t n = size_t(d.channels), m = d.samples.size() / n;
    std::vector<double> x(m * n);
    const ClassId c = !native        ? ClassId::Double
                      : d.bits == 0  ? ClassId::Single
                      : d.bits <= 16 ? ClassId::Int16
                                     : ClassId::Int32;
    const double scale = scaleOf(c).first;
    for (size_t k = 0; k < x.size(); ++k) x[k % n * m + k / n] = double(d.samples[k]) * scale;
    return {typed(c, {Eigen::Index(m), Eigen::Index(n)}, x), L::number(d.rate)};
  }
  static Values fileInfo(In& in, const Values& a) {
    L::nargs(a, 1, 1);
    const std::string path = existing(in, a[0], "audioinfo");
    files::ifstream f(path, std::ios::binary);
    audio::WavInfo w;
    audio::FileData d;
    const bool wav = audio::readWavHeader(f, w);
    f.close();
    if (!wav && !in.audioEngine()->backend().decode(path, 0, 0, d)) badFormat(path, "audioinfo");
    const double rate = wav ? w.rate : d.rate, frames = double(wav ? w.frames : d.frames);
    const auto info = [](const std::string& s) { return s.empty() ? Array() : Array::chars(s); };
    const std::string full = files::fs::absolute(path).lexically_normal().string();
    std::vector<std::string> names = {"Filename",   "CompressionMethod", "NumChannels",
                                      "SampleRate", "TotalSamples",      "Duration",
                                      "Title",      "Comment",           "Artist"};
    std::vector<Array> values = {Array::chars(full),
                                 Array::chars(wav ? "Uncompressed" : d.format),
                                 L::number(wav ? w.channels : d.channels),
                                 L::number(rate),
                                 L::number(frames),
                                 L::number(rate > 0 ? frames / rate : 0),
                                 info(w.title),
                                 info(w.comment),
                                 info(w.artist)};
    if (wav || d.bits > 0) {
      names.push_back("BitsPerSample");
      values.push_back(L::number(wav ? w.bits : d.bits));
    } else {
      names.push_back("BitRate");
      values.push_back(L::number(frames > 0 ? double(files::fs::file_size(path)) * 8 / (frames / rate) / 1000 : 0));
    }
    Array s = Array::structArray({1, 1}, names);
    s.mutableStruct().values = std::move(values);
    return L::one(s);
  }
  static Values writeFile(In& in, const Values& a) {
    const std::string fn = "audiowrite";
    L::nargs(a, 3, size_t(-1));
    const std::string path = L::text(a[0], "File name");
    const std::string type = L::lower(std::filesystem::path(path).extension().string());
    if (type != ".wav" && type != ".wave")
      raise(fn + ": only WAV files can be written, so the name must end with .wav", "EigenKleid:audiowrite:badFormat");
    const ClassId c = a[1].classId();
    const bool real = isFloatClass(c);
    if (!(real || c == ClassId::UInt8 || c == ClassId::Int16 || c == ClassId::Int32) || a[1].isComplex() ||
        a[1].ndims() != 2 || a[1].isEmpty())
      raise(fn + ": the audio data must be a real matrix of class double, single, uint8, int16 or int32",
            "EigenKleid:audiowrite:badData");
    if (a[1].cols() > 256)
      raise(fn + ": more than 256 channels are not possible; each column is a channel",
            "EigenKleid:audiowrite:badChannels");
    const double rate = isNumericClass(a[2].classId()) && a[2].numel() == 1 ? L::num(a[2]) : 0;
    if (!(rate >= 1 && rate <= 4294967295.0 && rate == std::floor(rate)))
      raise(fn + ": the sample rate must be a positive integer", "EigenKleid:audiowrite:badRate");
    audio::WavInfo w;
    w.channels = int(a[1].cols());
    w.frames = uint64_t(a[1].rows());
    w.rate = rate;
    double bits = c == ClassId::UInt8 ? 8 : c == ClassId::Int32 ? 32 : 16;
    if (a.size() % 2 == 0) raise(fn + ": options must be name and value pairs", "EigenKleid:audiowrite:badOption");
    for (size_t k = 3; k + 1 < a.size(); k += 2) {
      const std::string name = L::lower(L::text(a[k], "Option name"));
      if (name == "bitspersample")
        bits = L::num(a[k + 1], "BitsPerSample");
      else if (name == "title")
        w.title = L::text(a[k + 1], "Title");
      else if (name == "artist")
        w.artist = L::text(a[k + 1], "Artist");
      else if (name == "comment")
        w.comment = L::text(a[k + 1], "Comment");
      else
        raise(fn + ": the option '" + a[k].text() + "' is not valid for WAV files", "EigenKleid:audiowrite:badOption");
    }
    if (bits != 8 && bits != 16 && bits != 24 && bits != 32 && bits != 64)
      raise(fn + ": the number of bits must be 8, 16, 24, 32 or 64", "EigenKleid:audiowrite:badBits");
    w.bits = int(bits);
    w.isFloat = bits == 64 || (bits == 32 && real);
    const std::vector<double> x = a[1].template convertedTo<double>();
    const auto scale = scaleOf(c);
    const size_t m = size_t(w.frames), n = size_t(w.channels);
    const double top = std::ldexp(1.0, w.bits - 1);
    bool clipped = false;
    const auto get = [&](size_t k) {
      const double v = (x[k % n * m + k / n] - scale.second) / scale.first;
      if (w.isFloat) return v;
      const double r = std::isnan(v) ? 0 : std::round(v * top);
      // The value 1 becomes the largest integer without a warning.
      clipped = clipped || r > top || r < -top;
      return std::min(std::max(r, -top), top - 1) + (w.bits == 8 ? 128 : 0);
    };
    if (!audio::writeWav(files::writable(path).string(), w, get))
      raise(fn + ": the file '" + path + "' cannot be written", "EigenKleid:audiowrite:writeFailed");
    if (clipped)
      in.callLibrary("warning",
                     {Array::chars("EigenKleid:audiowrite:dataClipped"),
                      Array::chars("audiowrite: data outside of the range from -1 to 1 was clipped")},
                     0);
    return {};
  }
};

static constexpr const char audioFunctions[] = R"EL(
% Runs a callback of a player or recorder; an error in it gives a warning.
function el_audiocall(p, name)
  f = p.(name); if isempty(f), return; end, e = struct('Type', name, 'Data', struct('AbsTime', clock()));
  try
    if iscell(f), feval(f{1}, p, e, f{2:end}); elseif ischar(f) || isstring(f), evalin('base', char(f)); else, f(p, e); end
  catch err, warning('EigenKleid:audio:callbackFailed', 'The %s callback failed: %s', name, err.message);
  end
end
function el_audiocallback(f, name), el_check(isempty(f) || isa(f, 'function_handle') || ischar(f) || isstring(f) || iscell(f), 'audio', [name ' must be a function handle, a cell array or text']); end
function n = el_audioname(p, n, all)
  el_check(ischar(n) || isstring(n) && isscalar(n), 'audio', 'the property name must be text'); k = find(strcmpi(all, char(n)), 1);
  if isempty(k), error('EigenKleid:audio:badProperty', '"%s" is not a valid property name of an %s', char(n), class(p)); end, n = all{k};
end
function s = el_audioget(p, names, varargin)
  all = [names {'NumberOfChannels'}]; if isempty(varargin), s = struct(); for k = 1:numel(names), s.(names{k}) = p.(names{k}); end, return; end
  n = varargin{1}; if iscell(n), s = cell(size(n)); for k = 1:numel(n), s{k} = p.(el_audioname(p, n{k}, all)); end, else, s = p.(el_audioname(p, n, all)); end
end
function varargout = el_audioset(p, names, writable, varargin)
  a = varargin; if isempty(a), s = struct(); for k = 1:numel(writable), s.(writable{k}) = p.(writable{k}); end, varargout{1} = s; return; end
  if isscalar(a) && isstruct(a{1}), a = {fieldnames(a{1}), struct2cell(a{1})}; end, el_check(mod(numel(a), 2) == 0, 'audio', 'names and values must come in pairs');
  if iscell(a{1}), el_check(numel(a) == 2 && iscell(a{2}) && numel(a{1}) == numel(a{2}), 'audio', 'one value for each name is needed'); a = reshape([reshape(a{1}, 1, []); reshape(a{2}, 1, [])], 1, []); end
  for k = 1:2:numel(a)
    n = el_audioname(p, a{k}, [names {'NumberOfChannels'}]); if ~any(strcmp(writable, n)), error('EigenKleid:audio:readOnly', 'The property "%s" is read-only', n); end, p.(n) = a{k+1};
  end
end
function el_audioshow(p, names)
  fprintf('  %s with properties:\n\n', class(p));
  for k = 1:numel(names)
    v = p.(names{k}); if ischar(v), t = ['''' v '''']; elseif (isnumeric(v) || islogical(v)) && numel(v) <= 1, t = num2str(v); if isempty(v), t = '[]'; end, elseif isa(v, 'function_handle'), t = func2str(v); else, t = sprintf('[%s %s]', strjoin(arrayfun(@num2str, size(v), 'UniformOutput', false), 'x'), class(v)); end
    fprintf('%20s: %s\n', names{k}, t);
  end
end
function s = el_onoff(tf), if tf, s = 'on'; else, s = 'off'; end, end
classdef audioplayer < handle
  properties, SampleRate = 8192; Tag = ''; UserData = []; StartFcn = []; StopFcn = []; TimerFcn = []; TimerPeriod = 0.05; end
  properties (SetAccess = private), BitsPerSample = 16; NumChannels = 1; DeviceID = -1; TotalSamples = 0; Type = 'audioplayer'; end
  properties (Dependent, SetAccess = private), CurrentSample; Running; end
  properties (Dependent, Hidden, SetAccess = private), NumberOfChannels; end
  properties (Hidden, SetAccess = private), h = []; clip = []; device = -1; end
  methods
    function p = audioplayer(y, varargin)
      el_check(nargin > 0, 'audioplayer', 'the audio data is missing'); a = varargin;
      if isa(y, 'audiorecorder'), el_check(nargin < 3, 'audioplayer', 'too many input arguments'); a = [{y.SampleRate y.BitsPerSample} a]; y = getaudiodata(y); end
      el_check(numel(a) < 4, 'audioplayer', 'too many input arguments'); if numel(a) > 1 && ~isempty(a{2}), p.BitsPerSample = a{2}; end, [p.clip, p.TotalSamples, p.NumChannels] = el_audioclip('audioplayer', y, p.BitsPerSample); p.BitsPerSample = double(p.BitsPerSample);
      el_check(~isempty(a), 'audioplayer', 'the sample rate is missing'); p.SampleRate = a{1}; if numel(a) > 2 && ~isempty(a{3}), p.device = el_audiodevice('audioplayer', false, a{3}); p.DeviceID = double(a{3}); end
    end
    function set.SampleRate(p, v), p.SampleRate = el_audiorate('audioplayer', v); end
    function set.StartFcn(p, v), el_audiocallback(v, 'StartFcn'); p.StartFcn = v; end
    function set.StopFcn(p, v), el_audiocallback(v, 'StopFcn'); p.StopFcn = v; end
    function set.TimerFcn(p, v), el_audiocallback(v, 'TimerFcn'); p.TimerFcn = v; end
    function set.TimerPeriod(p, v), el_check(isnumeric(v) && isscalar(v) && v >= 0.001, 'audioplayer', 'TimerPeriod must be a number of seconds from 0.001'); p.TimerPeriod = double(v); end
    function set.Tag(p, v), el_check(ischar(v) || isstring(v), 'audioplayer', 'Tag must be text'); p.Tag = char(v); end
    function n = get.NumberOfChannels(p), n = p.NumChannels; end
    function s = get.Running(p), s = el_onoff(isplaying(p)); end
    function n = get.CurrentSample(p), n = 1; if ~isempty(p.h) && (el_audiovoice(p.h, 'running') || el_audiovoice(p.h, 'paused')), n = min(el_audiovoice(p.h, 'position') + 1, p.TotalSamples); end, end
    function play(p, r)
      n = p.TotalSamples; if nargin < 2, r = [1 n]; elseif isscalar(r), r = [r n]; end
      el_check(isnumeric(r) && numel(r) == 2 && all(r == floor(r)) && r(1) >= 1 && r(2) <= n && r(1) <= r(2), 'audioplayer', 'the samples to play must be a start or [start stop] inside of the data'); r = double(r);
      stop(p); p.h = el_audioplay(p.clip, p.SampleRate, p.device, r(1) - 1, r(2), p.TimerPeriod, p); el_audiocall(p, 'StartFcn');
    end
    function playblocking(p, varargin), play(p, varargin{:}); el_audiovoice(p.h, 'wait'); end
    function pause(p), if ~isempty(p.h), el_audiovoice(p.h, 'pause'); end, end
    function resume(p)
      if isplaying(p), return; end, if isempty(p.h) || ~el_audiovoice(p.h, 'paused'), play(p); return; end, el_audiovoice(p.h, 'resume'); el_audiocall(p, 'StartFcn');
    end
    function stop(p), if ~isempty(p.h), el_audiovoice(p.h, 'stop'); end, end
    function tf = isplaying(p), tf = ~isempty(p.h) && el_audiovoice(p.h, 'running'); end
    function delete(p), if ~isempty(p.h), el_audiovoice(p.h, 'close'); end, end
    function s = get(p, varargin), s = el_audioget(p, el_playernames(), varargin{:}); end
    function varargout = set(p, varargin), [varargout{1:nargout}] = el_audioset(p, el_playernames(), {'SampleRate', 'Tag', 'UserData', 'StartFcn', 'StopFcn', 'TimerFcn', 'TimerPeriod'}, varargin{:}); end
    function disp(p), el_audioshow(p, el_playernames()); end
  end
end
function n = el_playernames(), n = {'SampleRate', 'BitsPerSample', 'NumChannels', 'DeviceID', 'CurrentSample', 'TotalSamples', 'Running', 'StartFcn', 'StopFcn', 'TimerFcn', 'TimerPeriod', 'Tag', 'UserData', 'Type'}; end
classdef audiorecorder < handle
  properties, SampleRate = 8000; Tag = ''; UserData = []; StartFcn = []; StopFcn = []; TimerFcn = []; TimerPeriod = 0.05; end
  properties (SetAccess = private), BitsPerSample = 8; NumChannels = 1; DeviceID = -1; Type = 'audiorecorder'; end
  properties (Dependent, SetAccess = private), CurrentSample; TotalSamples; Running; end
  properties (Dependent, Hidden, SetAccess = private), NumberOfChannels; end
  properties (Hidden, SetAccess = private), h = []; device = -1; end
  methods
    function r = audiorecorder(fs, bits, channels, id)
      el_check(nargin == 0 || nargin >= 3, 'audiorecorder', 'the sample rate, the number of bits and the number of channels are needed together'); if nargin == 0, return; end
      r.SampleRate = fs; r.BitsPerSample = el_audiobitcount('audiorecorder', bits); el_check(isnumeric(channels) && isscalar(channels) && any(channels == [1 2]), 'audiorecorder', 'the number of channels must be 1 or 2'); r.NumChannels = double(channels);
      if nargin > 3 && ~isempty(id), r.device = el_audiodevice('audiorecorder', true, id); r.DeviceID = double(id); end
    end
    function set.SampleRate(r, v), el_check(~isrecording(r), 'audiorecorder', 'the sample rate cannot change during a recording'); r.SampleRate = el_audiorate('audiorecorder', v); end
    function set.StartFcn(r, v), el_audiocallback(v, 'StartFcn'); r.StartFcn = v; end
    function set.StopFcn(r, v), el_audiocallback(v, 'StopFcn'); r.StopFcn = v; end
    function set.TimerFcn(r, v), el_audiocallback(v, 'TimerFcn'); r.TimerFcn = v; end
    function set.TimerPeriod(r, v), el_check(isnumeric(v) && isscalar(v) && v >= 0.001, 'audiorecorder', 'TimerPeriod must be a number of seconds from 0.001'); r.TimerPeriod = double(v); end
    function set.Tag(r, v), el_check(ischar(v) || isstring(v), 'audiorecorder', 'Tag must be text'); r.Tag = char(v); end
    function n = get.NumberOfChannels(r), n = r.NumChannels; end
    function s = get.Running(r), s = el_onoff(isrecording(r)); end
    function n = get.TotalSamples(r), n = 0; if ~isempty(r.h), n = el_audiovoice(r.h, 'position'); end, end
    function n = get.CurrentSample(r), n = 1; if ~isempty(r.h) && (el_audiovoice(r.h, 'running') || el_audiovoice(r.h, 'paused')), n = r.TotalSamples + 1; end, end
    function record(r, t)
      if nargin < 2, t = inf; end, el_check(isnumeric(t) && isscalar(t) && isreal(t) && t > 0, 'audiorecorder', 'the time must be a positive number of seconds'); stop(r);
      r.h = el_audiorecord(r.SampleRate, r.NumChannels, r.device, max(round(double(t) * r.SampleRate), 1), r.TimerPeriod, r); el_audiocall(r, 'StartFcn');
    end
    function recordblocking(r, t), el_check(nargin == 2 && isfinite(t), 'audiorecorder', 'the time in seconds is needed'); record(r, t); el_audiovoice(r.h, 'wait'); end
    function pause(r), if ~isempty(r.h), el_audiovoice(r.h, 'pause'); end, end
    function resume(r)
      if isrecording(r), return; end, if isempty(r.h) || ~el_audiovoice(r.h, 'paused'), record(r); return; end, el_audiovoice(r.h, 'resume'); el_audiocall(r, 'StartFcn');
    end
    function stop(r), if ~isempty(r.h), el_audiovoice(r.h, 'stop'); end, end
    function tf = isrecording(r), tf = ~isempty(r.h) && el_audiovoice(r.h, 'running'); end
    function y = getaudiodata(r, type)
      if nargin < 2, type = 'double'; end, y = el_audiodata(r.h, r.NumChannels, r.BitsPerSample, type); if isempty(y), error('EigenKleid:audiorecorder:empty', 'getaudiodata: the recorder has no data; use record first'); end
    end
    function p = getplayer(r), p = audioplayer(r); end
    function p = play(r, varargin), p = getplayer(r); play(p, varargin{:}); end
    function delete(r), if ~isempty(r.h), el_audiovoice(r.h, 'close'); end, end
    function s = get(r, varargin), s = el_audioget(r, el_recordernames(), varargin{:}); end
    function varargout = set(r, varargin), [varargout{1:nargout}] = el_audioset(r, el_recordernames(), {'SampleRate', 'Tag', 'UserData', 'StartFcn', 'StopFcn', 'TimerFcn', 'TimerPeriod'}, varargin{:}); end
    function disp(r), el_audioshow(r, el_recordernames()); end
  end
end
function n = el_recordernames(), n = {'SampleRate', 'BitsPerSample', 'NumChannels', 'DeviceID', 'CurrentSample', 'TotalSamples', 'Running', 'StartFcn', 'StopFcn', 'TimerFcn', 'TimerPeriod', 'Tag', 'UserData', 'Type'}; end
)EL";

template <typename Config>
void Lib<Config>::registerAudio(In& in) {
  using A = AudioLib<Config>;
  using B = typename In::Builtin;
  auto state = std::make_shared<A>();
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };
  in.setAudioEvents([state](In& in) { state->runCallbacks(in); });

  def("sound", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 3);
    A::playSound(in, a[0], a.size() > 1 ? &a[1] : nullptr, a.size() > 2 ? &a[2] : nullptr, "sound");
    return {};
  });
  // soundsc(y, fs, bits, range); fs and bits can be left out before the range.
  def("soundsc", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 4);
    Array range;
    if (a.size() == 4 || (a.size() > 1 && a.back().numel() > 1)) {
      range = a.back();
      a.pop_back();
    }
    if (!isNumericClass(a[0].classId()) || a[0].isComplex() || a[0].isEmpty())
      raise("soundsc: the audio data must be a non-empty real matrix", "EigenKleid:soundsc:badData");
    std::vector<double> x = a[0].template convertedTo<double>();
    double lo = 0, hi = 0;
    for (double v : x)
      if (std::isfinite(v)) hi = std::max(hi, std::abs(v));
    lo = -hi;
    if (!range.isEmpty()) {
      if (!isNumericClass(range.classId()) || range.isComplex() || range.numel() != 2 ||
          !(range.template elementAs<double>(0) < range.template elementAs<double>(1)))
        raise("soundsc: the range must be a vector [low high] with low < high", "EigenKleid:soundsc:badRange");
      lo = range.template elementAs<double>(0);
      hi = range.template elementAs<double>(1);
    }
    if (hi > lo)
      for (double& v : x) v = 2 * ((v - lo) / (hi - lo)) - 1;
    A::playSound(in, Array::make(ClassId::Double, a[0].dims(), std::move(x)), a.size() > 1 ? &a[1] : nullptr,
                 a.size() > 2 ? &a[2] : nullptr, "soundsc");
    return {};
  });
  def("beep", [state](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    const Values old = nargout > 0 ? one(Array::chars(state->beeps ? "on" : "off")) : Values{};
    if (!a.empty()) {
      const std::string s = isText(a[0]) ? lower(a[0].text()) : "";
      if (s != "on" && s != "off") raise("beep: the argument must be 'on' or 'off'", "EigenKleid:beep:invalidInput");
      state->beeps = s == "on";
      return old;
    }
    if (nargout > 0 || !state->beeps) return old;
    const double rate = 44100, seconds = 0.15;
    auto clip = std::make_shared<audio::Clip>();
    for (double t = 0; t < seconds; t += 1 / rate)
      clip->samples.push_back(float(0.2 * std::sin(2 * EIGEN_PI * 880 * t) * std::sin(EIGEN_PI * t / seconds)));
    try {
      if (in.audioEngine()->sounds() < 8) in.audioEngine()->sound(clip, rate);
    } catch (const Error&) {
      // A program that beeps also runs on a computer without a device.
    }
    return {};
  });
  def("audiodevinfo", [](In& in, Values& a, int) { return A::deviceInfo(in, a); });
  if constexpr (Config::files) {
    def("audioread", [](In& in, Values& a, int) { return A::readFile(in, a); });
    def("audioinfo", [](In& in, Values& a, int) { return A::fileInfo(in, a); });
    def("audiowrite", [](In& in, Values& a, int) { return A::writeFile(in, a); });
  }
  // clear sound, clear functions and clear all also stop the sounds of the function sound.
  const B clear = *in.findBuiltin("clear");
  def("clear", [clear](In& in, Values& a, int nargout) {
    for (const Array& n : a) {
      const std::string s = isText(n) ? n.text() : "";
      if (s == "all" || s == "-all" || s == "functions" || s == "-functions" || s == "classes" || s == "-classes" ||
          ((s == "sound" || s == "soundsc") && !in.hasVar(s)))
        in.audioEngine()->stopSounds();
    }
    return clear(in, a, nargout);
  });

  // ---- parts of audioplayer and audiorecorder ----
  if constexpr (Config::indexBase == 1 && Config::classdef && Config::complex && Config::sparse) {
    def("el_audiorate", [](In&, Values& a, int) { return one(number(A::checkRate(a.at(1), text(a.at(0))))); });
    def("el_audiobitcount", [](In&, Values& a, int) { return one(number(A::checkBits(a.at(1), text(a.at(0))))); });
    def("el_audiodevice", [](In& in, Values& a, int) {
      return one(number(A::position(in, O::isTrue(a.at(1)), a.at(2), text(a.at(0)))));
    });
    // [clip, frames, channels] = el_audioclip(name, y, bits)
    def("el_audioclip", [](In&, Values& a, int) -> Values {
      const std::string fn = text(a.at(0));
      auto c = std::make_shared<AudioClipObject>();
      c->clip = A::clipOf(a.at(1), A::checkBits(a.at(2), fn), fn);
      return {Array::object(c), number(double(c->clip->frames())), number(c->clip->channels)};
    });
    // Starts a voice whose callbacks go to the object self.
    const auto started = [state](In& in, const audio::VoicePtr& v, const Array& self) {
      auto h = std::make_shared<AudioVoiceObject>(v);
      in.audioEngine()->start(v);
      state->watches.push_back({self.object(), v, 0});
      return one(Array::object(h));
    };
    // h = el_audioplay(clip, rate, device, first, last, period, self)
    def("el_audioplay", [started](In& in, Values& a, int) {
      const double rate = num(a.at(1));
      const auto& c = dynamic_cast<const AudioClipObject&>(*a.at(0).object());
      return started(in,
                     in.audioEngine()->player(c.clip, rate, toInt(a.at(2)), size_t(num(a.at(3))), size_t(num(a.at(4))),
                                              size_t(std::max(1.0, num(a.at(5)) * rate))),
                     a.at(6));
    });
    // h = el_audiorecord(rate, channels, device, frames, period, self)
    def("el_audiorecord", [started](In& in, Values& a, int) {
      const double rate = num(a.at(0)), limit = std::min(num(a.at(3)), 9e15);
      return started(in,
                     in.audioEngine()->recorder({rate, toInt(a.at(1)), toInt(a.at(2))}, size_t(limit),
                                                size_t(std::max(1.0, num(a.at(4)) * rate))),
                     a.at(5));
    });
    def("el_audiovoice", [](In& in, Values& a, int) -> Values {
      const ObjectPtr keep = a.at(0).object();
      auto& h = dynamic_cast<AudioVoiceObject&>(*keep);
      audio::Voice& v = *h.voice;
      const std::string s = text(a.at(1));
      if (s == "running") return one(boolean(v.running()));
      if (s == "paused") return one(boolean(v.paused()));
      if (s == "position") return one(number(double(v.position())));
      if (s == "pause") v.pause();
      if (s == "stop") v.stop();
      if (s == "close") h.close();
      if (s == "resume") in.audioEngine()->start(h.voice);
      if (s == "wait") in.waitUntil([&] { return !v.running(); }, std::numeric_limits<double>::infinity());
      in.runAudioEvents();
      return {};
    });
    def("el_audiodata", [](In&, Values& a, int) {
      const auto* h = a.at(0).is(ClassId::Object) ? dynamic_cast<AudioVoiceObject*>(a.at(0).object().get()) : nullptr;
      return one(A::recorded(h ? h->voice.get() : nullptr, toInt(a.at(1)), toInt(a.at(2)),
                             lower(text(a.at(3), "The data type"))));
    });
    in.addScriptFunctions(audioFunctions);
  }
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryAudio_H
