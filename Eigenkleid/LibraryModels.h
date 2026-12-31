// Eigenkleid: models of statistics, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
//
// Regression with penalties, linear and multinomial models, distributions as objects, decision trees, linear
// classifiers and t-SNE.
#ifndef Eigenkleid_LibraryModels_H
#define Eigenkleid_LibraryModels_H

namespace Eigenkleid {
namespace internal {

static constexpr const char modelPenalties[] = R"EL(
% ---- regression with penalties ----
% The value that minimizes (z - b)^2 / 2 + t * abs(b).
function b = el_soft(z, t), b = sign(z) .* max(abs(z) - t, 0); end
function [o, X, y, w, m, s, Z] = el_lassodata(name, X, y, a, more)
  known = [{'Alpha', 'CV', 'DFmax', 'Lambda', 'LambdaRatio', 'MaxIter', 'NumLambda', 'Options', 'PredictorNames', 'RelTol', 'Standardize', 'UseCovariance', 'Weights'}, more]; o = cell2struct(cell(numel(known), 1), known(:), 1); o.Alpha = 1; o.CV = 'resubstitution'; o.DFmax = Inf; o.LambdaRatio = 1e-4; o.MaxIter = 1e5; o.NumLambda = 100; o.PredictorNames = {}; o.RelTol = 1e-4; o.Standardize = true; o = el_optstruct(a, name, known, o);
  el_check(ismatrix(X) && isreal(X) && isreal(y) && size(X, 1) == numel(y), name, 'there must be one row of predictors for each response'); el_check(isscalar(o.Alpha) && o.Alpha > 0 && o.Alpha <= 1, name, 'Alpha must be above 0 and at most 1'); el_check(isempty(o.Lambda) || all(o.Lambda(:) >= 0), name, 'Lambda must not be negative');
  X = double(full(X)); y = double(y(:)); w = o.Weights; if isempty(w), w = ones(size(y)); end, w = double(w(:)); el_check(numel(w) == numel(y) && all(w >= 0), name, 'there must be one nonnegative weight for each response'); k = ~isnan(y) & ~any(isnan(X), 2) & w > 0; X = X(k, :); y = y(k); w = w(k) / sum(w(k));
  m = w.' * X; s = sqrt(w.' * (X - m).^2); s(s < 1e-12 * max(abs(m), 1)) = 0; q = s; q(q == 0) = 1; if ~o.Standardize, q(:) = 1; end, Z = (X - m) ./ q; Z(:, s == 0) = 0; s = q; o.Options = el_statmerge(o.Options, struct('MaxIter', [], 'TolX', [])); if ~isempty(o.Options.MaxIter), o.MaxIter = o.Options.MaxIter; end
end
function o = el_statmerge(a, o), if isstruct(a), n = fieldnames(o); for k = 1:numel(n), if isfield(a, n{k}), o.(n{k}) = a.(n{k}); end, end, end, end
% Coordinate descent for sum(w .* (y - Z * b).^2) / 2 + lambda * (alpha * sum(abs(b)) + (1 - alpha) / 2 * sum(b.^2)).
% Ref: Friedman, Hastie and Tibshirani, J. Stat. Softw. 33 (2010) 1, doi:10.18637/jss.v033.i01.
% At the largest useful penalty a product equals the limit but for rounding, and the coefficient must be exactly 0. noise
% bounds the difference of two such products: at most 3n+5 roundings of eps/2 are in each (n+2 in the mean and the centered
% responses, 2n+3 in the product, as centered responses are up to 2 * top), and by Cauchy's inequality each product is at
% most sqrt(sum(w) * d) * top, where top is the largest response before it was centered.
function [b, times] = el_descent(Z, r, w, b, lambda, o, top)
  d = w.' * Z.^2; active = find(d > 0); r = r - Z * b; times = 0; l = lambda * o.Alpha; c = lambda * (1 - o.Alpha); tol = 1e-3 * o.RelTol; noise = (3 * numel(r) + 5) * eps * sqrt(sum(w) * d) * top;
  while times < o.MaxIter
    times = times + 1; big = 0; for j = active, z = Z(:, j); a = b(j); g = z.' * (w .* r) + d(j) * a; if abs(g) <= l + noise(j), n = 0; else, n = el_soft(g, l) / (d(j) + c); end, if n ~= a, r = r - z * (n - a); b(j) = n; big = max(big, abs(n - a) * sqrt(d(j))); end, end, if big <= tol * max(sqrt(sum(w .* r.^2)), 1e-300) || big == 0, return; end
  end
end
function [lambda, n] = el_penalties(o, top), if isempty(o.Lambda), n = o.NumLambda; if n == 1, lambda = top; else, lambda = top * o.LambdaRatio.^linspace(1, 0, n); end, else, lambda = sort(double(o.Lambda(:).')); n = numel(lambda); end, end
function [B, F] = lasso(X, y, varargin)
  [o, X, y, w, m, s, Z] = el_lassodata('lasso', X, y, varargin, {}); my = w.' * y; r = y - my; [lambda, n] = el_penalties(o, max(abs(Z.' * (w .* r))) / o.Alpha); p = size(X, 2); B = zeros(p, n); times = zeros(1, n); b = zeros(p, 1);
  for k = n:-1:1, [b, times(k)] = el_descent(Z, r, w, b, lambda(k), o, max(abs(y))); B(:, k) = b ./ s.'; end
  F = struct('Intercept', my - m * B, 'Lambda', lambda, 'Alpha', o.Alpha, 'DF', sum(B ~= 0, 1), 'MSE', w.' * (y - (my - m * B) - X * B).^2, 'PredictorNames', {o.PredictorNames}, 'UseCovariance', false, 'Iterations', times); k = F.DF <= o.DFmax; if ~all(k), B = B(:, k); for f = {'Intercept', 'Lambda', 'DF', 'MSE', 'Iterations'}, F.(f{1}) = F.(f{1})(k); end, lambda = lambda(k); end
  T = el_lassofolds(o, numel(y)); if isempty(T), return; end, E = zeros(size(T, 2), numel(lambda)); a = varargin; for j = 1:size(T, 2), t = T(:, j); [C, G] = lasso(X(~t, :), y(~t), 'Lambda', lambda, 'Alpha', o.Alpha, 'Standardize', o.Standardize, 'RelTol', o.RelTol, 'Weights', w(~t)); v = w(t) / sum(w(t)); E(j, :) = v.' * (y(t) - G.Intercept - X(t, :) * C).^2; end
  F = el_lassobest(F, E, 'MSE');
end
function T = el_lassofolds(o, n), c = o.CV; T = []; if isa(c, 'cvpartition'), T = test(c, 'all'); elseif isnumeric(c), el_check(isscalar(c) && c > 1, 'lasso', 'the number of folds must be above 1'); T = el_folds(ones(n, 1), c) == 1:c; end, end
function F = el_lassobest(F, E, name)
  k = size(E, 1); F.(name) = mean(E, 1); F.SE = std(E, 0, 1) / sqrt(k); [v, i] = min(F.(name)); j = find(F.(name) <= v + F.SE(i), 1, 'last'); F.(['LambdaMin' name]) = F.Lambda(i); F.Lambda1SE = F.Lambda(j); F.(['IndexMin' name]) = i; F.Index1SE = j;
end
% The mean and the working variance of a family with its usual link, and the deviance.
function [mu, v] = el_glmmean(e, name), switch name, case 'normal', mu = e; v = ones(size(e)); case 'binomial', mu = 1 ./ (1 + exp(-e)); v = max(mu .* (1 - mu), 1e-10); otherwise, mu = exp(min(e, 700)); v = max(mu, 1e-10); end, end
function d = el_glmdeviance(y, mu, w, name), switch name, case 'normal', d = w.' * (y - mu).^2; case 'binomial', d = 2 * w.' * (el_xlogy(y, y ./ mu) + el_xlogy(1 - y, (1 - y) ./ (1 - mu))); otherwise, d = 2 * w.' * (el_xlogy(y, y ./ mu) - (y - mu)); end, end
function v = el_xlogy(x, y), v = zeros(size(x)); k = x > 0; v(k) = x(k) .* log(y(k)); end
function [B, F] = lassoglm(X, y, varargin)
  name = 'normal'; if mod(numel(varargin), 2) == 1, name = lower(char(varargin{1})); varargin(1) = []; end, el_check(any(strcmp(name, {'normal', 'binomial', 'poisson'})), 'lassoglm', ['the distribution ''' name ''' is not supported']);
  [o, X, y, w, m, s, Z] = el_lassodata('lassoglm', X, y, varargin, {'Link', 'Offset'}); el_check(isempty(o.Link) && isempty(o.Offset), 'lassoglm', 'other links and offsets are not supported'); el_check(~strcmp(name, 'binomial') || all(y >= 0 & y <= 1), 'lassoglm', 'binomial responses must be from 0 to 1'); el_check(~strcmp(name, 'poisson') || all(y >= 0), 'lassoglm', 'counts must not be negative');
  N = numel(y); my = w.' * y; [lambda, n] = el_penalties(o, max(abs(Z.' * (w .* (y - my)))) / o.Alpha); p = size(X, 2); B = zeros(p, n); c = zeros(1, n); times = c; dev = c; b = zeros(p, 1); switch name, case 'normal', a = my; case 'binomial', a = log(my / (1 - my)); otherwise, a = log(my); end
  for k = n:-1:1
    for i = 1:100
      e = a + Z * b; [mu, v] = el_glmmean(e, name); q = w .* v; r = e + (y - mu) ./ v; sq = sum(q); g = b; h = a;
      for j = 1:100, a1 = (q.' * (r - Z * b)) / sq; [b1, t] = el_descent(Z, r - a1, q, b, lambda(k), o, max(abs(r))); times(k) = times(k) + t; d = max(abs([b1 - b; a1 - a])); a = a1; b = b1; if d < 1e-10 * max(abs([a; b; 1])), break; end, end
      if max(abs([b - g; a - h])) < 1e-8 * max(abs([a; b; 1])), break; end
    end, B(:, k) = b ./ s.'; c(k) = a - m * B(:, k); dev(k) = N * el_glmdeviance(y, el_glmmean(c(k) + X * B(:, k), name), w, name);
  end
  F = struct('Intercept', c, 'Lambda', lambda, 'Alpha', o.Alpha, 'Deviance', dev, 'DF', sum(B ~= 0, 1), 'Iterations', times, 'Distribution', name, 'PredictorNames', {o.PredictorNames}, 'UseCovariance', false);
  T = el_lassofolds(o, N); if isempty(T), return; end, E = zeros(size(T, 2), n); for j = 1:size(T, 2), t = T(:, j); [C, G] = lassoglm(X(~t, :), y(~t), name, 'Lambda', lambda, 'Alpha', o.Alpha, 'Standardize', o.Standardize, 'RelTol', o.RelTol, 'Weights', w(~t)); for k = 1:n, E(j, k) = sum(t) * el_glmdeviance(y(t), el_glmmean(G.Intercept(k) + X(t, :) * C(:, k), name), w(t) / sum(w(t)), name); end, end, F = el_lassobest(F, E, 'Deviance');
end
% Probabilities of classes without an order: log(p(j) / p(last)) is linear in the predictors.
function [B, dev, stats] = mnrfit(X, y, varargin)
  o = el_optstruct(varargin, 'mnrfit', {'Model', 'IterationLimit', 'Tolerance', 'Interactions', 'Link', 'EstDisp'}, struct('Model', 'nominal', 'IterationLimit', 100, 'Tolerance', 1e-6, 'Interactions', 'on', 'Link', 'logit', 'EstDisp', 'off')); el_check(strcmpi(char(o.Model), 'nominal') && strcmpi(char(o.Link), 'logit') && strcmpi(char(o.Interactions), 'on'), 'mnrfit', 'only the nominal model with its usual link is supported');
  X = double(X); if isvector(X) && ~isscalar(X) && (isvector(y) && numel(y) == numel(X)), X = X(:); end, if ismatrix(y) && ~isvector(y), Y = double(y); names = 1:size(y, 2); else, [g, names, levels] = grp2idx(y); if isnumeric(levels), names = levels(:).'; end, Y = zeros(numel(g), numel(names)); k = find(~isnan(g)); Y(sub2ind(size(Y), k, g(k))) = 1; Y(isnan(g), :) = NaN; end
  el_check(size(X, 1) == size(Y, 1), 'mnrfit', 'there must be one row of predictors for each response'); ok = ~any(isnan(X), 2) & ~any(isnan(Y), 2); X = [ones(sum(ok), 1), X(ok, :)]; Y = Y(ok, :); [n, p] = size(X); q = size(Y, 2) - 1; t = sum(Y, 2); b = zeros(p, q); el_check(q > 0, 'mnrfit', 'there must be two classes or more');
  for i = 1:o.IterationLimit
    P = el_softmax(X * b); G = X.' * (Y(:, 1:q) - t .* P(:, 1:q)); H = zeros(p * q); for j = 1:q, for k = 1:q, u = t .* P(:, j) .* ((j == k) - P(:, k)); H((j-1)*p+(1:p), (k-1)*p+(1:p)) = X.' * (u .* X); end, end
    d = reshape(pinv(H) * G(:), p, q); f = el_multilike(Y, X * b); for k = 1:30, if el_multilike(Y, X * (b + d)) >= f - 1e-12 * abs(f), break; end, d = d / 2; end, b = b + d; if max(abs(d(:))) <= o.Tolerance * 1e-3 * max(1, max(abs(b(:)))), break; end
  end
  B = b; m = Y ./ t; dev = 2 * sum(sum(el_xlogy(Y, m ./ el_softmax(X * b)))); if nargout < 3, return; end
  P = el_softmax(X * b); for j = 1:q, for k = 1:q, u = t .* P(:, j) .* ((j == k) - P(:, k)); H((j-1)*p+(1:p), (k-1)*p+(1:p)) = X.' * (u .* X); end, end, C = pinv(H); se = reshape(sqrt(diag(C)), p, q); T = b ./ se; stats = struct('beta', b, 'se', se, 't', T, 'p', 2 * normcdf(-abs(T)), 'covb', C, 'coeffcorr', C ./ (sqrt(diag(C)) * sqrt(diag(C)).'), 'dfe', n * q - p * q, 's', 1, 'estdisp', false, 'classNames', {names});
end
function P = el_softmax(E), E = [E, zeros(size(E, 1), 1)]; E = E - max(E, [], 2); P = exp(E); P = P ./ sum(P, 2); end
function v = el_multilike(Y, E), E = [E, zeros(size(E, 1), 1)]; m = max(E, [], 2); v = sum(sum(Y .* (E - m - log(sum(exp(E - m), 2))))); end
)EL";

static constexpr const char modelFits[] = R"EL(
% ---- linear models ----
function m = fitlm(X, varargin)
  el_check(nargin > 0, 'fitlm', 'the data are needed'); names = {}; if istable(X), T = X; X = []; names = T.Properties.VariableNames; for k = 1:numel(names), X = [X, double(T.(names{k}))]; end, y = X(:, end); X(:, end) = []; a = varargin; else, el_check(nargin > 1 && ~ischar(varargin{1}), 'fitlm', 'predictors and responses are needed'); y = varargin{1}; a = varargin(2:end); end
  spec = 'linear'; if mod(numel(a), 2) == 1, spec = lower(char(a{1})); a(1) = []; end, o = el_optstruct(a, 'fitlm', {'Intercept', 'VarNames', 'Weights'}, struct('Intercept', true, 'VarNames', {names}, 'Weights', [])); m = LinearModel(double(X), double(y), spec, o);
end
% The columns of a model for its terms: each row of T has the powers of the predictors.
function [T, names] = el_lmterms(spec, p, x, intercept)
  T = zeros(1, p); E = eye(p); if ~strcmp(spec, 'constant'), T = [T; E]; end, el_check(any(strcmp(spec, {'constant', 'linear', 'interactions', 'purequadratic', 'quadratic'})), 'fitlm', ['the model ''' spec ''' is not supported']);
  if any(strcmp(spec, {'interactions', 'quadratic'})), for i = 1:p, for j = i+1:p, T = [T; E(i, :) + E(j, :)]; end, end, end, if any(strcmp(spec, {'purequadratic', 'quadratic'})), T = [T; 2 * E]; end, if ~intercept, T(1, :) = []; end
  names = cell(1, size(T, 1)); for i = 1:numel(names), s = {}; for j = find(T(i, :)), t = x{j}; if T(i, j) > 1, t = [t '^' num2str(T(i, j))]; end, s{end+1} = t; end, names{i} = strjoin(s, ':'); if isempty(s), names{i} = '(Intercept)'; end, end
end
function D = el_lmdesign(X, T), D = ones(size(X, 1), size(T, 1)); for i = 1:size(T, 1), for j = find(T(i, :)), D(:, i) = D(:, i) .* X(:, j).^T(i, j); end, end, end
% ---- distributions as objects ----
function y = el_distcall(f, what, x, p, varargin), p = num2cell(p); y = feval([f what], x, p{:}, varargin{:}); end
function pd = fitdist(x, name, varargin)
  el_check(nargin > 1, 'fitdist', 'the data and the name of a distribution are needed'); o = el_optstruct(varargin, 'fitdist', {'Censoring', 'Frequency', 'NTrials', 'Alpha'}, struct('Censoring', [], 'Frequency', [], 'NTrials', [], 'Alpha', 0.05)); f = el_distname('fitdist', name); el_check(~isempty(f), 'fitdist', ['the distribution ''' char(name) ''' is not supported']); if isempty(o.NTrials) && strcmp(f, 'bino'), o.NTrials = 1; end
  a = {}; for n = {'Censoring', 'Frequency', 'NTrials'}, if ~isempty(o.(n{1})), a = [a, n, {o.(n{1})}]; end, end, [p, ci] = mle(x, 'Distribution', f, 'Alpha', o.Alpha, a{:}); if strcmp(f, 'bino'), p = [o.NTrials(1) p]; ci = [o.NTrials(1) * [1; 1], ci]; end, pd = ProbabilityDistribution(f, p, ci);
end
function pd = makedist(name, varargin)
  [f, n] = el_distname('makedist', name); el_check(~isempty(f), 'makedist', ['the distribution ''' char(name) ''' is not supported']); [~, names, p] = el_distparts(f); o = el_optstruct(varargin, 'makedist', names, cell2struct(num2cell(p(:)), names(:), 1)); p = cellfun(@(n) o.(n), names); el_check(numel(p) == n && all(isfinite(p)), 'makedist', 'the parameters must be finite numbers'); pd = ProbabilityDistribution(f, p, []);
end
% The full name of a distribution, the names of its parameters and their usual values.
function [full, names, p] = el_distparts(f)
  t = {'norm', 'Normal', {'mu', 'sigma'}, [0 1]; 't', 'Students t', {'nu'}, 5; 'chi2', 'Chi-square', {'nu'}, 1; 'gam', 'Gamma', {'a', 'b'}, [1 1]; 'beta', 'Beta', {'a', 'b'}, [1 1]; 'f', 'F', {'nu1', 'nu2'}, [1 1]; 'exp', 'Exponential', {'mu'}, 1; 'unif', 'Uniform', {'lower', 'upper'}, [0 1]; 'logn', 'Lognormal', {'mu', 'sigma'}, [0 1]; 'wbl', 'Weibull', {'A', 'B'}, [1 1]; 'rayl', 'Rayleigh', {'B'}, 1; 'bino', 'Binomial', {'N', 'p'}, [1 0.5]; 'poiss', 'Poisson', {'lambda'}, 1; 'geo', 'Geometric', {'p'}, 0.5; 'nbin', 'Negative Binomial', {'R', 'P'}, [1 0.5]};
  k = find(strcmp(f, t(:, 1))); full = t{k, 2}; names = t{k, 3}; p = t{k, 4};
end
function [m, v] = el_distmoments(f, p)
  switch f
    case 'norm', m = p(1); v = p(2)^2; case 't', [m, v] = tstat(p); case 'chi2', m = p; v = 2 * p; case 'gam', m = p(1) * p(2); v = m * p(2); case 'beta', s = p(1) + p(2); m = p(1) / s; v = p(1) * p(2) / (s^2 * (s + 1)); case 'exp', m = p; v = p^2; case 'unif', m = mean(p); v = (p(2) - p(1))^2 / 12;
    case 'f', m = NaN; v = NaN; if p(2) > 2, m = p(2) / (p(2) - 2); end, if p(2) > 4, v = 2 * p(2)^2 * (p(1) + p(2) - 2) / (p(1) * (p(2) - 2)^2 * (p(2) - 4)); end
    case 'logn', m = exp(p(1) + p(2)^2 / 2); v = expm1(p(2)^2) * m^2; case 'wbl', m = p(1) * gamma(1 + 1 / p(2)); v = p(1)^2 * gamma(1 + 2 / p(2)) - m^2; case 'rayl', m = p * sqrt(pi / 2); v = (2 - pi / 2) * p^2;
    case 'bino', m = p(1) * p(2); v = m * (1 - p(2)); case 'poiss', m = p; v = p; case 'geo', m = (1 - p) / p; v = m / p; case 'nbin', m = p(1) * (1 - p(2)) / p(2); v = m / p(2);
  end
end
% ---- decision trees and linear classifiers ----
function [X, g, names, levels] = el_classdata(name, X, y), el_check(ismatrix(X) && isnumeric(X) && isreal(X) && size(X, 1) == size(y(:), 1) || ischar(y) && size(X, 1) == size(y, 1), name, 'there must be one row of numbers for each class label'); [g, names, levels] = grp2idx(y); k = ~isnan(g); X = double(full(X(k, :))); g = g(k); el_check(~isempty(g), name, 'there are no observations'); end
function m = fitctree(X, y, varargin)
  o = el_optstruct(varargin, 'fitctree', {'MaxNumSplits', 'MinParentSize', 'MinLeafSize', 'SplitCriterion', 'Prune', 'MergeLeaves', 'PredictorNames', 'ResponseName'}, struct('MaxNumSplits', Inf, 'MinParentSize', 10, 'MinLeafSize', 1, 'SplitCriterion', 'gdi', 'Prune', 'off', 'MergeLeaves', 'off', 'PredictorNames', {{}}, 'ResponseName', 'Y')); el_check(any(strcmpi(char(o.SplitCriterion), {'gdi', 'deviance'})), 'fitctree', 'the split criterion must be gdi or deviance');
  [X, g, ~, levels] = el_classdata('fitctree', X, y); m = ClassificationTree(el_treegrow(X, g, size(levels, 1), o), levels, o, numel(g));
end
% Binary splits, layer by layer, that make the classes in the two children as pure as possible.
function t = el_treegrow(X, g, m, o)
  rows = {(1:numel(g)).'}; t = struct('var', 0, 'cut', NaN, 'left', 0, 'right', 0, 'count', accumarray(g, 1, [m 1]).'); k = 1; splits = 0; deviance = strcmpi(char(o.SplitCriterion), 'deviance');
  while k <= numel(rows)
    i = rows{k}; n = numel(i); if n >= max(o.MinParentSize, 2) && splits < o.MaxNumSplits && nnz(t.count(k, :)) > 1
      [v, c] = el_treesplit(X(i, :), g(i), m, max(o.MinLeafSize, 1), deviance);
      if v > 0, L = X(i, v) < c; j = numel(rows); rows(j+1:j+2) = {i(L), i(~L)}; t.var(k, 1) = v; t.cut(k, 1) = c; t.left(k, 1) = j + 1; t.right(k, 1) = j + 2; for q = 1:2, t.count(j + q, :) = accumarray(g(rows{j + q}), 1, [m 1]).'; end, t.var(j+1:j+2, 1) = 0; t.cut(j+1:j+2, 1) = NaN; t.left(j+1:j+2, 1) = 0; t.right(j+1:j+2, 1) = 0; splits = splits + 1; end
    end, k = k + 1;
  end
end
function [best, cut] = el_treesplit(X, g, m, leaf, deviance)
  n = numel(g); best = 0; cut = NaN; G = zeros(n, m); G(sub2ind([n m], (1:n).', g)) = 1; all = sum(G, 1); top = el_impurity(all, n, deviance) * (1 - 1e-12); k = (1:n-1).';
  for v = 1:size(X, 2), [x, i] = sort(X(:, v)); L = cumsum(G(i, :), 1); L = L(1:n-1, :); ok = x(1:n-1) < x(2:n) & k >= leaf & n - k >= leaf; if ~any(ok), continue; end, s = el_impurity(L, k, deviance) + el_impurity(all - L, n - k, deviance); s(~ok) = Inf; [s, j] = min(s); if s < top, top = s * (1 - 1e-12); best = v; cut = (x(j) + x(j + 1)) / 2; end, end
end
function s = el_impurity(C, n, deviance), if deviance, s = -sum(el_xlogy(C, C ./ n), 2); else, s = n - sum(C.^2, 2) ./ n; end, end
function n = el_treenode(t, X)
  n = ones(size(X, 1), 1); while true, k = t.var(n) > 0; i = find(k); if isempty(i), return; end, v = t.var(n(i)); x = X(sub2ind(size(X), i, v)); stay = isnan(x); L = x < t.cut(n(i)); a = n(i); a(L) = t.left(n(i(L))); a(~L) = t.right(n(i(~L))); i = i(~stay); a = a(~stay); if isempty(i), return; end, n(i) = a; if any(stay), X(any(isnan(X), 2), :) = NaN; if all(~k | any(isnan(X), 2)), return; end, end, end
end
function [m, F] = fitclinear(X, y, varargin)
  o = el_optstruct(varargin, 'fitclinear', {'Learner', 'Lambda', 'Regularization', 'Solver', 'IterationLimit', 'PassLimit', 'GradientTolerance', 'BetaTolerance', 'FitBias', 'Beta', 'Bias'}, struct('Learner', 'svm', 'Lambda', 'auto', 'Regularization', 'ridge', 'Solver', 'auto', 'IterationLimit', 1000, 'PassLimit', [], 'GradientTolerance', 1e-6, 'BetaTolerance', 1e-4, 'FitBias', true, 'Beta', [], 'Bias', []));
  el_check(strcmpi(char(o.Learner), 'logistic') && strcmpi(char(o.Regularization), 'ridge'), 'fitclinear', 'only the learner logistic with the regularization ridge is supported'); [X, g, ~, levels] = el_classdata('fitclinear', X, y); el_check(size(levels, 1) == 2, 'fitclinear', 'there must be two classes'); [n, p] = size(X); L = o.Lambda; if ischar(L) || isstring(L), L = 1 / n; end, el_check(isscalar(L) && L >= 0, 'fitclinear', 'Lambda must be a nonnegative number'); s = 2 * g - 3; Z = [X, ones(n, 1)]; R = diag([L * ones(1, p), 0]); b = zeros(p + 1, 1);
  if ~o.FitBias, Z(:, end) = 0; end, f = @(b) mean(el_softplus(-s .* (Z * b))) + b.' * R * b / 2; why = 'Iteration limit reached'; code = 0; v = f(b);
  for i = 1:o.IterationLimit
    q = 1 ./ (1 + exp(s .* (Z * b))); G = -Z.' * (s .* q) / n + R * b; if max(abs(G)) <= o.GradientTolerance, why = 'Gradient tolerance satisfied'; code = 1; break; end, H = Z.' * (q .* (1 - q) .* Z) / n + R; d = -pinv(H) * G; t = 1; while f(b + t * d) > v + 1e-4 * t * (G.' * d) && t > 1e-10, t = t / 2; end, b = b + t * d; v = f(b);
  end
  m = ClassificationLinear(b(1:p), b(end), L, levels); F = struct('Lambda', L, 'Objective', v, 'NumIterations', i, 'NumPasses', i, 'GradientNorm', max(abs(G)), 'Solver', char(o.Solver), 'Learner', 'logistic', 'Regularization', 'ridge', 'TerminationCode', code, 'TerminationStatus', why);
end
function y = el_softplus(x), y = max(x, 0) + log1p(exp(-abs(x))); end
% ---- a map of many dimensions to a few ----
% Ref: van der Maaten and Hinton, J. Mach. Learn. Res. 9 (2008) 2579.
function [Y, loss] = tsne(X, varargin)
  o = el_optstruct(varargin, 'tsne', {'Algorithm', 'Distance', 'Exaggeration', 'NumDimensions', 'NumPCAComponents', 'Perplexity', 'Standardize', 'InitialY', 'LearnRate', 'NumPrint', 'Options', 'Theta', 'Verbose', 'CacheSize'}, struct('Algorithm', 'exact', 'Distance', 'euclidean', 'Exaggeration', 4, 'NumDimensions', 2, 'NumPCAComponents', 0, 'Perplexity', 30, 'Standardize', false, 'InitialY', [], 'LearnRate', 100, 'NumPrint', 20, 'Options', [], 'Theta', 0.5, 'Verbose', 0, 'CacheSize', 1e3)); q = el_statmerge(o.Options, struct('MaxIter', 1000, 'TolFun', 1e-10)); if isempty(q.MaxIter), q.MaxIter = 1000; end, if isempty(q.TolFun), q.TolFun = 1e-10; end
  el_check(isnumeric(X) && ismatrix(X) && isreal(X), 'tsne', 'the data must be a real matrix'); keep = ~any(isnan(X), 2); X = double(X(keep, :)); n = size(X, 1); d = o.NumDimensions; el_check(o.Perplexity >= 1 && o.Perplexity < n, 'tsne', 'the perplexity must be at least 1 and below the number of rows'); if o.Standardize, s = std(X); s(s == 0) = 1; X = (X - mean(X)) ./ s; end, if o.NumPCAComponents > 0, X = X - mean(X); [U, S] = svd(X, 'econ'); k = min(o.NumPCAComponents, size(U, 2)); X = U(:, 1:k) * S(1:k, 1:k); end
  D = squareform(pdist(X, o.Distance)).^2; P = zeros(n); goal = log(o.Perplexity);
  for i = 1:n, e = D(i, :); e(i) = []; e = e - min(e); lo = 0; hi = Inf; b = 1 / max(mean(e), realmin); for k = 1:200, w = exp(-b * e); s = sum(w); h = log(s) + b * (e * w.') / s; if abs(h - goal) < 1e-10, break; end, if h > goal, lo = b; if isinf(hi), b = 2 * b; else, b = (b + hi) / 2; end, else, hi = b; b = (b + lo) / 2; end, end, P(i, [1:i-1, i+1:n]) = w / s; end
  P = max((P + P.') / (2 * n), realmin); P(1:n+1:end) = 0; Y = o.InitialY; if isempty(Y), Y = 1e-4 * randn(n, d); else, Y = Y(keep, :); end, V = zeros(n, d); gain = ones(n, d);
  for k = 1:q.MaxIter
    f = 1; if k <= 50, f = o.Exaggeration; end, W = 1 ./ (1 + squareform(pdist(Y)).^2); W(1:n+1:end) = 0; Q = W / sum(W(:)); A = (f * P - Q) .* W; G = 4 * (sum(A, 2) .* Y - A * Y); if max(abs(G(:))) < q.TolFun, break; end
    a = 0.5; if k >= 250, a = 0.8; end, same = (G > 0) == (V > 0); gain = max(gain .* (same * 0.8) + (gain + 0.2) .* ~same, 0.01); V = a * V - o.LearnRate * (gain .* G); Y = Y + V; Y = Y - mean(Y, 1);
  end, W = 1 ./ (1 + squareform(pdist(Y)).^2); W(1:n+1:end) = 0; Q = W / sum(W(:)); k = P > 0; loss = sum(P(k) .* log(P(k) ./ max(Q(k), realmin)));
end
% Euclidean distances between the rows of weights W and the columns of inputs P, and their derivatives for the weights.
function Z = dist(varargin)
  a = varargin; el_distcheck(nargin > 0, 'weights and inputs are needed');
  if ischar(a{1}) || isstring(a{1})
    switch char(a{1})
      case 'size', el_distcheck(nargin >= 4, 'two sizes are needed'); Z = [a{2} a{3}];
      case 'dw', el_distcheck(nargin >= 5, 'weights, inputs and distances are needed'); W = a{2}; P = a{3}; D = a{4}; el_distcheck(size(W, 2) == size(P, 1) && isequal(size(D), [size(W, 1), size(P, 2)]), 'the sizes do not belong together'); Z = cell(1, size(P, 2)); for q = 1:numel(Z), G = (W - P(:, q).') ./ D(:, q); G(D(:, q) == 0, :) = 0; Z{q} = G; end
      otherwise, error('Eigenkleid:dist:UnsupportedForm', 'dist: the form ''%s'' is not supported', char(a{1}));
    end, return;
  end
  W = a{1}; if nargin < 2 || isempty(a{2}), P = W; W = W.'; else, P = a{2}; end, el_distcheck(isnumeric(W) && isnumeric(P) && size(W, 2) == size(P, 1), 'the weights must have one column for each row of the inputs'); if ~isfloat(W), W = double(W); end, if ~isfloat(P), P = double(P); end
  Z = zeros(size(W, 1), size(P, 2), class(W(1:0) + P(1:0))); for q = 1:size(P, 2), Z(:, q) = sqrt(sum((W - P(:, q).').^2, 2)); end
end
function el_distcheck(ok, msg), if ~ok, error('Eigenkleid:dist:InvalidInput', 'dist: %s', msg); end, end
)EL";

static constexpr const char modelPlots[] = R"EL(
% ---- plots of samples ----
% A least squares line for each set of points in the axes; lines that connect their points do not count.
function varargout = lsline(ax)
  if nargin < 1, ax = gca; end, c = findobj(ax, 'Type', 'line', '-or', 'Type', 'scatter'); h = []; x = get(ax, 'XLim');
  for k = 1:numel(c), if strcmp(get(c(k), 'Type'), 'line') && ~strcmp(get(c(k), 'LineStyle'), 'none'), continue; end, u = double(get(c(k), 'XData')); v = double(get(c(k), 'YData')); ok = isfinite(u) & isfinite(v); if sum(ok) < 2, continue; end, p = polyfit(u(ok), v(ok), 1); q = line(ax, x, polyval(p, x)); if isempty(h), h = q; else, h(end+1, 1) = q; end, end
  if nargout > 0, varargout = {h}; end
end
function varargout = cdfplot(x)
  el_check(nargin == 1 && isnumeric(x) && isreal(x), 'cdfplot', 'a real vector is needed'); x = double(x(~isnan(x))); [f, t] = ecdf(x(:)); r = 0.05 * max(t(end) - t(1), 1); u = [t(1) - r; repelem(t(2:end), 2); t(end) + r]; v = repelem([0; f(2:end)], 2); h = plot(u, v); grid('on'); xlabel('x'); ylabel('F(x)'); title('Empirical CDF');
  if nargout > 0, varargout = {h, struct('min', min(x), 'max', max(x), 'mean', mean(x), 'median', median(x), 'std', std(x))}; varargout = varargout(1:nargout); end
end
% The quantiles of x against those of a normal distribution, of a distribution object or of a second sample.
function varargout = qqplot(x, y, p)
  if nargin < 2, y = []; end, if nargin < 3, p = []; end, el_check(isnumeric(x) && isvector(x) && ~isempty(x), 'qqplot', 'a sample is needed'); x = sort(double(x(~isnan(x)))); x = x(:); two = isnumeric(y) && ~isempty(y); if two, y = sort(double(y(~isnan(y)))); y = y(:); end
  if isempty(p), if two, n = min(numel(x), numel(y)); else, n = numel(x); end, p = 100 * ((1:n).' - 0.5) / n; b = x; if two && n < numel(x), b = prctile(x, p); end, else, p = p(:); b = prctile(x, p); end, b = b(:); g = @(p) norminv(p / 100); if two, g = @(p) reshape(prctile(y, p), [], 1); elseif ~isempty(y), g = @(p) icdf(y, p / 100); end, a = g(p);
  q = g([25; 75]); r = reshape(prctile(x, [25 75]), [], 1); s = (r(2) - r(1)) / (q(2) - q(1)); f = @(t) r(1) + s * (t - q(1)); ends = [min(a); max(a)]; h = plot(a, b, '+', q, r, '-', ends, f(ends), '-.'); xlabel('Quantiles of the distribution'); if two, xlabel('Quantiles of the second sample'); end, ylabel('Quantiles of the sample'); title('Q-Q plot'); if nargout > 0, varargout = {h}; end
end
% A box from the first to the third quartile, whiskers to the last values within w times its height, and the other values.
function varargout = boxplot(x, varargin)
  names = {'Labels', 'GroupOrder', 'Orientation', 'Whisker', 'Symbol', 'Colors', 'Widths', 'Positions', 'Notch', 'OutlierSize'}; g = []; a = varargin; if ~isempty(a) && ~((ischar(a{1}) || isstring(a{1}) && isscalar(a{1})) && any(strcmpi(char(a{1}), names))), g = a{1}; a(1) = []; end
  o = el_optstruct(a, 'boxplot', names, struct('Labels', {{}}, 'GroupOrder', {{}}, 'Orientation', 'vertical', 'Whisker', 1.5, 'Symbol', '+r', 'Colors', 'b', 'Widths', 0.5, 'Positions', [], 'Notch', 'off', 'OutlierSize', 6)); el_check(isnumeric(x) && ismatrix(x) && isreal(x), 'boxplot', 'the data must be a real matrix'); el_check(strcmpi(char(o.Notch), 'off'), 'boxplot', 'notches are not supported'); x = double(x);
  if isempty(g), if isvector(x), x = x(:); end, n = size(x, 2); s = num2cell(x, 1); t = arrayfun(@num2str, 1:n, 'UniformOutput', false); else, [k, t] = el_grouprows('boxplot', g, numel(x)); el_check(size(t, 2) == 1, 'boxplot', 'one grouping variable is supported'); n = numel(t); s = arrayfun(@(j) x(k == j), 1:n, 'UniformOutput', false); if ~isempty(o.GroupOrder), [ok, i] = ismember(cellstr(o.GroupOrder), t); el_check(all(ok), 'boxplot', 'the group order has an unknown group'); s = s(i); t = t(i); n = numel(i); end, end
  if ~isempty(o.Labels), t = cellstr(o.Labels); el_check(numel(t) == n, 'boxplot', 'there must be one label for each box'); end, p = o.Positions; if isempty(p), p = 1:n; end, w = o.Widths / 2; up = strncmpi(char(o.Orientation), 'v', 1); ax = newplot; held = ishold(ax); hold(ax, 'on'); H = [];
  for j = 1:n
    v = s{j}; v = v(~isnan(v)); if isempty(v), v = NaN; end, q = quantile(v(:), [0.25 0.5 0.75]); r = o.Whisker * (q(3) - q(1)); in = v(v >= q(1) - r & v <= q(3) + r); lo = min([in(:); q(1)]); hi = max([in(:); q(3)]); out = v(v < lo | v > hi); c = p(j); L = {[c c], [q(3) hi], '--k'; [c c], [lo q(1)], '--k'; c + w / 2 * [-1 1], [hi hi], '-k'; c + w / 2 * [-1 1], [lo lo], '-k'; c + w * [-1 -1 1 1 -1], q([1 3 3 1 1]), ['-' char(o.Colors(1))]; c + w * [-1 1], q([2 2]), '-r'; c * ones(1, numel(out)), out(:).', char(o.Symbol)}; if isempty(out), L(7, 1:2) = {NaN, NaN}; end
    for i = 1:7, if up, h = plot(ax, L{i, 1}, L{i, 2}, L{i, 3}); else, h = plot(ax, L{i, 2}, L{i, 1}, L{i, 3}); end, if i == 1, u = h; else, u(i, 1) = h; end, end, set(u(7), 'LineStyle', 'none', 'MarkerSize', o.OutlierSize); if j == 1, H = u; else, H(:, j) = u; end
  end
  if up, set(ax, 'XTick', p, 'XTickLabel', t, 'XLim', [min(p) - 0.5, max(p) + 0.5]); else, set(ax, 'YTick', p, 'YTickLabel', t, 'YLim', [min(p) - 0.5, max(p) + 0.5]); end, if ~held, hold(ax, 'off'); end, if nargout > 0, varargout = {H}; end
end
% A scatter plot with the histograms, or densities, of both coordinates at its sides.
function varargout = scatterhist(x, y, varargin)
  o = el_optstruct(varargin, 'scatterhist', {'NBins', 'Group', 'Kernel', 'Legend', 'Location', 'Direction', 'Color', 'Marker', 'Parent'}, struct('NBins', [], 'Group', [], 'Kernel', 'off', 'Legend', [], 'Location', 'SouthWest', 'Direction', 'in', 'Color', 'brgcmyk', 'Marker', 'o', 'Parent', [])); el_check(nargin > 1 && isnumeric(x) && isnumeric(y) && numel(x) == numel(y), 'scatterhist', 'two vectors of one length are needed'); x = double(x(:)); y = double(y(:));
  if isempty(o.Group), g = ones(size(x)); t = {''}; else, [g, t] = el_grouprows('scatterhist', o.Group, numel(x)); t = t(:, 1); end, f = o.Parent; if isempty(f), f = gcf; end, l = lower(char(o.Location)); el_check(any(strcmp(l, {'southwest', 'southeast', 'northwest', 'northeast'})), 'scatterhist', 'unknown location'); e = ~isempty(strfind(l, 'west')); u = ~isempty(strfind(l, 'south')); a = [0.35 0.1]; X = [a(1 + ~e), 0.55]; Y = [a(1 + ~u), 0.55]; if e, xs = 0.05; else, xs = 0.7; end, if u, ys = 0.05; else, ys = 0.7; end
  h = axes('Parent', f, 'Position', [X(1) Y(1) X(2) Y(2)]); hold(h, 'on'); for k = 1:numel(t), plot(h, x(g == k), y(g == k), char(o.Marker(1 + mod(k - 1, numel(o.Marker)))), 'Color', o.Color(1 + mod(k - 1, numel(o.Color)))); end, hold(h, 'off'); xl = get(h, 'XLim'); yl = get(h, 'YLim'); s = isempty(o.Legend) && numel(t) > 1 || ~isempty(o.Legend) && any(strcmpi(char(string(o.Legend)), {'on', 'true', '1'})); if s && numel(t) > 1, legend(h, t); end
  hx = axes('Parent', f, 'Position', [X(1) ys X(2) 0.22]); hy = axes('Parent', f, 'Position', [xs Y(1) 0.22 Y(2)]); n = o.NBins; if isempty(n), n = [10 10]; end, if isscalar(n), n = [n n]; end, smooth = any(strcmpi(char(o.Kernel), {'on', 'overlay'})); A = {hx, x, n(1), xl, true; hy, y, n(2), yl, false};
  for i = 1:2, [p, v, m, r, flat] = A{i, :}; hold(p, 'on'); for k = 1:numel(t), z = v(g == k); if smooth && numel(unique(z)) > 1, [d, b] = ksdensity(z); if flat, plot(p, b, d); else, plot(p, d, b); end, else, [c, b] = hist(z, m); if flat, bar(p, b, c); else, barh(p, b, c); end, end, end, hold(p, 'off'); if flat, set(p, 'XLim', r); else, set(p, 'YLim', r); end, if strcmpi(char(o.Direction), 'in') == (flat && u || ~flat && e), if flat, set(p, 'YDir', 'reverse'); else, set(p, 'XDir', 'reverse'); end, end, end
  if nargout > 0, varargout = {[h; hx; hy]}; end
end
)EL";

static constexpr const char modelClasses[] = R"EL(
% A linear regression with the statistics of its coefficients.
classdef LinearModel
  properties (SetAccess = private), Coefficients, CoefficientNames, CoefficientCovariance, NumCoefficients, NumObservations, NumPredictors, DFE, SSE, SSR, SST, MSE, RMSE, Rsquared, LogLikelihood, Fitted, Residuals, PredictorNames, ResponseName, end
  properties (Access = private), Terms, end
  methods
    function m = LinearModel(X, y, spec, o)
      if isrow(y), y = y.'; end, if isrow(X) && numel(y) > 1, X = X.'; end, el_check(ismatrix(X) && size(X, 1) == numel(y), 'fitlm', 'there must be one row of predictors for each response'); p = size(X, 2); x = o.VarNames; if isempty(x), x = [arrayfun(@(k) sprintf('x%d', k), 1:p, 'UniformOutput', false), {'y'}]; end, x = cellstr(x); el_check(numel(x) == p + 1, 'fitlm', 'there must be one name for each predictor and one for the response');
      m.PredictorNames = reshape(x(1:p), [], 1); m.ResponseName = x{end}; [T, names] = el_lmterms(spec, p, x, logical(o.Intercept)); m.Terms = T; w = o.Weights; if isempty(w), w = ones(size(y)); end, w = double(w(:)); D = el_lmdesign(X, T); ok = ~isnan(y) & ~any(isnan(D), 2) & w > 0; n = sum(ok); k = size(T, 1); s = sqrt(w(ok)); [Q, R, e] = qr(s .* D(ok, :), 0); r = sum(abs(diag(R)) > max(n, k) * eps(abs(R(1)))); b = zeros(k, 1); b(e(1:r)) = R(1:r, 1:r) \ (Q(:, 1:r).' * (s .* y(ok)));
      if r < k, warning('Eigenkleid:fitlm:rankDeficient', 'fitlm: the predictors are linearly dependent; %d coefficients are 0', k - r); end, C = zeros(k); I = inv(R(1:r, 1:r)); C(e(1:r), e(1:r)) = I * I.'; f = D * b; q = w(ok); m.Fitted = f; m.DFE = n - r; m.SSE = sum(q .* (y(ok) - f(ok)).^2); my = sum(q .* y(ok)) / sum(q); if ~o.Intercept, my = 0; end, m.SST = sum(q .* (y(ok) - my).^2); m.SSR = m.SST - m.SSE; m.MSE = m.SSE / m.DFE; m.RMSE = sqrt(m.MSE);
      R2 = 1 - m.SSE / m.SST; m.Rsquared = struct('Ordinary', R2, 'Adjusted', 1 - (1 - R2) * (n - logical(o.Intercept)) / m.DFE); m.LogLikelihood = -(n * (log(2 * pi * m.SSE / n) + 1) - sum(log(q))) / 2; m.CoefficientCovariance = m.MSE * C; se = sqrt(diag(m.CoefficientCovariance)); t = b ./ se; m.Coefficients = table(b, se, t, 2 * tcdf(-abs(t), m.DFE), 'VariableNames', {'Estimate', 'SE', 'tStat', 'pValue'}, 'RowNames', names); m.CoefficientNames = names; m.NumCoefficients = k; m.NumObservations = n; m.NumPredictors = p; m.Residuals = table(y - f, 'VariableNames', {'Raw'});
    end
    function [y, ci] = predict(m, X, varargin)
      if nargin < 2, y = m.Fitted; return; end, o = el_optstruct(varargin, 'predict', {'Alpha', 'Prediction', 'Simultaneous'}, struct('Alpha', 0.05, 'Prediction', 'curve', 'Simultaneous', false)); el_check(~o.Simultaneous, 'predict', 'simultaneous intervals are not supported'); if istable(X), Z = zeros(size(X, 1), m.NumPredictors); for k = 1:m.NumPredictors, Z(:, k) = X.(m.PredictorNames{k}); end, X = Z; end, X = double(X); if isrow(X) && m.NumPredictors == 1, X = X.'; end, el_check(size(X, 2) == m.NumPredictors, 'predict', 'there must be one column for each predictor');
      D = el_lmdesign(X, m.Terms); y = D * m.Coefficients.Estimate; if nargout > 1, v = sum((D * m.CoefficientCovariance) .* D, 2); if strcmpi(char(o.Prediction), 'observation'), v = v + m.MSE; end, ci = y + [-1 1] .* (tinv(1 - o.Alpha / 2, m.DFE) * sqrt(v)); end
    end
    function y = feval(m, varargin), y = predict(m, [varargin{:}]); end
    function ci = coefCI(m, a), if nargin < 2, a = 0.05; end, ci = m.Coefficients.Estimate + [-1 1] .* (tinv(1 - a / 2, m.DFE) * m.Coefficients.SE); end
  end
end
% A distribution with fixed parameters.
classdef ProbabilityDistribution < dynamicprops
  properties (SetAccess = private), DistributionName, ParameterNames, ParameterValues, NumParameters, end
  properties (Access = private), Short, Interval, end
  methods
    function d = ProbabilityDistribution(f, p, ci), [d.DistributionName, d.ParameterNames] = el_distparts(f); d.ParameterValues = p; d.NumParameters = numel(p); d.Short = f; d.Interval = ci; for k = 1:numel(p), addprop(d, d.ParameterNames{k}); d.(d.ParameterNames{k}) = p(k); end, end
    function y = pdf(d, x), y = el_distcall(d.Short, 'pdf', x, d.ParameterValues); end
    function y = cdf(d, x, varargin), y = el_distcall(d.Short, 'cdf', x, d.ParameterValues, varargin{:}); end
    function y = icdf(d, x), y = el_distcall(d.Short, 'inv', x, d.ParameterValues); end
    function y = random(d, varargin), if isempty(varargin), varargin = {1}; end, p = num2cell(d.ParameterValues); y = feval([d.Short 'rnd'], p{:}, varargin{:}); end
    function y = mean(d), y = el_distmoments(d.Short, d.ParameterValues); end
    function y = var(d), [~, y] = el_distmoments(d.Short, d.ParameterValues); end
    function y = std(d), y = sqrt(var(d)); end
    function y = median(d), y = icdf(d, 0.5); end
    function ci = paramci(d), el_check(~isempty(d.Interval), 'paramci', 'only a fitted distribution has intervals'); ci = d.Interval; end
  end
end
% A tree of decisions between classes; node 1 is the root.
classdef ClassificationTree
  properties (SetAccess = private), ClassNames, NumObservations, NumNodes, CutPredictorIndex, CutPoint, Children, NodeSize, NodeClass, ClassProbability, IsBranchNode, ResponseName, end
  properties (Access = private), Tree, end
  methods
    function m = ClassificationTree(t, levels, o, n), m.Tree = t; m.ClassNames = levels; m.NumObservations = n; m.NumNodes = numel(t.var); m.CutPredictorIndex = t.var; m.CutPoint = t.cut; m.Children = [t.left t.right]; m.NodeSize = sum(t.count, 2); m.ClassProbability = t.count ./ m.NodeSize; [~, k] = max(t.count, [], 2); m.NodeClass = levels(k, :); m.IsBranchNode = t.var > 0; m.ResponseName = o.ResponseName; end
    function [label, score, node, c] = predict(m, X), X = double(X); node = el_treenode(m.Tree, X); score = m.ClassProbability(node, :); [~, c] = max(score, [], 2); label = m.ClassNames(c, :); end
  end
end
% A linear decision between two classes.
classdef ClassificationLinear
  properties (SetAccess = private), ClassNames, Beta, Bias, Lambda, Learner = 'logistic', end
  methods
    function m = ClassificationLinear(b, a, l, levels), m.Beta = b; m.Bias = a; m.Lambda = l; m.ClassNames = levels; end
    function [label, score] = predict(m, X), e = double(X) * m.Beta + m.Bias; p = 1 ./ (1 + exp(-e)); score = [1 - p, p]; label = m.ClassNames(1 + (e >= 0), :); end
  end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif
