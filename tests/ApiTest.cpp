// Tests of the C++ interface: values, output, callbacks, limits and feature switches.
// SPDX-License-Identifier: MPL-2.0
#include <gtest/gtest.h>

#include <Eigen/Core>

#include "Eigenkleid.h"

namespace {

using Eigenkleid::Array;
using Eigenkleid::ClassId;
using Interp = Eigenkleid::Interpreter<>;

TEST(Api, EigenDataInAndOut) {
  Interp in;
  in.setOutput([](const std::string&, bool) {});
  Eigen::MatrixXd m(2, 3);
  m << 1, 2, 3, 4, 5, 6;
  in.setVar("m",
            Array::make(ClassId::Double, {m.rows(), m.cols()}, std::vector<double>(m.data(), m.data() + m.size())));
  const Array r = in.eval("m = m * 2; m(2, :) = []; m;");
  const Eigen::Map<const Eigen::MatrixXd> out(r.data<double>().data(), r.rows(), r.cols());
  EXPECT_EQ(out, (Eigen::RowVector3d(2, 4, 6)));
  EXPECT_EQ(m(0, 0), 1);
}

TEST(Api, ResultsDoNotAliasVariables) {
  Interp in;
  const Array r = in.eval("q = [1, 2, 3];");
  in.eval("q(3) = 0;");
  EXPECT_EQ(r.data<double>(), (std::vector<double>{1, 2, 3}));
  EXPECT_EQ(in.var("q").data<double>()[2], 0);
}

TEST(Api, OutputAndAns) {
  Interp in;
  std::string shown;
  in.setOutput([&](const std::string& s, bool) { shown += s; });
  in.eval("x = 1:5; y = x(end), 3 + 4");
  EXPECT_EQ(shown.find("x ="), std::string::npos);
  EXPECT_LT(shown.find("y ="), shown.find("ans ="));
  EXPECT_EQ(in.var("ans").elementAs<double>(0), 7);
  in.eval("clear x");
  EXPECT_FALSE(in.hasVar("x"));
  EXPECT_TRUE(in.hasVar("y"));
}

TEST(Api, HostFunctionsAndLimits) {
  Interp in;
  in.addFunction("twice", [](Interp& in, std::vector<Array>& a, int) { return in.call("plus", {a.at(0), a.at(0)}); });
  EXPECT_EQ(in.eval("twice([1 2]);").data<double>(), (std::vector<double>{2, 4}));
  in.setMaxLoopIterations(100);
  EXPECT_THROW(in.eval("while 1, end"), std::runtime_error);
  EXPECT_THROW(in.eval("for k = 1:1000, end"), std::runtime_error);
  in.setMaxLoopIterations(0);
  EXPECT_THROW(in.eval("zeros(1e6, 1e6);"), std::runtime_error);
}

TEST(Api, ErrorsHaveLocationAndIdentifier) {
  Interp in;
  try {
    in.eval("x = (1 + ");
    FAIL() << "expected a syntax error";
  } catch (Eigenkleid::SyntaxError& e) {
    EXPECT_EQ(e.loc().line, 1);
  }
  try {
    in.eval("x = 1:3;\nx(9);");
    FAIL() << "expected an error";
  } catch (Eigenkleid::Error& e) {
    EXPECT_EQ(e.identifier(), "Eigenkleid:badsubscript");
    EXPECT_EQ(e.loc().line, 2);
  }
}

bool rejects(const char* src, void (*off)(Eigenkleid::Features&)) {
  using namespace Eigenkleid::syntax;
  ParseOptions opt;
  Parser(opt).parseProgram(src);
  off(opt.features);
  try {
    Parser(opt).parseProgram(src);
  } catch (Eigenkleid::SyntaxError& e) {
    return e.message().find("disabled") != std::string::npos;
  }
  return false;
}

TEST(Features, DisabledFeaturesAreSyntaxErrors) {
  EXPECT_TRUE(rejects("x = 1i", [](Eigenkleid::Features& f) { f.complex = false; }));
  EXPECT_TRUE(rejects("x = {1}", [](Eigenkleid::Features& f) { f.containers = false; }));
  EXPECT_TRUE(rejects("x{1}", [](Eigenkleid::Features& f) { f.containers = false; }));
  EXPECT_TRUE(rejects("x = 'a'", [](Eigenkleid::Features& f) { f.strings = false; }));
  EXPECT_TRUE(rejects("f = @sin", [](Eigenkleid::Features& f) { f.handles = false; }));
  EXPECT_TRUE(rejects("s.a", [](Eigenkleid::Features& f) {
    f.containers = false;
    f.classdef = false;
  }));
  EXPECT_TRUE(rejects("classdef A\nend", [](Eigenkleid::Features& f) { f.classdef = false; }));
  EXPECT_TRUE(rejects("x = ?A", [](Eigenkleid::Features& f) { f.classdef = false; }));
  EXPECT_TRUE(rejects("obj@Base(1)", [](Eigenkleid::Features& f) { f.classdef = false; }));
}

// Dimensions keep up to three numbers in the object and more on the heap; copies and moves cross that limit.
TEST(Api, DimensionsOfAllCounts) {
  using Eigenkleid::Dims;
  std::vector<Dims> all;
  for (int n = 0; n < 9; ++n) {
    Dims d;
    std::vector<Eigen::Index> v;
    for (int k = 0; k < n; ++k) {
      d.push_back(k + 2);
      v.push_back(k + 2);
    }
    EXPECT_EQ(std::vector<Eigen::Index>(d), v);
    EXPECT_EQ(Dims(v), d);
    EXPECT_EQ(Dims(v.begin(), v.end()), d);
    all.push_back(d);
  }
  for (const Dims& from : all) {
    for (const Dims& to : all) {
      Dims a = to, b = to, c = from;
      a = from;
      EXPECT_EQ(a, from);
      b = std::move(c);
      EXPECT_EQ(b, from);
      c = to;  // an object can be used again after a move
      EXPECT_EQ(c, to);
      EXPECT_EQ(from == to, from.size() == to.size());
    }
    Dims a = from;
    const Dims& self = a;
    a = self;
    EXPECT_EQ(a, from);
    a.resize(from.size() + 4, 1);
    EXPECT_EQ(a.size(), from.size() + 4);
    EXPECT_EQ(a.back(), 1);
    a.resize(from.size());
    EXPECT_EQ(a, from);
  }
  EXPECT_EQ(Array::make(ClassId::Double, {1, 2, 1, 2, 2}, std::vector<double>(8, 1.0)).dims().size(), 5u);
}

}  // namespace
