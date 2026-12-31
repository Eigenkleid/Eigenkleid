// EigenKleid: the settings file that programs with a prompt share.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Settings_H
#define EigenKleid_Settings_H

#include "Archive.h"
#include "FolderLock.h"
#include "LineEdit.h"
#include "ThreadSafe.h"

namespace EigenKleid {

// The file has lines such as "format = long", and comments after % or # at the start of a line. A key without a line
// has its usual value. Double quotes around a value keep its outer spaces. Unknown keys and comments stay in the file,
// because another version can know them.
class Settings {
 public:
  static constexpr const char* keys[] = {
      "history_size", "prompt",       "continuation_prompt", "format",    "path",   "startup",
      "workers",      "max_elements", "max_unpacked_bytes",  "workbench", "release"};
  static constexpr const char* usualPath = "~/eigenkleid/tools";
  static constexpr const char* oldPath = "~/eigenlab/tools";  // before the project had its new name: old-name

  size_t historySize = History::defaultLimit;
  std::string prompt, continuationPrompt;  // empty for the usual ones
  std::string format;                      // "short", "long" or empty
  std::vector<std::string> path;           // folders that exist
  std::string startup;                     // a script that exists, or empty
  int workers = 0;                         // 0 for the usual number
  double maxElements = 0;                  // 0 for the usual limit
  double maxUnpackedBytes = 0;             // 0 for the usual limit
  std::string release;                     // a name such as R2026b, or empty for the usual one
  std::string workbench;                   // the folder of the default workbench, which programs with a window use
  std::vector<std::string> warnings;       // one for each line that was not used
  std::string source;                      // the file, or ""

  // A warning for each variable of the environment that is set under the name from before the project was renamed.
  static std::vector<std::string> oldVariables() {
    const std::string before = "EIGENLAB_";  // old-name
    std::vector<std::string> v;
    for (const char* name :
         {"PREFDIR", "CONFIG", "HISTORY", "WORKERS", "AUDIO", "NETWORK", "MEX_INCLUDE", "MAXMATRIX", "NVRTC_BUILTINS"})
      if (internal::Environment::get(before + name))
        v.push_back(before + name + " is not used any more; the variable is now EIGENKLEID_" + name);
    return v;
  }
  // The file in EIGENKLEID_CONFIG, else config in the folder of the user. "" is no file.
  static std::string defaultFile() {
    if (const auto file = internal::Environment::get("EIGENKLEID_CONFIG")) return *file;
    const std::string folder = userFolder();
    return folder.empty() ? folder : folder + "/config";
  }

  // Without a file name, all values are the usual ones, also for the folder and the script in the home folder.
  static Settings read(const std::string& file = defaultFile()) {
    Settings s;
    const std::string folder = userFolder();
    if (!folder.empty()) s.workbench = folder + "/workbenches/default";
    s.source = file;
    if (file.empty()) return s;
    std::string text;
    if (!load(file, text)) s.warnings.push_back(file + ": the file cannot be read");
    std::istringstream lines(text);
    std::map<std::string, std::vector<std::string>> values;
    size_t number = 0;
    for (std::string line; std::getline(lines, line);) {
      ++number;
      const Line l(line);
      const std::string error = l.blank ? "" : l.key.empty() ? "'key = value' is missing" : check(l.key, l.value);
      if (!error.empty())
        s.warnings.push_back(file + ", line " + std::to_string(number) + ": " + error);
      else if (!l.blank && !l.value.empty())
        values[l.key].push_back(l.value);
    }
    s.take(values, file);
    return s;
  }

  // Why a value is not possible, or "". An empty value and a key that is not known are correct.
  static std::string check(const std::string& key, const std::string& value) {
    if (value.empty()) return "";
    const auto whole = [&](double most) {
      const double n = numberOf(value);
      if (n >= 1 && n <= most && n == std::floor(n)) return std::string();
      return key + " must be a whole number from 1 to " + internal::countText(most);
    };
    if (key == "history_size") return whole(1e7);
    if (key == "workers") return whole(4096);
    if (key == "max_elements" || key == "max_unpacked_bytes") return whole(9e15);
    if (key == "format") return value == "short" || value == "long" ? "" : "format must be short or long";
    if (key == "release") {
      try {
        Release::parse(value);
      } catch (const std::invalid_argument& e) {
        return "release: " + std::string(e.what());
      }
      return "";
    }
    if (key == "workbench")
      return std::filesystem::path(expanded(value)).is_absolute() ? "" : "workbench must start with ~/ or /";
    if (key == "path" || key == "startup")
      return value == "none" || std::filesystem::path(expanded(value)).is_absolute()
                 ? ""
                 : key + " must be none, or start with ~/ or /";
    if (key == "prompt" || key == "continuation_prompt")
      for (const char c : value)
        if (static_cast<unsigned char>(c) < ' ') return key + " must not contain control characters";
    return "";
  }

  // The values of a key in the file, also when they are not correct.
  static std::vector<std::string> values(const std::string& key, const std::string& file = defaultFile()) {
    std::vector<std::string> out;
    std::string text;
    if (file.empty() || !load(file, text)) return out;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
      const Line l(line);
      if (l.key == key && !l.value.empty()) out.push_back(l.value);
    }
    return out;
  }

  // Writes the values of a key; no values give the usual ones back. All other lines stay. Returns an error, or "".
  static std::string set(const std::string& key, const std::vector<std::string>& values,
                         const std::string& file = defaultFile()) {
    if (std::find(std::begin(keys), std::end(keys), key) == std::end(keys)) return "Unknown setting '" + key + "'";
    if (file.empty()) return "There is no settings file";
    if (key != "path" && values.size() > 1) return key + " has one value";
    std::string added;
    for (const std::string& v : values) {
      const std::string error =
          v.find_first_of("\r\n") != std::string::npos ? key + " must be one line" : check(key, v);
      if (!error.empty()) return error;
      if (v.empty()) return key + " must not be empty";
      added += key + " = " + (unquoted(v) == v ? v : '"' + v + '"') + "\n";
    }
    std::error_code ec;
    std::filesystem::path target = file;
    // A link to a file in another folder stays a link.
    if (std::filesystem::exists(target, ec)) target = std::filesystem::canonical(target, ec);
    if (ec) return file + ": " + ec.message();
    const std::filesystem::path folder = target.parent_path();
    if (folder == std::filesystem::path(userFolder()) && std::filesystem::create_directory(folder, ec))
      std::filesystem::permissions(folder, std::filesystem::perms::owner_all, ec);
    const internal::FolderLock lock(folder);
    std::string text;
    if (!load(target.string(), text)) return file + ": the file cannot be read";
    std::string out;
    std::istringstream lines(text);
    bool placed = false;
    for (std::string line; std::getline(lines, line);) {
      if (Line(line).key != key) {
        out += line + "\n";
      } else if (!placed) {
        out += added;
        placed = true;
      }
    }
    if (!placed) out += added;
    return replace(target, out) ? "" : file + ": the file cannot be written";
  }

  // A value as it is in a line: without outer spaces, and without one pair of double quotes.
  static std::string unquoted(const std::string& text) {
    const std::string s = trimmed(text);
    return s.size() > 1 && s.front() == '"' && s.back() == '"' ? s.substr(1, s.size() - 2) : s;
  }

  static std::string expanded(const std::string& s) {
    const auto home = internal::Environment::get("HOME");
    return home && (s == "~" || s.compare(0, 2, "~/") == 0) ? *home + s.substr(1) : s;
  }

  // Gives the format, the limits and the folders to an interpreter, and lets savepath change the file. The startup
  // script is the work of the caller.
  template <typename Config>
  void apply(Interpreter<Config>& in) const {
    if (!format.empty()) in.setFormatLong(format == "long");
    if (!release.empty()) setRelease(release);
    if (workers > 0) setDefaultWorkers(workers);
    if (maxElements > 0) setMaxElements(maxElements);
    if (maxUnpackedBytes > 0) setMaxUnpackedBytes(maxUnpackedBytes);
    for (const std::string& p : path) in.addStartPath(p, true);
    in.setPathSaver([file = source](const std::vector<std::string>& folders) {
      // Only a start on a terminal, or --set, makes the file, because that needs the word of the user.
      std::error_code ec;
      if (file.empty() || !std::filesystem::exists(file, ec)) return std::string("there is no settings file");
      std::vector<std::string> values;
      for (const std::string& d : folders)
        values.push_back(std::filesystem::absolute(d, ec).lexically_normal().string());
      return set("path", values.empty() ? std::vector<std::string>{"none"} : values, file);
    });
  }

 private:
  struct Line {
    std::string key, value;
    bool blank = false;
    explicit Line(const std::string& line) {
      const std::string s = trimmed(line);
      blank = s.empty() || s[0] == '%' || s[0] == '#';
      const size_t at = s.find('=');
      if (blank || at == std::string::npos) return;
      key = trimmed(s.substr(0, at));
      value = unquoted(s.substr(at + 1));
    }
  };

  static std::string trimmed(const std::string& s) {
    const size_t from = s.find_first_not_of(" \t\r\n"), to = s.find_last_not_of(" \t\r\n");
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
  }
  static double numberOf(const std::string& s) {
    char* end = nullptr;
    const double n = std::strtod(s.c_str(), &end);
    return *end ? 0 : n;
  }

  // A file that does not exist is empty; false when it cannot be read.
  static bool load(const std::string& file, std::string& text) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return !ec;
    if (std::filesystem::is_directory(file, ec)) return false;
    std::ifstream in(file, std::ios::binary);
    std::ostringstream s;
    if (in.peek() != std::ifstream::traits_type::eof()) s << in.rdbuf();
    text = s.str();
    return in.is_open() && !in.bad();
  }
  static bool replace(const std::filesystem::path& target, const std::string& text) {
    std::error_code ec;
    std::filesystem::path next = target;
    next += ".new";
    {
      std::ofstream out(next, std::ios::binary | std::ios::trunc);
      out << text;
      out.close();
      if (!out) {
        std::filesystem::remove(next, ec);
        return false;
      }
    }
    const auto old = std::filesystem::status(target, ec);
    if (std::filesystem::exists(old)) std::filesystem::permissions(next, old.permissions(), ec);
    std::filesystem::rename(next, target, ec);
    if (!ec) return true;
    std::error_code ignored;
    std::filesystem::remove(next, ignored);
    return false;
  }

  void take(std::map<std::string, std::vector<std::string>>& v, const std::string& file) {
    const auto last = [&](const char* key) { return v[key].empty() ? std::string() : v[key].back(); };
    if (!v["history_size"].empty()) historySize = size_t(numberOf(last("history_size")));
    prompt = last("prompt");
    continuationPrompt = last("continuation_prompt");
    format = last("format");
    release = last("release");
    workers = int(numberOf("0" + last("workers")));
    maxElements = numberOf("0" + last("max_elements"));
    maxUnpackedBytes = numberOf("0" + last("max_unpacked_bytes"));

    if (!v["workbench"].empty()) workbench = expanded(last("workbench"));

    std::error_code ec;
    const bool named = !v["path"].empty();
    if (!named) v["path"] = {oldPath, usualPath};
    for (const std::string& p : v["path"]) {
      if (p == "none") continue;
      const std::string folder = expanded(p);
      if (std::filesystem::is_directory(folder, ec))
        path.push_back(folder);
      else if (named && p != usualPath && p != oldPath)
        warnings.push_back(file + ": the folder " + p + " does not exist");
    }
    const std::string script = last("startup");
    if (script == "none") return;
    std::string name = expanded(script.empty() ? "~/eigenkleid/startup.m" : script);
    if (script.empty() && !std::filesystem::is_regular_file(name, ec))
      name = expanded("~/eigenlab/startup.m");  // old-name
    if (std::filesystem::is_regular_file(name, ec))
      startup = name;
    else if (!script.empty())
      warnings.push_back(file + ": the script " + script + " does not exist");
  }
};

}  // namespace EigenKleid

#endif  // EigenKleid_Settings_H
