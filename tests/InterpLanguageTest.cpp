// Interpreter<Config>: the language, errors, display and the interface of the host program, where the corpus cannot
// check them.
// SPDX-License-Identifier: MPL-2.0
#include <random>

#include "InterpTest.h"

namespace {

TEST(Interp, MatlabOnlyBehavior) {
  // Linear deletion from a matrix gives a row vector.
  EXPECT_EQ(run("a = magic(3); a([1 2]) = []; size(a)"), "double 1x2 1 7");
  EXPECT_EQ(run("magic(2)"), "double 2x2 1 4 3 2");  // Octave gives [4 3; 1 2]
  // %d with a non-integer value switches to %e.
  EXPECT_EQ(run("sprintf('%d', 1.5)"), "char 1x12 49 46 53 48 48 48 48 48 101 43 48 48");
  EXPECT_EQ(run("x = \"ab\"; class(x)"), "char 1x6 115 116 114 105 110 103");
  EXPECT_EQ(run("x = \"ab\" + \"cd\"; strlength(x)"), "double 1x1 4");
  EXPECT_EQ(run("x = [\"a\", \"bc\"]; size(x)"), "double 1x2 1 2");
  EXPECT_EQ(run("x = \"abc\" == \"abc\"; x"), "logical 1x1 1");
  EXPECT_EQ(run("x = string(5); x == \"5\""), "logical 1x1 1");
  EXPECT_EQ(run("sum(int8([100 100]), 'native')"), "int8 1x1 127");
}

TEST(Interp, UserFunctions) {
  Quiet q;
  q.in.eval(
      "r = f(3); [a, b] = g(2); n = h(1, 2, 3); v = vo(3); [p, q2] = vo(2);\n"
      "function y = f(x)\n  y = x * 2;\nend\n"
      "function [s, t] = g(x)\n  s = x + 1;\n  t = x + 2;\nend\n"
      "function n = h(varargin)\n  n = nargin + numel(varargin);\nend\n"
      "function varargout = vo(k)\n  for i = 1:max(nargout, 1), varargout{i} = k * i; end\nend\n");
  EXPECT_EQ(q.in.var("r").scalarDouble(), 6);
  EXPECT_EQ(q.in.var("a").scalarDouble(), 3);
  EXPECT_EQ(q.in.var("b").scalarDouble(), 4);
  EXPECT_EQ(q.in.var("n").scalarDouble(), 6);
  EXPECT_EQ(q.in.var("v").scalarDouble(), 3);
  EXPECT_EQ(q.in.var("q2").scalarDouble(), 4);
}

TEST(Interp, RecursionAndScopes) {
  Quiet q;
  q.in.eval(
      "x = fact(10); c1 = counter(); c2 = counter(); global G; G = 5; gv = readG();\n"
      "function r = fact(n)\n  if n <= 1, r = 1; else, r = n * fact(n - 1); end\nend\n"
      "function c = counter()\n  persistent k;\n  if isempty(k), k = 0; end\n  k = k + 1;\n  c = k;\nend\n"
      "function v = readG()\n  global G;\n  v = G * 2;\nend\n");
  EXPECT_EQ(q.in.var("x").scalarDouble(), 3628800);
  EXPECT_EQ(q.in.var("c2").scalarDouble(), 2);
  EXPECT_EQ(q.in.var("gv").scalarDouble(), 10);
  EXPECT_THROW(q.in.eval("y = deep(1);\nfunction r = deep(n)\n  r = deep(n + 1);\nend\n"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("y = noout();\nfunction r = noout()\nend\n"), Eigenkleid::Error);
}

TEST(Interp, CommaSeparatedLists) {
  EXPECT_EQ(run("c = {1, 2, 3}; [a, b] = c{2:3}; b"), "double 1x1 3");
  EXPECT_EQ(run("c = {3, 1, 2}; max(c{:})"), "error");  // max takes at most 3 inputs here, the third must be a dim
  EXPECT_EQ(run("c = {[1 2], 2}; max(c{:})"), "double 1x2 2 2");
  EXPECT_EQ(run("s = struct('a', {1, 2}); c = {s.a}; size(c)"), "double 1x2 1 2");
  EXPECT_EQ(run("c = {}; [c{:}]"), "double 0x0");
}

TEST(Interp, ErrorsCarryIdentifierAndLocation) {
  Quiet q;
  try {
    q.in.eval("x = 1;\ny = [1 2] * [3 4];");
    FAIL();
  } catch (const Eigenkleid::Error& e) {
    EXPECT_EQ(e.loc().line, 2);
    EXPECT_EQ(e.identifier(), "Eigenkleid:innerdim");
  }
  try {
    q.in.eval("error('a:b', 'v=%d', 3)");
    FAIL();
  } catch (const Eigenkleid::Error& e) {
    EXPECT_EQ(e.message(), "v=3");
    EXPECT_EQ(e.identifier(), "a:b");
  }
}

TEST(Interp, Display) {
  Quiet q;
  q.in.eval("x = 5\ny = [1.5 0 2]\nz = 'abc'\nc = {1, 'a'}\n");
  EXPECT_EQ(q.out,
            "x =\n\n     5\n\n"
            "y =\n\n    1.5000         0    2.0000\n\n"
            "z =\n\n    'abc'\n\n"
            "c =\n\n  1\xc3\x97"
            "2 cell array\n\n    {[1]}    {'a'}\n\n");
  q.out.clear();
  q.in.eval("disp(pi); fprintf('%d|', [1 2]); disp('hi')");
  EXPECT_EQ(q.out, "    3.1416\n1|2|hi\n");
}

TEST(Interp, HostApi) {
  Quiet q;
  q.in.setVar("m", Array::make(ClassId::Double, {2, 2}, std::vector<double>{1, 2, 3, 4}));
  q.in.addFunction("twice", [](Interp&, Interp::Values& a, int) {
    return Interp::Values{Interp::O::binary(Eigenkleid::syntax::Op::Mul, a[0], Array::scalar(2))};
  });
  Array r = q.in.eval("twice(m(2, :))");
  ASSERT_EQ(r.numel(), 2);
  EXPECT_EQ(r.elementAs<double>(0), 4);
  EXPECT_EQ(r.elementAs<double>(1), 8);
  EXPECT_TRUE(q.in.hasVar("ans"));
  q.in.setMaxLoopIterations(100);
  EXPECT_THROW(q.in.eval("while true, end"), Eigenkleid::Error);
}

// a(:) shares the elements of a until one of them changes.
TEST(Interp, ColonSharesElements) {
  Interp in;
  in.setOutput([](const std::string&, bool) {});
  in.eval("a = rand(20, 30); b = a(:); c = a(:); c(3) = 7; r = 1:4; s = r(:);");
  EXPECT_EQ(in.var("a").data<double>().data(), in.var("b").data<double>().data());
  EXPECT_EQ(in.eval("isequal(size(b), [600 1]) && isequal(reshape(b, 20, 30), a)").scalarDouble(), 1);
  EXPECT_EQ(in.eval("c(3) == 7 && a(3) ~= 7 && isequal(s, [1; 2; 3; 4])").scalarDouble(), 1);
}

TEST(Interp, CopiesAreIndependent) {
  Quiet q;
  q.in.eval("a = 1:3; b = a; b(2) = 9; c = {a}; c{1}(1) = 7; s.v = a; t = s; t.v(3) = 0;");
  EXPECT_EQ(interp::repr(q.in.var("a")), "double 1x3 1 2 3");
  EXPECT_EQ(interp::repr(q.in.var("b")), "double 1x3 1 9 3");
  EXPECT_EQ(interp::repr(q.in.var("s")), "struct 1x1 v {double 1x3 1 2 3}");
}

// Results where MATLAB is known to differ from GNU Octave, so the Octave corpus cannot check them.
TEST(Interp, MatlabOnlyValidation) {
  EXPECT_EQ(run("bitand(5, 3, 'int8')"), "double 1x1 1");
  EXPECT_EQ(run("['a' true]"), "error");
  EXPECT_EQ(run("atan2(uint8(1), 1)"), "error");
  EXPECT_EQ(run("trace([1 2; 3 4; 5 6])"), "error");
  EXPECT_EQ(run("inv(-0)"), "double 1x1 Inf");
  EXPECT_EQ(run("x = [{1}, 2]; class(x)"), "char 1x4 99 101 108 108");
  EXPECT_EQ(run("x = repmat('.', -1, -1); size(x)"), "double 1x2 0 0");
}

// The random numbers are the same with every compiler and standard library.
TEST(Interp, PortableRandomNumbers) {
  EXPECT_EQ(run("rng(0); a = rand(1, 3); rng(0); b = rand(1, 3); isequal(a, b)"), "logical 1x1 1");
  EXPECT_EQ(run("rng(0); floor(1e6 * rand(1, 3))"), "double 1x3 814723 905791 126986");
  EXPECT_EQ(run("rng(0); round(1e6 * randn(1, 3))"), "double 1x3 -773289 254316 368616");
  EXPECT_EQ(run("rng(0); randi(100, 1, 5)"), "double 1x5 82 91 13 92 64");
  EXPECT_EQ(run("rng(0); randperm(6)"), "double 1x6 4 2 3 1 6 5");
  EXPECT_EQ(run("rng(0); find(sprand(5, 5, 0.2))'"), "double 1x5 4 12 15 21 25");
  EXPECT_EQ(run("x = randi([-2 3], 1, 1000); [min(x) max(x)]"), "double 1x2 -2 3");
}

// Two parts of the library must not define a function of the same name, since the last one replaces the others.
TEST(Interp, LibraryFunctionsHaveDifferentNames) {
  Interp in;
  EXPECT_EQ(in.repeatedScriptFunctions(), std::vector<std::string>());
}

// Invalid input raises an error instead of giving a value.
TEST(Interp, InputValidation) {
  for (const char* code : {"f = @sin; f(:)",
                           "str2func('')",
                           "cast(1, 'cell')",
                           "uint8(1):1:256",
                           "int8(1):int16(1):5",
                           "1.5:uint8(1):5",
                           "bitshift(16, 1.5)",
                           "bitand(-1, 3)",
                           "bitand(2^64, 1, 'uint64')",
                           "bitshift(true, 1)",
                           "bitand(single(5), 3)",
                           "max([1 2], [3 4], 'linear')",
                           "any(ones(3), [1 1])",
                           "sum(1, [1 -2])",
                           "mean(1, 'Weights', -1)",
                           "mean(1, 'native', 'default')",
                           "sort(1, 'ascend', 1)",
                           "norm(ones(2), -Inf)",
                           "norm(1, 'bad')",
                           "randi([1 2 3])",
                           "randi([10 1])",
                           "rng(-2)",
                           "rng('foobar')",
                           "unique(1, 'first', 'sorted')",
                           "ismember(1, 2, 'stable')",
                           "magic(-5)",
                           "blanks(-1.5)",
                           "blanks(NaN)",
                           "blanks([1 2])",
                           "nthroot(1, 0)",
                           "deblank(1)",
                           "strtrim(1)",
                           "startsWith('a', 'b', 'c')",
                           "strncmp('abc', 'abc', -1)",
                           "regexp('a', 'a', 'badoption')",
                           "a = {1}; a{}",
                           "a = [1 2]; a(complex(1))",
                           "nnz({1})",
                           "eig(false)",
                           "pinv('ab')",
                           "cell2mat({[1], {1}})",
                           "circshift(1, 1.5)",
                           "num2str(1, -1)",
                           "flintmax('int8')",
                           "intmax('int32', 0)",
                           "clearvars('-except', '-except')",
                           "warning('error')",
                           "fprintf(1)",
                           "pause(1, 2)",
                           "beep(1)",
                           "a() = 5; a",
                           "a = [1 2]; a() = 7; a",
                           "a = [1 2]; a() = []; a",
                           "a = {1}; a{} = 2; a"})
    EXPECT_EQ(run(code), "error") << code;
  for (const char* code : {"[, , ]", "0xfffffffffffffffff"}) EXPECT_EQ(run(code), "error parse") << code;
}

TEST(Interp, ArgumentsBlocks) {
  const char* fns =
      "function out = inRange(x)\n  arguments\n    x {mustBeInRange(x, 1, 5)}\n  end\n  out = x;\nend\n"
      "function out = vec(x)\n  arguments\n    x {mustBeVector}\n  end\n  out = x;\nend\n"
      "function out = typed(x)\n  arguments\n    x (1,1) int8\n  end\n  out = x;\nend\n"
      "function out = sized(x)\n  arguments\n    x (1,3) double = [1 2 3]\n  end\n  out = x;\nend\n"
      "function out = tab(x)\n  arguments\n    x tabular\n  end\n  out = x;\nend\n"
      "function out = keep(x)\n  persistent x\n  out = 1;\nend\n";
  auto eval = [&](const std::string& call) -> std::string {
    Quiet q;
    try {
      q.in.eval(call + ";\n" + fns);
      return interp::repr(q.in.var("y"));
    } catch (const std::exception&) {
      return "error";
    }
  };
  EXPECT_EQ(eval("y = inRange(3)"), "double 1x1 3");
  EXPECT_EQ(eval("y = inRange(8)"), "error");
  EXPECT_EQ(eval("y = vec(zeros(0, 3))"), "error");
  EXPECT_EQ(eval("y = vec(1:3)"), "double 1x3 1 2 3");
  EXPECT_EQ(eval("y = typed(3.6)"), "int8 1x1 4");
  EXPECT_EQ(eval("y = sized()"), "double 1x3 1 2 3");
  EXPECT_EQ(eval("y = sized(7)"), "double 1x3 7 7 7");
  EXPECT_EQ(eval("y = sized([1 2])"), "error");
  EXPECT_EQ(eval("y = tab(1)"), "error");
  EXPECT_EQ(eval("y = keep(1)"), "error");
}

TEST(Interp, WorkspaceFunctions) {
  EXPECT_EQ(run("a = 1; b = 2; ab = 3; clearvars -except a*; exist('ab') + 10 * exist('b')"), "double 1x1 1");
  EXPECT_EQ(run("rng(5); s = rng; s.Seed"), "uint32 1x1 5");
  EXPECT_EQ(run("rng(7); x = rand; rng(7); y = rand; x == y"), "logical 1x1 1");
}

TEST(Interp, MaxElements) {
  Quiet q;
  const double old = Eigenkleid::maxElements();
  Eigenkleid::setMaxElements(100);
  EXPECT_THROW(q.in.eval("a = zeros(11);"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("b = 1:101;"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("c = repmat(1:60, 1, 2);"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("c = 1:60; c = [c c];"), Eigenkleid::Error);
  // Expansion and products make large results from small arrays.
  for (const char* code :
       {"r.' + r", "r.' == r", "r.' & r", "int8(r).' - int8(r)", "int64(r).' * 2 - int64(r)", "max(r.', r)",
        "atan2(r.', r)", "bsxfun(@plus, r.', r)", "r.' * r", "sparse(r.') * r", "kron(r, r)", "fft(r, 101)",
        "ifft(r, 101)", "linspace(0, 1, 101)", "toeplitz(r)", "hankel(r)", "magic(11)", "hilb(11)", "blanks(101)"})
    try {
      q.in.eval("r = 1:20; x = " + std::string(code) + ";");
      ADD_FAILURE() << code;
    } catch (const Eigenkleid::Error& e) {
      EXPECT_EQ(e.identifier(), "Eigenkleid:array:SizeLimitExceeded") << code << ": " << e.what();
    }
  EXPECT_NO_THROW(q.in.eval("r = 1:10; x = r.' + r; x = r.' * r; x = x + r; x = speye(20) * 2; x = x .* x;"));
  EXPECT_NO_THROW(q.in.eval("a = zeros(10);"));
  Eigenkleid::setMaxElements(old);
  EXPECT_NO_THROW(q.in.eval("a = zeros(11);"));
}

// Nested functions, their handles and their persistent variables are freed with the interpreter.
TEST(Interp, FreesFunctionCycles) {
  struct Probe : Eigenkleid::HandleObject {
    std::string className() const override { return "Probe"; }
  };
  std::weak_ptr<Probe> weak;
  {
    auto p = std::make_shared<Probe>();
    weak = p;
    Interp in;
    in.var("p") = Eigenkleid::Array::object(std::move(p));
    in.eval(
        "f(p); clear p\n"
        "function f(x)\n  h = @n; h();\n  function n()\n    persistent q\n    q = x;\n  end\nend\n");
    EXPECT_FALSE(weak.expired());
  }
  EXPECT_TRUE(weak.expired());
}

// exit and quit end the run with an ExitRequest, which nothing in the language catches.
TEST(Interp, Exit) {
  // The exit code, or -1 without one, and the output.
  const auto end = [](const std::string& code) {
    Quiet q;
    int exit = -1;
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::ExitRequest& e) {
      exit = e.code();
    }
    EXPECT_TRUE(q.in.varNames().empty() || exit < 0);
    q.in.eval("x = 1;");  // the host program can go on
    return std::to_string(exit) + " " + q.out;
  };
  static_assert(!std::is_base_of<std::exception, Eigenkleid::ExitRequest>::value, "no handler for errors catches it");
  EXPECT_EQ(end("exit"), "0 ");
  EXPECT_EQ(end("a = 1; quit(3); disp('no')"), "3 ");
  EXPECT_EQ(end("quit(4, 'force')"), "4 ");
  EXPECT_EQ(end("quit force"), "0 ");
  EXPECT_EQ(end("quit('cancel'); disp('yes')"), "-1 yes\n");
  EXPECT_EQ(end("try, exit(5); catch, disp('no'); end"), "5 ");
  EXPECT_EQ(end("cellfun(@(x) exit(6), {1}, 'ErrorHandler', @(e, x) 1)"), "6 ");
  EXPECT_EQ(end("arrayfun(@(x) exit(7), 1, 'ErrorHandler', @(e, x) 1)"), "7 ");
  EXPECT_EQ(end("eval('exit(8)', 'disp(1)')"), "8 ");
  EXPECT_EQ(end("evalc('exit(9)', 'disp(1)')"), "9 ");
  EXPECT_EQ(end("feval(@exit, 10)"), "10 ");
  EXPECT_EQ(end("parfor (k = 1:3, 0), if k == 2, exit(11); end, end"), "11 ");
  EXPECT_EQ(end("spmd (0), exit(12); end"), "12 ");
  for (const char* bad : {"quit(1.5)", "quit([1 2])", "quit(true)", "quit('force', 3)", "exit(1, 2, 3)", "exit('now')"})
    EXPECT_EQ(run(bad), "error") << bad;
  // The tasks run from the inner function to the workspace, then for global and persistent variables.
  EXPECT_EQ(end("global g; g = onCleanup(@() disp('global')); a = onCleanup(@() disp('base')); f;\n"
                "function f, persistent p; p = onCleanup(@() disp('persistent')); b = onCleanup(@() disp('local')); "
                "exit(13), end"),
            "13 local\nbase\nglobal\npersistent\n");
  // exit in a task: the other tasks run, and the first code counts.
  EXPECT_EQ(end("a = onCleanup(@() exit(14)); b = onCleanup(@() disp('b')); clear a; disp('no')"), "14 b\n");
  EXPECT_EQ(end("a = onCleanup(@() exit(15)); exit(16)"), "16 ");
  EXPECT_EQ(end("f; function f, a = onCleanup(@() exit(17)); error('x'), end"), "17 ");
  EXPECT_EQ(end("try, f; catch, disp('no'); end\nfunction f, a = onCleanup(@() exit(18)); error('x'), end"), "18 ");
  // A worker ends its task only.
  EXPECT_EQ(end("p = parpool(2); f = parfeval(@() exit(19), 0); wait(f); disp(f.Error.identifier); delete(p);"),
            "-1 Eigenkleid:exit:onWorker\n");
  EXPECT_EQ(end("p = parpool(2); try, parfor k = 1:4, quit(20); end, catch e, disp(e.identifier); end, delete(p);"),
            "-1 Eigenkleid:quit:onWorker\n");
}

// vectorize gives text for an anonymous function too, so that eval can use it. GNU Octave gives a function handle.
TEST(Interp, VectorizeFunctionHandle) {
  EXPECT_EQ(run("b = 3; f = eval(vectorize(@(x) b*x^2)); f([1 2])"), "double 1x2 3 12");
  EXPECT_EQ(run("ischar(vectorize(@(x) x^2))"), "logical 1x1 1");
}

// The value of eval is that of the last statement of its code, whatever other code runs after it.
TEST(Interp, ValueOfEval) {
  const std::string f = "\nfunction f(), z = 7; end\nfunction r = g(), z = 7; r = 3; end";
  for (const std::string& code : std::vector<std::string>{
           "c = onCleanup(@() f()); c = 42;",
           "z = -1; c = onCleanup(@() f()); c = 42;",
           "z = -1; c = onCleanup(@() evalin('base', 'c = 5;')); c = 42;",
           "c = onCleanup(@() evalin('base', 'clear x')); x = 42; clear c",
           "c = onCleanup(@() f()); x = 42; if true, clear c; end",
           "c = onCleanup(@() f()); 42; c = {}; ans",
           "c.a = onCleanup(@() f()); c.a = 1; x = 42;",
           "z = -1; x = 42; f();",
           "z = -1; x = 42; f",
           "x = 42; for k = [], end",
           "x = 41; x(1) = g() + 39;",
           "[x, y] = deal(1, 42);",
           "z = 1; eval('x = 42;');",
           "eval('42;');",
           "z = 1; evalin('base', 'x = 42;');",
           "z = 1; evalc('x = 42;'); x",
           "x = eval('g() + 39');",
           "c = onCleanup(@() f()); eval('c = 42;');",
           "c = onCleanup(@() f()); evalc('c = 42;'); c",
           "c = onCleanup(@() f()); evalin('base', 'c = 42;');",
           "x = 42; feval(@f);",
       }) {
    Quiet q;
    const Array v = q.in.eval(code + f);
    EXPECT_EQ(interp::repr(v), "double 1x1 42") << code;
    EXPECT_EQ(q.err, "") << code;
  }
  EXPECT_EQ(interp::repr(Quiet().in.eval("f();" + f)), "double 0x0");
  EXPECT_EQ(interp::repr(Quiet().in.eval("x = 1; clear x")), "double 0x0");
}

// Callbacks and cleanup tasks that run while a function evaluates code in the workspace of eval.
TEST(Interp, ValueOfEvalWithEvalin) {
  for (const std::string workspace : {"base", "caller"})
    for (const std::string code : {"drawnow", "pause(0)", "c = onCleanup(@() 0); clear c", "clear c", "y = 2;"}) {
      const std::string f = "\nfunction f(), evalin('" + workspace + "', '" + code + "'); end";
      for (const std::string start : {"x = 42; f();", "c = onCleanup(@() evalin('base', 'x = -1;')); x = 42; f();"}) {
        Quiet q;
        EXPECT_EQ(interp::repr(q.in.eval(start + f)), "double 1x1 42") << start << f;
        EXPECT_EQ(q.err, "") << start << f;
      }
    }
  // A cleanup task changes or clears the variable with the value.
  for (const std::string task : {"x = -1;", "x(1) = -1;", "clear x"}) {
    Quiet q;
    EXPECT_EQ(interp::repr(q.in.eval("c = onCleanup(@() evalin('base', '" + task +
                                     "')); x = 42; f();\nfunction f(), evalin('base', 'clear c'); end")),
              "double 1x1 42")
        << task;
    EXPECT_EQ(interp::repr(q.in.eval("x = 7; g();\nfunction g(), evalin('base', 'x = 8;'); end")), "double 1x1 8");
  }
}

TEST(Interp, ValueOfEvalWithDeleteMethods) {
  Classes c;
  EXPECT_EQ(c("a = Acc(); a = 42;"), "double 1x1 42");
  EXPECT_EQ(c("a = Acc(); x = 42; delete(a);"), "double 1x1 42");
  EXPECT_NE(c.q.out.find("bye"), std::string::npos);
}

// The host program evaluates code while a program runs.
TEST(Interp, ValueOfNestedEval) {
  Interp in;
  std::string inner;
  in.addFunction("host", [&](Interp& i, std::vector<Array>&, int) {
    inner = interp::repr(i.eval("w = 5;"));
    return std::vector<Array>{};
  });
  EXPECT_EQ(interp::repr(in.eval("w = 1; x = 42; host();")), "double 1x1 42");
  EXPECT_EQ(inner, "double 1x1 5");
  EXPECT_EQ(interp::repr(in.eval("x = 42; f();\nfunction f(), host(); end")), "double 1x1 42");
  EXPECT_EQ(inner, "double 1x1 5");
  EXPECT_THROW(in.eval("x = 1; error('a:b', 'c')"), Eigenkleid::Error);
  EXPECT_EQ(interp::repr(in.eval("clear w")), "double 0x0");
}

// onCleanup: the task runs when the last copy of the object is destroyed.
TEST(Interp, OnCleanup) {
  Quiet q;
  q.in.eval(
      "f1(); disp('a');\n"
      "c = onCleanup(@() disp('b')); clear c; disp('c');\n"
      "c = onCleanup(@() disp('d')); c = 1; disp('e');\n"
      "c = onCleanup(@() disp('f')); d = c; clear c; disp('g'); clear d;\n"
      "try, f2(); catch err, disp(err.message); end\n"
      "c = onCleanup(@() disp('never')); cancel(c); clear c;\n"
      "c = onCleanup(@() disp('never')); c.cancel(); clear c;\n"
      "c = onCleanup(@() error('boom')); clear c; disp('h');\n"
      "x = f3(); disp(x);\n"
      "c = onCleanup(@() disp('j')); t = c.task; disp(class(t));\n"
      "function f1(), c = onCleanup(@() disp('f1')); disp('in f1'); end\n"
      "function f2(), c = onCleanup(@() disp('f2')); error('f2 failed'); end\n"
      "function y = f3(), c = onCleanup(@() disp('f3')); y = 7; end\n");
  EXPECT_EQ(q.out, "in f1\nf1\na\nb\nc\nd\ne\ng\nf\nf2\nf2 failed\nh\nf3\n     7\nfunction_handle\n");
  EXPECT_NE(q.err.find("boom"), std::string::npos);
  q.in.clearVars();
  EXPECT_EQ(q.out.substr(q.out.size() - 2), "j\n");
  EXPECT_EQ(run("c = onCleanup(@() 1); [isobject(c), isa(c, 'handle'), isa(c, 'onCleanup')]"), "logical 1x3 1 1 1");
  for (const char* code :
       {"onCleanup(5)", "cancel(5)", "c = onCleanup(@() 1); c.nosuch", "c = onCleanup(@() 1); [c c]"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
  // Destroying the interpreter does not run pending tasks.
  {
    Interp in2;
    in2.setOutput([](const std::string&, bool) {});
    in2.eval("c = onCleanup(@() disp('late'));");
  }
}

TEST(Interp, TableAndDictionary) {
  EXPECT_EQ(run("t = table([1;2;3], [4;5;6], 'VariableNames', {'a', 'b'}); [size(t), t.b(2), height(t)]"),
            "double 1x4 3 2 5 3");
  EXPECT_EQ(
      run("t = table([1;2;3], [4;5;6], 'VariableNames', {'a', 'b'}); u = t; t.a(2) = 9; v = [t; u]; v(1, :) = []; "
          "v.a'"),
      "double 1x5 9 3 1 2 3");
  EXPECT_EQ(run("t = table([1;2]); isequal(t, table([1;2])) && ~isequal(t, table([1;3]))"), "logical 1x1 1");
  EXPECT_EQ(run("d = dictionary([\"a\" \"b\"], [1 2]); e = d; e(\"c\") = 7; [numEntries(d), e([\"c\" \"a\"]), "
                "lookup(d, \"z\", FallbackValue=5)]"),
            "double 1x4 2 7 1 5");
  EXPECT_EQ(run("m = containers.Map(); k = m; k('x') = 2; m.isKey('x')"), "logical 1x1 1");
  EXPECT_EQ(run("s = RandStream('mt19937ar', 'Seed', 3); a = rand(s, 1, 2); s = RandStream('mt19937ar', 'Seed', 3); "
                "isequal(a, rand(s, 1, 2))"),
            "logical 1x1 1");
  for (const char* code : {"d = dictionary(1, 2); d(3)", "t = table([1;2], [1;2;3])", "t = table(1); t.Var9",
                           "t = table([1;2]); t(:)", "t = table([1;2]); t(5, 1)"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
}

// An array condition is true when it is not empty and has no zero; the expected values come from GNU Octave.
TEST(Interp, ArrayConditions) {
  Quiet q;
  q.in.eval("c = 0; if [1 1], c = c + 1; end, if [1 0], c = c + 10; end, if [], c = c + 100; end");
  q.in.eval("x = [2 2]; while x, x = x - [1 0]; c = c + 1000; end, if [1 1] && [], c = c + 1e4; end");
  EXPECT_EQ(interp::repr(q.in.eval("[c, x]")), "double 1x3 2001 0 2");
}

// The words that a command gets; the expected values come from GNU Octave.
TEST(Interp, CommandWords) {
  Interp in;
  in.setOutput([](const std::string&, bool) {});
  std::string words;
  in.addFunction("cmd", [&](Interp&, Interp::Values& a, int) {
    words.clear();
    for (const Eigenkleid::Array& x : a) words += (x.is(Eigenkleid::ClassId::Char) ? x.text() : "#") + "|";
    return Interp::Values{Eigenkleid::Array::scalar(double(a.size()))};
  });
  const std::pair<const char*, const char*> cases[] = {
      {"cmd ...\n a b", "a|b|"},
      {"cmd a ... comment\n b", "a|b|"},
      {"cmd ...\n b...\n c", "b|c|"},
      {"cmd ...\n (1, 2);", "#|#|"},
      {"cmd ...\n +2", "+2|"},
      {"cmd a...b\n c", "a|c|"},
      {"cmd a(b, c d) e", "a(b, c d)|e|"},
      {"cmd a((b c) d) e", "a((b c) d)|e|"},
      {"cmd a[b c] d", "a[b c]|d|"},
      {"cmd a(b % c) d", "a(b |"},
      {"cmd a(b", "a(b|"},
      {"cmd a'b c'd e", "ab cd|e|"},
      {"cmd 'it''s' x", "it's|x|"},
      {"cmd 'a%b' 'c...d' e % f", "a%b|c...d|e|"},
      {"cmd ==a", "==a|"},
      {"cmd -", "-|"},
      {"cmd a = 3", "a|=|3|"},
      {"cmd a, x = 1;", "a|"},
  };
  for (const auto& c : cases) {
    words = "none";
    in.setVar("code", Eigenkleid::Array::chars(c.first));
    in.eval("eval(code);");
    EXPECT_EQ(words, c.second) << c.first;
  }
  EXPECT_THROW(in.eval("eval('cmd ''a');"), Eigenkleid::Error);
}

// Callers of strrep that must not replace overlapping matches, and qr(A, 0) of one row.
TEST(Interp, QuotedFieldsCountAndEconomyQr) {
  Quiet q;
  const auto isTrue = [&](const std::string& code) { return q.in.eval(code).scalarDouble() == 1; };
  const std::string file = freshPath("el_quotes", ".csv").string();
  q.in.setVar("f", Array::chars(file));
  EXPECT_TRUE(
      isTrue("h = fopen(f, 'w'); fprintf(h, 'a,b\\n\"x\"\"\"\"y\",1\\n\"\"\"\"\"\",2\\n'); fclose(h); "
             "T = readtable(f); delete(f); isequal(T.a, {'x\"\"y'; '\"\"'})"));
  EXPECT_TRUE(isTrue("isequal([count('aaa', 'aa') count('aaaaa', 'aa')], [1 2])"));
  EXPECT_TRUE(isTrue("strcmp(replace('aaaa', 'aa', 'b'), 'bb') && strcmp(strrep('aaa', 'aa', 'b'), 'bb')"));
  EXPECT_TRUE(isTrue("[u, r] = qr(-1.5, 0); isequal({u, r}, {1, -1.5})"));
  EXPECT_TRUE(isTrue("[u, r] = qr([3 4], 0); abs(u) == 1 && norm(u * r - [3 4]) < 1e-12"));
  EXPECT_TRUE(isTrue("[u, r, p] = qr([3 4], 0); isequal(p, [2 1]) && isequal(qr(-1.5, 0), -1.5)"));
  EXPECT_TRUE(isTrue("[c, r] = qr([3 4], 2); abs(c) == 2 && isequal(abs(r), [3 4])"));
}

TEST(Interp, ErrorPrefix) {
  struct Reset {
    ~Reset() { Eigenkleid::setErrorPrefix("Eigenkleid"); }
  } reset;
  Eigenkleid::setErrorPrefix("Other");
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("try, noSuchFunction(1); catch e, end, strcmp(e.identifier, 'Other:UndefinedFunction')"));
  EXPECT_TRUE(isTrue("[~, id] = lasterr(); strcmp(id, 'Other:UndefinedFunction')"));
  EXPECT_TRUE(isTrue("try, error('My:own', 'x'); catch e, end, strcmp(e.identifier, 'My:own')"));
  EXPECT_TRUE(
      isTrue("warning('off', 'Other:a'); warning('Eigenkleid:a', 'x'); [~, id] = lastwarn(); strcmp(id, 'Other:a')"));
  EXPECT_TRUE(isTrue("isempty(boundary([0 1 2]', [0 1 2]'))"));
  for (const char* bad : {"", "a b", "1a", "a:"})
    EXPECT_THROW(Eigenkleid::setErrorPrefix(bad), std::invalid_argument) << bad;
}

// The functions around a caught error, also when the function that raised it catches it.
TEST(Interp, StackOfCaughtError) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  in.eval(
      "function n = own(), try, error('x'); catch e, n = {e.stack.name}; end, end\n"
      "function n = last(), try, error('x'); catch, e = lasterror(); n = {e.stack.name}; end, end\n"
      "function n = outer(), try, n = {}; in1(); catch e, n = {e.stack.name}; end, end\n"
      "function in1(), error('x'); end");
  EXPECT_TRUE(isTrue("isequal(own(), {'own'})"));
  EXPECT_TRUE(isTrue("isequal(last(), {'last'})"));
  EXPECT_TRUE(isTrue("isequal(outer(), {'in1', 'outer'})"));
}

// Sets the usual release again.
struct UsualRelease {
  ~UsualRelease() { Eigenkleid::setRelease("R2026b"); }
};

TEST(Interp, ReleaseThatProgramsGet) {
  const UsualRelease after;
  Classes c;
  const auto older = [&](const std::string& name) {
    return c("isMATLABReleaseOlderThan('" + name + "')") == "logical 1x1 1";
  };
  EXPECT_FALSE(older("R2025a") || older("R2026a") || older("R2026b"));
  EXPECT_TRUE(older("R2027a"));
  expectTrue(c,
             {"strcmp(version, '26.2.0 (R2026b) Eigenkleid') && strcmp(version('-release'), '2026b')",
              "isequal([verLessThan('matlab', '26.2'), verLessThan('matlab', '26.2.1'), verLessThan('MATLAB', '9.14'), "
              "verLessThan('parallel', '26.10')], [false true false true])",
              "r = matlabRelease; r.Release == \"R2026b\" && r.Update == 0 && year(r.Date) == 2026",
              // As RunMat's tests: an update of the same release is newer than the release itself.
              "isequal([isMATLABReleaseOlderThan('R2026b', 'release', 1), isMATLABReleaseOlderThan('R2026b', "
              "'release', 0), isMATLABReleaseOlderThan(\"R2026b\", 'prerelease')], [true false false])"});
  for (const char* s : {"'2026a'", "'r2026a'", "'R2026c'", "3", "'R2026a', 'beta'", "'R2026a', 'release', -1"})
    EXPECT_EQ(c("isMATLABReleaseOlderThan(" + std::string(s) + ")"),
              "error Eigenkleid:isMATLABReleaseOlderThan:badInput");
  EXPECT_EQ(c("verLessThan('nothing', '1')"), "error Eigenkleid:verLessThan:badInput");
  // Each release has its number; workers report the same one.
  for (const auto& x : std::map<std::string, std::string>{{"R2006a", "7.2"},
                                                          {"R2012a", "7.14"},
                                                          {"R2012b", "8.0"},
                                                          {"R2015b", "8.6"},
                                                          {"R2016a", "9.0"},
                                                          {"R2020b", "9.9"},
                                                          {"R2023a", "9.14"},
                                                          {"R2023b", "23.2"},
                                                          {"2025B", "25.2"}}) {
    Eigenkleid::setRelease(x.first);
    EXPECT_EQ(Eigenkleid::release().number(), x.second) << x.first;
  }
  Eigenkleid::setRelease("R2025b");
  EXPECT_TRUE(older("R2026a") && !older("R2025b"));
  EXPECT_EQ(c("p = parpool(1); fetchOutputs(parfeval(@() isequal(version, '25.2.0 (R2025b) Eigenkleid'), 1))"),
            "logical 1x1 1");
  for (const char* s : {"", "R", "R2026", "R2026c", "26.2", "R2005b", "R2026b ", "R20266"})
    EXPECT_THROW(Eigenkleid::setRelease(s), std::invalid_argument) << s;
  EXPECT_EQ(Eigenkleid::release().name(), "R2025b");
}

TEST(Interp, ProductsAndTheirFolders) {
  Classes c;
  c.q.in.setInstallFolder(EIGENKLEID_BUILD_FOLDER);
  for (const auto& p : Eigenkleid::products) {
    c.q.in.setVar("f", Array::chars(p.folder));
    c.q.in.setVar("n", Array::chars(p.name));
    c.q.in.setVar("l", Array::chars(p.license));
    // Each product of the table has a virtual folder.
    EXPECT_EQ(c("exist([matlabroot filesep 'toolbox' filesep f], 'dir') == 7 && isfolder(toolboxdir(f)) && "
                "strcmp(ver(f).Name, n) && strcmp(ver(f).Version, '26.2') && license('test', lower(l)) && "
                "license('checkout', l)"),
              "logical 1x1 1")
        << p.folder;
  }
  expectTrue(c,
             {
                 "isfolder(toolboxdir('rl')) && isempty(ver('rl')) && license('test', 'Reinforcement_Learn_Toolbox') "
                 "== 0",
                 "isempty(ver('images')) && license('test', 'image_toolbox') == 0 && license('test', 'foo') == 0",
                 "v = ver; numel(v) == 8 && isrow(v) && strcmp(v(1).Name, 'MATLAB') && strcmp(ver('distcomp').Name, "
                 "ver('parallel').Name)",
                 "q = dir(toolboxdir('')); numel(q) == 2 + numel(v) + 1",
             });
  EXPECT_EQ(c("[ok, m] = license('checkout', 'foo'); ~ok && contains(m, 'foo') && strcmp(license('inuse', "
              "'Optimization_Toolbox').feature, 'optimization_toolbox')"),
            "logical 1x1 1");
  EXPECT_EQ(c("toolboxdir('images')"), "error Eigenkleid:toolboxdir:notFound");
  EXPECT_EQ(c("license('test')"), "error Eigenkleid:license:badInput");
}

TEST(Interp, VersionAndToolboxFolder) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(
      isTrue("[v, d] = version(); w = ver('matlab'); strcmp(v, version()) && strcmp(d, version('-date')) && "
             "strcmp(d, w.Date)"));
  EXPECT_THROW(in.eval("[v, d] = version('-date')"), Eigenkleid::Error);
  EXPECT_TRUE(isTrue("ischar(toolboxdir('')) && ~exist(fullfile(toolboxdir(''), 'no'), 'dir')"));
  EXPECT_THROW(in.eval("toolboxdir('no')"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("toolboxdir(3)"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("histc([1 2 3], [3 2 1])"), Eigenkleid::Error);
  EXPECT_TRUE(isTrue("isequal(size(histc([1 2 3], [])), [1 0])"));
}

TEST(Interp, LastErrorAsStruct) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  in.eval("try, error('a:b', 'msg %d', 3); catch, end, e = lasterror;");
  EXPECT_TRUE(isTrue("strcmp(e.message, 'msg 3') && strcmp(e.identifier, 'a:b') && isstruct(e.stack)"));
  EXPECT_TRUE(
      isTrue("o = lasterror('reset'); e = lasterror; strcmp(o.message, 'msg 3') && isempty(e.message) && "
             "isempty(e.identifier) && isequal(size(e.stack), [0 1])"));
  EXPECT_TRUE(
      isTrue("s = struct('message', 'mm', 'identifier', 'x:y'); lasterror(s); [m, id] = lasterr; "
             "strcmp(m, 'mm') && strcmp(id, 'x:y')"));
  EXPECT_THROW(in.eval("lasterror('foo')"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("lasterror(3)"), Eigenkleid::Error);
  in.eval("function el_fail(), error('inside'); end");
  EXPECT_TRUE(isTrue("try, el_fail(); catch, end, e = lasterror; strcmp(e.stack(1).name, 'el_fail')"));
}

// The generator is the published MT19937; the C++ standard gives its 10000th number. The reals are those of an
// independent program with the same generator (the module random of Python, with the state of the seed 5489).
TEST(Interp, SequenceOfTheMersenneTwister) {
  Eigenkleid::internal::rnd::Twister g(5489), h;
  std::mt19937 other(42);
  for (int k = 1; k < 10000; ++k) g();
  EXPECT_EQ(g(), 4123659995u);
  h.seed(42);
  for (int k = 0; k < 2000; ++k) ASSERT_EQ(h(), other()) << k;
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("rng(0); x = rand(1000, 1); x(1000) == 0.8667498969993187"));
  EXPECT_TRUE(isTrue("rng(5489); isequal(x, rand(1000, 1))"));
  EXPECT_TRUE(isTrue("isequal(x, rand(RandStream('mt19937ar', 'Seed', 0), 1000, 1))"));
  // The settings keep the position in the sequence; settings with an empty state start at the seed.
  EXPECT_TRUE(isTrue("rng(4); rand(1, 701); s = rng; a = rand(1, 9); rand(1, 999); rng(s); isequal(a, rand(1, 9))"));
  EXPECT_TRUE(isTrue("isa(s.State, 'uint32') && isequal(size(s.State), [625 1]) && s.Seed == 4"));
  EXPECT_TRUE(isTrue("s.State = []; rng(s); a = rand; rng(4); a == rand"));
  EXPECT_THROW(in.eval("s.State = 1:3; rng(s)"), Eigenkleid::Error);
  EXPECT_TRUE(isTrue("x = rand(1000, 'single'); isa(x, 'single') && all(x(:) > 0 & x(:) < 1)"));
}

// The numbers are those of rand('state', s) in GNU Octave.
TEST(Interp, RandomStreamState) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  in.eval("s = RandStream('mt19937ar', 'Seed', 7); t = RandStream('mt19937ar', 'Seed', 0); t.State = s.State;");
  EXPECT_TRUE(
      isTrue("isequal(rand(t, 4, 1), [0.076308289373957172; 0.77991879224011462; 0.4384092314408935; "
             "0.72346517783094122])"));
  EXPECT_TRUE(isTrue("x = rand(t, 1000, 1); x(996) == 0.016448753231374513"));
  EXPECT_TRUE(isTrue("k = t.State; f = @t.rand; a = f([2 3]); t.State = k; isequal(a, rand(t, 2, 3))"));
  EXPECT_TRUE(isTrue("t.State = k; a = randn(t, 1, 3); t.State = k; isequal(a, randn(t, 1, 3))"));
  EXPECT_TRUE(isTrue("t.State = k; a = rand(t, 1, 5, 'single'); isa(a, 'single') && all(a > 0 & a < 1)"));
  EXPECT_TRUE(isTrue("rng(3); a = rand; rng(3); rand(t, 9); randn(t, 9); a == rand"));
  for (const char* bad :
       {"t.State = 1", "t.State = -ones(625, 1)", "t.State = [zeros(624, 1); 700]", "t.Substream = 0", "t.Seed = 3"})
    EXPECT_THROW(in.eval(bad), Eigenkleid::Error) << bad;
}

TEST(Interp, HandlesFromTextKeepTheirCode) {
  Interp in;
  EXPECT_EQ(in.eval("f = eval('@(x) x + 1'); eval('1 + 2 * 3;'); f(2)").scalarDouble(), 3);
  EXPECT_EQ(in.eval("f = eval('@(x) @(y) 10 * x + y'); g = f(4); clear f; eval('7;'); g(2)").scalarDouble(), 42);
  EXPECT_EQ(in.eval("f = str2func('@(x) @(y) 10 * x + y'); g = f(4); clear f; str2func('@(z) z'); g(2)").scalarDouble(),
            42);
}

TEST(Interp, IntegerDivisionTowardZero) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("isequal(idivide(int32([-7 7 -1]), int32([2 -2 2])), int32([-3 -3 0]))"));
  EXPECT_TRUE(isTrue("isequal(idivide(int64([-7 7 -1]), int64([2 -2 2])), int64([-3 -3 0]))"));
  EXPECT_TRUE(isTrue("idivide(int32(5), 0.4) == 12 && idivide(int64(5), 0.4) == 12"));
  EXPECT_TRUE(isTrue("idivide(intmax('int64'), 2) == intmax('int64') / int64(2) - int64(1)"));
  EXPECT_TRUE(isTrue("isequal(idivide(int32([7 8 9]), int32([2; 3])), int32([3 4 4; 2 2 3]))"));
}

TEST(Interp, ExpressionsVersionsAndLastError) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  // A function that is not elementwise gets one column of each array.
  EXPECT_TRUE(isTrue("isequal(bsxfun(@(a, b) numel(a) * 10 + numel(b), ones(3, 2), ones(1, 2)), [31 31])"));
  EXPECT_TRUE(isTrue("isequal(bsxfun(@mtimes, [1 2; 3 4], [10 20]), [10 40; 30 80])"));
  EXPECT_TRUE(isTrue("issparse(bsxfun(@times, speye(3), [1; 2; 3]))"));
  EXPECT_TRUE(
      isTrue("[g, x, y] = gcd(intmax('int64'), int64(-6)); "
             "g == 1 && x == 1 && strcmp(sprintf('%d', y), '1537228672809129301')"));
  EXPECT_TRUE(isTrue("gcd(intmin('int64'), int64(-1)) == 1 && gcd(intmin('int64'), int64(6)) == 2"));
  EXPECT_THROW(in.eval("gcd(int8(4), 1.5)"), Eigenkleid::Error);
  EXPECT_THROW(in.eval("[a, b, c, d] = gcd(4, 6)"), Eigenkleid::Error);
  EXPECT_TRUE(isTrue("isempty(symvar('')) && isequal(symvar(\"b'*a\"), {'a'; 'b'})"));
  EXPECT_TRUE(isTrue("isequal(regexptranslate('escape', [\"a.b\" \"c\"]), [\"a\\.b\" \"c\"])"));
  EXPECT_TRUE(isTrue("isequal(vectorize(\"a*b\"), \"a.*b\")"));
  EXPECT_TRUE(
      isTrue("v = ver('matlab'); isequal(fieldnames(v), {'Name'; 'Version'; 'Release'; 'Date'}) && "
             "strncmp(version, v.Version, numel(v.Version)) && contains(version, v.Release)"));
  EXPECT_TRUE(isTrue("isempty(ver('no such product')) && strcmp(ver('optim').Name, 'Optimization Toolbox')"));
  EXPECT_THROW(in.eval("error('top:level', 'not caught')"), Eigenkleid::Error);
  EXPECT_TRUE(isTrue("[m, id] = lasterr; strcmp(m, 'not caught') && strcmp(id, 'top:level')"));
}

TEST(Interp, ClearFunctionState) {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / ("eigenkleid_clear_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "el_count.m") << "function n = el_count()\npersistent k\nif isempty(k), k = 0; end\n"
                                       "k = k + 1; n = k;\nend\n";
  Quiet q;
  q.in.addPath(dir.string());
  q.in.eval("a = [el_count, el_count]; clear el_count; b = el_count; clear functions; c = el_count; el_count;");
  q.in.eval("clear a2; d = el_count; r = isequal([a b c d], [1 2 1 1 3]);");
  EXPECT_TRUE(q.in.var("r").scalarDouble() == 1);
  q.in.eval("clear all; e = el_count;");
  EXPECT_EQ(q.in.var("e").scalarDouble(), 1);
  std::filesystem::remove_all(dir);
}

TEST(Interp, CatchInsideIndex) {
  Quiet q;
  q.in.eval(
      "x = 11:15; y = x(caught(1) + end - 2); z = x([caught(2), end, caught(1), end - 1]);\n"
      "function r = caught(k), try, error('a:b', 'c'); catch, r = k; end, end");
  EXPECT_EQ(interp::repr(q.in.evalString("[y z]", 1).at(0)), "double 1x5 14 12 15 11 14");
}

// Pulseq gives an optional argument by its name, which GNU Octave refuses.
TEST(Interp, OptionalArgumentByName) {
  const std::string p = "p = inputParser; p.addOptional('sys', [], @isstruct); p.addParameter('area', 1); ";
  EXPECT_EQ(run(p + "p.parse('area', 2, 'sys', struct('a', 5)); p.Results.sys.a + p.Results.area"), "double 1x1 7");
  EXPECT_EQ(run(p + "p.parse(struct('a', 5), 'area', 2); p.Results.sys.a + p.Results.area"), "double 1x1 7");
  EXPECT_EQ(run(p + "try, p.parse('sys', 3); r = 0; catch, r = 1; end; r"), "double 1x1 1");
  EXPECT_EQ(run(p + "p.parse(struct('a', 5), 'sys', struct('a', 6)); p.Results.sys.a"), "double 1x1 6");
}

// Manopt and JSONLab read the properties of values that need not be objects.
TEST(Interp, PropertiesOfPlainValues) {
  EXPECT_EQ(run("isequal(size(properties(5)), [0 1]) && isempty(properties(struct('a', 1))) && "
                "isempty(properties('no class')) && isempty(properties({}))"),
            "logical 1x1 1");
  EXPECT_EQ(run("ismember('Results', properties('inputParser'))"), "logical 1x1 1");
}

TEST(Interp, ArgumentCheckMessages) {
  Quiet q;
  q.in.eval(
      "try, validateattributes(-1, {'numeric'}, {'positive'}, 'fn', 'X', 2); catch e, a = {e.identifier, e.message}; "
      "end\n"
      "try, validateattributes(-1, {'char'}, {}); catch e, b = {e.identifier, e.message}; end\n"
      "try, validatestring('x', {'red', 'green'}, 'fn', 'V'); catch e, c = e.identifier; end\n"
      "p = inputParser; p.FunctionName = 'fn'; p.addParameter('k', 1, @ischar);\n"
      "try, p.parse('k', 2); catch e, d = {e.identifier, e.message}; end\n"
      "try, p.parse('zz', 2); catch e, f = e.identifier; end\n"
      "r = {a{:}, b{:}, c, d{:}, f};\n"
      "want = {'Eigenkleid:fn:expectedPositive', 'fn: X (argument #2) must be positive', "
      "'Eigenkleid:validateattributes:invalidType', 'input must be of class char, but it is of class double', "
      "'Eigenkleid:fn:unrecognizedStringChoice', 'Eigenkleid:InputParser:ArgumentFailedValidation', "
      "'fn: the value of ''k'' is not valid: it must satisfy the function ischar', "
      "'Eigenkleid:InputParser:UnmatchedParameter'}; ok = isequal(r, want);");
  EXPECT_EQ(q.in.var("ok").scalarDouble(), 1);
}

TEST(Interp, ArgumentCountsOfFunctions) {
  Quiet q;
  // Octave does not give the numbers for builtin functions.
  q.in.eval(
      "n = [nargin(@sin), nargin('plus'), nargin('cat'), nargin(@atan2), nargout('sin'), nargout(@size)];"
      "ok = isequal(n, [1 2 -1 2 1 -1]);");
  EXPECT_EQ(q.in.var("ok").scalarDouble(), 1);
}

TEST(Interp, EmptyArraysOfHandles) {
  Classes c;
  c("function id = failure(f, varargin), id = ''; try, f(varargin{:}); catch e, id = e.identifier; end, end");
  for (const std::string one : {"@sin", "@(t) t + 1", "inline('t + 1')"}) {
    c("x = repmat(" + one + ", 0, 1); f = [tempname '.mat'];");
    expectTrue(
        c, {
               "strcmp(class(x), 'function_handle') && is_function_handle(x) && isa(x, 'function_handle')",
               "isequal(x, x) && ~isequal(x, @sin) && ~isequal(@sin, x) && ~isa(x, 'float')",
               "isequal(size(x'), [1 0]) && isequal(size([x x]), [0 2]) && isequal(size([x; x]), [0 1])",
               "isequal(size(x([])), [0 0]) && isequal(size(x(:)), [0 1]) && isequal(size(reshape(x, 0, 3)), [0 3])",
               "strcmp(evalc('x'), sprintf('x =\\n\\n  0×1 empty function_handle column vector\\n\\n'))",
               "isempty(evalc('disp(x)')) && contains(evalc('q = {x}'), '{0×1 function_handle}')",
               "contains(evalc('q = struct(''a'', x)'), 'a: [0×1 function_handle]')",
               "contains(evalc('whos'), 'function_handle')",
               "contains(failure(@() x(1)), 'badsubscript') && contains(failure(@() x(1, 1)), 'badsubscript')",
               "isequal(size(feval(@(y) y, x)), [0 1])",
               "~isempty(failure(@() jsonencode(x))) && ~isempty(failure(@() char(x)))",
               "~isempty(failure(@() sprintf('%d', x)))",
               "~isempty(failure(@() integral(x, 0, 1))) && ~isempty(failure(@() fzero(x, 1)))",
           });
    for (const std::string use : {"x()", "feval(x)", "feval(x, 1)", "func2str(x)", "functions(x)", "nargin(x)",
                                  "nargout(x)", "cellfun(x, {1})", "arrayfun(x, 1)", "structfun(x, struct('a', 1))"})
      EXPECT_EQ(c("strcmp(failure(@() " + use + "), 'Eigenkleid:emptyHandle')"), "logical 1x1 1") << use;
    c("lastwarn(''); a = 5; q = {x, 1}; s = struct('h', x, 'k', 2); m = containers.Map('k', x); o = x'; p = [x x];");
    c("save(f, 'a', 'q', 's', 'm', 'o', 'p'); y = load(f); save(f, 'x'); z = load(f); delete(f);");
    expectTrue(c, {"y.a == 5 && isequal(y.q, q) && isequal(y.s, s) && isequal(y.o, o) && isequal(y.p, p)",
                   "isequal(y.m('k'), x) && isequal(z.x, x) && strcmp(class(z.x), 'function_handle')",
                   "isempty(lastwarn) && isequal(getArrayFromByteStream(getByteStreamFromArray(x)), x)"});
  }
}

// An empty array of objects can have one object that stands for the class and has no values.
TEST(Interp, EmptyArraysOfObjects) {
  Classes c;
  for (const std::string one : {"timer()", "graph(1, 2)", "griddedInterpolant([1 2], [1 2])", "table(1)", "sym('q')",
                                "datetime(2020, 1, 1)", "containers.Map()", "MException('a:b', 'c')"}) {
    c("x = repmat(" + one + ", 0, 1);");
    expectTrue(c, {"isempty(x) && ischar(evalc('disp(x)')) && ~isempty(evalc('x')) && isequal(x, x)"});
  }
}

TEST(Interp, HandlesOfLocalAndNestedFunctions) {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / ("eigenkleid_handles_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "el_made.m") << "function [a, b, c] = el_made()\nz = 7; a = @one; b = @inner; c = @(x) x + z;\n"
                                      "  function q = inner(), q = z; end\nend\nfunction r = one(x, y), r = 1; end\n";
  Quiet q;
  q.in.addPath(dir.string());
  q.in.eval(
      "[a, b, c] = el_made(); s = functions(a); t = functions(b); u = functions(c); v = functions(@el_made);"
      "ok = isequal({s.type, s.parentage}, {'scopedfunction', {'one', 'el_made'}}) && nargin(a) == 2 && "
      "strcmp(t.type, 'nested') && t.workspace{1}.z == 7 && u.workspace{1}.z == 7 && "
      "strcmp(v.type, 'simple') && strcmp(v.file, which('el_made')) && strcmp(s.file, v.file);");
  EXPECT_EQ(q.in.var("ok").scalarDouble(), 1);
  std::filesystem::remove_all(dir);
}

TEST(Interp, InputThatWasNotGiven) {
  Quiet q;
  q.in.eval(
      "function r = f(a, b), if nargin == 1, x = 1; end, r = g(a, b); end\nfunction r = g(a, b), clear a; r = a; end");
  q.in.eval(
      "n = {}; for h = {@() f(1), @() f(1, 2), @() f(1, 2, 3)}, try, h{1}(); catch e, n{end + 1} = e.identifier; end, "
      "end");
  EXPECT_EQ(interp::repr(q.in.eval(
                "isequal(n, {'Eigenkleid:minrhs', 'Eigenkleid:UndefinedFunction', 'Eigenkleid:TooManyInputs'})")),
            "logical 1x1 1");
}

TEST(Interp, RemainderNotAsOctave) {
  Classes c;
  expectTrue(
      c,
      {
          // complex arguments of gamma functions, by their identities
          "z = [0.3+0.4i, -2.5+1i, 7-3i]; max(abs(gamma(z + 1) ./ (z .* gamma(z)) - 1)) < 1e-13",
          "z = [0.3+0.4i, -2.5+1i, 60-30i]; max(abs(exp(gammaln(z) - 0) ./ gamma(z) - 1)) < 1e-12",
          "abs(gammaln(-0.5 + 1e-9i) - (1.2655121234846454 - pi * 1i)) < 1e-8 && isreal(gamma(3)) && gammaln(3) == "
          "log(2)",
          "isa(erf(single(1 + 2i)), 'single') && isequal(erf(0.5), erf(complex(0.5, 0)))",
          "z = 3 - 2i; abs(erf(z) + erfc(z) - 1) < 1e-15 && abs(dawson(z) - sqrt(pi) / 2 * exp(-z^2) * erfi(z)) < "
          "1e-15",
          // the error stays near the tolerance, also when AbsTol decides alone
          "r = 0; for t = [1e-6 1e-8 1e-10], s = ode113(@(x, u) u + 1 - x, [-1 1], exp(-1) - 1, odeset('RelTol', t, "
          "'AbsTol', t)); r = max(r, max(abs(s.y - exp(s.x) - s.x)) / t); end, s = ode113(@(x, u) u + 1 - x, [-1 1], "
          "exp(-1) - 1, odeset('RelTol', 100 * eps, 'AbsTol', 1e5 * eps)); r < 4 && max(abs(s.y - exp(s.x) - s.x)) < 4 "
          "* 1e5 * eps",
          // variable order: far fewer calls than ode45 for small tolerances, dense output, events, both directions
          "f = @(t, y) [y(2); -y(1)]; o = odeset('RelTol', 1e-11, 'AbsTol', 1e-13); s = ode113(f, [0 10], [0; 1], o); "
          "r = "
          "ode45(f, [0 10], [0; 1], o); q = 0:0.1:10; [v, d] = deval(s, q); s.stats.nfevals < r.stats.nfevals / 5 && "
          "max(max(abs([v; d] - [sin(q); cos(q); cos(q); -sin(q)]))) < 1e-9 && strcmp(s.solver, 'ode113')",
          "[t, y, te] = ode113(@(t, y) [y(2); -y(1)], [0 9], [0; 1], odeset('Events', @(t, y) deal(y(1), 1, -1), "
          "'RelTol', "
          "1e-9, 'AbsTol', 1e-11)); abs(te - pi) < 1e-8 && t(end) == te",
          "[t, y] = ode113(@(t, y) -y, [3 1 0], exp(-3), odeset('RelTol', 1e-9, 'AbsTol', 1e-12)); isequal(t, [3; 1; "
          "0]) && "
          "max(abs(y - exp(-t))) < 1e-7",
          "[t, y] = ode113(@(t, y) -y, [0 1], 1, odeset('Mass', 2, 'RelTol', 1e-8, 'AbsTol', 1e-10)); abs(y(end) - "
          "exp(-0.5)) < 1e-7",
          // scattered data: linear functions are exact, the points are met, the cubic surface is better than the linear
          // one
          "rand('seed', 7); x = [rand(60, 1); 0; 1; 0; 1]; y = [rand(60, 1); 0; 0; 1; 1]; [a, b] = "
          "meshgrid(0.05:0.1:0.95); "
          "ok = true; for m = {'natural', 'cubic'}, e = griddata(x, y, 1 + 2 * x - 3 * y, a, b, m{1}) - (1 + 2 * a - 3 "
          "* "
          "b); g = griddata(x, y, x .* y, x, y, m{1}) - x .* y; ok = ok && max(abs([e(:); g(:)])) < 1e-10; end, ok",
          "rand('seed', 7); x = [rand(60, 1); 0; 1; 0; 1]; y = [rand(60, 1); 0; 0; 1; 1]; [a, b] = "
          "meshgrid(0.05:0.1:0.95); "
          "f = @(x, y) sin(3 * x) .* cos(2 * y); e = @(m) norm(griddata(x, y, f(x, y), a, b, m) - f(a, b)); e('cubic') "
          "< "
          "e('linear') / 3",
          "[x, y] = meshgrid(0:3); q = griddata(x, y, x + 1i * y, [1.5 0 2.2 9], [1.5 0.5 1 0], 'natural'); "
          "max(abs(q(1:3) - "
          "[1.5+1.5i 0.5i 2.2+1i])) < 1e-12 && isnan(q(4))",
          "isequal(griddatan([0 0; 1 0; 0 1; 1 1], [1; 2; 3; 4], [0.5 0.5], 'cubic'), 2.5)",
          // surfaces: closed, with the normals to the smaller values, and one vertex for a grid point with the value
          // itself
          "[X, Y, Z] = meshgrid(linspace(-1, 1, 9)); [f, v] = isosurface(X, Y, Z, X.^2 + Y.^2 + Z.^2, 0.5); s = 0; for "
          "k = "
          "1:size(f, 1), s = s + det(v(f(k, :), :)) / 6; end, abs(s + 1.3404) < 1e-4 && isequal([size(f, 1) size(v, "
          "1)], "
          "[224 114])",
          "rand('seed', 5); W = zeros(8, 9, 10); W(2:7, 2:8, 2:9) = rand(6, 7, 8); f = isosurface(W, 0.5).faces; E = "
          "[f(:, "
          "[1 2]); f(:, [2 3]); f(:, [3 1])]; n = max(E(:)); A = sparse(E(:, 1), E(:, 2), 1, n, n); nnz(A - A') == 0",
          "q = interp2([1 2 3; 4 5 6] * (1 + 2i), [0 1.5], [1 1.5], 'linear'); isnan(real(q(1))) && isnan(imag(q(1))) "
          "&& q(2) == "
          "3 + 6i",
          "abs(interp2([1 2 3], [4 5 6 7], [1 4 9] + [64; 125; 216; 343], 1.2, 4, 'cubic') - 65.44) < 1e-12",
          // the pivot threshold of the sparse factorization comes from the settings
          "A = sparse([1 4; 2 1]); spparms('piv_tol', 1); [L, U, P1] = lu(A, 'matrix'); [L, U, p] = lu(A); [a, b, P, "
          "Q] = "
          "lu(A); spparms('default'); norm(full(a * b - P * A * Q)) < 1e-14 && spparms('piv_tol') == 0.1",
          "A = [1e10 2; 3 4]; B = magic(2); [U, V, X, C, S] = gsvd(A, B); norm(U * C * X' - A) < 1e-15 * 1e11 && "
          "norm(V * S * "
          "X' - B) < 1e-13",
      });
}

// Appended elements go into the storage of the array; copies of it and other shapes stay right.
TEST(Interp, ArraysGrowInPlace) {
  Classes c;
  expectTrue(c, {
                    "x = 1:3; y = x; y(5) = 9; isequal(x, 1:3) && isequal(y, [1 2 3 0 9])",
                    "y = [1; 2]; z = y; z(4) = 7; z(end+1, 1) = 8; isequal(y, [1; 2]) && isequal(z, [1; 2; 0; 7; 8])",
                    "m = [1 2; 3 4]; k = m; m(:, end+1) = [5; 6]; m(2, 5) = 7; isequal(k, [1 2; 3 4]) && "
                    "isequal(m, [1 2 5 0 0; 3 4 6 0 7])",
                    "m(3, 1) = 8; isequal(m, [1 2 5 0 0; 3 4 6 0 7; 8 0 0 0 0])",
                    "q = [1 2; 3 4]; q(:, :, 3) = [5 6; 7 8]; q(1, 1, 2, 2) = 9; isequal(size(q), [2 2 3 2]) && "
                    "isequal(q(:)', [1 3 2 4 0 0 0 0 5 7 6 8 0 0 0 0 9 0 0 0 0 0 0 0])",
                    "q = 5; q(1, 1, 3) = 6; isequal(size(q), [1 1 3]) && isequal(q(:)', [5 0 6])",
                    "a = {1}; b = a; b{3} = 2; numel(a) == 1 && isequal(b, {1, [], 2})",
                    "s = 'ab'; s(4) = 'd'; isequal(double(s), [97 98 0 100])",
                    "t = \"a\"; t(3) = \"b\"; isequal(size(t), [1 3]) && t(3) == \"b\"",
                    "z = 1 + 2i; z(3) = 4; isequal(z, [1 + 2i, 0, 4]) && ~isreal(z)",
                    "l = true; l(3) = true; islogical(l) && isequal(l, [true false true])",
                    "u = int8(5); u(3) = 200; isa(u, 'int8') && isequal(u, int8([5 0 127]))",
                    "e = zeros(0, 3); e(2, :) = 1; isequal(e, [0 0 0; 1 1 1])",
                    "e = zeros(3, 0); e(:, 2) = 1; isequal(e, [0 1; 0 1; 0 1])",
                });
}

// Only the outermost of nested parentheses give tokens, as the language documents; GNU Octave also has inner ones.
TEST(Interp, TokensOfNestedGroups) {
  EXPECT_EQ(run("isequal(regexp('ab', '((a)|(x))(b)', 'tokens'), {{'a', 'b'}})"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(regexp('ab', '(?:(a)|(x))(b)', 'tokens'), {{'a', '', 'b'}})"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(regexp('x1y2', '(?<n>([a-z])(\\d))', 'tokenExtents'), {[1 2], [3 4]})"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(regexp('a(b', '([(]b)', 'tokens', 'once'), {'(b'})"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(regexprep('ab', '((a)(x)?)(b)', '$2$1'), 'ba')"), "logical 1x1 1");
}

// Rules of patterns that are decided, also where PCRE2 alone does something else.
TEST(Interp, RegexpRules) {
  Classes c;
  expectTrue(c, {"[a, b] = regexp('foo bar foo', 'f..', 'match', 'split', 'once'); strcmp(a, 'foo') && isequal(b, {'', "
                 "' bar foo'})",
                 "isequal(regexp('a(b)c)', '(b)(c)?\\)', 'tokens'), {{'b', ''}})",
                 "isempty(regexp(sprintf('a\\n'), 'a$')) && regexp(sprintf('a\\nb'), 'a$', 'lineanchors') == 1",
                 "isequal(regexp(sprintf('a\\nb\\n'), '^', 'lineanchors', 'emptymatch'), [1 3 5])",
                 "isempty(regexp(sprintf('a\\nb'), 'a.b', 'dotexceptnewline')) && regexp(sprintf('a\\nb'), 'a.b') == 1",
                 "isequal(regexp('aaa', 'a*?'), [1 2 3]) && isequal(regexp('ab', '|a', 'match'), {'a'})",
                 "regexp('ab', '\\u0062') == 2 && isempty(regexp(char(233), '\\w'))",
                 "isequal(fieldnames(regexp('ab', '(?<a b>b)', 'names')), {'a b'})",
                 "isequal(regexp([repmat('b', 1, 100) 'a'], '(?<=b*)a'), 101)"});
}

TEST(Interp, RegexpExtendedPatterns) {
  Classes c;
  expectTrue(
      c,
      {// A lookbehind at any place, with a length that is not constant, and with groups.
       "regexp('price 12', '\\w+ (?<=e )\\d+') == 1 && regexp('xaay ay', '\\w(?<=xa+)y') == 3",
       "isequal(regexp('xay', '(?<=x(a))y', 'tokens'), {{'a'}}) && regexp('aaab', 'a(?<=a{2,})b') == 3",
       // A lookbehind inside of a group that can be missing, and possessive quantifiers after a class.
       "s = regexp('ftp:a/b:#2', '^(?<file>[^#]+?)(?<sep>:)(?<part>(?<=:)#\\d+)?$', 'names'); isequal({s.file, s.sep, "
       "s.part}, {'ftp:a/b', ':', '#2'})",
       "s = regexp('unit_kg [3]', '(?<unit>\\w+(?<=kg|mm)) \\[(?<n>\\d)\\]', 'names'); isequal({s.unit, s.n}, "
       "{'unit_kg', '3'}) && isempty(regexp('unit_cm [3]', '(?<unit>\\w+(?<=kg|mm)) \\['))",
       "regexp('T  42', '^[TU]+[ ]*+\\d{1,2}$') == 1 && isempty(regexp('T  42', '^[TU]+[ ]*+ \\d'))",
       // Atomic groups, possessive quantifiers, backreferences by name, recursion, comments and quoted text.
       "isempty(regexp('aaa', '(?>a+)a')) && isempty(regexp('aaa', 'a++a')) && regexp('aaab', 'a++b') == 1",
       "regexp('xabab', '(?<n>ab)\\k<n>') == 2 && regexp('f((a))', '(\\((?:[^()]|(?1))*\\))') == 2",
       "regexp('ab', 'a(?#x(y)b') == 1 && regexp('a(b', '\\Q(\\E') == 2 && regexp('a(b', '[[:alpha:](]{3}') == 1",
       // Options inside of a pattern, and free spacing with a parenthesis in a comment.
       "regexp('aB', 'a(?i)b') == 1 && isempty(regexp('AB', '(?i:a)b')) && regexp('ab', ['(?x) a # (' 10 ' b']) == 1",
       // The groups of alternatives with common numbers, and of a condition.
       "isequal(regexp('aXbY', '(?|a(X)|b(Y))', 'tokens'), {{'X'}, {'Y'}})",
       "isequal(regexp('abac', '(a)(?(1)(b)|c)', 'tokens'), {{'a', 'b'}})",
       "isequal(regexp('abab', '(?:(a)|b)*', 'tokens'), {{'a'}})",
       // Letters outside of ASCII without case, also when the forms are more than two.
       "isequal(regexpi(char([963 962 931]), char(931)), 1:3) && regexpi(char(223), char(7838)) == 1",
       "isequal(regexp(char([233 97 32]), '\\p{L}'), [1 2]) && isequal(regexp(char([97 233]), '\\x{e9}'), 2)",
       // Half of a surrogate pair is one character.
       "isequal(regexp(char([55357 97 56898]), '.'), 1:3) && regexp(char([97 55357]), char(55357)) == 2",
       "isequal(double(regexprep(char([55357 97]), 'a', 'b')), [55357 98])",
       // Long texts use the just-in-time compiler, with a stack that can grow.
       "isequal(size(regexp(repmat('ab,', 1, 1e4), '(\\w)(\\w)', 'tokens')), [1 1e4])",
       "isequal(regexp(repmat('ab', 1, 1e5), '((?:a|b)*)$', 'end'), 2e5)"});
  const std::vector<std::pair<std::string, std::string>> errors = {
      {"regexp('ab', '(?<=a\\Kb)')", "Eigenkleid:regexp:invalidPattern"},
      {"regexp('ab', '\\Ca')", "Eigenkleid:regexp:invalidPattern"},
      {"regexp('ab', '(??{a})')", "Eigenkleid:regexp:invalidPattern"},
      {"regexp('ab', [repmat('(', 1, 1000) repmat(')', 1, 1000)])", "Eigenkleid:regexp:invalidPattern"},
      {"regexp('aaa', '(?R)')", "Eigenkleid:regexp:matchFailed"},
      {"regexp([repmat('a', 1, 60) 'b'], '^(a+)+$')", "Eigenkleid:regexp:matchFailed"}};
  for (const auto& [code, id] : errors)
    EXPECT_EQ(c("x = ''; try, " + code + "; catch e, x = e.identifier; end; strcmp(x, '" + id + "')"), "logical 1x1 1")
        << code;
}

// warning() lists each identifier that has a state, also one that is on while the others are off.
TEST(Interp, WarningStates) {
  Quiet q;
  q.in.eval("warning('off', 'all'); warning('on', 'a:b'); w = warning();");
  EXPECT_EQ(interp::repr(q.in.eval("isequal({w.identifier; w.state}, {'all', 'a:b'; 'off', 'on'})")), "logical 1x1 1");
  q.in.eval("warning('a:b', 'one'); warning('c:d', 'two');");
  EXPECT_EQ(q.err, "Warning: one\n");
  q.in.eval(
      "warning('on', 'all'); warning('off', 'c:d'); warning('a:b', 'three'); warning('c:d', 'four'); warning(w); "
      "warning('c:d', 'five');");
  EXPECT_EQ(q.err, "Warning: one\nWarning: three\n");
}

TEST(Interp, PagesOfText) {
  EXPECT_EQ(run("strcmp(evalc('disp(reshape(''abcdefgh'', 2, 2, 2))'), "
                "sprintf('(:,:,1) =\\n\\nac\\nbd\\n\\n(:,:,2) =\\n\\neg\\nfh\\n\\n'))"),
            "logical 1x1 1");
}

// inv and rcond agree with GNU Octave 11.3: only a pivot of zero gives Inf, other bad matrices give their computed
// inverse and a warning with RCOND, below half of the relative precision.
TEST(Interp, InverseOfNearlySingularMatrices) {
  Quiet q;
  const auto last = [&](const std::string& code) {
    q.err.clear();
    q.in.eval("lastwarn('', ''); " + code + "; [m, id] = lastwarn();");
    return q.in.eval("id").text();
  };
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  // magic(4) is exactly singular: its last pivot, and so the number and the kind of the warning, is only rounding.
  EXPECT_NE(last("x = inv(magic(4))").find("ingularMatrix"), std::string::npos) << q.err;
  yes("norm(x) > 1e15");
  EXPECT_EQ(last("x = inv(vander(1:12))"), "Eigenkleid:nearlySingularMatrix");
  EXPECT_NE(q.err.find("RCOND = "), std::string::npos) << q.err;
  yes("all(isfinite(x(:))) && rcond(vander(1:12)) > 0 && rcond(vander(1:12)) < eps");
  EXPECT_EQ(last("x = inv(hilb(12))"), "Eigenkleid:nearlySingularMatrix");
  yes("all(isfinite(x(:))) && isequal(x, x')");
  EXPECT_EQ(last("x = inv(single(hilb(8)))"), "Eigenkleid:nearlySingularMatrix");
  EXPECT_EQ(last("x = inv([1 2; 3 NaN])"), "Eigenkleid:nearlySingularMatrix");
  EXPECT_NE(q.err.find("RCOND = NaN."), std::string::npos) << q.err;
  for (const char* singular : {"zeros(3)", "ones(4)", "[1 2 3; 0 0 0; 4 5 7]", "[1 0 3; 2 0 1; 4 0 7]", "[1 1i; 1i -1]",
                               "[1 2; 3 Inf]", "single([1 2; 2 4])", "sparse([1 0; 0 0])", "sparse([1 1i; 1i -1])"}) {
    EXPECT_EQ(last("x = inv(" + std::string(singular) + ")"), "Eigenkleid:singularMatrix") << singular;
    yes("all(isinf(full(x(:))))");
  }
  for (const char* good : {"hilb(11)", "[1 1e-30; 0 0.51 * eps]", "1e-200 * eye(2)", "NaN", "Inf", "[1 2; 3 4]"})
    EXPECT_EQ(last("x = inv(" + std::string(good) + ")"), "") << good;
  EXPECT_EQ(last("x = inv([1 1e-30; 0 0.49 * eps])"), "Eigenkleid:nearlySingularMatrix");
  for (const char* complex : {"[1 1i; 1i -1 + eps]", "sparse([1 1i; 1i -1 + eps])"}) {
    EXPECT_EQ(last("x = inv(" + std::string(complex) + ")"), "Eigenkleid:nearlySingularMatrix") << complex;
    EXPECT_EQ(last("x = " + std::string(complex) + " \\ [1; 2]"), "Eigenkleid:nearlySingularMatrix") << complex;
  }
  EXPECT_EQ(last("[x, r] = inv(magic(4)); [x, s] = inv(ones(3))"), "");  // the second output replaces the warning
  yes("r >= 0 && r < eps && s == 0");
  yes("rcond(magic(4)) < eps && isa(rcond(single(ones(2))), 'single')");
  yes("isnan(rcond([1 NaN; 0 1])) && rcond([1 Inf; 0 1]) == 0");  // Octave gives 0 for NaN too
  yes("isequal(inv(pascal(12)), round(inv(pascal(12)))) && isequal(inv(diag(1:3)), diag(1 ./ (1:3)))");
}

// The warnings of a division by a singular matrix can be switched off, and lastwarn gives them.
TEST(Interp, DivisionBySingularMatrix) {
  Quiet q;
  const auto last = [&](const std::string& code) {
    q.in.eval("lastwarn(''); " + code + "; [m, id] = lastwarn();");
    return q.in.eval("id").text();
  };
  EXPECT_EQ(last("x = [1 2; 2 4] \\ [1; 2]"), "Eigenkleid:singularMatrix");
  EXPECT_EQ(q.err, "Warning: Matrix is singular to working precision.\n");
  EXPECT_EQ(last("x = [1 2] / [1 2; 2 4]"), "Eigenkleid:singularMatrix");
  EXPECT_EQ(last("x = inv([1 2; 2 4])"), "Eigenkleid:singularMatrix");
  EXPECT_EQ(last("x = [1 1; 1 1 + 4e-16] \\ [1; 2]"), "Eigenkleid:nearlySingularMatrix");
  EXPECT_NE(q.err.find("RCOND = 1.110"), std::string::npos) << q.err;
  EXPECT_EQ(last("x = single([1 1; 1 1 + 3e-7]) \\ [1; 2]"), "Eigenkleid:nearlySingularMatrix");
  EXPECT_EQ(last("x = [1 2; 3 5] \\ [1; 2]"), "");
  // Dense and sparse matrices warn by the same rule. GNU Octave does not warn for these sparse matrices.
  // Rounding decides which of the two warnings an exactly singular matrix such as magic(4) gives.
  for (const char* m : {"[1 2 3; 4 5 6; 7 8 9]", "magic(4)", "[1 1; 1 1 + 2.3e-16]", "[1 1i; 1i -1 + 2e-16]"})
    for (const char* form : {"A \\ b", "sparse(A) \\ b", "sparse(A) \\ sparse(b)", "b' / A", "b' / sparse(A)"}) {
      const std::string id = last(std::string("A = ") + m + "; b = ones(size(A, 1), 1); x = " + form);
      EXPECT_NE(id.find("ingularMatrix"), std::string::npos) << m << " " << form;
    }
  EXPECT_EQ(last("x = sparse([1 1; 1 1 + 4e-16]) \\ [1; 2]"), "Eigenkleid:nearlySingularMatrix");
  EXPECT_EQ(last("x = sparse([1 1; 1 1]) \\ [1; 2]"), "Eigenkleid:singularMatrix");
  EXPECT_EQ(last("x = sparse([1 2; 3 5]) \\ [1; 2]; y = sparse(0, 0) \\ zeros(0, 1)"), "");
  EXPECT_EQ(last("x = [1 2; 3 5; 1 1] \\ [1; 2; 3]"), "");
  // Packages read NaN or Inf in the solution as a system without a solution; GNU Octave gives a finite solution.
  for (const char* m : {"[1 2; 2 4]", "[1 2 3; 0 0 4; 0 0 5]", "ones(2)"})
    for (const char* form : {"A \\ b", "sparse(A) \\ b"}) {
      EXPECT_EQ(last(std::string("A = ") + m + "; b = ones(size(A, 1), 1); x = " + form), "Eigenkleid:singularMatrix");
      EXPECT_EQ(q.in.eval("~all(isfinite(x))").scalarDouble(), 1) << m << " " << form;
    }
  // A matrix that is not square and does not have full rank.
  for (const char* m : {"[1 1; 1 1; 1 1]", "[1 2 3; 2 4 6]", "sparse([1 1; 1 1; 1 1])", "zeros(2, 3)",
                        "[1 2 3; 4 5 6; 7 8 9; 10 11 12]"}) {
    EXPECT_EQ(last(std::string("A = ") + m + "; b = (1:size(A, 1))'; x = A \\ b;"), "Eigenkleid:rankDeficientMatrix")
        << m;
    EXPECT_EQ(q.in.eval("all(isfinite(x))").scalarDouble(), 1) << m;
  }
  EXPECT_EQ(last("x = zeros(0, 2) \\ zeros(0, 1); y = [1 2 3; 4 5 6] \\ [1; 2]"), "");
  EXPECT_EQ(last("x = [1 2; 2 4] / 2; y = zeros(0) \\ zeros(0, 1)"), "");
  q.err.clear();
  q.in.eval("warning('off', 'Eigenkleid:singularMatrix'); x = [1 2; 2 4] \\ [1; 2];");
  EXPECT_EQ(q.err, "");
  q.in.eval("x = sparse([1 1; 1 1 + 4e-16]) \\ [1; 2]; x = ones(3, 2) \\ ones(3, 1);");
  EXPECT_NE(q.err.find("close to singular"), std::string::npos) << q.err;
  EXPECT_NE(q.err.find("full rank. Rank = 1."), std::string::npos) << q.err;
  q.err.clear();
  Eigenkleid::setErrorPrefix("Name");
  q.in.eval(
      "warning('off', 'Name:nearlySingularMatrix'); warning('off', 'Name:rankDeficientMatrix'); "
      "x = sparse([1 1; 1 1 + 4e-16]) \\ [1; 2]; x = ones(3, 2) \\ ones(3, 1);");
  Eigenkleid::setErrorPrefix("Eigenkleid");
  EXPECT_EQ(q.err, "");
}

// Beside arrays with elements, an empty matrix of another size is left out with a warning. GNU Octave gives an error.
// As in GNU Octave, the first of the empty arrays gives the class.
TEST(Interp, JoinsOfEmptyArraysWithEmptyStructures) {
  Quiet q;
  EXPECT_EQ(interp::repr(q.in.eval("[[], struct([])]")), "double 0x0");
  EXPECT_EQ(interp::repr(q.in.eval("[[]; struct('a', {})]")), "double 0x0");
  EXPECT_EQ(interp::repr(q.in.eval("x = [struct([]), []]; {class(x), size(x)}")),
            interp::repr(q.in.eval("{'struct', [0 0]}")));
  EXPECT_EQ(interp::repr(q.in.eval("s = []; s = [s, struct([])]; s = [s, struct('a', 1)]; s.a")), "double 1x1 1");
}

TEST(Interp, JoinsWithEmptyArraysOfOtherSizes) {
  Quiet q;
  const auto check = [&](const std::string& code, const std::string& same, const std::string& id) {
    q.in.eval("lastwarn('', ''); x = " + code + "; [m, id] = lastwarn();");
    EXPECT_EQ(interp::repr(q.in.eval("isequal(x, " + same + ")")), "logical 1x1 1") << code;
    EXPECT_EQ(q.in.eval("id").text(), id) << code;
  };
  const std::string row = "ones(1, 5)", column = "ones(5, 1)", warns = "Eigenkleid:catenate:emptySize";
  for (const char* e : {"zeros(0, 3)", "sparse(0, 3)", "zeros(3, 0)", "single(zeros(0, 3))", "true(0, 3)"}) {
    const std::string s = e;
    check("[" + row + "; " + s + "]", row, warns);
    check("[" + s + "; sparse(" + row + ")]", row, warns);
    check("vertcat(" + row + ", " + s + ")", row, warns);
    check("cat(1, " + s + ", " + row + ")", row, warns);
    check("[" + column + ", " + s + "]", column, warns);
    check("[sparse(" + column + "), " + s + "]", column, warns);
  }
  check("[{1, 2}; cell(0, 3)]", "{1, 2}", warns);
  check("[{1; 2}, cell(3, 0)]", "{1; 2}", warns);
  // Without a warning: a size that agrees, and empty arrays that Octave leaves out too.
  for (const char* e : {"[]", "zeros(0, 5)", "zeros(1, 0)", "zeros(0, 1)", "sparse(0, 5)"})
    check("[" + row + "; " + e + "]", row, "");
  check("['ab'; zeros(0, 3)]", "'ab'", "");
  for (const char* bad : {"[zeros(0, 3); zeros(0, 5)]", "[ones(1, 5); zeros(0, 3, 2)]", "[ones(1, 5); ones(1, 3)]",
                          "[struct('a', {1, 2}); zeros(0, 3)]"})
    EXPECT_THROW(q.in.eval(bad), Eigenkleid::Error) << bad;
  EXPECT_EQ(interp::repr(q.in.eval("isa([single(ones(1, 5)); zeros(0, 3)], 'single')")), "logical 1x1 1");
}

// Behavior that differs from GNU Octave: a parenthesis without a partner is a character in a pattern, matrices are
// lists of numbers for meshgrid, and fields is another name of fieldnames.
TEST(Interp, FormsThatPackagesUse) {
  Classes c;
  expectTrue(
      c, {"regexp('a(b', '(') == 2 && regexp('a)b', ')') == 2 && strcmp(regexp('ab(', 'b(', 'match'), 'b(')",
          "strcmp(regexprep('f(x)', '(x)', 'y'), 'f(y)') && regexp('a(b', '[(]') == 2",
          "[a, b] = meshgrid([1 2; 3 4], [5 6 7]); isequal(a(2, :), [1 3 2 4]) && isequal(b(:, 1), [5; 6; 7])",
          "isequal(fields(struct('a', 1, 'b', 2)), {'a'; 'b'})", "isempty(evalc('lastwarn(''a''); lasterr(''b'')'))"});
}

// A graphics handle has a number, which stands for it in arrays of doubles.
TEST(Interp, HandlesAsNumbers) {
  Classes c;
  expectTrue(
      c, {"f = figure(7); h = zeros(1, 2); h(1) = plot(1:3); hold on; h(2) = plot(4:6); isa(h, 'double') && "
          "all(ishandle(h))",
          "hold off; p = plot(1:3); h = zeros(1, 1); h(1) = p; set(h, 'LineWidth', 4); get(p, 'LineWidth') == 4",
          "get(h(1), 'LineWidth') == 4 && double(p) == h(1) && double(f) == 7 && ~ishandle(double(p) + 1000)",
          "x = get(plot(2, [1 2 3]), 'YData'); iscell(x) && isequal(x, {1; 2; 3})",
          "h = surfc(peaks(8)); strcmp(get(h(1), 'Type'), 'surface') && strcmp(get(h(2), 'Type'), 'contour')",
          "h = meshc(peaks(8)); numel(h) == 2 && ~ishold",
          "h = waterfall(peaks(8)); z = get(h, 'ZData'); isequal(size(z), [8 10]) && isequal(z(:, 2:9), peaks(8)) && "
          "all(z(:, [1 10]) == min(z(:)), 'all') && strcmp(get(h, 'MeshStyle'), 'row')",
          "isequal(get(h, 'XData'), [1 1:8 8]) && isequal(get(gca, 'View'), [-37.5 30]) && strcmp(get(mesh(peaks(5)), "
          "'MeshStyle'), 'both')",
          "[x, y] = meshgrid(1:4, 5:7); h = waterfall(gca, x, y, x + y, x .* y, 'LineWidth', 2, 'FaceAlpha', 0.5); "
          "isequal(get(h, 'YData'), repmat((5:7)', 1, 6)) && isequal(get(h, 'CData'), (5:7)' .* [1 1:4 4]) && "
          "get(h, 'LineWidth') == 2",
          "comet(1:4, 2:5); isequal(get(get(gca, 'Children'), 'YData'), 2:5)",
          "comet3(1:4, 2:5, 3:6); isequal(get(get(gca, 'Children'), 'ZData'), 3:6)",
          "[~, h] = contour(peaks(8), 'LineColor', [0 0 1]); isequal(get(h, 'EdgeColor'), [0 0 1])"});
}

// Functions for text that GNU Octave does not have.
TEST(Interp, ConversionsOfText) {
  Classes c;
  expectTrue(
      c, {"ischar(convertStringsToChars(\"ab\")) && isequal(convertStringsToChars([\"a\" \"bc\"]), {'a', 'bc'})",
          "[a, b] = convertStringsToChars(\"x\", 5); strcmp(a, 'x') && ischar(a) && b == 5",
          "[a, b, d] = convertCharsToStrings('x', {'a', 'bc'}, 5); isequal(a, \"x\") && isstring(a) && isequal(b, "
          "[\"a\" \"bc\"]) && isstring(b) && d == 5",
          "q = convertContainedStringsToChars({\"a\", struct('f', \"b\"), 3}); ischar(q{1}) && ischar(q{2}.f) && q{3} "
          "== 3",
          "isStringScalar(\"a\") && ~isStringScalar('a') && ~isStringScalar([\"a\" \"b\"]) && ~isStringScalar(1)",
          "strcmp(append('a ', 'b'), 'a b') && ischar(append('a ', 'b'))",
          "isequal(append({'a ', 'b'}, 'c'), {'a c', 'bc'}) && isstring(append('a', \"b\")) && append('a', \"b\") == "
          "\"ab\"",
          "isequal(append([\"a\" \"b\"], '-', {'x', 'y'}), [\"a-x\" \"b-y\"])",
          "isequal(struct2array(struct('a', 1, 'b', [2 3])), [1 2 3])", "error([]); true",
          "strcmp(int2str(uint64(18446744073709551615)), '18446744073709551615')",  // Octave rounds it
          "mustBeFolder(pwd); true"});
  EXPECT_EQ(c("mustBeFolder('el_no_folder')"), "error Eigenkleid:validators:mustBeFolder");
  EXPECT_EQ(c("mustBeFile(pwd)"), "error Eigenkleid:validators:mustBeFile");
  EXPECT_EQ(c("append(1, 'a')").substr(0, 5), "error");
}

// A small number in a structure or a cell array does not look like 0.
TEST(Interp, SmallNumbersInStructuresAndCells) {
  Quiet q;
  q.in.eval("s.a = 1.1221e-08; s.b = -2e-5; s.c = 0.25; s.d = 0; s");
  EXPECT_EQ(q.out, "s =\n\n  struct with fields:\n\n    a: 1.1221e-08\n    b: -2.0000e-05\n    c: 0.25\n    d: 0\n\n");
  q.out.clear();
  q.in.eval("c = {1e-9, 1}");
  EXPECT_EQ(q.out, "c =\n\n  1×2 cell array\n\n    {[1.0000e-09]}    {[1]}\n\n");
}

}  // namespace

// What the corpus cannot compare with Octave 11.3: containers.Map.empty, and a key as the subscripts of subsasgn, which
// JSONLab uses.
TEST(Interp, MapsWithoutEntriesAndKeysAsSubscripts) {
  Classes c;
  expectTrue(
      c, {
             "m = containers.Map.empty(); isa(m, 'containers.Map') && m.Count == 0 && isequal(size(m), [0 1]) && "
             "isempty(m)",
             "n = containers.Map.empty(0, 1); m('a') = 1; m.Count == 1 && n.Count == 0",
             "m = containers.Map({'a', 'b'}, {1, 2}); c = {m}; c{1} = subsasgn(c{1}, struct('type', '()', 'subs', "
             "'d'), 4); m('d') == 4 && subsref(m, struct('type', '()', 'subs', 'a')) == 1",
             "x = [{m}, {1}]; y = [m, {}]; iscell(x) && iscell(y) && y{1}.Count == 3",
             "f = [tempname '.mat']; m = containers.Map(int32([5 7]), {1, 2}); save(f, 'm'); w = load(f); delete(f); "
             "strcmp(w.m.KeyType, 'int32') && w.m(7) == 2 && length(w.m) == 2",
         });
  EXPECT_EQ(c("containers.Map.empty(2, 3)"), "error Eigenkleid:class:emptyMustBeZero");
  EXPECT_EQ(c("containers.Map.empty(0, 0)"), "error Eigenkleid:Containers:Map:emptySize");
  EXPECT_EQ(c("subsref(magic(3), struct('type', '()', 'subs', 1))"), "error Eigenkleid:subsref:badSubs");
}

// Octave has no strings. The errors and the texts are those of RunMat, and that a number becomes text in a string array
// is the behavior of the package datatypes for Octave.
TEST(Interp, TextsInAssignmentsToElements) {
  Classes c;
  for (const char* code :
       {"x = [1 2]; x([1 2]) = \"z\";", "x = [1 2]; x(1) = \"5\";", "x = [1 2; 3 4]; x(:, 1) = \"z\";",
        "x = [1+2i 3]; x(1) = \"z\";", "x = [true false]; x(1) = \"1\";", "x = int8([1 2]); x(1) = \"7\";",
        "x = single(1); x(2) = \"7\";", "s.a = [1 2]; s.a(1) = \"7\";", "x = [\"a\", \"b\"]; x(1) = {[1 2]};"})
    EXPECT_EQ(c(code), "error Eigenkleid:invalidConversion") << code;
  EXPECT_EQ(c("x = 'abc'; x(1) = \"de\";"), "error Eigenkleid:index:lhsrhsmismatch");
  expectTrue(c, {
                    "x = [\"a\", \"b\"]; x(1) = 5; x(3) = true; isequal(x, [\"5\", \"b\", \"1\"])",
                    "x = [\"a\", \"b\"]; x(1) = 'cc'; isequal(x, [\"cc\", \"b\"])",
                    "x = [\"a\", \"b\"]; x(1:2) = {'q', \"r\"}; isequal(x, [\"q\", \"r\"])",
                    "x = [\"a\", \"b\"]; x(1) = {'q'}; x(2) = []; isequal(x, \"q\")",
                    "x = 'abc'; x(1) = \"d\"; ischar(x) && strcmp(x, 'dbc')",
                    "x = 'abc'; x([1 3]) = \"d\"; strcmp(x, 'dbd')",
                    // An array without elements takes the class of the value.
                    "x = []; x(2, 1) = \"a\"; isstring(x) && x(2) == \"a\"",
                    "isequal([1 \"z\"], [\"1\", \"z\"])",
                });
}

// Octave has no complex integers: the values follow RunMat. Its tests and its answers show no arithmetic for them.
TEST(Interp, ComplexIntegers) {
  Classes c;
  const std::string z = "z = complex(int8([1 2; 3 4]), int8([5 -6; 7 -128])); ";
  EXPECT_EQ(c(z + "z(2, 1)"), "int8c 1x1 3,7");
  std::vector<std::string> cases = {
      "isa(z, 'int8') && isinteger(z) && isnumeric(z) && ~isreal(z) && isequal(size(z), [2 2])",
      "isequal(real(z), int8([1 2; 3 4])) && isequal(imag(z), int8([5 -6; 7 -128])) && isa(imag(z), 'int8')",
      // The conjugate saturates, and complex integers saturate and round as real ones do.
      "imag(conj(z(4))) == 127 && imag(conj(complex(uint8(1), uint8(2)))) == 0",
      "isequal(int8(1.5 + 2.5i), complex(int8(2), int8(3))) && isequal(complex(int8([1 2]), 300), int8([1 2] + 127i))",
      "isequal(double(z), [1+5i 2-6i; 3+7i 4-128i]) && isa(single(z), 'single') && isequal(int16(z), z)",
      "isequal(z', conj(z).') && isequal(size(cat(3, z, z)), [2 2 2])",
      "isequal(z.', [z(1, :).', z(2, :).']) && isequal(z(:, end), complex(int8([2; 4]), int8([-6; -128])))",
      "isequal(z == z.', logical(eye(2))) && all(all(z ~= 1)) && isequal(z == double(z), true(2)) && ~isequal(z, 1)",
      // < and > compare the real parts.
      "isequal(z < 3, [true true; false false]) && isequal(find(z), (1:4)') && nnz(z) == 4 && all(z(:)) && any(z(1))",
      "y = [z(1) 2.6]; isa(y, 'int8') && isequal(y, complex(int8([1 3]), int8([5 0])))",
      "y = int8([1 2 3]); y(2) = z(1); isequal(y, complex(int8([1 1 3]), int8([0 5 0])))",
      "y = z; y(4, 3) = 1; isequal(size(y), [4 3]) && y(4, 3) == 1 && y(4, 1) == 0 && ~isreal(y)",
      "y = z; y(:, 1) = []; isequal(y, z(:, 2)) && isequal(repmat(z, 1, 2), [z z]) && isequal(cat(3, z, z), z(:, :, [1 "
      "1]))",
      "isequal(cell2mat({z; z}), [z; z]) && isequal(reshape(z, 1, []), z(:).') && isequal(zeros(2, 'like', z), "
      "zeros(2))",
      "isequal(sort(complex(int8([4 1 7 8]), int8([7 8 4 1]))), complex(int8([8 7 4 1]), int8([1 4 7 8])))",
      "isequal(unique([z(:); z(1)]), sort(z(:))) && issorted(sort(z(:))) && ~issorted(flipud(sort(z(:))))",
      "strcmp(sprintf('%d,', z), '1,3,2,4,') && strcmp(mat2str(z), '[1+5i 2-6i;3+7i 4-128i]')",
      "[m, k] = max(z(:)); m == z(4) && k == 4 && min(z(:)) == z(1)",
      "isreal(complex(int8(1), int8(0))) == false && isreal(int8(3))"};
  for (const std::string& code : cases) EXPECT_EQ(c(z + code), "logical 1x1 1") << code;
  expectTrue(c, {
                    // Exact above 2^53 and above 2^64.
                    "m = intmax('uint64'); [s, k] = sort(complex([m m-1 0], [uint64(0) uint64(1) m])); "
                    "isequal(k, [2 1 3]) && real(s(1)) == m - 1 && issorted(s)",
                    "m = intmax('int64'); x = complex(m, int64(1)); x ~= complex(m - 1, int64(1)) && ~isequal(x, "
                    "complex(m, int64(0))) && real(x) == m",
                    "x = complex(uint64([2; 1]), uint64([0; 9])); [s, k] = sortrows(x, -1); isequal(k, [2; 1]) && "
                    "issortedrows(x) && ~issortedrows(s) && issortedrows([1 2; 1 3]) && issortedrows([2 1; 1 1], -1)",
                });
  for (const char* code :
       {"z + 1;", "z * 2;", "abs(z);", "sum(z);", "max(z, 2);", "char(z);", "cumsum(z);", "typecast(z(1), 'int16');"})
    EXPECT_EQ(c(z + code), "error Eigenkleid:complexInteger:notSupported") << code;
  for (const char* code : {"-z;", "logical(z);", "bitand(z, z);"}) EXPECT_EQ(c(z + code).substr(0, 5), "error") << code;
  EXPECT_EQ(c("complex(int8(1), int16(1))"), "error Eigenkleid:complex:mixedClasses");
  EXPECT_EQ(c("complex(int8([1 2]), int8([1 2 3]))"), "error Eigenkleid:dimagree");
}

TEST(Interp, ComplexIntegersInFiles) {
  Classes c;
  expectTrue(
      c,
      {"f = [tempname '.mat']; ok = true; for n = {'int8', 'uint8', 'int16', 'uint16', 'int32', 'uint32', 'int64', "
       "'uint64'}; x = complex([intmax(n{1}) intmin(n{1}) 3], cast([1 2 3], n{1})); y = {x, x(1)}; save(f, 'x', 'y'); "
       "s = load(f); ok = ok && isequal(s.x, x) && isa(s.x, n{1}) && isequal(s.y, y); end; delete(f); ok"});
}

// Behavior that the tests of JSONLab need. RunMat has the same for fwrite, and Octave for the other two that it knows,
// cell2struct and the escape sequence.
TEST(Interp, SmallRulesThatPackagesNeed) {
  Classes c;
  expectTrue(
      c, {
             // The precision uint8 writes the codes of characters; char writes text.
             "f = tempname; h = fopen(f, 'w'); n = fwrite(h, char([97 240 8364])); fclose(h); h = fopen(f); x = "
             "fread(h, Inf)'; fclose(h); n == 3 && isequal(x, [97 240 255])",
             "h = fopen(f, 'w'); fwrite(h, char(233), 'char'); fclose(h); h = fopen(f); x = fread(h, Inf)'; fclose(h); "
             "delete(f); isequal(x, [195 169])",
             "s = cell2struct({1; 2; 3}, {'a'; 'b'; 'a'}, 1); isequal(s, struct('a', 3, 'b', 2))",
             "isequal(double(sprintf('\\\"')), 34)",
             "s = [\"ab\", \"c\"]; ischar(s{1}) && strcmp(s{2}, 'c') && s{1}(2) == 'b'",
             "[p, q] = s{:}; s{2} = 'zz'; strcmp(q, 'c') && isequal(s, [\"ab\", \"zz\"])",
             "isequal(fieldnames(table([1; 2], [3; 4], 'VariableNames', {'x', 'y'})), {'x'; 'y'; 'Properties'})",
             "t = table({'p', 'q'}, {'r', 's'}, 'variablenames', {'x', 'y'}); isequal(t.y, {'r', 's'})",
             "s = structfun(@(x) x * 2, struct('p', 1, 'q', [1 2]), 'UniformOutput', false); isequal(s, struct('p', 2, "
             "'q', [2 4]))",
             "d = dictionary([\"a\", \"b\"], [1 2]); [k, v] = types(d); k == \"string\" && v == \"double\" && "
             "strcmp(d.types, "
             "'string')",
         });
}

TEST(Interp, RethrowKeepsTheStack) {
  Classes c;
  c("function el_t_inner, error('q:r', 'x'); end");
  c("function el_t_outer, el_t_inner; end");
  expectTrue(c, {
                    "try, el_t_outer; catch e, end; try, rethrow(e); catch f, end; numel(e.stack) == 2 && "
                    "isequal(f.stack, e.stack) && strcmp(f.identifier, 'q:r')",
                    "s = lasterror(); try, rethrow(s); catch, end; isequal(lasterror(), s) && numel(s.stack) == 2",
                    // Without a usable stack, the error has the functions that run at the call.
                    "try, rethrow(struct('message', 'm', 'identifier', 'a:b')); catch f, end; isempty(f.stack)",
                    "try, rethrow(struct('message', 'm', 'identifier', 'a:b', 'stack', 5)); catch f, end; "
                    "isempty(f.stack)",
                });
}

// JSONLab writes objects of any class as bytes, and reads the properties of dates by their names.
TEST(Interp, ObjectsAsBytesAndTimeSeries) {
  Classes c;
  expectTrue(c,
             {
                 "b = getByteStreamFromArray({1, 'a'}); isa(b, 'uint8') && isrow(b) && "
                 "isequal(getArrayFromByteStream(b), {1, 'a'})",
                 "d = datetime(2024, 1, 2:3); isequal(getArrayFromByteStream(getByteStreamFromArray(d)), d)",
                 "p = properties(d); iscellstr(p) && all(ismember({'Year', 'Month', 'Second', 'Format'}, p)) && "
                 "isequal(properties(seconds(1)), {'Format'}) && isempty(properties(5))",
                 "t = timeseries([4 5 6]'); isequal(t.Data, [4; 5; 6]) && isequal(t.Time, [0; 1; 2]) && "
                 "t.TimeInfo.isUniform && t.TimeInfo.Increment == 1 && t.Length == 3",
                 "t = timeseries([4; 5; 6], [3 0 1], 'Name', 'v'); isequal(t.Data, [5; 6; 4]) && isequal(t.Time, [0; "
                 "1; 3]) && ~t.TimeInfo.isUniform && strcmp(t.Name, 'v')",
                 "t = timeseries(reshape(1:3, 1, 1, 3)); isequal(size(t.Data), [1 1 3]) && t.Length == 3",
             });
  EXPECT_EQ(c("getArrayFromByteStream(uint8(1:9))").substr(0, 5), "error");
  EXPECT_EQ(c("timeseries([1; 2; 3], [0 1])").substr(0, 5), "error");
}

// Octave 11.3 gives these orders: each function in a target runs one time, before the right side.
TEST(Interp, FunctionsInTargetsRunOnce) {
  Classes c;
  c("function r = nm(v, k)\n  global trace; trace = trace * 10 + k; r = v;\nend\n"
    "function varargout = mk()\n  global trace; trace = trace * 10 + 9; varargout = {7, 8, 9};\nend\n"
    "global trace\n");
  expectTrue(
      c,
      {
          "s = struct('v', {1, 2}); trace = 0; [s(nm([1 2], 1)).v] = mk(); trace == 19 && isequal([s.v], [7 8])",
          "trace = 0; [s.(nm('v', 1))] = mk(); trace == 19 && isequal([s.v], [7 8])",
          "o = struct('in', {struct('v', {1, 2})}); trace = 0; [o.(nm('in', 1)).(nm('v', 2))] = mk(); trace == 129 && "
          "isequal([o.in.v], [7 8])",
          "clear z; trace = 0; [z(nm(2, 1)).(nm('v', 2)), q(nm(3, 3))] = mk(); trace == 1239 && isequal(size(z), [1 "
          "2]) && z(2).v == 7 && isequal(q, [0 0 8])",
          "c = {1, 2, 3}; trace = 0; [c{nm(1, 1):end}] = mk(); trace == 19 && isequal(c, {7, 8, 9})",
          "m = zeros(2, 3); trace = 0; [m(nm(2, 1), :), k] = mk(); trace == 19 && isequal(m, [0 0 0; 7 7 7]) && k == 8",
          "n = {1}; trace = 0; [n{nm([], 1)}, k] = mk(); trace == 19 && isequal(n, {1}) && k == 7",
          "s = struct('a', {{0, 0}}); [s.a{nm([true true], 1)}] = mk(); isequal(s.a, {7, 8})",
          "M = containers.Map(); [M(nm('k', 1)), k] = mk(); M('k') == 7 && k == 8",
      });
}

TEST(Interp, MustBeAAcceptsGroupsOfClasses) {
  Classes c;
  EXPECT_EQ(c("mustBeA(1, 'numeric'); mustBeA(single(1), {'char', 'float'}); mustBeA(int8(1), \"integer\"); 5"),
            "double 1x1 5");
  EXPECT_EQ(c("mustBeA('a', 'numeric')").substr(0, 5), "error");
  EXPECT_EQ(c("mustBeA(1, {'integer', 'char'})").substr(0, 5), "error");
}

// GNU Octave 11.3 takes these texts for eval with an output; the first one is the usual form.
TEST(Interp, EvalOfOneStatementWithOutput) {
  Classes c;
  expectTrue(c, {
                    "x = eval('3;'); x == 3",
                    "x = eval(sprintf('3;\\n')); x == 3",
                    "x = eval(sprintf('3 %% c\\n')); x == 3",
                    "x = eval(sprintf('[1 ...\\n 2];\\n')); isequal(x, [1 2])",
                    "x = eval(sprintf('\\n3')); x == 3",
                    "f = eval('@(x) x + 1;'); f(1) == 2",
                });
  EXPECT_EQ(c("x = eval('3; 4');").substr(0, 5), "error");
  EXPECT_EQ(c("x = eval('y = 3;');").substr(0, 5), "error");
  EXPECT_EQ(c("x = eval(';3');").substr(0, 5), "error");
}

TEST(Interp, FieldOfAnEmptyCellMakesAStructure) {
  EXPECT_EQ(run("o = {}; o.a = 1; isstruct(o) && o.a == 1"), "logical 1x1 1");
  EXPECT_EQ(run("o = {1}; o.a = 1;").substr(0, 5), "error");
  EXPECT_EQ(run("isempty(nargoutchk(2, 2, 2)) && ischar(nargoutchk(2, 2, 1)) && ~isempty(nargoutchk(0, 1, 2))"),
            "logical 1x1 1");
}

// CORA calls the methods of a superclass in this form too.
TEST(Interp, SuperclassMethodsAfterADot) {
  Classes c;
  c("classdef ElBase\n  methods\n    function [r, s] = f(o, x), r = x + 1; s = class(o); end\n    function r = g(o), r "
    "= 7; "
    "end\n  end\nend\n"
    "classdef ElDer < ElBase\n  methods\n    function [r, s] = f(o, x), [r, s] = o.f@ElBase(x); r = 10 * r; end\n"
    "    function r = g(o), r = o.g@ElBase() + 1; end\n    function r = h(o), t = {o}; r = t{1}.f@ElBase(1) + "
    "g@ElBase(o); end\n  end\nend\n");
  expectTrue(c, {
                    "o = ElDer(); [r, s] = o.f(1); r == 20 && strcmp(s, 'ElDer')",
                    "o.g() == 8 && o.h() == 9",
                });
}
