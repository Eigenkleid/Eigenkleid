// LineEdit.h: completion, incomplete input and the history file.
// SPDX-License-Identifier: MPL-2.0
#include "EigenKleid/LineEdit.h"
#include "InterpTest.h"

namespace fs = std::filesystem;
using EigenKleid::Candidate;
using EigenKleid::History;

namespace {

// A folder that is deleted at the end.
struct Folder {
  fs::path path;
  Folder() {
    static std::atomic<int> n{0};
    std::random_device random;
    path = fs::temp_directory_path() / ("eigenkleid-line-" + std::to_string(random()) + "-" + std::to_string(++n));
    fs::create_directories(path);
  }
  ~Folder() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
  std::string file(const std::string& name, const std::string& text = "") const {
    fs::create_directories((path / name).parent_path());
    std::ofstream(path / name, std::ios::binary) << text;
    return (path / name).string();
  }
};

// "start prefix: text(kind) ..." for the cursor at '|', or at the end.
std::string completed(Interp& in, std::string line) {
  const size_t bar = line.find('|');
  if (bar != std::string::npos) line.erase(bar, 1);
  const EigenKleid::Completion c = EigenKleid::complete(in, line, bar == std::string::npos ? line.size() : bar);
  std::string s = std::to_string(c.start) + " " + c.prefix + ":";
  for (const Candidate& x : c.candidates) s += " " + x.text + "(" + x.kindName() + ")";
  return s;
}
bool offers(Interp& in, const std::string& line, const std::string& text) {
  const EigenKleid::Completion c = EigenKleid::complete(in, line, line.size());
  return std::any_of(c.candidates.begin(), c.candidates.end(), [&](const Candidate& x) { return x.text == text; });
}

TEST(LineEdit, Names) {
  Quiet q;
  q.in.eval("zebra1 = 1; zebra2 = 2; Zebra = 3; sin = 4;");
  EXPECT_EQ(completed(q.in, "y = zeb"), "4 zebra: zebra1(variable) zebra2(variable)");
  EXPECT_EQ(completed(q.in, "f(zeb|) + 1"), "2 zebra: zebra1(variable) zebra2(variable)");
  EXPECT_EQ(completed(q.in, "x = 1;\ny = zebra1"), "11 zebra1: zebra1(variable)");
  EXPECT_EQ(completed(q.in, "a.' + zebra2"), "6 zebra2: zebra2(variable)");
  EXPECT_EQ(completed(q.in, "otherw"), "0 otherwise: otherwise(keyword)");
  EXPECT_EQ(completed(q.in, "nosuchname"), "0 :");
  EXPECT_EQ(completed(q.in, "x = 12"), "4 :");
  EXPECT_EQ(completed(q.in, "2."), "2 :");
  const EigenKleid::Completion c = EigenKleid::complete(q.in, "sin", 3);
  ASSERT_FALSE(c.candidates.empty());
  EXPECT_EQ(c.candidates[0].text, "sin");
  EXPECT_EQ(c.candidates[0].kind, Candidate::Variable);
  EXPECT_TRUE(offers(q.in, "", "zebra1"));
  EXPECT_FALSE(offers(q.in, "el_", "el_axarg"));
  EXPECT_TRUE(offers(q.in, "containers.M", "Map"));
}

TEST(LineEdit, Fields) {
  Quiet q;
  q.in.eval("s.alpha.inner = 1; s.alto = 2; t = struct('one', {1, 2}); u.v = t; n = 5; m = containers.Map();");
  EXPECT_EQ(completed(q.in, "x = s.al"), "6 al: alpha(field) alto(field)");
  EXPECT_EQ(completed(q.in, "s.alpha."), "8 inner: inner(field)");
  EXPECT_EQ(completed(q.in, "sin(t(2).o"), "9 one: one(field)");
  EXPECT_EQ(completed(q.in, "u.v(max(1, 2)).o|)"), "15 one: one(field)");
  EXPECT_EQ(completed(q.in, "s.none.a"), "7 :");
  EXPECT_EQ(completed(q.in, "n.si"), "2 :");
  EXPECT_EQ(completed(q.in, "m.Co"), "2 Count: Count(property)");
}

TEST(LineEdit, Objects) {
  Folder f;
  f.file("Thing.m",
         "classdef Thing < handle\n properties\n Size = 1\n Side\n end\n properties (Access = private)\n Silent\n end\n"
         " methods\n function o = Thing()\n end\n function r = sideways(o)\n error('must not run');\n end\n"
         " function r = get.Side(o)\n error('must not run');\n end\n end\nend\n");
  Quiet q;
  q.in.addPath(f.path.string());
  q.in.eval("t = Thing(); s.t = t;");
  EXPECT_EQ(completed(q.in, "t.S"), "2 Si: Side(property) Size(property)");
  EXPECT_EQ(completed(q.in, "s.t.side"), "4 sideways: sideways(method)");
  EXPECT_FALSE(offers(q.in, "t.", "Thing"));
  EXPECT_EQ(completed(q.in, "Thin"), "0 Thing: Thing(function)");
}

TEST(LineEdit, Files) {
  Folder f;
  f.file("data one.mat");
  f.file("data2.mat");
  f.file("dates/x.m");
  f.file(".hidden");
  f.file("it's.txt");
  f.file("+pack/solve.m", "function solve\n");
  Folder other;
  other.file("dataPath.m", "function dataPath\n");
  const std::string dir = f.path.string() + "/", n = std::to_string(dir.size());
  const auto at = [&](size_t more) { return std::to_string(dir.size() + more); };
  Quiet q;
  q.in.addPath(other.path.string());
  q.in.addPath(f.path.string());
  EXPECT_EQ(completed(q.in, "load('" + dir + "da"), at(6) + " dat: data one.mat(file) data2.mat(file) dates/(folder)");
  EXPECT_EQ(completed(q.in, "load " + dir + "da"), at(5) + " dat: data2.mat(file) dates/(folder)");
  EXPECT_EQ(completed(q.in, "x = 1; cd " + dir + "da"), at(10) + " dates/: dates/(folder)");
  EXPECT_EQ(completed(q.in, "cd('" + dir + "da"), at(4) + " dates/: dates/(folder)");
  EXPECT_EQ(completed(q.in, "x = '" + dir + "it"), at(5) + " it''s.txt: it''s.txt(file)");
  EXPECT_EQ(completed(q.in, "x = \"" + dir + "it"), at(5) + " it's.txt: it's.txt(file)");
  EXPECT_EQ(completed(q.in, "x = '" + dir + "it''"), at(5) + " it''s.txt: it''s.txt(file)");
  EXPECT_TRUE(offers(q.in, "ls " + dir + ".", ".hidden"));
  EXPECT_FALSE(offers(q.in, "ls " + dir, ".hidden"));
  // On the search path.
  EXPECT_EQ(completed(q.in, "run dataP"), "4 dataPath.m: dataPath.m(file)");
  EXPECT_EQ(completed(q.in, "dataP"), "0 dataPath: dataPath(function)");
  EXPECT_EQ(completed(q.in, "pack.s"), "5 solve: solve(function)");
  // Expressions, and a variable with the name of a command.
  EXPECT_EQ(completed(q.in, "load = dataP"), "7 dataPath: dataPath(function)");
  q.in.eval("load = 1;");
  EXPECT_EQ(completed(q.in, "load dataP"), "5 dataPath: dataPath(function)");
  EXPECT_EQ(completed(q.in, "[load' dataP"), "7 dataPath: dataPath(function)");
  EXPECT_EQ(completed(q.in, "feval('dataP"), "7 dataPath.m: dataPath.m(file)");
  EXPECT_EQ(completed(q.in, "feval('linspac"), "7 linspace: linspace(function)");
}

TEST(LineEdit, Incomplete) {
  for (const char* s : {"for k = 1:3\n", "x = [1 2\n", "if a, b\n", "f(1, ...\n"})
    EXPECT_TRUE(EigenKleid::isIncomplete(s)) << s;
  for (const char* s : {"", "x = 1\n", "for k = 1:3, k, end\n", "x = )\n"})
    EXPECT_FALSE(EigenKleid::isIncomplete(s)) << s;
}

using Lines = std::vector<std::string>;

TEST(LineEdit, HistoryFormat) {
  for (const std::string s : {"x = 1", "for k\n\tk\nend", "a\\nb \\ c", "\xce\xbb # %", "\\"}) {
    EXPECT_EQ(History::decode(History::encode(s)), s);
    EXPECT_EQ(History::encode(s).find('\n'), std::string::npos);
  }
  EXPECT_EQ(History::encode("\xce\xbb#"), "\\xCE\\xBB\\x23");
  EXPECT_EQ(History::decode("\xce\xbb \\q \\x4"), "\xce\xbb \\q \\x4");
}

TEST(LineEdit, HistoryOfTwoPrograms) {
  Folder f;
  const std::string file = f.file("history", "# comment\nold\nlast without a line break");
  History a(file), b(file);
  EXPECT_EQ(a.read(), (Lines{"old", "last without a line break"}));
  a.add("from a");
  a.add("from a");
  a.add("");
  EXPECT_EQ(a.read(), Lines{});
  EXPECT_EQ(b.read(), (Lines{"old", "last without a line break", "from a"}));
  b.add("from b\nin two lines");
  a.add("a again");
  EXPECT_EQ(a.read(), (Lines{"from b\nin two lines", "a again"}));
  EXPECT_EQ(b.read(), Lines{"a again"});
  std::ofstream(file, std::ios::trunc) << "short\n";
  EXPECT_EQ(a.read(), Lines{"short"});
  History none(""), missing((f.path / "no" / "file").string());
  none.add("x");
  missing.add("x");
  EXPECT_EQ(none.read(), Lines{});
  EXPECT_EQ(missing.read(), Lines{});
}

TEST(LineEdit, HistoryLimit) {
  Folder f;
  const std::string file = f.file("history");
  History a(file, 3);
  for (const char* s : {"1", "2", "1", "3", "4"}) a.add(s);
  EXPECT_EQ(History(file, 3).read(), (Lines{"1", "3", "4"}));
  EXPECT_EQ(History(file, 100).read().size(), 4u) << "not shorter yet";
  for (const char* s : {"5", "6"}) a.add(s);
  History b(file, 3);
  EXPECT_EQ(b.read(), (Lines{"4", "5", "6"}));
  EXPECT_EQ(History(file, 100).read(), (Lines{"4", "5", "6"}));
  EXPECT_EQ(b.read(), Lines{});
  EXPECT_EQ(a.read(), (Lines{"4", "5", "6"}));
}

#ifndef _WIN32
TEST(LineEdit, HistoryAtTheSameTime) {
  Folder f;
  const std::string file = (f.path / "history").string();
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t)
    threads.emplace_back([&, t] {
      History h(file, 1000);
      for (int k = 0; k < 50; ++k) {
        h.add(std::to_string(t) + " " + std::to_string(k));
        if (k % 10 == 0) h.read();
      }
    });
  for (std::thread& t : threads) t.join();
  EXPECT_EQ(History(file, 1000).read().size(), 200u);
}
#endif

}  // namespace
