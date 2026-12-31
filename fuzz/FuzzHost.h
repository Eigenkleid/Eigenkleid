// EigenKleid::host of the fuzz build: it reads the files of one folder, and refuses what changes or starts something.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_FuzzHost_H
#define EigenKleid_FuzzHost_H

#include "EigenKleid/Token.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <ostream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace host {

constexpr bool mexFiles = false;
constexpr bool audioDevices = false;
constexpr bool network = false;

[[noreturn]] inline void refuse(const std::string& what) {
  throw Error("The host does not let a program " + what, SourceLoc(), "EigenKleid:host:refused");
}

// What programs can see. The program that uses the library sets it before the first interpreter exists.
struct Sandbox {
  std::filesystem::path root;  // without symbolic links; empty when no file can be read
  std::map<std::string, std::string> environment;
  std::mutex mutex;
  std::filesystem::path folder;  // the current folder of the programs; that of the process does not change
};
inline Sandbox& sandbox() {
  static Sandbox s;
  return s;
}

namespace fs {

// Only these names and the functions below exist here, so a new use of std::filesystem in the library does not compile.
using std::filesystem::copy_options;
using std::filesystem::file_status;
using std::filesystem::file_time_type;
using std::filesystem::file_type;
using std::filesystem::path;
using std::filesystem::perm_options;
using std::filesystem::perms;

inline path current_path() {
  Sandbox& s = sandbox();
  std::lock_guard<std::mutex> lock(s.mutex);
  return s.folder;
}
inline path current_path(std::error_code& ec) {
  ec.clear();
  return current_path();
}

// Whether p leads to the root or into it; real is its path without links.
inline bool leadsInside(const path& p, path& real) {
  const path& root = sandbox().root;
  if (root.empty() || p.native().find(path::value_type(0)) != path::string_type::npos) return false;
  std::error_code ec;
  real = std::filesystem::weakly_canonical(p.is_absolute() ? p : current_path() / p, ec);
  return !ec && std::mismatch(root.begin(), root.end(), real.begin(), real.end()).first == root.end();
}
// The real path of p, which must be inside the root. An empty path stays empty, and names no file.
inline path inside(const path& p) {
  path real;
  if (!p.empty() && !leadsInside(p, real)) refuse("read a file outside of the folder of the fixtures");
  return real;
}

inline file_status status(const path& p, std::error_code& ec) { return std::filesystem::status(inside(p), ec); }
// The link itself, in a folder that is inside the root.
inline file_status symlink_status(const path& p, std::error_code& ec) {
  if (!p.has_filename() || p.filename() == "." || p.filename() == "..") return fs::status(p, ec);
  return std::filesystem::symlink_status(inside(p.has_parent_path() ? p.parent_path() : path(".")) / p.filename(), ec);
}
inline bool exists(const file_status& s) { return std::filesystem::exists(s); }
inline bool exists(const path& p, std::error_code& ec) { return std::filesystem::exists(inside(p), ec); }
inline bool is_directory(const file_status& s) { return std::filesystem::is_directory(s); }
inline bool is_directory(const path& p) { return std::filesystem::is_directory(inside(p)); }
inline bool is_directory(const path& p, std::error_code& ec) { return std::filesystem::is_directory(inside(p), ec); }
inline bool is_regular_file(const path& p, std::error_code& ec) {
  return std::filesystem::is_regular_file(inside(p), ec);
}
inline std::uintmax_t file_size(const path& p) { return std::filesystem::file_size(inside(p)); }
inline std::uintmax_t file_size(const path& p, std::error_code& ec) {
  return std::filesystem::file_size(inside(p), ec);
}
inline file_time_type last_write_time(const path& p, std::error_code& ec) {
  return std::filesystem::last_write_time(inside(p), ec);
}
inline bool equivalent(const path& a, const path& b, std::error_code& ec) {
  return std::filesystem::equivalent(inside(a), inside(b), ec);
}
inline path canonical(const path& p, std::error_code& ec) { return std::filesystem::canonical(inside(p), ec); }
inline path weakly_canonical(const path& p) { return inside(p); }
inline path weakly_canonical(const path& p, std::error_code& ec) {
  ec.clear();
  return inside(p);
}
inline path absolute(const path& p) { return p.is_absolute() ? p : current_path() / p; }
inline path absolute(const path& p, std::error_code& ec) {
  ec.clear();
  return fs::absolute(p);
}
inline path temp_directory_path() { return sandbox().root / "tmp"; }

// The files of a folder in the order of their names, with the name that the program gave to the folder. A link that
// leaves the root is no folder and no file here, so that it does not stop a search in the folder.
class directory_entry {
 public:
  directory_entry() = default;
  explicit directory_entry(std::filesystem::path p) : m_path(std::move(p)) {}
  const std::filesystem::path& path() const { return m_path; }
  bool is_directory() const {
    std::error_code ec;
    return is_directory(ec);
  }
  bool is_directory(std::error_code& ec) const {
    std::filesystem::path real;
    return leadsInside(m_path, real) && fs::is_directory(m_path, ec);
  }
  bool is_regular_file() const {
    std::error_code ec;
    std::filesystem::path real;
    return leadsInside(m_path, real) && fs::is_regular_file(m_path, ec);
  }

 private:
  std::filesystem::path m_path;
};

template <bool Deep>
class Listing {
 public:
  Listing() = default;
  Listing(const path& folder, std::error_code& ec) {
    ec.clear();
    std::error_code e;
    if (!fs::is_directory(folder, e))
      ec = std::make_error_code(std::errc::not_a_directory);
    else
      list(folder);
  }
  const directory_entry& operator*() const { return m_entries[m_at]; }
  const directory_entry* operator->() const { return &m_entries[m_at]; }
  Listing& increment(std::error_code& ec) {
    ec.clear();
    ++m_at;
    return *this;
  }
  bool operator==(const Listing& o) const { return m_entries.size() - m_at == o.m_entries.size() - o.m_at; }
  bool operator!=(const Listing& o) const { return !(*this == o); }

 private:
  void list(const path& folder) {
    std::vector<path> names;
    for (const auto& e : std::filesystem::directory_iterator(inside(folder))) names.push_back(e.path().filename());
    std::sort(names.begin(), names.end());
    for (const path& n : names) {
      m_entries.emplace_back(folder / n);
      std::error_code ec;
      if (Deep && fs::symlink_status(folder / n, ec).type() == file_type::directory) list(folder / n);
    }
  }
  std::vector<directory_entry> m_entries;
  size_t m_at = 0;
};
using directory_iterator = Listing<false>;
using recursive_directory_iterator = Listing<true>;

inline void current_path(const path& p, std::error_code& ec) {
  const path real = inside(p);
  if (!fs::is_directory(p, ec)) {
    if (!ec) ec = std::make_error_code(std::errc::not_a_directory);
    return;
  }
  Sandbox& s = sandbox();
  std::lock_guard<std::mutex> lock(s.mutex);
  s.folder = real;
}

[[noreturn]] inline path read_symlink(const path&, std::error_code&) { refuse("read a link"); }
[[noreturn]] inline bool create_directories(const path&, std::error_code&) { refuse("make a folder"); }
[[noreturn]] inline void rename(const path&, const path&, std::error_code&) { refuse("rename a file"); }
[[noreturn]] inline void copy(const path&, const path&, copy_options, std::error_code&) { refuse("copy a file"); }
[[noreturn]] inline void permissions(const path&, perms, perm_options, std::error_code&) {
  refuse("change the permissions of a file");
}
// An empty name has no file; destructors that have made no file use it.
inline bool remove(const path& p, std::error_code& ec) {
  if (!p.empty()) refuse("delete a file");
  ec.clear();
  return false;
}
inline std::uintmax_t remove_all(const path& p, std::error_code& ec) { return fs::remove(p, ec); }

}  // namespace fs

struct ifstream : std::ifstream {
  explicit ifstream(const fs::path& p, std::ios::openmode mode = std::ios::in) : std::ifstream(fs::inside(p), mode) {}
  ifstream(ifstream&& o) : std::ifstream(std::move(o)) {}
};
struct ofstream : std::ostream {
  explicit ofstream(const fs::path&, std::ios::openmode = std::ios::out) : std::ostream(nullptr) {
    refuse("write a file");
  }
  void close() {}
};
inline std::FILE* fopen(const char* name, const char* mode) {
  if (mode[0] != 'r' || std::string(mode).find('+') != std::string::npos) refuse("write a file");
  return std::fopen(fs::inside(name).c_str(), mode);
}

inline const char* getenv(const char* name) {
  const auto& known = sandbox().environment;
  const auto v = known.find(name);
  return v == known.end() ? nullptr : v->second.c_str();
}
[[noreturn]] inline int setenv(const char*, const char*, int) { refuse("change the environment"); }
[[noreturn]] inline int unsetenv(const char*) { refuse("change the environment"); }
[[noreturn]] inline std::FILE* popen(const char*, const char*) { refuse("start a process"); }
inline int pclose(std::FILE*) { return -1; }
// Without a lock at the folder, only the threads of the process wait.
inline int openFolder(const char* name) {
  fs::inside(name);
  return -1;
}
[[noreturn]] inline char* mkdtemp(char*) { refuse("make a folder"); }

}  // namespace host
}  // namespace EigenKleid

#endif  // EigenKleid_FuzzHost_H
