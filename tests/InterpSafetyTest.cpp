// Interpreter<Config>: programs that change or free data in the middle of its use, and sizes and depths without limits.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

#include <cstring>
#include <thread>
#ifdef __linux__
#include <sched.h>
#endif
#ifndef _WIN32
#include <pthread.h>
#endif

namespace {

// Runs a program and returns what it prints, with the error that ends it.
std::string output(const std::string& code) {
  Quiet q;
  try {
    q.in.eval(code);
  } catch (const Eigenkleid::Error& e) {
    q.out += "error " + e.identifier();
  }
  return q.out + q.err;
}

// Runs f on a thread whose stack has this size, where the system allows a choice.
void onStack(size_t kilobytes, std::function<void()> f) {
#ifdef _WIN32
  (void)kilobytes;
  std::thread(f).join();
#else
  pthread_attr_t a;
  pthread_attr_init(&a);
  ASSERT_EQ(pthread_attr_setstacksize(&a, kilobytes << 10), 0);
  pthread_t t;
  ASSERT_EQ(pthread_create(
                &t, &a,
                [](void* p) -> void* {
                  (*static_cast<std::function<void()>*>(p))();
                  return nullptr;
                },
                &f),
            0);
  pthread_join(t, nullptr);
  pthread_attr_destroy(&a);
#endif
}

const std::string down = "\nfunction r = down(n), if n <= 0, r = 0; else, r = 1 + down(n - 1); end, end\n";

TEST(Recursion, LimitIsASetting) {
  EXPECT_EQ(output("disp(get(0, 'RecursionLimit')); disp(down(300));" + down), "   500\n   300\n");
  EXPECT_EQ(output("down(600);" + down), "error Eigenkleid:recursionLimit");
  EXPECT_EQ(output("set(0, 'RecursionLimit', 50); disp(down(45)); down(55);" + down),
            "    45\nerror Eigenkleid:recursionLimit");
  EXPECT_EQ(output("old = get(groot, 'RecursionLimit'); set(groot, 'RecursionLimit', 40); set(groot, 'RecursionLimit', "
                   "old); disp(down(45))" +
                   down),
            "    45\n");
  for (const char* bad : {"0", "-5", "2.5", "Inf", "NaN", "'a'", "[1 2]", "[]"})
    EXPECT_EQ(output(std::string("set(0, 'RecursionLimit', ") + bad + ")"), "error Eigenkleid:graphics:badValue")
        << bad;
  Quiet q;
  EXPECT_EQ(q.in.recursionLimit(), Eigenkleid::DefaultConfig::maxRecursion);
  q.in.setRecursionLimit(70);
  EXPECT_EQ(interp::repr(q.in.eval("get(0, 'RecursionLimit')")), "double 1x1 70");
  q.in.eval("set(0, 'RecursionLimit', 80)");
  EXPECT_EQ(q.in.recursionLimit(), 80);
  EXPECT_THROW(q.in.setRecursionLimit(0), std::invalid_argument);
}

// Without a useful limit the stack ends the recursion, with an error and not with a crash, and the program goes on.
TEST(Recursion, EndsBeforeTheStackIsFull) {
  const auto nested = [](const char* open, const char* close, int n) {
    std::string a, b;
    for (int k = 0; k < n; ++k) a += open, b += close;
    return "r = " + a + "deep(n + 1)" + b + ";";
  };
  const std::string bodies[] = {
      "r = 1 + deep(n + 1);",      "try, r = sum(cellfun(@(x) deep(x), {n + 1})); catch e, rethrow(e); end",
      "eval('r = deep(n + 1);');", "r = feval(@deep, n + 1); c = onCleanup(@() 1);",
      nested("[", "]", 90),        nested("-", "", 180),
      nested("abs(", ")", 90),     nested("if n, ", "end, ", 0) + nested("{", "}", 60)};
  for (const size_t kilobytes : {512, 1024, 8192})
    for (const std::string& body : bodies)
      onStack(kilobytes, [&] {
        EXPECT_EQ(
            output("set(0, 'RecursionLimit', 1e6); try, deep(1); catch e, disp(e.identifier); end, disp(down(3))\n"
                   "function r = deep(n), " +
                   body + " end" + down),
            "Eigenkleid:recursionLimit\n     3\n")
            << kilobytes << " kB: " << body;
      });
}

TEST(Recursion, EndsOnAWorker) {
  EXPECT_EQ(output("parpool(2); f = parfeval(@deepest, 1); wait(f); disp(f.Error.identifier); x = zeros(1, 2);\n"
                   "parfor k = 1:2, x(k) = down(400); end, disp(x)\n"
                   "try, parfor k = 1:2, x(k) = deepest(); end, catch e, disp(e.identifier), end\n"
                   "function r = deepest(), set(0, 'RecursionLimit', 1e6); r = deep(1); end\n"
                   "function r = deep(n), r = 1 + deep(n + 1); end" +
                   down),
            "Eigenkleid:recursionLimit\n   400   400\nEigenkleid:recursionLimit\n");
}

// Values that a builtin cannot convert or compute end with an error. The fuzz target found these.
// Counts and texts keep to the element limit.
TEST(Interp, LimitedGrowth) {
  struct Limit {
    double before = Eigenkleid::maxElements();
    Limit() { Eigenkleid::setMaxElements(1e6); }
    ~Limit() { Eigenkleid::setMaxElements(before); }
  } limit;
  const std::string size = "error Eigenkleid:array:SizeLimitExceeded", width = "error Eigenkleid:printf:invalidWidth";
  EXPECT_EQ(output("inline('x', 1e9);"), "error Eigenkleid:inline:badCount");
  EXPECT_EQ(output("x = blanks(1e9);"), size);
  EXPECT_EQ(output("x = regexprep(repmat('a', 1, 1e5), 'a', repmat('b', 1, 1e5));"), size);
  EXPECT_EQ(output("x = strrep(repmat('a', 1, 1e5), 'a', repmat('b', 1, 1e5));"), size);
  EXPECT_EQ(output("x = strjoin(repmat({'a'}, 1, 1e4), repmat('b', 1, 1e6));"), size);
  EXPECT_EQ(output("x = \"a\"; for k = 1:40, x = x + x; end"), size);
  EXPECT_EQ(output("x = sprintf(repmat('%900000d', 1, 1000), 1:1000);"), size);
  EXPECT_EQ(output("x = sprintf('%900000000d', 1);"), width);
  EXPECT_EQ(output("x = sprintf('%.900000000f', 1);"), width);
  EXPECT_EQ(output("x = sparse(1, 1e9, 1);"), size);
  // A dimension beyond the last one has the length 1.
  EXPECT_EQ(output("fprintf('%d', sum([1 2], 1e9), fft([1 2], [], 1e9), flip([1 2], 1e9), sum([1 2], [1e8 1e9]));"),
            "12121212");
  EXPECT_EQ(output("x = fft(1:2, 2, 1e9);"), "error Eigenkleid:fft:badDimension");
  EXPECT_EQ(output("x = cat(1e9, 1, 2);"), "error Eigenkleid:cat:badDimension");
  EXPECT_EQ(output("fprintf('%d', size(nchoosek(1:3, 1e9)) == [0 1e9]);"), "11");
  // The size of the result is known before the work.
  for (const char* code :
       {"nchoosek(1:60, 30);", "nchoosek(1:40, 20);", "perms(1:14);", "perms(1:200);", "perms(1:14, 'unique');",
        "x = strjoin(repmat({repmat('a', 1, 1e5)}, 1, 1e5));", "x = repmat(string(repmat('a', 1, 1e5)), 1, 1e5);",
        "x = string(repmat('a', 1, 1e5)); x = x(ones(1, 1e5));", "x = \"a\"; for k = 1:40, x = [x + x, x]; end",
        "kron(speye(1e4), speye(1e4));", "x = char(repmat({repmat('a', 1, 1e5)}, 1, 1e5));",
        "x = jsonencode(repmat({repmat('a', 1, 1e5)}, 1, 1e5));", "[u, s, v] = svd(ones(1e4, 1));",
        "[q, r] = qr(ones(1e4, 1));", "[q, r, p] = qr(ones(1, 1e4));", "[l, u, p] = lu(ones(1e4, 2));",
        "ishandle(speye(1e4));", "speye(1e4) \\ speye(1e4);", "x = speye(1e4); x = x(:); x = x.';"})
    EXPECT_EQ(output(code), size) << code;
  EXPECT_EQ(output("plot(zeros(0, 2^53));").substr(0, size.size()), size);
  EXPECT_EQ(output("cell(speye(1e3));"), "error Eigenkleid:getReshapeDims:sizeVector");
  EXPECT_EQ(
      output("a = [1:3000; (3000:-1:1).^2]'; [l, u] = lu(a); [L, U, p] = lu(a, 'vector'); r = qr(a, 0);"
             "fprintf('%d', norm(l * u - a) < 1e-6, norm(L * U - a(p, :)) < 1e-6, size(l) == [3000 2], size(r));"),
      "111122");
  EXPECT_EQ(output("fprintf('%d ', nchoosek(1e9, 5e8), size(nchoosek(1:30, 29)), size(perms([1 1 1 1 1 1 1 1 1 1 1 2], "
                   "'unique')));"),
            "Inf 30 29 12 12 ");
}

// An empty array can have a huge size: no function goes through its rows or columns.
TEST(Interp, HugeEmptyArrays) {
  const std::string x =
      "x = zeros(0, 2^52); y = zeros(2^52, 0); z = zeros(2^26, 0, 2^26); b = x > 0; c = cell(0, 2^52);";
  const std::string size = "error Eigenkleid:array:SizeLimitExceeded";
  const auto same = [&](const std::string& value, const std::string& dims) {
    EXPECT_EQ(output(x + "fprintf('%d', isequal(size(" + value + "), " + dims + "));"), "1") << value;
  };
  for (const char* v :
       {"[x; x]",     "vertcat(x, x)", "cat(1, x, x, x)", "sort(x)",    "sort(x, 2)",   "sort(x, 'descend')",
        "cumsum(x)",  "cumsum(x, 2)",  "cumprod(x)",      "cummax(x)",  "cummin(x, 2)", "triu(x)",
        "tril(x, 3)", "diff(x)",       "kron(1, x)",      "kron(x, 1)", "maxk(x, 2)",   "islocalmax(x)",
        "[b; b]",     "sort(b)"})
    same(v, "[0 2^52]");
  for (const char* v : {"[y, y]", "[char(y), char(y)]", "sort(y)", "cumsum(y)", "triu(y)", "sort(y, 2, 'descend')"})
    same(v, "[2^52 0]");
  for (const char* v : {"[z, z]", "sort(z)", "sort(z, 3)", "cumsum(z, 2)", "cummax(z)", "flip(z)"})
    same(v, "[2^26 0 2^26]");
  same("cat(4, z, z)", "[2^26 0 2^26 2]");
  same("[c; c]", "[0 2^52]");
  same("sort(c)", "[0 2^52]");
  same("sum(x, 2)", "[0 1]");
  same("prod(x, 2)", "[0 1]");
  same("max(x, [], 2)", "[0 1]");
  same("diag(y)", "[0 1]");
  same("diff(x, 2^52 - 5, 2)", "[0 5]");
  same("diff(x, 2^60, 2)", "[0 0]");
  same("diff(zeros(5, 0), 7)", "[1 0]");
  same("strtrim(char(zeros(0, 5)))", "[0 0]");
  same("bwdist(z)", "[2^26 0 2^26]");
  same("duration(x, x, x)", "[0 2^52]");
  same("x \\ zeros(0, 0)", "[2^52 0]");
  same("zeros(0, 3) \\ zeros(0, 2)", "[3 2]");
  EXPECT_EQ(output(x + "r = x \\ x;"), size);
  EXPECT_EQ(
      output(x + "x(:, [3 5 3]) = []; y([1 2], :) = []; fprintf('%d', [size(x) size(y)] == [0 2^52-2 2^52-2 0]);"),
      "1111");
  EXPECT_EQ(output("a = zeros(0, 3); a(:, [1 2 3 1]) = []; b = zeros(0, 3); b(:, 4) = [];"),
            "error Eigenkleid:index:outOfRangeForDeletion");
  EXPECT_EQ(output(x + "fprintf('%d%s', issorted(x), mat2str(y));"), "1zeros(4503599627370496,0)");
  EXPECT_EQ(output("fprintf('%d ', diag(magic(4), -1), diag(magic(4), 2), size(diag(magic(4), 9)));"),
            "5 7 15 3 8 0 1 ");
  for (const char* code : {"sparse(x);", "spones(x);", "spfun(@abs, x);", "sprand(x);", "spdiags(x);", "quantile(x);",
                           "dmperm(x);", "matchpairs(x, 1);", "null(z(:, :, 1));", "qr(x);", "lu(y);"})
    EXPECT_EQ(output(x + code), size) << code;
}

TEST(Interp, UnusualArguments) {
  EXPECT_EQ(output("colon(gcp, NaT);"), "error Eigenkleid:colon:badType");
  EXPECT_EQ(output("m = gobjects(1, 2); diag(m);"), "error Eigenkleid:UndefinedFunction");
  EXPECT_EQ(output("m = gobjects(2, 2); triu(m);"), "error Eigenkleid:UndefinedFunction");
  EXPECT_EQ(output("eigs(sparse([NaN 1; 1 2]), 1);"), "error Eigenkleid:eig:notConverged");
  EXPECT_EQ(output("[u, s] = schur([1 2; 3 Inf]); fprintf('%d ', u, isnan(s));"), "1 0 0 1 1 0 1 1 ");
  EXPECT_EQ(output("g = gcp; e = g([]); fprintf('%d %s ', isequal(e, e), class(e)); x = [e, e];"),
            "1 parallel.ProcessPool error Eigenkleid:class:noArrays");
  EXPECT_EQ(output("v(5) = gcp;"), "error Eigenkleid:class:noArrays");
  EXPECT_EQ(output("v(3) = containers.Map;"), "error Eigenkleid:class:noArrays");
  EXPECT_EQ(output("v(1) = containers.Map; fprintf('%s', class(v));"), "containers.Map");
  EXPECT_EQ(output("sprintf('%*d', Inf, 3);"), "error Eigenkleid:printf:invalidWidth");
  EXPECT_EQ(output("sum(zeros(0, 2^53));"), "error Eigenkleid:array:SizeLimitExceeded");
  EXPECT_EQ(output("prod(zeros(0, 2^53));"), "error Eigenkleid:array:SizeLimitExceeded");
  EXPECT_EQ(output("F(1:0) = containers.Map; F, disp(F), fprintf('%d', numel(F));").back(), '0');
  EXPECT_EQ(output("fprintf('%d', size(gallery('invol', 0)));"), "00");
  EXPECT_EQ(output("eigs(@sin, 2^63);"), "error Eigenkleid:array:SizeLimitExceeded");
  EXPECT_EQ(output("fprintf('%d ', size(spdiags(1, 2, 2^40, 3)));"), "1099511627776 3 ");
  for (const char* code : {"sprand(0, 2^53, 0);", "sprand(2^53, 2^53, 0.5);", "s = sparse(2, 2); s(1, 2^50) = 1;",
                           "s = sparse(2^53, 1); reshape(s, 1, 2^53);"})
    EXPECT_EQ(output(code), "error Eigenkleid:array:SizeLimitExceeded") << code;
  EXPECT_EQ(output("gallery('triw', [2^63 4]);"), "error Eigenkleid:array:SizeLimitExceeded");
  EXPECT_EQ(output("sscanf('1 2', '%d', [2^60 Inf]);"), "error Eigenkleid:array:SizeLimitExceeded");
  EXPECT_EQ(output("inline('x', 1e9);"), "error Eigenkleid:inline:badCount");
  EXPECT_EQ(output("toc([]);"), "error Eigenkleid:toc:badId");
  EXPECT_EQ(output("fprintf('%d', double(native2unicode(NaN)));"), "0");
  EXPECT_EQ(output("parpool(2); spmd, labSend(3, 1e20); end"), "error Eigenkleid:spmd:badIndex");
}

// The subscripts run first; the assignment then changes the variable as they left it.
TEST(Interp, SubscriptsThatChangeTheVariable) {
  EXPECT_EQ(output("global s; s = struct(); s.a = [1 2 3]; s.a(g()) = 5; fprintf('%d ', s.a, numel(fieldnames(s)));\n"
                   "function k = g(), global s; for i = 1:40, s.(sprintf('f%d', i)) = i; end, k = 2; end"),
            "1 5 3 41 ");
  EXPECT_EQ(output("global c; c = {[1 2 3]}; c{1}(h()) = 5; fprintf('%d ', c{1}, numel(c));\n"
                   "function k = h(), global c; for i = 1:400, c{end + 1} = i; end, k = 2; end"),
            "1 5 3 401 ");
  EXPECT_EQ(output("global s; s = struct('a', [1 2 3]); s.a(g()) = 5; fprintf('%d ', s.a);\n"
                   "function k = g(), global s; s.a = [7 8 9 10]; k = 2; end"),
            "7 5 9 10 ");
  EXPECT_EQ(output("global s; s = struct('a', [1 2 3]); s.(g())(2) = 5; fprintf('%d ', s.a, s.b);\n"
                   "function n = g(), global s; s.b = 3; n = 'a'; end"),
            "1 5 3 3 ");
  EXPECT_EQ(output("global s; s = struct('a', {[1 2], [3 4]}); s(2).a(g()) = 5; fprintf('%d ', s(2).a, numel(s));\n"
                   "function k = g(), global s; for i = 1:50, s(end + 1).a = i; end, k = 2; end"),
            "3 5 52 ");
  EXPECT_EQ(output("global s; s = struct('a', [1 2 3]); s.a(g()) = 5;\nfunction k = g(), global s; s = 5; k = 2; end"),
            "error Eigenkleid:dotAssToNonStruct");
  EXPECT_EQ(output("f;\nfunction f, s.a = [1 2 3]; s.a(g()) = 5; fprintf('%d ', s.a, numel(fieldnames(s)));\n"
                   "function k = g(), for i = 1:40, s.(sprintf('f%d', i)) = i; end, k = 2; end\nend"),
            "1 5 3 41 ");
  EXPECT_EQ(output("global s; s = struct('a', [1 2 3]); [s.a(g()), x] = deal(5, 6); fprintf('%d ', s.a, x);\n"
                   "function k = g(), global s; for i = 1:40, s.(sprintf('f%d', i)) = i; end, k = 2; end"),
            "1 5 3 6 ");
}

TEST(Interp, SubscriptsKeepTheirRules) {
  EXPECT_EQ(run("s = struct(); s.a.b{3}(end + 2) = 7; s.a.b{3}"), "double 1x2 0 7");
  EXPECT_EQ(run("s.a = 1:4; s.a(end) = []; s.a(end + 1) = 9; s.a"), "double 1x4 1 2 3 9");
  EXPECT_EQ(run("c = {1:3, {4, 5}}; c{end}{end}(end + 1) = 6; c{2}{2}"), "double 1x2 5 6");
  EXPECT_EQ(run("s(3).x(2) = 1; [numel(s), s(3).x]"), "double 1x3 3 0 1");
  EXPECT_EQ(run("c = cell(1, 2); c{1:2}.a = 3; c"), "error");
  // Each subscript runs one time.
  EXPECT_EQ(output("global n; n = 0; s.a = {1, 2}; s.a{k()}(k()) = 7; fprintf('%d ', n, s.a{1}, s.a{2});\n"
                   "function r = k(), global n; n = n + 1; r = n; end"),
            "2 1 7 2 ");
}

// A range as a subscript is checked at its ends only when its step is an integer.
TEST(Interp, RangesAsSubscripts) {
  EXPECT_EQ(run("x = 10:10:60; x(end:-1:1)"), "double 1x6 60 50 40 30 20 10");
  EXPECT_EQ(run("x = [1 2 3 4 5 6]; x(2:2:7)"), "double 1x3 2 4 6");
  EXPECT_EQ(run("x = 1:6; x(1:3) = x(4:6); x"), "double 1x6 4 5 6 4 5 6");
  EXPECT_EQ(run("x = 1:6; x(4:3)"), "double 1x0");
  EXPECT_EQ(run("x = 1:6; x(5:0.5:5)"), "double 1x1 5");
  for (const std::string s : {"0:5", "3:-1:0", "3:-1:-2", "1:0.5:3", "1.5:1:5.5", "1:0.1:1.2", "0.5:0.5:2", "NaN:3"})
    EXPECT_EQ(output("x = 1:6; x(" + s + ")"), "error Eigenkleid:badsubscript") << s;
  EXPECT_EQ(output("x = 1:6; x(4:9)"), "error Eigenkleid:badsubscript");
  EXPECT_EQ(output("x = 1:6; x(9007199254740990:9007199254740994)"), "error Eigenkleid:badsubscript");
}

// The right side can be the variable itself or a part of it.
TEST(Interp, AssignmentsOfTheVariableToItself) {
  EXPECT_EQ(run("x = [1 2 3]; x(4:6) = x; x"), "double 1x6 1 2 3 1 2 3");
  EXPECT_EQ(run("x = 1:3; x([3 2 1]) = x; x"), "double 1x3 3 2 1");
  EXPECT_EQ(run("x = int8([1 2]); x(3) = 4.6; x"), "int8 1x3 1 2 5");
  EXPECT_EQ(run("x = [1 2]; x(2) = 1i; x"), run("[1 1i]"));
  EXPECT_EQ(run("c = {1, 2}; c{3} = c; numel(c{3})"), "double 1x1 2");
  EXPECT_EQ(run("c = {{7, 8}}; c(1:2) = c{1}; [c{:}]"), "double 1x2 7 8");
}

// Methods that change the variable of the assignment that calls them.
TEST(Interp, MethodsThatChangeTheVariable) {
  const std::string cls =
      "classdef ElSet\n properties, v = 0; end\n methods\n"
      "  function o = set.v(o, x), global s; for i = 1:40, s.(sprintf('f%d', i)) = i; end, o.v = x; end\n"
      " end\nend\n";
  Quiet q;
  q.in.eval(cls);
  q.in.eval("global s; s = struct('o', ElSet()); s.o.v = 5; fprintf('%d ', s.o.v);");
  q.in.eval("s = struct('o', {{ElSet()}}); s.o{1}.v = 6; fprintf('%d ', s.o{1}.v);");
  EXPECT_EQ(q.out, "5 6 ");
}

TEST(Interp, SubscriptsThatReplaceTheObject) {
  Quiet q;
  q.in.eval("classdef ElHold\n properties, v = [1 2 3]; end\nend\n");
  q.in.eval(
      "function k = el_replace(), global s; s = 5; k = 2; end\nfunction k = el_keep(), global s; s.v = 7:9; k = 2; "
      "end");
  EXPECT_THROW(q.in.eval("global s; s = ElHold(); s.v(el_replace()) = 5;"), Eigenkleid::Error);
  q.in.eval("s = ElHold(); s.v(el_keep()) = 5; fprintf('%d ', s.v(2));");
  EXPECT_EQ(q.out, "5 ");
}

TEST(Interp, MethodsThatClearTheVariable) {
  Quiet q;
  q.in.eval(
      "classdef ElClear\n properties, v = 0; end\n methods\n"
      "  function o = set.v(o, x), evalin('base', 'clear t'); o.v = x; end\n end\nend\n");
  q.in.eval("t = struct('o', ElClear()); t.o.v = 5; t = 1; fprintf('%d ', t);");
  EXPECT_EQ(q.out, "1 ");
}

// The product of the sizes is larger than an integer.
TEST(Interp, SizesThatOverflow) {
  for (const char* code : {"y = reshape(zeros(0, 1), 2^32, 2^32); y(1, 1)", "reshape(1:4, 2^32, 2^32 + 1, 1)",
                           "reshape(1:4, 2^62, 2, 2, 2)", "reshape(1:4, 2^32, 2^32, [])", "repmat(5, 2^32, 2^32)",
                           "repmat({}, [2^62 4])(1)", "cell(2^32, 2^32)", "struct('a', cell(2^32, 2^32))",
                           "x = 1:4; x(ones(1, 0), 1)(2^62, 4)"})
    EXPECT_EQ(run(code), "error") << code;
  EXPECT_EQ(run("size(zeros(0, 2^40, 2^40))"), "double 1x3 0 1099511627776 1099511627776");
  EXPECT_EQ(run("size(reshape(zeros(0, 1), 0, 2^40, 2^40))"), "double 1x3 0 1099511627776 1099511627776");
  EXPECT_EQ(run("size(reshape(zeros(2^40, 0), 2^40, 2^40, 0))"), "double 1x3 1099511627776 1099511627776 0");
}

TEST(Interp, DeepNesting) {
  Quiet q;
  q.in.eval("c = {}; s = struct(); h = @() 0; for k = 1:200000, c = {c}; s = struct('s', s); g = h; h = @() g; end");
  q.in.eval("d = c; e = {c, s, h}; clear c s h g; d = 1; clear e");
  q.in.eval("classdef ElNode < handle\n properties, next = []; end\nend\n");
  q.in.eval("a = []; for k = 1:20000, b = ElNode(); b.next = a; a = b; end; clear a b");
  // Functions that visit all levels give an error.
  q.in.eval("c = {}; for k = 1:200000, c = {c}; end; d = {}; for k = 1:200000, d = {d}; end");
  const auto fails = [&](const std::string& code) {
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return std::string();
  };
  EXPECT_EQ(fails("isequal(c, d)"), "Eigenkleid:nesting");
  EXPECT_EQ(fails("s = struct('a', {c}); t = struct('a', {d}); isequal(s, t)"), "Eigenkleid:nesting");
  EXPECT_EQ(fails("disp(c); display(c); c"), "");
  const std::string file =
      (std::filesystem::temp_directory_path() / ("el_deep_" + std::to_string(std::random_device{}()))).string();
  EXPECT_EQ(fails("save('" + file + ".mat', 'c')"), "Eigenkleid:save:notSupported");
  std::filesystem::remove(file + ".mat");
}

// The task has a try of its own, which must not touch the error of the caller.
TEST(Interp, CleanupKeepsTheError) {
  EXPECT_EQ(output("lasterr(''); try, f(); catch err, end\n"
                   "disp(err.message); disp(err.stack(1).name); disp(lasterr);\n"
                   "function g(), try, error('in:ner', 'inner'); catch, end, end\n"
                   "function f(), c = onCleanup(@g); error('my:id', 'outer'); end"),
            "outer\nf\nouter\n");
  EXPECT_EQ(output("try, f(); catch, end\ndisp(lasterr);\nfunction g(), try, error('inner'); catch, end, end\n"
                   "function f(), c = onCleanup(@g); error('outer'); end"),
            "outer\n");
  EXPECT_EQ(output("try, error('a:b', 'before'); catch, end\nc = onCleanup(@g); clear c\ndisp(lasterr);\n"
                   "function g(), try, error('inner'); catch, end, end"),
            "before\n");
}

// An anonymous function in a variable holds the workspace that holds it.
TEST(Interp, CleanupWithNestedFunctions) {
  const std::string nested = "\n function n(), fprintf('n%d ', v); end\nend";
  EXPECT_EQ(output("f; disp('after');\nfunction f(), v = 1; c = onCleanup(@() disp('ran')); h = @(x) x + 1;" + nested),
            "ran\nafter\n");
  EXPECT_EQ(
      output("f; disp('after');\nfunction f(), v = 3; c = onCleanup(@n); h = {struct('a', @(x) x + 1)};" + nested),
      "n3 after\n");
  EXPECT_EQ(output("try, f; catch e, disp(e.message); end\n"
                   "function f(), v = 1; c = onCleanup(@() disp('ran')); h = @(x) x + 1; error('bad');" +
                   nested),
            "ran\nbad\n");
  // The workspace stays while another variable has a handle to it.
  EXPECT_EQ(output("q = f; disp('after'); q();\n"
                   "function r = f(), v = 4; c = onCleanup(@() disp('ran')); r = @n;" +
                   nested),
            "after\nn4 ");
}

TEST(Interp, LongLoopsWithoutStorage) {
  EXPECT_EQ(run("for k = 1:1e9, break; end; k"), "double 1x1 1");
  EXPECT_EQ(run("for k = -5:-1:-1e12, if k < -6, break; end, end; k"), "double 1x1 -7");
  EXPECT_THROW(run_or_throw("for k = 1:1e300, break; end"), Eigenkleid::Error);
}

TEST(Interp, ErrorsOfTheStandardLibrary) {
  Quiet q;
  q.in.addFunction("el_bad", [](Interp&, Interp::Values&, int) -> Interp::Values {
    return {Array::scalar(double(std::vector<int>().at(0)))};
  });
  q.in.eval("try, el_bad(); r = 0; catch e, r = ~isempty(e.message); end");
  EXPECT_EQ(interp::repr(q.in.var("r")), "logical 1x1 1");
}

// A callback of a data queue cannot take the pool away from the code that waits for it.
TEST(Interp, PoolIsNotDeletedInUse) {
  const std::string start = "parpool(2); q = parallel.pool.DataQueue; afterEach(q, @(x) delete(gcp));\n";
  EXPECT_EQ(output(start + "parfor k = 1:20, send(q, k); pause(0.001); end"), "error Eigenkleid:parpool:inUse");
  EXPECT_EQ(output(start + "f = parfeval(@el_later, 0, q); g = parfeval(@() pause(60), 0); wait(g);\n"
                           "function el_later(q), pause(0.3); send(q, 1); end"),
            "error Eigenkleid:parpool:inUse");
  EXPECT_EQ(output(start + "send(q, 1); disp(isempty(gcp('nocreate')));"), "   1\n");
}

// The error that ended an spmd block is the one that the client gets, not one that followed from it. On one processor a
// worker often begins only after the block ended, which lost the error in 2 of 100 runs.
TEST(Interp, SpmdFirstError) {
#ifdef __linux__
  struct OneProcessor {
    cpu_set_t all;
    OneProcessor() {
      CPU_ZERO(&all);
      sched_getaffinity(0, sizeof(all), &all);
      cpu_set_t one;
      CPU_ZERO(&one);
      for (int k = 0; k < CPU_SETSIZE && !CPU_COUNT(&one); ++k)
        if (CPU_ISSET(k, &all)) CPU_SET(k, &one);
      sched_setaffinity(0, sizeof(one), &one);
    }
    ~OneProcessor() { sched_setaffinity(0, sizeof(all), &all); }
  } processor;
#endif
  EXPECT_EQ(
      output("parpool(4); n = 0;\n"
             "for k = 1:1000\n"
             "  try, spmd, if spmdIndex == 2, error('c:d', 'x'); end, spmdBarrier; end\n"
             "  catch e, n = n + (strcmp(e.identifier, 'c:d') && strcmp(e.message, 'Error on worker 2: x')); end\n"
             "end\n"
             "fprintf('%d', n);"),
      "1000");
}

// A worker that waits for others which do not come gets an error, and an interrupt ends the wait.
TEST(Interp, SpmdWaitEnds) {
  EXPECT_EQ(output("parpool(2);\nspmd, if spmdIndex == 1, spmdBarrier; end, end"), "error Eigenkleid:spmd:aborted");
  EXPECT_EQ(output("parpool(2);\nspmd, if spmdIndex == 1, x = spmdReceive(2); end, end"),
            "error Eigenkleid:spmd:aborted");
  EXPECT_EQ(output("parpool(3);\nspmd, if spmdIndex == 1, spmdSend(7, 2); elseif spmdIndex == 2, pause(0.1);\n"
                   "x = spmdReceive(1); end, end\nfprintf('%d ', x{2});"),
            "7 ");
  Quiet q;
  q.in.eval("parpool(2);");
  std::thread stop([&] {
    while (!q.in.requestInterrupt()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  });
  EXPECT_THROW(q.in.eval("spmd, if spmdIndex == 1, spmdBarrier; else, pause(30); end, end"), Eigenkleid::Error);
  stop.join();
}

// An interrupt that a host repeats does not stop cleanup tasks and delete methods, and stops the program after them.
TEST(Interp, InterruptWaitsForCleanups) {
  const std::string task =
      "function el_task(), global n; t = tic; while toc(t) < 0.2, end; pause(0.05); n = n + 1; end\n";
  const auto interrupted = [&](const std::string& code) {
    Quiet q;
    std::atomic<bool> stop{false}, started{false};
    q.in.addFunction("el_start", [&](Interp&, Interp::Values&, int) -> Interp::Values {
      started = true;
      return {};
    });
    q.in.eval("global n; n = 0;");
    std::thread user([&] {
      for (; !stop; std::this_thread::sleep_for(std::chrono::milliseconds(5)))
        if (started) q.in.requestInterrupt();
    });
    std::string id;
    try {
      q.in.eval(code + "\n" + task);
    } catch (const Eigenkleid::Error& e) {
      id = e.identifier();
    }
    stop = true;
    user.join();
    return id + " " + std::to_string(int(q.in.eval("n").scalarDouble())) + q.err;
  };
  EXPECT_EQ(interrupted("f(); n = 9;\nfunction f(), c = onCleanup(@el_task); d = onCleanup(@el_task); el_start(); "
                        "while true, end, end"),
            "Eigenkleid:interrupted 2");
  EXPECT_EQ(interrupted("f(); n = 9;\nfunction f(), o = ElSlow(); el_start(); while true, end, end\nclassdef ElSlow < "
                        "handle, methods, function delete(o), el_task(); end, end, end"),
            "Eigenkleid:interrupted 1");
  // A request during a task stops the program at the next statement, and try does not catch it.
  EXPECT_EQ(interrupted("c = onCleanup(@() cellfun(@(f) f(), {@el_start, @el_task})); clear c; n = 9;"),
            "Eigenkleid:interrupted 1");
  EXPECT_EQ(interrupted("c = onCleanup(@el_both); clear c; while true, end\n"
                        "function el_both(), el_start(); el_task(); try, el_task(); catch, end, end"),
            "Eigenkleid:interrupted 2");
}

// A second request of the user stops a cleanup task that does not end, but not the next one.
TEST(Interp, InterruptCleanups) {
  Quiet q;
  EXPECT_FALSE(q.in.interruptCleanups());
  std::atomic<bool> loops{false};
  q.in.addFunction("el_loops", [&](Interp&, Interp::Values&, int) -> Interp::Values {
    loops = true;
    return {};
  });
  bool first = false, again = true;
  std::thread user([&] {
    while (!loops) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    first = q.in.requestInterrupt();
    again = q.in.requestInterrupt();
    q.in.interruptCleanups();
  });
  std::string id;
  try {
    q.in.eval(
        "global n; n = 0; f(); n = 9;\nfunction f(), a = onCleanup(@el_end); b = onCleanup(@el_end); end\n"
        "function el_end(), global n; n = n + 1; if n == 1, el_loops(); while true, end, end, end");
  } catch (const Eigenkleid::Error& e) {
    id = e.identifier();
  }
  user.join();
  EXPECT_TRUE(first);
  EXPECT_FALSE(again);
  EXPECT_EQ(id, "Eigenkleid:interrupted");
  EXPECT_EQ(q.err, "Warning: The onCleanup task was interrupted\n");
  EXPECT_EQ(interp::repr(q.in.eval("n")), "double 1x1 2");
  EXPECT_EQ(interp::repr(q.in.eval("x = 0; for k = 1:10, x = x + 1; end, x")), "double 1x1 10");
}

// A host function that is replaced after the pool started.
TEST(Interp, ReplacedHostFunctionOnWorkers) {
  Quiet q;
  const auto add = [&](double x) {
    q.in.addFunction("el_host", [x](Interp&, Interp::Values&, int) -> Interp::Values { return {Array::scalar(x)}; });
  };
  add(1);
  q.in.eval("parpool(1); a = fetchOutputs(parfeval(@() el_host(), 1));");
  add(2);
  q.in.eval("b = fetchOutputs(parfeval(@() el_host(), 1));");
  EXPECT_EQ(interp::repr(q.in.eval("[a b]")), "double 1x2 1 2");
}

struct OtherPrefix {
  std::string old = Eigenkleid::errorPrefix();
  OtherPrefix() { Eigenkleid::setErrorPrefix("Other"); }
  ~OtherPrefix() { Eigenkleid::setErrorPrefix(old); }
};

// Control errors are found also with another prefix of the error names.
TEST(Interp, InterruptWithAnotherPrefix) {
  OtherPrefix prefix;
  Interp in;
  bool failed = false;
  EXPECT_THROW(in.runCallback([] { throw Eigenkleid::Error("x", Eigenkleid::SourceLoc(), "Eigenkleid:interrupted"); },
                              [&](const std::string&) { failed = true; }),
               Eigenkleid::Error);
  EXPECT_FALSE(failed);
}

// The library finds its own errors then too.
TEST(Interp, LibraryWithAnotherPrefix) {
  OtherPrefix prefix;
  Classes c;
  expectTrue(
      c,
      {
          "f = @(x) deal(sum((x - [1; 2]).^2), 2*(x - [1; 2])); o = optimoptions('fmincon', 'Display', 'off', "
          "'SpecifyObjectiveGradient', true); norm(fmincon(f, [0; 0], [1 1], 2, [], [], [], [], [], o) - [0.5; 1.5]) "
          "< 1e-5",
          "isempty(boundary([1 2 3]', [1 2 3]'))",
          "n = [tempname '.mat']; h = fopen(n, 'w'); fwrite(h, [blanks(124) 0 1 'IM']); fwrite(h, [15 20], 'int32'); "
          "fwrite(h, 255 * ones(1, 20)); fclose(h); try, load(n); r = ''; catch e, r = e.identifier; end, delete(n); "
          "strcmp(r, 'Other:load:corruptFile')",
      });
}

// Names that were called before get a new meaning: the interpreter keeps what a name stands for only until then.
struct Lookup : ::testing::Test {
  std::filesystem::path dir =
      std::filesystem::temp_directory_path() / ("el_lookup_" + std::to_string(std::random_device{}()));
  Quiet q;
  void SetUp() override {
    for (const char* f : {"a/private", "b", "c"}) std::filesystem::create_directories(dir / f);
    file("a/caller.m", "function r = caller(), r = [callee(), numel(1:3)]; end\n");
    file("b/callee.m", "function r = callee(), r = 1; end\n");
    file("c/callee.m", "function r = callee(), r = 2; end\n");
    q.in.addPath((dir / "b").string());
    q.in.addPath((dir / "a").string());
  }
  void TearDown() override { std::filesystem::remove_all(dir); }
  void file(const std::string& name, const std::string& text) const {
    std::filesystem::create_directories((dir / name).parent_path());
    std::ofstream(dir / name) << text;
  }
  std::string value(const std::string& code) {
    try {
      return interp::repr(q.in.eval(code));
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  }
};

TEST_F(Lookup, ChangesOfThePath) {
  EXPECT_EQ(value("caller()"), "double 1x2 1 3");
  q.in.addPath((dir / "c").string(), true);
  EXPECT_EQ(value("caller()"), "double 1x2 2 3");
  q.in.removePath((dir / "c").string());
  EXPECT_EQ(value("caller()"), "double 1x2 1 3");
  file("a/private/callee.m", "function r = callee(), r = 30; end\n");
  q.in.rehash();
  EXPECT_EQ(value("caller()"), "double 1x2 30 3");
  std::filesystem::remove(dir / "a/private/callee.m");
  q.in.rehash();
  EXPECT_EQ(value("caller()"), "double 1x2 1 3");
  file("b/callee.m", "function r = callee(), r = 100 + 1; end\n");
  q.in.rehash();
  EXPECT_EQ(value("caller()"), "double 1x2 101 3");
}

// A private file that appears during the program is found without rehash when no other function has the name.
TEST_F(Lookup, NewPrivateFile) {
  file("a/late.m", "function r = late(), r = helper(); end\n");
  q.in.rehash();
  EXPECT_EQ(value("late()"), "error Eigenkleid:UndefinedFunction");
  file("a/private/helper.m", "function r = helper(), r = 7 + deeper(); end\n");
  file("a/private/deeper.m", "function r = deeper(), r = 1; end\n");
  EXPECT_EQ(value("late()"), "double 1x1 8");
  EXPECT_EQ(value("helper()"), "error Eigenkleid:UndefinedFunction");
}

// A name with a folder in it is no private function, also when the file is there: this search did not end before.
TEST_F(Lookup, NamesWithFolders) {
  file("a/private/known.m", "function r = known(), r = 1; end\n");
  file("a/ask.m", "function r = ask(name), r = exist(name); end\n");
  file("a/other.m", "function r = other(), r = 1; end\n");
  q.in.rehash();
  EXPECT_EQ(value("ask('" + (dir / "a" / "other").string() + "')"), "double 1x1 0");
  EXPECT_EQ(value("ask('../other')"), "double 1x1 0");
}

// Class folders for builtin classes, and for classes of the program with the same names of methods. The search for a
// method ends early for a name that no builtin class has, so it must see folders that come later.
TEST_F(Lookup, MethodsOfBuiltinClasses) {
  file("m/@Own/Own.m", "function o = Own(), o = class(struct('v', 1), 'Own'); end\n");
  file("m/@Own/numel.m", "function r = numel(varargin), r = 77; end\n");
  file("m/@Own/plus.m", "function r = plus(a, b), r = 'own'; end\n");
  q.in.addPath((dir / "m").string());
  EXPECT_EQ(value("numel(Own())"), "double 1x1 77");
  EXPECT_EQ(value("numel({1, 2})"), "double 1x1 2");
  EXPECT_EQ(value("strcmp(Own() + 1, 'own')"), "logical 1x1 1");
  EXPECT_EQ(value("try, y = {1} + 1; catch, y = 0; end, y"), "double 1x1 0");
  // A method for a builtin class in a new folder of the path, and then in a new file of a known folder.
  file("n/@cell/numel.m", "function r = numel(varargin), r = 88; end\n");
  file("n/@cell/plus.m", "function r = plus(a, b), r = 'cell'; end\n");
  q.in.addPath((dir / "n").string());
  EXPECT_EQ(value("numel({1, 2})"), "double 1x1 88");
  EXPECT_EQ(value("strcmp({1} + 1, 'cell')"), "logical 1x1 1");
  EXPECT_EQ(value("strcmp(1 + {1}, 'cell')"), "logical 1x1 1");
  EXPECT_EQ(value("numel([1 2 3])"), "double 1x1 3");
  EXPECT_EQ(value("numel(struct('a', 1))"), "double 1x1 1");
  EXPECT_EQ(value("numel(Own())"), "double 1x1 77");
  file("n/@double/numel.m", "function r = numel(varargin), r = 99; end\n");
  file("n/@function_handle/numel.m", "function r = numel(varargin), r = 66; end\n");
  file("n/@struct/ndims.m", "function r = ndims(varargin), r = 55; end\n");
  q.in.rehash();
  EXPECT_EQ(value("numel([1 2 3])"), "double 1x1 99");
  EXPECT_EQ(value("numel(single([1 2 3]))"), "double 1x1 3");
  EXPECT_EQ(value("numel(@sin)"), "double 1x1 66");
  EXPECT_EQ(value("ndims(struct('a', 1))"), "double 1x1 55");
  EXPECT_EQ(value("ndims({1})"), "double 1x1 2");
  q.in.eval("rmpath('" + (dir / "n").string() + "');");
  EXPECT_EQ(value("numel({1, 2})"), "double 1x1 2");
  EXPECT_EQ(value("numel([1 2 3])"), "double 1x1 3");
}

TEST_F(Lookup, ChangesOfFunctions) {
  EXPECT_EQ(value("caller()"), "double 1x2 1 3");
  // Functions that code or the host program defines, and that it takes away.
  q.in.eval("x = 1;\nfunction r = mine(), r = 5; end");
  EXPECT_EQ(value("mine()"), "double 1x1 5");
  q.in.eval("x = 1;\nfunction r = mine(), r = 6; end");
  EXPECT_EQ(value("mine()"), "double 1x1 6");
  const auto constant = [](double v) {
    return [v](Interp&, std::vector<Array>&, int) { return std::vector<Array>{Array::scalar(v)}; };
  };
  q.in.addFunction("hosted", constant(1));
  EXPECT_EQ(value("hosted()"), "double 1x1 1");
  q.in.addFunction("hosted", constant(2));
  EXPECT_EQ(value("hosted()"), "double 1x1 2");
  q.in.removeFunction("hosted");
  EXPECT_EQ(value("hosted()"), "error Eigenkleid:UndefinedFunction");
  q.in.addFunction("numel", constant(9));
  EXPECT_EQ(value("caller()"), "double 1x2 1 9");
  // A file with the name of a builtin function hides it for programs, but not for the library.
  file("c/size.m", "function r = size(varargin), r = -1; end\n");
  EXPECT_EQ(value("size(1:4)"), "double 1x2 1 4");
  q.in.addPath((dir / "c").string());
  EXPECT_EQ(value("size(1:4)"), "double 1x1 -1");
  EXPECT_EQ(value("isequal(flip([1 2 3]), [3 2 1])"), "logical 1x1 1");
  EXPECT_EQ(value("builtin('size', 1:4)"), "double 1x2 1 4");
}

// The same name in functions that see different local functions, and in nested functions and handles.
TEST_F(Lookup, NamesOfEachFunction) {
  file("a/one.m", "function r = one(), r = local(); end\nfunction r = local(), r = 1; end\n");
  file("a/two.m", "function r = two(), r = local(); end\nfunction r = local(), r = 2; end\n");
  file("a/outer.m", "function r = outer(), x = 3; inner(); r = x; function inner(), x = x + callee(); end, end\n");
  q.in.rehash();
  EXPECT_EQ(value("[one(), two(), one(), two(), outer(), outer()]"), "double 1x6 1 2 1 2 4 4");
  EXPECT_EQ(value("local()"), "error Eigenkleid:UndefinedFunction");
  EXPECT_EQ(value("f = @() callee(); r = f(); clear f; clear functions; r + callee()"), "double 1x1 2");
  // A function that defines another one with eval, in a loop.
  EXPECT_EQ(value("s = 0; for k = 1:3, eval(sprintf('z = 0;\\nfunction r = made(), r = %d; end', k)); s = 10 * s + "
                  "made(); end, s"),
            "double 1x1 123");
}

// Builtin functions with long loops check for an interrupt in their middle. stop(x) requests one while the arguments
// are evaluated, so that a function that does not check would give its result to taken.
TEST(Interp, InterruptEndsLongBuiltins) {
  Quiet q;
  bool taken = false;
  q.in.addFunction("stop", [](Eigenkleid::Interpreter<>& in, std::vector<Array>& a, int) {
    in.requestInterrupt();
    return a;
  });
  q.in.addFunction("taken", [&](Eigenkleid::Interpreter<>&, std::vector<Array>& a, int) {
    taken = true;
    return a;
  });
  q.in.eval("x = mod((1:3e5)' * 0.61803398875, 1); A = reshape(x(1:9e4), 300, 300); S = A' * A + 99 * eye(300);");
  for (const char* call : {"sort(stop(x))",
                           "unique(stop(x))",
                           "ismember(stop(x), x)",
                           "stop(x) + x",
                           "stop(x) + 1",
                           "stop(x) + [1 2]",
                           "sin(stop(x))",
                           "abs(stop(x) + 0)",
                           "erfinv(stop(x))",
                           "besselj(0, stop(x))",
                           "sum(stop(x))",
                           "cumsum(stop(x))",
                           "cumsum(stop(A), 2)",
                           "median(stop(x))",
                           "rand(stop(1000), 1000)",
                           "fft(stop(A))",
                           "conv2(stop(A), ones(3))",
                           "kron(stop(A(1:20, 1:20)), ones(9))",
                           "primes(stop(1e6))",
                           "isprime(stop(1:1e5))",
                           "histc(stop(x), 0:0.1:1)",
                           "sparse(stop(ceil(x * 9)), 1, x)",
                           "chol(sparse(stop(S)))",
                           "lu(sparse(stop(S)))",
                           "stop(A) ^ 50",
                           "sprintf('%g ', stop(x))",
                           "strrep(stop('abcabc'), 'b', 'd')",
                           "jsondecode(stop('[1, 2, 3]'))",
                           "sscanf(stop('1 2 3'), '%f')",
                           "containers.Map(stop({'a', 'b'}), {1, 2})",
                           "convhulln(stop(reshape(x(1:400), 100, 4)))",
                           "interp1(1:9, 1:9, stop(x) + 1)"}) {
    try {
      q.in.eval("y = taken(" + std::string(call) + ");");
      ADD_FAILURE() << call << " was not interrupted";
    } catch (const Eigenkleid::Error& e) {
      EXPECT_EQ(e.identifier(), "Eigenkleid:interrupted") << call << ": " << e.what();
    }
    EXPECT_FALSE(taken) << call;
    taken = false;
  }
  EXPECT_EQ(interp::repr(q.in.eval("sum(sort(x)) > 1")), "logical 1x1 1");  // the next program runs
}

// sortPolled sorts blocks and merges them; equal elements keep their order.
TEST(SortPolled, IsStable) {
  std::mt19937 g(5);
  for (const size_t n : {size_t(0), size_t(1), size_t(131072), size_t(131073), size_t(400000), size_t(700001)})
    for (const unsigned values : {3u, 1000u, 4000000000u}) {
      std::vector<std::pair<unsigned, size_t>> v(n);
      for (size_t k = 0; k < n; ++k) v[k] = {unsigned(g()) % values, k};
      auto expected = v;
      const auto less = [](const auto& a, const auto& b) { return a.first < b.first; };
      std::stable_sort(expected.begin(), expected.end(), less);
      Eigenkleid::internal::sortPolled(v, less);
      EXPECT_EQ(v, expected) << n << " elements, " << values << " values";
    }
}

// The names of many fields have an index; copies share the names until one changes.
TEST(Interp, StructuresWithManyFields) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  for (const std::string n : {"1", "11", "12", "13", "14", "200"}) {
    yes("s = struct(); n = " + n +
        "; for k = 1:n, s.(sprintf('f%d', k)) = k; end, c = struct2cell(s); "
        "isequal([c{:}], 1:n) && numel(fieldnames(s)) == n && s.(sprintf('f%d', n)) == n && ~isfield(s, 'g')");
    yes("t = s; t.g = 7; s.h = 8; ~isfield(s, 'g') && ~isfield(t, 'h') && t.g == 7 && s.h == 8 && t.f1 == 1");
    yes("t = rmfield(t, 'f1'); ~isfield(t, 'f1') && s.f1 == 1 && t.g == 7 && numel(fieldnames(t)) == n");
    yes("t.f1 = 9; f = fieldnames(t); strcmp(f{end}, 'f1') && t.f1 == 9");
    yes("u = orderfields(s); isequal(u, s) && u.h == 8 && issorted(fieldnames(u))");
    yes("a = s; a(3).h = 5; a(2).z = 1; numel(a) == 3 && a(1).h == 8 && a(3).h == 5 && isempty(a(3).z) && a(2).z == 1");
  }
  EXPECT_EQ(interp::repr(q.in.eval("s.g = 2; try, y = s.nothing; catch, y = -1; end, y")), "double 1x1 -1");
}

TEST(FieldNames, NamesOfTheSameList) {
  for (const size_t n : {size_t(1), size_t(11), size_t(12), size_t(13), size_t(40)}) {
    Eigenkleid::FieldNames f;
    for (size_t k = 0; k < n; ++k) f.push_back("a long name of a field, without a short form " + std::to_string(k));
    const Eigenkleid::FieldNames shared = f;
    for (int k = 0; k < 40; ++k) f.push_back(f[0]);  // the first position of a name counts
    EXPECT_EQ(f.find(f[0]), 0);
    EXPECT_EQ(f.size(), n + 40);
    EXPECT_EQ(shared.size(), n);
    f.erase(0);
    EXPECT_EQ(f.find(shared[0]), int(n) - 1);
    EXPECT_EQ(shared.find(shared[n - 1]), int(n) - 1);
    EXPECT_NE(f, shared);
  }
}

// A structure array grows in place, but not in the other arrays that share its data.
TEST(Interp, StructArraysGrow) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("clear s; s(3).a = 1; isequal(size(s), [1 3]) && isempty(s(1).a) && isa(s(2).a, 'double')");
  yes("t = s; s(5).a = 2; s(4).b = 'x'; isequal(size(t), [1 3]) && isequal(fieldnames(t), {'a'}) && numel(s) == 5 && "
      "s(3).a == 1 && isempty(s(5).b)");
  yes("s(7, 1).a = 3; isequal(size(s), [7 5]) && s(1, 3).a == 1 && s(1, 5).a == 2 && s(7, 1).a == 3 && s(1, 4).b == "
      "'x'");
  yes("s(2, 3, 2).a = 4; isequal(size(s), [7 5 2]) && s(1, 3, 1).a == 1 && s(2, 3, 2).a == 4");
  yes("u = struct('a', {}); u(end + 1).a = u; u(end + 1).a = u; numel(u) == 2 && isempty(u(1).a) && numel(u(2).a) == "
      "1");
  yes("v = struct('a', {1; 2}); v(3) = v(1); v(end + 1) = v(end - 2); isequal([v.a], [1 2 1 1]) && "
      "isequal(size(v), [4 1])");
  yes("w = struct(); w(4) = struct(); isequal(size(w), [1 4]) && isempty(fieldnames(w))");
  yes("c.d.e = struct('a', {}); x = c; for k = 1:9, c.d.e(k).a = k; end, isempty(x.d.e) && isequal([c.d.e.a], 1:9)");
}

// Expressions with only real scalars have a short way. With each variable in a call of a function, the same expression
// goes the general way; the class, all bits and the errors must be the same.
class RandomExpression {
 public:
  explicit RandomExpression(unsigned seed) : m_random(seed) {}
  // The expression, and the same one with q(a) in place of a.
  std::pair<std::string, std::string> next() {
    m_left = 1 + pick(14);
    return any(pick(5));
  }

 private:
  using Both = std::pair<std::string, std::string>;
  int pick(int n) { return int(m_random() % unsigned(n)); }
  Both leaf() {
    static const char* const numbers[] = {"0", "1", "2", "3", "0.1", "1e300", "1e-300", "7.25", "4"};
    static const char* const names[] = {"a", "b", "c", "k", "n", "z", "t", "r", "i8", "sg", "cx"};
    if (pick(2)) return {numbers[pick(9)], numbers[pick(9)]};
    const std::string s = names[pick(24) < 21 ? pick(6) : 6 + pick(5)];
    return {s, "q(" + s + ")"};
  }
  Both any(int depth) {
    if (depth == 0 || --m_left < 0) {
      const Both l = leaf();
      return l.first[0] < 'a' ? Both{l.first, l.first} : l;
    }
    switch (pick(8)) {
      case 0: {
        const char* const ops[] = {"-", "~", "+"};
        const std::string op = ops[pick(3)];
        const Both x = any(depth - 1);
        return {op + "(" + x.first + ")", op + "(" + x.second + ")"};
      }
      case 1:
      case 2: {  // an element, at times outside of the array
        static const char* const arrays[] = {"v", "M", "T3", "R", "E"};
        const std::string name = arrays[pick(5)];
        const int count = 1 + pick(3);
        Both x{name + "(", name + "("};
        for (int k = 0; k < count; ++k) {
          Both s = pick(3) ? Both{std::to_string(1 + pick(3)), std::to_string(1 + pick(3))} : any(depth - 1);
          if (s.first[0] >= '1' && s.first[0] <= '9' && s.first.size() == 1) s.second = s.first;
          if (pick(5) == 0) s = {"end", "q(end)"};
          if (pick(9) == 0) s = {"end - 1", "q(end) - 1"};
          x.first += (k ? ", " : "") + s.first;
          x.second += (k ? ", " : "") + (s.first == s.second ? "q(" + s.second + ")" : s.second);
        }
        return {x.first + ")", x.second + ")"};
      }
      default: {
        static const char* const ops[] = {"+", "-", "*", "/", ".*", "./", "==", "~=", "<", "<=", ">", ">=", "^", "&"};
        const std::string op = std::string(" ") + ops[pick(pick(3) ? 6 : 14)] + " ";
        const Both x = any(depth - 1), y = any(depth - 1);
        return {"(" + x.first + op + y.first + ")", "(" + x.second + op + y.second + ")"};
      }
    }
  }
  std::mt19937 m_random;
  int m_left = 0;
};

TEST(ScalarExpressions, SameAsTheGeneralWay) {
  Quiet q;
  q.in.eval(
      "q = @(x) x; a = 1.5; b = -2; c = 0.1; k = 2; n = NaN; z = -0; t = true; r = single(0.3); i8 = int8(100); "
      "sg = Inf; cx = 1 + 2i; v = [3 1 NaN -0]; M = [1 2 3; 4 5 6] / 7; T3 = reshape(1:12, 2, 3, 2); R = 1:40; E = "
      "[];");
  const auto result = [&](const std::string& code) {
    try {
      const Array x = q.in.eval(code);
      if (!Eigenkleid::isArithmeticClass(x.classId()) || x.isComplex()) return interp::repr(x);
      std::string s = x.className() + " " + interp::dimText(x.dims());
      for (Eigen::Index j = 0; j < x.numel(); ++j) {
        const double d = x.elementAs<double>(j);
        uint64_t bits = 0;
        std::memcpy(&bits, &d, sizeof d);
        s += std::isnan(d) ? " NaN" : " " + std::to_string(bits);
      }
      return s;
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier() + " " + e.message();
    }
  };
  RandomExpression random(20261227);
  int errors = 0;
  for (int j = 0; j < 6000; ++j) {
    const auto e = random.next();
    const std::string x = result(e.first), y = result(e.second);
    errors += x.compare(0, 5, "error") == 0;
    ASSERT_EQ(x, y) << e.first << "\n" << e.second;
    // The same for a condition.
    ASSERT_EQ(result("w = 0; if " + e.first + ", w = 1; end, w"), result("w = 0; if " + e.second + ", w = 1; end, w"))
        << e.first;
  }
  EXPECT_GT(errors, 300);
  EXPECT_LT(errors, 5000);
}

// A long expression with an array at its end is not evaluated again for each of its parts.
TEST(ScalarExpressions, LongWithAnArray) {
  Quiet q;
  std::string code = "1";
  for (int j = 0; j < 20000; ++j) code += " + a";
  q.in.eval("a = 1; v = [1 2];");
  EXPECT_EQ(interp::repr(q.in.eval(code + " + v")), "double 1x2 20002 20003");
  EXPECT_EQ(interp::repr(q.in.eval(code)), "double 1x1 20001");
}

}  // namespace
