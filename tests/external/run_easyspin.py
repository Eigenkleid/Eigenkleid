#!/usr/bin/env python3
"""Local-only harness: run the tests of EasySpin through the eigenkleid program.

Works on a copy of .external/easyspin, which it fetches at the commit of packages.txt; the 'mex' command of eigenkleid
compiles its C files. A test is a function file in tests/ with an underscore in its name. As in EasySpin's estest.m, it
gets the options and the reference data that it asks for, passes when all values that it returns are true, and is skipped
when it returns an empty value. A test that passed in baseline/easyspin-tests.txt and does not pass now is a regression.
"""
import re
import subprocess
import sys

import package_tests

COMPILE = """cd('{root}/easyspin/easyspin/private'); files = dir('*.c');
for k = 1:numel(files)
  try, mex(files(k).name, '-Dbit64', '-silent'); disp(['@OK ' files(k).name]); catch e, disp(['@BAD ' files(k).name ': ' e.message]); end
end
"""

SCRIPT = """addpath('{root}/easyspin/easyspin'); cd('{root}/easyspin/tests');
try
  test = @{name}; opt = struct('Display', false, 'Regenerate', false, 'Verbosity', 0); ref = []; file = 'data/{name}.mat';
  if exist(file, 'file'), ref = load(file, 'data'); ref = ref.data; end
  if nargin(test) == 2 && nargout(test) == 2, [ok, ~] = test(opt, ref);
  elseif nargin(test) == 0, ok = test(); else, ok = test(opt); end
  fprintf('\\n');
  if isempty(ok), disp('@SKIP'); elseif all(ok(:)), disp('@PASS');
  else, disp(['@FAIL subtests ' num2str(find(~ok(:).'))]); end
"""


def prepare(root, args, program):
    script = root / "compile.m"
    script.write_text(COMPILE.format(root=root))
    out = subprocess.run([program, str(script)], capture_output=True, text=True).stdout
    failed = re.findall(r"^@BAD (.*)", out, re.M)
    print(f"MEX files: {len(re.findall('^@OK ', out, re.M))} compiled, {len(failed)} failed")
    for f in failed:
        print(f"  {f}")


def find_tests(root):
    return sorted(f.stem for f in (root / "easyspin" / "tests").glob("*_*.m"))


def script_for(root, test):
    return SCRIPT.format(root=root, name=test) + package_tests.CATCH


if __name__ == "__main__":
    sys.exit(package_tests.main(__doc__, ["easyspin"], find_tests, script_for, "easyspin-tests.txt", prepare,
                                timeout=300))
