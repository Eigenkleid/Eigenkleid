// libFuzzer target: parses and evaluates arbitrary input with the interpreter.
// SPDX-License-Identifier: MPL-2.0
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "Fixture.h"
#include "FuzzConfig.h"

EIGENKLEID_EXTERN_INTERPRETER(FuzzConfig)

namespace {

using Interpreter = Eigenkleid::Interpreter<FuzzConfig>;

// Interrupts a program after half a second, as a user does. What does not end then is a fault, which -timeout reports.
class Watch {
 public:
  explicit Watch(Interpreter& in) : m_thread([this, &in] { run(in); }) {}
  ~Watch() {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_done = true;
    }
    m_changed.notify_all();
    m_thread.join();
  }

 private:
  void run(Interpreter& in) {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_changed.wait_for(lock, std::chrono::milliseconds(500), [this] { return m_done; }))
      if (!in.requestInterrupt()) in.interruptCleanups();
  }
  std::mutex m_mutex;
  std::condition_variable m_changed;
  bool m_done = false;
  std::thread m_thread;
};

const Fixture& fixture() {
  static const Fixture f(EIGENKLEID_FUZZ_FIXTURES);
  return f;
}

// Lines of programs that the mutator puts together: those of lines.txt and of the corpus of the tests.
const std::vector<std::string>& lines() {
  static const std::vector<std::string> all = [] {
    namespace fs = std::filesystem;
    const fs::path folder = fs::path(EIGENKLEID_FUZZ_FIXTURES).parent_path();
    std::vector<fs::path> files(20, folder / "lines.txt");  // more often than the others
    for (const auto& e : fs::directory_iterator(folder / ".." / "tests" / "corpus"))
      if (e.path().extension() == ".txt" && e.path().stem() != "parse") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    std::vector<std::string> v;
    for (const fs::path& f : files) {
      std::ifstream in(f);
      for (std::string line; std::getline(in, line);)
        if (!line.empty() && line[0] != '#') v.push_back(line);
    }
    return v;
  }();
  return all;
}

const char* unusual(unsigned k) {
  static const char* const values[] = {
      "NaN",        "Inf",        "-Inf",      "1e99",       "-1",       "0",           "1.5",    "[]",
      "''",         "{}",         "NaT",       "2^53",       "-2^31",    "2^31",        "2^63",   "1i",
      "int8(-128)", "'a'",        "{1}",       "gcp",        "struct()", "@sin",        "true",   "single(3)",
      "\"s\"",      "[1 2; 3 4]", "sparse(1)", "zeros(0,3)", "(1:0)",    "ones(2,3,2)", "Counter"};
  return values[k % (sizeof values / sizeof *values)];
}

// A call of any function of the library. input and keyboard would wait for a user, and the callers of the internal
// functions el_... check their arguments.
std::string anyCall(std::minstd_rand& random) {
  static const std::vector<std::string> names = [] {
    std::vector<std::string> v;
    for (const std::string& n : Interpreter().functionNames())
      if (n != "input" && n != "keyboard" && n.compare(0, 3, "el_") != 0) v.push_back(n);
    return v;
  }();
  std::string s = "[x, y] = " + names[random() % names.size()] + "(";
  for (size_t k = 0, n = random() % 5; k < n; ++k)
    s += std::string(k ? ", " : "") + (random() % 2 ? unusual(unsigned(random())) : "x");
  return "x = [1 2; 3 4]; try, " + s + "); catch, end";
}

std::string quoted(const std::string& s) {
  std::string r = "'";
  for (char c : s) r += c == '\'' ? std::string("''") : c == '\n' ? std::string("' 10 '") : std::string(1, c);
  return "[" + r + "']";
}

// Puts the program into another statement, so that it also runs in blocks, on workers and in cleanup tasks.
std::string wrapped(const std::string& s, unsigned kind) {
  switch (kind % 8) {
    case 0:
      return "try\n" + s + "\ncatch e, end";
    case 1:
      return "for k = 1:3\n" + s + "\nend";
    case 2:
      return "parfor k = 1:3\n" + s + "\nend";
    case 3:
      return "parpool(2);\nspmd\n" + s + "\nend";
    case 4:
      return "f = parfeval(@eval, 0, " + quoted(s) + "); wait(f, 'finished', 0.2);";
    case 5:
      return "f = parfeval(@eval, 0, " + quoted(s) + "); pause(0.01); cancel(f);";
    case 6:
      return "c = onCleanup(@() eval(" + quoted(s) + ")); clear c";
    default:
      return "eval(" + quoted(s) + ", 'x = 1;');";
  }
}

}  // namespace

extern "C" size_t LLVMFuzzerMutate(uint8_t* data, size_t size, size_t max);

extern "C" size_t LLVMFuzzerCustomMutator(uint8_t* data, size_t size, size_t max, unsigned seed) {
  std::minstd_rand random(seed);
  const unsigned kind = random() % 12;
  if (kind < 4) return LLVMFuzzerMutate(data, size, max);
  std::string code(reinterpret_cast<const char*>(data), size);
  if (kind == 4) {
    code = wrapped(code, unsigned(random()));
  } else if (kind == 5) {
    // An unusual value takes the place of a number.
    const char* const digits = "0123456789.";
    std::vector<size_t> starts;
    for (size_t k = 0; k < code.size(); ++k)
      if (std::isdigit(static_cast<unsigned char>(code[k])) &&
          (k == 0 || !(std::isalnum(static_cast<unsigned char>(code[k - 1])) || std::strchr("._", code[k - 1]))))
        starts.push_back(k);
    if (starts.empty()) return LLVMFuzzerMutate(data, size, max);
    const size_t from = starts[random() % starts.size()];
    const size_t to = std::min(code.find_first_not_of(digits, from), code.size());
    code.replace(from, to - from, unusual(unsigned(random())));
  } else {
    // A line goes between two statements, or takes the place of the statements between two ends.
    std::vector<size_t> ends{0, code.size()};
    for (size_t k = 0; k < code.size(); ++k)
      if (code[k] == ';' || code[k] == '\n') ends.push_back(k + 1);
    size_t from = ends[random() % ends.size()], to = kind % 4 < 2 ? from : ends[random() % ends.size()];
    if (from > to) std::swap(from, to);
    code.replace(from, to - from, "\n" + (kind < 10 ? lines()[random() % lines().size()] : anyCall(random)) + "\n");
  }
  if (code.size() > max) return LLVMFuzzerMutate(data, size, max);
  std::copy(code.begin(), code.end(), data);
  return code.size();
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
  setenv("TZ", "UTC0", 1);
  Eigenkleid::setMaxElements(1 << 16);
  Eigenkleid::internal::WorkerPool<FuzzConfig>::cleanupSeconds = 1;  // cleanup tasks of workers
  fixture();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string code(reinterpret_cast<const char*>(data), size);
  {
    fixture().reset();
    Interpreter in;
    in.setOutput([](const std::string&, bool) {});
    if (size % 16) in.setMaxLoopIterations(1000);  // the others end with the interrupt
    in.addPath(fixture().root().string());
    in.setInstallFolder(fixture().root().string());
    const Watch watch(in);
    try {
      in.eval(code);
    } catch (std::exception&) {
    } catch (const Eigenkleid::ExitRequest&) {
    }
  }
  Eigenkleid::syntax::ParseOptions opt;
  opt.lex.commandSyntax = Eigenkleid::syntax::CommandSyntax::Auto;
  try {
    Eigenkleid::syntax::Parser(opt).parseProgram(code);
  } catch (std::exception&) {
  }
  return 0;
}
