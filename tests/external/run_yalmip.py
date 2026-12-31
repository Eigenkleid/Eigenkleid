#!/usr/bin/env python3
"""Local-only harness: run the tests of YALMIP through the eigenkleid program, with the solver SeDuMi.

Works on copies of .external/yalmip and .external/sedumi, which it fetches at the commits of packages.txt. The installer
of SeDuMi compiles its C files with the 'mex' command of eigenkleid, which needs a C compiler and a BLAS library. SeDuMi
has the GPL license: it is only used for these tests, and nothing of it becomes a part of Eigenkleid.
Each file of dev/tests counts as one test, except for globlib, which needs other solvers. Each test function counts too,
named <folder>/<file>/<function>. The slowest file, bnb/test_bnb_sdpmiplib, needs about 20 minutes, more on a busy computer.
A test that passed in baseline/yalmip-tests.txt and does not pass now is a regression.
"""
import shutil
import subprocess
import sys

import package_tests

FILES = {}
INSTALL = "cd('{root}/sedumi'); install_sedumi('-rebuild');\n"
SOLVER = "addpath('{root}/sedumi', '{root}/sedumi/conversion');\n"


def prepare(root, args, program):
    shutil.rmtree(root / "sedumi" / "doc")  # not needed, and one file has text of MathWorks
    script = root / "install_sedumi_here.m"
    script.write_text(INSTALL.format(root=root))
    p = subprocess.run([program, "--error-prefix", "MATLAB", str(script)], capture_output=True, text=True, timeout=900,
                       cwd=root)
    built = {f.stem for f in (root / "sedumi").glob("*.mexel")}
    print(f"SeDuMi: {len(built)} MEX files compiled")
    if p.returncode or "getada1" not in built:
        sys.exit(f"SeDuMi is not compiled; the tests need a C compiler and a BLAS library\n{p.stdout[-1500:]}{p.stderr[-500:]}")


def find_tests(root):
    top = root / "yalmip" / "dev" / "tests"
    for f in sorted(top.rglob("*.m")):
        name = str(f.relative_to(top).with_suffix(""))
        if not name.startswith("globlib") and "functiontests" in f.read_text(errors="replace"):
            FILES[name] = f
    return list(FILES)


def script_for(root, test):
    f = FILES[test]
    path = SOLVER.format(root=root) + f"addpath(genpath('{root}/yalmip'));\n"
    return path + package_tests.FUNCTION_TESTS.format(folder=f.parent, name=f.stem)


def checks_of(test, result, output):
    return package_tests.function_checks(FILES[test], result, output)


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["yalmip", "sedumi"], find_tests, script_for, "yalmip-tests.txt", prepare,
                                flags=("--error-prefix", "MATLAB"), checks_of=checks_of, timeout=2700))
