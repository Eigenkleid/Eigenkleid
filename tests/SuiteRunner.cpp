// Runs extracted test cases (tests/external/run_suites.py) through Eigenkleid in MATLAB mode.
// SPDX-License-Identifier: MPL-2.0
//
// Input records: "@@case <id> <ok|error>", code lines, "@@end". Output: "PASS <id> [<raised error>]" or
// "FAIL <id> <message>".
#include "Eigenkleid.h"

#include <csignal>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

using In = Eigenkleid::Interpreter<>;
using Eigenkleid::Array;
using Eigenkleid::ClassId;
using Lib = Eigenkleid::internal::Lib<Eigenkleid::DefaultConfig>;

struct TestCase {
  std::string id, expect, code;
};

const char* g_current = "";

void onAlarm(int) {
  const char prefix[] = "TIMEOUT ";
  ssize_t r = write(STDOUT_FILENO, prefix, sizeof(prefix) - 1);
  r = write(STDOUT_FILENO, g_current, std::strlen(g_current));
  r = write(STDOUT_FILENO, "\n", 1);
  (void)r;
  _exit(3);
}

// Octave's assert(observed, expected, tol): same size, values within tol (negative tol is relative). Without a
// tolerance the classes must be the same as well.
bool close(const Array& a, const Array& b, double tol) {
  if (tol != 0 && a.is(ClassId::Cell) && b.is(ClassId::Cell)) {  // the tolerance holds for the elements
    if (a.dims() != b.dims()) return false;
    for (Eigen::Index k = 0; k < a.numel(); ++k)
      if (!close(a.data<Array>()[size_t(k)], b.data<Array>()[size_t(k)], tol)) return false;
    return true;
  }
  if (!Eigenkleid::isArithmeticClass(a.classId()) || !Eigenkleid::isArithmeticClass(b.classId()) || tol == 0)
    return Lib::equalValues(a, b, true);
  if (a.dims() != b.dims()) return false;
  auto x = a.convertedTo<std::complex<double>>(), y = b.convertedTo<std::complex<double>>();
  for (size_t k = 0; k < x.size(); ++k) {
    if (x[k] == y[k]) continue;
    bool nx = std::isnan(x[k].real()) || std::isnan(x[k].imag()),
         ny = std::isnan(y[k].real()) || std::isnan(y[k].imag());
    if (nx && ny) continue;
    double err = std::abs(x[k] - y[k]);
    if (tol > 0 && err <= tol) continue;
    if (tol < 0 && err <= -tol * (y[k] == 0.0 ? 1 : std::abs(y[k]))) continue;  // absolute at 0
    return false;
  }
  return true;
}

void addHelpers(In& in, bool octaveAssert) {
  if (!octaveAssert) return;
  in.addFunction("assert", [](In&, In::Values& a, int) -> In::Values {
    if (a.empty()) throw Eigenkleid::Error("assert: not enough input arguments");
    bool conditionForm =
        a.size() == 1 || (a[1].is(ClassId::Char) && !a[0].is(ClassId::Char) && !a[0].is(ClassId::Cell));
    if (conditionForm) {
      const Array& c = a[0];
      if (!Eigenkleid::isArithmeticClass(c.classId()))
        throw Eigenkleid::Error("assert: condition must be numeric or logical");
      for (const auto& v : c.convertedTo<std::complex<double>>())
        if (v == 0.0) throw Eigenkleid::Error("assert: condition is false");
      return {};
    }
    double tol = a.size() >= 3 ? a[2].elementAs<double>(0) : 0;
    if (!close(a[0], a[1], tol)) throw Eigenkleid::Error("assert: observed and expected differ");
    return {};
  });
}

std::vector<TestCase> readCases(std::istream& in) {
  std::vector<TestCase> cases;
  std::string line;
  TestCase* cur = nullptr;
  while (std::getline(in, line)) {
    if (line.rfind("@@case ", 0) == 0) {
      cases.push_back({});
      cur = &cases.back();
      size_t sp = line.rfind(' ');
      cur->id = line.substr(7, sp - 7);
      cur->expect = line.substr(sp + 1);
    } else if (line == "@@end") {
      cur = nullptr;
    } else if (cur) {
      cur->code += line + "\n";
    }
  }
  return cases;
}

std::string oneLine(std::string s) {
  for (char& c : s)
    if (c == '\n' || c == '\t') c = ' ';
  return s.substr(0, 200);
}

}  // namespace

int main(int argc, char** argv) {
  Eigenkleid::setMaxElements(1 << 27);      // the tests of mean have 80 million elements
  setenv("EIGENKLEID_AUDIO", "none", 1);    // a test must not make a sound
  setenv("EIGENKLEID_NETWORK", "none", 1);  // and must not reach the internet
  std::string file;
  size_t from = 0;
  unsigned timeout = 10;
  bool octaveAssert = false;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--from" && i + 1 < argc)
      from = std::strtoul(argv[++i], nullptr, 10);
    else if (a == "--timeout" && i + 1 < argc)
      timeout = unsigned(std::strtoul(argv[++i], nullptr, 10));
    else if (a == "--error-prefix" && i + 1 < argc)
      Eigenkleid::setErrorPrefix(argv[++i]);
    else if (a == "--octave-assert")
      octaveAssert = true;
    else if (file.empty())
      file = a;
    else {
      std::cerr << "usage: " << argv[0]
                << " [--from N] [--timeout S] [--octave-assert] [--error-prefix NAME] <cases file>\n";
      return 2;
    }
  }
  std::ifstream in(file);
  if (!in) {
    std::cerr << "cannot open " << file << "\n";
    return 2;
  }
  std::vector<TestCase> cases = readCases(in);
  std::signal(SIGALRM, onAlarm);
  for (size_t i = from; i < cases.size(); ++i) {
    const TestCase& c = cases[i];
    g_current = c.id.c_str();
    std::cout << "BEGIN " << i << " " << c.id << std::endl;
    alarm(timeout);
    std::string error;
    try {
      In in;
      in.setOutput([](const std::string&, bool) {});
      in.setMaxLoopIterations(10000000);
      addHelpers(in, octaveAssert);
      in.eval(c.code);
    } catch (Eigenkleid::Error& e) {
      error = e.what();
      if (error.empty()) error = "error";
    } catch (std::exception& e) {
      error = std::string("internal: ") + e.what();
    } catch (const Eigenkleid::ExitRequest& e) {
      error = "the case ends the program with code " + std::to_string(e.code());
    }
    alarm(0);
    bool pass = c.expect == "error" ? !error.empty() : error.empty();
    if (pass)
      std::cout << "PASS " << c.id << " " << oneLine(error) << "\n";
    else
      std::cout << "FAIL " << c.id << " " << (error.empty() ? "expected an error" : oneLine(error)) << "\n";
  }
  return 0;
}
