// Eigenkleid: image files. PNG and BMP with palettes are read here; stb_image reads the other formats.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/Images.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_PNG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_PIC
#define STBI_SUPPORT_ZLIB
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace Eigenkleid {
namespace images {
namespace {

using Bytes = const unsigned char*;

[[noreturn]] void damaged(const std::string& why) {
  internal::raise("The image file is damaged: " + why, "Eigenkleid:image:corruptFile");
}
Bytes bytesOf(std::string_view s) { return reinterpret_cast<Bytes>(s.data()); }
uint32_t big32(Bytes p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t little(Bytes p, int n) {
  uint32_t v = 0;
  for (int k = n; k-- > 0;) v = v << 8 | p[k];
  return v;
}
void putBig32(std::string& s, uint32_t v) {
  for (int k = 24; k >= 0; k -= 8) s += char(v >> k);
}
void putLittle(std::string& s, uint32_t v, int n) {
  for (int k = 0; k < n; ++k) s += char(v >> 8 * k);
}
int intSize(size_t n) {
  if (n > size_t(std::numeric_limits<int>::max()))
    internal::raise("The image is too large", "Eigenkleid:image:tooLarge");
  return int(n);
}
// Raises the usual error for a picture with more elements than the limit, before the samples are decoded.
void checkSize(const Picture& p) {
  internal::checkSize({Eigen::Index(p.height), Eigen::Index(p.width), p.channels, Eigen::Index(p.frames)});
}
struct Free {
  void operator()(void* p) const { std::free(p); }
};
template <typename T>
using Owned = std::unique_ptr<T, Free>;

// ---- PNG. Ref: W3C, Portable Network Graphics (PNG) Specification, 3rd ed. (2025). ----

const char pngSignature[] = "\x89PNG\r\n\x1a\n";

uint32_t crc(Bytes p, size_t n) {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t k = 0; k < 256; ++k) {
      t[k] = k;
      for (int i = 0; i < 8; ++i) t[k] = t[k] & 1 ? 0xEDB88320u ^ (t[k] >> 1) : t[k] >> 1;
    }
    return t;
  }();
  uint32_t c = 0xFFFFFFFFu;
  for (size_t k = 0; k < n; ++k) c = table[(c ^ p[k]) & 0xFF] ^ (c >> 8);
  return ~c;
}
// The value that a filter subtracts from a byte; a is on the left, b above, c above on the left.
int predicted(int filter, int a, int b, int c) {
  if (filter == 1) return a;
  if (filter == 2) return b;
  if (filter == 3) return (a + b) / 2;
  if (filter != 4) return 0;
  const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

struct PngPass {
  size_t x0, y0, dx, dy;
  size_t width(size_t w) const { return w > x0 ? (w - x0 + dx - 1) / dx : 0; }
  size_t height(size_t h) const { return h > y0 ? (h - y0 + dy - 1) / dy : 0; }
};

Picture decodePng(std::string_view s, bool headerOnly) {
  Picture out;
  out.format = "png";
  int depth = 0, type = -1;
  bool interlaced = false, ended = false;
  std::string packed, transparent;
  for (size_t at = 8; !ended;) {
    if (s.size() - at < 12) damaged("it ends too early");
    const Bytes p = bytesOf(s) + at;
    const size_t n = big32(p);
    if (n > s.size() - at - 12) damaged("it ends too early");
    const std::string name(s.substr(at + 4, 4));
    if (crc(p + 4, n + 4) != big32(p + 8 + n)) damaged("wrong checksum of the part " + name);
    const Bytes d = p + 8;
    if ((type < 0) != (name == "IHDR")) damaged("wrong order of its parts");
    if (name == "IHDR") {
      if (n != 13) damaged("wrong header");
      out.width = big32(d);
      out.height = big32(d + 4);
      depth = d[8];
      type = d[9];
      interlaced = d[12] == 1;
      const bool gray = type == 0, color = type == 2 || type == 4 || type == 6;
      const bool small = depth == 1 || depth == 2 || depth == 4;
      if (!(gray && (small || depth == 8 || depth == 16)) && !(color && (depth == 8 || depth == 16)) &&
          !(type == 3 && (small || depth == 8)))
        damaged("wrong color type");
      if (!out.width || !out.height || out.width > INT32_MAX || out.height > INT32_MAX || d[10] || d[11] || d[12] > 1)
        damaged("wrong header");
      out.channels = type == 2 || type == 6 ? 3 : 1;
      if (!headerOnly) checkSize(out);
    } else if (name == "PLTE") {
      if (n % 3 || !n || n > 768) damaged("wrong palette");
      if (type == 3)
        for (size_t k = 0; k < n; k += 3) out.map.push_back({d[k], d[k + 1], d[k + 2]});
    } else if (name == "tRNS") {
      transparent = s.substr(at + 8, n);
    } else if (name == "IDAT") {
      if (headerOnly) break;
      packed.append(s, at + 8, n);
    } else if (name == "IEND") {
      ended = true;
    } else if (!(name[0] & 0x20)) {
      damaged("unknown part " + name);
    }
    at += n + 12;
  }
  out.indexed = type == 3;
  out.bits = depth == 1 || depth == 16 ? depth : 8;
  out.alphaBits = depth == 16 ? 16 : 8;
  const bool alpha = type == 4 || type == 6;
  const size_t inFile = size_t(out.channels + alpha), pixelBits = inFile * size_t(depth);
  out.fileBits = int(pixelBits);
  if (out.indexed && out.map.empty()) damaged("no palette");
  const size_t keyed = transparent.empty() || alpha ? 0 : out.indexed ? 1 : size_t(out.channels);
  if (keyed && !out.indexed && transparent.size() != 2 * keyed) damaged("wrong transparency");
  if (headerOnly) return out;

  std::vector<PngPass> passes = {{0, 0, 1, 1}};
  if (interlaced)
    passes = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
  // The compression of deflate is at most 1032, which limits the memory that a small file can request.
  const double limit = 1032.0 * double(packed.size()) + 64;
  if (double(out.width) * double(out.height) * double(pixelBits) / 8 > limit) damaged("too little data");
  size_t total = 0;
  for (const PngPass& q : passes)
    if (q.width(out.width)) total += q.height(out.height) * (1 + (q.width(out.width) * pixelBits + 7) / 8);
  std::vector<unsigned char> raw(size_t(intSize(total)));
  if (stbi_zlib_decode_buffer(reinterpret_cast<char*>(raw.data()), int(total), packed.data(), intSize(packed.size())) !=
      int(total))
    damaged("wrong compressed data");

  const size_t pixels = out.width * out.height;
  out.samples.resize(pixels * size_t(out.channels));
  const uint16_t opaque = depth == 16 ? 65535 : 255;
  if (alpha || keyed) out.alpha.resize(pixels, opaque);
  const size_t step = std::max<size_t>(1, pixelBits / 8);
  const int scale = out.indexed || depth >= 8 ? 1 : 255 / ((1 << depth) - 1);
  unsigned char* row = raw.data();
  std::vector<uint16_t> v(inFile);
  for (const PngPass& q : passes) {
    const size_t w = q.width(out.width), h = q.height(out.height), n = (w * pixelBits + 7) / 8;
    if (!w) continue;
    const std::vector<unsigned char> none(n, 0);
    const unsigned char* above = none.data();
    for (size_t j = 0; j < h; ++j) {
      const int filter = *row++;
      if (filter > 4) damaged("wrong filter");
      for (size_t k = 0; filter && k < n; ++k) {
        const int a = k < step ? 0 : row[k - step], c = k < step ? 0 : above[k - step];
        row[k] = static_cast<unsigned char>(row[k] + predicted(filter, a, above[k], c));
      }
      for (size_t i = 0; i < w; ++i) {
        for (size_t c = 0; c < inFile; ++c) {
          const size_t k = i * inFile + c;
          if (depth == 16)
            v[c] = uint16_t(row[2 * k] << 8 | row[2 * k + 1]);
          else
            v[c] =
                uint16_t(row[k * size_t(depth) / 8] >> (8 - depth - int(k * size_t(depth) % 8)) & ((1 << depth) - 1));
        }
        const size_t to = (q.y0 + j * q.dy) * out.width + q.x0 + i * q.dx;
        if (alpha) {
          out.alpha[to] = v[inFile - 1];
        } else if (out.indexed && keyed) {
          if (v[0] < transparent.size()) out.alpha[to] = static_cast<unsigned char>(transparent[v[0]]);
        } else if (keyed) {
          bool same = true;
          for (size_t c = 0; c < keyed; ++c) {
            const Bytes t = bytesOf(transparent) + 2 * c;
            same = same && v[c] == (t[0] << 8 | t[1]);
          }
          if (same) out.alpha[to] = 0;
        }
        for (size_t c = 0; c < size_t(out.channels); ++c)
          out.samples[to * size_t(out.channels) + c] = uint16_t(depth == 1 ? v[c] : v[c] * scale);
      }
      above = row;
      row += n;
    }
  }
  return out;
}

std::string encodePng(const Picture& p) {
  std::string out(pngSignature, 8);
  const auto part = [&](const char* name, const std::string& d) {
    const std::string body = name + d;
    putBig32(out, uint32_t(d.size()));
    out += body;
    putBig32(out, crc(bytesOf(body), body.size()));
  };
  const bool alpha = !p.alpha.empty(), color = p.channels == 3;
  const int bits = alpha && p.bits == 1 ? 8 : p.bits;
  std::string head;
  putBig32(head, uint32_t(p.width));
  putBig32(head, uint32_t(p.height));
  head += char(bits);
  head += char(p.indexed ? 3 : (color ? 2 : 0) + (alpha ? 4 : 0));
  head.append(3, '\0');
  part("IHDR", head);
  if (p.indexed) {
    std::string colors;
    for (const auto& c : p.map) colors.append(reinterpret_cast<const char*>(c.data()), 3);
    part("PLTE", colors);
    if (!p.mapAlpha.empty()) part("tRNS", std::string(p.mapAlpha.begin(), p.mapAlpha.end()));
  }
  const size_t inFile = size_t(p.channels) + alpha, n = (p.width * inFile * size_t(bits) + 7) / 8;
  const size_t step = std::max<size_t>(1, inFile * size_t(bits) / 8);
  std::vector<unsigned char> raw, above(n, 0), row(n), best(n), trial(n);
  raw.reserve(size_t(intSize((n + 1) * p.height)));
  for (size_t j = 0; j < p.height; ++j) {
    std::fill(row.begin(), row.end(), static_cast<unsigned char>(0));
    size_t k = 0;
    const auto put = [&](uint16_t v) {
      if (bits == 16) row[2 * k] = static_cast<unsigned char>(v >> 8);
      if (bits == 16) row[2 * k + 1] = static_cast<unsigned char>(v);
      if (bits == 8) row[k] = static_cast<unsigned char>(v);
      if (bits == 1 && v) row[k / 8] = static_cast<unsigned char>(row[k / 8] | 0x80 >> k % 8);
      ++k;
    };
    for (size_t i = j * p.width; i < (j + 1) * p.width; ++i) {
      for (size_t c = 0; c < size_t(p.channels); ++c) {
        const uint16_t v = p.samples[i * size_t(p.channels) + c];
        put(bits != p.bits && v ? 255 : v);
      }
      if (alpha) put(p.alpha[i]);
    }
    // The filter with the smallest sum of absolute differences; none for palettes and single bits.
    int filter = 0;
    size_t least = std::numeric_limits<size_t>::max();
    for (int f = 0; f <= (p.indexed || bits == 1 ? 0 : 4); ++f) {
      size_t sum = 0;
      for (size_t i = 0; i < n; ++i) {
        const int a = i < step ? 0 : row[i - step], c = i < step ? 0 : above[i - step];
        trial[i] = static_cast<unsigned char>(row[i] - predicted(f, a, above[i], c));
        sum += trial[i] < 128 ? trial[i] : 256u - trial[i];
      }
      if (sum >= least) continue;
      least = sum;
      filter = f;
      best.swap(trial);
    }
    raw.push_back(static_cast<unsigned char>(filter));
    raw.insert(raw.end(), best.begin(), best.end());
    above.swap(row);
  }
  int length = 0;
  const Owned<unsigned char> packed(stbi_zlib_compress(raw.data(), int(raw.size()), &length, 8));
  if (!packed) throw std::bad_alloc();
  part("IDAT", std::string(reinterpret_cast<const char*>(packed.get()), size_t(length)));
  part("IEND", "");
  return out;
}

// ---- BMP ----

// A picture of at most 8 bits for each pixel without compression; false for the other kinds.
bool decodeBmpPalette(std::string_view s, Picture& out, bool headerOnly) {
  const Bytes p = bytesOf(s);
  if (s.size() < 54 || little(p + 14, 4) < 40) return false;
  const size_t start = little(p + 10, 4), head = little(p + 14, 4), depth = little(p + 28, 2);
  if ((depth != 1 && depth != 4 && depth != 8) || little(p + 30, 4) != 0) return false;
  const int32_t w = int32_t(little(p + 18, 4)), h = int32_t(little(p + 22, 4));
  if (w <= 0 || h == 0 || h == INT32_MIN) damaged("wrong size");
  size_t colors = little(p + 46, 4);
  if (colors == 0 || colors > size_t(1) << depth) colors = size_t(1) << depth;
  out.width = size_t(w);
  out.height = size_t(std::abs(h));
  if (!headerOnly) checkSize(out);
  const size_t n = (out.width * depth + 31) / 32 * 4;
  if (head > s.size() || 14 + head + 4 * colors > s.size() || start > s.size() || (s.size() - start) / n < out.height)
    damaged("it ends too early");
  bool gray = depth == 8;
  for (size_t k = 0; k < colors; ++k) {
    const Bytes c = p + 14 + head + 4 * k;
    out.map.push_back({c[2], c[1], c[0]});
    gray = gray && c[0] == k && c[1] == k && c[2] == k;
  }
  out.indexed = !gray;
  if (gray) out.map.clear();
  out.bits = depth == 1 ? 1 : 8;
  out.fileBits = int(depth);
  if (headerOnly) return true;
  out.samples.reserve(out.width * out.height);
  for (size_t j = 0; j < out.height; ++j) {
    const Bytes row = p + start + n * (h > 0 ? out.height - 1 - j : j);
    for (size_t i = 0; i < out.width; ++i)
      out.samples.push_back(uint16_t(row[i * depth / 8] >> (8 - depth - i * depth % 8) & ((1u << depth) - 1)));
  }
  return true;
}

std::string encodeBmp(const Picture& p) {
  const int depth = p.channels == 3 ? 24 : p.bits == 1 ? 1 : 8;
  std::vector<std::array<uint8_t, 3>> map = p.map;
  if (depth < 24) {
    for (int k = int(map.size()); !p.indexed && k < 1 << depth; ++k) {
      const uint8_t v = uint8_t(depth == 1 ? 255 * k : k);
      map.push_back({v, v, v});
    }
    map.resize(size_t(1) << depth);
  }
  const size_t n = (p.width * size_t(depth) + 31) / 32 * 4, start = 54 + 4 * map.size();
  const size_t size = size_t(intSize(start + n * p.height));
  std::string out = "BM";
  putLittle(out, uint32_t(size), 4);
  putLittle(out, 0, 4);
  putLittle(out, uint32_t(start), 4);
  putLittle(out, 40, 4);
  putLittle(out, uint32_t(p.width), 4);
  putLittle(out, uint32_t(p.height), 4);
  putLittle(out, 1, 2);
  putLittle(out, uint32_t(depth), 2);
  putLittle(out, 0, 4);
  putLittle(out, uint32_t(n * p.height), 4);
  putLittle(out, 2835, 4);  // 72 dots per inch
  putLittle(out, 2835, 4);
  putLittle(out, uint32_t(map.size()), 4);
  putLittle(out, 0, 4);
  for (const auto& c : map) putLittle(out, uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2], 4);
  for (size_t j = p.height; j-- > 0;) {
    std::string row(n, '\0');
    for (size_t i = 0; i < p.width; ++i) {
      const uint16_t* v = &p.samples[(j * p.width + i) * size_t(p.channels)];
      if (depth == 24)
        for (size_t c = 0; c < 3; ++c) row[3 * i + c] = char(v[2 - c]);
      else if (depth == 8)
        row[i] = char(v[0]);
      else if (v[0])
        row[i / 8] = char(row[i / 8] | 0x80 >> i % 8);
    }
    out += row;
  }
  return out;
}

// ---- other formats, with stb_image ----

[[noreturn]] void stbFailed() {
  const char* why = stbi_failure_reason();
  if (why && std::string(why) == "unknown image type")
    internal::raise("The format of the image file is not supported", "Eigenkleid:image:badFormat");
  damaged(why ? why : "it cannot be decoded");
}

// The size of a GIF file, the number of its frames and its first table of colors, without the samples.
// Ref: CompuServe, Graphics Interchange Format, Version 89a (1990).
Picture gifHeader(std::string_view s) {
  Picture out;
  out.format = "gif";
  out.indexed = true;
  out.frames = 0;
  size_t at = 13;
  bool first = true;
  const auto byte = [&](size_t k) { return k < s.size() ? size_t(bytesOf(s)[k]) : 0; };
  const auto colors = [&](size_t flags) {
    if (!(flags & 0x80)) return;
    const size_t n = size_t(2) << (flags & 7);
    for (size_t k = 0; first && k < n && at + 3 * k + 3 <= s.size(); ++k)
      out.map.push_back({uint8_t(byte(at + 3 * k)), uint8_t(byte(at + 3 * k + 1)), uint8_t(byte(at + 3 * k + 2))});
    at += 3 * n;
    first = false;
  };
  const auto skipBlocks = [&] {
    while (const size_t n = byte(at++)) at += n;
  };
  out.width = byte(6) | byte(7) << 8;
  out.height = byte(8) | byte(9) << 8;
  if (s.size() < at || !out.width || !out.height) damaged("wrong header");
  colors(byte(10));
  while (at < s.size()) {
    const size_t part = byte(at++);
    if (part == 0x2C) {
      at += 9;
      colors(byte(at - 1));
      ++at;  // the size of the first codes
      skipBlocks();
      ++out.frames;
    } else if (part == 0x21) {
      const bool control = byte(at++) == 0xF9;
      // stb_image reads only one block when the size of a control block is wrong.
      if (control && byte(at) != 4)
        at += 1 + byte(at);
      else
        skipBlocks();
    } else {
      break;
    }
  }
  if (!out.frames) damaged("no picture");
  return out;
}

// The frames of a GIF file with the numbers of their colors. stb_image gives RGB, so the colors are looked up again.
Picture decodeGif(std::string_view s, bool headerOnly) {
  const Picture head = gifHeader(s);
  if (headerOnly) return head;
  checkSize(head);
  Picture out;
  out.format = "gif";
  int w = 0, h = 0, frames = 0, channels = 0;
  const Owned<stbi_uc> v(
      stbi_load_gif_from_memory(bytesOf(s), intSize(s.size()), nullptr, &w, &h, &frames, &channels, 4));
  if (!v) stbFailed();
  out.width = size_t(w);
  out.height = size_t(h);
  out.frames = size_t(frames);
  std::map<std::array<uint8_t, 3>, size_t> number;
  if (s.size() > 13 && (s[10] & 0x80))
    for (size_t k = 0, n = size_t(2) << (s[10] & 7); k < n && 16 + 3 * k <= s.size(); ++k) {
      const Bytes c = bytesOf(s) + 13 + 3 * k;
      out.map.push_back({c[0], c[1], c[2]});
      number.emplace(out.map.back(), k);
    }
  const size_t n = out.width * out.height * out.frames;
  bool clear = false;
  out.indexed = true;
  for (size_t k = 0; k < n && out.indexed; ++k) {
    const stbi_uc* c = v.get() + 4 * k;
    clear = clear || c[3] == 0;
    const auto found = number.emplace(std::array<uint8_t, 3>{c[0], c[1], c[2]}, out.map.size());
    if (found.second) out.map.push_back({c[0], c[1], c[2]});
    out.samples.push_back(uint16_t(found.first->second));
    out.indexed = out.map.size() <= 256;
  }
  if (!out.indexed) {
    out.map.clear();
    out.samples.clear();
    out.channels = 3;
    checkSize(out);
    for (size_t k = 0; k < 4 * n; ++k)
      if (k % 4 < 3) out.samples.push_back(v.get()[k]);
  }
  for (size_t k = 0; k < n && clear; ++k) out.alpha.push_back(v.get()[4 * k + 3]);
  return out;
}

// Raises an error when the file is too small for its number of pixels. The formats with compression have a largest
// ratio: 128 pixels in 2 bytes for the runs of PSD and TGA, and about 1 bit for each block of 8 x 8 pixels for JPEG.
void checkEnoughData(std::string_view s, const Picture& p, int channels) {
  const double pixels = double(p.width) * double(p.height), size = double(s.size());
  bool enough = true;
  if (p.format == "bmp") {
    const Bytes b = bytesOf(s);
    const size_t at = s.size() < 18 || little(b + 14, 4) != 12 ? 28 : 24;
    if (s.size() < at + 2) damaged("it ends too early");
    const double start = little(b + 10, 4), depth = little(b + at, 2);
    const double row = std::ceil(double(p.width) * depth / 32) * 4;
    enough = start + row * double(p.height - 1) + std::ceil(double(p.width) * depth / 8) <= size;
  } else if (p.format == "ppm" || p.format == "pgm") {
    enough = pixels * channels * (p.bits / 8) <= size;
  } else {
    enough = pixels <= (p.format == "jpg" ? 2048 : 64) * size;
  }
  if (!enough) damaged("it ends too early");
}

Picture decodeOther(std::string_view s, bool headerOnly) {
  Picture out;
  const auto starts = [&](const char* t) { return s.compare(0, std::strlen(t), t) == 0; };
  out.format = starts("\xFF\xD8") ? "jpg"
               : starts("BM")     ? "bmp"
               : starts("P5")     ? "pgm"
               : starts("P6")     ? "ppm"
               : starts("8BPS")   ? "psd"
                                  : "tga";
  int w = 0, h = 0, n = 0;
  const int size = intSize(s.size());
  if (!stbi_info_from_memory(bytesOf(s), size, &w, &h, &n)) stbFailed();
  if (w <= 0 || h <= 0) damaged("wrong size");
  const bool wide = stbi_is_16_bit_from_memory(bytesOf(s), size) != 0;
  out.width = size_t(w);
  out.height = size_t(h);
  out.channels = n > 2 ? 3 : 1;
  out.bits = out.alphaBits = wide ? 16 : 8;
  out.fileBits = n * out.bits;
  if (headerOnly) return out;
  checkSize(out);
  checkEnoughData(s, out, n);
  const Owned<void> v(wide ? static_cast<void*>(stbi_load_16_from_memory(bytesOf(s), size, &w, &h, &n, n))
                           : static_cast<void*>(stbi_load_from_memory(bytesOf(s), size, &w, &h, &n, n)));
  if (!v) stbFailed();
  const bool alpha = n == 2 || n == 4;
  const size_t count = out.width * out.height * size_t(n);
  out.samples.reserve(out.width * out.height * size_t(out.channels));
  for (size_t k = 0; k < count; ++k) {
    const uint16_t x = wide ? static_cast<const stbi_us*>(v.get())[k] : static_cast<const stbi_uc*>(v.get())[k];
    (alpha && k % size_t(n) == size_t(n) - 1 ? out.alpha : out.samples).push_back(x);
  }
  return out;
}

void append(void* to, void* from, int n) {
  static_cast<std::string*>(to)->append(static_cast<const char*>(from), size_t(n));
}
std::string stbJpeg(size_t width, size_t height, int channels, const std::string& bytes, int quality) {
  std::string out;
  // stb_image_write takes the quality 0 as the default.
  if (!stbi_write_jpg_to_func(append, &out, int(width), int(height), channels, bytes.data(), std::max(1, quality)))
    internal::raise("The image cannot be written as JPEG", "Eigenkleid:image:cannotWrite");
  return out;
}

// The type of the bit buffer of stb_image_write: int in version 1.16, and unsigned int in 1.19.
template <typename Buffer>
Buffer bufferOf(void (*)(stbi__write_context*, Buffer*, int*, const unsigned short*));

// stb_image_write always writes three components, so the header of a gray picture is made here from the tables of a
// small one. Ref: ITU-T Recommendation T.81 (1992), Annexes B and C.
std::string encodeGrayJpeg(const Picture& p, const std::string& bytes, int quality) {
  const std::string model = stbJpeg(8, 8, 1, std::string(64, '\0'), quality);
  const size_t quantization = 25, huffman = 177, huffmanSize = 208;
  const auto word = [](size_t n) { return std::string{char(n >> 8), char(n)}; };
  std::string out = model.substr(0, 20);
  out += "\xFF\xDB" + word(67) + '\0' + model.substr(quantization, 64);
  out += "\xFF\xC0" + word(11) + '\x08' + word(p.height) + word(p.width) + std::string("\1\1\x11\0", 4);
  out += "\xFF\xC4" + word(2 + huffmanSize) + model.substr(huffman, huffmanSize);
  out += "\xFF\xDA" + word(8) + std::string("\1\1\0\0\x3F\0", 6);

  unsigned short codes[2][256][2] = {};
  const unsigned char* t = bytesOf(model) + huffman;
  for (auto& table : codes) {
    const unsigned char *counts = t, *value = t + 17;
    unsigned code = 0;
    for (int length = 1; length <= 16; ++length, code <<= 1)
      for (int n = counts[length]; n > 0; --n, ++code) {
        table[*value][0] = static_cast<unsigned short>(code);
        table[*value++][1] = static_cast<unsigned short>(length);
      }
    t = value;
  }
  float scale[64];
  for (int k = 0; k < 64; ++k) {
    const auto factor = [](int i) { return i == 0 ? std::sqrt(8.0) : 4 * std::cos(i * EIGEN_PI / 16); };
    const int step = static_cast<unsigned char>(model[quantization + stbiw__jpg_ZigZag[k]]);
    scale[k] = float(1 / (step * factor(k / 8) * factor(k % 8)));
  }
  stbi__write_context s = {};
  stbi__start_write_callbacks(&s, append, &out);
  decltype(bufferOf(stbiw__jpg_writeBits)) buffer = 0;
  int count = 0, dc = 0;
  for (size_t y = 0; y < p.height; y += 8)
    for (size_t x = 0; x < p.width; x += 8) {
      float block[64];
      for (size_t k = 0; k < 64; ++k) {
        const size_t j = std::min(y + k / 8, p.height - 1), i = std::min(x + k % 8, p.width - 1);
        block[k] = float(bytesOf(bytes)[j * p.width + i]) - 128;
      }
      dc = stbiw__jpg_processDU(&s, &buffer, &count, block, 8, scale, dc, codes[0], codes[1]);
    }
  const unsigned short fill[] = {0x7F, 7};
  stbiw__jpg_writeBits(&s, &buffer, &count, fill);
  return out + "\xFF\xD9";
}

// The rows of a picture in the opposite order.
void flipRows(const Picture& p, std::vector<uint16_t>& v) {
  const auto n = std::ptrdiff_t(v.size() / p.height), last = std::ptrdiff_t(p.height) - 1;
  for (std::ptrdiff_t j = 0; j < last - j; ++j)
    std::swap_ranges(v.begin() + j * n, v.begin() + (j + 1) * n, v.begin() + (last - j) * n);
}

}  // namespace

Picture decode(std::string_view s, bool headerOnly) {
  if (s.compare(0, 8, pngSignature, 8) == 0) return decodePng(s, headerOnly);
  if (s.compare(0, 4, "GIF8") == 0) return decodeGif(s, headerOnly);
  if (s.compare(0, 2, "BM") == 0) {
    Picture out;
    out.format = "bmp";
    if (decodeBmpPalette(s, out, headerOnly)) return out;
    // The first row is the top one when the height is negative, which stb_image does not read.
    const int32_t h = s.size() < 54 || little(bytesOf(s) + 14, 4) < 40 ? 1 : int32_t(little(bytesOf(s) + 22, 4));
    if (h < 0 && h != INT32_MIN) {
      std::string up(s.substr(0, 22));
      putLittle(up, uint32_t(-h), 4);
      out = decodeOther(up.append(s, 26, std::string::npos), headerOnly);
      flipRows(out, out.samples);
      flipRows(out, out.alpha);
      return out;
    }
  }
  return decodeOther(s, headerOnly);
}

std::string encode(const Picture& p, int quality) {
  if (p.format == "png") return encodePng(p);
  if (p.format == "bmp") return encodeBmp(p);
  std::string bytes(p.samples.begin(), p.samples.end());
  if (p.format != "jpg")
    return (p.channels == 3 ? "P6\n" : "P5\n") + std::to_string(p.width) + " " + std::to_string(p.height) + "\n255\n" +
           bytes;
  if (p.width > 65535 || p.height > 65535)
    internal::raise("A JPEG image has at most 65535 rows and columns", "Eigenkleid:image:tooLarge");
  return p.channels == 3 ? stbJpeg(p.width, p.height, 3, bytes, quality) : encodeGrayJpeg(p, bytes, quality);
}

}  // namespace images
}  // namespace Eigenkleid
