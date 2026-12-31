// Interpreter<Config>: other configurations, where the corpus cannot check them.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"
#include "ZeroBased.h"

#ifdef EIGENKLEID_EXTERN_TEMPLATES
EIGENKLEID_EXTERN_INTERPRETER(Eigenkleid::MinimalConfig)
EIGENKLEID_EXTERN_INTERPRETER(ZeroBased)
#endif

namespace {

TEST(Interp, ZeroBasedConfig) {
  Eigenkleid::Interpreter<ZeroBased> in;
  in.setOutput([](const std::string&, bool) {});
  auto value = [&](const std::string& code) { return interp::repr(in.evalString(code, 1)[0]); };
  in.eval("a = [10 20 30; 40 50 60]; v = 5:9;");
  EXPECT_EQ(value("a(0, 1)"), "double 1x1 20");
  EXPECT_EQ(value("a(end, end)"), "double 1x1 60");
  EXPECT_EQ(value("v(end)"), "double 1x1 9");
  EXPECT_EQ(value("v(0:2)"), "double 1x3 5 6 7");
  EXPECT_EQ(value("find(v > 6)"), "double 1x3 2 3 4");
  in.eval("[m, k] = max(v); [s, o] = sort([3 1 2]); [tf, loc] = ismember([7 1], v);");
  EXPECT_EQ(value("k"), "double 1x1 4");
  EXPECT_EQ(value("o"), "double 1x3 1 2 0");
  EXPECT_EQ(value("loc"), "double 1x2 2 -1");
  EXPECT_EQ(value("strfind('abab', 'b')"), "double 1x2 1 3");
  in.eval("w = []; w(0) = 1; w(end + 1) = 2;");
  EXPECT_EQ(value("w"), "double 1x2 1 2");
  EXPECT_THROW(in.eval("v(-1)"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("v(5)"), Eigenkleid::Error);
  in.eval("S = sparse([0 1 2], [1 0 2], [5 6 7]); [r, c] = find(S);");
  EXPECT_EQ(value("full(S(0, 1))"), "double 1x1 5");
  EXPECT_EQ(value("r'"), "double 1x3 1 0 2");
  EXPECT_EQ(value("full(spdiags([1; 2], 0, 2, 2))"), "double 2x2 1 0 0 2");
  EXPECT_EQ(in.display("S", in.var("S")).substr(0, 13), "S =\n\n   (1,0)");
}

// With base 0 there are only builtins, because the library functions in the math language use subscripts from 1.
TEST(Interp, ZeroBasedHasOnlyBuiltins) {
  Eigenkleid::Interpreter<ZeroBased> in;
  in.setOutput([](const std::string&, bool) {});
  for (const std::string& name : in.functionNames()) EXPECT_TRUE(in.isBuiltin(name)) << name;
  for (const char* name : {"size", "find", "sort", "cellfun", "regexprep", "sparse", "fopen", "parfeval"})
    EXPECT_TRUE(in.isBuiltin(name)) << name;
  Interp full;
  for (const char* name : {"polyfit", "interp1", "ode45", "fzero", "quadgk", "setdiff", "conv", "readtable"}) {
    EXPECT_FALSE(in.hasFunction(name)) << name;
    EXPECT_TRUE(full.hasFunction(name)) << name;
  }
  // The functions of a program use base 0 too.
  in.eval("function y = last(x)\n y = x(numel(x) - 1);\nend\nr = last([4 5 6]);");
  EXPECT_EQ(interp::repr(in.var("r")), "double 1x1 6");
}

TEST(Interp, MinimalConfig) {
  Eigenkleid::Interpreter<Eigenkleid::MinimalConfig> in;
  in.setOutput([](const std::string&, bool) {});
  EXPECT_EQ(in.eval("x = sum((1:4) .^ 2); x").scalarDouble(), 30);
  EXPECT_THROW(in.eval("z = 1i;"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("c = {1};"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("s = 'abc';"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("f = @(x) x;"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("y = sqrt(-1);"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("y = int8(1);"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("y = sparse(1);"), Eigenkleid::Error);
}

}  // namespace
