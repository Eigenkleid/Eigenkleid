#!/usr/bin/env python3
"""Local-only harness: run the short test suite of CORA through the eigenkleid program.

Works on copies of .external/cora, .external/yalmip and .external/sedumi, which it fetches at the commits of packages.txt,
without the file with a MathWorks copyright. SeDuMi is compiled as in run_yalmip.py, which needs a C compiler and a BLAS
library. The tests are those that runTestSuite('short') and the part of runTestSuite('nn') for the
standard installation run: each file test_*.m or testnn_*.m in unitTests, which passes when its result is true. A test
that passed in baseline/cora-tests.txt and does not pass now is a regression.
"""
import sys

import package_tests
import run_yalmip

SCRIPT = run_yalmip.SOLVER + """addpath(genpath('{root}/yalmip'), genpath('{cora}'));
set(0, 'DefaultFigureVisible', 'off'); rng(1); mkdir('{work}'); cd('{work}');
try
  if {name}(), disp('@PASS'); else, disp('@FAIL the result is false'); end
"""
FILES = {}


def prepare(root, args, program):
    (root / "cora/examples/contDynamics/neurNetContrSys/example_neuralNet_reach_02_ACC.m").unlink()
    run_yalmip.prepare(root, args, program)


def find_tests(root):
    for f in sorted((root / "cora/unitTests").rglob("test*.m")):
        if f.stem.startswith(("test_", "testnn_")):
            FILES[f.relative_to(root / "cora/unitTests").with_suffix("").as_posix()] = f.stem
    return list(FILES)


def own_cora(root, test):
    """A folder with links to CORA. The tests write generated functions to models/auxiliary, so that each needs its own.
    Tests that look through all files of CORA run in the folder itself, since they do not follow links."""
    if test.startswith(("global/functions/codingConventions/", "models/")):
        return root / "cora"
    own = root / "own" / FILES[test] / "cora"
    if not own.exists():
        (own / "models/auxiliary").mkdir(parents=True)
        for folder in (".", "models"):
            for f in (root / "cora" / folder).iterdir():
                if f.name not in ("models", "auxiliary"):
                    (own / folder / f.name).symlink_to(f)
    return own


def script_for(root, test):
    return SCRIPT.format(root=root, cora=own_cora(root, test), work=root / "work" / FILES[test],
                         name=FILES[test]) + package_tests.CATCH


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["cora", "yalmip", "sedumi"], find_tests, script_for, "cora-tests.txt", prepare,
                                flags=("--error-prefix", "MATLAB"), timeout=300))
