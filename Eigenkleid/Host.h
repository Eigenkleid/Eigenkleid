// Eigenkleid: the operations of the computer that the library uses: files, folders, the environment and processes.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Host_H
#define Eigenkleid_Host_H

// A build that defines EIGENKLEID_HOST_HEADER has its own Eigenkleid::host in that header, such as fuzz/FuzzHost.h.
#ifdef EIGENKLEID_HOST_HEADER
#include EIGENKLEID_HOST_HEADER
#else

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace Eigenkleid {
namespace host {

namespace fs = std::filesystem;
using std::fopen;
using std::getenv;
using std::ifstream;
using std::ofstream;
#ifndef _WIN32
using ::mkdtemp;
using ::pclose;
using ::popen;
using ::setenv;
using ::unsetenv;
// For a lock; the result is a file descriptor, or -1.
inline int openFolder(const char* name) { return ::open(name, O_RDONLY | O_CLOEXEC); }
#endif
constexpr bool mexFiles = true;      // MEX files can be loaded
constexpr bool audioDevices = true;  // sound devices can be used
constexpr bool network = true;       // requests can be sent

}  // namespace host
}  // namespace Eigenkleid

#endif  // EIGENKLEID_HOST_HEADER
#endif  // Eigenkleid_Host_H
