// EigenKleid: tests of text patterns and of the functions that take a part of a text. The shapes and classes of the
// results are those of RunMat.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

TEST(Pattern, PartsOfPatterns) {
  Classes c;
  expectTrue(
      c, {
             "p = \"Var\" + digitsPattern(1); isequal(matches([\"Var2\", \"Var12\", \"XVar3\", \"Var1s\"], p), [true "
             "false false false])",
             // A digit of another script counts, but not a small raised one.
             "matches(\"Var\" + char(1634), p) && ~matches(\"Var\" + char(178), p)",
             "q = regexpPattern(\"a|bc\") + '.end'; matches(\"bc.end\", q) && ~matches(\"a\", q) && "
             "~matches(\"bcXend\", q)",
             "q = pattern(\"Var1\") | \"Other\" | pattern(\"A|B\"); matches(\"Other\", q) && matches(\"A|B\", q) && "
             "~matches(\"A\", q)",
             "q = 'Var12' | pattern(\"X\"); matches(\"Var12\", q) && matches(\"X\", q) && isequal(2 | 0, true)",
             "q = lettersPattern(2); matches(\"Ab\", q) && ~matches(\"A1\", q) && ~matches(\"Abc\", q)",
             "q = wildcardPattern(0); matches(\"\", q) && ~matches(\"x\", q) && isequal(extract(\"a(xy)(z)\", \"(\" + "
             "wildcardPattern + \")\"), [\"(xy)\"; \"(z)\"])",
             "q = regexpPattern(\"^ part [0-9]+ $ # comment\", FreeSpacing=true); isequal(count([\"PART12\", "
             "\"xPART19\"], q, "
             "IgnoreCase=true), [1 0])",
             "isequal(extract(\"a P12 b\", regexpPattern(\"p[0-9]+\", IgnoreCase=true)), \"P12\")",
             "startsWith(\"ab\", textBoundary + \"a\") && endsWith(\"ab\", \"b\" + textBoundary('end')) && isa(p, "
             "'pattern')",
             "matches(\"12\", digitsPattern(1, 2)) && ~matches(\"123\", digitsPattern(1, 2)) && matches(\"123\", "
             "digitsPattern(2, Inf))",
         });
  EXPECT_EQ(c("digitsPattern(-1)"), "error EigenKleid:digitsPattern:InvalidArgument");
  EXPECT_EQ(c("pattern(5)"), "error EigenKleid:pattern:InvalidArgument");
}

TEST(Pattern, FunctionsOfTexts) {
  Classes c;
  c("d = digitsPattern;");
  expectTrue(
      c,
      {
          "isequal(contains([\"a1\" \"b\"], d), [true false]) && contains('A1', \"a\" + d, 'IgnoreCase', true)",
          "count(\"a1b22\", d) == 2 && isequal(replace({'a1', 'b22'}, d, '#'), {'a#', 'b#'}) && "
          "isequal(erase(\"a1b2\", d), "
          "\"ab\") && strcmp(erase('foo.m', regexpPattern('\\.m$')), 'foo')",
          "[p, m] = split(\"a1b22c\", d); isequal(p, [\"a\"; \"b\"; \"c\"]) && isequal(m, [\"1\"; \"22\"]) && "
          "isequal(split([\"a1b\"; "
          "\"c2d\"], d), [\"a\" \"b\"; \"c\" \"d\"])",
          "isequal(extractBefore(\"ab12\", d), \"ab\") && isequal(extractAfter(\"ab12cd\", d), \"cd\")",
          "isequal(extract(\"a1b22\", d), [\"1\"; \"22\"]) && isequal(size(extract(\"ab\", d)), [0 1]) && "
          "isequal(extract('a1b2', "
          "d), {'1'; '2'})",
          "isequal(extract([\"A12b3\"; \"C4d56\"], d), [\"12\" \"3\"; \"4\" \"56\"]) && "
          "isequal(size(extract(repmat({'a1b2'}, [3 2 2]), "
          "d)), [3 2 2 2])",
          "isequal(extract(\"abc\", 2), \"b\") && isequal(extract([\"ab\"; \"cd\"], [1; 2]), [\"a\"; \"d\"]) && "
          "isequal(extract('abc', 2), "
          "{'b'})",
          "isequal(extractBetween(\"a[bc]d[e]\", \"[\", \"]\"), \"bc\") && isequal(extractBetween(\"a[bc]d\", \"[\", "
          "\"]\", 'Boundaries', "
          "'inclusive'), \"[bc]\") && isequal(extractBetween('a[bc]d', '[', ']'), {'bc'})",
          "isequal(extractBetween(\"abcdef\", 2, 4), \"bcd\") && isequal(extractBetween(\"abcdef\", 2, 4, "
          "'Boundaries', "
          "'exclusive'), \"c\")",
          "isequal(replaceBetween(\"a[bc]d[e]\", \"[\", \"]\", \"x\"), \"a[x]d[e]\") && "
          "isequal(replaceBetween(\"abcdef\", 2, 4, \"x\"), "
          "\"axef\")",
          "isequal(eraseBetween(\"a[bc]d\", \"[\", \"]\"), \"a[]d\") && isequal(eraseBetween(\"abcdef\", 2, 4), "
          "\"aef\") && "
          "isequal(eraseBetween(\"a1xx2b\", digitsPattern(1), digitsPattern(1)), \"a12b\")",
          "isequal(insertAfter(\"abab\", \"a\", \"-\"), \"a-ba-b\") && isequal(insertBefore(\"abab\", \"b\", \"-\"), "
          "\"a-ba-b\") && "
          "strcmp(insertAfter('ab', 'a', '-'), 'a-b')",
          "isequal(insertAfter(\"abab\", 2, \"-\"), \"ab-ab\") && isequal(insertBefore(\"abab\", 2, \"-\"), \"a-bab\")",
          "isequal(matches({'a' 'b'}, {'b', 'c'}), [false true]) && matches('AB', 'ab', 'IgnoreCase', true)",
          "strcmp(replace('a.b', '.', '$1'), 'a$1b') && isequal(replace(\"a1\", d, \"$0\\\"), \"a$0\\\")",
      });
  EXPECT_EQ(c("extract([\"a1\" \"b\"], d)"), "error EigenKleid:extract:InvalidArgument");
}

TEST(Pattern, ClipsValuesOfArraysAndTables) {
  Classes c;
  expectTrue(
      c, {
             "isequaln(clip([1 5 NaN -3], 0, 4), [1 4 NaN 0]) && isequal(clip(int8([1 5 -3]), 0, 4), int8([1 4 0])) && "
             "isequal(clip([1 5; 2 9], [2 3], 4), [2 4; 2 4]) && islogical(clip([true false], 0, 1))",
             "T = array2table([8 9 10; -1 -2 -3], 'VariableNames', {'Var1', 'Var12', 'Other'}); C = clip(T, 0, 5, "
             "DataVariables=\"Var\" + digitsPattern(1)); isequal(table2array(C), [5 9 10; 0 -2 -3])",
             "T = table([1; 9], [2; 8], 'VariableNames', {'x', 'y'}); C = clip(T, 3, 5, 'DataVariables', 2, "
             "'ReplaceValues', "
             "false); isequal(C.y_clipped, [3; 5]) && isequal(C.y, [2; 8]) && isequal(clip(T, 3, 5).x, [3; 5])",
         });
  EXPECT_EQ(c("clip([1 2], 6, 4)").substr(0, 5), "error");
  EXPECT_EQ(c("clip([1 2], NaN, 4)").substr(0, 5), "error");
}

}  // namespace
