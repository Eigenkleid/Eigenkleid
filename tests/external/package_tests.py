"""Shared part of the harnesses that run a package's own tests through the eigenkleid program, one process per test.

A test script prints '@PASS', '@SKIP', '@FAIL <text>' or '@ERR <text>'. A test that passed in the baseline and does not
pass now is a regression, except for the tests in known_failures.txt.
"""
import argparse
import collections
import concurrent.futures
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
os.environ["EIGENKLEID_AUDIO"] = "none"  # a test must not make a sound
os.environ["EIGENKLEID_NETWORK"] = "none"  # and must not reach the internet
sys.path.insert(0, str(HERE))
import limited  # noqa: E402
import run_external  # noqa: E402

EXTERNAL = pathlib.Path(os.environ.get("EIGENKLEID_EXTERNAL_DIR", HERE.parent.parent / ".external"))

# Reports an error with the two innermost stack frames.
CATCH = """catch e
  q = '';
  for k = 1:min(2, numel(e.stack)), [~, w] = fileparts(e.stack(k).file); q = [q ' < ' w ':' num2str(e.stack(k).line)]; end
  disp([newline '@ERR ' strrep(e.message, newline, ' ') q]);
end
"""


# Runs a file that returns a suite from functiontests, or a test class, and prints a line for each test.
FUNCTION_TESTS = """cd('{folder}');
try
  r = run({name});
  for k = 1:numel(r)
    [~, n] = fileparts(r(k).Name); d = r(k).Details.DiagnosticRecord; w = '';
    if ~isempty(d), w = [' ' regexprep(d(1).Report, '\\s+', ' ')]; end
    if r(k).Failed, s = 'FAIL'; elseif r(k).Incomplete, s = 'SKIP'; else, s = 'PASS'; w = ''; end
    fprintf('\\n@CHECK %s %s%s\\n', n, s, w);
  end
  if any([r.Failed]), fprintf('\\n@FAIL %d of %d tests\\n', nnz([r.Failed]), numel(r)); else, fprintf('\\n@PASS\\n'); end
""" + CATCH


def function_checks(file, result, output):
    """The results of the tests in a file that runs with FUNCTION_TESTS. When the file does not run to its end, the
    functions with the name of a test fail; the first function returns the suite when the file has no class."""
    checks = dict(re.findall(r"^@CHECK (\S+) (.*)", output, re.M))
    if not checks:
        text = file.read_text(errors="replace")
        names = re.findall(r"^\s*function\s+(?:[^=(\n]*=\s*)?(\w+)", text, re.M)
        first = 0 if text.lstrip().startswith("classdef") else 1
        checks = {n: "ERR did not complete" for n in names[first:] if re.match(r"test|.*test$", n, re.I)}
    return result, checks


def summary(name, passed, total, *more):
    """The line with the passes, the total and the percentage that every runner prints."""
    percent = f"{100 * passed / total:.1f}%" if total else "no cases"
    return "; ".join([f"{name}: {passed} of {total} pass ({percent})", *more])


def reason(result):
    return result.split()[0] if result.startswith(("FAIL", "SKIP")) else re.sub(r" < .*", "", result)[:120]


def known_failures(packages):
    """The tests of known_failures.txt that fail on this processor: {test: (reason, only on some processors)}."""
    machine = {"aarch64": "arm64", "amd64": "x86_64"}.get(platform.machine().lower(), platform.machine().lower())
    known = {}
    for line in (HERE / "known_failures.txt").read_text().splitlines():
        entry, _, why = line.partition("#")
        if entry.strip():
            package, *words = entry.split()
            machines = [w for w in words[1:] if w in ("x86_64", "arm64")]
            test = " ".join(w for w in words if w not in machines)  # the name of a check can have spaces
            if package in packages and (not machines or machine in machines):
                known[test] = why.strip(), bool(machines)
    return known


def main(doc, packages, find_tests, script_for, baseline, prepare=None, options=None, flags=(),
         checks_of=None, timeout=60, optional=None, large_files=None):
    """find_tests(root) gives test names, script_for(root, name) gives the program text of one test.
    flags are command line options for eigenkleid. checks_of(test, result, output) gives the final result of a test and a
    dictionary with the results of its single checks, which count in addition with the names <test>/<check>. A result
    'NA <reason>' is a test that cannot pass anywhere; it is shown, but not in the total. optional is a regular
    expression for tests that some computers cannot run: when one does not run, it is not a regression, and --accept
    keeps it in the baseline. large_files = (package, regular expression) names a package with files in Git LFS and the
    tests that pass only with them, which are left out when git-lfs is not installed."""
    ap = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("eigenkleid", help="the eigenkleid program (use a Release build)")
    ap.add_argument("--pattern", default="", help="only tests whose name matches this regular expression")
    ap.add_argument("--timeout", type=int, default=timeout, help="seconds per test")
    ap.add_argument("--jobs", type=int, default=6)
    limited.add_options(ap)
    ap.add_argument("--log", help="write the result and the time of each test to this file")
    ap.add_argument("--accept", action="store_true", help="record the current passes as the new baseline")
    if options:
        options(ap)
    args = ap.parse_args()
    if args.accept and args.pattern:
        ap.error("--accept needs a run of all tests, without --pattern")
    run_external.fetch(packages, EXTERNAL)
    no_data = None
    if large_files and not run_external.fetch_large_files(EXTERNAL / large_files[0]):
        no_data = optional = re.compile(large_files[1])
    program = str(pathlib.Path(args.eigenkleid).resolve())
    baseline = HERE / "baseline" / baseline
    with run_external.workspace() as tmp:
        root = pathlib.Path(tmp).resolve()
        for package in packages:
            shutil.copytree(EXTERNAL / package, root / package, copy_function=limited.copy_new,
                            ignore=shutil.ignore_patterns(".git", "docs"),
                            ignore_dangling_symlinks=True)
        if prepare:
            prepare(root, args, program)
        scripts = root / "scripts"
        scripts.mkdir()
        tests = [t for t in find_tests(root) if re.search(args.pattern, t)]
        if no_data:
            left_out = [t for t in tests if no_data.search(t)]
            tests = [t for t in tests if t not in left_out]
            print(f"  {len(left_out)} tests need these files and are left out", flush=True)

        def run(test):
            script = scripts / f"run_{re.sub('[^A-Za-z0-9]', '_', test)}.m"
            script.write_text(script_for(root, test))
            start = time.monotonic()
            try:
                p = limited.run([program, *flags, str(script)], args.memory, timeout=args.timeout, cwd=root)
            except subprocess.TimeoutExpired:
                return test, "TIMEOUT", time.monotonic() - start, {}
            if p.over_memory:
                return test, "ERR memory limit", time.monotonic() - start, {}
            found = re.findall(r"^@(PASS|SKIP|FAIL.*|ERR.*)", p.stdout, re.M)
            result = found[-1].strip() if found else f"CRASH (exit {p.returncode}) {p.stderr[-200:]}"
            checks = {}
            if checks_of:
                result, checks = checks_of(test, result, p.stdout + "\n" + p.stderr)
            return test, result, time.monotonic() - start, checks

        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            rows = []
            for test, result, seconds, checks in pool.map(run, tests):
                rows.append((test, result, seconds))
                rows += [(f"{test}/{name}", r, 0) for name, r in checks.items()]
    results = {t: r for t, r, _ in rows}
    if args.log:
        pathlib.Path(args.log).write_text("".join(f"{t}\t{s:.1f}\t{' '.join(r.split())}\n" for t, r, s in rows))
    counts = collections.Counter(r.split()[0] for r in results.values())
    print(dict(counts))
    others = f"{counts['SKIP']} skipped" + (f"; {counts['NA']} not applicable" if counts["NA"] else "")
    print(summary(", ".join(packages), counts["PASS"], len(results) - counts["SKIP"] - counts["NA"], others))
    for t in sorted(t for t, r in results.items() if r.startswith("NA ")):
        print(f"  NOT APPLICABLE {t}: {results[t][3:]}")
    reasons = collections.Counter(reason(r) for r in results.values() if r.split()[0] not in ("PASS", "SKIP", "NA"))
    for text, n in reasons.most_common(40):
        print(f"  {n:4} {text}")
    passed = sorted(t for t, r in results.items() if r == "PASS")
    base = set(baseline.read_text().splitlines()) if baseline.exists() else set()
    absent = {t for t in base if optional and optional.search(t) and t not in results}
    known = {t: k for t, k in known_failures(packages).items()
             if results.get(t, "").startswith(("PASS", "FAIL") if t in base else ("PASS", "FAIL", "ERR"))}
    for t in sorted(known):
        if results[t] == "PASS":
            print(f"  PASSES AGAIN {t}: remove it from known_failures.txt")
        else:
            print(f"  KNOWN FAILURE {t}: {results[t]} ({known[t][0]})")
    if args.accept:
        passed = sorted({*passed, *absent, *(t for t, (_, some) in known.items() if some and t in base)})
        baseline.write_text("".join(f"{t}\n" for t in passed))
        print(f"baseline accepted: {len(passed)} passing tests")
        return 0
    lost = [t for t in sorted(base - absent)
            if re.search(args.pattern, t) and results.get(t) != "PASS" and t not in known]
    print(f"baseline {len(base)}: {len(lost)} regressions, {len(set(passed) - base)} new passes")
    for t in lost:
        print(f"  REGRESSION {t}: {results.get(t, 'missing')}")
    return 1 if lost else 0
