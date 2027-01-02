#!/usr/bin/env python3
"""Local-only harness: run the tests of JSONLab through the eigenkleid program.

Works on a copy of .external/jsonlab, which it fetches at the commit of packages.txt. The tests are the groups of
run_jsonlab_test.m, run_jnifty_test.m and run_jsonlab_unit_test.m and the fuzz test. A group passes when it runs to its
end without a failed check. Each check that reports a result counts too, named <group>/<check>; the checks after an error
do not run, so the total grows when an error is corrected. JSONLab has no base64 encoder of its own: without Java it uses
ZMat (GPL-3.0), which users of JSONLab install too. The runner compiles the MEX function of ZMat in a copy with the
'mex' command of Eigenkleid, with zstd and blosc2, whose sources ZMat has; when that fails, it uses the script of ZMat,
which leaves both out. Nothing of ZMat becomes a part of Eigenkleid. A test that passed in baseline/jsonlab-tests.txt and does not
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


# JSONLab calls 'half', a function that no program here has, and takes the error as a pass.
EXPECTED = {"SoA rare columns: Undefined function or variable 'half'"}
# Groups that read a file which another group writes: that one runs first, and its checks do not count again.
FIRST = {"nifti/bigendian": "roundtrip"}

# The assembler files of zstd and the parts of blosc2 for one kind of processor are left out.
BUILD_ZMAT = """cd('{root}/zmat/src'); b = 'blosc2/'; z = [b 'internal-complibs/zstd/']; q = char(39); f = {{'zmatlib.c'}};
d = [{{'miniz/', 'lz4/', 'easylzma/', 'easylzma/pavlov/'}}, strcat(z, {{'common/', 'compress/', 'decompress/', 'dictBuilder/'}}), [b 'blosc/']];
for k = 1:numel(d), e = dir([d{{k}} '*.c']); f = [f, strcat(d{{k}}, {{e.name}})]; end
f = f(cellfun(@isempty, regexp(f, 'altivec|avx2|neon|sse2', 'once')));
inc = sprintf(' -I%s', '../include', d{{:}}, z(1:end-1), [b 'include']);
flags = ['CFLAGS=' q '-O2 -fPIC -DNO_ZLIB -D_LARGEFILE64_SOURCE=1 -DZSTD_DISABLE_ASM -DHAVE_ZSTD' inc q];
try
  for k = 1:numel(f), evalc(['mex ' flags ' -c ' f{{k}}]); end
  [~, n] = cellfun(@fileparts, f, 'UniformOutput', false);
  evalc(['mex zmat.cpp' inc ' -output ../zipmat' sprintf(' %s.o', n{{:}}) ' -lpthread -ldl']);
  addpath('{root}/zmat'); zmat(uint8(1:9), 1, 'zstd'); disp('with zstd and blosc2');
catch e
  disp(e.message); try, evalc('compilezmat'); catch e, disp(e.message); end
end
"""


def prepare(root, args, program):
    script = root / "build_zmat.m"
    script.write_text(BUILD_ZMAT.format(root=root))
    p = subprocess.run([program, str(script)], capture_output=True, text=True, timeout=900, cwd=root)
    built = list((root / "zmat").glob("zipmat.mexel"))
    codecs = "with" if "with zstd and blosc2" in p.stdout else "without"
    print(f"with ZMat: the MEX function is compiled {codecs} zstd and blosc2" if built else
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
    names = ", ".join(f"'{g}'" for g in (FIRST.get(test), group) if g)
    call = "r = test_jsonlab_fuzz('iterations', 20); assert(r.failed == 0 && r.errors == 0 && r.passed > 0, 'the fuzz test failed')" if test == "fuzz" else f"{RUNNERS[kind]}({{{names}}})"
    return SCRIPT.format(root=root, call=call) + package_tests.CATCH


def checks_of(test, result, output):
    """The results of the checks by name; a name that occurs more than once passes when all of them pass.

    A check that expects an error has the text of the error in its name. The text is removed, because it can change, and
    an error that only says that a function is missing is not a pass."""
    if test == "fuzz":
        return result, {}
    if test in FIRST:  # the title of a group is between two lines
        output = re.split(r"^=+\nTest .*\n=+$", output, flags=re.M)[-1]
    checks = {}
    for ok, bad in re.findall(r"^(?:Testing |  )(\S.*): ok$|^Warning: Test (.*?): failed", output, re.M):
        name = " ".join((ok or bad).split())
        bad = bad or ("Undefined function or variable" in name and name not in EXPECTED)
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
