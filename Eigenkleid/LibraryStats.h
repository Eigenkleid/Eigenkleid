// Eigenkleid: statistics: spread, shape, covariance, quantiles, moving windows, histogram counts and cumulative
// extremes.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryStats_H
#define Eigenkleid_LibraryStats_H

#include "LibraryMath.h"

namespace Eigenkleid {
namespace internal {

// ---- slices of an array, options and weights ----
static constexpr const char statsSlices[] = R"EL(
function tf = el_istext(a), tf = ischar(a) || isstring(a) && isscalar(a); end
% The slices of x along dim are the columns of y; s is the size of a reduction of x along dim. dim is a dimension, a
% vector of dimensions, 'all', or [] for the first dimension that is not 1.
function [y, s] = el_slices(x, dim, name)
  s = size(x);
  if el_istext(dim), el_check(strcmpi(dim, 'all'), name, 'the only text for the dimension is ''all'''); y = reshape(x, numel(x), 1); s = [1 1]; return; end
  if isempty(dim), if isequal(s, [0 0]), y = reshape(x, 0, 1); s = [1 1]; return; end, dim = el_dim(x); end
  el_check(isnumeric(dim) && isreal(dim) && isvector(dim) && all(dim >= 1 & dim == fix(dim) & isfinite(dim)), name, 'the dimension must be a positive integer or a vector of positive integers');
  if ~isscalar(dim), el_check(numel(unique(dim)) == numel(dim), name, 'the dimensions must be different'); end
  in = false(1, numel(s)); in(dim(dim <= numel(s))) = true; n = prod(s(in)); k = [find(in) find(~in)];
  if any(k(2:end) < k(1:end-1)), x = permute(x, k); end
  y = reshape(x, n, prod(s(~in))); s(in) = 1;
end
% Takes the flag for missing values out of the arguments; omit is its value, or the default when there is no flag.
function [a, omit] = el_nanflag(a, omit, name)
  keep = true(1, numel(a));
  for k = 1:numel(a)
    if el_istext(a{k}) && any(strcmpi(a{k}, {'omitnan', 'includenan', 'omitmissing', 'includemissing'}))
      omit = strncmpi(a{k}, 'omit', 4); keep(k) = false; el_check(k == numel(a) || el_istext(a{k+1}), name, 'the flag for missing values must follow the other arguments');
    end
  end
  a = a(keep);
end
% At most n arguments; missing ones are [].
function varargout = el_optional(a, n, name)
  el_check(numel(a) <= n, name, 'too many input arguments'); varargout = [a cell(1, n - numel(a))];
end
% Mean of each column of y without the values where skip is true, and the number of values.
function [m, n] = el_colmean(y, skip)
  if any(skip(:)), y(skip) = 0; end, n = sum(~skip, 1); m = sum(y, 1) ./ n;
end
% The weights w for the columns of y, which are the slices of x along dim.
function w = el_weights(w, x, y, dim, name)
  el_check((isnumeric(w) || islogical(w)) && isreal(w) && ~any(w(:) < 0), name, 'the weights must be nonnegative'); w = full(w); if ~isfloat(w), w = double(w); end
  one = isempty(dim) || isnumeric(dim) && isscalar(dim);
  if isequal(size(w), size(x)) && ~(strcmp(name, 'var') && one && isvector(w)), w = el_slices(w, dim, name);
  elseif one || isvector(w) && el_istext(dim), el_check(isvector(w) && numel(w) == size(y, 1), name, 'the weights must match the dimension'); w = w(:);
  else
    el_check(isnumeric(dim), name, 'the weights must have the size of the input'); dim = sort(dim(dim <= ndims(x))); a = size(x); a = a(dim); b = size(w);
    el_check(isequal(a(a ~= 1), b(b ~= 1)), name, 'the weights must match the dimensions'); w = w(:);
  end
end
)EL";

// ---- var, std, median, mode and measures of spread and shape ----
static constexpr const char statsSpread[] = R"EL(
function [v, m] = var(x, varargin)
  el_check(isfloat(x) || islogical(x), 'var', 'the input must be single or double'); if islogical(x), x = double(x); end
  [a, omit] = el_nanflag(varargin, false, 'var'); if isscalar(a) && el_istext(a{1}), a = [{0} a]; end, [w, dim] = el_optional(a, 2, 'var'); [y, s] = el_slices(x, dim, 'var'); n = size(y, 1);
  el_check(isnumeric(w) || islogical(w), 'var', 'the weights must be numeric'); if isempty(w), w = 0; end
  if isscalar(w) && (n ~= 1 || w == 0)
    if w ~= 0 && w ~= 1, error('Eigenkleid:var:badWeight', 'var: the weight must be 0, 1 or a vector'); end
    if omit, skip = isnan(y); [m, n] = el_colmean(y, skip); d = y - m; d(skip) = 0; else, m = sum(y, 1) / n; d = y - m; end
    v = sum(abs(d) .^ 2, 1) ./ max(n - (w == 0), min(n, 1));
  else
    w = el_weights(w, x, y, dim, 'var') .* ones(size(y)); if omit, skip = isnan(y) | isnan(w); y(skip) = 0; w(skip) = 0; end
    t = sum(w, 1); m = sum(w .* y, 1) ./ t; v = sum(w .* abs(y - m) .^ 2, 1) ./ t;
  end
  v = reshape(v, s); m = reshape(m, s); if issparse(x), v = sparse(v); m = sparse(m); end
end
function [s, m] = std(varargin), [v, m] = var(varargin{:}); s = sqrt(v); end
function m = median(x, varargin)
  el_check(isnumeric(x) || islogical(x), 'median', 'the input must be numeric or logical'); [a, omit] = el_nanflag(varargin, false, 'median'); type = ''; seen = false;
  for k = numel(a):-1:1, if el_istext(a{k}) && any(strcmpi(a{k}, {'default', 'double', 'native'})), el_check(~seen, 'median', 'the output type can be given only once'); type = lower(char(a{k})); a(k) = []; seen = true; end, end
  dim = el_optional(a, 1, 'median'); [y, s] = el_slices(full(x), dim, 'median'); n = size(y, 1); c = class(x); if islogical(x), y = double(y); elseif isobject(x), c = class(y(1:min(1, end)) - 0); end
  if strcmp(type, 'default') && ~isa(x, 'single') || strcmp(type, 'native') && islogical(x), type = 'double'; end
  if n == 0, m = NaN(1, size(y, 2)); if strcmp(type, 'double'), c = 'double'; end, if strcmp(c, 'logical'), m = false(1, size(y, 2)); else, m = cast(m, c); end
  else
    y = sort(y, 1); bad = false; if isfloat(y), skip = isnan(y); if any(skip(:)), if omit, n = sum(~skip, 1); else, bad = any(skip, 1); end, end, end
    at = (0:size(y, 2)-1) * size(y, 1); p = y(max(floor((n + 1) / 2), 1) + at); q = y(min(floor(n / 2) + 1, size(y, 1)) + at);
    if isfloat(y), m = p / 2 + q / 2; m(p == q) = p(p == q); if any(bad), m(bad) = NaN; end
    elseif strcmp(type, 'double'), m = double(p) / 2 + double(q) / 2;
    elseif isa(y, 'int64') || isa(y, 'uint64'), m = p + (q - p) / 2; k = p < 0 & q > 0; m(k) = (p(k) + q(k)) / 2;
    else, m = cast((double(p) + double(q)) / 2, c); end
  end
  if strcmp(type, 'double'), m = double(m); elseif islogical(x) && ~islogical(m), k = isnan(m); m(k) = 0; m = m ~= 0; end
  m = reshape(m, s); if issparse(x), m = sparse(m); end
end
function [m, f, c] = mode(x, dim)
  el_check(isnumeric(x) || islogical(x) || ischar(x), 'mode', 'the input must be numeric, logical or char'); if nargin < 2, dim = []; end
  [y, s] = el_slices(full(x), dim, 'mode'); n = size(y, 1); f = zeros(s); c = cell(s); y = sort(y, 1); if ischar(x), y = double(y); end, m = zeros(s, 'like', y); if n == 0 && isfloat(y), m(:) = NaN; end
  for k = 1:size(y, 2)
    v = y(:, k); if n == 0, c{k} = v; if ~isempty(dim) || ~isequal(size(x), [0 0]), c{k} = v'; end, continue; end
    g = [true; v(2:n) ~= v(1:n-1)]; q = diff([find(g); n + 1]); u = v(g); [f(k), i] = max(q); m(k) = u(i); if nargout > 2, c{k} = u(q == f(k)); end
  end
  if ischar(x), m = char(m); end, if issparse(x), m = sparse(m); end
end
function m = mad(x, varargin)
  el_check(isnumeric(x) || islogical(x), 'mad', 'the input must be numeric or logical'); if ~isfloat(x), x = double(x); end
  [opt, dim] = el_optional(varargin, 2, 'mad'); if isempty(opt), opt = 0; end
  el_check((isnumeric(opt) || islogical(opt)) && isscalar(opt) && (opt == 0 || opt == 1), 'mad', 'the option must be 0 for the mean or 1 for the median');
  [y, s] = el_slices(x, dim, 'mad'); m = reshape(el_colmad(full(y), opt, true), s); if issparse(x), m = sparse(m); end
end
function m = el_colmad(y, opt, omit)
  if opt, flag = 'omitnan'; if ~omit, flag = 'includenan'; end, m = median(abs(y - median(y, 1, flag)), 1, flag);
  elseif omit, d = abs(y - el_colmean(y, isnan(y))); m = el_colmean(d, isnan(d));
  else, m = mean(abs(y - mean(y, 1)), 1); end
end
function [s, l] = bounds(x, varargin), [s, l] = el_extremes('bounds', x, varargin); end
function r = range(x, varargin), [s, l] = el_extremes('range', x, varargin); r = l - s; end
function [lo, hi] = el_extremes(name, x, a)
  el_check(isnumeric(x) || islogical(x), name, 'the input must be numeric or logical'); [a, omit] = el_nanflag(a, true, name); dim = el_optional(a, 1, name);
  if isempty(dim) && isequal(size(x), [0 0]), lo = x; hi = x; return; end
  flag = 'omitnan'; if ~omit, flag = 'includenan'; end, [y, s] = el_slices(x, dim, name);
  if isempty(y), s(s == 1 & size(x, 1:numel(s)) == 0) = 0; lo = zeros(s, 'like', x); hi = lo; return; end
  lo = reshape(min(y, [], 1, flag), s); hi = reshape(max(y, [], 1, flag), s);
end
function y = skewness(x, varargin)
  [y, n, s, flag] = el_shape('skewness', x, varargin, 3); if ~flag, k = n < 3; y = y .* sqrt(n .* (n - 1)) ./ (n - 2); y(k) = NaN; end, y = reshape(y, s);
end
function y = kurtosis(x, varargin)
  [y, n, s, flag] = el_shape('kurtosis', x, varargin, 4); if ~flag, k = n < 4; y = 3 + (n - 1) ./ ((n - 2) .* (n - 3)) .* ((n + 1) .* y - 3 * (n - 1)); y(k) = NaN; end, y = reshape(y, s);
end
% Central moment p of each slice divided by the standard deviation to the power p.
function [r, n, s, flag] = el_shape(name, x, a, p)
  el_check(isfloat(x), name, 'the input must be single or double'); [flag, dim] = el_optional(a, 2, name); if isempty(flag), flag = 1; end
  el_check((isnumeric(flag) || islogical(flag)) && isscalar(flag) && (flag == 0 || flag == 1), name, 'the flag must be 0 or 1');
  [y, s] = el_slices(x, dim, name); skip = isnan(y); [m, n] = el_colmean(y, skip); y = y - m; r = el_colmean(y .^ p, skip) ./ el_colmean(abs(y) .^ 2, skip) .^ (p / 2);
end
function m = moment(x, p, dim, type)
  el_check(nargin >= 2 && (isnumeric(x) || islogical(x)) && ~isempty(x), 'moment', 'a nonempty numeric array and an order are needed'); if nargin < 3, dim = []; end, if nargin < 4, type = 'c'; end
  el_check(isnumeric(p) && isscalar(p) && isreal(p), 'moment', 'the order must be a real scalar'); el_check(el_istext(type) && any(strcmp(type, {'c', 'a', 'ac', 'r', 'ar', 'ra', 'ca'})), 'moment', 'unknown type');
  if ~isfloat(x), x = double(x); end, [y, s] = el_slices(x, dim, 'moment'); type = char(type); if ~any(type == 'r'), y = y - mean(y, 1); end, if any(type == 'a'), y = abs(y); end
  m = reshape(sum(y .^ p, 1) / size(y, 1), s);
end
)EL";

// ---- normalization and errors ----
static constexpr const char statsScale[] = R"EL(
function [z, mu, sigma] = zscore(x, varargin)
  el_check(isnumeric(x) || islogical(x), 'zscore', 'the input must be numeric'); [a, omit] = el_nanflag(varargin, false, 'zscore'); [opt, dim] = el_optional(a, 2, 'zscore'); if isempty(opt), opt = 0; end
  el_check((isnumeric(opt) || islogical(opt)) && isscalar(opt) && (opt == 0 || opt == 1), 'zscore', 'the option must be 0 or 1'); if ~isfloat(x), x = double(x); end
  if isempty(x) && isempty(dim), z = x; mu = x; sigma = x; return; end, flag = 'includenan'; if omit, flag = 'omitnan'; end
  [sigma, mu] = std(x, opt, dim, flag); s = sigma; s(s == 0) = 1; z = (x - mu) ./ s;
end
function [z, c, s] = normalize(x, varargin)
  el_check(isfloat(x), 'normalize', 'the input must be single or double'); a = varargin; dim = [];
  if ~isempty(a) && ~el_istext(a{1}), dim = a{1}; a(1) = []; el_check(isnumeric(dim) && isscalar(dim) && isreal(dim) && dim >= 1 && dim == fix(dim), 'normalize', 'the dimension must be a positive integer'); end
  if isempty(dim), dim = el_dim(x); end, names = {'zscore', 'norm', 'scale', 'range', 'center', 'medianiqr'}; seen = {}; c = []; s = [];
  if isempty(a), a = {'zscore'}; end
  while ~isempty(a)
    el_check(el_istext(a{1}) && any(strcmpi(a{1}, names)), 'normalize', 'unknown method'); m = lower(char(a{1})); a(1) = []; el_check(~any(strcmp(seen, m)), 'normalize', 'each method can be given only once'); seen{end+1} = m;
    o = []; if ~isempty(a) && ~(el_istext(a{1}) && any(strcmpi(a{1}, names))), el_check(~strcmp(m, 'medianiqr'), 'normalize', 'medianiqr has no option'); o = a{1}; a(1) = []; el_check(~isempty(o), 'normalize', 'the option must not be empty'); if el_istext(o), o = lower(char(o)); end, end
    [p, q] = el_normfactors(x, dim, m, o); if ~isempty(p), c = p; end, if ~isempty(q), s = q; end
  end
  el_check(isscalar(seen) || all(ismember(seen, {'center', 'scale'})), 'normalize', 'only center and scale can be used together');
  if isequal(c, []), c = 0; end, if isequal(s, []), s = 1; end, z = (x - c) ./ s; if issparse(x), z = sparse(z); c = sparse(c); s = sparse(s); end
end
function [c, s] = el_normfactors(x, dim, m, o)
  c = []; s = []; bad = ['invalid option of ' m]; if isempty(o), d = struct('zscore', 'std', 'norm', 2, 'scale', 'std', 'range', [0 1], 'center', 'mean', 'medianiqr', ''); o = d.(m); end
  switch m
    case 'zscore'
      el_check(any(strcmp(o, {'std', 'robust'})), 'normalize', bad); if strcmp(o, 'std'), [s, c] = std(x, 0, dim, 'omitnan'); else, c = median(x, dim, 'omitnan'); s = mad(x, 1, dim); end
    case 'norm'
      el_check(isnumeric(o) && isscalar(o) && isreal(o) && o > 0, 'normalize', 'the order of the norm must be a positive real scalar'); y = abs(x); if isinf(o), s = max(y, [], dim); else, s = sum(y .^ o, dim, 'omitnan') .^ (1 / o); end
    case 'range'
      el_check(isnumeric(o) && isreal(o) && isequal(size(o), [1 2]) && all(isfinite(o)), 'normalize', 'the range must be a row of two real numbers'); lo = min(x, [], dim); w = max(x, [], dim) - lo;
      s = w / (o(2) - o(1)); s(w == 0) = 1; c = lo - o(1) * s;
    case 'medianiqr', c = median(x, dim, 'omitnan'); s = iqr(x, dim);
    case 'center'
      if ischar(o), el_check(any(strcmp(o, {'mean', 'median'})), 'normalize', bad); if o(3) == 'a', c = mean(x, dim, 'omitnan'); else, c = median(x, dim, 'omitnan'); end, else, c = el_normarray(o, x, dim); end
    case 'scale'
      if ischar(o)
        el_check(any(strcmp(o, {'std', 'mad', 'first', 'iqr'})), 'normalize', bad);
        switch o, case 'std', s = std(x, 0, dim, 'omitnan'); case 'mad', s = mad(x, 1, dim); case 'iqr', s = iqr(x, dim); case 'first', k = repmat({':'}, 1, max(ndims(x), dim)); k{dim} = 1; s = x(k{:}); end
      else, s = el_normarray(o, x, dim); end
  end
end
% A scalar, or one number for each slice.
function o = el_normarray(o, x, dim)
  t = size(x); t(end+1:dim) = 1; t(dim) = 1; el_check(isnumeric(o) && (isscalar(o) || isequal(size(o), t)), 'normalize', 'a numeric option must be a scalar or have one number for each slice'); if isa(x, 'single'), o = single(o); end
end
function b = rescale(a, varargin)
  el_check(nargin >= 1 && (isnumeric(a) || islogical(a)), 'rescale', 'the input must be numeric or logical'); l = 0; u = 1; o = varargin; lo = []; hi = [];
  if ~isempty(o) && ~el_istext(o{1}), el_check(numel(o) >= 2 && isnumeric(o{1}) && isnumeric(o{2}), 'rescale', 'a lower and an upper bound are needed'); l = o{1}; u = o{2}; o(1:2) = []; end
  el_check(mod(numel(o), 2) == 0, 'rescale', 'options must be name-value pairs'); if ~isfloat(a), a = double(a); end
  for k = 1:2:numel(o)
    el_check(el_istext(o{k}) && any(strcmpi(o{k}, {'inputmin', 'inputmax'})), 'rescale', 'the options are InputMin and InputMax'); el_check(isnumeric(o{k+1}), 'rescale', 'the input limits must be numeric');
    if strcmpi(o{k}, 'inputmin'), lo = o{k+1}; else, hi = o{k+1}; end
  end
  if ~isa(a, 'single'), l = double(l); u = double(u); lo = double(lo); hi = double(hi); end, el_check(all(all(l <= u)), 'rescale', 'the lower bound must not be larger than the upper bound');
  if isempty(a), b = a; return; end, if isempty(lo), lo = min(a(:)); end, if isempty(hi), hi = max(a(:)); end, el_check(all(all(lo <= hi)), 'rescale', 'InputMin must not be larger than InputMax');
  w = hi - lo; w(w == 0) = 1; b = l + (min(max(a, lo), hi) + 0 * a - lo) ./ w .* (u - l);
end
function e = mape(f, a, varargin), el_check(nargin >= 2, 'mape', 'two arrays are needed'); e = 100 * el_meanerror('mape', f, a, varargin); end
function e = rmse(f, a, varargin), el_check(nargin >= 2, 'rmse', 'two arrays are needed'); e = sqrt(el_meanerror('rmse', f, a, varargin)); end
% Weighted mean of the relative errors (mape) or of the squared errors (rmse).
function e = el_meanerror(name, f, a, o)
  el_check(isfloat(f) && isfloat(a), name, 'the inputs must be single or double'); [o, omit] = el_nanflag(o, false, name); w = []; zero = false; keep = true(1, numel(o)); k = 1;
  while k <= numel(o)
    if el_istext(o{k}) && strcmpi(o{k}, 'weights'), el_check(k < numel(o), name, 'the weights are missing'); w = o{k+1}; el_check(~isempty(w), name, 'the weights must not be empty'); keep(k:k+1) = false; k = k + 1;
    elseif strcmp(name, 'mape') && el_istext(o{k}) && any(strcmpi(o{k}, {'omitzero', 'includezero'})), zero = strcmpi(o{k}, 'omitzero'); keep(k) = false; end
    k = k + 1;
  end
  o = o(keep); dim = el_optional(o, 1, name); el_check(isempty(o) || ~isempty(dim), name, 'the dimension must be a positive integer'); d = a - f;
  if strcmp(name, 'mape'), z = a + 0 * f; d = abs(d ./ a); if zero, a0 = a == 0 & true(size(d)); d(a0) = NaN; end, else, d = abs(d) .^ 2; end
  [y, s] = el_slices(d, dim, name); skip = false(size(y)); if omit, skip = isnan(y); end, if zero, skip = skip | el_slices(a0, dim, name); end
  if isempty(w), e = el_colmean(y, skip); else, w = el_weights(w, d, y, dim, name) .* ones(size(y)); y(skip) = 0; w(skip) = 0; e = sum(w .* y, 1) ./ sum(w, 1); end
  e = reshape(e, s);
end
)EL";

// ---- covariance and correlation ----
static constexpr const char statsCovariance[] = R"EL(
function c = cov(x, varargin)
  el_check((isfloat(x) || islogical(x)) && ismatrix(x), 'cov', 'the input must be a single, double or logical matrix'); a = varargin; mode = 'includenan'; opt = 0;
  if ~isempty(a) && el_istext(a{end}), mode = lower(char(a{end})); a(end) = []; el_check(any(strcmp(mode, {'includenan', 'includemissing', 'omitrows', 'partialrows'})), 'cov', 'unknown option'); end
  el_check(numel(a) <= 2, 'cov', 'too many input arguments'); y = []; two = false;
  if numel(a) == 2, two = true; y = a{1}; opt = a{2}; elseif isscalar(a), if isscalar(a{1}) && (a{1} == 0 || a{1} == 1), opt = a{1}; else, two = true; y = a{1}; end, end
  el_check((isnumeric(opt) || islogical(opt)) && isscalar(opt) && (opt == 0 || opt == 1), 'cov', 'the normalization must be 0 or 1');
  if two, el_check((isfloat(y) || islogical(y)) && ismatrix(y) && numel(y) == numel(x), 'cov', 'x and y must have the same number of elements'); x = [x(:) y(:)];
  elseif isequal(size(x), [0 0]), c = NaN; if isa(x, 'single'), c = single(c); end, return; elseif isrow(x), x = x(:); end
  x = full(x); if islogical(x), x = double(x); end, bad = isnan(x); if strcmp(mode, 'omitrows'), x = x(~any(bad, 2), :); end
  if ~strcmp(mode, 'partialrows') || ~any(bad(:)), c = el_cov(x, opt); return; end
  n = size(x, 2); c = zeros(n, 'like', x);
  for i = 1:n, for j = i:n, q = el_cov(x(~bad(:, i) & ~bad(:, j), [i j]), opt); c(i, j) = q(1, 2); c(j, i) = q(2, 1); end, end
end
function c = el_cov(x, opt)
  n = size(x, 1); if n == 0, c = NaN(size(x, 2), 'like', x); return; end, d = x - sum(x, 1) / n; c = d' * d; c = (c + c') / 2 / max(n - (opt == 0), 1);
end
function [r, p, lo, hi] = corrcoef(x, varargin)
  el_check((isfloat(x) || islogical(x)) && ismatrix(x), 'corrcoef', 'the input must be a single, double or logical matrix'); a = varargin; alpha = 0.05; rows = 'all';
  if ~isempty(a) && ~el_istext(a{1})
    y = a{1}; a(1) = []; el_check((isfloat(y) || islogical(y)) && ismatrix(y) && numel(y) == numel(x), 'corrcoef', 'x and y must have the same number of elements'); x = [x(:) y(:)];
  elseif isrow(x), x = x(:); end
  el_check(mod(numel(a), 2) == 0, 'corrcoef', 'options must be name-value pairs');
  for k = 1:2:numel(a)
    v = a{k+1}; el_check(el_istext(a{k}) && any(strcmpi(a{k}, {'alpha', 'rows'})), 'corrcoef', 'the options are Alpha and Rows');
    if strcmpi(a{k}, 'alpha'), el_check(isnumeric(v) && isscalar(v) && isreal(v) && v >= 0 && v <= 1, 'corrcoef', 'alpha must be between 0 and 1'); alpha = double(v);
    else, el_check(el_istext(v) && any(strcmpi(v, {'all', 'complete', 'pairwise'})), 'corrcoef', 'rows must be all, complete or pairwise'); rows = lower(char(v)); end
  end
  if isequal(size(x), [0 0]), r = NaN('like', x); p = r; lo = r; hi = r; return; end
  el_check(nargout < 2 || isreal(x), 'corrcoef', 'tests need real values'); type = class(x); if islogical(x), type = 'double'; end
  x = full(double(x)); bad = isnan(x); if strcmp(rows, 'complete'), x = x(~any(bad, 2), :); end, m = size(x, 2); n = size(x, 1); r = el_corr(x);
  if strcmp(rows, 'pairwise') && any(bad(:))
    n = zeros(m); for i = 1:m, for j = i:m, k = ~bad(:, i) & ~bad(:, j); q = el_corr(x(k, [i j])); r(i, j) = q(1, 2); r(j, i) = q(2, 1); n(i, j) = sum(k); n(j, i) = n(i, j); end, end
  end
  if nargout < 2, r = cast(r, type); return; end
  % t test and Fisher transformation. Ref: Fisher, Metron 1 (1921) 3.
  n = n .* ones(m); v = max(n - 2, 0); p = NaN(m); k = v > 0 & ~isnan(r); if any(k(:)), p(k) = el_incbeta(1 - r(k) .^ 2, r(k) .^ 2, v(k) / 2, 0.5); end
  w = NaN(m); w(n > 3) = sqrt(2) * erfinv(1 - alpha) ./ sqrt(n(n > 3) - 3); w(n == 3) = Inf; z = atanh(r); lo = tanh(z - w); hi = tanh(z + w); k = abs(r) == 1 & n > 3; lo(k) = r(k); hi(k) = r(k);
  k = logical(eye(m)) & ~isnan(r); p(k) = 1; lo(k) = 1; hi(k) = 1; r = cast(r, type); p = cast(p, type); lo = cast(lo, type); hi = cast(hi, type);
end
function r = el_corr(x)
  if size(x, 1) < 2, r = NaN(size(x, 2)); return; end
  c = el_cov(x, 0); v = real(diag(c)); v(all(x == x(1, :), 1)) = 0; r = c ./ sqrt(v * v'); r(v == 0, :) = NaN; r(:, v == 0) = NaN; k = abs(r) > 1; r(k) = r(k) ./ abs(r(k)); r(logical(diag(v > 0 & isfinite(v)))) = 1;
end
% Incomplete beta function ratio at x = 1 - y from its continued fraction. Ref: Didonato & Morris, ACM TOMS 18 (1992) 360;
% evaluation: Lentz, Appl. Opt. 15 (1976) 668.
% https://doi.org/10.1145/131766.131776 https://doi.org/10.1364/AO.15.000668
function p = el_incbeta(x, y, a, b)
  x = x(:); y = y(:); a = a(:) .* ones(size(x)); b = b .* ones(size(x)); k = x > (a + 1) ./ (a + b + 2); [x(k), y(k)] = deal(y(k), x(k)); [a(k), b(k)] = deal(b(k), a(k));
  front = exp(a .* log(x) + b .* log(y) + gammaln(a + b) - gammaln(a) - gammaln(b)) ./ a; tiny = 1e-300; c = ones(size(x)); d = 1 - (a + b) .* x ./ (a + 1); d(d == 0) = tiny; d = 1 ./ d; h = d;
  for m = 1:10000
    q = m * (b - m) .* x ./ ((a + 2 * m - 1) .* (a + 2 * m)); d = 1 + q .* d; d(d == 0) = tiny; c = 1 + q ./ c; c(c == 0) = tiny; d = 1 ./ d; h = h .* c .* d;
    q = -(a + m) .* (a + b + m) .* x ./ ((a + 2 * m) .* (a + 2 * m + 1)); d = 1 + q .* d; d(d == 0) = tiny; c = 1 + q ./ c; c(c == 0) = tiny; d = 1 ./ d; h = h .* c .* d; if all(abs(c .* d - 1) < 4 * eps), break; end
  end
  p = front .* h; p(x == 0) = 0; p(k) = 1 - p(k);
end
function [r, s] = corrcov(c)
  el_check(isfloat(c) && ismatrix(c) && size(c, 1) == size(c, 2), 'corrcov', 'the covariance must be a square single or double matrix'); if isempty(c), r = c; s = zeros(0, 1, 'like', c); return; end, d = real(diag(c)); t = 100 * eps(class(c)) * max(abs(c(:)));
  el_check(all(all(abs(c - c') <= t)) && ~any(d < 0), 'corrcov', 'the covariance must be symmetric and positive semidefinite');
  s = sqrt(d); r = c ./ (s * s'); el_check(~any(abs(r(:)) > 1 + 100 * eps(class(c))), 'corrcov', 'the covariance must be positive semidefinite'); k = abs(r) > 1; r(k) = r(k) ./ abs(r(k)); r(logical(diag(d > 0))) = 1;
end
)EL";

// ---- quantiles and histogram counts ----
static constexpr const char statsQuantile[] = R"EL(
function q = quantile(x, varargin)
  [p, dim, method] = el_optional(varargin, 3, 'quantile'); if isempty(p), p = 0:0.25:1; end
  el_check(isnumeric(p) && isreal(p) && isvector(p), 'quantile', 'the probabilities must be a real vector'); p = double(p); if isscalar(p) && p > 1, el_check(p == fix(p) && isfinite(p), 'quantile', 'the number of quantiles must be an integer'); p = (1:p) / (p + 1); end
  q = el_quantile('quantile', x, p, dim, method);
end
function q = prctile(x, varargin)
  [p, dim, method] = el_optional(varargin, 3, 'prctile'); if isempty(p), p = 0:25:100; end
  el_check(isnumeric(p) && isreal(p) && isvector(p), 'prctile', 'the percentages must be a real vector'); q = el_quantile('prctile', x, double(p) / 100, dim, method);
end
function [r, q] = iqr(x, dim)
  if nargin < 2, dim = []; end, el_check(isnumeric(x), 'iqr', 'the input must be numeric'); if ~isfloat(x), x = double(x); end
  p = [0.25; 0.75]; if isrow(x) && (isempty(dim) || isequal(dim, 2)), p = p'; end, q = el_quantile('iqr', x, p, dim, []);
  [y, s] = el_slices(x, dim, 'iqr'); t = el_colquantile(y, p(:), 5); r = reshape(t(2, :) - t(1, :), s);
end
function q = el_quantile(name, x, p, dim, method)
  el_check(isnumeric(x), name, 'the input must be numeric'); el_check(isreal(x), name, 'the input must be real'); if ~isfloat(x), x = double(x); end, if isempty(method), method = 5; end
  el_check(~any(p < 0 | p > 1), name, 'a probability is out of range'); el_check(isnumeric(method) && isscalar(method) && any(method == 1:9), name, 'the method must be an integer from 1 to 9');
  [y, s] = el_slices(x, dim, name); q = el_colquantile(y, p(:), method);
  if isempty(dim) && (isvector(x) || isequal(size(x), [0 0])) || el_istext(dim) || isvector(x) && isequal(double(dim), el_dim(x)), q = reshape(q, size(p)); return; end
  if isempty(dim), dim = el_dim(x); end, d = min(dim); s(end+1:d) = 1; n = numel(s); q = permute(reshape(q, [numel(p) s]), [2:d 1 d+2:n+1 d+1]);
end
% Quantiles of each column of y without NaN; the methods are the definitions 1 to 9 of the reference.
% Ref: Hyndman & Fan, Am. Stat. 50 (1996) 361.
% https://doi.org/10.1080/00031305.1996.10473566
function q = el_colquantile(y, p, method)
  y = sort(full(y), 1); n = sum(~isnan(y), 1); N = size(y, 1); if N == 0, q = NaN(numel(p), size(y, 2), 'like', y); return; end
  switch method, case {1, 2, 4}, m = 0; case 3, m = -0.5; case 5, m = 0.5; case 6, m = p; case 7, m = 1 - p; case 8, m = (p + 1) / 3; case 9, m = p / 4 + 3 / 8; end
  h = p * n + m; r = round(h); k = abs(h - r) <= 4 * eps * max(abs(h), 1); h(k) = r(k); j = floor(h); g = h - j;
  switch method, case 1, g = double(g > 0); case 2, g = (1 + (g > 0)) / 2; case 3, g = double(g > 0 | mod(j, 2) == 1); end
  k = isnan(h) | n == 0; j(k) = 1; at = (0:size(y, 2)-1) * N; top = max(n, 1) .* ones(size(j)); a = y(min(max(j, 1), top) + at); b = y(min(max(j + 1, 1), top) + at); a = reshape(a, size(j)); b = reshape(b, size(j));
  q = (1 - g) .* a + g .* b; e = g == 0 | a == b; q(e) = a(e); e = g == 1; q(e) = b(e); q(k) = NaN;
end
function [nn, xx] = hist(varargin)
  a = varargin; ax = {}; if numel(a) > 1 && ~isnumeric(a{1}) && ~islogical(a{1}) && isgraphics(a{1}, 'axes'), ax = a(1); a(1) = []; end
  el_check(~isempty(a) && (isnumeric(a{1}) || islogical(a{1})) && isreal(a{1}) && ~isempty(a{1}), 'hist', 'the data must be a nonempty real array'); y = a{1}; a(1) = []; if ~isfloat(y), y = double(y); end, y = full(y);
  b = 10; norm = []; if ~isempty(a) && ~el_istext(a{1}), if ~isempty(a{1}), b = a{1}; end, a(1) = []; if ~isempty(a) && ~el_istext(a{1}), norm = a{1}; a(1) = []; end, end
  el_check((isnumeric(b) || islogical(b)) && isreal(b) && isvector(b), 'hist', 'the second argument must be the number of bins or a vector of centers'); row = isvector(y); if row, y = y(:); end, y = y(:, :); m = size(y, 2);
  if isscalar(b)
    b = fix(double(b)); el_check(b >= 1 && isfinite(b), 'hist', 'the number of bins must be positive'); v = y(isfinite(y)); if isempty(v), v = zeros(1, 'like', y); end, lo = min(v); w = max(v) - lo;
    if w == 0, x = lo - floor((b - 1) / 2) + (0:b-1)'; else, x = lo + w * (2 * (1:b)' - 1) / (2 * b); end
  else, x = sort(b(:)); if ~isfloat(x), x = double(x); end, end
  % A bin has its upper edge and not its lower edge.
  k = numel(x); e = x(1:k-1) + diff(x) / 2; n = zeros(k, m);
  for j = 1:m, v = y(~isnan(y(:, j)), j); if ~isempty(v), c = histc(-double(v), [-Inf; -double(e(end:-1:1)); Inf]); c(end-1) = c(end-1) + c(end); n(:, j) = c(k:-1:1); end, end
  if ~isempty(norm), el_check(isnumeric(norm) && isreal(norm) && (isscalar(norm) || isvector(norm) && numel(norm) == m) && all(norm > 0), 'hist', 'the norm must be positive, with one number or one for each column'); n = n ./ sum(n, 1) .* double(norm(:)'); end
  if row, n = n'; x = x'; end, if nargout == 0, bar(ax{:}, x, n, 1, a{:}); else, nn = n; xx = x; end
end
)EL";

// ---- moving windows ----
static constexpr const char statsMoving[] = R"EL(
function y = movfun(f, x, wlen, varargin)
  el_check(nargin >= 3, 'movfun', 'a function, data and a window length are needed'); el_check(isa(f, 'function_handle'), 'movfun', 'the first argument must be a function handle');
  y = el_move('movfun', f, x, wlen, el_moveoptions('movfun', varargin, false), 0);
end
function y = movmean(x, wlen, varargin), y = el_movestat('movmean', x, wlen, varargin, false, @(w, flag) mean(w, 1, flag)); end
function y = movmedian(x, wlen, varargin), y = el_movestat('movmedian', x, wlen, varargin, false, @(w, flag) median(w, 1, flag)); end
function y = movmin(x, wlen, varargin), y = el_movestat('movmin', x, wlen, varargin, true, @(w, flag) min(w, [], 1, flag)); end
function y = movmax(x, wlen, varargin), y = el_movestat('movmax', x, wlen, varargin, true, @(w, flag) max(w, [], 1, flag)); end
function y = movsum(x, wlen, varargin), y = el_movestat('movsum', x, wlen, varargin, false, @(w, flag) sum(w, 1, flag)); end
function y = movprod(x, wlen, varargin), y = el_movestat('movprod', x, wlen, varargin, false, @(w, flag) prod(w, 1, flag)); end
function y = movstd(x, wlen, varargin), [k, a] = el_moveweight('movstd', varargin); y = el_movestat('movstd', x, wlen, a, false, @(w, flag) std(w, k, 1, flag)); end
function y = movvar(x, wlen, varargin), [k, a] = el_moveweight('movvar', varargin); y = el_movestat('movvar', x, wlen, a, false, @(w, flag) var(w, k, 1, flag)); end
function y = movmad(x, wlen, varargin), y = el_movestat('movmad', x, wlen, varargin, false, @(w, flag, o) el_colmad(w, ~strcmp(o.method, 'mean'), strcmp(flag, 'omitnan'))); end
function [k, a] = el_moveweight(name, a)
  k = 0; if ~isempty(a) && ~el_istext(a{1}), if ~isempty(a{1}), k = a{1}; end, a(1) = []; end, el_check((isnumeric(k) || islogical(k)) && isscalar(k) && (k == 0 || k == 1), name, 'the normalization must be 0 or 1');
end
function y = el_movestat(name, x, wlen, a, omit, f)
  o = el_moveoptions(name, a, omit); flag = 'includenan'; if o.omit, flag = 'omitnan'; end, if ~isfloat(x) && ~strcmp(name, 'movmin') && ~strcmp(name, 'movmax') && ~strcmp(name, 'movmedian') && (isnumeric(x) || islogical(x)), x = double(x); end
  if strcmp(name, 'movmad'), g = @(w) f(w, flag, o); else, g = @(w) f(w, flag); end, y = el_move(name, g, x, wlen, o, 1 + any(strcmp(name, {'movmin', 'movmax', 'movmad'})));
end
function o = el_moveoptions(name, a, omit)
  o = struct('dim', [], 'ends', 'shrink', 'points', [], 'omit', omit, 'nanval', NaN, 'outdim', [], 'method', 'median', 'letter', false); general = strcmp(name, 'movfun'); if ~general, [a, o.omit] = el_nanflag(a, omit, name); end
  if ~general && ~isempty(a) && ~el_istext(a{1}), o.dim = a{1}; a(1) = []; el_check(~isempty(o.dim), name, 'the dimension must be a positive integer'); end, el_check(mod(numel(a), 2) == 0, name, 'options must be name-value pairs');
  for k = 1:2:numel(a)
    el_check(el_istext(a{k}), name, 'an option name must be text'); v = a{k+1}; q = lower(char(a{k})); if el_istext(v), v = lower(char(v)); end
    if strcmp(q, 'endpoints'), el_check(ischar(v) && any(strcmp(v, {'shrink', 'discard', 'fill', 'same', 'periodic'})) || isnumeric(v) && isscalar(v) || general && ischar(a{k+1}) && isscalar(v), name, 'unknown value of Endpoints'); if ischar(v) && isscalar(v), v = double(a{k+1}); o.letter = true; end, o.ends = v;
    elseif strcmp(q, 'samplepoints'), el_check(isnumeric(v) && isreal(v) && isvector(v) && all(isfinite(v)) && all(diff(double(v(:))) > 0), name, 'SamplePoints must be a vector of increasing numbers'); o.points = double(v(:));
    elseif strcmp(q, 'method') && strcmp(name, 'movmad'), el_check(any(strcmp(v, {'median', 'mean'})), name, 'the method must be median or mean'); o.method = v;
    elseif strcmp(q, 'dim') && general, o.dim = v;
    elseif strcmp(q, 'nancond') && general, el_check(any(strcmp(v, {'omitnan', 'includenan', 'omitmissing', 'includemissing'})), name, 'unknown value of nancond'); o.omit = v(1) == 'o';
    elseif strcmp(q, 'nanval') && general, el_check(isnumeric(v) && isscalar(v), name, 'nanval must be a numeric scalar'); o.nanval = v;
    elseif strcmp(q, 'outdim') && general, el_check(isnumeric(v) && isreal(v) && isvector(v) && all(v >= 1 & v == fix(v)), name, 'outdim must have positive integers'); o.outdim = v;
    else, error(['Eigenkleid:' name ':unknownOption'], '%s: unknown option ''%s''', name, q); end
  end
  el_check(isempty(o.dim) || isnumeric(o.dim) && isscalar(o.dim) && isreal(o.dim) && o.dim >= 1 && o.dim == fix(o.dim), name, 'the dimension must be a positive integer');
end
% First and last index of the window of each element; they can be outside 1:n.
function [lo, hi] = el_windows(name, wlen, n, o)
  el_check(isnumeric(wlen) && isreal(wlen) && any(numel(wlen) == [1 2]) && all(isfinite(wlen(:))) && all(wlen(:) >= 0) && (numel(wlen) == 2 || wlen > 0), name, 'the window length must be a positive number or two nonnegative numbers');
  w = double(wlen); one = isscalar(w); i = (1:n)'; t = o.points;
  if isempty(t)
    if ~one, b = fix(w(1)); a = fix(w(2)); elseif w == fix(w) && mod(w, 2) == 0, b = w / 2; a = b - 1; else, b = fix(w / 2); a = b; end, lo = i - b; hi = i + a; return;
  end
  el_check(numel(t) == n, name, 'SamplePoints must have one number for each element along the dimension'); if one, w = [w w] / 2; end
  h = diff(t); if n < 2 || max(h) - min(h) <= 4 * eps * max(abs(t)), h = (t(n) - t(1)) / max(n - 1, 1); if n < 2, h = 1; end, w = w / h; k = round(w); e = abs(w - k) <= 8 * eps * max(w, 1); w(e) = k(e); a = floor(w(2)); if one, a = ceil(w(2)) - 1; end, lo = i - floor(w(1)); hi = i + max(a, 0); return; end
  el_check(ischar(o.ends) && strcmp(o.ends, 'shrink'), name, 'Endpoints must be shrink when SamplePoints are not uniform'); lo = el_countbelow(t, t - w(1), false) + 1; hi = max(el_countbelow(t, t + w(2), ~one), i);
end
% Number of elements of t that are less than each q, or not larger than q with equal; both are sorted.
function c = el_countbelow(t, q, equal)
  n = numel(t); if equal, [~, k] = sort([t; q]); in = k <= n; else, [~, k] = sort([q; t]); in = k > n; end, c = cumsum(in); c = c(~in);
end
% Result of f for each window. native is 0 for a function of the user, 1 for a function that handles NaN itself, and 2
% when that function also ignores the NaN outside the data.
function r = el_move(name, f, x, wlen, o, native)
  el_check(isnumeric(x) || islogical(x) || ischar(x) && ~native, name, 'the data must be numeric or logical'); el_check(~o.letter || ischar(x), name, 'Endpoints can be a letter only for text'); s = size(x); dim = o.dim; if isempty(dim), dim = el_dim(x); end, s(end+1:dim) = 1; n = s(dim);
  if isempty(x), el_check(isnumeric(wlen), name, 'the window length must be numeric'); r = x; return; end
  [lo, hi] = el_windows(name, wlen, n, o); order = [dim 1:dim-1 dim+1:numel(s)]; y = full(x); if dim > 1, y = permute(y, order); end, m = numel(x) / n; y = reshape(y, n, m); ends = o.ends; if isnumeric(ends) && isnan(ends), ends = 'fill'; end, edge = [];
  if native && strcmp(ends, 'fill'), ends = 'shrink'; if native == 1, edge = lo < 1 | hi > n; if ~isfloat(y), y = double(y); end, end, end
  if ~ischar(ends) || strcmp(ends, 'fill'), v = NaN; if ~ischar(ends), v = ends; end, if islogical(y), y = double(y); end, y = [y; repmat(cast(v, class(y)), 1, m)]; ends = 'value';
  elseif strcmp(ends, 'shrink'), lo = max(lo, 1); hi = min(hi, n);
  elseif strcmp(ends, 'discard'), k = lo >= 1 & hi <= n; lo = lo(k); hi = hi(k); end
  nr = numel(lo); len = hi - lo + 1; r = []; [len, at] = sort(len); first = [find([true; len(2:end) ~= len(1:end-1)]); nr + 1]; if nr == 0, s(dim) = 0; r = reshape(y(1:0), s); return; end
  % Windows of one length are the columns of one matrix; the matrix has a limited size.
  for g = 1:numel(first) - 1
    w = len(first(g)); step = max(1, floor(2^20 / (w * m)));
    for a = first(g):step:first(g+1) - 1
      c = at(a:min(a + step, first(g+1)) - 1); i = lo(c)' + (0:w-1)';
      if strcmp(ends, 'same'), i = min(max(i, 1), n); elseif strcmp(ends, 'periodic'), i = mod(i - 1, n) + 1; elseif strcmp(ends, 'value'), i(i < 1 | i > n) = n + 1; end
      v = reshape(y(i(:), :), w, numel(c) * m); if native, v = f(v); else, v = el_moveapply(f, v, o, isnan(v) & repmat(i <= n, 1, m)); end
      if isequal(r, []), depth = numel(v) / (numel(c) * m); if ischar(v), r = repmat(' ', [nr m depth]); else, r = zeros(nr, m, depth, 'like', v); end, elseif ~isreal(v) && isreal(r), r = complex(r); end
      r(c, :, :) = reshape(v, numel(c), m, depth);
    end
  end
  if any(edge), r(edge, :) = NaN; end, if ~isempty(o.outdim), el_check(all(o.outdim <= depth), name, 'outdim is larger than the number of outputs'); r = r(:, :, o.outdim); depth = numel(o.outdim); end
  if depth > 1 && m == 1, r = reshape(r, nr, depth); return; end
  s(dim) = nr; if dim > 1, back = [2:dim 1 dim+1:numel(s)]; if depth > 1, back(end+1) = numel(s) + 1; end, r = permute(reshape(r, [s(order) depth]), back); else, r = reshape(r, [s depth]); end
end
% f of each column of w. A window with NaN in the data, where skip is true, gives NaN, or f of its other values with omit.
function r = el_moveapply(f, w, o, skip)
  bad = any(skip, 1); if ~any(bad), r = el_movecall(f, w); return; end, n = size(w, 2);
  if ~o.omit, r = el_movecall(f, w); r = reshape(r, n, numel(r) / n); r(bad, :) = NaN; return; end
  c = cell(1, n); for k = find(bad), v = w(~skip(:, k), k); if ~isempty(v), c{k} = f(v); end, end
  d = 1; k = find(~cellfun(@isempty, c), 1); if ~isempty(k), d = numel(c{k}); end, if any(~bad), q = el_movecall(f, w(:, ~bad)); d = numel(q) / sum(~bad); r = zeros(n, d, 'like', q); r(~bad, :) = reshape(q, sum(~bad), d); else, r = zeros(n, d); end
  for k = find(bad), if isempty(c{k}), r(k, :) = o.nanval; else, r(k, :) = c{k}(:); end, end
end
% f must work on columns; it is called for each column when a window has one element or f returns too few values.
function r = el_movecall(f, w)
  n = size(w, 2); if n == 1, r = f(w); return; end, if size(w, 1) > 1, r = f(w); if ~isempty(r) && mod(numel(r), n) == 0, return; end, end
  c = cell(n, 1); for k = 1:n, c{k} = reshape(f(w(:, k)), 1, []); end, el_check(all(cellfun(@numel, c) == numel(c{1})) && ~isempty(c{1}), 'movfun', 'the function must return the same number of values for each window'); r = vertcat(c{:});
end
)EL";

template <typename Config>
void Lib<Config>::registerStats(In& in) {
  // cummax and cummin: (X, dim or vector of dimensions or 'all', direction, NaN flag, 'linear', 'ComparisonMethod', m).
  auto cumulative = [&](const std::string& name, bool isMax) {
    in.addFunction(name, [name, isMax](In&, Values& a, int nargout) {
      nargs(a, 1, 8);
      auto bad = [&](const std::string& why) { raise(name + ": " + why, "Eigenkleid:" + name + ":badInput"); };
      Array x = a[0].isSparse() ? a[0].full() : a[0];
      if (!isArithmeticClass(x.classId()) || x.is(ClassId::Char)) bad("the input must be numeric or logical");
      std::vector<size_t> dims{defaultDim(x)};
      bool reverse = false, includeNan = false, linear = false;
      std::string method = "auto";
      for (size_t k = 1; k < a.size(); ++k) {
        const std::string o = isText(a[k]) ? lower(a[k].text()) : "";
        if (k == 1 && (!isText(a[k]) || o == "all")) {
          if (a[k].isEmpty()) continue;
          dims = dimsArg(a[k], x);
        } else if (o == "forward" || o == "reverse") {
          reverse = o == "reverse";
        } else if (o == "includenan" || o == "omitnan" || o == "includemissing" || o == "omitmissing") {
          includeNan = o[0] == 'i';
        } else if (o == "linear") {
          linear = true;
        } else if (o == "comparisonmethod" && k + 1 < a.size() && isText(a[k + 1])) {
          method = lower(a[++k].text());
          if (method != "auto" && method != "real" && method != "abs") bad("the method must be auto, real or abs");
        } else {
          bad("invalid option");
        }
      }
      // Elements in the order of the slices, and their positions in x.
      std::vector<double> position;
      dims = {mergeInPlace(x, dims, &position)};
      Dims d = x.dims();
      while (d.size() <= dims[0]) d.push_back(1);
      const Eigen::Index n = d[dims[0]];
      Eigen::Index pre = 1, post = 1;
      for (size_t k = 0; k < dims[0]; ++k) pre *= d[k];
      for (size_t k = dims[0] + 1; k < d.size(); ++k) post *= d[k];
      if (x.isEmpty()) post = 0;
      std::vector<Eigen::Index> src(static_cast<size_t>(x.numel()));
      std::vector<double> index(src.size());
      const auto scan = [&](const auto& isNan, const auto& better) {
        for (Eigen::Index p = 0; p < post; ++p)
          for (Eigen::Index i = 0; i < pre; ++i) {
            const Eigen::Index start = i + p * pre * n;
            Eigen::Index best = -1;
            for (Eigen::Index t = 0; t < n; ++t) {
              const Eigen::Index at = start + (reverse ? n - 1 - t : t) * pre;
              if (best < 0)
                best = at;
              else if (isNan(best))
                best = includeNan || isNan(at) ? best : at;
              else if (isNan(at) ? includeNan : better(at, best))
                best = at;
              src[size_t(at)] = best;
              index[size_t(at)] = pos(linear ? position[size_t(best)] : double((best - start) / pre));
            }
          }
      };
      if (method == "auto" ? x.isComplex() : method == "abs" || x.isComplex()) {
        const auto v = x.template convertedTo<std::complex<double>>();
        std::vector<std::pair<double, double>> key;
        key.reserve(v.size());
        for (const auto& z : v)
          key.push_back(method == "real" ? std::make_pair(z.real(), z.imag())
                                         : std::make_pair(std::abs(z), std::arg(z)));
        scan([&](Eigen::Index k) { return std::isnan(v[size_t(k)].real()) || std::isnan(v[size_t(k)].imag()); },
             [&](Eigen::Index p, Eigen::Index q) {
               return isMax ? key[size_t(p)] > key[size_t(q)] : key[size_t(p)] < key[size_t(q)];
             });
      } else {
        withExactVector(x, [&](const auto& v) {
          scan([&](Eigen::Index k) { return v[size_t(k)] != v[size_t(k)]; },
               [&](Eigen::Index p, Eigen::Index q) {
                 return isMax ? v[size_t(p)] > v[size_t(q)] : v[size_t(p)] < v[size_t(q)];
               });
          return 0;
        });
      }
      Values out{Indexing<Config>::gather(x, src, x.dims())};
      out[0].narrowComplex();
      if (nargout > 1) out.push_back(Array::make(ClassId::Double, x.dims(), std::move(index)));
      return out;
    });
  };
  cumulative("cummax", true);
  cumulative("cummin", false);
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse)
    for (const char* s : {statsSlices, statsSpread, statsScale, statsCovariance, statsQuantile, statsMoving})
      in.addScriptFunctions(s);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryStats_H
