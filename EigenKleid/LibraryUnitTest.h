// EigenKleid: the test framework eigenkleid.unittest, and functiontests, runtests and testsuite.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryUnitTest_H
#define EigenKleid_LibraryUnitTest_H

#include "Library.h"

namespace EigenKleid {
namespace internal {

// The behavior follows the use in Pulseq, the Robotics and Spatial Math toolboxes, YALMIP and other public packages.
static constexpr const char unitTestFunctions[] = R"EL(
function suite = functiontests(f)
  if isa(f, 'function_handle') || ischar(f), f = {f}; end
  el_check(iscell(f) || isstring(f), 'functiontests', 'the argument must be a cell array of function handles');
  if isstring(f), f = cellstr(f); end
  text = cellfun(@ischar, f); f(text) = cellfun(@str2func, f(text), 'UniformOutput', false);
  el_check(all(cellfun(@(h) isa(h, 'function_handle'), f)), 'functiontests', 'the argument must be a cell array of function handles');
  names = cellfun(@func2str, f, 'UniformOutput', false); part = struct();
  for n = {'setupOnce', 'teardownOnce', 'setup', 'teardown'}
    k = find(strcmp(n{1}, names), 1); if isempty(k), part.(n{1}) = {}; else, part.(n{1}) = f(k); end
  end
  suite = eigenkleid.unittest.Test.empty(1, 0);
  for k = 1:numel(f)
    if ~el_istestname(names{k}), continue; end
    t = eigenkleid.unittest.Test; s = functions(f{k}); if isfield(s, 'file'), t.File = s.file; end
    [~, file] = fileparts(t.File); t.ProcedureName = names{k}; t.Name = [file '/' names{k}]; t.Function = f{k}; t.Parts = part; suite(1, end+1) = t;
  end
end
function tf = el_istestname(n), tf = strncmpi(n, 'test', 4) || numel(n) > 3 && strcmpi(n(end-3:end), 'test'); end
function r = runtests(varargin), r = run(testsuite(varargin{:})); end
function suite = testsuite(varargin)
  what = {pwd}; at = 1; deep = false; procedure = '';
  isoption = @(v) (ischar(v) || isstring(v) && isscalar(v)) && any(strcmpi(char(v), {'IncludeSubfolders', 'ProcedureName'}));
  if nargin && ~isoption(varargin{1}), what = cellstr(varargin{1}); at = 2; end
  while at <= nargin
    el_check(isoption(varargin{at}), 'testsuite', 'unknown option'); el_check(at < nargin, 'testsuite', 'an option has no value');
    if strcmpi(char(varargin{at}), 'ProcedureName'), procedure = char(varargin{at+1}); else, deep = logical(varargin{at+1}); end
    at = at + 2;
  end
  suite = eigenkleid.unittest.Test.empty(1, 0);
  for k = 1:numel(what), suite = [suite, el_testsof(what{k}, deep)]; end
  if ~isempty(procedure), suite = suite(strcmp({suite.ProcedureName}, procedure)); end
end
function suite = el_testsof(name, deep)
  suite = eigenkleid.unittest.Test.empty(1, 0);
  if isfolder(name)
    d = dir(name); d = d(~strncmp({d.name}, '.', 1));
    for k = 1:numel(d)
      full = fullfile(name, d(k).name); [~, base, ext] = fileparts(d(k).name);
      if d(k).isdir
        if deep && ~any(d(k).name(1) == '@+') && ~strcmp(d(k).name, 'private'), suite = [suite, el_testsof(full, deep)]; end
      elseif strcmp(ext, '.m') && el_istestname(base)
        if el_testkind(full) == 'f', suite = [suite, el_testsof(full, deep)]; end
      end
      if strcmp(ext, '.m') && (el_testkind(full) == 'c' || el_istestname(base) && el_testkind(full) == 'd')
        try
          suite = [suite, el_classfile(full, true)];
        catch e
          warning('EigenKleid:testsuite:badClass', 'The tests of %s are left out: %s', full, e.message);
        end
      end
    end
    return
  end
  file = name; one = '';
  if ~isfile(file) && ~isfile([file '.m']), [parent, last] = fileparts(name); if ~isempty(parent), file = parent; one = last; end, end
  if isfile([file '.m']), file = [file '.m']; elseif ~isfile(file), file = which(file); end
  if ~isfile(file), error('EigenKleid:testsuite:notFound', 'testsuite: there is no test file or folder ''%s''', name); end
  kind = el_testkind(file);
  if any(kind == 'cd')
    suite = el_classfile(file, false);
    if ~isempty(one), suite = suite(strcmp({suite.ProcedureName}, one) | endsWith({suite.Name}, ['/' one])); end
    return
  end
  if kind ~= 'f', error('EigenKleid:testsuite:notFunctionTests', 'testsuite: ''%s'' does not call functiontests', file); end
  [folder, base] = fileparts(file); if isempty(folder), folder = pwd; end
  back = cd(folder); restore = onCleanup(@() cd(back)); suite = feval(base);
  if ~isempty(one), suite = suite(strcmp({suite.ProcedureName}, one) | endsWith({suite.Name}, ['/' one])); end
end
function kind = el_testkind(file)
  % 'f' for test functions, 'c' for a class that names TestCase or has a Test block, 'd' for another class, or 'n'.
  text = regexprep(fileread(file), '%[^\n]*', ''); kind = 'n';
  if ~isempty(regexp(text, '^\s*classdef\s', 'once')), if ~isempty(regexp(text, '\<(eigenkleid|matlab)\.unittest\.TestCase\>|^\s*methods\s*\([^)]*\<Test\>', 'once', 'lineanchors')), kind = 'c'; else, kind = 'd'; end
  elseif contains(text, 'functiontests'), kind = 'f'; end
end
function [root, name] = el_classroot(file)
  % The folder from which the class in a file is found, and its name with the packages.
  [root, name] = fileparts(file); if isempty(root), root = pwd; end, [parent, last] = fileparts(root);
  if strncmp(last, '@', 1), root = parent; [parent, last] = fileparts(root); end
  while strncmp(last, '+', 1), name = [last(2:end) '.' name]; root = parent; [parent, last] = fileparts(root); end
end
function suite = el_classfile(file, quiet)
  % quiet: a class that is not a test class gives no tests, and no error.
  [root, name] = el_classroot(file); back = cd(root); restore = onCleanup(@() cd(back)); s = el_testclass(name);
  if quiet && ~s.IsTest, suite = eigenkleid.unittest.Test.empty(1, 0); else, suite = el_classtests(name); end
end
function suite = el_classtests(name)
  s = el_testclass(name); suite = eigenkleid.unittest.Test.empty(1, 0);
  if ~s.IsTest, error('EigenKleid:testsuite:notTestClass', 'testsuite: the class %s does not derive from eigenkleid.unittest.TestCase', name); end
  if ~isempty(s.Unsupported), error('EigenKleid:testsuite:notSupported', 'testsuite: the class %s uses %s, which is not supported', name, s.Unsupported{1}); end
  if s.Abstract, return; end
  part = struct('setupOnce', {s.TestClassSetup}, 'teardownOnce', {s.TestClassTeardown}, 'setup', {s.TestMethodSetup}, 'teardown', {s.TestMethodTeardown}); c = [];
  for k = 1:numel(s.Test)
    needed = s.Inputs{k}(2:end); values = {{}}; labels = {{}};
    if ~isempty(needed) && isempty(c), c = feval(name); end
    for n = needed
      if ~any(strcmp(n{1}, s.TestParameter)), error('EigenKleid:testsuite:noParameter', 'testsuite: the input %s of %s/%s is not a TestParameter property', n{1}, name, s.Test{k}); end
      [v, keys] = el_testvalues(c.(n{1}), n{1}); more = {}; text = {};
      for i = 1:numel(values), for j = 1:numel(v), more{end+1} = [values{i}, v(j)]; text{end+1} = [labels{i}, {[n{1} '=' keys{j}]}]; end, end
      values = more; labels = text;
    end
    for i = 1:numel(values)
      t = eigenkleid.unittest.Test; t.Class = name; t.File = s.File; t.ProcedureName = s.Test{k}; t.Function = s.Test{k}; t.Arguments = values{i}; t.Parts = part; t.Name = [name '/' s.Test{k}];
      if ~isempty(labels{i}), t.Name = [t.Name '(' strjoin(labels{i}, ',') ')']; end
      suite(1, end+1) = t;
    end
  end
end
function [v, keys] = el_testvalues(v, name)
  if isstruct(v) && isscalar(v), keys = fieldnames(v).'; v = struct2cell(v).'; return; end
  if ~iscell(v), error('EigenKleid:testsuite:badParameter', 'testsuite: the parameter %s must be a cell array or a struct', name); end
  v = reshape(v, 1, []); keys = cell(size(v));
  for k = 1:numel(v)
    if (ischar(v{k}) && isrow(v{k})) || (isstring(v{k}) && isscalar(v{k})), keys{k} = matlab.lang.makeValidName(char(v{k})); else, keys{k} = sprintf('value%d', k); end
  end
end
function r = el_runsuite(suite)
  r = eigenkleid.unittest.TestResult.empty(1, 0); k = 1;
  while k <= numel(suite)
    n = k; while n < numel(suite) && strcmp(suite(n+1).File, suite(k).File) && strcmp(suite(n+1).Class, suite(k).Class) && isequal(suite(n+1).Parts, suite(k).Parts), n = n + 1; end
    r = [r, el_runfile(suite(k:n))]; k = n + 1;
  end
  if isempty(r), fprintf('There are no tests.\n'); return; end
  fprintf('%d passed, %d failed, %d incomplete, %.4g seconds\n', nnz([r.Passed]), nnz([r.Failed]), nnz([r.Incomplete]), sum([r.Duration]));
end
function r = el_runfile(suite)
  [folder, file] = fileparts(suite(1).File); part = suite(1).Parts; name = suite(1).Class;
  if ~isempty(name), file = name; if ~isempty(folder), folder = el_classroot(suite(1).File); end, end, fprintf('Running %s\n', file);
  if ~isempty(folder) && ~any(strcmp(folder, strsplit(path, pathsep))), addpath(folder); restore = onCleanup(@() rmpath(folder)); end
  shared = eigenkleid.unittest.FunctionTestCase;
  if ~isempty(name)
    try
      shared = feval(name);
    catch e
      shared.Failed = true; shared.Incomplete = true; el_testrecord(shared, 'ExceptionThrown', ['Error: ' e.message], e.stack, e);
    end
  end
  el_teststeps(shared, part.setupOnce, true); r = eigenkleid.unittest.TestResult.empty(1, 0);
  for k = 1:numel(suite)
    c = el_testcopy(shared); c.Teardowns = {};
    start = tic;
    if ~c.Incomplete
      el_teststeps(c, part.setup, true); if ~c.Incomplete, el_teststep(c, suite(k).Function, suite(k).Arguments{:}); end
      el_teststeps(c, part.teardown, false); el_teardowns(c);
    end
    t = eigenkleid.unittest.TestResult; t.Name = suite(k).Name; t.Duration = toc(start); t.Failed = c.Failed; t.Incomplete = c.Incomplete; t.Passed = ~c.Failed && ~c.Incomplete;
    t.Details = struct('DiagnosticRecord', {c.Records}); r(1, k) = t;
  end
  before = numel(shared.Records); el_teststeps(shared, part.teardownOnce, false); el_teardowns(shared);
  if numel(shared.Records) > before
    for k = 1:numel(r), r(k).Failed = shared.Failed; r(k).Incomplete = shared.Incomplete; r(k).Passed = false; r(k).Details.DiagnosticRecord = [r(k).Details.DiagnosticRecord, shared.Records(before+1:end)]; end
  end
  for k = 1:numel(r)
    if r(k).Passed, continue; end
    word = 'failed'; if ~r(k).Failed, word = 'skipped'; end, fprintf('  %s %s\n', r(k).Name, word);
    for d = r(k).Details.DiagnosticRecord, fprintf('    %s\n', strrep(d.Report, newline, [newline '    '])); end
  end
end
function el_teststeps(c, steps, stop)
  for f = steps, el_teststep(c, f{1}); if stop && c.Incomplete, return; end, end
end
function el_teststep(c, f, varargin)
  % f is a function handle, or the name of a method.
  try
    if ischar(f), c.(f)(varargin{:}); else, f(c); end
  catch e
    if endsWith(e.identifier, {':unittest:assertionFailed', ':unittest:assumptionFailed'}), return; end
    c.Failed = true; c.Incomplete = true; el_testrecord(c, 'ExceptionThrown', ['Error: ' e.message], e.stack, e);
  end
end
function el_teardowns(c)
  while ~isempty(c.Teardowns), t = c.Teardowns{end}; c.Teardowns(end) = []; el_teststep(c, @(~) t{1}(t{2}{:})); end
end
function f = el_applyfixture(owner, f)
  el_check(isa(f, 'eigenkleid.unittest.fixtures.Fixture'), 'applyFixture', 'the argument must be a fixture');
  try
    f.setup();
  catch e
    el_fixturedown(f, false); rethrow(e);
  end
  owner.addTeardown(@() el_fixturedown(f, true));
end
function el_fixturedown(f, whole)
  if whole, f.teardown(); end
  while ~isempty(f.Teardowns), t = f.Teardowns{end}; f.Teardowns(end) = []; t{1}(t{2}{:}); end
end
function el_testrecord(c, event, report, stack, e, note)
  if ~isempty(stack), stack = stack(~cellfun(@(f) isempty(f) || el_intoolbox(f), {stack.file})); end
  if ~isempty(stack), report = sprintf('%s (%s, line %d)', report, stack(1).name, stack(1).line); end
  if nargin > 5 && ~isempty(note), report = [report newline note]; end
  c.Records(1, end+1) = struct('Event', event, 'Report', report, 'Stack', stack, 'Exception', e);
end
function el_qualify(c, family, kind, args)
  [ok, why, used] = el_verdict([family kind], kind, args); if ok, return; end
  report = sprintf('%s%s failed: %s', family, kind, why); note = '';
  if numel(args) > used
    d = args{used+1}; if isa(d, 'function_handle'), d = strtrim(evalc('d();')); end
    if ischar(d) || isstring(d), note = char(strjoin(cellstr(d), newline)); end
  end
  stack = dbstack;
  if strcmp(family, 'verify'), c.Failed = true; el_testrecord(c, 'VerificationFailed', report, stack, [], note); return; end
  c.Incomplete = true;
  if strcmp(family, 'assume'), el_testrecord(c, 'AssumptionFailed', report, stack, [], note); error('EigenKleid:unittest:assumptionFailed', '%s', report); end
  c.Failed = true; el_testrecord(c, 'AssertionFailed', report, stack, [], note); error('EigenKleid:unittest:assertionFailed', '%s', report);
end
function [ok, why, used] = el_verdict(name, kind, args)
  % used is the number of arguments before the text for the report.
  used = 2;
  switch kind
    case {'True', 'False', 'Empty', 'NotEmpty', 'WarningFree'}, used = 1;
    case 'Fail', used = 0;
  end
  if numel(args) < used, error('EigenKleid:unittest:notEnoughInputs', '%s: not enough input arguments', name); end
  ok = false; why = ''; if used, a = args{1}; end, if used > 1, b = args{2}; end
  switch kind
    case 'Fail', why = 'the test calls it';
    case 'That', el_check(isa(b, 'eigenkleid.unittest.constraints.Constraint'), name, 'the second argument must be a constraint'); [ok, why] = check(b, a);
    case 'Field', ok = any(strcmp(fieldnames(a), char(b))); why = sprintf('there is no field ''%s''', char(b));
    case {'True', 'False'}
      ok = islogical(a) && isscalar(a) && a == strcmp(kind, 'True'); why = sprintf('the value must be a logical %s', lower(kind));
      if islogical(a) && ~isscalar(a), why = [why ' scalar']; elseif ~islogical(a), why = [why ', but its class is ' class(a)]; end
    case {'Equal', 'NotEqual'}
      tol = {[], []};
      while numel(args) >= used + 2 && (ischar(args{used+1}) || isstring(args{used+1}) && isscalar(args{used+1})) && any(strcmpi(char(args{used+1}), {'AbsTol', 'RelTol'}))
        tol{1 + strcmpi(char(args{used+1}), 'RelTol')} = args{used+2}; used = used + 2;
      end
      [ok, why] = el_testequal(a, b, tol{:}, 'the value'); if strcmp(kind, 'NotEqual'), ok = ~ok; why = 'the values are equal'; end
    case 'Empty', ok = isempty(a); why = sprintf('the size is %s', el_testsize(a));
    case 'NotEmpty', ok = ~isempty(a); why = 'the value is empty';
    case 'Size', ok = isequal(size(a), double(b)); why = sprintf('the size is %s, not %s', el_testsize(a), strjoin(string(b), 'x'));
    case 'Length', ok = isequal(length(a), double(b)); why = sprintf('the length is %d, not %g', length(a), b);
    case 'NumElements', ok = isequal(numel(a), double(b)); why = sprintf('the number of elements is %d, not %g', numel(a), b);
    case {'Class', 'InstanceOf'}
      if ~ischar(b) && ~isstring(b), b = b.Name; end, b = char(b);
      if strcmp(kind, 'Class'), ok = strcmp(class(a), regexprep(b, '^matlab\.unittest\.', 'eigenkleid.unittest.')); else, ok = isa(a, b); end, why = sprintf('the class is %s, not %s', class(a), b);
    case 'Error'
      if ~ischar(b) && ~isstring(b), b = b.Name; end, b = char(b); why = 'there is no error';
      try, a(); catch e, ok = any(strcmp(b, {e.identifier, 'MException'})) || any(b) && ~any(b == ':') && isa(e, b); why = sprintf('the error is ''%s'' (%s), not ''%s''', e.identifier, e.message, b); end
    case {'Warning', 'WarningFree'}
      [m, id] = lastwarn; lastwarn('', ''); restore = onCleanup(@() lastwarn(m, id)); a(); [got, gotid] = lastwarn;
      if used > 1, ok = ~isempty(got) && strcmp(gotid, char(b)); else, ok = isempty(got); end, why = sprintf('the last warning is ''%s'' (%s)', gotid, got);
      clear('restore');
    case 'GreaterThan', ok = all(reshape(a > b, [], 1)); why = 'a value is not greater than the limit';
    case 'GreaterThanOrEqual', ok = all(reshape(a >= b, [], 1)); why = 'a value is less than the limit';
    case 'LessThan', ok = all(reshape(a < b, [], 1)); why = 'a value is not less than the limit';
    case 'LessThanOrEqual', ok = all(reshape(a <= b, [], 1)); why = 'a value is greater than the limit';
    case 'SameHandle', ok = isequal(size(a), size(b)) && strcmp(class(a), class(b)) && all(reshape(a == b, [], 1)); why = 'the handles are different';
    case 'Substring', ok = contains(a, b); why = sprintf('''%s'' is not in ''%s''', char(b), char(a));
    case 'Matches', ok = ~isempty(regexp(a, b, 'once')); why = sprintf('''%s'' does not match ''%s''', char(a), char(b));
  end
end
function s = el_testsize(a), s = sprintf('%dx', size(a)); s(end) = []; end
function [ok, why] = el_testequal(a, b, absTol, relTol, at)
  ok = false;
  if ~strcmp(class(a), class(b)), why = sprintf('the class of %s is %s, not %s', at, class(a), class(b)); return; end
  if ~isequal(size(a), size(b)), why = sprintf('the size of %s is %s, not %s', at, el_testsize(a), el_testsize(b)); return; end
  if iscell(a)
    for k = 1:numel(a), [ok, why] = el_testequal(a{k}, b{k}, absTol, relTol, sprintf('%s{%d}', at, k)); if ~ok, return; end, end
  elseif isstruct(a)
    f = fieldnames(a); if ~isequal(sort(f), sort(fieldnames(b))), why = sprintf('the fields of %s are different', at); return; end
    for k = 1:numel(a)
      for n = 1:numel(f), [ok, why] = el_testequal(a(k).(f{n}), b(k).(f{n}), absTol, relTol, sprintf('%s(%d).%s', at, k, f{n})); if ~ok, return; end, end
    end
  elseif isobject(a) && ismethod(a, 'isequal') && isempty(absTol) && isempty(relTol)   % the class says what is equal
    if ~all(reshape(isequal(a, b), [], 1)), why = sprintf('%s is different', at); return; end
  elseif isnumeric(a) && ~(isempty(absTol) && isempty(relTol))
    x = double(full(a)); y = double(full(b)); d = abs(x - y); same = x == y | isnan(x) & isnan(y);
    if ~isempty(absTol), same = same | d <= double(absTol); end
    if ~isempty(relTol), same = same | d <= double(relTol) .* abs(y); end
    if ~all(same(:)), why = sprintf('%d of %d elements of %s are out of tolerance, with a largest difference of %.6g', nnz(~same), numel(same), at, max(d(~same))); return; end
  elseif isobject(a) && isscalar(a) && ~isa(a, 'handle') && ~(isempty(absTol) && isempty(relTol)) && ~isequaln(a, b)
    % The tolerance applies to the properties of an object.
    [ok, why] = el_testequal(struct(a), struct(b), absTol, relTol, at); return
  elseif ~isequaln(a, b)
    why = sprintf('%s is different', at);
    if isnumeric(a) || islogical(a), k = find(a ~= b & ~(isnan(a) & isnan(b)), 1); why = sprintf('%s is different; element %d is %s, not %s', at, k, num2str(full(a(k)), 17), num2str(full(b(k)), 17)); end
    if ischar(a) && size(a, 1) < 2, why = sprintf('%s is ''%s'', not ''%s''', at, a, b); end
    return
  end
  ok = true; why = '';
end
)EL";

static constexpr const char unitTestClasses[] = R"EL(
classdef Test
  properties, Name = ''; ProcedureName = ''; end
  properties (Hidden), File = ''; Class = ''; Function = []; Arguments = {}; Parts = struct(); end
  methods
    function r = run(suite), r = el_runsuite(suite); end
  end
end
classdef TestResult
  properties, Name = ''; Passed = false; Failed = false; Incomplete = false; Duration = 0; Details = struct('DiagnosticRecord', {[]}); end
  methods
    function r = assertSuccess(r)
      bad = ~[r.Passed] & [r.Failed]; if any(bad), error('EigenKleid:unittest:testsFailed', '%d of %d tests failed: %s', nnz(bad), numel(r), strjoin({r(bad).Name}, ', ')); end
    end
    function t = table(r)
      t = table({r.Name}.', [r.Passed].', [r.Failed].', [r.Incomplete].', [r.Duration].', {r.Details}.', 'VariableNames', {'Name', 'Passed', 'Failed', 'Incomplete', 'Duration', 'Details'});
    end
    function disp(r)
      fprintf('  %s TestResult: %d passed, %d failed, %d incomplete, %.4g seconds\n', el_testsize(r), nnz([r.Passed]), nnz([r.Failed]), nnz([r.Incomplete]), sum([r.Duration]));
    end
  end
end
classdef TestSuite
  methods (Static)
    function s = fromFile(file, varargin), s = testsuite(file, varargin{:}); end
    function s = fromClass(c), s = el_classtests(c.Name); end
    function s = fromFolder(folder, varargin)
      for k = 1:2:numel(varargin), if strcmpi(char(varargin{k}), 'IncludingSubfolders'), varargin{k} = 'IncludeSubfolders'; end, end
      s = testsuite(folder, varargin{:});
    end
  end
end
classdef TestRunner < handle
  methods (Static)
    function r = withTextOutput(varargin), r = eigenkleid.unittest.TestRunner; end
    function r = withNoPlugins(varargin), r = eigenkleid.unittest.TestRunner; end
  end
  methods
    function r = run(~, suite), r = el_runsuite(suite); end
  end
end
)EL";

static constexpr const char unitTestFixtures[] = R"EL(
classdef Fixture < handle
  properties (Hidden), Teardowns = {}; end
  methods
    function setup(~), end
    function teardown(~), end
    function addTeardown(f, g, varargin), f.Teardowns{end+1} = {g, varargin}; end
    function g = applyFixture(f, g), g = el_applyfixture(f, g); end
  end
end
classdef WorkingFolderFixture < eigenkleid.unittest.fixtures.Fixture
  properties (SetAccess = private), Folder = ''; end
  methods
    function setup(f), f.Folder = tempname; mkdir(f.Folder); back = cd(f.Folder); f.addTeardown(@() rmdir(f.Folder, 's')); f.addTeardown(@() cd(back)); end
  end
end
classdef TemporaryFolderFixture < eigenkleid.unittest.fixtures.Fixture
  properties (SetAccess = private), Folder = ''; end
  methods
    function setup(f), f.Folder = tempname; mkdir(f.Folder); end
    function teardown(f), if isfolder(f.Folder), rmdir(f.Folder, 's'); end, end
  end
end
classdef PathFixture < eigenkleid.unittest.fixtures.Fixture
  properties (SetAccess = private), Folder = ''; end
  properties (Access = private), Before = ''; end
  methods
    function f = PathFixture(folder), f.Folder = char(folder); end
    function setup(f), f.Before = path; addpath(f.Folder); end
    function teardown(f), path(f.Before); end
  end
end
)EL";

// The constraints that verifyThat, assumeThat and assertThat take. The set follows their use in SPM12.
static constexpr const char unitTestConstraints[] = R"EL(
classdef Constraint
  properties (Hidden), Kind = ''; Args = {}; Negated = false; end
  methods
    function c = not(c), c.Negated = ~c.Negated; end
    function [ok, why] = check(c, a)
      [ok, why] = el_verdict(class(c), c.Kind, [{a}, c.Args]); if c.Negated, ok = ~ok; why = ['the value satisfies ' class(c)]; end
    end
  end
end
classdef AbsoluteTolerance
  properties, Values = []; end
  methods, function t = AbsoluteTolerance(v), t.Values = v; end, end
end
classdef RelativeTolerance
  properties, Values = []; end
  methods, function t = RelativeTolerance(v), t.Values = v; end, end
end
classdef IsEqualTo < eigenkleid.unittest.constraints.Constraint
  methods
    function c = IsEqualTo(value, option, tol)
      c.Kind = 'Equal'; c.Args = {value}; if nargin < 2, return; end
      el_check(nargin == 3 && strcmpi(char(option), 'Within'), 'IsEqualTo', 'the option must be Within, with a tolerance');
      if isa(tol, 'eigenkleid.unittest.constraints.AbsoluteTolerance'), name = 'AbsTol'; else, el_check(isa(tol, 'eigenkleid.unittest.constraints.RelativeTolerance'), 'IsEqualTo', 'the tolerance must be an AbsoluteTolerance or a RelativeTolerance'); name = 'RelTol'; end
      c.Args = {value, name, tol.Values};
    end
  end
end
classdef IsEmpty < eigenkleid.unittest.constraints.Constraint
  methods, function c = IsEmpty(), c.Kind = 'Empty'; end, end
end
)EL";

inline const char* unitTestComparisons() {
  static const std::string source = [] {
    std::string s;
    const char* const kinds[][2] = {{"IsOfClass", "Class"},
                                    {"HasField", "Field"},
                                    {"HasSize", "Size"},
                                    {"HasLength", "Length"},
                                    {"HasElementCount", "NumElements"},
                                    {"IsGreaterThan", "GreaterThan"},
                                    {"IsGreaterThanOrEqualTo", "GreaterThanOrEqual"},
                                    {"IsLessThan", "LessThan"},
                                    {"IsLessThanOrEqualTo", "LessThanOrEqual"}};
    for (const auto& k : kinds)
      s += std::string("classdef ") + k[0] +
           " < eigenkleid.unittest.constraints.Constraint\n  methods, function c = " + k[0] + "(value), c.Kind = '" +
           k[1] + "'; c.Args = {value}; end, end\nend\n";
    return s;
  }();
  return source.c_str();
}

// The class of a test case and that of the argument of a test function; each check has the forms verify, assume and
// assert.
inline const char* unitTestCase() {
  static const std::string source = [] {
    std::string s = R"EL(
classdef FunctionTestCase < eigenkleid.unittest.TestCase
  properties, TestData = struct(); end
end
classdef TestCase < handle
  properties (Hidden)
    Records = struct('Event', {}, 'Report', {}, 'Stack', {}, 'Exception', {}); Failed = false; Incomplete = false; Teardowns = {};
  end
  methods
    function addTeardown(c, f, varargin), c.Teardowns{end+1} = {f, varargin}; end
    function r = run(c, name)
      suite = el_classtests(class(c)); if nargin > 1, suite = suite(strcmp({suite.ProcedureName}, char(name))); end, r = el_runsuite(suite);
    end
    function log(~, varargin), fprintf('%s\n', char(varargin{end})); end
    function f = applyFixture(c, f), f = el_applyfixture(c, f); end
)EL";
    for (const char* family : {"verify", "assume", "assert"})
      for (const char* kind : {"True",        "False",
                               "Equal",       "NotEqual",
                               "Empty",       "NotEmpty",
                               "Size",        "Length",
                               "NumElements", "Class",
                               "InstanceOf",  "Error",
                               "Warning",     "WarningFree",
                               "GreaterThan", "GreaterThanOrEqual",
                               "LessThan",    "LessThanOrEqual",
                               "SameHandle",  "Substring",
                               "Matches",     "Fail",
                               "That"})
        s += std::string("    function ") + family + kind + "(c, varargin), el_qualify(c, '" + family + "', '" + kind +
             "', varargin); end\n";
    return s + "  end\nend\n";
  }();
  return source.c_str();
}

template <typename Config>
void Lib<Config>::registerUnitTest(In& in) {
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse && Config::classdef && Config::files) {
    in.addFunction("el_testclass",
                   [](In& in, Values& a, int) { return one(in.testClass(text(a.at(0), "Class name"))); });
    in.addFunction("el_testcopy", [](In& in, Values& a, int) { return one(in.testCopy(a.at(0))); });
    in.addScriptFunctions(unitTestFunctions);
    in.addScriptFunctions(unitTestClasses, "eigenkleid.unittest.");
    in.addScriptFunctions(unitTestFixtures, "eigenkleid.unittest.fixtures.");
    in.addScriptFunctions(unitTestCase(), "eigenkleid.unittest.");
    in.addScriptFunctions(unitTestConstraints, "eigenkleid.unittest.constraints.");
    in.addScriptFunctions(unitTestComparisons(), "eigenkleid.unittest.constraints.");
  }
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryUnitTest_H
