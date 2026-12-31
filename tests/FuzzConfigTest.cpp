// What a program in the fuzz build can reach: the files of one folder to read, and nothing to change.
// SPDX-License-Identifier: MPL-2.0
#include "../fuzz/Fixture.h"
#include "../fuzz/FuzzConfig.h"

#include <gtest/gtest.h>

#include <chrono>
#include <map>
#include <regex>
#include <thread>

#ifdef EIGENKLEID_EXTERN_TEMPLATES
EIGENKLEID_EXTERN_INTERPRETER(FuzzConfig)
#endif

namespace {

namespace fs = std::filesystem;

std::string bytesOf(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

struct FuzzConfigTest : ::testing::Test {
  Fixture fixture{EIGENKLEID_FUZZ_FIXTURES};
  fs::path root = fixture.root();

  // The identifier of the error that ends the program; empty without one.
  std::string run(const std::string& code) {
    fixture.reset();
    EigenKleid::Interpreter<FuzzConfig> in;
    in.setOutput([](const std::string&, bool) {});
    in.addPath(root.string());
    in.setInstallFolder(root.string());
    try {
      in.eval(code);
    } catch (const EigenKleid::Error& e) {
      return e.identifier().empty() ? e.message() : e.identifier();
    }
    return "";
  }
  // The names, contents and permissions of all files.
  std::map<std::string, std::string> files() const {
    std::map<std::string, std::string> r;
    for (const auto& e : fs::recursive_directory_iterator(root))
      r[e.path().string()] = std::to_string(int(e.symlink_status().permissions())) +
                             (e.is_regular_file() ? bytesOf(e.path()) : std::string());
    return r;
  }
};

const char* const refused = "EigenKleid:host:refused";

TEST_F(FuzzConfigTest, ProgramsReadTheFixtures) {
  for (const std::string code :
       {"assert(numel(fileread('text.txt')) > 9)",
        "f = fopen('numbers.dat'); assert(fscanf(f, '%d', 1) == 1); fclose(f);", "load values.mat; assert(a(1) == 16)",
        "v = load('object.mat'); assert(v.x.Double == 6)", "assert(isequal(size(imread('image.png')), [6 8 3]))",
        "[y, r] = audioread('sound.wav'); assert(r == 8000)",
        "cd private; assert(isfile('hidden.m')); cd ..; assert(isfile('helper.m'))", "assert(helper(2) == 4)",
        "script1; assert(total(3) == 9)", "assert(tools.triple(2) == 6)", "p = Pair(1, 2) + Pair(3, 4);",
        "assert(numel(dir('*.png')) == 1)", "assert(isfile('links/text.txt'))", "assert(isempty(getenv('PATH')))",
        "assert(~isfile('missing'))", "assert(fopen('missing') == -1)",
        "t = datetime(2020, 7, 1, 'TimeZone', 'Test/Zone');"})
    EXPECT_EQ(run(code), "") << code;
}

TEST_F(FuzzConfigTest, ProgramsChangeNothing) {
  const auto before = files();
  for (const std::string code : {"delete('text.txt')",
                                 "delete text.txt",
                                 "delete('*.m')",
                                 "builtin('delete', 'text.txt')",
                                 "feval('delete', 'text.txt')",
                                 "f = @delete; f('text.txt')",
                                 "fopen('text.txt', 'w');",
                                 "fopen('new', 'a');",
                                 "fopen('text.txt', 'r+');",
                                 "x = 1; save('new.mat', 'x')",
                                 "x = 1; save('values.mat', 'x', '-append')",
                                 "movefile('text.txt', 'new')",
                                 "copyfile('text.txt', 'new')",
                                 "rename('text.txt', 'new')",
                                 "mkdir('new')",
                                 "rmdir('private', 's')",
                                 "fileattrib('text.txt', '-w')",
                                 "zip('new.zip', 'text.txt')",
                                 "gunzip('text.txt.gz')",
                                 "gzip('text.txt')",
                                 "imwrite(uint8(1), 'new.png')",
                                 "audiowrite('new.wav', 0.5, 8000)",
                                 "writematrix(1, 'new.csv')",
                                 "system('rm text.txt')",
                                 "savepath('new.m')",
                                 "urlwrite(['file:' pwd '/text.txt'], 'new')",

                                 "setenv('A', 'b')",
                                 "unsetenv('HOME')",
                                 "parpool(1); fetchOutputs(parfeval(@() delete('text.txt'), 0));"})
    EXPECT_EQ(run(code), refused) << code;
#ifdef EIGENKLEID_WITH_ARCHIVES
  EXPECT_EQ(run("unzip('archive.zip')"), refused);
#else
  EXPECT_EQ(run("unzip('archive.zip')"), "EigenKleid:archive:notAvailable");  // it reads the archive first
#endif
  // The error of a cleanup task is only a warning.
  EXPECT_EQ(run("c = onCleanup(@() delete('text.txt')); clear c"), "");
  EXPECT_EQ(run("setpref('group', 'name', 1)"), refused);
  EXPECT_NE(run("mex text.c"), "");
  EXPECT_EQ(files(), before);
}

TEST_F(FuzzConfigTest, ProgramsReadNothingElse) {
  const std::string up = root.parent_path().string(),
                    self = "'" + (fs::path(EIGENKLEID_FUZZ_FIXTURES) / "text.txt").string();
  for (const std::string& code : std::vector<std::string>{"fileread(" + self + "')",
                                                          "fopen(" + self + "');",
                                                          "isfile(" + self + "')",
                                                          "dir('..')",
                                                          "urlread('file:///etc/hosts')",
                                                          "urlread('http://localhost')",
                                                          "cd ..",
                                                          "cd('/')",
                                                          "dir('" + up + "')",
                                                          "fopen('../x');",
                                                          "fileread('private/../../x')",
                                                          "fileread('missing/../../x')",
                                                          "dir('links/outside')",
                                                          "cd links/outside",
                                                          "isfolder('links/outside/..')",
                                                          "addpath('/')",
                                                          "genpath('/')",
                                                          "load('/etc/passwd')",
                                                          "fileread('~/../x')",
                                                          "exist('/etc/hosts')",
                                                          "fileread(['/etc/hosts', char(0), 'x'])",
                                                          "run('../x.m')",
                                                          "imread('../x.png')",
                                                          "audioread('../x.wav')"})
    EXPECT_NE(run(code), "") << code;
  for (const std::string code : {"fopen('../x');", "dir('links/outside')", "isfile('/etc/hosts')"})
    EXPECT_EQ(run(code), refused) << code;
}

// The programs that the fuzzer starts from do what they are for.
TEST_F(FuzzConfigTest, SeedsRun) {
  for (const char* name : {"audio1", "cleanup1", "files1", "files3", "files4", "files5", "graphics1", "parfeval1",
                           "parfeval2", "parfeval3", "parfor1", "spmd1", "struct1", "ui1"})
    EXPECT_EQ(run(bytesOf(fs::path(EIGENKLEID_FUZZ_FIXTURES).parent_path() / "corpus" / name)), "") << name;
}

TEST_F(FuzzConfigTest, WorkersAreFew) {
  EXPECT_EQ(run("parpool(4); s = 0; parfor k = 1:9, s = s + k; end, assert(s == 45)"), "");
  EXPECT_EQ(run("p = gcp; assert(p.NumWorkers == 2)"), "");
  EXPECT_EQ(run("parpool(5)"), "EigenKleid:parpool:tooMany");
  EXPECT_EQ(run("parpool(1); for k = 1:99, parfeval(@() pause(9), 0); end"), "EigenKleid:parfeval:tooMany");
}

// Every other use of the host in the library would be a way around the shim.
TEST(FuzzConfig, LibraryUsesTheHost) {
  const std::regex direct(
      "std::(fopen|freopen|tmpfile|remove(?!\\(.*begin)|rename|system|getenv|[io]?fstream|filebuf)\\b|"
      "std::filesystem(;|::(?!path\\b|file_time_type\\b))|(^|[^\\w:.>])(::)?(popen|dlopen|mkstemp|mkdtemp|setenv)\\(");
  // They are for the command line, or read a file that the library opened before.
  const std::set<std::string> other{"Settings.h", "LineEdit.h", "MatFileHdf5.h", "FirstStart.h", "Host.h"};
  size_t files = 0;
  for (const auto& e : fs::directory_iterator(EIGENKLEID_SOURCE_DIR)) {
    if (e.path().extension() != ".h" || other.count(e.path().filename().string())) continue;
    ++files;
    std::ifstream f(e.path());
    int number = 0;
    for (std::string line; std::getline(f, line);) {
      ++number;
      if (line.find("std::") == std::string::npos && line.find("open") == std::string::npos &&
          line.find("mk") == std::string::npos && line.find("setenv") == std::string::npos)
        continue;
      EXPECT_FALSE(line.size() < 400 && std::regex_search(line, direct)) << e.path() << ":" << number << ": " << line;
    }
  }
  EXPECT_GT(files, 50u);
}

}  // namespace
