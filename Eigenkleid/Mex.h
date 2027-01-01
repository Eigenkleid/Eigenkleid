// Eigenkleid: loads MEX files and calls them; src/Mex.cpp has the implementation.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Mex_H
#define Eigenkleid_Mex_H

#include "Array.h"
#include "Host.h"

namespace Eigenkleid {
namespace mex {

// The file name extension; it differs from that of other programs, because their MEX files are not compatible.
constexpr const char* extension = ".mexel";

#ifdef EIGENKLEID_WITH_MEX
constexpr bool available = true;
#else
constexpr bool available = false;
#endif

// The path that identifies a MEX file, without symbolic links and relative parts in the folder.
inline std::string filePath(const std::filesystem::path& folder, const std::string& file) {
  std::error_code ec;
  const std::filesystem::path real = host::fs::canonical(folder.empty() ? "." : folder, ec);
  return ((ec ? folder : real) / file).string();
}

// What a MEX function can ask of the interpreter that calls it.
struct Host {
  virtual ~Host() = default;
  virtual std::vector<Array> call(const std::string& name, std::vector<Array> args, int nargout) = 0;
  virtual void eval(const std::string& code) = 0;
  // workspace is "base", "caller" or "global".
  virtual bool getVariable(const std::string& workspace, const std::string& name, Array& v) = 0;
  virtual void setVariable(const std::string& workspace, const std::string& name, const Array& v) = 0;
  virtual void print(const std::string& text) = 0;
};

// Calls mexFunction of the file, which is loaded at its first call.
std::vector<Array> call(const std::string& file, Host& host, const std::vector<Array>& args, int nargout);
bool isLoaded(const std::string& file);
bool isLocked(const std::string& file);
std::vector<std::string> loadedFiles();
// Runs the exit functions and unloads the file; false when it is locked or running.
bool unload(const std::string& file);

}  // namespace mex

namespace internal {
inline std::string& mexFolder() {
  static std::string folder;
  return folder;
}
#ifdef EIGENKLEID_MEX_INCLUDE
// The CMake targets give the folder to each program that uses them.
inline const bool mexFolderIsSet = (mexFolder() = EIGENKLEID_MEX_INCLUDE, true);
#endif
}  // namespace internal

// The folder of mex.h, for all interpreters of a program that is not built with the CMake targets.
inline void setMexFolder(const std::string& folder) { internal::mexFolder() = folder; }

}  // namespace Eigenkleid

#endif
