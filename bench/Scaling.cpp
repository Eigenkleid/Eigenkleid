// Scaling benchmarks: a case fails when its time grows faster than its expected big-O class (see Growth.h).
// Extra option: --list prints the cases and their expected classes.
// SPDX-License-Identifier: MPL-2.0
#include <benchmark/benchmark.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "EigenKleid.h"
#include "Growth.h"

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace {

using Op = std::function<void()>;

struct Case {
  std::string name;
  bench::Order expected;
  int64_t lo, hi;
  std::function<Op(int64_t)> prepare;  // untimed setup for size N, returns the timed operation
  std::string note = {};
  bool realTime = false;  // for work outside the main thread
};

std::string repeat(const std::string& s, int64_t n, const std::string& sep = "") {
  std::string out;
  out.reserve(size_t(n) * (s.size() + sep.size()));
  for (int64_t i = 0; i < n; ++i) out += (i ? sep : "") + s;
  return out;
}

Op parseOp(std::string code) {
  return [code] {
    EigenKleid::syntax::ParseOptions opt;
    benchmark::DoNotOptimize(EigenKleid::syntax::Parser(opt).parseProgram(code));
  };
}

std::string num(int64_t n) { return std::to_string(n); }

// The interpreter is built once per size; the timed operation runs the code in it.
Op interpOp(std::string code, const std::string& setup = "") {
  auto in = std::make_shared<EigenKleid::Interpreter<>>();
  in->setOutput([](const std::string&, bool) {});
  if (!setup.empty()) in->eval(setup);
  return [in, code] { benchmark::DoNotOptimize(in->eval(code)); };
}

std::vector<Case> cases() {
  constexpr auto oN = bench::Order::N;
  constexpr auto oNLogN = bench::Order::NLogN;
  constexpr auto oNSquared = bench::Order::NSquared;
  constexpr auto oNCubed = bench::Order::NCubed;
  return {
      // Parser.
      {"parse/statements", oN, 256, 262144, [](int64_t n) { return parseOp(repeat("x = a + b * 2;  % c\n", n)); }},
      {"parse/matrix-literal", oN, 256, 1 << 20,
       [](int64_t n) { return parseOp("x = [" + repeat("1.5", n, " ") + "];"); }},
      {"parse/long-expression", oN, 256, 1 << 20,
       [](int64_t n) { return parseOp("x = " + repeat("1", n, " + ") + ";"); }},
      {"parse/field-chain", oN, 256, 1 << 18, [](int64_t n) { return parseOp("x = s" + repeat(".f", n) + ";"); }},
      {"parse/nesting", oN, 8, 64,
       [](int64_t n) { return parseOp("x = " + repeat("(", n) + "1" + repeat(")", n) + ";"); }},
      {"parse/classdef-properties", oN, 64, 65536,
       [](int64_t n) {
         return parseOp("classdef A\n properties\n" + repeat("  p (1,:) double {mustBeFinite} = 1\n", n) +
                        " end\nend\n");
       }},
      // Evaluator.
      {"interp/regexp-long-text", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("t = regexp(s, '(\\w+)=(\\w+)', 'tokens');",
                         "s = repmat('key12=value; the quick fox 3.14 ', 1, " + num(n) + " / 32);");
       }},
      {"interp/regexp-outside-ascii", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("t = regexp(s, '(\\w+)=(\\w+)', 'tokens');",
                         "s = repmat(['key12=value; the quick fox 3.1' char(233) ' '], 1, " + num(n) + " / 32);");
       }},
      {"interp/regexprep-cell", oN, 256, 1 << 15,
       [](int64_t n) {
         return interpOp("t = regexprep(c, '(\\w+)=(\\w+)', '$2');", "c = repmat({'key12=val'}, 1, " + num(n) + ");");
       }},
      {"interp/builtin-call", oN, 256, 1 << 20,
       [](int64_t n) { return interpOp("t = 0; for k = 1:" + num(n) + ", t = t + abs(k); end"); }},
      {"interp/index-reverse", oN, 1024, 1 << 22,
       [](int64_t n) { return interpOp("x = 1:" + num(n) + "; y = x(end:-1:1);"); }},
      {"interp/concat", oN, 1024, 1 << 21,
       [](int64_t n) { return interpOp("x = 1:" + num(n) + "; y = [x, x; x, x];"); }},
      {"interp/concat-many", oN, 1024, 1 << 19,
       [](int64_t n) {
         return interpOp("x = [c{:}]; y = vertcat(c{:}); z = cat(3, c{:});",
                         "c = repmat({[1; 2]}, 1, " + num(n) + ");");
       }},
      {"interp/concat-rows", oN, 1024, 1 << 21,
       [](int64_t n) { return interpOp("y = [x; x; x]; z = cat(3, y, y);", "x = ones(1, " + num(n) + ");"); }},
      {"interp/delete", oN, 1024, 1 << 21,
       [](int64_t n) { return interpOp("x = 1:" + num(n) + "; x(1:2:end) = [];"); }},
      {"interp/long-expression", oN, 256, 262144,
       [](int64_t n) { return interpOp("x = " + repeat("1", n, " + ") + ";"); }},
      {"interp/many-variables", oN, 256, 262144,
       [](int64_t n) {
         std::string code;
         for (int64_t i = 0; i < n; ++i) code += "v" + num(i) + " = " + num(i) + ";\n";
         return interpOp(code);
       }},
      {"interp/repeated-eval", oN, 256, 262144,
       [](int64_t n) -> Op {
         return [n] {
           EigenKleid::Interpreter<> p;
           p.setCacheExpressions(true);
           p.eval("x = 1;");
           for (int64_t i = 0; i < n; ++i) p.eval("x = x + 1;");
         };
       }},
      {"interp/solve", oNCubed, 32, 1024,
       [](int64_t n) {
         return interpOp("A = eye(" + num(n) + ") + ones(" + num(n) + "); x = A \\ ones(" + num(n) + ", 1);");
       }},
      {"interp/for-loop", oN, 256, 1 << 18,
       [](int64_t n) { return interpOp("s = 0; for k = 1:" + num(n) + ", s = s + k; end"); }},
      {"interp/while-loop", oN, 256, 1 << 18,
       [](int64_t n) { return interpOp("k = 0; while k < " + num(n) + ", k = k + 1; end"); }},
      {"interp/indexed-assign", oN, 256, 1 << 18,
       [](int64_t n) { return interpOp("x = zeros(1, " + num(n) + "); for k = 1:" + num(n) + ", x(k) = k; end"); }},
      {"interp/range-use", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("r = 1:" + num(n) + "; s = r(end) + numel(r) + size(r, 2) + r(3) + sum(r == 5); y = x(r);",
                         "x = zeros(1, " + num(n) + ");");
       }},
      {"interp/range-fraction", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("x = (0:0.1:" + num(n) + " / 10) + 1; y = linspace(0, 1, " + num(n) + ");"); }},
      {"interp/for-range-variable", oN, 256, 1 << 18,
       [](int64_t n) { return interpOp("s = 0; for k = r, s = s + r(k); end", "r = 1:" + num(n) + ";"); }},
      // Special functions.
      {"special/besselj", oN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("y = besselj(2.3, x);", "x = linspace(0.1, 200, " + num(n) + ");"); }},
      {"special/betainc", oN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("y = betainc(x, 3.5, 20);", "x = linspace(0, 1, " + num(n) + ");"); }},
      // Quadrature and solvers: work proportional to the number of intervals or steps.
      {"numeric/quadgk", oN, 64, 16384,
       [](int64_t n) {
         return interpOp("q = quadgk(@(x) sin(x), 0, 1, 'Waypoints', w);",
                         "w = (1:" + num(n) + ") / " + num(n + 1) + ";");
       }},
      {"numeric/ode23", oN, 64, 16384,
       [](int64_t n) {
         return interpOp("[t, y] = ode23(@(t, y) -y, [0 1], 1, o);",
                         "o = odeset('MaxStep', 1 / " + num(n) + ", 'InitialStep', 1 / " + num(n) + ");");
       }},
      // Sparse matrices: work proportional to the number of nonzeros.
      {"sparse/ichol-ict", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("L = ichol(A, struct('type', 'ict', 'droptol', 0.01));",
                         "A = spdiags(ones(" + num(n) + ", 1) * [-1 -1 5 -1 -1], [-20 -1 0 1 20], " + num(n) + ", " +
                             num(n) + ");");
       }},
      {"interp/interp1-spline", oNLogN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("y = interp1(x, sin(x), x + 0.5, 'spline');", "x = 1:" + num(n) + ";"); }},
      {"geometry/delaunayn-3d", oNLogN, 256, 1 << 14,
       [](int64_t n) { return interpOp("T = delaunayn(X);", "rand('seed', 1); X = rand(" + num(n) + ", 3);"); }},
      {"geometry/contourc", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("c = contourc(z, 5);",
                         "[x, y] = meshgrid(linspace(-3, 3, round(sqrt(" + num(n) + ")))); z = sin(x) .* cos(2 * y);");
       }},
      {"geometry/inpolygon", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("in = inpolygon(x, x, cos(t), sin(t));",
                         "x = linspace(-1, 1, " + num(n) + "); t = linspace(0, 6, 40);");
       }},
      {"geometry/isosurface", oN, 4096, 1 << 20,
       [](int64_t n) {
         return interpOp("[f, v] = isosurface(V, 0.5);",
                         "[x, y, z] = meshgrid(linspace(-1, 1, round(" + num(n) + "^(1/3)))); V = x.^2 + y.^2 + z.^2;");
       }},
      {"geometry/griddata-natural", oNLogN, 256, 1 << 14,
       [](int64_t n) {
         return interpOp("q = griddata(x, y, x, 0.1:0.1:0.9, 0.1:0.1:0.9, 'natural');",
                         "rand('seed', 1); x = rand(" + num(n) + ", 1); y = rand(" + num(n) + ", 1);");
       }},
      {"set/uniquetol", oNLogN, 1024, 1 << 19,
       [](int64_t n) { return interpOp("c = uniquetol(x);", "x = mod((1:" + num(n) + ") * 0.6180339887498949, 1);"); }},
      {"set/ismembertol", oNLogN, 1024, 1 << 19,
       [](int64_t n) {
         return interpOp("t = ismembertol(x, x);", "x = mod((1:" + num(n) + ") * 0.6180339887498949, 1);");
       }},
      {"sparse/build-ijv", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("i = 1:" + num(n) + "; S = sparse([i i(2:end)], [i i(1:end-1)], 1, " + num(n) + ", " + num(n) +
                         ");");
       }},
      {"sparse/scale-round", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("r = round(3 * s);", "i = 1:" + num(n) + "; s = sparse(i, i, i / 7);"); }},
      {"sparse/build-ijv-duplicates", oNLogN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("S = sparse(i, 1, v);",
                         "i = mod((1:" + num(n) + ") * 7919, " + num(n / 16) + ") + 1; v = 1 ./ (1:" + num(n) + ");");
       }},
      {"sparse/add-transpose", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("S = spdiags(ones(" + num(n) + ", 3), -1:1, " + num(n) + ", " + num(n) + "); T = S + S';");
       }},
      {"sparse/unique-rows", oNLogN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("u = unique(S, 'rows'); d = isdiag(S);", "S = logical(sparse(repmat((1:" + num(n) +
                                                                      ")', 1, 3), randi(600, " + num(n) + ", 3), 1, " +
                                                                      num(n) + ", 600));");
       }},
      {"sparse/round-values", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("S = spdiags(rand(" + num(n) + ", 3), -1:1, " + num(n) + ", " + num(n) +
                         "); T = 1e-3 * round(1e3 * S);");
       }},
      {"sparse/matmul", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("S = spdiags(ones(" + num(n) + ", 3), -1:1, " + num(n) + ", " + num(n) + "); T = S * S;");
       }},
      {"sparse/solve-tridiagonal", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("S = spdiags([-ones(" + num(n) + ", 1), 4 * ones(" + num(n) + ", 1), -ones(" + num(n) +
                         ", 1)], -1:1, " + num(n) + ", " + num(n) + "); x = S \\ ones(" + num(n) + ", 1);");
       }},
      {"sparse/pcg-tridiagonal", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("S = spdiags(repmat([-1 4 -1], " + num(n) + ", 1), -1:1, " + num(n) + ", " + num(n) +
                         "); [x, fl] = pcg(S, ones(" + num(n) + ", 1), 1e-10, 100);");
       }},
      {"sparse/gmres-tridiagonal", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("S = spdiags(repmat([-1 4 -1], " + num(n) + ", 1), -1:1, " + num(n) + ", " + num(n) +
                         "); [x, fl] = gmres(S, ones(" + num(n) + ", 1), 10, 1e-10, 10);");
       }},
      {"sparse/bicgstab-tridiagonal", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("S = spdiags(repmat([-1 4 -2], " + num(n) + ", 1), -1:1, " + num(n) + ", " + num(n) +
                         "); [x, fl] = bicgstab(S, ones(" + num(n) + ", 1), 1e-10, 100);");
       }},
      {"sparse/ilu-crout", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("S = spdiags(repmat([-1 4 -1], " + num(n) + ", 1), -1:1, " + num(n) + ", " + num(n) +
                         "); [L, U] = ilu(S, struct('type', 'crout', 'droptol', 1e-4));");
       }},
      {"sparse/ilu-ilutp", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("S = spdiags(repmat([-1 4 -2], " + num(n) + ", 1), -1:1, " + num(n) + ", " + num(n) +
                         "); [L, U, P] = ilu(S, struct('type', 'ilutp', 'droptol', 1e-4));");
       }},
      {"sparse/lu-tridiagonal", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("[L, U, p] = lu(A, 1.0, 'vector');",
                         "n = " + num(n) + "; A = spdiags([-ones(n, 1), 4*ones(n, 1), -ones(n, 1)], -1:1, n, n);");
       }},
      {"sparse/lu-column-order", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("[L, U, P, Q, R] = lu(A);",
                         "n = " + num(n) + "; A = spdiags([-ones(n, 1), 4*ones(n, 1), -ones(n, 1)], -1:1, n, n);");
       }},
      {"sparse/amd-poisson", oNLogN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("p = amd(A);", "A = gallery('poisson', " + num(int64_t(std::sqrt(double(n)))) + ");");
       }},
      {"sparse/eigs-largest", oN, 1024, 1 << 17,
       [](int64_t n) {
         return interpOp("n = " + num(n) +
                         "; S = spdiags([[linspace(0, 1, n - 4)'; (2:5)'], 0.01 * ones(n, 2)], [0 1 -1], n, n); "
                         "d = eigs(S, 4);");
       }},
      {"sparse/column-loop", oN, 256, 1 << 16,
       [](int64_t n) {
         return interpOp("S = speye(" + num(n) + "); s = 0; for k = 1:" + num(n) + ", s = s + nnz(S(:, k)); end");
       }},
      {"sparse/assign-loop", oN, 256, 1 << 16,
       [](int64_t n) {
         return interpOp("S = sparse(" + num(n) + ", " + num(n) + "); for k = 1:" + num(n) + ", S(k, k) = k; end");
       }},
      {"sparse/kron", oN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("K = kron(speye(" + num(n) + "), sparse([1 2; 3 4]));"); }},
      {"sparse/max-of-rows", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("s = max(S, [], 2);", "S = speye(" + num(n) + ");"); }},
      {"interp/linprog", oNSquared, 64, 4096,
       [](int64_t n) {
         return interpOp("x = linprog(-c, A, b, [], [], zeros(n, 1), [], o);",
                         "n = " + num(n) +
                             "; A = spdiags(ones(n, 1) * [1 2 1], -1:1, n, n); b = mod((1:n)', 7) + 5; c = "
                             "mod((1:n)' * 3, 5) + 1; o = optimset('Display', 'off');");
       }},
      {"interp/intlinprog-50-nodes", oNSquared, 64, 1024,
       [](int64_t n) {
         return interpOp("x = intlinprog(-c, 1:n, A, b, [], [], zeros(n, 1), [], o);",
                         "n = " + num(n) +
                             "; A = spdiags(ones(n, 1) * [1 2 1], -1:1, n, n); b = mod((1:n)', 7) + 5; c = "
                             "mod((1:n)' * 3, 5) + 1; o = optimset('Display', 'off', 'MaxNodes', 50);");
       }},
      {"interp/intlinprog-no-bounds", oNSquared, 8, 128,
       [](int64_t n) {
         return interpOp(
             "[x, f, flag] = intlinprog(zeros(n, 1), 1:n, [], [], E, 100003, -Inf(n, 1), [], o);",
             "n = " + num(n) + "; E = 30030 + 210 * (1:n); E(end) = 30031; o = optimset('Display', 'off');");
       }},
      {"interp/quadprog", oN, 256, 1 << 15,
       [](int64_t n) {
         return interpOp("x = quadprog(H, c, [], [], [], [], [], u, [], o);",
                         "n = " + num(n) +
                             "; H = spdiags(ones(n, 1) * [-1 2.5 -1], -1:1, n, n); c = -ones(n, 1); u = "
                             "mod((1:n)', 5) / 4; o = optimset('Display', 'off');");
       }},
      {"interp/quadprog-sparse-rows", oN, 1024, 1 << 15,
       [](int64_t n) {
         return interpOp(
             "x = quadprog(H, c, A, b, E, e, l, u, [], o);",
             "n = " + num(n) +
                 "; k = n / 2; H = spdiags([ones(k, 1); zeros(k, 1)], 0, n, n); c = sin((1:n)'); A = "
                 "spdiags(ones(n, 1) * [1 1], [0 5], n, n); b = ones(n, 1); E = [spdiags(ones(k, 1) * [1 -1], "
                 "0:1, k, k), -speye(k)]; e = zeros(k, 1); l = -3 * ones(n, 1); u = -l; o = "
                 "optimset('Display', 'off');");
       }},
      {"sparse/sum-and-mask", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("S = speye(" + num(n) + "); s = sum(S, 2); S(S > 0) = 2;"); }},
      {"interp/append-end+1", oN, 1024, 1 << 17,
       [](int64_t n) { return interpOp("x = []; for k = 1:" + num(n) + ", x(end + 1) = k; end"); }},
      {"interp/diff", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("x = (1:" + num(n) + ") .^ 2; y = diff(x, 2); z = diff(reshape(x, [], 4), 1, 2);");
       }},
      {"interp/sparse-chol-tridiagonal", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("n = " + num(n) +
                         "; T = spdiags([-ones(n, 1), 4*ones(n, 1), -ones(n, 1)], -1:1, n, n); R = chol(T);");
       }},
      {"interp/sparse-chol-amd-poisson", oNSquared, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("T = gallery('poisson', " + num(int64_t(std::sqrt(double(n)))) + "); [R, p, Q] = chol(T);");
       },
       "N grid points; about O(N^1.5) flops, the nearest class above is N^2"},
      {"interp/class-property-elements", oN, 256, 1 << 16,
       [](int64_t n) {
         return interpOp("classdef BenchV\nproperties, v = []; end\nend\no = BenchV(); o.v = zeros(1, " + num(n) +
                         "); for k = 1:" + num(n) + ", o.v(k) = k; end");
       }},
      {"interp/class-method-call", oN, 256, 1 << 15,
       [](int64_t n) {
         return interpOp(
             "classdef BenchH < handle\nproperties, s = 0; end\nmethods, function add(o, x), o.s = o.s + x; "
             "end, end\nend\no = BenchH(); for k = 1:" +
             num(n) + ", o.add(k); end");
       }},
      // Handles of a function, called by a function and by a method with an object.
      {"interp/handle-call", oN, 256, 1 << 15,
       [](int64_t n) {
         return interpOp(
             "classdef BenchF < handle\nmethods, function s = run(o, f, n), s = 0; for k = 1:n, s = s + f(o, k); end, "
             "end, end\nend\nfunction y = bench_f(o, x), y = x; end\nfunction s = bench_g(f, n), s = 0; for k = 1:n, s "
             "= s "
             "+ f(0, k); end, end\no = BenchF(); a = o.run(@bench_f, " +
             num(n) + "); b = bench_g(@bench_f, " + num(n) + ");");
       }},
      {"interp/sparse-expm-blocks", oN, 1024, 1 << 17,
       [](int64_t n) { return interpOp("P = expm(kron(speye(" + num(n / 4) + "), sparse(gallery('tridiag', 4))));"); }},
      {"interp/fft-power-of-2", oNLogN, 1024, 1 << 19,
       [](int64_t n) { return interpOp("y = fft((1:" + num(n) + ") + 0.5);"); }},
      {"interp/fft-dimension-3", oN, 1024, 1 << 21,
       [](int64_t n) { return interpOp("y = fft(x, [], 3);", "x = rand(16, " + num(n / 256) + ", 16);"); }},
      {"interp/fft-many-columns", oN, 1024, 1 << 21,
       [](int64_t n) { return interpOp("y = fft(x);", "x = rand(95, " + num(n / 95) + ");"); }},
      {"interp/fft-small-calls", oN, 256, 1 << 16,
       [](int64_t n) { return interpOp("for k = 1:" + num(n) + ", y = fft(x); end", "x = rand(95, 1);"); }},
      {"interp/fft-prime", oNLogN, 2048, 1 << 18,
       [](int64_t n) {
         while ([&] {
           for (int64_t d = 2; d * d <= n; ++d)
             if (n % d == 0) return true;
           return false;
         }())
           ++n;
         return interpOp("y = fft((1:" + num(n) + ") + 0.5);");
       }},
      {"interp/convhull-2d", oNLogN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("h = convhull(P);", "rng(1); P = randn(" + num(n) + ", 2);"); }},
      {"interp/convhull-3d-sphere", oNLogN, 1024, 1 << 16,
       [](int64_t n) {
         return interpOp("h = convhull(P);", "rng(1); P = randn(" + num(n) + ", 3); P = P ./ sqrt(sum(P .^ 2, 2));");
       }},
      {"interp/delaunay", oNLogN, 1024, 1 << 16,
       [](int64_t n) { return interpOp("t = delaunay(P(:, 1), P(:, 2));", "rng(1); P = rand(" + num(n) + ", 2);"); }},
      {"interp/dmperm", oN, 1024, 1 << 16,
       [](int64_t n) {
         return interpOp("p = dmperm(A);", "n = " + num(n) + "; A = spdiags(ones(n, 3), -1:1, n, n);");
       }},
      {"interp/filter", oN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("y = filter([1 2 1], [1 -0.5], x);", "x = ones(1, " + num(n) + ");"); }},
      {"interp/conv2", oNSquared, 32, 512,
       [](int64_t n) { return interpOp("C = conv2(A, ones(3), 'same');", "A = ones(" + num(n) + ");"); }},
      {"interp/save-load-objects", oN, 256, 1 << 14,
       [](int64_t n) {
         return interpOp(
             "save(f, 'c'); w = load(f); delete(f);",
             "classdef Saved < handle\n  properties, a = 0; b; end\nend\nf = [tempname '.mat']; c = cell(1, " + num(n) +
                 "); p = Saved(); for k = 1:" + num(n) + ", q = Saved(); q.a = k; q.b = p; c{k} = q; end");
       }},
      {"symbolic/sum", oNLogN, 64, 1 << 13,
       [](int64_t n) { return interpOp("s = sum(v);", "syms x; k = 1:" + num(n) + "; v = x.^k + k*x;"); }},
      // The order of the terms compares n different functions.
      {"symbolic/text", oNLogN, 64, 1 << 12,
       [](int64_t n) {
         return interpOp("t = char(s);", "syms x; k = 1:" + num(n) + "; s = sum(sin(k*x) + k.*x.^k);");
       }},
      {"symbolic/matlabFunction", oNLogN, 64, 1 << 12,
       [](int64_t n) {
         return interpOp("f = matlabFunction(x.^2 + 1, 'Vars', {x});", "x = sym('x', [" + num(n) + " 1]);");
       }},
      // One fraction for all terms, where each step has a common divisor of polynomials.
      {"symbolic/simplify", oNCubed, 4, 32,
       [](int64_t n) { return interpOp("s = simplify(e);", "syms x; e = sum(1 ./ (x + (1:" + num(n) + ")));"); }},
      // x^n - 1 has a factor for each divisor of n; the numbers of the factors stay small.
      {"symbolic/factor", oNCubed, 8, 128,
       [](int64_t n) { return interpOp("f = factor(x^" + num(n) + " - 1);", "syms x;"); }},
      // Partial fractions with n linear factors.
      {"symbolic/int", oNCubed, 2, 16,
       [](int64_t n) { return interpOp("f = int(1/e, x);", "syms x; e = prod(x + (1:" + num(n) + "));"); }},
      // log(3) with n digits; the products and quotients of BigInt take n^2, and there are log(n) steps.
      {"symbolic/vpa", oNCubed, 64, 2048,
       [](int64_t n) { return interpOp("d = vpa(e, " + num(n) + ");", "e = log(sym(3));"); }},
      // A chain of n equations, where each has two unknowns.
      {"symbolic/solve", oNCubed, 2, 12,
       [](int64_t n) {
         return interpOp("s = solve([x(1:end-1) + 2*x(2:end) == 1; x(1) - x(end) == 3], x);",
                         "x = sym('x', [" + num(n) + " 1]);");
       }},
      {"symbolic/expand", oNCubed, 8, 64,
       [](int64_t n) { return interpOp("e = expand((x + y + 1)^" + num(n) + ");", "syms x y;"); }},
      {"interp/inv", oNCubed, 32, 1024,
       [](int64_t n) { return interpOp("B = inv(A);", "A = magic(" + num(n + 1) + ");"); }},
      // A gradient goes back over the tape once: linear in the number of recorded operations.
      {"interp/dlgradient-tape", oN, 64, 4096,
       [](int64_t n) {
         return interpOp("g = dlfeval(@el_f, x);",
                         "x = dlarray([1 2; 3 4]); function g = el_f(x), y = x; for k = 1:" + num(n) +
                             ", y = 0.5 * y + x; end, g = dlgradient(sum(y, 'all'), x); end");
       }},
      {"interp/svd", oNCubed, 32, 512,
       [](int64_t n) { return interpOp("[U, S, V] = svd(A);", "A = rand(" + num(n) + ");"); }},
      {"interp/bicg-iterations", oN, 1024, 1 << 17,
       [](int64_t n) {
         return interpOp("[x, f] = bicg(A, b, 1e-20, 10);",
                         "n = " + num(n) + "; A = spdiags(ones(n, 1) * [-1 4 -2], -1:1, n, n); b = ones(n, 1);");
       }},
      {"interp/graph-shortestpath", oNLogN, 1024, 1 << 16,
       [](int64_t n) {
         return interpOp("d = distances(g, 1);", "n = " + num(n) + "; g = graph(1:n - 1, 2:n, ones(1, n - 1));");
       }},
      {"interp/decomposition-solve", oNSquared, 64, 1024,
       [](int64_t n) {
         return interpOp("x = d \\ b;", "A = rand(" + num(n) + ") + " + num(n) + " * eye(" + num(n) +
                                            "); d = decomposition(A); b = ones(" + num(n) + ", 1);");
       }},
      {"interp/parfor-iterations", oN, 256, 1 << 16,
       [](int64_t n) {
         return interpOp("x = zeros(1, " + num(n) + "); parfor k = 1:" + num(n) + ", x(k) = k ^ 2; end;",
                         "parpool(4);");
       },
       "", true},
      {"interp/setdiff", oNLogN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("c = setdiff(1:" + num(n) + ", 1:3:" + num(n) + ");"); }},
      {"interp/accumarray", oN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("s = mod((1:" + num(n) + ")', 100) + 1; r = accumarray(s, 1);"); }},
      {"interp/sortrows", oNLogN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("x = mod((1:" + num(n) + ")' * [7 13], 101); y = sortrows(x);"); }},
      {"interp/histc", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("[c, k] = histc(x, 0:0.01:1);", "x = rand(1, " + num(n) + ");"); }},
      {"interp/gallery-poisson", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("A = gallery('poisson', " + num(int64_t(std::sqrt(double(n)))) + ");"); },
       "N is the number of grid points"},
      {"interp/gallery-wathen", oN, 1024, 1 << 18,
       [](int64_t n) {
         int64_t m = int64_t(std::sqrt(double(n) / 3));
         return interpOp("A = gallery('wathen', " + num(m) + ", " + num(m) + ");");
       },
       "N is about the number of nodes"},
      {"interp/oncleanup-call", oN, 256, 1 << 14,
       [](int64_t n) {
         return interpOp("for k = 1:" + num(n) + ", f(); end\nfunction f()\n  c = onCleanup(@() 1);\nend\n");
       }},
      {"interp/struct-field-assign", oN, 256, 1 << 18,
       [](int64_t n) { return interpOp("s.v = zeros(1, " + num(n) + "); for k = 1:" + num(n) + ", s.v(k) = k; end"); }},
      {"interp/struct-array-append", oN, 1024, 1 << 17,
       [](int64_t n) {
         return interpOp("s = struct('a', {}, 'b', {}); for k = 1:" + num(n) +
                         ", s(k).a = k; s(end).b = 1; end, t = s([]); for k = 1:" + num(n) +
                         ", t(end + 1) = s(k); end");
       }},
      {"interp/object-array-append", oN, 1024, 1 << 16,
       [](int64_t n) {
         return interpOp("a = P.empty; for k = 1:" + num(n) + ", a(end + 1) = P(k); end, a(end + 1).x = 1;",
                         "classdef P\n  properties, x = 0; end\n  methods\n    function o = P(x), if nargin, o.x = x; "
                         "end, end\n  end\nend\n");
       }},
      {"interp/struct-many-fields", oN, 1024, 1 << 16,
       [](int64_t n) {
         return interpOp("s = struct(); for k = 1:numel(c), s.(c{k}) = k; end, for k = 1:numel(c), y = s.(c{k}); end",
                         "c = cellstr(num2str((1:" + num(n) + ")', 'f%d'));");
       }},
      {"interp/md5", oN, 1024, 1 << 22,
       [](int64_t n) { return interpOp("h = digestMD5(x);", "x = uint8(mod(1:" + num(n) + ", 251));"); }},
      {"interp/cell-assign", oN, 256, 1 << 18,
       [](int64_t n) { return interpOp("c = cell(1, " + num(n) + "); for k = 1:" + num(n) + ", c{k} = k; end"); }},
      {"interp/function-call", oN, 256, 1 << 16,
       [](int64_t n) {
         return interpOp("for k = 1:" + num(n) + ", y = f(k); end\nfunction r = f(x)\n  r = x + 1;\nend\n");
       }},
      // Calls in a function of a file, in a folder with private functions.
      {"interp/file-function-call", oN, 256, 1 << 16,
       [](int64_t n) {
         namespace fs = std::filesystem;
         const fs::path dir = fs::temp_directory_path() / "eigenkleid_bench_calls";
         fs::create_directories(dir / "private");
         std::ofstream(dir / "private" / "el_other.m") << "function r = el_other(x), r = x; end\n";
         std::ofstream(dir / "el_calls.m")
             << "function s = el_calls(n), s = 0; for k = 1:n, s = max(s, abs(k)); end, end\n";
         return interpOp("s = el_calls(" + num(n) + ");", "addpath('" + dir.string() + "');");
       }},
      // The start of an interpreter and the first call of a function that is written in the language.
      {"interp/first-library-call", oN, 1, 16,
       [](int64_t n) {
         return Op([n] {
           for (int64_t k = 0; k < n; ++k) interpOp("q = quantile(1:10, 0.5);")();
         });
       },
       "N is the number of interpreters"},
      // A function of a package: the name of the package alone is nothing.
      {"interp/package-function-call", oN, 256, 1 << 16,
       [](int64_t n) {
         namespace fs = std::filesystem;
         const fs::path dir = fs::temp_directory_path() / "eigenkleid_bench_package";
         fs::create_directories(dir / "+elpkg");
         std::ofstream(dir / "+elpkg" / "same.m") << "function r = same(x), r = x; end\n";
         return interpOp("s = 0; for k = 1:" + num(n) + ", s = elpkg.same(k); end", "addpath('" + dir.string() + "');");
       }},
      // Loops with real scalars and elements of arrays.
      {"interp/scalar-expression", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("a = 0.5; s = 0; for k = 1:" + num(n) + ", s = (s + a * k) / (1 + a) - 2 * a; end");
       }},
      {"interp/scalar-elements", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("s = 0; for k = 2:" + num(n) + ", if x(k) > x(k - 1), s = s + x(k) * M(2, end); end, end",
                         "x = rand(1, " + num(n) + "); M = [1 2; 3 4];");
       }},
      {"interp/anonymous-call", oN, 256, 1 << 16,
       [](int64_t n) { return interpOp("g = @(x) x + 1; for k = 1:" + num(n) + ", y = g(k); end"); }},
      {"interp/elementwise", oN, 1024, 1 << 22, [](int64_t n) { return interpOp("x = (1:" + num(n) + ") .* 2 + 1;"); }},
      {"interp/sum", oN, 1024, 1 << 22, [](int64_t n) { return interpOp("s = sum(1:" + num(n) + ");"); }},
      {"interp/sum-vecdim", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("s = sum(reshape(1:" + num(n) + ", 2, [], 4), [1 3]);"); }},
      {"interp/gpu-elementwise", oN, 1 << 18, 1 << 24,
       [](int64_t n) { return interpOp("x = gather(sum(gpuArray.ones(1, " + num(n) + ", 'single') .* 2 + 1));"); }, "",
       true},
      {"interp/gpu-assign", oN, 256, 1 << 18,
       [](int64_t n) {
         return interpOp("g = gpuArray(zeros(1, " + num(n) + ")); for k = 1:" + num(n) + ", g(k) = k; end");
       }},
      {"interp/sort", oNLogN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("x = sort(mod((1:" + num(n) + ") * 7919, 1000003));"); }},
      {"interp/datetime-text", oN, 256, 1 << 15,
       [](int64_t n) { return interpOp("c = char(d); e = datetime(c);", "d = datetime(2024, 1, 1:" + num(n) + ");"); }},
      {"interp/datetime-elements", oN, 256, 1 << 15,
       [](int64_t n) {
         return interpOp("k = 0; for j = 1:" + num(n) + ", k = k + (d(j) < d(1)); end",
                         "d = datetime(2024, 1, 1:" + num(n) + ");");
       }},
      {"interp/datetime-assign", oN, 256, 1 << 15,
       [](int64_t n) {
         return interpOp("x = d(1); for j = 1:" + num(n) + ", d(j) = d(1); x(end + 1) = d(1); end",
                         "d = datetime(2024, 1, 1:" + num(n) + ");");
       }},
      {"interp/datetime-sort", oNLogN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("x = sort(d) + hours(1);", "d = datetime(2024, 1, mod((1:" + num(n) + ") * 7919, 1000003));");
       }},
      // 64-bit integers with values above 2^53.
      {"interp/int64-arithmetic", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("y = (x + int64(7)) .* int64(3) - x; z = x > y;",
                         "x = int64(9007199254740993) + int64(1:" + num(n) + ");");
       }},
      {"interp/int64-divide", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("y = x / 3.5; z = mod(x, int64(1000));",
                         "x = int64(9007199254740993) + int64(1:" + num(n) + ");");
       }},
      {"interp/makeUniqueStrings", oN, 1024, 1 << 17,
       [](int64_t n) {
         return interpOp("y = matlab.lang.makeUniqueStrings(x);", "x = repmat({'a'}, 1, " + num(n) + ");");
       }},
      {"interp/movfun", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("y = movfun(@mean, x, 5); z = movmedian(x, 5);", "x = mod((1:" + num(n) + ") * 7919, 1009);");
       }},
      {"interp/quantile", oNLogN, 1024, 1 << 19,
       [](int64_t n) {
         return interpOp("q = quantile(x, [0.1 0.5 0.9]);", "x = mod((1:" + num(n) + ") * 7919, 1000003);");
       }},
      {"interp/cummax", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("[y, i] = cummax(x);", "x = mod((1:" + num(n) + ") * 7919, 1000003);"); }},
      {"interp/bits", oN, 1024, 1 << 19,
       [](int64_t n) {
         return interpOp("y = bitshift(bitset(x, 3), 2); z = hex2num(num2hex(y)); b = typecast(y, 'uint8');",
                         "x = 1:" + num(n) + ";");
       }},
      {"interp/audiowrite-read", oN, 1024, 1 << 20,
       [](int64_t n) {
         return interpOp("audiowrite(f, y, 44100); z = audioread(f); delete(f);",
                         "y = sin(1:" + num(n) + ")'; f = [tempname '.wav'];");
       }},
      {"interp/convn", oN, 1024, 1 << 19,
       [](int64_t n) {
         return interpOp("y = convn(x, ones(3, 3, 3), 'same');", "x = rand(16, 16, " + num(n / 256) + ");");
       }},
      {"interp/etree-symrcm", oNLogN, 1024, 1 << 15,
       [](int64_t n) {
         return interpOp("[p, q] = etree(A); r = symrcm(A);",
                         "n = " + num(n) + "; A = spdiags(ones(n, 5), [-9 -1 0 1 9], n, n);");
       }},
      {"interp/textscan", oN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("c = textscan(t, '%f %s', 'Delimiter', ',');", "t = sprintf('%d,ab\\n', 1:" + num(n) + ");");
       }},
      {"interp/sprand", oNLogN, 1024, 1 << 18,
       [](int64_t n) { return interpOp("A = sprand(n, n, 4 / n);", "n = " + num(n) + ";"); }},
      {"interp/hess-qz", oNCubed, 32, 256,
       [](int64_t n) {
         return interpOp("[P, H] = hess(A); [S, T, Q, Z] = qz(A, B);",
                         "rand('twister', 1); A = rand(" + num(n) + "); B = rand(" + num(n) + ");");
       }},
      {"interp/dither", oN, 1024, 1 << 19,
       [](int64_t n) { return interpOp("y = dither(x);", "x = rand(256, " + num(n / 256) + ");"); }},
      {"interp/fftfilt", oN, 1024, 1 << 19,
       [](int64_t n) { return interpOp("y = fftfilt(b, x);", "b = ones(1, 60) / 60; x = sin(1:" + num(n) + ");"); }},
      {"interp/int64-cumsum", oN, 1024, 1 << 20,
       [](int64_t n) { return interpOp("y = cumsum(x); s = sum(x, 'native');", "x = int64(1:" + num(n) + ");"); }},
      {"interp/int64-sort", oNLogN, 1024, 1 << 18,
       [](int64_t n) {
         return interpOp("y = sort(x); u = unique(x); t = ismember(x, y);",
                         "x = int64(9007199254740993) + int64(mod((1:" + num(n) + ") * 7919, 1000003));");
       }},
      {"interp/matmul", oNCubed, 32, 1024,
       [](int64_t n) { return interpOp("B = A * A;", "A = rand(" + num(n) + ");"); }},
      {"interp/matmul-own", oNCubed, 32, 1024,
       [](int64_t n) { return interpOp("B = A * A';", "A = rand(" + num(n) + ");"); }},
  };
}

// The same operation on the CPU and on the GPU, with the values in place and until the result is complete.
void addGpuCases(std::vector<Case>& all) {
  const EigenKleid::gpu::Backend* b = EigenKleid::gpu::backend();
  if (!b) return;
  struct Kind {
    const char *name, *code, *size;
    bench::Order expected;
    int64_t lo, hi;
  };
  for (const Kind& k : {Kind{"multiply", "y = x * x;", "n, n", bench::Order::NCubed, 32, 2048},
                        Kind{"solve", "y = x \\ x(:, 1);", "n, n", bench::Order::NCubed, 32, 2048},
                        Kind{"fft", "y = fft(x);", "n, 1", bench::Order::NLogN, 1 << 10, 1 << 22},
                        Kind{"expression", "y = exp(-x .* x) .* cos(3 * x) + sqrt(x) ./ (1 + x);", "n, 1",
                             bench::Order::N, 1 << 10, 1 << 22}})
    for (const std::string type : {"single", "double"})
      for (const bool gpu : {false, true}) {
        if (gpu && type == "double" && !b->supportsDouble()) continue;
        const std::string code = std::string(k.code) + (gpu ? " wait(d);" : "");
        const std::string x = "rand(" + std::string(k.size) + ", '" + type + "')";
        const std::string setup = gpu ? "d = gpuDevice; x = gpuArray(" + x + "); " + code : "x = " + x + ";";
        all.push_back({std::string("gpu/") + k.name + "-" + type + (gpu ? "-gpu" : "-cpu"), k.expected, k.lo, k.hi,
                       [=](int64_t n) { return interpOp(code, "n = " + num(n) + "; " + setup); }, "", true});
      }
  // The product of a sparse matrix with 7 values in a row and a vector.
  if (b->supportsDouble())
    for (const bool gpu : {false, true})
      all.push_back(
          {std::string("gpu/sparse-double") + (gpu ? "-gpu" : "-cpu"), bench::Order::N, 1 << 10, 1 << 20,
           [=](int64_t n) {
             const std::string make = "n = " + num(n) + "; s = spdiags(ones(n, 7), -3:3, n, n); x = rand(n, 1); ";
             return interpOp(std::string("y = s * x;") + (gpu ? " wait(d);" : ""),
                             make + (gpu ? "d = gpuDevice; s = gpuArray(s); x = gpuArray(x); y = s * x;" : ""));
           },
           "", true});
  // The product of two sparse matrices with 27 values in a row.
  if (b->supportsDouble())
    for (const bool gpu : {false, true})
      all.push_back({std::string("gpu/sparse-square") + (gpu ? "-gpu" : "-cpu"), bench::Order::N, 1 << 10, 1 << 18,
                     [=](int64_t n) {
                       const std::string make = "n = " + num(n) + "; s = spdiags(rand(n, 27), -13:13, n, n); ";
                       return interpOp(std::string("y = s * s;") + (gpu ? " wait(d);" : ""),
                                       make + (gpu ? "d = gpuDevice; s = gpuArray(s); y = s * s;" : ""));
                     },
                     "", true});
}

const char* orderName(bench::Order o) {
  switch (o) {
    case bench::Order::N:
      return "O(N)";
    case bench::Order::NLogN:
      return "O(NlgN)";
    case bench::Order::NSquared:
      return "O(N^2)";
    default:
      return "O(N^3)";
  }
}

// Console output plus a record of the shortest time of each case and size.
class TimeReporter : public benchmark::ConsoleReporter {
 public:
  std::map<std::string, std::map<double, double>> times;
  void ReportRuns(const std::vector<Run>& reports) override {
    ConsoleReporter::ReportRuns(reports);
    for (const Run& r : reports) {
      if (r.run_type != Run::RT_Iteration || r.skipped) continue;
      const double t = r.run_name.time_type == "real_time" ? r.GetAdjustedRealTime() : r.GetAdjustedCPUTime();
      const auto at = times[r.run_name.function_name].emplace(std::stod(r.run_name.args), t).first;
      at->second = std::min(at->second, t);
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
#ifdef __GLIBC__
  // Keeps freed memory in the process; new pages for each large array would distort the times.
  if (!mallopt(M_MMAP_MAX, 0) || !mallopt(M_TRIM_THRESHOLD, std::numeric_limits<int>::max()))
    std::fprintf(stderr, "The allocator settings failed; large sizes can look too slow.\n");
#endif
  std::vector<char*> args(argv, argv + argc);
  bool hasMinTime = false, list = false;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    hasMinTime = hasMinTime || a.rfind("--benchmark_min_time", 0) == 0;
    list = list || a == "--list";
  }
  std::vector<Case> all = cases();
  addGpuCases(all);
  if (list) {
    for (const Case& c : all) std::printf("%-28s %-8s %s\n", c.name.c_str(), orderName(c.expected), c.note.c_str());
    return 0;
  }
  static char minTime[] = "--benchmark_min_time=0.05s";
  if (!hasMinTime) args.push_back(minTime);
  int n = int(args.size());
  benchmark::Initialize(&n, args.data());
  if (benchmark::ReportUnrecognizedArguments(n, args.data())) return 2;

  for (const Case& c : all) {
    auto prepare = c.prepare;
    auto* b = benchmark::RegisterBenchmark(c.name,
                                           [prepare](benchmark::State& state) {
                                             Op op = prepare(state.range(0));
                                             op();  // the first call of a function parses its source
                                             for (auto _ : state) op();
                                           })
                  ->RangeMultiplier(2)
                  ->Range(c.lo, c.hi)
                  ->Unit(benchmark::kMillisecond);
    if (c.realTime) b->UseRealTime();
  }
  TimeReporter reporter;
  benchmark::RunSpecifiedBenchmarks(&reporter);
  benchmark::Shutdown();

  int fails = 0;
  std::printf("\nGrowth: the time per unit of expected work, largest size relative to the cheapest smaller one.\n");
  std::printf("%-28s %-8s %6s %6s %s\n", "case", "expected", "growth", "limit", "result");
  for (const Case& c : all) {
    auto it = reporter.times.find(c.name);
    if (it == reporter.times.end()) continue;
    const bench::Growth g = bench::growthOf(c.expected, it->second);
    fails += !g.ok();
    std::printf("%-28s %-8s %6.2f %6.2f %s%s%s\n", c.name.c_str(), orderName(c.expected), g.factor, g.limit,
                !g.measured ? "too few sizes"
                : g.ok()    ? "ok"
                            : "FAIL",
                c.note.empty() ? "" : "  # ", c.note.c_str());
  }
  std::printf("%d case(s) scale worse than expected\n", fails);
  return fails ? 1 : 0;
}
