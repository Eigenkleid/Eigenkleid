// Eigenkleid: files and folders for the library, with a virtual folder "toolbox" in the folder of the installation.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Files_H
#define Eigenkleid_Files_H

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Host.h"
#include "ProgramFolder.h"
#include "Release.h"
#include "Token.h"

namespace Eigenkleid {
namespace internal {

// Functions that are not among others of their subject in the sources, in the order of their names.
inline const char* subjectOf(const std::string& name, const char* usual) {
  static const std::pair<const char*, const char*> others[] = {
      // clang-format off
      {"array2table", "matlab/containers"}, {"bsxfun", "matlab/math"}, {"canUseGPU", "parallel"},
      {"checkcode", "matlab/lang"}, {"classUnderlying", "matlab/lang"}, {"conv2", "matlab/math"},
      {"convn", "matlab/math"}, {"corr", "stats"}, {"corrcov", "stats"}, {"cross", "matlab/math"},
      {"dct", "signal"}, {"detrend", "matlab/math"}, {"discretize", "matlab/statistics"},
      {"drawnow", "matlab/graphics"}, {"ellipke", "matlab/math"}, {"expmv", "matlab/linalg"},
      {"fibonacci", "matlab/math"}, {"fileparts", "matlab/files"}, {"filesep", "matlab/files"},
      {"findall", "matlab/graphics"}, {"findobj", "matlab/graphics"}, {"fresnelc", "matlab/math"},
      {"fresnels", "matlab/math"}, {"fsolve", "optim"}, {"fullfile", "matlab/files"}, {"gather", "parallel"},
      {"gpuDevice", "parallel"}, {"gpuDeviceCount", "parallel"}, {"gradient", "matlab/math"},
      {"groot", "matlab/graphics"}, {"histcounts", "matlab/statistics"}, {"histcounts2", "matlab/statistics"},
      {"idct", "signal"},
      {"interpft", "matlab/math"}, {"iqr", "stats"}, {"isMATLABReleaseOlderThan", "matlab/lang"},
      {"isgraphics", "matlab/graphics"}, {"ishandle", "matlab/graphics"}, {"islocalmax", "matlab/math"},
      {"islocalmin", "matlab/math"}, {"ismembc", "matlab/math"}, {"ismembc2", "matlab/math"},
      {"ismissing", "matlab/containers"}, {"kurtosis", "stats"}, {"lcm", "matlab/math"},
      {"license", "matlab/lang"}, {"lin2mu", "matlab/math"}, {"lsqnonneg", "matlab/linalg"}, {"mad", "stats"},
      {"matlabRelease", "matlab/lang"}, {"maxNumCompThreads", "matlab/lang"}, {"moment", "stats"},
      {"mu2lin", "matlab/math"}, {"mustBeFile", "matlab/files"}, {"mustBeFolder", "matlab/files"},
      {"normalize", "matlab/statistics"}, {"padarray", "matlab/images"}, {"pageeig", "matlab/linalg"},
      {"pathsep", "matlab/files"}, {"prctile", "stats"}, {"profile", "matlab/lang"}, {"quantile", "stats"},
      {"range", "stats"}, {"readlines", "matlab/files"}, {"replace", "matlab/strings"}, {"rms", "matlab/math"},
      {"run", "matlab/lang"}, {"set", "matlab/graphics"}, {"sinc", "signal"}, {"skewness", "stats"},
      {"struct2array", "matlab/containers"}, {"svds", "matlab/linalg"}, {"table2array", "matlab/containers"},
      {"timeit", "matlab/lang"}, {"unwrap", "matlab/math"}, {"usejava", "matlab/lang"},
      {"vectorize", "matlab/lang"}, {"ver", "matlab/lang"}, {"verLessThan", "matlab/lang"},
      {"version", "matlab/lang"}, {"wrapTo180", "map"}, {"wrapTo2Pi", "map"}, {"wrapTo360", "map"},
      {"wrapToPi", "map"}, {"writelines", "matlab/files"}, {"zscore", "stats"},
      // clang-format on
  };
  const auto k = std::lower_bound(std::begin(others), std::end(others), name,
                                  [](const auto& a, const std::string& b) { return a.first < b; });
  return k != std::end(others) && name == k->first ? k->second : usual;
}

// Packages look for the functions of the language in <matlabroot>/toolbox/<subject>. Eigenkleid has its functions in
// the program, so this folder is answered from a table: it can be listed, but its files have no text, and nothing in it
// can be changed. The disk is never asked, so the folder need not exist there.
class Toolbox {
 public:
  using Functions = std::vector<std::pair<std::string, const char*>>;  // names, and folders below toolbox

  // Gives the functions of the library, when the table is needed for the first time.
  static void setLister(Functions (*lister)()) {
    Functions (*none)() = nullptr;
    listerOf().compare_exchange_strong(none, lister);
  }
  // Folders of an installation, for all interpreters of the process; they stay until its end. A folder that is reached
  // through a symbolic link has two forms: the current folder of a program is always the one without links.
  static void addRoot(const std::string& folder) {
    std::error_code ec;
    addForm(normal(folder));
    const host::fs::path real = host::fs::weakly_canonical(folder, ec);
    if (!ec) addForm(normal(real));
  }

  // Whether the word "toolbox" is in a path. Most paths have no x, so this is one call of memchr for them.
  static bool isNamed(const host::fs::path& p) {
#ifdef _WIN32
    const std::string s = p.generic_string();
#else
    const std::string& s = p.native();
#endif
    const char* const end = s.data() + s.size();
    for (const char* x = s.data(); (x = static_cast<const char*>(std::memchr(x, 'x', size_t(end - x)))); ++x)
      if (x - s.data() >= 6 && std::memcmp(x - 6, "toolbo", 6) == 0) return true;
    return false;
  }
  // Whether p is the virtual folder or a path in it; then rest is the part after "toolbox/".
  static bool holds(const host::fs::path& p, std::string& rest) {
    if (!isNamed(p)) return false;
    const std::string s = p.generic_string();
    if (!roots().load()) addRoot(programFolder());
    const bool isPlain =
        s[0] == '/' && s.back() != '/' && s.find("//") == std::string::npos && s.find("/.") == std::string::npos;
    if (below(isPlain ? s : normal(s), rest)) return true;
    return isLinked(isPlain ? s : normal(s), rest);
  }
  static bool holds(const host::fs::path& p) {
    std::string rest;
    return holds(p, rest);
  }
  // Leads back out of the virtual folder with "..", where the disk has no way: gives the path without the detour.
  static bool leaves(const host::fs::path& p, host::fs::path& real) {
    const std::string s = p.generic_string();
    std::string rest;
    for (size_t k = s.find("/.."); k != std::string::npos; k = s.find("/..", k + 3))
      if (below(normal(s.substr(0, k)), rest)) {
        real = normal(p);
        return true;
      }
    return false;
  }
  // Whether p is a folder of an installation by any name; its listing shows the folder "toolbox". addRoot knows the
  // name without links, so one question to the disk for each listing decides.
  static bool isParent(const host::fs::path& p) {
    if (!roots().load()) return false;
    std::error_code ec;
    const std::string s = normal(p);
    if (isRoot(s)) return true;
    const host::fs::path real = host::fs::weakly_canonical(p, ec);
    return !ec && isRoot(normal(real));
  }

  static bool isFolder(const std::string& rest) { return table().folders.count(rest) > 0; }
  static bool isFile(const std::string& rest) {
    const size_t slash = rest.rfind('/');
    const auto f = table().folders.find(slash == std::string::npos ? "" : rest.substr(0, slash));
    const std::string name = rest.substr(slash == std::string::npos ? 0 : slash + 1);
    return f != table().folders.end() && std::binary_search(f->second.begin(), f->second.end(), name) &&
           !isFolder(rest);
  }
  // The names in a folder, in their order.
  static const std::vector<std::string>& names(const std::string& rest) { return table().folders.at(rest); }
  // The path of a function of the library below the folder of the installation, or "".
  static std::string fileOf(const std::string& function) {
    const auto f = table().files.find(function);
    return f == table().files.end() ? std::string() : "toolbox/" + f->second;
  }

  [[noreturn]] static void refuseRead(const host::fs::path& p) {
    throw Error(p.string() + " is a part of the program: it has no text that can be read", SourceLoc(),
                "Eigenkleid:toolbox:builtIn");
  }
  [[noreturn]] static void refuseWrite(const host::fs::path& p) {
    throw Error(p.string() + " cannot be written: this toolbox folder is a part of the program", SourceLoc(),
                "Eigenkleid:toolbox:readOnly");
  }

 private:
  struct Root {
    std::string path;
    Root* next;
  };
  struct Table {
    std::map<std::string, std::vector<std::string>> folders;
    std::unordered_map<std::string, std::string> files;
  };

  static std::atomic<Functions (*)()>& listerOf() {
    static std::atomic<Functions (*)()> lister{nullptr};
    return lister;
  }
  static std::atomic<Root*>& roots() {
    static std::atomic<Root*> first{nullptr};
    return first;
  }
  static std::string normal(const host::fs::path& p) {
    std::error_code ec;
    const std::string s = (p.is_absolute() ? p : host::fs::absolute(p, ec)).lexically_normal().generic_string();
    return s.size() > 1 && s.back() == '/' ? s.substr(0, s.size() - 1) : s;
  }
  static bool isRoot(const std::string& folder) {
    for (const Root* r = roots().load(); r; r = r->next)
      if (r->path.size() == folder.size() + (folder == "/" ? 7 : 8) && r->path.compare(0, folder.size(), folder) == 0)
        return true;
    return false;
  }
  static void addForm(std::string s) {
    if (s != "/") s += '/';
    s += "toolbox";
    for (const Root* r = roots().load(); r; r = r->next)
      if (r->path == s) return;
    Root* const added = new Root{s, roots().load()};
    while (!roots().compare_exchange_weak(added->next, added)) {
    }
  }
  // Another name of the installation, through a link that addRoot does not know. Only paths with a folder "toolbox"
  // come here, so the other ones need no question to the disk.
  static bool isLinked(const std::string& s, std::string& rest) {
    for (size_t k = s.find("/toolbox"); k != std::string::npos; k = s.find("/toolbox", k + 1)) {
      const size_t end = k + 8;
      if (k == 0 || (end < s.size() && s[end] != '/')) continue;
      for (const Root* r = roots().load(); r; r = r->next) {
        std::error_code ec;
        if (r->path.size() <= 8 || !host::fs::equivalent(s.substr(0, k), r->path.substr(0, r->path.size() - 8), ec) ||
            ec)
          continue;
        rest = end < s.size() ? s.substr(end + 1) : std::string();
        return true;
      }
    }
    return false;
  }
  static bool below(const std::string& s, std::string& rest) {
    for (const Root* r = roots().load(); r; r = r->next) {
      const size_t n = r->path.size();
      if (s.compare(0, n, r->path) != 0 || (s.size() > n && s[n] != '/')) continue;
      rest = s.size() > n ? s.substr(n + 1) : std::string();
      return true;
    }
    return false;
  }

  static const Table& table() {
    static const Table t = made();
    return t;
  }
  static Table made() {
    Table t;
    t.folders[""];
    // Spinach looks for "rl", but calls no function of it.
    addFolder(t, "rl");
    for (const Product& p : products) addFolder(t, p.folder);
    Functions (*const lister)() = listerOf().load();
    if (lister)
      for (const auto& f : lister()) {
        // Helpers of the library are in a private folder, and a.b.c is the function c in the package a.b.
        std::string folder = f.second, name = f.first;
        if (name.compare(0, 3, "el_") == 0) folder += "/private";
        for (size_t dot; (dot = name.find('.')) != std::string::npos; name.erase(0, dot + 1))
          folder += "/+" + name.substr(0, dot);
        if (!t.files.emplace(f.first, folder + "/" + name + ".m").second) continue;
        addFolder(t, folder);
        t.folders[folder].push_back(name + ".m");
      }
    for (auto& f : t.folders) std::sort(f.second.begin(), f.second.end());
    return t;
  }
  static void addFolder(Table& t, const std::string& folder) {
    if (t.folders.count(folder)) return;
    const size_t slash = folder.rfind('/');
    const std::string parent = slash == std::string::npos ? "" : folder.substr(0, slash);
    addFolder(t, parent);
    t.folders[parent].push_back(folder.substr(slash == std::string::npos ? 0 : slash + 1));
    t.folders[folder];
  }
};

}  // namespace internal

// The names of Eigenkleid::host with the rule for the virtual folder. The library uses these, never those of host, for
// each path that a program can give. The functions with an error code give operation_not_permitted for a change.
namespace files {

namespace fs {
using namespace host::fs;

// Where a path leads: into the virtual folder, or to a place on the disk.
class Place {
 public:
  explicit Place(const path& p) : m_path(&p) {
    if (!internal::Toolbox::isNamed(p)) return;
    isVirtual = internal::Toolbox::holds(p, rest);
    if (!isVirtual && internal::Toolbox::leaves(p, m_real)) m_path = &m_real;
  }
  Place(const Place&) = delete;
  const path& onDisk() const { return *m_path; }

  std::string rest;
  bool isVirtual = false;

 private:
  const path* m_path;
  path m_real;
};
inline bool refused(const path& p, std::error_code& ec) {
  if (!internal::Toolbox::holds(p)) return false;
  ec = std::make_error_code(std::errc::operation_not_permitted);
  return true;
}
inline file_type typeOf(const std::string& rest) {
  using T = internal::Toolbox;
  return T::isFolder(rest) ? file_type::directory : T::isFile(rest) ? file_type::regular : file_type::not_found;
}
inline file_status status(const Place& at, std::error_code& ec) {
  if (!at.isVirtual) return host::fs::status(at.onDisk(), ec);
  ec.clear();
  const file_type t = typeOf(at.rest);
  const perms read = perms::owner_read | perms::group_read | perms::others_read;
  const perms enter = perms::owner_exec | perms::group_exec | perms::others_exec;
  return file_status(t, t == file_type::directory ? read | enter : t == file_type::regular ? read : perms::none);
}
inline file_status status(const path& p, std::error_code& ec) { return fs::status(Place(p), ec); }
inline file_status symlink_status(const path& p, std::error_code& ec) {
  const Place at(p);
  return at.isVirtual ? fs::status(at, ec) : host::fs::symlink_status(at.onDisk(), ec);
}
inline bool exists(const file_status& s) { return host::fs::exists(s); }
inline bool exists(const path& p, std::error_code& ec) {
  const Place at(p);
  return at.isVirtual ? fs::exists(fs::status(at, ec)) : host::fs::exists(at.onDisk(), ec);
}
inline bool is_directory(const file_status& s) { return host::fs::is_directory(s); }
inline bool is_directory(const path& p, std::error_code& ec) {
  const Place at(p);
  return at.isVirtual ? fs::is_directory(fs::status(at, ec)) : host::fs::is_directory(at.onDisk(), ec);
}
inline bool is_directory(const path& p) {
  std::error_code ec;
  const Place at(p);
  return at.isVirtual ? fs::is_directory(fs::status(at, ec)) : host::fs::is_directory(at.onDisk());
}
inline bool is_regular_file(const path& p, std::error_code& ec) {
  const Place at(p);
  if (!at.isVirtual) return host::fs::is_regular_file(at.onDisk(), ec);
  ec.clear();
  return internal::Toolbox::isFile(at.rest);
}
inline std::uintmax_t file_size(const path& p) {
  const Place at(p);
  return at.isVirtual ? 0 : host::fs::file_size(at.onDisk());
}
inline std::uintmax_t file_size(const path& p, std::error_code& ec) {
  const Place at(p);
  if (!at.isVirtual) return host::fs::file_size(at.onDisk(), ec);
  ec.clear();
  return 0;
}
// The virtual files are as old as the process.
inline file_time_type last_write_time(const path& p, std::error_code& ec) {
  static const file_time_type start = file_time_type::clock::now();
  const Place at(p);
  if (!at.isVirtual) return host::fs::last_write_time(at.onDisk(), ec);
  ec.clear();
  return start;
}
inline bool equivalent(const path& a, const path& b, std::error_code& ec) {
  const Place x(a), y(b);
  if (!x.isVirtual && !y.isVirtual) return host::fs::equivalent(x.onDisk(), y.onDisk(), ec);
  ec.clear();
  return x.isVirtual && y.isVirtual && x.rest == y.rest;
}
inline path weakly_canonical(const path& p, std::error_code& ec) {
  const Place at(p);
  return at.isVirtual ? host::fs::absolute(p, ec).lexically_normal() : host::fs::weakly_canonical(at.onDisk(), ec);
}
inline path weakly_canonical(const path& p) {
  const Place at(p);
  return at.isVirtual ? host::fs::absolute(p).lexically_normal() : host::fs::weakly_canonical(at.onDisk());
}
inline path current_path() { return host::fs::current_path(); }
inline path current_path(std::error_code& ec) { return host::fs::current_path(ec); }
inline void current_path(const path& p, std::error_code& ec) {
  if (!refused(p, ec)) host::fs::current_path(Place(p).onDisk(), ec);
}
inline bool create_directories(const path& p, std::error_code& ec) {
  return !refused(p, ec) && host::fs::create_directories(p, ec);
}
inline void rename(const path& a, const path& b, std::error_code& ec) {
  if (!refused(a, ec) && !refused(b, ec)) host::fs::rename(a, b, ec);
}
inline void copy(const path& a, const path& b, copy_options o, std::error_code& ec) {
  if (!refused(a, ec) && !refused(b, ec)) host::fs::copy(a, b, o, ec);
}
inline void permissions(const path& p, perms v, perm_options o, std::error_code& ec) {
  if (!refused(p, ec)) host::fs::permissions(p, v, o, ec);
}
inline bool remove(const path& p, std::error_code& ec) { return !refused(p, ec) && host::fs::remove(p, ec); }
inline std::uintmax_t remove_all(const path& p, std::error_code& ec) {
  return refused(p, ec) ? 0 : host::fs::remove_all(p, ec);
}

// The files of a folder of the disk, with the virtual folder where the folder is that of an installation, or the names
// of a virtual folder.
class directory_iterator {
 public:
  class Entry {
   public:
    const host::fs::path& path() const { return m_real ? m_real->path() : *m_path; }
    bool is_directory() const { return m_real ? m_real->is_directory() : fs::is_directory(*m_path); }
    bool is_directory(std::error_code& ec) const {
      return m_real ? m_real->is_directory(ec) : fs::is_directory(*m_path, ec);
    }
    bool is_regular_file() const {
      std::error_code ec;
      return m_real ? m_real->is_regular_file() : fs::is_regular_file(*m_path, ec);
    }
    const Entry* operator->() const { return this; }

   private:
    friend class directory_iterator;
    const host::fs::directory_entry* m_real = nullptr;
    const host::fs::path* m_path = nullptr;
  };

  directory_iterator() = default;
  directory_iterator(const path& folder, std::error_code& ec) {
    std::string rest;
    if (internal::Toolbox::holds(folder, rest)) {
      ec.clear();
      if (!internal::Toolbox::isFolder(rest))
        ec = std::make_error_code(std::errc::not_a_directory);
      else
        for (const std::string& n : internal::Toolbox::names(rest)) m_paths.push_back(folder / n);
      return;
    }
    m_real = host::fs::directory_iterator(Place(folder).onDisk(), ec);
    m_parent = !ec && internal::Toolbox::isParent(folder);
    if (m_parent) m_paths.push_back(folder / "toolbox");
    skip(ec);
  }
  Entry operator->() const {
    Entry e;
    if (m_real != host::fs::directory_iterator())
      e.m_real = &*m_real;
    else
      e.m_path = &m_paths[m_at];
    return e;
  }
  directory_iterator& increment(std::error_code& ec) {
    ec.clear();
    if (m_real != host::fs::directory_iterator()) {
      m_real.increment(ec);
      skip(ec);
    } else {
      ++m_at;
    }
    return *this;
  }
  // Only for the comparison with the end.
  bool operator!=(const directory_iterator& o) const { return atEnd() != o.atEnd(); }

 private:
  bool atEnd() const { return m_at == m_paths.size() && !(m_real != host::fs::directory_iterator()); }
  // A real folder "toolbox" in the folder of the installation is not visible.
  void skip(std::error_code& ec) {
    while (m_parent && !ec && m_real != host::fs::directory_iterator() && m_real->path().filename() == "toolbox")
      m_real.increment(ec);
  }
  host::fs::directory_iterator m_real;
  std::vector<path> m_paths;
  size_t m_at = 0;
  bool m_parent = false;
};

// For archives, which need the content of all files.
struct recursive_directory_iterator : host::fs::recursive_directory_iterator {
  recursive_directory_iterator() = default;
  recursive_directory_iterator(const path& p, std::error_code& ec)
      : host::fs::recursive_directory_iterator(internal::Toolbox::holds(p) ? (internal::Toolbox::refuseRead(p), p) : p,
                                               ec) {}
};

}  // namespace fs

// The place on the disk of a file to read or to write, or an error for the virtual folder.
inline fs::path readable(const fs::path& p) {
  const fs::Place at(p);
  if (at.isVirtual && internal::Toolbox::isFile(at.rest)) internal::Toolbox::refuseRead(p);
  return at.isVirtual ? p : at.onDisk();
}
inline fs::path writable(const fs::path& p) {
  const fs::Place at(p);
  if (at.isVirtual) internal::Toolbox::refuseWrite(p);
  return at.onDisk();
}

struct ifstream : host::ifstream {
  explicit ifstream(const fs::path& p, std::ios::openmode mode = std::ios::in) : host::ifstream(readable(p), mode) {}
  ifstream(ifstream&& o) : host::ifstream(std::move(o)) {}
};
struct ofstream : host::ofstream {
  explicit ofstream(const fs::path& p, std::ios::openmode mode = std::ios::out) : host::ofstream(writable(p), mode) {}
};
inline std::FILE* fopen(const char* name, const char* mode) {
  const fs::path p(name);
  const fs::Place at(p);
  if (!at.isVirtual) return host::fopen(at.onDisk().string().c_str(), mode);
  errno = EACCES;
  return nullptr;
}

}  // namespace files
}  // namespace Eigenkleid

#endif  // Eigenkleid_Files_H
