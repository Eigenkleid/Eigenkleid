#!/usr/bin/env python3
"""Local-only harness: run the tests of Pulseq through the eigenkleid program.

Works on a copy of .external/pulseq, which it fetches at the commit of packages.txt. Each test file is one test, and each
test function counts too, named <file>/<function>; the tests of a class with parameters have the values in their names. A
test that passed in baseline/pulseq-tests.txt and does not pass now is a regression.
testDemoSeq runs all demonstration sequences and needs about 12 minutes; the other tests need less than a minute.
"""
import sys

import package_tests

FILES = {}


def find_tests(root):
    FILES.update((f.stem, f) for f in sorted((root / "pulseq" / "tests").glob("test*.m")))
    return list(FILES)


def script_for(root, test):
    return f"addpath(genpath('{root}/pulseq/matlab'));\n" + package_tests.FUNCTION_TESTS.format(
        folder=root / "pulseq" / "tests", name=test)


def checks_of(test, result, output):
    return package_tests.function_checks(FILES[test], result, output)


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["pulseq"], find_tests, script_for, "pulseq-tests.txt", checks_of=checks_of,
                                timeout=900))
