// eigenkleid: command-line interpreter for Eigenkleid.
// SPDX-License-Identifier: MPL-2.0
#include <algorithm>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <io.h>
#define EIGENKLEID_ISATTY _isatty
#else
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#define EIGENKLEID_ISATTY isatty
#endif
#ifdef EIGENKLEID_ISOCLINE
#include "isocline.h"
#endif

#include "Eigenkleid.h"
#include "Eigenkleid/Version.h"
#include "Eigenkleid/FirstStart.h"
#include "Eigenkleid/LineEdit.h"
#include "Eigenkleid/Settings.h"

using Interp = Eigenkleid::Interpreter<>;

static void usage(const char* argv0) {
  std::cerr << "usage: " << argv0
            << " [options] [script.m ...]\n"
               "  -e, --expr <code>     evaluate code\n"
               "  -f, --lines <file>    evaluate each line of a file as separate input ('-' is stdin)\n"
               "  -p, --parse-only      only check the syntax of the scripts\n"
               "  -l, --limit <n>       maximum number of elements of one array\n"
               "  -P, --path <dir>      add a directory to the function search path\n"
               "  --error-prefix <name> first part of error and warning names (default Eigenkleid)\n"
               "  --release <name>      release that version() and similar functions report (default R2026b)\n"
               "  --set <key=value>     change the settings file, and end; no value gives the usual one back\n"
               "  --no-config           do not use the settings file\n"
               "  --version             show the version of the program, and end\n"
               "  -h, --help            show this help\n"
               "With no code or scripts, start an interactive session.\n";
}

static bool readFile(const std::string& path, std::string& out) {
  std::ifstream in(path == "-" ? "/dev/stdin" : path, std::ios::binary);
  if (!in) {
    std::cerr << "cannot open " << path << "\n";
    return false;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  out = ss.str();
  return true;
}

struct Runner {
  Interp interp;
  Eigenkleid::Settings settings;
  bool ended = false;  // by exit or quit
  int code = 0;

  bool run(const std::string& code, const std::string& where) {
    try {
      interp.eval(code);
      return true;
    } catch (std::exception& e) {
      const std::string text = (where.empty() ? "" : where + ": ") + "error: " + e.what() + "\n";
      std::cerr << text;
      interp.toDiary(text);
      return false;
    } catch (const Eigenkleid::ExitRequest& e) {
      ended = true;
      this->code = e.code();
      return true;
    }
  }
  void configure() {
    settings = Eigenkleid::Settings::read();
    for (const std::string& w : settings.warnings) std::cerr << "warning: " << w << "\n";
    settings.apply(interp);
  }
  // Runs the startup script before the first other code.
  void start() {
    const std::string file = std::exchange(settings.startup, "");
    std::string text;
    if (!file.empty() && readFile(file, text)) run(text, file);
  }
  std::string prompt() const { return shown(settings.prompt, Eigenkleid::promptText()); }
  std::string continuationPrompt() const {
    return shown(settings.continuationPrompt, Eigenkleid::continuationPrompt());
  }
  // The usual prompt when the terminal cannot show the own one.
  static std::string shown(const std::string& own, const char* usual) {
    const bool plain = std::all_of(own.begin(), own.end(), [](char c) { return static_cast<unsigned char>(c) < 128; });
    return own.empty() || !(plain || Eigenkleid::usesUtf8()) ? usual : own;
  }
  void whos() {
    for (const auto& n : interp.varNames()) {
      const Eigenkleid::Array& v = interp.var(n);
      std::string dims;
      for (size_t k = 0; k < v.dims().size(); ++k) dims += (k ? "x" : "") + std::to_string(v.dims()[k]);
      std::cout << "  " << n << "  " << dims << "  " << v.className() << (v.isComplex() ? " (complex)" : "") << "\n";
    }
  }
};

#ifdef EIGENKLEID_ISOCLINE
// isocline asks with these functions for the word at the cursor, and removes what is already after the cursor.
static Eigenkleid::Completion g_completion;
static const char* g_wordStart = nullptr;
static void completer(ic_completion_env_t* cenv, const char* prefix) {
  Runner* r = static_cast<Runner*>(ic_completion_arg(cenv));
  try {
    g_completion = Eigenkleid::complete(r->interp, prefix, std::strlen(prefix));
  } catch (const std::exception&) {
    return;  // a file that changes, or a class with an error in it
  }
  g_wordStart = prefix + g_completion.start;
  const auto add = [](ic_completion_env_t* env, const char*) {
    for (const Eigenkleid::Candidate& x : g_completion.candidates)
      if (!ic_add_completion(env, x.text.c_str())) return;
  };
  ic_complete_word(cenv, prefix, add, [](const char* s, long) { return s >= g_wordStart; });
}
#endif

// Reads one line: with line editing and history on a terminal, else from standard input.
// The text for input has no space after it.
static bool readLine(const char* prompt, std::string& line, bool editing, bool space = true) {
#ifdef EIGENKLEID_ISOCLINE
  if (editing) {
    ic_set_prompt_marker(space ? " " : "", space ? " " : "");
    char* s = ic_readline(prompt);
    if (!s) return false;
    line = s;
    ic_free(s);
    return true;
  }
#else
  (void)editing;
#endif
  std::cout << prompt << (space ? " " : "") << std::flush;
  return bool(std::getline(std::cin, line));
}

// Ctrl-C stops the running program and the sounds. While cleanup tasks run, the first one waits for them and the second
// one stops the task that runs. One more, or one with nothing to stop, ends the session.
static Interp* g_interp = nullptr;
static void onInterrupt(int) {
  if (g_interp->requestInterrupt() || g_interp->interruptCleanups()) return;
  std::signal(SIGINT, SIG_DFL);
  std::raise(SIGINT);
}

#ifndef _WIN32
// Reads single keys from the terminal while it exists.
struct Keys {
  static struct termios saved;
  static void restore() { tcsetattr(0, TCSANOW, &saved); }
  static void onSignal(int s) {
    restore();
    std::signal(s, SIG_DFL);
    std::raise(s);
  }
  void (*before)(int) = SIG_DFL;

  Keys() {
    tcgetattr(0, &saved);
    struct termios t = saved;
    t.c_lflag &= ~tcflag_t(ICANON | ECHO);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    before = std::signal(SIGINT, &onSignal);
    if (before != SIG_DFL) std::signal(SIGINT, before);
    tcsetattr(0, TCSANOW, &t);
  }
  ~Keys() {
    restore();
    std::signal(SIGINT, before);
  }
  Keys(const Keys&) = delete;
  Keys& operator=(const Keys&) = delete;
  bool pressed() {
    struct pollfd p = {0, POLLIN, 0};
    char c[16];  // an arrow key sends several characters
    return poll(&p, 1, 0) > 0 && read(0, c, sizeof c) >= 0;
  }
};
struct termios Keys::saved;

// pause waits for a key only when a person is at the terminal.
static std::function<bool()> openKeys() {
  if (!EIGENKLEID_ISATTY(0) || !EIGENKLEID_ISATTY(1)) return nullptr;
  std::cout << std::flush;
  return [keys = std::make_shared<Keys>()] { return keys->pressed(); };
}
#endif

static void repl(Runner& r) {
  g_interp = &r.interp;
  std::signal(SIGINT, &onInterrupt);
  std::string code, line;
  Eigenkleid::History history(Eigenkleid::History::defaultFile(), r.settings.historySize);
  bool editing = EIGENKLEID_ISATTY(0) && EIGENKLEID_ISATTY(1);
#ifdef EIGENKLEID_ISOCLINE
  if (editing) {
    ic_set_history(nullptr, long(r.settings.historySize));  // the file is that of history
    ic_set_prompt_marker(" ", " ");
    ic_set_default_completer(&completer, &r);
    ic_enable_brace_insertion(false);
  }
#endif
  while (!r.ended) {
#ifdef EIGENKLEID_ISOCLINE
    if (editing)
      for (const std::string& entry : history.read()) ic_history_add(entry.c_str());
#endif
    if (!readLine((code.empty() ? r.prompt() : r.continuationPrompt()).c_str(), line, editing)) break;
    if (editing && line.size() > 1) history.add(line);
    if (code.empty() && line == "whos") {
      r.whos();
      continue;
    }
    r.interp.toDiary((code.empty() ? r.prompt() : r.continuationPrompt()) + " " + line + "\n");
    code += line + "\n";
    if (Eigenkleid::isIncomplete(code)) continue;
    r.run(code, "");
    code.clear();
  }
  std::cout << "\n";
}

static bool parses(const std::string& code, const std::string& where) {
  Eigenkleid::syntax::ParseOptions opt;
  opt.lex.commandSyntax = Eigenkleid::syntax::CommandSyntax::Auto;
  try {
    Eigenkleid::syntax::Parser(opt).parseProgram(code);
    return true;
  } catch (Eigenkleid::Error& e) {
    std::cerr << (where.empty() ? "" : where + ": ") << "error: " << e.what() << "\n";
    return false;
  }
}

// Changes the settings file for "key=value"; several folders for the path have a colon between them.
static int change(const std::string& text) {
  const size_t at = text.find('=');
  std::vector<std::string> values;
  if (at != std::string::npos && text.compare(0, at, "path") == 0) {
    std::istringstream folders(text.substr(at + 1));
    for (std::string f; std::getline(folders, f, ':');) values.push_back(Eigenkleid::Settings::unquoted(f));
  } else if (at != std::string::npos) {
    values.push_back(Eigenkleid::Settings::unquoted(text.substr(at + 1)));
  }
  values.erase(std::remove(values.begin(), values.end(), ""), values.end());
  const std::string error =
      at == std::string::npos ? "--set needs key=value" : Eigenkleid::Settings::set(text.substr(0, at), values);
  if (error.empty()) return 0;
  std::cerr << "error: " << error << "\n";
  return 2;
}

static int runProgram(int argc, char** argv) {
  Runner r;
  bool parseOnly = false, didWork = false, ok = true;
  const auto start = [&] {
    if (!parseOnly) r.start();
  };
#ifndef _WIN32
  r.interp.setKeyWait(&openKeys);
#endif
  r.interp.setLineReader([](const std::string& prompt, std::string& line) {
    return readLine(prompt.c_str(), line, EIGENKLEID_ISATTY(0) && EIGENKLEID_ISATTY(1), false);
  });
  std::error_code noFolder;
  r.interp.setFolder(std::filesystem::current_path(noFolder).string());
  // The options come after the file, so that they go first.
  for (const std::string& w : Eigenkleid::Settings::oldVariables()) std::cerr << "warning: " << w << "\n";
  const bool config = std::none_of(argv + 1, argv + argc, [](const char* a) { return !std::strcmp(a, "--no-config"); });
  if (config) r.configure();
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto value = [&]() -> std::string {
      if (i + 1 >= argc) {
        usage(argv[0]);
        std::exit(2);
      }
      return argv[++i];
    };
    if (a == "-h" || a == "--help") {
      usage(argv[0]);
      return 0;
    } else if (a == "--version") {
      std::cout << "eigenkleid " EIGENKLEID_VERSION "\n";
      return 0;
    } else if (a == "--set") {
      return change(value());
    } else if (a == "--no-config") {
      // it was used before
    } else if (a == "-p" || a == "--parse-only") {
      parseOnly = true;
    } else if (a == "-l" || a == "--limit") {
      const std::string text = value();
      char* end = nullptr;
      const double n = std::strtod(text.c_str(), &end);
      if (end == text.c_str() || *end || !(n >= 1 && n <= 9e15) || n != std::floor(n)) {
        std::cerr << "error: " << a << " needs a positive whole number, not '" << text << "'\n";
        return 2;
      }
      Eigenkleid::setMaxElements(n);
    } else if (a == "--error-prefix") {
      try {
        Eigenkleid::setErrorPrefix(value());
      } catch (const std::invalid_argument& e) {
        std::cerr << "error: " << a << ": " << e.what() << "\n";
        return 2;
      }
    } else if (a == "--release") {
      try {
        Eigenkleid::setRelease(value());
      } catch (const std::invalid_argument& e) {
        std::cerr << "error: " << a << ": " << e.what() << "\n";
        return 2;
      }
    } else if (a == "-P" || a == "--path") {
      r.interp.addStartPath(value());
    } else if (a == "-e" || a == "--expr") {
      std::string code = value();
      start();
      ok = r.ended || ((parseOnly ? parses(code, "") : r.run(code, "")) && ok);
      didWork = true;
    } else if (a == "-f" || a == "--lines") {
      std::string text;
      if (!readFile(value(), text)) return 2;
      start();
      std::istringstream lines(text);
      std::string line;
      while (!r.ended && std::getline(lines, line)) {
        std::cout << r.prompt() << " " << line << "\n";
        ok = r.run(line, "") && ok;
      }
      didWork = true;
    } else if (!a.empty() && a[0] == '-') {
      usage(argv[0]);
      return 2;
    } else {
      std::string text;
      if (!readFile(a, text)) return 2;
      start();
      ok = r.ended || ((parseOnly ? parses(text, a) : r.run(text, a)) && ok);
      didWork = true;
    }
    if (r.ended) return r.code;
  }
  const std::string waiting = config && didWork ? Eigenkleid::FirstStart::waiting() : "";
  if (!waiting.empty())
    std::cerr << "note: the settings in " << waiting << " are not used; start " << argv[0]
              << " in a terminal without a script to move them\n";
  if (!didWork) {
    if (config && EIGENKLEID_ISATTY(0) && EIGENKLEID_ISATTY(1)) {
      Eigenkleid::FirstStart first = Eigenkleid::FirstStart::look();
      if (first.needed()) {
        const bool fresh = first.makesConfig || !first.oldFolder.empty();
        if (!first.ask(std::cin, std::cout)) return 0;
        if (fresh) r.configure();
      }
      const std::string unused = Eigenkleid::FirstStart::unused();
      if (!unused.empty())
        std::cerr << "note: " << Eigenkleid::userFolder() << " is used; the older folder " << unused << " is not\n";
    }
    start();
    repl(r);
  }
  return r.ended ? r.code : ok ? 0 : 1;
}

int main(int argc, char** argv) {
  const int code = runProgram(argc, argv);
  // A thread that still runs must not see the end of the static objects.
  if (Eigenkleid::Interpreter<>::lostWorkers()) {
    std::fflush(nullptr);
    std::_Exit(code);
  }
  return code;
}
