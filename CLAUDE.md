# Eigenkleid

## MathWorks code

- Never look at, fetch, open, search, or copy code from MathWorks. This includes the `.m`/`.p` files
  of a MATLAB or toolbox installation, MathWorks repositories, and code examples published by
  MathWorks or on a Mathworks website.
- Never use the documentation of MathWorks as a source, not in a search summary either. When Octave
  and RunMat do not show a behavior (a default value, an option, a function that they do not have),
  infer it from how open source code uses it: the external packages here, or a search of public
  repositories (GitHub, GitLab) for calls of the function. Name that basis in the pull request.
- When the expected behavior of the math language is unclear, find it with GNU Octave as a black box
  (`tests/octave/`) and record it as test results, or ask the operator.
- When the expected behavior of an algorithm is unclear, look up its paper and reference that paper
  in the implementation (see References).

## Octave and RunMat code

- Never look at the source code of GNU Octave (its C++ sources and its `.m` library files) or of the
  RunMat program.
- To find how the language or a library function works, use these sources in this order:
  1. The actual behavior of GNU Octave and RunMat as black boxes.
  2. The conditions in the tests of other open source packages (Spinach, Chebfun, MATPOWER, CoSMoMVPA,
     LTFAT and others).
  3. The tests of Octave and RunMat. You can read them to understand the language or a library.
- The documentation of Octave, also the text of its `help` command, is not source code. You can use it.
- You can read the code of the external packages to find why one of their tests fails. Do not copy it.
- For numerical algorithms, these sources show only the expected results. Take the method itself from
  the literature: the paper or book says how the chosen algorithm must work (see References).

## C++ standard

C++17, Eigen 5 (a pinned Eigen master commit by default). The style follows Eigen as closely as possible.

### Formatting

- Format all C++ with `clang-format` and the repository's `.clang-format` (Google base style,
  120-column limit, includes not sorted), the same settings as Eigen.
- Indent with 2 spaces, no tabs.
- Put `*` and `&` next to the type: `const Value& v`, `char* p`.
- Do not change the order of `#include` lines because of formatting.

### Naming (as in Eigen)

- Classes, structs, enums and type aliases: `PascalCase` (`Parser`, `SyntaxError`, `Scalar`, `RealScalar`).
- Functions and methods: `camelCase` (`eval`, `setOutput`, `indexBase`).
- Data members of classes: `m_` prefix and camelCase (`m_variables`, `m_format`). Public fields of
  plain structs (tokens, AST nodes, options) have no prefix.
- Compile-time constants: `static constexpr` members, not `enum` blocks.
- Macros: `EIGENKLEID_UPPER_CASE`.
- Error identifiers: `Eigenkleid:<function>:<reason>` or `Eigenkleid:<reason>`, never a `MATLAB:` prefix.
- A template parameter that is also exposed  as a public alias gets a trailing underscore: `template
  <typename Scalar_> ... using Scalar = Scalar_;`.
- Use `using` instead of `typedef`.
- Public API goes in namespace `Eigenkleid` (and `Eigenkleid::syntax` for the parser). Implementation
  details go in `Eigenkleid::internal`.

### References

- Implement an algorithm from the literature where a good paper or book exists, and name the source in
  a very brief comment that starts with `Ref:`, at the function or the step that uses it.
- Form: `Ref: <Authors>, <Journal or Book> <volume> (<year>) <first page>, <section>. <DOI URI>`. Use
  last names only, `&` between two authors, `et al.` for more than three, and the usual journal
  abbreviation. Leave out the paper title; give the title of a book. Page and section are optional.
- Add the DOI as a full URI, `https://doi.org/...`, when the source has one. It can go on its own
  comment line. Look the DOI up and check that it leads to the cited source; never write one from
  memory. Leave it out when there is none, as for many old books and reports.
- For a book, the DOI can be that of a later reissue of the same edition. A DOI of a book review is
  wrong.
- A short repeat in the same file, such as `Ref: Nash (1990).`, points to the full reference and needs
  no DOI.
- A `Ref:` names a source that was used. Do not add one for code that does not follow it.
- When you change code that has a `Ref:` without a DOI, add the DOI.

```cpp
// Scaling and squaring with Pade approximants. Ref: Higham, SIAM J. Matrix Anal. Appl. 26 (2005) 1179.
// https://doi.org/10.1137/04061101X
```

In library functions written in the math language, the comment starts with `% Ref:`.

### Differences from Eigen

- Eigenkleid requires C++17, so use `if constexpr` directly (Eigen uses `EIGEN_IF_CONSTEXPR` for C++14).
- Header guards: `Eigenkleid_<Name>_H`.
- Headers are in `Eigenkleid/`, and the namespace is `Eigenkleid`. The second line of each C++ file is
  `// SPDX-License-Identifier: MPL-2.0`.

## Tests

- Level 1, fast checks: GoogleTest under `tests/`, run by CI with `ctest`. Every change keeps them
  passing, also with `EIGENKLEID_SANITIZE=ON`. Add a corpus line or a test for each fixed bug.
  Corpus lines go in the file of their subject, `tests/corpus/<name>.txt` (`interp.txt` for the
  language itself). A new file needs no change to the build files; the target `octave-goldens` writes
  `tests/corpus/golden/<name>.txt`.
- Level 2, scaling: Google Benchmark in `bench/Scaling.cpp` (`cmake --build build --target bench`,
  Release build). A new feature that can be slow gets a case with its expected big-O class.
- Level 3, external regressions, local only: `tests/external/run_external.py` (parse of large
  packages) and `tests/external/run_suites.py` (Octave and RunMat test
  suites). `tests/external/run_spinach.py <Release eigenkleid>` runs Spinach's own tests, and
  `run_chebfun.py`, `run_matpower.py`, `run_cosmomvpa.py`, `run_ltfat.py`, `run_easyspin.py`,
  `run_jsonlab.py`, `run_pulseq.py` and `run_mss.py` do the same for those
  packages; their common part is `package_tests.py`.
  Run all of them after parser or evaluator changes. A regression must be fixed; record improvements
  with `--accept`. `tests/external/clean.py` removes the tool builds and the temporary folders that
  stopped runs left (`--dry-run` shows them; `--packages` removes the fetched packages too).
- During work on one subject, measure it with `run_suites.py --runner <Release SuiteRunner> --only
  octave --pattern scripts/statistics` (a regular expression on the case id). An error case that
  fails only because a function is missing is not a pass. Names that only Octave has go in
  `octave_only.txt`, after a check of its documentation.
- Never copy code or tests from the external packages or suites into Eigenkleid. Do not push to the
  old EigenLab remotes or open pull requests there.
