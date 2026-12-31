#!/usr/bin/env python3
"""Local-only harness: run the tests of the Robotics and Spatial Math toolboxes through the eigenkleid program.

Works on copies of .external/robotics, .external/spatialmath and .external/rtbcommon, which it fetches at the commits of
packages.txt, without the files with a MathWorks copyright. Each file of unit_test counts as one test, and each test
function counts too, named <toolbox>/<file>/<function>. A test that passed in baseline/robotics-tests.txt and does not
pass now is a regression. A file without a test function is a script, which passes when it runs to its end.
Checks that need a renderer are skipped.
"""
import sys

import package_tests

SCRIPT = """addpath(genpath('{root}/rtbcommon'), genpath('{root}/spatialmath'), '{root}/robotics');
addpath('{root}/robotics/models', '{root}/robotics/data', '{root}/robotics/simulink');
"""
FILES = {}
# These checks need images of a figure (print and getframe), and Eigenkleid has no renderer.
NEED_A_RENDERER = {"spatialmath/UtilityTest": ["Animate_folder_test", "Animate_gif_test"]}


def prepare(root, args, program):
    for f in ("robotics/sym2.m", "spatialmath/stlRead.m", "rtbcommon/stlRead.m"):  # these have a MathWorks copyright
        (root / f).unlink()


def find_tests(root):
    for package in ("spatialmath", "robotics"):
        for f in sorted((root / package / "unit_test").glob("*.m")):
            if f.stem.lower().endswith("test"):
                FILES[f"{package}/{f.stem}"] = f
    return list(FILES)


def script_for(root, test):
    f = FILES[test]
    if "function" not in f.read_text(errors="replace"):
        return SCRIPT.format(root=root) + f"cd('{f.parent}');\ntry\n  {f.stem}; disp('@PASS');\n" + package_tests.CATCH
    return SCRIPT.format(root=root) + package_tests.FUNCTION_TESTS.format(folder=f.parent, name=f.stem)


def checks_of(test, result, output):
    if "function" not in FILES[test].read_text(errors="replace"):
        return result, {}
    result, checks = package_tests.function_checks(FILES[test], result, output)
    for name in NEED_A_RENDERER.get(test, []):
        if "this needs a display" in checks.get(name, ""):
            checks[name] = "SKIP Eigenkleid has no renderer"
    return result, checks


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["robotics", "spatialmath", "rtbcommon"], find_tests, script_for,
                                "robotics-tests.txt", prepare, flags=("--error-prefix", "MATLAB"), checks_of=checks_of,
                                timeout=900))  # PlanTest takes 270 s
