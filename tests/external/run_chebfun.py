#!/usr/bin/env python3
"""Local-only harness: run Chebfun's own tests through the eigenkleid program.

Works on a copy of .external/chebfun, which it fetches at the commit of packages.txt. As in chebtest.m, each test runs in its own directory and
passes when all values that it returns are true. Tests are named <directory>/<test>, because many names occur in more
than one directory. A test that passed in baseline/chebfun-tests.txt and does not pass now is a regression.
"""
import sys

import package_tests

SCRIPT = """addpath('{root}'); cd('{root}/tests/{folder}');
warning('off', 'CHEBFUN:CHEBFUN:vertcat:join'); warning('off', 'CHEBFUN:CHEBOP2:chebop2:experimental');
try
  r = {name}(); r = r(:);
  if all(r), disp('@PASS'); else, disp(['@FAIL checks ' sprintf('%d ', find(~r))]); end
"""


def find_tests(root):
    return [f"{t.parent.name}/{t.stem}" for t in sorted((root / "chebfun" / "tests").glob("*/test_*.m"))]


def script_for(root, test):
    folder, name = test.split("/")
    return SCRIPT.format(root=root / "chebfun", folder=folder, name=name) + package_tests.CATCH


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["chebfun"], find_tests, script_for, "chebfun-tests.txt",
                                flags=("--error-prefix", "MATLAB")))
