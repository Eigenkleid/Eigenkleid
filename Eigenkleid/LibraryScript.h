// Eigenkleid: library functions written in the interpreted language; the interpreter compiles them on first use.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryScript_H
#define Eigenkleid_LibraryScript_H

namespace Eigenkleid {
namespace internal {

// ---- pulses and digits of numbers ----
static constexpr const char signalPulses[] = R"EL(
% 1 in the interval [-w/2, w/2), else 0; a triangle with the same width and its peak at s * w / 2.
function y = rectpuls(t, w), if nargin < 2, w = 1; end, el_check(isnumeric(t) && isreal(t) && isnumeric(w) && isscalar(w) && w > 0, 'rectpuls', 'real times and a positive width are needed'); y = double(t >= -w / 2 & t < w / 2); end
function y = tripuls(t, w, s)
  if nargin < 2, w = 1; end, if nargin < 3, s = 0; end, el_check(isnumeric(t) && isreal(t) && isscalar(w) && w > 0 && isscalar(s) && abs(s) <= 1, 'tripuls', 'real times, a positive width and a skew from -1 to 1 are needed');
  p = s * w / 2; y = zeros(size(t)); k = t >= -w / 2 & t < p; y(k) = (t(k) + w / 2) / (p + w / 2); k = t >= p & t < w / 2; y(k) = (w / 2 - t(k)) / (w / 2 - p); y(t == p) = 1;
end
% The sum of pulses at the delays d; a second column of d has their heights. f is a function or the samples of one pulse
% with the rate fs, between which method interpolates.
function y = pulstran(t, d, f, varargin)
  el_check(nargin > 2 && isnumeric(t) && isnumeric(d), 'pulstran', 'times, delays and a pulse are needed'); if size(d, 2) == 2 && size(d, 1) > 1, a = d(:, 2); d = d(:, 1); else, a = ones(numel(d), 1); end
  if isnumeric(f), fs = 1; method = 'linear'; for k = 1:numel(varargin), if isnumeric(varargin{k}), fs = varargin{k}; else, method = char(varargin{k}); end, end, p = f(:); at = (0:numel(p)-1).' / fs; f = @(s) reshape(interp1(at, p, s(:), method, 0), size(s)); varargin = {}; elseif ~isa(f, 'function_handle'), f = str2func(char(f)); end
  y = zeros(size(t)); for k = 1:numel(d), y = y + a(k) * f(t - d(k), varargin{:}); end
end
% The numbers of the rows of digits b, whose first digit is the lowest one unless flag is 'left-msb', and back.
function d = bi2de(b, varargin)
  [p, left] = el_digitoptions('bi2de', varargin); el_check(isnumeric(b) || islogical(b), 'bi2de', 'the digits must be numeric'); b = double(b); if isempty(p), p = 2; end, el_check(isscalar(p) && p > 1 && p == fix(p), 'bi2de', 'the base must be an integer above 1');
  el_check(ismatrix(b) && all(b(:) >= 0 & b(:) < p & b(:) == fix(b(:))), 'bi2de', 'a digit does not fit the base'); if left, b = fliplr(b); end, d = b * (p .^ (0:size(b, 2)-1)).';
end
function b = de2bi(d, varargin)
  k = find(cellfun(@(q) ischar(q) || isstring(q), varargin), 1); if isempty(k), k = numel(varargin) + 1; end, n = []; if k > 1, n = double(varargin{1}); varargin(1) = []; end, [p, left] = el_digitoptions('de2bi', varargin); if isempty(p), p = 2; end
  el_check(isnumeric(d) || islogical(d), 'de2bi', 'the numbers must be numeric'); d = double(d(:)); el_check(all(d >= 0 & d == fix(d) & isfinite(d)), 'de2bi', 'the numbers must be nonnegative integers'); el_check(isscalar(p) && p > 1 && p == fix(p), 'de2bi', 'the base must be an integer above 1');
  m = 1; while any(d >= p^m), m = m + 1; end, if isempty(n), n = m; end, el_check(isscalar(n) && n >= m, 'de2bi', 'the numbers need more digits'); b = mod(floor(d ./ p.^(0:n-1)), p); if left, b = fliplr(b); end
end
function [p, left] = el_digitoptions(name, a)
  p = []; left = false; for k = 1:numel(a), if ischar(a{k}) || isstring(a{k}), el_check(any(strcmpi(a{k}, {'left-msb', 'right-msb'})), name, 'the order must be left-msb or right-msb'); left = strcmpi(a{k}, 'left-msb'); else, p = double(a{k}); end, end
end
)EL";

// ---- sets and sorting ----
static constexpr const char scriptSets[] = R"EL(
function [b, idx] = sortrows(a, cols, dirs)
  el_check(nargin < 2 || ischar(cols) || isstring(cols) || iscell(cols) || isvector(cols) || isempty(cols), 'sortrows', 'the columns must be a vector');
  if ndims(a) > 2, error('Eigenkleid:sortrows:notMatrix', 'sortrows: the input must be a matrix'); end
  if issparse(a) && isreal(a) && (nargin < 2 || isempty(cols) && nargin < 3), idx = el_sparse_roworder(a); b = a(idx, :); return; end
  if nargin < 2 || isempty(cols), cols = 1:size(a, 2); end
  if ischar(cols) || isstring(cols), dirs = cols; cols = 1:size(a, 2); end
  cols = cols(:).'; down = cols < 0; cols = abs(cols);
  if exist('dirs', 'var')
    dirs = cellstr(dirs); down = strncmpi(dirs, 'd', 1); down = down(:).';
    if isscalar(down), down = repmat(down, 1, numel(cols)); end
  end
  if any(cols < 1 | cols > size(a, 2) | cols ~= fix(cols))
    error('Eigenkleid:sortrows:badColumn', 'sortrows: the columns must be valid column numbers');
  end
  idx = (1:size(a, 1)).';
  for k = numel(cols):-1:1
    key = a(idx, cols(k));
    if (iscell(key) && ~iscellstr(key)), key = cell2mat(key); end
    if issparse(key), key = full(key); end
    if down(k), [~, i] = sort(key, 'descend'); else, [~, i] = sort(key); end
    idx = idx(i);
  end
  b = a(idx, :);
end
function tf = issortedrows(x, varargin)
  tf = isequaln(x, sortrows(x, varargin{:}));
end
function tf = issorted(x, varargin)
  el_check(nargin < 4, 'issorted', 'too many arguments');
  el_check(isvector(x) || isempty(x) || nargin > 1, 'issorted', 'a matrix needs a dimension or rows');
  el_check(all(cellfun(@(o) ischar(o) || isstring(o) || isscalar(o) && o == fix(o) && o >= 1 && o <= ndims(x) && ~isvector(x), varargin)), 'issorted', 'invalid option');
  el_check(~(issparse(x) && any(strcmpi(varargin, 'rows'))), 'issorted', 'sparse rows are not supported');
  dim = 0; dir = 'ascend'; rows = false;
  for k = 1:numel(varargin)
    if isnumeric(varargin{k}), dim = varargin{k};
    elseif strcmpi(varargin{k}, 'rows'), rows = true;
    else, dir = lower(varargin{k}); end
  end
  if strcmp(dir, 'either'), dir = 'monotonic'; end
  if rows
    tf = strcmp(dir, 'ascend') || strcmp(dir, 'monotonic'); if tf, tf = isequaln(x, sortrows(x)); end
    if ~tf && any(strcmp(dir, {'descend', 'monotonic'})), tf = isequaln(x, sortrows(x, -(1:size(x, 2)))); end, return;
  end
  if iscell(x) || isstring(x), tf = isequal(x, sort(x)); return; end
  if dim == 0, dim = find(size(x) ~= 1, 1); if isempty(dim), dim = 1; end, end
  if ~isreal(x) || isa(x, 'int64') || isa(x, 'uint64'), [~, ~, r] = unique(x(:)); x = reshape(r, size(x)); end
  d = diff(double(x), 1, dim);
  switch dir
    case 'ascend', tf = all(d(:) >= 0);
    case 'descend', tf = all(d(:) <= 0);
    case 'monotonic', tf = all(d(:) >= 0) || all(d(:) <= 0);
    case {'strictascend', 'strictmonotonic'}, tf = all(d(:) > 0) || strcmp(dir, 'strictmonotonic') && all(d(:) < 0);
    case 'strictdescend', tf = all(d(:) < 0);
    otherwise, error('Eigenkleid:issorted:badOption', 'issorted: invalid direction ''%s''', dir);
  end
end
function [b, i] = maxk(a, k, dim)
  if nargin < 3, dim = find(size(a) ~= 1, 1); if isempty(dim), dim = 1; end, end
  [b, i] = sort(a, dim, 'descend'); [b, i] = el_firstk(b, i, k, dim);
end
function [b, i] = mink(a, k, dim)
  if nargin < 3, dim = find(size(a) ~= 1, 1); if isempty(dim), dim = 1; end, end
  [b, i] = sort(a, dim); [b, i] = el_firstk(b, i, k, dim);
end
function [b, i] = el_firstk(b, i, k, dim)
  s = repmat({':'}, 1, max(ndims(b), dim)); s{dim} = 1:min(k, size(b, dim)); b = b(s{:}); i = i(s{:});
end
)EL";

// ---- index and array construction ----
static constexpr const char scriptArrays[] = R"EL(
function varargout = ndgrid(varargin)
  el_check(all(cellfun(@(v) isvector(v) || isempty(v), varargin)), 'ndgrid', 'the inputs must be vectors');
  if nargin == 1, if nargout < 2, varargout = {full(varargin{1}(:))}; return; end, varargin = repmat(varargin, 1, nargout); end
  n = numel(varargin);
  if nargout > n, error('Eigenkleid:ndgrid:NotEnoughInputs', 'ndgrid: not enough input arguments'); end
  d = cellfun(@numel, varargin); if n == 1, d = [d 1]; end
  for k = 1:max(nargout, 1)
    s = ones(1, max(n, 2)); s(k) = d(k); r = d; r(k) = 1;
    varargout{k} = repmat(reshape(full(varargin{k}), s), r);
  end
end
function [x, y, z] = meshgrid(a, b, c)
  if nargin < 2, b = a; end
  if nargout > 2 || nargin > 2
    if nargin < 3, c = a; end
    s = [numel(b) numel(a) numel(c)];
    x = repmat(reshape(a, 1, []), [s(1) 1 s(3)]); y = repmat(reshape(b, [], 1), [1 s(2) s(3)]);
    z = repmat(reshape(c, 1, 1, []), [s(1) s(2) 1]);
  else
    x = repmat(reshape(a, 1, []), numel(b), 1); y = repmat(reshape(b, [], 1), 1, numel(a));
  end
end
function k = sub2ind(sz, varargin)
  el_check(all(sz(:) == fix(sz(:)) & sz(:) >= 0), 'sub2ind', 'the size must have nonnegative integers');
  n = numel(varargin); sz = double(sz(:).');
  if numel(sz) < 2, error('Eigenkleid:sub2ind:InvalidSize', 'sub2ind: the size vector must have at least two elements'); end
  if n < numel(sz), sz = [sz(1:n-1) prod(sz(n:end))]; else, sz(end+1:n) = 1; end
  k = double(varargin{1}); step = 1;
  for j = 1:n
    s = double(varargin{j});
    if ~isequal(size(s), size(varargin{1}))
      error('Eigenkleid:sub2ind:SubscriptVectorSize', 'sub2ind: the subscripts must have the same size');
    end
    if any(s(:) < 1 | s(:) > sz(j) | s(:) ~= fix(s(:)))
      error('Eigenkleid:sub2ind:IndexOutOfRange', 'sub2ind: subscript out of range');
    end
    if j == 1, k = s; else, k = k + (s - 1) * step; end
    step = step * sz(j);
  end
end
% [y, n] = shiftdim(x) removes the n leading dimensions of size 1; shiftdim(x, n) rotates the dimensions to the left,
% or adds -n leading dimensions.
function [y, n] = shiftdim(x, n)
  d = ndims(x);
  if nargin < 2
    n = find(size(x) ~= 1, 1) - 1; if isempty(n), n = 0; end
  else
    el_check(isnumeric(n) && isscalar(n) && isreal(n) && isfinite(n) && n == fix(n), 'shiftdim', 'the shift must be an integer');
  end
  if n < 0, y = reshape(x, [ones(1, -n) size(x)]); else, y = permute(x, mod((0:d-1) + double(n), d) + 1); end
end
function varargout = ind2sub(sz, k)
  el_check(all(sz(:) == fix(sz(:)) & sz(:) >= 0), 'ind2sub', 'the size must have nonnegative integers');
  n = max(nargout, 1); sz = double(sz(:).');
  if any(k(:) < 1 | k(:) ~= fix(k(:))), error('Eigenkleid:ind2sub:IndexOutOfRange', 'ind2sub: index out of range'); end
  if n < numel(sz), sz = [sz(1:n-1) prod(sz(n:end))]; else, sz(end+1:n) = 1; end
  k = double(k) - 1;
  for j = 1:n-1
    varargout{j} = mod(k, sz(j)) + 1; k = floor(k / sz(j));
  end
  varargout{n} = k + 1;
end
function r = accumarray(subs, val, sz, fun, fill, asSparse)
  if iscell(subs), subs = cellfun(@(s) double(s(:)), subs, 'UniformOutput', false); subs = [subs{:}]; end
  subs = double(subs);
  if any(subs(:) < 1 | subs(:) ~= fix(subs(:)))
    error('Eigenkleid:accumarray:badSubs', 'accumarray: the subscripts must be positive integers');
  end
  n = size(subs, 1); val = val(:); if isscalar(val), val = repmat(val, n, 1); end
  if numel(val) ~= n, error('Eigenkleid:accumarray:badValues', 'accumarray: the values must match the subscripts'); end
  m = max(subs, [], 1); if n == 0, m = zeros(1, size(subs, 2)); end
  if isscalar(m), m = [m 1]; subs(:, 2) = 1; end
  if nargin >= 3 && ~isempty(sz)
    if size(subs, 2) == 2 && all(subs(:, 2) == 1) && isequal(size(sz), [1 2]) && sz(1) == 1 && m(1) <= sz(2), subs = subs(:, [2 1]); m = m([2 1]); end   % a row
    if numel(sz) ~= numel(m) || any(m > sz)
      error('Eigenkleid:accumarray:badSize', 'accumarray: the size does not fit the subscripts');
    end
    m = double(sz(:).');
  end
  if nargin < 5 || isempty(fill), fill = 0; end
  if nargin < 6, asSparse = false; end
  isSum = nargin < 4 || isempty(fun) || isequal(func2str(fun), 'sum');
  c = num2cell(subs, 1);
  if isSum && fill == 0 && asSparse, r = sparse(subs(:, 1), subs(:, 2), val, m(1), m(2)); return; end
  if n == 0, if ~isSum, v = []; try, v = fun(val([])); catch, end, if iscell(v), r = cell(m); return; end, end, r = repmat(fill, m); return; end
  k = sub2ind(m, c{:}); total = prod(m);
  if isSum && isfloat(val)   % sparse adds in a way that does not depend on the order
    r = reshape(full(sparse(k, 1, double(val), total, 1)), m); if isa(val, 'single'), r = single(r); end
    if fill ~= 0, none = true(m); none(k) = false; r(none) = cast(fill, class(r)); end
    return;
  end
  if isSum, fun = @sum; end
  [ks, p] = sort(k); val = val(p); first = [1; find(diff(ks)) + 1]; last = [first(2:end) - 1; n];
  v = fun(val(first(1):last(1)));
  if iscell(v), r = cell(m); else, r = repmat(cast(fill, class(v)), m); end
  r(ks(first(1))) = v;
  for g = 2:numel(first), r(ks(first(g))) = fun(val(first(g):last(g))); end
  if asSparse, r = sparse(r); end
end
function b = repelem(a, varargin)
  if isempty(varargin), error('Eigenkleid:minrhs', 'Not enough input arguments'); end
  if numel(varargin) == 1
    if ~isvector(a), error('Eigenkleid:repelem:needVector', 'repelem: one count needs a vector input'); end
    b = a(el_repidx(numel(a), varargin{1})); if iscolumn(a) && ~isscalar(a), b = b(:); end
    return;
  end
  s = cell(1, max(ndims(a), numel(varargin)));
  for k = 1:numel(s)
    if k <= numel(varargin), s{k} = el_repidx(size(a, k), varargin{k}); else, s{k} = ':'; end
  end
  b = a(s{:});
end
function i = el_repidx(n, r)
  r = double(r(:).'); if isscalar(r), r = repmat(r, 1, n); end
  if numel(r) ~= n, error('Eigenkleid:repelem:mismatchedReplications', 'repelem: the counts must match the size'); end
  k = find(r > 0); r = r(k); e = cumsum(r); i = zeros(1, sum(r));
  if ~isempty(i), i([1 e(1:end-1) + 1]) = 1; i = k(cumsum(i)); end
end
function c = mat2cell(a, varargin)
  el_check(all(cellfun(@isfloat, varargin)), 'mat2cell', 'the block sizes must be double');
  n = max(numel(varargin), 2); if numel(varargin) == 1, varargin{2} = size(a, 2); end
  d = cellfun(@numel, varargin); c = cell(d);
  for k = 1:n
    if sum(varargin{k}) ~= size(a, k)
      error('Eigenkleid:mat2cell:VectorSumMismatch', 'mat2cell: the block sizes must add up to the size of dimension %d', k);
    end
    e{k} = cumsum([0; varargin{k}(:)]);
  end
  sub = cell(1, n); ix = cell(1, n);
  for t = 1:numel(c)
    [sub{:}] = ind2sub([d 1], t);
    for k = 1:n, ix{k} = e{k}(sub{k}) + 1 : e{k}(sub{k} + 1); end
    for k = n+1:ndims(a), ix{k} = ':'; end
    c{t} = a(ix{:});
  end
end
function c = el_num2cell(a, dims)
  s = size(a); d = arrayfun(@(k) ones(1, size(a, k)), 1:ndims(a), 'UniformOutput', false);
  for k = dims(:).', if k <= numel(s), d{k} = s(k); end, end
  c = mat2cell(a, d{:});
end
function t = toeplitz(c, r)
  el_check((isvector(c) || isempty(c)) && (nargin < 2 || ismatrix(r)), 'toeplitz', 'the inputs must be vectors');  % the elements of a matrix r count as one column
  if nargin < 2, r = c; c = conj(c); if ~isempty(c), c(1) = r(1); end, end
  c = c(:); r = r(:); m = numel(c); n = numel(r); v = [r(n:-1:2); c]; t = v((0:m-1).' + (n:-1:1));
  t = reshape(t, m, n);
end
function h = hankel(c, r)
  el_check(nargin == 2 && ismatrix(c) && ismatrix(r) || isvector(c) || isempty(c), 'hankel', 'the inputs must be vectors');  % the elements of a matrix count as one column
  c = c(:); m = numel(c); if nargin < 2, r = zeros(m, 1); end
  r = r(:); n = numel(r); v = [c; r(2:end)]; h = reshape(v((1:m).' + (0:n-1)), m, n);
end
% The mean of an object whose class has size, sum and a division.
function y = el_objectmean(x, dim)
  if nargin < 2, dim = [find(size(x) ~= 1, 1), 1]; dim = dim(1); end
  y = sum(x, dim) / size(x, dim);
end
function b = rot90(a, k)
  el_check(nargin < 2 || isscalar(k) && k == fix(k), 'rot90', 'the number of turns must be an integer');
  if nargin < 2, k = 1; end
  switch mod(k, 4)
    case 0, b = a;
    case 1, b = flip(permute(a, [2 1 3:ndims(a)]), 1);
    case 2, b = flip(flip(a, 1), 2);
    case 3, b = permute(flip(a, 1), [2 1 3:ndims(a)]);
  end
end
% Each step is a field name, or a cell with the subscripts of an element.
function s = el_getfield(s, varargin)
  for j = 1:numel(varargin)
    k = varargin{j};
    if iscell(k), s = s(k{:}); else, el_check(isstruct(s) || isobject(s), 'getfield', 'a field name needs a struct'); s = s.(k); end
  end
end
function s = el_setfield(s, varargin)
  k = varargin{1}; v = varargin{end}; more = varargin(2:end-1);
  if iscell(k)
    if isempty(more), s(k{:}) = v; return; end
    f = more{1}; el_check(~iscell(f), 'setfield', 'a field name must follow the subscripts');
    if numel(more) > 1, t = []; if isfield(s, f), try, t = s(k{:}).(f); catch, end, end, v = el_setfield(t, more{2:end}, v); end
    if ~isstruct(s) && isempty(s), s = struct(f, {}); end, s(k{:}).(f) = v; return;
  end
  if ~isempty(more), t = []; if isfield(s, k), t = s.(k); end, v = el_setfield(t, more{:}, v); end
  s.(k) = v;
end
function [f, e] = el_log2(x)
  el_check(isreal(x), 'el_log2', 'two outputs need real input');
  [f, e] = el_frexp(double(full(x))); if issparse(x), f = sparse(f); e = sparse(e); elseif isa(x, 'single'), f = single(f); e = single(e); end
end
function m = el_cell2mat(c)
  for d = ndims(c):-1:1
    s = size(c); s(d) = 1; r = cell(s);
    sub = cell(1, numel(s));
    for k = 1:numel(r)
      [sub{:}] = ind2sub(s, k); sub{d} = ':'; v = c(sub{:}); r{k} = cat(d, v{:});
    end
    c = r;
  end
  m = c{1};
end
function b = pagetranspose(a), b = permute(a, [2 1 3:ndims(a)]); end
function b = pagectranspose(a), b = conj(permute(a, [2 1 3:ndims(a)])); end
function h = height(a), h = size(a, 1); end
function w = width(a), w = size(a, 2); end
function p = perms(v, option)
  el_check(nargin < 2 || (ischar(option) || isstring(option)) && strcmp(option, 'unique'), 'perms', 'the only option is ''unique''');
  v = reshape(v, 1, []); n = numel(v); p = 1; if n == 0, p = reshape(v, 1, 0); return; end
  if nargin < 2, el_checkcount(factorial(n) * n); end
  if nargin > 1, p = reshape(v(el_uniqueperms(v)), [], n); return; end
  for k = 2:n
    q = zeros(0, k); m = size(p, 1);
    for f = k:-1:1, r = p; r(r >= f) = r(r >= f) + 1; q = [q; repmat(f, m, 1) r]; end
    p = q;
  end
  p = reshape(v(p), [], n);
end
% Indices of the different permutations; an element stands for all that are equal to it.
function p = el_uniqueperms(v)
  first = zeros(1, 0); count = zeros(1, 0);
  for k = 1:numel(v)
    j = 0; for i = 1:numel(first), if isequal(v(k), v(first(i))), j = i; break; end, end
    if j, count(j) = count(j) + 1; else, first(end+1) = k; count(end+1) = 1; end
  end
  c = numel(v); m = 0; for j = 1:numel(count), for i = 1:count(j), m = m + 1; c = c * m / i; end, end, el_checkcount(c);
  p = zeros(1, 0);
  for j = 1:numel(first)
    n = size(p, 2) + count(j); at = nchoosek(1:n, count(j)); c = size(at, 1); m = size(p, 1); q = zeros(m * c, n);
    for i = 1:c, old = true(1, n); old(at(i, :)) = false; r = (i-1)*m+1:i*m; q(r, old) = p; q(r, ~old) = first(j); end
    p = q;
  end
  p = sortrows(p, -(1:size(p, 2)));
end
function c = nchoosek(n, k)
  el_check(isreal(k) && (isvector(n) || isempty(n)) && ~(isscalar(n) && isnumeric(n) && (n < 0 || n ~= fix(n))), 'nchoosek', 'the inputs must be nonnegative integers or a vector and an integer');
  if ~isscalar(k) || k < 0 || k ~= fix(k)
    error('Eigenkleid:nchoosek:InvalidArg2', 'nchoosek: k must be a nonnegative integer');
  end
  if isscalar(n) && isnumeric(n) && n >= 0 && n == fix(n)
    if k > n, error('Eigenkleid:nchoosek:KOutOfRange', 'nchoosek: k must not exceed n'); end
    if isinteger(n) && isinteger(k) && ~strcmp(class(n), class(k)), error('Eigenkleid:nchoosek:mixedTypes', 'nchoosek: the inputs have different integer types'); end
    type = class(n); if isinteger(k) || isa(k, 'single') && ~isinteger(n), type = class(k); end
    n = double(n); k = min(double(k), n - double(k)); c = 1; for j = 1:k, c = round(c * (n - k + j) / j); if isinf(c), break; end, end
    if ~strcmp(type, 'double'), c = cast(c, type); end
    return;
  end
  v = n(:).'; m = numel(v); i = zeros(1, 0); if k > m, c = reshape(v([]), 0, k); return; end
  el_checkcount(nchoosek(m, double(k)) * double(k));
  for j = 1:k
    p = i; i = zeros(0, j);
    if j == 1, i = (1:m-k+1).'; continue; end
    last = p(:, end); cnt = max(m - k + j - last, 0); r = el_repidx(size(p, 1), cnt);
    s = cumsum([0; cnt]); o = (1:numel(r)).' - reshape(s(r), [], 1); i = [p(r, :) reshape(last(r), [], 1) + o];
  end
  if k > m, i = zeros(0, k); end
  if k == 0, c = reshape(v([]), 1, 0); else, c = reshape(v(i), [], k); end
end
function r = pagemtimes(a, varargin)
  op = {'none', 'none'};
  if numel(varargin) == 3, op = {varargin{1}, varargin{3}}; b = varargin{2}; else, b = varargin{1}; end
  a = el_pageop(a, op{1}); b = el_pageop(b, op{2}); sa = size(a); sb = size(b); n = max([numel(sa) numel(sb) 3]);
  sa(end+1:n) = 1; sb(end+1:n) = 1; s = max(sa(3:end), sb(3:end)); s(sa(3:end) == 0 | sb(3:end) == 0) = 0;
  rows = sa(1); cols = sb(2); if all(sa(1:2) == 1), rows = sb(1); elseif all(sb(1:2) == 1), cols = sa(2); end  % a page of one number multiplies the other page
  r = zeros([rows cols s]); if any(s == 0), return; end, a = repmat(a, [1 1 s ./ sa(3:end)]); b = repmat(b, [1 1 s ./ sb(3:end)]);
  for k = 1:prod(s), r(:, :, k) = a(:, :, k) * b(:, :, k); end
end
function a = el_pageop(a, op)
  if strcmp(op, 'transpose') || strcmp(op, 'ctranspose'), a = permute(a, [2 1 3:ndims(a)]); end
  if strcmp(op, 'ctranspose'), a = conj(a); end
end
)EL";

// ---- statistics, elementary functions, polynomials ----
static constexpr const char scriptMath[] = R"EL(
function el_check(ok, name, msg), if ~ok, error(['Eigenkleid:' name ':badInput'], '%s: %s', name, msg); end, end
function el_samesize(name, varargin)
  n = cellfun(@numel, varargin); k = find(n ~= 1, 1); ok = all(cellfun(@isnumeric, varargin));
  if ~isempty(k), for j = find(n ~= 1), ok = ok && isequal(size(varargin{j}), size(varargin{k})); end, end
  el_check(ok, name, 'the inputs must be numeric arrays of the same size');
end
function d = el_dim(x), d = find(size(x) ~= 1, 1); if isempty(d), d = 1; end, end
function n = vecnorm(a, p, dim)
  el_check(nargin < 2 || isempty(p) || isscalar(p) && isreal(p) && p > 0, 'vecnorm', 'the norm must be a positive real scalar');
  el_check(nargin < 3 || isscalar(dim) && dim >= 1, 'vecnorm', 'the dimension must be a positive integer');
  if nargin < 2 || isempty(p), p = 2; end
  if nargin < 3, dim = el_dim(a); end
  if p == Inf, n = max(abs(a), [], dim);
  elseif p == 1, n = sum(abs(a), dim);
  elseif p == 2
    s = max(abs(a), [], dim); s(s == 0 | ~isfinite(s)) = 1; n = s .* sqrt(sum(abs(a ./ s) .^ 2, dim));
  else, n = sum(abs(a) .^ p, dim) .^ (1 / p); end
end
% Correlation of the columns of x and y; type is 'Pearson' or 'Spearman', which uses the ranks.
function r = corr(x, varargin)
  same = isempty(varargin) || ischar(varargin{1}) || isstring(varargin{1}); y = x; type = 'pearson';
  if ~same, y = varargin{1}; varargin(1) = []; end
  el_check((isfloat(x) || islogical(x)) && (isfloat(y) || islogical(y)), 'corr', 'the inputs must be single, double or logical');
  el_check(ismatrix(x) && ismatrix(y), 'corr', 'the inputs must be matrices');
  el_check(size(x, 1) == size(y, 1), 'corr', 'x and y must have the same number of rows');
  el_check(mod(numel(varargin), 2) == 0, 'corr', 'options must be name-value pairs');
  for k = 1:2:numel(varargin)
    el_check(strcmpi(varargin{k}, 'type'), 'corr', 'the only option is type'); type = lower(char(varargin{k+1}));
    el_check(any(strcmp(type, {'pearson', 'spearman'})), 'corr', 'the type must be Pearson or Spearman');
  end
  if isequal(size(x), [0 0]) && isequal(size(y), [0 0]), r = NaN; return; end
  if size(x, 1) == 0, r = NaN(size(x, 2), size(y, 2)); return; end
  if strcmp(type, 'spearman'), x = el_ranks(x); if ~same, y = el_ranks(y); end, end
  [x, s] = el_centercols(x); if same, y = x; t = s; else, [y, t] = el_centercols(y); end
  r = (x' * y) ./ sqrt(s.' * t); if same, r = (r + r') / 2; end
  if isreal(r), k = abs(r) > 1; r(k) = sign(r(k)); end
end
% The columns less their means, scaled by powers of 2, and the sums of their squares.
function [x, s] = el_centercols(x)
  x = full(x); if islogical(x), x = double(x); end, x(:, all(x == x(1, :), 1)) = NaN;
  x = x - mean(x, 1); [~, e] = log2(max(abs(x), [], 1)); x = x .* 2 .^ -e; s = sum(abs(x) .^ 2, 1);
end
% Ranks of each column; equal values get their mean rank.
function r = el_ranks(x)
  el_check(isreal(x), 'corr', 'ranks need real values'); x = full(x); r = zeros(size(x)); if isa(x, 'single'), r = single(r); end
  for k = 1:size(x, 2)
    if any(isnan(x(:, k))), r(:, k) = NaN; continue; end
    [s, p] = sort(x(:, k)); g = cumsum([true; s(2:end) ~= s(1:end-1)]); n = accumarray(g, 1); m = cumsum(n) - (n - 1) / 2; r(p, k) = m(g);
  end
end
function a = ipermute(b, p), q(p) = 1:numel(p); a = permute(b, q); end
function y = deg2rad(x)
  el_check(isfloat(x), 'deg2rad', 'the input must be single or double');
  y = x * (pi / 180); end
function y = rad2deg(x)
  el_check(isfloat(x), 'rad2deg', 'the input must be single or double');
  y = x * (180 / pi); end
function [s, c] = el_sincosd(x)
  n = round(real(x) / 90); r = (x - n * 90) * (pi / 180); m = mod(n, 4); a = sin(r); b = cos(r);
  s = a; s(m == 1) = b(m == 1); s(m == 2) = -a(m == 2); s(m == 3) = -b(m == 3);
  c = b; c(m == 1) = -a(m == 1); c(m == 2) = -b(m == 2); c(m == 3) = a(m == 3);
  s(~isfinite(real(x))) = NaN; c(~isfinite(real(x))) = NaN; s = s + 0; c = c + 0;
end
function y = sind(x)
  el_check(isnumeric(x), 'sind', 'the input must be numeric');
  y = el_sincosd(x); end
function y = cosd(x)
  el_check(isnumeric(x), 'cosd', 'the input must be numeric');
  [~, y] = el_sincosd(x); end
function y = tand(x), [s, c] = el_sincosd(x); y = s ./ c + 0; y(c == 0) = Inf; end
function y = asind(x), y = asin(x) * (180 / pi); end
function y = acosd(x), y = acos(x) * (180 / pi); end
function y = atand(x), y = atan(x) * (180 / pi); end
function y = atan2d(a, b), y = atan2(a, b) * (180 / pi); end
function y = sec(x), y = 1 ./ cos(x); end
function y = csc(x), y = 1 ./ sin(x); end
function y = cot(x), y = 1 ./ tan(x); end
function y = sech(x), y = 1 ./ cosh(x); end
function y = csch(x), y = 1 ./ sinh(x); end
function y = coth(x), y = 1 ./ tanh(x); end
function y = asec(x), y = acos(1 ./ x); end
function y = acsc(x), y = asin(1 ./ x); end
function y = acot(x), y = atan(1 ./ x); end
function y = asech(x), y = acosh(1 ./ x); end
function y = acsch(x), y = asinh(1 ./ x); end
function y = acoth(x), y = atanh(1 ./ x); end
function y = sinc(x), y = ones(size(x)); k = x ~= 0; y(k) = sin(pi * x(k)) ./ (pi * x(k)); end
% Associated Legendre functions by recurrence. Ref: Abramowitz & Stegun (1964), 8.5.
function p = legendre(n, x, kind)
  el_check(isscalar(n) && n >= 0 && n == fix(n), 'legendre', 'the degree must be a nonnegative integer');
  el_check(isreal(x) && ~any(abs(x(:)) > 1), 'legendre', 'X must be real, from -1 to 1');
  el_check(nargin < 3 || any(strcmp(kind, {'unnorm', 'sch', 'norm'})), 'legendre', 'unknown normalization');
  s = size(x); x = x(:).'; p = zeros(n + 1, numel(x)); r = sqrt(1 - x.^2);
  for m = 0:n
    a = (-1)^m * prod(1:2:2*m-1) * r.^m; b = zeros(size(x)); for l = m+1:n, c = (x .* (2*l - 1) .* a - (l + m - 1) * b) / (l - m); b = a; a = c; end
    p(m+1, :) = a;
  end
  if nargin > 2 && ~strcmp(kind, 'unnorm')
    m = (0:n).'; f = sqrt(exp(gammaln(n - m + 1) - gammaln(n + m + 1)));
    if strcmp(kind, 'sch'), f = f * sqrt(2) .* (-1).^m; f(1) = 1; else, f = (-1).^m .* sqrt(n + 0.5) .* f; end
    p = f .* p;
  end
  if ~isvector(ones(s)) , p = reshape(p, [n + 1 s]); end
end
function p = legendreP(n, x), p = ones(size(x)); b = zeros(size(x)); for l = 1:n, c = ((2*l - 1) * x .* p - (l - 1) * b) / l; b = p; p = c; end, end
function tf = allfinite(x), if issparse(x), x = nonzeros(x); end, tf = all(isfinite(x(:))); end
function tf = anynan(x), if issparse(x), x = nonzeros(x); end, tf = any(isnan(x(:))); end
function y = pow2(x, e)
  el_check(isfloat(x) && (nargin < 2 || isfloat(e)), 'pow2', 'the inputs must be single or double');
  if nargin < 2, y = 2 .^ x; return; end
  if issparse(x) && isscalar(e), [i, j, v] = find(x); y = sparse(i, j, pow2(v, full(e)), size(x, 1), size(x, 2)); return; end
  s = issparse(x) || issparse(e); a = double(full(x)); b = double(full(real(e)));
  if isreal(a), y = el_ldexp(a, b); else, y = complex(el_ldexp(real(a), b), el_ldexp(imag(a), b)); end
  if s, y = sparse(y); elseif isa(x, 'single') || isa(e, 'single'), y = single(y); end
end
% round(x, n) and round(x, n, 'significant' | 'decimals')
function y = el_round(x, n, type)
  if nargin < 3, type = 'decimals'; end
  el_check(isnumeric(x) || islogical(x), 'round', 'the input must be numeric');
  el_check(isnumeric(n) && isreal(n) && isscalar(n) && n == fix(n), 'round', 'the number of digits must be an integer');
  s = strcmpi(type, 'significant'); el_check(s || strcmpi(type, 'decimals'), 'round', 'the type must be significant or decimals');
  el_check(~s || n > 0, 'round', 'the number of significant digits must be positive');
  if isinteger(x) && n >= 0 && ~s, y = x; return; end
  v = double(x);
  if ~isreal(v), y = complex(el_round(real(v), n, type), el_round(imag(v), n, type));
  else
    if s, e = n - 1 - floor(log10(abs(v))); e(~isfinite(e)) = 0; else, e = n; end
    p = 10 .^ abs(e); up = e >= 0; y = round(v .* p) ./ p; q = round(v ./ p) .* p;
    if isscalar(up), if ~up, y = q; end, else, y(~up) = q(~up); end
    k = ~isfinite(y) | abs(v) >= 2 ^ 52 & up; y(k) = v(k);
  end
  if ~islogical(x), y = cast(y, class(x)); end
end
function y = wrapToPi(x), y = mod(x + pi, 2 * pi) - pi; y(y == -pi & x > 0) = pi; end
function y = wrapTo2Pi(x), y = mod(x, 2 * pi); y(y == 0 & x > 0) = 2 * pi; end
function y = wrapTo180(x), y = mod(x + 180, 360) - 180; y(y == -180 & x > 0) = 180; end
function y = wrapTo360(x), y = mod(x, 360); y(y == 0 & x > 0) = 360; end
function H = hilb(n, c)
  if nargin < 2, c = 'double'; end
  if ~isscalar(n), error('Eigenkleid:hilb:badInput', 'hilb: the order must be a scalar'); end
  k = cast(1:n, c); H = 1 ./ (k.' + k - 1);
end
function p = poly(A)
  el_check(isnumeric(A), 'poly', 'the input must be numeric');
  if isempty(A), p = 1; return; end
  if isvector(A) && ~isscalar(A) || isscalar(A), e = A(:); else, e = eig(A); end
  p = 1; for k = 1:numel(e), p = [p 0] - e(k) * [0 p]; end
  if isreal(A) || isequal(sort(e(imag(e) > 0)), sort(conj(e(imag(e) < 0)))), p = real(p); end
end
function q = polyint(p, c)
  el_check(isvector(p) || isempty(p), 'polyint', 'the input must be a vector');
  if nargin < 2, c = 0; end, n = numel(p); q = [reshape(p, 1, []) ./ (n:-1:1) c]; end
% For values that are not numbers, such as dates.
function i = el_discretize(x, e, right)
  i = nan(size(x)); n = numel(e) - 1;
  if right, for k = 1:n, i(x > e(k) & x <= e(k+1)) = k; end, i(x == e(1)) = 1; return; end
  for k = 1:n, i(x >= e(k) & x < e(k+1)) = k; end
  i(x == e(end)) = n;
end
% [bins, edges] = discretize(x, edges or number of bins, values, 'IncludedEdge', side); as RunMat does it.
function [b, e] = discretize(x, e, varargin)
  narginchk(2, 5); a = varargin; isname = @(s) (ischar(s) || isstring(s) && isscalar(s)) && strcmpi(char(s), 'IncludedEdge');
  valued = ~isempty(a) && ~isname(a{1}); right = false;
  if valued, v = a{1}; a(1) = []; end
  if ~isempty(a)
    el_check(numel(a) == 2 && isname(a{1}), 'discretize', 'the only option is IncludedEdge, with a value');
    el_check((ischar(a{2}) || isstring(a{2}) && isscalar(a{2})) && any(strcmpi(char(a{2}), {'left', 'right'})), 'discretize', 'IncludedEdge must be left or right');
    right = strcmpi(char(a{2}), 'right');
  end
  if isscalar(e) && isnumeric(e)
    el_check(isreal(e) && isfinite(e) && e >= 1 && e == fix(e), 'discretize', 'the number of bins must be a positive integer');
    el_check(isnumeric(x) || islogical(x), 'discretize', 'a number of bins needs numeric values');
    t = double(x(isfinite(x))); el_check(~isempty(t), 'discretize', 'a number of bins needs a finite value');
    t = [min(t(:)), max(t(:))]; if t(1) == t(2), t = t + [-0.5 0.5]; end
    e = linspace(t(1), t(2), double(e) + 1);
  end
  b = el_bins(x, e, right); if ~valued, return; end
  if iscellstr(v) || ischar(v), v = string(v); end
  el_check(isnumeric(v) || islogical(v) || isstring(v), 'discretize', 'the values of the bins must be numbers or texts');
  el_check(numel(v) == numel(e) - 1, 'discretize', 'one value for each bin is needed');
  k = b; in = ~isnan(k);  % outside of the bins: NaN, 0 for integers, and "" because there are no missing texts
  if isstring(v), b = strings(size(k)); else, b = cast(nan(size(k)), class(v)); end
  b(in) = v(k(in));
end
)EL";

// ---- linear algebra and Fourier transforms ----
static constexpr const char scriptLinear[] = R"EL(
function c = cond(a, p)
  el_check(ndims(a) == 2, 'cond', 'the input must be a matrix');
  if nargin < 2, p = 2; end
  if isempty(a), c = 0; return; end
  if any(~isfinite(a(:))), error('Eigenkleid:cond:nonFinite', 'cond: the input must be finite'); end
  if isequal(p, 2)
    s = svd(full(a)); if s(end) == 0, c = Inf; else, c = s(1) / s(end); end
  else, c = norm(a, p) * norm(inv(a), p); end
end
% Eigenvalues and vectors of A * V = B * V * D for a singular B, which gives infinite eigenvalues.
function [V, D] = el_pencileig(a, b)
  if nargout < 2, [S, T] = qz(a, b, 'real'); V = []; else, [S, T, ~, ~, V] = qz(a, b, 'real'); end, n = size(a, 1); d = complex(zeros(n, 1)); small = eps(class(S)) * n * [norm(S, 1), norm(T, 1)]; k = 1;
  while k <= n
    if k < n && S(k+1, k) ~= 0, d(k:k+1) = ordeig(S(k:k+1, k:k+1), T(k:k+1, k:k+1)); if nargout > 1, v = complex(V(:, k), V(:, k+1)); V(:, k) = v; V(:, k+1) = conj(v); end, k = k + 2; continue; end
    if abs(T(k, k)) > small(2), d(k) = S(k, k) / T(k, k); elseif abs(S(k, k)) > small(1), d(k) = complex(Inf, 0); if real(S(k, k)) < 0, d(k) = complex(-Inf, 0); end, else, d(k) = NaN; end, k = k + 1;
  end
  if nargout < 2, if isreal(a) && isreal(b) && ~any(imag(d) ~= 0 & ~isnan(d)), d = real(d); end, V = diag(d); return; end
  if isreal(a) && isreal(b)
    for k = find(imag(d) == 0 | isnan(d)).', [~, j] = max(abs(V(:, k))); V(:, k) = real(V(:, k) / V(j, k)); end
    if all(imag(V(:)) == 0), V = real(V); end, if ~any(imag(d) ~= 0 & ~isnan(d)), d = real(d); end
  end
  D = diag(d);
end
function varargout = el_eig(a, varargin)
  form = ''; b = []; seen = {};
  for k = 1:numel(varargin)
    if ischar(varargin{k}) || isstring(varargin{k}), o = lower(char(varargin{k})); seen{end+1} = o; if any(strcmp(o, {'vector', 'matrix'})) || isempty(form), form = o; end
    else, el_check(k == 1 && isequal(size(a), size(varargin{k})), 'eig', 'B must be a matrix of the same size as A'); b = varargin{k}; end
  end
  el_check(~isempty(b) || ~any(ismember(seen, {'chol', 'qz'})), 'eig', 'this option needs a second matrix');
  el_check(sum(ismember(seen, {'vector', 'matrix'})) < 2 && sum(ismember(seen, {'balance', 'nobalance', 'chol', 'qz'})) < 2, 'eig', 'conflicting options');
  if ~any(strcmp(form, {'', 'vector', 'matrix', 'balance', 'nobalance', 'chol', 'qz'})), error('Eigenkleid:eig:badOption', 'eig: invalid option ''%s''', form); end
  o = seen(strcmp(seen, 'nobalance')); W = [];
  if isempty(b), if nargout > 1, [V, D] = eig(a, o{:}); else, D = eig(a, o{:}); end
  else
    [R, p] = chol(b);
    if p == 0 && ishermitian(a) && ishermitian(b)
      C = R' \ a / R; C = (C + C') / 2; [V, D] = eig(C); V = R \ V;
    elseif rcond(full(b)) < 1e-10, if nargout < 2, D = el_pencileig(full(a), full(b)); else, [V, D] = el_pencileig(full(a), full(b)); end
    else, [V, D] = eig(b \ a); end
    if nargout < 2, D = diag(D); end
  end
  if nargout > 2  % left eigenvectors: W' * a = D * W' * b
    if isempty(b) && ishermitian(a), W = V;
    else
      if isempty(b), [Y, E] = eig(a', o{:}); else, [Y, E] = el_eig(a', b'); end
      d = diag(D); e = conj(diag(E)); W = complex(zeros(size(V), 'like', V)); left = true(size(e));
      for k = 1:numel(d), r = abs(e - d(k)); r(isnan(r)) = 0; r(~left) = Inf; [~, j] = min(r); left(j) = false; W(:, k) = Y(:, j) / norm(Y(:, j)); end, if isreal(Y), W = real(W); end
    end
  end
  if nargout < 2, if strcmp(form, 'matrix'), D = diag(D); end, varargout = {D};
  else, if strcmp(form, 'vector'), D = diag(D); end, varargout = {V, D, W}; end
end
function c = el_cross(a, b, dim)
  if isvector(a) && isvector(b) && numel(a) == 3 && numel(b) == 3 && nargin < 3
    c = el_cross(a(:), b(:), 1); if isrow(a) && isrow(b), c = c.'; end, return;
  end
  if nargin < 3 && ~exist('dim', 'var'), dim = find(size(a) == 3, 1); end
  if ~isequal(size(a), size(b)) || isempty(dim) || size(a, dim) ~= 3
    error('Eigenkleid:cross:InvalidDimAorBForCrossProd', 'A and B must be of length 3 in the dimension of the cross product');
  end
  s = repmat({':'}, 1, max(ndims(a), dim)); x = s; x{dim} = [2 3 1]; y = s; y{dim} = [3 1 2];
  c = a(x{:}) .* b(y{:}) - a(y{:}) .* b(x{:});
end
function y = dct(x, n, dim)
  if isempty(x), y = x; return; end
  if nargin < 3, dim = el_dim(x); end
  if nargin < 2 || isempty(n), n = size(x, dim); end
  x = permute(x, [dim setdiff(1:ndims(x), dim)]); s = size(x); x = reshape(x, s(1), []);
  if n > s(1), x(n, 1) = 0; else, x = x(1:n, :); end
  k = (0:n-1).'; z = fft([x; flipud(x)], [], 1); y = exp(-1i * pi * k / (2 * n)) .* z(1:n, :) / sqrt(2 * n); y(1, :) = y(1, :) / sqrt(2);
  if isreal(x), y = real(y); end
  s(1) = n; y = ipermute(reshape(y, s), [dim setdiff(1:numel(s), dim)]);
end
function x = idct(y, n, dim)
  if isempty(y), x = y; return; end
  if nargin < 3, dim = el_dim(y); end
  if nargin < 2 || isempty(n), n = size(y, dim); end
  y = permute(y, [dim setdiff(1:ndims(y), dim)]); s = size(y); y = reshape(y, s(1), []);
  if n > s(1), y(n, 1) = 0; else, y = y(1:n, :); end
  k = (1:n-1).'; w = exp(1i * pi * k / (2 * n)); v = y(2:n, :) * sqrt(2 / n);  % the sum of cosines, as a transform of length 2 * n
  x = ifft([2 / sqrt(n) * y(1, :); w .* v; zeros(1, size(y, 2)); flipud(conj(w) .* v)], [], 1); x = n * x(1:n, :);
  if isreal(y), x = real(x); end
  s(1) = n; x = ipermute(reshape(x, s), [dim setdiff(1:numel(s), dim)]);
end
function z = null(a, tol)
  el_check(nargin < 2 || isnumeric(tol), 'null', 'the tolerance must be numeric');
  [~, S, V] = svd(full(a)); if min(size(S)) == 1, s = S(1); else, s = diag(S); end
  if nargin < 2, tol = max(size(a)) * eps(max([s; 0])); end
  z = V(:, sum(s > tol) + 1 : end);
end
function q = orth(a, tol)
  [U, S] = svd(full(a), 'econ'); if min(size(S)) == 1, s = S(1); else, s = diag(S); end
  if nargin < 2, tol = max(size(a)) * eps(max([s; 0])); end
  q = U(:, 1:sum(s > tol));
end
function [e, k] = normest(S, tol)
  el_check(isfloat(S), 'normest', 'the input must be single or double');
  el_check(nargin < 2 || isreal(tol) && isscalar(tol), 'normest', 'the tolerance must be a real scalar');
  if nargin < 2, tol = 1e-6; end
  x = full(sum(abs(S), 1)).'; e = norm(x); k = 0; if e == 0, return; end
  x = x + 0.3 * mean(x) * sin((1:numel(x)).'); e = norm(x);  % not orthogonal to an antisymmetric singular vector
  x = x / e; old = 0;
  while abs(e - old) > tol / 10 * e && k < 100  % the error is larger than the last step
    old = e; y = S * x; if nnz(y) == 0, y = rand(size(y)); end
    x = S' * y; n = norm(x); e = n / norm(y); x = x / n; k = k + 1;
  end
end
function y = fftshift(x, dim), if nargin < 2, dim = 1:ndims(x); end, y = x; for d = dim, y = circshift(y, floor(size(x, d) / 2), d); end, end
function y = ifftshift(x, dim), if nargin < 2, dim = 1:ndims(x); end, y = x; for d = dim, y = circshift(y, -floor(size(x, d) / 2), d); end, end
function y = fft2(x, m, n)
  if nargin > 2, el_check(m >= 0 && n >= 0, 'fft2', 'the sizes must be nonnegative'); end
  if nargin < 3, m = size(x, 1); n = size(x, 2); end
  y = fft(fft(x, m, 1), n, 2);
end
function y = ifft2(x, varargin)
  el_check(all(cellfun(@(v) ischar(v) || v >= 0, varargin)), 'ifft2', 'the sizes must be nonnegative');
  s = {}; if numel(varargin) && ischar(varargin{end}), s = varargin(end); varargin(end) = []; end
  if numel(varargin) < 2, varargin = {size(x, 1), size(x, 2)}; end
  y = ifft(ifft(x, varargin{1}, 1), varargin{2}, 2); if numel(s) && strcmp(s{1}, 'symmetric'), y = real(y); end
end
function x = fftn(x, sz), if nargin < 2, sz = size(x); end, for d = 1:numel(sz), x = fft(x, sz(d), d); end, end
function x = ifftn(x, sz)
  s = false; if nargin > 1 && ischar(sz), s = strcmp(sz, 'symmetric'); sz = size(x); elseif nargin < 2, sz = size(x); end
  m = numel(sz); if s, o = {'symmetric'}; else, o = {}; end, for d = 1:m - 1, x = ifft(x, sz(d), d); end
  if m, x = ifft(x, sz(m), m, o{:}); end
end
)EL";

// ---- interpolation, quadrature, zero finding, minimization, differential equations ----
static constexpr const char scriptAnalysis[] = R"EL(
function v = el_opt(o, name, v)
  if isstruct(o), f = fieldnames(o); k = find(strcmpi(f, name), 1); if ~isempty(k) && ~isempty(o.(f{k})), v = o.(f{k}); end, end
end
)EL";

// ---- text, file names and version tests ----
static constexpr const char scriptText[] = R"EL(
function f = fullfile(varargin)
  el_check(all(cellfun(@(q) ischar(q) || isstring(q) || iscellstr(q), varargin)), 'fullfile', 'the inputs must be text');
  str = cellfun(@isstring, varargin); if any(str), for k = find(str), if isscalar(varargin{k}), varargin{k} = char(varargin{k}); else, varargin{k} = cellstr(varargin{k}); end, end, f = string(fullfile(varargin{:})); return; end
  f = ''; s = filesep;
  for k = 1:nargin
    p = varargin{k};
    if iscell(p) && isscalar(p), p = p{1}; if ~iscell(f), f = {f}; end, end
    if iscell(p) && iscell(f) && ~isscalar(f)
      el_check(isequal(size(p), size(f)), 'fullfile', 'the cell arrays must have the same size'); f = cellfun(@fullfile, f, p, 'UniformOutput', false); continue;
    end
    if iscell(p), if iscell(f), f = f{1}; end, f = cellfun(@(q) fullfile(f, q), p, 'UniformOutput', false); continue; end
    if iscell(f), f = cellfun(@(q) fullfile(q, p), f, 'UniformOutput', false); continue; end
    p = char(p); if isempty(p), continue; end
    if isempty(f), f = p; elseif f(end) == s || p(1) == s, f = [f p]; else, f = [f s p]; end
  end
  if ~iscell(f), f = regexprep(f, [s '+'], s); end
end
function s = filesep(), if ispc, s = '\'; else, s = '/'; end, end
function s = pathsep(), if ispc, s = ';'; else, s = ':'; end, end
function [p, n, e] = fileparts(f)
  el_check((ischar(f) && size(f, 1) <= 1) || isstring(f) && isscalar(f), 'fileparts', 'the file name must be a character vector or a string');
  str = isstring(f); f = char(f); k = find(f == '/' | ispc & f == '\', 1, 'last'); p = ''; e = '';
  if ~isempty(k), p = f(1:max(k - 1, k == 1)); f = f(k+1:end); end
  k = find(f == '.', 1, 'last'); if ~isempty(k), e = f(k:end); f = f(1:k-1); end
  n = f; if isempty(n), n = ''; end
  if str, p = string(p); n = string(n); e = string(e); end
end
% Text arguments in the class that a program works with; other values stay as they are.
function varargout = convertStringsToChars(varargin)
  varargout = varargin; for k = 1:nargin, x = varargin{k}; if isstring(x) && isscalar(x), varargout{k} = char(x); elseif isstring(x), varargout{k} = cellstr(x); end, end
end
function varargout = convertCharsToStrings(varargin)
  varargout = varargin; for k = 1:nargin, x = varargin{k}; if ischar(x) || (iscellstr(x) && ~isempty(x)), varargout{k} = string(x); end, end
end
function varargout = convertContainedStringsToChars(varargin)
  varargout = varargin;
  for k = 1:nargin
    x = varargin{k};
    if isstring(x), x = convertStringsToChars(x);
    elseif iscell(x), for j = 1:numel(x), x{j} = convertContainedStringsToChars(x{j}); end
    elseif isstruct(x), f = fieldnames(x); for j = 1:numel(x), for i = 1:numel(f), x(j).(f{i}) = convertContainedStringsToChars(x(j).(f{i})); end, end
    end
    varargout{k} = x;
  end
end
function r = isStringScalar(x), r = isstring(x) && isscalar(x); end
% Joins texts and keeps the spaces at their ends.
function r = append(varargin)
  el_check(nargin > 0 && all(cellfun(@(x) ischar(x) || isstring(x) || iscellstr(x), varargin)), 'append', 'the inputs must be text');
  if all(cellfun(@ischar, varargin)), r = [varargin{:}]; return; end
  r = string(varargin{1}); for k = 2:nargin, r = r + string(varargin{k}); end
  if ~any(cellfun(@isstring, varargin)), r = cellstr(r); end
end
function mustBeFolder(x), if ~all(isfolder(x)), error('Eigenkleid:validators:mustBeFolder', 'Value must be the name of a folder.'); end, end
function mustBeFile(x), if ~all(isfile(x)), error('Eigenkleid:validators:mustBeFile', 'Value must be the name of a file.'); end, end
function r = struct2array(s), el_check(isstruct(s), 'struct2array', 'the input must be a structure'); c = struct2cell(s(:)); r = [c{:}]; end
function s = pad(s, varargin)
  n = 0; side = 'right'; c = ' ';
  for k = 1:numel(varargin)
    a = varargin{k};
    if isnumeric(a), n = a; elseif any(strcmpi(a, {'left', 'right', 'both'})), side = lower(char(a)); else, c = char(a); end
  end
  if ischar(s), t = {s}; elseif iscell(s), t = s; else, t = cellstr(s); end
  if n == 0, n = max(cellfun(@numel, t(:))); end
  for k = 1:numel(t)
    m = max(n - numel(t{k}), 0); l = 0; if strcmp(side, 'left'), l = m; elseif strcmp(side, 'both'), l = floor(m / 2); end
    t{k} = [repmat(c, 1, l) t{k} repmat(c, 1, m - l)];
  end
  if ischar(s), s = t{1}; elseif iscell(s), s = t; else, s = reshape(string(t), size(s)); end
end
function s = strip(s, side, c)
  if nargin < 2, side = 'both'; end
  if nargin < 3, c = ' '; if ~any(strcmpi(side, {'left', 'right', 'both'})), c = side; side = 'both'; end, end
  if iscell(s), s = cellfun(@(t) strip(t, side, c), s, 'UniformOutput', false); return; end
  if isstring(s) && ~isscalar(s), for k = 1:numel(s), s(k) = strip(s(k), side, c); end, return; end
  t = char(s); if isequal(c, ' '), k = find(~isspace(t)); else, k = find(t ~= c); end
  if isempty(k), t = ''; elseif strcmpi(side, 'left'), t = t(k(1):end); elseif strcmpi(side, 'right'), t = t(1:k(end)); else, t = t(k(1):k(end)); end
  if isstring(s), s = string(t); else, s = t; end
end
function t = strjust(t, side)
  el_check(ischar(t) && ndims(t) == 2, 'strjust', 'the input must be a character matrix');
  if nargin < 2, side = 'right'; end
  for r = 1:size(t, 1)
    k = find(t(r, :) ~= ' ' & t(r, :) ~= 0); if isempty(k), continue; end
    n = size(t, 2); w = t(r, k(1):k(end)); m = n - numel(w);
    switch side(1), case 'l', l = 0; case 'r', l = m; otherwise, l = floor(m / 2); end
    t(r, :) = [repmat(' ', 1, l) w repmat(' ', 1, m - l)];
  end
end
% Positions of the shorter text in the longer one.
function k = findstr(s, t, overlap)
  el_check(nargin > 1 && (ischar(s) || isstring(s)) && (ischar(t) || isstring(t)), 'findstr', 'two texts are needed');
  s = char(s); t = char(t); if numel(s) < numel(t), [s, t] = deal(t, s); end, k = strfind(s, t);
  if nargin > 2 && ~overlap
    keep = true(size(k)); last = -Inf;
    for j = 1:numel(k), if k(j) < last + numel(t), keep(j) = false; else, last = k(j); end, end, k = k(keep);
  end
end
% Rows or cells of a that start with s, or are equal to s; spaces and null characters at the end are ignored.
function k = strmatch(s, a, exact)
  if iscell(s) && isscalar(s), s = s{1}; end
  el_check(nargin > 1 && (ischar(s) && size(s, 1) <= 1 || isstring(s) && isscalar(s)), 'strmatch', 'the first input must be a text');
  el_check(ischar(a) || isstring(a) || iscellstr(a), 'strmatch', 'the second input must be text or a cell array of texts');
  el_check(nargin < 3 || strcmp(exact, 'exact'), 'strmatch', 'the option must be exact');
  trim = @(t) t(1:max([0 find(t ~= ' ' & t ~= 0, 1, 'last')])); s = trim(char(s));
  if ischar(a), c = cell(size(a, 1), 1); for j = 1:numel(c), c{j} = a(j, :); end, else, c = cellstr(a); end
  if nargin > 2 || isempty(s), k = find(strcmp(s, cellfun(trim, c(:), 'UniformOutput', false))); else, k = find(strncmp(s, c(:), numel(s))); end
  if isempty(k), k = []; end
end
% Like char, but without rows for empty inputs.
function t = strvcat(varargin)
  c = {};
  for k = 1:nargin
    a = varargin{k}; if isstring(a), a = cellstr(a); end
    if iscell(a), a = strvcat(a{:}); else, a = char(a); end
    if ~isempty(a), c{end+1} = a; end
  end
  if isempty(c), t = ''; else, t = char(c{:}); end
end
% The names of all superclasses, the nearest ones first.
function s = superclasses(c)
  if istabular(c), s = {'tabular'}; return; end
  if ischar(c) || isstring(c), m = meta.class.fromName(char(c)); else, m = metaclass(c); end, el_check(~isempty(m), 'superclasses', 'a class name or an object is needed'); s = {}; q = m.SuperclassList(:).';
  while ~isempty(q), n = q(1); q(1) = []; if ~any(strcmp(s, n.Name)), s{end+1, 1} = n.Name; q = [q, n.SuperclassList(:).']; end, end
end
function s = strings(varargin), s = repmat("", size(zeros(varargin{:}))); end
function r = extractAfter(s, p), r = el_extract('extractAfter', s, p, true); end
function r = extractBefore(s, p), r = el_extract('extractBefore', s, p, false); end
% Like cellstr, but blanks at the end stay.
function c = el_texts(s), if ischar(s), c = {s}; else, c = cellstr(s); end, end
% p: a text or a position, one for all or one for each text.
function r = el_extract(name, s, p, after)
  el_check(ischar(s) && size(s, 1) <= 1 || isstring(s) || iscellstr(s), name, 'the first input must be text'); el_check(isnumeric(p) || ischar(p) || isstring(p) || iscellstr(p), name, 'the second input must be text or a position');
  c = el_texts(s); if isnumeric(p), p = num2cell(p); else, p = el_texts(p); end, el_check(isscalar(p) || isscalar(c) || isequal(size(p), size(c)), name, 'the sizes of the inputs must agree');
  if isscalar(c), c = repmat(c, size(p)); elseif isscalar(p), p = repmat(p, size(c)); end
  for j = 1:numel(c)
    t = c{j}; k = p{j}; n = 1; if ~isnumeric(k), n = numel(k); k = strfind(t, k); end
    if isempty(k), c{j} = ''; elseif after, c{j} = t(k(1)+n:end); else, c{j} = t(1:k(1)-1); end
  end
  if isstring(s), r = string(c); elseif iscell(s) || numel(c) > 1, r = c; else, r = c{1}; end
end
% Splits each text; the parts go along the dimension after the last one in use, for one text along the first one.
% The texts along a dimension as one text, with delimiters between them; the usual dimension is the last one that is not 1.
function r = join(s, varargin)
  narginchk(1, 3); el_check(iscellstr(s) || isstring(s) || ischar(s), 'join', 'the first input must be a string array or a cell array of texts'); x = string(s); d = string(' '); dim = find(size(x) ~= 1, 1, 'last'); if isempty(dim), dim = 1; end
  for k = 1:numel(varargin), a = varargin{k}; if isnumeric(a), el_check(isscalar(a) && a >= 1 && a == fix(a), 'join', 'the dimension must be a positive integer'); dim = double(a); else, el_check(k == 1 && (iscellstr(a) || isstring(a) || ischar(a)), 'join', 'the delimiter must be text'); d = string(a); end, end
  if isequal(size(x), [0 0]), r = s; return; end, n = size(x, dim); z = size(x); z(dim) = n - 1; if ~isscalar(d) && ~isequal(size(d), z), error('Eigenkleid:join:badDelimiter', 'join: one delimiter is needed between each pair of texts'); end
  if n == 0, z(dim) = 1; r = strings(z); elseif isscalar(d) && numel(x) == n, r = string(strjoin(cellstr(x), strrep(char(d), '\', '\\')));
  else
    i = repmat({':'}, 1, ndims(x)); i{dim} = 1; r = x(i{:}); for k = 2:n, i{dim} = k - 1; if isscalar(d), q = d; else, q = d(i{:}); end, i{dim} = k; r = r + q + x(i{:}); end
  end
  if iscell(s), r = cellstr(r); end
end
function [c, m] = split(s, d, dim)
  el_check(ischar(s) && size(s, 1) <= 1 || isstring(s) || iscellstr(s), 'split', 'the first input must be text'); el_check(nargin < 2 || ischar(d) || isstring(d) || iscellstr(d), 'split', 'the delimiters must be text');
  t = el_texts(s); n = numel(t); if nargin > 1, d = el_texts(d); el_check(~isempty(d) && ~any(cellfun(@isempty, d)), 'split', 'a delimiter must not be empty'); d = strrep(d, '\', '\\'); end,  % strsplit knows escape sequences, split does not
  P = cell(1, n); M = P;
  for j = 1:n
    if nargin < 2, [P{j}, M{j}] = strsplit(t{j}); else, [P{j}, M{j}] = strsplit(t{j}, d, 'CollapseDelimiters', false); end
    if numel(P{j}) ~= numel(P{1}), error('Eigenkleid:split:unequalParts', 'split: text %d has %d parts, but the first one has %d', j, numel(P{j}), numel(P{1})); end
  end
  z = size(t); if nargin < 3, dim = 1; if n ~= 1, dim = find(z ~= 1, 1, 'last') + 1; end, end, el_check(isnumeric(dim) && isscalar(dim) && dim >= 1 && dim == fix(dim), 'split', 'the dimension must be a positive integer');
  z(end+1:dim) = 1; el_check(z(dim) == 1, 'split', 'the size of the text array must be 1 in the dimension'); c = el_splitjoin(P, z, dim, isstring(s)); if nargout > 1, m = el_splitjoin(M, z, dim, isstring(s)); end
end
function c = el_splitjoin(P, z, dim, asString)
  if isempty(P), c = cell(z); else, k = numel(P{1}); for j = 1:numel(P), P{j} = reshape(P{j}, 1, k); end, c = vertcat(P{:}); a = z; a(dim) = []; c = reshape(c, [a, 1, k]); q = numel(a); c = permute(c, [1:dim-1, q+2, dim:q, q+1]); end, if asString, c = string(c); end
end
function l = readlines(name)
  t = strrep(strrep(fileread(name), sprintf('\r\n'), newline), sprintf('\r'), newline); l = string(strsplit(t, newline, 'CollapseDelimiters', false)); l = l(:);
end
function writelines(lines, name, varargin)
  mode = 'w';
  for k = 1:2:numel(varargin)
    el_check(k < numel(varargin) && any(strcmpi(varargin{k}, {'WriteMode', 'LineEnding', 'Encoding'})), 'writelines', 'unknown option');
    if strcmpi(varargin{k}, 'WriteMode')
      el_check(any(strcmpi(varargin{k+1}, {'overwrite', 'append'})), 'writelines', 'the write mode must be overwrite or append');
      if strcmpi(varargin{k+1}, 'append'), mode = 'a'; end
    end
  end
  f = fopen(name, mode); if f < 0, error('Eigenkleid:writelines:cannotOpenFile', 'Could not open file %s', char(name)); end
  c = cellstr(lines); for k = 1:numel(c), fprintf(f, '%s\n', c{k}); end, fclose(f);
end
function c = splitlines(t)
  if isstring(t) && ~isscalar(t) || iscell(t), c = split(strrep(strrep(t, sprintf('\r\n'), newline), sprintf('\r'), newline), newline); return; end
  c = strsplit(strrep(strrep(char(t), sprintf('\r\n'), newline), sprintf('\r'), newline), newline, 'CollapseDelimiters', false);
  c = c(:); if isstring(t), c = string(c); end
end
function tf = ismissing(a)
  if isstring(a) || iscell(a) || ischar(a), tf = false(size(a)); if ischar(a), tf = a == ' '; elseif iscell(a), tf = cellfun(@isempty, a); end
  else, tf = isnan(a); end
end
function tf = isstr(x), tf = ischar(x); end
function s = el_displaytext(x), s = string(evalc('disp(x)')); end
function c = toCharArray(s), c = reshape(char(s), [], 1); end  % of the text of an XML node
function tf = isgpuarray(x), tf = isa(x, 'gpuArray'); end
% An object with its own subsref and size: its elements come through them.
function r = el_repmatobject(x, varargin)
  n = [varargin{:}]; if isscalar(n), n = [n n]; end, s = size(x); s(end+1:numel(n)) = 1; n(end+1:numel(s)) = 1; k = cell(1, numel(s));
  for j = 1:numel(s), k{j} = repmat(1:s(j), 1, n(j)); end, r = subsref(x, substruct('()', k));
end
function tf = usejava(feature)
  el_check(nargin == 1 && (ischar(feature) || isstring(feature)), 'usejava', 'the feature must be text');
  el_check(any(strcmp(feature, {'awt', 'desktop', 'jvm', 'swing'})), 'usejava', 'unknown feature'); tf = false;
end
function n = maxNumCompThreads(varargin), n = feature('numcores'); end
function n = count(s, p)
  if ischar(s), s = {s}; end, p = cellstr(p); n = zeros(size(s));
  for k = 1:numel(s), for j = 1:numel(p), if iscell(s), t = s{k}; else, t = char(s(k)); end, n(k) = n(k) + (numel(t) - numel(strrep(t, p{j}, '', 'overlaps', false))) / max(numel(p{j}), 1); end, end
end
function h = findall(varargin), h = []; end
function h = findobj(varargin)
  el_check(nargin == 0 || ischar(varargin{1}) || ~iscell(varargin{1}) && all(varargin{1} == 0), 'findobj', 'invalid handle');
  h = []; end
% Without graphics the root object accepts and ignores settings.
function g = groot(), g = 0; end
function set(h, varargin), if ~isequal(h, 0), error('Eigenkleid:graphics:notSupported', 'Graphics objects are not supported'); end, end
function v = el_get(h, varargin), if ~isequal(h, 0), error('Eigenkleid:graphics:notSupported', 'Graphics objects are not supported'); end, v = []; if nargin > 1 && strcmp(varargin{1}, 'default'), v = struct(); end, end
function drawnow(varargin), end
function x = gather(x), end
function e = mexext()
  if ispc, e = 'mexw64'; elseif ismac, e = 'mexmaca64'; else, e = 'mexa64'; end
end
function tf = ishandle(h), tf = false(size(h)); end
function tf = isgraphics(h, varargin)
  el_check(nargin < 2 || ischar(varargin{1}) || isstring(varargin{1}), 'isgraphics', 'the type must be text');
  tf = false(size(h)); end
)EL";

template <typename Config>
void Lib<Config>::registerScript(In& in) {
  [[maybe_unused]] const auto add = [&](const char* folder, std::initializer_list<const char*> sources) {
    in.setSubject(folder);
    if constexpr (Config::indexBase == 1)
      for (const char* s : sources) in.addScriptFunctions(s);
  };
  // The scripts use subscripts from 1 and most value classes.
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse) {
    add("matlab/math", {scriptSets, scriptRemainder, scriptSetFunctions});
    add("matlab/optimization", {scriptOptimization});
    add("matlab/geometry", {scriptGeometry, scriptVolumes});
    add("matlab/math", {scriptGrids});
    add("matlab/math", {scriptArrays, scriptMath, scriptLinear, scriptAnalysis});
    add("matlab/strings", {scriptText, textPatterns});
    add("matlab/linalg", {toolboxLinear});
    add("optim", {toolboxOptim});
    add("matlab/interpolation", {toolboxInterp});
    add("signal", {toolboxSignal, signalPulses});
    add("matlab/files", {toolboxFiles});
    add("matlab/containers", {scriptTable});
    add("matlab/integration", {scriptQuadrature, scriptOde, scriptBvp});
    add("stats", {analysisDistances, analysisClusters, analysisModels, distributionFunctions, distributionTests,
                  maximumLikelihood, groupTools, groupSamples, groupClasses, modelPenalties, modelFits, modelPlots});
    add("matlab/time", {scriptTime});
    add("matlab/linalg", {scriptMatrixFunctions, scriptSpecialMatrices});
    add("matlab/polynomials", {scriptPolynomial});
  }
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse && Config::classdef) {
    add("matlab/math", {toolboxClasses, graphClasses});
    add("matlab/geometry", {geometryClasses});
    add("stats", {groupPartition, modelClasses});
    add("matlab/control", {controlModels, controlFunctions, controlDesign});
    add("matlab/lang", {helpOldNames});
    add("matlab/time", {timerClass, timerFunctions});
    registerTimer(in);
    add("matlab/files", {dataStoreClass, dataStoreFunctions});
    registerTape(in);
    add("nnet", {autodiffClass, autodiffFunctions});
    if constexpr (Config::deepLearning) {
      add("nnet", {deepLearningLosses, deepLearningQueue, deepLearningData, layerNetwork, layerFunctions,
                   layerTrainingFunctions});
      in.addScriptFunctions(layerClasses, "nnet.cnn.layer.");
      in.addScriptFunctions(layerOwnClass, "nnet.layer.");
      in.addScriptFunctions(layerGraphClass, "nnet.cnn.");
      in.addScriptFunctions(layerOptions, "nnet.cnn.");
      in.addScriptFunctions(layerTraining, "nnet.cnn.");
    }
    in.setSubject("matlab/files");
    in.addScriptFunctions(toolboxXml, "matlab.io.xml.dom.");
    in.addScriptFunctions(toolboxDigest, "java.security.");
    if constexpr (Config::files) {
      add("matlab/lang", {helpText, settingsPreferences, systemFunctions});
      add("matlab/files", {settingsMemmap});
    }
  }
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryScript_H
