// Eigenkleid: library functions for tables, groups and missing values, written in the math language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryTable_H
#define Eigenkleid_LibraryTable_H

namespace Eigenkleid {
namespace internal {

static constexpr const char scriptTable[] = R"EL(
% Values below lo become lo, and values above hi become hi; NaN stays. In a table this is done for all variables with numbers,
% or for those that DataVariables gives by name, number, logical vector, function or pattern.
function B = clip(A, lo, hi, varargin)
  el_check(nargin > 2, 'clip', 'an array and two bounds are needed'); el_check((isnumeric(lo) || islogical(lo)) && (isnumeric(hi) || islogical(hi)) && isreal(lo) && isreal(hi), 'clip', 'the bounds must be real numbers'); el_check(all(all(lo <= hi)), 'clip', 'each lower bound must be a number that is not above its upper bound');
  if istable(A)
    o = el_optstruct(varargin, 'clip', {'DataVariables', 'ReplaceValues'}, struct('DataVariables', [], 'ReplaceValues', true)); n = A.Properties.VariableNames; v = o.DataVariables;
    if isempty(v), k = find(cellfun(@(q) isnumeric(A.(q)) || islogical(A.(q)), n)); elseif isa(v, 'pattern'), k = find(matches(n, v)); elseif isa(v, 'function_handle'), k = find(cellfun(@(q) all(v(A.(q))), n)); elseif isnumeric(v), k = double(v); elseif islogical(v), k = find(v); else, [ok, k] = ismember(cellstr(v), n); el_check(all(ok), 'clip', 'a variable is not in the table'); end
    B = A; for j = reshape(k, 1, []), r = clip(A.(n{j}), lo, hi); if o.ReplaceValues, B.(n{j}) = r; else, B.([n{j} '_clipped']) = r; end, end, return;
  end
  el_check(isempty(varargin), 'clip', 'the options are for tables'); el_check((isnumeric(A) || islogical(A)) && isreal(A), 'clip', 'the values must be real numbers'); B = cast(min(max(A, lo), hi), class(A)); if isfloat(A) && any(isnan(A(:))), k = isnan(A) & true(size(B)); B(k) = NaN; end
end
function tf = istabular(x), narginchk(1, 1); tf = istable(x); end
function tf = istimetable(x), narginchk(1, 1); tf = false; end
% ---- conversions ----
function C = table2cell(T)
  narginchk(1, 1); el_check(istable(T), 'table2cell', 'the argument must be a table'); n = height(T); C = cell(n, width(T));
  for k = 1:width(T), x = T{:, k}; if iscell(x) && size(x, 2) == 1, C(:, k) = x; else, for j = 1:n, C{j, k} = x(j, :); end, end, end
end
function s = table2struct(T, varargin)
  el_check(istable(T), 'table2struct', 'the first argument must be a table'); o = el_optstruct(varargin, 'table2struct', {'ToScalar'}, struct('ToScalar', false));
  names = matlab.lang.makeValidName(T.Properties.VariableNames);
  if el_opton(o.ToScalar), s = struct(); for k = 1:numel(names), s.(names{k}) = T{:, k}; end, else, s = cell2struct(table2cell(T), names, 2); s = s(:); end
end
% One variable for the values of its rows: an array when they have one class and size and are not char, else a cell array.
function v = el_tb_column(c)
  c = el_tb_onenumber(c(:)); v = c; if isempty(c) || iscell(c{1}) || ischar(c{1}) || isstruct(c{1}) || isa(c{1}, 'function_handle'), return; end, t = class(c{1}); s = size(c{1});
  if s(1) == 1 && all(cellfun(@(x) strcmp(class(x), t) && isequal(size(x), s), c)), try, v = vertcat(c{:}); catch, v = c; end, end
end
% Doubles beside integers of one class get that class.
function c = el_tb_onenumber(c)
  if isempty(c) || ~all(cellfun(@isnumeric, c)), return; end, t = unique(cellfun(@class, c, 'UniformOutput', false)); k = ~strcmp(t, 'double'); if numel(t) == 2 && nnz(k) == 1 && isinteger(feval(t{k}, 0)), c = cellfun(@(x) cast(x, t{k}), c, 'UniformOutput', false); end
end
function T = el_tb_make(v, names, rows)
  if isempty(v), T = table(); else, T = table(v{:}, 'VariableNames', cellstr(names)); end, if ~isempty(rows), T.Properties.RowNames = cellstr(rows); end
end
function T = cell2table(C, varargin)
  el_check(iscell(C) && ismatrix(C), 'cell2table', 'the first argument must be a cell matrix'); o = el_optstruct(varargin, 'cell2table', {'VariableNames', 'RowNames'}, struct('VariableNames', {{}}, 'RowNames', {{}}));
  names = o.VariableNames; if isempty(names), names = arrayfun(@(k) sprintf('Var%d', k), 1:size(C, 2), 'UniformOutput', false); end
  v = arrayfun(@(k) el_tb_column(C(:, k)), 1:size(C, 2), 'UniformOutput', false); T = el_tb_make(v, names, o.RowNames);
end
function T = struct2table(s, varargin)
  el_check(isstruct(s), 'struct2table', 'the first argument must be a structure'); o = el_optstruct(varargin, 'struct2table', {'AsArray', 'RowNames'}, struct('AsArray', false, 'RowNames', {{}})); names = fieldnames(s); v = cell(1, numel(names));
  if isscalar(s) && ~el_opton(o.AsArray), for k = 1:numel(names), v{k} = s.(names{k}); end
  elseif isscalar(s), for k = 1:numel(names), v{k} = s.(names{k}); if size(v{k}, 1) ~= 1, v(k) = {v(k)}; end, end
  else, el_check(isvector(s) || isempty(s), 'struct2table', 'the structure array must be a vector'); for k = 1:numel(names), v{k} = el_tb_column({s.(names{k})}); end, end
  T = el_tb_make(v, names, o.RowNames);
end
% ---- rows and variables ----
% ---- timetables ----
% The times are the first input, or follow from a sample rate or a time step. The names of the options, the usual names of the
% variables and the results are those of RunMat.
function TT = timetable(varargin)
  [a, o] = el_tt_options('timetable', varargin); if isempty(o.RowTimes) && isempty(o.SampleRate) && isempty(o.TimeStep), el_check(~isempty(a), 'timetable', 'the times of the rows are needed'); o.RowTimes = a{1}; a(1) = []; end
  n = o.VariableNames; if isempty(n), n = arrayfun(@(k) sprintf('Var%d', k), 1:numel(a), 'UniformOutput', false); end, T = table(a{:}, 'VariableNames', cellstr(n)); TT = el_tt_make('timetable', T, o);
end
function [a, o] = el_tt_options(name, a)
  o = struct('RowTimes', [], 'SampleRate', [], 'TimeStep', [], 'StartTime', [], 'VariableNames', {{}}, 'DimensionNames', {{}}); f = fieldnames(o);
  while numel(a) > 1 && (ischar(a{end-1}) || isstring(a{end-1})) && isscalar(string(a{end-1})) && any(strcmpi(f, char(a{end-1}))), o.(f{strcmpi(f, char(a{end-1}))}) = a{end}; a(end-1:end) = []; end
  el_check(~isempty(o.RowTimes) + ~isempty(o.SampleRate) + ~isempty(o.TimeStep) < 2, name, 'only one of RowTimes, SampleRate and TimeStep can be given');
end
function TT = el_tt_make(name, T, o)
  t = o.RowTimes; if isempty(t), k = (0:height(T)-1).'; if ~isempty(o.SampleRate), t = seconds(k / double(o.SampleRate)); else, el_check(isduration(o.TimeStep), name, 'the time step must be a duration'); t = k * o.TimeStep; end, if ~isempty(o.StartTime), t = o.StartTime + t; end, end
  el_check((isdatetime(t) || isduration(t) || isnumeric(t)) && (isvector(t) || isempty(t)), name, 'the times must be a vector of dates, durations or numbers'); n = 'Time'; if ~isempty(o.DimensionNames), n = char(o.DimensionNames{1}); end, TT = el_settimes(T, t(:), n);
end
function TT = array2timetable(A, varargin)
  [a, o] = el_tt_options('array2timetable', varargin); el_check(isempty(a), 'array2timetable', 'unknown option'); n = o.VariableNames; if isempty(n), n = arrayfun(@(k) sprintf('%s%d', 'Var', k), 1:size(A, 2), 'UniformOutput', false); end, TT = el_tt_make('array2timetable', array2table(A, 'VariableNames', cellstr(n)), o);
end
% Without other times, the first variable with dates or durations gives them.
function TT = table2timetable(T, varargin)
  el_check(istable(T), 'table2timetable', 'the first input must be a table'); [a, o] = el_tt_options('table2timetable', varargin); el_check(isempty(a), 'table2timetable', 'unknown option'); v = '';
  if ischar(o.RowTimes) || isstring(o.RowTimes), v = char(o.RowTimes); elseif isempty(o.RowTimes) && isempty(o.SampleRate) && isempty(o.TimeStep), n = T.Properties.VariableNames; k = find(cellfun(@(q) isdatetime(T.(q)) || isduration(T.(q)), n), 1); el_check(~isempty(k), 'table2timetable', 'no variable has dates or durations'); v = n{k}; end
  if ~isempty(v), o.RowTimes = T.(v); if isempty(o.DimensionNames), o.DimensionNames = {v, 'Variables'}; end, T.(v) = []; end, TT = el_tt_make('table2timetable', T, o);
end
function T = timetable2table(TT, varargin)
  el_check(istimetable(TT), 'timetable2table', 'the first input must be a timetable'); o = el_optstruct(varargin, 'timetable2table', {'ConvertRowTimes'}, struct('ConvertRowTimes', true)); T = el_settimes(TT); if ~o.ConvertRowTimes, return; end
  n = TT.Properties.DimensionNames{1}; T = [table(TT.(n), 'VariableNames', {n}), T];
end
% In the order of the times, or of variables.
function [TT, i] = el_tt_sortrows(TT, v, varargin)
  n = TT.Properties.DimensionNames{1}; if nargin < 2 || strcmp(char(v), n), [~, i] = sort(TT.(n), varargin{:}); else, [~, i] = sortrows(timetable2table(TT), v, varargin{:}); end, TT = TT(i, :);
end
function y = head(x, n), if nargin < 2, n = 8; end, y = el_tb_part(x, n, true); end
function y = tail(x, n), if nargin < 2, n = 8; end, y = el_tb_part(x, n, false); end
function y = el_tb_part(x, n, first)
  el_check(isnumeric(n) && isscalar(n) && n >= 0 && n == fix(n), 'head', 'the number of rows must be an integer that is not negative'); m = size(x, 1); n = min(double(n), m); if first, r = 1:n; else, r = m-n+1:m; end, q = repmat({':'}, 1, ndims(x) - 1); y = x(r, q{:});
end
% The numbers of variables that are given by names, numbers or a mask.
function k = el_tb_vars(T, v, who)
  names = T.Properties.VariableNames;
  if islogical(v), k = find(v(:)'); elseif isnumeric(v), k = double(v(:)'); elseif isa(v, 'function_handle'), k = find(cellfun(@(j) v(T{:, j}), num2cell(1:numel(names)))); else, v = cellstr(v); [tf, k] = ismember(v(:)', names); if ~all(tf), error(['Eigenkleid:' who ':badVariable'], '%s: the table has no variable ''%s''', who, v{find(~tf, 1)}); end, end
  el_check(all(k >= 1 & k <= numel(names) & k == fix(k)), who, 'a number of a variable is not valid');
end
function T = removevars(T, v)
  narginchk(2, 2); el_check(istable(T), 'removevars', 'the first argument must be a table'); keep = true(1, width(T)); keep(el_tb_vars(T, v, 'removevars')) = false; T = T(:, keep);
end
function T = renamevars(T, v, new)
  narginchk(3, 3); el_check(istable(T), 'renamevars', 'the first argument must be a table'); k = el_tb_vars(T, v, 'renamevars'); new = cellstr(new); el_check(numel(k) == numel(new), 'renamevars', 'the numbers of old and new names must match'); names = T.Properties.VariableNames; names(k) = new; T.Properties.VariableNames = names;
end
function r = varfun(f, T, varargin)
  el_check(isa(f, 'function_handle') && istable(T), 'varfun', 'a function handle and a table are needed'); o = el_optstruct(varargin, 'varfun', {'OutputFormat', 'InputVariables'}, struct('OutputFormat', 'table', 'InputVariables', true(1, width(T))));
  k = el_tb_vars(T, o.InputVariables, 'varfun'); c = arrayfun(@(j) f(T{:, j}), k, 'UniformOutput', false); n = func2str(f); if n(1) == '@', n = 'Fun'; end
  switch lower(char(o.OutputFormat)), case 'uniform', el_check(all(cellfun(@isscalar, c)), 'varfun', 'each result must be a scalar for the format uniform'); r = [c{:}]; case 'cell', r = c; case 'table', r = el_tb_make(c, strcat(n, '_', T.Properties.VariableNames(k)), {}); otherwise, error('Eigenkleid:varfun:badOption', 'varfun: the format must be table, uniform or cell'); end
end
% The place of each row in the order of each variable, as numbers.
function J = el_tb_order(T, k)
  J = zeros(height(T), numel(k)); for i = 1:numel(k), x = T{:, k(i)}; if size(x, 2) == 1, [~, ~, j] = unique(x); else, [~, ~, j] = unique(x, 'rows'); end, J(:, i) = j(:); end
end
function [T, i] = el_tb_sortrows(T, v, d)
  if nargin < 2 || isempty(v), v = 1:width(T); end, if nargin < 3, d = 'ascend'; end, down = false(1, width(T));
  if isnumeric(v), down = v(:)' < 0; v = abs(v); elseif strcmpi(v, 'RowNames') & ~any(strcmp(T.Properties.VariableNames, 'RowNames')), [~, i] = sort(T.Properties.RowNames); if strncmpi(d, 'd', 1), i = flipud(i); end, T = T(i, :); return; end
  k = el_tb_vars(T, v, 'sortrows'); d = cellstr(d); d = strncmpi(d(:)', 'd', 1); if nargin > 2, down = d; end, down = down(1:min(end, numel(k))); s = ones(1, numel(k)); s(down & true(1, numel(k))) = -1; [~, i] = sortrows(el_tb_order(T, k), s .* (1:numel(k))); T = T(i, :);
end
function [U, i, j] = el_tb_unique(T, varargin)
  if width(T) == 0, U = T; i = zeros(0, 1); j = i; return; end, q = varargin(~strcmp(varargin, 'rows')); [~, i, j] = unique(el_tb_order(T, 1:width(T)), 'rows', q{:}); U = T(i, :);
end
% ---- groups ----
% The number of the group of each element (NaN for none) and the values of the groups; bins are 'none', edges or a number.
function [j, key] = el_tb_groups(g, bins, empties, right, who)
  g = g(:); n = numel(g); j = NaN(n, 1);
  if ischar(bins) || isstring(bins) || isempty(bins)
    el_check(isempty(bins) || strcmpi(bins, 'none'), who, 'the bins must be ''none'', edges or a number of bins'); m = ismissing(g); [key, ~, i] = unique(g(~m)); key = key(:); j(~m) = i; if any(m), j(m) = numel(key) + 1; key = [key; g(find(m, 1))]; end, return;
  end
  el_check(isnumeric(g) && isnumeric(bins), who, 'bins need numbers'); if isscalar(bins), a = min(g); b = max(g); bins = linspace(double(a), double(b), double(bins) + 1); end
  m = numel(bins) - 1; key = strings(m, 1); c = zeros(m, 1);
  for k = 1:m
    a = bins(k); b = bins(k+1); if right, in = g <= b & (g > a | k == 1 & g == a); f = '(%s, %s]'; if k == 1, f(1) = '['; end, else, in = g >= a & (g < b | k == m & g == b); f = '[%s, %s)'; if k == m, f(end) = ']'; end, end
    j(in) = k; c(k) = nnz(in); key(k) = sprintf(f, num2str(a), num2str(b));
  end
  if ~empties, i = cumsum(c > 0); j(~isnan(j)) = i(j(~isnan(j))); key = key(c > 0); end
end
function [bins, o, a] = el_tb_groupoptions(a, who)
  bins = []; if ~isempty(a) && (isnumeric(a{1}) || numel(a) > 1 && any(strcmpi(char(a{1}), {'none'})) || isscalar(a) && (ischar(a{1}) || isstring(a{1})) && strcmpi(a{1}, 'none')), bins = a{1}; a(1) = []; end
  k = find(cellfun(@(x) (ischar(x) || isstring(x)) && any(strcmpi(x, {'IncludeEmptyGroups', 'IncludedEdge', 'IncludeMissingGroups'})), a), 1); if isempty(k), k = numel(a) + 1; end
  o = el_optstruct(a(k:end), who, {'IncludeEmptyGroups', 'IncludedEdge', 'IncludeMissingGroups'}, struct('IncludeEmptyGroups', false, 'IncludedEdge', 'left', 'IncludeMissingGroups', true)); a = a(1:k-1);
end
function [n, key, p] = groupcounts(g, varargin)
  if istable(g)
    el_check(nargin == 2, 'groupcounts', 'a table and its variables are needed'); k = el_tb_vars(g, varargin{1}, 'groupcounts'); [i, j] = el_tb_rowgroups(g, k); n = g(i, k); if ~isempty(n.Properties.RowNames), n.Properties.RowNames = {}; end, c = accumarray(j, 1, [numel(i), 1]); n.GroupCount = c; n.Percent = 100 * c / sum(c); return;
  end
  [bins, o, a] = el_tb_groupoptions(varargin, 'groupcounts'); el_check(isempty(a), 'groupcounts', 'unknown argument'); [j, key] = el_tb_groups(g, bins, el_opton(o.IncludeEmptyGroups), strcmpi(o.IncludedEdge, 'right'), 'groupcounts');
  if ~el_opton(o.IncludeMissingGroups), m = ismissing(key); key(m) = []; j(j > numel(key)) = NaN; end, n = accumarray(j(~isnan(j)), 1, [size(key, 1), 1]); p = 100 * n / sum(n);
end
% The first row of each group, and the group of each row, for all combinations of the variables k that occur.
function [i, j] = el_tb_rowgroups(T, k)
  if height(T) == 0, i = zeros(0, 1); j = i; return; end
  J = zeros(height(T), numel(k)); for q = 1:numel(k), x = T{:, k(q)}; el_check(size(x, 2) == 1, 'groupsummary', 'a variable for the groups must have one column'); J(:, q) = el_tb_groups(x, [], false, false, 'groupsummary'); end, [~, i, j] = unique(J, 'rows', 'first'); j = j(:);
end
function [f, name] = el_tb_method(m, who)
  if isa(m, 'function_handle'), f = m; name = 'fun1'; return; end, name = lower(char(m)); v = @(x) x(~ismissing(x));
  switch name
    case {'mean', 'median', 'mode', 'var', 'std'}, g = str2func(name); f = @(x) el_tb_reduced(g, v(x));
    case {'min', 'max'}, g = str2func(name); f = @(x) el_tb_reduced(g, v(x));
    case 'range', f = @(x) el_tb_reduced(@(y) max(y) - min(y), v(x));
    case 'sum', f = @(x) sum(v(x));
    case 'nummissing', f = @(x) nnz(ismissing(x));
    case 'nnz', f = @(x) nnz(v(x));
    otherwise, error(['Eigenkleid:' who ':badMethod'], '%s: unknown method ''%s''', who, char(m));
  end
end
function y = el_tb_reduced(f, x), if isempty(x), y = NaN; else, y = f(x); end, end
function b = el_tb_apply(f, x, j, n)
  b = cell(n, size(x, 2)); for k = 1:n, for c = 1:size(x, 2), b{k, c} = f(x(j == k, c)); end, end
  r = cell(n, 1); for k = 1:n, r{k} = [b{k, :}]; end, if n == 0, b = zeros(0, size(x, 2)); else, b = vertcat(r{:}); end
end
% [b, groups, counts] = groupsummary(x, g, bins, method), or a table for groupsummary(T, groups, methods, variables)
function [b, key, n] = groupsummary(x, g, varargin)
  el_check(nargin > 1, 'groupsummary', 'the data and the groups are needed');
  if istable(x)
    k = el_tb_vars(x, g, 'groupsummary'); [i, j] = el_tb_rowgroups(x, k); b = x(i, k); if ~isempty(b.Properties.RowNames), b.Properties.RowNames = {}; end, b.GroupCount = accumarray(j, 1, [numel(i), 1]); if isempty(varargin), return; end
    m = varargin{1}; if ~iscell(m) && ~isstring(m), m = {m}; elseif isstring(m), m = cellstr(m); end, names = x.Properties.VariableNames; if numel(varargin) > 1, v = el_tb_vars(x, varargin{2}, 'groupsummary'); else, v = setdiff(1:numel(names), k); v = v(cellfun(@(q) isnumeric(x{:, q}) || islogical(x{:, q}), num2cell(v))); end
    for q = v, for r = 1:numel(m), [f, name] = el_tb_method(m{r}, 'groupsummary'); b.([name '_' names{q}]) = el_tb_apply(f, x{:, q}, j, numel(i)); end, end, return;
  end
  [bins, o, a] = el_tb_groupoptions(varargin, 'groupsummary'); el_check(isscalar(a), 'groupsummary', 'one method is needed'); [j, key] = el_tb_groups(g, bins, el_opton(o.IncludeEmptyGroups), strcmpi(o.IncludedEdge, 'right'), 'groupsummary');
  if isvector(x) && isvector(g), x = x(:); end, el_check(size(x, 1) == numel(j), 'groupsummary', 'the data and the groups must have the same number of rows'); if ~el_opton(o.IncludeMissingGroups), m = ismissing(key); key(m) = []; j(j > numel(key)) = NaN; end
  f = el_tb_method(a{1}, 'groupsummary'); b = el_tb_apply(f, x, j, size(key, 1)); n = accumarray(j(~isnan(j)), 1, [size(key, 1), 1]);
end
% ---- missing values ----
function tf = el_tb_missing(T)
  tf = false(size(T)); for k = 1:width(T), x = T{:, k}; if iscell(x) && ~iscellstr(x), continue; end, m = ismissing(x); if ischar(x), m = all(m, 2); end, tf(:, k) = any(m, 2); end
end
function [b, m] = rmmissing(a, dim)
  el_check(istable(a) || ismatrix(a), 'rmmissing', 'the array must have two dimensions'); t = ismissing(a); if nargin < 2, dim = 1; if ~istable(a) && isrow(a), dim = 2; end, end, el_check(isnumeric(dim) && isscalar(dim) && any(dim == [1 2]), 'rmmissing', 'the dimension must be 1 or 2');
  if dim == 1, m = any(t, 2); b = a(~m, :); else, m = any(t, 1); b = a(:, ~m); end
end
function a = standardizeMissing(a, v)
  narginchk(2, 2); if istable(a), for k = 1:width(a), x = a{:, k}; if isfloat(x) && (isnumeric(v) || iscell(v)) || iscellstr(x) || isstring(x), n = a.Properties.VariableNames{k}; a.(n) = standardizeMissing(x, v); end, end, return; end
  if iscell(v), t = v(cellfun(@(q) ischar(q) || isstring(q), v)); q = v(cellfun(@isnumeric, v)); q = [q{:}]; elseif isnumeric(v), q = v; t = {}; else, q = []; t = cellstr(v); end
  if isfloat(a), if ~isempty(q), a(ismember(a, q)) = NaN; end, elseif iscellstr(a), if ~isempty(t), a(ismember(a, t)) = {''}; end, elseif isstring(a), if ~isempty(t), a(ismember(a, t)) = ""; end, end
end
function [a, m] = fillmissing(a, method, varargin)
  el_check(nargin > 1 && (ischar(method) || isstring(method)), 'fillmissing', 'a method is needed'); method = lower(char(method)); v = [];
  if strcmp(method, 'constant'), el_check(~isempty(varargin), 'fillmissing', 'the method constant needs a value'); v = varargin{1}; varargin(1) = []; else, el_check(any(strcmp(method, {'previous', 'next', 'nearest', 'linear'})), 'fillmissing', 'the method must be constant, previous, next, nearest or linear'); end
  if istable(a)
    el_check(isempty(varargin), 'fillmissing', 'options are not supported for tables'); m = false(size(a));
    for k = 1:width(a), x = a{:, k}; if iscell(x) && ~iscellstr(x) || isnumeric(v) && ~isempty(v) && ~isnumeric(x), continue; end, w = v; if numel(v) > 1 && ~ischar(v), w = v(k); end, if iscell(w), w = w{1}; end, if (ischar(w) || isstring(w)) && isnumeric(x), continue; end, n = a.Properties.VariableNames{k}; if isempty(v), [y, q] = fillmissing(x, method, 1); else, [y, q] = fillmissing(x, method, w, 1); end, a.(n) = y; m(:, k) = any(q, 2); end, return;
  end
  m = ismissing(a); dim = find(size(a) ~= 1, 1); if isempty(dim), dim = 1; end, if ~isempty(varargin), dim = varargin{1}; el_check(isnumeric(dim) && isscalar(dim) && dim >= 1 && dim == fix(dim), 'fillmissing', 'the dimension must be a positive integer'); end
  if strcmp(method, 'constant')
    if iscell(a), a(m) = {char(v)}; return; end, if isscalar(v) || ischar(v), a(m) = v; return; end, n = size(a); n(dim) = 1; el_check(numel(v) == prod(n), 'fillmissing', 'one value for each column is needed'); n = size(a, dim); v = repmat(reshape(v, [ones(1, 0), el_tb_sized(size(a), dim)]), el_tb_repeated(ndims(a), dim, n)); a(m) = v(m); return;
  end
  if dim > ndims(a), return; end, p = [dim, 1:dim-1, dim+1:ndims(a)]; b = permute(a, p); s = size(b); b = reshape(b, s(1), []); q = reshape(permute(m, p), s(1), []);
  for c = 1:size(b, 2)
    i = find(~q(:, c)); j = find(q(:, c)); if isempty(i) || isempty(j), continue; end, before = zeros(s(1), 1); before(i) = i; before = cummax(before); after = inf(s(1), 1); after(i) = i; after = flipud(cummin(flipud(after))); x = b(:, c);
    switch method
      case 'previous', k = j(before(j) > 0); x(k) = x(before(k)); case 'next', k = j(isfinite(after(j))); x(k) = x(after(k));
      case 'nearest', d = before(j); e = after(j); w = e; k = d > 0 & (j - d <= e - j | ~isfinite(e)); w(k) = d(k); x(j) = x(w);
      case 'linear', d = before(j); e = after(j); d(d == 0) = e(d == 0); e(~isfinite(e)) = d(~isfinite(e)); w = (j - d) ./ max(e - d, 1); x(j) = x(d) + w .* (x(e) - x(d));
    end
    b(:, c) = x;
  end
  a = ipermute(reshape(b, s), p);
end
function s = el_tb_sized(s, dim), s(dim) = 1; end
function r = el_tb_repeated(n, dim, k), r = ones(1, n); r(dim) = k; end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryTable_H
