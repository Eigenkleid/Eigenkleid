#!/usr/bin/env python3
"""Local-only harness: run MATPOWER's own tests through the eigenkleid program.

Works on a copy of .external/matpower, which it fetches at the commit of packages.txt. The tests are those that test_matpower.m and test_most.m
name, without the ones for external solvers. When Ipopt is installed (pkg-config finds it), the runner also fetches
mexIPOPT, compiles its MEX function 'ipopt' in the copy with the 'mex' command of EigenKleid, and runs the tests of
MATPOWER's interface to it. Nothing of Ipopt or mexIPOPT becomes a part of EigenKleid. A test passes when MP-Test counts no failure and all planned checks ran; it
is skipped when no check ran, or when it needs the solver c3sopf, which is not part of MATPOWER. The release is R2025b,
because t_most_w_ds leaves quadprog out in R2026b for a fault of that release, and warnings have
names with MATLAB:, because the tests switch some off. A test
that passed in baseline/matpower-tests.txt and does not pass now is a regression.
"""
import re
import shlex
import shutil
import subprocess
import sys

import package_tests

# Solvers and extras that are not part of MATPOWER.
SOLVERS = re.compile("fmincon|minopf|tspopf|ipopt|knitro|bpmpd|clp|cplex|glpk|gurobi|highs|mosek|osqp|dc_ot|sdpopf|"
                     "insolvable|globalopt|pardiso")
LISTS = ["lib/t/test_matpower.m", "most/lib/t/test_most.m"]
FOLDERS = ["lib", "lib/t", "data", "mips/lib", "mips/lib/t", "mp-opt-model/lib", "mp-opt-model/lib/t", "mptest/lib",
           "mptest/lib/t", "most/lib", "most/lib/t", "most/examples"]

# The tests that need the MEX function; they do not count without it.
IPOPT_TESTS = re.compile("^t_opf_(dc_)?ipopt$")
IPOPT_FOLDER = "ipopt-mex"  # not ipopt: exist() would find the folder and not the function
IPOPT_FILES = ["src/ipopt.cc", "src/IpoptInterfaceCommon.cc", "src/IpoptInterfaceCommon.hh", "lib/ipopt_auxdata.m"]
COMPILE = """cd('{folder}');
try, mex('CXXFLAGS=$CXXFLAGS -w', {flags}); disp('@DONE'); catch e, disp(e.message); end
"""

SCRIPT = """addpath({paths});
global t_num_of_tests t_counter t_ok_cnt t_not_ok_cnt t_skip_cnt
try
  {name}(1);
  if t_not_ok_cnt == 0 && t_counter == t_num_of_tests && t_ok_cnt + t_skip_cnt == t_counter
    if t_ok_cnt, disp('@PASS'); else, disp('@SKIP'); end
  else
    fprintf('@FAIL %d of %d checks, %d planned\\n', t_not_ok_cnt, t_counter, t_num_of_tests);
  end
"""


def ipopt_flags():
    """The compiler and linker flags of an installed Ipopt, or None."""
    if not shutil.which("pkg-config"):
        return None
    p = subprocess.run(["pkg-config", "--cflags", "--libs", "ipopt"], capture_output=True, text=True)
    return shlex.split(p.stdout) if p.returncode == 0 else None


def options(ap):
    ap.add_argument("--no-ipopt", action="store_true", help="do not use an installed Ipopt")


def compile_ipopt(root, args, program):
    flags = None if args.no_ipopt else ipopt_flags()
    if flags is None:
        print("without Ipopt")
        return
    package_tests.run_external.fetch(["mexipopt"], package_tests.EXTERNAL)
    folder = root / IPOPT_FOLDER
    folder.mkdir()
    for name in IPOPT_FILES:
        shutil.copy(package_tests.EXTERNAL / "mexipopt" / "toolbox" / name, folder)
    # The libraries come after the sources that use them.
    first = [f for f in flags if not f.startswith("-l")]
    words = first + ["ipopt.cc", "IpoptInterfaceCommon.cc"] + [f for f in flags if f.startswith("-l")]
    script = root / "compile_ipopt.m"
    script.write_text(COMPILE.format(folder=folder, flags=", ".join(f"'{w}'" for w in words)))
    out = subprocess.run([program, str(script)], capture_output=True, text=True, errors="replace")
    if "@DONE" in out.stdout and has_ipopt(root):
        print("with Ipopt: the MEX function is compiled")
    else:
        shutil.rmtree(folder)
        print(f"without Ipopt: its MEX function cannot be compiled:\n{(out.stdout + out.stderr)[-1500:]}")


def has_ipopt(root):
    return any((root / IPOPT_FOLDER).glob("ipopt.mex*"))


def find_tests(root):
    names = []
    for path in LISTS:
        names += re.findall(r"^\s*tests\{end\+1\} = '(\w+)'", (root / "matpower" / path).read_text(), re.M)
    ipopt = has_ipopt(root)
    return sorted({n for n in names if (ipopt if IPOPT_TESTS.search(n) else not SOLVERS.search(n))})


def needs_c3sopf(root, test):
    files = [root / "matpower" / f / f"{test}.m" for f in FOLDERS]
    option = re.compile(r"^[^%\n]*mpoption\(.*'sopf\.", re.M)
    return any(option.search(f.read_text(errors="replace")) for f in files if f.exists())


def script_for(root, test):
    if needs_c3sopf(root, test):
        return "disp('@SKIP');\n"
    folders = [root / "matpower" / f for f in FOLDERS] + ([root / IPOPT_FOLDER] if has_ipopt(root) else [])
    paths = ", ".join(f"'{f}'" for f in folders)
    return SCRIPT.format(paths=paths, name=test) + package_tests.CATCH


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["matpower"], find_tests, script_for, "matpower-tests.txt", compile_ipopt,
                                options, optional=IPOPT_TESTS, flags=("--release", "R2025b", "--error-prefix", "MATLAB")))
