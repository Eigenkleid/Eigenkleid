// EigenKleid: reads and writes WAV files.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_WavFile_H
#define EigenKleid_WavFile_H

#include "Host.h"
#include "Token.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace audio {

// Ref: IBM & Microsoft, Multimedia Programming Interface and Data Specifications 1.0 (1991) 56; the 64-bit sizes:
// ITU-R Recommendation BS.2088.
struct WavInfo {
  int channels = 1, bits = 16;
  bool isFloat = false;
  double rate = 44100;
  uint64_t frames = 0, dataStart = 0;
  std::string title, artist, comment;
  size_t frameBytes() const { return size_t(channels) * size_t(bits / 8); }
};

[[noreturn]] inline void badWav(const std::string& why, const char* id = "EigenKleid:audioread:badFile") {
  throw Error("WAV file: " + why, SourceLoc(), id);
}

inline uint64_t littleEndian(const unsigned char* b, int bytes) {
  uint64_t v = 0;
  for (int k = bytes; k-- > 0;) v = v << 8 | b[k];
  return v;
}

// Reads the header; false when the file does not start as a WAV file.
inline bool readWavHeader(std::istream& f, WavInfo& w) {
  unsigned char b[40];
  auto read = [&](size_t n) { return bool(f.read(reinterpret_cast<char*>(b), std::streamsize(n))); };
  f.seekg(0, std::ios::end);
  const uint64_t size = uint64_t(f.tellg());
  f.seekg(0);
  if (!read(12)) return false;
  const std::string riff(b, b + 4);
  if ((riff != "RIFF" && riff != "RF64" && riff != "BW64") || std::string(b + 8, b + 12) != "WAVE") return false;
  uint64_t at = 12, longData = 0;
  bool haveFormat = false, haveData = false;
  while (at + 8 <= size) {
    f.clear();
    f.seekg(std::streamoff(at));
    if (!read(8)) break;
    const std::string id(b, b + 4);
    uint64_t n = littleEndian(b + 4, 4);
    at += 8;
    if (id == "data" && riff != "RIFF" && n == 0xffffffffu) n = longData;
    // A recorder that was interrupted leaves a size that is too large.
    n = std::min(n, size - at);
    if (id == "ds64" && n >= 16 && read(16)) {
      longData = littleEndian(b + 8, 8);
    } else if (id == "fmt ") {
      if (n < 16 || !read(size_t(std::min<uint64_t>(n, 40)))) badWav("the format is not complete");
      uint64_t code = littleEndian(b, 2);
      if (code == 0xfffe && n >= 26) code = littleEndian(b + 24, 2);
      w.channels = int(littleEndian(b + 2, 2));
      w.rate = double(littleEndian(b + 4, 4));
      w.bits = int(littleEndian(b + 14, 2));
      w.isFloat = code == 3;
      const bool known = w.isFloat ? w.bits == 32 || w.bits == 64
                                   : code == 1 && (w.bits == 8 || w.bits == 16 || w.bits == 24 || w.bits == 32);
      if (!known) badWav("the sample format is not supported", "EigenKleid:audioread:badFormat");
      if (w.channels < 1 || littleEndian(b + 12, 2) != w.frameBytes()) badWav("the number of channels is wrong");
      haveFormat = true;
    } else if (id == "data" && !haveData) {
      if (!haveFormat) badWav("the data comes before the format");
      w.dataStart = at;
      w.frames = n / w.frameBytes();
      haveData = true;
    } else if (id == "LIST" && n >= 4 && n < (1 << 20)) {
      std::string s(size_t(n), '\0');
      if (f.read(&s[0], std::streamsize(n)) && s.compare(0, 4, "INFO") == 0)
        for (size_t k = 4; k + 8 <= s.size();) {
          const size_t len = size_t(littleEndian(reinterpret_cast<const unsigned char*>(s.data()) + k + 4, 4));
          const std::string key = s.substr(k, 4), text = s.substr(k + 8, len).c_str();
          if (key == "INAM") w.title = text;
          if (key == "IART") w.artist = text;
          if (key == "ICMT") w.comment = text;
          k += 8 + len + len % 2;
        }
    }
    at += n + n % 2;
  }
  if (!haveData) badWav("there is no data");
  return true;
}

// Calls set(k, x) for each sample of the frames first ... last - 1 in the order of the file. x is an int32_t with the
// integer value, or a double.
template <typename Set>
void readWavSamples(std::istream& f, const WavInfo& w, uint64_t first, uint64_t last, Set set) {
  const size_t bytes = size_t(w.bits / 8);
  std::vector<unsigned char> block(w.frameBytes() * 4096);
  f.clear();
  f.seekg(std::streamoff(w.dataStart + first * w.frameBytes()));
  size_t k = 0;
  for (uint64_t left = last - first; left > 0;) {
    const uint64_t n = std::min<uint64_t>(left, 4096);
    const size_t size = size_t(n) * w.frameBytes();
    if (!f.read(reinterpret_cast<char*>(block.data()), std::streamsize(size))) badWav("the data ends too early");
    for (size_t i = 0; i < size; i += bytes) {
      const uint64_t v = littleEndian(block.data() + i, int(bytes));
      if (w.isFloat && bytes == 8) {
        double x;
        std::memcpy(&x, &v, 8);
        set(k++, x);
      } else if (w.isFloat) {
        const uint32_t u = uint32_t(v);
        float x;
        std::memcpy(&x, &u, 4);
        set(k++, double(x));
      } else if (bytes == 1) {
        set(k++, int32_t(v));
      } else {
        const int shift = 32 - w.bits;
        set(k++, int32_t(uint32_t(v) << shift) >> shift);
      }
    }
    left -= n;
  }
}

// Writes a file; get(k) gives sample k in the order of the file, as the integer to store or as a double.
template <typename Get>
bool writeWav(const std::string& path, const WavInfo& w, Get get) {
  std::string s;
  auto put = [&](uint64_t v, int bytes) {
    for (int k = 0; k < bytes; ++k) s.push_back(char(v >> 8 * k & 0xff));
  };
  auto chunk = [&](const char* id, const std::string& body) {
    s += id;
    put(body.size(), 4);
    s += body;
    if (body.size() % 2) s.push_back('\0');
  };
  std::string info;
  const std::pair<const char*, const std::string*> texts[] = {
      {"INAM", &w.title}, {"IART", &w.artist}, {"ICMT", &w.comment}};
  for (const auto& t : texts)
    if (!t.second->empty()) chunk(t.first, *t.second + '\0');
  info.swap(s);
  const uint64_t data = w.frames * w.frameBytes();
  if (data > 0xfffff000u - info.size()) badWav("the data is too long", "EigenKleid:audiowrite:tooLong");
  put(w.isFloat ? 3 : 1, 2);
  put(uint64_t(w.channels), 2);
  put(uint64_t(w.rate), 4);
  put(uint64_t(w.rate) * w.frameBytes(), 4);
  put(w.frameBytes(), 2);
  put(uint64_t(w.bits), 2);
  std::string format;
  format.swap(s);
  s = "WAVE";
  chunk("fmt ", format);
  if (w.isFloat) {
    s += "fact";
    put(4, 4);
    put(w.frames, 4);
  }
  if (!info.empty()) chunk("LIST", "INFO" + info);
  s += "data";
  put(data, 4);
  std::string body;
  body.swap(s);
  s = "RIFF";
  put(body.size() + data + data % 2, 4);
  s += body;
  host::ofstream f(path, std::ios::binary);
  const uint64_t samples = w.frames * uint64_t(w.channels);
  for (uint64_t k = 0; k < samples; ++k) {
    const auto x = get(size_t(k));
    if (w.bits == 64) {
      const double d = double(x);
      uint64_t u;
      std::memcpy(&u, &d, 8);
      put(u, 8);
    } else if (w.isFloat) {
      const float d = float(x);
      uint32_t u;
      std::memcpy(&u, &d, 4);
      put(u, 4);
    } else {
      put(uint64_t(int64_t(x)), w.bits / 8);
    }
    if (s.size() > (1 << 16)) {
      f.write(s.data(), std::streamsize(s.size()));
      s.clear();
    }
  }
  if (data % 2) s.push_back('\0');
  f.write(s.data(), std::streamsize(s.size()));
  f.close();
  return bool(f);
}

}  // namespace audio
}  // namespace EigenKleid

#endif  // EigenKleid_WavFile_H
