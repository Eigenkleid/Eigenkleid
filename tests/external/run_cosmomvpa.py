#!/usr/bin/env python3
"""Local-only harness: run the tests of CoSMoMVPA and of its test framework MOxUnit through the eigenkleid program.

Works on copies of .external/cosmomvpa and .external/moxunit, which it fetches at the commit of packages.txt. Each test file is one test, named
<package>/<file>, and passes when MOxUnit reports no failure and no error in it. The tests expect error names that start
with MATLAB:, so eigenkleid gets the option --error-prefix. A test that passed in baseline/cosmomvpa-tests.txt and does not
pass now is a regression.
"""
import sys

import package_tests

# initTestSuite runs the tests itself when only the test file is on the stack, so a function calls the file.
SCRIPT = """addpath('{root}/moxunit/MOxUnit'); moxunit_set_path();
addpath(genpath('{root}/cosmomvpa/mvpa')); addpath(genpath('{root}/cosmomvpa/external'));
cd('{root}/{package}/tests');
try
  run_tests(@{name});
"""
FUNCTION = """
function run_tests(file)
  r = MOxUnitTestReport(0, fopen(tempname(), 'w')); r = run(file(), r); n = countTestOutcomes(r); bad = {}; ok = 0;
  for k = 1:n
    o = getTestOutcome(r, k);
    if ~isNonFailure(o), bad{end+1} = [getName(getTest(o)) ': ' strrep(getSummaryContent(o), newline, ' ')];
    else, ok = ok + isSuccess(o); end
  end
  fprintf('\\n');  % a test can end its output without one
  if ~isempty(bad), disp(['@ERR ' bad{1} sprintf(' (%d failed, %d passed)', numel(bad), ok)]);
  elseif ok, disp('@PASS'); elseif n, disp('@SKIP'); else, disp('@ERR no test function found'); end
end
"""


def find_tests(root):
    return [f"{p}/{t.stem}" for p in ("cosmomvpa", "moxunit") for t in sorted((root / p / "tests").glob("test_*.m"))]


def script_for(root, test):
    package, name = test.split("/")
    return SCRIPT.format(root=root, package=package, name=name) + package_tests.CATCH + FUNCTION


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["cosmomvpa", "moxunit"], find_tests, script_for, "cosmomvpa-tests.txt",
                                flags=("--error-prefix", "MATLAB")))
