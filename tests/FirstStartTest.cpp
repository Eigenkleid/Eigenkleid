// FirstStart.h: nothing in the home folder changes before the answer.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/FirstStart.h"
#include "InterpTest.h"

#ifndef _WIN32
namespace fs = std::filesystem;
using Eigenkleid::FirstStart;
using Eigenkleid::History;
using Eigenkleid::Settings;
using Lines = std::vector<std::string>;

namespace {

class FirstStartTest : public ::testing::Test {
 protected:
  fs::path home;
  std::map<std::string, std::string> old;

  void SetUp() override {
    for (const char* v : {"HOME", "EIGENKLEID_PREFDIR", "EIGENKLEID_CONFIG", "EIGENKLEID_HISTORY", "XDG_DATA_HOME",
                          "OCTAVE_HISTFILE"}) {
      if (const char* x = std::getenv(v)) old[v] = x;
      unsetenv(v);
    }
    std::random_device random;
    home = fs::temp_directory_path() / ("eigenkleid-first-" + std::to_string(random()));
    fs::create_directories(home);
    home = fs::canonical(home);
    setenv("HOME", home.c_str(), 1);
  }
  void TearDown() override {
    unsetenv("HOME");
    for (const auto& v : old) setenv(v.first.c_str(), v.second.c_str(), 1);
    std::error_code ec;
    fs::remove_all(home, ec);
  }
  void write(const std::string& name, const std::string& text) const {
    fs::create_directories((home / name).parent_path());
    std::ofstream(home / name, std::ios::binary) << text;
  }
  // The names, times and texts of all files.
  std::string all() const {
    std::ostringstream out;
    std::vector<fs::path> files;
    for (const auto& e : fs::recursive_directory_iterator(home)) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const auto& f : files) {
      out << f << " " << double(fs::last_write_time(f).time_since_epoch().count()) << "\n";
      if (fs::is_regular_file(f)) out << std::ifstream(f, std::ios::binary).rdbuf();
    }
    return out.str();
  }
  static bool ask(FirstStart& f, const std::string& answers, std::string* text = nullptr) {
    std::istringstream in(answers);
    std::ostringstream out;
    const bool ok = f.ask(in, out);
    if (text) *text = out.str();
    return ok;
  }
  void octave() const {
    fs::create_directories(home / "m one");
    fs::create_directories(home / "it's two");
    write(".local/share/octave/history", "# Octave 11.3.0\nfirst = 1\nx\nsecond = 2\nfirst = 1\n");
    write(".octaverc", "disp(1)\naddpath ('/usr');\n## Begin savepath auto-created section, do not edit\n  addpath ('" +
                           (home / "m one").string() + ":" + home.string() +
                           "/it''s two:/does/not/exist', '-begin');\n"
                           "## End savepath auto-created section\naddpath ('/etc');\n");
  }
};

TEST_F(FirstStartTest, NoChangesNothing) {
  octave();
  const std::string before = all();
  std::string text;
  for (const char* answer : {"n\n", "No\n", "", "s\n", "s\n~/other\n1\n3\nn\n", "what\nn\n"}) {
    FirstStart f = FirstStart::look();
    EXPECT_TRUE(f.needed());
    EXPECT_FALSE(ask(f, answer, &text)) << answer;
  }
  EXPECT_NE(text.find("About to create the settings file " + home.string() + "/.eigenkleid/config"), std::string::npos);
  EXPECT_NE(text.find("Create one at " + home.string() + "/.eigenkleid/workbenches/default?"), std::string::npos);
  EXPECT_EQ(all(), before);
}

TEST_F(FirstStartTest, OkCreatesBothOnce) {
  FirstStart f = FirstStart::look();
  EXPECT_FALSE(f.hasOctave());
  std::string text;
  ASSERT_TRUE(ask(f, "O\n", &text));
  EXPECT_EQ(text.find("Octave"), std::string::npos);
  EXPECT_TRUE(fs::is_directory(home / ".eigenkleid/workbenches/default"));
  EXPECT_EQ(fs::status(home / ".eigenkleid").permissions(), fs::perms::owner_all);
  EXPECT_FALSE(FirstStart::look().needed());
  EXPECT_EQ(Settings::values("workbench"), Lines{});
  EXPECT_FALSE(fs::exists(home / ".eigenkleid/history"));
  // Only the folder is missing.
  fs::remove_all(home / ".eigenkleid/workbenches");
  f = FirstStart::look();
  EXPECT_TRUE(f.needed() && f.makesWorkbench && !f.makesConfig);
}

TEST_F(FirstStartTest, OtherFolder) {
  write("file", "");
  FirstStart f = FirstStart::look();
  std::string text;
  ASSERT_TRUE(ask(f, "s\n~/file\ns\n~/my bench\no\n", &text));
  EXPECT_NE(text.find("is not a folder"), std::string::npos);
  EXPECT_TRUE(fs::is_directory(home / "my bench"));
  EXPECT_FALSE(fs::exists(home / ".eigenkleid/workbenches"));
  EXPECT_FALSE(FirstStart::look().needed());
  EXPECT_EQ(Settings::read().workbench, (home / "my bench").string());
}

TEST_F(FirstStartTest, FilesOfOctave) {
  octave();
  const std::string start = (home / ".octaverc").string();
  FirstStart f = FirstStart::look();
  EXPECT_EQ(f.octaveFolders, (Lines{(home / "m one").string(), (home / "it's two").string()}));
  EXPECT_TRUE(f.copyHistory && f.useFolders && !f.runStart);
  write(".eigenkleid/history", History::encode("mine = 3") + "\n");
  ASSERT_TRUE(ask(f, "o\n"));
  EXPECT_EQ(History().read(), (Lines{"second = 2", "first = 1", "mine = 3"}));
  Settings s = Settings::read();
  EXPECT_EQ(s.path, f.octaveFolders);
  EXPECT_EQ(s.startup, "");
  EXPECT_EQ(s.warnings, Lines{});
  // A start on the next day asks nothing about Octave.
  EXPECT_FALSE(FirstStart::look().hasOctave());

  fs::remove_all(home / ".eigenkleid");
  f = FirstStart::look();
  std::string text;
  ASSERT_TRUE(ask(f, "1\n2\n3\no\n", &text));
  EXPECT_NE(text.find(".octaverc cannot run here"), std::string::npos);
  s = Settings::read();
  EXPECT_EQ(s.path, Lines{});
  EXPECT_EQ(s.startup, "");
  EXPECT_FALSE(fs::exists(home / ".eigenkleid/history"));

  // Without comments of Octave, the start file can run.
  fs::remove_all(home / ".eigenkleid");
  write(".octaverc", "% mine\nformat long\nx = 1;\n");
  f = FirstStart::look();
  EXPECT_TRUE(f.startRuns && !f.runStart);
  ASSERT_TRUE(ask(f, "2\no\n"));
  EXPECT_EQ(Settings::read().startup, start);
}

TEST_F(FirstStartTest, Errors) {
  write(".eigenkleid", "a file in the way");
  FirstStart f = FirstStart::look();
  std::string text;
  EXPECT_FALSE(ask(f, "o\nn\n", &text));
  EXPECT_NE(text.find("cannot be created"), std::string::npos);
  setenv("EIGENKLEID_CONFIG", "", 1);
  f = FirstStart::look();
  EXPECT_FALSE(f.makesConfig);
  EXPECT_NE(f.select("/tmp"), "");
  unsetenv("EIGENKLEID_CONFIG");
  unsetenv("HOME");
  EXPECT_FALSE(FirstStart::look().needed());
}

}  // namespace
// The settings folder from before the project was renamed. old-name
TEST_F(FirstStartTest, MovesTheOldFolder) {
  const std::string old = (home / ".eigenlab").string(), now = (home / ".eigenkleid").string();        // old-name
  write(".eigenlab/config", "format = long\nworkbench = " + old + "/workbenches/mine\nprompt = >\n");  // old-name
  write(".eigenlab/history", "x = 1\n");                                                               // old-name
  fs::create_directories(old + "/workbenches/mine");
  const std::string before = all();
  FirstStart f = FirstStart::look();
  EXPECT_TRUE(f.needed());
  EXPECT_FALSE(f.makesConfig);
  EXPECT_FALSE(f.makesWorkbench);
  EXPECT_EQ(f.oldFolder, old);
  EXPECT_EQ(FirstStart::waiting(), old);
  EXPECT_EQ(f.workbench, now + "/workbenches/mine");
  std::string text;
  EXPECT_FALSE(ask(f, "n\n", &text));
  EXPECT_NE(text.find("About to move the folder " + old + " to " + now), std::string::npos) << text;
  EXPECT_EQ(all(), before);
  EXPECT_TRUE(ask(f, "o\n"));
  EXPECT_FALSE(fs::exists(old));
  EXPECT_TRUE(fs::is_directory(now + "/workbenches/mine"));
  EXPECT_TRUE(fs::exists(now + "/history"));
  const Settings s = Settings::read();
  EXPECT_EQ(s.format, "long");
  EXPECT_EQ(s.workbench, now + "/workbenches/mine");
  EXPECT_TRUE(s.warnings.empty());
  EXPECT_FALSE(FirstStart::look().needed());
  EXPECT_EQ(FirstStart::unused(), "");
  EXPECT_EQ(FirstStart::waiting(), "");
}

// Without a settings file or workbench in the old folder, they are made after the move.
TEST_F(FirstStartTest, MovesAnOldFolderWithoutSettings) {
  write(".eigenlab/history", "x = 1\n");  // old-name
  FirstStart f = FirstStart::look();
  EXPECT_TRUE(f.makesConfig && f.makesWorkbench && !f.oldFolder.empty());
  EXPECT_TRUE(ask(f, "o\n"));
  EXPECT_TRUE(fs::exists(home / ".eigenkleid/history") && fs::exists(home / ".eigenkleid/config"));
  EXPECT_FALSE(FirstStart::look().needed());
}

// With both folders, or another folder in the variable, nothing moves.
TEST_F(FirstStartTest, KeepsBothFolders) {
  write(".eigenlab/config", "format = long\n");  // old-name
  write(".eigenkleid/config", "format = short\n");
  EXPECT_EQ(FirstStart::look().oldFolder, "");
  EXPECT_EQ(FirstStart::unused(), (home / ".eigenlab").string());  // old-name
  EXPECT_EQ(Settings::read().format, "short");
  fs::remove_all(home / ".eigenkleid");
  setenv("EIGENKLEID_PREFDIR", (home / "other").c_str(), 1);
  EXPECT_EQ(FirstStart::look().oldFolder, "");
  EXPECT_EQ(FirstStart::unused(), "");
  unsetenv("EIGENKLEID_PREFDIR");
}

TEST_F(FirstStartTest, NamesTheNewVariables) {
  EXPECT_TRUE(Settings::oldVariables().empty());
  setenv("EIGENLAB_WORKERS", "2", 1);  // old-name
  const Lines v = Settings::oldVariables();
  unsetenv("EIGENLAB_WORKERS");  // old-name
  ASSERT_EQ(v.size(), 1u);
  EXPECT_NE(v[0].find("EIGENKLEID_WORKERS"), std::string::npos) << v[0];
}

// The own folder of the user has two places.
TEST_F(FirstStartTest, ReadsBothOwnFolders) {
  write("eigenlab/startup.m", "x = 1;\n");          // old-name
  fs::create_directories(home / "eigenlab/tools");  // old-name
  write(".eigenkleid/config", "format = long\n");
  Settings s = Settings::read();
  EXPECT_EQ(s.path, Lines{(home / "eigenlab/tools").string()});  // old-name
  EXPECT_EQ(s.startup, (home / "eigenlab/startup.m").string());  // old-name
  write("eigenkleid/startup.m", "x = 2;\n");
  fs::create_directories(home / "eigenkleid/tools");
  s = Settings::read();
  EXPECT_EQ(s.path, (Lines{(home / "eigenlab/tools").string(), (home / "eigenkleid/tools").string()}));  // old-name
  EXPECT_EQ(s.startup, (home / "eigenkleid/startup.m").string());
}

#endif
