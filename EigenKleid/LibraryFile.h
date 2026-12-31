// EigenKleid: files, folders, the function search path and information about running functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryFile_H
#define EigenKleid_LibraryFile_H

#include "FolderLock.h"
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <random>
#include <set>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace EigenKleid {
namespace internal {

inline bool hostIsBigEndian() {
  const uint16_t one = 1;
  unsigned char first;
  std::memcpy(&first, &one, 1);
  return first == 0;
}

// Whether the byte order with this name is big-endian.
inline bool isBigEndian(std::string arch, const std::string& fn) {
  for (char& c : arch) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (arch == "native" || arch == "n") return hostIsBigEndian();
  if (arch == "ieee-be" || arch == "b" || arch == "ieee-be.l64" || arch == "s") return true;
  if (arch == "ieee-le" || arch == "l" || arch == "ieee-le.l64" || arch == "a") return false;
  raise(fn + ": invalid byte order '" + arch + "'", "EigenKleid:" + fn + ":badByteOrder");
}

// Reverses the bytes of each element.
inline void swapBytes(std::string& s, size_t bytes) {
  for (size_t k = 0; k + bytes <= s.size(); k += bytes)
    std::reverse(s.begin() + std::ptrdiff_t(k), s.begin() + std::ptrdiff_t(k + bytes));
}

// The precision of fread and fwrite: 'source', '*source', 'source=>result', each also as 'N*source'.
struct Precision {
  ClassId source = ClassId::UInt8, result = ClassId::Double;
  size_t block = 1;

  Precision(const std::string& spec, const std::string& fn) {
    std::string s;
    for (char c : spec)
      if (c != ' ') s += char(std::tolower(static_cast<unsigned char>(c)));
    const auto fail = [&] { raise(fn + ": invalid precision '" + spec + "'", "EigenKleid:" + fn + ":badPrecision"); };
    const auto read = [&](const std::string& name) {
      const auto it = names().find(name);
      if (it == names().end()) fail();
      return it->second;
    };
    const size_t digits = std::min(s.find_first_not_of("0123456789"), s.size());
    if (digits > 0) {
      if (digits > 9 || digits == s.size() || s[digits] != '*') fail();
      block = size_t(std::stoul(s.substr(0, digits)));
      if (block == 0) fail();
      s.erase(0, digits + 1);
    }
    const size_t arrow = s.find("=>");
    const bool keep = !s.empty() && s[0] == '*';
    if (fn == "fwrite" && (keep || arrow != std::string::npos)) fail();
    source = read(s.substr(keep ? 1 : 0, arrow == std::string::npos ? arrow : arrow - (keep ? 1 : 0)));
    if (arrow != std::string::npos)
      result = s.substr(arrow + 2) == "logical" ? ClassId::Logical : read(s.substr(arrow + 2));
    else if (keep)
      result = source;
  }

  // The class of the elements in memory; characters are bytes.
  ClassId stored() const { return source == ClassId::Char ? ClassId::UInt8 : source; }
  // Calls g(T()) with the type of the elements in the file.
  template <typename G>
  void visit(G g) const {
    switch (stored()) {
      case ClassId::Int8:
        return g(int8_t());
      case ClassId::Int16:
        return g(int16_t());
      case ClassId::UInt16:
        return g(uint16_t());
      case ClassId::Int32:
        return g(int32_t());
      case ClassId::UInt32:
        return g(uint32_t());
      case ClassId::Int64:
        return g(int64_t());
      case ClassId::UInt64:
        return g(uint64_t());
      case ClassId::Single:
        return g(float());
      case ClassId::Double:
        return g(double());
      default:
        return g(uint8_t());
    }
  }
  size_t bytes() const {
    size_t n = 1;
    visit([&](auto tag) { n = sizeof(tag); });
    return n;
  }

 private:
  // As in GNU Octave, long has 32 bits.
  static const std::map<std::string, ClassId>& names() {
    static const std::map<std::string, ClassId> m = {
        {"uint8", ClassId::UInt8},        {"uchar", ClassId::UInt8},     {"unsignedchar", ClassId::UInt8},
        {"int8", ClassId::Int8},          {"integer*1", ClassId::Int8},  {"schar", ClassId::Int8},
        {"signedchar", ClassId::Int8},    {"char", ClassId::Char},       {"char*1", ClassId::Char},
        {"int16", ClassId::Int16},        {"integer*2", ClassId::Int16}, {"short", ClassId::Int16},
        {"uint16", ClassId::UInt16},      {"ushort", ClassId::UInt16},   {"unsignedshort", ClassId::UInt16},
        {"int32", ClassId::Int32},        {"integer*4", ClassId::Int32}, {"int", ClassId::Int32},
        {"long", ClassId::Int32},         {"uint32", ClassId::UInt32},   {"uint", ClassId::UInt32},
        {"unsignedint", ClassId::UInt32}, {"ulong", ClassId::UInt32},    {"unsignedlong", ClassId::UInt32},
        {"int64", ClassId::Int64},        {"integer*8", ClassId::Int64}, {"uint64", ClassId::UInt64},
        {"single", ClassId::Single},      {"float", ClassId::Single},    {"float32", ClassId::Single},
        {"real*4", ClassId::Single},      {"double", ClassId::Double},   {"float64", ClassId::Double},
        {"real*8", ClassId::Double}};
    return m;
  }
};

template <typename Config>
void Lib<Config>::registerFile(In& in) {
  namespace fs = files::fs;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };
  // Days since year 0 in local time.
  static const auto localDays = [](std::time_t s, double part) {
    std::tm local = localTime(s), utc = universalTime(s);
    utc.tm_isdst = local.tm_isdst;
    return 719529 + (double(s) + part + std::difftime(fromLocalTime(local), fromLocalTime(utc))) / 86400;
  };
  static const auto stream = [](In& in, const Array& a) -> std::FILE* {
    auto it = in.files().open.find(toInt(a, "File identifier"));
    if (it == in.files().open.end())
      raise("Invalid file identifier. Use fopen to generate a valid file identifier", "EigenKleid:FileIO:InvalidFid");
    return it->second.f;
  };
  // The arguments skip and arch of fread and fwrite; skip can be left out.
  struct BinaryLayout {
    size_t skip = 0;
    bool swap = false;
    BinaryLayout(In& in, const Values& a, const std::string& fn) {
      stream(in, a[0]);
      bool big = in.files().open.find(toInt(a[0]))->second.bigEndian;
      size_t k = 3;
      if (a.size() > k && !isText(a[k])) {
        const double s = num(a[k++], "Skip");
        if (!(s >= 0 && s < 1e15)) raise(fn + ": the skip must be >= 0", "EigenKleid:" + fn + ":badSkip");
        skip = size_t(s);
      }
      if (a.size() > k) big = isBigEndian(text(a[k++], "Byte order"), fn);
      if (a.size() > k) raise("Too many input arguments", "EigenKleid:maxrhs");
      swap = big != hostIsBigEndian();
    }
  };
  static const auto status = [](bool ok, const std::string& what, int nargout,
                                const std::string& id = "EigenKleid:FileIO:failed") -> Values {
    if (nargout == 0) {
      if (!ok) raise(what, id);
      return {};
    }
    return {boolean(ok), Array::chars(ok ? "" : what), Array::chars(ok ? "" : id)};
  };
  // The result for a change in the virtual toolbox folder.
  static const auto fixed = [](const std::string& fn, const fs::path& p, int nargout) {
    return status(false, fn + ": " + p.string() + " cannot be changed: this toolbox folder is a part of the program",
                  nargout, "EigenKleid:toolbox:readOnly");
  };

  // ---- files ----
  def("fopen", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 4);
    if (!isText(a[0])) {
      auto it = in.files().open.find(toInt(a[0]));
      const double id = num(a[0]);
      if (it == in.files().open.end() && (id == 0 || id == 1 || id == 2))
        return {Array::chars(id == 0   ? "stdin"
                             : id == 1 ? "stdout"
                                       : "stderr"),
                Array::chars(id == 0 ? "r" : "w"), Array::chars(hostIsBigEndian() ? "ieee-be" : "ieee-le"),
                Array::chars("UTF-8")};
      if (it == in.files().open.end()) return {Array::chars(""), Array::chars(""), Array::chars(""), Array::chars("")};
      return {Array::chars(it->second.name), Array::chars(it->second.mode),
              Array::chars(it->second.bigEndian ? "ieee-be" : "ieee-le"), Array::chars("UTF-8")};
    }
    std::string name = a[0].text(), mode = a.size() > 1 ? text(a[1], "Permission") : "r";
    if (lower(name) == "all") {
      std::vector<double> ids;
      for (const auto& kv : in.files().open) ids.push_back(kv.first);
      Eigen::Index n = Eigen::Index(ids.size());
      return one(Array::make(ClassId::Double, {n ? 1 : 0, n}, std::move(ids)));
    }
    const bool bigEndian = a.size() > 2 ? isBigEndian(text(a[2], "Byte order"), "fopen") : hostIsBigEndian();
    std::string m;
    bool plus = false;
    for (char c : mode) {
      if (c == '+')
        plus = true;
      else if (m.empty() && std::strchr("rwaRWA", c))
        m = char(std::tolower(static_cast<unsigned char>(c)));
      else if (c != 't' && c != 'b')
        raise("fopen: invalid permission '" + mode + "'", "EigenKleid:FileIO:InvalidPermission");
    }
    if (m.empty()) raise("fopen: invalid permission '" + mode + "'", "EigenKleid:FileIO:InvalidPermission");
    m += plus ? "+b" : "b";
    std::error_code ec;
    // Only reading uses the search path.
    if (m == "rb")
      if (const std::string found = in.findFile(name); !found.empty()) name = found;
    if (Toolbox::holds(name) && (m != "rb" || fs::exists(name, ec)))
      return {number(-1), Array::chars(m != "rb" ? "The toolbox folder is a part of the program and cannot be changed"
                                                 : "A function of the program has no text that can be read")};
    std::FILE* f = fs::is_directory(name, ec) ? nullptr : files::fopen(name.c_str(), m.c_str());
    if (!f) return {number(-1), Array::chars("No such file or directory")};
    return {number(in.files().add(f, name, mode, bigEndian)), Array::chars("")};
  });
  def("fclose", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, 1);
    if (isText(a[0])) {
      if (lower(a[0].text()) != "all") raise("fclose: the argument must be a file identifier or 'all'");
      in.files().closeAll();
    } else {
      std::fclose(stream(in, a[0]));
      in.files().open.erase(toInt(a[0]));
    }
    if (nargout == 0) return {};
    return one(number(0));
  });
  // [text, lineEnd] = fgets(fid, n): lineEnd has the characters that end the line, char(10) or char([13 10]), and is ''
  // for a last line without them, for a part of a line and at the end of the file.
  for (bool keep : {false, true})
    def(keep ? "fgets" : "fgetl", [keep](In& in, Values& a, int nargout) -> Values {
      if (!keep && nargout > 1) raise("Too many output arguments", "EigenKleid:maxlhs");
      nargs(a, 1, keep ? 2 : 1);
      std::FILE* f = stream(in, a[0]);
      // fgets(fid, n) reads at most n characters.
      const double most = a.size() > 1 ? num(a[1], "Number of characters") : std::numeric_limits<double>::infinity();
      std::string s;
      double n = 0;
      int c = 0;
      while (n < most && (c = std::fgetc(f)) != EOF) {
        n += (c & 0xC0) != 0x80;  // not inside of a UTF-8 character
        s += char(c);
        if (c == '\n') break;
      }
      if (n == most && std::isfinite(most))  // the rest of the last character
        while ((c = std::fgetc(f)) != EOF) {
          if ((c & 0xC0) != 0x80) {
            std::ungetc(c, f);
            break;
          }
          s += char(c);
        }
      if (s.empty()) return {most > 0 ? number(-1) : Array::chars(""), Array::chars("")};
      if (!keep)
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
      const size_t n1 = s.size(), ends = n1 == 0 || s[n1 - 1] != '\n' ? 0 : n1 > 1 && s[n1 - 2] == '\r' ? 2 : 1;
      return {Array::chars(s), Array::chars(s.substr(n1 - ends))};
    });
  def("feof", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    std::FILE* f = stream(in, a[0]);
    int c = std::fgetc(f);
    if (c != EOF) std::ungetc(c, f);
    return one(boolean(c == EOF));
  });
  def("frewind", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    std::rewind(stream(in, a[0]));
    return {};
  });
  def("ftell", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(number(double(std::ftell(stream(in, a[0])))));
  });
  def("fseek", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, 3);
    int origin = SEEK_SET;
    if (a.size() > 2) {
      std::string o = isText(a[2]) ? a[2].text() : "";
      double d = isText(a[2]) ? 0 : num(a[2]);
      origin = o == "cof" || (o.empty() && d == 0) ? SEEK_CUR : o == "eof" || d == 1 ? SEEK_END : SEEK_SET;
    }
    const double most = double(std::numeric_limits<long>::max() / 2);
    const long offset = long(std::max(-most, std::min(most, num(a[1]))));
    int r = std::fseek(stream(in, a[0]), offset, origin);
    if (nargout == 0) return {};
    return one(number(r == 0 ? 0 : -1));
  });
  // fwrite(fid, A, precision, skip, arch) and fread(fid, size, precision, skip, arch)
  def("fwrite", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, 5);
    const Precision p(a.size() > 2 ? text(a[2], "Precision") : "uint8", "fwrite");
    const BinaryLayout layout(in, a, "fwrite");
    std::string s;
    size_t n = 0;
    // The precision char writes text; the others write the codes of the characters.
    const std::string kind = a.size() > 2 ? lower(a[2].text()) : "";
    const bool asText = kind.compare(0, 4, "char") == 0 || kind.compare(0, 5, "*char") == 0;
    if (a[1].is(ClassId::String) || (a[1].is(ClassId::Char) && asText)) {
      s = a[1].text();
      n = s.size();
    } else {
      const Array v = O::convert(a[1].isSparse() ? a[1].full() : a[1], p.stored());
      n = size_t(v.numel());
      p.visit([&](auto tag) {
        using T = decltype(tag);
        const std::vector<T>& d = v.template data<T>();
        s.assign(reinterpret_cast<const char*>(d.data()), d.size() * sizeof(T));
      });
      if (layout.swap) swapBytes(s, p.bytes());
    }
    std::FILE* f = stream(in, a[0]);
    const size_t block = layout.skip ? p.block * p.bytes() : std::max<size_t>(s.size(), 1);
    size_t written = 0;
    for (size_t k = 0; k < s.size(); k += block) {
      for (size_t i = 0; i < layout.skip; ++i) std::fputc(0, f);
      written += std::fwrite(s.data() + k, 1, std::min(block, s.size() - k), f);
    }
    if (nargout == 0) return {};
    return one(number(double(s.empty() ? 0 : written * n / s.size())));
  });
  def("fread", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 5);
    if (a.size() > 1 && isText(a[1])) a.insert(a.begin() + 1, number(std::numeric_limits<double>::infinity()));
    const Precision p(a.size() > 2 ? text(a[2], "Precision") : "uint8", "fread");
    const BinaryLayout layout(in, a, "fread");
    const double inf = std::numeric_limits<double>::infinity();
    std::vector<double> size{inf};
    if (a.size() > 1 && !a[1].isEmpty()) size = a[1].template convertedTo<double>();
    for (double& x : size) x = std::round(x);
    if (size.size() > 2 || !(size[0] >= 0 && size.back() >= 0) || (size.size() == 2 && std::isinf(size[0])))
      raise("fread: the size must be N, Inf, [M N] or [M Inf]", "EigenKleid:fread:badSize");
    const double wanted = size.size() == 1 ? size[0] : size[0] == 0 ? 0 : size[0] * size[1];

    std::FILE* f = stream(in, a[0]);
    std::string s;
    const size_t bytes = p.bytes(), chunk = layout.skip ? p.block : size_t(65536) / bytes;
    for (double left = wanted; left > 0;) {
      pollInterrupt();
      const size_t want = size_t(std::min(left, double(chunk))) * bytes, at = s.size();
      s.resize(at + want);
      const size_t got = std::fread(&s[at], 1, want, f);
      s.resize(at + got);
      if (got < want) break;
      left -= double(want / bytes);
      if (want == chunk * bytes)
        for (size_t i = 0; i < layout.skip && std::fgetc(f) != EOF; ++i) {
        }
    }
    const size_t n = s.size() / bytes;
    s.resize(n * bytes);
    if (layout.swap) swapBytes(s, bytes);
    Eigen::Index r = Eigen::Index(n), c = 1;
    if (n == 0) {
      c = std::isinf(wanted) && size.size() == 1 ? 1 : 0;
    } else if (size.size() == 2 && double(n) > size[0]) {
      r = Eigen::Index(size[0]);
      c = (Eigen::Index(n) + r - 1) / r;
    }
    Array out;
    p.visit([&](auto tag) {
      using T = decltype(tag);
      std::vector<T> v(size_t(r * c));
      if (n) std::memcpy(v.data(), s.data(), n * bytes);
      out = Array::make(p.stored(), {r, c}, std::move(v));
    });
    if (p.result == ClassId::Char) {
      const std::vector<double> codes = out.template convertedTo<double>();
      std::vector<char16_t> v;
      for (double x : codes) v.push_back(char16_t(x < 0 ? x + 256 : x));
      return {Array::make(ClassId::Char, {r, c}, std::move(v)), number(double(n))};
    }
    return {out.is(p.result) ? out : O::convert(out, p.result), number(double(n))};
  });
  def("fileread", [](In& in, Values& a, int) {
    nargs(a, 1, 3);
    std::string name = text(a[0], "File name");
    const std::string found = in.findFile(name);
    files::ifstream f(found, std::ios::binary);
    if (found.empty() || !f) raise("Could not open file " + name, "EigenKleid:fileread:cannotOpenFile");
    std::stringstream ss;
    ss << f.rdbuf();
    return one(Array::charRow(ss.str()));
  });
  def("delete", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    for (const Array& x : a) {
      if (x.isEmpty() && !isText(x)) continue;
      fs::path p = text(x, "File name");
      if (Toolbox::holds(p)) Toolbox::refuseWrite(p);
      std::string pattern = p.filename().string();
      std::error_code ec;
      std::vector<fs::path> gone;
      if (pattern.find('*') == std::string::npos) {
        if (fs::is_regular_file(p, ec)) gone.push_back(p);
      } else {
        fs::path dir = p.has_parent_path() ? p.parent_path() : fs::path(".");
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
          if (it->is_regular_file() && globMatch(pattern, it->path().filename().string())) gone.push_back(it->path());
      }
      if (gone.empty()) in.printError("Warning: File '" + p.string() + "' not found.\n");
      for (const fs::path& g : gone) fs::remove(g, ec);
    }
    return {};
  });
  // The names that a copy or a move starts from: '*' matches in the last part of a name, but not a leading dot.
  static const auto sources = [](const Array& a) {
    std::vector<fs::path> found;
    for (const std::string& s : cellStrings(a, "Source")) {
      std::error_code ec;
      fs::path p = s;
      if (!p.has_filename()) p = p.parent_path();
      const std::string pattern = p.filename().string();
      if (fs::exists(fs::symlink_status(p, ec))) {
        found.push_back(p);
      } else if (pattern.find('*') != std::string::npos) {
        const fs::path folder = p.parent_path();
        std::vector<fs::path> here;
        for (fs::directory_iterator it(folder.empty() ? fs::path(".") : folder, ec), end; !ec && it != end;
             it.increment(ec)) {
          const std::string name = it->path().filename().string();
          if (globMatch(pattern, name) && (name[0] != '.' || pattern[0] == '.')) here.push_back(folder / name);
        }
        std::sort(here.begin(), here.end());
        found.insert(found.end(), here.begin(), here.end());
      }
    }
    return found;
  };
  static const auto transfer = [](const fs::path& from, const fs::path& to, bool move, bool force) {
    std::error_code ec, ignored;
    if (fs::equivalent(from, to, ignored)) return std::make_error_code(std::errc::file_exists);
    // A folder cannot go into itself.
    if (fs::is_directory(from, ignored)) {
      const fs::path source = fs::weakly_canonical(from, ignored), target = fs::weakly_canonical(to, ignored);
      if (std::mismatch(source.begin(), source.end(), target.begin(), target.end()).first == source.end())
        return std::make_error_code(std::errc::invalid_argument);
    }
    if (move) {
      fs::rename(from, to, ec);
      if (ec != std::errc::cross_device_link) return ec;
    }
    const auto options = fs::copy_options::recursive | fs::copy_options::overwrite_existing |
                         (move ? fs::copy_options::copy_symlinks : fs::copy_options::none);
    fs::copy(from, to, options, ec);
    if (ec && force && fs::is_regular_file(to, ignored) && fs::remove(to, ignored)) fs::copy(from, to, options, ec);
    if (move && !ec) fs::remove_all(from, ec);
    return ec;
  };
  // movefile(source) moves to the current folder; the option 'f' also replaces a file that is write-protected.
  for (bool move : {false, true})
    def(move ? "movefile" : "copyfile", [move](In&, Values& a, int nargout) -> Values {
      const std::string fn = move ? "movefile" : "copyfile";
      nargs(a, move ? 1 : 2, 3);
      const bool force = a.size() > 2;
      if (force && lower(text(a[2], "Option")) != "f")
        raise(fn + ": the third argument must be 'f'", "EigenKleid:" + fn + ":badOption");
      const fs::path to = a.size() > 1 ? fs::path(text(a[1], "Destination")) : fs::path(".");
      const std::vector<fs::path> from = sources(a[0]);
      if (Toolbox::holds(to)) return fixed(fn, to, nargout);
      for (const fs::path& f : from) {
        if (!Toolbox::holds(f)) continue;
        if (move) return fixed(fn, f, nargout);
        return status(false, fn + ": " + f.string() + " is a part of the program: it has no text that can be read",
                      nargout, "EigenKleid:toolbox:builtIn");
      }
      std::error_code ec;
      const bool folder = fs::is_directory(to, ec);
      if (from.empty()) return status(false, fn + ": there is no file with this name", nargout);
      if (from.size() > 1 && !folder)
        return status(false, fn + ": the destination of more than one file must be a folder", nargout);
      std::string failed;
      for (const fs::path& f : from) {
        ec = transfer(f, folder ? to / f.filename() : to, move, force);
        if (ec && failed.empty()) failed = fn + ": " + ec.message() + ": " + f.string();
      }
      return status(failed.empty(), failed, nargout);
    });
  // [status, message] = rename(old, new): the status is 0, or -1 after an error.
  def("rename", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 2, 2);
    std::error_code ec;
    fs::rename(text(a[0], "Old name"), text(a[1], "New name"), ec);
    if (nargout > 0) return {number(ec ? -1 : 0), Array::chars(ec ? ec.message() : "")};
    if (ec) raise("rename: " + ec.message(), "EigenKleid:rename:failed");
    return {};
  });

  // ---- folders ----
  def("mkdir", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    fs::path p = text(a[0], "Folder name");
    if (a.size() > 1) p /= text(a[1], "Folder name");
    if (Toolbox::holds(p)) return fixed("mkdir", p, nargout);
    std::error_code ec;
    fs::create_directories(p, ec);
    return status(fs::is_directory(p), "Cannot create folder " + p.string(), nargout);
  });
  def("rmdir", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    fs::path p = text(a[0], "Folder name");
    bool all = a.size() > 1 && lower(text(a[1], "Option")) == "s";
    if (Toolbox::holds(p)) return fixed("rmdir", p, nargout);
    std::error_code ec;
    bool ok = fs::is_directory(p, ec);
    if (ok && all)
      fs::remove_all(p, ec);
    else if (ok)
      fs::remove(p, ec);
    return status(ok && !ec, "Cannot remove folder " + p.string(), nargout);
  });
  for (const char* name : {"isfile", "isfolder", "isdir"}) {
    const bool file = std::string(name) == "isfile";
    def(name, [file](In&, Values& a, int) {
      nargs(a, 1, 1);
      std::vector<uint8_t> r;
      std::error_code ec;
      for (const std::string& s : cellStrings(a[0], file ? "File name" : "Folder name"))
        r.push_back(file ? fs::is_regular_file(s, ec) : fs::is_directory(s, ec));
      return one(Array::make(ClassId::Logical, a[0].is(ClassId::Char) ? Dims{1, 1} : a[0].dims(), std::move(r)));
    });
  }
  // dir(pattern): '*' matches in names, and a '**' folder matches any depth.
  def("dir", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    std::string arg = a.empty() ? "." : text(a[0], "Name");
    std::error_code ec;
    fs::path p(arg);
    std::string pattern = "*";
    bool listing = fs::is_directory(p, ec), deep = false;
    if (!listing) {
      pattern = p.filename().string();
      p = p.has_parent_path() ? p.parent_path() : fs::path(".");
    }
    if (p.filename() == "**") {
      deep = true;
      p = p.has_parent_path() ? p.parent_path() : fs::path(".");
    }
    std::vector<fs::path> found;
    std::function<void(const fs::path&)> scan = [&](const fs::path& d) {
      std::error_code e2;
      std::vector<fs::path> here;
      for (fs::directory_iterator it(d, e2), end; !e2 && it != end; it.increment(e2)) here.push_back(it->path());
      std::sort(here.begin(), here.end());
      if (pattern == "*") {
        found.push_back(d / ".");
        found.push_back(d / "..");
      }
      for (const fs::path& h : here)
        if (globMatch(pattern, h.filename().string())) found.push_back(h);
      if (deep)
        for (const fs::path& h : here)
          if (fs::is_directory(h, e2)) scan(h);
    };
    if (fs::is_directory(p, ec)) scan(p);
    if (nargout == 0) {
      for (const fs::path& f : found) in.print(f.filename().string() + "\n");
      return {};
    }
    Array s =
        Array::structArray({Eigen::Index(found.size()), 1}, {"name", "folder", "date", "bytes", "isdir", "datenum"});
    StructData& sd = s.mutableStruct();
    size_t k = 0;
    for (const fs::path& f : found) {
      bool isDir = fs::is_directory(f, ec);
      sd.values[k++] = Array::chars(f.filename().string());
      sd.values[k++] = Array::chars(fs::weakly_canonical(fs::absolute(f.parent_path()), ec).string());
      auto age = fs::file_time_type::clock::now() - fs::last_write_time(f, ec);
      std::time_t t = std::time(nullptr) - std::chrono::duration_cast<std::chrono::seconds>(age).count();
      char buf[64];
      const std::tm l = localTime(t);
      std::strftime(buf, sizeof buf, "%d-%b-%Y %H:%M:%S", &l);
      sd.values[k++] = Array::chars(buf);
      sd.values[k++] = number(isDir ? 0 : double(fs::file_size(f, ec)));
      sd.values[k++] = boolean(isDir);
      sd.values[k++] = number(localDays(t, 0));
    }
    return one(s);
  });
  def("pwd", [](In&, Values& a, int) {
    nargs(a, 0, 0);
    std::error_code ec;
    const fs::path now = fs::current_path(ec);
    if (ec) raise("The current folder does not exist now", "EigenKleid:pwd:NonExistentFolder");
    return one(Array::chars(now.string()));
  });
  def("cd", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    std::error_code ec;  // the present folder can be gone
    std::string old = fs::current_path(ec).string();
    if (!a.empty()) {
      if (Toolbox::holds(text(a[0], "Folder name")))
        raise("Cannot change folder to " + a[0].text() + ": it is only a list of the functions in the program",
              "EigenKleid:cd:NonExistentFolder");
      fs::current_path(text(a[0], "Folder name"), ec);
      if (ec) raise("Cannot change folder to " + a[0].text(), "EigenKleid:cd:NonExistentFolder");
      in.setFolder(fs::current_path().string());
      if (nargout == 0) return {};
    }
    return one(Array::chars(old));
  });
  // [status, message] = fileattrib(file, change, users): sets or clears the write permission.
  def("fileattrib", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 4);
    const fs::path f = text(a[0], "File name");
    std::error_code ec;
    fs::file_status st = fs::status(f, ec);
    std::string message = fs::exists(st) ? "" : "No such file or folder";
    Array second;
    if (a.size() > 1 && message.empty()) {
      const std::string change = text(a[1], "Attribute"), who = a.size() > 2 ? text(a[2], "Users") : "";
      if (change.size() != 2 || (change[0] != '+' && change[0] != '-') || std::string("wx").find(change[1]) > 1 ||
          who.find_first_not_of("ugoa ") != std::string::npos)
        raise("fileattrib: the change must be '+w', '-w', '+x' or '-x'", "EigenKleid:fileattrib:badOption");
      const bool all = who.find('a') != std::string::npos, none = who.empty();
      fs::perms p = fs::perms::none;
      const bool w = change[1] == 'w';
      if (all || none || who.find('u') != std::string::npos) p |= w ? fs::perms::owner_write : fs::perms::owner_exec;
      if (all || who.find('g') != std::string::npos) p |= w ? fs::perms::group_write : fs::perms::group_exec;
      if (all || who.find('o') != std::string::npos) p |= w ? fs::perms::others_write : fs::perms::others_exec;
      fs::permissions(f, p, change[0] == '+' ? fs::perm_options::add : fs::perm_options::remove, ec);
      if (ec) message = ec.message();
    }
    if (a.size() == 1 && message.empty()) {
      const fs::perms p = st.permissions();
      auto has = [&](fs::perms q) { return boolean((p & q) != fs::perms::none); };
      second = Array::structArray({1, 1}, {"Name", "directory", "UserRead", "UserWrite", "UserExecute"});
      second.mutableStruct().values = {Array::chars(fs::absolute(f, ec).string()), boolean(fs::is_directory(st)),
                                       has(fs::perms::owner_read), has(fs::perms::owner_write),
                                       has(fs::perms::owner_exec)};
    } else {
      second = Array::chars(message);
    }
    if (nargout == 0 && !message.empty()) raise("fileattrib: " + message, "EigenKleid:fileattrib:failed");
    Values out{boolean(message.empty()), second};
    out.resize(size_t(std::clamp(nargout, 1, 2)));
    return out;
  });
  def("rehash", [](In& in, Values& a, int) -> Values {
    nargs(a, 0, 1);
    in.rehash();
    return {};
  });
  // [...] = el_locked(folder, f) calls f() while no other thread or program changes a file of the folder in this way.
  def("el_locked", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, 2);
    const FolderLock lock(text(a[0], "Folder"), [&in] { in.checkInterrupt(); });
    return in.callValue(a[1], {}, nargout);
  });
  // [status, text] = el_system(command, show)
  def("el_system", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
#ifdef _WIN32
    raise("system: commands are not supported on this system", "EigenKleid:system:notSupported");
#else
    std::fflush(nullptr);
    FILE* f = host::popen(text(a[0], "Command").c_str(), "r");
    if (!f) raise("system: the command cannot be started", "EigenKleid:system:failed");
    std::string s;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) s.append(buf, n);
    const int r = host::pclose(f);
    if (num(a[1]) != 0) in.print(s);
    return Values{number(WIFEXITED(r) ? WEXITSTATUS(r) : 128 + WTERMSIG(r)), Array::chars(s)};
#endif
  });
  // [ok, message, line] = el_compiles(code)
  def("el_compiles", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    syntax::ParseOptions opt;
    opt.features = featuresOf<Config>();
    opt.lex.commandSyntax = syntax::CommandSyntax::Auto;
    try {
      syntax::Parser(opt).parseProgram(text(a[0], "Code"));
    } catch (const Error& e) {
      return Values{boolean(false), Array::chars(e.message()), number(e.loc().line)};
    }
    return Values{boolean(true), Array::chars(""), number(0)};
  });
  // profile on, resume, off, clear; profile('status'); profile('info') with the calls and times of functions.
  def("profile", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, size_t(-1));
    const std::string action = lower(text(a[0], "Action"));
    if (action == "on") {
      in.profile().clear();
      in.setProfiling(true);
    } else if (action == "resume" || action == "off" || action == "viewer") {
      in.setProfiling(action == "resume");
    } else if (action == "clear") {
      in.profile().clear();
    } else if (action == "status") {
      Array r = Array::structArray({1, 1}, {"ProfilerStatus"});
      r.mutableStruct().values[0] = Array::chars(in.isProfiling() ? "on" : "off");
      return one(r);
    } else if (action == "info") {
      const CallProfile& p = in.profile();
      const size_t n = p.names.size();
      std::vector<double> total(n), calls(n);
      std::vector<char> recursive(n);
      std::vector<std::set<size_t>> parents(n), children(n);
      // A call inside of a call of the same function has its time already in the outer one.
      const std::function<void(size_t, std::vector<size_t>&)> visit = [&](size_t at, std::vector<size_t>& above) {
        const auto& node = p.nodes[at];
        if (at > 0) {
          calls[node.function] += node.calls;
          const bool inside = std::find(above.begin(), above.end(), node.function) != above.end();
          if (inside)
            recursive[node.function] = 1;
          else
            total[node.function] += node.total;
          if (!above.empty()) {
            parents[node.function].insert(above.back());
            children[above.back()].insert(node.function);
          }
          above.push_back(node.function);
        }
        for (const size_t c : node.children) visit(c, above);
        if (at > 0) above.pop_back();
      };
      std::vector<size_t> above;
      visit(0, above);
      const auto rowOf = [](const std::set<size_t>& s) {
        std::vector<double> v;
        for (const size_t k : s) v.push_back(double(k + 1));
        return Array::make(ClassId::Double, {1, Eigen::Index(v.size())}, std::move(v));
      };
      Array t = Array::structArray({Eigen::Index(n), 1},
                                   {"FunctionName", "TotalTime", "NumCalls", "IsRecursive", "Parents", "Children"});
      for (size_t k = 0; k < n; ++k) {
        Array* v = t.mutableStruct().values.data() + 6 * k;
        v[0] = Array::chars(p.names[k]);
        v[1] = number(total[k]);
        v[2] = number(calls[k]);
        v[3] = boolean(recursive[k] != 0);
        v[4] = rowOf(parents[k]);
        v[5] = rowOf(children[k]);
      }
      const std::function<Array(size_t)> level = [&](size_t at) {
        const auto& c = p.nodes[at].children;
        Array h =
            Array::structArray({Eigen::Index(c.size()), 1}, {"Index", "SelfTime", "TotalTime", "NumCalls", "Children"});
        for (size_t k = 0; k < c.size(); ++k) {
          const auto& node = p.nodes[c[k]];
          double self = node.total;
          for (const size_t j : node.children) self -= p.nodes[j].total;
          const Array below = level(c[k]);
          Array* v = h.mutableStruct().values.data() + 5 * k;
          v[0] = number(double(node.function + 1));
          v[1] = number(std::max(self, 0.0));
          v[2] = number(node.total);
          v[3] = number(node.calls);
          v[4] = below;
        }
        return h;
      };
      Array r = Array::structArray({1, 1}, {"FunctionTable", "Hierarchical"});
      r.mutableStruct().values[0] = t;
      r.mutableStruct().values[1] = level(0);
      return one(r);
    } else {
      raise("profile: unknown action '" + action + "'", "EigenKleid:profile:badAction");
    }
    (void)nargout;
    return {};
  });
  // diary file, diary on, diary off; diary alone changes between both; [on, file] = diary.
  def("diary", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    if (nargout > 0) return {boolean(in.diaryIsOn()), Array::chars(in.diaryFile())};
    std::string file = in.diaryFile();
    bool on = !in.diaryIsOn();
    if (!a.empty()) {
      const std::string s = text(a[0], "File name");
      on = s != "off";
      if (s != "on" && s != "off") file = s;
    }
    if (!on) {
      in.stopDiary();
      return {};
    }
    const auto out = std::make_shared<files::ofstream>(file, std::ios::binary | std::ios::app);
    if (!*out) raise("diary: the file '" + file + "' cannot be written", "EigenKleid:diary:cannotWrite");
    in.startDiary(file, [out](const std::string& s) { *out << s << std::flush; });
    return {};
  });
  // [line, ok] = el_readline(prompt); ok is false at the end of the input.
  def("el_readline", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    const std::string fn = text(a[1], "Name");
    if (!in.canReadLine())
      raise(fn + ": there is no user to ask, because this program has no input", "EigenKleid:" + fn + ":noUser");
    std::string line;
    const bool ok = in.readLine(a[0].isEmpty() ? "" : text(a[0], "Prompt"), line);
    return {Array::chars(line), boolean(ok)};
  });
  // text = el_clipboard(copy, text)
  def("el_clipboard", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    std::string s = a[1].isEmpty() ? "" : a[1].text();
    in.clipboard(O::isTrue(a[0]), s);
    return {Array::chars(s)};
  });
  def("tempdir", [](In&, Values& a, int) {
    nargs(a, 0, 0);
    std::string t = fs::temp_directory_path().string();
    return one(Array::chars(t.back() == '/' ? t : t + "/"));
  });
  def("tempname", [](In&, Values& a, int) {
    nargs(a, 0, 1);
    fs::path d = a.empty() ? fs::temp_directory_path() : fs::path(text(a[0], "Folder name"));
    std::random_device r;
    std::string n = "tp";
    for (int k = 0; k < 24; ++k) n += "0123456789abcdef"[r() % 16];
    return one(Array::chars((d / n).string()));
  });
  // The functions for the environment take one name, or a cell array or string array of names.
  def("getenv", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    std::vector<std::string> v;
    for (const std::string& n : cellStrings(a[0], "Name")) v.push_back(Environment::get(n).value_or(""));
    if (a[0].is(ClassId::Cell)) return one(cellOfStrings(v, a[0].dims()));
    if (a[0].is(ClassId::String) && a[0].numel() != 1)
      return one(Array::make(ClassId::String, a[0].dims(), std::move(v)));
    return one(Array::chars(v[0]));
  });
  def("isenv", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    std::vector<uint8_t> r;
    for (const std::string& n : cellStrings(a[0], "Name")) r.push_back(Environment::get(n).has_value());
    const bool list = a[0].is(ClassId::Cell) || a[0].is(ClassId::String);
    return one(Array::make(ClassId::Logical, list ? a[0].dims() : Dims{1, 1}, std::move(r)));
  });
#ifndef _WIN32
  def("setenv", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 2);
    const std::vector<std::string> n = cellStrings(a[0], "Name");
    const std::vector<std::string> v = a.size() > 1 ? cellStrings(a[1], "Value") : std::vector<std::string>{""};
    if (v.size() != 1 && v.size() != n.size())
      raise("setenv: one value, or one for each name, is needed", "EigenKleid:setenv:badSize");
    for (size_t k = 0; k < n.size(); ++k) Environment::set(n[k], v[v.size() == 1 ? 0 : k]);
    return {};
  });
  // status = unsetenv(name): 0, or -1 for a name that cannot exist.
  def("unsetenv", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 1);
    int failed = 0;
    for (const std::string& n : cellStrings(a[0], "Name"))
      if (!Environment::unset(n)) failed = -1;
    if (nargout == 0) return {};
    return one(number(failed));
  });
#endif

  // ---- search path and running functions ----
  static const auto split = [](const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    for (std::string d; std::getline(ss, d, ':');)
      if (!d.empty()) out.push_back(d);
    return out;
  };
  static const auto join = [](const std::vector<std::string>& v) {
    std::string s;
    for (const std::string& d : v) s += (s.empty() ? "" : ":") + d;
    return s;
  };
  // A warning, once for each file, when the files of an added folder take the place of functions of the library.
  const auto warned = std::make_shared<std::set<std::string>>();
  const auto warnHidden = [warned](In& in, const std::string& dir) {
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
      if (it->path().extension() == ".m" && in.isLibraryFunction(it->path().stem().string()) &&
          warned->insert(it->path().string()).second)
        names.push_back(it->path().string());
    std::sort(names.begin(), names.end());
    if constexpr (Config::strings)
      for (const std::string& n : names)
        in.callLibrary("warning",
                       {Array::chars("EigenKleid:hiddenFunction"),
                        Array::chars("%s hides the library function of the same name"), Array::chars(n)},
                       0);
  };
  def("addpath", [warnHidden](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, size_t(-1));
    std::string old = join(in.path());
    bool front = true;
    if (!isText(a.back()) || lower(a.back().text()) == "-end") {
      front = isText(a.back()) ? false : num(a.back()) == 0;
      a.pop_back();
    } else if (lower(a.back().text()) == "-begin") {
      a.pop_back();
    }
    std::vector<std::string> dirs;
    for (const Array& x : a)
      for (const std::string& d : split(text(x, "Folder name"))) dirs.push_back(d);
    if (front) std::reverse(dirs.begin(), dirs.end());
    for (const std::string& d : dirs) {
      std::error_code ec;
      if (Toolbox::holds(d) && fs::is_directory(d, ec)) continue;  // its functions are always known
      if (fs::is_directory(d, ec)) {
        const std::string dir = fs::absolute(d, ec).lexically_normal().string();
        in.addPath(dir, front);
        warnHidden(in, dir);
      } else {
        in.printError("Warning: Name is nonexistent or not a directory: " + d + "\n");
      }
    }
    if (nargout == 0) return {};
    return one(Array::chars(old));
  });
  def("rmpath", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    for (const Array& x : a)
      for (const std::string& d : split(text(x, "Folder name"))) in.removePath(d);
    return {};
  });
  def("path", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    if (!a.empty()) {
      for (const std::string& d : std::vector<std::string>(in.path())) in.removePath(d);
      for (const Array& x : a)
        for (const std::string& d : split(text(x, "Path"))) in.addPath(d);
      if (nargout == 0) return {};
    }
    return one(Array::chars(join(in.path())));
  });
  // The path as at the start: the folders of the host program, without those of the settings, of the startup script and
  // of addpath. Only for this session; savepath keeps it.
  def("restoredefaultpath", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 0);
    in.restoreDefaultPath();
    if (nargout == 0) return {};
    return one(Array::chars(join(in.path())));
  });
  // [number, date, name] = el_release(), and the table of products with the folder, the name and the license in each
  // row.
  def("el_release", [](In&, Values&, int) -> Values {
    const Release& r = EigenKleid::release();
    return {Array::chars(r.number()), Array::chars(r.date()), Array::chars(r.name())};
  });
  def("el_products", [](In&, Values&, int) -> Values {
    std::vector<std::string> cells;
    for (const Product& p : products) cells.push_back(p.folder);
    for (const Product& p : products) cells.push_back(p.name);
    for (const Product& p : products) cells.push_back(p.license);
    return one(cellOfStrings(cells, {Eigen::Index(products.size()), 3}));
  });
  def("matlabroot", [](In& in, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::chars(in.installFolder()));
  });
  // The path that the next start gives, with the folders of the settings.
  def("pathdef", [](In& in, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::chars(join(in.startPath(true))));
  });
  // Keeps the folders of the path in the settings file, or writes them as commands to the given file.
  def("savepath", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    std::string error;
    if (a.empty()) {
      error = in.savePath();
    } else {
      const std::string file = text(a[0], "File name");
      files::ofstream f(file, std::ios::binary | std::ios::trunc);
      for (const std::string& d : in.path()) f << "addpath(" << quote(d, '\'') << ", '-end');\n";
      f.close();
      if (!f) error = "the file " + file + " cannot be written";
    }
    if (nargout > 0) return {number(error.empty() ? 0 : 1)};
    if (!error.empty()) in.printError("Warning: savepath: the path is not saved: " + error + "\n");
    return {};
  });
  // Whether a path is in the virtual toolbox folder, whose files cannot be read.
  def("el_intoolbox", [](In&, Values& a, int) { return one(boolean(isText(a.at(0)) && Toolbox::holds(a[0].text()))); });
  def("genpath", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    std::vector<std::string> out;
    std::function<void(const fs::path&)> scan = [&](const fs::path& d) {
      out.push_back(d.string());
      std::error_code ec;
      std::vector<fs::path> sub;
      for (fs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) {
        std::string n = it->path().filename().string();
        if (it->is_directory(ec) && !std::strchr("@+.", n[0]) && n != "private" && n != "resources")
          sub.push_back(it->path());
      }
      std::sort(sub.begin(), sub.end());
      for (const fs::path& s : sub) scan(s);
    };
    std::error_code ec;
    std::string root = text(a[0], "Folder name");
    if (fs::is_directory(root, ec)) scan(root);
    return one(Array::chars(join(out)));
  });
  def("mfilename", [](In& in, Values& a, int) {
    nargs(a, 0, 1);
    fs::path p = in.currentFile();
    std::string o = a.empty() ? "" : lower(text(a[0], "Option"));
    if (o == "class" || p.empty()) return one(Array::chars(""));
    if (o == "fullpath") return one(Array::chars(p.replace_extension().string()));
    return one(Array::chars(p.stem().string()));
  });
  def("localfunctions", [](In& in, Values& a, int) {
    nargs(a, 0, 0);
    std::vector<Array> f = in.localFunctions();
    const Eigen::Index n = Eigen::Index(f.size());
    return one(Array::make(ClassId::Cell, {n, 1}, std::move(f)));
  });
  def("which", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    if (isText(a[0]) && lower(a[0].text()) == "-all") std::reverse(a.begin(), a.end());
    // Other options, such as 'builtin' in CoSMoMVPA, change nothing.
    const bool all = a.size() > 1 && lower(text(a[1], "Option")) == "-all";
    const std::string file = text(a[0], "Name");
    std::string n = file, r;
    if (n.size() > 2 && n.compare(n.size() - 2, 2, ".m") == 0) n.resize(n.size() - 2);
    const auto builtin = [&] {
      const std::string f = in.libraryFile(n);
      return "built-in (" + (f.empty() ? n : f) + ")";
    };
    if (in.hasVar(n))
      r = "variable";
    else if (in.isBuiltin(n))
      r = builtin();
    else if ((r = in.functionFile(n, true)).empty() && in.isLibrary(n))
      r = "built-in (" + n + ")";
    if (n != file && fs::path(r).extension() == mex::extension) r.clear();  // name.m is not the MEX file
    if (r.empty() && !(r = in.findFile(file)).empty()) r = fs::absolute(r).lexically_normal().string();
    if (r.empty()) r = in.methodFileOf(n);
    // class.method, class/method, @class/method and file>function
    if (r.empty() && file.find_first_of("./>") != std::string::npos && in.isLibrary("el_helpwhich"))
      r = in.callLibrary("el_helpwhich", {Array::chars(file)}, 1).at(0).text();
    if (all) {
      // What the name stands for, and then what it hides: files on the search path and the function of the library.
      std::vector<std::string> found;
      const auto add = [&](const std::string& s) {
        if (!s.empty() && std::find(found.begin(), found.end(), s) == found.end()) found.push_back(s);
      };
      add(r);
      std::vector<std::string> dirs = in.path();
      std::error_code ec;
      dirs.insert(dirs.begin(), fs::current_path(ec).string());
      for (const std::string& d : dirs)
        if (isName(n) && fs::is_regular_file(fs::path(d) / (n + ".m"), ec)) add((fs::path(d) / (n + ".m")).string());
      if (in.findBuiltin(n))
        add(builtin());
      else
        add(in.libraryFile(n));
      if (nargout > 0) return one(cellOfStrings(found, {Eigen::Index(found.size()), found.empty() ? 0 : 1}));
      for (const std::string& f : found) in.print(f + "\n");
      if (found.empty()) in.print("'" + n + "' not found.\n");
      return {};
    }
    if (nargout == 0) {
      in.print((r.empty() ? "'" + n + "' not found." : r) + "\n");
      return {};
    }
    return one(Array::chars(r));
  });
  // The program files in a folder, which can be named by the last part of its path when it is on the search path.
  def("what", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    std::error_code ec;
    const fs::path name = a.empty() ? fs::path(".") : fs::path(text(a[0], "Folder name"));
    std::vector<fs::path> folders;
    const auto add = [&](const fs::path& p) {
      if (!fs::is_directory(p, ec)) return;
      fs::path q = fs::absolute(p, ec).lexically_normal();
      if (!q.has_filename()) q = q.parent_path();
      if (std::find(folders.begin(), folders.end(), q) == folders.end()) folders.push_back(q);
    };
    add(name);
    if (!name.is_absolute() && !name.empty() && *name.begin() != "." && *name.begin() != "..")
      for (const std::string& d : in.path()) {
        const std::string tail = "/" + name.generic_string(), whole = fs::path(d).generic_string();
        if (whole.size() > tail.size() && whole.compare(whole.size() - tail.size(), tail.size(), tail) == 0) add(d);
        add(fs::path(d) / name);
      }
    if (folders.empty() && nargout == 0) in.print("'" + name.string() + "' not found.\n");
    static const std::vector<std::string> kinds = {"m", "mat", "mex", "mdl", "slx", "p", "classes", "packages"};
    std::vector<std::string> fields = {"path"};
    fields.insert(fields.end(), kinds.begin(), kinds.end());
    Array s = Array::structArray({Eigen::Index(folders.size()), folders.empty() ? 0 : 1}, fields);
    std::vector<Array> values;
    for (const fs::path& folder : folders) {
      std::map<std::string, std::vector<std::string>> found;
      for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string file = it->path().filename().string(), type = it->path().extension().string();
        if (it->is_directory()) {
          if (file[0] == '@' || file[0] == '+')
            found[file[0] == '@' ? "classes" : "packages"].push_back(file.substr(1));
        } else if (type.compare(0, 4, ".mex") == 0) {
          found["mex"].push_back(file);
        } else if (type.size() > 1 && std::find(kinds.begin(), kinds.end(), type.substr(1)) != kinds.end()) {
          found[type.substr(1)].push_back(file);
        }
      }
      values.push_back(Array::chars(folder.string()));
      for (const std::string& kind : kinds) {
        std::vector<std::string>& v = found[kind];
        std::sort(v.begin(), v.end());
        if (nargout == 0 && !v.empty()) {
          in.print("\n" + kind + " in " + folder.string() + ":\n");
          for (const std::string& n : v) in.print("  " + n + "\n");
        }
        const Eigen::Index n = Eigen::Index(v.size());
        values.push_back(cellOfStrings(v, {n, 1}));
      }
    }
    if (nargout == 0) return {};
    std::move(values.begin(), values.end(), s.mutableStruct().values.begin());
    return one(s);
  });
  def("dbstack", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    auto st = in.callStack();
    size_t skip = 0;
    bool complete = false;
    for (const Array& x : a) {
      if (!isText(x))
        skip = size_t(count(x));
      else if (lower(x.text()) == "-completenames")
        complete = true;
      else
        raise("dbstack: the option must be '-completenames'", "EigenKleid:dbstack:badOption");
    }
    st.erase(st.begin(), st.begin() + std::ptrdiff_t(std::min(skip, st.size())));
    if (nargout == 0) {
      for (const auto& e : st) in.print("  In " + e.name + " (line " + std::to_string(e.line) + ")\n");
      return {};
    }
    Array s = Array::structArray({Eigen::Index(st.size()), 1}, {"file", "name", "line"});
    StructData& sd = s.mutableStruct();
    for (size_t k = 0; k < st.size(); ++k) {
      sd.values[3 * k] = Array::chars(complete ? st[k].file : fs::path(st[k].file).filename().string());
      sd.values[3 * k + 1] = Array::chars(st[k].name);
      sd.values[3 * k + 2] = number(st[k].line);
    }
    return {s, number(1)};
  });
  in.addFunction(
      "whos",
      [](In& in, Values& a, int nargout) -> Values {
        std::function<double(const Array&)> bytes = [&](const Array& x) -> double {
          double n = 0;
          if (x.isSparse())
            return double(x.nnz()) * (x.is(ClassId::Logical) ? 9 : x.isComplex() ? 24 : 16) + 8 * double(x.cols() + 1);
          if (x.is(ClassId::Cell) || x.is(ClassId::Struct)) {
            for (const Array& e : x.is(ClassId::Cell) ? x.data<Array>() : x.structData().values) n += 104 + bytes(e);
            return n;
          }
          if (!isArithmeticClass(x.classId())) return 8 * double(x.numel());
          return x.visitAllArithmetic([&](auto tag) { return double(sizeof(tag)) * double(x.numel()); });
        };
        // whos('-file', name, ...) describes the variables in a file.
        Array file;
        size_t first = 0;
        if (a.size() > 1 && isText(a[0]) && lower(a[0].text()) == "-file") {
          file = in.callLibrary("load", {a[1], Array::chars("-mat")}, 1).at(0);
          first = 2;
        }
        const auto value = [&](const std::string& n) -> const Array& {
          return first ? file.structData().values[size_t(file.structData().find(n))] : in.var(n);
        };
        std::vector<std::string> found;
        for (const std::string& n : first ? std::vector<std::string>(file.structData().fields) : in.varNames()) {
          bool wanted = a.size() == first;
          for (size_t k = first; k < a.size(); ++k) wanted = wanted || globMatch(text(a[k], "Name"), n);
          if (wanted) found.push_back(n);
        }
        if (first) std::sort(found.begin(), found.end());
        Array s = Array::structArray({Eigen::Index(found.size()), 1},
                                     {"name", "size", "bytes", "class", "sparse", "complex"});
        auto& v = s.mutableStruct().values;
        size_t k = 0;
        for (const std::string& n : found) {
          const Array& x = value(n);
          std::vector<double> d(x.dims().begin(), x.dims().end());
          v[k++] = Array::chars(n);
          v[k++] = Array::make(ClassId::Double, {1, Eigen::Index(d.size())}, std::move(d));
          v[k++] = number(bytes(x));
          v[k++] = Array::chars(x.className());
          v[k++] = boolean(x.isSparse());
          v[k++] = boolean(x.isComplex());
          if (nargout == 0) in.print("  " + n + "  " + sizeText(x.dims()) + "  " + x.className() + "\n");
        }
        if (nargout == 0) return {};
        return one(s);
      },
      true);
  def("evalc", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    std::string captured;
    struct Restore {
      In& in;
      typename In::Output old;
      ~Restore() { in.swapOutput(std::move(old)); }
    } r{in, in.swapOutput([&captured](const std::string& s, bool) { captured += s; })};
    std::string code = text(a[0], "Code");
    // [text, x, ...] = evalc(expression) also returns the values of the expression.
    int values = std::max(nargout - 1, 0);
    size_t end = code.find_last_not_of("; \t\n");
    if (values > 0 && end != std::string::npos) code.resize(end + 1);
    Values out;
    try {
      out = in.evalString(code, values);
    } catch (const Error&) {
      if (a.size() < 2) throw;
      out = in.evalString(text(a[1], "Code"), values);
    }
    out.insert(out.begin(), Array::charRow(captured));
    return out;
  });
  static const auto baseWorkspace = [](const Array& a) {
    std::string w = text(a, "Workspace");
    if (w != "base" && w != "caller")
      raise("The workspace must be 'base' or 'caller'", "EigenKleid:evalin:badWorkspace");
    return w == "base";
  };
  def("evalin", [](In& in, Values& a, int nargout) {
    nargs(a, 2, 2);
    return in.inWorkspace(baseWorkspace(a[0]), [&] { return in.evalString(text(a[1], "Code"), nargout); });
  });
  def("assignin", [](In& in, Values& a, int) -> Values {
    nargs(a, 3, 3);
    in.inWorkspace(baseWorkspace(a[0]), [&] {
      in.setVar(text(a[1], "Name"), a[2]);
      return 0;
    });
    return {};
  });
  // Days since year 0, in local time.
  def("now", [](In&, Values& a, int) {
    nargs(a, 0, 0);
    auto t = std::chrono::system_clock::now();
    std::time_t s = std::chrono::system_clock::to_time_t(t);
    double part = std::chrono::duration<double>(t - std::chrono::system_clock::from_time_t(s)).count();
    return one(number(localDays(s, part)));
  });
  // [total, user, system] = cputime(): the seconds of processor time that this process used.
  def("cputime", [](In&, Values& a, int) -> Values {
    nargs(a, 0, 0);
#ifdef _WIN32
    const double user = double(std::clock()) / CLOCKS_PER_SEC, system = 0;
#else
    rusage u;
    getrusage(RUSAGE_SELF, &u);
    const double user = double(u.ru_utime.tv_sec) + 1e-6 * double(u.ru_utime.tv_usec);
    const double system = double(u.ru_stime.tv_sec) + 1e-6 * double(u.ru_stime.tv_usec);
#endif
    return {number(user + system), number(user), number(system)};
  });
  // [time, isDst] = clock(): year, month, day, hour, minute and second in local time.
  def("clock", [](In&, Values& a, int) -> Values {
    nargs(a, 0, 0);
    auto t = std::chrono::system_clock::now();
    std::time_t s = std::chrono::system_clock::to_time_t(t);
    if (std::chrono::system_clock::from_time_t(s) > t) --s;
    double part = std::chrono::duration<double>(t - std::chrono::system_clock::from_time_t(s)).count();
    const std::tm l = localTime(s);
    return Values{Array::make(ClassId::Double, {1, 6},
                              std::vector<double>{l.tm_year + 1900.0, l.tm_mon + 1.0, double(l.tm_mday),
                                                  double(l.tm_hour), double(l.tm_min), l.tm_sec + part}),
                  boolean(l.tm_isdst > 0)};
  });
  def("feature", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 2);
    std::string n = lower(text(a[0], "Feature"));
#ifdef _WIN32
    if (n == "getpid") return one(number(_getpid()));
#else
    if (n == "getpid") return one(number(double(::getpid())));
#endif
    if (n == "numcores" || n == "numthreads") return one(number(std::max(1u, std::thread::hardware_concurrency())));
    raise("feature: unknown feature '" + n + "'", "EigenKleid:feature:unknown");
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryFile_H
