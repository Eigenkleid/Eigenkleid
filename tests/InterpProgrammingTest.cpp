// Interpreter<Config>: linear, integer and quadratic programs. The optima are known, or the test checks the optimality
// conditions, which prove an optimum of a convex problem.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/IntegerProgram.h"
#include "Eigenkleid/Simplex.h"
#include "InterpTest.h"

namespace {

using Simplex = Eigenkleid::internal::Simplex;

constexpr const char helpers[] = R"(
function ok = el_near(a, b), ok = isequal(size(a), size(b)) && all(abs(a(:) - b(:)) <= 1e-9 * (1 + abs(b(:)))); end
% The optimality conditions of min x' * H * x / 2 + c' * x.
function ok = el_optimal(H, c, A, b, Aeq, beq, lb, ub, x, l)
  n = numel(x); if isempty(lb), lb = -inf(n, 1); end, if isempty(ub), ub = inf(n, 1); end, if isempty(A), A = zeros(0, n); b = zeros(0, 1); end, if isempty(Aeq), Aeq = zeros(0, n); beq = zeros(0, 1); end
  r = H * x + c + A' * l.ineqlin + Aeq' * l.eqlin - l.lower + l.upper; lo = isfinite(lb); hi = isfinite(ub);
  ok = norm(r, inf) < 1e-8 && all(A * x <= b + 1e-9) && all(abs(Aeq * x - beq) < 1e-9) && all(x >= lb - 1e-9 & x <= ub + 1e-9) && all([l.ineqlin; l.lower; l.upper] >= 0);
  ok = ok && all(abs(l.ineqlin .* (A * x - b)) < 1e-8) && all(abs(l.lower(lo) .* (x(lo) - lb(lo))) < 1e-8) && all(abs(l.upper(hi) .* (x(hi) - ub(hi))) < 1e-8) && ~any(l.lower(~lo)) && ~any(l.upper(~hi));
end
function [f, g] = el_steep(x), f = (x - 1)^2; g = 2 * (x - 1) / (x > 2); end
)";

struct Programs : ::testing::Test {
  Quiet q;
  void SetUp() override { q.in.eval(std::string(helpers) + "\no = optimoptions('linprog', 'Display', 'off');"); }
  void yes(const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; }
  std::string errorOf(const std::string& code) {
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return "";
  }
};

TEST_F(Programs, LinearWithKnownOptimum) {
  yes("[x, f, k, out, l] = linprog([-1; -1/3], [1 1; 1 1/4; 1 -1; -1/4 -1; -1 -1; -1 1], [2; 1; 2; 1; -1; 2], [], [], "
      "[], "
      "[], o); el_near(x, [2/3; 4/3]) && el_near(f, -10/9) && k == 1 && el_near(l.ineqlin, [1/9; 8/9; 0; 0; 0; 0])");
  // An equation, a free variable, a variable that is fixed, and bounds for the first variables only.
  yes("[x, f, k, out, l] = linprog([1 2 -1 0], [1 1 1 0], 10, [1 -1 0 1], 1, [0 -Inf 3 2], [Inf Inf 3], o); "
      "k == 1 && el_optimal(0, [1; 2; -1; 0], [1 1 1 0], 10, [1 -1 0 1], 1, [0; -Inf; 3; 2], [Inf; Inf; 3; Inf], x, "
      "l)");
  yes("[x, f, k] = linprog([1; -2; 0], [], [], [], [], [-1; -1; -1], [4; 5; 6], o); isequal(x(1:2), [-1; 5]) && f == "
      "-11 && "
      "k == 1");
  // Sparse matrices, a start point, a problem structure and options of optimset.
  yes("A = sparse([1 1; 1 0]); p = struct('f', [-1; -2], 'Aineq', A, 'bineq', [4; 3], 'lb', [0; 0], 'solver', "
      "'linprog', "
      "'options', optimset('Display', 'off')); el_near(linprog(p), [0; 4]) && el_near(linprog([-1; -2], A, [4; 3], [], "
      "[], "
      "[0; 0], [], [1; 1], optimset('Display', 'off')), [0; 4])");
}

// The first problem is the usual example (after Beale) of a problem on which a simplex method can cycle.
TEST_F(Programs, DegenerateLinear) {
  yes("A = [1/4 -60 -1/25 9; 1/2 -90 -1/50 3; 0 0 1 0]; [x, f, k] = linprog([-3/4 150 -1/50 6], A, [0; 0; 1], [], [], "
      "zeros(4, 1), [], o); k == 1 && el_near(f, -1/20)");
  // Many equal vertices: an assignment problem, whose optimum is the smallest sum over the permutations.
  yes("C = mod((1:6)' * (3:8) + (1:6)'.^2, 11); P = perms(1:6); s = zeros(size(P, 1), 1); for j = 1:6, s = s + C(j, "
      "P(:, "
      "j))'; end, Aeq = [kron(ones(1, 6), eye(6)); kron(eye(6), ones(1, 6))]; [x, f, k] = linprog(C(:), [], [], Aeq, "
      "ones(12, 1), zeros(36, 1), [], o); k == 1 && el_near(f, min(s)) && el_near(x, round(x))");
  // The rows depend on each other.
  yes("[x, f, k] = linprog([1; 1], [], [], [1 2; 2 4; 3 6], [3; 6; 9], [0; 0], [], o); k == 1 && el_near(x, [0; 1.5])");
  // The cube of Klee and Minty: a simplex method can visit all of its 2^n vertices.
  yes("n = 8; A = eye(n); for j = 1:n, A(j, 1:j-1) = 2 * 10.^(j-1:-1:1); end, [x, f, k] = linprog(-10.^(n-1:-1:0), A, "
      "100.^(0:n-1), [], [], zeros(n, 1), [], o); k == 1 && el_near(f, -100^(n-1))");
}

TEST_F(Programs, ProblemsWithoutSolution) {
  yes("[x, f, k, out, l] = linprog(1, [], [], [], [], 2, 1, o); isequal(x, []) && isequal(f, []) && k == -2 && "
      "ischar(out.message) && isempty(l.lower)");
  yes("[x, f, k] = linprog([1; 1], [1 1; -1 -1], [1; -3], [], [], [], [], o); k == -2 && isempty(x)");
  // A row that is a rounding error beside the other rows, and that no point breaks by more than the tolerance, is no
  // limit. CORA makes such rows; with x(2) = 0 there is no solution. In small units the same row counts.
  yes("A = [1 1; -1 -1; 0 1e-9]; [x, f, k] = linprog([1; 0], A, [2; -1; 0], [], [], [0; 0], [1; 1], o); k == 1 && "
      "el_near(x, [0; 1]) && intlinprog([1; 0], 2, A, [2; -1; 0], [], [], [0; 0], [0.5; 1], optimoptions('intlinprog', "
      "'Display', 'off'))(2) == 1");
  yes("[x, f, k] = linprog(-1, 1, 1e-9, [], [], 0, 5e-9, o); k == 1 && abs(x - 1e-9) < 1e-15");
  yes("[x, f, k] = linprog([0; 0], [], [], [1 1; 1 1], [1; 2], [], [], o); k == -2");
  yes("[x, f, k] = linprog([-1; 0], [-1 1], 1, [], [], [0; 0], [], o); k == -3 && isempty(x)");
  yes("[x, f, k] = linprog([1; 1], [], [], [], [], [], [5; 5], o); k == -3");
  // Without a feasible point it does not matter that the costs fall without end.
  yes("[x, f, k] = linprog([-1; 0], [0 1; 0 -1], [1; -2], [], [], [0; 0], [], o); k == -2");
  yes("[x, f, k] = linprog([-1; -2; -3], magic(3), [1; 2; 3], [], [], zeros(3, 1), [], optimset('Display', 'off', "
      "'MaxIter', "
      "0)); k == 0");
  yes("[x, f, k] = quadprog(eye(2), [1; 1], [1 1; -1 -1], [1; -3], [], [], [], [], [], o); k == -2 && isempty(x)");
  yes("[x, f, k] = quadprog([1 0; 0 0], [0; -1], [], [], [], [], [], [], [], o); k == -3");
  yes("[x, f, k] = quadprog([1 0; 0 -1], [0; 0], [], [], [], [], [-1; -1], [1; 1], [], o); k == -6");
}

TEST_F(Programs, IntegerWithKnownOptimum) {
  // A knapsack: the items 2, 3 and 4 fill it. The first two have the best ratios, but leave a part empty.
  yes("c = -[8 11 6 4]; w = [5 7 4 3]; [x, f, k, out] = intlinprog(c, 1:4, w, 14, [], [], zeros(4, 1), ones(4, 1), o); "
      "isequal(x, [0; 1; 1; 1]) && f == -21 && k == 1 && out.relativegap == 0 && out.absolutegap == 0 && "
      "out.constrviolation == 0 && out.numfeaspoints > 0 && out.numnodes > 0");
  // One variable can have parts of a whole number, and the bounds of the others are not whole.
  yes("[x, f, k] = intlinprog([-1; -2; -1], [1 3], [2 2 1], 7.5, [], [], [0; 0; 0.5], [1.7; 10; 2.9], o); el_near(x, "
      "[0; 2.75; 2]) && el_near(f, -7.5) && k == 1");
  // An equation, a negative range, no integer variables, and a problem structure with sparse matrices.
  yes("[x, f, k] = intlinprog([3; 5], [1; 2], [], [], [2 7], 1, [-10; -10], [10; 10], o); isequal(x, [-10; 3]) && f == "
      "-15");
  yes("[x, f, k] = intlinprog([-1; -1/3], [], [1 1; 1 1/4; 1 -1; -1/4 -1; -1 -1; -1 1], [2; 1; 2; 1; -1; 2], [], [], "
      "[], [], o); el_near(x, [2/3; 4/3]) && k == 1");
  yes("p = struct('f', [-5; -4], 'intcon', [1 2], 'Aineq', sparse([6 4; 1 2]), 'bineq', [24; 6], 'lb', [0; 0], "
      "'solver', 'intlinprog', 'options', optimoptions('intlinprog', 'Display', 'off')); [x, f] = intlinprog(p); "
      "isequal(x, [4; 0]) && f == -20");
  // A start point, which is used when it is a solution.
  for (const char* x0 : {"[3; 1]", "[9; 9]", "[0.5; 0.5]"})
    yes("[x, f, k] = intlinprog([-5; -4], 1:2, [6 4; 1 2], [24; 6], [], [], [0; 0], [], " + std::string(x0) +
        ", o); f == -20 && k == 1");
}

// Elements that are only rounding errors, as cuts of semidefinite programs have them, do not change the scaling.
TEST_F(Programs, MatricesWithRoundingErrors) {
  yes("good = 0; for t = 1:20, rand('twister', t); m = 40; n = 25; A = round(10 * rand(m, n) - 3) .* (rand(m, n) < "
      "0.4); b = A * ones(n, 1) + 5 * rand(m, 1); c = -rand(n, 1); N = A + 1e-33 * (A == 0) .* rand(m, n); lo = "
      "zeros(n, 1); hi = 3 * ones(n, 1); [x, f, k] = linprog(c, A, b, [], [], lo, hi, o); [y, g, j] = linprog(c, N, b, "
      "[], [], lo, hi, o); [u, v, i] = intlinprog(c, 1:n, N, b, [], [], lo, hi, o); [~, w] = intlinprog(c, 1:n, A, b, "
      "[], [], lo, hi, o); good = good + (k == 1 && j == 1 && i == 1 && abs(f - g) < 1e-9 && abs(v - w) < 1e-9); end, "
      "good == 20");
  // Elements of very different sizes are still scaled.
  yes("[x, f, k] = linprog([-1e9; -1e-9], [1e9 1e-9; 2e9 1e-9], [3; 4], [], [], [0; 0], [], o); k == 1 && abs(f + 3) < "
      "1e-9");
}

// The optimum of small problems is the best one of all points.
TEST_F(Programs, IntegerAgainstEnumeration) {
  yes("[a, b, c, d] = ndgrid(0:3); X = [a(:) b(:) c(:) d(:)]'; good = 0; none = 0; for t = 1:60, A = mod((1:3)' * "
      "(t:t+3) "
      "+ t * [3 1 4 1; 5 9 2 6; 5 3 5 8], 13) - 4; r = mod(t * [7; 11; 5], 17) - 5; f = mod(t * [3 5 7 11], 19) - 9; v "
      "= "
      "f * X; v = v(all(A * X <= r, 1)); [x, w, k] = intlinprog(f, 1:4, A, r, [], [], zeros(4, 1), 3 * ones(4, 1), o); "
      "if "
      "isempty(v), none = none + 1; good = good + (k == -2 && isempty(x)); else, good = good + (k == 1 && w == min(v) "
      "&& "
      "all(A * x <= r) && isequal(x, round(x))); end, end, good == 60 && none > 0 && none < 50");
  // Costs that are not whole numbers, and two variables without this condition.
  yes("good = 0; for t = 1:20, A = mod((1:3)' * (t:t+3) + t, 11) + 1; r = [20; 25; 30]; f = -(mod(t * [3 5 7 11], 19) "
      "+ "
      "1) / 7; lb = zeros(4, 1); ub = 3 * ones(4, 1); [x, w, k] = intlinprog(f, [2 4], A, r, [], [], lb, ub, o); m = "
      "inf; "
      "for i = 0:3, for j = 0:3, [~, z, q] = linprog(f, A, r, [], [], [0; i; 0; j], [3; i; 3; j], o); if q == 1, m = "
      "min(m, z); end, end, end, good = good + (k == 1 && abs(w - m) < 1e-5); end, good == 20");
}

TEST_F(Programs, IntegerWithoutSolution) {
  // The linear program has solutions, but no whole number is between the bounds or satisfies the equation.
  yes("[x, f, k, out] = intlinprog(1, 1, [], [], [], [], 0.2, 0.8, o); isempty(x) && isempty(f) && k == -2 && "
      "ischar(out.message)");
  yes("[x, f, k] = intlinprog([1; 1], 1:2, [], [], [2 4], 7, [0; 0], [9; 9], o); k == -2 && isempty(x)");
  yes("[x, f, k] = intlinprog([1; 1], 1, [1 1], -1, [], [], [0; 0], [], o); k == -2");
  yes("[x, f, k] = intlinprog([-1; 0], 1, [1 -1], 1, [], [], [0; 0], [], o); k == -3 && isempty(x)");
}

// A value that is almost whole is not enough when a large factor makes the difference important.
TEST_F(Programs, IntegerWithLargeFactor) {
  yes("[x, f, k] = intlinprog([0; 1], 2, [1 -1e8], 0, [], [], [5; 0], [10; 1], o); f == 1 && k == 1 && x(2) == 1");
}

// Integer variables without bounds: equations that hold for no whole numbers, and optima that rounding of a row proves.
TEST_F(Programs, IntegerWithoutBounds) {
  q.in.eval("tic; I = inf(3, 1);");
  yes("[x, f, k] = intlinprog([0; 0], 1:2, [], [], [3 3], 1, [-Inf; -Inf], [Inf; Inf], o); k == -2 && isempty(x)");
  yes("[x, f, k, out] = intlinprog([0; -1; 0], 1:3, [], [], [3 -1 3], 0, [-Inf; 0; -Inf], [Inf; 4; Inf], o); k == 1 && "
      "f "
      "== -3 && x(2) == 3 && 3 * (x(1) + x(3)) == 3 && out.absolutegap == 0");
  // Inequalities, coefficients that are not whole, two equations of which only the sum has no solution.
  yes("[~, ~, k] = intlinprog([1; 1], 1:2, [3 3; -3 -3], [2; -1], [], [], [], [], o); k == -2");
  yes("[~, ~, k] = intlinprog([0; 0], 1:2, [], [], [0.5 0.25], 0.3, [], [], o); k == -2");
  yes("[~, ~, k] = intlinprog([0; 0; 0], 1:3, [], [], [1 1 0; 1 -1 2], [0; 1], [], [], o); k == -2");
  yes("[x, f, k] = intlinprog([1; 1], 1:2, [], [], [4 6; 1 1], [2; 5], [], [], o); isequal(x, [14; -9]) && f == 5 && k "
      "== 1");
  // Without a least value: -3 only when there is a solution.
  yes("[~, ~, k] = intlinprog([-1; 0], 1:2, [], [], [3 3], 1, [], [], o); k == -2");
  yes("[x, ~, k] = intlinprog([-1; 0], 1:2, [], [], [3 2], 1, [], [], o); k == -3 && isempty(x)");
  // The continuous variable is in two equations: 2 * x(2) + 2 * x(3) = 1 is left for the integer ones.
  yes("[~, ~, k] = intlinprog([1; 0; 0], 2:3, [], [], [1 1 3; 1 -1 1], [2; 1], [], [], o); k == -2");
  yes("[x, f, k] = intlinprog([-1; 0; 0], 2:3, [], [], [-4 -2 -4], 9, [], [2; Inf; Inf], o); k == 1 && abs(f + 1.75) < "
      "1e-9 && isequal(x(2:3), round(x(2:3))) && abs([-4 -2 -4] * x - 9) < 1e-9");
  // Wide bounds are as bad as none.
  yes("[~, ~, k] = intlinprog([0; 0; 0], 1:3, [], [], [1 1 0; 1 -1 2], [1000000; 999999], zeros(3, 1), 1e6 * ones(3, "
      "1), "
      "o); k == -2");
  // 89643481 is the largest number that is not a sum of these three (shortest paths modulo 12223 show it).
  q.in.eval(
      "coins = @(b) intlinprog([1; 1; 1], 1:3, [], [], [12223 12224 36674], b, zeros(3, 1), 1e7 * ones(3, 1), o);");
  yes("[~, ~, k] = coins(89643481); k == -2");
  yes("[x, f, k] = coins(89643482); k == 1 && isequal(x, [7334; 0; 0]) && f == 7334");
  yes("k = 16; E = [2 * eye(k) + diag(ones(k - 1, 1), 1), 3 * eye(k)]; e = 1000 + (1:k)'; [x, f, k] = "
      "intlinprog(ones(32, "
      "1), 1:32, [], [], E, e, zeros(32, 1), [], o); k == 1 && f == 5379 && isequal(E * x, e)");
  yes("toc < 20");
}

TEST_F(Programs, IntegerLimitsAndGap) {
  q.in.eval(
      "n = 18; w = mod((1:n) * 37, 61) + 20; v = w + mod((1:n) * 17, 7) / 10; "
      "s = @(varargin) intlinprog(-v, 1:n, w, 400.5, [], [], zeros(n, 1), ones(n, 1), varargin{:}); "
      "[xb, fb, kb, ob] = s(o);");
  yes("kb == 1 && w * xb <= 400.5 && ob.relativegap <= 1e-6");
  // The search ends early with a solution, or without one.
  yes("[x, f, k, out] = s(optimoptions('intlinprog', 'Display', 'off', 'MaxNodes', 3)); k == 2 && w * x <= 400.5 && f "
      ">= "
      "fb && out.absolutegap >= f - fb - 1e-9");
  yes("[x, f, k, out] = intlinprog([0; 0; 0], 1:3, [], [], [1 1 0; 1 -1 2], [3; 2], zeros(3, 1), 9 * ones(3, 1), "
      "optimset('Display', 'off', 'MaxTime', 0)); k == 0 && isempty(x) && isempty(f) && isempty(out.relativegap)");
  // A larger gap gives a solution within this gap, and the reported gap is a true bound.
  for (const char* names : {"'RelativeGapTolerance', 0.02", "'TolGapRel', 0.02", "'AbsoluteGapTolerance', 5"})
    yes("[x, f, k, out] = s(struct('Display', 'off', " + std::string(names) +
        ")); k == 1 && f >= fb - 1e-9 && f - fb <= out.absolutegap + 1e-6 && out.numnodes <= ob.numnodes");
}

TEST_F(Programs, IntegerErrors) {
  EXPECT_EQ(errorOf("intlinprog([1; 2], 3, [1 1], 1)"), "Eigenkleid:intlinprog:badInput");
  EXPECT_EQ(errorOf("intlinprog([1; 2], 1.5, [1 1], 1)"), "Eigenkleid:intlinprog:badInput");
  EXPECT_EQ(errorOf("intlinprog([1; 2], [1 1], [1 1], 1)"), "Eigenkleid:intlinprog:badInput");
  EXPECT_EQ(errorOf("intlinprog([1; Inf], 1, [1 1], 1)"), "Eigenkleid:intlinprog:badInput");
  EXPECT_EQ(errorOf("intlinprog([1; 2], 1, [1 1], 1, [], [], [], [], [1 2 3], o)"), "Eigenkleid:intlinprog:badInput");
  EXPECT_EQ(errorOf("intlinprog([1; 2], 1)"), "Eigenkleid:intlinprog:badInput");
}

TEST_F(Programs, Quadratic) {
  yes("H = 2 * eye(2); c = [-2; -5]; A = [-1 2; 1 2; 1 -2]; b = [2; 6; 2]; [x, f, k, out, l] = quadprog(H, c, A, b, "
      "[], [], [0; "
      "0], [], [], o); k == 1 && el_near(x, [1.4; 1.7]) && el_near(f, -6.45) && el_optimal(H, c, A, b, [], [], [0; 0], "
      "[], x, l) "
      "&& el_near(l.ineqlin, [0.8; 0; 0])");
  yes("x = quadprog([4 1; 1 2], [1; 1], [], [], [1 1], 1, [], [], [], o); el_near(x, [0.25; 0.75])");
  yes("x = quadprog(diag([1 2 4]), [-1 -2 -4], [], [], [], [], [], [], [], o); el_near(x, [1; 1; 1])");
  // Only the symmetric part of H counts; a zero H gives a linear program.
  yes("x = quadprog([2 2; 0 2], [-3; -3]); el_near(x, [1; 1])");
  yes("[x, f, k, out, l] = quadprog(zeros(2), [-1; -2], [1 1], 4, [], [], [0; 0], [], [], o); k == 1 && el_near(x, [0; "
      "4]) && "
      "el_near(l.ineqlin, 2)");
  // Random problems of rank 5 to 12 in 12 variables, dense and sparse.
  yes("rng(3); ok = true; for t = 1:20, r = 4 + mod(t, 9); Q = randi([-3 3], r, 12); H = Q' * Q; c = randi([-9 9], 12, "
      "1); x0 = "
      "rand(12, 1); A = randi([-3 3], 8, 12); b = A * x0 + randi([0 2], 8, 1); E = randi([-2 2], 2, 12); e = E * x0; "
      "lb = x0 - "
      "randi([0 2], 12, 1); ub = x0 + randi([0 2], 12, 1); [x, f, k, out, l] = quadprog(sparse(H), c, A, b, E, e, lb, "
      "ub, [], "
      "o); ok = ok && k == 1 && el_optimal(H, c, A, b, E, e, lb, ub, x, l); end, ok");
  // Large enough for the sparse factorization.
  yes("n = 200; H = spdiags(ones(n, 1) * [-1 2 -1], -1:1, n, n); c = -ones(n, 1) / 50; ub = 2 * ones(n, 1); [x, f, k, "
      "out, l] = "
      "quadprog(H, c, [], [], [], [], [], ub, [], o); k == 1 && el_optimal(H, c, [], [], [], [], [], ub, x, l) && "
      "max(x) > 1.99");
}

// The first problem is known as number 71 of Hock and Schittkowski's collection, with the optimum 17.0140173.
TEST_F(Programs, NonlinearConstraints) {
  q.in.eval(
      "function [f, g] = el_hs(x), f = x(1) * x(4) * (x(1) + x(2) + x(3)) + x(3); g = [x(4) * (2 * x(1) + x(2) + "
      "x(3)); x(1) * "
      "x(4); x(1) * x(4) + 1; x(1) * (x(1) + x(2) + x(3))]; end\n"
      "function [c, d, C, D] = el_hscon(x), c = 25 - prod(x); d = sum(x.^2) - 40; x = x(:); C = -prod(x) ./ x; D = 2 * "
      "x; end\n"
      "function H = el_hshess(x, l), a = x(4); s = 2 * x(1) + x(2) + x(3); H = [2 * a, a, a, s; a, 0, 0, x(1); a, 0, "
      "0, x(1); s, "
      "x(1), x(1), 0] + 2 * l.eqnonlin * eye(4); P = -prod(x) ./ (x(:) * x(:)'); H = H + l.ineqnonlin * (P - "
      "diag(diag(P))); end\n"
      "p = optimset('Display', 'off'); best = [1 4.7429994 3.8211503 1.3794082]; lo = ones(1, 4); hi = 5 * lo;");
  yes("[x, f, k, out, l] = fmincon(@el_hs, [1 5 5 1], [], [], [], [], lo, hi, @el_hscon, p); k == 1 && norm(x - best) "
      "< 1e-6 && "
      "abs(f - 17.0140173) < 1e-6 && isequal(size(x), [1 4])");
  yes("abs(l.ineqnonlin - 0.5522937) < 1e-5 && abs(l.eqnonlin - 0.1614686) < 1e-5 && isempty(l.ineqlin) && l.lower(1) "
      "> 1");
  yes("p = optimset(p, 'GradObj', 'on', 'GradConstr', 'on'); [x, f, k, out] = fmincon(@el_hs, [1 5 5 1], [], [], [], "
      "[], lo, "
      "hi, @el_hscon, p); k == 1 && norm(x - best) < 1e-6");
  yes("p = optimset(p, 'Hessian', 'user-supplied', 'HessFcn', @el_hshess); [x, f, k, more] = fmincon(@el_hs, [1 5 5 "
      "1], [], [], "
      "[], [], lo, hi, @el_hscon, p); k == 1 && norm(x - best) < 1e-6 && more.iterations <= 40");
  // Linear constraints: the solution of the quadratic program is the same.
  yes("H = [4 1; 1 2]; f = @(x) x' * H * x / 2 + sum(x); [x, v, k, out, l] = fmincon(f, [0; 0], [-1 0], -1/2, [1 1], "
      "1, [], [], [], "
      "optimset('Display', 'off')); [y, w, k2, out2, m] = quadprog(H, [1; 1], [-1 0], -1/2, [1 1], 1, [], [], [], o); "
      "k == 1 && "
      "norm(x - y) < 1e-6 && abs(l.ineqlin - m.ineqlin) < 1e-5 && abs(l.eqlin - m.eqlin) < 1e-5");
  // Rosenbrock's function in a disc; the solution is on its border.
  yes("[x, f, k] = fmincon(@(x) 100 * (x(2) - x(1)^2)^2 + (1 - x(1))^2, [0 0], [], [], [], [], [], [], @(x) deal(x * "
      "x' - 1, []), "
      "optimset('Display', 'off')); k == 1 && abs(norm(x) - 1) < 1e-8 && norm(x - [0.78641515 0.61769831]) < 1e-6");
  yes("[x, f, k] = fmincon(@(x) x, 0, [], [], [], [], [], [], @(x) deal(x^2 + 1, []), optimset('Display', 'off')); k "
      "== -2");
  yes("[x, f, k] = fmincon(@(x) x(1), [0 0], [], [], [1 1; 1 1], [1; 2], [], [], [], optimset('Display', 'off')); k == "
      "-2");
}

// The penalty of the merit function must stay moderate, and full steps near the solution must pass the line search.
TEST_F(Programs, NonlinearLineSearch) {
  yes("f = @(x) sum((x(1:end-1).^2 - x(2:end)).^2) + sum((x - 1).^2); g = @(x) deal(sum(x.^2) - 8, x(1) * x(2) - 0.2); "
      "[x, v, k, "
      "out] = fmincon(f, 2 * ones(10, 1), ones(1, 10), 5, [], [], -ones(10, 1), 3 * ones(10, 1), g, "
      "optimset('Display', 'off')); "
      "k == 1 && abs(v - 3.06128919) < 1e-7 && out.iterations < 60");  // GNU Octave's sqp gives the same value
}

// Values such as conj(z) * z can keep an imaginary part of the size of the rounding error.
// Problems of Hock & Schittkowski with their known optima, and why the search ends: with the default tolerances and
// with ones that the differences for the gradient cannot reach.
TEST_F(Programs, NonlinearExitFlags) {
  q.in.eval(R"(
    lim = @(varargin) optimset('Display', 'off', varargin{:}); fine = lim('TolX', 1e-8, 'TolFun', 1e-8, 'TolCon', 1e-8); P = {
    @(x) (1 - x(1))^2, [-1.2; 1], [], [], [], [], [], [], @(x) deal([], 10 * (x(2) - x(1)^2)), 0, 1, 1
    @(x) (x(1) + x(2))^2 + (x(2) + x(3))^2, [-4; 1; 1], [], [], [1 2 3], 1, [], [], [], 0, 1, 1
    @(x) 9 - 8*x(1) - 6*x(2) - 4*x(3) + 2*x(1)^2 + 2*x(2)^2 + x(3)^2 + 2*x(1)*x(2) + 2*x(1)*x(3), [0.5; 0.5; 0.5], [1 1 2], 3, [], [], zeros(3, 1), [], [], 1/9, 1, 1:3
    @(x) x(1)^2 + x(2)^2 + 2*x(3)^2 + x(4)^2 - 5*x(1) - 5*x(2) - 21*x(3) + 7*x(4), zeros(4, 1), [], [], [], [], [], [], @(x) deal([x' * x + x(1) - x(2) + x(3) - x(4) - 8; x(1)^2 + 2*x(2)^2 + x(3)^2 + 2*x(4)^2 - x(1) - x(4) - 10; 2*x(1)^2 + x(2)^2 + x(3)^2 + 2*x(1) - x(2) - x(4) - 5], []), -44, 1, 1:3
    @(x) x(1) * x(4) * (x(1) + x(2) + x(3)) + x(3), [1; 5; 5; 1], [], [], [], [], ones(4, 1), 5 * ones(4, 1), @(x) deal(25 - prod(x), x' * x - 40), 17.0140172892, 1, 1:3
    @(x) x(1)^2 + x(2)^2 / 2 + x(3)^2 + x(4)^2 / 2 - x(1)*x(3) + x(3)*x(4) - x(1) - 3*x(2) + x(3) - x(4), 0.5 * ones(4, 1), [1 2 1 1; 3 1 2 -1; 0 -1 -4 0], [5; 4; -1.5], [], [], zeros(4, 1), [], [], -4.68181818182, 1, 1:3
    @(x) (x(1) - 10)^2 + 5*(x(2) - 12)^2 + x(3)^4 + 3*(x(4) - 11)^2 + 10*x(5)^6 + 7*x(6)^2 + x(7)^4 - 4*x(6)*x(7) - 10*x(6) - 8*x(7), [1; 2; 0; 4; 0; 1; 1], [], [], [], [], [], [], @(x) deal([2*x(1)^2 + 3*x(2)^4 + x(3) + 4*x(4)^2 + 5*x(5) - 127; 7*x(1) + 3*x(2) + 10*x(3)^2 + x(4) - x(5) - 282; 23*x(1) + x(2)^2 + 6*x(6)^2 - 8*x(7) - 196; 4*x(1)^2 + x(2)^2 - 3*x(1)*x(2) + 2*x(3)^2 + 5*x(6) - 11*x(7)], []), 680.630057275, 1:3, 1:3};
  )");
  for (int k = 1; k <= 7; ++k) {
    const std::string row = "p = P(" + std::to_string(k) + ", :); ";
    yes(row +
        "[x, f, k, out] = fmincon(p{1:9}, lim()); any(k == p{11}) && abs(f - p{10}) < 1e-6 * max(1, abs(p{10})) && "
        "out.constrviolation <= 1e-6 && out.iterations < 60 && ~contains(out.message, 'limit')");
    yes(row +
        "[x, f, k, out] = fmincon(p{1:9}, fine); any(k == p{12}) && abs(f - p{10}) < 1e-6 * max(1, abs(p{10})) && "
        "out.constrviolation <= 1e-8 && out.iterations < 60 && ~contains(out.message, 'limit')");
  }
  q.in.eval("p = P(7, :);");
  yes("[x, f, k, out] = fmincon(p{1:9}, lim('MaxIter', 5)); k == 0 && out.iterations == 5 && contains(out.message, "
      "'iterations')");
  yes("[x, f, k, out] = fmincon(p{1:9}, lim('MaxFunEvals', 100)); k == 0 && out.iterations < 20 && "
      "contains(out.message, "
      "'evaluations')");
  yes("[x, f, k, out] = fmincon(@(x) x(1), [0 0], [], [], [], [], [], [], @(x) deal(x * x' + 1, []), lim()); k == -2 "
      "&& "
      "out.constrviolation > 0.9 && contains(out.message, 'feasible')");
  // The derivative is not finite below 2; the result is the last point before.
  yes("[x, f, k, out] = fmincon(@el_steep, 5, 1, 9, [], [], [], [], [], "
      "lim('GradObj', "
      "'on')); k == 0 && x > 2 && f == (x - 1)^2 && contains(out.message, 'not finite')");
  yes("[x, f, k, out] = fmincon(@(x) (x - 1)^2, 5, [], [], [], [], 2, [], [], lim()); k > 0 && x == 2 && "
      "~contains(out.message, 'limit') && ~isempty(out.message)");
  yes("[x, f, k, out] = fminunc(@(x) sum((x - [1 2]).^4), [9 9], lim('MaxIter', 2)); k == 0 && contains(out.message, "
      "'iterations')");
  yes("[x, f, k, out] = fminunc(@(x) sum((x - [1 2]).^4), [9 9], lim('MaxFunEvals', 9)); k == 0 && "
      "contains(out.message, "
      "'evaluations')");
}

// Bounds that are far away do not give the multipliers their size, and equations can depend on each other.
TEST_F(Programs, QuadraticWithFarBounds) {
  q.in.eval(
      "M = 1e4; H = diag([2 2 zeros(1, 4)]); A = [1 0 M 0 0 0; -1 0 M 0 0 0; 0 1 0 M 0 0; 0 -1 0 M 0 0; 1 0 0 0 -1 0; "
      "0 1 0 0 0 -1]; b = [M; M; M; M; 0; 0]; E = [0 0 1 1 0 0; 0 0 2 2 0 0; 0 0 0 0 1 1; 1 1 0 0 0 0]; e = [1; 2; 5; "
      "3]; lb = [-M; -M; 0; 0; -M; -M]; ub = [M; M; 1; 1; M; M]; ");
  yes("[x, f, k, out, l] = quadprog(H, zeros(6, 1), A, b, E, e, lb, ub, [], o); k == 1 && abs(f - 4.5) < 1e-6 && "
      "norm(x(1:2) - 1.5) < 1e-4 && out.iterations < 30 && el_optimal(H, zeros(6, 1), A, b, E, e, lb, ub, x, l)");
}

// Large enough for the sparse factorization, with equations that repeat others, and bounds on some variables.
TEST_F(Programs, QuadraticLargeAndSparse) {
  q.in.eval(
      "rng(3); n = 600; x0 = randn(n, 1); H = spdiags(ones(n, 1) * [-1 2.1 -1], -1:1, n, n); H(1:100, :) = 0; H(:, "
      "1:100) "
      "= 0; E = sparse(1:200, 1:200, 1, 200, n) + sparse(1:200, 301:500, -2, 200, n); E = [E; E(1:20, :) + E(21:40, "
      ":)]; "
      "A = [speye(n); -speye(n)] + sparse(1:2 * n, [2:n 1 2:n 1], 0.5, 2 * n, n); b = A * x0 + mod((1:2 * n)', 3) / 4; "
      "lb "
      "= -inf(n, 1); lb(1:2:n) = x0(1:2:n) - 1; ub = x0 + 2; c = cos((1:n)' * 7);");
  yes("[x, f, k, out, l] = quadprog(H, c, A, b, E, E * x0, lb, ub, [], o); k == 1 && out.iterations < 30 && "
      "el_optimal(H, c, A, b, E, E * x0, lb, ub, x, l)");
}

// The steps with a second-order term go round in a cycle of four for number 16.
TEST_F(Programs, QuadraticWithoutCycles) {
  yes("good = 0; for t = [16 1:15], rng(t); n = randi([3 30]); me = randi([1 max(1, floor(n / 3))]); m = randi([0 n]); "
      "B "
      "= randn(ceil(n / 2), n); H = B' * B; c = randn(n, 1); x0 = randn(n, 1); E = randn(me, n); A = randn(m, n); b = "
      "A * "
      "x0 + rand(m, 1); lb = x0 - 3 * rand(n, 1); ub = x0 + 3 * rand(n, 1); [x, f, k, u, l] = quadprog(H, c, A, b, E, "
      "E * "
      "x0, lb, ub, [], o); good = good + (k == 1 && el_optimal(H, c, A, b, E, E * x0, lb, ub, x, l)); end, good == 16");
}

// The factors of a similar matrix go to the new solver; the old one makes new ones when it is used again.
TEST_F(Programs, SolversShareTheirAnalysis) {
  using Values = std::vector<Eigenkleid::Array>;
  const auto value = [&](const char* code) { return q.in.eval(code); };
  value(
      "n = 80; P = spdiags(ones(n, 1) * [1 4 1], -1:1, n, n); C = speye(20, n); K = [P, C'; C, -speye(20)]; b = "
      "(1:100)'; "
      "L = K + 3 * speye(100); J = K; J(1, 50) = 1; J(50, 1) = 1;");
  const auto solver = [&](const char* K, const Values& old) {
    Values a{value(K), value("80")};
    a.insert(a.end(), old.begin(), old.end());
    return q.in.callLibrary("el_quasidefinite", a, 1).at(0);
  };
  const auto solves = [&](const Eigenkleid::Array& F, const char* K) {
    q.in.setVar("x", q.in.callLibrary("el_quasidefinite", {F, value("b")}, 1).at(0));
    yes("norm(" + std::string(K) + " * x - b) < 1e-10 * norm(b)");
  };
  const Eigenkleid::Array first = solver("K", {}), second = solver("L", {first}), third = solver("J", {second});
  for (int pass = 0; pass < 2; ++pass) {
    solves(first, "K");
    solves(second, "L");
    solves(third, "J");
  }
}

// Names of solvers and default options as YALMIP reads them, parameters after the options, crossed bounds, and a start
// on a bound at which a derivative is infinite.
TEST_F(Programs, NonlinearAsYalmipCallsIt) {
  yes("exist('fmincon.m', 'file') == 2 && exist('intlinprog.m') == 2 && strcmp(optimset('fmincon').Algorithm, "
      "'interior-point') && strcmp(optimset('quadprog').Algorithm, 'interior-point-convex') && "
      "ischar(optimset('linprog').Algorithm)");
  q.in.eval("n = optimset('Display', 'off');");
  yes("[x, f, k] = fmincon(@(x, a, b) (x - a)^2 + b, 0, [], [], [], [], [], [], @(x, a, b) deal(x - b, []), n, 5, 2); "
      "k "
      "== 1 && abs(x - 2) < 1e-6 && abs(f - 11) < 1e-5");
  yes("[x, f, k, out] = fmincon(@(x) x^2, 1, [], [], [], [], 3, 2, @(x) deal(x - 9, []), n); k == -2 && "
      "contains(out.message, 'feasible') && out.constrviolation == 1");
  yes("[x, f, k] = fmincon(@(x) x(1) + x(2), [0; 0], [], [], [], [], [0; 0], [], @(x) deal(1 - sqrt(x(1)) - "
      "sqrt(x(2)), []), n); k > 0 && norm(x - 0.25) < 1e-4");
  yes("[x, f, k] = fmincon(@(x) x(2) - sqrt(x(1)), [0; 0], [1 1], 3, [], [], [0; 0], [], [], n); k > 0 && norm(x - [3; "
      "0]) < 1e-5");
}

TEST_F(Programs, NearlyRealObjective) {
  yes("p = optimset('Display', 'off'); x = fmincon(@(x) complex((x - 2)^2, 1e-17), 0, [], [], [], [], -5, 5, [], p); "
      "abs(x - 2) "
      "< 1e-5");
  yes("x = fmincon(@(x) complex((x - 2)^2, 1e-17), 0, 1, 1, [], [], [], [], [], p); abs(x - 1) < 1e-6");
  EXPECT_NE(errorOf("fmincon(@(x) x^2 + 1i, 1, [], [], [], [], -5, 5, [], p)"), "");
}

TEST_F(Programs, MessagesAndErrors) {
  q.out.clear();
  q.in.eval("x = linprog(1, [], [], [], [], 0, 1); x = quadprog(1, 1, [], [], [], [], [], [], [], o);");
  EXPECT_EQ(q.out, "\nOptimal solution found.\n\n");
  EXPECT_EQ(errorOf("linprog(int8(-1), int8(1), int8(1))"), "Eigenkleid:linprog:badInput");
  EXPECT_EQ(errorOf("linprog([1; 2], [1 2 3], 1)"), "Eigenkleid:linprog:badInput");
  EXPECT_EQ(errorOf("linprog([1; 2], [1 2], [1; 2])"), "Eigenkleid:linprog:badInput");
  EXPECT_EQ(errorOf("linprog([1; NaN], [1 2], 1)"), "Eigenkleid:linprog:badInput");
  EXPECT_EQ(errorOf("quadprog([1 2 3], [1; 2])"), "Eigenkleid:quadprog:badInput");
  EXPECT_EQ(errorOf("quadprog(1i, 1)"), "Eigenkleid:quadprog:badInput");
}

// The bounds allow exactly one point. The slope of the dual objective is then 0 after the last bound flip, and a
// rounding error must not make a problem without a solution of it.
TEST_F(Programs, OnlyOnePointIsAllowed) {
  yes("[x, f, k] = linprog([-3; -2], [3 2], -3, [], [], [-1; 0], [3; 1], o); k == 1 && el_near(x, [-1; 0]) && "
      "el_near(f, "
      "3)");
  yes("[x, f, k] = intlinprog([-3; -2; 2], 1:2, [3 2 0], -3, [], [], [-2; 0; 0], [3; 1; 3], o); k == 1 && isequal(x, "
      "[-1; "
      "0; 0]) && f == 3");
}

struct SmallPrograms : ::testing::Test {
  static constexpr double inf = std::numeric_limits<double>::infinity();
  using Vec = Simplex::Vec;
  Eigenkleid::internal::rnd::Twister random{7};
  int whole(int lo, int hi) { return int(Eigenkleid::internal::rnd::integer(int64_t(lo), int64_t(hi), random)); }
  // The least value of a row between the bounds, and a point that has it.
  static Vec lowest(const Eigen::RowVectorXd& a, const Vec& lo, const Vec& hi) {
    return (a.transpose().array() > 0).select(lo, hi);
  }
};

TEST_F(SmallPrograms, OnePointOrNone) {
  for (int t = 0; t < 8000; ++t) {
    const int n = whole(1, 4);
    const double unit = t % 2 ? whole(1, 1000) / 7.0 : 1;
    Eigen::MatrixXd A(1, n);
    Vec c(n), lo(n), hi(n);
    for (int j = 0; j < n; ++j) {
      A(0, j) = (whole(0, 1) ? 1 : -1) * whole(1, 4) * unit;
      lo[j] = whole(-3, 1) / (t % 2 ? 3.0 : 1.0);
      hi[j] = lo[j] + whole(0, 4);
      c[j] = t % 4 < 2 ? whole(-5, 5) : -A(0, j);
    }
    const Vec best = lowest(A.row(0), lo, hi), rowLo = Vec::Constant(1, -inf);
    Vec rowHi = A * best;
    Simplex one(A.sparseView(), c, rowLo, rowHi, lo, hi);
    ASSERT_EQ(one.solve(), Simplex::Status::Optimal) << t;
    EXPECT_NEAR(one.objective(), c.dot(best), 1e-6) << t;
    rowHi[0] -= 1e-6 * unit;
    Simplex none(A.sparseView(), c, rowLo, rowHi, lo, hi);
    ASSERT_EQ(none.solve(), Simplex::Status::Infeasible) << t;
  }
}

// Integer programs with tight limits or equations and many ties, against all points between the bounds.
TEST_F(SmallPrograms, IntegerAgainstAllPoints) {
  using Eigenkleid::internal::BranchAndBound;
  int without = 0;
  for (int t = 0; t < 6000; ++t) {
    const int n = whole(2, 3), m = whole(1, 3);
    const bool equations = t % 2;
    Eigen::MatrixXd A(m, n);
    Vec c(n), lo(n), hi(n), at(n);
    for (Eigen::Index k = 0; k < A.size(); ++k) A.data()[k] = whole(-4, 4);
    for (int j = 0; j < n; ++j) {
      c[j] = whole(-5, 5);
      lo[j] = whole(-3, 1);
      hi[j] = lo[j] + whole(0, 3);
      at[j] = whole(int(lo[j]), int(hi[j]));
    }
    Vec b = A * at;
    if (!equations)
      for (int i = 0; i < m; ++i) b[i] = A.row(i).dot(lowest(A.row(i), lo, hi)) + whole(0, 1);
    double best = inf;
    Vec x = lo;
    for (int j = 0; j < n;) {
      const Vec r = A * x;
      if (equations ? r == b : (r.array() <= b.array()).all()) best = std::min(best, c.dot(x));
      for (j = 0; j < n && ++x[j] > hi[j]; ++j) x[j] = lo[j];
    }
    BranchAndBound s(A.sparseView(), c, equations ? b : Vec::Constant(m, -inf), b, lo, hi,
                     std::vector<uint8_t>(size_t(n), 1));
    const auto status = s.solve();
    without += best == inf;
    ASSERT_EQ(status, best == inf ? BranchAndBound::Status::Infeasible : BranchAndBound::Status::Optimal) << t;
    if (best < inf) {
      EXPECT_EQ(s.objective(), best) << t;
    }
  }
  EXPECT_GT(without, 500);
}

// Random problems, many without bounds: each call ends, and no point of a box is better than the result.
TEST_F(SmallPrograms, IntegerWithoutBounds) {
  using Eigenkleid::internal::IntegerProgram;
  using Status = IntegerProgram::Status;
  int count[5] = {};
  for (int t = 0; t < 3000; ++t) {
    const int n = whole(1, 3), m = whole(1, 3), box = n == 3 ? 8 : 25, factor = t % 4 == 1 ? 3 : 1;
    const bool mixed = t % 4 == 3 && n > 1;
    Eigen::MatrixXd A(m, n);
    for (Eigen::Index k = 0; k < A.size(); ++k) A.data()[k] = factor * whole(-6, 6);
    IntegerProgram::Problem p{A.sparseView(), Vec(n), Vec(m), Vec(m), Vec(n), Vec(n), {}};
    for (int j = 0; j < n; ++j) {
      p.c[j] = t % 5 ? whole(-4, 4) : 0;
      p.lo[j] = whole(0, 2) ? -inf : whole(-4, 0);
      p.hi[j] = whole(0, 2) ? inf : whole(1, 5);
      p.whole.push_back(!(mixed && j == 0));
    }
    for (int i = 0; i < m; ++i) {
      const int kind = whole(0, 3), b = whole(-9, 9);
      p.rowLo[i] = kind == 3 ? -inf : b;
      p.rowHi[i] = kind == 2 ? inf : kind == 1 ? b + whole(0, 2) : b;
    }
    IntegerProgram s(p);
    const auto start = std::chrono::steady_clock::now();
    const Status status = s.solve(Vec());
    EXPECT_LT(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), 60) << t;
    ++count[int(status)];
    const auto allowed = [&](const Vec& x) {
      const Vec r = A * x;
      return ((x - p.lo).array() >= -1e-6).all() && ((p.hi - x).array() >= -1e-6).all() &&
             ((r - p.rowLo).array() >= -1e-6).all() && ((p.rowHi - r).array() >= -1e-6).all();
    };
    double best = inf;
    Vec x = Vec::Constant(n, -box);
    for (int j = 0; j < n;) {
      if (allowed(x)) best = std::min(best, p.c.dot(x));
      for (j = 0; j < n && ++x[j] > box; ++j) x[j] = -box;
    }
    if (status == Status::Optimal) {
      ASSERT_TRUE(allowed(s.x())) << t;
      EXPECT_LE(p.c.dot(s.x()), best + 1e-6) << t;
    }
    if (status == Status::Infeasible) {
      EXPECT_EQ(best, inf) << t;
    }
  }
  EXPECT_GT(count[int(Status::Optimal)], 500);
  EXPECT_GT(count[int(Status::Infeasible)], 500);
  EXPECT_GT(count[int(Status::Unbounded)], 200);
  EXPECT_LE(count[int(Status::Limit)], 3);
  EXPECT_EQ(count[int(Status::Numerical)], 0);
}

// After a change of bounds the method continues from the last basis, with the same result as from the start.
// The ratio test of the dual simplex method must find a variable for each reduced cost, also a very large one.
TEST_F(Programs, LinearWithNearlyEmptyColumns) {
  yes("H = diag([0.20000000000000009, 1, 1]); A = zeros(3); A(1, 1) = 0.75983568565159254; "
      "A(2, 1) = -2.2204460492503131e-16; A(3, 1) = -4.2179353657112049e-17; A(3, 3) = -0.89442719099991586; "
      "[x, f, k] = linprog([-1; 0; 0], A, zeros(3, 1), H, zeros(3, 1), [-1; 0; -1], [1; 0; 1], o); "
      "k == 1 && norm(x) < 1e-8");
}

// Published optima of Hock & Schittkowski, Lect. Notes Econ. Math. Syst. 187 (1981), problems 64, 106 and 108
// (which has two local minima).
TEST_F(Programs, NonlinearWithCurvedAndBadlyScaledConstraints) {
  q.in.eval("n = optimset('Display', 'off');");
  yes("[x, f, k] = fmincon(@(x) 5 * x(1) + 5e4 / x(1) + 20 * x(2) + 72e3 / x(2) + 10 * x(3) + 144e3 / x(3), [1; 1; 1], "
      "[], [], [], [], 1e-5 * [1; 1; 1], [], @(x) deal(4 / x(1) + 32 / x(2) + 120 / x(3) - 1, []), n); "
      "k > 0 && abs(f - 6299.8424) < 1e-3");
  yes("c = @(x) deal([(x(4) + x(6)) / 400 - 1; (x(5) + x(7) - x(4)) / 400 - 1; (x(8) - x(5)) / 100 - 1; "
      "833.3325 * x(4) - x(1) * x(6) + 100 * x(1) - 83333.33; 1250 * (x(5) - x(4)) - x(2) * x(7) + x(2) * x(4); "
      "1.25e6 - x(3) * x(8) + x(3) * x(5) - 2500 * x(5)], []); [x, f, k] = fmincon(@(x) x(1) + x(2) + x(3), "
      "[5000 5000 5000 200 350 150 225 425], [], [], [], [], [100 1000 1000 10 10 10 10 10], "
      "[1e4 1e4 1e4 1e3 1e3 1e3 1e3 1e3], c, n); k > 0 && abs(f - 7049.248) < 0.01");
  yes("d = @(a, b, c, d) (a - c)^2 + (b - d)^2 - 1; c = @(x) deal([d(x(3), x(4), 0, 0); d(x(5), x(6), 0, 0); x(9)^2 - "
      "1; d(x(1), x(2), 0, x(9)); d(x(1), x(2), x(5), x(6)); d(x(1), x(2), x(7), x(8)); d(x(3), x(4), x(7), x(8)); "
      "d(x(3), x(4), x(5), x(6)); d(x(7), x(8), 0, x(9)); x(2) * x(3) - x(1) * x(4); -x(3) * x(9); x(5) * x(9); x(6) * "
      "x(7) - x(5) * x(8)], []); [x, f, k, out] = fmincon(@(x) -(x(1) * x(4) - x(2) * x(3) + x(3) * x(9) - x(5) * x(9) "
      "+ "
      "x(5) * x(8) - x(6) * x(7)) / 2, ones(9, 1), [], [], [], [], [-inf(8, 1); 0], [], c, n); "
      "k > 0 && min(abs(f + [sqrt(3) / 2, 0.674981])) < 1e-6 && out.firstorderopt < 1e-6");
}

// A constraint on the smallest eigenvalues has a kink where two of them are equal.
TEST_F(Programs, NonlinearAtKinksOfConstraints) {
  q.in.eval(
      "function [c, q, J, K] = el_smallest(x, F), n = size(F, 1); X = F(:, :, 1); for k = 1:numel(x), X = X + x(k) * "
      "F(:, :, k + 1); end, [V, d] = eig((X + X') / 2); c = -cumsum(diag(d)); q = []; K = []; J = zeros(numel(x), n); "
      "for k = 1:numel(x), J(k, :) = -cumsum(sum(V .* (F(:, :, k + 1) * V), 1)); end, end\n"
      "function [c, q, J, K] = el_both(x, P, Q), [c, q, J, K] = el_smallest(x, P); [a, ~, G] = el_smallest(x, Q); c = "
      "[c; a]; J = [J, G]; end\n"
      "function [f, g] = el_linear(x, c), f = c' * x(:); g = c; end\n"
      "o = optimset('Display', 'off', 'GradObj', 'on', 'GradConstr', 'on');");
  yes("F = cat(3, eye(4), diag([1 0 -1 0]), diag([0 -1 0 1])); [x, f, k] = fmincon(@(x) el_linear(x, [-1; -1]), [0; "
      "0], "
      "[], [], [], [], [], [], @(x) el_smallest(x, F), o); k > 0 && norm(x - 1) < 1e-6");
  // The smallest trace of P with P >= A and P >= B is that of A plus the positive part of B - A.
  yes("A = [4 1 0; 1 3 1; 0 1 2]; B = [1 2 1; 2 5 0; 1 0 3]; E = zeros(3, 3, 7); at = [1 5 9 2 3 6]; for k = 1:6, M = "
      "zeros(3); M(at(k)) = 1; E(:, :, k + 1) = max(M, M'); end, P = E; Q = E; P(:, :, 1) = -A; Q(:, :, 1) = -B; "
      "[x, f, k, out] = fmincon(@(x) el_linear(x, [1; 1; 1; 0; 0; 0]), zeros(6, 1), [], [], [], [], [], [], "
      "@(x) el_both(x, P, Q), o); d = eig(B - A); k > 0 && abs(f - trace(A) - sum(d(d > 0))) < 1e-5");
}

TEST(Simplex, ContinuesFromTheLastBasis) {
  Eigenkleid::internal::rnd::Twister g(5);
  const auto whole = [&](int lo, int hi) {
    return double(Eigenkleid::internal::rnd::integer(int64_t(lo), int64_t(hi), g));
  };
  const double inf = std::numeric_limits<double>::infinity();
  size_t warm = 0, cold = 0;
  for (int t = 0; t < 40; ++t) {
    const int m = 12, n = 18;
    Eigen::MatrixXd A(m, n);
    for (Eigen::Index k = 0; k < A.size(); ++k) A.data()[k] = whole(0, 9);
    Eigen::VectorXd c(n), hi(m), up = Eigen::VectorXd::Constant(n, 5);
    for (int k = 0; k < n; ++k) c[k] = -whole(1, 9);
    for (int k = 0; k < m; ++k) hi[k] = whole(40, 90);
    const Eigen::VectorXd lo = Eigen::VectorXd::Constant(m, -inf), zero = Eigen::VectorXd::Zero(n);
    const Simplex::Columns S = A.sparseView();
    Simplex a(S, c, lo, hi, zero, up);
    ASSERT_EQ(a.solve(), Simplex::Status::Optimal);
    const size_t before = a.iterations();
    const int j = t % n;
    up[j] = std::floor(a.x()[j] / 2);
    a.setBounds(j, 0, up[j]);
    ASSERT_EQ(a.solve(), Simplex::Status::Optimal);
    Simplex b(S, c, lo, hi, zero, up);
    ASSERT_EQ(b.solve(), Simplex::Status::Optimal);
    EXPECT_NEAR(a.objective(), b.objective(), 1e-9);
    warm += a.iterations() - before;
    cold += b.iterations();
  }
  EXPECT_LT(warm, cold / 2);
}

// A return to an earlier basis needs no steps when the bounds are the same again.
TEST(Simplex, ReturnsToAnEarlierBasis) {
  const double inf = std::numeric_limits<double>::infinity();
  Eigen::MatrixXd A(3, 4);
  A << 3, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5, 8;
  const Eigen::VectorXd c = Eigen::Vector4d(-3, -2, -4, -1), hi = Eigen::Vector3d(20, 31, 27),
                        lo = Eigen::VectorXd::Constant(3, -inf), zero = Eigen::VectorXd::Zero(4),
                        up = Eigen::VectorXd::Constant(4, 9);
  Simplex s(A.sparseView(), c, lo, hi, zero, up);
  ASSERT_EQ(s.solve(), Simplex::Status::Optimal);
  const Simplex::Basis first = s.basis();
  const Eigen::VectorXd x = s.x();
  s.setBounds(2, 0, 1);
  ASSERT_EQ(s.solve(), Simplex::Status::Optimal);
  EXPECT_LE(s.x()[2], 1 + 1e-9);
  for (const bool other : {false, true}) {  // with the factors that were kept, and with those of another basis kept
    if (other) s.basis();
    s.setBounds(2, 0, 9);
    s.setBasis(first);
    const size_t before = s.iterations();
    ASSERT_EQ(s.solve(), Simplex::Status::Optimal);
    EXPECT_EQ(s.iterations(), before);
    EXPECT_LT((s.x() - x).norm(), 1e-9);
    s.setBounds(2, 0, 1);
    ASSERT_EQ(s.solve(), Simplex::Status::Optimal);
  }
}

// Timers. Octave has none; the counts, Running and the argument of the functions agree with RunMat 0.7.6.
TEST(Timer, RunsItsFunction) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("n = 0; t = timer('TimerFcn', 'n = n + 1;', 'StartDelay', 0.05); start(t); r = t.Running; wait(t); strcmp(r, "
      "'on') && n == 1");
  yes("strcmp(t.Running, 'off') && t.TasksExecuted == 1");
  // Between the statements of a loop, without a wait.
  yes("n = 0; set(t, 'ExecutionMode', 'fixedRate', 'Period', 0.002, 'TasksToExecute', 5); k = 0; start(t); "
      "while strcmp(t.Running, 'on'), k = k + 1; end, n == 5 && k > 0");
  yes("n = 0; start(t); waitfor(t); n == 5");
  yes("e = []; t = timer('TimerFcn', {@(o, d, x) set(o, 'UserData', {d.Type, x}), 7}); start(t); wait(t); "
      "isequal(get(t, 'UserData'), {'TimerFcn', 7})");
  q.in.eval("function el_note(o, d), global s; s = [s d.Type(1:3) num2str(o.TasksExecuted)]; end");
  yes("global s; s = ''; f = @el_note; t = timer('StartFcn', f, 'TimerFcn', f, 'StopFcn', f); start(t); wait(t); "
      "strcmp(s, 'Sta0Tim1Sto1')");
  // stop in the function, and delete in StopFcn.
  yes("t = timer('ExecutionMode', 'fixedSpacing', 'Period', 0.001, 'TimerFcn', @(o, d) stop(o)); start(t); wait(t); "
      "t.TasksExecuted == 1");
  yes("t.StopFcn = @(o, d) delete(o); start(t); waitfor(t); ~isvalid(t)");
  EXPECT_EQ(q.err, "");
}

TEST(Timer, ErrorsAndLateTasks) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("n = 0; t = timer('Name', 'T', 'TimerFcn', @(varargin) error('a:b', 'bad'), 'ErrorFcn', 'n = 1;', 'Period', "
      "0.001, 'ExecutionMode', 'fixedRate'); start(t); while strcmp(t.Running, 'on'), end, n == 1");
  EXPECT_EQ(q.err, "Error in TimerFcn of the timer 'T': bad\n");
  // Three tasks of 20 ms with a period of 1 ms: the others wait, or are left out, or end the timer.
  yes("t = timer('Period', 0.001, 'ExecutionMode', 'fixedRate', 'TasksToExecute', 3, 'TimerFcn', @(varargin) "
      "pause(0.02), 'BusyMode', 'queue'); start(t); wait(t); t.TasksExecuted == 3 && t.InstantPeriod >= 0.019");
  yes("t.BusyMode = 'drop'; start(t); wait(t); t.TasksExecuted == 3");
  yes("t.BusyMode = 'error'; start(t); wait(t); t.TasksExecuted == 1");
  const auto id = [&](const std::string& code) {
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return std::string();
  };
  EXPECT_EQ(id("t.Period = 0;"), "Eigenkleid:timer:badInput");
  EXPECT_EQ(id("t.ExecutionMode = 'x';"), "Eigenkleid:timer:badInput");
  EXPECT_EQ(id("set(t, 'no', 1);"), "Eigenkleid:timer:badProperty");
  EXPECT_EQ(id("t.StartDelay = 60; start(t); start(t);"), "Eigenkleid:timer:alreadyRunning");
}

// The functions of a program can have the names of methods of the class timer.
TEST(Timer, FunctionsWithTheNamesOfMethods) {
  for (const char* name : {"tick", "call", "arm", "fail", "start", "stop", "delete", "get", "set", "wait", "choice"}) {
    Quiet q;
    const std::string n = name;
    q.in.eval("function " + n + "(varargin), assignin('base', 'seen', [evalin('base', 'seen') nargin]); end");
    const auto runs = [&](const std::string& fcn) {
      q.in.eval("seen = []; t = timer('TimerFcn', " + fcn + "); el_run(t);");
      EXPECT_EQ(interp::repr(q.in.eval("isequal(seen, 2)")), "logical 1x1 1") << fcn << " " << q.err;
    };
    q.in.eval("function el_run(t), t.start(); while strcmp(t.Running, 'on'), end, end");
    runs("@" + n);
    runs("str2func('" + n + "')");
    runs("{@" + n + "}");
    if (n == "tick" || n == "call" || n == "arm" || n == "fail") runs("@(t, e) " + n + "(t, e)");
  }
  // Without such a function, the handle of a method calls the method.
  Quiet q;
  q.in.eval(
      "t = timer('ExecutionMode', 'fixedRate', 'Period', 0.001, 'TimerFcn', @(t, e) stop(t)); start(t); wait(t);");
  EXPECT_EQ(interp::repr(q.in.eval("f = @get; t.TasksExecuted == 1 && strcmp(f(t, 'Running'), 'off')")),
            "logical 1x1 1");
}

TEST(Timer, FindAndHostLoop) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("isempty(timerfind)");
  EXPECT_TRUE(std::isinf(q.in.secondsToTimer()));
  yes("n = 0; a = timer('Tag', 'a', 'TimerFcn', 'n = n + 1;'); b = timer('ObjectVisibility', 'off'); "
      "timerfind == a && numel(timerfindall) == 2 && timerfindall('Tag', 'a') == a");
  // A host program with an event loop.
  q.in.eval("a.StartDelay = 0.02; start(a);");
  EXPECT_GT(q.in.secondsToTimer(), 0);
  for (int k = 0; k < 1000 && q.in.secondsToTimer() > 0; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  q.in.runEvents();
  yes("n == 1 && strcmp(a.Running, 'off')");
  yes("clear a; numel(timerfind) == 1");  // a timer lives until it is deleted
  yes("delete(timerfindall); isempty(timerfindall)");
  q.in.eval("t = timer('StartDelay', 60); start(t);");  // the interpreter can end meanwhile
}

}  // namespace
