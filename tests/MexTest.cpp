// MEX files: compiled, loaded, called and replaced while the interpreter runs.
// SPDX-License-Identifier: MPL-2.0
#include <gtest/gtest.h>

#include "EigenKleid.h"
#include <filesystem>
#include <fstream>

#ifdef EIGENKLEID_WITH_MEX
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

class Mex : public ::testing::Test {
 protected:
  void SetUp() override {
    dir = fs::temp_directory_path() / ("eigenkleid-mextest-" + std::to_string(::getpid()) + "-" +
                                       ::testing::UnitTest::GetInstance()->current_test_info()->name());
    fs::remove_all(dir);
    fs::create_directories(dir);
    in.setOutput([this](const std::string& s, bool) { printed += s; });
    in.addPath(dir.string());
  }
  void TearDown() override {
    in.eval("clear mex");
    fs::remove_all(dir);
  }
  void write(const std::string& file, const std::string& text) {
    fs::create_directories((dir / file).parent_path());
    std::ofstream(dir / file) << text;
  }
  // Compiles the body of a mexFunction.
  void make(const std::string& name, const std::string& body, const std::string& options = "",
            const std::string& ext = ".c") {
    write(name + ext, "#include \"mex.h\"\n#include <string.h>\n" + body);
    in.eval("mex(" + options + "'-outdir', '" + dir.string() + "', '" + (dir / (name + ext)).string() + "')");
  }
  static std::string function(const std::string& body) {
    return "void mexFunction(int nlhs, mxArray *plhs[], int nrhs, const mxArray *prhs[]) {\n" + body + "}\n";
  }
  bool isTrue(const std::string& code) {
    EigenKleid::Array a = in.eval(code);
    return a.numel() == 1 && a.scalarDouble() == 1;
  }
  std::string errorId(const std::string& code) {
    try {
      in.eval(code);
    } catch (const EigenKleid::Error& e) {
      message = e.message();
      return e.identifier();
    }
    return "no error";
  }
  EigenKleid::Interpreter<> in;
  fs::path dir;
  std::string printed, message;
};

TEST_F(Mex, OutputsThatWereNotAskedFor) {
  make("three", function("int k; for (k = 0; k < 3; ++k) plhs[k] = mxCreateDoubleScalar(k + 1);\n"));
  EXPECT_TRUE(isTrue("[a, b] = three(); isequal([a, b, three()], [1 2 1])"));
  EXPECT_TRUE(isTrue("c = cell(1, 3); [c{:}] = three(); isequal(c, {1, 2, 3})"));
}

TEST_F(Mex, NumericArrays) {
  make("twice", function("size_t k, n = mxGetNumberOfElements(prhs[0]);\n"
                         "plhs[0] = mxCreateNumericArray(mxGetNumberOfDimensions(prhs[0]), mxGetDimensions(prhs[0]),\n"
                         "                               mxDOUBLE_CLASS, mxREAL);\n"
                         "for (k = 0; k < n; ++k) mxGetPr(plhs[0])[k] = 2 * mxGetPr(prhs[0])[k];\n"));
  EXPECT_TRUE(isTrue("x = rand(2, 3, 4); isequal(twice(x), 2 * x)"));
  EXPECT_TRUE(isTrue("isequal(size(twice(zeros(0, 3))), [0 3])"));
  EXPECT_TRUE(isTrue("isequal(cellfun(@twice, {1, 2}), [2 4])"));
  EXPECT_TRUE(isTrue("exist('twice') == 3 && endsWith(which('twice'), ['twice.' mexext])"));
  make("same", function("plhs[0] = mxDuplicateArray(prhs[0]);\n"));
  EXPECT_TRUE(
      isTrue("c = {int8(-3), uint16([1 2]), single(1.5), 'h\u00e9llo', true, 1+2i, single(3i), sparse([0 1; 2 0]), "
             "sparse(1i), sparse(true), {1, 'a'}, struct('a', {1, 2}), int64(9007199254740993), [], '', {}}; "
             "all(cellfun(@(x) isequal(same(x), x) && strcmp(class(same(x)), class(x)) && "
             "issparse(same(x)) == issparse(x), c))"));
  EXPECT_TRUE(isTrue("f = same(@(t) t + 1); s = same(\"text\"); f(1) == 2 && isstring(s) && s == \"text\""));
}

TEST_F(Mex, BothComplexLayouts) {
  const std::string swap =
      "size_t k, n = mxGetNumberOfElements(prhs[0]);\n"
      "plhs[0] = mxCreateDoubleMatrix(mxGetM(prhs[0]), mxGetN(prhs[0]), mxCOMPLEX);\n";
  make("swap1", function(swap + "for (k = 0; k < n; ++k) {\n"
                                "  mxGetPr(plhs[0])[k] = mxGetPi(prhs[0])[k];\n"
                                "  mxGetPi(plhs[0])[k] = mxGetPr(prhs[0])[k];\n}\n"));
  make("swap2",
       function(swap + "for (k = 0; k < n; ++k) {\n"
                       "  mxGetComplexDoubles(plhs[0])[k].real = mxGetComplexDoubles(prhs[0])[k].imag;\n"
                       "  mxGetComplexDoubles(plhs[0])[k].imag = ((mxComplexDouble*)mxGetData(prhs[0]))[k].real;\n}\n"),
       "'-R2018a', ");
  EXPECT_TRUE(isTrue("z = [1+2i 3-4i]; isequal(swap1(z), [2+1i -4+3i]) && isequal(swap2(z), swap1(z))"));
  EXPECT_TRUE(isTrue("isequal(z, [1+2i 3-4i])"));
}

// The counts of BLAS in MEX files have 64 bits, those of the library of the system usually 32.
TEST_F(Mex, BlasWithLargeCounts) {
  const std::string body =
      "ptrdiff_t m = mxGetM(prhs[0]), k = mxGetN(prhs[0]), n = mxGetN(prhs[1]), one = 1, all = m * k;\n"
      "double p = 2, z = 0;\n"
      "plhs[0] = mxCreateDoubleMatrix(m, n, mxREAL);\n"
      "dgemm(\"N\", \"N\", &m, &n, &k, &p, mxGetPr(prhs[0]), &m, mxGetPr(prhs[1]), &k, &z, mxGetPr(plhs[0]), &m);\n"
      "plhs[1] = mxCreateDoubleMatrix(1, 4, mxREAL);\n"
      "double* r = mxGetPr(plhs[1]);\nconst double* a = mxGetPr(prhs[0]);\n"
      "r[0] = ddot(&all, a, &one, a, &one); r[1] = dnrm2(&all, a, &one); r[2] = (double)idamax(&all, a, &one);\n"
      "float x[] = {3, -4}; ptrdiff_t two = 2, back = -1; r[3] = sdot(&two, x, &one, x, &back) + snrm2(&two, x, &one) "
      "+ "
      "sasum(&two, x, &one);\n"
      "if (nrhs > 2) { all = ((ptrdiff_t)1 << 32) + 1; r[0] = ddot(&all, a, &one, a, &one); }\n";
  for (const std::string ext : {".c", ".cpp"}) {
    const std::string name = "blas_" + ext.substr(1);
    write(name + ext, "#include \"blas.h\"\n" + function(body));
    try {
      in.eval("mex('-outdir', '" + dir.string() + "', '" + (dir / (name + ext)).string() + "', '-lmwblas')");
    } catch (const EigenKleid::Error& e) {
      GTEST_SKIP() << "no BLAS library here: " << e.message();
    }
    EXPECT_TRUE(
        isTrue("a = [1 -7 3; 4 5 6]; b = [1 2; 3 4; 5 6]; [c, r] = " + name +
               "(a, b); isequal(c, 2 * a * b) && isequal(r([1 3 4]), [136 3 -24 + 5 + 7]) && abs(r(2) - sqrt(136)) "
               "< 1e-14"));
    EXPECT_EQ(errorId("[c, r] = " + name + "(a, b, 1);"), "EigenKleid:mex:blasSize");
  }
}

// Functions in the style of old C, which newer standards do not have any more.
TEST_F(Mex, OldStyleC) {
  make("oldc", "static double twice(x) double x; { return 2 * x; }\nstatic int three();\n" +
                   function("plhs[0] = mxCreateDoubleScalar(twice(mxGetScalar(prhs[0])) + three(1));\n") +
                   "static int three(n) int n; { return n + 2; }\n");
  EXPECT_TRUE(isTrue("oldc(4) == 11"));
}

// A MEX function can return a sparse matrix with zeros in its places, for another one that fills them, as SeDuMi does.
// The places stay while the value is passed on unchanged. Only find gives them, as in GNU Octave 11.3; SeDuMi needs
// that. For all other functions the matrix has no such zeros.
TEST_F(Mex, StoredZerosOfSparseResults) {
  // places(x) has the places (2, 1) and (3, 3) with the values 0 and x; stored(s) counts the places of s.
  make("places",
       function("double v = nrhs ? mxGetScalar(prhs[0]) : 0;\n"
                "mxArray *a = nrhs > 1 ? mxCreateSparse(3, 3, 2, mxCOMPLEX) : mxCreateSparse(3, 3, 2, mxREAL);\n"
                "mwIndex *jc = mxGetJc(a), *ir = mxGetIr(a);\n"
                "jc[0] = 0; jc[1] = 1; jc[2] = 1; jc[3] = 2; ir[0] = 1; ir[1] = 2;\n"
                "mxGetPr(a)[0] = 0; mxGetPr(a)[1] = v;\nplhs[0] = a;\n"));
  make("stored", function("plhs[0] = mxCreateDoubleScalar((double)mxGetJc(prhs[0])[mxGetN(prhs[0])]);\n"));
  make("fill", function("plhs[0] = mxDuplicateArray(prhs[0]);\n"
                        "for (mwIndex k = 0; k < mxGetJc(plhs[0])[3]; ++k) mxGetPr(plhs[0])[k] = 7 + (double)k;\n"));
  in.eval("function r = pass(x), r = x; end");
  for (const char* code : {
           "s = places(); stored(s) == 2 && isequal(find(s), [2; 9]) && issparse(s)",
           "t = s; v.a = s; c = {s}; stored(t) == 2 && stored(v.a) == 2 && stored(c{1}) == 2 && stored(pass(s)) == 2",
           "f = fill(s); isequal(full(f), [0 0 0; 7 0 0; 0 0 8]) && nnz(f) == 2",
           "s = places(4); [i, j, v] = find(s); isequal([i j v], [2 1 0; 3 3 4]) && isequal(find(s, 1), 2)",
           // A changed element leaves the places behind, but not in another variable with the same value.
           "s(1, 1) = 5; stored(s) == 2 && numel(find(s)) == 2",
           "s = places(4); s(3, 3) = 6; g = full(fill(s)); stored(s) == 1 && isequal(find(s), 9) && g(2, 1) == 0",
           "s = places(4); s(2, 1) = 3; stored(s) == 2 && s(2, 1) == 3 && nnz(s) == 2",
           "s = places(4); t = s; t(3, 3) = 0; stored(t) == 0 && isempty(find(t)) && stored(s) == 2 && s(3, 3) == 4",
           "s = places(4, 1); stored(s) == 2 && isequal(find(s), [2; 9]) && nnz(s) == 1 && s(3, 3) == 4",
           "stored(speye(3)) == 3 && stored(sparse(3, 3)) == 0 && isequal(find(speye(3)), [1; 5; 9])",
       })
    EXPECT_TRUE(isTrue(code)) << code;
  // New values have no such places.
  in.eval("s = places(4); c = sparse(full(s));");
  for (const char* code : {"sparse(x)",
                           "2 * x",
                           "x + x",
                           "x - x",
                           "-x",
                           "x'",
                           "x.'",
                           "x .* x",
                           "x * x",
                           "x * speye(3)",
                           "x + 0 * x",
                           "[x x]",
                           "[x; x]",
                           "x(:, 3)",
                           "x(3, 3)",
                           "x(:)",
                           "x([1 3], :)",
                           "abs(x)",
                           "x > 0",
                           "x ~= 0",
                           "~x",
                           "logical(x)",
                           "tril(x)",
                           "triu(x)",
                           "diag(x)",
                           "reshape(x, 1, 9)",
                           "spones(x)",
                           "kron(x, x)",
                           "sum(x)",
                           "sum(x, 2)",
                           "max(x)",
                           "x .^ 2",
                           "round(x)",
                           "repmat(x, 1, 2)",
                           "blkdiag(x, x)",
                           "circshift(x, 1)",
                           "sparse(full(x))",
                           "spfun(@(v) v + 1, x)",
                           "cumsum(x)",
                           "sort(x)",
                           "horzcat(x, x)",
                           "conj(x * 1i)",
                           "imag(x * 1i)",
                           "flipud(x)"})
    EXPECT_TRUE(isTrue("f = @(x) " + std::string(code) +
                       "; r = f(s); isequal(find(r), find(f(c))) && (~issparse(r) || stored(r) == nnz(r))"))
        << code;
  // Each function gives the same as for the matrix without them: the value, its class and its display, or the error.
  in.eval(
      "function r = same(f, s, c), a = result(f, s); b = result(f, c); r = isequaln(a, b) && strcmp(class(a), "
      "class(b)) && "
      "issparse(a) == issparse(b) && strcmp(evalc('disp(a)'), evalc('disp(b)')); end\n"
      "function r = result(f, x), try, r = f(x); catch e, r = {e.identifier, e.message}; end, end");
  for (const char* code : {"x",
                           "nnz(x)",
                           "nzmax(x)",
                           "nonzeros(x)",
                           "spones(x)",
                           "full(x)",
                           "any(x)",
                           "all(x)",
                           "any(x(:))",
                           "isequal(x, c)",
                           "isequal(c, x)",
                           "isequal(full(x), x)",
                           "numel(x)",
                           "size(x)",
                           "isempty(x)",
                           "isdiag(x)",
                           "istril(x)",
                           "istriu(x)",
                           "isbanded(x, 0, 0)",
                           "bandwidth(x)",
                           "issymmetric(x)",
                           "ishermitian(x)",
                           "norm(x, 1)",
                           "norm(x, 'fro')",
                           "normest(x)",
                           "sprank(x)",
                           "chol(x)",
                           "chol(x + speye(3))",
                           "lu(x + speye(3))",
                           "qr(x)",
                           "inv(x + speye(3))",
                           "det(x)",
                           "rank(full(x))",
                           "(x + speye(3)) \\ [1; 2; 3]",
                           "x * [1; 2; 3]",
                           "[1 2 3] * x",
                           "x * ones(3)",
                           "eigs(x, 1)",
                           "expm(x)",
                           "amd(x)",
                           "colamd(x)",
                           "symrcm(x)",
                           "colperm(x)",
                           "etree(x + speye(3))",
                           "dmperm(x)",
                           "spfun(@exp, x)",
                           "min(x)",
                           "max(x, 1)",
                           "prod(x)",
                           "mean(x)",
                           "var(x)",
                           "sort(x, 'descend')",
                           "unique(x)",
                           "ismember(4, x)",
                           "x == c",
                           "x(2, 1)",
                           "x(2, :)",
                           "x(:, 1)",
                           "x(x == 0)",
                           "x(logical(x))",
                           "isreal(x)",
                           "isnan(x)",
                           "cumsum(x, 2)",
                           "dot(x, x)",
                           "diag(x)",
                           "spdiags(x)",
                           "trace(x)",
                           "tril(x, -1)",
                           "accumarray([1; 2; 3], x(:, 3))",
                           "num2str(full(x))",
                           "mat2str(x)",
                           "double(x)",
                           "real(x)",
                           "gather(x)",
                           "x(:, :)",
                           "squeeze(x)",
                           "cellfun(@nnz, {x, x})",
                           "arrayfun(@(k) nnz(x), 1:2)",
                           "getfield(struct('a', x), 'a')",
                           "length(serializeToBytes(x))",
                           "digestMD5(serializeToBytes(x))"})
    EXPECT_TRUE(isTrue("same(@(x) " + std::string(code) + ", s, c)")) << code;
  // save writes the matrix without them.
  EXPECT_TRUE(
      isTrue("q.s = s; n = [tempname, '.mat']; save('-v7', n, '-struct', 'q'); r = load(n); delete(n); "
             "stored(r.s) == 1 && isequal(r.s, c)"));
}

TEST_F(Mex, CellsStructuresAndSparse) {
  make("info", function("const char* names[] = {\"count\", \"first\"};\n"
                        "plhs[0] = mxCreateStructMatrix(1, 1, 2, names);\n"
                        "mxSetField(plhs[0], 0, \"count\", mxCreateDoubleScalar(mxGetNumberOfElements(prhs[0])));\n"
                        "mxSetField(plhs[0], 0, \"first\", mxDuplicateArray(mxGetCell(prhs[0], 0)));\n"
                        "mxSetField(plhs[0], 0, \"count\", mxCreateDoubleScalar(7));\n"
                        "mxAddField(plhs[0], \"all\");\n"
                        "mxSetField(plhs[0], 0, \"all\", (mxArray*)prhs[0]);\n"));
  EXPECT_TRUE(isTrue("s = info({'abc', 2}); isequal(s, struct('count', 7, 'first', 'abc', 'all', {{'abc', 2}}))"));
  make("speye2", function("mwIndex k, n = (mwIndex)mxGetScalar(prhs[0]);\n"
                          "plhs[0] = mxCreateSparse(n, n, n, mxREAL);\n"
                          "for (k = 0; k < n; ++k) {\n"
                          "  mxGetPr(plhs[0])[k] = 1; mxGetIr(plhs[0])[k] = k; mxGetJc(plhs[0])[k + 1] = k + 1;\n}\n"));
  EXPECT_TRUE(isTrue("issparse(speye2(3)) && isequal(speye2(3), speye(3))"));
}

TEST_F(Mex, OwnMemory) {
  make("give", function("double* p = (double*)mxMalloc(3 * sizeof(double));\n"
                        "char* s = mxArrayToString(prhs[0]);\n"
                        "p = (double*)mxRealloc(p, 4 * sizeof(double));\n"
                        "p[0] = strlen(s); p[1] = 2; p[2] = 3; p[3] = 4;\n"
                        "mxCalloc(100, 8);\n"
                        "plhs[0] = mxCreateDoubleMatrix(0, 0, mxREAL);\n"
                        "mxFree(mxGetPr(plhs[0]));\n"
                        "mxSetPr(plhs[0], p); mxSetM(plhs[0], 2); mxSetN(plhs[0], 2);\n"));
  EXPECT_TRUE(isTrue("isequal(give('hello'), [5 3; 2 4])"));
}

TEST_F(Mex, ErrorsAndWarnings) {
  make("bad", function("if (nrhs == 0) mexErrMsgTxt(\"no input\");\n"
                       "if (nrhs == 1) mexErrMsgIdAndTxt(\"my:id\", \"value %d of %s\", 3, \"x\");\n"
                       "mexWarnMsgIdAndTxt(\"my:warning\", \"careful %d\", 5);\n"
                       "mexPrintf(\"printed %d\\n\", 9);\n"));
  EXPECT_EQ(errorId("bad()"), "");
  EXPECT_EQ(message, "no input");
  EXPECT_EQ(errorId("bad(1)"), "my:id");
  EXPECT_EQ(message, "value 3 of x");
  EXPECT_EQ(errorId("y = bad(1, 2);"), "EigenKleid:mex:outputNotAssigned");
  EXPECT_NE(printed.find("careful 5"), std::string::npos);
  EXPECT_NE(printed.find("printed 9"), std::string::npos);
  EXPECT_EQ(errorId("mex('-outdir', '" + dir.string() + "', '" + (dir / "none.c").string() + "')"),
            "EigenKleid:mex:compileFailed");
  write("junk.mexel", "not a library");
  EXPECT_EQ(errorId("rehash; junk()"), "EigenKleid:mex:invalidFile");
}

TEST_F(Mex, CallsTheInterpreter) {
  make("apply", function("mxArray *in[2], *e;\n"
                         "in[0] = (mxArray*)prhs[0]; in[1] = (mxArray*)prhs[1];\n"
                         "e = mexCallMATLABWithTrap(1, plhs, 2, in, \"feval\");\n"
                         "if (e) plhs[0] = e;\n"
                         "mexPutVariable(\"caller\", \"left\", prhs[1]);\n"
                         "mexEvalString(\"right = left + 1;\");\n"));
  EXPECT_TRUE(isTrue("apply(@(x) x ^ 2, 3) == 9 && left == 3 && right == 4"));
  EXPECT_TRUE(isTrue("e = apply(@(x) error('a:b', 'c'), 1); strcmp(e.identifier, 'a:b') && strcmp(e.message, 'c')"));
  EXPECT_TRUE(isTrue("apply(@(x) apply(@(y) y + 1, x), 5) == 6"));
  make("direct", function("mxArray* in = mxCreateDoubleScalar(-1);\n"
                          "mexSetTrapFlag(nrhs);\n"
                          "plhs[0] = mxCreateDoubleScalar(mexCallMATLAB(1, plhs, 1, &in, \"no_such_function\"));\n"));
  EXPECT_TRUE(isTrue("direct(1) == 1"));
  EXPECT_EQ(errorId("direct()"), "EigenKleid:UndefinedFunction");
  EXPECT_TRUE(isTrue("direct(1) == 1"));
}

TEST_F(Mex, CompilesAgainWhileLoaded) {
  const auto counter = [&](int step) {
    make("counter",
         "static double n = 0;\nstatic void done(void) { mexPrintf(\"done\"); }\n" +
             function("mexAtExit(done); n += " + std::to_string(step) + "; plhs[0] = mxCreateDoubleScalar(n);\n"));
  };
  counter(1);
  EXPECT_TRUE(isTrue("counter(); counter() == 2"));
  counter(10);
  EXPECT_TRUE(isTrue("counter() == 10"));
  EXPECT_TRUE(isTrue("counter(); clear counter; counter() == 10"));
  EXPECT_TRUE(isTrue("[~, m] = inmem; any(strcmp(m, 'counter'))"));
  EXPECT_TRUE(isTrue("clear mex; [~, m] = inmem; ~any(strcmp(m, 'counter'))"));
}

// The old code must not stay loaded when the path names the folder in another way.
TEST_F(Mex, CompilesAgainThroughOtherPaths) {
  const fs::path before = fs::current_path(), link = dir / "link";
  fs::create_directories(dir / "real");
  fs::create_directory_symlink(dir / "real", link);
  const auto compile = [&](int value) {
    write("real/value.c",
          "#include \"mex.h\"\n" + function("plhs[0] = mxCreateDoubleScalar(" + std::to_string(value) + ");\n"));
    in.eval("mex value.c");
  };
  fs::current_path(dir / "real");
  int value = 0;
  for (const std::string& path : {std::string("."), link.string(), (dir / "real" / ".." / "real").string()}) {
    in.addPath(path);
    for (int k = 0; k < 2; ++k) {
      compile(++value);
      EXPECT_EQ(in.eval("value()").scalarDouble(), value) << path;
    }
    in.removePath(path);
  }
  in.setFolder(fs::current_path().string());
  compile(++value);
  EXPECT_EQ(in.eval("value()").scalarDouble(), value);
  write("real/later.m", "function y = later()\ny = 7;\n");
  EXPECT_EQ(in.eval("later()").scalarDouble(), 7);
  EXPECT_EQ(
      in.eval("parpool(2); f = parfeval(@() later() + value(), 1); r = fetchOutputs(f); delete(gcp); r").scalarDouble(),
      7 + value);
  fs::current_path(before);
}

TEST_F(Mex, LockedFilesStay) {
  make("hold", "static double n = 0;\n" + function("if (nrhs) mexUnlock(); else mexLock();\n"
                                                   "plhs[0] = mxCreateDoubleScalar(++n);\n"));
  EXPECT_TRUE(isTrue("hold(); clear hold; mislocked('hold') && hold() == 2"));
  EXPECT_EQ(errorId("mex('-outdir', '" + dir.string() + "', '" + (dir / "hold.c").string() + "')"),
            "EigenKleid:mex:inUse");
  EXPECT_TRUE(isTrue("hold(0); hold(0); ~mislocked('hold')"));
  EXPECT_TRUE(isTrue("clear hold; hold(0) == 1"));
}

TEST_F(Mex, PersistentArrays) {
  make("keep", "static mxArray* kept = NULL;\nstatic void done(void) { mxDestroyArray(kept); }\n" +
                   function("if (nrhs) {\n  kept = mxDuplicateArray(prhs[0]);\n  mexMakeArrayPersistent(kept);\n"
                            "  mexAtExit(done);\n} else {\n  plhs[0] = mxDuplicateArray(kept);\n}\n"));
  EXPECT_TRUE(isTrue("keep({1, 'two'}); isequal(keep(), {1, 'two'})"));
}

TEST_F(Mex, CxxObjectsAreDestroyed) {
  make("cxx",
       "#include <vector>\nstatic int alive = 0;\nstruct Count { Count() { ++alive; } ~Count() { --alive; } };\n" +
           function("if (nrhs) { Count c; std::vector<double> v(10); mexErrMsgIdAndTxt(\"cxx:id\", \"stop\"); }\n"
                    "plhs[0] = mxCreateDoubleScalar(alive);\n"),
       "", ".cpp");
  EXPECT_EQ(errorId("cxx(1)"), "cxx:id");
  EXPECT_TRUE(isTrue("cxx() == 0"));
}

TEST_F(Mex, FoundLikeFunctionFiles) {
  const std::string two = function("plhs[0] = mxCreateDoubleScalar(2);\n");
  write("both.m", "function y = both()\ny = 1;\nend\n");
  EXPECT_TRUE(isTrue("both() == 1"));
  make("both", two);
  EXPECT_TRUE(isTrue("both() == 2"));
  write("outer.m", "function y = outer()\ny = inner();\nend\n");
  fs::create_directories(dir / "private");
  write("private/inner.c", "#include \"mex.h\"\n" + two);
  in.eval("mex('" + (dir / "private/inner.c").string() + "', '-output', '" + (dir / "private/inner").string() + "')");
  EXPECT_TRUE(isTrue("outer() == 2"));
  EXPECT_EQ(errorId("inner()"), "EigenKleid:UndefinedFunction");
  fs::create_directories(dir / "+pack");
  write("+pack/f.c", "#include \"mex.h\"\n" + two);
  in.eval("mex('" + (dir / "+pack/f.c").string() + "', '-output', '" + (dir / "+pack/f").string() + "')");
  EXPECT_TRUE(isTrue("pack.f() == 2"));
}

TEST_F(Mex, WhichShowsTheFolderOfThePath) {
  fs::create_directories(dir / "real");
  fs::create_directory_symlink(dir / "real", dir / "link");
  write("real/both.m", "function y = both()\ny = 1;\nend\n");
  make("both", function("plhs[0] = mxCreateDoubleScalar(2);\n"), "'-output', '" + (dir / "real/both").string() + "', ");
  const std::string link = (dir / "link").string();
  in.addPath(link);
  EXPECT_TRUE(isTrue("both() == 2"));
  EXPECT_TRUE(isTrue("strcmp(which('both'), ['" + link + "/both.' mexext])"));
  EXPECT_TRUE(isTrue("strcmp(which('both.m'), '" + link + "/both.m')"));
}

// The build script of ZMat uses -output ../zipmat -outdir ../ in a subfolder, and expects the file in the parent
// folder.
TEST_F(Mex, OutputWithAFolder) {
  fs::create_directories(dir / "sub");
  write("sub/up.c", "#include \"mex.h\"\n" + function("plhs[0] = mxCreateDoubleScalar(3);\n"));
  const std::string sub = (dir / "sub").string();
  in.eval("old = cd('" + sub + "'); mex up.c -output ../moved -outdir ../; cd(old);");
  EXPECT_TRUE(isTrue("isfile(['" + dir.string() + "/moved.' mexext]) && moved() == 3"));
}

// A MEX file in the folder of a class is a method, and comes before the .m file with its name.
TEST_F(Mex, MethodsOfClasses) {
  fs::create_directories(dir / "@el_Shape");
  write(
      "@el_Shape/el_Shape.m",
      "classdef el_Shape\n  properties, side = 3; end\n  methods\n    function r = twice(o), r = 2 * o.area(1); end\n  "
      "end\nend\n");
  write("@el_Shape/area.m", "function r = area(o, k), r = -1; end\n");
  write("area.c", "#include \"mex.h\"\n" + function("plhs[0] = mxCreateDoubleScalar(nrhs == 2 && mxIsClass(prhs[0], "
                                                    "\"el_Shape\") ? 10 * nlhs + mxGetScalar(prhs[1]) : 0);\n"));
  in.eval("s = el_Shape; r1 = s.area(1); mex " + (dir / "area.c").string() + " -outdir " +
          (dir / "@el_Shape").string() +
          "; rehash; r2 = s.area(4); r3 = area(s, 5); r4 = s.twice(); r5 = ismethod(s, 'area');");
  EXPECT_TRUE(isTrue("r1 == -1 && r2 == 14 && r3 == 15 && r4 == 22 && r5"));
}

TEST_F(Mex, OptionsAndSeveralSources) {
  write("helper.c", "double helper(void) { return VALUE; }\n");
  write("main.c",
        "#include \"mex.h\"\ndouble helper(void);\n" + function("plhs[0] = mxCreateDoubleScalar(helper() + EXTRA);\n"));
  in.eval("mex -DVALUE=4 CFLAGS=\"$CFLAGS -DEXTRA=1\" -output " + (dir / "sum5").string() + " " +
          (dir / "main.c").string() + " " + (dir / "helper.c").string());
  EXPECT_TRUE(isTrue("sum5() == 5"));
  in.eval("mex -DVALUE=4 CFLAGS='$CFLAGS -DEXTRA=2' -output " + (dir / "sum6").string() + " " +
          (dir / "main.c").string() + " " + (dir / "helper.c").string());
  EXPECT_TRUE(isTrue("sum6() == 6"));
  in.eval("mex -DVALUE=4 'CFLAGS=-DEXTRA=3' -output " + (dir / "sum7").string() + " " + (dir / "main.c").string() +
          " " + (dir / "helper.c").string());
  EXPECT_TRUE(isTrue("sum7() == 7"));
  EXPECT_EQ(errorId("mex -nonsense x.c"), "EigenKleid:mex:unknownOption");
  EXPECT_EQ(errorId("mex"), "EigenKleid:mex:noFiles");
}

}  // namespace

#endif  // EIGENKLEID_WITH_MEX
