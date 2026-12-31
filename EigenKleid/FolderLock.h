// EigenKleid: a lock for the files of a folder, for threads and programs.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_FolderLock_H
#define EigenKleid_FolderLock_H

#include <cerrno>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <thread>

#include "Host.h"
#ifndef _WIN32
#include <sys/file.h>
#include <unistd.h>
#endif

namespace EigenKleid {
namespace internal {

// Threads and programs that replace a file in a folder wait for each other here. The lock is at the folder, because
// the file itself is replaced. A thread that has the lock can take it again. Without support for the lock in the file
// system, and on Windows, only the threads of this program wait.
class FolderLock {
 public:
  explicit FolderLock(const std::filesystem::path& folder) : FolderLock(folder, [] {}) {}
  // Calls check() while it waits; an exception of check() ends the wait.
  template <typename Check>
  FolderLock(const std::filesystem::path& folder, Check&& check) {
    if (depth() > 0) {
      ++depth();
      return;
    }
    std::unique_lock<std::mutex> threads(mutex(), std::defer_lock);
    while (!threads.try_lock()) pause(check);
#ifndef _WIN32
    struct File {
      int fd;
      ~File() {
        if (fd >= 0) ::close(fd);
      }
    } file{host::openFolder(folder.empty() ? "." : folder.c_str())};
    while (file.fd >= 0 && ::flock(file.fd, LOCK_EX | LOCK_NB) != 0 && (errno == EWOULDBLOCK || errno == EINTR))
      pause(check);
    m_fd = file.fd;
    file.fd = -1;
#else
    (void)folder;
#endif
    threads.release();
    ++depth();
  }
  ~FolderLock() {
    if (--depth() > 0) return;
#ifndef _WIN32
    if (m_fd >= 0) ::close(m_fd);
#endif
    mutex().unlock();
  }
  FolderLock(const FolderLock&) = delete;
  FolderLock& operator=(const FolderLock&) = delete;

 private:
  int m_fd = -1;

  static std::mutex& mutex() {
    static std::mutex m;
    return m;
  }
  static int& depth() {
    static thread_local int n = 0;
    return n;
  }
  template <typename Check>
  static void pause(Check& check) {
    check();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_FolderLock_H
