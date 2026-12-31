// Settings.h: the settings file that programs share.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/Settings.h"
#include "InterpTest.h"

namespace fs = std::filesystem;
using Eigenkleid::Settings;
using Lines = std::vector<std::string>;

namespace {

// A home folder for one test.
class SettingsFile : public ::testing::Test {
 protected:
  fs::path home;
  std::string file, oldHome;

  void SetUp() override {
    std::random_device random;
    home = fs::temp_directory_path() / ("eigenkleid-settings-" + std::to_string(random()));
    fs::create_directories(home);
    if (const char* h = std::getenv("HOME")) oldHome = h;
    setHome(home.string());
    file = (home / ".eigenkleid_config").string();
  }
  void TearDown() override {
    setHome(oldHome);
    std::error_code ec;
    fs::remove_all(home, ec);
  }
  static void setHome(const std::string& h) {
#ifdef _WIN32
    _putenv_s("HOME", h.c_str());
#else
    setenv("HOME", h.c_str(), 1);
#endif
  }
  void write(const std::string& text) const { std::ofstream(file, std::ios::binary) << text; }
  std::string text() const {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  }
};

TEST_F(SettingsFile, ReadsValues) {
  fs::create_directories(home / "a b");
  fs::create_directories(home / "c");
  std::ofstream(home / "s.m") << "x = 1;";
  write(
      "% comment\r\n\n  # comment\nhistory_size=20\nformat = short\nformat = long\nprompt = a = b %\nother = 1\n"
      "continuation_prompt =\npath = ~/a b\npath = " +
      (home / "c").string() + "\nstartup = ~/s.m\nworkers = 3\nmax_elements = 1e6\nmax_unpacked_bytes = 2e6");
  const Settings s = Settings::read(file);
  EXPECT_EQ(s.warnings, Lines{});
  EXPECT_EQ(s.historySize, 20u);
  EXPECT_EQ(s.format, "long");
  EXPECT_EQ(s.prompt, "a = b %");
  EXPECT_EQ(s.continuationPrompt, "");
  EXPECT_EQ(s.path, (Lines{home.string() + "/a b", (home / "c").string()}));
  EXPECT_EQ(s.startup, home.string() + "/s.m");
  EXPECT_EQ(s.workers, 3);
  EXPECT_EQ(s.maxElements, 1e6);
  EXPECT_EQ(s.maxUnpackedBytes, 2e6);
}

TEST_F(SettingsFile, Quotes) {
  fs::create_directories(home / "my tools ");
  write("prompt = \"  >> \"\ncontinuation_prompt = \"\npath = \"~/my tools \"\nformat = \"long\"\n");
  const Settings s = Settings::read(file);
  EXPECT_EQ(s.warnings, Lines{});
  EXPECT_EQ(s.prompt, "  >> ");
  EXPECT_EQ(s.continuationPrompt, "\"");
  EXPECT_EQ(s.path, Lines{home.string() + "/my tools "});
  EXPECT_EQ(s.format, "long");
  for (const char* v : {" a b ", "a b", "\"x\"", "\"", "x\"", " "}) {
    EXPECT_EQ(Settings::set("prompt", {v}, file), "");
    EXPECT_EQ(Settings::values("prompt", file), Lines{v});
  }
}

TEST_F(SettingsFile, ReleaseOfTheLanguage) {
  write("release = R2024a\n");
  Interp in;
  Settings::read(file).apply(in);
  EXPECT_EQ(Eigenkleid::release().name(), "R2024a");
  Eigenkleid::setRelease("R2026b");
  EXPECT_NE(Settings::set("release", {"R24"}, file), "");
  write("release = 26.2\n");
  EXPECT_EQ(Settings::read(file).warnings.size(), 1u);
}

TEST_F(SettingsFile, UsualValues) {
  Settings s = Settings::read(file);
  EXPECT_EQ(s.warnings, Lines{});
  EXPECT_EQ(s.path, Lines{});
  EXPECT_EQ(s.startup, "");
  EXPECT_EQ(s.historySize, Eigenkleid::History::defaultLimit);
  fs::create_directories(home / "eigenkleid" / "tools");
  std::ofstream(home / "eigenkleid" / "startup.m") << "x = 1;";
  s = Settings::read(file);
  EXPECT_EQ(s.path, Lines{home.string() + "/eigenkleid/tools"});
  EXPECT_EQ(s.startup, home.string() + "/eigenkleid/startup.m");
  write("path = none\nstartup = none\n");
  s = Settings::read(file);
  EXPECT_EQ(s.path, Lines{});
  EXPECT_EQ(s.startup, "");
  s = Settings::read("");
  EXPECT_EQ(s.path, Lines{});
  EXPECT_EQ(s.startup, "");
}

TEST_F(SettingsFile, PathsAtTheStart) {
  // Each folder has a function that returns the name of its folder.
  const auto folder = [&](const std::string& name) {
    fs::create_directories(home / name);
    std::ofstream(home / name / "el_where.m") << "function s = el_where(), s = '" << name << "'; end\n";
    std::ofstream(home / name / ("el_in_" + name + ".m")) << "function r = el_in_" << name << "(), r = 1; end\n";
    return (home / name).string();
  };
  const std::string host = folder("host"), own = folder("own"), added = folder("added"), late = folder("late");
  write("path = " + own + "\nworkers = 3\n");
  Classes c;
  Interp& in = c.q.in;
  in.clearVars();
  for (const std::string& d : Lines(in.path())) in.removePath(d);
  in.addStartPath(host);
  Settings::read(file).apply(in);
  in.addPath(late);  // as a startup script does
  in.setVar("d", Array::chars(added));
  EXPECT_EQ(in.path(), (Lines{host, own, late}));
  EXPECT_EQ(c("addpath(d); strcmp(el_where, 'added') && el_in_own"), "logical 1x1 1");
  // The folders of the host stay; what was found in the others is forgotten, also inside of a function.
  EXPECT_EQ(c("p = restoredefaultpath; strcmp(el_where, 'host') && el_in_host"), "logical 1x1 1");
  EXPECT_EQ(in.path(), Lines{host});
  EXPECT_EQ(in.var("p").text(), host);
  EXPECT_EQ(c("el_in_own"), "error Eigenkleid:UndefinedFunction");
  EXPECT_EQ(c("el_in_added"), "error Eigenkleid:UndefinedFunction");
  EXPECT_EQ(in.eval("pathdef;").text(), host + ":" + own);
  EXPECT_EQ(Settings::values("path", file), Lines{own});  // only the session changed
  // A library function of the same name comes back.
  std::ofstream(fs::path(added) / "cosh.m") << "function y = cosh(x), y = 'file'; end\n";
  EXPECT_EQ(c("warning('off', 'all'); addpath(d); a = ischar(cosh(0)); restoredefaultpath; a && cosh(0) == 1"),
            "logical 1x1 1");
  // savepath keeps the folders of the session, and not those of the host. The other lines stay.
  EXPECT_EQ(c("addpath(d); s = savepath"), "double 1x1 0");
  EXPECT_EQ(Settings::values("path", file), Lines{added});
  EXPECT_EQ(Settings::read(file).workers, 3);
  EXPECT_EQ(in.eval("pathdef;").text(), added + ":" + host);
  EXPECT_EQ(c("restoredefaultpath; s = savepath"), "double 1x1 0");
  EXPECT_EQ(Settings::values("path", file), Lines{"none"});
  // Workers have the same start.
  EXPECT_EQ(c("addpath(d); p = parpool(1); f = parfeval(@restoredefaultpath, 1); isequal(fetchOutputs(f), "
              "restoredefaultpath)"),
            "logical 1x1 1");
}

TEST_F(SettingsFile, FolderOfTheInstallation) {
  Classes c;
  EXPECT_EQ(c("r = matlabroot; exist(r, 'dir') == 7 && ~any(r(end) == '/\\\\')"), "logical 1x1 1");
  c.q.in.setInstallFolder(home.string());
  EXPECT_EQ(c.q.in.eval("matlabroot;").text(), home.string());
  EXPECT_EQ(c("p = parpool(1); isequal(fetchOutputs(parfeval(@matlabroot, 1)), matlabroot)"), "logical 1x1 1");
}

TEST_F(SettingsFile, SavePathMakesNoSettings) {
  Classes c;
  EXPECT_EQ(c("s = savepath"), "double 1x1 1");  // a program without settings
  Settings::read(file).apply(c.q.in);
  EXPECT_EQ(c("s = savepath"), "double 1x1 1");
  EXPECT_FALSE(fs::exists(file));
  c.q.in.eval("savepath");
  EXPECT_NE(c.q.err.find("there is no settings file"), std::string::npos) << c.q.err;
  // With a file name, the commands that give the same path.
  const std::string target = (home / "it's.m").string();
  c.q.in.setVar("f", Array::chars(target));
  EXPECT_EQ(c("p = path; s = savepath(f); path(''); eval(fileread(f)); s == 0 && isequal(path, p) && ~isempty(p)"),
            "logical 1x1 1");
}

TEST_F(SettingsFile, WrongLinesGiveWarnings) {
  write(
      "history_size = 0\nworkers = 1.5\nmax_elements = many\nformat = big\npath = tools\nstartup = startup.m\n"
      "no value\npath = ~/missing\nprompt = \x01\n");
  const Settings s = Settings::read(file);
  ASSERT_EQ(s.warnings.size(), 9u);
  EXPECT_NE(s.warnings[1].find("line 2: workers must be a whole number"), std::string::npos) << s.warnings[1];
  EXPECT_NE(s.warnings[8].find("~/missing does not exist"), std::string::npos) << s.warnings[8];
  EXPECT_EQ(s.historySize, Eigenkleid::History::defaultLimit);
  EXPECT_TRUE(s.format.empty() && s.path.empty() && s.startup.empty() && s.prompt.empty());
  EXPECT_EQ(Settings::read(home.string()).warnings.size(), 1u) << "a folder in place of the file";
}

TEST_F(SettingsFile, SetKeepsOtherLines) {
  EXPECT_EQ(Settings::set("format", {"long"}, file), "");
  EXPECT_EQ(text(), "format = long\n");
  write("% mine\nformat = short\nnew_key = 7\nformat = long\nlast = 1");
  EXPECT_EQ(Settings::set("format", {"long"}, file), "");
  EXPECT_EQ(text(), "% mine\nformat = long\nnew_key = 7\nlast = 1\n");
  EXPECT_EQ(Settings::set("path", {"~/a", "/b"}, file), "");
  EXPECT_EQ(Settings::values("path", file), (Lines{"~/a", "/b"}));
  EXPECT_EQ(Settings::set("format", {}, file), "");
  EXPECT_EQ(Settings::set("path", {}, file), "");
  EXPECT_EQ(text(), "% mine\nnew_key = 7\nlast = 1\n");

  for (const auto& wrong : std::vector<std::pair<std::string, Lines>>{{"format", {"big"}},
                                                                      {"fromat", {"long"}},
                                                                      {"format", {"long", "short"}},
                                                                      {"path", {"tools"}},
                                                                      {"prompt", {"a\nstartup = /x"}},
                                                                      {"prompt", {""}},
                                                                      {"format", {" long"}}})
    EXPECT_NE(Settings::set(wrong.first, wrong.second, file), "") << wrong.first;
  EXPECT_EQ(text(), "% mine\nnew_key = 7\nlast = 1\n");
  EXPECT_NE(Settings::set("format", {"long"}, (home / "no" / "file").string()), "");
  EXPECT_NE(Settings::set("format", {"long"}, ""), "");
}

#ifndef _WIN32
TEST_F(SettingsFile, SetKeepsLinksAndPermissions) {
  const fs::path real = home / "dotfiles";
  fs::create_directories(real);
  std::ofstream(real / "config") << "a = 1\n";
  fs::permissions(real / "config", fs::perms::owner_read | fs::perms::owner_write);
  fs::create_symlink(real / "config", file);
  EXPECT_EQ(Settings::set("workers", {"2"}, file), "");
  EXPECT_TRUE(fs::is_symlink(file));
  EXPECT_EQ(text(), "a = 1\nworkers = 2\n");
  EXPECT_EQ(fs::status(real / "config").permissions(), fs::perms::owner_read | fs::perms::owner_write);
}

TEST_F(SettingsFile, SetAtTheSameTime) {
  std::vector<std::thread> threads;
  const Lines all{"history_size", "workers", "max_elements"};
  for (const std::string& key : all)
    threads.emplace_back([&, key] {
      for (int k = 1; k <= 30; ++k) EXPECT_EQ(Settings::set(key, {std::to_string(k)}, file), "");
    });
  for (std::thread& t : threads) t.join();
  for (const std::string& key : all) EXPECT_EQ(Settings::values(key, file), Lines{"30"}) << key;
}
#endif

TEST_F(SettingsFile, Apply) {
  fs::create_directories(home / "p");
  std::ofstream(home / "p" / "settings_fn.m") << "function y = settings_fn\ny = 5;\nend\n";
  write("format = long\npath = ~/p\nworkers = 3\nmax_unpacked_bytes = 5000\n");
  const double limit = Eigenkleid::maxUnpackedBytes();
  Interp in;
  Settings::read(file).apply(in);
  EXPECT_EQ(Eigenkleid::maxUnpackedBytes(), 5000);
  Eigenkleid::setMaxUnpackedBytes(limit);
  EXPECT_TRUE(in.formatLong());
  in.eval("a = settings_fn; c = parcluster; n = c.NumWorkers;");
  EXPECT_EQ(in.var("a").elementAs<double>(0), 5);
  if (!std::getenv("EIGENKLEID_WORKERS")) {
    EXPECT_EQ(in.var("n").elementAs<double>(0), 3);
  }
  Eigenkleid::setDefaultWorkers(0);
}

}  // namespace
