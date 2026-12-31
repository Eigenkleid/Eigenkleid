// EigenKleid: the pictures of image files, and the functions that decode and encode them.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Images_H
#define EigenKleid_Images_H

#include "Ops.h"
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace EigenKleid {
namespace images {

struct Picture {
  std::string format;  // the usual extension, such as "png"
  size_t width = 0, height = 0, frames = 1;
  int channels = 1;   // 1 or 3
  int bits = 8;       // of a sample: 1, 8 or 16
  int fileBits = 8;   // of a pixel in the file
  int alphaBits = 8;  // 8 or 16
  bool indexed = false;
  std::vector<uint16_t> samples;  // rows from the top, with the channels of a pixel side by side, for each frame
  std::vector<uint16_t> alpha;    // empty for a picture without transparency
  std::vector<std::array<uint8_t, 3>> map;  // the colors of an indexed picture
  std::vector<uint8_t> mapAlpha;            // for writing: the alpha of the first colors
};

#ifdef EIGENKLEID_WITH_IMAGES
// The picture in the bytes of a file; with headerOnly, some formats leave out the samples. src/Images.cpp
Picture decode(std::string_view bytes, bool headerOnly = false);
std::string encode(const Picture& p, int quality);
#else
[[noreturn]] inline void unavailable() {
  internal::raise("Image files need a build with EIGENKLEID_WITH_IMAGES", "EigenKleid:image:notAvailable");
}
inline Picture decode(std::string_view, bool = false) { unavailable(); }
inline std::string encode(const Picture&, int) { unavailable(); }
#endif

}  // namespace images
}  // namespace EigenKleid

#endif  // EigenKleid_Images_H
