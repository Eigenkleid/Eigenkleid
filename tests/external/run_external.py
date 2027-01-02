#!/usr/bin/env python3
"""Local-only regression test: parse large open-source MATLAB packages and compare with recorded baselines.

Packages are shallow clones at the commits pinned in packages.txt, kept in .external/ (or $EIGENKLEID_EXTERNAL_DIR).
A file that parsed in the baseline but fails now is a regression. Files with a MathWorks copyright are skipped.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
BASELINE = HERE / "baseline"


# The variables from before the project was renamed. Without this, a runner would fetch all packages again.
for _name in ("EXTERNAL_DIR", "SUITES_DIR"):
    if os.environ.get("EIGENLAB_" + _name) and not os.environ.get("EIGENKLEID_" + _name):  # old-name
        sys.exit(f"EIGENLAB_{_name} is not used any more; set EIGENKLEID_{_name}")  # old-name


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, text=True, **kw)


# The temporary folders of all runners start with this and the number of the process, so that clean.py finds them.
PREFIX = "eigenkleid-external-"


def workspace():
    """A temporary folder that is removed at the end of the with statement."""
    return tempfile.TemporaryDirectory(prefix=f"{PREFIX}{os.getpid()}-")


def read_packages():
    pkgs = []
    for line in (HERE / "packages.txt").read_text().splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        f = line.split()
        pkgs.append({"name": f[0], "url": f[1], "commit": f[2], "subdir": f[3] if len(f) > 3 else ""})
    return pkgs


def write_pins(pins):
    out = []
    for line in (HERE / "packages.txt").read_text().splitlines():
        f = line.split()
        if f and not f[0].startswith("#") and f[0] in pins:
            line = line.replace(f[2], pins[f[0]])
        out.append(line)
    (HERE / "packages.txt").write_text("\n".join(out) + "\n")


def checkout(path, url, commit):
    if not (path / ".git").exists():
        path.mkdir(parents=True, exist_ok=True)
        run(["git", "-C", str(path), "init", "-q"])
        run(["git", "-C", str(path), "remote", "add", "origin", url])
    head = subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"], text=True, capture_output=True).stdout.strip()
    if head != commit:
        print(f"  fetching {url} @ {commit[:10]}", flush=True)
        run(["git", "-C", str(path), "fetch", "-q", "--depth", "1", "origin", commit])
        run(["git", "-C", str(path), "checkout", "-q", "--force", "FETCH_HEAD"])


def read_suites():
    """The name, the address and the commit of each suite in suites.txt."""
    lines = [line.split("#", 1)[0].split() for line in (HERE / "suites.txt").read_text().splitlines()]
    return [f for f in lines if f]


def suites_folder(external):
    """The folder of the Octave and RunMat repositories: beside the package folder, so that no search of it finds them."""
    own = os.environ.get("EIGENKLEID_SUITES_DIR")
    external = Path(external).resolve()
    return Path(own).resolve() if own else external.with_name(external.name + "-suites")


def is_clone(path, url):
    """Whether path is a folder with a clone of url, and not a symbolic link."""
    if path.is_symlink() or not (path / ".git").is_dir():
        return False
    origin = subprocess.run(["git", "-C", str(path), "remote", "get-url", "origin"], text=True, capture_output=True)
    return origin.stdout.strip() == url


def checkout_suite(name, url, commit, external):
    """The clone of a suite at its commit. A clone that an older version of this tool left in the package folder moves."""
    old, root = Path(external).resolve() / name, suites_folder(external) / name
    if root.resolve().is_relative_to(Path(external).resolve()):
        raise SystemExit("the folder of the suites must not be in the package folder; see EIGENKLEID_SUITES_DIR")
    root.parent.mkdir(parents=True, exist_ok=True)
    (root.parent / "DO-NOT-READ.txt").write_text(NOTICE)
    if is_clone(old, url):
        if not root.exists():
            print(f"  moving {old} to {root}", flush=True)
            shutil.move(str(old), str(root))
        else:
            print(f"  removing {old}, a second clone of {root}", flush=True)
            shutil.rmtree(old)
    elif old.exists():
        print(f"  {old} is not a clone of {url}, so it stays; nothing uses it", flush=True)
    checkout(root, url, commit)
    return root


NOTICE = """The source code of GNU Octave and RunMat. Nobody who works on Eigenkleid, person or program, opens or searches
these files: see CLAUDE.md. Only tests/external/run_suites.py reads them, to extract the test cases. It writes the cases to
octave-cases.txt and runmat-cases.txt in the package folder; read them there.
"""


def fetch(names, workdir):
    """Clone or update the named packages of packages.txt at their pinned commits."""
    for p in read_packages():
        if p["name"] in names:
            checkout(Path(workdir) / p["name"], p["url"], p["commit"])


def fetch_large_files(path):
    """Replace the pointers of Git LFS in a clone with their files. Returns whether all files are there."""
    find = ["git", "-C", str(path), "grep", "-lI", "^version https://git-lfs.github.com/spec/"]
    pointers = subprocess.run(find, text=True, capture_output=True).stdout.splitlines()
    if not pointers:
        return True
    if not shutil.which("git-lfs"):
        print(f"  git-lfs is not installed: {len(pointers)} files of {path.name} are only pointers to their data", flush=True)
        return False
    print(f"  fetching {len(pointers)} large files of {path.name} with git-lfs", flush=True)
    with tempfile.TemporaryDirectory() as hooks:  # git-lfs writes hooks, which fail later when it is not installed
        config = [f"core.hooksPath={hooks}", "filter.lfs.smudge=git-lfs smudge -- %f", "filter.lfs.required=true",
                  "filter.lfs.clean=git-lfs clean -- %f", "filter.lfs.process=git-lfs filter-process"]
        run(["git", "-C", str(path), *(w for c in config for w in ("-c", c)), "lfs", "pull"], stdout=subprocess.DEVNULL)
    return True


def build_parsefiles(workdir):
    build = workdir / "build"
    run(["cmake", "-S", str(REPO), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release", "-DEIGENKLEID_BUILD_CLI=OFF"],
        stdout=subprocess.DEVNULL)
    run(["cmake", "--build", str(build), "--target", "ParseFiles", "-j"], stdout=subprocess.DEVNULL)
    return build / "tests" / "ParseFiles"


def parse_package(tool, root, target):
    p = subprocess.run([str(tool), "--skip-mathworks", "--root", str(root), str(target)], text=True,
                       capture_output=True, errors="replace")
    summary = [l for l in p.stdout.splitlines() if l.startswith("# files=")]
    if p.returncode not in (0, 1) or not summary:
        t = subprocess.run([str(tool), "--trace", "--skip-mathworks", "--root", str(root), str(target)], text=True,
                           capture_output=True, errors="replace")
        last = [l for l in t.stderr.splitlines() if l.startswith("parsing ")]
        return None, f"parser crashed (exit {p.returncode}) at {last[-1][8:] if last else '?'}"
    fails = {}
    for line in p.stdout.splitlines():
        if line.startswith("FAIL\t"):
            _, path, where, msg = line.split("\t", 3)
            fails[path] = f"{where}\t{msg}"
    stats = dict(kv.split("=") for kv in summary[0][2:].split())
    return fails, stats


def read_baseline(name):
    f = BASELINE / f"{name}.txt"
    if not f.exists():
        return None
    out = {}
    for line in f.read_text().splitlines():
        if line and not line.startswith("#"):
            path, rest = line.split("\t", 1)
            out[path] = rest
    return out


def write_baseline(name, commit, fails):
    lines = [f"# Expected parse failures of {name} @ {commit}", "# path<TAB>line:col<TAB>message"]
    lines += [f"{p}\t{fails[p]}" for p in sorted(fails)]
    (BASELINE / f"{name}.txt").write_text("\n".join(lines) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", help="comma-separated package names")
    ap.add_argument("--dir", default=os.environ.get("EIGENKLEID_EXTERNAL_DIR", str(REPO / ".external")),
                    help="where packages and the tool build are kept (default: .external)")
    ap.add_argument("--parsefiles", help="use this ParseFiles binary instead of building one")
    ap.add_argument("--accept", action="store_true", help="record the current results as the new baselines")
    ap.add_argument("--update", action="store_true", help="move the pins in packages.txt to each package's latest commit")
    ap.add_argument("-v", "--verbose", action="store_true", help="list every new, fixed and changed failure")
    args = ap.parse_args()

    work = Path(args.dir)
    pkgs = read_packages()
    if args.only:
        names = set(args.only.split(","))
        unknown = names - {p["name"] for p in pkgs}
        if unknown:
            sys.exit(f"unknown package(s): {', '.join(sorted(unknown))}")
        pkgs = [p for p in pkgs if p["name"] in names]
    if args.update:
        for p in pkgs:
            p["commit"] = run(["git", "ls-remote", p["url"], "HEAD"], capture_output=True).stdout.split()[0]
            print(f"{p['name']}: {p['commit']}")
        write_pins({p["name"]: p["commit"] for p in pkgs})

    tool = Path(args.parsefiles) if args.parsefiles else build_parsefiles(work)
    regressions = 0
    rows = []
    for p in pkgs:
        print(f"{p['name']}:", flush=True)
        root = work / p["name"]
        checkout(root, p["url"], p["commit"])
        fails, stats = parse_package(tool, root, root / p["subdir"])
        if fails is None:
            print(f"  REGRESSION: {stats}")
            regressions += 1
            rows.append((p["name"], "-", "-", "-", "-", "-", "-", "-", "CRASH"))
            continue
        base = read_baseline(p["name"])
        if args.accept or base is None:
            write_baseline(p["name"], p["commit"], fails)
            note = "baseline written" if base is None else "baseline accepted"
            new, fixed = [], []
        else:
            new = sorted(set(fails) - set(base))
            fixed = sorted(set(base) - set(fails))
            changed = sorted(k for k in set(fails) & set(base) if fails[k] != base[k])
            note = "ok" if not new else "REGRESSION"
            for path in new if args.verbose or len(new) <= 20 else new[:20]:
                print(f"  new failure: {path}\t{fails[path]}")
            if len(new) > 20 and not args.verbose:
                print(f"  ... {len(new) - 20} more (use -v)")
            if args.verbose:
                for path in fixed:
                    print(f"  fixed: {path}")
                for path in changed:
                    print(f"  changed: {path}\t{base[path]}  ->  {fails[path]}")
            if fixed:
                print(f"  {len(fixed)} baseline failure(s) now parse; record with --accept")
            regressions += bool(new)
        rows.append((p["name"], stats["files"], stats["skipped"], stats["failed"],
                     str(len(base)) if base is not None else "-", str(len(new)), str(len(fixed)),
                     f"{float(stats['seconds']):.2f}", note))

    print()
    head = ("package", "files", "skipped", "failed", "baseline", "new", "fixed", "seconds", "")
    widths = [max(len(str(r[i])) for r in [head, *rows]) for i in range(len(head))]
    for r in [head, *rows]:
        print("  ".join(str(c).ljust(w) for c, w in zip(r, widths)).rstrip())
    return 1 if regressions else 0


if __name__ == "__main__":
    sys.exit(main())
