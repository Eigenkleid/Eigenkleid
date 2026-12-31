// EigenKleid: the folder of the running program.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_ProgramFolder_H
#define EigenKleid_ProgramFolder_H

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "Host.h"
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace EigenKleid {
namespace internal {

// For a program in a folder "bin": lib/eigenkleid next to it, which an installation makes. Every other place, for
// example a build tree, gives the folder of the program. The folder that holds "bin" is not an answer: it can be
// /usr/local or the home folder, and packages take each file in this folder for a part of the language. The root of the
// file system stands for a program that is not known.
inline std::string programFolder() {
  namespace fs = host::fs;
  std::error_code ec;
  fs::path file;
#ifdef _WIN32
  wchar_t* name = nullptr;
  if (_get_wpgmptr(&name) == 0 && name) file = name;
#elif defined(__APPLE__)
  uint32_t n = 0;
  _NSGetExecutablePath(nullptr, &n);
  std::string name(n, '\0');
  if (_NSGetExecutablePath(&name[0], &n) == 0) file = name.c_str();
#else
  file = fs::read_symlink("/proc/self/exe", ec);
#endif
  if (!file.empty()) file = fs::weakly_canonical(file, ec);
  fs::path folder = file.parent_path();
  if (folder.filename() == "bin")
    if (const fs::path own = folder.parent_path() / "lib" / "eigenkleid"; fs::is_directory(own, ec)) folder = own;
  if (folder.empty() || !fs::is_directory(folder, ec)) folder = fs::current_path(ec).root_path();
  return folder.string();
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_ProgramFolder_H
