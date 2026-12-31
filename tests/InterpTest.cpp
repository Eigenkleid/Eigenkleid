// Interpreter<Config>: the corpus, compared with GNU Octave. The other Interp*Test.cpp files check what Octave cannot.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

// The cases of each tests/corpus/<name>.txt; parse.txt has syntax trees and belongs to ParserTest.cpp.
std::vector<interp::Case> corpusCases() {
  std::vector<std::filesystem::path> files;
  for (const auto& f : std::filesystem::directory_iterator(EIGENKLEID_CORPUS_DIR))
    if (f.path().extension() == ".txt" && f.path().filename() != "parse.txt") files.push_back(f.path());
  std::sort(files.begin(), files.end());
  std::vector<interp::Case> out;
  for (const auto& file : files) {
    auto cases = interp::load(file.string(), (file.parent_path() / "golden" / file.filename()).string());
    out.insert(out.end(), cases.begin(), cases.end());
  }
  return out;
}

class InterpCorpus : public ::testing::TestWithParam<interp::Case> {};

TEST_P(InterpCorpus, MatchesOctave) {
  const interp::Case& c = GetParam();
  ASSERT_FALSE(c.want.empty() || c.code.empty())
      << c.file << ".txt:" << c.line << ": the goldens are not those of the corpus; run the target octave-goldens-"
      << c.file;
  std::string message, got = interp::runLine(c.code, &message);
  EXPECT_TRUE(interp::same(got, c.want, c.file == "signedzero"))
      << c.file << ".txt:" << c.line << ": " << c.code << "\n  want: " << c.want << "\n  got:  " << got << "  "
      << message;
}

INSTANTIATE_TEST_SUITE_P(Octave, InterpCorpus, ::testing::ValuesIn(corpusCases()),
                         [](const auto& info) { return info.param.file + "_L" + std::to_string(info.param.line); });

TEST(InterpCorpusTools, Compare) {
  EXPECT_TRUE(interp::same("cell 1x1 {double 1x1 0.30000000000000004}", "cell 1x1 {double 1x1 0.29999999999999999}"));
  EXPECT_FALSE(interp::same("cell 1x1 {double 1x1 0.31}", "cell 1x1 {double 1x1 0.3}"));
  EXPECT_FALSE(interp::same("cell 1x1 {double 1x1 3}", "cell 1x1 {double 1x1 3"));
  EXPECT_FALSE(interp::same("cell 1x1 {int64 1x1 9007199254740993}", "cell 1x1 {int64 1x1 9007199254740992}"));
  EXPECT_FALSE(interp::same("error undefined", "error"));
  EXPECT_EQ(interp::runLine("el_nofunction(1)"), "error undefined");
  EXPECT_EQ(interp::runLine("[1, 2"), "error parse");
  EXPECT_EQ(interp::runLine("[a, b, c] = numel(1); 1"), "error outputs");
  EXPECT_EQ(interp::runLine("error('x')"), "error");
}

}  // namespace
