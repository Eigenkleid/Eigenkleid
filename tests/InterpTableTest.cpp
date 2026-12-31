// Tests of tables, groups and missing values.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

struct Tables : ::testing::Test {
  Quiet q;
  Tables() { q.in.eval("x = [1; 2]; y = {'a'; 'b'}; T = table(x, y);"); }
  void yes(const std::string& code) {
    try {
      EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code;
    } catch (const Eigenkleid::Error& e) {
      ADD_FAILURE() << code << "\n  " << e.message();
    }
  }
  std::string errorOf(const std::string& code) {
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return "";
  }
  std::string shown(const std::string& code) {
    q.out.clear();
    q.in.eval(code);
    return q.out;
  }
};

// The names of the variables of the caller, in all forms of a call.
TEST_F(Tables, NamesOfArguments) {
  q.in.eval(
      "a = 1; b = 2; c = {7, 8}; e = {}; s.f = 3;\n"
      "function r = names(varargin), r = ''; for k = 1:nargin, r = [r inputname(k) '|']; end, end");
  const std::pair<const char*, const char*> cases[] = {{"names(a, b)", "a|b|"},
                                                       {"names(c{:}, b)", "||b|"},
                                                       {"names(a, c{:}, b)", "a|||b|"},
                                                       {"names(e{:}, a)", "a|"},
                                                       {"names(a + 1, b)", "|b|"},
                                                       {"feval(@names, a, b)", "a|b|"},
                                                       {"names(c{1}, b)", "|b|"},
                                                       {"names(s.f, a)", "|a|"},
                                                       {"names(a(1), a)", "|a|"},
                                                       {"names(e{:}, a, c{:})", "|||"},
                                                       {"names(s.f, a, c{1}, b)", "|a||b|"},
                                                       {"names(a, e{:})", "a|"},
                                                       {"names(c{:})", "||"},
                                                       {"names()", ""}};
  for (const auto& k : cases) yes("strcmp(" + std::string(k.first) + ", '" + k.second + "')");
  yes("isequal(table(x, y).Properties.VariableNames, {'x', 'y'}) && isequal(table(x, [5; 6]).Properties.VariableNames, "
      "{'x', 'Var2'})");
  yes("k = {x, x}; isequal(table(k{:}, y).Properties.VariableNames, {'Var1', 'Var2', 'y'})");
  yes("isequal(table(x, y, 'VariableNames', {'p', 'q'}).Properties.VariableNames, {'p', 'q'})");
  yes("f = @(x) table(x); isequal(f(3).Properties.VariableNames, {'x'}) && isequal(size(table()), [0 0])");
  EXPECT_EQ(errorOf("table(x, x)"), "Eigenkleid:table:DuplicateVarNames");
}

TEST_F(Tables, Assignment) {
  yes("U = T; U.z = [7; 8]; U.x(2) = 9; isequal(U, table([1; 9], y, [7; 8], 'VariableNames', {'x', 'y', 'z'}))");
  yes("U = T; U.y = []; isequal(U.Properties.VariableNames, {'x'}) && isequal(size(T), [2 2])");
  yes("U = T; U(:, 'y') = []; V = T; V(:, 2) = []; isequal(U, V) && width(U) == 1");
  yes("U = T; U(1, :) = []; isequal(U.x, 2) && isequal(U.y, {'b'})");
  yes("U = T; U{1, 1} = 5; U{:, 'x'} = U{:, 'x'} * 2; isequal(U.x, [10; 4])");
  yes("U = T; U(3, :) = {3, 'c'}; U(1, :) = U(2, :); isequal(U.x, [2; 2; 3]) && isequal(U.y, {'b'; 'b'; 'c'})");
  yes("U = T; U(1, 'x') = {9}; U.y{2} = 'zz'; isequal(U.x, [9; 2]) && isequal(U.y, {'a'; 'zz'})");
  // A new row in one variable: the others get elements without a value.
  yes("U = table(x, y, datetime(2024, 1, x), [\"a\"; \"b\"]); U(4, 'x') = {7}; isequal(U.x, [1; 2; 0; 7]) && "
      "isequal(size(U), [4 4]) && isnat(U.Var3(4)) && isempty(U.y{3})");
  yes("U = table([1 2; 3 4], x); U{:, :} = [5 6 7; 8 9 10]; isequal(U.Var1, [5 6; 8 9]) && isequal(U.x, [7; 10])");
  yes("U = table([1 2; 3 4], x); U{2, 1}(2) = 0; isequal(U.Var1, [1 2; 3 0])");
  yes("U = T; U.Properties.RowNames = {'r', 's'}; U('s', :) = {5, 'q'}; U{'r', 'x'} = 4; isequal(U.x, [4; 5])");
  yes("U = T; U.(1) = [8; 9]; U.(1)(2) = 7; isequal(U.x, [8; 7]) && isequal(T.(2), y) && isequal(T.('y'){2}, 'b')");
  EXPECT_NE(errorOf("T.(3)"), "");
  EXPECT_NE(errorOf("s = struct('a', 1); s.(1)"), "");
  yes("U = table(x, 'RowNames', {'r', 's'}); U(3, :) = {5}; isequal(U.Properties.RowNames, {'r'; 's'; 'Row3'})");
  yes("s.t = T; s.t{1, 'x'} = 8; s.t(2, :) = []; isequal(s.t.x, 8)");
  for (const char* s : {"T(1, :) = 5;", "T(1, :) = {5};", "T(1, 1) = [];", "T{1, :} = [1 2 3];", "T.x = [1; 2; 3];",
                        "T(:, 'q')", "T.q = []; T(1) = 3;", "T{1} = 3;"})
    EXPECT_NE(errorOf(s), "") << s;
}

TEST_F(Tables, Concatenation) {
  yes("U = [T; T]; isequal(U.x, [1; 2; 1; 2]) && isequal([T table([5; 6], 'VariableNames', {'n'})].n, [5; 6])");
  yes("isequal([table(); T], T) && isequal([T, table()], T) && isequal(cat(1, [], T), T) && isequal(size([table(); "
      "table()]), [0 0])");
  yes("U = table(x, 'RowNames', {'r', 's'}); V = table(x, 'RowNames', {'t', 'u'}); isequal([U; V]('t', :).x, 1)");
  yes("U = [table(x, 'RowNames', {'r', 's'}), T(:, 'y')]; isequal(U.Properties.RowNames, {'r'; 's'})");
  EXPECT_NE(errorOf("[T table(x)]"), "");
  EXPECT_NE(errorOf("[T 5]"), "");
}

TEST_F(Tables, Display) {
  EXPECT_EQ(shown("T"),
            "T =\n\n  2\xc3\x97"
            "2 table\n\n    x    y\n    _    _____\n    1    {'a'}\n    2    {'b'}\n\n");
  EXPECT_EQ(shown("disp(table([1.5; 20], [\"p\"; \"q\"], [true; false], 'RowNames', {'r', 'row2'}))"),
            "            Var1       Var2    Var3\n            _______    ____    ____\n"
            "    r        1.5000    \"p\"     1\n    row2    20.0000    \"q\"     0\n");
  EXPECT_EQ(shown("U = table()"),
            "U =\n\n  0\xc3\x97"
            "0 empty table\n\n");
  EXPECT_NE(shown("table(datetime(2024, 1, 1), categorical({'q'}), {[1 2]}, struct('a', 1), 3 + 4i, sparse(2), 'abc')"),
            "");
}

TEST_F(Tables, Conversions) {
  yes("isequal(table2cell(T), {1 'a'; 2 'b'}) && isequal(table2cell(table([1 2; 3 4])), {[1 2]; [3 4]})");
  yes("s = table2struct(T); isequal(size(s), [2 1]) && isequal(s(2), struct('x', 2, 'y', 'b'))");
  yes("s = table2struct(T, 'ToScalar', true); isequal(s.x, x) && isequal(s.y, y)");
  yes("isequal(struct2table(table2struct(T)), T) && isequal(struct2table(table2struct(T, 'ToScalar', true)), T)");
  yes("isequal(size(struct2table(struct('a', [1 2 3], 'b', 'xy'))), [1 2]) && isequal(size(struct2table(struct([]))), "
      "[0 0])");
  yes("U = struct2table(struct('a', [1; 2], 'b', 3), 'AsArray', true); isequal(U.a, {[1; 2]}) && U.b == 3");
  yes("U = struct2table(struct('a', {1, [2 3]})); isequal(U.a, {1; [2 3]})");
  yes("U = cell2table({1i, 'a'; 2, 'b'}, 'VariableNames', {'n', 's'}, 'RowNames', {'p', 'q'}); isequal(U.n, [1i; 2]) "
      "&& "
      "isequal(U.s, {'a'; 'b'}) && isequal(U('q', :).n, 2)");
  yes("U = cell2table({[1 2], true, \"p\"; [3 4], false, \"q\"}); isequal(U.Var1, [1 2; 3 4]) && islogical(U.Var2) && "
      "isstring(U.Var3)");
  yes("U = cell2table({uint16(7); uint16(9)}); isequal(U.Var1, uint16([7; 9])) && iscell(cell2table({1; "
      "int8(2)}).Var1)");
  yes("isequal(array2table([1 2]).Properties.VariableNames, {'Var1', 'Var2'}) && isequal(table2array(-table(x)), -x)");
  yes("isequal(T.uplus(), T) && istabular(T) && ~istabular(x) && isa(T, 'tabular') && ~istimetable(T)");
}

TEST_F(Tables, RowsAndVariables) {
  yes("isequal(head((1:20)'), (1:8)') && isequal(tail((1:20)', 3), [18; 19; 20]) && isequal(head(T, 1), T(1, :))");
  yes("isequal(size(head(rand(4, 2, 3), 2)), [2 2 3]) && isequal(tail(T, 0), T([], :)) && isequal(head(T, 9), T)");
  yes("isequal(removevars(T, 'x'), T(:, 'y')) && isequal(removevars(T, [true false]), T(:, 2))");
  yes("isequal(renamevars(T, {'y'}, {'q'}).Properties.VariableNames, {'x', 'q'}) && isequal(renamevars(T, 1, 'p').p, "
      "x)");
  yes("U = varfun(@mean, table(x, [3; 4])); isequal(U.mean_x, 1.5) && isequal(U.mean_Var2, 3.5)");
  yes("isequal(varfun(@isnumeric, T, 'OutputFormat', 'uniform'), [true false])");
  yes("isequal(varfun(@(v) v + 1, T, 'InputVariables', 'x').Fun_x, [2; 3])");
  q.in.eval("U = table([2; 1; 2], {'c'; 'a'; 'b'}, 'RowNames', {'z', 'y', 'x'});");
  yes("[V, k] = sortrows(U); isequal(k, [2; 3; 1]) && isequal(V.Properties.RowNames, {'y'; 'x'; 'z'})");
  yes("[~, k] = sortrows(U, {'Var1', 'Var2'}, {'descend', 'ascend'}); isequal(k, [3; 1; 2])");
  yes("[~, k] = sortrows(U, 'Var2', 'descend'); [~, m] = sortrows(U, -2); isequal(k, [1; 3; 2]) && isequal(k, m)");
  yes("[~, k] = sortrows(U, 'RowNames'); isequal(k, [3; 2; 1])");
  yes("[V, i, j] = unique([T; T]); isequal(V, T) && isequal(i, [1; 2]) && isequal(j, [1; 2; 1; 2])");
  yes("sortrows([3 1; 1 2]) == [1 2; 3 1]; all(ans(:))");
  for (const char* s : {"removevars(T, 'q')", "renamevars(T, 'x', {'a', 'b'})", "head(T, -1)",
                        "varfun(@size, T, 'OutputFormat', 'uniform')"})
    EXPECT_NE(errorOf(s), "") << s;
}

TEST_F(Tables, Groups) {
  yes("[n, g, p] = groupcounts([2; NaN; 2; 1]); isequaln([n g p], [1 1 25; 2 2 50; 1 NaN 25])");
  yes("[n, g] = groupcounts({'b'; 'a'; 'b'}); isequal(n, [1; 2]) && isequal(g, {'a'; 'b'})");
  yes("[n, g] = groupcounts([1; 2; 3; 4], 2); isequal(n, [2; 2]) && isequal(g, [\"[1, 2.5)\"; \"[2.5, 4]\"])");
  yes("n = groupcounts([1; 5], [0 2 4 6]); isequal(n, [1; 1]) && isequal(groupcounts([1; 5], [0 2 4 6], "
      "'IncludeEmptyGroups', true), [1; 0; 1])");
  yes("isequal(groupcounts([0; 2], [0 1 2 3], 'IncludedEdge', 'right', 'IncludeEmptyGroups', true), [1; 1; 0])");
  yes("b = uint64(9007199254740992); [n, k] = groupcounts([b; b + 1; b]); isequal(n, [2; 1]) && isequal(k, [b; b + "
      "1])");
  yes("[b, g, n] = groupsummary([1; 2; NaN], [1; 1; 2], 'mean'); isequaln(b, [1.5; NaN]) && isequal(n, [2; 1])");
  yes("isequal(groupsummary([1 2; 3 4; 5 6], [1; 1; 2], 'sum'), [4 6; 5 6])");
  yes("isequal(groupsummary([1; 2; 4], [1; 1; 2], @(v) max(v) - min(v)), [1; 0]) && isequal(groupsummary([5; 6], [1; "
      "2], 'none', 'max'), [5; 6])");
  q.in.eval("G = table([1; 1; 2], [3; 4; 5], [7; 7; 8], {'p'; 'q'; 'r'}, 'VariableNames', {'g', 'v', 'w', 's'});");
  yes("R = groupsummary(G, 'g', {'mean', 'max'}); isequal(R.Properties.VariableNames, {'g', 'GroupCount', 'mean_v', "
      "'max_v', 'mean_w', 'max_w'}) && isequal(R.mean_v, [3.5; 5])");
  yes("R = groupsummary(G, {'g', 'w'}, 'sum', 'v'); isequal(R.sum_v, [7; 5]) && isequal(R.w, [7; 8]) && "
      "isequal(groupsummary(G, 'g').GroupCount, [2; 1])");
  yes("R = groupcounts(G, 'g'); isequal(R.GroupCount, [2; 1]) && max(abs(R.Percent - [200; 100] / 3)) < 1e-12");
  yes("c = categorical({'u'; 'v'; 'u'}); R = groupsummary(table(c, x([1 2 2])), 'c', 'sum'); isequal(R.sum_Var2, [3; "
      "2])");
  EXPECT_NE(errorOf("groupsummary([1; 2], [1; 2], 'foo')"), "");
}

TEST_F(Tables, MissingValues) {
  yes("isequal(fillmissing([NaN; 1; NaN; 3; NaN], 'linear'), [1; 1; 2; 3; 3])");
  yes("isequal(fillmissing([NaN; 1; NaN; 3; NaN], 'nearest'), [1; 1; 1; 3; 3])");
  yes("isequaln(fillmissing([NaN; 1; NaN; 3; NaN], 'next'), [1; 1; 3; 3; NaN]) && isequal(fillmissing([1 NaN 3 NaN], "
      "'previous'), [1 1 3 3])");
  yes("isequal(fillmissing([1 NaN; NaN 4], 'constant', [7 8]), [1 8; 7 4]) && isequal(fillmissing([1 NaN 3; 4 5 6], "
      "'linear', 2), [1 2 3; 4 5 6])");
  yes("[F, m] = fillmissing(table([1; NaN], [NaN; 2], y), 'constant', 0); isequal(F.Var1, [1; 0]) && isequal(m, [false "
      "true false; true false false])");
  yes("isequal(fillmissing({'a', '', 'b'}, 'constant', 'q'), {'a', 'q', 'b'})");
  yes("[b, m] = rmmissing([1 NaN 2]); isequal(b, [1 2]) && isequal(m, [false true false])");
  yes("isequal(rmmissing([1 2; NaN 3; 4 5]), [1 2; 4 5]) && isequal(rmmissing([1 2; NaN 3; 4 5], 2), [2; 3; 5])");
  yes("U = table([1; NaN; 3], {'a'; 'b'; ''}); isequal(size(rmmissing(U)), [1 2]) && isequal(ismissing(U), [false "
      "false; true false; false true])");
  yes("isequaln(standardizeMissing([1 -99], -99), [1 NaN]) && isequal(standardizeMissing({'a', 'n/a'}, 'n/a'), {'a', "
      "''})");
  yes("isequaln(standardizeMissing(table([1; -9], {'-'; 'b'}), {-9, '-'}).Var1, [1; NaN])");
}

TEST_F(Tables, Files) {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / ("el_tables_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(dir);
  q.in.setVar("f", Array::chars((dir / "t.tsv").string()));
  std::ofstream(dir / "t.tsv") << "onset\tkind\tvalue\n1.5\tn/a\t007\nn/a\tgo\t12\n";
  yes("U = readtable(f, 'Delimiter', 'tab', 'FileType', 'text', 'TreatAsEmpty', 'n/a', 'ReadVariableNames', true); "
      "isequaln(U.onset, [1.5; NaN]) && isequal(U.kind, {''; 'go'}) && isequal(U.value, [7; 12])");
  yes("isequal(size(readtable(f, 'Delimiter', '\\t', 'TreatAsEmpty', 'n/a', 'MissingRule', 'omitrow')), [0 3])");
  yes("o = detectImportOptions(f, 'filetype', 'text', 'Delimiter', {'\\t'}); isequal(o.VariableNames, {'onset', "
      "'kind', 'value'})");
  yes("o = setvartype(o, 'value', 'char'); o = setvartype(o, 'onset', 'double'); U = readtable(f, o); isequal(U.value, "
      "{'007'; '12'}) && "
      "isequaln(U.onset, [1.5; NaN])");
  std::ofstream(dir / "t.tsv") << "# text\na ; b\n1  ;2\n";
  yes("U = readtable(f, 'Delimiter', {';' ' ' '\\t'}, 'ConsecutiveDelimitersRule', 'join', 'HeaderLines', 1); "
      "isequal(U.a, 1) && isequal(U.b, 2)");
  yes("writetable(T, f, 'Delimiter', 'tab'); isequal(readtable(f), T)");
  yes("U = table(x, 'RowNames', {'r', 's'}); save(f, 'U', '-mat'); w = load(f, '-mat'); isequal(w.U, U)");
  std::filesystem::remove_all(dir);
}

}  // namespace

// The results are those of RunMat, except that the display shows the times, and that rows can be sorted and stacked.
TEST(Interp, Timetables) {
  Classes c;
  c("TT = timetable(seconds([1; 2]), [10; 20], 'VariableNames', {'x'});");
  expectTrue(
      c,
      {
          "istimetable(TT) && ~istable(TT) && istabular(TT) && isa(TT, 'tabular') && strcmp(class(TT), 'timetable') && "
          "isequal(size(TT), [2 1])",
          "isequal(TT.Time, seconds([1; 2])) && isequal(TT.x, [10; 20]) && isequal(TT{:, 1}, [10; 20]) && "
          "isequal(TT.Properties.RowTimes, TT.Time) && strcmp(TT.Properties.DimensionNames{1}, 'Time')",
          "A = TT(2, :); istimetable(A) && A.x == 20 && A.Time == seconds(2) && istabular(TT([], :)) && "
          "isequal(TT(seconds(2), :), A) && isequal(head(TT, 1).Time, seconds(1))",
          "A = [TT; TT]; istimetable(A) && height(A) == 4 && isequal(A.Time, seconds([1; 2; 1; 2])) && "
          "isequal(sortrows(A).x, [10; 10; 20; 20])",
          "A = TT; A.y = [5; 6]; A.Time = seconds([3; 4]); isequal(A.Properties.VariableNames, {'x', 'y'}) && "
          "isequal(A.Time, seconds([3; 4])) && isequal(TT.Time, seconds([1; 2]))",
          "isequal(timetable([10; 20], 'SampleRate', 2).Time, seconds([0; 0.5])) && isequal(timetable([10; 20], "
          "'TimeStep', "
          "seconds(3), 'StartTime', seconds(1)).Time, seconds([1; 4]))",
          "T = timetable2table(TT); istable(T) && isequal(T.Properties.VariableNames, {'Time', 'x'}) && "
          "isequal(timetable2table(TT, 'ConvertRowTimes', false).Properties.VariableNames, {'x'})",
          "A = table2timetable(table(seconds([1; 2]), [3; 4], 'VariableNames', {'t', 'v'})); isequal(A.t, seconds([1; "
          "2])) && "
          "isequal(A.Properties.VariableNames, {'v'})",
          "A = array2timetable(int8([-128 127]), 'SampleRate', 2); isequal(table2array(timetable2table(A, "
          "'ConvertRowTimes', false)), int8([-128 127]))",
          "A = timetable(datetime(2024, 1, 2:-1:1)', {'a'; 'b'}); isequal(sortrows(A).Var1, {'b'; 'a'})",
          "isequal(superclasses(TT), {'tabular'}) && isequal(superclasses(table(1)), {'tabular'})",
          "A = TT; A(2, :) = {7}; isequal(A.x, [10; 7]) && isequal(A.Time, TT.Time)",
      });
  EXPECT_EQ(c("timetable(seconds([1; 2]), [1; 2; 3])"), "error Eigenkleid:timetable:IncorrectNumberOfRowTimes");
  EXPECT_EQ(c("TT(4, :) = {7};"), "error Eigenkleid:timetable:NoRowTimes");
  EXPECT_EQ(c("[TT; table(1)]"), "error Eigenkleid:table:concat");
  EXPECT_EQ(c("istabular(1) || istabular({TT})"), "logical 1x1 0");
}

// The COBRA Toolbox fills new variables of a table in a loop.
TEST(Interp, ElementsOfNewTableVariables) {
  Classes c;
  expectTrue(c,
             {
                 "T = table([5; 6; 7]); T.n(1) = 4; isequal(T.n, [4; 0; 0])",
                 "T.n(2) = 1; T.c(1) = {'x'}; T.c(3) = {'z'}; isequal(T.n, [4; 1; 0]) && isequal(T.c, {'x'; []; 'z'})",
                 "T.v(2) = 9; isequal(T.v, [0; 9; 0])",
                 "T.w(2, :) = [1 2]; isequal(T.w, [0 0; 1 2; 0 0])",
                 "T.s(1) = \"a\"; isequal(T.s, [\"a\"; \"\"; \"\"])",
             });
  EXPECT_EQ(c("T.q(4) = 1;").substr(0, 5), "error");
}
