// Eigenkleid: the format of tar files: ustar, with the long names of GNU tar and pax.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_TarFile_H
#define Eigenkleid_TarFile_H

#include "Token.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <istream>
#include <ostream>
#include <string>

namespace Eigenkleid {
namespace archive {

[[noreturn]] inline void badTar(const std::string& why) {
  throw Error("The tar file is damaged: " + why, SourceLoc(), "Eigenkleid:archive:badData");
}

struct TarEntry {
  std::string name;
  char type = '0';  // '0' for a file, '5' for a folder, others for links and devices
  uint64_t size = 0;
  bool executable = false;
};

// Reads the entries in their order. Ref: POSIX.1-2017, pax, sections "ustar Interchange Format" and "pax Header Block".
class TarReader {
 public:
  explicit TarReader(std::istream& in) : m_in(in) {}

  // The next entry; false at the end. The data of the last one is skipped when nobody read it.
  bool next(TarEntry& e) {
    skip(m_left + m_padding);
    std::string longName;
    uint64_t longSize = 0;
    bool hasSize = false;
    while (true) {
      char h[512];
      m_left = m_padding = 0;
      m_in.read(h, sizeof h);
      if (m_in.gcount() == 0) return false;
      if (m_in.gcount() != sizeof h) badTar("the end is missing");
      if (std::all_of(h, h + sizeof h, [](char c) { return c == 0; })) return false;
      int64_t sum = 0;
      for (int k = 0; k < 512; ++k) sum += k >= 148 && k < 156 ? ' ' : static_cast<unsigned char>(h[k]);
      if (uint64_t(sum) != number(h + 148, 8)) badTar("a checksum is wrong");
      const char type = h[156];
      const uint64_t size = number(h + 124, 12);
      if (type == 'L' || type == 'x' || type == 'g') {
        if (size > (1u << 20)) badTar("a name is too long");
        std::string text(size_t(size), '\0');
        m_in.read(&text[0], std::streamsize(size));
        if (uint64_t(m_in.gcount()) != size) badTar("the end is missing");
        skip((512 - size % 512) % 512);
        if (type == 'L') longName = text.c_str();
        if (type == 'x') pax(text, longName, longSize, hasSize);
        continue;
      }
      e.type = type == 0 || type == '7' ? '0' : type;
      e.size = hasSize ? longSize : size;
      e.executable = (number(h + 100, 8) & 0100) != 0;
      e.name = longName;
      if (longName.empty()) {
        e.name = field(h, 100);
        const std::string prefix = std::memcmp(h + 257, "ustar\0", 6) == 0 ? field(h + 345, 155) : "";
        if (!prefix.empty()) e.name = prefix + "/" + e.name;
      }
      if (e.type == '0' && !e.name.empty() && e.name.back() == '/') e.type = '5';
      if (e.type >= '1' && e.type <= '6') e.size = 0;  // links, devices and folders have no data
      m_left = e.size;
      m_padding = (512 - e.size % 512) % 512;
      return true;
    }
  }
  void copyTo(std::ostream& out) {
    char buffer[65536];
    while (m_left > 0) {
      m_in.read(buffer, std::streamsize(std::min<uint64_t>(m_left, sizeof buffer)));
      if (m_in.gcount() <= 0) badTar("the end is missing");
      out.write(buffer, m_in.gcount());
      m_left -= uint64_t(m_in.gcount());
    }
  }

 private:
  std::istream& m_in;
  uint64_t m_left = 0, m_padding = 0;

  void skip(uint64_t n) {
    if (n == 0) return;
    m_in.ignore(std::streamsize(n));
    if (uint64_t(m_in.gcount()) != n && m_left > 0) badTar("the end is missing");
  }
  static std::string field(const char* p, size_t n) { return std::string(p, size_t(std::find(p, p + n, '\0') - p)); }
  // Octal digits, or a binary number after a first byte with the highest bit.
  static uint64_t number(const char* p, size_t n) {
    uint64_t v = 0;
    if (static_cast<unsigned char>(*p) == 0x80) {
      for (size_t k = n - 8; k < n; ++k) v = v << 8 | static_cast<unsigned char>(p[k]);
      if (v >> 62) badTar("a size is too large");
      return v;
    }
    for (size_t k = 0; k < n; ++k)
      if (p[k] >= '0' && p[k] <= '7')
        v = v * 8 + uint64_t(p[k] - '0');
      else if (p[k] != ' ' && p[k] != 0)
        badTar("a number is wrong");
    return v;
  }
  // Lines "length key=value".
  static void pax(const std::string& s, std::string& name, uint64_t& size, bool& hasSize) {
    for (size_t at = 0; at < s.size();) {
      const size_t n = size_t(std::strtoul(s.c_str() + at, nullptr, 10)), space = s.find(' ', at);
      if (n == 0 || n > s.size() - at || space == std::string::npos || space >= at + n) return;
      const std::string line = s.substr(space + 1, at + n - space - 2);
      if (line.compare(0, 5, "path=") == 0) name = line.substr(5);
      if (line.compare(0, 5, "size=") == 0) size = std::strtoull(line.c_str() + 5, nullptr, 10), hasSize = true;
      at += n;
    }
    if (hasSize && size >> 62) badTar("a size is too large");
  }
};

// Writes entries; finish() ends the file.
class TarWriter {
 public:
  explicit TarWriter(std::ostream& out) : m_out(out) {}

  void folder(const std::string& name, std::time_t time) { header(name + "/", '5', 0, time, 0755); }
  void file(const std::string& name, uint64_t size, std::time_t time, bool executable, std::istream& in) {
    header(name, '0', size, time, executable ? 0755 : 0644);
    char buffer[65536];
    uint64_t left = size;
    while (left > 0 && in.read(buffer, std::streamsize(std::min<uint64_t>(left, sizeof buffer))).gcount() > 0) {
      m_out.write(buffer, in.gcount());
      left -= uint64_t(in.gcount());
    }
    if (left > 0)
      throw Error("The file '" + name + "' became shorter during the work", SourceLoc(), "Eigenkleid:tar:changed");
    pad(size);
  }
  void finish() { m_out << std::string(1024, '\0'); }

 private:
  std::ostream& m_out;

  void pad(uint64_t size) { m_out << std::string(size_t((512 - size % 512) % 512), '\0'); }
  void header(const std::string& name, char type, uint64_t size, std::time_t time, unsigned mode) {
    if (name.size() > 100 && type != 'L') {
      header("././@LongLink", 'L', name.size() + 1, 0, 0644);
      m_out << name << '\0';
      pad(name.size() + 1);
    }
    char h[512] = {};
    std::memcpy(h, name.data(), std::min<size_t>(name.size(), 100));
    std::snprintf(h + 100, 8, "%07o", mode);
    std::snprintf(h + 108, 8, "%07o", 0u);
    std::snprintf(h + 116, 8, "%07o", 0u);
    if (size < (uint64_t(1) << 33)) {
      std::snprintf(h + 124, 12, "%011llo", static_cast<unsigned long long>(size));
    } else {
      h[124] = char(0x80);
      for (int k = 0; k < 8; ++k) h[135 - k] = char(size >> 8 * k);
    }
    std::snprintf(h + 136, 12, "%011llo",
                  std::min(static_cast<unsigned long long>(std::max<std::time_t>(time, 0)), 077777777777ULL));
    h[156] = type;
    std::memcpy(h + 257, "ustar  ", 8);  // the variant of GNU tar, which has the long names
    std::memset(h + 148, ' ', 8);
    unsigned sum = 0;
    for (const char c : h) sum += static_cast<unsigned char>(c);
    std::snprintf(h + 148, 8, "%06o", sum);
    h[155] = ' ';
    m_out.write(h, sizeof h);
  }
};

}  // namespace archive
}  // namespace Eigenkleid

#endif  // Eigenkleid_TarFile_H
