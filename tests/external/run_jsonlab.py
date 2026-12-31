#!/usr/bin/env python3
"""Local-only harness: run the tests of JSONLab through the eigenkleid program.

Works on a copy of .external/jsonlab, which it fetches at the commit of packages.txt. The tests are the groups of
run_jsonlab_test.m, run_jnifty_test.m and run_jsonlab_unit_test.m and the fuzz test. A group passes when it runs to its
end without a failed check. Each check that reports a result counts too, named <group>/<check>; the checks after an error
do not run, so the total grows when an error is corrected. JSONLab has no base64 encoder of its own: without Java it uses
ZMat (GPL-3.0), which users of JSONLab install too. The runner compiles the MEX function of ZMat in a copy, with the
script of ZMat and the 'mex' command of Eigenkleid. Nothing of ZMat becomes a part of Eigenkleid. A test that passed in baseline/jsonlab-tests.txt and does not
pass now is a regression.
"""
import re
import subprocess
import sys

import package_tests

RUNNERS = {"main": "run_jsonlab_test", "nifti": "run_jnifty_test", "units": "run_jsonlab_unit_test"}

SCRIPT = """addpath('{root}/zmat'); addpath('{root}/jsonlab'); cd('{root}/jsonlab/test');
try
  {call};
  fprintf('\\n@PASS\\n');
"""


BUILD_ZMAT = """cd('{root}/zmat/src');
try, evalc('compilezmat'); catch e, disp(e.message); end
"""


def prepare(root, args, program):
    script = root / "build_zmat.m"
    script.write_text(BUILD_ZMAT.format(root=root))
    p = subprocess.run([program, str(script)], capture_output=True, text=True, timeout=900, cwd=root)
    built = list((root / "zmat").glob("zipmat.mexel"))
    print("with ZMat: the MEX function is compiled" if built else
          f"without ZMat: its MEX function is not compiled\n{p.stdout[-500:]}{p.stderr[-500:]}")


def find_tests(root):
    folder = root / "jsonlab" / "test"
    names = []
    for kind, file in RUNNERS.items():
        groups = re.findall(r"^if \(ismember\('(\w+)', tests\)", (folder / f"{file}.m").read_text(), re.M)
        names += [f"{kind}/{g}" for g in dict.fromkeys(groups) if g not in RUNNERS]
    return names + ["fuzz"]


def script_for(root, test):
    kind, _, group = test.partition("/")
    call = "r = test_jsonlab_fuzz('iterations', 20); assert(r.failed == 0 && r.errors == 0 && r.passed > 0, 'the fuzz test failed')" if test == "fuzz" else f"{RUNNERS[kind]}({{'{group}'}})"
    return SCRIPT.format(root=root, call=call) + package_tests.CATCH


def checks_of(test, result, output):
    """The results of the checks by name; a name that occurs more than once passes when all of them pass.

    A check that expects an error has the text of the error in its name. The text is removed, because it can change, and
    an error that only says that a function is missing is not a pass."""
    if test == "fuzz":
        return result, {}
    checks = {}
    for ok, bad in re.findall(r"^(?:Testing |  )(\S.*): ok$|^Warning: Test (.*?): failed", output, re.M):
        name = " ".join((ok or bad).split())
        bad = bad or "Undefined function or variable" in name
        name = re.sub(r"^((?:jdatadecode|load(?:yaml|bj|json|msgpack)) .*?): .*", r"\1", name)
        name = re.sub(r" \(\d+ values, \d+ errors, [\d.]+s\)$", "", name)  # the counts and times of the fuzz tests
        if bad or name not in checks:
            checks[name] = "FAIL" if bad else "PASS"
    failed = sum(r != "PASS" for r in checks.values())
    if result == "PASS" and (failed or not checks):
        result = f"FAIL {failed} of {len(checks)} checks" if checks else "ERR no check ran"
    return result, checks


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["jsonlab", "zmat"], find_tests, script_for, "jsonlab-tests.txt",
                                prepare=prepare, checks_of=checks_of))
