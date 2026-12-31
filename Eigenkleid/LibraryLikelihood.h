// Eigenkleid: estimates of maximum likelihood, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryLikelihood_H
#define Eigenkleid_LibraryLikelihood_H

namespace Eigenkleid {
namespace internal {

static constexpr const char maximumLikelihood[] = R"EL(
% ---- maximum likelihood ----
function el_mlecheck(ok, msg), if ~ok, error('Eigenkleid:mle:InvalidArgument', 'mle: %s', msg); end, end
% A family of distributions: the kinds of its parameters (r real, p positive, n not negative, u between 0 and 1), what its values can be, the
% log density f, the distribution function F, the survivor function S, and start values s. Without F it cannot be censored or
% truncated; use tells which of the two is possible.
function d = el_mlefamily(name, c)
  F = []; S = []; use = 'ct'; in = 'real'; k = regexprep(lower(char(name)), '[^a-z0-9]', '');
  switch k
    case {'normal', 'norm'}, k = 'normal'; t = 'rp'; f = @(x, p) -((x - p(1)) / p(2)).^2 / 2 - log(p(2)) - log(2 * pi) / 2; F = @(x, p) normcdf(x, p(1), p(2)); S = @(x, p) normcdf(x, p(1), p(2), 'upper'); s = @(x) [mean(x) std(x, 1)];
    case {'lognormal', 'logn'}, k = 'lognormal'; t = 'rp'; in = 'positive'; f = @(x, p) -((log(x) - p(1)) / p(2)).^2 / 2 - log(p(2)) - log(2 * pi) / 2 - log(x); F = @(x, p) logncdf(x, p(1), p(2)); S = @(x, p) logncdf(x, p(1), p(2), 'upper'); s = @(x) [mean(log(x)) std(log(x), 1)];
    case {'exponential', 'exp'}, k = 'exponential'; t = 'p'; in = 'nonnegative'; f = @(x, p) -x / p - log(p); F = @(x, p) expcdf(x, p); S = @(x, p) expcdf(x, p, 'upper'); s = @(x) mean(x);
    case {'gamma', 'gam'}, k = 'gamma'; t = 'pp'; in = 'positive'; f = @(x, p) (p(1) - 1) * log(x) - x / p(2) - gammaln(p(1)) - p(1) * log(p(2)); F = @(x, p) gamcdf(x, p(1), p(2)); S = @(x, p) gamcdf(x, p(1), p(2), 'upper'); s = @(x) [mean(x)^2 / var(x), var(x) / mean(x)];
    case {'weibull', 'wbl'}, k = 'weibull'; t = 'pp'; in = 'positive'; f = @(x, p) log(p(2) / p(1)) + (p(2) - 1) * log(x / p(1)) - (x / p(1)).^p(2); F = @(x, p) wblcdf(x, p(1), p(2)); S = @(x, p) wblcdf(x, p(1), p(2), 'upper'); s = @(x) [mean(x) 1.2825 / std(log(x), 1)];
    case 'logistic', t = 'rp'; f = @(x, p) el_logisticpdf((x - p(1)) / p(2)) - log(p(2)); F = @(x, p) 1 ./ (1 + exp(-(x - p(1)) / p(2))); S = @(x, p) 1 ./ (1 + exp((x - p(1)) / p(2))); s = @(x) [mean(x) std(x, 1) * sqrt(3) / pi];
    case 'loglogistic', t = 'rp'; in = 'positive'; f = @(x, p) el_logisticpdf((log(x) - p(1)) / p(2)) - log(p(2)) - log(x); F = @(x, p) 1 ./ (1 + exp(-(log(max(x, 0)) - p(1)) / p(2))); S = @(x, p) 1 ./ (1 + exp((log(max(x, 0)) - p(1)) / p(2))); s = @(x) [mean(log(x)) std(log(x), 1) * sqrt(3) / pi];
    case {'extremevalue', 'ev'}, k = 'ev'; t = 'rp'; f = @(x, p) (x - p(1)) / p(2) - exp((x - p(1)) / p(2)) - log(p(2)); F = @(x, p) -expm1(-exp((x - p(1)) / p(2))); S = @(x, p) exp(-exp((x - p(1)) / p(2))); s = @(x) [mean(x) + 0.45 * std(x, 1), 0.78 * std(x, 1)];
    case {'generalizedextremevalue', 'gev'}, k = 'gev'; t = 'rpr'; use = ''; f = @(x, p) el_gevpdf(x, p); s = @(x) [0.05, 0.78 * std(x, 1), mean(x) - 0.45 * std(x, 1)];
    case {'generalizedpareto', 'gp'}, k = 'gp'; t = 'rp'; in = 'nonnegative'; use = 't'; f = @(x, p) el_gppdf(x, p); F = @(x, p) -expm1(el_gptail(x, p)); S = @(x, p) exp(el_gptail(x, p)); s = @(x) [0.1 mean(x)];
    case 'burr', t = 'ppp'; in = 'positive'; f = @(x, p) log(p(3) * p(2) / p(1)) + (p(2) - 1) * log(x / p(1)) - (p(3) + 1) * log1p((x / p(1)).^p(2)); S = @(x, p) exp(-p(3) * log1p((max(x, 0) / p(1)).^p(2))); F = @(x, p) -expm1(-p(3) * log1p((max(x, 0) / p(1)).^p(2))); s = @(x) [exp(mean(log(x))), pi / sqrt(3) / std(log(x), 1), 1];
    case {'birnbaumsaunders', 'bs'}, k = 'bs'; t = 'pp'; in = 'positive'; z = @(x, p) (sqrt(x / p(1)) - sqrt(p(1) ./ x)) / p(2); f = @(x, p) log((sqrt(x / p(1)) + sqrt(p(1) ./ x)) ./ (2 * p(2) * x)) - z(x, p).^2 / 2 - log(2 * pi) / 2; F = @(x, p) normcdf(z(max(x, 0), p)); S = @(x, p) normcdf(-z(max(x, 0), p)); s = @(x) [sqrt(mean(x) / mean(1 ./ x)), sqrt(2 * (sqrt(mean(x) * mean(1 ./ x)) - 1))];
    case {'inversegaussian', 'ig'}, k = 'ig'; t = 'pp'; in = 'positive'; f = @(x, p) log(p(2) ./ (2 * pi * x.^3)) / 2 - p(2) * (x - p(1)).^2 ./ (2 * p(1)^2 * x); F = @(x, p) el_igcdf(x, p, 1); S = @(x, p) el_igcdf(x, p, -1); s = @(x) [mean(x), 1 / mean(1 ./ x - 1 / mean(x))];
    case {'tlocationscale', 'tls'}, k = 'tls'; t = 'rpp'; f = @(x, p) log(tpdf((x - p(1)) / p(2), p(3))) - log(p(2)); F = @(x, p) tcdf((x - p(1)) / p(2), p(3)); S = @(x, p) tcdf((x - p(1)) / p(2), p(3), 'upper'); s = @(x) [median(x), 1.4826 * median(abs(x - median(x))) + eps, 5];
    case {'nakagami', 'naka'}, k = 'nakagami'; t = 'pp'; in = 'positive'; f = @(x, p) log(2) + p(1) * log(p(1) / p(2)) - gammaln(p(1)) + (2 * p(1) - 1) * log(x) - p(1) * x.^2 / p(2); F = @(x, p) gammainc(p(1) * max(x, 0).^2 / p(2), p(1)); S = @(x, p) gammainc(p(1) * max(x, 0).^2 / p(2), p(1), 'upper'); s = @(x) [mean(x.^2)^2 / var(x.^2), mean(x.^2)];
    case {'rician', 'rice'}, k = 'rician'; t = 'np'; in = 'positive'; f = @(x, p) log(x / p(2)^2) - (x - p(1)).^2 / (2 * p(2)^2) + log(besseli(0, x * p(1) / p(2)^2, 1)); S = @(x, p) el_marcum(p(1) / p(2), max(x, 0) / p(2), 'upper'); F = @(x, p) el_marcum(p(1) / p(2), max(x, 0) / p(2), 'lower'); s = @(x) [mean(x) std(x, 1)];
    case 'beta', t = 'pp'; in = 'unit'; use = 't'; f = @(x, p) (p(1) - 1) * log(x) + (p(2) - 1) * log1p(-x) - betaln(p(1), p(2)); F = @(x, p) betacdf(x, p(1), p(2)); S = @(x, p) betacdf(x, p(1), p(2), 'upper'); s = @(x) max(mean(x) * (1 - mean(x)) / var(x) - 1, 0.1) * [mean(x), 1 - mean(x)];
    case {'rayleigh', 'rayl'}, k = 'rayleigh'; t = 'p'; in = 'nonnegative'; use = 't'; f = @(x, p) log(x / p^2) - x.^2 / (2 * p^2); F = @(x, p) raylcdf(x, p); S = @(x, p) raylcdf(x, p, 'upper'); s = @(x) sqrt(mean(x.^2) / 2);
    case {'halfnormal', 'hn'}, k = 'hn'; t = 'p'; in = 'nonnegative'; use = 't'; f = @(x, p) log(2 / pi) / 2 - log(p) - (x / p).^2 / 2; F = @(x, p) erf(max(x, 0) / (p * sqrt(2))); S = @(x, p) erfc(max(x, 0) / (p * sqrt(2))); s = @(x) sqrt(mean(x.^2));
    case {'poisson', 'poiss'}, k = 'poisson'; t = 'p'; in = 'count'; use = 't'; f = @(x, p) x * log(p) - p - gammaln(x + 1); F = @(x, p) poisscdf(x, p); S = @(x, p) poisscdf(x, p, 'upper'); s = @(x) mean(x) + (mean(x) == 0);
    case {'negativebinomial', 'nbin'}, k = 'nbin'; t = 'pu'; in = 'count'; use = ''; f = @(x, p) gammaln(x + p(1)) - gammaln(p(1)) - gammaln(x + 1) + p(1) * log(p(2)) + x * log1p(-p(2)); s = @(x) el_nbinstart(mean(x), var(x));
    case {'bernoulli', 'binomial', 'bino', 'geometric', 'geo', 'uniform', 'unif', 'discreteuniform', 'unid'}
      n = {'bino', 'binomial'; 'geo', 'geometric'; 'unif', 'uniform'; 'discreteuniform', 'unid'}; j = find(strcmp(k, n(:, 1))); if ~isempty(j), k = n{j, 2}; end, in = struct('bernoulli', 'bit', 'binomial', 'count', 'geometric', 'count', 'uniform', 'real', 'unid', 'positive count').(k); t = ''; f = []; s = []; use = '';
    otherwise, error('Eigenkleid:mle:UnsupportedForm', 'mle: the distribution ''%s'' is not supported', char(name));
  end
  if any(strcmp(k, {'burr'})), use = 'rs'; end, d = struct('name', k, 'kinds', t, 'values', in, 'use', use); d.f = f; d.F = F; d.S = S; d.s = s;
end
function y = el_logisticpdf(z), y = -abs(z) - 2 * log1p(exp(-abs(z))); end
function y = el_gevpdf(x, p), z = (x - p(3)) / p(2); if abs(p(1)) < 1e-9, y = -log(p(2)) - z - exp(-z); return; end, u = 1 + p(1) * z; y = -Inf(size(x)); k = u > 0; y(k) = -log(p(2)) - (1 + 1 / p(1)) * log(u(k)) - u(k).^(-1 / p(1)); end
function y = el_gptail(x, p), z = max(x, 0) / p(2); if abs(p(1)) < 1e-9, y = -z; return; end, u = 1 + p(1) * z; y = -Inf(size(x)); k = u > 0; y(k) = -log(u(k)) / p(1); end
function y = el_gppdf(x, p), z = x / p(2); if abs(p(1)) < 1e-9, y = -log(p(2)) - z; return; end, u = 1 + p(1) * z; y = -Inf(size(x)); k = u > 0; y(k) = -log(p(2)) - (1 + 1 / p(1)) * log(u(k)); end
function y = el_igcdf(x, p, up), y = double(up < 0) * ones(size(x)); k = x > 0; a = sqrt(p(2) ./ x(k)); u = a .* (x(k) / p(1) - 1); w = a .* (x(k) / p(1) + 1); y(k) = normcdf(up * u) + up * exp(2 * p(2) / p(1) - w.^2 / 2) .* erfcx(w / sqrt(2)) / 2; end
% The function Q1 of Marcum, as a mixture of incomplete gamma functions with Poisson weights.
function y = el_marcum(a, b, tail), u = a^2 / 2; n = 0:ceil(u + 12 * sqrt(u) + 30); w = exp(n * log(max(u, realmin)) - u - gammaln(n + 1)); y = reshape(arrayfun(@(b) sum(w .* gammainc(b^2 / 2, n + 1, tail)), b), size(b)); end
function p = el_nbinstart(m, v), if v <= m, r = 100 * max(m, 1); else, r = m^2 / (v - m); end, p = [r, r / (r + m)]; end
% Whether the data can be values of the distribution.
function tf = el_mlevalues(x, in)
  switch in, case 'positive', tf = all(x > 0); case 'nonnegative', tf = all(x >= 0); case 'unit', tf = all(x > 0 & x < 1); case 'bit', tf = all(x == 0 | x == 1); case 'count', tf = all(x >= 0 & x == floor(x)); case 'positive count', tf = all(x >= 1 & x == floor(x)); otherwise, tf = all(isfinite(x)); end
end
function [p, ci] = mle(data, varargin)
  if mod(numel(varargin), 2) == 1, varargin = [{'Distribution'} varargin]; end, known = {'Distribution', 'Alpha', 'Frequency', 'NTrials', 'Theta', 'mu', 'Censoring', 'TruncationBounds', 'pdf', 'cdf', 'logpdf', 'logsf', 'nloglf', 'Start', 'LowerBound', 'UpperBound', 'OptimFun', 'Options'};
  o = el_optstruct(varargin, 'mle', known, cell2struct(cell(numel(known), 1), known(:), 1)); a = o.Alpha; if isempty(a), a = 0.05; end, el_mlecheck(isnumeric(a) && isscalar(a) && a > 0 && a < 1, 'alpha must be between 0 and 1');
  el_mlecheck((isnumeric(data) || islogical(data)) && isreal(data) && ismatrix(data) && ~isempty(data), 'the data must be real numbers'); like = data; pairs = size(data, 2) == 2 && size(data, 1) > 1; if ~pairs, el_mlecheck(isvector(data), 'the data must be a vector, or a matrix with two columns for intervals'); data = data(:); end, data = double(data); n = size(data, 1);
  c = zeros(n, 1); if ~isempty(o.Censoring), el_mlecheck(~pairs && numel(o.Censoring) == n && all(ismember(double(o.Censoring(:)), -1:1)), 'the censoring needs -1, 0 or 1 for each value'); c = double(o.Censoring(:)); end
  f = ones(n, 1); if ~isempty(o.Frequency), f = double(o.Frequency(:)); el_mlecheck(numel(f) == n && all(isnan(f) | f >= 0 & f == floor(f)), 'the frequencies must be nonnegative integers, one for each value'); end
  N = o.NTrials; if ~isempty(N), N = double(N(:)); el_mlecheck(isscalar(N) || numel(N) == n, 'there must be one number of trials, or one for each value'); if isscalar(N), N = N * ones(n, 1); end, end
  keep = ~any(isnan(data), 2) & f > 0; i = repelem(find(keep), f(keep)); data = data(i, :); c = c(i); el_mlecheck(~isempty(data), 'there are no values'); if ~isempty(N), N = N(i); end
  b = o.TruncationBounds; el_mlecheck(isempty(b) || isnumeric(b) && numel(b) == 2 && b(1) < b(2), 'the truncation bounds must be two rising numbers'); if ~isempty(b), el_mlecheck(all(data(:) >= b(1) & data(:) <= b(2)), 'the data must be inside the truncation bounds'); end
  own = {o.pdf, o.logpdf, o.nloglf}; own = ~cellfun(@isempty, own);
  if any(own), el_mlecheck(sum(own) == 1 && isempty(o.Distribution), 'one density or one distribution is needed'); [p, ci] = el_mlecustom(data, c, b, o, a, nargout > 1);
  else
    if isempty(o.Distribution), o.Distribution = 'normal'; end, d = el_mlefamily(o.Distribution); el_mlecheck(isempty(N) == ~strcmp(d.name, 'binomial'), 'the number of trials belongs to the binomial distribution, which needs it'); shift = 0;
    if ~isempty(o.Theta), el_mlecheck(strcmp(d.name, 'gp'), 'theta belongs to the generalized Pareto distribution'); shift = o.Theta; end, if ~isempty(o.mu), el_mlecheck(strcmp(d.name, 'hn'), 'mu belongs to the half-normal distribution'); shift = o.mu; end
    if pairs, q = data(:, 1) < data(:, 2); el_mlecheck(all(data(:, 1) <= data(:, 2)), 'the ends of an interval must rise'); if ~any(q), data = data(:, 1); pairs = false; end, end, data = data - shift; if ~isempty(b), b = b - shift; end
    known = data(:); known = known(isfinite(known)); el_mlecheck(el_mlevalues(known, d.values), 'the distribution cannot have these values');
    cut = ~isempty(b); if any(c) || pairs, el_mlecheck(any(d.use == 'c') || any(d.use == 'r') && all(c >= 0) && ~pairs, 'this distribution does not support this censoring'); end, if cut, el_mlecheck(any(d.use == 't') || any(d.use == 's') && ~isempty(o.Start), 'this distribution does not support truncation, or needs start values for it'); end
    if ~any(c) && ~pairs && ~cut, [p, ci] = el_mleexact(data, d, N, a, nargout > 1); else, p = []; ci = []; end
    if isempty(p)
      x = data; if pairs, x = mean(data, 2); x(isinf(data(:, 1))) = data(isinf(data(:, 1)), 2); x(isinf(data(:, 2))) = data(isinf(data(:, 2)), 1); end, s = o.Start; if isempty(s), s = d.s(x); end, el_mlecheck(numel(s) == numel(d.kinds), 'there must be one start value for each parameter');
      [p, ci] = el_mlesolve(@(p) el_mlenll(p, data, c, b, d), double(s(:).'), d.kinds, a, nargout > 1, o.Options);
    end
  end, if isa(like, 'single'), p = single(p); ci = single(ci); end
end
% The negative log likelihood with exact, censored and truncated values.
function v = el_mlenll(p, x, c, b, d)
  if size(x, 2) == 2
    e = x(:, 1) == x(:, 2); v = -sum(d.f(x(e, 1), p)); l = x(~e, 1); u = x(~e, 2); A = zeros(size(l)); B = ones(size(l)); k = ~isinf(l); A(k) = d.F(l(k), p); k = ~isinf(u); B(k) = d.F(u(k), p); w = B - A; k = isinf(u); w(k) = d.S(l(k), p); v = v - sum(log(w));
  else, v = -sum(d.f(x(c == 0), p)); if any(c > 0), v = v - sum(log(d.S(x(c > 0), p))); end, if any(c < 0), v = v - sum(log(d.F(x(c < 0), p))); end, end
  if ~isempty(b), v = v + size(x, 1) * log(d.F(b(2), p) - d.F(b(1), p)); end, if isnan(v) || ~isreal(v), v = Inf; end
end
% The estimates that have a formula or a safe equation, with exact intervals where they exist.
function [p, ci] = el_mleexact(x, d, N, a, wanted)
  n = numel(x); z = [a / 2; 1 - a / 2]; ci = [];
  switch d.name
    case 'normal', [m, s, mi, si] = normfit(x, a); p = [m, std(x, 1)]; ci = [mi si]; case 'lognormal', [m, s, mi, si] = normfit(log(x), a); p = [m, std(log(x), 1)]; ci = [mi si];
    case 'exponential', p = mean(x); ci = p * n ./ [gammaincinv(a / 2, n, 'upper'); gammaincinv(a / 2, n)]; case 'poisson', [p, ci] = poissfit(x, a);
    case {'gamma', 'weibull'}
      if all(x == x(1)), error('Eigenkleid:mle:Numerical', 'mle: the shape has no finite estimate for equal values'); end
      if strcmp(d.name, 'gamma'), [p, ci] = gamfit(x, a); else, p = wblfit(x); if wanted, L = p(2) * log(x / p(1)); u = exp(L); C = inv([n * p(2)^2, -p(2) * sum(u .* L); -p(2) * sum(u .* L), n + sum(u .* L.^2)]); ci = p .* exp([-1; 1] * norminv(1 - a / 2) * sqrt(diag(C)).'); end, end
    case {'bernoulli', 'binomial', 'geometric'}
      if strcmp(d.name, 'geometric'), k = n; m = n + sum(x); elseif strcmp(d.name, 'bernoulli'), k = sum(x); m = n; else, el_mlecheck(all(x <= N), 'a value cannot be above the number of trials'); k = sum(x); m = sum(N); end, p = k / m; ci = [0; 1]; if strcmp(d.name, 'geometric'), if m > k, ci = [betainv(z(1), k, m - k + 1); betainv(z(2), k, m - k)]; else, ci(1) = betainv(z(1), k, 1); end, else, if k > 0, ci(1) = betainv(z(1), k, m - k + 1); end, if k < m, ci(2) = betainv(z(2), k + 1, m - k); end, end
    case 'unid', p = max(x); ci = [p; floor(p / a^(1 / n))]; case 'uniform', p = [min(x) max(x)]; s = (p(2) - p(1)) / a^(1 / n); ci = [p(2) - s, p(2); p(1), p(1) + s];
    case 'rayleigh', q = sum(x.^2); p = sqrt(q / (2 * n)); ci = sqrt(q ./ chi2inv(flip(z), 2 * n)); case 'hn', q = sum(x.^2); p = sqrt(q / n); ci = sqrt(q ./ chi2inv(flip(z), n));
    otherwise, p = [];
  end
end
% Free variables for the parameters by their kinds.
function t = el_mlefree(p, kinds), t = p; k = kinds == 'p'; t(k) = log(p(k)); k = kinds == 'n'; t(k) = sqrt(p(k)); k = kinds == 'u'; t(k) = log(p(k) ./ (1 - p(k))); end
function p = el_mleback(t, kinds), p = t; k = kinds == 'p'; p(k) = exp(t(k)); k = kinds == 'n'; p(k) = max(t(k), 0).^2; k = kinds == 'u'; p(k) = 1 ./ (1 + exp(-t(k))); end
function [p, ci] = el_mlesolve(nll, start, kinds, a, wanted, options)
  % Free variables; the estimate of a parameter that cannot be negative is 0 when that is as good.
  g = @(t) nll(el_mleback(t, kinds)); t = el_mlefree(start, kinds); if ~isfinite(g(t)), error('Eigenkleid:mle:Numerical', 'mle: the likelihood is zero at the start values'); end
  q = optimset('Display', 'off', 'TolX', 1e-8, 'TolFun', 1e-10, 'MaxIter', 2000 * numel(t), 'MaxFunEvals', 4000 * numel(t)); if ~isempty(options), for n = {'MaxIter', 'MaxFunEvals', 'TolX', 'TolFun'}, if isfield(options, n{1}) && ~isempty(options.(n{1})), q.(n{1}) = options.(n{1}); end, end, t = fminsearch(g, t, q); else, for k = 1:2, t = fminsearch(g, t, q); end, t = el_mlenewton(g, t); end
  k = find(kinds == 'n'); if ~isempty(k), u = t; u(k) = 0; if g(u) <= g(t) + 1e-12 * abs(g(t)), t = u; end, end
  p = el_mleback(t, kinds); ci = []; if ~wanted, return; end, [~, H] = el_mlederivatives(g, t); C = pinv(H); s = diag(C).'; s(s < 0) = Inf; s = norminv(1 - a / 2) * sqrt(s); ci = [el_mleback(t - s, kinds); el_mleback(t + s, kinds)];
end
function t = el_mlenewton(g, t)
  v = g(t); for k = 1:20, [d, H] = el_mlederivatives(g, t); [~, bad] = chol(H); if bad || any(isnan(d)), return; end, s = -(H \ d.').'; if max(abs(s)) > 0.1, return; end, w = g(t + s); if ~(w <= v + 1e-12 * abs(v)), return; end, t = t + s; v = w; if max(abs(s)) < 1e-10, return; end, end
end
function [d, H] = el_mlederivatives(g, t)
  n = numel(t); h = 1e-4 * max(abs(t), 1); v = g(t); d = zeros(1, n); H = zeros(n); E = diag(h);
  for i = 1:n, a = g(t + E(i, :)); b = g(t - E(i, :)); d(i) = (a - b) / (2 * h(i)); H(i, i) = (a - 2 * v + b) / h(i)^2; for j = 1:i-1, H(i, j) = (g(t + E(i, :) + E(j, :)) - g(t + E(i, :) - E(j, :)) - g(t - E(i, :) + E(j, :)) + g(t - E(i, :) - E(j, :))) / (4 * h(i) * h(j)); H(j, i) = H(i, j); end, end
end
% A density of the user: a function of the data and the parameters, alone or in a cell array with more arguments.
function [p, ci] = el_mlecustom(x, c, b, o, a, wanted)
  el_mlecheck(~isempty(o.Start) && isnumeric(o.Start), 'a density of the user needs start values'); s = double(o.Start(:).'); n = numel(s); cut = ~isempty(b);
  if ~isempty(o.nloglf), f = el_mlehandle(o.nloglf); w = ones(size(x, 1), 1); if cut, nll = @(p) f(p, x, c, w, b); else, nll = @(p) f(p, x, c, w); end
  else
    if ~isempty(o.pdf), el_mlecheck(~any(c) && ~cut || ~isempty(o.cdf), 'censored or truncated data needs the distribution function too'); q = el_mlehandle(o.pdf); d.f = @(x, p) log(el_mlecall(q, x, p)); if ~isempty(o.cdf), r = el_mlehandle(o.cdf); d.F = @(x, p) el_mlecall(r, x, p); d.S = @(x, p) 1 - el_mlecall(r, x, p); end
    else, el_mlecheck(~any(c) && ~cut || ~isempty(o.logsf), 'censored or truncated data needs the survivor function too'); q = el_mlehandle(o.logpdf); d.f = @(x, p) el_mlecall(q, x, p); if ~isempty(o.logsf), r = el_mlehandle(o.logsf); d.S = @(x, p) exp(el_mlecall(r, x, p)); d.F = @(x, p) -expm1(el_mlecall(r, x, p)); end, end
    nll = @(p) el_mlenll(p, x, c, b, d);
  end
  l = -Inf(1, n); u = Inf(1, n); if ~isempty(o.LowerBound), l(:) = double(o.LowerBound(:).'); end, if ~isempty(o.UpperBound), u(:) = double(o.UpperBound(:).'); end, el_mlecheck(all(l < u) && all(s > l & s < u), 'the start values must be between the bounds');
  g = @(t) el_finite(nll(el_mlebox(t, l, u))); p = el_mlesolve(g, el_mleunbox(s, l, u), repmat('r', 1, n), a, false, o.Options); p = el_mlebox(p, l, u); ci = []; if wanted, [~, H] = el_mlederivatives(@(q) el_finite(nll(q)), p); v = diag(pinv(H)).'; v(v < 0) = Inf; ci = p + [-1; 1] * norminv(1 - a / 2) * sqrt(v); end
end
function f = el_mlehandle(f), if iscell(f), g = f{1}; e = f(2:end); f = @(varargin) g(varargin{:}, e{:}); end, el_mlecheck(isa(f, 'function_handle'), 'a density must be a function handle'); end
function y = el_mlecall(f, x, p), q = num2cell(p); y = f(x, q{:}); end
function v = el_finite(v), if ~isscalar(v) || isnan(v) || ~isreal(v), v = Inf; end, end
function p = el_mlebox(t, l, u), p = t; k = isfinite(l) & isfinite(u); p(k) = l(k) + (u(k) - l(k)) ./ (1 + exp(-t(k))); k = isfinite(l) & isinf(u); p(k) = l(k) + exp(t(k)); k = isinf(l) & isfinite(u); p(k) = u(k) - exp(t(k)); end
function t = el_mleunbox(p, l, u), t = p; k = isfinite(l) & isfinite(u); t(k) = log((p(k) - l(k)) ./ (u(k) - p(k))); k = isfinite(l) & isinf(u); t(k) = log(p(k) - l(k)); k = isinf(l) & isfinite(u); t(k) = log(u(k) - p(k)); end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif
