// Runs the interpreter corpus files (tests/corpus/<name>.txt) and compares results with goldens from GNU Octave.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_tests_InterpCorpus_H
#define EigenKleid_tests_InterpCorpus_H

#include "EigenKleid.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace interp {

using EigenKleid::Array;
using EigenKleid::ClassId;

inline std::string dimText(const EigenKleid::Dims& d) {
  std::string s;
  for (size_t k = 0; k < d.size(); ++k) s += (k ? "x" : "") + std::to_string(d[k]);
  return s;
}

inline std::string number(double x) {
  if (std::isnan(x)) return "NaN";
  if (std::isinf(x)) return x > 0 ? "Inf" : "-Inf";
  char buf[64];
  std::snprintf(buf, sizeof buf, "%.17g", x);
  return buf;
}

// Text form of a value, as tests/octave/interp_golden.m writes it.
inline std::string repr(const Array& v) {
  if (v.is(ClassId::Cell)) {
    std::string s = "cell " + dimText(v.dims()) + " {";
    const auto& d = v.data<Array>();
    for (size_t k = 0; k < d.size(); ++k) s += (k ? " ; " : "") + repr(d[k]);
    return s + "}";
  }
  if (v.is(ClassId::Struct)) {
    const EigenKleid::StructData& d = v.structData();
    std::string fields, parts;
    for (size_t f = 0; f < d.fields.size(); ++f) fields += (f ? "," : "") + d.fields[f];
    for (size_t k = 0; k < d.values.size(); ++k) parts += (k ? " ; " : "") + repr(d.values[k]);
    return "struct " + dimText(v.dims()) + " " + fields + " {" + parts + "}";
  }
  if (v.is(ClassId::FunctionHandle)) return "function_handle";
  if (v.is(ClassId::String)) return "string " + dimText(v.dims());
  std::string s =
      std::string(v.isSparse() ? "sparse " : "") + v.className() + (v.isComplex() ? "c" : "") + " " + dimText(v.dims());
  if (v.isComplex()) {
    for (const auto& z : v.convertedTo<std::complex<double>>()) s += " " + number(z.real()) + "," + number(z.imag());
  } else if (v.is(ClassId::Int64)) {
    for (int64_t x : v.data<int64_t>()) s += " " + std::to_string(x);
  } else if (v.is(ClassId::UInt64)) {
    for (uint64_t x : v.data<uint64_t>()) s += " " + std::to_string(x);
  } else {
    for (double x : v.convertedTo<double>()) s += " " + number(x);
  }
  return s;
}

// Splits a corpus line at the last ';' outside brackets and quotes.
inline void splitLine(const std::string& line, std::string& pre, std::string& tail) {
  int depth = 0;
  bool inq = false;
  size_t last = std::string::npos;
  char prev = ' ';
  for (size_t k = 0; k < line.size(); ++k) {
    char c = line[k];
    if (inq) {
      if (c == '\'') {
        if (k + 1 < line.size() && line[k + 1] == '\'')
          ++k;
        else
          inq = false;
      }
    } else if (c == '\'') {
      if (!(std::isalnum(static_cast<unsigned char>(prev)) || std::string("_)]}'.").find(prev) != std::string::npos))
        inq = true;
    } else if (c == '(' || c == '[' || c == '{') {
      ++depth;
    } else if (c == ')' || c == ']' || c == '}') {
      --depth;
    } else if (c == ';' && depth == 0) {
      last = k;
    }
    if (c != ' ') prev = c;
  }
  auto trim = [](std::string s) {
    size_t b = s.find_first_not_of(' ');
    if (b == std::string::npos) return std::string();
    return s.substr(b, s.find_last_not_of(' ') - b + 1);
  };
  pre = last == std::string::npos ? std::string() : trim(line.substr(0, last));
  tail = trim(last == std::string::npos ? line : line.substr(last + 1));
}

// The kinds of errors that the goldens tell apart: a program with a missing function, a syntax error or too many
// outputs does not reach the error that a case is about. No golden has the kind "internal".
inline std::string errorKind(const std::exception& e) {
  if (dynamic_cast<const EigenKleid::SyntaxError*>(&e)) return "error parse";
  const auto* error = dynamic_cast<const EigenKleid::Error*>(&e);
  if (!error || error->identifier().rfind("EigenKleid:internal:", 0) == 0) return "error internal";
  const std::string& id = error->identifier();
  if (id == "EigenKleid:UndefinedFunction") return "error undefined";
  if (id == "EigenKleid:TooManyOutputs" || id == "EigenKleid:maxlhs" || id == "EigenKleid:needMoreRhsOutputs")
    return "error outputs";
  return "error";
}

// The result as a golden has it; the message of an error goes to `message`.
inline std::string runLine(const std::string& line, std::string* message = nullptr) {
  std::string pre, tail;
  splitLine(line, pre, tail);
  EigenKleid::Interpreter<> in;
  in.setOutput([](const std::string&, bool) {});
  in.setMaxLoopIterations(1000000);
  try {
    if (!pre.empty()) in.eval(pre + ";");
    auto out = in.evalString(tail, 1);
    if (out.empty()) return "no value";
    return repr(out[0]);
  } catch (const std::exception& e) {
    if (message) *message = e.what();
    return errorKind(e);
  }
}

// With signedZero, 0 and -0 are different.
inline bool closeNumbers(const std::string& a, const std::string& b, bool signedZero) {
  if (a == b) return true;
  // The last value of a cell or struct has the closing braces.
  if (!a.empty() && !b.empty() && a.back() == '}' && b.back() == '}')
    return closeNumbers(a.substr(0, a.size() - 1), b.substr(0, b.size() - 1), signedZero);
  size_t ca = a.find(','), cb = b.find(',');
  if (ca != std::string::npos || cb != std::string::npos) {
    if (ca == std::string::npos || cb == std::string::npos) return false;
    return closeNumbers(a.substr(0, ca), b.substr(0, cb), signedZero) &&
           closeNumbers(a.substr(ca + 1), b.substr(cb + 1), signedZero);
  }
  char *ea = nullptr, *eb = nullptr;
  double x = std::strtod(a.c_str(), &ea), y = std::strtod(b.c_str(), &eb);
  if (*ea || *eb || ea == a.c_str() || eb == b.c_str()) return false;
  if (std::isnan(x) && std::isnan(y)) return true;
  if (signedZero && x == 0 && y == 0) return std::signbit(x) == std::signbit(y);
  return std::abs(x - y) <= 1e-12 * std::max(1.0, std::max(std::abs(x), std::abs(y)));
}

inline bool same(const std::string& got, const std::string& want, bool signedZero = false) {
  std::istringstream g(got), w(want);
  std::string a, b;
  bool exact = false;  // in the values of a 64-bit integer class
  while (true) {
    bool ga = bool(g >> a), wb = bool(w >> b);
    if (!ga || !wb) return ga == wb;
    const std::string name = b.substr(b.find_first_not_of('{') == std::string::npos ? 0 : b.find_first_not_of('{'));
    if (std::isalpha(static_cast<unsigned char>(name[0]))) exact = name == "int64" || name == "uint64";
    if (exact ? a != b : !closeNumbers(a, b, signedZero)) return false;
  }
}

struct Case {
  std::string file;  // the name without .txt
  int line;
  std::string code, want;
};

// The cases of a corpus file; each code line needs a golden.
inline std::vector<Case> load(const std::string& corpus, const std::string& golden) {
  std::ifstream in(corpus), gin(golden);
  if (!in) throw std::runtime_error("cannot open " + corpus);
  if (!gin) throw std::runtime_error("cannot open " + golden + "; make it with the target octave-goldens");
  std::map<int, std::string> wants;
  for (std::string g; std::getline(gin, g);) {
    if (g.empty()) continue;
    size_t sp = g.find(' ');
    wants[std::stoi(g.substr(1, sp - 1))] = g.substr(sp + 1);
  }
  std::string name = std::filesystem::path(corpus).stem().string();
  for (char& c : name)
    if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
  std::vector<Case> out;
  int n = 0;
  for (std::string line; std::getline(in, line);) {
    ++n;
    if (line.empty() || line[0] == '#') continue;
    auto want = wants.find(n);
    // An empty result fails the test of the line.
    out.push_back({name, n, line, want == wants.end() ? "" : want->second});
    if (want != wants.end()) wants.erase(want);
  }
  for (const auto& w : wants) out.push_back({name, w.first, "", w.second});
  return out;
}

}  // namespace interp

#endif
