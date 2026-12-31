// Makes the folder with the only files that a program in the fuzz build can read.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_FuzzFixture_H
#define Eigenkleid_FuzzFixture_H

#include "FuzzHost.h"

#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <random>

class Fixture {
 public:
  // Copies the files of the folder `from` to a new temporary folder. tests/external/clean.py removes that of a stopped
  // run.
  explicit Fixture(const std::filesystem::path& from) {
    namespace fs = std::filesystem;
    const fs::path temporary = fs::canonical(fs::temp_directory_path());
    do {
      m_root =
          temporary / ("eigenkleid-fuzz-" + std::to_string(getpid()) + "-" + std::to_string(std::random_device{}()));
    } while (!fs::create_directory(m_root));
    fs::copy(from, m_root, fs::copy_options::recursive);
    fs::create_directory(m_root / "tmp");
    fs::create_directory(m_root / "links");
    fs::create_symlink(temporary, m_root / "links" / "outside");
    fs::create_symlink(m_root / "text.txt", m_root / "links" / "text.txt");
    const auto time = fs::last_write_time(from) - std::chrono::hours(1);
    for (const auto& e : fs::recursive_directory_iterator(m_root))
      if (!e.is_symlink()) fs::last_write_time(e.path(), time);

    Eigenkleid::host::Sandbox& s = Eigenkleid::host::sandbox();
    s.root = s.folder = m_root;
    s.environment = {{"HOME", m_root.string()},
                     {"EIGENKLEID_PREFDIR", (m_root / "preferences").string()},
                     {"EIGENKLEID_WORKERS", "2"},
                     {"TZDIR", (m_root / "zoneinfo").string()}};
  }
  ~Fixture() {
    std::error_code ec;
    std::filesystem::remove_all(m_root, ec);
  }
  Fixture(const Fixture&) = delete;
  Fixture& operator=(const Fixture&) = delete;

  const std::filesystem::path& root() const { return m_root; }
  // The current folder of the programs is the root again.
  void reset() const {
    Eigenkleid::host::Sandbox& s = Eigenkleid::host::sandbox();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.folder = m_root;
  }

 private:
  std::filesystem::path m_root;
};

#endif  // Eigenkleid_FuzzFixture_H
