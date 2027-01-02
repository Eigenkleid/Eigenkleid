#!/usr/bin/env python3
"""Runs a program with a limit on its memory and a fixed size of its parallel pool, for the harnesses in this folder.
Also for one command, such as a reproduction or a fuzz run:
  tests/external/limited.py --memory 2 --timeout 10 build/eigenkleid -e "x = 1"

A thread reads the memory of the process ten times a second and kills it above the limit. Compressed and swapped memory
counts: the resident size alone stays small when the system swaps. The limits of the
system do not serve: macOS does not enforce RLIMIT_AS, and on Linux it counts address space, which sanitizers and
threads reserve without using it. The program needs no option for this, so that old builds and SuiteRunner work too.
A process can pass the limit between two looks, by what it fills in that time.

Each program gets its own process group, which holds also what the program starts. The harness ends the whole group at
a timeout and at the memory limit, and all groups when a signal stops the harness itself. Nothing can catch SIGKILL:
clean.py ends the programs that are left after it.
"""
import argparse
import atexit
import ctypes
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading

INTERVAL = 0.1  # seconds


running = set()  # the programs that work now
guard = threading.RLock()  # the signal handler can interrupt a holder in the same thread
stopped = False


def kill_group(p):
    """Ends a program and what it started."""
    try:
        os.killpg(p.pid, signal.SIGKILL)
    except (ProcessLookupError, PermissionError):  # macOS gives the second one for a group that has just ended
        p.kill()


def stop(number, _frame):
    """The signal handler: no program stays, no other one starts, and the temporary folder goes as at a normal end."""
    global stopped
    with guard:
        stopped = True
        for p in list(running):
            kill_group(p)
    raise SystemExit(128 + number)


class SetWorkers(argparse.Action):
    """Puts the number of workers in the environment of the programs that the harness starts."""

    def __call__(self, parser, namespace, value, option_string=None):
        if value < 1:
            parser.error("--workers must be 1 or more")
        os.environ["EIGENKLEID_WORKERS"] = str(value)


def use_own_preferences():
    """The tests use preferences in a new folder, so that they never change those of the user. The name of the folder
    starts as those of run_external.workspace, for clean.py."""
    folder = tempfile.mkdtemp(prefix=f"eigenkleid-external-{os.getpid()}-")
    atexit.register(shutil.rmtree, folder, ignore_errors=True)
    os.environ["EIGENKLEID_PREFDIR"] = os.path.join(folder, "preferences")


def add_options(parser):
    for name in ("SIGINT", "SIGTERM", "SIGHUP"):
        if hasattr(signal, name):
            signal.signal(getattr(signal, name), stop)
    use_own_preferences()
    os.environ["EIGENKLEID_WORKERS"] = "4"
    os.environ["EIGENKLEID_CONFIG"] = ""  # no settings of the user
    # macOS keeps large freed blocks resident; without this cache the memory limit sees what a test really holds.
    os.environ.setdefault("MallocLargeCache", "0")
    parser.add_argument("--workers", type=int, action=SetWorkers, metavar="N",
                        help="workers of a parallel pool that a test starts without a number (default 4)")
    # Chebfun's chebfun3t/test_compose needs 9.4 GB.
    parser.add_argument("--memory", type=float, default=12, metavar="GB",
                        help="stop a test whose process uses more memory (default %(default)s; 0 for no limit)")


def copy_new(source, target, **options):
    """For shutil.copytree: the copy gets the present time. The system removes old files from the temporary folder,
    and with the time of the source a copy is old from the start."""
    return shutil.copy(source, target, **options)


class RusageInfo(ctypes.Structure):
    """rusage_info_v0 of <sys/resource.h> on macOS."""
    _fields_ = [("uuid", ctypes.c_uint8 * 16)] + [(name, ctypes.c_uint64) for name in (
        "user_time", "system_time", "pkg_idle_wkups", "interrupt_wkups", "pageins", "wired_size", "resident_size",
        "phys_footprint", "proc_start_abstime", "proc_exit_abstime")]


def used_bytes(pid):
    """The memory of a process with its compressed and swapped parts, or 0 when it has ended."""
    if sys.platform == "darwin":
        info = RusageInfo()
        ended = ctypes.CDLL(None).proc_pid_rusage(pid, 0, ctypes.byref(info)) != 0
        return 0 if ended else max(info.phys_footprint, info.resident_size)
    try:
        with open(f"/proc/{pid}/status") as f:
            return sum(int(line.split()[1]) * 1024 for line in f if line.startswith(("VmRSS:", "VmSwap:")))
    except (OSError, ValueError):
        return 0


def run(cmd, memory, timeout=None, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **options):
    """As subprocess.run, with captured text unless stdout and stderr are given. The result has over_memory, true when the limit ended the process."""
    over, done = threading.Event(), threading.Event()
    with guard:
        if stopped:
            raise RuntimeError("the harness was stopped")
        p = subprocess.Popen(cmd, stdout=stdout, stderr=stderr, text=True, errors="replace",
                             start_new_session=True, **options)
        running.add(p)
    with p:

        def watch():
            while not done.wait(INTERVAL):
                if used_bytes(p.pid) > memory * 1e9:
                    over.set()
                    kill_group(p)
                    return

        if memory > 0:
            threading.Thread(target=watch, daemon=True).start()
        try:
            out, err = p.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            kill_group(p)
            p.communicate()
            raise
        finally:
            done.set()
            with guard:
                running.discard(p)
    result = subprocess.CompletedProcess(cmd, p.returncode, out, err)
    result.over_memory = over.is_set()
    return result


def main():
    parser = argparse.ArgumentParser(description="Runs one command with a limit on its memory and time.")
    add_options(parser)
    parser.set_defaults(memory=2)
    parser.add_argument("--timeout", type=float, default=10, metavar="S", help="seconds (default 10)")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.error("a command is necessary")
    try:
        result = run(args.command, args.memory, args.timeout, stdout=None, stderr=None)
    except subprocess.TimeoutExpired:
        sys.exit(f"limited.py: stopped after {args.timeout:g} s")
    if result.over_memory:
        sys.exit(f"limited.py: stopped above {args.memory:g} GB")
    sys.exit(result.returncode if result.returncode >= 0 else 128 - result.returncode)


if __name__ == "__main__":
    main()
