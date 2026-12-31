// Helpers of the Interp*Test.cpp files.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_tests_InterpTest_H
#define Eigenkleid_tests_InterpTest_H

#include <gtest/gtest.h>

#include "InterpCorpus.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>

using Eigenkleid::Array;
using Eigenkleid::ClassId;
using Interp = Eigenkleid::Interpreter<>;

// A path in the temporary folder that no other test run uses.
inline std::filesystem::path freshPath(const std::string& stem, const std::string& extension = "") {
  return std::filesystem::temp_directory_path() / (stem + "_" + std::to_string(std::random_device{}()) + extension);
}

// Runs code and returns the text form of the expression after the last ';'.
inline std::string run(const std::string& code) { return interp::runLine(code); }

// Runs code in a fresh interpreter and lets errors through.
inline void run_or_throw(const std::string& code) {
  Interp in;
  in.setOutput([](const std::string&, bool) {});
  in.eval(code);
}

struct Quiet {
  Interp in;
  std::string out, err;
  Quiet() {
    in.setOutput([this](const std::string& s, bool e) { (e ? err : out) += s; });
  }
};

// Classes in tests/classes.
struct Classes {
  Quiet q;
  Classes() { q.in.addPath(std::string(EIGENKLEID_CLASS_DIR)); }
  std::string operator()(const std::string& code) {
    try {
      return interp::repr(q.in.eval(code));
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  }
};

// Checks that every line gives logical true.
inline void expectTrue(Classes& c, std::initializer_list<const char*> lines) {
  for (const char* code : lines) EXPECT_EQ(c(code), "logical 1x1 1") << code;
}

#endif  // Eigenkleid_tests_InterpTest_H
