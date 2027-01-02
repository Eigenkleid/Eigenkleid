# Eigenkleid

Eigenkleid is an interpreter for a math language, written in C++17 on top of
[Eigen](https://eigen.tuxfamily.org). It is a header-only library that a C++ program can embed, and
a command-line program, `eigenkleid` / `ek`.

It has a lexer, a recursive descent parser that makes a syntax tree, and an evaluator over
dynamically typed arrays. Eigenkleid is in development, so ymmv.

```cpp
#include "Eigenkleid.h"

Eigenkleid::Interpreter<> in;
in.eval("A = [4 -2; 1 1]; b = [2; 3]; x = A \\ b");     // solves A*x = b and shows x
in.eval("s.name = 'test'; s.values = {1, 'two', [3 4]};");
in.eval("n = cellfun(@(c) numel(c), s.values)");
```

## The command-line program

```
eigenkleid                    interactive session
eigenkleid script.m           run a script
eigenkleid -e "x = 1:3"       evaluate code
eigenkleid -p file.m          check the syntax only
eigenkleid -P dir script.m    add a directory to the function search path, after the current folder
eigenkleid --error-prefix Name script.m    give errors and warnings names such as Name:UndefinedFunction
eigenkleid --version          show the version
```

## Test status

Eigenkleid development is heavily driven by tests. Here is the current status of tested packages:

| Suite | Pass | Total | |
|---|---:|---:|---:|
| GNU Octave tests | 16,077 | 16,132 | 99.7% |
| RunMat tests | 885 | 906 | 97.7% |
| Spinach | 288 | 288 | 100% |
| Pulseq | 435 | 435 | 100% |
| MATPOWER | 98 | 98 | 100% |
| CoSMoMVPA | 138 | 138 | 100% |
| JSONLab | 4,379 | 4,385 | 99.9% |
| EasySpin | 1,269 | 1,280 | 99.1% |
| Chebfun | 1,084 | 1,102 | 98.4% |
| LTFAT | 263 | 266 | 98.9% |
| YALMIP | 524 | 561 | 93.4% |
| CORA | 1,138 | 1,202 | 94.7% |
| Robotics Toolbox | 379 | 417 | 90.9% |

## Install from source

There are no finished programs to download. A build needs a C++17 compiler (Apple Clang, Clang or
GCC), CMake 3.18 or later, and the internet for its first step, which downloads the sources of Eigen
and of a few small libraries. macOS and Linux are tested; Windows is not.

```bash
git clone --branch v0.2.1 https://github.com/Eigenkleid/Eigenkleid.git
cmake -S Eigenkleid -B Eigenkleid/build -DCMAKE_BUILD_TYPE=Release -DEIGENKLEID_BUILD_TESTS=OFF -DEIGENKLEID_BUILD_BENCH=OFF
cmake --build Eigenkleid/build -j 4
cmake --install Eigenkleid/build --prefix ~/.local
```

The program is then `~/.local/bin/eigenkleid`, so `~/.local/bin` must be in your `PATH`. The build
takes a few minutes on a fast computer. The files are large for a compiler, so use a smaller number
after `-j` when the computer has little memory. The installation also has the library and its
headers for programs in C++; see [Use from CMake](#use-from-cmake).

* **MAT-files of version 7.3** need the HDF5 library at the build: `brew install hdf5`,
  `dnf install hdf5-devel` or `apt install libhdf5-dev`. Without it, the build gives a note, and
  `load` of such a file gives an error.
* **The short name `ek`**, and the program with windows, `ekg`, come with
  [Eigenkreide](https://github.com/Eigenkleid/Eigenkreide), which builds this program too. With
  Homebrew, on macOS and Linux:

  ```bash
  brew tap eigenkleid/eigenkreide https://github.com/Eigenkleid/Eigenkreide.git
  brew install eigenkleid/eigenkreide/eigenkreide
  ```

* **Other ways to build**, with the tests, a GPU, or no internet: see [Build](#build).

## Environment notes

On a terminal, `eigenkleid` has line editing, Tab completion, and a history of 1000 commands in
`~/.eigenkleid/history` (or the file in `EIGENKLEID_HISTORY`), which several programs can use at the
same time. The arrow keys reach the last 200 of them. Tab completes variables, functions (also those
on the search path), keywords, fields, properties and methods after a dot, and files in quoted text
and after commands such as `cd` and `load`. Input from a pipe is read line by line.  `eigenkleid
--help` lists all options.

`restoredefaultpath` gives the search path that the program itself has at its start: the folders of
`--path`, without those of the settings, the startup script and `addpath`. It changes only the
session. `savepath` keeps the present folders in the settings file, if the file exists, and
`savepath(file)` writes them as commands. `pathdef` returns the path that the next start
gives. `matlabroot` is `lib/eigenkleid` next to the folder `bin` of an installed program, or the
folder of the program itself when there is no such folder, as in a build tree or for a program that
was copied. It has a folder `toolbox` with a file for each function of the library. This folder
exists only in the interpreter, not on the disk:

* `exist`, `isfile`, `isfolder`, `dir`, `what`, `genpath`, `fileattrib` and `which` know the
  folder. `which` gives the path of a function in the math language, and `built-in (<path>)` for a
  function in C++. `which name -all` also gives what a file on the search path hides. The stack of
  an error and `functions` have the same paths.
* The files have no text: `fopen` gives -1, and `fileread`, `type`, `copyfile` and other functions
  that read raise `Eigenkleid:toolbox:builtIn`. Nothing in the folder can be written, made or
  deleted (`Eigenkleid:toolbox:readOnly`), and `cd` cannot go there. `addpath` and `rmpath` accept
  the folders and change nothing.
* Programs outside of the interpreter, for example those that `system` and `mex` start, see only the
  disk, and so no such folder. A real folder `toolbox` in `matlabroot` stays hidden from the
  functions of the language.

### First start

Without a settings file or a default workbench, a start on a terminal asks before it creates
them. `eigenkleid` creates this folder for programs with a window; it does not save variables
there.

If files of GNU Octave exist, the question offers to copy its history, to use the folders that its
`savepath` kept, and to run `~/.octaverc` at each start. The last one needs a file without syntax
that only Octave knows, such as comments with `#`.

### Settings

`eigenkleid` reads `~/.eigenkleid/config` (or the file in `EIGENKLEID_CONFIG`; an empty name is no file) at its start:

```
% a comment
history_size = 1000
prompt = >>
continuation_prompt = ..
format = long
path = ~/eigenkleid/tools
startup = ~/eigenkleid/startup.m
workers = 8
max_elements = 100000000
```

| Key | Function |
|---|---|
| `history_size` | number of commands in the history |
| `prompt`, `continuation_prompt` | text before a command, and before its next lines |
| `format` | `short` or `long` |
| `path` | a folder at the end of the search path; one line for each folder, or `none` |
| `startup` | a script that runs before all other code, or `none` |
| `workbench` | the folder of the default workbench, which programs with a window use |
| `workers` | workers of a parallel pool without a number |
| `release` | release that `version`, `ver`, `verLessThan`, `matlabRelease` and `isMATLABReleaseOlderThan` report, such as `R2026b` |
| `max_elements` | maximum number of elements of one array |
| `max_unpacked_bytes` | maximum size of the data from one gzip file or ZIP archive |

A key without a line has its usual value: for `path` and `startup` that is the folder and the script above, if they exist.
Options and environment variables go before the file. A value can have spaces; double quotes around it,
as in `prompt = "  >> "`, keep the outer ones. A wrong line gives a warning and has no effect. A `startup.m` in the
current folder does not run.

`eigenkleid --set format=long` changes a line, and `eigenkleid --set format=` removes it. Several folders for `path` have a
colon between them. Comments and unknown keys stay in the file. `eigenkleid --no-config` does not use the file.

Other programs with a prompt can use the same code from `Eigenkleid/LineEdit.h`: `complete(in, line, cursor)`,
`isIncomplete(code)`, `promptText()` and the class `History`; and from `Eigenkleid/Settings.h` the class `Settings`. The class
`FirstStart` in `Eigenkleid/FirstStart.h` finds what a first start needs, and creates it after the answer.

## Use from C++

Put the repository root on the include path and include `Eigenkleid.h`. All names are in the
namespace `Eigenkleid`.

### Data in and out

Every value is an `Eigenkleid::Array`. Numeric data is stored in column order, as in Eigen.

```cpp
using Eigenkleid::Array;
using Eigenkleid::ClassId;

Eigen::MatrixXd m = Eigen::MatrixXd::Random(3, 4);
in.setVar("m", Array::make(ClassId::Double, {m.rows(), m.cols()},
                           std::vector<double>(m.data(), m.data() + m.size())));

Array r = in.eval("m' * m;");
Eigen::Map<const Eigen::MatrixXd> result(r.data<double>().data(), r.rows(), r.cols());

double x = in.eval("sum(m(:));").elementAs<double>(0);
```

`setVar` copies the data into the interpreter. `var(name)` gives access to a variable, and `hasVar`,
`varNames` and `clearVar` manage the workspace.

### What a host program sets

A program that starts packages for the user, for example one with a window, sets these four things before the first
command:

```cpp
Eigenkleid::setRelease("R2026b");             // for all interpreters; this one is the usual release
in.setInstallFolder("/opt/my/share");       // install root; see below
in.addStartPath("/opt/my/functions");       // a folder of the program: restoredefaultpath keeps it
Eigenkleid::Settings::read().apply(in);       // the settings of the user (Eigenkleid/Settings.h), if the program uses them
```

* The folder for `setInstallFolder` belongs to the program. Its folder `toolbox` is virtual, so the
  program and its installer need not make one, and it need not exist. Without `setInstallFolder`,
  it follows from the place of the binary.
* No folder of the user may be below it, because packages take the files there for a part of the language.
* **Memory:** the interpreter makes many small blocks, mostly for small arrays and lists of arguments. A program that links
  the CMake target `Eigenkleid::small_blocks` keeps free ones for each thread, as the `eigenkleid` program does; two cases of
  Spinach execute 12% and 16% fewer instructions with it:

  ```cmake
  target_link_libraries(my_program PRIVATE Eigenkleid::eigenkleid Eigenkleid::small_blocks)
  ```

  The target replaces `operator new` and `operator delete` in all C++ code of the program. So a program that has a
  replacement of its own, or links an allocator library with one, must not link it. A build without CMake must compile
  [src/SmallBlocks.cpp](src/SmallBlocks.cpp) into the program itself: from a static library the linker can leave the file
  out without a message. `Eigenkleid::smallBlocksActive()` in `Eigenkleid/SmallBlocks.h` reports whether the lists work, and a
  call of it keeps the file in the program. They are off with sanitizers and on Windows.
* `setRelease` throws `std::invalid_argument` for a text that is not a release. The settings can also have a release;
  a value that must win is set after them.

### Functions, output and limits

```cpp
in.addFunction("twice", [](Eigenkleid::Interpreter<>& in, std::vector<Array>& args, int nargout) {
  return in.call("plus", {args.at(0), args.at(0)});
});
in.addPath("my/functions");           // directory with .m files
in.addStartPath("my/library");        // the same, and restoredefaultpath keeps it
in.setInstallFolder("/opt/my");       // for install root, instead of the folder of the program; see below
Eigenkleid::setRelease("R2025b");     // for version() and similar functions, in all interpreters
in.setOutput([](const std::string& text, bool isError) { std::cout << text; });
in.setMaxLoopIterations(1000000);     // 0 means no limit
in.requestInterrupt();                // from any thread: ends the program with the error Eigenkleid:interrupted
in.setRecursionLimit(1000);           // as set(0, 'RecursionLimit', 1000)
in.setCacheExpressions(true);         // keep the syntax tree of repeated code
```

An error throws `Eigenkleid::Error`, which derives from `std::runtime_error` and has `message()`,
`identifier()` (for example `Eigenkleid:badsubscript`) and `loc()`. `Eigenkleid::setMaxElements(n)`
changes the maximum number of elements of one array (2^29 by default), and
`Eigenkleid::setMaxUnpackedBytes(n)` the size of the data that one gzip file or ZIP archive can give (16 GiB by default).

Functions can run inside of each other up to a depth of 500 (`Config::maxRecursion`). `set(0, 'RecursionLimit', n)`
changes this for its interpreter; workers of a pool start with the usual value. A program also stops with the error
`Eigenkleid:recursionLimit` before the stack of its thread is full, whatever the limit. One level of a simple function
needs about 5 kB, so that a stack of 8 MB has room for about 1,600 levels. A thread of a host program that runs
programs with deep recursion needs a large enough stack; the workers have 64 MB, except on Windows.

`exit` and `quit` do not end the program. They run the `onCleanup` tasks and `delete` methods, clear
the workspace, and throw `Eigenkleid::ExitRequest` with the exit code in `code()`. It is neither an
`Eigenkleid::Error` nor a `std::exception`, so catch it around `eval` and decide there.

### Configuration

The template parameter of `Interpreter` selects the features at compile time. `DefaultConfig` has
all of them. `MinimalConfig` keeps only real `double` and `logical` arrays, for a small build. A
disabled feature gives a clear error.

```cpp
struct ZeroBased : Eigenkleid::DefaultConfig {
  static constexpr int indexBase = 0;    // a(0) is the first element
  static constexpr bool files = false;   // no file access
};
Eigenkleid::Interpreter<ZeroBased> zb;
```

The switches are `complex`, `integers` (with `single`), `containers` (cell arrays and structs), `strings`, `handles`,
`sparse`, `classdef`, `files`, `mex`, `parallel`, `gpu`, `graphics`, `audio`, `network`, `symbolic` and
`deepLearning`.

`indexBase` is 1 or 0. With 0, `a(0)` is the first element. This applies to subscripts, `end` and the
index results of builtins, such as those of `find`, `sort` and `max`; dimension arguments always start at 1.
A build with `indexBase = 0` has only the builtins, which are about 700 functions in C++:

* **It has** the language with your own functions and classes, arithmetic and all value classes,
  indexing, reductions, sorting, text and regular expressions, linear algebra (`\`, `lu`, `qr`, `eig`,
  `svd`, ...), sparse matrices, files, the parallel pool, and the objects of graphics, GPU and audio.
* **It does not have** the library functions that are written in the math language, because they use
  subscripts from 1. Examples are `polyfit`, `interp1`, `ode45`, `fzero`, `quadgk`, `setdiff`, `conv`,
  `plot`, `readtable`, `normpdf` and `linprog`. A call gives
  the error for an undefined function. The compiler rejects an attempt to register such a function.

## What works

### Language

* **Syntax:** the complete syntax, with `classdef`, `arguments` blocks, nested functions, command
  syntax and `name=value` arguments. All 2074 `.m` files of
  [Spinach](https://github.com/IlyaKuprov/Spinach) parse.
* **Values:** `double`, `single`, `logical`, `char`, `int8` ... `uint64`, complex (also of the integer classes, without arithmetic), `cell`, `struct`,
  `function_handle` and `string`, with N-dimensional size. Class promotion, implicit expansion,
  growth, deletion, comma-separated lists and nested assignment follow the math language
  rules. Copies share data until one is changed.
* **Programs:** functions in scripts and on the search path, `varargin` and `varargout`, anonymous
  functions with captured variables, `global`, `persistent`, and `try`/`catch` with error
  identifiers.
* **Functions on the search path:** private folders, methods in `@class` folders for builtin classes
  (such as `@cell/plus.m`), and nested functions that share variables with the function around them.
  After `rehash`, `cd`, `addpath`, `clear functions` or `clear name`, files that changed are read again,
  also by the workers of a pool.
* **Classes:** `classdef` files, also in `@Class` and `+package` folders: value and handle classes,
  property defaults, validation, access rules, `get.x`/`set.x`, constant, dependent and abstract
  members, inheritance with `obj@Super(...)`, static methods, operator methods, own `subsref`,
  `subsasgn`, `size` and `end`, object arrays, enumerations (also of numeric classes), `delete`
  methods, events with `notify` and `addlistener`. Classes made with `class(struct, name,
  parents...)` in a constructor `@name/name.m` work too, also with `superiorto` and `inferiorto`. A
  class can derive from a numeric class, `logical` or `char`: its object holds an array of that
  class, operators and functions work on it, and indexing and concatenation keep the class.  A
  changed `classdef` file, or a constructor `@name/name.m` that now makes other fields, applies
  after `clear classes`; objects that still exist then, for example in global variables, keep their
  old class.
* **Order of functions:** local and nested functions, private functions, methods, then files in the current folder and
  on the search path, and last the functions of the library. A file with the name of a library function takes its
  place in programs, with one warning (`Eigenkleid:hiddenFunction`) at `addpath`; `builtin(name, ...)` still calls the
  library function. The functions of the library themselves do not use such files.
* **Last element of a range:** when the last element of `a:d:b` differs from `b` only by rounding, it is `b` itself, as in
  RunMat. In GNU Octave it can be smaller by the last digit: `t = 0:0.01:(10*0.01-0.01)` ends at 0.09 there, and the limit is
  0.09000000000000001. The other elements and the number of elements are the same.
* **Text of a date:** without a given format, a `datetime` array shows the time of day in all elements when one of them has
  one, also when it comes from arithmetic: `datetime(2024, 1, 1) + hours(1)` is `01-Jan-2024 01:00:00`. When all are at
  midnight, only the dates are shown. The package datatypes of GNU Octave and Nelson show the time too; RunMat keeps the
  form that the first call gave. A given `Format` always stays.
* **Polygons:** `polyshape` with `union`, `intersect`, `subtract`, `xor`, `polybuffer`, `regions`, `holes`, `triangulation`
  and others. Points inside of an odd number of boundaries belong to the region. Not supported yet: corners of
  `polybuffer` other than round ones, and `plot`. `boundary` gives a closed curve around points in the plane; how its
  shrink factor chooses the curve between the convex hull and the tightest one is a rule of its own.
* **Order in an assignment:** functions in the targets of `[s(f()).x, y] = g()` run one time each, from left to right and
  before the right side, as in GNU Octave. In an assignment with one target and no brackets, `x(f()) = g()`, the right
  side runs first; in GNU Octave and RunMat the target does.
* **Imports:** `import package.name` and `import package.*` give short names to functions, classes and static
  methods in the function that has the statement. `import` returns the list, and `clear import` empties it. An
  imported name comes before local functions, the names of `package.*` after them.
* **Objects:** `table`, `dictionary`, `containers.Map`, `RandStream`.
* **Dates and times:** `datetime` (from parts, texts with `InputFormat`, and `ConvertFrom` with `posixtime` or `datenum`),
  `NaT`, `duration`, `calendarDuration` and functions such as `hours`, `days` and `calmonths`. Time zones are `UTC`, offsets
  such as `+05:30`, and the names in the zone files of the system (not on Windows). Not supported yet: leap seconds,
  `between`, `dateshift`, `timeofday`, `ymd`, `hms`, `juliandate`.
* **Categories:** `categorical` (with a set of values, names, `Ordinal` and `Protected`), `categories`, `countcats`,
  `isundefined`, `iscategorical`, `isordinal`, `ordinal`. Not supported yet: `addcats`, `removecats` and the other
  functions that change the categories.
* **Random numbers:** `rand` and `randi` use the published generator MT19937 with 53 random bits, so `rng(0)`
  gives the sequence 0.8147, 0.9058, 0.1270, …; `s = rng; …; rng(s)` continues at the saved position. The normal
  numbers of `randn` (polar method) and the order of `randperm` are repeatable, but are a sequence of their own.
* **`onCleanup`:** the task runs when the last copy of the object is destroyed, also when a function
  exits by an error; `cancel(c)` and `c.cancel()` stop it.

### Mathematics

* **Sparse matrices:** sparse `double` (real and complex) and `logical` matrices in Eigen
  `SparseMatrix` storage. Operators follow the math language rules for sparse and full results
  (`S+S` and `S.*F` are sparse, `S+F` and `S*F` are full); indexing, assignment, deletion,
  concatenation, `S\b` (sparse LU), `S^k`, `kron`, `sum`, `any`, `all`, `diag`, `tril`, `triu` and
  `find` work in time proportional to the number of nonzeros. Construction: `sparse`, `full`,
  `speye`, `spzeros`, `spalloc`, `spdiags`, `spones`, `sprand`, `sprandn`, `spfun`, `nonzeros`,
  `nnz`, `nzmax`, `issparse`. Elementwise functions with f(0) = 0 (`abs`, `sqrt`, `sin`, ...)
  compute only the stored values. Other builtins get full copies of sparse arguments.
  `sparse(i, j, v)` and `accumarray` add the values at one position with one rounding, so that the
  result does not depend on their order; in GNU Octave its last digits can.
* **Symbolic expressions:** `sym`, `syms` and `str2sym` make expressions with symbols, exact fractions, `pi` and
  functions, as arrays of class `sym`; `syms f(t)` makes a function. Operators, `det`, `inv`, `sum`, `prod`, `diag`
  and the usual elementary functions take them, and `simplify`, `expand`, `subs`, `has`, `diff`, `symvar`, `double`,
  `char` and `eval` work with them. Equal terms are joined at once, but products of sums stay as they are until `expand`. A
  number such as `0.1` counts as the fraction 1/10, and a number in a text, such as `sym('9007199254740993')`, keeps
  all its digits. Products of `exp` are joined when their exponents are multiples of each other, and by `simplify`.
  `simplify` cancels quotients and knows the identities of `sin`, `cos`, `tan`, `sinh`, `cosh`, `tanh` and `exp`; it takes
  the form with the fewest operations.
  The terms and factors of a text have the order of the symbolic package of GNU Octave, in the notation of the language.
  `int` integrates rational functions whose denominator has factors of the degree 2 at most, products and powers of
  trigonometric, hyperbolic and exponential functions, Gaussian functions, functions with the root of a linear or
  quadratic polynomial, and others by substitution and by parts. With numbers as limits, it compares the result with a
  numerical integral, so that `int(1/x^2, x, -1, 1)` is an error. `solve`
  handles polynomials up to the degree 3, those with factors of such degrees, polynomials in one function of the
  unknown, and systems of polynomial equations, which give a structure with a column for each unknown. A function with a
  period gives the solutions of one period. `vpa` gives decimal numbers with `digits` digits,
  also for functions of numbers; `collect`, `children` and `piecewise` exist too. Other cases give an error, but `solve` with
  `'ReturnConditions'` an empty result and a warning. `sym('x', [3 1])` has the names `x1`, `x2`, `x3` and
  `sym('A', [2 2])` the names `A1_1` to `A2_2`, or the numbers go to each `%d` of the name. `jacobian`, `hessian`,
  `gradient`, `coeffs`, `sym2poly` and `poly2sym` work with polynomials and vectors, `factor` gives the factors of an
  expression over the rational numbers as a row vector, and `matlabFunction` makes a function
  or a file that computes with arrays. `cross`, `dot`, `kron`, `norm`, `rref`, `null`, `rank`, `eig`, `charpoly`,
  `numden` and `taylor` take symbolic arrays, and `ccode` writes C code. Numbers can be complex, as in
  `(2 + 3i)*x`. A symbol can have complex values too, so that `a'` is `conj(a)`; one made by `syms a real` has none,
  and `a'` is `a`. Two symbols of the same name are equal, also when only one of them is real.
* **Singular systems:** `A\b` with a singular square matrix gives the result of the elimination, which has `Inf` and
  `NaN`, and the warning `Eigenkleid:singularMatrix`. GNU Octave and RunMat give a finite least-norm solution there, but
  packages test for `NaN` or `Inf`. A matrix that is close to singular gives `Eigenkleid:nearlySingularMatrix`, also a
  sparse one, for which Octave does not always warn. When a matrix that is not square does not have full rank, the
  solution has zeros for the dependent columns, with the warning `Eigenkleid:rankDeficientMatrix`.
* **Empty arrays in `[a; b]`, `[a, b]` and `cat`:** beside arrays with elements, an empty matrix of another size, such
  as `zeros(0, 3)` under a row of five numbers, is left out with the warning `Eigenkleid:catenate:emptySize`. GNU Octave
  gives an error for most of them.
* **Iterative solvers:** `pcg` (preconditioned conjugate gradients), `gmres` (restarted,
  left-preconditioned) and `bicgstab` (right-preconditioned, `iter` counts half iterations) with the
  math language outputs `[x, flag, relres, iter, resvec]`. `A` and the preconditioners `M1`, `M2`
  can be dense or sparse matrices or function handles; real and complex systems.
* **Incomplete factorizations and eigenvalues:** `ilu` (`nofill`, `crout`, `ilutp` with `droptol`,
  `milu`, `udiag`, `thresh`) and `eigs` (Krylov–Schur; all sigma names and numeric shifts,
  generalized problems `eigs(A, B, ...)`, function handles, options as a struct or name-value
  pairs). Also `spconvert`, `norm` of sparse arrays without a full copy, and the legacy seeding
  `rand('state', s)`.
* **Factorizations:** `qr` with column pivoting (`[Q, R, P] = qr(A)`, `'econ'`, `'vector'`, `0`);
  `chol` with `'upper'`/`'lower'` and `[R, p]` for matrices that are not positive definite; sparse
  `chol` by an up-looking method with an optional approximate minimum degree order (`[R, p, Q] =
  chol(S)`, `'vector'`).
* **Geometry and `decomposition`:** `convhull` and `convhulln` in 2-D and 3-D; `triangulation` objects with `Points`,
  `ConnectivityList` and the methods `edges`, `faceNormal`, `freeBoundary` and `vertexNormal` (not yet the others, such as
  `neighbors`, `edgeAttachments`, `vertexAttachments`, `incenter`, `circumcenter`, `pointLocation` and `nearestNeighbor`, and
  no `delaunayTriangulation`); `decomposition` keeps
  a factorization (`lu`, `chol`, `qr`, `cod`, `triangular`, `diagonal`, sparse `lu` and `chol`) for
  many solves with `d\b` and `b/d`.
* **Matrix functions and transforms:** `expm` (a sparse matrix is split into its connected
  components and the result stays sparse), `logm`, `sqrtm`, `schur`; `fft`, `ifft` and their 2-D and
  N-D forms for any length.
* **Solvers and fits:** `bicg`, `cgs`, `expmv`, `pageeig`, `dmperm`, `sprank`, `lsqnonneg`,
  `fminunc`, `fmincon`, `linprog`, `intlinprog`, `quadprog`, `lsqnonlin`, `lsqcurvefit`,
  `fminbnd`.
* **Interpolation and signals:** `delaunay` (2-D), `voronoin` (2-D), `griddata`, `interp2`,
  `interp3`, `interpn`, `griddedInterpolant`, splines (`spapi`, `csapi`, `cscvn`, `fnval`, `fnder`, `fnint`,
  `fnbrk`, `fnplt`), `filter`, `conv2`, `lowpass` and `xcorr`.
* **Data analysis:** distances and clusters (`pdist`, `pdist2`, `knnsearch`, `linkage`, `cluster`,
  `kmeans`), `histcounts`, `pca`, `cmdscale`, `svds`, `regress`, `randsample`; density, distribution,
  inverse and random numbers of 16 distributions (`tpdf`, `chi2cdf`, `finv`, `gamrnd`, ...);
  estimates (`mle` also for censored, truncated and interval data, `normfit`, `ksdensity`) and tests (`ttest`, `signrank`, `kstest`, `anova1`, ...);
  groups and partitions (`grp2idx`, `grpstats`, `cvpartition`, `crossvalind`, `bootstrp`, `lhsdesign`), `isoutlier`,
  `filloutliers`, `classify`, `confusionmat`, `perfcurve`, `ridge`, and `pdf`, `cdf`, `icdf` and `random` by name;
  models and maps (`fitlm`, `lasso`, `lassoglm`, `mnrfit`, `fitctree`, `fitclinear`, `tsne`), `fitdist` and `makedist`,
  and plots of samples (`qqplot`, `cdfplot`, `boxplot`, `scatterhist`, `lsline`).
* **Images:** `imfilter`, `fspecial` (average, Gaussian, Laplacian, Prewitt, Sobel, unsharp), `imresize`, `imhist`, `mat2gray`,
  `padarray`; `imdilate`, `imerode`, `imopen` and `imclose` with `strel` or an array, in any number of dimensions;
  `bwdist` with the index of the nearest element, `bwlabel`; `rgb2lab` and `lab2rgb` for sRGB with the white D65.
* **Filters and spectra:** `butter`, `buttord` and `fir1`; `tf2zp`, `zp2tf`, `tf2sos`, `zp2sos` and `sos2tf` between the
  forms of a filter; `filtfilt`, `medfilt1`, `hilbert`, `upsample`, `downsample`, `resample`, `decimate`; `findpeaks` with
  `MinPeakHeight` and `MinPeakDistance`; `periodogram`, `pwelch` and `spectrogram`; `freqs` and `invfreqs`;
  `fir2`, `firls` and `upfirdn`; `chirp`; 16 windows, from `rectwin` and `triang` to `tukeywin`, `blackmanharris` and `kaiser`.
* **Control:** `tf`, `zpk` and `ss` with arithmetic, `feedback`, `series`, `parallel` and `minreal`; `c2d` and `d2c`
  (`zoh`, `foh` only for `c2d`, `tustin`), `modred`; `pole`, `zero`, `dcgain`, `damp`, `isstable`; `step`, `impulse`,
  `lsim`, `stepinfo`, `bode`, `nyquist`, `freqresp`, `rlocus`; `lqr`, `dlqr`, `care`, `dare`, `lyap`, `ctrb`, `obsv`,
  `tf2ss` and `ss2tf`. Transfer functions have one input and one output.
* **Graphs and derivatives:** `graph` and `digraph` with `shortestpath`, `distances`, `nearest`,
  `bfsearch`, `dfsearch`, `toposort`, `maxflow`, `conncomp`, `minspantree`, `incidence`, `addedge`, `rmedge`, `addnode`,
  `rmnode` and `reordernodes`; `timeseries`; `dlarray`
  with the labels `S`, `C`, `B`, `T` and `U`; `dlfeval` records a tape for `dlgradient` (reverse mode) and
  `dljacobian` (forward mode). There are no second derivatives.
* **Neural networks:** `softmax`, `relu` and the losses `crossentropy`, `l1loss`, `l2loss`, `huber`, `mse` and `ctc`.
  `arrayDatastore` and `minibatchqueue` give batches of observations; `onehotencode`, `onehotdecode`,
  `padsequences` and `combvec`.
  Networks: `dlnetwork` and `layerGraph` with `addLayers` and `connectLayers`, `forward`, `predict`, `initialize`,
  `Learnables` and `State`. Layers: input layers, `fullyConnectedLayer`, `convolution1dLayer`, `convolution2dLayer`,
  `maxPooling2dLayer`, `globalAveragePooling1dLayer`, `batchNormalizationLayer`, `layerNormalizationLayer`,
  `reluLayer`, `eluLayer`, `softmaxLayer`, `dropoutLayer`, `flattenLayer`, `additionLayer`, `gruLayer`, and own classes
  that derive from `nnet.layer.Layer`. `lstmLayer` and `bilstmLayer` can be made, but a network with them is an error.
  Training: `trainnet`, `trainNetwork` and `classify` with `trainingOptions` for `sgdm`, `adam` and `rmsprop`, and the
  steps `sgdmupdate`, `adamupdate`, `rmspropupdate` and `dlupdate` for own loops.
* **Test matrices:** `gallery` with the classical families of Higham's Test Matrix Toolbox (about 60
  names, each with its literature reference in the source); `poisson`, `neumann`, `tridiag`,
  `toeppen`, `wathen` and `dorr` give sparse matrices. A trailing `'single'` or `'double'` sets the
  class.
* **Library functions written in the interpreted language**
  ([LibraryScript.h](Eigenkleid/LibraryScript.h), compiled on first use): sets, `accumarray`,
  `ndgrid`, `interp1`, `integral`, `ode45`, `bvp4c`, `fzero`, `fminsearch`, statistics, polynomials, degree
  trigonometry and text helpers.
* **Tests:** the framework is the package `eigenkleid.unittest`: `TestCase`, `TestSuite`, `TestRunner`,
  `TestResult`, `fixtures` and `constraints`. The names `matlab.unittest.*` lead to the same classes, so
  that programs written for them run unchanged: `isa(x, 'matlab.unittest.TestCase')` is true, and
  `class(x)` gives the name in `eigenkleid.unittest`. `testsuite`, `runtests` and `run` take both forms of
  tests and give results with `Passed`, `Failed`, `Incomplete` and `Duration`:
  * functions, with `functiontests(localfunctions)`, `setupOnce`, `setup`, `teardown`, `teardownOnce`
    and `TestData`;
  * classes that derive from `TestCase`, with `methods (Test)`, `TestClassSetup`, `TestMethodSetup`,
    `TestMethodTeardown` and `TestClassTeardown`, also in superclasses, and `properties (TestParameter)`.
    Each test gets a copy of the object after `TestClassSetup`. Shared fixtures, tags, selectors, plugins
    and other combinations of parameters than all of them are not supported.

### Files, threads and GPU

* **Files:** `fopen`, `fgetl`, `fscanf`, `textscan`, `dlmread`, `dlmwrite`, `dir`, `what`, `addpath`, `zip`, `unzip`,
  `gzip`, `gunzip`, `save` and `load` (MAT-files of version 5; version 7.3 can be read when the build finds the HDF5
  library). `Config::files = false` removes all file access. `save` always writes version 5, and warns when `-v7.3` or
  `-v4` asks for another one. It writes the handles of named and anonymous functions, and leaves out those of local,
  nested and `inline` functions, and of functions in a script; a warning names their places. `load` reads named and
  anonymous function handles, with the variables that they captured, and functions of `inline`; a named function is
  searched when the handle is called. `string`, `table`, `timetable`, `datetime`, `duration`, `calendarDuration`,
  `categorical`, `containers.Map` and enumerations of other programs load as themselves, also from version 7.3; an
  object of a class that is not found becomes a structure, with a warning. Values of other unknown classes are left
  out with a warning, or are `[]` in a structure or a cell array. `skipped = save(file, ..., '-skipunsupported')`
  leaves out variables that hold values without a form in the file, such as inline functions, and returns their names.
* **Archives:** `unzip` and `gunzip` write a file when its data are complete; a cut file is not written.
  When only the checksum or the size in a ZIP archive is wrong, `unzip` keeps the file, as Octave does for the
  checksum, unpacks the other files, and then gives the error. `gunzip` does not keep such a file. When one gzip
  file or ZIP archive gives more than 16 GiB (`max_unpacked_bytes` in the settings file), the error is
  `Eigenkleid:archive:tooLarge`, and all files that the call took from this archive are removed; empty folders can stay,
  and files with the same names that were there before are lost. A name that leads out of the folder is an error
  before the first file is written.
* **Tables:** `table` with names from the arguments, row names and `Properties`; `T(rows, variables)`, `T{rows, variables}`
  and `T.name` for reading, assignment and deletion; `array2table`, `cell2table`, `struct2table` and back, `head`, `tail`,
  `sortrows`, `unique`, `varfun`, `removevars`, `renamevars`, `groupsummary`, `groupcounts`, `fillmissing`, `rmmissing`,
  `standardizeMissing`; `timetable` with `array2timetable`, `table2timetable` and `timetable2table`. Not supported yet:
  `retime`, `synchronize`, `timerange`, `join` and its variants, `stack`, `unstack`, `rowfun`, `addvars`,
  `movevars`, `findgroups`, `splitapply`.
* **Table files and others:** `readtable`, `writetable`, `detectImportOptions`, `setvartype`,
  `readmatrix`, `writematrix`, `importdata`, `xmlread`, `jsonencode`, `jsondecode`, `system`; `pdbread` for the text of the
  Protein Data Bank. `load` also reads MAT-files of version 4. `save` and `load` also keep
  string arrays, tables, `datetime`, `duration`, `calendarDuration` and `categorical` arrays, `containers.Map`, members of
  enumerations and objects of classes, also inside of cells, fields and properties; the written files
  are not yet checked with the math language.
* **Maps of files:** `memmapfile` with `Writable`, `Offset`, `Format` and `Repeat`. It reads and writes the part of the
  file that an index needs at each use of `Data`, and does not map the file into memory.
* **Help:** `help name` and `doc name` show the first comment of a function, script or class in a file, also for
  `class.method`, `class.property`, `file>localfunction`, `package.function` and a folder with a `Contents.m`;
  `h = help(name)` returns the text. `which` knows the same names. Functions of the library have no help text yet.
* **Preferences:** `getpref`, `setpref`, `addpref`, `ispref` and `rmpref` keep values in `preferences.mat` in the folder
  `prefdir`: `~/.eigenkleid`, or the folder in `EIGENKLEID_PREFDIR`. A preference cannot be a function handle.
  Workers and programs can change them at the same time.
* **Timers:** `timer` with `TimerFcn`, `StartFcn`, `StopFcn`, `ErrorFcn`, `Period`, `StartDelay`, `TasksToExecute`,
  `ExecutionMode` and `BusyMode`, and `start`, `stop`, `wait`, `delete`, `timerfind` and `timerfindall`. The functions
  run between the statements of a program and in waits such as `pause`, never at the same time as other code. A host
  with an event loop calls `in.runEvents()` after `in.secondsToTimer()` seconds.
* **Parallel pool:** `parpool` starts worker threads, each with its own interpreter; arrays pass
  between them without a copy. `parfeval`, `parfevalOnAll`, `fetchOutputs`, `fetchNext`, `wait`,
  `cancel`, `parfor` with sliced, reduction and temporary variables, `spmd` with `spmdSend`,
  `spmdReceive`, `spmdPlus`, `spmdCat` and `spmdBarrier`, `parallel.pool.DataQueue`,
  `parallel.pool.Constant` and the `ValueStore`. A `parfor` loop that cannot be split runs in
  order. A pool has one worker for each hardware thread, or as many as the environment variable
  `EIGENKLEID_WORKERS` says. `Config::parallel = false` removes the threads.
  * `cancel`, an error in another iteration of `parfor` or another worker of `spmd`, and the end of the pool stop a
    task like an interrupt: `try` does not catch it, and its `onCleanup` tasks run. The client waits for them. After
    10 s, or when the user asks a second time (`interruptCleanups()`), they are stopped too. A worker that then does
    not answer for 60 s, for example in a function of the host program that waits, is left alone with a warning.
  * Functions that a host program adds run on the workers too and must be safe to call from several threads.
    `in.setClientOnly(name)` gives an error on a worker instead.
    `in.setHostFunctionLimit(seconds)` limits how long `parfor`, `spmd` and the end of the pool wait for one call of
    such a function: after that, `parfor` and `spmd` give an error with its name, and the worker goes on alone until the
    call returns. Without it they wait until the call returns.
* **GPU arrays:** operators, elementwise functions, matrix products, reductions, transposes and `fft` of a
  `gpuArray` run on the GPU, with one of two backends:
  * Metal, on Apple GPUs: `single` data, and `fft` for lengths with prime factors up to 13. Metal has no
    double precision, so `double` data is computed on the CPU.
  * CUDA, on the first NVIDIA GPU, in builds with `EIGENKLEID_WITH_CUDA`: `single` and `double` data, and `fft`
    for all lengths. `A \ B` and `B / A` with a full square `A` run there too. Many GeForce cards are slow in double precision (see `eigenkleid-bench
    --benchmark_filter=gpu/`). Sparse `double` arrays use the GPU for products with sparse and dense
    matrices, sums, products with a scalar, transposes, `full`, `sum`, the 1- and infinity norms, `nnz`, `allfinite`,
    `abs`, `round` and similar functions.

  Integer data, other operations with sparse data, and functions without a GPU version run on the CPU and give a
  `gpuArray` too. `gpuArray(x)` copies the values to the device at once. A result stays on the device until an
  operation needs it on the CPU; that copy is made once and kept. `el_gpuplace(x)` gives `'cpu'`, `'device'` or
  `'both'` for the place of the values.
  Without a GPU all values stay on the CPU. An array that does not fit in the memory of the GPU gives the error
  `Eigenkleid:gpuArray:oom`. `gather`, `gpuDevice`, `canUseGPU`, `pagefun`, `arrayfun`, `gputimeit` and
  `gpuArray.zeros` and similar constructors are supported. `save` stores the values as a usual
  array. `Config::gpu = false` removes the class.

### MEX files

The command `mex` compiles C and C++ functions while the interpreter runs, and the next call loads the
new file:

```
mex -O twice.c                 % makes twice.mexel in the current folder
y = twice(x);
```

* A MEX file is found like a function file, also in private and `+package` folders, and comes before
  the `.m` file of the same folder. `mexext` is `mexel`: MEX files of other programs are not
  compatible, but their C and C++ sources compile here. MEX files in `@class` folders are not found.
* `mex` accepts `-output`, `-outdir`, `-I`, `-D`, `-U`, `-L`, `-l`, `-g`, `-O`, `-c`, `-v`, `-n`,
  `-R2018a` (interleaved complex values), object files and `CFLAGS='$CFLAGS ...'`. It uses the
  compilers in `CC` and `CXX`.
* `clear name` and `clear mex` unload MEX files after their `mexAtExit` functions, but not after
  `mexLock`. `inmem` and `mislocked` show the state.
* Real input arrays are not copied, so a MEX file must not change its inputs. An error leaves the
  function as a C++ exception.
* The headers are in [Eigenkleid/mex](Eigenkleid/mex). An installed program and a program with the CMake targets find them;
  `Eigenkleid::setMexFolder` and the environment variable `EIGENKLEID_MEX_INCLUDE` give another place. The Fortran and C++ class interfaces, `mat.h`, `engine.h` and `lapack.h` are missing.
* `blas.h` declares the functions of BLAS with counts of 64 bits and calls the BLAS library of the system, usually
  one with counts of 32 bits; link it with `-lmwblas`. A larger count is an error. `cdotu`, `cdotc`, `zdotu` and
  `zdotc` are missing. C sources are compiled as C11 with the extensions of GNU, which still takes old C.
  A crash in a MEX file ends the program.

### Audio

`sound`, `soundsc`, `audioplayer`, `audiorecorder`, `audiodevinfo` and `beep` use the devices of the computer
through [miniaudio](https://miniaud.io): Core Audio on macOS, and PulseAudio (also the PulseAudio server of
PipeWire) or ALSA on Linux. The libraries of the system are loaded at run time, so the build needs no additional
packages.

```
sound(y, fs)                                 % returns at once; several sounds mix
p = audioplayer(y, fs); playblocking(p)      % also play, pause, resume, stop, isplaying and callbacks
r = audiorecorder(44100, 16, 1); recordblocking(r, 2); y = getaudiodata(r);
[y, fs] = audioread('a.wav'); audiowrite('b.wav', y, fs)
```

* **Data:** one or two channels, 8, 16 or 24 bits, 80 Hz to 1 MHz. Values outside of the range from -1 to 1 are
  clipped. The device converts the rate. `sound` accepts 32 sounds at the same time and then waits for the end of
  one.
* **Stop:** `clear sound` stops the sounds of `sound`; `stop(p)`, `clear p` and `delete(p)` stop a player. All
  streams close when the interpreter ends, so a script that must play to its end needs `playblocking` or `pause`.
  Ctrl-C while a command runs in the interactive session stops all sounds and recordings, and ends
  `playblocking`, `recordblocking` and `pause`. At the prompt, Ctrl-C only clears the line.
* **Callbacks:** `StartFcn`, `StopFcn` (also after `pause`) and `TimerFcn` run between statements and while `pause`,
  `playblocking` or `recordblocking` waits, not while the program waits at the prompt. `pause(seconds)` waits
  for a time, and `pause` for a key: in a terminal (Linux and macOS), or in a window of the host program. Without them,
  as in a script with redirected input or output, `pause` returns at once.
* **Permission:** the first recording makes macOS ask for the use of the microphone, and waits for the answer.
  Without the permission the recording has only zeros. An application needs `NSMicrophoneUsageDescription` in its `Info.plist`.
* **No device:** without `EIGENKLEID_WITH_AUDIO`, on a computer without a device, on the workers of a parallel pool, and
  with the environment variable `EIGENKLEID_AUDIO=none`, playing and recording give the error
  `Eigenkleid:audio:noDevice`, and `beep` does nothing.
* **Files:** `audioread`, `audioinfo` and `audiowrite` have an own implementation of WAV files with 8, 16, 24 or 32-bit
  integers and 32 or 64-bit floating-point numbers. With `EIGENKLEID_WITH_AUDIO`, FLAC and MP3 files can also be read.
* **Host programs:** `in.setAudioBackend(backend)` replaces the devices by an `Eigenkleid::audio::Backend`
  ([Audio.h](Eigenkleid/Audio.h)); [AudioMemory.h](Eigenkleid/AudioMemory.h) is an example that keeps the samples.
  `in.requestInterrupt()` stops everything, also from another thread or a signal handler. `in.runEvents()` runs the
  callbacks that are due.

### Input, diary and reports

* **Questions:** `input`, `menu` and `keyboard` read lines from the terminal or from the standard input. A host program
  gives them with `in.setLineReader(f)`; without it they raise an error, and so does the end of the input.
* **`diary`** appends all printed text to a file. The interactive session also writes its commands there.
* **`profile`** counts the calls and the times of functions in the math language; builtins count for the function that
  calls them. `profile('info')` has the fields of Octave, and `profshow` prints a table.
* **`publish`** writes a script with its text, code and output as an HTML page, and `grabcode` gets the code back. Figures
  are not drawn, so they are missing on the page.
* **`tar`, `untar`:** also with gzip. Links are left out with a warning, and names outside of the folder give an error.
* **`clipboard`** keeps its text in the interpreter, unless the host program gives the clipboard of the system with
  `in.setClipboard(f)`.
* **`fftw`** accepts its settings, but the transforms of Eigenkleid have no plans.

### Network

`urlread`, `urlwrite`, `webread`, `webwrite` and `websave` with `weboptions` read local files with `file://` addresses.
This version has no transport for HTTP yet, so other addresses give the error `Eigenkleid:network:disabled`, unless the
host program has a backend for them.

```
s = urlread('file:///home/me/a.txt'); [s, ok, message] = urlread(address);   % ok = 0 instead of an error
r = webread(address, 'name', value, weboptions('Timeout', 60));             % JSON gives a value, text a text
```

* **Host programs:** `in.setNetworkBackend(backend)` takes an `Eigenkleid::net::Backend` ([Network.h](Eigenkleid/Network.h)),
  which sends one request. Eigenkleid itself follows at most 5 redirects, only to `http` and `https`. A password and the
  headers of the program go only to the first server. `in.setNetworkAllowed(false)` or the environment variable
  `EIGENKLEID_NETWORK=none` forbids every request, also in the workers of a pool.
* **Files:** a download goes to a temporary file next to the target, which gets its name at the end.
* **Browser:** `web(address)` prints the address and starts no browser. `in.setBrowser(f)` gives it to the host program.
* **Not supported:** `sendmail`, `ftp`, `tcpclient`, own certificates, and the content types `table`, `image` and `audio`.

### Image files

```
[img, map, alpha] = imread('a.png'); info = imfinfo('a.png'); imwrite(img, 'b.png', 'Alpha', alpha)
```

* **Read:** PNG of all kinds, JPEG, BMP, GIF (also with several frames), TGA, PSD, PGM and PPM. The class is `uint8`,
  `uint16` for 16 bits, or `logical` for 1 bit. A picture with a palette gives the numbers of its colors from 0, and the
  palette in `map`. `imread` looks in the current folder and then on the search path.
* **Write:** PNG with 1, 8 or 16 bits, `Alpha`, and palettes with `Transparency`; BMP; JPEG with `Quality`; PGM and PPM.
  `double` data from 0 to 1 becomes 8 bits, or 16 bits in a PNG file with `'BitDepth', 16`.
* **Not supported:** TIFF files, and writing of GIF files. Without `EIGENKLEID_WITH_IMAGES`, the functions give the error
  `Eigenkleid:image:notAvailable`.

### Graphics without a display

Eigenkleid draws nothing. With `Config::graphics`, the graphics functions make objects in memory, so
that programs with plots run to their end and can read their plots back:

* figures, axes, `subplot`, `tiledlayout`, `legend`, `colorbar` and the labels;
* `plot`, `plot3`, `comet`, `surf`, `surfc`, `mesh`, `meshc`, `waterfall`, `contour`, `patch`, `image`, `imshow`,
  `scatter`, `bar`, `histogram`, `quiver`, `text`, `surfl`, `plotyy`, `yyaxis`, `movie` and more; `slice` cuts
  a volume and `alpha` sets how opaque faces are; `isosurface` computes the real
  surface, and `reducepatch` one with fewer triangles;
* `orient`, `whitebg`, `uistack`, `camlookat`, `camproj`, `tightPosition`, `rticks`, `thetaticks`, `alim`, `makehgtform`, and `viewmtx` for the
  parallel projection; `datacursormode` keeps its settings, but nothing selects a point;
* `get`, `set`, `findobj`, `findall`, `copyobj`, `isgraphics`, application data and the
  `default...` properties of `groot`.

`hgsave` and `savefig` write these objects to a MAT-file with the extension `.fig`, and `hgload` and `openfig` make them
again. The content of the file is a format of Eigenkleid: figure files of other programs cannot be read. Callbacks that
`save` cannot write, such as functions of a script, are left out with a warning.

Automatic axis limits go outward from the data to the next ticks, as in GNU Octave and RunMat: `plot([0 1.7], [0 5.61])`
has the limits 0 to 2 and 0 to 6. The steps of ticks are 1, 2 or 5 times a power of ten. The limits include the base
line of `stem`, `area` and `bar`, the width of bars and the ends of error bars. `axis tight` and `axis padded` set the
properties `XLimitMethod` and so on, which stay when data is added, and also after `axis auto`, as in Octave and RunMat;
`axis tickaligned` goes back. Images, `pcolor` and contours are tight. Known differences to Octave: `stairs` and
`rectangle` do not include 0 (RunMat does not either for `stairs`); arrows of `quiver` are not scaled (as in RunMat);
`errorbar` leaves no room for the ends across the bars; `polar`, `compass`, `rose`, `pie` and the levels of `contour`
have other data here. In a few cases Octave takes one tick too many, such as 1.4 for data from 0 to 1.2. `axis equal`
keeps these limits. Functions that need an image (`print`, `saveas`, `getframe`) give an error. The first visible figure
gives a warning, except when a host program shows the figures.

### Controls and callbacks

```
f = figure; t = uicontrol(f, 'Style', 'text', 'Units', 'normalized', 'Position', [0.1 0.5 0.8 0.1]);
s = uicontrol(f, 'Style', 'slider', 'Max', 10, 'Callback', @(h, e) set(t, 'String', num2str(h.Value)));
uicontrol(f, 'String', 'done', 'Position', [100 20 60 20], 'Callback', @(h, e) uiresume(f)); uiwait(f)
```

* **With a figure:** `uicontrol` with all styles, `uipanel`, `uibuttongroup`, `uimenu`, `uicontextmenu`, `uitable`,
  `uitabgroup`, `uitab`, `guidata`, `guihandles`, `gcbo`, `gcbf`, `gco`, `getpixelposition`, `waitbar`.
* **With a `uifigure`:** `uigridlayout`, `uipanel`, `uilabel`, `uibutton`, `uieditfield`, `uicheckbox`, `uidropdown`,
  `uislider`, `uitextarea`, `uilistbox`, `uispinner`, `uiradiobutton`, `uitogglebutton`, `uitree`, `uitreenode`,
  `uitable`, `uitabgroup`, `uitab`, `uiaxes`, `uialert`, `uiconfirm`, `scroll`. Values are checked against `Limits` and
  `Items`.
* **Tables:** `Data` is a matrix, a cell array or a table. An edited cell keeps its class, and `CellEditCallback`,
  `CellSelectionCallback` and `SelectionChangedFcn` run. Styles, sorting by the user and check boxes in trees do not
  exist.
* **Waits:** `uiwait`, `uiresume`, `waitfor`, `waitforbuttonpress`, `ginput`, `drawnow`, `pause`.
* **Dialogs:** `uigetfile`, `uiputfile`, `uigetdir`, `inputdlg`, `questdlg`, `listdlg`, `msgbox`, `errordlg`, `warndlg`,
  `helpdlg`.
* **Callbacks** are function handles, cell arrays with more arguments, or text. They also exist for figures and plot
  objects: `ButtonDownFcn`, `CloseRequestFcn`, `SizeChangedFcn` (or `ResizeFcn`), `KeyPressFcn`, `WindowButtonDownFcn`,
  `WindowButtonMotionFcn`, `WindowButtonUpFcn`, `WindowScrollWheelFcn`, `CreateFcn` and `DeleteFcn`. The event data is a
  structure. An error in a callback is printed and does not end the program or its wait.
* **When they run:** the events wait in a queue. Their callbacks run between the statements of a program, but not
  inside of a library function, and in `drawnow`, `pause` and the functions that wait. While a callback runs, others
  only run in these functions; `Interruptible` and `BusyAction` have their usual effect.
* **Listeners:** `addlistener(h, 'XLim', 'PostSet', f)` calls `f` after the statement that changed the property, once
  for each statement. Limits that follow the data do not count as a change. `MarkedClean` comes with `drawnow` after a
  change in the axes. `PreSet`, `PreGet` and `PostGet` give an error.

**Without a host program** there is no user. Functions that wait without a time limit, and dialogs with an answer,
then give the error `Eigenkleid:ui:noDisplay`, also on the workers of a parallel pool; a program never waits forever.
Message boxes print their text. For tests, `el_uipost(h, kind, value)` posts an event, for example `el_uipost(button,
'Action')`, `el_uipost(slider, 'Value', 3)` or `el_uipost(f, 'Close')`. `el_uiuser(@f)` sets a function that plays the
user: it runs when a function waits and there is no event. Its argument is a structure for a dialog, which
`el_uipost(r.Id, 'Reply', answer)` answers, and else `[]`.

**A host program** draws the figures and controls. It gives the interpreter an `Eigenkleid::ui::Backend`
([Ui.h](Eigenkleid/Ui.h)) and posts what the user does:

```cpp
#include "Eigenkleid.h"
#include "Eigenkleid/LibraryGraphics.h"

struct Window : Eigenkleid::ui::Backend {
  void refresh() override;                                  // read the objects and draw them again
  void request(const Eigenkleid::ui::Request& r) override;    // show a dialog, and return at once
};
in.setUiBackend(std::make_shared<Window>());
auto queue = in.uiQueue();                                  // safe to keep and to use in another thread
queue->post(Eigenkleid::ui::Event::action(id));               // a button was pressed
queue->post(Eigenkleid::ui::Event::changed(id, Eigenkleid::Array::scalar(3)));
queue->post(Eigenkleid::ui::Event::reply(request, {"/home/me/a.txt"}));
in.runEvents();                                             // while the interpreter has nothing to do
in.requestInterrupt();                                      // from another thread: stops the running program
```

* **Objects:** `Eigenkleid::internal::graphicsOf(in.call("groot", {}, 1).at(0))` is the root of a tree of objects with
  `type`, `kids` (the newest first) and `property(name, value)`. The host reads them in `refresh` or between its
  calls, on the thread of the interpreter. `id` is never used again. `revision` grows when the object changes, and
  `treeRevision` also when an object below it changes, so a host draws only the figures with a new `treeRevision`.
* **Controls:** `Eigenkleid::ui::view(object)` describes both families in the same way (kind, text, items, value, limits,
  colors, font). `Eigenkleid::ui::rect(object)` is the place in the parent, and `rectInFigure(object)` the place in the
  figure, in pixels from the lower left corner. Units and grids are already applied.
* **Axes:** `Eigenkleid::ui::axisLimits(object, 'x')` and `Eigenkleid::ui::colorLimits(object)` give the limits that a program
  reads with `xlim` and `clim`. After a zoom the host has limits of its own: `Eigenkleid::ui::axisTicks(low, high, log, parts)`
  ([AxisLimits.h](Eigenkleid/AxisLimits.h)) gives the ticks between them. `parts` tells how many parts fit into the picture;
  with 5, the default, the ticks are those of `xticks`. `Eigenkleid::ui::roundedLimits(low, high, log)` rounds limits. After
  `axis equal` (`DataAspectRatioMode` is `manual`) one unit must have the same length on all axes: only the host knows the
  size of the axes in pixels, so it widens the automatic limits of the shorter axis itself.
* **Tables:** `Eigenkleid::ui::TableView(object)` ([UiTable.h](Eigenkleid/UiTable.h)) gives the columns and the text of a
  cell. The host reports a changed cell with `Event::edited`, and selected cells with `Event::changed`.
* **Event numbers:** `post` returns the number of the event, and `queue->done()` the number up to which all events are
  done. A host that reads it in `refresh` shows its own value of a slider until the event of that value is done.
* **Keys:** `pause` without an argument waits for `Event::keyDown`. The object is the figure, or 0 for the window in
  which the user types commands. Another source of keys can be set with `in.setKeyWait`.
* **Scroll bars:** `Eigenkleid::ui::scrolling(container)` gives the size of the whole contents and the part that is shown,
  and the host reports a move with `Event::scrolled`.
* **Clicks:** the host reports the point in the figure, and the library finds the line, bar, image or other object
  there. In 3-D the host names the object. A key with control or command runs the menu item with this `Accelerator`.
* **Interrupts:** `requestInterrupt()` stops loops, calls of function handles, waits, dialogs and sounds; `try` does not
  catch it. Long loops of the library check for it too, such as those of elementwise functions, `sort`, `fft` of many
  lines, sparse `chol` and `lu`, and the readers of text. A call that Eigen computes (a large dense product, `\`, `inv`,
  `lu`, `qr`, `chol`, `svd`, `eig`) runs to its end first.
  `onCleanup` tasks and the `delete` methods of objects that go away also run to their end, and the interrupt then stops
  the program if it still runs. `interruptCleanups()` stops such a task too: a host calls it when the user asks a second
  time, and can repeat only `requestInterrupt()` without a new request of the user.
* **Grids:** numbers are pixels, `'fit'` is the size of the largest component in the row or column, and `'1x'`, `'2x'`
  share the rest. The host can measure texts with `Backend::textSize`; else the size is an estimate.
* [UiMemory.h](Eigenkleid/UiMemory.h) is an example without a display, which [tests/UiTest.cpp](tests/UiTest.cpp) uses.

An inch has 96 pixels, and a character of the unit `characters` 8 by 17. Not supported yet: `uitable`, `uitab`,
`uitree`, `uilistbox`, `uispinner`, `uiradiobutton`, toolbars, `uisetcolor`, `uisetfont`, and App Designer files.

### Not supported yet

Clusters of several computers, N-dimensional linear algebra, and sparse
versions of `lu`, `qr`, `ichol` and `svds` (they use full copies or are missing).

## Build

Eigenkleid needs a C++17 compiler. CMake downloads the headers of a pinned Eigen master commit
(`EIGENKLEID_EIGEN_COMMIT`); `-DEIGENKLEID_USE_SYSTEM_EIGEN=ON` uses an installed Eigen 5 instead, also the release
5.0.1.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

`cmake --install build --prefix /opt/eigenkleid` copies the program, the libraries, the headers and the files for
`find_package` and `pkg-config` to a folder. The folder can be moved later.

### Package managers

The folder [packaging](packaging/README.md) has recipes for Conan, vcpkg and Hunter, which build the library without the
command-line program. No registry has Eigenkleid yet, so use the recipes from a checkout of this repository:

```bash
conan create packaging/conan-center-index/recipes/eigenkleid/all --version=0.2.1 --build=missing
vcpkg install eigenkleid --overlay-ports=packaging/vcpkg/ports
```

They were tried on macOS only. They use the release 5.0.1 of Eigen, except the one for Hunter.

### Use from CMake

**After an installation**, `find_package` finds the package. When the folder is not a usual one, give it in
`CMAKE_PREFIX_PATH`:

```cmake
find_package(Eigenkleid 0.2 CONFIG REQUIRED)
add_executable(my_program main.cpp)
target_link_libraries(my_program PRIVATE Eigenkleid::eigenkleid)
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/opt/eigenkleid
```

**With a download**, CMake builds Eigenkleid as a part of the project. `GIT_TAG` is a tag or a commit:

```cmake
include(FetchContent)
set(EIGENKLEID_BUILD_LIBRARY ON)
FetchContent_Declare(Eigenkleid
  GIT_REPOSITORY https://github.com/Eigenkleid/Eigenkleid.git
  GIT_TAG <tag or commit>)
FetchContent_MakeAvailable(Eigenkleid)
target_link_libraries(my_program PRIVATE Eigenkleid::eigenkleid)
```

**With a copy of the source** in the project, `add_subdirectory` takes the place of the download:

```cmake
set(EIGENKLEID_BUILD_LIBRARY ON)
add_subdirectory(external/Eigenkleid)
```

In the last two cases the program, the tests and the benchmarks are not built, and nothing is installed, until the
project turns their options on. A target `Eigen3::Eigen` that the project already has is used.

A project that installs its own program must give it a run path to the libraries that the system does not find itself. CMake
gives one only to the program in the build folder. For CUDA in a folder of its own, write this before `add_executable`:

```cmake
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)
```

This is also necessary with `find_package`. With a shared `libeigenkleid` from `add_subdirectory` or FetchContent, also set
`EIGENKLEID_INSTALL` to ON and give the program the folder of the library, such as
`set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")`.

| Target | Use it for |
|---|---|
| `Eigenkleid::eigenkleid` | most programs: the interpreter with `DefaultConfig` is compiled once, in a library |
| `Eigenkleid::Eigenkleid` | an interpreter with a configuration of your own: each file that makes an interpreter compiles all of it, which takes minutes for a large configuration |
| `Eigenkleid::small_blocks` | in addition to one of them, for a program with many small arrays; see [What a host program sets](#what-a-host-program-sets) |

Both forms have the features of the build, such as HDF5 or Metal, and both bring their include paths, definitions and
libraries:

* `Eigenkleid::Eigenkleid` is header-only for the interpreter. The parts for images, archives, sound, MEX files and the
  GPU are small compiled libraries in the package, which it links. The features cannot change after the build, and one
  that is missing gives the same error as in the program `eigenkleid`.
* With the library, a configuration of your own can be compiled once too: in a project that has the source, compile the
  files in [src](src) with `EIGENKLEID_CONFIG` and `EIGENKLEID_CONFIG_HEADER`, and write
  `EIGENKLEID_EXTERN_INTERPRETER(MyConfig)` in the files that use it. [tests/CMakeLists.txt](tests/CMakeLists.txt) does
  this for `ZeroBased`. The files `Objects.cpp` and `Dense*.cpp` do not depend on the configuration and are compiled once
  for all of them. An installation does not have `src`.
* **Eigen:** the package has the headers of the Eigen that it was built with, in `include/Eigenkleid/external`, and the
  targets use them. A package that was built with `EIGENKLEID_USE_SYSTEM_EIGEN=ON` has none and finds the installed Eigen.
  A program must not mix two versions of Eigen, so a program with an Eigen of its own needs the second form. All parts of
  a program must also have the same options for the processor, such as `-march=native`, because Eigen aligns its data
  by them.
* **Libraries of the system:** the package finds HDF5, PCRE2, CUDA and Eigen again on the computer where it is used, when
  the build used installed ones. HDF5 must have the same version as in the build, up to the second number.
  For CUDA, the package first looks at the folder of the build; `CUDAToolkit_ROOT` names another one. On Linux, the installed program
  keeps the folders of libraries outside of those of the system in its run path; `CMAKE_INSTALL_RPATH_USE_LINK_PATH=OFF`
  leaves them out.
* `Eigenkleid_WITH_MEX`, `_HDF5`, `_METAL`, `_CUDA`, `_AUDIO`, `_IMAGES` and `_ARCHIVES` are variables that say what the
  installed package has.

These options change the library; the table below has all of them. Set them with `-D` in the build of an installation, or
with `set` before `add_subdirectory` or `FetchContent_MakeAvailable`; `EIGENKLEID_WITH_HDF5` needs
`set(EIGENKLEID_WITH_HDF5 OFF CACHE STRING "")`.

| Option | Default | Change it when |
|---|---|---|
| `EIGENKLEID_BUILD_LIBRARY` | ON at the top level, otherwise OFF | the project needs `Eigenkleid::eigenkleid` |
| `EIGENKLEID_INSTALL` | ON at the top level, otherwise OFF | the project installs Eigenkleid with its own files |
| `EIGENKLEID_WITH_HDF5` | AUTO | the package must have HDF5 (ON) or must not need it (OFF) |
| `EIGENKLEID_WITH_METAL`, `_CUDA`, `_MEX`, `_AUDIO`, `_IMAGES`, `_ARCHIVES` | see below | a part is not needed, or CUDA is |
| `EIGENKLEID_USE_SYSTEM_EIGEN` | OFF | the program uses an installed Eigen too |
| `BUILD_SHARED_LIBS` | OFF | `libeigenkleid` must be a shared library |
| `CMAKE_POSITION_INDEPENDENT_CODE` | not set | the static library becomes a part of a shared one |

**Without CMake**, `pkg-config` gives the options for the compiler, for the library of `Eigenkleid::eigenkleid`:

```bash
export PKG_CONFIG_PATH=/opt/eigenkleid/lib/pkgconfig
c++ -std=c++17 -O2 main.cpp $(pkg-config --cflags eigenkleid) -o my_program $(pkg-config --libs eigenkleid)
```

For a shared `libeigenkleid`, add `-Wl,-rpath,/opt/eigenkleid/lib` (or `lib64`). With CUDA in a folder that the system
does not search, also add `-Wl,-rpath,$(pkg-config --variable=cudalibdir eigenkleid)`; without it the program does not
start until `LD_LIBRARY_PATH` names that folder. CMake does both for its targets.

A program that uses the command `mex` gives the folder
of `mex.h` with `Eigenkleid::setMexFolder`, or its user sets the environment variable `EIGENKLEID_MEX_INCLUDE`;
`pkg-config --variable=mexdir eigenkleid` prints the folder.

### Options of the build

| Option | Default | Effect |
|---|---|---|
| `EIGENKLEID_BUILD_LIBRARY` | ON (top level) | compiled library `Eigenkleid::eigenkleid` with the default interpreter |
| `EIGENKLEID_BUILD_CLI` | ON (top level) | the `eigenkleid` command-line interpreter |
| `EIGENKLEID_WITH_METAL` | ON on Apple systems | run `single` `gpuArray` operations on the GPU |
| `EIGENKLEID_WITH_CUDA` | OFF | run `single` and `double` `gpuArray` operations on an NVIDIA GPU; see below |
| `EIGENKLEID_WITH_MEX` | ON, except on Windows | the `mex` command and calls of MEX files |
| `EIGENKLEID_WITH_HDF5` | AUTO | read MAT-files of version 7.3 with the installed HDF5 library, whose package is `hdf5` (Homebrew), `hdf5-devel` (Fedora) or `libhdf5-dev` (Debian). AUTO uses it when it is there, ON stops the configure step without it, and OFF does not use it. A build folder keeps its old value |
| `EIGENKLEID_USE_SYSTEM_PCRE2` | ON | use an installed [PCRE2](https://github.com/PCRE2Project/pcre2) of version 10.43 or later for the regular expressions; without one, or with OFF, version 10.50 is downloaded and becomes a part of the library `eigenkleid`, or with `BUILD_SHARED_LIBS` the shared library `eigenkleid-pcre2` beside it. Several shared libraries of one program that each have an interpreter must use one PCRE2: this one or an installed one |
| `EIGENKLEID_WITH_AUDIO` | ON, except on Windows | play and record with [miniaudio](https://github.com/mackron/miniaudio) (downloaded at a pinned commit) |
| `EIGENKLEID_WITH_IMAGES` | ON | `imread`, `imwrite` and `imfinfo` with [stb_image and stb_image_write](https://github.com/nothings/stb) (downloaded at a pinned commit) |
| `EIGENKLEID_WITH_ARCHIVES` | ON | `zip`, `unzip`, `gzip`, `gunzip` and compressed MAT-files with [miniz](https://github.com/richgel999/miniz) (release 3.1.2, downloaded); without it they give the error `Eigenkleid:archive:notAvailable` |
| `EIGENKLEID_CLI_ISOCLINE` | ON | line editing, history and Tab completion in `eigenkleid`, with [isocline](https://github.com/daanx/isocline) (MIT, downloaded at a pinned commit) |
| `EIGENKLEID_BUILD_TESTS` | ON (top level) | GoogleTest tests, run with `ctest` |
| `EIGENKLEID_TEST_PACKAGE` | ON | with the tests, also build and run small programs that use an installed package and a subproject (`ctest -L package`, about one minute) |
| `EIGENKLEID_INSTALL` | ON (top level) | the rules of `cmake --install` and the package for `find_package` and `pkg-config` |
| `EIGENKLEID_USE_SYSTEM_EIGEN` | OFF | use an installed Eigen 5, which the installed package then needs too |
| `EIGENKLEID_USE_SYSTEM_MINIAUDIO`, `_STB`, `_MINIZ`, `_ISOCLINE` | OFF | use an installed copy instead of the download; only miniz must then be there for a program that uses the package |
| `EIGENKLEID_BUILD_BENCH` | ON (top level) | Google Benchmark scaling benchmarks `eigenkleid-bench` |
| `EIGENKLEID_BUILD_FUZZ` | OFF | libFuzzer target `eigenkleid-fuzz` (clang), see `fuzz/README.md`; its programs read only a folder of fixture files and change nothing outside of the process |
| `EIGENKLEID_SANITIZE` | OFF | address and undefined-behavior sanitizers; each report ends the program, so a test with a report fails |

**Build without the internet:** `FETCHCONTENT_SOURCE_DIR_<NAME>`, an option of CMake, gives a folder with the source of a
download, for `EIGEN`, `PCRE2`, `MINIAUDIO`, `STB`, `MINIZ`, `ISOCLINE`, and for the tests and benchmarks `GOOGLETEST` and
`BENCHMARK`. With `FETCHCONTENT_FULLY_DISCONNECTED=ON` nothing is downloaded.

`EIGENKLEID_WITH_CUDA` needs CMake and a CUDA toolkit of version 11.0 or later with NVRTC, cuBLAS, cuFFT,
cuSPARSE and cuSOLVER; only version 12.9 is tested. The newest toolkit for Maxwell, Pascal and Volta GPUs is 12.9. `nvcc`
is not used, so any C++17 compiler works. For a toolkit that is not in a usual folder, give its place:

```bash
cmake -S . -B build -DEIGENKLEID_WITH_CUDA=ON -DCUDAToolkit_ROOT=/path/to/cuda
```

The driver is loaded when the program first asks for a GPU. Without a driver or a GPU the program works, and
`gpuArray` uses the CPU. Each kernel is compiled at its first use in a process, which takes about 0.05 s.

## Tests

**1. Fast checks**, with GoogleTest: `ctest --test-dir build`.

* `tests/corpus/<name>.txt`, one file for each subject: programs whose results come from GNU Octave
  and are in `tests/corpus/golden/<name>.txt`. `cmake --build build --target octave-goldens` records
  the results of all files again. A new file needs no change to the build files, and its tests have
  the name `<name>_L<line>`. A line without a golden fails. The golden of an error has its kind (undefined
  function, syntax error, too many outputs, or other), and an error of another kind fails.
* `tests/corpus/parse.txt`: syntax trees.
* `tests/ApiTest.cpp` and `tests/Interp*Test.cpp`: the C++ interface, and behavior that Octave does
  not have, in one file for each subject. A new test goes to the file of its subject.
* `tests/UiTest.cpp`: controls, callbacks, listeners, dialogs and grids with a user interface in memory.
* `tests/AudioTest.cpp`: the audio functions with a backend in memory, without a sound.
  `build/eigenkleid tests/manual/audio_check.m` is a manual check of the real devices. On macOS, playback and
  recording passed it.

**2. Scaling benchmarks** (Release build), with Google Benchmark: `cmake --build build --target
bench`. Each case runs over a range of N. The time is divided by the expected work, for example N
log N, and the run fails when this cost per unit grows too much from the cheapest size to the
largest one. A limited rise is accepted, because data that is larger than the processor cache costs
more per access. `eigenkleid-bench --list` prints the cases and their expected big-O
classes. [bench/NOTES.md](bench/NOTES.md) has measurements that need not be repeated, and what was
decided from them.

**3. External regression tests** (local only; they download several GB into `.external/`):

```bash
tests/external/run_external.py                    # parse large open-source packages
tests/external/run_suites.py                      # the test suites of GNU Octave and RunMat
tests/external/run_spinach.py build/eigenkleid    # Spinach's own tests; one of them needs HDF5
tests/external/run_chebfun.py build/eigenkleid    # Chebfun's own tests
tests/external/run_matpower.py build/eigenkleid   # MATPOWER's own tests
tests/external/run_cosmomvpa.py build/eigenkleid  # the tests of CoSMoMVPA and MOxUnit
tests/external/run_ltfat.py build/eigenkleid      # LTFAT's own tests, without and with its MEX files
tests/external/run_easyspin.py build/eigenkleid   # EasySpin's own tests, with its MEX files
tests/external/run_jsonlab.py build/eigenkleid    # JSONLab's own tests
tests/external/run_pulseq.py build/eigenkleid     # Pulseq's own tests
tests/external/run_robotics.py build/eigenkleid   # the tests of the Robotics and Spatial Math toolboxes
tests/external/run_yalmip.py build/eigenkleid     # YALMIP's own tests, with the solver SeDuMi
tests/external/run_mss.py build/eigenkleid        # the scripts of the Marine Systems Simulator
tests/external/run_cora.py build/eigenkleid       # the short test suite of CORA
```

The packages are shallow clones at pinned commits, and nothing from them is copied into
Eigenkleid. Eigenkleid does not pass all of these tests. The files in `tests/external/baseline/`
record the present results, and a case that passed before and fails now is a regression. `--accept`
records new results. A test whose process uses more than 12 GB is stopped and fails with
"memory limit"; `--memory` changes this. A pool that a test starts without a number of workers has 4
of them on every computer; `--workers` changes this.

Each runner prints the passes, the total and the percentage. `run_suites.py` also prints a table by
folder and the most frequent missing functions. A case that must raise an error does not pass when
the error only says that a function of Octave or RunMat is missing in Eigenkleid. Cases that use a
name of `tests/external/octave_only.txt` do not run.

The tests of Octave are inside its source files, so `run_suites.py` fetches the complete
repositories of Octave and RunMat.  They are in a folder of their own beside the package folder,
`.external-suites/` or `$EIGENKLEID_SUITES_DIR`, where no search of the packages finds them. Only
`run_suites.py` reads this folder. Nobody else opens or searches it, neither a person nor a program,
because the source code of Octave and RunMat is not a source for Eigenkleid. To read the tests, use
the files `octave-cases.txt` and `runmat-cases.txt` in the package folder, which each run writes:
they hold the cases that run, without any other code. Clones that an older version left in the
package folder move at the next run.

`run_jsonlab.py` also compiles the MEX function of ZMat (GPL-3.0) in the copy, because JSONLab has
no base64 encoder of its own, with the sources of zstd and blosc2 that ZMat has. It is only a test package: nothing of it becomes a part of Eigenkleid.

When Ipopt is installed (`pkg-config` finds it), `run_matpower.py` also compiles the MEX function of
mexIPOPT in the temporary copy and runs MATPOWER's tests for it; `--no-ipopt` leaves them
out. Eigenkleid itself does not use Ipopt.

The Marine Systems Simulator has no tests with a verdict. `run_mss.py` counts for each of its
scripts whether it runs to its end, which is a weak test, and for the scripts that Octave runs too,
whether the numeric variables at the end agree with those of Octave to 6 digits. `run_mss.py
--record` writes these values to `tests/external/reference/mss.json`.

`--pattern <regex>` runs only the tests whose name matches, and compares only those with the
baseline. `--accept` needs a run without it. For one subject of the Octave suite:

```bash
tests/external/run_suites.py --runner build/tests/SuiteRunner --only octave --pattern scripts/statistics
```

`--runner` uses a `SuiteRunner` that is already built (use a Release build), `--jobs` sets the
number of parallel processes, and `-v` lists each case that fails.

`clean.py` removes what the runners leave behind: the build of their tools in `.external/build`, and the temporary
folders of stopped runs, with the copies of the packages and their compiled MEX files. `--dry-run` only shows the
folders and their sizes. The fetched packages stay, except with `--packages`.

A runner that is stopped with Ctrl-C or SIGTERM ends its test programs and removes its folder. One that is killed cannot
do this; `clean.py` then ends the programs that still work in its folder. It does not touch runs that still work.

```bash
tests/external/clean.py --dry-run
tests/external/clean.py
```

## License and credits

Copyright (C) 2026 Michael Tesch. Eigenkleid is free software under the [Mozilla Public License,
version 2.0](LICENSE), the license of Eigen. A program can use Eigenkleid under its own license; a
changed file of Eigenkleid that is distributed stays under the MPL.

Eigenkleid started from [EigenLab](https://github.com/marcel-goldschen-ohm/EigenLab), created by
Dr. Marcel Paz Goldschen-Ohm. Thanks to him and to the contributors of EigenLab: Ilja Honkonen,
Peter Fankhauser and Tobias Schlemmer. The parser and the runtime are new; [NOTICE](NOTICE) has the
original MIT license of EigenLab.

Eigenkleid uses [Eigen](https://eigen.tuxfamily.org) (MPL 2.0), and its command-line program uses
[isocline](https://github.com/daanx/isocline) (MIT). Its audio backend uses
[miniaudio](https://github.com/mackron/miniaudio) by David Reid (public domain or MIT-0), and its
regular expressions use [PCRE2](https://github.com/PCRE2Project/pcre2) (BSD).
Image files use [stb](https://github.com/nothings/stb) by Sean Barrett and others (public domain).
Compressed files use [miniz](https://github.com/richgel999/miniz) by Rich Geldreich and others (MIT).
