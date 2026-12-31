// Parses .m files (or directory trees of them) and reports syntax errors.
// SPDX-License-Identifier: MPL-2.0
#include "EigenKleid/SyntaxParser.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;
using namespace EigenKleid::syntax;

namespace {

void commands(const Block& b, std::map<std::string, int>& out);

void commands(const FunctionDef& f, std::map<std::string, int>& out) {
  commands(f.body, out);
  for (const auto& n : f.nested) commands(*n, out);
}

void commands(const Block& b, std::map<std::string, int>& out) {
  for (const auto& s : b) {
    switch (s->kind) {
      case StmtKind::Command: {
        auto c = static_cast<const CommandStmt*>(s.get());
        std::string key = c->name;
        for (const auto& a : c->args) key += " " + a;
        ++out[key];
        break;
      }
      case StmtKind::If: {
        auto x = static_cast<const IfStmt*>(s.get());
        for (const auto& c : x->clauses) commands(c.second, out);
        commands(x->elseBody, out);
        break;
      }
      case StmtKind::For:
        commands(static_cast<const ForStmt*>(s.get())->body, out);
        break;
      case StmtKind::While:
        commands(static_cast<const WhileStmt*>(s.get())->body, out);
        break;
      case StmtKind::Spmd:
        commands(static_cast<const SpmdStmt*>(s.get())->body, out);
        break;
      case StmtKind::Switch: {
        auto x = static_cast<const SwitchStmt*>(s.get());
        for (const auto& c : x->cases) commands(c.second, out);
        commands(x->otherwise, out);
        break;
      }
      case StmtKind::Try: {
        auto x = static_cast<const TryStmt*>(s.get());
        commands(x->body, out);
        commands(x->catchBody, out);
        break;
      }
      default:
        break;
    }
  }
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// True if a line near the top of the file states a MathWorks copyright.
bool hasMathWorksCopyright(const std::string& text) {
  std::istringstream in(text.substr(0, 8192));
  std::string line;
  while (std::getline(in, line)) {
    std::string l = lower(line);
    if (l.find("mathworks") != std::string::npos &&
        (l.find("copyright") != std::string::npos || l.find("(c)") != std::string::npos))
      return true;
  }
  return false;
}

std::string oneLine(std::string s) {
  std::replace(s.begin(), s.end(), '\n', ' ');
  std::replace(s.begin(), s.end(), '\t', ' ');
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  bool quiet = false, listCommands = false, skipMathWorks = false, trace = false;
  fs::path root;
  std::vector<fs::path> files;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "-q") {
      quiet = true;
    } else if (a == "-c") {
      listCommands = true;
    } else if (a == "--skip-mathworks") {
      skipMathWorks = true;
    } else if (a == "--trace") {
      trace = true;
    } else if (a == "--root" && i + 1 < argc) {
      root = argv[++i];
    } else if (fs::is_directory(a)) {
      for (const auto& e : fs::recursive_directory_iterator(a, fs::directory_options::skip_permission_denied))
        if (e.is_regular_file() && e.path().extension() == ".m") files.push_back(e.path());
    } else if (fs::is_regular_file(a)) {
      files.push_back(a);
    } else {
      std::cerr << "usage: " << argv[0]
                << " [-q] [-c] [--skip-mathworks] [--trace] [--root <dir>] <file or directory>...\n"
                   "Prints FAIL<TAB>path<TAB>line:col<TAB>message and SKIP<TAB>path lines, then a summary.\n";
      return 2;
    }
  }
  std::sort(files.begin(), files.end());
  ParseOptions opt;
  opt.lex.commandSyntax = CommandSyntax::Auto;
  std::map<std::string, int> cmds;
  size_t fails = 0, skipped = 0;
  auto start = std::chrono::steady_clock::now();
  for (const auto& f : files) {
    std::string name = root.empty() ? f.string() : fs::relative(f, root).string();
    std::ifstream in(f, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    if (skipMathWorks && hasMathWorksCopyright(text)) {
      ++skipped;
      if (!quiet) std::cout << "SKIP\t" << name << "\n";
      continue;
    }
    if (trace) std::cerr << "parsing " << name << std::endl;
    std::string error;
    try {
      Program prog = Parser(opt).parseProgram(text);
      if (listCommands) {
        commands(prog.body, cmds);
        for (const auto& fn : prog.functions) commands(*fn, cmds);
        for (const auto& c : prog.classes)
          for (const auto& m : c->methods)
            for (const auto& fn : m.functions) commands(*fn, cmds);
      }
    } catch (EigenKleid::Error& e) {
      error = std::to_string(e.loc().line) + ":" + std::to_string(e.loc().col) + "\t" + oneLine(e.message());
    } catch (std::exception& e) {
      error = "0:0\tinternal error: " + oneLine(e.what());
    }
    if (!error.empty()) {
      ++fails;
      if (!quiet) std::cout << "FAIL\t" << name << "\t" << error << "\n";
    }
  }
  double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  for (const auto& kv : cmds) std::cout << "CMD\t" << kv.second << "\t" << kv.first << "\n";
  std::cout << "# files=" << files.size() << " failed=" << fails << " skipped=" << skipped << " seconds=" << seconds
            << "\n";
  return fails ? 1 : 0;
}
