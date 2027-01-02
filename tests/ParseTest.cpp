// Parser tests: each line of tests/corpus/parse.txt is "<source> => <s-expression>" or "<source> => error".
// SPDX-License-Identifier: MPL-2.0
#include <gtest/gtest.h>

#include <fstream>

#include "Eigenkleid.h"

namespace {

struct ParseCase {
  int line;
  std::string source, expected;
};

void PrintTo(const ParseCase& c, std::ostream* os) { *os << "parse.txt line " << c.line; }

std::vector<ParseCase> loadCases() {
  std::vector<ParseCase> cases;
  std::ifstream in(std::string(EIGENKLEID_CORPUS_DIR) + "/parse.txt");
  std::string text;
  for (int lineno = 1; std::getline(in, text); ++lineno) {
    if (text.empty() || text[0] == '#') continue;
    size_t sep = text.rfind(" => ");
    if (sep == std::string::npos) continue;
    std::string src = text.substr(0, sep);
    for (size_t p; (p = src.find("\\n")) != std::string::npos;) src.replace(p, 2, "\n");
    cases.push_back({lineno, src, text.substr(sep + 4)});
  }
  return cases;
}

class ParseCorpus : public ::testing::TestWithParam<ParseCase> {};

TEST_P(ParseCorpus, SyntaxTree) {
  const ParseCase& c = GetParam();
  Eigenkleid::syntax::ParseOptions opt;
  opt.lex.commandWords = {"format", "clear", "hold", "disp", "close", "clc", "more", "warning"};
  std::string got;
  try {
    got = Eigenkleid::syntax::toString(Eigenkleid::syntax::Parser(opt).parseProgram(c.source));
  } catch (Eigenkleid::SyntaxError& e) {
    got = c.expected == "error" ? "error" : "error: " + std::string(e.what());
  }
  EXPECT_EQ(got, c.expected) << "parse.txt line " << c.line << ": " << c.source;
}

INSTANTIATE_TEST_SUITE_P(Corpus, ParseCorpus, ::testing::ValuesIn(loadCases()),
                         [](const auto& info) { return "line" + std::to_string(info.param.line); });

TEST(ParseCorpus, Loaded) { EXPECT_GT(loadCases().size(), 100u); }

TEST(Parser, LongChainsDoNotOverflowTheStack) {
  std::string sum = "x = 1", fields = "y = s";
  for (int i = 0; i < 1000000; ++i) sum += " + 1";
  for (int i = 0; i < 200000; ++i) fields += ".f";
  Eigenkleid::syntax::Parser().parseProgram(sum);
  Eigenkleid::syntax::Parser().parseProgram(fields);
  Eigenkleid::Interpreter<> in;
  in.setOutput([](const std::string&, bool) {});
  EXPECT_EQ(in.eval(sum).elementAs<double>(0), 1000001.0);
}

// Functions without end are not nested, so that a file can have any number of them; functions with end can be.
TEST(Parser, DepthOfFunctions) {
  std::string open;
  for (int i = 0; i < 20000; ++i) open += "function f" + std::to_string(i) + "\n x = " + std::to_string(i) + ";\n";
  const auto all = Eigenkleid::syntax::Parser().parseProgram(open);
  ASSERT_EQ(all.functions.size(), 20000u);
  EXPECT_EQ(all.functions[12345]->name, "f12345");
  EXPECT_TRUE(all.functions[12345]->nested.empty());
  const auto nested = [](int n) {
    std::string code;
    for (int i = 0; i < n; ++i) code += "function f\n";
    for (int i = 0; i < n; ++i) code += "end\n";
    return code;
  };
  EXPECT_EQ(Eigenkleid::syntax::Parser().parseProgram(nested(150)).functions.size(), 1u);
  for (int n : {201, 100000})
    EXPECT_THROW(Eigenkleid::syntax::Parser().parseProgram(nested(n)), Eigenkleid::SyntaxError);
}

}  // namespace
