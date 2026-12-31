// Eigenkleid: distances, clusters, histogram counts, principal components, regression and sampling, written in the
// interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryDataAnalysis_H
#define Eigenkleid_LibraryDataAnalysis_H

namespace Eigenkleid {
namespace internal {

static constexpr const char analysisDistances[] = R"EL(
% ---- distances between the rows of matrices ----
function m = el_metric(name, m)
  if isa(m, 'function_handle'), return; end, el_check(ischar(m) || isstring(m) && isscalar(m), name, 'the distance must be a name or a function handle'); names = {'euclidean', 'squaredeuclidean', 'sqeuclidean', 'seuclidean', 'mahalanobis', 'cityblock', 'minkowski', 'chebychev', 'cosine', 'correlation', 'spearman', 'hamming', 'jaccard'};
  k = find(strcmpi(char(m), names), 1); el_check(~isempty(k), name, ['unknown distance ''' char(m) '''']); m = names{k}; if k == 3, m = names{2}; end
end
% The rows and the parameter in the form that el_distances needs. X are all rows, from which the default scales come.
function [m, p, varargout] = el_metricdata(name, m, p, X, varargin)
  el_check((isnumeric(X) || islogical(X)) && ismatrix(X) && isreal(X), name, 'the data must be a real matrix'); m = el_metric(name, m); varargout = varargin; d = size(X, 2);
  for j = 1:numel(varargin)
    Y = varargin{j}; el_check((isnumeric(Y) || islogical(Y)) && ismatrix(Y) && isreal(Y) && size(Y, 2) == d, name, 'the matrices must have the same number of columns'); if ~isfloat(Y), Y = double(Y); end, Y = full(Y);
    if ischar(m)
      if strcmp(m, 'spearman'), Y = el_tiedranks(Y.').'; end, if any(strcmp(m, {'correlation', 'spearman'})), Y = Y - mean(Y, 2); end
      if any(strcmp(m, {'cosine', 'correlation', 'spearman'})), Y = Y ./ sqrt(sum(Y.^2, 2)); end
    end, varargout{j} = Y;
  end
  if ~ischar(m), return; end
  switch m
    case 'seuclidean', if isempty(p), p = std(double(X), 0, 1); end, el_check(isnumeric(p) && numel(p) == d && all(p(:) >= 0), name, 'there must be one nonnegative scale for each column'); p = p(:).';
    case 'mahalanobis', if isempty(p), p = cov(double(X)); end, el_check(isequal(size(p), [d d]), name, 'the covariance must be a square matrix with one row for each column of the data'); [p, bad] = chol(p); el_check(bad == 0, name, 'the covariance must be positive definite');
    case 'minkowski', if isempty(p), p = 2; end, el_check(isnumeric(p) && isscalar(p) && p > 0, name, 'the exponent must be positive');
  end
end
% The distances of the rows of X from the row y.
function d = el_distances(X, y, m, p)
  if ~ischar(m), d = reshape(m(y, X), [], 1); el_check(numel(d) == size(X, 1), 'pdist', 'the distance function must return one value for each row of its second argument'); return; end
  switch m
    case 'euclidean', d = sqrt(sum((X - y).^2, 2)); case 'squaredeuclidean', d = sum((X - y).^2, 2); case 'seuclidean', d = sqrt(sum(((X - y) ./ p).^2, 2)); case 'mahalanobis', d = sqrt(sum(((X - y) / p).^2, 2));
    case 'cityblock', d = sum(abs(X - y), 2); case 'minkowski', d = sum(abs(X - y).^p, 2).^(1 / p); case 'chebychev', d = max(abs(X - y), [], 2); d(any(isnan(X - y), 2)) = NaN;
    case {'cosine', 'correlation', 'spearman'}, d = max(1 - X * y.', 0); d(any(isnan(X), 2) | any(isnan(y))) = NaN;
    case 'hamming', d = sum(X ~= y, 2) / numel(y); d(any(isnan(X), 2) | any(isnan(y))) = NaN;
    case 'jaccard', k = X ~= 0 | y ~= 0; d = sum(X ~= y & k, 2) ./ sum(k, 2); d(any(isnan(X), 2) | any(isnan(y))) = NaN;
  end
end
function d = pdist(X, m, p)
  if nargin < 2 || isempty(m), m = 'euclidean'; end, if nargin < 3, p = []; end, [m, p, X] = el_metricdata('pdist', m, p, X, X); n = size(X, 1); d = zeros(1, n * (n - 1) / 2, class(X)); k = 0;
  for i = 1:n-1, d(k+1:k+n-i) = el_distances(X(i+1:n, :), X(i, :), m, p); k = k + n - i; end
end
function [D, I] = pdist2(X, Y, m, varargin)
  if nargin < 3 || isempty(m), m = 'euclidean'; end, p = []; if ~isempty(varargin) && ~ischar(varargin{1}) && ~isstring(varargin{1}), p = varargin{1}; varargin(1) = []; end
  el_check(isempty(varargin) || numel(varargin) == 2 && any(strcmpi(char(varargin{1}), {'Smallest', 'Largest'})), 'pdist2', 'the options are ''Smallest'' and ''Largest'' with a number'); [m, p, X, Y] = el_metricdata('pdist2', m, p, X, X, Y); n = size(Y, 1); r = size(X, 1); el_check(nargout < 2 || ~isempty(varargin), 'pdist2', 'the indices are only available with ''Smallest'' or ''Largest''');
  if isempty(varargin), D = zeros(r, n, class(X)); for j = 1:n, D(:, j) = el_distances(X, Y(j, :), m, p); end, return; end
  k = varargin{2}; el_check(isnumeric(k) && isscalar(k) && k >= 1 && k == floor(k), 'pdist2', 'the number of distances must be a positive integer'); k = min(k, r); order = 'ascend'; if strcmpi(char(varargin{1}), 'Largest'), order = 'descend'; end, [D, I] = el_nearest(X, Y, m, p, k, order);
end
% The k nearest or farthest rows of X for each row of Y, in columns.
function [D, I] = el_nearest(X, Y, m, p, k, order)
  n = size(Y, 1); D = zeros(k, n, class(X)); I = zeros(k, n); up = strcmp(order, 'ascend');
  for j = 1:n, d = el_distances(X, Y(j, :), m, p); if k == 1, if up, [D(j), I(j)] = min(d); else, [D(j), I(j)] = max(d); end, else, if up, [d, i] = sort(d); else, [d, i] = sort(-d); d = -d; end, D(:, j) = d(1:k); I(:, j) = i(1:k); end, end
end
function [I, D] = knnsearch(X, Y, varargin)
  k = 1; m = 'euclidean'; p = []; ties = false; el_check(nargin > 1 && mod(numel(varargin), 2) == 0, 'knnsearch', 'two matrices and options with values are needed');
  for j = 1:2:numel(varargin)
    v = varargin{j+1};
    switch lower(char(varargin{j})), case 'k', k = v; case 'distance', m = v; case {'p', 'cov', 'scale'}, p = v; case 'nsmethod', case 'includeties', ties = logical(v); case {'sortindices', 'bucketsize'}, otherwise, el_check(false, 'knnsearch', ['unknown option ''' char(varargin{j}) '''']); end
  end
  el_check(isnumeric(k) && isscalar(k) && k >= 1 && k == floor(k) && k <= size(X, 1), 'knnsearch', 'the number of neighbors must be a positive integer up to the number of rows'); [m, p, X, Y] = el_metricdata('knnsearch', m, p, X, X, Y); [D, I] = el_nearest(X, Y, m, p, k, 'ascend'); D = D.'; I = I.';
  if ties, n = size(Y, 1); r = D(:, end); D = cell(n, 1); I = D; for j = 1:n, [d, i] = sort(el_distances(X, Y(j, :), m, p)); q = d <= r(j); D{j} = d(q).'; I{j} = i(q).'; end, end
end
function r = squareform(d, form)
  el_check((isnumeric(d) || islogical(d)) && ismatrix(d), 'squareform', 'the argument must be a numeric vector or matrix'); if nargin > 1, form = char(form); el_check(any(strcmpi(form, {'tomatrix', 'tovector'})), 'squareform', 'the direction must be ''tomatrix'' or ''tovector'''); else, form = 'tovector'; if isvector(d) || isequal(size(d), [1 0]) || isequal(size(d), [0 1]), form = 'tomatrix'; end, end
  if strcmpi(form, 'tomatrix')
    m = numel(d); n = (1 + sqrt(1 + 8 * m)) / 2; el_check((isvector(d) || m == 0) && n == floor(n), 'squareform', 'the vector must have n * (n - 1) / 2 elements'); r = zeros(n); if islogical(d), r = false(n); elseif ~isa(d, 'double'), r = cast(r, class(d)); end, k = tril(true(n), -1); r(k) = d; r = r.'; r(k) = d;
  else
    n = size(d, 1); k = tril(true(n), -1); el_check(n == size(d, 2) && ~any(diag(d)), 'squareform', 'the matrix must be square with zeros on the diagonal'); a = d(k); b = d.'; b = b(k); el_check(all(a == b | a ~= a & b ~= b), 'squareform', 'the matrix must be symmetric'); r = reshape(a, 1, []);
  end
end
% Coordinates from distances. Ref: Torgerson, Psychometrika 17 (1952) 401. https://doi.org/10.1007/BF02288916
function [Y, e] = cmdscale(D, p)
  if isvector(D) && ~isscalar(D), D = squareform(D); end, n = size(D, 1); el_check(isnumeric(D) && ismatrix(D) && isreal(D) && n == size(D, 2) && all(abs(D - D.') <= 1e-10 * max(abs(D(:))), 'all'), 'cmdscale', 'the distances must be a symmetric matrix or a vector of pdist'); D = double(D);
  B = -D.^2 / 2; B = B - mean(B, 1); B = B - mean(B, 2); [V, e] = eig((B + B.') / 2, 'vector'); [e, i] = sort(e, 'descend'); V = V(:, i); k = sum(e > max(abs(e)) * eps^(3/4)); if nargin > 1, k = min(k, p); end, Y = el_signs(V(:, 1:k)) .* sqrt(e(1:k)).';
end
% The element with the largest magnitude of each column becomes positive.
function [V, s] = el_signs(V), [~, i] = max(abs(V), [], 1); s = sign(V(i + (0:size(V, 2)-1) * size(V, 1))); s(s == 0) = 1; V = V .* s; end
)EL";

static constexpr const char analysisClusters[] = R"EL(
% ---- hierarchical clusters ----
% The distance from a new cluster comes from those of its two parts. Ref: Lance & Williams, Comput. J. 9 (1967) 373.
% https://doi.org/10.1093/comjnl/9.4.373 Ward's method: J. Am. Stat. Assoc. 58 (1963) 236. https://doi.org/10.1080/01621459.1963.10500845
function Z = linkage(y, method, varargin)
  if nargin < 2 || isempty(method), method = 'single'; end, el_check(isnumeric(y) && ismatrix(y) && isreal(y) && ~isempty(y), 'linkage', 'distances or a data matrix are needed'); if ~isvector(y), if ~isempty(varargin) && iscell(varargin{1}), varargin = varargin{1}; end, y = pdist(y, varargin{:}); end
  names = {'single', 'complete', 'average', 'weighted', 'centroid', 'median', 'ward'}; method = lower(char(method)); el_check(any(strcmp(method, names)), 'linkage', ['unknown method ''' method '''']); squares = any(strcmp(method, names(5:7)));
  D = squareform(double(y), 'tomatrix'); n = size(D, 1); el_check(~any(isnan(y)), 'linkage', 'the distances must not have missing values'); if squares, D = D.^2; end, D(1:n+1:end) = inf; Z = zeros(n - 1, 3); id = 1:n; c = ones(n, 1); [low, near] = min(D, [], 1);
  for s = 1:n-1
    [h, j] = min(low); i = near(j); if i > j, [i, j] = deal(j, i); end, a = c(i); b = c(j); u = D(:, i); v = D(:, j); Z(s, :) = [sort(id([i j])), h];
    switch method
      case 'single', w = min(u, v); case 'complete', w = max(u, v); case 'average', w = (a * u + b * v) / (a + b); case 'weighted', w = (u + v) / 2;
      case 'centroid', w = (a * u + b * v) / (a + b) - a * b * h / (a + b)^2; case 'median', w = (u + v) / 2 - h / 4; case 'ward', w = ((a + c) .* u + (b + c) .* v - c * h) ./ (a + b + c);
    end
    w([i j]) = inf; w(~isfinite(id)) = inf; D(:, i) = w; D(i, :) = w; D(:, j) = inf; D(j, :) = inf; id(i) = n + s; id(j) = inf; c(i) = a + b; low(j) = inf;
    k = find((near == i | near == j) & isfinite(id)); k = [k(k ~= i), i]; [low(k), near(k)] = min(D(:, k), [], 1); k = find(w.' < low); low(k) = w(k); near(k) = i;
  end
  if squares, Z(:, 3) = sqrt(max(Z(:, 3), 0)); end
end
function n = el_tree(name, Z), n = size(Z, 1) + 1; k = (1:n-1).'; el_check(isnumeric(Z) && ismatrix(Z) && any(size(Z, 2) == [3 4]) && all(all(Z(:, 1:2) >= 1 & Z(:, 1:2) < n + k & Z(:, 1:2) == floor(Z(:, 1:2)))), name, 'a tree of linkage is needed'); end
% The mean and the standard deviation of the heights of a link and of the links below it down to a depth, their number,
% and the distance of the height from the mean in standard deviations.
function Y = inconsistent(Z, depth)
  n = el_tree('inconsistent', Z); if nargin < 2, depth = 2; end, Y = zeros(n - 1, 4);
  for s = 1:n-1, h = []; k = s; for d = 1:depth, h = [h; Z(k, 3)]; k = Z(k, 1:2); k = k(k > n) - n; if isempty(k), break; end, end, m = mean(h); t = std(h); q = 0; if t > 0, q = (Z(s, 3) - m) / t; end, Y(s, :) = [m, t, numel(h), q]; end
end
% The clusters have numbers in the order of their first members.
function T = cluster(Z, varargin)
  n = el_tree('cluster', Z); count = []; cut = []; by = 'inconsistent'; depth = 2; el_check(mod(numel(varargin), 2) == 0 && ~isempty(varargin), 'cluster', 'the options are needed with values');
  for j = 1:2:numel(varargin), v = varargin{j+1}; switch lower(char(varargin{j})), case 'maxclust', count = v; case 'cutoff', cut = v; case 'criterion', by = lower(char(v)); case 'depth', depth = v; otherwise, el_check(false, 'cluster', ['unknown option ''' char(varargin{j}) '''']); end, end
  el_check(isempty(count) ~= isempty(cut), 'cluster', 'either ''maxclust'' or ''cutoff'' is needed'); el_check(any(strcmp(by, {'inconsistent', 'distance'})), 'cluster', 'the criterion must be ''inconsistent'' or ''distance''');
  if ~isempty(count), count = double(count(:).'); el_check(all(count >= 1 & count == floor(count)), 'cluster', 'the number of clusters must be a positive integer'); T = zeros(n, numel(count)); for j = 1:numel(count), T(:, j) = el_cut(Z, n, (1:n-1).' <= n - count(j)); end, return; end
  v = Z(:, 3); if strcmp(by, 'inconsistent'), v = inconsistent(Z, depth); v = v(:, 4); end, for s = 1:n-1, k = Z(s, 1:2); k = k(k > n) - n; v(s) = max([v(s); v(k)]); end
  T = zeros(n, numel(cut)); for j = 1:numel(cut), T(:, j) = el_cut(Z, n, v <= cut(j)); end
end
function t = el_cut(Z, n, join)
  p = 1:2*n-1; for s = 1:n-1, if join(s), p(Z(s, 1:2)) = n + s; end, end, for k = 2*n-1:-1:1, p(k) = p(p(k)); end, [~, i, j] = unique(p(1:n), 'stable'); t = reshape(j, [], 1);
end
% The heights at which two points come into one cluster, and their correlation with the distances.
function [c, d] = cophenet(Z, y)
  n = el_tree('cophenet', Z); D = zeros(n); m = num2cell(1:n); for s = 1:n-1, a = m{Z(s, 1)}; b = m{Z(s, 2)}; D(a, b) = Z(s, 3); D(b, a) = Z(s, 3); m{n+s} = [a b]; end
  d = D(tril(true(n), -1)).'; if nargin < 2, c = d; return; end, el_check(numel(y) == numel(d), 'cophenet', 'the distances do not belong to the tree'); c = corrcoef(double(y(:)), d(:)); c = c(1, 2);
end
% ---- k means ----
% Ref: Lloyd, IEEE Trans. Inf. Theory 28 (1982) 129. https://doi.org/10.1109/TIT.1982.1056489
% The start is random with a probability from the squared distance to the chosen centers. Ref: Arthur & Vassilvitskii, Proc. ACM-SIAM SODA (2007) 1027.
function [idx, C, sumd, D] = kmeans(X, k, varargin)
  el_check(nargin > 1 && isnumeric(X) && ismatrix(X) && isreal(X), 'kmeans', 'a real data matrix and a number of clusters are needed'); el_check(mod(numel(varargin), 2) == 0, 'kmeans', 'the options are needed with values'); metric = 'sqeuclidean'; start = 'plus'; rep = []; most = 100; empty = 'singleton';
  for j = 1:2:numel(varargin)
    v = varargin{j+1};
    switch lower(char(varargin{j})), case 'distance', metric = lower(char(v)); case 'start', start = v; if ~isnumeric(v), start = lower(char(v)); end, case 'replicates', rep = v; case 'maxiter', most = v; case 'emptyaction', empty = lower(char(v));
      case 'options', if isstruct(v) && isfield(v, 'MaxIter') && ~isempty(v.MaxIter), most = v.MaxIter; end, case {'display', 'onlinephase'}, otherwise, el_check(false, 'kmeans', ['unknown option ''' char(varargin{j}) '''']); end
  end
  el_check(any(strcmp(metric, {'sqeuclidean', 'cityblock', 'cosine', 'correlation'})), 'kmeans', 'the distance must be ''sqeuclidean'', ''cityblock'', ''cosine'' or ''correlation'''); el_check(any(strcmp(empty, {'singleton', 'drop', 'error'})), 'kmeans', 'the action for an empty cluster must be ''singleton'', ''drop'' or ''error''');
  if isempty(k) && isnumeric(start), k = size(start, 1); end, good = ~any(isnan(X), 2); all_ = size(X, 1); X = double(X(good, :)); n = size(X, 1); el_check(isscalar(k) && k >= 1 && k == floor(k) && k <= n, 'kmeans', 'the number of clusters must be a positive integer up to the number of points');
  if strcmp(metric, 'correlation'), X = X - mean(X, 2); end, if any(strcmp(metric, {'cosine', 'correlation'})), X = X ./ sqrt(sum(X.^2, 2)); el_check(~any(isnan(X(:))), 'kmeans', 'a point without a direction has no such distance'); end
  if isnumeric(start), el_check(size(start, 1) == k && size(start, 2) == size(X, 2), 'kmeans', 'the start must have one row for each cluster'); if isempty(rep), rep = size(start, 3); end, else, el_check(any(strcmp(start, {'plus', 'sample', 'uniform'})), 'kmeans', 'the start must be ''plus'', ''sample'', ''uniform'' or a matrix'); if isempty(rep), rep = 1; end, end, best = inf;
  for r = 1:rep
    if isnumeric(start), c = double(start(:, :, min(r, size(start, 3)))); elseif strcmp(start, 'sample'), c = X(randperm(n, k), :); elseif strcmp(start, 'uniform'), c = min(X, [], 1) + rand(k, size(X, 2)) .* (max(X, [], 1) - min(X, [], 1)); else, c = el_kstart(X, k, metric); end, t = zeros(n, 1);
    for it = 1:most
      d = el_kdistances(X, c, metric); [m, new] = min(d, [], 2); none = find(accumarray(new, 1, [k 1]).' == 0);
      if ~isempty(none), el_check(~strcmp(empty, 'error'), 'kmeans', 'a cluster became empty'); if strcmp(empty, 'singleton'), for j = none, many = accumarray(new, 1, [k 1]); w = m; w(many(new) < 2) = -1; [~, i] = max(w); new(i) = j; m(i) = 0; end, else, c(none, :) = NaN; end, end
      if isequal(new, t), break; end, t = new; for j = 1:k, i = t == j; if any(i), c(j, :) = el_kcenter(X(i, :), metric); end, end
    end
    d = el_kdistances(X, c, metric); q = d((1:n).' + (t - 1) * n); s = accumarray(t, q, [k 1]); if sum(s) < best, best = sum(s); idx = t; C = c; sumd = s; D = d; end
  end
  sumd(isnan(C(:, 1))) = NaN; if any(~good), i = idx; idx = NaN(all_, 1); idx(good) = i; d = D; D = NaN(all_, k); D(good, :) = d; end
end
function d = el_kdistances(X, c, metric)
  n = size(X, 1); k = size(c, 1); d = zeros(n, k); for j = 1:k, switch metric, case 'sqeuclidean', d(:, j) = sum((X - c(j, :)).^2, 2); case 'cityblock', d(:, j) = sum(abs(X - c(j, :)), 2); otherwise, d(:, j) = max(1 - X * (c(j, :).' / norm(c(j, :))), 0); end, end
end
function c = el_kcenter(X, metric), switch metric, case 'cityblock', c = median(X, 1); case 'sqeuclidean', c = mean(X, 1); otherwise, c = mean(X, 1); if norm(c) > 0, c = c / norm(c); end, end, end
function c = el_kstart(X, k, metric)
  n = size(X, 1); i = randi(n); d = inf(n, 1); for j = 2:k, d = min(d, el_kdistances(X, X(i(end), :), metric)); s = cumsum(d); if s(end) == 0, q = setdiff(1:n, i); i(j) = q(randi(numel(q))); else, i(j) = find(s > rand * s(end), 1); end, end, c = X(i, :);
end
)EL";

static constexpr const char analysisModels[] = R"EL(
% ---- histogram counts ----
% The rules for the width of a bin. Ref: Scott, Biometrika 66 (1979) 605, https://doi.org/10.1093/biomet/66.3.605;
% Sturges, J. Am. Stat. Assoc. 21 (1926) 65, https://doi.org/10.1080/01621459.1926.10502161; Freedman & Diaconis (1981).
function e = el_binedges(name, x, bins, o)
  if numel(bins) > 1, e = double(bins(:).'); el_check(isreal(bins) && all(diff(e) > 0), name, 'the edges must be increasing'); return; end, x = double(x(isfinite(x))); r = o.limits; if isempty(r), r = [min(x) max(x)]; end
  if isempty(r), r = [0 1]; elseif r(1) == r(2), r = r + [-0.5 0.5]; if isempty(bins) && isempty(o.width), bins = 1; end, end, n = numel(x);
  if ~isempty(bins), el_check(isnumeric(bins) && isreal(bins) && bins >= 1 && bins == floor(bins) && isfinite(bins), name, 'the number of bins must be a positive integer'); end, w = o.width;
  if isempty(bins) && isempty(w)
    switch o.method
      case 'auto', bins = 10; case 'integers', e = floor(r(1)):ceil(r(2)); return; case 'sqrt', bins = max(ceil(sqrt(n)), 1); case 'sturges', bins = ceil(1 + log2(max(n, 1)));
      case 'scott', w = 3.5 * std(x(:)) / n^(1/3); case 'fd', s = sort(x(:)); q = interp1(s, 1 + (n - 1) * [0.25 0.75]); w = 2 * diff(q) / n^(1/3); otherwise, el_check(false, name, ['unknown method ''' o.method '''']);
    end
    if isempty(bins) && ~(w > 0), bins = 1; end
  end
  if ~isempty(bins), e = r(1) + (0:bins) * (diff(r) / bins); else, el_check(isscalar(w) && w > 0, name, 'the width of the bins must be positive'); m = max(ceil(diff(r) / w * (1 - 2 * eps)), 1); el_check(m <= 65536, name, 'there would be too many bins'); e = r(1) + (0:m) * w; end, e(end) = r(2);
end
function n = el_normalize(name, n, how, w)
  switch lower(char(how)), case 'count', case 'probability', n = n / sum(n(:)); case 'percentage', n = 100 * n / sum(n(:)); case 'countdensity', n = n ./ w; case 'pdf', n = n ./ (sum(n(:)) * w); case 'cumcount', n = cumsum(cumsum(n, 1), 2); case 'cdf', n = cumsum(cumsum(n, 1), 2) / sum(n(:)); otherwise, el_check(false, name, 'unknown normalization'); end
end
function [n, e, b] = histcounts(x, varargin)
  el_check(nargin > 0 && (isnumeric(x) || islogical(x)) && isreal(x), 'histcounts', 'the data must be real numbers'); bins = []; if ~isempty(varargin) && (isnumeric(varargin{1}) || islogical(varargin{1})), bins = varargin{1}; varargin(1) = []; end, el_check(mod(numel(varargin), 2) == 0, 'histcounts', 'the options are needed with values'); how = 'count'; o = struct('limits', [], 'width', [], 'method', 'auto');
  for j = 1:2:numel(varargin)
    v = varargin{j+1}; switch lower(char(varargin{j})), case 'binedges', el_check(numel(v) > 1, 'histcounts', 'at least two edges are needed'); bins = v; case 'numbins', bins = v; case 'binwidth', o.width = v; case 'binmethod', o.method = lower(char(v)); case 'normalization', how = v;
      case 'binlimits', el_check(isnumeric(v) && numel(v) == 2 && v(1) <= v(2), 'histcounts', 'the limits must be two increasing numbers'); o.limits = double(v(:).'); otherwise, el_check(false, 'histcounts', ['unknown option ''' char(varargin{j}) '''']); end
  end
  x = full(x); e = el_binedges('histcounts', x, bins, o); b = discretize(double(x), e); b(isnan(b)) = 0; n = reshape(accumarray(reshape(b(b > 0), [], 1), 1, [numel(e)-1, 1]), 1, []); n = el_normalize('histcounts', n, how, diff(e));
end
function [n, ex, ey, bx, by] = histcounts2(x, y, varargin)
  el_check(nargin > 1 && isnumeric(x) && isnumeric(y) && isreal(x) && isreal(y) && numel(x) == numel(y), 'histcounts2', 'two arrays with the same number of real numbers are needed'); a = []; c = []; how = 'count';
  if ~isempty(varargin) && isnumeric(varargin{1}), a = varargin{1}; varargin(1) = []; if ~isempty(varargin) && isnumeric(varargin{1}), c = varargin{1}; varargin(1) = []; elseif numel(a) == 2, c = a(2); a = a(1); else, c = a; end, end
  o = struct('limits', [], 'width', [], 'method', 'auto'); p = o; el_check(mod(numel(varargin), 2) == 0, 'histcounts2', 'the options are needed with values');
  for j = 1:2:numel(varargin)
    v = varargin{j+1}; switch lower(char(varargin{j})), case 'xbinedges', a = v; case 'ybinedges', c = v; case 'numbins', a = v(1); c = v(end); case 'binwidth', o.width = v(1); p.width = v(end); case 'xbinlimits', o.limits = v(:).'; case 'ybinlimits', p.limits = v(:).'; case 'normalization', how = v; otherwise, el_check(false, 'histcounts2', ['unknown option ''' char(varargin{j}) '''']); end
  end
  ex = el_binedges('histcounts2', x, a, o); ey = el_binedges('histcounts2', y, c, p); bx = discretize(double(x), ex); by = discretize(double(y), ey); k = isnan(bx(:)) | isnan(by(:)); bx(k) = 0; by(k) = 0; n = accumarray([reshape(bx(~k), [], 1), reshape(by(~k), [], 1)], 1, [numel(ex) - 1, numel(ey) - 1]); n = el_normalize('histcounts2', n, how, diff(ex).' .* diff(ey));
end
% ---- principal components and singular values ----
% Ref: Pearson, Philos. Mag. 2 (1901) 559. https://doi.org/10.1080/14786440109462720
function [coeff, score, latent, tsq, explained, mu] = pca(X, varargin)
  el_check(isnumeric(X) && ismatrix(X) && isreal(X) && mod(numel(varargin), 2) == 0, 'pca', 'a real matrix and options with values are needed'); k = []; economy = true; centered = true; if ~isfloat(X), X = double(X); end
  for j = 1:2:numel(varargin), v = varargin{j+1}; switch lower(char(varargin{j})), case 'numcomponents', k = v; case 'economy', economy = logical(v); case 'centered', centered = logical(v); case 'algorithm', el_check(any(strcmpi(char(v), {'svd', 'eig'})), 'pca', 'the algorithm must be ''svd'' or ''eig'''); case 'rows', el_check(strcmpi(char(v), 'complete'), 'pca', 'only complete rows are supported'); otherwise, el_check(false, 'pca', ['unknown option ''' char(varargin{j}) '''']); end, end
  [r, p] = size(X); el_check(isempty(k) || isnumeric(k) && isscalar(k) && k >= 1 && k == floor(k) && k <= p, 'pca', 'the number of components must be a positive integer up to the number of columns'); good = ~any(isnan(X), 2); X = X(good, :); n = sum(good); mu = zeros(1, p, class(X)); free = n; if centered, mu = mean(X, 1); free = n - 1; end
  [U, S, coeff] = svd(X - mu, 'econ'); m = min(max(free, 0), p); s = diag(S); if size(S, 1) == 1 && ~isempty(S), s = S(1); end, s(end+1:p) = 0; score = zeros(n, p, class(X)); q = size(U, 2); score(:, 1:q) = U .* s(1:q).'; if q < p, coeff = [coeff, null(coeff.')]; end, if isempty(coeff), coeff = eye(p, class(X)); end
  [coeff, sg] = el_signs(coeff); score = score .* sg; latent = s(:).^2 / max(free, 1); i = latent > max([latent; 0]) * max(n, p) * eps(class(X)); tsq = sum(score(:, i).^2 ./ latent(i).', 2); explained = 100 * latent / sum(latent); if ~economy, m = p; end, latent = latent(1:m); explained = explained(1:m); if ~isempty(k), m = min(m, k); end, coeff = coeff(:, 1:m); score = score(:, 1:m);
  if any(~good), a = NaN(r, m); a(good, :) = score; score = a; a = NaN(r, 1); a(good) = tsq; tsq = a; end
end
function [coeff, score, latent, tsq] = princomp(X, econ), if nargin < 2, econ = false; end, [coeff, score, latent, tsq] = pca(X, 'Economy', ~isequal(econ, false)); end
% The k largest singular values, the smallest, or those next to a number. A large sparse matrix goes through the eigenvalues of [0 A; A' 0].
function [U, S, V, flag] = svds(A, k, sigma, varargin)
  el_check((isnumeric(A) || islogical(A)) && ismatrix(A), 'svds', 'a matrix is needed'); if nargin < 2 || isempty(k), k = 6; end, if nargin < 3 || isempty(sigma), sigma = 'largest'; end, el_check(isnumeric(k) && isscalar(k) && k >= 0 && k == floor(k), 'svds', 'the number of singular values must be a nonnegative integer'); if ~isfloat(A), A = double(A); end, [m, n] = size(A); k = min(k, min(m, n)); flag = 0;
  if ischar(sigma) || isstring(sigma), q = lower(char(sigma)); el_check(any(strcmp(q, {'largest', 'l', 'smallest', 'smallestnz'})), 'svds', 'sigma must be a number, ''largest'', ''smallest'' or ''smallestnz'''); else, el_check(isscalar(sigma) && isreal(sigma), 'svds', 'sigma must be a real number'); q = 'near'; end, done = false;
  if issparse(A) && min(m, n) > 500 && k < 50 && k > 0 && any(strcmp(q, {'largest', 'l'}))
    [W, L, bad] = eigs([sparse(m, m), A; A', sparse(n, n)], k, 'la'); L = diag(L); if ~bad && all(L > 1e-8 * L(1)) && all(diff(L) <= 0), done = true; s = L; U = W(1:m, :); V = W(m+1:end, :); U = U ./ sqrt(sum(abs(U).^2, 1)); V = V ./ sqrt(sum(abs(V).^2, 1)); end
  end
  if ~done
    if nargout < 2, s = svd(full(A)); else, [U, s, V] = svd(full(A), 'econ'); s = s(1:size(s, 1)+1:end).'; end
    switch q, case {'largest', 'l'}, i = 1:k; case 'smallest', i = numel(s)-k+1:numel(s); case 'smallestnz', r = sum(s > max(m, n) * eps(max([s; 0]))); i = max(r-k+1, 1):r; case 'near', [~, i] = sort(abs(s - sigma)); i = sort(i(1:k)).'; end
    s = s(i); if nargout > 1, U = U(:, i); V = V(:, i); end
  end
  if nargout < 2, U = s; else, S = diag(s); if isempty(s), S = zeros(0, 0); end, end
end
% ---- regression ----
% The intervals of the residuals come from the variance without the observation. Ref: Cook & Weisberg, Residuals and Influence in Regression (1982).
function [b, bint, r, rint, stats] = regress(y, X, alpha)
  if nargin < 3 || isempty(alpha), alpha = 0.05; end, el_check(isnumeric(y) && isvector(y) && isreal(y) && isnumeric(X) && ismatrix(X) && isreal(X) && size(X, 1) == numel(y), 'regress', 'the vector must have one value for each row of the matrix'); el_check(isscalar(alpha) && alpha > 0 && alpha < 1, 'regress', 'alpha must be between 0 and 1');
  y = double(full(y(:))); X = double(full(X)); all_ = numel(y); good = ~isnan(y) & ~any(isnan(X), 2); y = y(good); X = X(good, :); [n, p] = size(X); [Q, R, e] = qr(X, 0); d = abs(diag(R)); if isempty(R), d = zeros(0, 1); elseif isvector(R), d = abs(R(1)); end, k = sum(d > max([d; 0]) * max(n, p) * eps);
  if k < p, warning('Eigenkleid:regress:rankDeficient', 'regress: the columns depend on each other; %d coefficients are zero', p - k); end, Q = Q(:, 1:k); R = R(1:k, 1:k); e = e(1:k); b = zeros(p, 1); b(e) = R \ (Q.' * y); if nargout < 2, return; end
  t = X * b; r = y - t; v = n - k; sse = sum(r.^2); s2 = NaN; if v > 0, s2 = sse / v; end, w = zeros(p, 1); w(e) = sqrt(sum((R \ eye(k)).^2, 2) * s2) * el_tupper(alpha / 2, v); bint = [b - w, b + w];
  h = sum(Q.^2, 2); u = max(v * s2 - r.^2 ./ max(1 - h, eps), 0) / max(v - 1, 0); w = sqrt(u .* (1 - h)) * el_tupper(alpha / 2, v - 1); rint = [r - w, r + w]; a = r; r = NaN(all_, 1); r(good) = a; a = rint; rint = NaN(all_, 2); rint(good, :) = a;
  sst = sum((y - mean(y)).^2); F = (sst - sse) / (k - 1) / s2; P = NaN; if F >= 0, P = betainc(v / (v + (k - 1) * F), v / 2, (k - 1) / 2); end, stats = [1 - sse / sst, F, P, s2];
end
% The value that a variable with Student's distribution exceeds with the probability p <= 1/2.
function t = el_tupper(p, v), if v <= 0, t = NaN; return; end, z = betaincinv(2 * p, v / 2, 0.5); t = sqrt(v * (1 - z) / z); end
% ---- samples ----
function y = randsample(varargin)
  s = {}; if ~isempty(varargin) && isa(varargin{1}, 'RandStream'), s = varargin(1); varargin(1) = []; end, el_check(numel(varargin) > 1, 'randsample', 'a population and a number are needed'); x = varargin{1}; k = varargin{2}; again = numel(varargin) > 2 && varargin{3}; w = []; if numel(varargin) > 3, w = varargin{4}; end
  whole = isnumeric(x) && isscalar(x); n = numel(x); if whole, n = double(x); el_check(n >= 0 && n == floor(n), 'randsample', 'the size of the population must be a nonnegative integer'); end, el_check(isnumeric(k) && isscalar(k) && k >= 0 && k == floor(k), 'randsample', 'the number of samples must be a nonnegative integer'); i = el_draw('randsample', s, n, k, again, w); if whole, y = i; else, y = x(i); if isrow(x), y = reshape(y, 1, []); else, y = reshape(y, [], 1); end, end
end
function i = el_draw(name, s, n, k, again, w)
  el_check(again || k <= n, name, 'without replacement, there cannot be more samples than elements'); el_check(k == 0 || n > 0, name, 'the population is empty');
  if ~isempty(w), el_check(isnumeric(w) && numel(w) == n && all(w(:) >= 0) && sum(w(:)) > 0, name, 'there must be one nonnegative weight for each element'); w = double(w(:)); if again, c = cumsum(w); i = sum(rand(s{:}, k, 1) * c(end) >= c.', 2) + 1; i = min(i, find(w > 0, 1, 'last')); else, el_check(sum(w > 0) >= k, name, 'there are not enough elements with a weight'); [~, i] = sort(log(rand(s{:}, n, 1)) ./ w, 'descend'); i = i(1:k); end
  elseif again, i = randi(s{:}, max(n, 1), k, 1); else, i = reshape(randperm(s{:}, n, k), [], 1); end
end
function [y, i] = datasample(varargin)
  s = {}; if ~isempty(varargin) && isa(varargin{1}, 'RandStream'), s = varargin(1); varargin(1) = []; end, el_check(numel(varargin) > 1, 'datasample', 'data and a number are needed'); x = varargin{1}; k = varargin{2}; varargin(1:2) = []; dim = find(size(x) ~= 1, 1); if isempty(dim), dim = 1; end, if ~isempty(varargin) && isnumeric(varargin{1}), if ~isempty(varargin{1}), dim = varargin{1}; end, varargin(1) = []; end, again = true; w = [];
  for j = 1:2:numel(varargin), switch lower(char(varargin{j})), case 'replace', again = logical(varargin{j+1}); case 'weights', w = varargin{j+1}; otherwise, el_check(false, 'datasample', ['unknown option ''' char(varargin{j}) '''']); end, end
  i = el_draw('datasample', s, size(x, dim), k, again, w); q = repmat({':'}, 1, max(ndims(x), dim)); q{dim} = i; y = x(q{:}); if dim ~= 1, i = i.'; end
end
% ---- ranks and values without NaN ----
% Equal values get the mean of their ranks. The second output is half of the sum of t^3 - t over the groups of equal values.
function [r, a] = tiedrank(x)
  el_check((isnumeric(x) || islogical(x)) && ismatrix(x), 'tiedrank', 'a vector or a matrix is needed'); if isvector(x), [r, a] = el_tiedranks(x(:)); r = reshape(r, size(x)); else, [r, a] = el_tiedranks(x); end
end
function [r, a] = el_tiedranks(x)
  [n, m] = size(x); r = zeros(n, m); a = zeros(1, m);
  for j = 1:m, [s, p] = sort(x(:, j)); k = sum(~isnan(s)); s = s(1:k); f = find([true(min(k, 1), 1); s(2:end) ~= s(1:end-1)]); c = diff([f; k + 1]); r(p(1:k), j) = repelem(f + (c - 1) / 2, c); r(p(k+1:n), j) = NaN; a(j) = sum(c.^3 - c) / 2; end
end
function y = nanmean(x, varargin), y = mean(x, varargin{:}, 'omitnan'); end
function y = nansum(x, varargin), y = sum(x, varargin{:}, 'omitnan'); end
function y = nanmedian(x, varargin), y = median(x, varargin{:}, 'omitnan'); end
function y = nanstd(x, varargin), y = std(x, varargin{:}, 'omitnan'); end
function y = nanvar(x, varargin), y = var(x, varargin{:}, 'omitnan'); end
function [y, i] = nanmax(varargin), if nargout > 1, [y, i] = max(varargin{:}); else, y = max(varargin{:}); end, end
function [y, i] = nanmin(varargin), if nargout > 1, [y, i] = min(varargin{:}); else, y = min(varargin{:}); end, end
function y = geomean(x, varargin), el_check(all(x(:) >= 0 | isnan(x(:))), 'geomean', 'the values must not be negative'); y = exp(mean(log(x), varargin{:})); end
function y = harmmean(x, varargin), el_check(all(x(:) >= 0 | isnan(x(:))), 'harmmean', 'the values must not be negative'); y = 1 ./ mean(1 ./ x, varargin{:}); end
% The second argument is sorted. YALMIP and Pulseq call these two in place of ismember.
function tf = ismembc(a, b), tf = ismember(a, b); end
function i = ismembc2(a, b), [~, i] = ismember(a, b); end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryDataAnalysis_H
