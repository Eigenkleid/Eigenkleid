// EigenKleid: what programs with a prompt share: completion, incomplete input, the prompt text and the history file.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LineEdit_H
#define EigenKleid_LineEdit_H

#include "Interpreter.h"
#include "ThreadSafe.h"
#include <cstdlib>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace EigenKleid {

struct Candidate {
  enum Kind { Variable, Function, Keyword, Field, Property, Method, File, Folder };
  std::string text;
  Kind kind = Function;
  const char* kindName() const {
    static constexpr const char* names[] = {"variable", "function", "keyword", "field",
                                            "property", "method",   "file",    "folder"};
    return names[kind];
  }
};

// The candidates replace the bytes from start to the cursor. They are in alphabetic order, and each one is there once.
struct Completion {
  size_t start = 0;
  std::vector<Candidate> candidates;
  std::string prefix;  // the longest common prefix of the candidates
};

namespace internal {

inline bool isWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
inline bool startsWith(const std::string& s, const std::string& prefix) {
  return s.compare(0, prefix.size(), prefix) == 0;
}

// Where the end of a line is: in a statement, or in a quoted text.
struct LinePlace {
  size_t statement = 0;               // the start of the statement
  size_t quoted = std::string::npos;  // the start of the open text, after its quote
  char quote = 0;
  bool comment = false;

  explicit LinePlace(const std::string& s) {
    int depth = 0;
    for (size_t k = 0; k < s.size(); ++k) {
      const char c = s[k];
      if (quoted != std::string::npos) {
        if (c != quote) continue;
        if (k + 1 < s.size() && s[k + 1] == quote)
          ++k;
        else
          quoted = std::string::npos;
      } else if (c == '"' || (c == '\'' && !transposes(s, k))) {
        quote = c;
        quoted = k + 1;
      } else if (c == '%') {
        comment = true;
        return;
      } else if (c == '(' || c == '[' || c == '{') {
        ++depth;
      } else if (c == ')' || c == ']' || c == '}') {
        --depth;
      } else if ((c == ';' || c == ',') && depth <= 0) {
        statement = k + 1;
      }
    }
  }
  static bool transposes(const std::string& s, size_t k) {
    return k > 0 && (isWordChar(s[k - 1]) || std::strchr(")]}'\".", s[k - 1]));
  }
};

inline void finish(Completion& c) {
  const auto lower = [](const std::string& s) {
    std::string r = s;
    std::transform(r.begin(), r.end(), r.begin(), [](unsigned char x) { return char(std::tolower(x)); });
    return r;
  };
  // The kind that was added first stays.
  std::stable_sort(c.candidates.begin(), c.candidates.end(), [&](const Candidate& a, const Candidate& b) {
    const std::string x = lower(a.text), y = lower(b.text);
    return x != y ? x < y : a.text < b.text;
  });
  c.candidates.erase(std::unique(c.candidates.begin(), c.candidates.end(),
                                 [](const Candidate& a, const Candidate& b) { return a.text == b.text; }),
                     c.candidates.end());
  if (c.candidates.empty()) return;
  c.prefix = c.candidates[0].text;
  for (const Candidate& x : c.candidates) {
    size_t n = 0;
    while (n < c.prefix.size() && n < x.text.size() && c.prefix[n] == x.text[n]) ++n;
    c.prefix.resize(n);
  }
  // Never a part of a UTF-8 character.
  const std::string& first = c.candidates[0].text;
  while (!c.prefix.empty() && c.prefix.size() < first.size() && (first[c.prefix.size()] & 0xC0) == 0x80)
    c.prefix.pop_back();
}

// Files and folders for the path that starts at from. quote is the quote around it, or 0 in command syntax.
template <typename Config>
void completePath(const Interpreter<Config>& in, const std::string& line, size_t from, char quote, bool onlyFolders,
                  Completion& out) {
  namespace fs = std::filesystem;
  std::string given;
  for (size_t k = from; k < line.size(); ++k) {
    given += line[k];
    if (quote && line[k] == quote) ++k;
  }
  const size_t slash = given.rfind('/'), rawSlash = line.rfind('/');
  const std::string name = slash == std::string::npos ? given : given.substr(slash + 1);
  std::string folder = slash == std::string::npos ? "." : given.substr(0, slash + 1);
  if (startsWith(folder, "~/"))
    if (const char* home = std::getenv("HOME")) folder = home + folder.substr(1);
  out.start = slash == std::string::npos ? from : rawSlash + 1;
  const auto list = [&](const std::string& dir, bool folders) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
      const std::string file = it->path().filename().string();
      if (!startsWith(file, name) || (file[0] == '.' && name.empty())) continue;
      if (!quote && file.find_first_of(" \t'\";,%()") != std::string::npos) continue;
      std::error_code unknown;
      const bool isFolder = it->is_directory(unknown);
      if (isFolder ? !folders : onlyFolders) continue;
      std::string text;
      for (const char c : file) text += std::string(quote && c == quote ? 2 : 1, c);
      out.candidates.push_back({isFolder ? text + "/" : text, isFolder ? Candidate::Folder : Candidate::File});
    }
  };
  list(folder, true);
  if (slash == std::string::npos && !name.empty() && !onlyFolders)
    for (const std::string& dir : in.path()) list(dir, false);
}

// The names of what follows the dot after the variable at the start of base: s, s.a or s(2).a. No code runs for it.
template <typename Config>
void completeMembers(Interpreter<Config>& in, const std::string& base, const std::string& word, Completion& out) {
  size_t at = 0;
  const auto name = [&] {
    const size_t from = at;
    while (at < base.size() && isWordChar(base[at])) ++at;
    return base.substr(from, at - from);
  };
  Array v = in.var(name());
  while (true) {
    if (at < base.size() && base[at] == '(') {
      // The elements of an array have the same fields and properties.
      int depth = 0;
      do depth += base[at] == '(' ? 1 : base[at] == ')' ? -1 : 0;
      while (++at < base.size() && depth > 0);
    }
    if (at >= base.size()) break;
    if (base[at++] != '.') return;
    const std::string field = name();
    if (v.is(ClassId::Struct)) {
      const auto& s = v.structData();
      const size_t k = size_t(std::find(s.fields.begin(), s.fields.end(), field) - s.fields.begin());
      if (k == s.fields.size() || v.numel() < 1) return;
      v = Array(s.values[k * size_t(v.numel())]);
    } else {
      Array next;
      if (!v.is(ClassId::Object) || v.numel() != 1 || !v.object()->property(field, next)) return;
      v = next;
    }
  }
  const auto add = [&](const std::vector<std::string>& names, Candidate::Kind kind) {
    for (const std::string& n : names)
      if (startsWith(n, word)) out.candidates.push_back({n, kind});
  };
  if (v.is(ClassId::Struct)) add(v.structData().fields, Candidate::Field);
  if (!v.is(ClassId::Object)) return;
  if (Interpreter<Config>::objectOf(v)) {
    add(in.memberNames(v, false), Candidate::Property);
    std::vector<std::string> methods = in.memberNames(v, true);
    methods.erase(std::remove(methods.begin(), methods.end(), v.className()), methods.end());  // the constructor
    add(methods, Candidate::Method);
  } else if (v.numel() > 0) {
    add(v.template data<ObjectPtr>()[0]->properties(), Candidate::Property);
  }
}

// Names that start with full, up to their next dot. out.start is after the last dot of full.
template <typename Config>
void completeNames(Interpreter<Config>& in, const std::string& full, Completion& out) {
  const size_t dot = full.rfind('.'), from = dot == std::string::npos ? 0 : dot + 1;
  const auto add = [&](const std::string& n, Candidate::Kind kind) {
    // Functions with this start are parts of library functions.
    if (startsWith(n, full) && !startsWith(n, "el_"))
      out.candidates.push_back({n.substr(from, n.find('.', from) - from), kind});
  };
  if (from == 0) {
    for (const std::string& n : in.varNames()) add(n, Candidate::Variable);
    for (const std::string& n : Lib<Config>::keywords()) add(n, Candidate::Keyword);
  }
  for (const std::string& n : in.functionNames()) add(n, Candidate::Function);
}

}  // namespace internal

// What can stand at the cursor, a position in bytes in line. It runs no code of a program, and it is for the thread of
// the interpreter.
template <typename Config>
Completion complete(Interpreter<Config>& in, const std::string& line, size_t cursor) {
  using namespace internal;
  Completion out;
  const std::string before = line.substr(0, cursor);
  const size_t newline = before.rfind('\n'), first = newline == std::string::npos ? 0 : newline + 1;
  const std::string s = before.substr(first);
  const LinePlace place(s);
  if constexpr (Config::files) {
    static const std::set<std::string> folderCommands = {"cd", "chdir", "addpath", "rmpath", "mkdir", "rmdir"},
                                       fileCommands = {"load", "run", "open", "edit", "delete", "ls", "dir", "publish"};
    if (place.quoted != std::string::npos) {
      size_t end = s.find_last_not_of(" \t(", place.quoted - 2);
      if (place.quoted < 2 || end == std::string::npos) end = 0;
      size_t from = end + 1;
      while (from > 0 && isWordChar(s[from - 1])) --from;
      completePath(in, s, place.quoted, place.quote, folderCommands.count(s.substr(from, end + 1 - from)) > 0, out);
    } else if (!place.comment) {
      const size_t from = s.find_first_not_of(" \t", place.statement);
      const size_t end = from == std::string::npos ? from : s.find_first_of(" \t", from);
      if (end != std::string::npos) {
        const std::string command = s.substr(from, end - from);
        const bool folders = folderCommands.count(command) > 0;
        const size_t word = s.find_last_of(" \t") + 1, argument = s.find_first_not_of(" \t", end);
        const bool expression = argument != std::string::npos && (s[argument] == '=' || s[argument] == '(');
        if ((folders || fileCommands.count(command)) && !expression && !in.hasVar(command)) {
          completePath(in, s, word, 0, folders, out);
          out.start += first;
          finish(out);
          return out;
        }
      }
    }
  }
  if (out.candidates.empty()) {
    size_t word = s.size();
    while (word > 0 && isWordChar(s[word - 1])) --word;
    out.start = word;
    if (word > 0 && s[word - 1] == '.') {
      // The names, dots and parentheses before the last dot.
      size_t from = word - 1;
      int depth = 0;
      while (from > 0) {
        const char c = s[from - 1];
        if (c == ')') ++depth;
        if (c == '(' && --depth < 0) break;
        if (depth == 0 && c != '(' && c != '.' && !isWordChar(c)) break;
        --from;
      }
      const std::string base = s.substr(from, word - 1 - from);
      const size_t end = size_t(std::find_if_not(base.begin(), base.end(), &isWordChar) - base.begin());
      if (end > 0 && in.hasVar(base.substr(0, end)))
        completeMembers(in, base, s.substr(word), out);
      else if (end > 0 && std::isalpha(static_cast<unsigned char>(base[0])))
        completeNames(in, s.substr(from), out);
    } else if (word == s.size() || !std::isdigit(static_cast<unsigned char>(s[word]))) {
      completeNames(in, s.substr(word), out);
    }
  }
  out.start += first;
  finish(out);
  return out;
}

// Whether a program that ends here needs more lines.
inline bool isIncomplete(const std::string& code) {
  syntax::ParseOptions options;
  options.lex.commandSyntax = syntax::CommandSyntax::Auto;
  try {
    syntax::Parser(options).parseProgram(code);
  } catch (const SyntaxError& e) {
    return e.message().find("Missing 'end'") == 0 || e.message().find("end of input") != std::string::npos;
  }
  return false;
}

// Whether the locale of the terminal uses UTF-8.
inline bool usesUtf8() {
  for (const char* name : {"LC_ALL", "LC_CTYPE", "LANG"}) {
    const char* v = std::getenv(name);
    if (!v || !*v) continue;
    std::string s = v;
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s.find("utf-8") != std::string::npos || s.find("utf8") != std::string::npos;
  }
  return false;
}
// The prompt: a lambda where the locale uses UTF-8, else a colon.
inline const char* promptText() { return usesUtf8() ? "\xce\xbb" : ":"; }
// The prompt of the lines after the first one.
inline const char* continuationPrompt() { return ".."; }

// The folder with the settings, the history and the preferences: EIGENKLEID_PREFDIR, else .eigenkleid in the home
// folder.
// "" without a home folder.
inline std::string userFolder() {
  if (const auto folder = internal::Environment::get("EIGENKLEID_PREFDIR"))
    if (!folder->empty()) return *folder;
  std::string home = internal::Environment::get("HOME").value_or("");
#ifdef _WIN32
  if (home.empty()) home = internal::Environment::get("USERPROFILE").value_or("");
#endif
  return home.empty() ? home : home + "/.eigenkleid";
}

// The commands of earlier sessions, in a file that several programs can use at the same time. The file has one line for
// each entry, in the format of isocline: \n, \t, \\ and \xHH in place of other characters.
class History {
 public:
  static constexpr size_t defaultLimit = 1000;

  // The file in EIGENKLEID_HISTORY, else history in the folder of the user; "" without a home folder.
  static std::string defaultFile() {
    if (const char* file = std::getenv("EIGENKLEID_HISTORY")) return file;
    const std::string folder = userFolder();
    return folder.empty() ? folder : folder + "/history";
  }

  explicit History(std::string file = defaultFile(), size_t limit = defaultLimit)
      : m_file(std::move(file)), m_limit(std::max<size_t>(limit, 1)) {}
  const std::string& file() const { return m_file; }

  // The entries that this object did not read or write yet, oldest first; the first call gives all of them. When
  // another program made the file shorter, all entries come again.
  std::vector<std::string> read() {
    std::vector<std::string> out;
    if (m_file.empty()) return out;
    File f(m_file, false);
    if (!f.isOpen()) return out;
    const size_t size = f.size();
    if (size < m_seen) m_seen = 0;
    if (size == m_seen) return out;
    const bool all = m_seen == 0;
    std::istringstream lines(f.read(m_seen, size));
    m_seen = size;
    size_t count = 0;
    for (std::string line; std::getline(lines, line); ++count)
      if (!line.empty() && line[0] != '#') out.push_back(decode(line));
    out = latest(std::move(out));
    // The file gets shorter only now and then, because all other programs must read it again.
    if (all && count > 2 * m_limit) {
      std::string text;
      for (const std::string& e : out) text += encode(e) + "\n";
      m_seen = f.replace(text);
    }
    if (!out.empty()) m_last = out.back();
    return out;
  }

  // Adds an entry at the end of the file, except when it is empty or the same as the last one.
  void add(const std::string& entry) {
    if (m_file.empty() || entry.empty() || entry == m_last) return;
    m_last = entry;
    File f(m_file, true);
    if (!f.isOpen()) return;
    const size_t size = f.size();
    const bool open = size > 0 && f.read(size - 1, size) != "\n";
    const size_t end = f.append((open ? "\n" : "") + encode(entry) + "\n");
    if (m_seen == size) m_seen = end;
  }

  // Puts entries before those in the file, which it makes if necessary.
  bool addBefore(const std::vector<std::string>& entries) {
    if (m_file.empty()) return false;
    File f(m_file, true);
    if (!f.isOpen()) return false;
    std::string text;
    for (const std::string& e : latest(entries)) text += encode(e) + "\n";
    text += f.read(0, f.size());
    m_seen = 0;
    return f.replace(text) == text.size();
  }

  static std::string encode(const std::string& entry) {
    static const char digits[] = "0123456789ABCDEF";
    std::string s;
    for (const char c : entry) {
      const auto u = static_cast<unsigned char>(c);
      if (c == '\\')
        s += "\\\\";
      else if (c == '\n')
        s += "\\n";
      else if (c == '\t')
        s += "\\t";
      else if (c != '\r' && (u < ' ' || u > '~' || c == '#'))
        s += {'\\', 'x', digits[u / 16], digits[u % 16]};
      else if (c != '\r')
        s += c;
    }
    return s;
  }
  static std::string decode(const std::string& line) {
    std::string s;
    for (size_t k = 0; k < line.size(); ++k) {
      if (line[k] != '\\' || k + 1 == line.size()) {
        s += line[k];
        continue;
      }
      const char c = line[++k];
      const auto digit = [&](size_t at) {
        return at < line.size() && std::isxdigit(static_cast<unsigned char>(line[at]));
      };
      if (c == 'x' && digit(k + 1) && digit(k + 2)) {
        s += char(std::stoi(line.substr(k + 1, 2), nullptr, 16));
        k += 2;
      } else if (c == 'n' || c == 't' || c == '\\') {
        s += c == 'n' ? '\n' : c == 't' ? '\t' : '\\';
      } else if (c != 'r') {
        s += {'\\', c};
      }
    }
    return s;
  }

 private:
  // The last m_limit entries, each one only at its last place.
  std::vector<std::string> latest(std::vector<std::string> v) const {
    std::unordered_set<std::string> seen;
    std::vector<std::string> out;
    for (size_t k = v.size(); k-- > 0 && out.size() < m_limit;)
      if (!v[k].empty() && seen.insert(v[k]).second) out.push_back(std::move(v[k]));
    std::reverse(out.begin(), out.end());
    return out;
  }

#ifdef _WIN32
  // Without a lock.
  struct File {
    std::string name;
    std::error_code ec;
    File(const std::string& n, bool make) : name(n) {
      if (make) std::ofstream(name, std::ios::app | std::ios::binary);
    }
    bool isOpen() const { return std::filesystem::exists(name); }
    size_t size() { return size_t(std::filesystem::file_size(name, ec)); }
    std::string read(size_t from, size_t to) {
      std::string s(to - from, '\0');
      std::ifstream in(name, std::ios::binary);
      in.seekg(std::streamoff(from));
      in.read(&s[0], std::streamsize(s.size()));
      s.resize(size_t(in.gcount()));
      return s;
    }
    size_t append(const std::string& s) {
      std::ofstream(name, std::ios::app | std::ios::binary) << s;
      return size();
    }
    size_t replace(const std::string& s) {
      std::ofstream(name, std::ios::trunc | std::ios::binary) << s;
      return size();
    }
  };
#else
  // The file with a lock on it, so that a program that makes it shorter loses no entry of another one.
  struct File {
    int fd;
    File(const std::string& name, bool make)
        : fd(::open(name.c_str(), O_RDWR | O_APPEND | O_CLOEXEC | (make ? O_CREAT : 0), 0600)) {
      if (fd >= 0)
        while (::flock(fd, LOCK_EX) != 0 && errno == EINTR) {
        }
    }
    ~File() {
      if (fd >= 0) ::close(fd);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    bool isOpen() const { return fd >= 0; }
    size_t size() const {
      struct stat st;
      return ::fstat(fd, &st) == 0 ? size_t(st.st_size) : 0;
    }
    std::string read(size_t from, size_t to) const {
      std::string s(to - from, '\0');
      size_t done = 0;
      while (done < s.size()) {
        const ssize_t n = ::pread(fd, &s[done], s.size() - done, off_t(from + done));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += size_t(n);
      }
      s.resize(done);
      return s;
    }
    size_t append(const std::string& s) const {
      size_t done = 0;
      while (done < s.size()) {
        const ssize_t n = ::write(fd, s.data() + done, s.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += size_t(n);
      }
      return size();
    }
    size_t replace(const std::string& s) const { return ::ftruncate(fd, 0) == 0 ? append(s) : size(); }
  };
#endif

  std::string m_file, m_last;
  size_t m_limit;
  size_t m_seen = 0;  // the bytes of the file that were read or written here
};

}  // namespace EigenKleid

#endif  // EigenKleid_LineEdit_H
