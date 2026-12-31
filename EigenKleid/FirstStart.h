// EigenKleid: the question before the first start creates files in the home folder.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_FirstStart_H
#define EigenKleid_FirstStart_H

#include "Settings.h"

namespace EigenKleid {

// What a start needs that does not exist yet. look() only reads; create() writes after the user agreed.
class FirstStart {
 public:
  std::string config, workbench;  // the places of the settings file and of the folder of the default workbench
  bool makesConfig = false, makesWorkbench = false;
  std::string oldFolder;  // the settings folder with the name from before the project was renamed, which create() moves
  // Files of Octave that exist, and the folders that its command savepath wrote to the start file.
  std::string octaveHistory, octaveStart;
  std::vector<std::string> octaveFolders;
  bool startRuns = false;  // the start file has only syntax that this interpreter knows
  bool copyHistory = true, useFolders = true, runStart = false;

  static FirstStart look() {
    FirstStart f;
    std::error_code ec;
    f.config = Settings::defaultFile();
    f.oldFolder = movable();
    f.workbench = f.moved(Settings::read(f.present(f.config)).workbench);
    f.makesConfig = !f.config.empty() && !std::filesystem::exists(f.present(f.config), ec);
    f.makesWorkbench = !f.workbench.empty() && !std::filesystem::is_directory(f.present(f.workbench), ec);
    if (f.makesConfig) f.lookAtOctave();
    return f;
  }
  bool needed() const { return makesConfig || makesWorkbench || !oldFolder.empty(); }
  // The old settings folder while it waits for the first start in a terminal, which moves it. Else "".
  static std::string waiting() { return movable(); }
  // The old settings folder when both exist; then only the new one is used. Else "".
  static std::string unused() {
    std::error_code ec;
    const std::string old = former(), now = userFolder();
    return !old.empty() && std::filesystem::is_directory(old, ec) && std::filesystem::is_directory(now, ec) ? old : "";
  }
  bool hasOctave() const { return !octaveHistory.empty() || !octaveStart.empty(); }

  // Takes another folder for the default workbench. Returns an error, or "".
  std::string select(const std::string& folder) {
    if (config.empty()) return "Without a settings file, the default workbench has its usual folder";
    const std::string text = Settings::expanded(Settings::unquoted(folder));
    if (text.empty()) return "The name of the folder is empty";
    std::error_code ec;
    const std::string full = std::filesystem::absolute(text, ec).lexically_normal().string();
    if (ec) return text + ": " + ec.message();
    if (std::filesystem::exists(full, ec) && !std::filesystem::is_directory(full, ec)) return full + " is not a folder";
    const std::string error = Settings::check("workbench", full);
    if (!error.empty()) return error;
    workbench = full;
    makesWorkbench = !std::filesystem::is_directory(full, ec);
    return "";
  }

  // Creates the folder and the file. Returns an error, or "".
  std::string create() const {
    std::string error = oldFolder.empty() ? "" : move();
    if (error.empty()) error = makeFolder(workbench);
    if (!error.empty() || config.empty()) return error;
    const std::filesystem::path file = config;
    if (file.has_parent_path()) error = makeFolder(file.parent_path().string());
    if (!error.empty()) return error;
    if (makesConfig) {
      std::ofstream out(config, std::ios::binary | std::ios::app);
      out << "% The settings of eigenkleid and EigenKreide, with lines such as: format = long\n";
      if (!out.flush()) return config + ": the file cannot be written";
    }
    const auto set = [&](const char* key, const std::vector<std::string>& values) {
      if (error.empty()) error = Settings::set(key, values, config);
    };
    if (workbench != Settings::read(config).workbench) set("workbench", {workbench});
    if (useFolders && !octaveFolders.empty()) {
      std::vector<std::string> all = octaveFolders;
      all.insert(all.begin(), {Settings::oldPath, Settings::usualPath});
      set("path", all);
    }
    if (runStart && startRuns) set("startup", {octaveStart});
    if (error.empty() && copyHistory && !octaveHistory.empty()) error = copy();
    return error;
  }

  // The question in text; false for "No, quit" and for the end of the input.
  bool ask(std::istream& in, std::ostream& out) {
    for (;;) {
      out << "\n";
      if (!oldFolder.empty())
        out << "The program has a new name. About to move the folder " << oldFolder << " to " << userFolder() << "\n";
      if (makesConfig) out << "About to create the settings file " << config << "\n";
      if (makesWorkbench)
        out << "No default workbench exists. Create one at " << workbench << "?\n";
      else
        out << "The default workbench is " << workbench << "\n";
      std::vector<bool*> boxes;
      const auto box = [&](bool& value, const std::string& text) {
        boxes.push_back(&value);
        out << "  " << boxes.size() << ". [" << (value ? "x" : " ") << "] " << text << "\n";
      };
      if (hasOctave()) out << "Files of Octave, which stay as they are. Octave has no default workbench.\n";
      if (!octaveHistory.empty()) box(copyHistory, "Copy the history " + octaveHistory);
      if (!octaveFolders.empty()) {
        std::string all;
        for (const std::string& f : octaveFolders) all += " " + f;
        box(useFolders, "Use the folders that savepath kept:" + all);
      }
      if (startRuns)
        box(runStart, "Run " + octaveStart + " at each start");
      else if (!octaveStart.empty())
        out << "  " << octaveStart << " cannot run here, because it has syntax that only Octave knows.\n";
      out << "[o] OK   [n] No, quit   [s] Select another folder for the default workbench\n";
      if (!boxes.empty()) out << "A number changes a box.\n";
      out << "Answer: " << std::flush;
      std::string line;
      if (!std::getline(in, line)) return false;
      line = Settings::unquoted(line);
      std::transform(line.begin(), line.end(), line.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      if (line == "o" || line == "ok") {
        const std::string error = create();
        if (error.empty()) return true;
        out << "error: " << error << "\n";
        const FirstStart now = look();
        makesConfig = now.makesConfig;
        oldFolder = now.oldFolder;
      } else if (line == "n" || line == "no") {
        return false;
      } else if (line == "s") {
        out << "Folder: " << std::flush;
        if (!std::getline(in, line)) return false;
        const std::string error = select(line);
        if (!error.empty()) out << "error: " << error << "\n";
      } else if (line.size() == 1 && line[0] >= '1' && size_t(line[0] - '1') < boxes.size()) {
        bool& value = *boxes[size_t(line[0] - '1')];
        value = !value;
      }
    }
  }

 private:
  // The settings folder with the old name; "" when a variable gives another folder.
  static std::string former() {
    if (const auto folder = internal::Environment::get("EIGENKLEID_PREFDIR"))
      if (!folder->empty()) return "";
    const std::filesystem::path now = userFolder();
    return now.empty() ? "" : (now.parent_path() / ".eigenlab").string();  // old-name
  }
  static std::string movable() {
    std::error_code ec;
    const std::string old = former();
    return !old.empty() && std::filesystem::is_directory(old, ec) && !std::filesystem::exists(userFolder(), ec) ? old
                                                                                                                : "";
  }
  static std::string exchanged(const std::string& file, const std::string& from, const std::string& to) {
    const size_t n = from.size();
    return n && file.compare(0, n, from) == 0 && (file.size() == n || file[n] == '/') ? to + file.substr(n) : file;
  }
  // The place of a file after the move, and its place now.
  std::string moved(const std::string& file) const { return exchanged(file, oldFolder, userFolder()); }
  std::string present(const std::string& file) const {
    return oldFolder.empty() ? file : exchanged(file, userFolder(), oldFolder);
  }
  // Moves the old folder. The settings file can name files in it.
  std::string move() const {
    std::error_code ec;
    const std::string now = userFolder();
    std::filesystem::rename(oldFolder, now, ec);
    if (ec) return oldFolder + ": the folder cannot be moved: " + ec.message();
    std::ifstream in(config, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    const std::string before = text;
    const std::string shortOld = "~/" + std::filesystem::path(oldFolder).filename().string() + "/",
                      shortNow = "~/" + std::filesystem::path(now).filename().string() + "/";
    for (const auto& p : {std::make_pair(oldFolder + "/", now + "/"), std::make_pair(shortOld, shortNow)})
      for (size_t k = 0; (k = text.find(p.first, k)) != std::string::npos; k += p.second.size())
        text.replace(k, p.first.size(), p.second);
    if (text == before) return "";
    std::ofstream out(config, std::ios::binary | std::ios::trunc);
    out << text;
    return out.flush() ? "" : config + ": the file cannot be written";
  }
  // Observed with Octave 11.3: the history is in the data folder of the user, OCTAVE_HISTFILE gives another file, and
  // savepath writes one marked section to ~/.octaverc.
  void lookAtOctave() {
    const char* home = std::getenv("HOME");
    if (!home || !*home) return;
    const auto variable = [&](const char* name, const std::string& usual) {
      const char* v = std::getenv(name);
      return v && *v ? std::string(v) : usual;
    };
    std::error_code ec;
    const std::string data = variable("XDG_DATA_HOME", std::string(home) + "/.local/share");
    const std::string history = variable("OCTAVE_HISTFILE", data + "/octave/history");
    if (!History::defaultFile().empty() && std::filesystem::is_regular_file(history, ec) &&
        std::filesystem::file_size(history, ec) > 0)
      octaveHistory = history;
    const std::string start = std::string(home) + "/.octaverc";
    if (!std::filesystem::is_regular_file(start, ec)) return;
    octaveStart = start;
    std::ifstream in(start, std::ios::binary);
    bool inside = false;
    std::string text;
    for (std::string line; std::getline(in, line);) {
      text += line + "\n";
      if (line.rfind("## Begin savepath auto-created section", 0) == 0) inside = true;
      if (line.rfind("## End savepath auto-created section", 0) == 0) inside = false;
      if (inside) addFolders(line);
    }
    try {
      syntax::ParseOptions options;
      options.lex.commandSyntax = syntax::CommandSyntax::Auto;
      syntax::Parser(options).parseProgram(text);
      startRuns = true;
    } catch (const std::exception&) {
    }
  }
  // The folders in the first text of a line such as: addpath ('/a:/b', '-begin');
  void addFolders(const std::string& line) {
    const size_t call = line.find_first_not_of(" \t");
    if (call == std::string::npos || line.compare(call, 7, "addpath") != 0) return;
    const size_t from = line.find('\'', call);
    std::string text;
    bool closed = false;
    for (size_t k = from; k != std::string::npos && ++k < line.size() && !closed;) {
      closed = line[k] == '\'' && (k + 1 == line.size() || line[k + 1] != '\'');
      if (closed) break;
      if (line[k] == '\'') ++k;
      text += line[k];
    }
    if (!closed) return;
#ifdef _WIN32
    const char between = ';';
#else
    const char between = ':';
#endif
    std::istringstream all(text);
    std::error_code ec;
    for (std::string f; std::getline(all, f, between);)
      if (Settings::check("path", f).empty() && std::filesystem::is_directory(f, ec) &&
          std::find(octaveFolders.begin(), octaveFolders.end(), f) == octaveFolders.end())
        octaveFolders.push_back(f);
  }

  std::string copy() const {
    std::ifstream in(octaveHistory, std::ios::binary);
    std::vector<std::string> entries;
    for (std::string line; std::getline(in, line);)
      if (line.size() > 1 && line[0] != '#') entries.push_back(line);
    const std::string file = History::defaultFile();
    if (in.bad() || !History(file, Settings::read(config).historySize).addBefore(entries))
      return file + ": the history cannot be written";
    return "";
  }

  // A new folder is only for its user.
  static std::string makeFolder(const std::string& folder) {
    std::error_code ec;
    std::vector<std::filesystem::path> made;
    for (std::filesystem::path p = folder; !p.empty() && !std::filesystem::exists(p, ec); p = p.parent_path())
      made.push_back(p);
    std::filesystem::create_directories(folder, ec);
    if (!std::filesystem::is_directory(folder)) return folder + ": the folder cannot be created";
    for (const auto& p : made) std::filesystem::permissions(p, std::filesystem::perms::owner_all, ec);
    return "";
  }
};

}  // namespace EigenKleid

#endif  // EigenKleid_FirstStart_H
