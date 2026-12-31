// Eigenkleid: compressed data, gzip files and ZIP archives, with miniz.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Archive_H
#define Eigenkleid_Archive_H

#include "Ops.h"
#include <atomic>
#include <ctime>
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

namespace Eigenkleid {
namespace internal {
inline std::atomic<double> maxUnpackedBytesValue{17179869184.0};
}  // namespace internal
// The maximum number of bytes that one gzip file or ZIP archive gives (16 GiB by default).
inline double maxUnpackedBytes() { return internal::maxUnpackedBytesValue.load(std::memory_order_relaxed); }
inline void setMaxUnpackedBytes(double n) { internal::maxUnpackedBytesValue.store(n, std::memory_order_relaxed); }

namespace archive {

// A file to pack, with its name in the archive.
struct ZipItem {
  std::string name;
  std::filesystem::path file;
  std::time_t time = 0;
};

// How an unpacked file agrees with the directory of its archive.
enum class State { Intact, WrongSize, WrongChecksum };

#ifdef EIGENKLEID_WITH_ARCHIVES
// src/Archive.cpp
class ZipReader {
 public:
  explicit ZipReader(std::istream& in);
  ~ZipReader();
  size_t size() const;
  std::string name(size_t k) const;
  bool isFolder(size_t k) const;
  // Writes the data of a file. Incomplete data are an error; complete data that do not agree are not.
  State unpack(size_t k, std::ostream& out);

 private:
  struct Data;
  std::unique_ptr<Data> m_data;
};
// The level of the compression is a number from 0 to 9.
void writeZip(const std::vector<ZipItem>& items, std::ostream& out, int level = 6);
void writeGzip(std::istream& in, std::ostream& out, const std::string& name, std::time_t time, int level = 6);
void readGzip(std::istream& in, std::ostream& out);
// The data of a zlib stream, at most `limit` bytes.
std::string inflateZlib(const std::string& in, size_t limit);
#else
[[noreturn]] inline void unavailable() {
  internal::raise("Compressed files need a build with EIGENKLEID_WITH_ARCHIVES", "Eigenkleid:archive:notAvailable");
}
class ZipReader {
 public:
  explicit ZipReader(std::istream&) { unavailable(); }
  size_t size() const { return 0; }
  std::string name(size_t) const { return {}; }
  bool isFolder(size_t) const { return false; }
  State unpack(size_t, std::ostream&) { return State::Intact; }
};
inline void writeZip(const std::vector<ZipItem>&, std::ostream&, int = 6) { unavailable(); }
inline void writeGzip(std::istream&, std::ostream&, const std::string&, std::time_t, int = 6) { unavailable(); }
inline void readGzip(std::istream&, std::ostream&) { unavailable(); }
inline std::string inflateZlib(const std::string&, size_t) { unavailable(); }
#endif

}  // namespace archive
}  // namespace Eigenkleid

#endif  // Eigenkleid_Archive_H
