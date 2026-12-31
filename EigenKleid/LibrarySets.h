// EigenKleid: set functions written in the interpreted language: options, index outputs and tolerances.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibrarySets_H
#define EigenKleid_LibrarySets_H

namespace EigenKleid {
namespace internal {

static constexpr const char scriptSetFunctions[] = R"EL(
% how is the option for unique; old: the last occurrences count, and the shapes follow the rules of 'legacy'.
function [rows, how, old] = el_setopts(opts, name)
  rows = false; how = 'sorted'; old = false; el_check(sum(ismember(lower(cellfun(@char, opts, 'UniformOutput', false)), {'stable', 'sorted', 'legacy'})) < 2, name, 'conflicting options');
  for k = 1:numel(opts)
    o = lower(char(opts{k}));
    if strcmp(o, 'rows'), rows = true;
    elseif strcmp(o, 'legacy'), old = true; how = 'last';
    elseif any(strcmp(o, {'stable', 'sorted'})), how = o;
    else, error(['EigenKleid:' name ':badOption'], '%s: invalid option ''%s''', name, o);
    end
  end
end
function a = el_dense(a), if issparse(a), a = full(a); end, end
function [a, b] = el_setargs(a, b, rows)
  if ischar(a) && (iscell(b) || isstring(b)), a = cellstr(a); end
  if ischar(b) && (iscell(a) || isstring(a)), b = cellstr(b); end
  if isnumeric(a) && isempty(a) && iscell(b), a = {}; end
  if isnumeric(b) && isempty(b) && iscell(a), b = {}; end
  if ~rows, a = el_dense(a); b = el_dense(b); end
end
% An index output: a column, or a row for a row result with 'legacy'.
function i = el_setindex(i, asRow), if asRow, i = reshape(i, 1, []); else, i = reshape(i, [], 1); end, end
function tf = el_oldrow(a, b), tf = ~(iscolumn(a) && iscolumn(b)); end
function [c, i, j] = el_unique_rows(a, stable, last)
  n = size(a, 1);
  if n == 0, c = a; i = zeros(0, 1); j = i; return; end
  [s, p] = sortrows(a); new = [true; full(any(s(2:n, :) ~= s(1:n-1, :), 2))]; g = cumsum(new); j = zeros(n, 1); j(p) = g;
  if last, i = p([new(2:n); true]); else, i = p(new); end
  if stable, [i, o] = sort(i); q = zeros(numel(o), 1); q(o) = 1:numel(o); j = q(j); j = j(:); end
  c = a(i, :);
end
function [c, i, j] = el_unique_complex(a, stable, last)
  [s, p] = sort(a(:)); n = numel(s); if n == 0, c = a; i = zeros(0, 1); j = i; return; end
  new = [true; s(2:n) ~= s(1:n-1)]; g = cumsum(new); j = zeros(n, 1); j(p) = g;
  if last, i = p([new(2:n); true]); else, i = p(new); end
  if stable, [i, o] = sort(i); q = zeros(numel(o), 1); q(o) = 1:numel(o); j = q(j); j = j(:); end
  c = a(i); if isrow(a), c = reshape(c, 1, []); else, c = c(:); end
end
function [tf, loc] = el_ismember_rows(a, b, last)
  if size(a, 2) ~= size(b, 2) && ~isempty(b)
    error('EigenKleid:ISMEMBER:AandBColnumAgree', 'A and B must have the same number of columns');
  end
  na = size(a, 1); nb = size(b, 1);
  if na == 0 || nb == 0, tf = false(na, 1); loc = zeros(na, 1); return; end
  [~, ~, j] = unique([a; b], 'rows');
  at = zeros(max(j), 1); jb = j(na+1:end); k = nb:-1:1; if nargin > 2 && last, k = 1:nb; end
  at(jb(k)) = k; loc = at(j(1:na)); loc = loc(:); tf = loc > 0;
end
function [c, ia] = setdiff(a, b, varargin)
  narginchk(2, 5);
  [rows, how, old] = el_setopts(varargin, 'setdiff'); [a, b] = el_setargs(a, b, rows); row = false;
  if rows
    keep = find(~ismember(a, b, 'rows')); [c, i] = unique(a(keep, :), 'rows', how);
  else
    row = isrow(a); if old, row = el_oldrow(a, b); end
    a = a(:); keep = find(~ismember(a, b(:))); [c, i] = unique(a(keep), how); c = c(:);
    if row, c = reshape(c, 1, []); elseif isempty(c) && isempty(a) && isnumeric(a), c = zeros(0, 1, 'like', a); end
  end
  ia = el_setindex(keep(i), old && row);
end
function [c, ia, ib] = intersect(a, b, varargin)
  narginchk(2, 5);
  [rows, how, old] = el_setopts(varargin, 'intersect'); row = false;
  if ~rows && (isempty(a) || isempty(b)) && (iscell(a) || iscell(b) || ischar(a) || ischar(b))
    if iscell(a) || iscell(b), c = {}; else, c = ''; end
    ia = zeros(0, 1); ib = ia; return;
  end
  [a, b] = el_setargs(a, b, rows); loc = {}; if old, loc = {'legacy'}; end
  if rows
    [u, i] = unique(a, 'rows', how); [tf, loc] = ismember(u, b, 'rows', loc{:}); c = u(tf, :); if issparse(b), c = sparse(c); end
  else
    row = isrow(a) && isrow(b) || isscalar(a) && isrow(b) || isrow(a) && isscalar(b); if old, row = el_oldrow(a, b); end
    a = a(:); b = b(:); [u, i] = unique(a, how); [tf, loc] = ismember(u, b, loc{:}); c = u(tf); c = c(:);
    if row, c = reshape(c, 1, []); end
  end
  ia = el_setindex(i(tf), old && row); ib = el_setindex(loc(tf), old && row);
end
function [c, ia, ib] = union(a, b, varargin)
  narginchk(2, 5);
  [rows, how, old] = el_setopts(varargin, 'union'); el_check(~(rows && (iscell(a) || iscell(b))), 'union', 'rows need matrices');
  column = iscell(a) && isnumeric(b) && isempty(b) || iscell(b) && isnumeric(a) && isempty(a) || iscell(a) && iscell(b) && isempty(a) && isempty(b);
  [a, b] = el_setargs(a, b, rows); row = false;
  if rows
    el_check(ismatrix(a) && ismatrix(b), 'union', 'rows need matrices'); na = size(a, 1); [c, i] = unique([a; b], 'rows', how);
  else
    row = ~column && (isrow(a) || isempty(a)) && (isrow(b) || isempty(b)) && ~(iscolumn(a) && iscolumn(b) && ~(isscalar(a) && isscalar(b)));
    if old && ~column, row = el_oldrow(a, b); end
    na = numel(a); if na == 0 && isempty(b) && iscell(a), c = cell(0, 1); i = zeros(0, 1); else, [c, i] = unique([a(:); b(:)], how); c = c(:); end
    if row, c = reshape(c, 1, []); end
  end
  ia = el_setindex(i(i <= na), old && row); ib = el_setindex(i(i > na) - na, old && row);
end
function [c, ia, ib] = setxor(a, b, varargin)
  narginchk(2, 5);
  [rows, how, old] = el_setopts(varargin, 'setxor');
  [x, ia] = setdiff(a, b, varargin{:}); [y, ib] = setdiff(b, a, varargin{:});
  if rows
    c = [x; y]; if ~strcmp(how, 'stable'), c = sortrows(c); end
  else
    c = [x(:); y(:)]; if ~strcmp(how, 'stable'), c = sort(c); end
    row = isrow(a) && isrow(b) || isrow(a) && isempty(b) || isempty(a) && isrow(b); if old, row = el_oldrow(a, b); end
    if row, c = reshape(c, 1, []); end
    ia = el_setindex(ia, old && row); ib = el_setindex(ib, old && row); if isequal(a, []), ia = []; end, if isequal(b, []), ib = []; end
  end
end
% The options of uniquetol and ismembertol. The tolerance is relative to the largest magnitude, or to DataScale.
function [tol, rows, scale, every] = el_tolopts(name, a, o, x, columns)
  rows = false; scale = []; every = false; tol = []; if ~isempty(o) && ~(ischar(o{1}) || isstring(o{1})), tol = o{1}; o(1) = []; end
  el_check(isempty(tol) || isfloat(tol) && isscalar(tol) && isreal(tol), name, 'the tolerance must be a real scalar');
  if isempty(tol), if isa(a, 'single'), tol = 1e-6; else, tol = 1e-12; end, end
  el_check(mod(numel(o), 2) == 0 && all(cellfun(@(q) ischar(q) || isstring(q), o(1:2:end))), name, 'the options must be given as name and value pairs');
  for k = 1:2:numel(o)
    v = o{k+1};
    switch lower(char(o{k}))
      case 'byrows', el_check(isscalar(v) && (islogical(v) || isnumeric(v)), name, 'ByRows must be true or false'); rows = logical(v);
      case 'outputallindices', el_check(isscalar(v) && (islogical(v) || isnumeric(v)), name, 'OutputAllIndices must be true or false'); every = logical(v);
      case 'datascale', el_check(isfloat(v) && isreal(v) && isvector(v) && ~any(isnan(v)) && all(v > 0), name, 'DataScale must be positive'); scale = v(:).';
      otherwise, error(['EigenKleid:' name ':badOption'], '%s: unknown option ''%s''', name, char(o{k}));
    end
  end
  el_check(isempty(scale) || isscalar(scale) || rows && numel(scale) == columns, name, 'DataScale must be a scalar, or have one element for each column');
  if isempty(scale)
    x = abs(x); x(~isfinite(x)) = 0; if rows, scale = max(x, [], 1); else, scale = max(x(:)); end, if isempty(scale), scale = 0; end
  end
end
% Each group starts at the smallest value that is left and holds the values within the tolerance above it.
function [c, ia, ic] = uniquetol(a, varargin)
  el_check(isfloat(a) && isreal(a), 'uniquetol', 'the input must be real and floating point');
  [tol, rows, scale, every] = el_tolopts('uniquetol', a, varargin, full(a), size(a, 2)); lim = tol * scale; el_check(~rows || ismatrix(a), 'uniquetol', 'ByRows needs a matrix');
  if rows
    n = size(a, 1); [s, p] = sortrows(full(a)); g = zeros(n, 1); first = zeros(0, 1); left = true(n, 1); k = 1;
    while k <= n
      if left(k), e = k; while e < n && s(e+1, 1) - s(k, 1) <= lim(1), e = e + 1; end, m = left(k:e) & all(abs(s(k:e, :) - s(k, :)) <= lim, 2); m(1) = true; m = k - 1 + find(m); first(end+1, 1) = k; g(m) = numel(first); left(m) = false; end
      k = k + 1; if isempty(s), g(:) = 1; first = ones(min(n, 1), 1); break; end
    end
    c = s(first, :); if isempty(a), c = a(1:numel(first), :); end
  else
    v = full(a(:)); [s, p] = sort(v); n = numel(s); g = zeros(n, 1); m = sum(~isnan(s)); same = false(n, 1); d = s(2:m) - s(1:m-1); same(2:m) = d <= lim | s(2:m) == s(1:m-1); first = find(~same); first = first(:);
    run = [first(2:end) - 1; n]; run = run(1:numel(first)); w = find(s(run) - s(first) > lim); extra = zeros(0, 1);   % groups whose chain is longer than the tolerance
    for j = w(:).', k = first(j); for q = k+1:run(j), if s(q) - s(k) > lim, k = q; extra(end+1, 1) = q; end, end, end
    first = sort([first; extra]); mark = zeros(n, 1); mark(first) = 1; g = cumsum(mark); c = s(first); if issparse(a), c = sparse(c); end
    if size(a, 1) == 1, c = reshape(c, 1, []); else, c = reshape(c, [], 1); end
  end
  ic = zeros(n, 1); ic(p) = g; ia = reshape(p(first), [], 1); if every && n > 0, ia = accumarray(ic, (1:n)', [numel(first) 1], @(q) {sort(q)}); end
end
% The lowest index of an element (or row) of b within the tolerance.
function [tf, loc] = ismembertol(a, b, varargin)
  el_check(nargin > 1 && isfloat(a) && isfloat(b), 'ismembertol', 'two floating point arrays are needed'); one = a; if isa(b, 'single'), one = b; end
  rows = any(cellfun(@(o) (ischar(o) || isstring(o)) && strcmpi(o, 'ByRows'), varargin)); a = full(a); b = full(b);
  if rows && ~isempty(a) && ~isempty(b), el_check(ismatrix(a) && ismatrix(b) && size(a, 2) == size(b, 2), 'ismembertol', 'the matrices must have the same number of columns'); both = [a; b]; else, both = [a(:); b(:)]; end
  [tol, rows, scale, every] = el_tolopts('ismembertol', one, varargin, both, size(b, 2)); lim = tol * scale; list = {};
  if rows
    n = size(a, 1); tf = false(n, 1); loc = zeros(n, 1); if every, list = cell(n, 1); end
    if ~isempty(b), for k = 1:n, j = find(all(abs(b - a(k, :)) <= lim, 2)); if ~isempty(j), tf(k) = true; loc(k) = j(1); end, if every, if isempty(j), j = 0; end, list{k} = j; end, end, end
  else
    tf = false(size(a)); loc = zeros(size(a)); if every, list = cell(size(a)); end
    if isreal(a) && isreal(b) && ~every
      f = find(~isnan(b)); [s, p] = unique(b(f)); p = f(p); p = p(:); s = s(:); m = numel(s); q = a(:); nq = numel(q);
      [~, o] = sort([q - lim; s]); w = cumsum(o > nq); lo = zeros(nq + m, 1); lo(o) = w; lo = lo(1:nq);     % the elements of b below the interval
      [~, o] = sort([s; q + lim]); w = cumsum(o <= m); hi = zeros(nq + m, 1); hi(o) = w; hi = hi(m+1:end);   % the elements up to its end
      k = find(hi > lo & ~isnan(q)); tf(k) = true; loc(k) = p(lo(k) + 1); for j = k(hi(k) - lo(k) > 1).', loc(j) = min(p(lo(j)+1:hi(j))); end
    else
      for k = 1:numel(a), j = find(abs(b(:) - a(k)) <= lim); if ~isempty(j), tf(k) = true; loc(k) = j(1); end, if every, if isempty(j), j = 0; end, list{k} = j; end, end
    end
  end
  if every, loc = list; end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibrarySets_H
