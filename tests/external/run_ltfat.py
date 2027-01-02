#!/usr/bin/env python3
"""Local-only harness: run the tests of LTFAT through the eigenkleid program, without and with its MEX files.

Works on copies of .external/ltfat, which it fetches at the commit of packages.txt. The tests are those that test_all_ltfat.m runs by default,
named <m or mex>/<double or single>/<test>. For the mex tests, 'make' builds the C library of LTFAT and the 'mex' command
of eigenkleid compiles the interface files; this needs FFTW in double and single precision. A test passes when it reports
no failure. A test without MEX files is not applicable when its function exists only as a MEX file. UNLocBoX goes to
thirdparty/unlocbox, where LTFAT has it as a submodule. A test that passed in baseline/ltfat-tests.txt and does not pass
now is a regression.
"""
import pathlib
import re
import shutil
import subprocess
import sys

import package_tests

SCRIPT = """addpath('{root}'); ltfatstart(0); addpath('{root}/testing'); cd('{root}/testing');
global LTFAT_TEST_TYPE, LTFAT_TEST_TYPE = '{precision}';
try
  n = test_{name}();
  if n == 0, disp('@PASS'); else, disp(['@FAIL ' num2str(n) ' checks']); end
"""

COMPILE = """cd('{root}/mex'); failed = 0;
for f = {{{files}}}
  try
    mex('CFLAGS=$CFLAGS -w', '-DLTFAT_LARGEARRAYS', ...
        '-I../libltfat/modules/libltfat/include', '-I{fftw}/include', '-L{fftw}/lib', [f{{1}} '.c'], ...
        '../libltfat/build/libltfat.a', '-lfftw3', '-lfftw3f', '-lmwblas', '-lmwlapack');
  catch e
    failed = failed + 1; disp(['@BAD ' f{{1}} ': ' e.message]);
  end
end
fprintf('@DONE %d\\n', failed);
"""


def options(ap):
    ap.add_argument("--no-mex", action="store_true", help="only the tests without MEX files")
    ap.add_argument("--fftw", help="installation prefix of FFTW")


def prepare(root, args, program):
    box = root / "ltfat" / "thirdparty" / "unlocbox"
    shutil.rmtree(box, ignore_errors=True)
    (root / "unlocbox").rename(box)
    compile_mex(root, args, program)


def compile_mex(root, args, program):
    if args.no_mex:
        if args.accept:
            sys.exit("--accept needs the tests with MEX files too")
        args.pattern = f"^m/.*(?:{args.pattern})"
        return
    prefixes = [args.fftw] if args.fftw else ["/opt/homebrew", "/usr/local", "/usr"]
    fftw = next((p for p in prefixes if pathlib.Path(p, "include", "fftw3.h").exists()), None)
    if not fftw:
        sys.exit("FFTW is not found; give --fftw PREFIX, or --no-mex")
    copy = root / "ltfat-mex"
    subprocess.run(["cp", "-R", str(root / "ltfat"), str(copy)], check=True)
    # The library and the MEX files must agree on LTFAT_LARGEARRAYS, which sets the size of the integers.
    made = subprocess.run(["make", "-C", str(copy / "libltfat"), "static", "-j", str(args.jobs),
                           f"OPTCFLAGS=-I{fftw}/include -DLTFAT_LARGEARRAYS"], capture_output=True, text=True)
    if made.returncode:
        sys.exit(f"the C library of LTFAT cannot be built:\n{made.stderr[-2000:]}")
    # The last name of a list has no backslash after it.
    names = re.findall(r"^\s+(\w+)\s*(?:\\|$)", (copy / "mex" / "filedefs.mk").read_text(), re.M)
    names = [n for n in names if (copy / "mex" / f"{n}.c").exists() and n != "block_interface"]
    script = root / "compile_ltfat.m"
    script.write_text(COMPILE.format(root=copy, fftw=fftw, files=", ".join(f"'{n}'" for n in names)))
    out = subprocess.run([program, str(script)], capture_output=True, text=True)
    failed = re.findall(r"^@BAD (.*)", out.stdout, re.M)
    if "@DONE" not in out.stdout:
        sys.exit(f"the MEX files cannot be compiled:\n{(out.stdout + out.stderr)[-2000:]}")
    print(f"MEX files: {len(names) - len(failed)} of {len(names)} compiled")
    for f in failed:
        print(f"  {f}")


def find_tests(root):
    text = (root / "ltfat" / "testing" / "test_all_ltfat.m").read_text()
    text = "\n".join(l for l in text.splitlines() if not l.lstrip().startswith("%"))
    names = [re.findall(r"'(\w+)'", re.search(start + r"\s*=\s*\{(.*?)\}", text, re.S)[1])
             for start in (r"tests_todo", r"definput\.keyvals\.ignore")]
    ignored = {re.sub("^test_", "", n) for n in names[1]}
    todo = sorted({n for n in names[0] if n not in ignored and (root / "ltfat" / "testing" / f"test_{n}.m").exists()})
    kinds = ["m", "mex"] if (root / "ltfat-mex").is_dir() else ["m"]
    return [f"{k}/{p}/{n}" for k in kinds for p in ("double", "single") for n in todo]


def script_for(root, test):
    kind, precision, name = test.split("/")
    copy = root / ("ltfat" if kind == "m" else "ltfat-mex")
    return SCRIPT.format(root=copy, precision=precision, name=name) + package_tests.CATCH


def checks_of(test, result, output):
    """Marks the tests without MEX files that end at a function without a version in the math language."""
    missing = re.search(r"needs to be compiled|MEX/OCT file is missing|Undefined function or variable '(comp_\w+)'", result)
    if test.startswith("m/") and result.startswith("ERR") and missing:
        name, folder = missing[1], package_tests.EXTERNAL / "ltfat"
        if not name or ((folder / "mex" / f"{name}.c").exists() and not (folder / "comp" / f"{name}.m").exists()):
            return "NA " + result[4:], {}
    return result, {}


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["ltfat", "unlocbox"], find_tests, script_for, "ltfat-tests.txt", prepare, options,
                                checks_of=checks_of))
