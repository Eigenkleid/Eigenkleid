// Interpreter<Config>: numeric functions, sparse matrices and charts, where the corpus cannot check them.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

#ifdef EIGENKLEID_EXTERN_TEMPLATES
EIGENKLEID_EXTERN_INTERPRETER(Eigenkleid::MinimalConfig)
#endif

namespace {

// Statistics: results that differ from GNU Octave 11.3 on purpose.
TEST(Interp, StatisticsNotAsOctave) {
  EXPECT_EQ(run("var(ones(0, 3))"), "double 1x3 NaN NaN NaN");
  EXPECT_EQ(run("var([true false])"), "double 1x1 0.5");
  EXPECT_EQ(run("median(uint8([4 5]), 'default')"), "double 1x1 4.5");
  EXPECT_EQ(run("[m, f] = mode(reshape([1 1 2 2 3 3 3 4], 2, 2, 2), [1 3]); f"), "double 1x2 2 2");
  EXPECT_EQ(run("mode([true true false])"), "logical 1x1 1");
  EXPECT_EQ(run("mode('hello')"), "char 1x1 108");
  EXPECT_EQ(run("mad(int8([1 2 6]))"), "double 1x1 2");
  EXPECT_EQ(run("moment(int8([1 2 3 6]), 2)"), "double 1x1 3.5");
  EXPECT_EQ(run("range([1 2 3], 1.5)"), "error");
  EXPECT_EQ(run("skewness([])"), "double 1x1 NaN");
  EXPECT_EQ(run("kurtosis([])"), "double 1x1 NaN");
  EXPECT_EQ(run("zscore([1 NaN 3 2], 'omitnan')"), "double 1x4 -1 NaN 1 0");
  EXPECT_EQ(run("normalize([1 -2; 6 8], 'scale', [2 4])"), "double 2x2 0.5 3 -0.5 2");
  EXPECT_EQ(run("normalize([3 NaN 4], 'norm') * 5"), "double 1x3 3 NaN 4");
  EXPECT_EQ(run("corrcoef([1 1 1], [1 2 3])"), "double 2x2 NaN NaN NaN 1");
  EXPECT_EQ(run("class(corrcoef(single([1 2 4]), [1 5 2]))"), "char 1x6 115 105 110 103 108 101");
  EXPECT_EQ(run("corrcoef({1})"), "error");
  EXPECT_EQ(run("[r, s] = corrcov([4 2; 2 9]); s"), "double 2x1 2 3");
  EXPECT_EQ(run("movfun(@(x) norm(x), [3 4 0], 2)"), "double 1x3 3 5 4");
  EXPECT_EQ(run("movmin(int8([5 9 4]), 3, 'Endpoints', 'fill')"), "int8 1x3 5 4 4");
  EXPECT_EQ(run("[r, p] = corrcoef([1 2 3 4], [2 4 6 8]); p"), "double 2x2 1 0 0 1");
  EXPECT_EQ(run("rescale([1 2 5], 'inputmin', 3, 'inputmax', 2)"), "error");
  EXPECT_EQ(run("try, quantile(1:3, 2.5); catch e, r = strcmp(e.identifier, 'Eigenkleid:quantile:badInput'); end; r"),
            "logical 1x1 1");
}

// The optimizers and the graphics functions have helpers with different names.
TEST(Interp, AngleOfNaN) {
  EXPECT_EQ(run("isnan(angle([NaN -NaN complex(NaN, 0)]))"), "logical 1x3 1 1 1");
  EXPECT_EQ(run("[isnan(angle(single(-NaN))) isnan(full(angle(sparse(-NaN)))) angle(-2) == pi angle(2)]"),
            "double 1x4 1 1 1 0");
}

TEST(Interp, HessianMultiplyFunction) {
  EXPECT_EQ(run("o = optimoptions('fminunc', 'Algorithm', 'trust-region', 'SpecifyObjectiveGradient', true, "
                "'HessianMultiplyFcn', @(H, v) H * v, 'HessianFcn', 'objective', 'Display', 'off'); "
                "x = fminunc(@(x) deal(sum((x - 1).^2), 2 * (x - 1), 2 * eye(2)), [3; 4], o); max(abs(x - 1)) < 1e-6"),
            "logical 1x1 1");
}

// Core numeric functions: results that differ from GNU Octave 11.3 on purpose. The bit functions follow the test suite
// of the next Octave version, where a double stands for an integer of class uint64 or of the given class.
TEST(Interp, NumericNotAsOctave) {
  EXPECT_EQ(run("bitand(-1, 3)"), "error");
  EXPECT_EQ(run("bitand(2^64, 1)"), "error");
  EXPECT_EQ(run("bitxor(-5, 3, 'int8')"), "double 1x1 -8");
  EXPECT_EQ(run("bitshift(int8([-1 -3]), [0 -1], 4)"), "int8 1x2 15 14");
  EXPECT_EQ(run("bitshift(1, [53 60 64]) == [2^53 2^60 0]"), "logical 1x3 1 1 1");
  EXPECT_EQ(run("bitshift(10, 1, 65)"), "error");
  EXPECT_EQ(run("bitshift(int8(-128), -100)"), "int8 1x1 -1");
  EXPECT_EQ(run("bitshift(-8, 1, 'int8')"), "double 1x1 -16");
  EXPECT_EQ(run("bitcmp(int8([-16 -1 16]), 4)"), "int8 1x3 15 0 15");
  EXPECT_EQ(run("[bitcmp(127, 8, 'int8') bitcmp(64, 'uint8')]"), "double 1x2 -128 191");
  EXPECT_EQ(run("bitcmp(single(1))"), "error");
  EXPECT_EQ(run("bitcmp(1.5)"), "error");
  EXPECT_EQ(run("bitget(intmin('int8'), 8:-1:1)"), "int8 1x8 1 0 0 0 0 0 0 0");
  EXPECT_EQ(run("bitget(-29, 8:-1:1, 'int8')"), "double 1x8 1 1 1 0 0 0 1 1");
  EXPECT_EQ(run("bitget(2^63, 64)"), "double 1x1 1");
  EXPECT_EQ(run("bitset(-29, [1 2], [1 0], 'int8')"), "double 1x2 -29 -31");
  EXPECT_EQ(run("bitset(uint8(0), 8, 'uint8')"), "uint8 1x1 128");
  EXPECT_EQ(run("bitset(0, 64) == 2^63"), "logical 1x1 1");
  EXPECT_EQ(run("typecast(ones(2), 'uint8')"), "error");
  EXPECT_EQ(run("[x, r] = inv([NaN 1; 1 1]); [x(:)' r]"), "double 1x5 NaN NaN NaN NaN NaN");
  EXPECT_EQ(run("cumsum(sparse([1 0 2]), 'reverse')"), "sparse double 1x3 3 2 2");
  EXPECT_EQ(run("max([1 2 3], 2, 2)"), "error");
  EXPECT_EQ(run("inv(int8(2))"), "error");
  EXPECT_EQ(run("try, bitcmp(1, 65); catch e, r = strcmp(e.identifier, 'Eigenkleid:bitcmp:badBit'); end; r"),
            "logical 1x1 1");
}

// Images and audio data: results that differ from GNU Octave 11.3 on purpose.
TEST(Interp, ImagesNotAsOctave) {
  EXPECT_EQ(run("mu2lin(uint8([0 100 200]), 16)"), "double 1x3 -32124 -308 1372");
  EXPECT_EQ(run("round(1e6 * ind2gray([1 2 3], eye(3)))"), "double 1x3 298936 587043 114021");
  EXPECT_EQ(run("cmunique([1 2 3 1], [0 0 1; 1 0 0; 0 0 1])"), "uint8 1x4 0 1 0 0");
  EXPECT_EQ(run("m = contrast([1 1 1 5 9], 4); round(5 * m(:, 1)')"), "double 1x4 0 1 3 5");
  EXPECT_EQ(run("hsv2rgb(uint8([170 255 255]))"), "double 1x3 0 0 1");
  EXPECT_EQ(run("class(rgb2hsv(uint8([0 127 127])))"), "char 1x6 100 111 117 98 108 101");
  EXPECT_EQ(run("hsv2rgb(zeros(0, 3))"), "double 0x3");
  EXPECT_EQ(run("f = im2frame(uint8([1 2]), [0 0 0; 1 1 1]); f.cdata"), "uint8 1x2 1 2");
  EXPECT_EQ(run("isequal(colormap(), parula(256), colormap('parula'))"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(colormap('hsv(60)'), hsv(60))"), "logical 1x1 1");
  EXPECT_EQ(run("p = parula(); isequal(size(p), [256 3]) && all(p(:) >= 0 & p(:) <= 1)"), "logical 1x1 1");
  EXPECT_EQ(run("try, bone('foo'); catch e, r = strcmp(e.identifier, 'Eigenkleid:bone:badInput'); end; r"),
            "logical 1x1 1");
}

TEST(Interp, SparseDisplay) {
  Quiet q;
  q.in.eval("S = sparse([1 0; 0 2.5])\nZ = sparse(2, 3)\nst.a = speye(2)\n");
  EXPECT_EQ(q.out,
            "S =\n\n   (1,1)        1.0000\n   (2,2)        2.5000\n\n"
            "Z =\n\n   All zero sparse: 2\xc3\x97"
            "3\n\n"
            "st =\n\n  struct with fields:\n\n    a: [2\xc3\x97"
            "2 double sparse]\n\n");
  q.out.clear();
  q.in.eval("disp(sparse([0 1]))");
  EXPECT_EQ(q.out, "   (1,2)         1\n");
}

// Operations on a 10^6 x 10^6 sparse matrix must not touch its 10^12 elements.
TEST(Interp, SparseLarge) {
  Quiet q;
  q.in.eval("N = 1e6; S = speye(N);");
  EXPECT_EQ(q.in.eval("a = nnz(S * S + S');").scalarDouble(), 1e6);
  EXPECT_EQ(q.in.eval("b = nnz(S(:, 7)) + nnz(S(7, :)) + nnz(S(1:10:N, 1:10:N));").scalarDouble(), 2 + 1e5);
  EXPECT_EQ(q.in.eval("for k = 1:1000, S(k, k + 1) = k; end; c = nnz(S);").scalarDouble(), 1e6 + 1000);
  EXPECT_EQ(q.in.eval("d = full(sum(sum(S)));").scalarDouble(), 1e6 + 500500);
  EXPECT_EQ(q.in.eval("x = speye(N) \\ (1:N)'; e = x(N);").scalarDouble(), 1e6);
  EXPECT_EQ(q.in.eval("K = kron(speye(1000), sparse([1 2; 3 4])); f = nnz(K) + size(K, 1);").scalarDouble(), 6000);
  EXPECT_EQ(q.in.eval("S(:, 2) = []; g = size(S, 2);").scalarDouble(), 1e6 - 1);
  try {
    q.in.eval("full(S)");
    ADD_FAILURE() << "full of a 10^12 element matrix must fail";
  } catch (const Eigenkleid::Error& e) {
    EXPECT_EQ(e.identifier(), "Eigenkleid:array:SizeLimitExceeded");
  }
}

TEST(Interp, SparseBuiltinBoundary) {
  Quiet q;
  // A builtin that is not sparse-aware gets full arguments.
  q.in.addFunction("seenSparse", [](Interp&, std::vector<Array>& a, int) {
    return std::vector<Array>{Array::logical(a.at(0).isSparse())};
  });
  q.in.addFunction(
      "seenSparseAware",
      [](Interp&, std::vector<Array>& a, int) { return std::vector<Array>{Array::logical(a.at(0).isSparse())}; }, true);
  EXPECT_EQ(run("issparse(cumsum(speye(2)))"), "logical 1x1 1");
  EXPECT_EQ(run("x = num2str(speye(2)); size(x, 1)"), "double 1x1 2");
  EXPECT_EQ(run("cellfun(@issparse, {speye(2), 1})"), "logical 1x2 1 0");
  EXPECT_EQ(run("f = @issparse; f(speye(2))"), "logical 1x1 1");
  EXPECT_EQ(interp::repr(q.in.eval("a = seenSparse(speye(2));")), "logical 1x1 0");
  EXPECT_EQ(interp::repr(q.in.eval("b = seenSparseAware(speye(2));")), "logical 1x1 1");
  EXPECT_EQ(run("s = struct('a', speye(2)); issparse(s.a)"), "logical 1x1 1");
  EXPECT_EQ(run("c = {speye(2)}; issparse(c{1})"), "logical 1x1 1");
}

TEST(Interp, SparseErrors) {
  for (const char* code : {"sparse(int8(1))",
                           "sparse(ones(2, 2, 2))",
                           "S = speye(2); S(:, :, 2) = 1",
                           "sparse([0 1], 1, 1)",
                           "sparse([1 2], [1 2 3], 1)",
                           "sparse(3, 1, 1, 2, 2)",
                           "S = speye(2); S(5)",
                           "S = speye(2); S(3, 1)",
                           "speye(2) * ones(3)",
                           "speye(2) \\ ones(3, 1)",
                           "[speye(2), ones(3)]",
                           "mustBeNonsparse(speye(2))",
                           "sparse(1, 2, 3, 4)",
                           "spdiags([1 2; 3 4], [0 1 2], 2, 2)",
                           "S = speye(2); S([1 5]) = []",
                           "if sparse(NaN), end",
                           "logical(sparse(NaN))",
                           "single(sparse(1))",
                           "int8(sparse(1))",
                           "S = speye(2); S(1, 1, 1)",
                           "spalloc(-1, 1, 1)",
                           "sprand(-1, 3, 0.5)",
                           "sprand(2, 2, 0.2, 0.5)",
                           "ones(2, 2, 2, 'like', speye(1))",
                           "eps(uint8(1))",
                           "true(2, 'double')",
                           "false(2, 'like', 1)",
                           "linspace([1 2], 3)",
                           "reshape(1:3, 3)",
                           "[a, b, c] = size(ones(2, 3), 1:4)"}) {
    Quiet q;
    EXPECT_THROW(q.in.eval(code), Eigenkleid::Error) << code;
  }
  Quiet q;
  q.in.eval("function f(x)\n  arguments\n    x {mustBeNonsparse}\n  end\nend\n");
  EXPECT_NO_THROW(q.in.eval("f(eye(2))"));
  EXPECT_THROW(q.in.eval("f(speye(2))"), Eigenkleid::Error);
}

// pcg and gmres: warnings, argument errors, singular preconditioners and complex function handles.
TEST(Interp, IterativeSolvers) {
  std::string err;
  Interp in;
  in.setOutput([&](const std::string& t, bool isErr) {
    if (isErr) err += t;
  });
  in.eval("n = 30; A = spdiags(repmat([-1 4 -1], n, 1), -1:1, n, n); b = (1:n)';");
  in.eval("x = pcg(A, b, 1e-12, 2);");
  EXPECT_NE(err.find("pcg stopped at iteration 2"), std::string::npos) << err;
  EXPECT_NE(err.find("maximum number of iterations"), std::string::npos) << err;
  err.clear();
  in.eval("[x, fl] = pcg(A, b, 1e-12, 2);");
  EXPECT_TRUE(err.empty()) << err;
  in.eval("x = gmres(A, b, 5, 1e-12, 1);");
  EXPECT_NE(err.find("gmres stopped at iteration (1, 5)"), std::string::npos) << err;
  EXPECT_EQ(run("[x, fl] = pcg(ones(2), [1; 2], 1e-8, 5, [1 1; 1 1]); fl"), "double 1x1 2");
  EXPECT_EQ(run("[x, fl] = gmres(eye(3), [1; 2; 3], [], 1e-8, 5, zeros(3)); fl"), "double 1x1 2");
  EXPECT_EQ(run("[x, fl, rr, it] = pcg(eye(3), [1; 2; 3], 1e-8, 0); [fl, it]"), "double 1x2 1 0");
  EXPECT_EQ(run("x = pcg(single(eye(2)), [1; 2]); class(x)"), "char 1x6 115 105 110 103 108 101");
  EXPECT_EQ(run("x = pcg(eye(2), true(2, 1)); x'"), "double 1x2 1 1");
  EXPECT_EQ(run("A = [4 1; 1 3]; [x, fl] = pcg(@(v) A*v + 1i*v, [1; 2], 1e-12, 10); isreal(x)"), "logical 1x1 0");
  EXPECT_EQ(run("A = [4 1; 1 3]; [x, fl] = gmres(@(v) A*v + 1i*v, [1; 2], [], 1e-12); [fl, norm(A*x + 1i*x - [1; 2]) < "
                "1e-10]"),
            "double 1x2 0 1");
  EXPECT_EQ(run("[x, fl] = gmres(@(v) [4 1; 1 3]*v, [1; 2], [], 1e-12); norm([4 1; 1 3]*x - [1; 2]) < 1e-10"),
            "logical 1x1 1");
  for (const char* code :
       {"pcg(eye(3), [1 2 3])", "pcg(eye(3), ones(4, 1))", "pcg(ones(2, 3), ones(2, 1))",
        "pcg(eye(2), ones(2, 1), 'a')", "pcg(eye(2), ['a'; 'b'])", "pcg(eye(2), ones(2, 1), 1e-6, -1)",
        "pcg(eye(2), ones(2, 1), 1e-6, 1.5)", "pcg(eye(2), ones(2, 1), 1e-6, 5, eye(3))",
        "pcg(eye(2), ones(2, 1), 1e-6, 5, [], [], ones(3, 1))", "pcg(@(v) [v; v], ones(2, 1))",
        "gmres(eye(3), ones(3, 1), 0)", "pcg({1}, ones(2, 1))", "pcg(eye(2))",
        "gmres(eye(2), ones(2, 1), [], 1e-6, 5, [], [], [], 1)", "[a, b, c, d, e, f] = pcg(eye(2), ones(2, 1))"})
    EXPECT_THROW(in.eval(code), Eigenkleid::Error) << code;
  try {
    in.eval("pcg(eye(3), ones(4, 1))");
  } catch (const Eigenkleid::Error& e) {
    EXPECT_EQ(e.identifier(), "Eigenkleid:pcg:nonSquareMatrix");
  }
  // The minimal configuration has the solvers for real matrices.
  Eigenkleid::Interpreter<Eigenkleid::MinimalConfig> m;
  m.setOutput([](const std::string&, bool) {});
  EXPECT_NEAR(m.eval("x = pcg([4 1; 1 3], [1; 2], 1e-12, 10); x(2)").scalarDouble(), 7.0 / 11.0, 1e-10);
  EXPECT_NEAR(m.eval("x = gmres([4 1; 2 3], [1; 2], [], 1e-12); x(2)").scalarDouble(), 0.6, 1e-10);
}

// diff(X, n) is diff applied n times; dim may exceed ndims.
TEST(Interp, Diff) {
  EXPECT_EQ(run("diff([1 2; 4 8], 2)"), "double 1x1 3");
  EXPECT_EQ(run("x = diff([1 2; 3 4], 3); size(x)"), "double 1x2 0 0");
  EXPECT_EQ(run("x = diff([1 2 3], 5); size(x)"), "double 1x2 0 0");
  EXPECT_EQ(run("x = diff(ones(2, 3), 1, 3); size(x)"), "double 1x3 2 3 0");
  EXPECT_EQ(run("x = diff(zeros(0, 3)); size(x)"), "double 1x2 0 3");
  EXPECT_EQ(run("x = diff(1:10, 1e15); size(x)"), "double 1x2 0 0");
  EXPECT_EQ(run("x = diff(speye(3)); [issparse(x), size(x)]"), "double 1x3 1 2 3");
}

// bicgstab: warning text and argument errors.
TEST(Interp, Bicgstab) {
  Quiet q;
  q.in.eval("n = 30; A = spdiags([-ones(n,1) 4*ones(n,1) -2*ones(n,1)], -1:1, n, n); b = (1:n)';");
  q.in.eval("x = bicgstab(A, b, 1e-14, 2);");
  EXPECT_NE(q.err.find("bicgstab stopped at iteration 2"), std::string::npos) << q.err;
  q.err.clear();
  q.in.eval("[x, fl] = bicgstab(A, b, 1e-14, 2);");
  EXPECT_TRUE(q.err.empty()) << q.err;
  EXPECT_EQ(run("A = [4 1; 2 3]; [x, fl] = bicgstab(@(v) A*v + 1i*v, [1; 2], 1e-12, 10); [fl, isreal(x)]"),
            "double 1x2 0 0");
  for (const char* code : {"bicgstab(eye(3), [1 2 3])", "bicgstab(eye(3), ones(4, 1))", "bicgstab(eye(2))",
                           "bicgstab(eye(2), ones(2, 1), 1e-6, -1)", "bicgstab(eye(2), ones(2, 1), 'a')",
                           "bicgstab(eye(2), ones(2, 1), 1e-6, 5, [], [], ones(3, 1))",
                           "bicgstab(eye(2), ones(2, 1), 1e-6, 5, [], [], [], 1)"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
  Eigenkleid::Interpreter<Eigenkleid::MinimalConfig> m;
  m.setOutput([](const std::string&, bool) {});
  EXPECT_NEAR(m.eval("x = bicgstab([4 1; 2 3], [1; 2], 1e-12, 10); x(2)").scalarDouble(), 0.6, 1e-10);
}

// eigs: output order, sigma names, options, warnings and errors.
TEST(Interp, Eigs) {
  const std::string lap = "n = 100; A = spdiags([-ones(n,1) 2*ones(n,1) -ones(n,1)], -1:1, n, n); ";
  // Sorted by the sigma criterion.
  EXPECT_EQ(run(lap + "d = eigs(A, 3, 'smallestabs'); all((d(2:end) - d(1:end-1)) > 0)"), "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 3, 'sm'); all((d(2:end) - d(1:end-1)) > 0)"), "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 3); all((d(2:end) - d(1:end-1)) < 0)"), "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 3, 'largestreal'); all((d(2:end) - d(1:end-1)) < 0)"), "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 3, 'smallestreal'); all((d(2:end) - d(1:end-1)) > 0)"), "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 4, 'bothendsreal'); all((d(2:end) - d(1:end-1)) > 0) && d(1) < 0.01 && d(4) > 3.99"),
            "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 3, 1); all((abs(d(2:end) - 1) - abs(d(1:end-1) - 1)) > 0)"), "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 3, 'largestabs', 'Tolerance', 1e-10, 'MaxIterations', 500); size(d)"),
            "double 1x2 3 1");
  EXPECT_EQ(run(lap + "[V, D] = eigs(A, 2, 'sm', 'StartVector', ones(n, 1)); norm(A*V - V*D) < 1e-10"),
            "logical 1x1 1");
  EXPECT_EQ(run(lap + "d = eigs(A, 0); size(d)"), "double 1x2 0 1");
  // A complex non-Hermitian matrix.
  EXPECT_EQ(
      run(lap + "C = A + 1i*spdiags((1:n)'/n, 0, n, n); [V, D] = eigs(C, 3); [isreal(D), norm(C*V - V*D) < 1e-10]"),
      "logical 1x2 0 1");
  // A real nonsymmetric matrix with complex eigenvalues.
  EXPECT_EQ(run("R = kron(speye(10), sparse([0 -1 0; 1 0 0; 0 0 3])); d = eigs(R, 2, 'largestimag'); "
                "[isreal(d), max(abs(d - 1i)) < 1e-10]"),
            "logical 1x2 0 1");
  // A function handle that returns complex values.
  EXPECT_EQ(run("d = eigs(@(x) [2 1i; -1i 2] * x, 2, 1, 'lm', 'IsFunctionSymmetric', true); abs(d - 3) < 1e-12"),
            "logical 1x1 1");
  // Not converged: NaN and a warning when the flag is not requested.
  {
    Quiet q;
    q.in.eval(lap + "d = eigs(A, 3, 'lm', struct('maxit', 1, 'p', 7, 'tol', 1e-3));");
    EXPECT_NE(q.err.find("Only 0 of the 3 requested eigenvalues converged"), std::string::npos) << q.err;
    EXPECT_EQ(run(lap + "d = eigs(A, 3, 'lm', struct('maxit', 1, 'p', 7, 'tol', 1e-3)); all(isnan(d))"),
              "logical 1x1 1");
    q.err.clear();
    q.in.eval(lap + "[V, D, fl] = eigs(A, 3, 'lm', struct('maxit', 1, 'p', 7, 'tol', 1e-3));");
    EXPECT_TRUE(q.err.empty()) << q.err;
    EXPECT_EQ(run(lap + "[V, D, fl] = eigs(A, 3, 'lm', struct('maxit', 1, 'p', 7, 'FailureTreatment', 'drop')); [fl, "
                        "size(D, 1) < 3]"),
              "double 1x2 1 1");
  }
  for (const char* code : {"eigs(eye(5), 6)", "eigs(ones(2, 3))", "eigs(speye(4), 2, 'notasigma')",
                           "eigs(speye(4), 2, 'lm', 'NotAnOption', 1)", "eigs(@(x) x)", "eigs(speye(4), ones(3), 2)",
                           "eigs(speye(4), 2, [1 2])", "eigs(speye(30), 2, 'lm', 'StartVector', ones(3, 1))",
                           "[a, b, c, d] = eigs(speye(4))", "eigs(speye(30), 2, 'lm', 'Tolerance', -1)"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
  try {
    run_or_throw("eigs(eye(5), 6)");
  } catch (const Eigenkleid::Error& e) {
    EXPECT_EQ(e.identifier(), "Eigenkleid:eigs:kTooLarge");
  }
  // The minimal configuration solves real symmetric problems.
  Eigenkleid::Interpreter<Eigenkleid::MinimalConfig> m;
  m.setOutput([](const std::string&, bool) {});
  EXPECT_NEAR(m.eval("d = eigs([2 -1 0; -1 2 -1; 0 -1 2], 1); d").scalarDouble(), 2 + std::sqrt(2.0), 1e-12);
  EXPECT_THROW(m.eval("d = eigs([1 2; 3 4], 1);"), Eigenkleid::Error);
}

// ilu: zero pivots, udiag, options.
TEST(Interp, Ilu) {
  // rand('state') returns a state that rand('state', s) restores.
  EXPECT_EQ(run("s = rand('state'); a = rand(1, 3); rand('state', s); b = rand(1, 3); [isequal(a, b), numel(s)]"),
            "double 1x2 1 625");
  // The same in the middle of a block, and after more than one block.
  EXPECT_EQ(
      run("rand(1, 1000); s = rand('state'); a = rand(1, 700); rand('state', s); b = rand(1, 700); isequal(a, b)"),
      "logical 1x1 1");
  EXPECT_EQ(run("[L, U] = ilu(sparse([0 1; 1 0]), struct('type', 'crout', 'udiag', 1, 'droptol', 0.5)); full(U(1, 1))"),
            "double 1x1 0.5");
  EXPECT_EQ(run("A = sprandn(200, 200, 0.02) + 10*speye(200); [L, U] = ilu(A, struct('type', 'crout', 'droptol', 0)); "
                "norm(full(L*U - A), 1) < 1e-10"),
            "logical 1x1 1");
  EXPECT_EQ(
      run("A = sprandn(200, 200, 0.02) + 10*speye(200); [L, U, P] = ilu(A, struct('type', 'ilutp', 'droptol', 0)); "
          "norm(full(L*U - P*A), 1) < 1e-10"),
      "logical 1x1 1");
  EXPECT_EQ(run("n = 100; A = spdiags([-ones(n,1) 4*ones(n,1) -ones(n,1)], -1:1, n, n); [L, U] = ilu(A); "
                "[x, fl] = gmres(A, ones(n, 1), 10, 1e-10, 10, L, U); fl"),
            "double 1x1 0");
  for (const char* code : {"ilu(sparse([0 1; 1 0]), struct('type', 'crout', 'udiag', 1))",
                           "ilu(speye(2), struct('droptol', -1))", "ilu(speye(2), struct('milu', 'diag'))",
                           "ilu(speye(2), struct('thresh', 2))", "ilu(speye(2), struct('udiag', 3))",
                           "ilu(speye(2), struct('bogus', 1))", "ilu(speye(2), 5)", "[a, b, c, d] = ilu(speye(2))"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
}

// gallery: matrices and options that Octave does not have, and properties of the random families.
TEST(Interp, Gallery) {
  EXPECT_EQ(run("class(gallery('minij', 3, 'single'))"), "char 1x6 115 105 110 103 108 101");
  EXPECT_EQ(run("x = gallery('binomial', 5); isequal(x * x, 16 * eye(5))"), "logical 1x1 1");
  EXPECT_EQ(run("gallery('leslie', [1 2 3], [0.5 0.25])"), "double 3x3 1 0.5 0 2 0 0.25 3 0 0");
  EXPECT_EQ(run("e = sort(real(eig(gallery('sampling', 4)))); max(abs(e' - (0:3))) < 1e-10"), "logical 1x1 1");
  EXPECT_EQ(run("gallery(3)"), "double 3x3 -149 537 -27 -50 180 -9 -154 546 -25");
  EXPECT_EQ(run("e = eig(gallery(5)); max(abs(e)) < 0.1"), "logical 1x1 1");
  EXPECT_EQ(
      run("[v, b, s] = gallery('house', [3; 4]); H = eye(2) - b * (v * v'); [s, norm(H * [3; 4] - [s; 0]) < 1e-12]"),
      "double 1x2 -5 1");
  EXPECT_EQ(run("[A, d] = gallery('ipjfact', 4, 1); abs(det(A) / d - 1) < 1e-8"), "logical 1x1 1");
  EXPECT_EQ(run("A = gallery('randsvd', 6, 1e4); s = svd(A); abs(s(1) / s(end) - 1e4) < 1e-6"), "logical 1x1 1");
  EXPECT_EQ(run("A = gallery('randsvd', 6, -1e3); [norm(A - A') < 1e-12, all(eig(A) > 0)]"), "logical 1x2 1 1");
  EXPECT_EQ(run("H = gallery('randhess', 5); [norm(H' * H - eye(5)) < 1e-12, nnz(tril(H, -2))]"), "double 1x2 1 0");
  EXPECT_EQ(run("Q = gallery('qmult', 4); norm(Q' * Q - eye(4)) < 1e-12"), "logical 1x1 1");
  EXPECT_EQ(run("W = gallery('wathen', 3, 3); [norm(W - W', 1) < 1e-10, all(eig(full(W)) > 0)]"), "logical 1x2 1 1");
  EXPECT_EQ(run("W = gallery('wathen', 3, 3, 1); norm(diag(W) - 1) < 1e-12"), "logical 1x1 1");
  EXPECT_EQ(run("isequal(gallery('uniformdata', 3, 7), gallery('uniformdata', 3, 7))"), "logical 1x1 1");
  EXPECT_EQ(run("C = gallery('cycol', 6, 2); isequal(C(:, 1), C(:, 3), C(:, 5))"), "logical 1x1 1");
  EXPECT_EQ(run("r = gallery('rando', 50, 3); all(ismember(r(:), [-1 0 1]))"), "logical 1x1 1");
  EXPECT_EQ(run("A = gallery('toeppd', 6); all(eig(A) > -1e-12)"), "logical 1x1 1");
  for (const char* code : {"gallery()", "gallery(4)", "gallery('orthog', 4, 6)", "gallery('randsvd', 4, 0.5)",
                           "gallery('house', [1 2])", "gallery('cauchy', 1:3, 1:2)", "[a, b] = gallery('minij', 3)"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
}

// The generalized eigenvalue problem with a singular second matrix has infinite eigenvalues.
TEST(Interp, SingularPencil) {
  EXPECT_EQ(run("e = eig([1 2; 3 4], [1 0; 0 0]); [round(1e6 * e(1)) isinf(e(2))]"), "double 1x2 -500000 1");
  EXPECT_EQ(run("rng(2); A = rand(7); B = rand(7); B(:, 1:3) = 0; [V, D] = eig(A, B); d = diag(D); k = isfinite(d); "
                "[sum(k), norm(A * V(:, k) - B * V(:, k) * diag(d(k))) < 1e-11, norm(B * V(:, ~k)) < 1e-11]"),
            "double 1x3 4 1 1");
  EXPECT_EQ(run("A = [0 1 2; -1 0 1; 1 1 1] + 1i * eye(3); B = [1 0 1; 1 2 0; 0 1 1]; [S, T, Q, Z, V, W] = "
                "qz(A, B, 'real'); [norm(A * V * diag(diag(T)) - B * V * diag(diag(S))) < 1e-13, "
                "norm(diag(diag(T)) * W' * A - diag(diag(S)) * W' * B) < 1e-13]"),
            "logical 1x2 1 1");
}

// qr with pivoting and chol: forms where Octave differs from MATLAB or that Octave does not have.
TEST(Interp, QrChol) {
  // qr(A, 'econ', 'vector') combines both options.
  EXPECT_EQ(run("A = magic(4); A = A(:, 1:3); [Q, R, p] = qr(A, 'econ', 'vector'); [size(Q), size(p), "
                "norm(A(:, p) - Q*R) < 1e-12]"),
            "double 1x5 4 3 1 3 1");
  EXPECT_EQ(run("A = rand(30, 20); [Q, R, p] = qr(A, 0); d = abs(diag(R)); all(diff(d) <= 1e-12)"), "logical 1x1 1");
  EXPECT_EQ(run("A = rand(6) + 1i*rand(6); [Q, R, P] = qr(A); [norm(A*P - Q*R) < 1e-12, all(imag(diag(R)) == 0)]"),
            "logical 1x2 1 1");
  // A sparse matrix that is not positive definite gives R(1:q, :) with q = p - 1 (MATLAB); Octave reports p = q.
  EXPECT_EQ(run("[R, p] = chol(sparse([4 1 0; 1 -4 1; 0 1 4])); [p, size(R), full(R)]"), "double 1x6 2 1 3 2 0.5 0");
  EXPECT_EQ(run("S = sparse([4 1 2 0; 1 5 1 1; 2 1 -9 1; 0 1 1 4]); [R, p] = chol(S); q = p - 1; "
                "B = full(R'*R - S); [p, size(R), norm(B(1:q, :)) < 1e-12]"),
            "double 1x4 3 2 4 1");
  EXPECT_EQ(run("[L, p] = chol(sparse([4 1 0; 1 -4 1; 0 1 4]), 'lower'); [p, size(L)]"), "double 1x3 2 3 1");
  EXPECT_EQ(run("[R, p, Q] = chol(sparse([4 1 0; 1 -4 1; 0 1 4])); [p > 0, issparse(Q)]"), "logical 1x2 1 1");
  // The sparse result equals the dense one, also for complex Hermitian matrices.
  EXPECT_EQ(run("A = rand(40); A = A*A' + 40*eye(40); A(abs(A) < 9) = 0; A = A + 40*eye(40); "
                "norm(full(chol(sparse(A))) - chol(A), 1) < 1e-10"),
            "logical 1x1 1");
  EXPECT_EQ(run("B = rand(20) + 1i*rand(20); A = B*B' + 20*eye(20); S = sparse(A); [R, p, q] = chol(S, 'vector'); "
                "[p, norm(full(R'*R - A(q, q)), 1) < 1e-10]"),
            "double 1x2 0 1");
  // The approximate minimum degree order keeps the factor of a 2-D Laplacian sparse.
  EXPECT_EQ(run("T = gallery('poisson', 30); [R, p, Q] = chol(T); R0 = chol(T); [p, nnz(R) < nnz(R0)]"),
            "double 1x2 0 1");
  for (const char* code :
       {"qr(magic(3), 2)", "qr(ones(2, 2, 2))", "[a, b, c, d] = qr(magic(3))", "chol(sparse([1 2; 3 4]))",
        "chol(sparse(ones(2, 3)))", "chol(speye(2), 'foo')", "isbanded(magic(3), 1.5, 0)", "isdiag(int32([1 0; 0 1]))",
        "istriu(int8(1))", "istril(uint16(1))"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
}

// expm of a sparse matrix is sparse and equals the dense exponential.
TEST(Interp, SparseExpm) {
  EXPECT_EQ(run("P = expm(sparse([0 1; 0 0])); [issparse(P), nnz(P)]"), "double 1x2 1 3");
  EXPECT_EQ(run("A = kron(speye(40), sparse([0 1 0; -1 0 2; 0 0 1])); p = randperm(120); A = A(p, p); P = expm(A); "
                "[issparse(P), norm(full(P) - expm(full(A)), 1) < 1e-12, nnz(P) <= 40*9]"),
            "logical 1x3 1 1 1");
  EXPECT_EQ(run("H = gallery('tridiag', 60); U = expm(-1i*0.3*H); norm(full(U'*U) - eye(60), 1) < 1e-12"),
            "logical 1x1 1");
  EXPECT_EQ(run("P = expm(sparse(3, 3)); [issparse(P), isequal(full(P), eye(3))]"), "logical 1x2 1 1");
  for (const char* code : {"expm(sparse(2, 3))", "expm(int8(1))", "expm(1, 2)"})
    EXPECT_THROW(run_or_throw(code), Eigenkleid::Error) << code;
}

TEST(Interp, ConvexHull) {
  Classes c;
  expectTrue(c,
             {
                 "c = double(dec2bin(0:7) - '0'); [h, v] = convhull(c); isequal(size(h), [12 3]) && abs(v - 1) < 1e-12",
                 "rng(1); [h, w] = convhull([c; rand(100, 3)]); isequal(size(h), [12 3]) && abs(w - 1) < 1e-12 && "
                 "max(h(:)) == 8",
                 "[x, y, z] = meshgrid(0:4); [h, v] = convhull(x(:), y(:), z(:)); abs(v - 64) < 1e-10",
                 "G = randn(300, 3); G = G ./ sqrt(sum(G .^ 2, 2)); h = convhull(G); size(h, 1) == 596",
                 // The triangles are oriented outward and every point is inside.
                 "ok = true; for k = 1:size(h, 1), t = G(h(k, :), :); n = cross(t(2, :) - t(1, :), t(3, :) - t(1, :)); "
                 "ok = ok && "
                 "all((G - t(1, :)) * n' < 1e-12) && t(1, :) * n' > 0; end; ok",
                 "isequal(sortrows(sort(convhulln([0 0; 1 0; 0 1; .2 .2]), 2)), [1 2; 1 3; 2 3])",
             });
  EXPECT_EQ(c("convhull([0 1 2], [0 1 2])"), "error Eigenkleid:convhull:degenerate");
  EXPECT_EQ(c("convhull(zeros(9, 1), rand(9, 1), rand(9, 1))"), "error Eigenkleid:convhull:degenerate");
  EXPECT_EQ(c("convhull([0 1 NaN], [0 1 0])"), "error Eigenkleid:convhull:badInput");
}

TEST(Interp, Decomposition) {
  Classes c;
  c("rng(1); A = rand(6) + 6 * eye(6); b = rand(6, 2); C = A + 1i * rand(6); H = A * A'; R = rand(8, 3); S = "
    "gallery('poisson', 5); near = @(x, y) norm(x - y) < 1e-11;");
  expectTrue(
      c,
      {
          "d = decomposition(A); strcmp(d.Type, 'lu') && near(d \\ b, A \\ b) && near(b' / d, b' / A)",
          "near(d' \\ b, A' \\ b) && near((2 * d) \\ b, A \\ b / 2) && near(-d \\ b, -A \\ b)",
          "near(d \\ (b + 1i * b), A \\ (b + 1i * b)) && isequal(size(d), [6 6])",
          "d = decomposition(C); near(d \\ b, C \\ b) && near(b.' / d', b.' / C') && near((1i * d)' \\ b, (1i * C)' \\ "
          "b)",
          "d = decomposition(H); strcmp(d.Type, 'chol') && near(d \\ b, H \\ b)",
          "d = decomposition(triu(H), 'chol', 'upper'); near(d \\ b, H \\ b)",
          "d = decomposition(tril(A)); strcmp(d.Type, 'triangular') && near(d \\ b, tril(A) \\ b) && near(b' / d, b' / "
          "tril(A))",
          "d = decomposition(R); strcmp(d.Type, 'qr') && near(d \\ (1:8)', R \\ (1:8)')",
          "d = decomposition(R, 'cod'); near(d \\ (1:8)', R \\ (1:8)')",
          "d = decomposition(S); strcmp(d.Type, 'chol') && d.IsSparse && near(d \\ (1:25)', S \\ (1:25)')",
          "d = decomposition(S - 1i * speye(25), 'lu'); near(d \\ (1:25)', full(S - 1i * speye(25)) \\ (1:25)')",
          "isa(decomposition(single(A)) \\ b, 'single')",
          "isIllConditioned(decomposition(hilb(15))) && ~isIllConditioned(decomposition(A))",
      });
  EXPECT_EQ(c("decomposition(-H, 'chol')"), "error Eigenkleid:decomposition:notPositiveDefinite");
  EXPECT_EQ(c("decomposition(R, 'lu')"), "error Eigenkleid:decomposition:notSquare");
  EXPECT_EQ(c("decomposition(A) \\ [1; 2]"), "error Eigenkleid:dimagree");
  EXPECT_EQ(c("decomposition(A, 'foo')").substr(0, 5), "error");
  EXPECT_EQ(c("decomposition(A) + 1").substr(0, 5), "error");
}

TEST(Interp, SolversAndGeometry) {
  Classes c;
  c("near = @(p, q) norm(p(:) - q(:)) < 1e-8 * max(1, norm(q(:))); A = sparse([4 -1 0 1; 2 5 -1 0; 0 1 6 2; 1 0 -1 "
    "7]); b = (1:4)'");
  expectTrue(
      c,
      {
          "[x, f] = bicg(A + 1i * speye(4), b, 1e-10, 20); f == 0 && near((A + 1i * speye(4)) * x, b)",
          "x = cgs(A, b, 1e-10, 20); near(A * x, b)",
          "near(expmv(1e-200 * A, b), b) && isequal(expmv(sparse(4, 4), b), b)",
          "z = complex(A, 2 * A); issparse(z) && isequal(z, A + 2i * A) && issparse(complex(A)) && ~isreal(complex(A))",
          "issparse(pow2(A, 1)) && isequal(pow2(A, 1), 2 * A)",
          "near(expmv(-A / 4, b), expm(full(-A / 4)) * b)",
          "e = pageeig(cat(3, diag([1 2]), diag([3 4]))); near(sort(e(:)), 1:4)",
          "rng(1); x = rand(500, 1); y = rand(500, 1); t = delaunay(x, y); a = ((x(t(:, 2)) - x(t(:, 1))) .* (y(t(:, "
          "3)) - y(t(:, 1))) - (x(t(:, 3)) - x(t(:, 1))) .* (y(t(:, 2)) - y(t(:, 1)))) / 2; [h, v] = convhull(x, y); "
          "abs(sum(abs(a)) - v) < 1e-12 && size(t, 1) == 2 * 500 - 2 - (numel(h) - 1)",
          "g = graph([1 2 3 1 5], [2 3 1 4 6], [3 1 2 7 1]); isequal(conncomp(g), [1 1 1 1 2 2])",
          "m = minspantree(g); sum(m.Edges.Weight) == 10",
          "[p, d] = shortestpath(g, 4, 3); isequal(p, [4 1 3]) && d == 9",
          "f = @(x) (x(1) - 1) ^ 2 + 10 * (x(2) - x(1) ^ 2) ^ 2; near(round(fminunc(f, [-1 2]), 3), [1 1])",
          "x = fmincon(f, [0 0], [], [], [], [], [-1 -1], [0.5 3]); near(round(x, 3), [0.5 0.25])",
          "x = lsqcurvefit(@(p, t) p(1) * exp(p(2) * t), [1 -1], 0:5, 3 * exp(-0.5 * (0:5))); near(round(x, 4), [3 "
          "-0.5])",
          "[X, Y, Z] = ndgrid(1:5, 1:6, 1:7); F = griddedInterpolant(X, Y, Z, X + 2 * Y + 3 * Z, 'spline'); "
          "near(F(1.5, "
          "2.5, 3.5), 17)",
          "s = spapi(optknt(0:9, 5), 0:9, (0:9) .^ 3); near(fnval(s, [2.5 7.1]), [2.5 7.1] .^ 3)",
          "h = @(w) deal(sum(w .^ 2 .* [1; 2; 3]), dlgradient(sum(w .^ 2 .* [1; 2; 3]), w)); [v, g] = dlfeval(h, "
          "dlarray([1; 2; 3])); near(extractdata(g), [2 8 18])",
          "y = lsim(tf(1, [1 1]), ones(1, 5), 0:4); near(y, 1 - exp(-(0:4)))",
          "t = (0:999) / 64; y = lowpass(cos(pi * t) + cos(40 * pi * t), 1, 64); max(abs(y(300:700) - cos(pi * "
          "t(300:700)))) < 0.02",
          "near(round(fresnelc([0.5 1 2]), 4), [0.4923 0.7799 0.4883])",
      });
  EXPECT_EQ(c("delaunay([0 1], [0 1])").substr(0, 5), "error");
  EXPECT_EQ(c("cast(1, 'foo', 2)"), "error Eigenkleid:cast:badOption");
  EXPECT_EQ(c("svd(1, 'foo')"), "error Eigenkleid:svd:badOption");
  EXPECT_EQ(c("orderfields(struct('a', 1), {'b'})"), "error Eigenkleid:orderfields:badNames");
}

TEST(Interp, SplineFunctions) {
  Classes c;
  c("near = @(p, q) isequal(size(p), size(q)) && norm(p(:) - q(:)) < 1e-12 * max(1, norm(q(:))); x = [0 0.5 2 3 4.5]; "
    "Y = [1 3 -2 0 4; 0 1 5 2 2]; f = csapi(x, Y); q = [0.2 1.7 4]; P = [0 1 3 2; 0 2 1 -1]; g = cscvn(P); s = "
    "spmak([0 0 0 1 2 2 4 4 4], [1 -2 3 0 5 2]); u = spmak([0 0 0 0 1 3 3 3 3], 1:5);");
  // The numbers with 13 or more digits are results of SciPy 1.18.1: CubicSpline, BSpline and make_interp_spline.
  expectTrue(
      c,
      {
          "near(fnval(f, q), [2.28265974025974 -1.168405194805194 3.841558441558442; 0.247501298701299 "
          "4.830825974025973 -0.074458874458874])",
          "near(fnval(fnint(f), q), [0.340288831168831 2.759672922077921 2.881385281385282; 0.020706955266955 "
          "3.8834865007215 9.681962481962483])",
          "near(g.breaks, [0 1.495348781221221 2.990697562442441 4.486046343663661]) && strcmp(g.form, 'pp')",
          "near(fnval(g, [0.5 2 3.5]), [0.195776483774627 1.76066396108998 2.982402294144396; 0.886530355812054 "
          "1.955049191243061 0.343663508362113])",
          "near(fnval(fnint(s), [0.5 2 3 4]), [-0.020833333333333 1 2.833333333333333 5.666666666666667])",
          "near(fnval(spapi(u.knots, [0 0 1 3 3], [1 -1 4 2 2]), [0.5 2]), [2.0625 3.125])",
          // Polynomials below the order are exact.
          "near(fnval(csapi([0 1 3 4 6], [0 1 3 4 6] .^ 3), [-1 0.5 5 7]), [-1 0.5 5 7] .^ 3)",
          "near(fnval(csapi([3 0 1], [9 0 1]), [2 4]), [4 16]) && near(fnval(csapi([1 3], [2 6]), 2), 4)",
          "h = fnint(mkpp([1 2 4], [3 0 0; 3 6 3])); near(fnval(h, [1 2 4]), [0 1 27]) && h.order == 4",
          "near(fnval(fnint(spmak([0 0 1 1], [0 1])), [0 0.5 1]), [0 0.125 0.5])",
          "near(fnval(fnint(spmak([0 1 2], 1)), [0 1 2]), [0 0.5 1])",
          "near(fnval(fnder(fnint(s)), [0.5 1.5 3]), fnval(s, [0.5 1.5 3]))",
          "p = spapi(3, [1 0 1 2], [1 0 2 4]); near(fnval(p, [0.5 1.5]), [0.25 2.25])",
          "p = spapi([0 0 0 0 0 0 2 2 2 2 2 2], [0 0 0 2 2 2], [0 0 0 32 80 160; 1 0 0 1 0 0]); near(fnval(p, [0.5 "
          "1]), "
          "[0.03125 1; 1 1])",
          // The part on an interval that begins and ends inside of pieces.
          "b = fnbrk(f, [0.2 4]); isequal(b.breaks, [0.2 0.5 2 3 4]) && near(fnval(b, 0.2:0.1:4), fnval(f, 0.2:0.1:4))",
          "b = fnbrk(f, [0.5 3]); isequal(b.breaks, [0.5 2 3]) && isequal(b.coefs, f.coefs(3:6, :))",
          "b = fnbrk(f, [-1 5]); isequal(b.breaks, [-1 0.5 2 3 5]) && near(fnval(b, [-0.5 4.8]), fnval(f, [-0.5 4.8]))",
          // The ends of the natural curve have no curvature.
          "near(fnval(g, g.breaks), P) && norm(fnval(fnder(g, 2), g.breaks([1 end]))) < 1e-12",
          "near(fnval(cscvn([0 3; 0 4]), sqrt(5) / 2), [1.5; 2])",
          "p = fnplt(g); near(p(:, [1 end]), P(:, [1 end])) && all(any(diff(p, 1, 2)))",
          "p = fnplt(csapi(0:4, (0:4) .^ 2)); near(p(2, :), p(1, :) .^ 2) && isequal(p(1, [1 end]), [0 4])",
      });
  for (const char* bad : {"fnint(3)", "fnbrk(f, [2 1])", "fnbrk(f, 1)", "fnbrk(s, [0 1])", "csapi(1:4, 1:6)",
                          "csapi([1 1 2], 1:3)", "cscvn([1 1 2; 0 0 1])", "cscvn([1; 2])", "spapi(2, [0 0 0 1], 1:4)",
                          "spapi([0 0 0 1 2 2 2], [0 .1 .2 .3], 1:4)", "spapi([0 0 0 1 1 1], [0 1 1], 1:2)",
                          "fnplt(mkpp([0 1], ones(4, 1), 4))"}) {
    const std::string code = bad;
    EXPECT_EQ(c(code), "error Eigenkleid:" + code.substr(0, code.find('(')) + ":badInput") << code;
  }
}

// Reference values: SciPy (distances, trees, tests) and mpmath (distributions).
TEST(Interp, DataAnalysis) {
  Classes c;
  c("near = @(p, q) all(abs(p(:) - q(:)) <= 1e-4 * max(1, abs(q(:)))); same = @(p, q) norm(p(:) - q(:)) <= 1e-12 * "
    "max(1, norm(q(:))); X = [1 2; 4 6; 0 1; 3 3; 10 10]; x = [1 2 2 3 5]");
  expectTrue(
      c,
      {
          "same(pdist([1 2; 4 6; 0 1]), [5 sqrt(2) sqrt(41)]) && isequal(pdist([1 2; 4 6; 0 1], 'cityblock'), [7 2 9]) "
          "&& isequal(size(pdist([1 2])), [1 0])",
          "isequal(pdist([1 2; 4 6; 0 1], @(a, b) sum(abs(a - b), 2)), [7 2 9]) && isa(pdist(single(X)), 'single')",
          "near(pdist(X(1:4, :), 'seuclidean'), [2.4756 0.7171 1.1892 3.1870 1.4928 1.8860]) && near(pdist(X(1:4, :), "
          "'mahalanobis'), [1.8638 0.5620 1.8638 2.3170 2.4495 2.3170])",
          "near(pdist([1 2 3 4; 1 5 4 2; 3 3 3 1], 'correlation'), [0.8586 1.7746 0.6349]) && near(pdist([1 2 3; 1 5 "
          "4], 'spearman'), 0.5) && near(pdist([1 2 0; 1 0 4], 'jaccard'), 2 / 3)",
          "[D, i] = pdist2(X(1:4, :), [1 1; 2 2], 'euclidean', 'Smallest', 2); near(D, [1 1; 1 sqrt(2)]) && isequal(i, "
          "[1 1; 3 4])",
          "[D, i] = pdist2([1; NaN; 5], 2, 'cityblock', 'Largest', 2); isequal(D, [3; 1]) && isequal(i, [3; 1]) || "
          "isnan(D(1))",
          "[i, d] = knnsearch(X, [1 1; 9 9], 'K', 2); isequal(i, [1 3; 5 2]) && near(d, [1 1; sqrt(2) sqrt(34)])",
          "isequal(squareform(0), zeros(2)) && isequal(squareform([1 2 3]), [0 1 2; 1 0 3; 2 3 0]) && "
          "isequal(squareform([0 1 2; 1 0 3; 2 3 0]), [1 2 3]) "
          "&& isequal(squareform(zeros(0, 1)), 0)",
          "near(linkage(pdist(X), 'average'), [1 3 1.41421; 4 6 2.92081; 2 7 4.85506; 5 8 10.65147]) && "
          "near(linkage(X, 'ward'), [1 3 1.41421; 2 4 3.16228; 6 7 6; 5 8 13.44619])",
          "near(linkage(X, 'centroid'), [1 3 1.41421; 4 6 2.91548; 2 7 4.80740; 5 8 10.63015]) && near(linkage(X), [1 "
          "3 1.41421; 4 6 2.23607; 2 7 3.16228; 5 8 7.21110])",
          "Z = linkage(X, 'average'); isequal(cluster(Z, 'maxclust', 2), [1; 1; 1; 1; 2]) && isequal(cluster(Z, "
          "'cutoff', 3, 'criterion', 'distance'), [1; 2; 1; 1; 3])",
          "[r, d] = cophenet(Z, pdist(X)); near(d(1:4), [4.85506 1.41421 2.92081 10.65147]) && r > 0.9 && r < 1",
          "[i, C, s, D] = kmeans([0 0; 0 1; 10 10; 10 11; NaN 1], 2, 'Replicates', 3); isnan(i(5)) && i(1) == i(2) && "
          "i(3) == i(4) && i(1) ~= i(3) && isequal(sortrows(C), [0 0.5; 10 10.5]) && isequal(s, [0.5; 0.5]) && "
          "isequal(size(D), [5 2])",
          "D = squareform(pdist(X)); Y = cmdscale(D); size(Y, 2) == 2 && same(pdist(Y), pdist(X))",
          "[n, e, b] = histcounts([1 2 2 3 5 9 NaN], [1 2 3 5]); isequal(n, [1 2 2]) && isequal(e, [1 2 3 5]) && "
          "isequal(b, [1 2 2 3 3 0 0])",
          "[n, e] = histcounts(x, 3); isequal(n, [3 1 1]) && same(e, [1 7/3 11/3 5]) && isequal(histcounts(x, [1 2 3 "
          "5], 'Normalization', 'pdf'), [0.2 0.4 0.2]) && isequal(histcounts([1 3], [0; 2; Inf]), [1 1])",
          "[n, e] = histcounts([4 4 4]); n == 3 && isequal(e, [3.5 4.5]) && isequal(histcounts(x, 'BinWidth', 2), [3 "
          "2]) && isequal(histcounts2([1 2 3 3], [1 1 2 5], [1 2 3], [1 3 5]), [1 0; 2 1])",
          "[C, S, l, t, e, m] = pca(X); near(C, [0.7319 -0.6814; 0.6814 0.7319]) && same(S * C' + m, X) && near(e, "
          "[98.9014; 1.0986]) && near(l, [28.2858; 0.3142])",
          "[C, S] = pca([1 2 0; 4 6 1; 0 1 7]); isequal(size(C), [3 2]) && isequal(size(princomp([1 2 0; 4 6 1; 0 1 "
          "7])), [3 3])",
          "[b, bint, r, rint, s] = regress([1; 2; 2.5; 4.2; 5], [ones(5, 1) (1:5)']); near(b, [-0.12; 1.02]) && "
          "near(bint, [-1.11763 0.87763; 0.71920 1.32080]) && near(rint(3, :), [-0.87883 -0.00117]) && near(s, "
          "[0.97490 116.4627 0.00171 0.08933])",
          "A = magic(6); [U, S, V, f] = svds(A, 2); q = svd(A); f == 0 && same(diag(S), q(1:2)) && same(A * V, U * S) "
          "&& same(svds(A, 2, 'smallest'), q(5:6)) && numel(svds(ones(3, 2))) == 2",
          "A = spdiags([1:600; ones(1, 600)]', [0 1], 600, 600); q = svd(full(A)); same(svds(A, 3), q(1:3))",
          "isequal(sort(randsample(5, 5)), (1:5)') && isequal(size(randsample(1:4, 7, true, [1 0 0 1])), [1 7]) && "
          "all(ismember(randsample(1:4, 50, true, [1 0 0 1]), [1 4])) && isequal(size(datasample(X, 2)), [2 2])",
          "[r, a] = tiedrank([10 20 20 5 NaN 20]); isequaln(r, [2 4 4 1 NaN 4]) && a == 12",
          "isequal(nanmean([1 NaN; 3 4]), [2 4]) && isequal(nansum([1 NaN; 3 NaN]), [4 0]) && nanmax([1 NaN 3]) == 3 "
          "&& near(geomean([1 2; 4 8]), [2 4]) && near(harmmean([1 2; 4 8]), [1.6 3.2])",
          "isequal(ismembc([3 5; 1 2], [1 3 4]), logical([1 0; 1 0])) && isequal(ismembc2([3 5 1], [1 3 4]), [2 0 1])",
      });
  for (const char* code :
       {"squareform([1 2 3 4])", "squareform([1 2; 2 0])", "pdist(X, 'foo')", "linkage(pdist(X), 'foo')",
        "randsample(5, 6)", "histcounts(x, [1 3 2])", "kmeans([0; 1], 3)", "knnsearch(X, [1 1], 'K', 9)",
        "pca(X, 'NumComponents', 3)", "pdist2(X, [1 2 3])"})
    EXPECT_EQ(c(code).substr(0, 5), "error") << code;
}

TEST(Interp, DistributionsAndTests) {
  Classes c;
  c("near = @(p, q) all(abs(p(:) - q(:)) <= 1e-13 * abs(q(:))); round4 = @(p, q) all(abs(p(:) - q(:)) < 5.1e-5); a = "
    "[1.2 0.8 2.1 1.7 0.3]; b = [2 3 2.5]");
  expectTrue(
      c,
      {
          "near(tpdf(2.5, 30), 0.021057019220621632)",
          "near(tcdf(40, 3, 'upper'), 1.7190340394579264e-5)",
          "near(chi2pdf(7, 3), 0.031873400451481214)",
          "near(gampdf(7, 30, 0.3), 0.13005551930494339)",
          "near(fpdf(2.5, 3, 7), 0.094786198964367053)",
          "near(fcdf(2.5, 3, 7, 'upper'), 0.14350945627893922)",
          "near(binopdf(30, 100000, 0.0002), 0.0083406157312454407)",
          "near(poisspdf(1100, 1000), 9.4989442422995076e-5)",
          "near(binocdf(3, 1000, 0.01), 0.010072654772014379)",
          "near(nbinpdf(90, 0.5, 0.3), 3.7246447249155333e-16)",
          "near(tinv([0.975 0.5 0.01], 1), [tan(0.475 * pi) 0 tan(-0.49 * pi)]) && near(chi2inv(0.99, 2), -2 * "
          "log(0.01)) && near(expinv(0.5, 2), 2 * log(2)) && near(norminv(1e-16), -8.222082216130437)",
          "near(gaminv(gamcdf(3, 2.5, 2), 2.5, 2), 3) && near(finv(fcdf(3, 4, 7), 4, 7), 3) && near(betainv(0.5, 1, "
          "1), 0.5) && near(wblinv(wblcdf(2, 3, 1.5), 3, 1.5), 2) && near(logninv(logncdf(2, 0.5, 1.5), 0.5, 1.5), 2)",
          "isequal(poissinv([0 0.5 1], 3), [0 3 Inf]) && isequal(binoinv([0 0.5 1], 3, 0.5), [0 1 3]) && "
          "isequal(geoinv(geocdf(0:9, 0.3), 0.3), 0:9) && isequal(nbininv(nbincdf(0:9, 3, 0.3), 3, 0.3), 0:9)",
          "isequaln(chi2cdf(1, [0 -1]), [NaN NaN]) && isnan(normcdf(1, 0, -1)) && isequaln(tcdf([-Inf Inf NaN 0], 3), "
          "[0 1 NaN 0.5]) && isa(normcdf(single(1)), 'single') && isequal(size(normcdf(1, [0; 1], [1 2 3])), [2 3])",
          "rand('twister', 3); randn('twister', 3); s = @(r, m, v) abs(mean(r) - m) < 0.05 * sqrt(v) && abs(var(r) / v "
          "- 1) < 0.1; n = [2e4 1]; s(gamrnd(0.5, 2, n), 1, 2) && s(gamrnd(3, 2, n), 6, 12) && s(betarnd(2, 3, n), "
          "0.4, 0.04) && s(poissrnd(4, n), 4, 4) && s(binornd(10, 0.3, n), 3, 2.1)",
          "s(exprnd(2, n), 2, 4) && s(chi2rnd(3, n), 3, 6) && s(unifrnd(1, 3, n), 2, 1 / 3) && s(normrnd(1, 2, n), 1, "
          "4) && s(geornd(0.3, n), 7 / 3, 0.7 / 0.09) && s(nbinrnd(3, 0.4, n), 4.5, 11.25) && s(trnd(9, n), 0, 9 / 7)",
          "isequal(size(gamrnd(1, 2, 2, 3)), [2 3]) && isequal(size(poissrnd([1 2; 3 4])), [2 2]) && "
          "isequal(size(mvnrnd([1 2], eye(2), 7)), [7 2])",
          "abs(mvnpdf([0.3 1.1], [1 2], [2 0.5; 0.5 1]) - 0.0788) < 5e-5",
          "[h, p, ci, s] = ttest(a); h == 1 && round4([p ci], [0.0186 0.3359 2.1041]) && round4([s.tstat s.sd], "
          "[3.8313 0.7120]) && s.df == 4",
          "[h, p] = ttest(a, 0, 0.01); [q, r] = ttest([1 2 3; 2 4 7], 0, 'Dim', 2); h == 0 && round4(p, 0.0186) && "
          "round4(r, [0.0742; 0.0964])",
          "[h, p] = ttest2(a, b); [q, r, ci, s] = ttest2(a, b, 'Vartype', 'unequal'); round4([p r], [0.0356 0.0266]) "
          "&& round4(s.df, 5.6475)",
          "[h, p, k, v] = kstest([1.2 0.8 -2.1 -1.7 0.3]); h == 0 && round4([p k v], [0.4499 0.3554 0.5633])",
          "[p, t, s] = anova1([1 2 3; 2 3 5; 3 3 9], [], 'off'); round4(p, 0.1123) && isequal(size(t), [4 6]) && s.df "
          "== 6 && round4(t{2, 5}, 3.21875)",
          "round4(anova1([1 2 3 2 3 5], {'a', 'a', 'b', 'b', 'b', 'a'}, 'off'), 1) && round4(kruskalwallis([1 2 3 4 5 "
          "6], [1 1 1 2 2 2], 'off'), 0.0495)",
          "[p, h, s] = signrank([1 2 3 -4 5]); p == 0.4375 && s.signedrank == 11 && h == 0 && abs(signtest([1 2 3 4 5 "
          "6]) "
          " - 0.03125) < 1e-15 && abs(ranksum([1 2 3], [4 5 6 7]) - 2 / 35) < 1e-15",
          "round4(mle([1 2 2.5 4]), [2.375 1.0825]) && round4(gamfit([1 2 2.5 4]), [4.4679 0.5316]) && "
          "round4(wblfit(1:4), [2.8287 2.4532]) && isequal(expfit(1:4), 2.5)",
          "[m, s, mi, si] = normfit([1 2 2.5 4]); round4([m s mi' si'], [2.375 1.25 0.3860 4.3640 0.7081 4.6607])",
          "[f, x, lo, up] = ecdf([3 1 2 2 5]); isequal(f, [0; 0.2; 0.6; 0.8; 1]) && isequal(x, [1; 1; 2; 3; 5]) && "
          "round4(lo(3), 0.1706) && round4(up(2), 0.5506)",
          "[f, x, w] = ksdensity([1 2 2.5 4]); round4([w x(1)], [0.8926 -1.6778]) && round4(ksdensity([1 2 2.5 4], "
          "1:3, 'Bandwidth', 0.5), [0.2287 0.3475 0.1750])",
      });
  EXPECT_EQ(c("ttest([1 2 3], [1 2])").substr(0, 5), "error");
  EXPECT_EQ(c("tcdf(1)").substr(0, 5), "error");
  EXPECT_EQ(c("normcdf(1, 0, 1, 'foo')").substr(0, 5), "error");
}

// Operations that keep the pattern drop the new zeros, also in the first and last columns.
TEST(Interp, SparseValuesInPattern) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  in.eval("F = [0 0.2 1.7 0 0; 0 0 -2.6 0.3 0; 0 0.4 NaN 0 0]; S = sparse(F); C = S + 1i * sparse(F .* (F > 1));");
  for (const char* f : {"round(x)", "2 * x", "x / 4", "x * 0.5i", "-x", "abs(x)", "real(x)", "imag(x)", "conj(x)",
                        "x + x", "x - x", "x .* x", "x > 0", "x .* [0 1 1 0 0]", "round(x(:, 1))", "round(x(:, []))"})
    for (const char* x : {"S", "C"}) {
      const std::string g = std::string("f = @(x) ") + f + "; ";
      EXPECT_TRUE(isTrue(g + "s = f(" + x + "); d = f(full(" + x +
                         ")); issparse(s) && isequaln(full(s), d) && "
                         "nnz(s) == nnz(d) && numel(nonzeros(s)) == nnz(d) && isreal(s) == isreal(d)"))
          << f << " " << x;
    }
  EXPECT_TRUE(isTrue("[i, j, v] = find(round(S)); isequaln([i j v], [1 3 2; 2 3 -3; 3 3 NaN])"));
}

// Functions of two arrays give the values of the full arrays, and need only the memory of the stored values.
TEST(Interp, SparseFunctionsOfTwoArrays) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  q.in.eval(
      "S = sparse([1 3 2], [2 1 2], [5 -7.5 3], 3, 4); T = sparse([1 2 3], [2 2 4], [2 3 -1], 3, 4); e = sparse(0, 4);"
      "I = sparse([1 5 7e8], [2 700 1200], [3 5.5 -8], 7.15e8, 1220); J = sparse([1 7], [2 9], [2 4], 7.15e8, 1220);");
  for (const char* f : {"mod", "rem", "hypot", "atan2", "xor", "max", "min"}) {
    const std::string g(f);
    for (const std::string args : {"S, T", "S, 1", "S, 0", "S, -3", "S, sparse(2)", "S, NaN", "S, S", "e, e", "e, 2",
                                   "S > 0, 2", "S, full(T)", "S(1, 2), T(1, 2)"}) {
      if (g == "xor" && args == "S, NaN") continue;
      const std::string full = "[c{:}] = deal(" + args + "); d = cellfun(@full, c, 'UniformOutput', false); ";
      yes("c = cell(1, 2); " + full + "r = " + g + "(c{:}); issparse(r) && isequaln(full(r), " + g + "(d{:}))");
    }
    if (g == "rem") continue;  // rem(0, 0) is NaN
    yes("r = " + g + "(I, J); issparse(r) && nnz(r) <= 5 && isequal(size(r), size(I)) && full(r(1, 2)) == " + g +
        "(3, 2)");
  }
  yes("issparse(mod(3, S)) && isequal(full(mod(3, S)), mod(3, full(S))) && ~issparse(atan2(1, S))");
  yes("isequal(nonzeros(mod(I(:), 1)), 0.5) && isequal(nonzeros(rem(I, 2)), [1; 1.5]) && isequal(nonzeros(max(I, 0)), "
      "[3; 5.5]) && isequal(nonzeros(min(I, 4)), [3; 4; -8])");
}

TEST(Interp, SparseLuFactors) {
  Interp in;
  const auto isTrue = [&](const std::string& code) { return in.eval(code).scalarDouble() == 1; };
  in.eval("n = 400; rand('twister', 5); S = sprand(n, n, 0.01) + spdiags(rand(n, 1), 0, n, n); I = speye(n);");
  for (const char* threshold : {"", ", 1.0", ", 0.1", ", 0", ", [0.5 0.001]"}) {
    const std::string args = std::string("(S") + threshold;
    EXPECT_TRUE(isTrue("[L, U, p] = lu" + args +
                       ", 'vector'); norm(S(p, :) - L * U, 1) < 1e-13 * norm(abs(L) * abs(U), 1) && istril(L) && "
                       "istriu(U) && isequal(full(diag(L)), ones(n, 1)) && isequal(sort(p), (1:n)')"))
        << threshold;
    EXPECT_TRUE(isTrue("[L, U, P, Q, R] = lu" + args +
                       "); norm(P * (R \\ S) * Q - L * U, 1) < 1e-13 * norm(abs(L) * abs(U), 1)"))
        << threshold;
  }
  EXPECT_TRUE(isTrue("[L, U, p] = lu(S, 1.0, 'vector'); full(max(abs(L(:)))) == 1"));
  EXPECT_TRUE(isTrue("[L, U, p] = lu(S, 0.1, 'vector'); full(max(abs(L(:)))) <= 10 + 1e-12"));
  EXPECT_TRUE(isTrue("[L, U] = lu(S); norm(S - L * U, 1) < 1e-12"));
  EXPECT_TRUE(
      isTrue("T = S(:, 1:300); [L, U, P, Q] = lu(T); isequal(size(L), [400 300]) && norm(P*T*Q - L*U, 1) < 1e-8"));
  EXPECT_TRUE(
      isTrue("T = S(1:300, :); [L, U, P, Q] = lu(T); isequal(size(U), [300 400]) && norm(P*T*Q - L*U, 1) < 1e-8"));
  EXPECT_TRUE(isTrue("T = S; T(:, 7) = 0; T(9, :) = 0; [L, U, P] = lu(T); norm(P * T - L * U, 1) < 1e-12"));
  // The columns of the four-output form keep the factors sparse.
  EXPECT_TRUE(isTrue("A = gallery('poisson', 30); [L, U, P, Q] = lu(A); [K, V, P] = lu(A); nnz(L) < 0.7 * nnz(K)"));
  for (const char* bad :
       {"lu(S, 2)", "lu(S, -1)", "lu(S, NaN)", "lu(S, [])", "lu(S, 1, 1)", "[a, b, c, d] = lu(eye(2))"})
    EXPECT_THROW(in.eval(bad), Eigenkleid::Error) << bad;
}

TEST(Interp, GraphicsWithoutDisplay) {
  Classes c;
  expectTrue(
      c,
      {
          "f = figure('Visible', 'off'); h = plot(1:3, [1 4 9], 'r--o'); isequal(h.YData, [1 4 9]) && h.Marker == 'o' "
          "&& strcmp(h.LineStyle, '--') && isequal(h.Color, [1 0 0])",
          "hold on; g = plot([1 2; 3 4]); numel(g) == 2 && numel(findobj(f, 'Type', 'line')) == 3 && "
          "isequal(findobj(f, 'Type', 'line'), [g(2); g(1); h])",
          "g(1).LineWidth = 3; g(1).LineWidth == 3 && g(2).LineWidth ~= 3",
          "w = g; w(2) = []; k = [gca; w]; numel(w) == 1 && isequal(size(k), [2 1]) && all(ishandle(k))",
          "k = zeros(1, 0); k = [k g(1)]; k(end + 1) = gca; numel(k) == 2",
          // CORA compares these names.
          "strcmp(class(h), 'matlab.graphics.chart.primitive.Line') && isa(h, 'matlab.graphics.chart.primitive.Line')",
          "strcmp(class(patch([0 1 1], [0 0 1], 'g')), 'matlab.graphics.primitive.Patch')",
          "title('T'); ax = gca; ax.XLabel.String = 'x'; strcmp(get(get(gca, 'Title'), 'String'), 'T') && "
          "strcmp(ax.XLabel.String, 'x')",
          "xlim([0 5]); isequal(ax.XAxis.Limits, [0 5]) && strcmp(ax.XLimMode, 'manual') && isequal(ylim, [0 10])",
          "l = legend('a', 'b', 'c'); isequal(ax.Legend, l) && strcmp(h.DisplayName, 'a')",
          "ax.Toolbar = []; isempty(ax.Toolbar)",
          "hold off; plot(1:2); isscalar(findobj(f, 'Type', 'line')) && ~ishandle(h)",
          "isequal(get(findobj(0, 'Tag', 'no such tag'), 'Name'), [])",
          "isequal(size(get(findobj(0, 'Tag', 'no such tag'), {'Tag', 'Type'})), [0 2])",
          "set(gca, 'XTickLabel', {'a', 'b', 'c'}); isequal(get(gca, 'XTickLabel'), {'a'; 'b'; 'c'})",
          "a = subplot(1, 2, 1); b = subplot(1, 2, 2); a ~= b && isequal(subplot(1, 2, 1), a)",
          "s = surf(magic(4)); isequal(clim, [1 16]) && isequal(get(gca, 'View'), [-37.5 30]) && strcmp(s.Type, "
          "'surface')",
          "p = patch([0 1 1], [0 0 1], 'g'); isequal(p.Faces, 1:3) && isequal(p.Vertices, [0 0; 1 0; 1 1])",
          "set(groot, 'defaultLineLineWidth', 4); t = line([0 1], [0 1]); set(groot, 'defaultLineLineWidth', "
          "'remove'); t.LineWidth == 4",
          "setappdata(f, 'n', 7); isappdata(f, 'n') && getappdata(f, 'n') == 7",
          "[X, Y, Z] = meshgrid(linspace(-1, 1, 21)); v = isosurface(X, Y, Z, X.^2 + Y.^2 + Z.^2, 0.5); r = "
          "sqrt(sum(v.vertices.^2, 2)); all(abs(r - sqrt(0.5)) < 0.01) && size(v.vertices, 1) - size(v.faces, 1) / 2 "
          "== 2",
          "try, x = 1:3; x(2) = containers.Map; ok = false; catch e, ok = true; end; ok",
          "try, quiver(1:2, 3, eye(2), eye(2)); ok = false; catch e, ok = strcmp(e.identifier, "
          "'Eigenkleid:quiver:badInput'); end; ok",
          "n = figure(41); m = figure(42); set(groot, 'CurrentFigure', 41); ok = isequal(gcf, n); delete([n m]); ok",
          "try, set(groot, 'CurrentFigure', 77); ok = false; catch e, ok = true; end; ok",
          "close(f); ~ishandle(f) && isempty(findall(groot, 'Type', 'figure'))",
          "try, print('-dpng', 'x.png'); ok = false; catch e, ok = strcmp(e.identifier, "
          "'Eigenkleid:graphics:noDisplay'); end; ok",
      });
}

TEST(Interp, GraphicsInFiles) {
  Classes c;
  c("f = tempname(); h = figure('Visible', 'off', 'Name', 'N'); x = subplot(1, 2, 1); p = plot(1:3, [4 5 6; 1 2 3]', "
    "'LineWidth', 2); title('T'); legend('a', 'b'); colorbar; subplot(1, 2, 2); surf(magic(4)); axes(x); "
    "setappdata(h, 'k', {1, 'z'})");
  expectTrue(
      c,
      {
          "hgsave(h, f); g = hgload(f); isfile([f '.fig']) && g ~= h && isequal(gcf, g) && strcmp(g.Name, 'N')",
          "a = findall(h); b = findall(g); isequal(get(a, 'Type'), get(b, 'Type')) && ~any(ismember(a, b))",
          "ok = true; for k = 1:numel(a), q = get(a(k)); w = get(b(k)); ok = ok && isequal(fieldnames(q), "
          "fieldnames(w)); for n = setdiff(fieldnames(q), {'FileName', 'Number'})', ok = ok && "
          "(isobject(q.(n{1})) || isequaln(q.(n{1}), w.(n{1}))); end, end, ok",
          "y = g.CurrentAxes; strcmp(y.Title.String, 'T') && isequal(y.Title.Parent, y) && "
          "isequal(y.Legend.Axes, y) && isequal(y.Legend.Parent, g) && isequal(y.Legend.String, {'a', 'b'})",
          "y.XAxis.Limits = [0 7]; isequal(y.XLim, [0 7]) && ~isequal(x.XLim, [0 7])",
          "isequal(getappdata(g, 'k'), {1, 'z'}) && strcmp(g.FileName, [f '.fig'])",
          "[g, old] = hgload(f, struct('Name', 'M', 'Visible', 'on')); strcmp(g.Name, 'M') && isequal(old{1}, "
          "struct('Name', 'N', 'Visible', 'off'))",
          "hgsave(p, f); q = hgload(f); isequal(size(q), [2 1]) && isequal(q(1).Parent, gca) && isequal(q(2).YData, "
          "1:3)",
          "savefig(h, f); a = openfig(f, 'new', 'visible'); b = openfig(f, 'reuse', 'invisible'); a == b && "
          "strcmp(b.Visible, 'off') && openfig(f) ~= a",
          "set(p(1), 'ButtonDownFcn', @(varargin) 1); lastwarn(''); hgsave(p(1), f); b = get(hgload(f), "
          "'ButtonDownFcn'); isempty(lastwarn) && b(2, 3) == 1",
          "function el_ownCallback(varargin), end; set(p(1), 'ButtonDownFcn', @el_ownCallback); hgsave(p(1), f); [~, "
          "i] = lastwarn; strcmp(i, 'Eigenkleid:hgsave:notStored') && isempty(get(hgload(f), 'ButtonDownFcn'))",
      });
  EXPECT_EQ(c("save([f '.fig'], 'f', '-mat'); hgload(f)"), "error Eigenkleid:hgload:badFile");
  // A figure file from before the project was renamed. old-name
  EXPECT_EQ(
      c("g = figure; plot(1:3, [4 5 6]); hgsave(g, f); s = load([f '.fig'], '-mat'); EigenLabObjects = "  // old-name
        "s.EigenkleidObjects; save([f '.fig'], 'EigenLabObjects'); close(g); g = hgload(f); k = findobj(g, "  // old-name
        "'Type', 'line'); r = isequal(k.YData, [4 5 6]); close(g); r"),
      "logical 1x1 1");
  EXPECT_EQ(c("g = figure; plot(1:3, [4 5 6]); hgsave(g, f); s = load([f '.fig'], '-mat'); EigenKleidObjects = "
              "s.EigenkleidObjects; save([f '.fig'], 'EigenKleidObjects'); close(g); g = hgload(f); k = findobj(g, "
              "'Type', 'line'); r = isequal(k.YData, [4 5 6]); close(g); r"),
            "logical 1x1 1");
  EXPECT_EQ(c("EigenkleidObjects = {struct('Type', 'line')}; save([f '.fig'], 'EigenkleidObjects'); hgload(f)"),
            "error Eigenkleid:hgload:badFile");
  EXPECT_EQ(c("delete([f '.fig']); hgload(f)"), "error Eigenkleid:hgload:fileNotFound");
  EXPECT_EQ(c("hgsave(groot, f)"), "error Eigenkleid:hgsave:badInput");
  EXPECT_EQ(c("savefig(x, f)"), "error Eigenkleid:savefig:badInput");
}

// Octave has these functions only in a package. The numbers are from SciPy 1.18.1.
TEST(Interp, FilterDesign) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-13 * max(abs(y(:))))");
  expectTrue(
      c,
      {
          "[b, a] = butter(3, 0.4); near(b, [0.0985311609239271 0.2955934827717812 0.2955934827717812 "
          "0.0985311609239271]) && near(a, [1 -0.5772405248063026 0.4217870486895616 -0.0562972364918426])",
          "[d, e] = butter(3, 0.4, 'high'); near(d, 0.2569156012484633 * [1 -3 3 -1]) && near(e, a)",
          "[b, a] = butter(2, [0.2 0.5]); near(b, 0.1311064399166259 * [1 0 -2 0 1]) && near(a, [1 -1.4000685161680915 "
          "1.2722149379250074 -0.6584184943899084 0.2722149379250072])",
          "[b, a] = butter(2, [1 3], 'stop', 's'); near(b, [1 0 6 0 9]) && near(a, [1 2 * sqrt(2) 10 6 * sqrt(2) 9])",
          "[b, a] = butter(2, 2, 's'); near(b, [0 0 4]) && near(a, [1 2 * sqrt(2) 4])",
          "[z, p, k] = butter(5, 0.3); isequal(z, -ones(5, 1)) && numel(p) == 5 && sum(imag(p) == 0) == 1 && "
          "all(abs(p) < 1) && isscalar(k)",
          // The gain at the edges is 1/sqrt(2).
          "[b, a] = butter(4, [0.1 0.7], 'stop'); h = abs(freqz(b, a, pi * [0.1 0.7 0 1])); max(abs(h(:) - "
          "[sqrt([0.5; 0.5]); 1; 1])) < 1e-12",
          "[n, w] = buttord(0.2, 0.3, 1, 40); n == 12 && near(w, 0.2107752731362217)",
          "[n, w] = buttord(0.3, 0.2, 1, 40); n == 12 && near(w, 0.285743646702934)",
          "[n, w] = buttord([0.2 0.5], [0.1 0.6], 1, 40); n == 11 && near(w, [0.1940884071855022 0.5101870368546043])",
          // A program without the free edge of the passband needs the order 12 here. The number is from RunMat.
          "[n, w] = buttord([0.1 0.6], [0.2 0.5], 1, 40); n == 11 && all(abs(w - [0.153788370740337 "
          "0.586972442127771]) < 1e-11)",
          "[z, p, k] = butter(3, [0.2 0.5]); s = zp2sos(z, p, k); near(s, [0.0495329963572532 0.0990659927145063 "
          "0.0495329963572532 1 -0.6750803037670938 0.3249196962329064; 1 0 -1 1 -0.0840577341830756 "
          "0.5859192139686878; 1 -2 1 1 -1.3614648386763923 0.7236248254696609])",
          "[t, g] = zp2sos(z, p, k); g == k && isequal(t(:, 1), [1; 1; 1]) && near(t(2:3, :), s(2:3, :))",
          "[b, a] = zp2tf(z, p, k); [t, g] = tf2sos(b, a); [d, e] = sos2tf(t, g); max(abs([b - d, a - e])) < 1e-13",
          "[z, p, k] = tf2zp([0 2 6], [2 6 4]); isequal(z, -3) && near(sort(p), [-2; -1]) && k == 1",
          "isequal(zp2sos([], 0.5, 2), [2 0 0 1 -0.5 0]) && isequal(tf2sos(3, 1), [3 0 0 1 0 0])",
          "[b, a] = zp2tf([], [-1; -2], 3); isequal(b, [0 0 3]) && isequal(a, [1 3 2])",
      });
  EXPECT_EQ(c("butter(uint16(1), 0.5)"), "error Eigenkleid:butter:badInput");
  EXPECT_EQ(c("butter(2, 1)"), "error Eigenkleid:butter:badInput");
  EXPECT_EQ(c("butter(2, [0.5 0.2])"), "error Eigenkleid:butter:badInput");
  EXPECT_EQ(c("butter(2, 0.5, 'stop')"), "error Eigenkleid:butter:badInput");
  EXPECT_EQ(c("buttord(uint8(1), 2, 1, 40, 's')"), "error Eigenkleid:buttord:badInput");
  EXPECT_EQ(c("buttord([0.1 0.4], [0.2 0.5], 1, 40)"), "error Eigenkleid:buttord:badInput");
  EXPECT_EQ(c("zp2sos([], [1i; 2], 1)"), "error Eigenkleid:zp2sos:badInput");
}

TEST(Interp, SignalsAndSpectra) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-13 * max(abs(y(:)))); x = [1 5 2 8 3 9 1 "
    "4 2 7]; [b, a] = butter(2, 0.3)");
  expectTrue(
      c,
      {
          "y = [1.0108016650639322 2.963243236341478 4.491921487834902 5.375483401149426 5.474044270957373 "
          "4.791201180395559 3.814650628109173 3.517698786265474 4.654464369327711 6.984354537535385]; "
          "near(filtfilt(b, a, x), y) && near(filtfilt(b, a, [x; 2 * x]'), [y; 2 * y]')",
          "near(filtfilt([1 2 1] / 4, 1, [1:7 9]'), [1:5 6.0625 7.375 9]') && isequal(filtfilt(2, 1, 1:3), [4 8 12])",
          "near(filtfilt(b, a, 5 * ones(1, 20)), 5 * ones(1, 20)) && isa(filtfilt(b, a, single(x)), 'single')",
          "near(hilbert([1 2 4 3]), [1+0.5i 2-1.5i 4-0.5i 3+1.5i]) && near(hilbert([1; 2; 4; 3; 7]), "
          "[1+3.2229920427763257i; 2-2.427844144709441i; 4+0.2563143261713826i; 3-1.991918627906224i; "
          "7+0.940456403667957i])",
          "z = hilbert([x; 2 * x]'); near(z(:, 2), 2 * hilbert(x')) && numel(hilbert(x, 16)) == 16 && "
          "isempty(hilbert([]))",
          "isequal(upsample([1 2 3], 2), [1 0 2 0 3 0]) && isequal(upsample([1; 2], 3, 1), [0; 1; 0; 0; 2; 0]) && "
          "isequal(upsample([1 2; 3 4], 2), [1 2; 0 0; 3 4; 0 0]) && isa(upsample(int8(1), 2), 'int8')",
          "isequal(downsample(1:7, 3), [1 4 7]) && isequal(downsample([1 2; 3 4; 5 6], 2, 1), [3 4])",
          "isequal(medfilt1(x), [1 2 5 3 8 3 4 2 4 2]) && isequal(medfilt1(x', 5), medfilt1(x, 5)') && "
          "isequal(medfilt1([x; x + 1], 3, [], 2), [medfilt1(x); medfilt1(x + 1)])",
          "isequal(medfilt1([4 8 2 6], 2), [2 6 5 4]) && isequal(medfilt1(x, 1), x)",
          "[v, k] = findpeaks(x); isequal(v, [5 8 9 4]) && isequal(k, [2 4 6 8])",
          "[v, k] = findpeaks(x', 'MinPeakHeight', 5, 'MINPEAKDISTANCE', 3); isequal(v, [5; 9]) "
          "&& isequal(k, [2; 6])",
          "[v, k] = findpeaks([1 3 3 1 2 2 5 5]); isequal(v, 3) && isequal(k, 2) && isempty(findpeaks([1 2 3]))",
          "[p, f] = pwelch(x, 4, 2, 5, 10); near(f, [0; 2; 4]) && near(p, [4.602240113465711; 5.259380453776447; "
          "2.90239578516899])",
          // The density has the mean power of a long signal, and the power of a sine is that of its amplitude.
          "t = (0:999)'; s = 3 * cos(2 * pi * t / 8); [p, f] = pwelch(s, 80, 40, 80, 8); abs(sum(p) * 0.1 - 4.5) < "
          "0.02 "
          "&& f(11) == 1 && abs(max(pwelch(s, 80, 40, 80, 8, 'power')) - 4.5) < 0.02",
          "u = sin(t .^ 2); [p, f] = pwelch(u); isequal(size(p), [129 1]) && f(end) == pi && near(pwelch([u -u]), [p "
          "p])",
          "[q, f] = pwelch(u, 50, 10, 64, 2, 'twosided'); p = pwelch(u, 50, 10, 64, 2); near(p, [q(1); 2 * q(2:32); "
          "q(33)]) && f(end) < 2 && near(pwelch(u, 50, 10, f, 2), q)",
          "[r, g] = pwelch(u, 50, 10, 64, 2, 'centered'); near(r, circshift(q, 31)) && g(1) == -31 / 32 && g(end) == 1",
          // Fewer frequencies than samples in a segment give the same spectrum at fewer places.
          "r = pwelch(u, 50, 10, 16, 2, 'twosided'); near(r, q(1:4:end))",
          "[S, f, t, p] = spectrogram(x, 4, 2, 8, 10); w = hamming(4)'; X = fft(x(3:6) .* w, 8); isequal(size(S), [5 "
          "4]) "
          "&& near(S(:, 2), X(1:5).') && near(t, [0.2 0.4 0.6 0.8]) && near(mean(p, 2), pwelch(x, 4, 2, 8, 10))",
          "[S, f] = spectrogram(x + 1i, 4, 2, 8, 10, 'yaxis', 'center'); isequal(size(S), [8 4]) && f(4) == 0",
          "[S, f, t, p] = spectrogram(x, 4, 2, 8, 10, 'MinThreshold', 0); all(p(:) == 0 | p(:) >= 1) && any(p(:) == 0)",
      });
  EXPECT_EQ(c("filtfilt(b, a, 1:6)"), "error Eigenkleid:filtfilt:badInput");
  EXPECT_EQ(c("upsample(1:3, 2, 2)"), "error Eigenkleid:upsample:badInput");
  EXPECT_EQ(c("downsample(1:3, 1.5)"), "error Eigenkleid:downsample:badInput");
  EXPECT_EQ(c("findpeaks(x, 'No', 1)"), "error Eigenkleid:findpeaks:badOption");
  EXPECT_EQ(c("pwelch(x, 4, 4)"), "error Eigenkleid:pwelch:badInput");
  EXPECT_EQ(c("pwelch(x, 4, 2, 8, 10, 'yaxis')"), "error Eigenkleid:pwelch:badOption");
  EXPECT_EQ(c("spectrogram([x; x], 4)"), "error Eigenkleid:spectrogram:badInput");
}

TEST(Interp, FirAndSamplingRates) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-13 * max(abs(y(:))))");
  expectTrue(
      c,
      {
          "near(fir1(4, 0.3), [0.0201037082682854 0.2308666818054219 0.4980592198525855 0.2308666818054219 "
          "0.0201037082682854])",
          // An odd order is one higher for the types that need a gain at the highest frequency.
          "near(fir1(5, 0.3, 'high'), [-0.0026022584415488 -0.0465518937967367 -0.1967196302461581 0.6944600102180596 "
          "-0.1967196302461581 -0.0465518937967367 -0.0026022584415488])",
          "near(fir1(4, [0.2 0.5]), [-0.0319867778106506 0.1871636309832901 0.7924562667427429 0.1871636309832901 "
          "-0.0319867778106506])",
          "near(fir1(4, [0.2 0.5], 'stop'), [0.0207880359311876 -0.1216366433944675 1.20169721492656 "
          "-0.1216366433944675 0.0207880359311876])",
          "near(fir1(4, 0.3, hamming(5)), fir1(4, 0.3)) && near(fir1(4, 0.3, 'low', ones(1, 5), 'noscale'), 0.3 * "
          "sinc(0.3 * (-2:2))) && fir1(0, 0.3) == 1",
          "near(resample(1:10, 1, 2), [1.0071781072256252 2.8943015680668993 5.21187799843439 6.633169790865862 "
          "9.74982643142522])",
          "near(resample((1:10)', 3, 2), [1.0006061735537772; 1.7186073660614283; 2.28248038462471; 3.001818520661332; "
          "3.7462627117594014; 4.235057252132294; 5.003030867768886; 5.8460732835563345; 6.104266405910671; "
          "7.004243214876441; 8.088746905815137; 7.759100047178745; 9.005455561983995; 11.099218539511899; "
          "7.012078252334854])",
          "isequal(resample(1:10, 4, 2), resample(1:10, 2, 1)) && isequal(resample(1:3, 5, 5), 1:3)",
          "x = cos((0:39) .^ 1.5); y = resample([x; 2 * x]', 2, 7); near(y, [resample(x, 2, 7); 2 * resample(x, 2, "
          "7)]') "
          "&& size(y, 1) == 12",
          "isequal(resample(1:5, 2, 1, [0 1 0]), upsample(1:5, 2)) && isequal(resample(1:5, 2, 1, 1:4), [5 8 9 14 13 "
          "20 17 26 15 20])",
          "[y, h] = resample(x, 2, 3); isequal(size(h), [1 61]) && near(sum(h), 2) && near(resample(x, 2, 3, h), y)",
          "near(decimate(x, 4), [0.9761645501362411 -0.2268550050905123 0.176867471927561 -0.3605618147785601 "
          "0.1735459749900627 0.0475029762555182 -0.3564960161994594 0.1878949152099592 -0.0734277391947302 "
          "-0.0065882053085175])",
          // The Chebyshev filter has its loss of 0.05 dB also at the frequency 0, once in each direction.
          "near(decimate(ones(50, 1), 5), 10 ^ (-0.1 / 20) * ones(10, 1)) && near(decimate(3 * ones(1, 50), 5, 'fir'), "
          "3 * "
          "ones(1, "
          "10)) && near(decimate(x, 3, 8, 'iir'), decimate(x, 3)) && isequal(decimate(x, 1), x)",
          "isa(decimate(single(x), 2), 'single') && isa(resample(single(x), 2, 3), 'single')",
      });
  EXPECT_EQ(c("fir1(4, 0.3, ones(4, 1))"), "error Eigenkleid:fir1:badInput");
  EXPECT_EQ(c("fir1(4, [0.2 0.5], 'low')"), "error Eigenkleid:fir1:badInput");
  EXPECT_EQ(c("fir1(4, 0.3, 'no')"), "error Eigenkleid:fir1:badOption");
  EXPECT_EQ(c("resample(1:10, 1.5, 1)"), "error Eigenkleid:resample:badInput");
  EXPECT_EQ(c("decimate(1:24, 2)"), "error Eigenkleid:decimate:badInput");
}

// The behavior is that of RunMat; the numbers are exact or from SciPy 1.18.1.
TEST(Interp, ControlModels) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-12 * max([abs(y(:)); 1])); is = @(s, n, d) "
    "near(s.Numerator{1}, n) && near(s.Denominator{1}, d); s = tf('s'); H = tf(1, [1 1]); t = [0; 1; 2.5]");
  expectTrue(
      c,
      {
          "G = (s + 2) / (s^2 + 3 * s + 5); is(G, [1 2], [1 3 5]) && G.Ts == 0 && strcmp(G.Variable, 's') && isa(G, "
          "'tf')",
          "z = tf('z', 0.5); z.Ts == 0.5 && strcmp(z.Variable, 'z') && is(1 / z, 1, [1 0])",
          "is(H * tf(2, [1 2]), 2, [1 3 2]) && is(H + tf(2, [1 2]), [3 4], [1 3 2]) && is(H - 3, [-3 -2], [1 1]) && "
          "is(H "
          "+ H, 2, [1 1])",
          "is(H^2, 1, [1 2 1]) && is(H^-1, [1 1], 1) && is(2.5 * H, 2.5, [1 1]) && is(-H, -1, [1 1]) && is(H / 2, 1, "
          "[2 2]) && is(2 \\ s, [1 0], 2) && is(2 ./ s, 2, [1 0])",
          "is(feedback(H, 1), 1, [1 2]) && is(feedback(H, tf(2, [1 2]), 1), [1 2], [1 3 0]) && is(series(H, 2), 2, [1 "
          "1]) && is(parallel(H, H), 2, [1 1])",
          "is(minreal(tf([1 1], [1 3 2])), 1, [1 2]) && is(minreal(tf([2 2], [1 3 5])), [2 2], [1 3 5])",
          "[n, d] = tfdata(G, 'v'); [m, e] = tfdata(G); isequal(n, [0 1 2]) && isequal(d, [1 3 5]) && isequal(m, {n}) "
          "&& "
          "isequal(e, {d})",
          "Q = ss([0 1; -2 -3], [0; 1], [1 0], 0); isequal(Q.A(:, 2), [1; -3]) && Q.D == 0 && near(sort(pole(Q)), [-2; "
          "-1]) && is(tf(Q), 1, [1 3 2])",
          "[A, B, C, D] = tf2ss([2 0 1], [1 1 4]); isequal(A, [-1 -4; 1 0]) && isequal(B, [1; 0]) && isequal(C, [-2 "
          "-7]) && D == 2",
          "[b, a] = ss2tf([0 1; -2 -3], eye(2), [1 0; 1 1], zeros(2), 2); near(b, [0 0 1; 0 1 1]) && near(a, [1 3 2])",
          "[x, k] = zero(tf([3 6], [1 3 5])); x == -2 && k == 3 && isempty(zero(H)) && near(sort("
          "zero(ss(tf([1 3 2], [1 4 5 6])))), [-2; -1])",
          "dcgain(G) == 0.4 && dcgain(tf(1, [1 0])) == Inf && near(dcgain(Q), 0.5) && dcgain(tf(1, [1 -0.5], 0.1)) == "
          "2",
          "isstable(H) && ~isstable(tf(1, [1 -1])) && ~isstable(tf(1, [1 0])) && isstable(tf(1, [1 -0.5], 0.1))",
          "[w, d, p] = damp(tf(1, [1 0.4 1])); near(w, [1; 1]) && near(d, [0.2; 0.2]) && near(real(p), [-0.2; -0.2])",
          // Two inputs and outputs, and a loop with D.
          "M = ss([0 1; -2 -3], eye(2), eye(2), 0); near(dcgain(2 * M + M), -3 * inv(M.A)) && isequal(size((M * M).A), "
          "[4 "
          "4]) && near(feedback(M, eye(2)).A, M.A - eye(2))",
          "P = ss(-1, 2, 1, 0.5); R = ss(-3, 1, 2, 0.25); w = [0 1 9]; near(freqresp(feedback(P, R), w), "
          "freqresp(feedback(tf(P), tf(R)), w)) && near(freqresp(inv(P) * P, w), ones(1, 1, 3))",
      });
  EXPECT_EQ(c("tf(1, [1 1], 0.1) * H"), "error Eigenkleid:mtimes:badInput");
  EXPECT_EQ(c("ss([1 2], 1, 1, 0)"), "error Eigenkleid:ss:badInput");
  EXPECT_EQ(c("ss([0 1; -2 -3], [0; 1], [1 0], [0 0])"), "error Eigenkleid:ss:badInput");
  EXPECT_EQ(c("zero(M)"), "error Eigenkleid:zero:badInput");
}

TEST(Interp, ControlResponses) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-12 * max([abs(y(:)); 1])); H = tf(1, [1 "
    "1]); "
    "t = [0; 1; 2.5]");
  expectTrue(
      c,
      {
          "[y, x] = step(H, t); near(y, 1 - exp(-t)) && isequal(x, t) && near(impulse(H, t), exp(-t))",
          "[y, x] = step(H); isequal(size(y), [101 1]) && near(x, linspace(0, 5, 101)') && near(step(H, 3), 1 - "
          "exp(-linspace(0, 3, 101)'))",
          "[~, x] = step(tf(1, [1 0.4 1])); [~, u] = step(tf(1, [1 0])); near(x(end), 25) && u(end) == 10",
          "[y, x] = step(tf(1, [1 -0.5], 0.1), 0:0.1:0.3); near(y, [0; 1; 1.5; 1.75]) && near(impulse(tf(1, [1 -0.5], "
          "0.1), 0:0.1:0.3), [0; 10; 5; 2.5])",
          "isequal(size(step(ss([0 1; -2 -3], eye(2), eye(2), 0), t)), [3 2 2])",
          // A circuit with a resonance at 1e9 rad/s.
          "w = 1e9; r = 0.01; y = step(tf(1, [1/w^2 2*r/w 1]), [1 2] * 1e-9); v = [1; 2]; q = sqrt(1 - r^2); max(abs(y "
          "- "
          "(1 - exp(-r * v) .* (cos(q * v) + r / q * sin(q * v))))) < 1e-12",
          "[re, im, w] = nyquist(H, [0 1 2]); near(re, [1; 0.5; 0.2]) && near(im, [0; -0.5; -0.4]) && isequal(w, [0; "
          "1; "
          "2])",
          "[~, ~, w] = nyquist(H); numel(w) == 200 && near(w([1 end]), [0.01; 100])",
          "[m, p] = bode(tf(1, [1 2 1 0]), [0.1 1 10]); near(m(:), [1/0.101; 0.5; 1/1010]) && near(p(:), -90 - 2 * "
          "atand([0.1; 1; 10]))",
          "[~, p] = bode(tf([1 -1], [1 2 1 0]), [0.1 7]); isequal(round(p(:), 2), [72.87; -155.61])",
          "[m, p, w] = bode(H, {0.1, 10}); isequal(size(m), [1 1 200]) && near(w([1 end]), [0.1; 10])",
          "isequal(freqresp(H, [0 1]), reshape([1, 0.5 - 0.5i], 1, 1, 2))",
          "[r, k] = rlocus(tf(1, [1 1]), [0 1 3]); isequal(r, [-1 -2 -4]) && isequal(k, [0 1 3])",
          "r = rlocus(tf([1 2], [1 3 4]), 0:0.1:8); all(all(abs(diff(r, 1, 2)) < 0.8))",
          "q = stepinfo([0 .5 1.2 .9 1 1], 0:5); near(q.RiseTime, 1 + 0.4 / 0.7 - 0.2) && q.SettlingTime == 4 && "
          "q.SettlingMin == 0.9 && near(q.Overshoot, 20) && q.PeakTime == 2 && q.SteadyStateValue == 1",
          "q = stepinfo([0 .5 1.2 .9 1 1], 0:5, 1, 'SettlingTimeThreshold', 0.3); q.SettlingTime == 2",
          "q = stepinfo(H); abs(q.RiseTime - log(9)) < 1e-3 && q.Overshoot == 0 && "
          "isnan(stepinfo(tf(1, [1 -1])).RiseTime)",
          "f = figure('Visible', 'off'); step(H, 'b', tf(2, [1 2]), 'r--', 2); n = numel(findobj(f, 'Type', 'line')); "
          "bode(H); nyquist(H); rlocus(H); impulse(H); close(f); n == 2",
      });
  EXPECT_EQ(c("step(tf([1 0 0], [1 1]))"), "error Eigenkleid:step:badInput");
  EXPECT_EQ(c("impulse(tf([1 0], [1 1]))"), "error Eigenkleid:impulse:badInput");
  EXPECT_EQ(c("impulse(H, uint8(1))"), "error Eigenkleid:impulse:badInput");
  EXPECT_EQ(c("lsim(tf([1 0 0], [1 1]), [0 1], [0 1])"), "error Eigenkleid:lsim:badInput");
}

TEST(Interp, RiccatiAndLyapunov) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-12 * max([abs(y(:)); 1])); A = [0 1; 0 0]; "
    "B "
    "= [0; 1]; r = sqrt(3)");
  expectTrue(
      c,
      {
          "[K, X, e] = lqr(A, B, eye(2), 1); near(K, [1 r]) && near(X, [r 1; 1 r]) && near(sort(imag(e)), [-0.5; 0.5]) "
          "&& near(real(e), -[r; r] / 2)",
          "near(lqr(ss(A, B, [1 0], 0), eye(2), 1), [1 r]) && near(lqr(A, B, eye(2), 1, [0; 0.1]), [1 r])",
          "[X, L, G] = care(A, B, eye(2)); near(X, [r 1; 1 r]) && near(G, [1 r]) && all(real(L) < 0)",
          "D = [1 1; 0 1]; [K, X, e] = dlqr(D, B, eye(2), 1); near(K, [0.422082440385453 1.243928853903713]) && "
          "near(D' * X * D - X - (D' * X * B) * K + eye(2), zeros(2)) && all(abs(e) < 1)",
          "near(lqr(ss(D, B, [1 0], 0, 0.1), eye(2), 1), K) && near(dare([0 1; 0 0], B, eye(2)), [1 0; 0 2])",
          "M = [1 2; -3 -4]; Q = [2 1; 1 5]; X = lyap(M, Q); near(M * X + X * M' + Q, zeros(2)) && isequal(X, X')",
          "C = [1 2 3; 4 5 6]; T = diag([3 4 5]); X = lyap(M, T, C); near(M * X + X * T + C, zeros(2, 3))",
          "isequal(ctrb([0 1; -2 -3], B), [0 1; 1 -3]) && isequal(obsv([0 1; -2 -3], [1 0]), eye(2))",
      });
  // Chebfun relies on the error for its own method.
  EXPECT_EQ(c("lyap([1 0; 0 2], [-1 0; 0 3], ones(2))"), "error Eigenkleid:lyap:noSolution");
  EXPECT_EQ(c("lyap(eye(2), [NaN 0; 0 1], ones(2))"), "error Eigenkleid:lyap:noSolution");
  // Rounding errors hide that these have no unique solution; a sum of eigenvalues that is only small gives one.
  EXPECT_EQ(c("n = 0; randn('state', 3); for k = 1:20, [T, ~] = qr(randn(4)); M = T * diag([1.3 -1.3 2 -5]) * T'; try, "
              "lyap(M, eye(4)); catch e, n = n + endsWith(e.identifier, ':noSolution'); end, end, n"),
            "double 1x1 20");
  EXPECT_EQ(
      c("X = lyap([1 0; 0 2], [-1 + 1e-6 0; 0 3], [1e-6 1; 1 1]); all(all(abs(X + [1 0.25; 1 / (1 + 1e-6) 0.2]) < "
        "1e-9))"),
      "logical 1x1 1");
  // The input hardly reaches one of two modes that are not stable.
  EXPECT_EQ(
      c("lastwarn(''); V = [1 2; 3 5]; [~, X] = dlqr(V * [1.2 0; 0 1.1] / V, V * [1e-3; 1], eye(2), 1); [~, id] = "
        "lastwarn; strcmp(id, 'Eigenkleid:dlqr:inaccurate')"),
      "logical 1x1 1");
  EXPECT_EQ(c("lastwarn(''); dlqr([1 1; 0 1], B, eye(2), 1); lqr(A, B, eye(2), 1); isempty(lastwarn)"),
            "logical 1x1 1");
  EXPECT_EQ(c("lqr(A, B, eye(2), -1)"), "error Eigenkleid:lqr:badInput");
  EXPECT_EQ(c("lqr(A, B, [1 2; 3 4], 1)"), "error Eigenkleid:lqr:badInput");
  // Systems that no feedback makes stable, also with B that is not zero and with a pole on the boundary.
  for (const char* code : {"lqr(eye(2), [0; 0], eye(2), 1)", "lqr([1 0; 0 2], [1; 0], eye(2), 1)", "lqr(0, 1, 0, 1)",
                           "lqr([0 1; -1 0], [0; 0], eye(2), 1)"})
    EXPECT_EQ(c(code), "error Eigenkleid:lqr:noSolution") << code;
  EXPECT_EQ(c("care([1 0; 0 2], [1; 0], eye(2))"), "error Eigenkleid:care:noSolution");
  EXPECT_EQ(c("dlqr(2 * eye(2), [1; 0], eye(2), 1)"), "error Eigenkleid:dlqr:noSolution");
  EXPECT_EQ(c("dlqr(1, 1, 0, 1)"), "error Eigenkleid:dlqr:noSolution");
  EXPECT_EQ(c("dare(2 * eye(2), [1; 0], eye(2))"), "error Eigenkleid:dare:noSolution");
  // Turned by an orthogonal matrix, such a system is only near to one without a solution, by rounding errors.
  EXPECT_EQ(
      c("n = 0; randn('state', 9); for k = 1:20, [T, ~] = qr(randn(3)); b = T * [0; 1; -1]; for f = {@() lqr(T * "
        "diag([0.5 -1 2]) * T', b, eye(3), 1), @() dlqr(T * diag([1.5 0.2 -1.1]) * T', b, eye(3), 1)}, try, f{1}(); "
        "catch e, n = n + endsWith(e.identifier, ':noSolution'); end, end, end, n"),
      "double 1x1 40");
  // Weights and gains of very different sizes have a solution.
  EXPECT_EQ(c("[K, X] = lqr(A, B, 1e8 * eye(2), 1); near(K, [1e4 sqrt(1e8 + 2e4)]) && all(real(eig(A - B * K)) < 0)"),
            "logical 1x1 1");
}

// Examples 2, 5 and 6 of Laub, IEEE Trans. Autom. Control 24 (1979) 913, whose solutions are known exactly.
TEST(Interp, RiccatiExamplesOfLaub) {
  Classes c;
  c("near = @(x, y) all(abs(x(:) - y(:)) <= 1e-13 * max(abs(y(:))))");
  expectTrue(
      c,
      {
          // Neither controllable nor observable, but the parts that are not are stable.
          "A = [4 3; -4.5 -3.5]; B = [1; -1]; Q = [9 6; 6 4]; [X, L] = care(A, B, Q); near(X, (1 + sqrt(2)) * Q) && "
          "near(sort(L), [-sqrt(2); -0.5])",
          "[X, L] = dare(A, B, Q, 1); near(X, (1 + sqrt(5)) / 2 * Q) && near(sort(L), [-0.5; (3 - sqrt(5)) / 2])",
          // Circulant matrices of order 64: the Fourier transform makes 64 scalar equations.
          "n = 64; I = eye(n); A = circshift(I, 1) + circshift(I, -1) - 2 * I; a = -2 + 2 * cos(2 * pi * (0:n-1) / n); "
          "X = care(A, I, I); near(X(1, :), real(ifft(a + sqrt(a .^ 2 + 1))))",
          // A chain of 21 integrators, which is badly conditioned: X(1, n) is the square root of q.
          "n = 21; X = care(diag(ones(n - 1, 1), 1), [zeros(n - 1, 1); 1], diag([1e4 zeros(1, n - 1)])); "
          "abs(X(1, n) - 100) < 1e-7",
      });
}

TEST(Interp, DiscreteModels) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-12 * max([abs(y(:)); 1])); e = exp(-0.1); "
    "A = [-1 2; 0 -3]; B = [1 0; 0 1]; C = [1 1]; D = [0 2]; s = ss(A, B, C, D); t = (0:20)' * 0.1; u = [sin(t) t]; "
    "same = @(a, b) near([a.A a.B; a.C a.D], [b.A b.B; b.C b.D])");
  expectTrue(
      c,
      {
          "H = c2d(tf(1, [1 1]), 0.1); near(H.num{1}, 1 - e) && near(H.den{1}, [1 -e]) && H.Ts == 0.1",
          "[P, F] = c2d([0 1; 0 0], [0; 1], 0.5); near(P, [1 0.5; 0 1]) && near(F, [0.125; 0.5])",
          "H = c2d(tf([2 1], [1 0]), 0.1, 'Tustin'); near(H.num{1}, [2.05 -1.95]) && near(H.den{1}, [1 -1])",
          // More zeros than poles, as in a controller with a derivative part.
          "H = c2d(tf([1 2 1], [1 0]), 0.1, 't'); near(H.num{1}, [22.05 -39.9 18.05]) && near(H.den{1}, [1 0 -1])",
          "same(d2c(c2d(s, 0.1)), s) && same(d2c(c2d(s, 0.1, 'tustin'), 'tustin'), s)",
          "G = d2c(c2d(tf([1 5], [1 3 2]), 0.2)); near(G.num{1}, [1 5]) && near(G.den{1}, [1 3 2])",
          // A held input and a linear one give the samples of the continuous model from any start.
          "[d, G] = c2d(s, 0.1, 'zoh'); near(lsim(d, u, t, G * [1; 2; u(1, :)']), lsim(s, u, t, [1; 2], 'zoh'))",
          "[d, G] = c2d(s, 0.1, 'foh'); near(lsim(d, u, t, G * [1; 2; u(1, :)']), lsim(s, u, t, [1; 2]))",
          "x = lsim(ss(-1, 1, 1, 0), t, t); near(x, t - 1 + exp(-t))",
          "[y, v, x] = lsim(ss(0, 1, 2, 0), ones(21, 1), t, 3); near(y, 6 + 2 * t) && near(x, 3 + t) && near(v, t)",
          "near(lsim(tf(1, [1 -0.5], 1), [1 0 0 0]), [0; 1; 0.5; 0.25])",
          "r = ss([-1 0.1; 0.2 -50], [1; 1], [1 1], 0); m = modred(r, 2); near(dcgain(m), dcgain(r)) && "
          "near(modred(r, 2, 'del').A, -1)",
          "d = c2d(r, 0.1); near(dcgain(modred(d, 2)), dcgain(r))",
          "g = tf(1, [1 2]); g.num = {[0 3]}; isequal(g.Numerator, {[0 3]}) && isequal(fieldnames(g), "
          "fieldnames(tf(1, 1)))",
          "[w, z, p] = damp([0 1; -4 -2]); near(w, [2; 2]) && near(z, [0.5; 0.5]) && isequal(damp([1 2 4]), w) && "
          "s.a(1) "
          "== -1",
          "k = zpk([-1 -2], [0; -3], 2); isequal(k.K, 2) && isequal(zero(k), [-1; -2]) && isequal(k.num, {[2 6 4]}) && "
          "isequal(k.den, {[1 3 0]})",
          "q = zpk(ss([0 1; -2 -3], [0; 1], [4 0], 0)); near(sort(q.P{1}), [-2; -1]) && isempty(q.Z{1}) && near(q.K, "
          "4) && "
          "strcmp(class(k * q), 'tf') && strcmp(class(tf(k)), 'tf')",
          "bode(tf(1, [1 1]), tf(1, [1 2]), [0.1 1 10], 'LineWidth', 2); isequal(get(findobj(gcf, 'Type', 'line'), "
          "'LineWidth'), {2; 2; 2; 2})",
      });
  EXPECT_EQ(c("c2d(tf(1, [1 1]), 0.1, 'matched')"), "error Eigenkleid:c2d:badInput");
  EXPECT_EQ(c("c2d(c2d(s, 0.1), 0.1)"), "error Eigenkleid:c2d:badInput");
  EXPECT_EQ(c("d2c(tf(1, [1 0.5], 1))"), "error Eigenkleid:d2c:badInput");
  EXPECT_EQ(c("zpk(1, 2)"), "error Eigenkleid:zpk:badInput");
  EXPECT_EQ(c("modred(s, 3)"), "error Eigenkleid:modred:badInput");
}

// The short windows are those of FieldTrip's tests; the other numbers are from SciPy.
TEST(Interp, Windows) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-15); f = {'blackmanharris', 'nuttallwin', "
    "'flattopwin', 'triang', 'gausswin', 'bohmanwin', 'barthannwin', 'parzenwin', 'tukeywin', 'rectwin', 'boxcar'}");
  expectTrue(
      c,
      {
          "all(cellfun(@(g) isequal(window(g, 1), 1) && isempty(window(g, 0)), f))",
          "all(cellfun(@(g) near(window(g, 15), flipud(window(g, 15))) && near(window(g, 16), flipud(window(g, 16))), "
          "f))",
          "near(blackmanharris(2), [0.00006; 0.00006]) && near(nuttallwin(2), 0.3628e-3 * [1; 1]) && "
          "near(flattopwin(2), -0.421051e-3 * [1; 1])",
          "w = flattopwin(16); near(w(1:15), flattopwin(15, 'periodic')) && isequal(nuttallwin(15), nuttallwin(15, "
          "'symmetric'))",
          "isequal(triang(3), [1; 2; 1] / 2) && isequal(triang(4), [1; 3; 3; 1] / 4) && isequal(parzenwin(2), [0.25; "
          "0.25])",
          "isequal(gausswin(3), [exp(-3.125); 1; exp(-3.125)]) && isequal(bohmanwin(2), [0; 0]) && "
          "isequal(barthannwin(2), [0; 0])",
          "isequal(tukeywin(3), [0; 1; 0]) && isequal(tukeywin(16, 0), rectwin(16)) && near(tukeywin(16, 1), hann(16))",
          "near(tukeywin(7, 0.6), [0; 0.586824088833465; 1; 1; 1; 0.586824088833465; 0])",
          "near(parzenwin(5), [0.016; 0.424; 1; 0.424; 0.016]) && near(bohmanwin(5), [0; 1 / pi; 1; 1 / pi; 0])",
          "near(barthannwin(5), [0; 0.5; 1; 0.5; 0]) && isequal(window(@tukeywin, 9, 0.2), tukeywin(9, 0.2))",
      });
  EXPECT_EQ(c("triang(-1)"), "error Eigenkleid:triang:badInput");
}

TEST(Interp, FiltersFromAnAmplitude) {
  Classes c;
  c("near = @(x, y, t) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= t); gain = @(b, w) abs(polyval(b, exp(1i * "
    "pi * w)))");
  expectTrue(
      c,
      {
          "isequal(upfirdn(1:7, [1 2 3 4], 3, 2), [1 3 4 11 9 8 21 15 12 31 21])",
          "isequal(upfirdn([1 2 3], [1 1], 2, 1), [1 1 2 2 3 3]) && isequal(upfirdn([1 2 3], [1 1], 2, 3), [1 2])",
          "isequal(upfirdn([1 2; 3 4], [1; 0.5]), [1 2; 3.5 5; 1.5 2])",
          // The least squares filter solves the same problem on a fine grid.
          "b = firls(20, [0 0.3 0.4 1], [1 1 0 0]); w = [linspace(0, 0.3, 3001) linspace(0.4, 1, 6001)]'; A = "
          "[ones(size(w)) "
          "2 * cos(pi * w * (1:10))]; h = (A \\ (w < 0.35))'; near(b, [fliplr(h(2:end)) h], 2e-5)",
          "b = firls(21, [0 0.3 0.4 1], [1 1 0 0]); A = 2 * cos(pi * w * (0.5:10.5)); h = (A \\ (w < 0.35))'; near(b, "
          "[fliplr(h) h], 2e-5)",
          "b = firls(30, [0 0.4 0.5 1], [0 1 0 0], [1 10]); near(gain(b, [0.1 0.2 0.3]), [0.25 0.5 0.75], 0.02)",
          // An odd order cannot pass the highest frequency.
          "numel(firls(21, [0 0.4 0.5 1], [0 0 1 1])) == 23 && numel(fir2(21, [0 0.4 0.5 1], [0 0 1 1])) == 23",
          "b = fir2(60, [0 0.3 0.5 1], [1 1 0 0]); near(b, fliplr(b), 1e-15) && near(gain(b, [0.1 0.4 0.8]), [1 0.5 "
          "0], "
          "0.01)",
          "near(fir2(4, [0 0.5 1], [1 1 1]), [0 0 1 0 0], 1e-15)",
          "b = fir2(20, [0 0.4 0.4 1], [1 1 0 0], @rectwin); numel(b) == 21 && near(gain(b, 0.4), 0.5, 0.05)",
      });
  EXPECT_EQ(c("firls(20, [0 0.5], [1 1 1])"), "error Eigenkleid:firls:badInput");
  EXPECT_EQ(c("fir2(20, [0 0.5], [1 1])"), "error Eigenkleid:fir2:badInput");
}

TEST(Interp, FitOfAFrequencyResponse) {
  Classes c;
  c("w = linspace(0.1, 9, 60); b = [2 3]; a = [1 0.5 4 1]; h = freqs(b, a, w); near = @(x, y, t) isequal(size(x), "
    "size(y)) && all(abs(x - y) <= t)");
  c("function e = misfit(g, w, n), [p, q] = invfreqs(g, w, 1, 3, [], n, 1e-6); e = norm(freqs(p, q, w) - g); end");
  expectTrue(c, {
                    "isequal(size(h), [1 60]) && near(freqs(1, [1 1], [0 1]), [1 0.5-0.5i], 1e-15)",
                    "[p, q] = invfreqs(h, w, 1, 3); near(p, b, 1e-10) && near(q, a, 1e-10)",
                    "[p, q] = invfreqs(h.', w', 1, 3, [], 5); near(p, b, 1e-10) && near(q, a, 1e-10)",
                    // The steps make the error of the response smaller, not that of the linear problem.
                    "g = h + 0.01 * sin(17 * w); f = @(n) misfit(g, w, n); f(30) < f(0)",
                    "f(30) < 1.001 * norm(freqs(b, a, w) - g)",
                });
  EXPECT_EQ(c("invfreqs(h, w(1:3), 1, 3)"), "error Eigenkleid:invfreqs:badInput");
}

// Rounding errors in units of eps, against exact values.
TEST(Interp, TransformAndBetaAccuracy) {
  // The transform of k - (n - 1) / 2 is i n / 2 cot(pi j / n) - n / 2. Stages for the prime factors 7 to 199, and the
  // chirp transform for 211 and 1009.
  EXPECT_EQ(
      run("r = 0; for n = [7 23 46 49 97 199 211 1001 1009 2047], k = (0:n-1)'; x = k - (n - 1) / 2; j = (1:floor(n / "
          "2))'; c = -n / 2 + 1i * n / 2 * cot(pi * j / n); X = zeros(n, 1); X(j + 1) = c; X(n + 1 - j) = conj(c); r = "
          "max([r, norm(fft(x) - X) / norm(X), norm(ifft(X) - x) / norm(x)]); end; r < 2 * eps"),
      "logical 1x1 1");
  EXPECT_EQ(run("x = (1:46)' + 1i * (46:-1:1)'.^2; w = exp(-2i * pi * mod((0:45)' * (0:45), 46) / 46); norm(fft(x) - w "
                "* x) / "
                "norm(x) < 1e-14 && norm(fft(x, 77) - fft([x; zeros(31, 1)])) == 0 && isreal(ifft(fft(real(x))))"),
            "logical 1x1 1");
  EXPECT_EQ(
      run("a = [39.25 19.3 37.5 12.3 9.15 100.5]; b = [80.4 33.1 9.7 0.7 9.7 60.25]; v = [6.4284497111491291015e-34 "
          "7.6373705764076510282e-16 3.526821812770681816e-11 0.22596755724267804183 2.4973689479626491688e-6 "
          "2.7112575247911377914e-47]; max(abs(beta(a, b) ./ v - 1)) < 8 * eps && max(abs(beta(b, a) ./ v - 1)) < 8 * "
          "eps && "
          "beta(1, 1.5) == 2 / 3 && beta(0.7, 1) == 1 / 0.7 && abs(beta(1e-250, 2) * 1e-250 - 1) < 1e-14"),
      "logical 1x1 1");
}

// Sums of many values lose few digits; short sums add in order.
TEST(Interp, PairwiseSums) {
  EXPECT_EQ(
      run("x = repmat(0.1, 1, 1e6); abs(sum(x) - 1e5) < 1e-10 && abs(sum([x' x'])(2) - 1e5) < 1e-10 && abs(sum([x; x], "
          "2)(1) - 1e5) < 1e-10 && sum([0.1 0.2 0.3]) == 0.1 + 0.2 + 0.3"),
      "logical 1x1 1");
  EXPECT_EQ(
      run("A = reshape(1:2*70*3, 2, 70, 3); A(1, 5, 2) = NaN; s = sum(A, 2, 'omitnan'); t = zeros(2, 1, 3); for k = "
          "1:70, b "
          "= A(:, k, :); b(isnan(b)) = 0; t = t + b; end; isequal(s, t) && isequal(sum(ones(0, 40)), zeros(1, 40)) && "
          "isequal(sum(single(1:100)), single(5050)) && sum(1i * (1:100)) == 5050i"),
      "logical 1x1 1");
}

// The linear assignment problem, against an exhaustive search.
TEST(Interp, MatchPairs) {
  EXPECT_EQ(run("[M, r, c] = matchpairs([10 5 8 7; 6 12 6 12; 6 4 5 9], 20); {M, r, c}"),
            "cell 1x3 {double 3x2 2 1 3 1 2 3 ; double 0x1 ; double 1x1 4}");
  EXPECT_EQ(
      run("isequal(matchpairs([1 2; 2 4], 1e26), [2 1; 1 2]) && isequal(matchpairs([1 Inf; 1 Inf], Inf), [1 1]) && "
          "isequal(size(matchpairs([4 4], 2)), [0 2]) && isequal(matchpairs([1 3; 3 1], 0, 'max'), [2 1; 1 2])"),
      "logical 1x1 1");
  EXPECT_EQ(
      run("rng(3); bad = 0; for t = 1:300, m = randi(4); n = randi(4); q = max(m, n); C = randi([-3 9], m, n); "
          "C(rand(m, n) < "
          "0.15) = Inf; u = randi([-2 6]) + 0.25; [M, r, c] = matchpairs(C, u); P = perms(1:q); D = Inf(q); D(1:m, "
          "1:n) = C; b = "
          "0; for p = 1:size(P, 1), v = D(sub2ind([q q], 1:q, P(p, :))) - 2 * u; b = min(b, sum(v(v < 0))); end, f = "
          "sum(C(sub2ind([m n], M(:, 1), M(:, 2))) - 2 * u); bad = bad + ~(f == b && isequal(sort([M(:, 1); r]), "
          "(1:m)') && "
          "isequal(sort([M(:, 2); c]), (1:n)')); end; bad"),
      "double 1x1 0");
  EXPECT_EQ(run("try, matchpairs([1 NaN], 1); ok = false; catch e, ok = strcmp(e.identifier, "
                "'Eigenkleid:matchpairs:badInput'); end; "
                "ok"),
            "logical 1x1 1");
}

// Groups and transforms of graphics objects, and what handles accept.
// The numbers are from Octave 11.3.
TEST(Interp, LightOnSurfaces) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < 1e-9); [x, y] = meshgrid(-2:0.5:2); z = x.^2 - "
    "y.^2");
  expectTrue(
      c,
      {
          "h = surfl(x, y, z); c = get(h, 'CData'); near(c(1:4, 2), [0.6895004940; 0.6779381757; 0.6417833776; "
          "0.5822073418])",
          "h = surfl(x, y, z, [45 30]); c = get(h, 'CData'); near(c(1:4, 2), [0.7385189660; 0.7406008523; "
          "0.7361856577; 0.7117089984])",
          "surfl(x, y, z, 'light'); all(abs(get(findobj(gca, 'Type', 'light'), 'Position') - [0.1130 -0.8586 0.5]) < "
          "1e-4)",
          "isequal([diffuse(0, 0, -1, [1 1 1]), specular(0, 0, 1, [1 0 1], [1 0 1])], [0 0]) && near(specular(0, 0, 2, "
          "[1 0 1], [-1 0 1], 3), 1)",
      });
  EXPECT_EQ(c("surfl(x, y, z, 'foo')"), "error Eigenkleid:surfl:badInput");
}

// The limits, color limits and ticks of GNU Octave 11.3. The comments name the cases where it gives other values.
TEST(Interp, AxisLimitsAndTicks) {
  Classes c;
  c("t = linspace(0.2, 1.7, 5); y = [2.1 3.3 5.2 4.4 2.7]; w = magic(4); "
    "near = @(a, b) isequal(size(a), size(b)) && all(abs(a - b) <= 1e-12 * max(1, max(abs(b)))); "
    "xy = @(b) near([xlim ylim], b);");
  const auto check = [&](const std::string& code, const std::string& test) {
    c("clf; " + code + ";");
    EXPECT_EQ(c(test), "logical 1x1 1") << code << ": " << test << " " << c("mat2str([xlim ylim zlim clim], 6)");
  };
  // The range of the data and the limits.
  const std::vector<std::pair<const char*, const char*>> ranges = {
      {"[0 1.7]", "[0 2]"},
      {"[0 5.61]", "[0 6]"},
      {"[-1.7 0]", "[-2 0]"},
      {"[0.93 -0.93]", "[-1 1]"},
      {"[1 10]", "[0 10]"},
      {"[-6.41 7.16]", "[-10 10]"},
      {"[0.1 0.33]", "[0.1 0.35]"},
      {"[3 3]", "[2.7 3.3]"},
      {"[0 0]", "[-1 1]"},
      {"[100 101]", "[100 101]"},
      {"[1e5 100001]", "[1e5 100001]"},
      {"[0 1e-7]", "[0 1e-7]"},
      {"[-3 1000]", "[-200 1000]"},
      {"[2.2 9.7]", "[2 10]"},
      {"[-5 5]", "[-6 6]"},
      {"[12 47]", "[10 50]"},
      {"[0 99]", "[0 100]"},
      {"[0 101]", "[0 120]"},
      {"[0 230]", "[0 250]"},
      {"[0 450]", "[0 500]"},
      {"[0 610]", "[0 700]"},
      {"[5 95]", "[0 100]"},
      {"[-7 -7]", "[-8 -6]"},
      {"[NaN NaN]", "[0 1]"},
      {"[Inf 3]", "[2.7 3.3]"},
      {"[1 7]", "[1 7]"},
      {"[0.3 0.7]", "[0.3 0.7]"},  // [0.2 0.7] in Octave, [0.3 0.7] in RunMat
      {"[0 1.2]", "[0 1.2]"}};     // [0 1.4] in Octave
  for (const auto& r : ranges) {
    const std::string data = r.first, want = r.second;
    check("plot([0 1], " + data + ")", "near(ylim, " + want + ") && near(zlim, [-1 1])");
    // Without finite values, z is that of a plot without depth.
    check("plot3([0 1], [0 1], " + data + ")", "near(zlim, " + (data == "[NaN NaN]" ? "[-1 1]" : want) + ")");
  }
  // Ticks for given limits: the step and the number.
  for (const char* v :
       {"0 1.7 0.5 4", "0.2 1.7 0.2 8", "-6.6 6.6 2 7",  "-1.1 1.1 0.5 5",   "0.4 5.6 1 5", "0 17.7 5 4",
        "1 16 2 8",    "0 9 2 5",       "0 8 2 5",       "0 7 1 8",          "0 3 0.5 7",   "0 15 2 8",
        "0 19 5 4",    "0 35 5 8",      "0 36 10 4",     "0 60 10 7",        "0 71 20 4",   "3.3 3.4 0.02 6",
        "12 47 5 7",   "-3 1000 200 6", "0 0.07 0.01 8", "-0.35 0.82 0.2 6", "-7 -2 1 6"})
    check(std::string("v = [") + v + "]; xlim(v(1:2)); k = xticks",
          "numel(k) == v(4) && all(abs(diff(k) - v(3)) < 1e-9 * v(3)) && k(1) >= v(1) && k(end) <= v(2)");
  check("xlim([-0.3 0.4])", "isequal(xticks, [-0.3 -0.2 -0.1 0 0.1 0.2 0.3 0.4])");
  // Each kind of plot.
  const std::vector<std::pair<const char*, const char*>> plots = {
      {"stem(t, y)", "xy([0 2 0 6])"},
      {"stem(t, -y)", "xy([0 2 -6 0])"},
      {"stem([1 2], [3 4], 'BaseValue', 2.2)", "near(ylim, [2 4])"},
      {"stem3([1 2], [1 2], [3 4])", "xy([1 2 1 2]) && near(zlim, [0 4])"},
      {"area(t, y)", "xy([0 2 0 6])"},
      {"area([1 2], [3 4; 1 2])", "xy([1 2 0 7])"},
      {"bar(y)", "xy([0 6 0 6]) && isequal(xticks, 1:5)"},
      {"bar(-y)", "xy([0 6 -6 0])"},
      {"barh(y)", "xy([0 6 0 6]) && isequal(yticks, 1:5) && isequal(xticks, 0:6)"},
      {"bar(w(1:3, 1:2))", "xy([0.5 3.5 0 20]) && isequal(xticks, 1:3)"},
      {"bar(w(1:3, 1:2), 'stacked')", "xy([0.5 3.5 0 20])"},
      {"bar([1 2; 3 -4], 'stacked')", "xy([0.5 2.5 -4 3])"},
      {"bar([-1 2; -3 -4], 'stacked')", "xy([0.5 2.5 -8 2])"},
      {"bar([3 4], 'BaseValue', 2.2)", "xy([0.5 2.5 2 4])"},
      {"bar(1:20)", "xy([0 25 0 20]) && isequal(xticks, 0:5:25)"},
      {"bar(1:15)", "xy([0 20 0 20]) && isequal(xticks, 1:15)"},
      {"bar([1.5 2.5 4], 1:3)", "xy([1 4.5 0 3]) && isequal(xticks, 1:0.5:4.5)"},
      {"bar([10 20 30], 1:3)", "xy([5 35 0 3]) && isequal(xticks, [10 20 30])"},
      {"errorbar(t, y, 0.5 * y)", "xy([0 2 1 8])"},
      {"errorbar(1:5, y, y / 2, y / 3)", "near(ylim, [1 7]) && near(xlim, [1 5])"},  // Octave draws the caps as data
      {"scatter(t, y)", "xy([0 2 2 5.5])"},
      {"line(t, y)", "xy([0 2 2 5.5])"},
      {"patch([0.1 0.7 0.3], [0 0.2 0.93], 'r')", "xy([0.1 0.7 0 1])"},
      {"rectangle('Position', [1 2 3.3 4.4])", "xy([1 4.5 2 7])"},  // Octave includes 0
      {"imagesc(w)", "xy([0.5 4.5 0.5 4.5]) && near(clim, [1 16]) && isequal(xticks, 1:4)"},
      {"imagesc([2 5], [1 3], w)", "near(xlim, [1.5 5.5]) && max(abs(ylim - [2/3 10/3])) < 1e-12"},
      {"image(w)", "xy([0.5 4.5 0.5 4.5]) && near(clim, [0 1])"},
      {"pcolor(w)", "xy([1 4 1 4]) && near(clim, [1 16]) && isequal(xticks, 1:0.5:4)"},
      {"contour(peaks(10))", "xy([1 10 1 10])"},
      {"contour(peaks(10), [1 2 3])", "near(clim, [1 3])"},
      {"surf(peaks(10))", "xy([0 10 0 10]) && near(zlim, [-10 10])"},
      {"surf(w)", "xy([1 4 1 4]) && near(zlim, [0 20]) && near(clim, [1 16]) && isequal(zticks, 0:5:20)"},
      {"surf(ones(3))", "near(zlim, [0.9 1.1]) && near(clim, [0 2])"},
      {"surf(-3 * ones(3))", "near(clim, [-4 -2])"},
      {"loglog([1 30], [2 700])", "xy([1 100 1 1000]) && isequal(yticks, [1 10 100 1000])"},
      {"loglog([2 3], [2 3])", "xy([1 10 1 10])"},
      {"semilogx([3 2e4], [2.1 3.3])", "xy([1 1e5 2 3.4])"},
      {"semilogy([1 3], [0.02 7])", "near(xlim, [1 3]) && near(log10(ylim), [-2 1])"},
      {"semilogy([1 2], [0 5])", "near(ylim, [1 10])"},
      {"plot([0 1.7], [-3.3 5]); set(gca, 'YScale', 'log')", "near(ylim, [1 10])"},
      {"text(3, 4, 'a')", "xy([0 1 0 1])"},
      {"quiver([1 2 3], [1 2 3], [1 0 2], [0 1 -1])", "xy([1 5 1 3])"},  // as in RunMat; Octave scales the arrows
      {"quiver(1:3, 1:2, [0 0 4; 0 0 0], [0 0 0; 3 0 0])", "xy([1 7 1 5])"},
      {"quiver3([1 2], [1 2], [1 2], [1 0], [0 1], [1 2])", "near(zlim, [1 4])"},
      {"stairs([1 2 3], [5.5 6.1 7])", "xy([1 3 5 7])"},  // Octave includes 0, RunMat does not
      {"p = plot(t, 100 * y); p.YLimInclude = 'off'; hold on; plot(t, y)", "xy([0 2 2 5.5])"},
      {"scatter(1:4, 1:4, 9, [2 5 9 1])", "near(clim, [1 9])"},
      {"scatter(1:4, 1:4, 9, [0.2 0.5 0.9])", "near(clim, [0 1])"},
      {"histogram([1 2 2 3 3 3], 1:4)", "xy([1 4 0 4]) || xy([1 4 0 3])"},
      // tight and padded are modes that stay.
      {"plot([0 1.7], [0 5.61]); axis tight", "xy([0 1.7 0 5.61]) && strcmp(get(gca, 'XLimitMethod'), 'tight')"},
      {"plot([0 1.7], [0 5.61]); axis tight; hold on; plot([0 3], [-1.3 2])", "xy([0 3 -1.3 5.61])"},
      {"plot([0 1.7], [0 5.61]); axis tight; axis auto", "xy([0 1.7 0 5.61])"},
      {"plot([0 1.7], [0 5.61]); axis tight; axis tickaligned", "xy([0 2 0 6])"},
      {"plot([0 1.7], [0 5.61]); axis tight; plot([0 1.7], [0 5.61])", "xy([0 2 0 6])"},
      {"plot([0 1.7], [0 5.61]); xlim tight", "xy([0 1.7 0 6])"},
      {"plot([0 1.7], [0 5.61]); axis padded", "xy([-0.119 1.819 -0.3927 6.0027])"},
      {"plot([0 1.7], [0 5.61]); axis image", "xy([0 1.7 0 5.61])"},
      {"loglog([1 30], [2 700]); axis tight", "xy([1 30 2 700])"},
      {"plot([0 1.7], [0 5.61]); xlim([0 1]); xlim auto", "xy([0 2 0 6])"},
      {"plot([0 1.7], [0 5.61]); axis manual; hold on; plot([0 3], [0 9])", "xy([0 2 0 6])"},
      {"imagesc(w); hold on; plot([0 7.3], [1 9.2])", "xy([0 7.3 0.5 9.2])"},
      {"plot([0 1.7], [0 5.61]); hold on; imagesc(w)", "xy([0 5 0 6])"},
      {"yyaxis left; plot([0 1.7], [0 5.61]); yyaxis right; bar([1 2], [30 47])", "near(ylim, [0 50])"},
  };
  for (const auto& p : plots) check(p.first, p.second);
}

// GNU Octave 11.3 gives the same surfaces, in another order.
TEST(Interp, SlicesOfVolumes) {
  Classes c;
  c("[x, y, z] = meshgrid(1:3, 0:3, -1:1); v = x + 10 * y + 100 * z; "
    "good = @(h) max(abs(h.CData - h.XData - 10 * h.YData - 100 * h.ZData), [], 'all') < 1e-12;");
  expectTrue(c,
             {
                 "h = slice(x, y, z, v, [1.5 2], 0.5, 0); numel(h) == 4 && good(h(1)) && good(h(2)) && good(h(3)) "
                 "&& good(h(4)) && isequal(size(h(1).CData), [4 3]) && isequal(size(h(3).CData), [3 3])",
                 "isequal(unique(h(2).XData), 2) && isequal(unique(h(3).YData), 0.5) && isequal(unique(h(4).ZData), "
                 "0) && isequal(get(gca, 'View'), [-37.5 30]) && ~ishold",
                 "[a, b] = meshgrid(1:0.5:3, 0:3); h = slice(x, y, z, v, a, b, 0 * a + 0.25); isscalar(h) && good(h)",
                 "h = slice(1:3, 0:3, -1:1, v, [], [], 0.5); isscalar(h) && good(h)",
                 "h = slice(v, 2, [], [], 'nearest'); isequal(h.CData, reshape(v(:, 2, :), 4, 3))",
                 "h = slice(v, 9, [], []); all(isnan(h.CData(:)))",
                 "clf; hold on; plot(1:3); slice(v, 1, 1, 1); numel(get(gca, 'Children')) == 4",
                 // How opaque the faces are.
                 "clf; h = slice(v, 1, 2, []); alpha(0.4); h(1).FaceAlpha == 0.4 && h(2).FaceAlpha == 0.4",
                 "alpha(h(1), 'opaque'); h(1).FaceAlpha == 1 && h(2).FaceAlpha == 0.4",
                 "alpha(gca, 'clear'); h(1).FaceAlpha == 0 && h(2).FaceAlpha == 0",
                 "clf; g = imagesc(magic(4)); alpha(0.5); g.AlphaData == 0.5",
             });
  for (const char* code :
       {"slice(v)", "slice(v, 1, 1)", "slice(1, 1, 1, 1)", "slice(v, 1, 1, 1, 'none')", "slice(v, eye(2), 1, 1)",
        "slice(v, eye(2), eye(3), eye(2))", "alpha()", "alpha(2)", "alpha('none')", "alpha(NaN)"})
    EXPECT_EQ(c(code), "error Eigenkleid:" + std::string(code).substr(0, std::string(code).find('(')) + ":badInput")
        << code;
}

TEST(Interp, Triangulations) {
  Classes c;
  expectTrue(
      c,
      {
          "t = triangulation([1 2 3; 2 4 3], [0 0; 1 0; 0 1; 1 1; 5 5]); isequal(size(t.Points), [5 2]) && "
          "isequal(t.ConnectivityList, [1 2 3; 2 4 3])",
          "isequal(freeBoundary(t), [1 2; 2 4; 4 3; 3 1])",
          "[f, p] = freeBoundary(triangulation([5 2 3], [9 9; 0 0; 1 0; 9 9; 0 1])); isequal(f, [3 1; 1 2; 2 3]) && "
          "isequal(p, [0 0; 1 0; 0 1])",
          "t = triangulation([1 2 3], [0; 1; 0], [0; 0; 1], [2; 2; 2]); isequal(t.Points, [0 0 2; 1 0 2; 0 1 2])",
          // The faces of an icosahedron from its tetrahedra: 20, each with its corners counterclockwise from outside.
          "p = (1 + sqrt(5)) / 2; q = [0 p 1; 0 -p 1; 0 p -1; 0 -p -1; 1 0 p; -1 0 p; 1 0 -p; -1 0 -p; p 1 0; -p 1 "
          "0; p -1 0; -p -1 0]; f = freeBoundary(triangulation(delaunay(q), q)); w = cross(q(f(:, 2), :) - q(f(:, "
          "1), :), q(f(:, 3), :) - q(f(:, 1), :), 2); isequal(size(f), [20 3]) && all(sum(w .* q(f(:, 1), :), 2) > 0)",
          // A cube: 6 sides with 2 triangles each, also when the order of the points in the tetrahedra changes.
          "[x, y, z] = ndgrid(0:1); q = [x(:) y(:) z(:)]; d = delaunay(q); f = freeBoundary(triangulation(d, q)); g "
          "= freeBoundary(triangulation(d(:, [2 1 3 4]), q)); w = cross(q(f(:, 2), :) - q(f(:, 1), :), q(f(:, 3), :) "
          "- q(f(:, 1), :), 2); size(f, 1) == 12 && all(sum(w .* (q(f(:, 1), :) - 0.5), 2) > 0) && "
          "isequal(sortrows(sort(f, 2)), sortrows(sort(g, 2)))",
      });
  c("t = triangulation([1 2 3; 1 3 4], [0 0; 1 0; 1 1; 0 1]); near = @(a, b) isequal(size(a), size(b)) && "
    "max(abs(a(:) - b(:))) < 1e-14; p = [0 0 0; 1 0 0; 0 1 0; 0 0 1; 9 9 9]; s = triangulation([1 3 2; 1 2 4; 1 4 3; 2 "
    "3 4], p);");
  expectTrue(c, {
                    "isequal(edges(t), [1 2; 1 3; 1 4; 2 3; 3 4]) && isequal(t.edges, edges(t))",
                    "isequal(edges(s), nchoosek(1:4, 2))",
                    "isequal(edges(triangulation([4 2 1 3], p)), nchoosek(1:4, 2))",
                    "near(faceNormal(s), [0 0 -1; 0 -1 0; -1 0 0; [1 1 1] / sqrt(3)])",
                    "near(faceNormal(s, [4; 1]), [[1 1 1] / sqrt(3); 0 0 -1])",
                    // The unit normals count the same, whatever the area of their triangle is.
                    "n = s.vertexNormal; q = [0 0 -1] + [0 -1 0] + [1 1 1] / sqrt(3); near(n(1:2, :), [-[1 1 1] / "
                    "sqrt(3); q / norm(q)]) && all(isnan(n(5, :)))",
                    "near(vertexNormal(s, 2), n(2, :))",
                });
  for (const char* code : {"faceNormal(t)", "vertexNormal(t)", "faceNormal(triangulation([1 2 3 4], p))"})
    EXPECT_EQ(c(code), "error Eigenkleid:faceNormal:badInput") << code;
  for (const char* code : {"triangulation([1 2 3])", "triangulation([1 2 9], [0 0; 1 0; 0 1])",
                           "triangulation([1 2], [0 0; 1 0; 0 1])", "triangulation([1 2 3 4], [0 0; 1 0; 0 1; 1 1])",
                           "triangulation([1 2 3], [0 0; 1 0; 0 NaN])", "triangulation([1 2 3], 1:3, 1:2)"})
    EXPECT_EQ(c(code), "error Eigenkleid:" + std::string(code).substr(0, std::string(code).find('(')) + ":badInput")
        << code;
}

// A group or a transform as the parent of new objects, as a property or as the first argument. It keeps its children.
TEST(Interp, GroupsAsParents) {
  Classes c;
  for (const std::string group : {"hgtransform", "hggroup"})
    for (const std::string plot : {"bar(1:3, 4:6",
                                   "bar(magic(3), 'stacked'",
                                   "barh(1:3, 4:6",
                                   "plot(1:3, 4:6",
                                   "plot3(1:3, 4:6, 1:3",
                                   "stem(1:3, 4:6",
                                   "area(1:3, 4:6",
                                   "stairs(1:3, 4:6",
                                   "errorbar(1:3, 4:6, 1:3",
                                   "scatter(1:3, 4:6",
                                   "quiver(1:3, 4:6, 1:3, 1:3",
                                   "loglog(1:3, 4:6",
                                   "surf(magic(4)",
                                   "mesh(magic(4)",
                                   "pcolor(magic(4)",
                                   "imagesc(magic(4)",
                                   "histogram(1:9",
                                   "patch([0 1 1], [0 0 1], 'r'",
                                   "fill([0 1 1], [0 0 1], 'r'",
                                   "rectangle('Position', [1 2 3 4]",
                                   "line(1:3, 4:6",
                                   "text(1, 2, 'a'",
                                   "slice(rand(3, 3, 3), 2, 2, 2",
                                   "trisurf([1 2 3], [0 1 0], [0 0 1], [0 0 0]"}) {
      c("clf; ax = axes; g = " + group + "('Parent', ax); k = line(1:2, 1:2, 'Parent', g);");
      const std::string good =
          "all(arrayfun(@(q) isequal(q.Parent, g), h(:))) && isvalid(k) && numel(g.Children) == 1 + numel(h)";
      const size_t open = plot.find('(') + 1;
      const std::string first = plot.substr(0, open) + "g, " + plot.substr(open) + ")";
      EXPECT_EQ(c("h = " + first + "; " + good), "logical 1x1 1") << group << " " << first;
      c("delete(h);");
      if (plot.compare(0, 5, "slice") == 0) continue;  // takes no properties
      EXPECT_EQ(c("h = " + plot + ", 'Parent', g); " + good), "logical 1x1 1") << group << " " << plot;
    }
  EXPECT_EQ(c("clf; ax = axes; g = hgtransform('Parent', ax); [~, h] = contour(magic(4), 'Parent', g); [~, k] = "
              "contour(g, magic(4)); isequal(h.Parent, g) && isequal(k.Parent, g)"),
            "logical 1x1 1");
  // The limits of the bars that are made below a transform.
  EXPECT_EQ(c("clf; ax = axes; hold on; t = hgtransform('Parent', ax, 'Matrix', makehgtform('translate', [10 0 0])); "
              "bar([1 2 3], [4 5 6], 'Parent', t); isequal([xlim ylim], [10.5 13.5 0 6])"),
            "logical 1x1 1");
}

// Below a transform, the limits hold the same shape as without one: the base line, the width of bars, the ends of error
// bars, the tips of arrows, the edges of images and the sums of stacks.
TEST(Interp, AxisLimitsBelowTransforms) {
  Classes c;
  c("near = @(a, b) all(abs(a - b) <= 1e-12 * max(1, max(abs(b)))); quarter = makehgtform('zrotate', pi / 2);");
  for (const std::string plot :
       {"bar(ax, [3 4 5])", "bar(ax, -[3 4 5], 0.5)", "barh(ax, [3 4 5])", "bar(ax, [3 4], 'BaseValue', 1)",
        "bar(ax, [1 2; 3 -4; 2 2], 'stacked')", "bar(ax, [1 2; 3 4])", "stem(ax, [1 2 3], [3 4 5])",
        "stem(ax, [1 2 3], [3 4 5], 'BaseValue', -2)", "area(ax, [1 2 3], [3 4 5])", "area(ax, [1 2], [3 4; 1 2])",
        "errorbar(ax, 1:3, 3:5, [1 2 3])", "errorbar(ax, 1:3, 3:5, [1 2 3], 'horizontal')",
        "quiver(ax, [1 2 3], [1 2 3], [1 0 2], [0 1 -1])", "imagesc(ax, magic(4))", "plot(ax, 1:3, 3:5)",
        "rectangle('Parent', ax, 'Position', [1 2 3 4])", "histogram(ax, [1 2 2 3 3 3], 1:4)",
        "patch(ax, 'Faces', [1 2 3], 'Vertices', [1 1; 4 2; 2 7])", "surf(ax, magic(4))"}) {
    // The exact range of the data, and that below transforms.
    c("clf; ax = axes; h = " + plot + "; axis(ax, 'tight'); x = xlim(ax); y = ylim(ax);");
    c("t = hgtransform('Parent', ax); set(h, 'Parent', t);");
    const auto below = [&](const std::string& matrix, const std::string& want) {
      c("t.Matrix = " + matrix + ";");
      EXPECT_EQ(c("near([xlim(ax) ylim(ax)], " + want + ")"), "logical 1x1 1")
          << plot << " " << matrix << " " << c("sprintf('%g ', xlim(ax), ylim(ax))");
    };
    below("eye(4)", "[x y]");
    below("makehgtform('translate', [10 20 0])", "[x + 10, y + 20]");
    below("makehgtform('scale', 2)", "[2 * x, 2 * y]");
    below("quarter", "[-flip(y), x]");
  }
  // The ranges themselves, also with rounded limits.
  c("clf; ax = axes; h = bar(ax, [3 4 5]); h.Parent = hgtransform('Parent', ax, 'Matrix', makehgtform('translate', "
    "[10 0 0]));");
  EXPECT_EQ(c("near([xlim(ax) ylim(ax)], [10.5 13.5 0 5])"), "logical 1x1 1");
}

TEST(Interp, FewerTriangles) {
  Classes c;
  // A closed surface stays closed: with V points and F triangles, V - F / 2 is 2. The points stay near the sphere.
  c("[x, y, z] = meshgrid(-1:0.1:1); s = isosurface(x, y, z, x.^2 + y.^2 + z.^2, 0.6); shape = @(n) "
    "[size(n.vertices, 1) - size(n.faces, 1) / 2, max(abs(sqrt(sum(n.vertices.^2, 2)) - sqrt(0.6)))]; "
    "area = @(n) sum(sqrt(sum(cross(n.vertices(n.faces(:, 2), :) - n.vertices(n.faces(:, 1), :), n.vertices(n.faces(:, "
    "3), :) - n.vertices(n.faces(:, 1), :)).^2, 2))) / 2");
  expectTrue(c, {
                    "n = reducepatch(s, 0.25); size(n.faces, 1) == floor(size(s.faces, 1) / 4) && all(shape(n) == 2 | "
                    "shape(n) < 0.01)",
                    "n = reducepatch(s, 100); size(n.faces, 1) == 100 && isequal(shape(n) <= [2 0.05], [true true])",
                    "n = reducepatch(s, 1); isequal(size(n.faces), size(s.faces)) && abs(area(n) - area(s)) < 1e-9",
                    "[f, v] = reducepatch(s.faces, s.vertices); isequal(size(f, 1), floor(size(s.faces, 1) / 2)) && "
                    "max(f(:)) == size(v, 1)",
                    // A flat square needs two triangles, and keeps its border and its side.
                    "[x, y] = meshgrid(0:12); q = surf2patch(x, y, 0 * x); isequal(size(q.faces), [144 4]) && "
                    "isequal(q.vertices(q.faces(1, :), 1:2), [0 0; 1 0; 1 1; 0 1])",
                    "n = reducepatch(q, 2); isequal(size(n.faces), [2 3]) && abs(area(n) - 144) < 1e-9 && "
                    "isequal(sortrows(round(n.vertices, 6)), [0 0 0; 0 12 0; 12 0 0; 12 12 0])",
                    "p = patch('Faces', s.faces, 'Vertices', s.vertices); reducepatch(p, 50); size(get(p, 'Faces'), 1) "
                    "== 50",
                    "n = reducepatch(struct('faces', zeros(0, 3), 'vertices', zeros(0, 3))); isempty(n.faces)",
                });
  for (const char* code :
       {"reducepatch(s, -1)", "reducepatch(s, 'x')", "reducepatch(1)", "reducepatch([1 2 9], eye(3))"})
    EXPECT_EQ(c(code), "error Eigenkleid:reducepatch:badInput") << code;
}

TEST(Interp, GraphicsTools) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < 1e-12)");
  expectTrue(
      c,
      {
          "[ax, a, b] = plotyy(1:3, 1:3, 1:3, [10 20 30]); isequal(get(ax, 'YAxisLocation'), {'left'; 'right'}) && "
          "isequal(get(ax(2), 'Color'), 'none') && isequal(get(a, 'Color'), get(ax(1), 'YColor')) && isequal(get(b, "
          "'Color'), get(ax(2), 'YColor')) && gca == ax(1)",
          "[ax, a, b] = plotyy(1:3, 1:3, 1:3, 1:3, 'semilogy', @bar); strcmp(get(ax(1), 'YScale'), 'log') && "
          "strcmp(get(b, 'Type'), 'bar')",
          "clf; a = line(1:2, 1:2); b = line(1:2, 1:2); d = line(1:2, 1:2); uistack(a, 'top'); isequal(get(gca, "
          "'Children'), [a; d; b])",
          "uistack(a, 'down', 5); uistack(b); isequal(get(gca, 'Children'), [b; d; a])",
          "orient landscape; isequal(get(gcf, 'PaperPosition'), [0.25 0.25 10.5 8]) && strcmp(orient, 'landscape')",
          "orient(gcf, 'tall'); isequal(get(gcf, 'PaperPosition'), [0.25 0.25 8 10.5]) && strcmp(orient, 'tall')",
          "clf; plot(1:3); whitebg('k'); isequal(get(gca, 'Color'), [0 0 0]) && near(get(gca, 'XColor'), [0.85 0.85 "
          "0.85])",
          "whitebg; isequal(get(gca, 'Color'), [1 1 1]) && near(get(gca, 'XColor'), [0.15 0.15 0.15])",
          "clf; polar(0:0.1:6, 1:61); isequal(rticks, 0:20:80) && isequal(thetaticks, 0:30:330)",
          "rticks([10 30]); thetaticks([0 90]); isequal(rticks, [10 30]) && isequal(thetaticks, [0 90])",
          "clf; h = plot3([1 2], [3 5], [2 8]); camlookat(h); isequal(camtarget, [1.5 4 5])",
          "near(makehgtform('translate', 1, 2, 3, 'zrotate', pi / 2) * [1; 0; 0; 1], [1; 3; 3; 1])",
          "near(makehgtform('axisrotate', [0 0 2], 1), makehgtform('zrotate', 1)) && near(makehgtform('scale', 2), "
          "diag([2 2 2 1]))",
          "near(viewmtx(0, 90), eye(4)) && near(viewmtx(-37.5, 30) * [sind(-37.5) * cosd(30); -cosd(-37.5) * "
          "cosd(30); 0.5; 0], [0; 0; 1; 0])",
          "isequal(filter2([1 2; 3 4], magic(4), 'valid'), [79 81 91; 82 76 92; 91 121 79])",
          "isequaln(interp1q((1:3)', [1 2; 3 4; 5 6], [1.5; 4]), [2 3; NaN NaN])",
          "m = struct('cdata', {zeros(3, 4, 3), ones(3, 4, 3)}, 'colormap', []); clf; movie(m, [2 2 1]); "
          "isequal(get(get(gca, 'Children'), 'CData'), zeros(3, 4, 3))",
          "datacursormode(gcf, 'on'); d = datacursormode(gcf); set(d, 'UpdateFcn', @sin); strcmp(d.Enable, 'on') && "
          "isequal(d.UpdateFcn, @sin) && isempty(getCursorInfo(d))",
          "clf; h = zoom(gca); set(h, 'Direction', 'out', 'Enable', 'on'); h.ActionPostCallback = @sin; r = zoom(gcf); "
          "strcmp(get(r, 'Enable'), 'on') && strcmp(r.Direction, 'out') && isequal(r.ActionPostCallback, @sin)",
          "setAxesZoomMotion(h, gca, 'horizontal'); zoom off; zoom(gcf, 'Direction', 'in'); zoom(2); zoom out; "
          "strcmp(h.Enable, 'off') && strcmp(h.Direction, 'in')",
          "r = rotate3d(gcf); setAllowAxesRotate(r, gca, false); rotate3d on; p = pan(gcf); "
          "strcmp(r.Enable, 'on') && strcmp(p.Enable, 'off') && strcmp(h.Enable, 'off')",
          "h = plot(1, 0, 'diamond', 'Color', [0 0.5 0], 'Parent', gca); isequal(h.Color, [0 0.5 0]) && "
          "strcmp(h.Marker, 'diamond') && strcmp(h.LineStyle, 'none')",
          "h = plot(1:2, 1:2, 'squarer', 1:2, 1:2, 'pentagramk:', 1:2, 1:2, '--hexagram'); "
          "isequal(get(h, 'Marker'), {'square'; 'pentagram'; 'hexagram'}) && "
          "isequal(get(h, 'LineStyle'), {'none'; ':'; '--'}) && isequal(h(1).Color, [1 0 0])",
          "alim([0 2]); isequal(alim, [0 2])",
          "aa = 1; openvar('aa'); true",
      });
  EXPECT_EQ(c("plot(1, 0, 'circle')").compare(0, 5, "error"), 0);
  EXPECT_EQ(c("setAxesZoomMotion(zoom(gcf), gca, 'up')"), "error Eigenkleid:setAxesZoomMotion:badInput");
  EXPECT_EQ(c("openvar('nosuch')"), "error Eigenkleid:openvar:badInput");
  EXPECT_EQ(c("clf; plot(1:3); rticks"), "error Eigenkleid:rticks:badInput");
  EXPECT_EQ(c("viewmtx(0, 0, 20)"), "error Eigenkleid:viewmtx:badInput");
}

TEST(Interp, GraphicsGroups) {
  for (const char* code : {
           "f = figure('Visible', 'off'); a = axes; t = hgtransform('Parent', a, 'Matrix', [0 -1 0 10; 1 0 0 0; 0 0 1 "
           "0; 0 0 0 "
           "1]); h = line([0 1], [0 3], 'Parent', t); isequal(xlim, [7 10]) && isequal(ylim, [0 1]) && "
           "isequal(h.Parent, t)",
           "f = figure('Visible', 'off'); a = axes; g = hggroup('Tag', 'g'); t = hgtransform('Parent', g); s = surf([0 "
           "1], [5 6], "
           "[1 2; 3 4], 'Parent', t); t.Matrix = diag([2 1 1 1]); isequal(xlim, [0 2]) && isequal(ylim, [5 6]) && "
           "isequal(findobj(a, 'Type', 'surface'), s) && isequal(a.Children, g)",
           "f = figure('Visible', 'off'); t = hgtransform; try, t.Matrix = eye(3); ok = false; catch, ok = true; end; "
           "ok",
           "f = figure('Visible', 'off'); t = hgtransform; g = hggroup('Parent', t); try, t.Parent = g; ok = false; "
           "catch, ok = "
           "true; end; ok",
           "f = figure('Visible', 'off'); h = plot(1, 2, 'rs'); h.MarkerFaceColor = 'blue'; isequal(h.Marker, "
           "'square') && "
           "isequal(h.MarkerFaceColor, [0 0 1]) && isequal(get(h, 'MarkerEdgeColor'), 'auto')",
           "f = figure('Visible', 'off'); h = plot(1, 2); h.Color = '#ff0000'; k = h.Color; h.Color = 'k'; isequal(k, "
           "[1 0 0]) && "
           "isequal(h.Color, [0 0 0])",
           "f = figure('Visible', 'off'); h = plot([1 2; 3 4]); n = zeros(1, 1); n(1) = h(2); isequal([h(1); n], h)",
           "g = gobjects(2, 3); isequal(size(g), [2 3]) && isequal(size(gobjects(2)), [2 2]) && ~any(isgraphics(g), "
           "'all')",
           "strcmp(get(0, 'FormatSpacing'), 'loose') && get(0, 'RecursionLimit') == 500",
       })
    EXPECT_EQ(run(code), "logical 1x1 1") << code;
}

TEST(Interp, RandomStreams) {
  for (const char* code : {
           "g = RandStream.getGlobalStream(); rng(4); x = rand(1, 3); g.reset(4); y = rand(g, 1, 2); z = rand; "
           "isequal(x, [y z])",
           "s = RandStream('mt19937ar', 'Seed', 9); x = s.rand(1, 3); s.reset(); y = s.rand(1, 3); rng(9); isequal(x, "
           "y, rand(1, "
           "3))",
           "s = RandStream.create('mt19937ar', 'Seed', 3); old = RandStream.setGlobalStream(s); x = rand; "
           "RandStream.setGlobalStream(old); rng(3); x == rand && isequal(RandStream.getGlobalStream(), old)",
       })
    EXPECT_EQ(run(code), "logical 1x1 1") << code;
}

// Euclidean norms of short vectors, against exactly known values.
TEST(Interp, NormAccuracy) {
  EXPECT_EQ(run("v = [-3 2 13; 1 1 2; 1 2 5; 2 5 29; 3 7 58; 0.5 0.25 0.3125; 6 7 85]; e = 0; for k = 1:7, e = e + "
                "(norm(v(k, "
                "1:2)) ~= sqrt(v(k, 3))); end; e"),
            "double 1x1 0");
  EXPECT_EQ(run("[norm([3 4] * 2^900) / 2^900, norm([3 4] * 2^-900) * 2^900, norm([3 + 4i, 0]), norm([Inf 1]), "
                "norm(zeros(1, 3)), "
                "norm(ones(1e4, 1))]"),
            "double 1x6 5 5 5 Inf 0 100");
}

// Boundary value problems with known solutions.
TEST(Interp, BoundaryValueSolvers) {
  const std::string bratu =
      "f = @(x, y) [y(2); -exp(y(1))]; g = @(a, b) [a(1); b(1)]; t = fzero(@(t) t - sqrt(2) * cosh(t / 4), 1.5); u = "
      "@(x) "
      "-2 * log(cosh((x - 0.5) * t / 2) / cosh(t / 4)); q = linspace(0, 1, 101); ";
  for (const char* code : {
           // The order is 5, from two meshes that cannot be refined.
           "w = warning('off', 'Eigenkleid:bvp5c:RelTolNotMet'); e = []; for k = [8 16], s = bvp5c(f, g, "
           "bvpinit(linspace(0, "
           "1, k + 1), [0; 0]), bvpset('RelTol', 1e-13, 'AbsTol', 1e-13, 'NMax', k + 1)); e(end+1) = max(abs(deval(s, "
           "q, 1) - u(q))); "
           "end, "
           "warning(w); abs(log2(e(1) / e(2)) - 5) < 0.1",
           "s = bvp5c(f, g, bvpinit(0:0.25:1, [0; 0]), bvpset('RelTol', 1e-9, 'AbsTol', 1e-9)); [v, d] = deval(s, q); "
           "max(abs(v(1, :) - u(q))) < 1e-9 && max(abs(d(1, :) - v(2, :))) < 1e-7 && s.stats.maxerr <= 1e-9 && "
           "strcmp(s.solver, 'bvp5c') && isequal(size(s.yp), size(s.y))",
           // bvp4c has the order 4. Its solutions also have continuous slopes, and no values at the midpoints.
           "w = warning('off', 'Eigenkleid:bvp4c:RelTolNotMet'); e = []; for k = [8 16], s = bvp4c(f, g, "
           "bvpinit(linspace(0, "
           "1, k + 1), [0; 0]), bvpset('RelTol', 1e-12, 'AbsTol', 1e-12, 'NMax', k + 1)); e(end+1) = max(abs(deval(s, "
           "q, 1) - u(q))); "
           "end, warning(w); abs(log2(e(1) / e(2)) - 4) < 0.1 && ~isfield(s, 'idata')",
           "s = bvp4c(f, g, bvpinit(0:0.25:1, [0; 0]), bvpset('RelTol', 1e-7, 'AbsTol', 1e-9)); [v, d] = deval(s, q); "
           "r = "
           "bvp5c(f, g, s); max(abs(v(1, :) - u(q))) < 1e-7 && max(abs(d(1, :) - v(2, :))) < 1e-6 && s.stats.maxerr <= "
           "1e-7 && "
           "strcmp(s.solver, 'bvp4c') && max(abs(deval(r, q, 1) - u(q))) < 1e-5",
           // Flow in a channel with an unknown parameter; the paper of bvp4c gives 2.7606. Periodic conditions.
           "f = @(x, y, A) [y(2); y(3); 100 * (y(2)^2 - y(1) * y(3) - A); y(5); -100 * y(1) * y(5) - 1; y(7); -70 * "
           "y(1) * "
           "y(7)]; g = @(a, b, A) [a(1); a(2); b(1) - 1; b(2); a(4); b(4); a(6); b(6) - 1]; i = bvpinit(linspace(0, 1, "
           "10), "
           "ones(7, 1), 1); r = bvp4c(f, g, i); s = bvp5c(f, g, i); max(abs([r.parameters s.parameters] - 2.7606)) < "
           "1e-4",
           "b = @(x) 1575 * (1 + cos(2 * pi * x)); f = @(x, y) [0.02 - b(x) * y(1) * y(3); b(x) * y(1) * y(3) - y(2) / "
           "0.0279; y(2) / 0.0279 - y(3) / 0.01]; i = bvpinit(linspace(0, 1, 5), 0.01 * ones(3, 1)); r = bvp4c(f, @(a, "
           "b) a - "
           "b, i); s = bvp5c(f, @(a, b) a - b, i); norm(r.y(:, 1) - r.y(:, end)) < 1e-5 && norm(r.y(:, 1) - s.y(:, 1)) "
           "< 1e-3",
           // Mathieu's equation with an unknown eigenvalue, without and with the derivatives.
           "o = bvpset('RelTol', 1e-7, 'AbsTol', 1e-7); f = @(x, y, k) [y(2); -(k - 10 * cos(2 * x)) * y(1)]; g = @(a, "
           "b, "
           "k) [a(2); b(2); a(1) - 1]; i = bvpinit(linspace(0, pi, 10), @(x) [cos(4 * x) -4 * sin(4 * x)], 15); s = "
           "bvp5c(f, g, i, o); o = bvpset(o, 'FJacobian', @(x, y, k) deal([0 1; 10 * cos(2 * x) - k 0], [0; -y(1)]), "
           "'BCJacobian', {[0 1; 0 0; 1 0], [0 0; 0 1; 0 0], [0; 0; 0]}); r = bvp5c(f, g, i, o); abs(s.parameters - "
           "17.0965816844) < 1e-6 && abs(r.parameters - s.parameters) < 1e-6",
           // Two boundary layers.
           "e = 1e-3; f = @(x, y) [y(2, :); y(1, :) / e]; s = bvp5c(f, @(a, b) [a(1) - 1; b(1) - 1], "
           "bvpinit(linspace(0, 1, "
           "5), [1; 0]), bvpset('RelTol', 1e-6, 'Vectorized', 'on')); max(abs(deval(s, q, 1) - cosh((q - 0.5) / "
           "sqrt(e)) / "
           "cosh(0.5 / sqrt(e)))) < 1e-6",
           // One component, a decreasing mesh, the start from an earlier solution and from a longer interval.
           "s = bvp5c(@(x, y) -y, @(a, b) a - 1, bvpinit([0 1], 1)); r = bvp5c(@(x, y) -y, @(a, b) b - 1, bvpinit([1 "
           "0.5 "
           "0], 1)); s = bvp5c(@(x, y) -y, @(a, b) a - 1, s, bvpset('RelTol', 1e-8, 'AbsTol', 1e-10)); z = bvpxtend(s, "
           "2); "
           "abs(s.y(end) - exp(-1)) < 1e-9 && abs(r.y(1) - exp(-1)) < 1e-4 && z.x(end) == 2 && z.y(end) == s.y(end)",
           "s = bvp5c(@twoode, @twobc, bvpinit(0:4, [1 0])); r = bvp5c(@twoode, @twobc, bvpinit(0:4, [-1 0])); s.y(2, "
           "1) > 0 "
           "&& r.y(2, 1) < 0 && abs(s.y(2, 1) - 2 / sinh(4 - pi)) < 1e-3",
           // y'' = -y with y(0) = 0 and y(pi) = 1 has no solution.
           "try, bvp5c(@(x, y) [y(2); -y(1)], @(a, b) [a(1); b(1) - 1], bvpinit(linspace(0, pi, 5), [1; 1]), "
           "bvpset('RelTol', 1e-8)); ok = false; catch e, ok = strncmp(e.identifier, 'Eigenkleid:bvp5c:', 17); end; ok",
           "try, bvp5c(@(x, y) y(1), @(a, b) a, bvpinit([0 1], [1; 1])); ok = false; catch e, ok = "
           "strcmp(e.identifier, "
           "'Eigenkleid:bvp5c:badInput'); end; ok",
           "o = bvpset('RelTol', 1e-4, 'nmax', 7); o.NMax == 7 && bvpget(o, 'RelTol') == 1e-4 && isempty(bvpget(o, "
           "'AbsTol')) && bvpget(o, 'AbsTol', 3) == 3 && isequal(vdp1(0, [2; 1]), [1; -5])",
       })
    EXPECT_EQ(run(bratu + code), "logical 1x1 1") << code;
}

// Quadrature and solvers where GNU Octave has no such function, or differs.
TEST(Interp, SolversOnly) {
  const std::string osc = "f = @(t, y) [y(2); -y(1)]; o = odeset('RelTol', 1e-7, 'AbsTol', 1e-9); q = 0:0.37:5; ";
  for (const char* solver : {"ode45", "ode78", "ode89", "ode23", "ode23s", "ode15s"})
    EXPECT_EQ(run(osc + "s = " + solver + "(f, [0 5], [0 1], o); [v, d] = deval(s, q); " +
                  "max(max(abs([v; d] - [sin(q); cos(q); cos(q); -sin(q)]))) < 1e-4"),
              "logical 1x1 1")
        << solver;
  for (const char* code : {
           // One component, the other order of the arguments, and a solution that an event ends inside a step.
           "s = ode45(@(t, y) cos(t), [0 9], 0, odeset('Events', @(t, y) deal(y - 0.5, 1, 0), 'RelTol', 1e-8)); "
           "abs(s.x(end) - pi / 6) < 1e-6 && abs(deval(0.3, s, 1) - sin(0.3)) < 1e-6",
           "s = ode23(@(t, y) -y, [0 1], 1); isempty(s.extdata.options)",
           "s = ode23(@(t, y) -y, [0 1], 1); try, deval(s, 2); ok = false; catch e, ok = strcmp(e.identifier, "
           "'Eigenkleid:deval:outside'); end; ok",
           // ode89: few steps at a small tolerance, with an interpolant of about the same error.
           "f = @(t, y) [y(2); -y(1)]; o = odeset('RelTol', 1e-11, 'AbsTol', 1e-13); s = ode89(f, [0 20], [0; 1], o); "
           "q = "
           "linspace(0, 20, 997); [v, d] = deval(s, q); s.stats.nsteps < 150 && max(max(abs(v - [sin(q); cos(q)]))) < "
           "1e-10 && max(max(abs(d - [cos(q); -sin(q)]))) < 1e-9 && strcmp(s.solver, 'ode89')",
           // 16 calls for a step, 5 more when it needs values between its ends.
           "f = @(t, y) -y; o = odeset('MaxStep', 0.25, 'InitialStep', 0.25); s = ode89(f, [0 1], 1, o); c = "
           "evalc('[t, y] = "
           "ode89(f, [0 1], 1, odeset(o, ''Refine'', 1, ''Stats'', ''on''));'); s.stats.nfevals == 1 + 4 * 21 && "
           "contains(c, 'calls:   65') && numel(t) == 5 && numel(ode89(f, [0 1], 1, o).x) == 5",
           "f = @(t, y) [y(2); -y(1)]; o = odeset('RelTol', 1e-11, 'AbsTol', 1e-13); s = ode78(f, [0 20], [0; 1], o); "
           "q = "
           "linspace(0, 20, 997); [v, d] = deval(s, q); s.stats.nsteps < 250 && max(max(abs(v - [sin(q); cos(q)]))) < "
           "1e-10 "
           "&& max(max(abs(d - [cos(q); -sin(q)]))) < 1e-9 && strcmp(s.solver, 'ode78')",
           // 13 calls for a step, 4 more when it needs values between its ends.
           "f = @(t, y) -y; o = odeset('MaxStep', 0.25, 'InitialStep', 0.25); s = ode78(f, [0 1], 1, o); c = "
           "evalc('[t, y] = "
           "ode78(f, [0 1], 1, odeset(o, ''Refine'', 1, ''Stats'', ''on''));'); s.stats.nfevals == 1 + 4 * 17 && "
           "contains(c, 'calls:   53') && numel(t) == 5",
           "[t, y] = ode89(@(t, y) -y, [3 1 0], exp(-3), odeset('RelTol', 1e-9, 'AbsTol', 1e-12)); isequal(t, [3; 1; "
           "0]) && "
           "max(abs(y - exp(-t))) < 1e-8",
           "[t, y, te] = ode89(@(t, y) [y(2); -y(1)], [0 9], [0; 1], odeset('Events', @(t, y) deal(y(1), 1, -1), "
           "'RelTol', "
           "1e-9, 'AbsTol', 1e-11)); abs(te - pi) < 1e-8 && t(end) == te",
           "[t, y] = ode89(@(t, y) -y, [0 1], 1, odeset('Mass', @(t) 1 + t, 'RelTol', 1e-9)); abs(y(end) - 0.5) < 1e-8",
           "[t, y] = ode89(@(t, y) -sqrt(abs(y)), [0 4], single(1), odeset('NonNegative', 1)); all(y >= 0) && isa(y, "
           "'single')",
           // The newer options win only where they are not empty.
           "o = odeset(odeset('RelTol', 1e-4), odeset('AbsTol', 1e-5)); o.RelTol == 1e-4 && o.AbsTol == 1e-5",
           // Robertson's problem with a conservation law, from a start that does not satisfy it.
           "f = @(t, y) [-0.04*y(1) + 1e4*y(2)*y(3); 0.04*y(1) - 1e4*y(2)*y(3) - 3e7*y(2)^2; sum(y) - 1]; [t, y] = "
           "ode15s(f, [0 40 4e6], [1; 0; 1e-3], odeset('Mass', diag([1 1 0]), 'RelTol', 1e-7, 'AbsTol', 1e-12)); "
           "abs(y(2, 1) - 0.7158270688) < 1e-6 && all(abs(sum(y, 2) - 1) < 1e-12)",
           "n = 60; A = spdiags(ones(n, 1) * [1 -2 1], -1:1, n, n) * (n + 1)^2; u = sin(pi * (1:n)' / (n + 1)); [t, y] "
           "= "
           "ode15s(@(t, y) A * y, [0 0.1], u, odeset('JPattern', A ~= 0)); max(abs(y(end, :)' - u * exp(-2 * (n + 1)^2 "
           "* (1 - cos(pi / (n + 1))) * 0.1))) < 1e-3",
           "[t, y] = ode23(@(t, y) ((1 - t) * y - y^2) / 1e-2, [0 2], 1, odeset('NonNegative', 1)); all(y >= 0)",
           "s = evalc('[t, y] = ode45(@(t, y) -y, [0 1], 1, odeset(''Stats'', ''on''));'); strncmp(s, 'Number of "
           "successful steps:', 27)",
           "lastwarn(''); [t, y] = ode45(@(t, y) y^2, [0 2], 1); [m, id] = lastwarn; strcmp(id, "
           "'Eigenkleid:ode45:IntegrationTolNotMet') && t(end) < 1.01",
           "lastwarn(''); quadgk(@(x) 1 ./ x, 0, 1); [m, id] = lastwarn; strncmp(id, 'Eigenkleid:quadgk:', 18)",
           "try, quadgk(@(x) [1 2 3], 0, 1); ok = false; catch e, ok = strcmp(e.identifier, "
           "'Eigenkleid:quadgk:UnsupportedFunction'); end; ok",
       })
    EXPECT_EQ(run(code), "logical 1x1 1") << code;
}

// Linear algebra and polynomials where GNU Octave has no such form, or differs.
TEST(Interp, LinearAlgebraOnly) {
  for (const char* code : {
           // A function with its derivatives, a close pair of eigenvalues, and a defective matrix.
           "A = [2 1; 1 3]; norm(funm(A, @(x, k) (k == 0) * x.^2 + (k == 1) * 2 * x + (k == 2) * 2) - A^2) < 1e-13",
           "Q = orth(magic(4) + eye(4)); A = Q * diag([1 1.05 3 3.05]) * Q'; norm(funm(A, @exp) - expm(A)) < 1e-11",
           "J = 0.5 * eye(6) + diag(ones(5, 1), 1); norm(funm(J, @sin) - imag(expm(1i * J))) < 1e-14",
           "[F, flag, out] = funm(magic(4), @cos); flag == 0 && isequal(sort([out.ind{:}]), 1:4)",
           // The factor of a matrix without fill is exact, and the modified form keeps the row sums.
           "A = spdiags(ones(50, 1) * [-1 4 -1], -1:1, 50, 50); norm(ichol(A) - chol(A)', 1) < 1e-14",
           "A = gallery('poisson', 9); e = ones(81, 1); L = ichol(A, struct('michol', 'on')); norm(L * (L' * e) - A * "
           "e) "
           "< 1e-13 && nnz(L) == nnz(tril(A))",
           "A = gallery('poisson', 9); L = ichol(A, struct('type', 'ict', 'droptol', 0)); norm(L * L' - A, 1) < 1e-13",
           "A = gallery('poisson', 20); b = sum(A, 2); L = ichol(A); [x, f, r, n] = pcg(A, b, 1e-8, 99, L, L'); [x, f, "
           "r, "
           "m] = pcg(A, b, 1e-8, 99); f == 0 && n < m",
           "A = gallery('poisson', 20); abs(condest(A) / cond(full(A), 1) - 1) < 1e-10",
           "[x, r] = linsolve([1 2; 3 5; 4 4], [1; 2; 3]); r == 2",
           // The integral is continuous, and the scale of polyfit is a column.
           "p = ppint(mkpp([0 1 3], [1 2 3; 4 5 6]), 2); abs(ppval(p, 1) - 19 / 3) < 1e-14",
           "[p, s, m] = polyfit(1:6, [2 3 5 4 6 9], 2); isequal(size(m), [2 1]) && norm(polyval(p, 1:6, [], m) - s.yf) "
           "< "
           "1e-13",
           "e = polyeig([3 1; 1 2], [1 0; 2 1], [0 1; 1 5], eye(2)); [V, d] = polyeig([3 1; 1 2], [1 0; 2 1], [0 1; 1 "
           "5], "
           "eye(2)); r = 0; for k = 1:6, r = max(r, norm(([3 1; 1 2] + d(k) * [1 0; 2 1] + d(k)^2 * [0 1; 1 5] + "
           "d(k)^3 * "
           "eye(2)) * V(:, k))); end; numel(e) == 6 && r < 1e-10",
           "[r, p, k, e] = residue([2 1 5], conv([1 2 5], conv([1 1], [1 1]))); [b, a] = residue(r, p, k, e); "
           "isreal(p(3:4)) && "
           "norm(b(end-2:end) - [2 1 5]) < 1e-12 && norm(a - conv([1 2 5], [1 2 1])) < 1e-12",
           "try, interp1([1 1 2], [1 2 3], 1); ok = false; catch e, ok = strcmp(e.identifier, "
           "'Eigenkleid:interp1:repeatedX'); "
           "end; ok",
       })
    EXPECT_EQ(run(code), "logical 1x1 1") << code;
}

// Behavior that GNU Octave does not have, or has in another form; the values are checked by their properties.
TEST(Interp, GeometryNotAsOctave) {
  Classes c;
  expectTrue(
      c,
      {
          // sets: index outputs of 'legacy', the lowest index otherwise, NaN in the set
          "[t, k] = ismember([5 NaN 1], [NaN 1 1 NaN 5]); isequal(k, [5 0 2]) && isequal(t, [true false true])",
          "[t, k] = ismember([1 7], [1 1 3 1], 'legacy'); isequal(k, [4 0])",
          "[t, k] = ismember({'a', 'q'}, {'a', 'b', 'a'}, 'legacy'); isequal(k, [3 0])",
          "[t, k] = ismember([1 2], [1 2; 3 4; 1 2], 'rows', 'legacy'); k == 3",
          "isequal(union([], [2 1]), [1 2]) && isequal(union({'b'}, {'a', 'b'}), {'a', 'b'})",
          "x = [1 1.05 1.09 1.15 5]; [c, i, j] = uniquetol(x, 0.02); isequal(c, [1 1.15 5]) && isequal(j', [1 1 1 2 "
          "3])",
          "[c, i] = uniquetol([1 2; 1.001 2; 3 4], 0.01, 'ByRows', true, 'OutputAllIndices', true); "
          "isequal(i, {[1; 2]; 3})",
          "[t, k] = ismembertol([1 5], [0.99 1.01 5], 0.01, 'OutputAllIndices', true); isequal(k, {[1; 2], 3})",
          "x = (1:3000)' / 7; [t, k] = ismembertol(x + 1e-14, flip(x)); all(t) && isequal(k, (3000:-1:1)')",
          // classes, as in a concatenation
          "isa(blkdiag(1, int8(3)), 'int8') && isa(blkdiag(single(1), 2), 'single')",
          "[n, d] = rat(single(pi)); isequal([n d], single([355 113])) && isa(d, 'single')",
          "strcmp(num2str([1.5 -2]), '1.5          -2') && strcmp(num2str(uint64(18446744073709551615)), "
          "'18446744073709551615')",
          "eps(2^-1070) == 2^-1074 && nextpow2(int64(2)^62 + 1) == 63 && nextpow2(int64(2)^62) == 62",
          // geometry: loops separated by NaN, simplices that fill the hull with empty spheres
          "x = [0 4 4 0 NaN 1 1 3 3]; y = [0 0 4 4 NaN 1 3 3 1]; [in, on] = inpolygon([0.5 2 4 5], [0.5 2 2 2], x, y); "
          "isequal(in, [true false true false]) && isequal(on, [false false true false])",
          "[a, b, c] = ndgrid(0:2); X = [a(:) b(:) c(:)]; T = delaunayn(X); v = 0; for k = 1:size(T, 1), v = v + "
          "det(X(T(k, 2:4), :) - X(T(k, 1), :)); end, abs(v / 6 - 8) < 1e-12",
          "rand('seed', 3); X = rand(40, 4); T = delaunayn(X); ok = true; for k = 1:size(T, 1), P = X(T(k, :), :); E = "
          "P(2:5, :) - P(1, :); c = (2 * E) \\ sum(E.^2, 2); ok = ok && det(E) > 0 && ~any(sum((X - P(1, :) - c').^2, "
          "2) "
          "< c' * c - 1e-9); end, ok",
          "isequal(size(delaunay([0 1 0 0], [0 0 1 0], [0 0 0 1])), [1 4])",
          "try, delaunayn([0 0; 1 1; 2 2]); ok = false; catch e, ok = strcmp(e.identifier, "
          "'Eigenkleid:delaunayn:degenerate'); end; ok",
          "[k, d] = dsearchn([0 0; 1 0; 0 1], [1 2 3], [0.9 0.05; 5 5], -1); isequal(k, [2; -1]) && d(2) == -1",
          "[x, y, z] = ndgrid(0:1); v = griddata(x(:), y(:), z(:), x(:) + 2 * y(:) - z(:), 0.2, 0.3, 0.6); "
          "abs(v - 0.2) < 1e-12",
          "[vx, vy] = voronoi([0 4 0 4 2], [0 0 4 4 2]); size(vx, 1) == 2 && size(vx, 2) == 8",
          // contour lines: the head of each line, the larger values on the left, both outputs of contour
          "[x, y] = meshgrid(linspace(-1, 1, 101)); c = contourc(x(1, :), y(:, 1), -x.^2 - y.^2, [-0.25 -0.25]); p = "
          "c(:, "
          "2:end); q = p(1, 1:end-1) .* p(2, 2:end) - p(1, 2:end) .* p(2, 1:end-1); c(1, 1) == -0.25 && c(2, 1) == "
          "size(p, 2) && isequal(p(:, 1), p(:, end)) && all(q > 0) && max(abs(hypot(p(1, :), p(2, :)) - 0.5)) < 1e-3",
          "[c, v] = contourc([0 1; 1 2], 3); isequal(v, [0.5 1 1.5]) && isequal(c(:, 1), [0.5; 2])",
          "isempty(contourc([0 1; 1 2], [7 7])) && isequal(contourc([0 NaN 0; 0 1 2], [0.5 0.5]), zeros(0, 0))",
          "f = figure; [c, h] = contour([0 1; 1 2], [1 1]); ok = isequal(c, [1 1 2; 2 2 1]) && isgraphics(h); "
          "close(f); ok",
          // volumes and streams
          "[x, y, z] = meshgrid(linspace(-1, 1, 9)); v = x.^2 + y.^2 + z.^2; [f, p] = isosurface(x, y, z, v, 0.6); n = "
          "isonormals(x, y, z, v, p); all(sum(n .* p, 2) < 0) && max(abs(isocolors(x, y, z, x, p) - p(:, 1))) < 1e-12",
          "[f, p, c] = isocaps(reshape(1:27, 3, 3, 3), 0, 'zmax'); a = 0; for k = 1:size(f, 1), q = p(f(k, :), :); a = "
          "a + "
          "abs(det([q(2, 1:2) - q(1, 1:2); q(3, 1:2) - q(1, 1:2)])) / 2; end, abs(a - 4) < 1e-12 && all(p(:, 3) == 3)",
          "s = isocaps(repmat(1:4, [3 1 2]), 2.5); all(s.vertices(:, 1) >= 2.5) && all(s.facevertexcdata >= 2.5)",
          "[x, y] = meshgrid(-3:0.1:3); s = stream2(x, y, -y, x, 1, 0, [0.1 500]); r = hypot(s{1}(:, 1), s{1}(:, 2)); "
          "isequal(size(s{1}), [500 2]) && max(abs(r - 1)) < 1e-2",
          "s = stream3(ones(2, 4, 2), zeros(2, 4, 2), zeros(2, 4, 2), 1, 1, 1, 0.5); isequal(s{1}(:, 1)', 1:0.5:4)",
          "[a, b, c] = surfnorm([0 1; 0 1]); max(abs([a(:); c(:)] - sqrt(0.5) * [-1; -1; -1; -1; 1; 1; 1; 1])) < 1e-12",
          "[x, y, z] = peaks(5); isequal(size(z), [5 5]) && isequal(x(1, :), linspace(-3, 3, 5)) && z(3, 3) == "
          "peaks(0, 0)",
          "w = curl(1:3, 1:2, [1 1 1; 3 3 3], [1 2 3; 1 2 3]); max(abs(w(:) + 0.5)) < 1e-12 && "
          "isequal(divergence(1:3, 1:2, [1 2 3; 1 2 3], [1 1 1; 3 3 3]), 3 * ones(2, 3))",
          "[x, y] = fplot(@(t) [sin(t) cos(t)], [0 3]); isequal(y, [sin(x) cos(x)]) && x(1) == 0 && x(end) == 3",
          "f = @(m) interp2(peaks(20), 3.3, 7.8, m); abs(f('makima') - f('spline')) < 0.05 && abs(f('pchip') - "
          "f('spline')) < 0.05",
          "[x, y] = ndgrid(0:0.1:2); abs(interpn(x, y, x.^2 + y, 0.55, 1.23, 'makima') - 1.5325) < 1e-3",
          // The values are from Akima1DInterpolator of SciPy 1.18 with the option makima.
          "near = @(a, b) max(abs(a(:) - b(:))) < 1e-12; x = [0 1 2.5 3 4.2 5 7 8]; y = [0 1 1 1 3 2.5 -1 4]; q = [0 "
          "0.3 1.7 2.9 3.1 4.9 6 7.9 8 -1 9]; "
          "v = [0 0.4071 1 1 1.0357142857142858 2.5961977711824953 0.736754370156785 3.2959335177286073 4 "
          "-0.20000000000000018 4.765529192215411]; near(interp1(x, y, q, 'makima', 'extrap'), v)",
          "F = griddedInterpolant(x, y, 'makima'); near(F(q), v)",
          "F = griddedInterpolant(x, y, 'makima', 'none'); w = F(q); near(w(1:9), v(1:9)) && all(isnan(w(10:11)))",
          "F = griddedInterpolant(x', y', 'makima', 'nearest'); isequal(F([-1; 9]), [0; 4])",
          "near(interp1(x, [1 1 1 5 5 5 5 9], q(1:9), 'makima'), [1 1 1 4.584 5 5 5 8.4668 9])",
          "near(interp1(x(1:3), y(1:3), [0.3 2], 'makima'), [0.383475 1.125])",
          "near(ppval(interp1(x, y, 'makima', 'pp'), q(1:9)), v(1:9))",
          "F = griddedInterpolant(x, y, 'pchip'); near(F(q(1:9)), interp1(x, y, q(1:9), 'pchip'))",
      });
}

TEST(Interp, OptimizationNotAsOctave) {
  Classes c;
  expectTrue(
      c,
      {
          "[x, f, k, o] = fzero(@cos, [0 3]); k == 1 && abs(x - pi / 2) < 1e-14 && o.funcCount == o.iterations + 2",
          "[x, f, k, o] = fzero(@sin, [-2 1], optimset('OutputFcn', @(x, v, s) strcmp(s, 'iter') && v.iteration == "
          "2)); "
          "k == -1 && o.iterations == 2",
          "p = struct('objective', @(x) x - 2, 'x0', [0 5], 'solver', 'fzero', 'options', optimset()); fzero(p) == 2",
          "try, fzero(@(x) x.^2 + 1, [0 1]); ok = false; catch e, ok = strcmp(e.identifier, "
          "'Eigenkleid:fzero:ValuesAtEndPtsSameSign'); end; ok",
          "x = fzero(@(x) x^3 - 2, [0 2], optimset('TolX', 0)); abs(x - 2^(1/3)) <= eps",
          "[x, f, k, o] = fminbnd(@(x) (x - 1)^2, 0, 3, optimset('MaxIter', 2)); k == 0 && o.iterations == 2",
          "[x, f, k, o] = fminsearch(@(x) sum((x - [1 2]).^2), [0 0], optimset('MaxFunEvals', 10)); k == 0",
          "[x, f, k, o, J] = fsolve(@(x) [x(1) + x(2) - 3; x(1) * x(2) - 2], [0.5; 3]); k == 1 && norm(x - [1; 2]) < "
          "1e-9 "
          "&& norm(J - [1 1; 2 1]) < 1e-6",
          "[x, f, k] = fsolve(@(x) x^2 + 1, 1); k == -2",
          "x = fsolve(@(z) z^2 + 1, 1 + 1i, optimset('ComplexEqn', 'on')); abs(x - 1i) < 1e-9",
          "[x, r, s, k, o, l] = lsqnonneg([1 0; 0 1], [1; -1]); isequal(l, [0; -1])",
          "o = optimset('fzero'); o.TolX == eps && isequal(optimset('maxi', 3), struct('MaxIter', 3))",
          "try, optimset('Max', 1); ok = false; catch e, ok = strcmp(e.identifier, "
          "'Eigenkleid:optimset:ambiguousOption'); "
          "end; ok",
      });
}

// Charts that compute their shapes; the objects are checked by the geometry of their data.
TEST(Interp, HandlesAndRotation) {
  Classes c;
  expectTrue(
      c, {
             "isequal(ishandle([-1 0]), [false true]) && isequal(isgraphics([-1 0], 'root'), [false true]) && "
             "~isgraphics(0, 'line')",
             "f = figure; isprop(f, 'Color') && isprop(f, 'color') && ~isprop(f, 'XData') && isprop(0, "
             "'ScreenPixelsPerInch') && ~isprop(0, 'foobar')",
             "h = plot(1:3); isequal(isprop([h gcf], 'YData'), [true false]) && isprop(containers.Map, 'Count')",
             // about a tilted axis, with values of z
             "clf; [x, y, z] = sphere(6); h = surf(x, y, z + 2); rotate(h, [1 0 0], 90, [0 0 0]); max(max(abs(h.YData "
             "+ z + "
             "2))) < 1e-14 && max(max(abs(h.ZData - y))) < 1e-14 && max(max(abs(h.XData - x))) < 1e-14",
             "clf; h = plot3([0 1], [0 0], [0 0]); rotate(h, [0 -1 0], 90, [0 0 0]); max(abs([h.XData, h.ZData - [0 "
             "1]])) < 1e-15",
             "clf; h = patch([0 1 0], [0 0 1], [1 1 1], 'r'); rotate(h, [0 1 0], 180, [0 0 0]); "
             "max(max(abs(h.Vertices - [0 0 -1; -1 0 -1; 0 1 -1]))) < 1e-15 && max(abs(h.ZData(:) + 1)) < 1e-15",
             "close all; true",
         });
}

TEST(Interp, ChartShapes) {
  Classes c;
  expectTrue(
      c,
      {
          "h = feather([1 0], [0 2]); isequal([h(1).XData(1) h(2).XData(1)], [1 2]) && h(2).YData(2) == 2",
          "clf; h = compass(3 + 4i); h.XData(2) == 3 && h.YData(2) == 4 && numel(h.XData) == 5",
          "clf; h = stem3(magic(3)); isequal(h.ZData, reshape(magic(3), 1, [])) && isequal(h.XData, [1 1 1 2 2 2 3 3 "
          "3])",
          "clf; h = pie([1 2 1]); p = h(1:2:end); A = arrayfun(@(q) polyarea(q.XData, q.YData), p); max(abs(A / pi - "
          "[0.25 0.5 0.25])) < 2e-3 && strcmp(h(4).String, '50%')",
          "clf; h = pie([0.25 0.25], [0 1]); numel(h) == 4 && abs(hypot(h(3).XData(1), h(3).YData(1)) - 0.1) < 1e-12 "
          "&& strcmp(h(2).String, '25%')",
          "clf; h = pie3([1 3]); numel(h) == 8 && max(h(2).ZData(:)) == 0.35",
          "clf; [x, y] = meshgrid(1:3); T = delaunay(x(:), y(:)); h = trisurf(T, x(:), y(:), x(:) + y(:)); "
          "isequal(h.Faces, T) && isequal(h.Vertices, [x(:) y(:) x(:) + y(:)]) && isequal(h.FaceVertexCData, x(:) + "
          "y(:))",
          "clf; [x, y] = meshgrid(1:3); T = delaunay(x(:), y(:)); h = trimesh(T, x(:), y(:), x(:)); ok = "
          "strcmp(h.FaceColor, 'none'); g = triplot(T, x(:), y(:)); ok && sum(isnan(g.XData)) == 16",
          "clf; h = streamline(ones(5, 5, 5), zeros(5, 5, 5), zeros(5, 5, 5), 1, 2, 3); h.XData(end) == 5 && "
          "all(h.YData == 2)",
          "clf; h = streamline(ones(4), zeros(4), [1 1], [1 2]); numel(h) == 2 && h(2).YData(3) == 2",
          "clf; t = linspace(0, 3, 60)'; P = [cos(t) sin(t) t / 2]; h = streamtube({P}, 0.2, [2 8]); X = cat(3, "
          "h.XData, h.YData, h.ZData); d = sqrt(sum((X - reshape(P, 60, 1, 3)).^2, 3)); max(abs(d(:) - 0.2)) < 1e-12 "
          "&& size(d, 2) == 9",
          "clf; [X, Y, Z] = meshgrid(1:0.25:5, -1:0.25:1, -1:0.25:1); h = streamtube(X, Y, Z, X, 0 * Y, 0 * Z, 1, 0, "
          "0); r = max(abs(h.YData), [], 2); x = h.XData(:, 1); max(abs(r / r(1) - sqrt(x / x(1)))) < 1e-2",
          "clf; t = linspace(0, 3, 60)'; P = [cos(t) sin(t) t / 2]; h = streamribbon({P}, 0 * t, 0.3); W = "
          "sqrt(diff(h.XData, 1, 2).^2 + diff(h.YData, 1, 2).^2 + diff(h.ZData, 1, 2).^2); max(abs(W - 0.3)) < 1e-12",
          "clf; [X, Y, Z] = meshgrid(-2:0.25:2, -2:0.25:2, 0:0.25:3); h = streamribbon(X, Y, Z, -Y, X, ones(size(X)), "
          "0, 0, 0, 0.5); a = unwrap(atan2(diff(h.YData, 1, 2), diff(h.XData, 1, 2))); z = h.ZData(:, 1); abs(a(end) - "
          "a(1) - z(end) + z(1)) < 2e-2",
          "clf; h = line([1 2], [0 0]); rotate(h, [0 0 1], 90, [0 0 0]); max(abs([h.XData, h.YData - [1 2]])) < 1e-15 "
          "&& isempty(h.ZData)",
          "clf; [x, y, z] = sphere(6); h = surf(x + 2, y, z); rotate(h, [0 90], 180, [0 0 0]); max(abs(h.XData(:) + "
          "x(:) + 2)) < 1e-14 && max(abs(h.ZData(:) - z(:))) < 1e-14",
          "clf; h = patch([0 1 0], [0 0 1], 'r'); rotate(h, [1 0 0], 90, [0 0 0]); max(max(abs(h.Vertices - [0 0 0; 1 "
          "0 0; 0 0 1]))) < 1e-15",
          "l = lightangle(30, 60); [a, e] = lightangle(l); lightangle(l, -90, 0); abs(a - 30) < 1e-12 && abs(e - 60) < "
          "1e-12 && max(abs(l.Position - [-1 0 0])) < 1e-15",
          "h = polar([0 pi / 2], [1 2]); ztickangle(30); max(abs(h.YData - [0 2])) < 1e-15 && ztickangle == 30",
          "isequal(material('metal'), {0.3 0.3 1 25 0.5}) && isprop(containers.Map, 'KeyType') && "
          "~isprop(containers.Map, 'X')",
          "close all; isequal(gsvd(diag([1e-30 1e-36]), 1e10 * eye(2)) ./ [1e-46; 1e-40] > 1 - 1e-14, [true; true])",
          "A = reshape(1:15, 3, 5); B = magic(5); [U, V, X, C, S] = gsvd(A, B); norm(U * C * X' - A) < 1e-13 && norm(V "
          "* S * X' - B) < 1e-13 && norm(C' * C + S' * S - eye(5)) < 1e-14",
          "nzmax(spalloc(3, 3, 7)) == 7 && nzmax(sparse(3, 3)) == 1 && nzmax(sparse([1 0 2]) * 0) == 1 && "
          "nzmax(sparse([1 0 2])) == 2",
          "abs(integral(inline('sin(x)'), 0, pi) - 2) < 1e-12",
      });
}

// A pencil with a nearly singular B, for which the first iteration of qz stagnates.
TEST(Interp, QzStartsAgain) {
  Interp in;
  in.eval(
      "C = [-1.3457620267806991e-11 3.5074090433304068e-09 -2.2032854237060082e-12 -8.8783842949993907e-09 "
      "-1.1274581192031372e-05 -3.0776606984120442e-13;0.0030854769272979747 1.343721369940541e-06 "
      "-7.8670231888039956e-09 -6.5650876732018026e-09 6.357927443286684e-13 1.6328895355458345e-12]; L = "
      "[-7.2038975141310223e-06 0.0018819499630282482;5.9521298571375322e-15 -8.8349980612586119e-16]; A = "
      "diag(ones(4, 1) / 2, 2) + diag(ones(4, 1) / 2, -2); A(5:6, 3:4) = eye(2); A(1:2, :) = C; B = eye(6); B(1:2, "
      "1:2) = L;");
  const auto small = [&](const std::string& code) { EXPECT_LT(in.eval(code).scalarDouble(), 1e-13) << code; };
  in.eval("[S, T, Q, Z] = qz(A, B, 'real');");
  small("norm(Q * A * Z - S)");
  small("norm(Q * B * Z - T)");
  small("norm(Q * Q' - eye(6)) + norm(Z * Z' - eye(6))");
  small("norm(tril(S, -2)) + norm(tril(T, -1))");
  EXPECT_EQ(in.eval("numel(eig(A, B))").scalarDouble(), 6);
}

// The output of a transform is real until a line needs complex values.
TEST(Interp, FftOfRealAndComplexLines) {
  Interp in;
  in.eval(
      "x = zeros(20, 9); x(3, :) = 1:9; x(19, 2) = 1i; y = fft(x, [], 2); z = zeros(20, 9); "
      "for k = 1:20, z(k, :) = fft(complex(x(k, :))); end");
  for (const char* c :
       {"isequal(y, z)", "isequal(fft(x.'), z.')", "isequal(fft(single(x), [], 2), single(z))",
        "isequal(ifft(y, [], 2, 'symmetric'), real(ifft(y, [], 2)))", "isreal(ifft(single(y), 'symmetric'))",
        "isequal(fft(reshape(x, 4, 5, 9), [], 3), reshape(z, 4, 5, 9))", "isreal(fft(x(1:2, :), [], 2))",
        "isequal(ifft(1:20, 'symmetric'), real(ifft((1:20) + 0)))", "isequal(size(fft(x, 0, 2)), [20 0])"})
    EXPECT_TRUE(in.eval(c).scalarDouble() == 1) << c;
}

// All factors, the chirp transform, and lengths above the limit of the plans for several lines.
TEST(Interp, FftMatchesTheSum) {
  Interp in;
  const auto small = [&](const std::string& code) { EXPECT_LT(in.eval(code).scalarDouble(), 3e-15) << code; };
  in.eval(
      "e = 0; f = 0; g = 0; for n = [1:66 77 95 97 119 121 128 143 169 210 199 210 211 256 422 500 1021], k = "
      "(0:n-1)'; "
      "x = sin(k * (1:3) + k.^2) + 1i * cos(k * [3 4 7]); F = exp(-2i * pi * mod(k * k', n) / n); "
      "y = fft(x, [], 1); e = max(e, norm(y - F * x) / norm(y)); "
      "f = max(f, norm(ifft(y, [], 1) - x) / norm(x)); g = g + ~isequal(fft(x(:, 2), [], 1), y(:, 2)); end");
  small("e");
  small("f");
  small("g");
  for (const char* n : {"2048", "2049", "4096", "4099", "5000", "8192"}) {
    in.eval(std::string("x = sin((1:") + n + ")'.^2 * [1 2 3]); y = fft(x); s = sum(x);");
    small("norm(ifft(y) - x) / norm(x)");
    small("norm(y(1, :) - s) / norm(y)");
    small("double(~isequal(fft(x(:, 3)), y(:, 3)))");
  }
}

// YALMIP needs these, where GNU Octave gives an error: a matrix counts as one column, and the limit for a = 0.
TEST(InterpNumeric, MatricesInToeplitzAndHankel) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("isequal(toeplitz([1; 2; 3], [1 2; 4 5]), toeplitz([1; 2; 3], [1 4 2 5]))");
  yes("isequal(hankel([1 2; 4 5], [5 6 7]), hankel([1 4 2 5], [5 6 7]))");
  yes("isequal(hankel([1 2], [2 3; 4 5]), hankel([1 2], [2 4 3 5]))");
  yes("isequal(gammaincinv([0 0.5 1], 0), [0 0 0]) && gammaincinv(0.5, 0, 'upper') == 0");
  for (const char* code : {"toeplitz([1 2; 3 4])", "toeplitz([1 2; 3 4], [1 2])", "hankel([1 2; 3 4])"})
    EXPECT_THROW(q.in.eval(code), Eigenkleid::Error) << code;
}

// All points are on one side of each facet, and the facets with a point inside fill the volume.
TEST(InterpNumeric, ConvexHullInFourDimensions) {
  Quiet q;
  q.in.eval(
      "rng(4); x = [rand(40, 4); dec2bin(0:15) - '0']; [k, v] = convhulln(x); c = mean(x); w = 0; ok = true; "
      "for j = 1:size(k, 1), p = x(k(j, :), :); n = null(p(2:end, :) - p(1, :)); h = (x - p(1, :)) * n; ok = ok && "
      "size(n, 2) == 1 && (all(h < 1e-9) || all(h > -1e-9)); w = w + abs(det(p - c)) / 24; end");
  EXPECT_EQ(interp::repr(q.in.eval("ok && abs(v - 1) < 1e-12 && abs(w - 1) < 1e-9 && min(k(:)) > 40")),
            "logical 1x1 1");
}

TEST(ExactSum, RoundsOnceForEachOrder) {
  const double inf = std::numeric_limits<double>::infinity(), eps = 0x1p-52, big = 0x1.fffffffffffffp1023;
  struct Case {
    std::vector<double> values;
    double sum;
  };
  const Case cases[] = {{{0.1, 0.2, 0.3}, 0.6},
                        {{1, 1e100, 1, -1e100}, 2},
                        {{1, eps / 2, 0}, 1},                                 // a tie goes to the even number
                        {{1, eps / 2, eps, eps / 4, 0x1p-900}, 1 + 2 * eps},  // just above a tie
                        {{1, eps / 2, 0x1p-900}, 1 + eps},
                        {{1, eps / 2, -0x1p-900}, 1},
                        {{-1, -eps / 2, -0x1p-900}, -1 - eps},
                        {{0x1p-1074, 0x1p-1074, 0x1p-1074}, 0x1.8p-1073},
                        {{big, big, -big}, big},
                        {{big, big, -big, -big, 3}, 3},
                        {{big, big, 1}, inf},
                        {{inf, 1, big, big}, inf},
                        {{-inf, big, big}, -inf},
                        {{-0.0, -0.0, -0.0}, -0.0},
                        {{-0.0, 1, -1}, 0.0}};
  for (Case c : cases) {
    std::sort(c.values.begin(), c.values.end());
    do {
      const double s = Eigenkleid::internal::ExactSum::of(c.values.size(), [&](size_t k) { return c.values[k]; });
      EXPECT_EQ(s, c.sum);
      EXPECT_EQ(std::signbit(s), std::signbit(c.sum));
    } while (std::next_permutation(c.values.begin(), c.values.end()));
  }
  for (const double other : {-inf, std::numeric_limits<double>::quiet_NaN()}) {
    const double v[] = {inf, 1, other};
    EXPECT_TRUE(std::isnan(Eigenkleid::internal::ExactSum::of(3, [&](size_t k) { return v[k]; })));
  }
}

// Each form of qr of a sparse matrix, for real and complex ones, also with dependent columns: the products give A
// again, Q is unitary, and R is triangular with its rows of zeros last.
TEST(InterpNumeric, FormsOfSparseQr) {
  Quiet q;
  q.in.eval(R"(
function [worst, zeros] = qrError(form, isComplex, dependent)
  worst = 0; zeros = 0;
  for k = 1:60
    m = randi(8); n = randi(8);
    A = sprandn(m, n, 0.5);
    if isComplex, A = A + 1i * sprandn(m, n, 0.5); end
    if dependent && n > 2, A(:, randi(n - 1) + 1) = 2 * A(:, 1); A(:, randi(n)) = 0; end
    F = full(A); B = randn(m, 2) + isComplex * 1i * randn(m, 2); s = 1 + norm(F); rows = m; p = 1:n; Q = []; C = [];
    switch form
      case 'R', R = qr(A);
      case 'R0', R = qr(A, 0); rows = min(m, n);
      case 'QR', [Q, R] = qr(A);
      case 'QR0', [Q, R] = qr(A, 0); rows = min(m, n);
      case 'QRecon', [Q, R] = qr(A, 'econ'); rows = min(m, n);
      case 'QRP', [Q, R, P] = qr(A); [p, ~] = find(P); p = p(:)';
      case 'QRP0', [Q, R, p] = qr(A, 0); rows = min(m, n);
      case 'QRvector', [Q, R, p] = qr(A, 'vector');
      case 'CR', [C, R] = qr(A, B);
      case 'CR0', [C, R] = qr(A, B, 0); rows = min(m, n);
    end
    G = full(R);
    e = norm(G' * G - F(:, p)' * F(:, p)) / s^2 + norm(tril(G, -1)) + ~issparse(R) + ~isequal(size(R), [rows, n]);
    if ~isempty(Q), e = e + norm(full(Q * R) - F(:, p)) / s + norm(full(Q' * Q) - eye(rows)); end
    if ~isempty(C), e = e + norm(full(R' * C) - F' * B) / s; end
    zero = all(G == 0, 2);
    worst = max(worst, e + any(diff(zero) < 0));
    zeros = zeros + any(zero);
  end
end)");
  for (const char* form : {"R", "R0", "QR", "QR0", "QRecon", "QRP", "QRP0", "QRvector", "CR", "CR0"})
    for (const char* kind : {"false, false", "false, true", "true, false", "true, true"}) {
      q.in.eval(std::string("rng(9); [worst, zeros] = qrError('") + form + "', " + kind + ");");
      EXPECT_LT(q.in.eval("worst").elementAs<double>(0), 1e-12) << form << ", " << kind;
      if (std::string(kind).find(", true") != std::string::npos) {
        EXPECT_GT(q.in.eval("zeros").elementAs<double>(0), 3) << form << ", " << kind;
      }
    }
}

// The solvers and factorizations of complex matrices, against the real matrix [re -im; im re] of twice the size.
TEST(InterpNumeric, ComplexLinearAlgebra) {
  Quiet q;
  q.in.eval(R"(
rng(4); W = @(A) [real(A) -imag(A); imag(A) real(A)]; V = @(x) [real(x); imag(x)]; e = zeros(1, 12);
for k = 1:100
  n = randi(7);
  D = randn(n) + 1i * randn(n); D(rand(n) < 0.4) = 0; D = D + (6 + 1i) * eye(n);
  Z = sparse(D); b = randn(n, 2) + 1i * randn(n, 2);
  own = [norm(W(inv(D)) - inv(W(D))), norm(W(full(inv(Z))) - inv(W(D))), ...
         abs(abs(det(D))^2 / det(W(D)) - 1), abs(det(Z) / det(D) - 1), ...
         norm(V(D \ b) - W(D) \ V(b)), norm(V(Z \ b) - W(D) \ V(b)), norm(V(full(Z \ sparse(b))) - W(D) \ V(b)), ...
         norm(b.' / D - (D.' \ b).'), norm(b.' / Z - (D.' \ b).'), ...
         norm(full([Z, zeros(n, 0), real(Z), D]) - [D, real(D), D]), norm(full([Z; zeros(0, n); real(Z)]) - [D; real(D)]), ...
         abs(rcond(D) * norm(D, 1) * norm(inv(D), 1) - 1) > 0.9];
  e = max(e, own);
end)");
  EXPECT_LT(q.in.eval("max(e)").elementAs<double>(0), 1e-11) << interp::repr(q.in.eval("e"));
}

// GNU Octave adds in the order of the input, so that its last digits change with the order.
TEST(InterpNumeric, SumsOfTripletsDoNotDependOnTheirOrder) {
  Quiet q;
  q.in.eval(
      "rng(1); n = 60; ok = true; for t = 1:20, i = randi(4, n, 1); j = randi(3, n, 1); "
      "v = randn(n, 1) .* 10 .^ randi([-8 8], n, 1); if mod(t, 2), v = v + 1i * randn(n, 1); end, "
      "f = @(p) {num2hex(real(full(sparse(i(p), j(p), v(p), 4, 3)))), num2hex(imag(full(sparse(i(p), j(p), v(p), 4, "
      "3)))), num2hex(real(accumarray([i(p) j(p)], v(p)))), num2hex(real(accumarray(i(p), v(p), [6 1], [], NaN))), "
      "num2hex(accumarray(i(p), single(real(v(p)))))}; "
      "r = f(1:n); for k = 1:20, ok = ok && isequal(r, f(randperm(n))); end, end");
  EXPECT_EQ(interp::repr(q.in.eval("ok")), "logical 1x1 1");
  EXPECT_EQ(interp::repr(q.in.eval("full(sparse([1 1 1], 1, [0.1 0.2 0.3])) == 0.6")), "logical 1x1 1");
}

// sparse(i, j, v) puts the entries into their columns without a list of all of them.
TEST(InterpNumeric, SparseFromEntries) {
  Quiet q;
  q.in.eval(
      "rng(2); r = true; for t = 1:40, m = randi(9); n = randi(9); k = randi(60); i = randi(m, k, 1); j = randi(n, k, "
      "1); "
      "v = randi([-2 2], k, 1); if mod(t, 3) == 0, v = v + 1i * randi([-1 1], k, 1); end, f = zeros(m, n); "
      "g = false(m, n); for e = 1:k, f(i(e), j(e)) = f(i(e), j(e)) + v(e); g(i(e), j(e)) = g(i(e), j(e)) || v(e) ~= 0; "
      "end, s = sparse(i, j, v, m, n); b = sparse(i, j, v ~= 0, m, n); "
      "r = r && isequal(full(s), f) && nnz(s) == nnz(f) && isreal(s) == isreal(f) && islogical(b) && "
      "isequal(full(b), g) && isequal(size(sparse(i, j, v)), [max(i) max(j)]); end");
  for (const char* code : {
           "r",
           "isequal(full(sparse([3 1 2], 2, 5)), [0 5; 0 5; 0 5])",
           "isequal(full(sparse(2, [3 1 3], [1 2 4])), [0 0 0; 2 0 5])",
           "isequal(full(sparse(2, 2, 7, 3, 3)), [0 0 0; 0 7 0; 0 0 0])",
           "isequal(full(sparse([1 1], [1 1], [3 -3])), 0) && nnz(sparse([1 1], [1 1], [3 -3])) == 0",
           "isequal(size(sparse([], [], [], 4, 5)), [4 5]) && isequal(size(sparse([], [], [])), [0 0])",
           "isequal(full(sparse(int8([1 2]), single([2 1]), true(1, 2))), logical([0 1; 1 0]))",
           "isequal(sparse(sparse([1 2]), [1 2], sparse([3 4])), sparse([3 0; 0 4]))",
           "n = 200000; p = mod((1:n)' * 7919, n) + 1; s = sparse(p, 1, p); isequal(full(s), (1:n)')",
           "s = sparse(1, p, p); isequal(full(s), 1:n) && isequal(sparse(p, p, 1), speye(n))",
           "nzmax(sparse([1 1 2], 1, [3 -3 0])) == 1 && nzmax(sparse([1 1 2 3], 1, [3 3 1 0])) == 2",
           "nzmax(round(sparse([0.2 3 0.1 4]))) == 2 && nzmax(-sparse([1 0 2])) == 2 && nzmax(0 * speye(5)) == 1",
       })
    EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code;
}

// Functions of each value of a large sparse matrix work in blocks. The first complex value can be in any block.
TEST(InterpNumeric, SparseValuesInBlocks) {
  Quiet q;
  q.in.eval(
      "n = 150000; i = (1:n)'; v = mod(i, 7) + 0.5; s = sparse(mod(i, 1000) + 1, floor((i - 1) / 1000) + 1, v, 1000, "
      "200); z = s; z(1000, 149) = 3 - 4i; w = s; w(500, 140) = -4; "
      "same = @(f, x) isequaln(full(f(x)), f(full(x))) && issparse(f(x)) && isreal(f(x)) == isreal(f(full(x))) && "
      "nnz(f(x)) == nnz(f(full(x))) && strcmp(class(f(x)), class(f(full(x))));");
  for (const char* f : {"x * 2",
                        "2 * x",
                        "x / 4",
                        "x .* 1i",
                        "x * (1 + 2i)",
                        "-x",
                        "round(x - 0 * x)",
                        "fix(x / 3)",
                        "sqrt(x)",
                        "abs(x)",
                        "real(x)",
                        "imag(x)",
                        "conj(x)",
                        "sin(x)",
                        "sign(x)",
                        "logical(x)",
                        "x > 2",
                        "x .^ 2",
                        "isnan(x)",
                        "double(x ~= 0) * 3"})
    for (const char* x : {"s", "z", "w"}) {
      if (*x == 'z' && std::string(f) == "logical(x)") continue;  // an error
      EXPECT_EQ(interp::repr(q.in.eval("same(@(x) " + std::string(f) + ", " + x + ")")), "logical 1x1 1")
          << f << " of " << x;
    }
  // Values that become 0 leave the pattern: all of the first and the last column, one in three of the others, and those
  // at the border of two blocks. NaN stays.
  q.in.eval(
      "u = mod(i, 3) + 0.4 * (mod(i, 3) == 0); u(i <= 1000 | i > n - 1000) = 0.1; u(65530:65540) = 0.2; u(70000) = "
      "NaN; t = sparse(mod(i, 1000) + 1, floor((i - 1) / 1000) + 1, u, 1000, 150); k = 1e-200; "
      "gone = @(f) isequaln(full(f(t)), f(full(t))) && nnz(f(t)) == nnz(f(full(t))) && numel(nonzeros(f(t))) == "
      "nnz(f(t)) && isequal(find(f(t)), find(f(full(t)))) && nnz(f(t)) < nnz(t);");
  for (const char* f : {"round(x)", "fix(x)", "floor(x)", "x * 0", "k * (k * x)", "-(round(x))", "abs(round(x))",
                        "round(x) * 1i", "imag(x + 0 * x)", "1e-6 * round(x)"})
    EXPECT_EQ(interp::repr(q.in.eval("gone(@(x) " + std::string(f) + ")")), "logical 1x1 1") << f;
  EXPECT_THROW(q.in.eval("s * single(2)"), Eigenkleid::Error);
}

// Parts of a complex array without imaginary values are real, as in GNU Octave 11.3. So sort uses their order as real
// numbers.
TEST(InterpNumeric, PartsOfComplexArraysAreReal) {
  Quiet q;
  q.in.eval("z = [3; 1+2i; -2; -4]; s.a = z; c = {z};");
  for (const char* code : {
           "y = z; y(2) = []; isreal(y) && isequal(sort(y), [-4; -2; 3])",
           "y = z; y(imag(y) ~= 0) = []; isreal(y) && isequal(sort(y), [-4; -2; 3])",
           "y = [z z]; y(2, :) = []; isreal(y) && isequal(size(y), [3 2])",
           "y = cat(3, z, z); y(2, :, :) = []; isreal(y)",
           "y = single(z); y(2) = []; isreal(y) && isa(y, 'single')",
           "y = sparse(z); y(2) = []; isreal(y) && issparse(y)",
           "y = sparse([z z]); y(2, :) = []; isreal(y) && issparse(y)",
           "s.a(2) = []; c{1}(2) = []; isreal(s.a) && isreal(c{1})",
           "y = z; y(1) = []; ~isreal(y) && y(1) == 1+2i",
           "isequal(cellfun(@isreal, num2cell(z)), [true; false; true; true])",
           "isequal(arrayfun(@isreal, z), [true; false; true; true])",
           "r = []; for x = z.', r(end + 1) = isreal(x); end, isequal(r, [1 0 1 1])",
           "r = []; for x = [z z].', r(end + 1) = isreal(x); end, isequal(r, [1 0 1 1])",
       })
    EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code;
}

// Figures and axes that hide their handles are not the current ones, as in GNU Octave 11.3.
TEST(InterpNumeric, HiddenHandlesAreNotCurrent) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("f = figure; w = waitbar(0, 't'); g = figure('HandleVisibility', 'callback'); isequal(gcf, f)");
  yes("isequal(get(groot, 'Children'), f) && numel(allchild(groot)) == 3");
  yes("plot(1:3); isequal(get(gca, 'Parent'), f)");
  yes("waitbar(0.5, w); figure(g); isequal(gcf, f)");
  yes("set(groot, 'CurrentFigure', g); isequal(gcf, g)");
  yes("figure(f); a = gca; b = axes('HandleVisibility', 'off'); isequal(gca, a) && isvalid(b)");
  yes("close(f); delete(w); delete(g); isempty(get(groot, 'Children'))");
}

// A comparison of a row and a column behind a sparse mask uses only the pattern of the mask.
TEST(InterpNumeric, SparseMaskOfLargeComparison) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("n = 80416; S = speye(n); T = S(4:n, :); u = union(S, S(1:3, :), 'rows'); c = intersect(S, S(4:9, :), 'rows'); "
      "d = setdiff(S, T, 'rows'); x = setxor(S, T, 'rows'); isequal(unique(S), [0; 1]) && issparse(u) && issparse(c) "
      "&& "
      "isequal([nnz(ismember(S, S(5:9, :), 'rows')), size(u, 1), size(c, 1), size(d, 1), size(x, 1)], [5 n 6 3 3])");
  yes("n = 80416; S = speye(n); S(3, 2) = 1; s = (1:n)'; r = S & (s > s'); nnz(r) == 1 && r(3, 2)");
  yes("c = sum(S, 2); r = (S == c) & (c' > c); issparse(r) && nnz(r) == 0");
  yes("G = logical(sparse([1:n 5], [mod(0:n-1, 600) + 1, 9], 1)); u = unique(G, 'rows'); isequal(size(u), [601 600])");
  yes("[b, i] = sortrows(-S); b(1, 1) == -1 && isequal(i(1:4)', [1 3 2 4])");
  EXPECT_EQ(interp::repr(q.in.eval("try, sparse(ones(2)) & ([1 2 3] > [1; 2]); catch e, r = 'error'; end, r")),
            "char 1x5 101 114 114 111 114");
}

// The two y-axes of yyaxis keep their own limits, labels, colors and lines.
TEST(InterpNumeric, YAxesOfTwoSides) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("yyaxis left; a = plot(1:3, [10 20 30]); ylabel('L'); ylim([0 40]); ax = gca; isequal(ylim, [0 40])");
  yes("yyaxis right; b = plot(1:3, [1 2 4]); ylabel('R'); isequal(ylim, [1 4]) && ax == gca && isvalid(a)");
  yes("strcmp(ax.YLabel.String, 'R') && strcmp(ax.YAxisLocation, 'right') && isequal(b.Color, ax.YColor)");
  yes("set(ax, 'YColor', 'r'); yyaxis left; isequal(ylim, [0 40]) && strcmp(ax.YLabel.String, 'L')");
  yes("isequal(a.Color, ax.YColor) && ~isequal(a.Color, b.Color)");
  yes("plot(1:3, [5 6 7]); ~isvalid(a) && isvalid(b) && isequal(ylim, [5 7])");
  yes("yyaxis right; isequal(ylim, [1 4]) && isequal(ax.YColor, [1 0 0])");
  yes("cla reset; ~isvalid(b) && isequal(ylim, [0 1]) && strcmp(ax.YAxisLocation, 'left')");
  EXPECT_EQ(interp::repr(q.in.eval("try, yyaxis('top'); catch e, r = e.identifier; end, r")).substr(0, 4), "char");
}

TEST(InterpNumeric, PlotBoxProjectionAndErrorBars) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("ax = gca; isequal(tightPosition(ax), ax.Position)");
  yes("axis([0 2 0 1]); daspect([1 1 1]); ax.Units = 'points'; p = tightPosition(ax); abs(p(3) - 2 * p(4)) < 1e-9");
  yes("q = ax.Position; all(abs(p(1:2) + p(3:4) / 2 - q(1:2) - q(3:4) / 2) < 1e-9)");
  yes("a = camproj; camproj('perspective'); strcmp(a, 'orthographic') && strcmp(camproj, 'perspective')");
  yes("h = errorbar(1:3, 4:6, [1 2 3], 'horizontal', 'LineStyle', 'none'); isequal(h.XNegativeDelta, 1:3) && "
      "isempty(h.YNegativeDelta) && strcmp(h.LineStyle, 'none')");
  yes("h = errorbar(1:3, 4:6, [1 2 3], 'both', 'r--'); isequal(h.XPositiveDelta, h.YPositiveDelta, 1:3) && "
      "strcmp(h.LineStyle, '--')");
  yes("h = errorbar(1:2, 1:2, 1:2, 3:4, 5:6, 7:8, 'o'); isequal(h.XNegativeDelta, 5:6) && isequal(h.XPositiveDelta, "
      "7:8) && strcmp(h.Marker, 'o')");
}

// The linear and quadratic values are those of chirp in the signal package 1.4.9 of GNU Octave.
TEST(InterpNumeric, Chirp) {
  Quiet q;
  q.in.eval("t = 0:0.3:1.2; near = @(x, y) max(abs(x - y)) < 1e-11;");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("near(chirp(t, 2, 1, 5), [1 -0.0941083133185 -0.0627905195293 0.995561964603 -0.929776485888])");
  yes("near(chirp(t, 2, 1, 5, 'q'), [1 -0.698165418993 -0.863923417193 -0.983445204995 0.693653305813])");
  yes("near(chirp(t, 5, 1, 2, 'quadratic'), [1 -0.985644595149 0.212007109922 0.131564359092 -0.137790290685])");
  yes("near(chirp(t, 2, 1, 5, 'linear', 90), [0 0.995561964603 0.998026728428 -0.0941083133185 0.368124552685])");
  yes("near(chirp(t, 2, 1, 5, 'logarithmic'), cos(2 * pi * 2 / log(2.5) * (2.5 .^ t - 1)))");
  yes("near(chirp(t, 5, 1, 2, 'quadratic', 0, 'concave'), chirp(t, 5, 1, 2, 'quadratic'))");
  // The convex sweep down has its vertex at t1: the same as the concave sweep up in the other direction of time.
  yes("near(chirp(t, 5, 1, 2, 'quadratic', 0, 'convex'), cos(2 * pi * (2 * t + 1 - (1 - t) .^ 3)))");
  yes("isequal(size(chirp(t')), [5 1]) && isequal(chirp(0), 1)");
  EXPECT_EQ(interp::repr(q.in.eval("try, chirp(1, 0, 1, 5, 'log'); catch e, r = 'error'; end, r")),
            "char 1x5 101 114 114 111 114");
}

// The tolerances that fmincon uses are fields; an older name sets the present one too.
TEST(InterpNumeric, OptionsOfFmincon) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("o = optimoptions('fmincon', 'Algorithm', 'sqp'); o.StepTolerance == 1e-6 && o.ConstraintTolerance == 1e-6");
  yes("o = optimoptions('fmincon', 'TolX', 1e-3); o.StepTolerance == 1e-3");
  yes("o = optimoptions(o, 'TolFun', 1e-2, 'StepTolerance', 1e-9); isequal([o.StepTolerance o.FunctionTolerance "
      "o.OptimalityTolerance], [1e-9 1e-2 1e-2])");
  yes("o = optimoptions('fmincon', 'Display', 'off'); f = @(x) (x - 1)^4; [~, ~, ~, p] = fmincon(f, 5, [], [], [], [], "
      "0, 9, [], o); o.TolX = 0.1; o.TolFun = 0.1; [~, ~, ~, q] = fmincon(f, 5, [], [], [], [], 0, 9, [], o); "
      "q.iterations < p.iterations");
}

// view with one output gives the matrix of the parallel projection, which trplot of the Spatial Math toolbox uses.
TEST(InterpNumeric, ViewMatrix) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("a = axes; view(a, 30, 20); T = view(a); isequal(T, viewmtx(30, 20)) && norm(T * T' - eye(4)) < 1e-15");
  yes("view(2); T = view; norm(T - eye(4)) < 1e-15");
  yes("view(3); [az, el] = view; isequal([az el], [-37.5 30])");
}

// The product k * step is rounded before the sum on every processor, also in builds with fused multiply-add.
TEST(InterpNumeric, RangesRoundTwoTimes) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("x = -0.5:0.01:1.8; x(51) == 0 && nnz(x > 0) == 180 && isequal(x(1:end-1), -0.5 + (0:229) * 0.01)");
  const std::string all = "n = 0; for s = [0.01 0.02 0.05 0.1 0.001], for m = 1:200, ";
  yes(all + "x = -m*s:s:m*s; n = n + (x(m + 1) ~= 0); end, end, n == 0");
  yes(all + "x = m*s:-s:-m*s; n = n + (x(m + 1) ~= 0); end, end, n == 0");
  yes(all + "x = -m*s:s:m*s; y = -m*s + (0:2*m) * s; n = n + ~isequal(x(1:end-1), y(1:end-1)); end, end, n == 0");
  yes(all + "k = 0; for x = -m*s:s:m*s, k = k + 1; if k == m + 1, n = n + (x ~= 0); end, end, end, end, n == 0");
  yes(all + "x = single(-m*s:s:m*s); y = [-m*s:s:m*s, 1]; n = n + (x(m + 1) ~= 0) + (y(m + 1) ~= 0); end, end, n == 0");
  yes("s = 0.1; x = linspace(-5, 3, 81); k = 0:40; isequal(x(2:40), -5 + k(2:40) * (8 / 80))");
  yes("[x, y] = meshgrid(-0.5:0.01:1.8, -0.5:0.1:0.5); all(x(:, 51) == 0) && all(y(6, :) == 0)");
  yes("x = 1e15:3:1e15+300; isequal(x, 1e15 + (0:100) * 3) && isequal(0:2^40:2^45, (0:32) * 2^40)");
}

// Octave has no join for texts; the results are those of RunMat 0.7.6.
TEST(InterpNumeric, JoinTexts) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("isequal(join([\"a\" \"b\" \"c\"]), \"a b c\") && isequal(join([\"a\"; \"b\"], '-'), \"a-b\")");
  yes("s = [\"a\" \"b\"; \"c\" \"d\"]; isequal(join(s), [\"a b\"; \"c d\"]) && isequal(join(s, 1), [\"a c\" \"b d\"])");
  yes("isequal(join(s, '-', 1), [\"a-c\" \"b-d\"]) && isequal(join(s, [\"1\"; \"2\"]), [\"a1b\"; \"c2d\"])");
  yes("isequal(join({'x', 'y'}, '/'), {'x/y'}) && isequal(join({'x', 'y'; 'z', 'w'}, '/'), {'x/y'; 'z/w'})");
  yes("isequal(join([\"a\" \"b\" \"c\"], {'+', '='}), \"a+b=c\") && isequal(join([\"a\" \"b\"], '\\n'), \"a\\nb\")");
  yes("isequal(join(strings(1, 0)), \"\") && isequal(join({}), {}) && isequal(join(\"abc\"), \"abc\")");
  EXPECT_THROW(q.in.eval("join([\"a\" \"b\" \"c\"], [\"+\" \"=\" \"x\"])"), Eigenkleid::Error);
}

// Programs make a window as large as the contents of its table.
TEST(InterpNumeric, ExtentOfTable) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("t = uitable(figure, 'Data', rand(3, 2)); e = t.Extent; numel(e) == 4 && all(e(1:2) == 0) && all(e(3:4) > 0)");
  yes("t.Data = rand(9, 4); g = t.Extent; all(g(3:4) > 1.5 * e(3:4))");
  yes("t.ColumnWidth = {100, 100, 100, 100}; g = t.Extent; t.ColumnWidth = {200, 100, 100, 100}; "
      "abs(t.Extent(3) - g(3) - 100) < 1e-9");
}

// Octave gives exact symmetry for all of these products.
TEST(InterpNumeric, ProductWithOwnTranspose) {
  Quiet q;
  q.in.eval("rand('twister', 1); randn('twister', 1); S = @(P) isequal(P, P.'); H = @(P) isequal(P, P');");
  const auto none = [&](const std::string& make, const std::string& bad) {
    const std::string code = "n = 0; for m = 2:50, for j = 1:10, " + make + " n = n + double(" + bad + "); end, end, n";
    EXPECT_EQ(interp::repr(q.in.eval(code)), "double 1x1 0") << code;
  };
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  const std::string real = "A = randn(m, mod(m * j, 53) + 1);", cplx = real + " A = A + 1i * randn(size(A));";
  for (const std::string& make : {real, cplx, real + " A = single(A);", cplx + " A = single(A);"}) {
    none(make, "~(H(A * A') && H(A' * A) && S(A * A.') && S(A.' * A))");
    none(make, "~(isreal(diag(A * A')) && issorted(eig(A * A')) && isreal(eig(A * A')))");
    none(make, "norm(A * A' - (A + 0) * complex(A'), 1) > 1e-4 * norm(A, 1) ^ 2");
    none(make + " s.a = A; c = {A}; B = A;", "~(H(s.a * s.a') && H(c{1}' * c{1}) && H(A * B') && H((A) * (A)'))");
    none(make + " k = ceil(size(A, 2) / 2);", "~(H(A(:, 1:k) * A(:, 1:k)') && H(A(:, 1:k)' * A(:, 1:k)))");
  }
  none(real, "~(H(2 * A * A') && H(-A * A') && H(A * -A') && H(mtimes(A, A')))");
  // A fused operation gives other rounding errors in the two orders of a complex product.
  for (const std::string& make :
       {cplx, cplx + " A = single(A);", std::string("A = sprandn(m, m + j, 0.3); A = A + 1i * sprandn(A);")})
    none(make, "~(H(-A * A') && H(A * -A') && H(2 * A * A') && H(A * (A' / 4)) && H(-A' * A) && S(-A * A.'))");
  // The product of a complex vector with itself is a real number.
  for (const std::string one : {"", " v = single(v);"})
    none("v = randn(m, 1) + 1i * randn(m, 1);" + one + " w = v.';",
         "~(isreal(v' * v) && isreal(-v' * v) && isreal(2 * v' * v) && isreal(v' * -v) && isreal(v' * (v / 4)) && "
         "isreal(-w * w') && isreal(2 * w * w') && abs(2 * v' * v / norm(v) ^ 2 - 2) < 1e-5)");
  for (const std::string one : {"", " z = single(z);"}) {
    none("z = randn + 1i * randn;" + one,
         "~(isreal(z * z') && isreal(z * conj(z)) && isreal(z' * z) && isreal(-z * z') && isreal(2 * z * z') && real(z "
         "* "
         "z') > 0 && ~isreal(z * z))");
    none("z = randn(m, j) + 1i * randn(m, j);" + one,
         "~(isreal(z .* conj(z)) && isreal(z .* (z'.')) && isreal(-z .* conj(z)) && isreal(z(1) * conj(z(1))) && "
         "norm(z .* conj(z) - abs(z) .^ 2, 1) < 1e-5 * norm(z, 1) ^ 2)");
  }
  none("z = sprandn(m, m, 0.3); z = z + 1i * sprandn(z);", "~isreal(z .* conj(z))");
  none(real + " B = A'; C = 0.1 * A; P = A * B;", "~(H(P) && H(B * A) && H(C * C') && H(P * P) && H(P ^ 2))");
  // The sizes where Eigen divides a product into blocks in other ways.
  yes("n = 0; for m = [47:2:119, 128, 150, 200, 255, 256, 300], for c = 0:1, A = randn(m, m + 1) + c * 1i * randn(m, m "
      "+ 1); "
      "P = A * A'; Q = A' * A; e = eig(P); n = n + (H(P) && H(Q) && S(A * A.') && isreal(e) && issorted(e)); end, end, "
      "n == 86");
  const std::string sparse = "A = sprandn(m, m + j, 0.3);";
  for (const std::string& make : {sparse, sparse + " A = A + 1i * sprandn(A);"})
    none(make + " B = A';", "~(H(A * A') && H(A' * A) && S(A * A.') && H(A * B) && H(-A * A') && issparse(A * A'))");
}

TEST(InterpNumeric, ComplexPowersHaveTheBitsOfProducts) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  for (const std::string one : {"", "a = single(a);"}) {
    q.in.eval("randn('twister', 3); a = randn(400, 3) + 1i * randn(400, 3); a(1) = complex(-2, 0);" + one);
    q.in.eval("bits = @(x) [num2hex(real(x)) num2hex(imag(x))]; b = a .* a; c = b .* b; r = 1 ./ a;");
    yes("isequal(bits(a .^ 2), bits(b))");
    yes("isequal(bits(a .^ 3), bits(a .* b))");
    yes("isequal(bits(a .^ 4), bits(c))");
    yes("isequal(bits(a .^ 7), bits(a .* b .* c))");
    yes("isequal(bits(a .^ -2), bits(r .* r))");
    yes("isequal(a .^ 0, ones(size(a))) && isequal(a .^ 1, a) && isequal(a(5) ^ 2, a(5) * a(5))");
    yes("isequal(prod(a, 2), a(:, 1) .* a(:, 2) .* a(:, 3))");
    yes("isequal(cumprod(a, 2), [a(:, 1), a(:, 1) .* a(:, 2), a(:, 1) .* a(:, 2) .* a(:, 3)])");
    yes("isreal(prod([a(5) conj(a(5))])) && isequal(prod(a(1:3, :).'), prod(a(1:3, :), 2).')");
  }
}

TEST(InterpNumeric, ComplexTimesInfiniteOrZeroParts) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("z = complex(Inf, 1); p = z * conj(z); real(p) == Inf");
  yes("z = complex(NaN, 1); p = z * conj(z); isnan(real(p)) && isnan(imag(p))");
  yes("p = complex(1e200, 1e200) * complex(1e200, -1e200); real(p) == Inf && isnan(imag(p))");
  yes("p = complex(-1, 0) * complex(0, 1); real(p) == 0 && imag(p) == -1");
  yes("isequal((1 + 2i) * (3 - 4i), 11 + 2i) && isequal([1i 2] .* [1i 3i], [-1 6i])");
}

// The operands are the same data, but not a matrix and its transpose.
TEST(InterpNumeric, ProductsThatAreNotWithTheOwnTranspose) {
  Quiet q;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("A = reshape(1:36, 6, 6); B = A; B(1, 6) = 0; P = zeros(6); for k = 1:6, P = P + A(:, k) * B(:, k)'; end, "
      "isequal(A * B', P) && isequal(B * A', P') && ~isequal(P, P')");
  yes("A = reshape(1:12, 3, 4); B = reshape(A, 4, 3); isequal(A * B, [70 158 246; 80 184 288; 90 210 330])");
  yes("A = [1 2; 3 4] + 1i * [0 1; 1 0]; isequal(A * A', A * [1 3-1i; 2-1i 4]) && isequal(A' * A.', A' * [1 3+1i; 2+1i "
      "4])");
  yes("A = [1 NaN; 2 3]; isequaln(A * A', [NaN NaN; NaN 13]) && isequal(zeros(3, 0) * zeros(3, 0)', zeros(3))");
  yes("A = ones(40, 0); isequal(A * A', zeros(40)) && isequal(size(A' * A), [0 0])");
  yes("A = ['ab'; 'cd']; isequal(A * A', double(A) * double(A)') && isequal(true(2) * true(2)', [2 2; 2 2])");
  EXPECT_THROW(q.in.eval("A = int8([1 2; 3 4]); A * A'"), Eigenkleid::Error);
  EXPECT_THROW(q.in.eval("A = ones(2, 2, 2); A * A'"), Eigenkleid::Error);
}

// Products of a real and a complex matrix, and of a transposed matrix and a vector, have ways of their own.
TEST(Interp, MixedAndTransposedProducts) {
  Interp in;
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(in.eval(code)), "logical 1x1 1") << code; };
  in.eval(
      "function p = slow(a, b), p = zeros(size(a, 1), size(b, 2)); for i = 1:size(a, 1), for j = 1:size(b, 2), "
      "p(i, j) = sum(reshape(a(i, :), [], 1) .* reshape(b(:, j), [], 1)); end, end, end\n"
      "function r = near(x, y), r = isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-13 * (1 + abs(y(:)))) && "
      "isreal(x) == isreal(y); end");
  for (const char* size : {"[1 1 1]", "[1 5 1]", "[5 1 4]", "[4 3 1]", "[4 3 2]", "[1 3 7]", "[7 9 5]", "[40 30 20]"}) {
    in.eval(std::string("s = ") + size +
            "; m = s(1); n = s(2); k = s(3); R = sin(reshape(1:m*n, m, n)); C = R + 1i * cos(reshape(1:m*n, m, n)); "
            "r = cos(reshape(1:n*k, n, k)); c = r - 1i * sin(reshape(1:n*k, n, k)); Q = R.'; q = R'; D = C.'; E = C';");
    for (const char* code :
         {"near(R * r, slow(R, r))", "near(R * c, slow(R, c))", "near(C * r, slow(C, r))", "near(C * c, slow(C, c))",
          "near(Q' * r, slow(R, r))", "near(Q' * c, slow(R, c))", "near(Q.' * c, slow(R, c))",
          "near(D.' * c, slow(C, c))", "near(E' * c, slow(C, c))", "near(E' * r, slow(C, r))",
          "near(D.' * r, slow(C, r))", "near(-Q' * c, slow(-R, c))", "near(Q' * c * 2, 2 * slow(R, c))",
          "near(q' * c, slow(R, c))", "near(c' * Q, slow(c', Q))", "near(c' * D, slow(c', D))"})
      yes(code);
    yes("x = single(R) * c; isa(x, 'single') && max(abs(x(:) - reshape(R * c, [], 1))) < 1e-4");
    yes("x = single(C) * r; isa(x, 'single') && max(abs(x(:) - reshape(C * r, [], 1))) < 1e-4");
    yes("isequal((R > 0) * c, double(R > 0) * c) && isequal(C * (r > 0), C * double(r > 0))");
  }
  // As in GNU Octave 11.3: a real Inf does not meet an imaginary zero.
  yes("isequaln([0 0; 1 1] * [Inf + 1i; 1], [complex(NaN, 0); Inf + 1i])");
  yes("isequaln([Inf 1; 2 3] * [1 + 2i; 3 - 1i], [complex(Inf, Inf); 11 + 1i])");
  yes("isequaln([1 + 2i 3; 4 5 - 1i] * [Inf; 1], [complex(Inf, Inf); complex(Inf, NaN)])");
  yes("isequaln([Inf 2; 1 3]' * [1 + 2i; 3 - 1i], [complex(Inf, Inf); 11 + 1i])");
  yes("isreal([1 0; 0 1] * complex([1; 2], [0; 0])) && isequal(size(zeros(3, 0) * complex(zeros(0, 2), 0)), [3 2])");
  yes("x = [1 2; 3 4]; y = x; y' * [1; 1]; isequal(x, y) && isequal((x' * x)', x' * x) && isequal(x' * x', (x * x)')");
  EXPECT_THROW(in.eval("[1 2; 3 4]' * [1; 2; 3]"), Eigenkleid::Error);
}

// The decomposition that qz uses for complex matrices with releases of Eigen that have none.
TEST(SingleShiftQz, DecomposesPairs) {
  using M = Eigen::MatrixXcd;
  const auto check = [](const std::string& name, const M& A, const M& B) {
    SCOPED_TRACE(name);
    const Eigenkleid::internal::SingleShiftQz<M> qz(A, B, true);
    ASSERT_EQ(qz.info(), Eigen::Success);
    const Eigen::Index n = A.rows();
    const M I = M::Identity(n, n);
    const auto below = [](const M& m) { return M(m.triangularView<Eigen::StrictlyLower>()).norm(); };
    EXPECT_EQ(below(qz.matrixS()) + below(qz.matrixT()), 0);
    EXPECT_LE((qz.matrixQ() * qz.matrixS() * qz.matrixZ() - A).norm(), 1e-14 * double(n) * A.norm());
    EXPECT_LE((qz.matrixQ() * qz.matrixT() * qz.matrixZ() - B).norm(), 1e-14 * double(n) * B.norm());
    EXPECT_LE((qz.matrixQ().adjoint() * qz.matrixQ() - I).norm(), 1e-14 * double(n));
    EXPECT_LE((qz.matrixZ().adjoint() * qz.matrixZ() - I).norm(), 1e-14 * double(n));
  };
  for (const Eigen::Index n : {2, 3, 7, 40}) {
    M A(n, n), B(n, n), shift = M::Zero(n, n);
    for (Eigen::Index j = 0; j < n; ++j)
      for (Eigen::Index i = 0; i < n; ++i) {
        A(i, j) = {std::sin(double(3 * i + 7 * j * j + 1)), std::cos(double(5 * i * j + j))};
        B(i, j) = {std::cos(double(2 * i * i + 3 * j)), std::sin(double(i + 11 * j * i + 2))};
        shift((j + 1) % n, j) = 1;
      }
    M singular = B;
    singular.col(n / 2).setZero();
    const M zero = M::Zero(n, n), I = M::Identity(n, n), nilpotent = B.triangularView<Eigen::StrictlyUpper>();
    check("general", A, B);
    check("singular", A, singular);
    check("both singular", singular, singular);
    check("nilpotent", A, nilpotent);
    check("zero", A, zero);
    check("no finite eigenvalue", I, zero);
    check("zero eigenvalues", zero, B);
    check("cycle", shift, I);
    check("large and small", A * 1e150, B * 1e-150);
  }
  M bad = M::Ones(3, 3);
  bad(1, 1) = std::numeric_limits<double>::quiet_NaN();
  EXPECT_NE(Eigenkleid::internal::SingleShiftQz<M>(bad, bad, true).info(), Eigen::Success);
}

// The same for real matrices, also with equal complex eigenvalues, a singular B and a permutation as A.
TEST(DoubleShiftQz, DecomposesPairs) {
  using M = Eigen::MatrixXd;
  std::srand(1);
  for (Eigen::Index n = 2; n <= 12; ++n)
    for (int k = 0; k < 20; ++k) {
      M J = M::Zero(n, n), K = M::Identity(n, n);
      if (k % 4 == 3) {
        for (Eigen::Index i = 0; i < n; ++i) J((i + 1) % n, i) = 1;
      } else {
        for (Eigen::Index i = 0; i + 1 < n; i += 2) J.block<2, 2>(i, i) << 0, 1, -1, 0;
        if (k % 4 == 1) J.diagonal(2).setOnes();
        if (k % 4 == 2) K(0, 0) = 0;
      }
      const M P = M::Random(n, n), R = M::Random(n, n), A = P * J * R, B = P * K * R, I = M::Identity(n, n);
      const Eigenkleid::internal::DoubleShiftQz<M> qz(A, B, true);
      ASSERT_EQ(qz.info(), Eigen::Success) << n << " " << k;
      const M &S = qz.matrixS(), &T = qz.matrixT();
      EXPECT_TRUE(T.isUpperTriangular(0));
      for (Eigen::Index i = 0; i + 1 < n; ++i) {
        EXPECT_TRUE((S.col(i).tail(n - i - 2).array() == 0).all());
        EXPECT_TRUE(i + 2 == n || S(i + 1, i) == 0 || S(i + 2, i + 1) == 0);
      }
      EXPECT_LE((qz.matrixQ() * S * qz.matrixZ() - A).norm(), 1e-14 * double(n) * A.norm());
      EXPECT_LE((qz.matrixQ() * T * qz.matrixZ() - B).norm(), 1e-14 * double(n) * B.norm());
      EXPECT_LE((qz.matrixQ().transpose() * qz.matrixQ() - I).norm(), 1e-14 * double(n));
      EXPECT_LE((qz.matrixZ().transpose() * qz.matrixZ() - I).norm(), 1e-14 * double(n));
    }
}

}  // namespace

// Closed forms, and for the other families that the likelihood has a maximum there. The tests of RunMat check more of
// them.
TEST(Interp, MaximumLikelihood) {
  Classes c;
  c("x = [0.5 1.2 2.3 0.8 1.9 3.1 1.1 0.7 2.6 1.4 4.2 0.9 1.6 2.0 1.3]; q = [0 0 1 0 0 1 0 0 0 0 1 0 0 0 0]; near = "
    "@(a, b, t) isequal(size(a), size(b)) && all(abs(a(:) - b(:)) <= t); best = @(f, p) all(arrayfun(@(k) f(p) <= f(p "
    "+ "
    "1e-4 * ((1:numel(p)) == k)) && f(p) <= f(p - 1e-4 * ((1:numel(p)) == k)), 1:numel(p)));");
  expectTrue(
      c,
      {
          "near(mle([1; 3; NaN; 6; 10], 'Frequency', [1; 3; 11; NaN; 0]), [2.5 sqrt(0.75)], 1e-12)",
          "[p, ci] = mle([3 5], 'Distribution', 'binomial', 'NTrials', 10); near([p; ci], [0.4; 0.1911901; 0.6394574], "
          "1e-6)",
          "[p, ci] = mle([3 7 2], 'Distribution', 'unid', 'Alpha', 0.1); p == 7 && isequal(ci, [7; 15])",
          "[p, ci] = mle([2 4 3], 'Distribution', 'uniform'); s = 2 / 0.05^(1/3); near([p; ci], [2 4; 4 - s, 4; 2, 2 + "
          "s], "
          "1e-12)",
          "[p, ci] = mle([1; 2; 4], 'Distribution', 'Weibull', 'Frequency', [1; 2; 1]); near([p; ci], [2.5539195624 "
          "2.2266622179; 1.6020510320 1.0480226858; 4.0713466681 4.7308371280], 1e-8)",
          "near(mle(x, 'Distribution', 'exponential', 'Censoring', q), sum(x) / sum(1 - q), 1e-6)",
          "p = mle(x, 'Distribution', 'logistic'); f = @(p) -sum(log(exp(-(x - p(1)) / p(2)) ./ (p(2) * (1 + exp(-(x - "
          "p(1)) "
          "/ p(2))).^2))); best(f, p)",
          "p = mle(x, 'TruncationBounds', [0 5]); f = @(p) -sum(log(normpdf(x, p(1), p(2)))) + 15 * log(normcdf(5, "
          "p(1), "
          "p(2)) - normcdf(0, p(1), p(2))); best(f, p)",
          "d = [x' x']; d(3, :) = [2 2.6]; d(6, :) = [3 Inf]; e = [1 2 4 5 7:15]; p = mle(d, 'Distribution', "
          "'weibull'); f = "
          "@(p) -sum(log(wblpdf(x(e), p(1), p(2)))) - log(wblcdf(2.6, p(1), p(2)) - wblcdf(2, p(1), p(2))) - log(1 - "
          "wblcdf(3, p(1), p(2))); best(f, p)",
          "p = mle(x, 'Distribution', 'rician'); p(1) == 0 && near(p(2), sqrt(mean(x.^2) / 2), 1e-6)",
          "near(mle(x, 'pdf', @(x, l) l * exp(-l * x), 'Start', 1), 1 / mean(x), 1e-6)",
          "p = mle(x, 'pdf', @(x, l) l * exp(-l * x), 'Start', 0.3, 'LowerBound', 0.1, 'UpperBound', 0.4); p > 0.39 && "
          "p <= "
          "0.4",
          "[p, ci] = mle(single(x)); isa(p, 'single') && isa(ci, 'single')",
      });
  EXPECT_EQ(c("mle([0 2], 'Distribution', 'Bernoulli')"), "error Eigenkleid:mle:InvalidArgument");
  EXPECT_EQ(c("mle(x, 'Distribution', 'poisson', 'Censoring', q)"), "error Eigenkleid:mle:InvalidArgument");
  EXPECT_EQ(c("mle([5 5 5], 'Distribution', 'gamma')"), "error Eigenkleid:mle:Numerical");
  EXPECT_EQ(c("mle(x, 'Distribution', 'stable')"), "error Eigenkleid:mle:UnsupportedForm");
}

// From cases of the Octave suite; RunMat gives the same for speye, magic, char arrays with integers and mean.
TEST(Interp, ExactCorrelationsAndDefaultSizes) {
  Classes c;
  expectTrue(c, {
                    "x = [1 2; 3 4; 5 6]; y = [1; 2; 3]; isequal(corr(x, y), [1; 1]) && isequal(corr(y, -x), [-1 -1])",
                    "x = [1 2; 3 4; 5 7] * 1e200; all(all(abs(corr(x) - corr(x / 1e200)) < 1e-15)) && corr(x(:, 1) / "
                    "1e250, x(:, 1)) == 1",
                    "z = [1+2i 2; 3 1i; 2-1i 5]; r = corr(z); abs(r(1, 1) - 1) < 1e-15 && r(1, 2) == conj(r(2, 1))",
                    "isequal(speye(), sparse(1)) && magic(1.5) == 1 && isequal(magic(3.9), magic(3))",
                    "a = toeplitz([-2 1 0 0]); abs(normest(a) - norm(a)) < 1e-6",
                    "x = [int8(66) 'a']; y = ['a' uint16(66) 67]; ischar(x) && strcmp(x, 'Ba') && strcmp(y, 'aBC')",
                    "m = mean(logical([1 0 1]), 'native'); isa(m, 'double') && m == 2 / 3",
                    "isequal(ordeig([1 2; 0 3i]), [1; 3i])",
                });
  EXPECT_EQ(c("ordeig([1 0; 1i 1])").substr(0, 5), "error");
}

// Packages use the function empty of built-in classes. The other results are those of tests of RunMat.
TEST(Interp, EmptyOfClassesPulsesAndDigits) {
  Classes c;
  for (const char* n : {"double", "single", "logical", "int8", "uint64", "char", "cell", "struct", "string", "datetime",
                        "duration", "categorical"}) {
    const std::string s = n;
    EXPECT_EQ(c("x = " + s + ".empty(0, 3); y = " + s + ".empty; isa(x, '" + s +
                "') && isequal(size(x), [0 3]) && isequal(size(y), [0 0])"),
              "logical 1x1 1")
        << n;
  }
  expectTrue(
      c,
      {
          "a = int8.zeros(2, 3); b = logical.zeros(2); isa(a, 'int8') && isequal(size(a), [2 3]) && islogical(b)",
          "istable(table.empty)",
          "isequal(pulstran(-1:0.5:1, [-0.5 0.5], 'rectpuls', 0.25), [0 1 0 1 0])",
          "isequal(pulstran(0:3, [0 1; 2 5], @(t) double(t == 0)), [1 0 5 0])",
          "isequal(rectpuls([-0.5 0 0.5]), [1 1 0]) && isequal(tripuls([-0.5 -0.25 0 0.25 0.5]), [0 0.5 1 0.5 0])",
          "bi2de([1 0 1 0]) == 5 && bi2de([1 0 1 0], 'left-msb') == 10 && bi2de([2 1 0], 3, 'left-msb') == 21",
          "isequal(de2bi([0; 1; 2; 5]), [0 0 0; 1 0 0; 0 1 0; 1 0 1]) && isequal(de2bi(21, 4, 3, 'left-msb'), [0 2 "
          "1 0]) && isequal(de2bi([5; 21], [], 3, 'left-msb'), [0 1 2; 2 1 0])",
          "isequal(im2uint8(uint16([127 128 383 384])), uint8([0 1 1 2])) && isequal(im2uint16(uint8([0 128 255])), "
          "uint16([0 32896 65535])) && isequal(im2uint8([0 0.5 1.2]), uint8([0 128 255]))",
          "isequal(im2uint8([1 256], 'indexed'), uint8([0 255])) && isequal(im2uint8(logical([0 1])), uint8([0 255]))",
          "r = struct('b', {1; 2}, 'a', {uint8(3); 4}); isequal(struct2array(r), uint8([1 3 2 4])) && "
          "isequal(struct2array(struct()), [])",
      });
  EXPECT_EQ(c("double.empty(1, 2)"), "error Eigenkleid:class:emptyMustBeZero");
  EXPECT_EQ(c("mustBeSparse(sparse(1)); mustBeSparse(zeros(0, 3)); mustBeSparse(1)"),
            "error Eigenkleid:validators:mustBeSparse");
  EXPECT_EQ(c("realsqrt(uint16(4))"), "error Eigenkleid:realsqrt:InvalidInput");
  EXPECT_EQ(c("realsqrt(-4)"), "error Eigenkleid:realsqrt:ComplexResult");
  EXPECT_EQ(c("de2bi(8, 3)").substr(0, 5), "error");
}

TEST(Interp, DiscretizeWithManyBins) {
  Classes c;
  expectTrue(c, {
                    "isequaln(discretize([0 0.5 1 1.5 2 -1 3 NaN], [0 1 2]), [1 1 2 2 2 NaN NaN NaN])",
                    "isequaln(discretize([1 2 2.5 3], [1 2 2 3 3]), [1 3 3 4])",
                    "rng(2); e = sort(randn(1, 200)); x = [randn(40, 50); repmat(e(1:4:200), 5, 1)]; b = NaN(size(x)); "
                    "for k = 1:199, "
                    "b(x >= e(k) & x < e(k+1)) = k; end; b(x == e(end)) = 199; isequaln(discretize(x, e), b)",
                    "m = uint64(9007199254740992); isequal(discretize(m + uint64([1 2]), m + uint64([1 2 3])), [1 2])",
                    "isequal(discretize(datetime(2024, 1, [1 3]), datetime(2024, 1, [1 2 4])), [1 2])",
                });
  EXPECT_EQ(c("discretize(1, [2 1])"), "error Eigenkleid:discretize:badEdges");
  EXPECT_EQ(c("discretize(1, [])"), "error Eigenkleid:discretize:badEdges");
}

// The results of RunMat.
TEST(Interp, FormsOfDiscretize) {
  Classes c;
  expectTrue(c, {
                    "[x, e] = discretize([1 2 3 4 5], 2); isequal(x, [1 1 2 2 2]) && isequal(e, [1 3 5])",
                    "[x, e] = discretize([0.13 0.27 0.9], 4); isequal(x, [1 1 4]) && isequal(e, [0.13 "
                    "0.32250000000000001 0.51500000000000001 0.70750000000000002 0.9])",
                    "[x, e] = discretize([5 5 5], 2); isequal(x, [2 2 2]) && isequal(e, [4.5 5 5.5])",
                    "[x, e] = discretize([1 NaN Inf 4], 3); isequaln(x, [1 NaN NaN 3]) && isequal(e, 1:4)",
                    "isequal(discretize([1 2; 3 4], 1), ones(2))",
                    "isequaln(discretize([0 1 2 3 4], [1 2 3], 'IncludedEdge', 'right'), [NaN 1 1 2 NaN])",
                    "isequaln(discretize([0 1 2 3 4], [1 2 3], 'includededge', \"LEFT\"), [NaN 1 2 2 NaN])",
                    "isequaln(discretize([0 1 2 3], [1 2 3], [10 20]), [NaN 10 20 20])",
                    "isequaln(discretize([0 1 2 3], [1 2 3], [10 20], 'IncludedEdge', 'right'), [NaN 10 10 20])",
                    "x = discretize([1 2 3], [1 2 3], int8([10 20])); isa(x, 'int8') && isequal(x, [10 20 20])",
                    "x = discretize([0 1 2 3], [1 2 3], {'a', 'b'}); isstring(x) && isequal(x, "
                    "[\"\" \"a\" \"b\" \"b\"])",
                    "isequal(discretize([1 2 3], 1, 'all'), [\"all\" \"all\" \"all\"])",
                    "isequal(discretize(datetime(2024, 1, [1 2 4]), datetime(2024, 1, [1 2 4]), 'IncludedEdge', "
                    "'right'), [1 1 2])",
                    "rng(3); e = sort(randn(1, 50)); x = [randn(1, 500), e]; b = NaN(size(x)); for k = 1:49, b(x > "
                    "e(k) & x <= e(k+1)) = k; end; b(x == e(1)) = 1; isequaln(discretize(x, e, 'IncludedEdge', "
                    "'right'), b)",
                });
  for (const char* bad :
       {"discretize([1 2 3], 0)", "discretize([1 2 3], 2.5)", "discretize([], 3)",
        "discretize([1 2 3], [1 2 3], [10 20 30])", "discretize([1 2 3], [1 2 3], {[1 2], 'b'})",
        "discretize([1 2 3], [1 2 3], 'IncludedEdge', 'middle')", "discretize([1 2 3], [1 2 3], 'IncludedEdge')"})
    EXPECT_EQ(c(bad), "error Eigenkleid:discretize:badInput") << bad;
}

// The values of idct([1 2 3 4]) come from SciPy (idct with norm='ortho').
TEST(InterpNumeric, InverseCosineTransform) {
  EXPECT_EQ(run("x = idct([1 2 3 4]); max(abs(x - [4.38895517 -3.07192983 1.07192983 -0.38895517])) < 1e-7 && "
                "isreal(x)"),
            "logical 1x1 1");
  EXPECT_EQ(run("x = reshape(1:24, 3, 4, 2); ok = true; for d = 1:3, ok = ok && max(abs(idct(dct(x, [], d), [], d) - "
                "x), [], 'all') < 1e-13; end; ok"),
            "logical 1x1 1");
  EXPECT_EQ(run("x = [1+2i; 3; -1i]; max(abs(idct(dct(x)) - x)) < 1e-14"), "logical 1x1 1");
  EXPECT_EQ(run("y = [3; 1; 2]; isequal(idct(y, 2), idct(y(1:2))) && isequal(idct(y, 5), idct([y; 0; 0]))"),
            "logical 1x1 1");
  EXPECT_EQ(run("isempty(idct([])) && isempty(dct([])) && idct(5) == 5 && isa(idct(single([1 2])), 'single')"),
            "logical 1x1 1");
}

// CORA multiplies pages of one number, and arrays without pages.
TEST(InterpNumeric, PagesOfOneNumberAndNoPages) {
  EXPECT_EQ(run("isequal(pagemtimes(2, ones(3, 5)), 2 * ones(3, 5)) && isequal(pagemtimes(cat(3, 2, 3), ones(2, 1)), "
                "cat(3, [2; 2], [3; 3])) && isequal(pagemtimes(ones(3, 5, 2), 4), 4 * ones(3, 5, 2))"),
            "logical 1x1 1");
  EXPECT_EQ(run("isequal(size(pagemtimes(ones(2, 3), ones(3, 4, 0))), [2 4 0])"), "logical 1x1 1");
}

// RunMat ends each of these ranges at the limit; GNU Octave 11.3 stops short of it by the last digit in 366 of the
// 2392.
TEST(InterpNumeric, RangesEndAtTheirLimit) {
  EXPECT_EQ(
      run("c = 0; for d = [0.1 0.01 0.05 0.3 0.7 0.001 1/3 0.15], for n = 2:300, b = n * d - d; t = 0:d:b; c = c + "
          "(t(end) ~= b || numel(t) ~= n || any(t(1:end-1) ~= (0:n-2) * d)); end; end; c"),
      "double 1x1 0");
  EXPECT_EQ(
      run("b = 10 * 0.01 - 0.01; t = 0:0.01:b; k = 0; for x = 0:0.01:b, k = x; end; r = 0; for x = t, r = x; end; "
          "u = -(0:0.01:b); [t(end) k r -u(end) max(t) -min(0:-0.01:-b)] == b"),
      "logical 1x6 1 1 1 1 1 1");
  EXPECT_EQ(run("b = 10 * 0.01 - 0.01; s = single(0:0.01:b); s(end) == single(b)"), "logical 1x1 1");
  // A limit that is not a multiple of the step is not reached.
  EXPECT_EQ(run("t = 0:0.1:0.35; [numel(t) t(end) == 0.1 * 3]"), "double 1x2 4 1");
  EXPECT_EQ(run("t = 1:0.1:(1.5 - 1e-9); [numel(t) t(end) < 1.41]"), "double 1x2 5 1");
}
