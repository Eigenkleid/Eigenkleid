#!/usr/bin/env python3
"""Remove what the runners in this folder build or leave behind.

  clean.py --dry-run     show what would be removed, with the sizes
  clean.py               remove it
  clean.py --packages    remove also the fetched packages and suites; the next run downloads them again

It removes the build of ParseFiles and SuiteRunner in the external folder, and the temporary folders that a stopped run of
the runners or of the fuzz target left. Those of the runners hold the copies of the packages with their compiled MEX files
and libraries. The folder of a run that still works stays. A file written with --log has the name that you gave it, and
stays too.

A runner that was killed can leave its test programs running. Before it removes the folders, clean.py ends the processes
of this user whose working folder or program is in the folder of a stopped run. It does not end a process that has a
terminal, such as a shell in which you look at the folder, and none that has to do with a run that still works.
"""
import argparse
import os
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run_external  # noqa: E402

FUZZ_PREFIX = "eigenkleid-fuzz-"  # the folders of fuzz/Fixture.h
OLD_PREFIX = "eigenlab-external-"  # those of runs from before the project was renamed: old-name
OLD_FUZZ_PREFIX = "eigenlab-fuzz-"  # old-name


def size(path):
    """The bytes that the files in path use on the disk."""
    total = 0
    for folder, _, names in os.walk(path):
        for name in names:
            try:
                total += os.lstat(os.path.join(folder, name)).st_blocks * 512
            except OSError:
                pass
    return total


def own_folder(path):
    """Whether path is a folder of this user, and not a symbolic link."""
    try:
        s = os.lstat(path)
    except OSError:
        return False
    return stat.S_ISDIR(s.st_mode) and (not hasattr(os, "getuid") or s.st_uid == os.getuid())


def works(pid):
    """Whether a process with this number exists."""
    try:
        os.kill(pid, 0)
    except (ProcessLookupError, OverflowError):
        return False
    except OSError:
        pass
    return True


def left_folders(temporary):
    """The folders of stopped runs, and those of runs that still work."""
    left, busy = [], []
    for prefix in (run_external.PREFIX, FUZZ_PREFIX, OLD_PREFIX, OLD_FUZZ_PREFIX):
        for path in sorted(Path(temporary).glob(prefix + "*")):
            number = path.name[len(prefix):].split("-")[0]
            if own_folder(path) and number.isdigit():
                (busy if works(int(number)) else left).append(path)
    return left, busy


def process_paths():
    """For each process of this user the paths of its working folder and its program."""
    paths = {}
    if sys.platform == "linux":
        for entry in Path("/proc").iterdir():
            if entry.name.isdigit():
                try:
                    if entry.stat().st_uid == os.getuid():
                        paths[int(entry.name)] = [os.readlink(entry / "cwd"), os.readlink(entry / "exe")]
                except OSError:  # it has ended, or belongs to the system
                    pass
        return paths
    try:
        out = subprocess.run(["lsof", "-a", "-u", str(os.getuid()), "-d", "cwd,txt", "-F", "pn"], capture_output=True,
                             text=True, errors="replace").stdout
    except (OSError, AttributeError):
        return paths
    for line in out.splitlines():
        if line.startswith("p"):
            pid = int(line[1:])
            paths[pid] = []
        elif line.startswith("n"):
            paths[pid].append(line[1:])
    return paths


def run_numbers(paths, temporary):
    """The process numbers of the runners in whose temporary folders the paths are; a folder can be removed already."""
    roots = {str(temporary), str(Path(temporary).resolve())}
    numbers = set()
    for path in paths:
        for root in roots:
            for prefix in (run_external.PREFIX, OLD_PREFIX):
                start = os.path.join(root, prefix)
                number = path[len(start):].split("-")[0] if path.startswith(start) else ""
                if number.isdigit():
                    numbers.add(int(number))
    return numbers


def described(pid):
    """The terminal, the start time and the command of a process; empty when it has ended."""
    out = subprocess.run(["ps", "-o", "tty=", "-o", "lstart=", "-o", "command=", "-p", str(pid)], capture_output=True,
                         text=True, errors="replace").stdout.split()
    return (out[0].strip("?-"), " ".join(out[1:6]), " ".join(out[6:])) if len(out) > 6 else ()


def left_processes(temporary):
    """The processes of stopped runs with their descriptions: those to end, and those with a terminal."""
    left, kept = {}, {}
    for pid, paths in process_paths().items():
        numbers = run_numbers(paths, temporary)
        if pid != os.getpid() and numbers and not any(works(n) for n in numbers):
            about = described(pid)
            if about:
                (kept if about[0] else left)[pid] = about
    return left, kept


def end_processes(temporary, chosen):
    """Asks the processes to end, and kills those that still work after two seconds. Returns those that stay."""
    for number in (signal.SIGTERM, signal.SIGKILL):
        # The number of a process that has ended can belong to another one: only the same start time and command count.
        for pid in still_left(temporary, chosen):
            try:
                os.kill(pid, number)
            except OSError:
                pass
        end = time.monotonic() + 2
        while still_left(temporary, chosen) and time.monotonic() < end:
            time.sleep(0.1)
    return still_left(temporary, chosen)


def still_left(temporary, chosen):
    now = left_processes(temporary)[0]
    return [pid for pid in chosen if now.get(pid) == chosen[pid]]


def builds(external):
    """The build of the tools, when it is one of CMake."""
    path = external / "build"
    return [path] if own_folder(path) and (path / "CMakeCache.txt").is_file() else []


def packages(external):
    """The clones that the runners fetched. Older versions kept the suites in the package folder too."""
    suites = [f[0] for f in run_external.read_suites()]
    paths = [external / n for n in [p["name"] for p in run_external.read_packages()] + suites]
    paths += [run_external.suites_folder(external) / n for n in suites]
    return [p for p in paths if own_folder(p) and (p / ".git").is_dir()]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true", help="only show what would be removed")
    ap.add_argument("--packages", action="store_true", help="remove also the fetched packages and suites")
    ap.add_argument("--dir", default=os.environ.get("EIGENKLEID_EXTERNAL_DIR", str(run_external.REPO / ".external")),
                    help="the external folder (default: .external)")
    args = ap.parse_args()
    external = Path(args.dir).resolve()
    temporary = tempfile.gettempdir()
    processes, kept = left_processes(temporary)
    for pid, about in processes.items():
        print(f"{'would end' if args.dry_run else 'ending'} process {pid}: {about[2][:300]}", flush=True)
    for pid, about in kept.items():
        print(f"kept, it has a terminal: process {pid}: {about[2][:300]}")
    stay = [] if args.dry_run or not processes else end_processes(temporary, processes)
    for pid in stay:
        print(f"  could not end process {pid}")
    left, busy = left_folders(temporary)
    chosen = left + builds(external) + (packages(external) if args.packages else [])
    total = failed = 0
    for path in chosen:
        used = size(path)
        print(f"{'would remove' if args.dry_run else 'removing'} {used / 1e6:9.1f} MB  {path}", flush=True)
        if not args.dry_run:
            shutil.rmtree(path, ignore_errors=True)
            if path.exists():
                failed += 1
                print(f"  could not remove all of {path}")
                continue
        total += used
    for path in busy:
        print(f"kept, its run still works: {path}")
    if processes:
        print(f"{len(processes) - len(stay)} processes")
    print(f"{len(chosen) - failed} folders, {total / 1e6:.1f} MB" if chosen else "nothing to remove")
    return 1 if failed or stay else 0


if __name__ == "__main__":
    sys.exit(main())
