// EigenKleid: groups of observations, partitions, bootstrap samples, outliers, discriminant analysis and distributions
// by name, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryGroups_H
#define EigenKleid_LibraryGroups_H

namespace EigenKleid {
namespace internal {

// The values that a definition leaves open, such as the order of groups and the default options, are those of RunMat.
static constexpr const char groupTools[] = R"EL(
% ---- groups, options and tables of counts ----
% The number of the group of each value, the names of the groups and their values.
function [g, names, levels] = grp2idx(s)
  el_check(nargin == 1, 'grp2idx', 'one grouping variable is needed');
  if iscategorical(s)
    names = categories(s); levels = categorical(names); [~, g] = ismember(s(:), levels); g(g == 0) = NaN; return;
  end
  if ischar(s), t = cellstr(s); elseif isstring(s), t = cellstr(s(:)); else, t = s; end
  if iscell(t)
    el_check(iscellstr(t), 'grp2idx', 'a cell array must have texts'); [levels, i, g] = unique(t(:), 'stable'); names = levels; if ischar(s), levels = s(i, :); end, return;
  end
  el_check((isnumeric(s) || islogical(s)) && isreal(s) && (isvector(s) || isempty(s)), 'grp2idx', 'the grouping variable must be a vector, texts or a categorical array');
  s = full(s(:)); bad = s ~= s; [levels, ~, k] = unique(s(~bad)); g = NaN(size(s)); g(~bad) = k;
  if islogical(s), t = {'false'; 'true'}; names = t(double(levels) + 1); else, names = arrayfun(@num2str, levels, 'UniformOutput', false); end, names = names(:);
end
% The common groups of one or more grouping variables, in rows: names has one column for each variable.
function [g, names] = el_grouprows(name, s, n)
  if ~iscell(s) || iscellstr(s), s = {s}; end, G = zeros(n, numel(s)); known = cell(1, numel(s));
  for k = 1:numel(s), [q, known{k}] = grp2idx(s{k}); el_check(numel(q) == n, name, 'a grouping variable must have one value for each row'); G(:, k) = q; end
  g = NaN(n, 1); ok = ~any(isnan(G), 2); [U, ~, g(ok)] = unique(G(ok, :), 'rows'); names = cell(size(U)); for k = 1:numel(s), names(:, k) = known{k}(U(:, k)); end
end
function varargout = grpstats(X, group, which, varargin)
  el_check(nargin > 0 && (isnumeric(X) || islogical(X)) && ismatrix(X), 'grpstats', 'the data must be a matrix'); if isrow(X), X = X(:); end
  if nargin < 2, group = []; end, if nargin < 3 || isempty(which), which = {'mean'}; end, alpha = 0.05; if ~isempty(varargin), alpha = varargin{end}; end
  if isa(which, 'function_handle'), which = {which}; else, if ~iscell(which), which = cellstr(which); end, end, n = size(X, 1); d = size(X, 2);
  if isempty(group), g = ones(n, 1); names = {'1'}; else, [g, names] = el_grouprows('grpstats', group, n); end, m = size(names, 1); varargout = cell(1, numel(which));
  for k = 1:numel(which)
    f = which{k};
    if ~isa(f, 'function_handle')
      if strcmpi(f, 'gname'), varargout{k} = names; continue; end, f = el_groupstat(char(f), alpha);
    end
    r = [];
    for i = 1:m
      for j = 1:d
        x = X(g == i, j); v = f(x(~isnan(x))); if i == 1 && j == 1, r = zeros(m, d, numel(v)); end, r(i, j, :) = v;
      end
    end, varargout{k} = r;
  end
end
function f = el_groupstat(name, alpha)
  switch lower(name)
    case 'mean', f = @mean; case 'sem', f = @(x) std(x) / sqrt(numel(x)); case 'std', f = @(x) std(x); case 'var', f = @(x) var(x);
    case 'median', f = @(x) median(x); case 'numel', f = @numel; case 'min', f = @min; case 'max', f = @max; case 'range', f = @(x) max(x) - min(x);
    case 'meanci', f = @(x) mean(x) + [-1 1] * tinv(1 - alpha / 2, numel(x) - 1) * std(x) / sqrt(numel(x));
    case 'predci', f = @(x) mean(x) + [-1 1] * tinv(1 - alpha / 2, numel(x) - 1) * std(x) * sqrt(1 + 1 / numel(x));
    otherwise, el_check(false, 'grpstats', ['unknown statistic ''' name '''']);
  end
end
% C(i, j) counts the values that are known as group i and were predicted as group j.
function [C, order] = confusionmat(known, predicted, varargin)
  el_check(nargin > 1 && numel(varargin) ~= 1, 'confusionmat', 'the known and the predicted groups are needed'); o = el_optstruct(varargin, 'confusionmat', {'Order'}, struct('Order', []));
  if ischar(known), known = cellstr(known); end, if ischar(predicted), predicted = cellstr(predicted); end, n = numel(known); el_check(numel(predicted) == n, 'confusionmat', 'the two groupings must have the same length');
  if isstring(known) || isstring(predicted), known = string(known); predicted = string(predicted); end
  [g, ~, order] = grp2idx([known(:); predicted(:)]);
  if ~isempty(o.Order)
    want = o.Order(:); if ischar(o.Order), want = cellstr(o.Order); end, if isstring(want), want = cellstr(want); end
    [found, at] = ismember(order, want); el_check(all(found), 'confusionmat', 'the order must have all groups'); k = ~isnan(g); g(k) = at(g(k)); order = want;
  end
  a = g(1:n); b = g(n+1:end); k = ~isnan(a) & ~isnan(b); m = size(order, 1); C = accumarray([a(k) b(k)], 1, [m m]);
end
% ---- options for functions of statistics ----
function n = el_statnames(), n = {'Display', 'MaxFunEvals', 'MaxIter', 'TolBnd', 'TolFun', 'TolTypeFun', 'TolX', 'TolTypeX', 'GradObj', 'Jacobian', 'DerivStep', 'FunValCheck', 'Robust', 'RobustWgtFun', 'WgtFun', 'Tune', 'UseParallel', 'UseSubstreams', 'Streams', 'OutputFcn'}; end
function o = statset(varargin)
  if nargin == 1 && ~isstruct(varargin{1})
    f = varargin{1}; if isa(f, 'function_handle'), f = func2str(f); end, el_check(ischar(f) || isstring(f) && isscalar(f), 'statset', 'the name of a function or options are needed'); d = el_statdefaults(lower(char(f))); o = el_optset('statset', el_statnames(), d); o.Streams = {}; return;
  end
  o = el_optset('statset', el_statnames(), varargin{:}); if isempty(o.Streams), o.Streams = {}; end
end
function v = statget(o, name, d), el_check(nargin > 1, 'statget', 'an options structure and an option name are needed'); if nargin < 3, d = []; end, v = el_optget('statget', el_statnames(), o, name, d); end
% ---- small functions ----
function [m, v] = tstat(n)
  el_check(nargin == 1 && isnumeric(n) && isreal(n), 'tstat', 'the degrees of freedom must be real numbers'); if ~isfloat(n), n = double(n); end
  m = zeros(size(n), class(n)); m(~(n > 1)) = NaN; v = NaN(size(n), class(n)); k = n > 2; v(k) = n(k) ./ (n(k) - 2);
end
function [s, R] = cov2corr(C), [R, s] = corrcov(C); s = s(:).'; end
function b = ridge(y, X, k, scaled)
  if nargin < 4, scaled = 1; end, el_check(nargin > 2 && isvector(y) && ismatrix(X) && size(X, 1) == numel(y) && isnumeric(k) && isvector(k), 'ridge', 'the responses, a matrix with one row for each response and the ridge parameters are needed'); el_check(all(k >= 0), 'ridge', 'the ridge parameters must not be negative');
  bad = isnan(y(:)) | any(isnan(X), 2); y = y(~bad); y = y(:); X = X(~bad, :); m = mean(X, 1); s = std(X, 0, 1); d = size(X, 2); Z = (X - m) ./ s; b = zeros(d, numel(k));
  for j = 1:numel(k), b(:, j) = [Z; sqrt(k(j)) * eye(d)] \ [y; zeros(d, 1)]; end
  if ~scaled, b = b ./ s.'; b = [mean(y) - m * b; b]; end
end
% Intervals for the parameters of a nonlinear fit, from the residuals and the Jacobian or the covariance.
function ci = nlparci(beta, resid, varargin)
  el_check(nargin > 2, 'nlparci', 'the parameters, the residuals and the Jacobian or the covariance are needed'); if isnumeric(varargin{1}), if nargin > 3 && isnumeric(varargin{2}), varargin = {'Jacobian', varargin{1}, 'Alpha', varargin{2}}; else, varargin = [{'Jacobian'} varargin]; end, end
  o = el_optstruct(varargin, 'nlparci', {'Jacobian', 'Covar', 'Alpha'}, struct('Jacobian', [], 'Covar', [], 'Alpha', 0.05)); beta = beta(:); ok = ~isnan(resid(:)); r = resid(ok); r = r(:); p = numel(beta); v = numel(r) - p;
  el_check(v > 0, 'nlparci', 'there must be more residuals than parameters');
  if isempty(o.Covar)
    J = o.Jacobian; el_check(size(J, 2) == p && size(J, 1) == numel(ok), 'nlparci', 'the Jacobian must have one row for each residual and one column for each parameter'); [~, R] = qr(full(J(ok, :)), 0); E = inv(R); se = norm(r) / sqrt(v) * sqrt(sum(E.^2, 2));
  else, el_check(isequal(size(o.Covar), [p p]), 'nlparci', 'the covariance must be a square matrix'); se = sqrt(diag(o.Covar)); end
  d = tinv(1 - o.Alpha / 2, v) * se; ci = [beta - d, beta + d];
end
function d = el_statdefaults(name)
  d = struct('Display', 'off', 'MaxIter', 100);
  switch name
    case {'kmeans', 'kmedoids', 'tsne', 'gmdistribution', 'fitgmdist', 'cvpartition'}
    case {'nbinfit', 'evfit', 'gevfit', 'gpfit', 'gamfit', 'wblfit', 'betafit', 'mlecustom', 'copulafit'}, d.MaxFunEvals = 400; d.MaxIter = 200; d.TolBnd = 1e-6; d.TolFun = 1e-6; d.TolX = 1e-6;
    case 'factoran', d.TolX = 1e-8;
    case {'lassoglm', 'nlinfit', 'fitnlm', 'glmfit', 'fitglm', 'mnrfit', 'robustfit'}, d.TolX = 1e-6;
    otherwise, error('EigenKleid:statset:unknownFunction', 'statset: there are no options for the function ''%s''', name);
  end
end
)EL";

static constexpr const char groupSamples[] = R"EL(
% ---- random parts of data ----
% The groups of the observations in c, from a number of observations or a grouping variable.
function g = el_observations(name, c)
  if isnumeric(c) && isscalar(c), el_check(c >= 1 && c == floor(c), name, 'the number of observations must be a positive integer'); g = ones(c, 1); else, g = grp2idx(c); end
end
% Fold numbers from 1 to k; each group is spread over the folds.
function f = el_folds(g, k)
  f = NaN(size(g)); n = 0; for j = 1:max(g), i = find(g == j); m = numel(i); i = i(randperm(m)); f(i) = mod(n + (0:m-1).', k) + 1; n = n + m; end
end
% True for m observations of each group in proportion to its size, together about p * n of them.
function t = el_heldout(g, m)
  t = false(size(g)); n = sum(~isnan(g)); left = m; for j = 1:max(g), i = find(g == j); k = round(left * numel(i) / n); n = n - numel(i); left = left - k; i = i(randperm(numel(i), k)); t(i) = true; end
end
function varargout = crossvalind(method, n, varargin)
  el_check(nargin > 1 && (ischar(method) || isstring(method)), 'crossvalind', 'a method and the observations are needed'); g = el_observations('crossvalind', n); N = sum(~isnan(g)); a = 1; p = [];
  if ~isempty(varargin) && isnumeric(varargin{1}), p = varargin{1}; a = 2; end, o = el_optstruct(varargin(a:end), 'crossvalind', {'Classes', 'Min'}, struct('Classes', [], 'Min', 1)); if ~isempty(o.Classes), k = ismember(g, find(ismember(unique(n), o.Classes))); g(~k) = NaN; end
  switch lower(char(method))
    case 'kfold', if isempty(p), p = 5; end, el_check(isscalar(p) && p >= 1 && p == floor(p), 'crossvalind', 'the number of folds must be a positive integer'); f = el_folds(g, p); f(isnan(f)) = 0; varargout = {f}; return;
    case 'holdout', if isempty(p), p = 0.5; end, el_check(isscalar(p) && p > 0 && p < 1, 'crossvalind', 'the held out part must be between 0 and 1'); t = el_heldout(g, round(p * N));
    case 'leavemout', if isempty(p), p = 1; end, el_check(isscalar(p) && p >= 1 && p == floor(p) && p < N, 'crossvalind', 'the number of observations to leave out must be a positive integer below their number'); i = find(~isnan(g)); t = false(size(g)); t(i(randperm(N, p))) = true;
    otherwise, el_check(false, 'crossvalind', ['unknown method ''' char(method) '''']);
  end, varargout = {~t & ~isnan(g), t};
end
% Three random parts of the numbers 1 to n, by their ratios.
function [a, b, c] = dividerand(n, ra, rb, rc)
  if nargin < 2, ra = 0.7; end, if nargin < 3, rb = 0.15; end, if nargin < 4, rc = 0.15; end, el_check(nargin > 0 && isscalar(n) && n >= 0 && n == floor(n), 'dividerand', 'the number of samples must be a nonnegative integer'); el_check(min([ra rb rc]) >= 0 && ra + rb + rc > 0, 'dividerand', 'the ratios must not be negative');
  p = randperm(n); s = ra + rb + rc; nb = round(n * rb / s); nc = round(n * rc / s); na = n - nb - nc; a = p(1:na); b = p(na+1:na+nb); c = p(na+nb+1:end);
end
function [stat, sam] = bootstrp(k, f, varargin)
  o = struct('Weights', [], 'Options', []); while numel(varargin) > 1 && (ischar(varargin{end-1}) || isstring(varargin{end-1})) && any(strcmpi(char(varargin{end-1}), fieldnames(o))), o = el_optstruct(varargin(end-1:end), 'bootstrp', fieldnames(o), o); varargin(end-1:end) = []; end
  el_check(nargin > 2 && isscalar(k) && k >= 0 && k == floor(k), 'bootstrp', 'the number of samples, a function and data are needed'); if ischar(f) || isstring(f), f = str2func(char(f)); end
  d = varargin; for j = 1:numel(d), if isrow(d{j}), d{j} = d{j}(:); end, end, n = max([cellfun(@(x) size(x, 1), d) 1]);
  if isempty(o.Weights), sam = randi(n, n, k); else, w = cumsum(o.Weights(:)); sam = reshape(sum(rand(1, n * k) * w(end) > w, 1) + 1, n, k); end, stat = [];
  for i = 1:k
    a = d; for j = 1:numel(d), if size(d{j}, 1) == n && n > 1, a{j} = d{j}(sam(:, i), :); end, end
    if isempty(f), continue; end, v = f(a{:}); if i == 1, stat = zeros(k, numel(v)); end, stat(i, :) = v(:).';
  end
end
% Each column has one value in each of n equal parts of [0, 1].
function X = lhsdesign(n, p, varargin)
  el_check(nargin > 1 && isscalar(n) && isscalar(p) && n >= 1 && p >= 1 && n == floor(n) && p == floor(p), 'lhsdesign', 'the numbers of rows and columns must be positive integers');
  o = el_optstruct(varargin, 'lhsdesign', {'Smooth', 'Criterion', 'Iterations'}, struct('Smooth', 'on', 'Criterion', 'maximin', 'Iterations', 5)); c = lower(char(o.Criterion)); el_check(any(strcmp(c, {'none', 'maximin', 'correlation'})), 'lhsdesign', 'the criterion must be none, maximin or correlation');
  smooth = strcmpi(char(o.Smooth), 'on'); best = -Inf; times = o.Iterations; if strcmp(c, 'none'), times = 1; end
  for i = 1:times
    [~, Y] = sort(rand(n, p)); if smooth, Y = (Y - rand(n, p)) / n; else, Y = (Y - 0.5) / n; end
    if strcmp(c, 'maximin') && n > 1, s = min(pdist(Y)); elseif strcmp(c, 'correlation') && n > 1 && p > 1, R = corrcoef(Y); s = -sum(sum(triu(R, 1).^2)); else, s = 0; end
    if s > best || i == 1, best = s; X = Y; end
  end
end
% ---- values far from the others ----
function [tf, low, high, center] = isoutlier(A, varargin)
  [~, tf, low, high, center] = el_outliers('isoutlier', A, varargin);
end
function [B, tf, low, high, center] = filloutliers(A, fill, varargin)
  el_check(nargin > 1, 'filloutliers', 'the data and a fill method are needed'); [d, tf, low, high, center] = el_outliers('filloutliers', A, varargin); B = A; if isnumeric(fill), el_check(isscalar(fill), 'filloutliers', 'the fill value must be a scalar'); B(tf) = fill; return; end
  fill = lower(char(fill)); q = 1:max(ndims(A), d); q([1 d]) = [d 1]; B = permute(B, q); s = size(B); B = B(:, :); t = permute(tf, q); t = t(:, :); L = el_likecolumns(low, q, s); H = el_likecolumns(high, q, s); C = el_likecolumns(center, q, s); n = s(1); x = (1:n).';
  for j = 1:size(B, 2)
    k = t(:, j); g = find(~k & ~isnan(B(:, j))); if ~any(k), continue; end
    switch fill
      case 'center', B(k, j) = C(k, j); case 'clip', B(k, j) = min(max(B(k, j), L(k, j)), H(k, j));
      case {'previous', 'next', 'nearest', 'linear', 'spline', 'pchip', 'makima'}
        if numel(g) < 2, if isempty(g) || any(strcmp(fill, {'linear', 'spline', 'pchip', 'makima'})), B(k, j) = NaN; else, B(k, j) = B(g, j); end, continue; end
        if any(strcmp(fill, {'linear', 'spline', 'pchip', 'makima'})), B(k, j) = interp1(x(g), B(g, j), x(k), fill, 'extrap'); else, B(k, j) = interp1(x(g), B(g, j), x(k), fill, NaN); end
      otherwise, el_check(false, 'filloutliers', ['unknown fill method ''' fill '''']);
    end
  end, B = ipermute(reshape(B, s), q);
end
function v = el_likecolumns(v, q, s), v = permute(v, q); if size(v, 1) == 1, v = repmat(v(:, :), s(1), 1); else, v = v(:, :); end, end
function [d, tf, low, high, center] = el_outliers(name, A, a)
  el_check(isnumeric(A) && isreal(A), name, 'the data must be real numbers'); m = 'median'; w = []; d = find(size(A) ~= 1, 1); if isempty(d), d = 1; end, o = struct('ThresholdFactor', [], 'SamplePoints', []); k = 1;
  if ~isempty(a) && (ischar(a{1}) || isstring(a{1})) && ~any(strcmpi(char(a{1}), fieldnames(o))), m = lower(char(a{1})); k = 2; if any(strcmp(m, {'movmedian', 'movmean', 'percentiles'})), el_check(numel(a) > 1 && isnumeric(a{2}), name, 'the method needs a window or two percentages'); w = a{2}; k = 3; end, end
  if numel(a) >= k && isnumeric(a{k}), d = a{k}; k = k + 1; end, o = el_optstruct(a(k:end), name, fieldnames(o), o); el_check(isempty(o.SamplePoints), name, 'sample points are not supported'); f = o.ThresholdFactor; if ~isfloat(A), A = double(A); end, c = 1.482602218505602;
  switch m
    case 'median', if isempty(f), f = 3; end, center = median(A, d, 'omitnan'); r = f * c * median(abs(A - center), d, 'omitnan'); low = center - r; high = center + r;
    case 'mean', if isempty(f), f = 3; end, center = mean(A, d, 'omitnan'); r = f * std(A, 0, d, 'omitnan'); low = center - r; high = center + r;
    case 'quartiles', if isempty(f), f = 1.5; end, center = median(A, d, 'omitnan'); [a, b] = el_percentpair(A, [25 75], d); low = a - f * (b - a); high = b + f * (b - a);
    case 'percentiles', el_check(numel(w) == 2 && w(1) >= 0 && w(1) < w(2) && w(2) <= 100, name, 'the percentages must rise from 0 to 100'); center = median(A, d, 'omitnan'); [low, high] = el_percentpair(A, w, d);
    case 'movmedian', if isempty(f), f = 3; end, center = movmedian(A, w, d, 'omitnan'); r = f * c * movmad(A, w, d, 'omitnan'); low = center - r; high = center + r;
    case 'movmean', if isempty(f), f = 3; end, center = movmean(A, w, d, 'omitnan'); r = f * movstd(A, w, 0, d, 'omitnan'); low = center - r; high = center + r;
    otherwise, el_check(false, name, ['the method ''' m ''' is not supported']);
  end, tf = A < low | A > high;
end
% Two percentiles by linear interpolation between the sorted values, the first of which is at 0% and the last at 100%.
function [a, b] = el_percentpair(A, p, d)
  q = 1:max(ndims(A), d); q([1 d]) = [d 1]; B = permute(A, q); s = size(B); B = sort(B(:, :)); r = NaN(2, size(B, 2)); for j = 1:size(B, 2), x = B(~isnan(B(:, j)), j); n = numel(x); if n == 0, continue; end, k = 1 + (n - 1) * p(:) / 100; i = min(floor(k), max(n - 1, 1)); r(:, j) = x(i) + (k - i) .* (x(min(i + 1, n)) - x(i)); end
  s(1) = 1; a = ipermute(reshape(r(1, :), s), q); b = ipermute(reshape(r(2, :), s), q);
end
function tf = el_stratified(a), o = el_optstruct(a, 'cvpartition', {'Stratify'}, struct('Stratify', true)); tf = logical(o.Stratify); end
function t = el_partof(f, k, n, in)
  if ischar(k) || isstring(k), el_check(strcmpi(char(k), 'all'), 'cvpartition', 'the number of the set must be an integer or ''all'''); k = 1:n; end
  el_check(isnumeric(k) && all(k(:) >= 1 & k(:) <= n & k(:) == floor(k(:))), 'cvpartition', 'there is no test set with this number'); k = k(:).'; if in, t = f == k; else, t = f ~= k & ~isnan(f); end
end
)EL";

static constexpr const char groupClasses[] = R"EL(
% ---- decisions between classes ----
% Discriminant analysis from the means and the covariances of the groups.
function [c, err, post, logp, coeff] = classify(sample, training, group, type, prior)
  el_check(nargin > 2 && ismatrix(sample) && ismatrix(training) && size(sample, 2) == size(training, 2), 'classify', 'the sample and the training data must have the same columns'); if nargin < 4 || isempty(type), type = 'linear'; end, if nargin < 5, prior = []; end
  [g, names, levels] = grp2idx(group); el_check(numel(g) == size(training, 1), 'classify', 'there must be one group for each row of the training data'); ok = ~isnan(g) & ~any(isnan(training), 2); T = double(training(ok, :)); g = g(ok); m = size(levels, 1); [n, d] = size(T); type = lower(char(type)); count = accumarray(g, 1, [m 1]);
  if isempty(prior), p = ones(m, 1) / m; elseif ischar(prior) || isstring(prior), el_check(any(strcmpi(char(prior), {'equal', 'empirical'})), 'classify', 'the prior must be equal, empirical or numbers'); if strcmpi(char(prior), 'equal'), p = ones(m, 1) / m; else, p = count / n; end
  elseif isstruct(prior), [~, at] = ismember(names, el_groupnames(prior.group)); p = reshape(prior.prob(at), [], 1); p = p / sum(p); else, el_check(numel(prior) == m && all(prior >= 0), 'classify', 'there must be one nonnegative prior for each group'); p = prior(:) / sum(prior); end
  mu = zeros(m, d); S = zeros(d, d, m); W = zeros(d); for k = 1:m, x = T(g == k, :); mu(k, :) = mean(x, 1); e = x - mu(k, :); W = W + e.' * e; S(:, :, k) = e.' * e / max(size(x, 1) - 1, 1); end, W = W / (n - m);
  el_check(any(strcmp(type, {'linear', 'diaglinear', 'quadratic', 'diagquadratic', 'mahalanobis'})), 'classify', ['unknown type ''' type '''']); pooled = any(strcmp(type, {'linear', 'diaglinear'})); if pooled, S = repmat(W, 1, 1, m); end, if strncmp(type, 'diag', 4), for k = 1:m, S(:, :, k) = diag(diag(S(:, :, k))); end, end
  [post, logp] = el_discriminate(double(sample), mu, S, p, type); [~, k] = max(post, [], 2); bad = any(isnan(sample), 2); k(bad) = 1; c = levels(k, :); if isfloat(c), c(bad, :) = NaN; end
  if nargout > 1, [~, k] = max(el_discriminate(T, mu, S, p, type), [], 2); err = sum(p .* accumarray(g, k ~= g, [m 1]) ./ count); end
  if nargout > 4
    el_check(~strcmp(type, 'mahalanobis'), 'classify', 'the type mahalanobis has no coefficients'); coeff = repmat(struct('type', '', 'name1', [], 'name2', [], 'const', [], 'linear', []), m, m); if ~pooled, [coeff.quadratic] = deal([]); end
    for i = 1:m
      for j = 1:m
        if i == j, continue; end, A = inv(S(:, :, i)); B = inv(S(:, :, j)); a = mu(i, :).'; b = mu(j, :).'; q = coeff(i, j); q.type = type; q.name1 = el_level(levels, i); q.name2 = el_level(levels, j); q.linear = A * a - B * b; q.const = log(p(i) / p(j)) - (a.' * A * a - b.' * B * b) / 2;
        if ~pooled, q.const = q.const - (el_logdet(S(:, :, i)) - el_logdet(S(:, :, j))) / 2; q.quadratic = -(A - B) / 2; end, coeff(i, j) = q;
      end
    end
  end
end
function v = el_level(levels, i), if iscell(levels), v = levels{i}; else, v = levels(i, :); end, end
function v = el_logdet(S), [R, bad] = chol(S); el_check(bad == 0, 'classify', 'the covariance of each group must be positive definite'); v = 2 * sum(log(diag(R))); end
function [post, logp] = el_discriminate(X, mu, S, p, type)
  m = size(mu, 1); n = size(X, 1); d = size(X, 2); D = zeros(n, m); for k = 1:m, [R, bad] = chol(S(:, :, k)); el_check(bad == 0, 'classify', 'the covariance of each group must be positive definite'); q = sum(((X - mu(k, :)) / R).^2, 2); D(:, k) = -q / 2; if ~strcmp(type, 'mahalanobis'), D(:, k) = D(:, k) - sum(log(diag(R))) - d / 2 * log(2 * pi) + log(p(k)); end, end
  t = max(D, [], 2); s = sum(exp(D - t), 2); post = exp(D - t) ./ s; logp = t + log(s);
end
function n = el_groupnames(g), [~, n] = grp2idx(g); end
% The curve of two criteria over all thresholds of the scores; X and Y are the false and the true positive rates.
function [X, Y, T, AUC, opt, suby, names] = perfcurve(labels, scores, pos, varargin)
  el_check(nargin > 2 && numel(labels) == numel(scores), 'perfcurve', 'labels, one score for each label and the positive class are needed'); o = el_optstruct(varargin, 'perfcurve', {'NegClass', 'XCrit', 'YCrit', 'TVals'}, struct('NegClass', 'all', 'XCrit', 'fpr', 'YCrit', 'tpr', 'TVals', 'all'));
  [g, labelled] = grp2idx(labels); [~, one] = grp2idx(pos); el_check(isscalar(one) && ismember(one, labelled), 'perfcurve', 'the positive class must be one of the labels'); neg = labelled(~strcmp(labelled, one)); if ~(ischar(o.NegClass) && strcmpi(o.NegClass, 'all')), [~, neg] = grp2idx(o.NegClass); el_check(el_allin(neg, labelled), 'perfcurve', 'each negative class must be one of the labels'); end
  s = double(scores(:)); P = false(size(g)); P(~isnan(g)) = strcmp(labelled(g(~isnan(g))), one); names = neg(:).'; [X, Y, T, tp, fp] = el_ratecurve(s, P, ismember(g, find(ismember(labelled, neg))), o.XCrit, o.YCrit); np = tp(end); nn = fp(end); suby = zeros(numel(X), 0);
  for k = 1:numel(neg), suby(:, k) = el_criterion(o.YCrit, tp, el_counts(s, ismember(g, find(strcmp(labelled, neg{k}))), T)); end
  AUC = sum(abs(diff(X)) .* (Y(1:end-1) + Y(2:end)) / 2, 'omitnan'); opt = []; fpr = fp / nn; tpr = tp / np; [~, k] = max(tpr - nn / np * fpr); if strcmpi(char(o.XCrit), 'fpr') && any(strcmpi(char(o.YCrit), {'tpr', 'sens', 'reca'})), opt = [fpr(k) tpr(k)]; end
  if isnumeric(o.TVals)
    t = o.TVals(:); k = zeros(size(t)); for i = 1:numel(t), j = find(T >= t(i), 1, 'last'); if isempty(j), j = 1; end, k(i) = j; end, X = X(k); Y = Y(k); T = T(k); suby = suby(k, :);
  end
end
function tf = el_allin(a, b), tf = all(ismember(a, b)); end
function c = el_counts(s, in, T), c = arrayfun(@(t) sum(in & s >= t), T); c(1) = 0; end
function [X, Y, T, tp, fp] = el_ratecurve(s, P, N, xc, yc)
  ok = (P | N) & ~isnan(s); el_check(any(P & ok) && any(N & ok), 'perfcurve', 'there must be positive and negative labels'); T = sort(unique(s(ok)), 'descend'); T = [T(1); T]; tp = el_counts(s, P & ok, T); fp = el_counts(s, N & ok, T); X = el_criterion(xc, tp, fp); Y = el_criterion(yc, tp, fp);
end
function v = el_criterion(name, tp, fp)
  if isa(name, 'function_handle'), v = zeros(size(tp)); for k = 1:numel(tp), v(k) = name([tp(k) tp(end) - tp(k); fp(k) fp(end) - fp(k)]); end, return; end, np = tp(end); nn = fp(end); fn = np - tp; tn = nn - fp; n = np + nn;
  switch lower(char(name))
    case 'tp', v = tp; case 'fn', v = fn; case 'fp', v = fp; case 'tn', v = tn; case 'tp+fp', v = tp + fp; case 'rpp', v = (tp + fp) / n; case 'rnp', v = (tn + fn) / n; case 'accu', v = (tp + tn) / n;
    case {'tpr', 'sens', 'reca'}, v = tp / np; case {'fnr', 'miss'}, v = fn / np; case {'fpr', 'fall'}, v = fp / nn; case {'tnr', 'spec'}, v = tn / nn; case {'ppv', 'prec'}, v = tp ./ (tp + fp); case 'npv', v = tn ./ (tn + fn);
    otherwise, el_check(false, 'perfcurve', ['unknown criterion ''' char(name) '''']);
  end
end
% ---- distributions by their names ----
% The start of the names of the functions, and the number of parameters; '' for a distribution without such functions.
function [f, n] = el_distname(caller, name)
  el_check(ischar(name) || isstring(name) && isscalar(name), caller, 'the first argument must be the name of a distribution'); s = regexprep(lower(char(name)), '[^a-z0-9]', '');
  t = {'normal', 'norm', 2; 'studentst', 't', 1; 'chisquare', 'chi2', 1; 'chisquared', 'chi2', 1; 'gamma', 'gam', 2; 'beta', 'beta', 2; 'f', 'f', 2; 'exponential', 'exp', 1; 'uniform', 'unif', 2; 'lognormal', 'logn', 2; 'weibull', 'wbl', 2; 'rayleigh', 'rayl', 1; 'binomial', 'bino', 2; 'poisson', 'poiss', 1; 'geometric', 'geo', 1; 'negativebinomial', 'nbin', 2; 'hypergeometric', 'hyge', 3};
  k = find(strcmp(s, t(:, 1)) | strcmp(s, t(:, 2)), 1); if isempty(k), f = ''; n = 0; else, f = t{k, 2}; n = t{k, 3}; end
end
function y = pdf(name, x, varargin), f = el_distname('pdf', name); if isempty(f), y = el_familyby('pdf', name, x, varargin); else, y = feval([f 'pdf'], x, varargin{:}); end, end
function y = cdf(name, x, varargin), f = el_distname('cdf', name); if isempty(f), y = el_familyby('cdf', name, x, varargin); else, y = feval([f 'cdf'], x, varargin{:}); end, end
function y = icdf(name, p, varargin), f = el_distname('icdf', name); if isempty(f), y = el_familyby('icdf', name, p, varargin); else, y = feval([f 'inv'], p, varargin{:}); end, end
function y = random(name, varargin)
  [f, n] = el_distname('random', name); if isempty(f), n = el_familysize('random', name, varargin); y = el_familyby('icdf', name, rand(varargin{n+1:end}), varargin(1:n)); return; end
  el_check(numel(varargin) >= n, 'random', 'there are not enough parameters'); y = feval([f 'rnd'], varargin{:});
end
% The other families of mle. The parameters are in the order of its estimates. A half-normal distribution can have its start
% before the scale, and a generalized Pareto distribution after its shape and scale.
function [n, k] = el_familysize(caller, name, a)
  k = regexprep(lower(char(name)), '[^a-z0-9]', ''); if any(strcmp(k, {'bernoulli', 'discreteuniform', 'unid'})), n = 1; k = strrep(k, 'discreteuniform', 'unid'); return; end
  try, d = el_mlefamily(name, []); catch, el_check(false, caller, ['unknown distribution ''' char(name) '''']); end, n = numel(d.kinds); k = d.name;
end
function y = el_familyby(what, name, x, a)
  [n, k] = el_familysize(what, name, a); up = strcmp(what, 'cdf') && ~isempty(a) && (ischar(a{end}) || isstring(a{end})); if up, el_check(strcmpi(a{end}, 'upper'), what, 'the only option is upper'); a(end) = []; end
  shift = 0; if numel(a) == n + 1 && strcmp(k, 'hn'), shift = a{1}; a(1) = []; elseif numel(a) == n + 1 && strcmp(k, 'gp'), shift = a{3}; a(3) = []; end, el_check(numel(a) == n, what, 'the number of parameters does not belong to the distribution');
  if strcmp(k, 'bernoulli'), a = [{1} a]; if up, a{end+1} = 'upper'; end, y = feval(['bino' strrep(what, 'icdf', 'inv')], x, a{:}); return; end
  one = isa(x, 'single') || any(cellfun(@(q) isa(q, 'single'), a)); s = zeros(size(x)) + shift; for j = 1:n, s = s + zeros(size(a{j})); end, x = double(x) + zeros(size(s)); shift = double(shift) + zeros(size(s)); y = NaN(size(s));
  if n && all(cellfun(@isscalar, a)), y(:) = el_familyat(what, k, x(:), [a{:}], up, shift(:)); else, q = cellfun(@(v) double(v) + zeros(size(s)), a, 'UniformOutput', false); for i = 1:numel(s), y(i) = el_familyat(what, k, x(i), cellfun(@(v) v(i), q), up, shift(i)); end, end
  if one, y = single(y); end
end
function y = el_familyat(what, k, x, p, up, shift)
  y = NaN(size(x)); p = double(p); bad = isnan(x); if any(isnan(p)), return; end, inverse = strcmp(what, 'icdf'); if inverse, bad = bad | x < 0 | x > 1; else, x = x - shift; end
  if strcmp(k, 'unid')
    if p < 1 || p ~= fix(p), return; end, switch what, case 'pdf', y = (x >= 1 & x <= p & x == fix(x)) / p; case 'cdf', y = min(max(floor(x), 0), p) / p; if up, y = 1 - y; end, otherwise, y = max(ceil(x * p * (1 - 4 * eps)), 1); end, y(bad) = NaN; return;
  end
  d = el_mlefamily(k, []); r = d.kinds; if any(p(r == 'p') <= 0) || any(p(r == 'n') < 0), return; end
  if inverse, x(bad) = 0.5; y = el_familyinverse(k, x, p, d) + shift; y(bad) = NaN; return; end
  if strcmp(d.values, 'positive'), in = x > 0; elseif strcmp(d.values, 'nonnegative'), in = x >= 0; else, in = true(size(x)); end
  if strcmp(what, 'pdf'), y = zeros(size(x)); y(in) = exp(d.f(x(in), p)); y(isinf(x)) = 0;
  elseif strcmp(k, 'gev'), z = (x - p(3)) / p(2); if abs(p(1)) < 1e-9, t = exp(-z); else, t = max(1 + p(1) * z, 0).^(-1 / p(1)); end, if up, y = -expm1(-t); else, y = exp(-t); end
  else, y = double(up) * ones(size(x)); in = in & isfinite(x); if up, y(in) = d.S(x(in), p); else, y(in) = d.F(x(in), p); end, y(x == Inf) = ~up; end
  y(bad) = NaN;
end
function x = el_familyinverse(k, p, a, d)
  switch k
    case 'logistic', x = a(1) + a(2) * (log(p) - log1p(-p)); case 'loglogistic', x = exp(a(1) + a(2) * (log(p) - log1p(-p)));
    case 'ev', x = a(1) + a(2) * log(-log1p(-p)); case 'hn', x = a * sqrt(2) * erfinv(p);
    case 'gev', z = -log(p); if abs(a(1)) < 1e-9, x = a(3) - a(2) * log(z); else, x = a(3) + a(2) * expm1(-a(1) * log(z)) / a(1); end
    case 'gp', z = -log1p(-p); if abs(a(1)) < 1e-9, x = a(2) * z; else, x = a(2) * expm1(a(1) * z) / a(1); end
    case 'burr', x = a(1) * expm1(-log1p(-p) / a(3)).^(1 / a(2)); case 'tls', x = a(1) + a(2) * tinv(p, a(3));
    case 'bs', z = a(2) * norminv(p) / 2; w = sqrt(z.^2 + 1); s = z < 0; u = z + w; u(s) = 1 ./ (w(s) - z(s)); x = a(1) * u.^2; x(p == 1) = Inf;
    case 'nakagami', x = sqrt(gammaincinv(p, a(1)) * a(2) / a(1));
    otherwise  % positive values without a formula: halves the interval of the logarithm
      lo = -745 * ones(size(p)); hi = 709 * ones(size(p)); up = p > 0.5; for j = 1:70, m = (lo + hi) / 2; v = exp(m); g = d.F(v, a) < p; g(up) = d.S(v(up), a) > 1 - p(up); lo(g) = m(g); hi(~g) = m(~g); end, x = exp((lo + hi) / 2); x(p == 0) = 0; x(p == 1) = Inf;
  end
end
)EL";

static constexpr const char groupPartition[] = R"EL(
% A partition of observations into training and test sets.
classdef cvpartition
  properties (SetAccess = private), NumObservations, NumTestSets, TrainSize, TestSize, Type, end
  properties (Access = private), Folds, end
  methods
    function c = cvpartition(n, method, p, varargin)
      el_check(nargin > 1 && (ischar(method) || isstring(method)), 'cvpartition', 'the observations and a method are needed'); if nargin < 3, p = []; end
      m = lower(char(method)); spread = isempty(varargin) || el_stratified(varargin); g = el_observations('cvpartition', n); if ~spread, g(~isnan(g)) = 1; end, ok = ~isnan(g); N = sum(ok); c.NumObservations = N; F = NaN(size(g));
      switch m
        case 'kfold', if isempty(p), p = 10; end, el_check(isscalar(p) && p > 1 && p == floor(p) && p <= N, 'cvpartition', 'the number of folds must be an integer from 2 to the number of observations'); F = el_folds(g, p);
        case 'holdout', if isempty(p), p = 0.1; end, el_check(isscalar(p) && p > 0 && (p < 1 || p == floor(p) && p < N), 'cvpartition', 'the test set must be a part between 0 and 1 or a number of observations'); if p < 1, p = round(p * N); end, F(ok) = 0; F(el_heldout(g, p)) = 1; p = 1;
        case 'leaveout', F(ok) = 1:N; p = N; case 'resubstitution', F(ok) = 1; p = 1;
        otherwise, el_check(false, 'cvpartition', ['unknown method ''' m '''']);
      end
      c.Folds = F; c.Type = m; c.NumTestSets = p; c.TestSize = accumarray(F(F > 0), 1, [p 1]).'; c.TrainSize = N - c.TestSize; if strcmp(m, 'resubstitution'), c.TrainSize = N; end
    end
    function t = test(c, k), if nargin < 2, k = 1; end, t = el_partof(c.Folds, k, c.NumTestSets, true); end
    function t = training(c, k), if nargin < 2, k = 1; end, t = el_partof(c.Folds, k, c.NumTestSets, false); if strcmp(c.Type, 'resubstitution'), t = ~isnan(c.Folds); end, end
    function c = repartition(c), i = find(~isnan(c.Folds)); c.Folds(i) = c.Folds(i(randperm(numel(i)))); end
  end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif
