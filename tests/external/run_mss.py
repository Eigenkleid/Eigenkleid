#!/usr/bin/env python3
"""Local-only harness: run the scripts of the Marine Systems Simulator (MSS) through the eigenkleid program.

Works on a copy of .external/mss, which it fetches at the commit of packages.txt. MSS has no tests with a verdict. Two
results count for each example, demonstration and simulation:

  <script>          it runs to its end without an error, which says nothing about its numbers
  <script>/values   its numeric variables at the end, and the lines in its figures, agree with those of Octave to 6
                    digits

The second one is there for the scripts that run in Octave too, without its control package. --record runs Octave as a
black box, by the command in --octave or in a container (--image), and writes the size, norm, sum and largest element of
the variables to reference/mss.json. It leaves out what depends on random numbers.

The functions in ANSWERS stand for the user: they press the first button of a dialog, take the first item of a menu and
then its last one, give 5 for a number, and select the whole frequency range of a plot. The files in LEFT_OUT are deleted
from the copy, because they mention MathWorks and would hide the functions of EigenKleid.
A result that passed in baseline/mss-tests.txt and does not pass now is a regression.
"""
import concurrent.futures
import json
import math
import os
import re
import shlex
import shutil
import subprocess
import sys

import package_tests

REFERENCE = package_tests.HERE / "reference" / "mss.json"
LEFT_OUT = ["HYDRO/utils/freqs.m", "HYDRO/utils/invfreqs.m", "HYDRO/utils/mss_interp2.m"]
FOLDERS = ["mssExamples/ex*.m", "mssDemos/*Demo.m", "FDI_TOOLBOX/Demo_*.m", "CRAFT/*/SIM*.m", "INS/SIM*.m"]
ANSWERS = {
    "input": "function r = input(varargin)\nif nargin > 1, r = ''; else, r = 5; end\nend\n",
    "menu": "function r = menu(varargin)\npersistent n\nif isempty(n), n = 1; else, n = nargin - 1; end\nr = n;\nend\n",
    "ginput": "function [x, y] = ginput(varargin)\nx = reshape(xlim, [], 1); y = reshape(ylim, [], 1);\n"
              "if nargout < 2, x = [x y]; end\nend\n",
    "uiwait": "function uiwait(f, varargin)\nb = findobj(f, 'Style', 'pushbutton'); b = b(end); c = get(b, 'Callback');"
              "\nif ~isempty(c), c(b, []); end\nend\n",
}
# For the recording: Octave has no toolbar in the first one, which only shows data, and it waits for a key in the other.
FOR_OCTAVE = {name: f"function {name}(varargin)\nend\n" for name in ("displayVehicleData", "pause")}
SEEDS = re.compile(r"\brng\s*\(|\brand[in]?\s*\(\s*['\"](seed|state|twister)")
# The first one counts the axes, and in Octave a legend is one of them. SIMosv has another method for Octave.
NOT_COMPARED = {("exOtterEKF", "i"), ("SIMosv", "figure4_y")}
LONGEST = 1200  # seconds for a script; the end of the podman command alone would not stop its container
# One thread for each process, because several run side by side.
THREADS = {"OPENBLAS_NUM_THREADS": "1", "OMP_NUM_THREADS": "1"}
# The script can clear all variables, so nothing after it uses one from before it.
SCRIPT = """addpath(genpath('{root}/mss')); addpath('{root}/answers'); set(0, 'defaultfigurevisible', 'off');
cd('{folder}');
try
{name}
el_w = whos; el_w = {{el_w.name}};
for el_k = 1:numel(el_w)
  el_v = eval(el_w{{el_k}});
  if (isnumeric(el_v) || islogical(el_v)) && ~strncmp(el_w{{el_k}}, 'el_', 3) && ~strcmp(el_w{{el_k}}, 'ans')
    if any(el_v(:) ~= fix(el_v(:))) && all(ishghandle(el_v(:))), continue; end  % graphics handles of Octave
    el_v = double(full(el_v)); el_d = sprintf('%dx', size(el_v)); el_v = el_v(:); el_n = nnz(isnan(el_v));
    el_v = el_v(~isnan(el_v));
    fprintf('\\n@VALUE %s %s %d %.17g %.17g %.17g\\n', el_w{{el_k}}, el_d(1:end-1), el_n, norm(el_v), abs(sum(el_v)), max([0; abs(el_v)]));
  end
end
% Many simulations are functions, whose numbers are only in their plots. In Octave, yline makes a line with two points.
el_h = findall(0, 'type', 'figure'); el_w = zeros(1, 0); for el_k = 1:numel(el_h), el_w(el_k) = double(el_h(el_k)); end
el_w = sort(el_w);
for el_f = el_w(el_w == fix(el_w))
  el_a = findall(el_f, 'type', 'line'); el_x = zeros(1, 0); el_y = el_x;
  for el_k = 1:numel(el_a)
    if numel(get(el_a(el_k), 'XData')) > 2 && ~strcmpi(get(get(el_a(el_k), 'Parent'), 'Tag'), 'legend')
      el_v = double(get(el_a(el_k), 'XData')); el_x = [el_x el_v(:).']; el_v = double(get(el_a(el_k), 'YData')); el_y = [el_y el_v(:).'];
    end
  end
  if isempty(el_x), continue; end
  for el_c = 'xy'
    if el_c == 'x', el_v = el_x; else, el_v = el_y; end
    el_d = sprintf('1x%d', numel(el_v)); el_n = nnz(isnan(el_v)); el_v = el_v(~isnan(el_v)).';
    fprintf('\\n@VALUE figure%d_%c %s %d %.17g %.17g %.17g\\n', el_f, el_c, el_d, el_n, norm(el_v), abs(sum(el_v)), max([0; abs(el_v)]));
  end
end
fprintf('\\n@PASS\\n');
"""
FILES = {}


def prepare(root, _args=None, _program=None):
    for name in LEFT_OUT:
        (root / "mss" / name).unlink()
    (root / "answers").mkdir()
    for name, text in ANSWERS.items():
        (root / "answers" / f"{name}.m").write_text(text)


def find_tests(root):
    FILES.update((f.stem, f) for pattern in FOLDERS for f in sorted((root / "mss").glob(pattern)))
    return list(FILES)


def script_for(root, test):
    return SCRIPT.format(root=root, folder=FILES[test].parent, name=test) + package_tests.CATCH


def values_of(output):
    return {n: [size, *map(float, numbers.split())]
            for n, size, numbers in re.findall(r"^@VALUE (\w+) (\S+) (.*)", output, re.M)}


def agree(a, b):
    """The same size and number of NaN, and the norm, sum and largest element to 6 digits of the norm."""
    near = [x == y or math.isfinite(x) and math.isfinite(y) and abs(x - y) <= 1e-6 * max(a[2], 1e-9)
            for x, y in zip(a[2:], b[2:])]
    return a[:2] == b[:2] and all(near)


def checks_of(test, result, output):
    expected = reference().get(test)
    if not expected:
        return result, {}
    if result != "PASS":
        return result, {"values": "FAIL the script does not run to its end"}
    found = values_of(output)
    bad = [n for n in expected if n not in found or not agree(expected[n], found[n])]
    return result, {"values": f"FAIL {len(bad)} of {len(expected)} differ: {' '.join(bad)}" if bad else "PASS"}


def reference():
    return json.loads(REFERENCE.read_text()) if REFERENCE.exists() else {}


def record(command, jobs, pattern):
    """Two runs with Octave for each script; what differs between them depends on random numbers. The folder in the
    command is {root}."""
    package_tests.run_external.fetch(["mss"], package_tests.EXTERNAL)
    with package_tests.run_external.workspace() as tmp:
        root = package_tests.pathlib.Path(tmp).resolve()
        shutil.copytree(package_tests.EXTERNAL / "mss", root / "mss", ignore=shutil.ignore_patterns(".git"))
        prepare(root)
        for name, text in FOR_OCTAVE.items():
            (root / "answers" / f"{name}.m").write_text(text)

        def run(test):
            found = []
            for k in range(2):
                script = root / f"record_{test}_{k}.m"
                script.write_text(script_for(root, test))
                try:
                    p = subprocess.run([*shlex.split(command.format(root=root)), str(script)], capture_output=True,
                                       text=True, errors="replace", stdin=subprocess.DEVNULL, timeout=LONGEST + 60,
                                       env={**os.environ, **THREADS})
                except subprocess.TimeoutExpired:
                    return test, {}, "timeout"
                if "\n@PASS" not in p.stdout:
                    error = re.findall(r"^@ERR (.*)", p.stdout, re.M)
                    return test, {}, error[-1] if error else p.stderr[-200:]
                found.append(values_of(p.stdout))
            # A fixed start of the random numbers gives other numbers in another program.
            if SEEDS.search(FILES[test].read_text(errors="replace")):
                return test, {}, "a fixed start of the random numbers"
            return test, {n: v for n, v in found[0].items() if n in found[1] and agree(v, found[1][n])
                          and (test, n) not in NOT_COMPARED}, ""

        with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
            rows = list(pool.map(run, [t for t in find_tests(root) if re.search(pattern, t)]))
    for test, values, why in rows:
        print(f"{test}: {len(values)} values" + (f"; {why}" if why else ""))
    REFERENCE.parent.mkdir(exist_ok=True)
    # Without a pattern the file starts again; with one, only these scripts change.
    values = {**(reference() if pattern else {}), **{t: v for t, v, _ in rows}}
    lines = [f'"{t}": {json.dumps(v)}' for t, v in sorted(values.items()) if v]
    REFERENCE.write_text("{\n" + ",\n".join(lines) + "\n}\n")
    return 0


if __name__ == "__main__":
    if "--record" in sys.argv:
        ap = package_tests.argparse.ArgumentParser(description="Record the values of Octave.")
        ap.add_argument("--record", action="store_true")
        ap.add_argument("--octave", default="octave-cli --no-gui --quiet", help="the command, with {root} for the folder")
        ap.add_argument("--image", help="run Octave in this container image with podman, instead of --octave")
        ap.add_argument("--jobs", type=int, default=6)
        ap.add_argument("--pattern", default="", help="only scripts whose name matches this regular expression")
        args = ap.parse_args()
        if args.image:
            threads = " ".join(f"-e {k}={v}" for k, v in THREADS.items())
            args.octave = (f"podman run --rm --timeout={LONGEST} --network=none --memory=8g --security-opt label=disable {threads} "
                           f"-v {{root}}:{{root}} {args.image} octave-cli --no-gui --quiet")
        sys.exit(record(args.octave, args.jobs, args.pattern))
    sys.exit(package_tests.main(__doc__, ["mss"], find_tests, script_for, "mss-tests.txt", prepare,
                                checks_of=checks_of, timeout=1200))
