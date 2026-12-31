// Interpreter<Config>: files that change while the interpreter runs, where the corpus cannot check them.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

// Files that change while the interpreter runs; the results for functions and struct classes come from GNU Octave.
class ChangedFiles : public ::testing::Test {
 protected:
  void SetUp() override {
    dir = std::filesystem::temp_directory_path() / ("eigenkleid_changed_" + std::to_string(std::random_device{}()));
    std::filesystem::create_directories(dir);
    q.in.addPath(dir.string());
  }
  void TearDown() override { std::filesystem::remove_all(dir); }
  void write(const std::string& file, const std::string& text) {
    std::filesystem::create_directories((dir / file).parent_path());
    std::ofstream(dir / file) << text;
  }
  std::string run(const std::string& code) {
    try {
      return interp::repr(q.in.eval(code));
    } catch (const EigenKleid::Error& e) {
      return "error " + e.identifier();
    }
  }
  static std::string pointClass(const std::string& value, const std::string& get) {
    return "classdef ElPoint\n properties, v = " + value + "; end\n methods, function r = get(o), r = " + get +
           "; end, end\nend\n";
  }
  Quiet q;
  std::filesystem::path dir;
};

TEST_F(ChangedFiles, Functions) {
  write("el_f.m", "function r = el_f(), r = [1 el_h() sub()]; end\nfunction r = sub(), r = 1; end\n");
  write("private/el_h.m", "function r = el_h(), r = 1; end\n");
  write("el_s.m", "q = sub();\nfunction r = sub(), r = 1; end\n");
  write("@double/el_m.m", "function r = el_m(x), r = 1; end\n");
  const std::string all = "el_s; [h() el_f() q el_m(1)]";
  EXPECT_EQ(run("h = @el_f; " + all), "double 1x8 1 1 1 1 1 1 1 1");
  int n = 1;
  for (const char* refresh : {"rehash", "cd('.')", "clear functions", "clear el_f"}) {
    const std::string v = std::to_string(++n);
    write("el_f.m", "function r = el_f(), r = [" + v + " el_h() sub()]; end\nfunction r = sub(), r = " + v + "; end\n");
    write("private/el_h.m", "function r = el_h(), r = " + v + "; end\n");
    write("el_s.m", "q = sub();\nfunction r = sub(), r = " + v + "; end\n");
    write("@double/el_m.m", "function r = el_m(x), r = " + v + "; end\n");
    run(refresh);
    std::string now = "double 1x8";
    for (int k = 0; k < 8; ++k) now += " " + v;
    EXPECT_EQ(run(all), now) << refresh;
  }
  std::filesystem::remove(dir / "el_f.m");
  EXPECT_EQ(run("rehash; el_f()"), "error EigenKleid:UndefinedFunction");
}

TEST_F(ChangedFiles, WhichFile) {
  write("@cell/el_m.m", "function r = el_m(x), r = 1; end\n");
  write("@double/el_m.m", "function r = el_m(x), r = 1; end\n");
  const std::string file = "'" + (dir / "@cell" / "el_m.m").string() + "'";
  EXPECT_EQ(run("isequal({which('el_m') which('el_m.m')}, {" + file + " " + file + "})"), "logical 1x1 1");
  EXPECT_EQ(run("isequal({which('blkdiag') which('l_m')}, {[toolboxdir('matlab') '/math/blkdiag.m'] ''})"),
            "logical 1x1 1");
}

// A function that did not change keeps its persistent variables.
TEST_F(ChangedFiles, PersistentVariables) {
  const std::string count = "function r = el_c(), persistent n; if isempty(n), n = 0; end, n = n + 1; r = n; end\n";
  write("el_c.m", count);
  write("el_f.m", "function r = el_f(), r = 1; end\n");
  EXPECT_EQ(run("el_c(); el_c(); rehash; a = el_c(); cd('.'); b = el_c(); el_f(); clear el_f; [a b el_c()]"),
            "double 1x3 3 4 5");
  write("el_c.m", count);
  EXPECT_EQ(run("rehash; el_c()"), "double 1x1 6");
  write("el_c.m", count + " ");
  EXPECT_EQ(run("rehash; el_c()"), "double 1x1 1");
}

TEST_F(ChangedFiles, FunctionThatChangesItself) {
  const std::string file = (dir / "el_g.m").string();
  write("el_g.m", "function r = el_g(), f = fopen('" + file +
                      "', 'w'); fprintf(f, 'function r = el_g(), r = 2; end'); fclose(f); clear functions; "
                      "r = [sub() el_g()]; end\nfunction r = sub(), r = 1; end\n");
  EXPECT_EQ(run("[el_g() el_g()]"), "double 1x3 1 2 2");
}

TEST_F(ChangedFiles, ClassdefFiles) {
  write("ElPoint.m", pointClass("1", "o.v"));
  write("@ElDot/ElDot.m", "classdef ElDot < ElPoint\n methods, r = tag(o), end\nend\n");
  write("@ElDot/tag.m", "function r = tag(o), r = el_t(); end\n");
  write("@ElDot/private/el_t.m", "function r = el_t(), r = 1; end\n");
  const std::string all = "x = ElPoint(); y = ElDot(); [x.get() y.get() y.tag()]";
  EXPECT_EQ(run(all), "double 1x3 1 1 1");
  write("ElPoint.m", pointClass("2", "10 * o.v"));
  write("@ElDot/private/el_t.m", "function r = el_t(), r = 2; end\n");
  EXPECT_EQ(run("rehash; [x.get() y.tag()]"), "double 1x2 1 1");
  EXPECT_EQ(run("clear functions; " + all), "double 1x3 1 1 1");
  EXPECT_EQ(run("global g; g = {x y}; z = 1; clear classes; exist('x') + exist('z')"), "double 1x1 0");
  EXPECT_EQ(run(all), "double 1x3 20 20 2");
  // Objects from before keep their class.
  EXPECT_EQ(run("global g; [g{1}.get() g{2}.get() isa(g{2}, 'ElPoint')]"), "double 1x3 1 1 1");
}

// A constructor of an old class calls the constructor of its old superclass.
TEST_F(ChangedFiles, ClassdefSuperclass) {
  const auto base = [](const std::string& more) {
    return "classdef ElBase\n properties, " + more +
           "a = 0; end\n methods, function o = ElBase(v), o.a = v; end, end\nend\n";
  };
  write("ElBase.m", base(""));
  write("ElSub.m",
        "classdef ElSub < ElBase\n methods\n function o = ElSub(v), o@ElBase(v); end\n"
        " function r = again(o), r = feval(@(v) ElSub(v), o.a + 1); end\n end\nend\n");
  EXPECT_EQ(run("global g; g = ElSub(3); h = @(o) o.again(); clear classes; global g; g.a"), "double 1x1 3");
  write("ElBase.m", base("b = 7; "));
  EXPECT_EQ(run("clear classes; global g; n = g.again(); [g.a n.a n.b]"), "double 1x3 3 4 7");
}

TEST_F(ChangedFiles, StructClasses) {
  write("@ElBox/ElBox.m", "function o = ElBox(v), o = class(struct('a', v), 'ElBox'); end\n");
  write("@ElBox/get.m", "function r = get(o), r = o.a; end\n");
  EXPECT_EQ(run("x = ElBox(5); get(x)"), "double 1x1 5");
  write("@ElBox/get.m", "function r = get(o), r = 10 * o.a; end\n");
  EXPECT_EQ(run("rehash; get(x)"), "double 1x1 50");
  write("@ElBox/ElBox.m", "function o = ElBox(v), o = class(struct('a', v + 1), 'ElBox'); end\n");
  EXPECT_EQ(run("rehash; [get(ElBox(5)) get(x)]"), "double 1x2 60 50");
  write("@ElBox/ElBox.m", "function o = ElBox(v), o = class(struct('a', v, 'b', 2), 'ElBox'); end\n");
  EXPECT_EQ(run("rehash; ElBox(5)"), "error EigenKleid:class:fieldMismatch");
  EXPECT_EQ(run("get(x)"), "double 1x1 50");
  EXPECT_EQ(run("global g; g = x; clear classes; y = ElBox(5); global g; [get(y) get(g)]"), "double 1x2 50 50");
}

TEST_F(ChangedFiles, Workers) {
  const auto writeAll = [&](const std::string& v) {
    write("el_f.m", "function r = el_f(), r = " + v + "; end\n");
    write("ElPoint.m", pointClass(v, "o.v"));
    write("@ElBox/ElBox.m", "function o = ElBox(), o = class(struct('a', 1), 'ElBox'); end\n");
    write("@ElBox/get.m", "function r = get(o), r = " + v + "; end\n");
  };
  writeAll("1");
  // Only the worker uses the files.
  const std::string all = "fetchOutputs(parfeval(@() [el_f() ElPoint().get() get(ElBox())], 1))";
  const std::string handle = "fetchOutputs(parfeval(@el_f, 1))";
  EXPECT_EQ(run("p = parpool(1); " + all), "double 1x3 1 1 1");
  EXPECT_EQ(run(handle), "double 1x1 1");
  writeAll("2");
  EXPECT_EQ(run("rehash; " + all), "double 1x3 2 1 2");
  EXPECT_EQ(run(handle), "double 1x1 2");
  EXPECT_EQ(run("clear classes; " + all), "double 1x3 2 2 2");
  EXPECT_EQ(run("b = ElBox(); fetchOutputs(parfeval(@(x) get(x), 1, b))"), "double 1x1 2");
  run("delete(gcp('nocreate'));");
}

}  // namespace
