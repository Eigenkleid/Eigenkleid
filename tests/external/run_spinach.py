#!/usr/bin/env python3
"""Local-only harness: run Spinach's own regression tests through the eigenkleid program.

Works on a copy of .external/spinach, which it fetches at the commit of packages.txt, without the cache files that the program cannot read:
those of version 7.3 need a build with the HDF5 library. Compiles Spinach's MEX functions in the copy. A test that
passed in baseline/spinach-tests.txt and does not pass now is a regression.
"""
import argparse
import collections
import os
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys

os.environ["EIGENKLEID_AUDIO"] = "none"  # a test must not make a sound
os.environ["EIGENKLEID_NETWORK"] = "none"  # and must not reach the internet
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import limited  # noqa: E402
import run_external  # noqa: E402

ROOT = HERE.parent.parent
BASELINE = HERE / "baseline" / "spinach-tests.txt"

SCRIPT = """R = '{root}';
for d = {{'etc', 'experiments', 'interfaces', 'kernel'}}, addpath(genpath([R '/' d{{1}}])); end
addpath([R '/tests']); addpath([R '/tests/kernel']); addpath([R '/tests/interfaces']); addpath([R '/tests/lib']);
try
  r = {name}(); if isempty(r.failures), disp('@PASS'); else, disp(['@FAIL ' r.failures{{1}}]); end
catch e
  q = '';
  for k = 1:min(2, numel(e.stack)), [~, w] = fileparts(e.stack(k).file); q = [q ' < ' w ':' num2str(e.stack(k).line)]; end
  disp(['@ERR ' strrep(e.message, newline, ' ') q]);
end
"""

# The CUDA product comes last in compile_mex; its compiler does not exist here.
SETUP = """R = '{root}';
files = dir([R '/kernel/cache/*.mat']);
for k = 1:numel(files)
  file = [R '/kernel/cache/' files(k).name];
  try, q = load(file); catch, delete(file); end
end
addpath([R '/etc/mex']);
try, compile_mex(); catch e, disp(e.message); end
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("eigenkleid", help="the eigenkleid program (use a Release build)")
    ap.add_argument("--pattern", default="", help="only tests whose name matches this regular expression")
    ap.add_argument("--timeout", type=int, default=60, help="seconds per test")
    ap.add_argument("--jobs", type=int, default=6)
    limited.add_options(ap)
    ap.add_argument("--accept", action="store_true", help="record the current passes as the new baseline")
    args = ap.parse_args()
    external = pathlib.Path(os.environ.get("EIGENKLEID_EXTERNAL_DIR", ROOT / ".external"))
    run_external.fetch(["spinach"], external)
    source = external / "spinach"
    program = str(pathlib.Path(args.eigenkleid).resolve())
    with run_external.workspace() as tmp:
        # dir gives folders without symbolic links, and the check of the path compares them with those of which.
        root = pathlib.Path(tmp).resolve() / "spinach"
        shutil.copytree(source, root, copy_function=limited.copy_new, ignore=shutil.ignore_patterns(".git"))
        setup = pathlib.Path(tmp) / "setup.m"
        setup.write_text(SETUP.format(root=root))
        subprocess.run([program, str(setup)], capture_output=True, timeout=600, cwd=tmp)
        for name in ("spsortrows", "spunicols"):
            if not list((root / "kernel" / "indexing").glob(name + ".mexel")):
                print(f"warning: the MEX function {name} was not compiled")
        tests = [t for sub in ("kernel", "interfaces") for t in sorted((root / "tests" / sub).glob("test_*.m"))]
        # Spinach marks benchmarks that a person starts with arguments as manual.
        tests = [t.stem for t in tests if re.search(args.pattern, t.stem)
                 and not t.read_text(errors="replace").startswith("% Test: manual")]

        # Some tests compare names of errors that start with MATLAB:.
        usage = subprocess.run([program, "--help"], capture_output=True, text=True, errors="replace")
        prefix = ["--error-prefix", "MATLAB"] if "--error-prefix" in usage.stdout + usage.stderr else []

        def run(name):
            script = pathlib.Path(tmp) / f"run_{name}.m"
            script.write_text(SCRIPT.format(root=root, name=name))
            try:
                p = limited.run([program, *prefix, str(script)], args.memory, timeout=args.timeout, cwd=tmp)
            except subprocess.TimeoutExpired:
                return name, "TIMEOUT"
            if p.over_memory:
                return name, "ERR memory limit"
            found = re.findall(r"@(PASS|FAIL.*|ERR.*)", p.stdout)
            return name, found[-1] if found else f"CRASH (exit {p.returncode}) {p.stderr[-200:]}"

        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            results = dict(pool.map(run, tests))
    print(dict(collections.Counter(r.split()[0] for r in results.values())))
    reasons = collections.Counter(re.sub(r" < .*", "", r)[:120] for r in results.values() if r != "PASS")
    for reason, n in reasons.most_common(40):
        print(f"  {n:4} {reason}")
    passed = sorted(n for n, r in results.items() if r == "PASS")
    if args.accept:
        BASELINE.write_text("\n".join(passed) + "\n")
        print(f"baseline accepted: {len(passed)} passing tests")
        return 0
    base = set(BASELINE.read_text().split()) if BASELINE.exists() else set()
    lost = [n for n in sorted(base) if n in results and results[n] != "PASS"]
    print(f"baseline {len(base)}: {len(lost)} regressions, {len(set(passed) - base)} new passes")
    for n in lost:
        print(f"  REGRESSION {n}: {results[n]}")
    return 1 if lost else 0


if __name__ == "__main__":
    sys.exit(main())
