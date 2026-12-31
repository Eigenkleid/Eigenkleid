// EigenKleid: probability distributions, estimates and tests of hypotheses, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryDistributions_H
#define EigenKleid_LibraryDistributions_H

namespace EigenKleid {
namespace internal {

static constexpr const char distributionFunctions[] = R"EL(
% ---- probability distributions ----
% The arguments get one size; a missing one takes its default. NaN and invalid parameters give NaN.
function varargout = el_distargs(name, a, defaults)
  n = numel(defaults); el_check(numel(a) <= n, name, 'there are too many arguments'); for j = numel(a)+1:n, el_check(~isempty(defaults{j}), name, 'there are not enough arguments'); a{j} = defaults{j}; end, s = 0; one = false;
  for j = 1:n, el_check((isnumeric(a{j}) || islogical(a{j})) && isreal(a{j}), name, 'the arguments must be real numbers'); one = one || isa(a{j}, 'single'); a{j} = double(full(a{j})); s = s + zeros(size(a{j})); end, for j = 1:n, a{j} = a{j} + s; end
  if one, a = cellfun(@single, a, 'UniformOutput', false); end, varargout = a;
end
function [a, up] = el_uppertail(a), up = ~isempty(a) && (ischar(a{end}) || isstring(a{end})); if up, el_check(any(strcmpi(char(a{end}), {'upper', 'lower'})), 'cdf', 'the only option is ''upper'''); up = strcmpi(char(a{end}), 'upper'); a(end) = []; end, end
function y = el_bad(y, varargin), for j = 1:numel(varargin), y(varargin{j}) = NaN; end, end
function v = el_tail(up), if up, v = 'upper'; else, v = 'lower'; end, end
% x * log(x / m) + m - x without cancellation, and the error of Stirling's formula for log(n!). Ref: Loader, Fast and Accurate Computation of Binomial Probabilities (2000).
function d = el_deviance(x, m)
  d = x .* log(x ./ m) + m - x; d(x == 0) = m(x == 0); k = abs(x - m) < 0.1 * (x + m); v = (x(k) - m(k)) ./ (x(k) + m(k)); s = (x(k) - m(k)) .* v; e = 2 * x(k) .* v; for j = 1:12, e = e .* v.^2; s = s + e / (2 * j + 1); end, d(k) = s;
end
function s = el_stirling(n), s = gammaln(n + 1) - (n + 0.5) .* log(n) + n - log(2 * pi) / 2; k = n > 15; m = n(k); q = 1 ./ m.^2; s(k) = (1/12 - (1/360 - (1/1260 - (1/1680 - (1/1188 - 691/360360 * q) .* q) .* q) .* q) .* q) ./ m; end
function y = el_poisson(x, m)
  y = exp(-el_stirling(x) - el_deviance(x, m)) ./ sqrt(2 * pi * x); k = x == 0; y(k) = exp(-m(k)); k = x > 0 & x < 1; y(k) = exp(x(k) .* log(m(k)) - m(k) - gammaln(x(k) + 1)); y(x < 0 | m == 0 & x > 0 | isinf(x)) = 0; y(m == 0 & x == 0) = 1;
end
function y = el_binomial(x, n, p, q)
  r = n - x; y = exp(el_stirling(n) - el_stirling(x) - el_stirling(r) - el_deviance(x, n .* p) - el_deviance(r, n .* q)) .* sqrt(n ./ (2 * pi * x .* r)); k = x == 0; y(k) = exp(n(k) .* log1p(-p(k))); y(k & p > 0.5) = q(k & p > 0.5).^n(k & p > 0.5); k = r == 0; y(k) = p(k).^n(k); y(x < 0 | r < 0) = 0; y(p == 0) = x(p == 0) == 0; y(q == 0) = r(q == 0) == 0;
end
% The smallest whole number with F(x) >= p, by bisection. The small tolerance hides the rounding errors of F.
function x = el_wholequantile(p, F, top)
  x = NaN(size(p)); lo = -ones(size(p)); hi = ones(size(p)); q = p .* (1 - 64 * eps); k = p >= 0 & p < 1 & ~isnan(F(hi)); for j = 1:1050, w = k & F(hi) < q; if ~any(w(:)), break; end, lo(w) = hi(w); hi(w) = 2 * hi(w); end
  while true, w = k & hi - lo > 1; if ~any(w(:)), break; end, m = floor((lo + hi) / 2); up = F(m) >= q; hi(w & up) = m(w & up); lo(w & ~up) = m(w & ~up); end, x(k) = hi(k); k = p == 1 & ~isnan(F(zeros(size(p)))); x(k) = top(k);
end
function s = el_randsize(name, a, n)
  p = zeros(size(a{1})); for j = 2:n, p = p + zeros(size(a{j})); end, q = a(n+1:end); if isempty(q), s = size(p); elseif isscalar(q), s = q{1}; if isscalar(s), s = [s s]; end, else, s = [q{:}]; end, el_check(isscalar(p) || isequal(size(p), s), name, 'the size does not belong to the parameters');
end
function y = normpdf(varargin), [x, m, s] = el_distargs('normpdf', varargin, {[], 0, 1}); k = isnan(x) | isnan(m) | isnan(s) | s <= 0; x(k) = 0; m(k) = 1; s(k) = 1; y = exp(-((x - m) ./ s).^2 / 2) ./ (sqrt(2 * pi) * s); y = el_bad(y, k); end
function y = normcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, m, s] = el_distargs('normcdf', varargin, {[], 0, 1}); k = isnan(x) | isnan(m) | isnan(s) | s <= 0; x(k) = 0; m(k) = 1; s(k) = 1; y = (x - m) ./ s; if up, y = -y; end, y = erfc(-y / sqrt(2)) / 2; y = el_bad(y, k); end
function y = norminv(varargin), [p, m, s] = el_distargs('norminv', varargin, {[], 0, 1}); k = isnan(p) | p < 0 | p > 1 | isnan(m) | isnan(s) | s <= 0; p(k) = 0.5; m(k) = 1; s(k) = 1; y = m - sqrt(2) * s .* erfcinv(2 * p); y = el_bad(y, k); end
function y = normrnd(varargin), el_check(nargin >= 2, 'normrnd', 'there are not enough parameters'); z = el_randsize('normrnd', varargin, 2); [m, s] = el_distargs('normrnd', varargin(1:2), {0, 1}); y = m + s .* randn(z); y = el_bad(y, (isnan(m) | isnan(s) | s <= 0) & true(z)); end
function y = tpdf(varargin), [x, v] = el_distargs('tpdf', varargin, {[], []}); k = isnan(x) | isnan(v) | v <= 0; x(k) = 0; v(k) = 1; h = v / 2; y = exp(h .* log1p(0.5 ./ h) - 0.5 + el_stirling(h + 0.5) - el_stirling(h) - (h + 0.5) .* log1p(x.^2 ./ v)) / sqrt(2 * pi); i = v > 1e15; y(i) = exp(-x(i).^2 / 2) / sqrt(2 * pi); y = el_bad(y, k); end
function y = tcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, v] = el_distargs('tcdf', varargin, {[], []}); k = isnan(x) | isnan(v) | v <= 0; x(k) = 0; v(k) = 1; if up, x = -x; end, w = x.^2; i = w < v; b = zeros(size(x)); b(i) = betainc(w(i) ./ (v(i) + w(i)), 0.5, v(i) / 2, 'upper') / 2; i = ~i & isfinite(v) & isfinite(w); b(i) = betainc(v(i) ./ (v(i) + w(i)), v(i) / 2, 0.5) / 2; y = b; y(x > 0) = 1 - b(x > 0); i = v > 1e15; y(i) = normcdf(x(i)); y = el_bad(y, k); end
function y = tinv(varargin), [p, v] = el_distargs('tinv', varargin, {[], []}); k = isnan(p) | p < 0 | p > 1 | isnan(v) | v <= 0; p(k) = 0.5; v(k) = 1; h = 2 * min(p, 1 - p); y = zeros(size(p)); i = h > 0.5 & h < 1; w = betaincinv(1 - h(i), 0.5, v(i) / 2); y(i) = sqrt(v(i) .* w ./ (1 - w)); i = h <= 0.5 & h > 0; w = betaincinv(h(i), v(i) / 2, 0.5); y(i) = sqrt(v(i) .* (1 - w) ./ w); y(h == 0) = inf; y(p < 0.5) = -y(p < 0.5); i = v > 1e15; y(i) = norminv(p(i)); y = el_bad(y, k); end
function y = trnd(varargin), el_check(nargin >= 1, 'trnd', 'there are not enough parameters'); z = el_randsize('trnd', varargin, 1); [v] = el_distargs('trnd', varargin(1:1), {[]}); y = randn(z) ./ sqrt(el_gammarnd(v / 2 + zeros(z)) ./ (v / 2)); y = el_bad(y, (isnan(v) | v <= 0) & true(z)); end
function y = chi2pdf(varargin), [x, v] = el_distargs('chi2pdf', varargin, {[], []}); k = isnan(x) | isnan(v) | v <= 0; x(k) = 0; v(k) = 1; y = gampdf(x, v / 2, 2); y = el_bad(y, k); end
function y = chi2cdf(varargin), [varargin, up] = el_uppertail(varargin); [x, v] = el_distargs('chi2cdf', varargin, {[], []}); k = isnan(x) | isnan(v) | v <= 0; x(k) = 0; v(k) = 1; y = gamcdf(x, v / 2, 2, el_tail(up)); y = el_bad(y, k); end
function y = chi2inv(varargin), [p, v] = el_distargs('chi2inv', varargin, {[], []}); k = isnan(p) | p < 0 | p > 1 | isnan(v) | v <= 0; p(k) = 0.5; v(k) = 1; y = 2 * gammaincinv(p, v / 2); y = el_bad(y, k); end
function y = chi2rnd(varargin), el_check(nargin >= 1, 'chi2rnd', 'there are not enough parameters'); z = el_randsize('chi2rnd', varargin, 1); [v] = el_distargs('chi2rnd', varargin(1:1), {[]}); y = 2 * el_gammarnd(v / 2 + zeros(z)); y = el_bad(y, (isnan(v) | v <= 0) & true(z)); end
function y = gampdf(varargin), [x, a, b] = el_distargs('gampdf', varargin, {[], [], 1}); k = isnan(x) | isnan(a) | isnan(b) | a <= 0 | b <= 0; x(k) = 0; a(k) = 1; b(k) = 1; x = x ./ b; y = zeros(size(x)); i = a >= 1; y(i) = el_poisson(a(i) - 1, x(i)); i = a < 1 & x > 0; y(i) = el_poisson(a(i), x(i)) .* a(i) ./ x(i); y(x == 0 & a < 1) = inf; y(x < 0) = 0; y = y ./ b; y = el_bad(y, k); end
function y = gamcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, a, b] = el_distargs('gamcdf', varargin, {[], [], 1}); k = isnan(x) | isnan(a) | isnan(b) | a <= 0 | b <= 0; x(k) = 0; a(k) = 1; b(k) = 1; y = reshape(gammainc(max(x(:) ./ b(:), 0), a(:), el_tail(up)), size(x)); y = el_bad(y, k); end
function y = gaminv(varargin), [p, a, b] = el_distargs('gaminv', varargin, {[], [], 1}); k = isnan(p) | p < 0 | p > 1 | isnan(a) | isnan(b) | a <= 0 | b <= 0; p(k) = 0.5; a(k) = 1; b(k) = 1; y = b .* gammaincinv(p, a); y = el_bad(y, k); end
function y = gamrnd(varargin), el_check(nargin >= 2, 'gamrnd', 'there are not enough parameters'); z = el_randsize('gamrnd', varargin, 2); [a, b] = el_distargs('gamrnd', varargin(1:2), {[], 1}); y = b .* el_gammarnd(a + zeros(z)); y = el_bad(y, (isnan(a) | isnan(b) | a <= 0 | b <= 0) & true(z)); end
function y = betapdf(varargin), [x, a, b] = el_distargs('betapdf', varargin, {[], [], []}); k = isnan(x) | isnan(a) | isnan(b) | a <= 0 | b <= 0; x(k) = 0; a(k) = 1; b(k) = 1; y = zeros(size(x)); in = x > 0 & x < 1; i = in & a >= 1 & b >= 1; y(i) = (a(i) + b(i) - 1) .* el_binomial(a(i) - 1, a(i) + b(i) - 2, x(i), 1 - x(i)); i = in & ~i; y(i) = exp((a(i) - 1) .* log(x(i)) + (b(i) - 1) .* log1p(-x(i)) - betaln(a(i), b(i))); y(x == 0 & a < 1 | x == 1 & b < 1) = inf; i = x == 0 & a == 1; y(i) = b(i); i = x == 1 & b == 1; y(i) = a(i); y = el_bad(y, k); end
function y = betacdf(varargin), [varargin, up] = el_uppertail(varargin); [x, a, b] = el_distargs('betacdf', varargin, {[], [], []}); k = isnan(x) | isnan(a) | isnan(b) | a <= 0 | b <= 0; x(k) = 0; a(k) = 1; b(k) = 1; y = reshape(betainc(min(max(x(:), 0), 1), a(:), b(:), el_tail(up)), size(x)); y = el_bad(y, k); end
function y = betainv(varargin), [p, a, b] = el_distargs('betainv', varargin, {[], [], []}); k = isnan(p) | p < 0 | p > 1 | isnan(a) | isnan(b) | a <= 0 | b <= 0; p(k) = 0.5; a(k) = 1; b(k) = 1; y = betaincinv(p, a, b); y = el_bad(y, k); end
function y = betarnd(varargin), el_check(nargin >= 2, 'betarnd', 'there are not enough parameters'); z = el_randsize('betarnd', varargin, 2); [a, b] = el_distargs('betarnd', varargin(1:2), {[], []}); y = el_betarnd(a + zeros(z), b + zeros(z)); y = el_bad(y, (isnan(a) | isnan(b) | a <= 0 | b <= 0) & true(z)); end
function y = fpdf(varargin), [x, v, w] = el_distargs('fpdf', varargin, {[], [], []}); k = isnan(x) | isnan(v) | isnan(w) | v <= 0 | w <= 0; x(k) = 0; v(k) = 1; w(k) = 1; y = zeros(size(x)); i = x > 0; q = v .* x ./ (w + v .* x); y(i) = betapdf(q(i), v(i) / 2, w(i) / 2) .* (v(i) ./ w(i)) .* (w(i) ./ (w(i) + v(i) .* x(i))).^2; y(x == 0 & v < 2) = inf; y(x == 0 & v == 2) = 1; y = el_bad(y, k); end
function y = fcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, v, w] = el_distargs('fcdf', varargin, {[], [], []}); k = isnan(x) | isnan(v) | isnan(w) | v <= 0 | w <= 0; x(k) = 0; v(k) = 1; w(k) = 1; x = max(x, 0); q = v .* x; y = betacdf(w ./ (w + q), w / 2, v / 2, el_tail(~up)); i = q < w; if up, s = 'upper'; else, s = 'lower'; end, y(i) = betacdf(q(i) ./ (w(i) + q(i)), v(i) / 2, w(i) / 2, s); y(isinf(x)) = ~up; y = el_bad(y, k); end
function y = finv(varargin), [p, v, w] = el_distargs('finv', varargin, {[], [], []}); k = isnan(p) | p < 0 | p > 1 | isnan(v) | isnan(w) | v <= 0 | w <= 0; p(k) = 0.5; v(k) = 1; w(k) = 1; q = betaincinv(p, v / 2, w / 2); y = q ./ (1 - q); i = q > 0.5; r = betaincinv(p(i), w(i) / 2, v(i) / 2, 'upper'); y(i) = (1 - r) ./ r; y = y .* w ./ v; y = el_bad(y, k); end
function y = frnd(varargin), el_check(nargin >= 2, 'frnd', 'there are not enough parameters'); z = el_randsize('frnd', varargin, 2); [v, w] = el_distargs('frnd', varargin(1:2), {[], []}); y = (el_gammarnd(v / 2 + zeros(z)) ./ v) ./ (el_gammarnd(w / 2 + zeros(z)) ./ w); y = el_bad(y, (isnan(v) | isnan(w) | v <= 0 | w <= 0) & true(z)); end
function y = exppdf(varargin), [x, m] = el_distargs('exppdf', varargin, {[], 1}); k = isnan(x) | isnan(m) | m <= 0; x(k) = 0; m(k) = 1; y = exp(-x ./ m) ./ m; y(x < 0) = 0; y = el_bad(y, k); end
function y = expcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, m] = el_distargs('expcdf', varargin, {[], 1}); k = isnan(x) | isnan(m) | m <= 0; x(k) = 0; m(k) = 1; x = max(x, 0); if up, y = exp(-x ./ m); else, y = -expm1(-x ./ m); end, y = el_bad(y, k); end
function y = expinv(varargin), [p, m] = el_distargs('expinv', varargin, {[], 1}); k = isnan(p) | p < 0 | p > 1 | isnan(m) | m <= 0; p(k) = 0.5; m(k) = 1; y = -m .* log1p(-p); y = el_bad(y, k); end
function y = exprnd(varargin), el_check(nargin >= 1, 'exprnd', 'there are not enough parameters'); z = el_randsize('exprnd', varargin, 1); [m] = el_distargs('exprnd', varargin(1:1), {1}); y = -m .* log(rand(z)); y = el_bad(y, (isnan(m) | m <= 0) & true(z)); end
function y = unifpdf(varargin), [x, a, b] = el_distargs('unifpdf', varargin, {[], 0, 1}); k = isnan(x) | isnan(a) | isnan(b) | a >= b; x(k) = 0; a(k) = 1; b(k) = 1; y = (x >= a & x <= b) ./ (b - a); y = el_bad(y, k); end
function y = unifcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, a, b] = el_distargs('unifcdf', varargin, {[], 0, 1}); k = isnan(x) | isnan(a) | isnan(b) | a >= b; x(k) = 0; a(k) = 1; b(k) = 1; y = min(max((x - a) ./ (b - a), 0), 1); if up, y = min(max((b - x) ./ (b - a), 0), 1); end, y = el_bad(y, k); end
function y = unifinv(varargin), [p, a, b] = el_distargs('unifinv', varargin, {[], 0, 1}); k = isnan(p) | p < 0 | p > 1 | isnan(a) | isnan(b) | a >= b; p(k) = 0.5; a(k) = 1; b(k) = 1; y = a + p .* (b - a); y = el_bad(y, k); end
function y = unifrnd(varargin), el_check(nargin >= 2, 'unifrnd', 'there are not enough parameters'); z = el_randsize('unifrnd', varargin, 2); [a, b] = el_distargs('unifrnd', varargin(1:2), {0, 1}); y = a + rand(z) .* (b - a); y = el_bad(y, (isnan(a) | isnan(b) | a >= b) & true(z)); end
function y = lognpdf(varargin), [x, m, s] = el_distargs('lognpdf', varargin, {[], 0, 1}); k = isnan(x) | isnan(m) | isnan(s) | s <= 0; x(k) = 0; m(k) = 1; s(k) = 1; y = zeros(size(x)); i = x > 0; y(i) = normpdf(log(x(i)), m(i), s(i)) ./ x(i); y = el_bad(y, k); end
function y = logncdf(varargin), [varargin, up] = el_uppertail(varargin); [x, m, s] = el_distargs('logncdf', varargin, {[], 0, 1}); k = isnan(x) | isnan(m) | isnan(s) | s <= 0; x(k) = 0; m(k) = 1; s(k) = 1; y = (log(max(x, 0)) - m) ./ s; if up, y = -y; end, y = erfc(-y / sqrt(2)) / 2; y = el_bad(y, k); end
function y = logninv(varargin), [p, m, s] = el_distargs('logninv', varargin, {[], 0, 1}); k = isnan(p) | p < 0 | p > 1 | isnan(m) | isnan(s) | s <= 0; p(k) = 0.5; m(k) = 1; s(k) = 1; y = exp(norminv(p, m, s)); y = el_bad(y, k); end
function y = lognrnd(varargin), el_check(nargin >= 2, 'lognrnd', 'there are not enough parameters'); z = el_randsize('lognrnd', varargin, 2); [m, s] = el_distargs('lognrnd', varargin(1:2), {0, 1}); y = exp(m + s .* randn(z)); y = el_bad(y, (isnan(m) | isnan(s) | s <= 0) & true(z)); end
function y = wblpdf(varargin), [x, a, b] = el_distargs('wblpdf', varargin, {[], 1, 1}); k = isnan(x) | isnan(a) | isnan(b) | a <= 0 | b <= 0; x(k) = 0; a(k) = 1; b(k) = 1; w = max(x, 0) ./ a; y = b ./ a .* w.^(b - 1) .* exp(-w.^b); y(x < 0) = 0; y = el_bad(y, k); end
function y = wblcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, a, b] = el_distargs('wblcdf', varargin, {[], 1, 1}); k = isnan(x) | isnan(a) | isnan(b) | a <= 0 | b <= 0; x(k) = 0; a(k) = 1; b(k) = 1; w = (max(x, 0) ./ a).^b; if up, y = exp(-w); else, y = -expm1(-w); end, y = el_bad(y, k); end
function y = wblinv(varargin), [p, a, b] = el_distargs('wblinv', varargin, {[], 1, 1}); k = isnan(p) | p < 0 | p > 1 | isnan(a) | isnan(b) | a <= 0 | b <= 0; p(k) = 0.5; a(k) = 1; b(k) = 1; y = a .* (-log1p(-p)).^(1 ./ b); y = el_bad(y, k); end
function y = wblrnd(varargin), el_check(nargin >= 2, 'wblrnd', 'there are not enough parameters'); z = el_randsize('wblrnd', varargin, 2); [a, b] = el_distargs('wblrnd', varargin(1:2), {1, 1}); y = a .* (-log(rand(z))).^(1 ./ b); y = el_bad(y, (isnan(a) | isnan(b) | a <= 0 | b <= 0) & true(z)); end
function y = raylpdf(varargin), [x, b] = el_distargs('raylpdf', varargin, {[], 1}); k = isnan(x) | isnan(b) | b <= 0; x(k) = 0; b(k) = 1; y = x ./ b.^2 .* exp(-(x ./ b).^2 / 2); y(x < 0) = 0; y = el_bad(y, k); end
function y = raylcdf(varargin), [varargin, up] = el_uppertail(varargin); [x, b] = el_distargs('raylcdf', varargin, {[], 1}); k = isnan(x) | isnan(b) | b <= 0; x(k) = 0; b(k) = 1; w = (max(x, 0) ./ b).^2 / 2; if up, y = exp(-w); else, y = -expm1(-w); end, y = el_bad(y, k); end
function y = raylinv(varargin), [p, b] = el_distargs('raylinv', varargin, {[], 1}); k = isnan(p) | p < 0 | p > 1 | isnan(b) | b <= 0; p(k) = 0.5; b(k) = 1; y = b .* sqrt(-2 * log1p(-p)); y = el_bad(y, k); end
function y = raylrnd(varargin), el_check(nargin >= 1, 'raylrnd', 'there are not enough parameters'); z = el_randsize('raylrnd', varargin, 1); [b] = el_distargs('raylrnd', varargin(1:1), {1}); y = b .* sqrt(-2 * log(rand(z))); y = el_bad(y, (isnan(b) | b <= 0) & true(z)); end
function y = binopdf(varargin), [x, n, q] = el_distargs('binopdf', varargin, {[], [], []}); k = isnan(x) | isnan(n) | isnan(q) | n < 0 | n ~= floor(n) | q < 0 | q > 1; x(k) = 0; n(k) = 1; q(k) = 1; y = zeros(size(x)); i = x >= 0 & x <= n & x == floor(x); y(i) = el_binomial(x(i), n(i), q(i), 1 - q(i)); y = el_bad(y, k); end
function y = binocdf(varargin), [varargin, up] = el_uppertail(varargin); [x, n, q] = el_distargs('binocdf', varargin, {[], [], []}); k = isnan(x) | isnan(n) | isnan(q) | n < 0 | n ~= floor(n) | q < 0 | q > 1; x(k) = 0; n(k) = 1; q(k) = 1; x = floor(x); y = double(x >= n); if up, y = 1 - y; end, y(x < 0) = up; i = x >= 0 & x < n; y(i) = betainc(q(i), x(i) + 1, n(i) - x(i), el_tail(~up)); y = el_bad(y, k); end
function y = binoinv(varargin), [p, n, q] = el_distargs('binoinv', varargin, {[], [], []}); k = isnan(p) | p < 0 | p > 1 | isnan(n) | isnan(q) | n < 0 | n ~= floor(n) | q < 0 | q > 1; p(k) = 0.5; n(k) = 1; q(k) = 1; y = el_wholequantile(p, @(k) binocdf(min(k, n), n, q), n); y = el_bad(y, k); end
function y = binornd(varargin), el_check(nargin >= 2, 'binornd', 'there are not enough parameters'); z = el_randsize('binornd', varargin, 2); [n, q] = el_distargs('binornd', varargin(1:2), {[], []}); y = binoinv(rand(z), n, q); y = el_bad(y, (isnan(n) | isnan(q) | n < 0 | n ~= floor(n) | q < 0 | q > 1) & true(z)); end
function y = poisspdf(varargin), [x, m] = el_distargs('poisspdf', varargin, {[], []}); k = isnan(x) | isnan(m) | m < 0; x(k) = 0; m(k) = 1; y = zeros(size(x)); i = x >= 0 & x == floor(x); y(i) = el_poisson(x(i), m(i)); y = el_bad(y, k); end
function y = poisscdf(varargin), [varargin, up] = el_uppertail(varargin); [x, m] = el_distargs('poisscdf', varargin, {[], []}); k = isnan(x) | isnan(m) | m < 0; x(k) = 0; m(k) = 1; x = floor(x); y = zeros(size(x)); if up, y = y + 1; end, i = x >= 0; y(i) = gammainc(m(i), x(i) + 1, el_tail(~up)); y(x == inf) = ~up; y = el_bad(y, k); end
function y = poissinv(varargin), [p, m] = el_distargs('poissinv', varargin, {[], []}); k = isnan(p) | p < 0 | p > 1 | isnan(m) | m < 0; p(k) = 0.5; m(k) = 1; y = el_wholequantile(p, @(k) poisscdf(k, m), inf(size(p))); y = el_bad(y, k); end
function y = poissrnd(varargin), el_check(nargin >= 1, 'poissrnd', 'there are not enough parameters'); z = el_randsize('poissrnd', varargin, 1); [m] = el_distargs('poissrnd', varargin(1:1), {[]}); y = poissinv(rand(z), m); y = el_bad(y, (isnan(m) | m < 0) & true(z)); end
% Successes x among n draws without replacement from m items, k of which are successes.
function y = hygepdf(varargin)
  [x, m, k, n] = el_distargs('hygepdf', varargin, {[], [], [], []}); [ok, m, k, n] = el_hygecheck(m, k, n); y = zeros(size(x)); i = ok & x >= max(0, n - m + k) & x <= min(k, n) & x == floor(x); y(i & (n == m | n == 0)) = 1; i = i & n < m & n > 0;
  x = x(i); m = m(i); k = k(i); n = n(i); p = n ./ m; q = (m - n) ./ m; y(i) = el_binomial(x, k, p, q) .* el_binomial(n - x, m - k, p, q) ./ el_binomial(n, m, p, q); y = el_bad(y, ~ok | isnan(varargin{1} + y));
end
function y = hygecdf(varargin)
  upper = numel(varargin) > 1 && (ischar(varargin{end}) || isstring(varargin{end})); if upper, el_check(strcmpi(varargin{end}, 'upper'), 'hygecdf', 'the only option is upper'); varargin(end) = []; end
  [x, m, k, n] = el_distargs('hygecdf', varargin, {[], [], [], []}); [ok, m, k, n] = el_hygecheck(m, k, n); y = zeros(size(x));
  for j = 1:numel(x), if ~ok(j) || isnan(x(j)), continue; end, lo = max(0, n(j) - m(j) + k(j)); hi = min(k(j), n(j)); q = floor(x(j)); if upper, s = max(q + 1, lo):hi; else, s = lo:min(q, hi); end, if ~isempty(s), y(j) = min(sum(hygepdf(s, m(j), k(j), n(j))), 1); end, end, y = el_bad(y, ~ok | isnan(x));
end
function x = hygeinv(varargin)
  [p, m, k, n] = el_distargs('hygeinv', varargin, {[], [], [], []}); [ok, m, k, n] = el_hygecheck(m, k, n); ok = ok & p >= 0 & p <= 1; x = zeros(size(p));
  if ~isempty(p) && all(ok(:)) && all(m(:) == m(1) & k(:) == k(1) & n(:) == n(1))  % one table for all values
    s = max(0, n(1) - m(1) + k(1)):min(k(1), n(1)); c = [-Inf, cumsum(hygepdf(s, m(1), k(1), n(1)))]; c(end) = 2; i = discretize(p(:) - 10 * eps, [c(1:end-1), Inf]); up = c(i).' == p(:) - 10 * eps & i > 1; i(up) = i(up) - 1; i(p == 1) = numel(s); x(:) = s(i); return;
  end
  for j = 1:numel(p), if ~ok(j), continue; end, s = max(0, n(j) - m(j) + k(j)):min(k(j), n(j)); c = cumsum(hygepdf(s, m(j), k(j), n(j))); i = find(c >= p(j) - 10 * eps, 1); if isempty(i) || p(j) == 1, i = numel(s); end, x(j) = s(i); end, x = el_bad(x, ~ok);
end
function r = hygernd(varargin), el_check(nargin >= 3, 'hygernd', 'there are not enough parameters'); z = el_randsize('hygernd', varargin, 3); r = hygeinv(rand(z), varargin{1:3}); end
function [e, v] = hygestat(m, k, n)
  [~, m, k, n] = el_distargs('hygestat', {0, m, k, n}, {[], [], [], []}); [ok, m, k, n] = el_hygecheck(m, k, n); q = k ./ m; e = el_bad(n .* q, ~ok); v = el_bad(n .* q .* (1 - q) .* (m - n) ./ max(m - 1, 1), ~ok);
end
function [ok, m, k, n] = el_hygecheck(m, k, n)
  ok = m > 0 & k >= 0 & n >= 0 & k <= m & n <= m & m == floor(m) & k == floor(k) & n == floor(n); m(~ok) = 1; k(~ok) = 0; n(~ok) = 0;
end
function y = geopdf(varargin), [x, q] = el_distargs('geopdf', varargin, {[], []}); k = isnan(x) | isnan(q) | q <= 0 | q > 1; x(k) = 0; q(k) = 1; y = q .* (1 - q).^x; y(x < 0 | x ~= floor(x)) = 0; y = el_bad(y, k); end
function y = geocdf(varargin), [varargin, up] = el_uppertail(varargin); [x, q] = el_distargs('geocdf', varargin, {[], []}); k = isnan(x) | isnan(q) | q <= 0 | q > 1; x(k) = 0; q(k) = 1; x = max(floor(x), -1); y = (x + 1) .* log1p(-q); y(x == -1) = 0; if up, y = exp(y); else, y = -expm1(y); end, y = el_bad(y, k); end
function y = geoinv(varargin), [p, q] = el_distargs('geoinv', varargin, {[], []}); k = isnan(p) | p < 0 | p > 1 | isnan(q) | q <= 0 | q > 1; p(k) = 0.5; q(k) = 1; y = max(ceil(log1p(-p) ./ log1p(-q) * (1 - 8 * eps)) - 1, 0); y = el_bad(y, k); end
function y = geornd(varargin), el_check(nargin >= 1, 'geornd', 'there are not enough parameters'); z = el_randsize('geornd', varargin, 1); [q] = el_distargs('geornd', varargin(1:1), {[]}); y = geoinv(rand(z), q); y = el_bad(y, (isnan(q) | q <= 0 | q > 1) & true(z)); end
function y = nbinpdf(varargin), [x, r, q] = el_distargs('nbinpdf', varargin, {[], [], []}); k = isnan(x) | isnan(r) | isnan(q) | r <= 0 | q <= 0 | q > 1; x(k) = 0; r(k) = 1; q(k) = 1; y = zeros(size(x)); i = x >= 0 & x == floor(x); y(i) = r(i) ./ (r(i) + x(i)) .* el_binomial(r(i), r(i) + x(i), q(i), 1 - q(i)); y = el_bad(y, k); end
function y = nbincdf(varargin), [varargin, up] = el_uppertail(varargin); [x, r, q] = el_distargs('nbincdf', varargin, {[], [], []}); k = isnan(x) | isnan(r) | isnan(q) | r <= 0 | q <= 0 | q > 1; x(k) = 0; r(k) = 1; q(k) = 1; x = floor(x); y = zeros(size(x)); if up, y = y + 1; end, i = x >= 0; y(i) = betainc(q(i), r(i), x(i) + 1, el_tail(up)); y(x == inf) = ~up; y = el_bad(y, k); end
function y = nbininv(varargin), [p, r, q] = el_distargs('nbininv', varargin, {[], [], []}); k = isnan(p) | p < 0 | p > 1 | isnan(r) | isnan(q) | r <= 0 | q <= 0 | q > 1; p(k) = 0.5; r(k) = 1; q(k) = 1; y = el_wholequantile(p, @(k) nbincdf(k, r, q), inf(size(p))); y = el_bad(y, k); end
function y = nbinrnd(varargin), el_check(nargin >= 2, 'nbinrnd', 'there are not enough parameters'); z = el_randsize('nbinrnd', varargin, 2); [r, q] = el_distargs('nbinrnd', varargin(1:2), {[], []}); y = poissinv(rand(z), el_gammarnd(r + zeros(z)) .* (1 - q) ./ q); y = el_bad(y, (isnan(r) | isnan(q) | r <= 0 | q <= 0 | q > 1) & true(z)); end
% Ref: Marsaglia & Tsang, ACM Trans. Math. Softw. 26 (2000) 363. https://doi.org/10.1145/358407.358414
function y = el_gammarnd(a)
  s = size(a); a = a(:); low = a < 1; d = a + low - 1/3; c = 1 ./ sqrt(9 * d); y = NaN(size(a)); k = find(a > 0 & isfinite(a));
  while ~isempty(k), x = randn(numel(k), 1); v = (1 + c(k) .* x).^3; ok = v > 0; v(~ok) = 1; ok = ok & log(rand(numel(k), 1)) < x.^2 / 2 + d(k) .* (1 - v + log(v)); y(k(ok)) = d(k(ok)) .* v(ok); k = k(~ok); end, y(low) = y(low) .* rand(sum(low), 1).^(1 ./ a(low)); y = reshape(y, s);
end
function y = el_betarnd(a, b), u = el_gammarnd(a); y = u ./ (u + el_gammarnd(b)); end
function y = mvnpdf(x, m, S)
  el_check(isnumeric(x) && ismatrix(x) && isreal(x), 'mvnpdf', 'a real matrix with one point in each row is needed'); if nargin > 1 && ~isempty(m) && ~isscalar(m) && iscolumn(x) && numel(m) == numel(x) && nargin > 2 && size(S, 1) == numel(x), x = x.'; end, d = size(x, 2); if nargin < 2 || isempty(m), m = 0; end, if nargin < 3 || isempty(S), S = eye(d); end, if isvector(m) && numel(m) == d, m = reshape(m, 1, []); end
  if isequal(size(S), [1 d]) && d > 1, S = diag(S); end, el_check(isequal(size(S), [d d]), 'mvnpdf', 'the covariance must be a square matrix'); [R, bad] = chol(S); el_check(bad == 0, 'mvnpdf', 'the covariance must be positive definite'); y = exp(-sum(((x - m) / R).^2, 2) / 2 - sum(log(diag(R))) - d * log(2 * pi) / 2);
end
function r = mvnrnd(m, S, n)
  if ndims(S) == 3, n = size(S, 3); d = size(S, 2); if isrow(m), m = repmat(m, n, 1); end, el_check(size(m, 1) == n, 'mvnrnd', 'there must be one mean for each covariance'); r = zeros(n, d); for k = 1:n, C = S(:, :, k); if size(C, 1) == 1 && d > 1, C = diag(C); end, r(k, :) = mvnrnd(m(k, :), C); end, return; end
  d = size(S, 1); el_check(ismatrix(S) && isreal(S), 'mvnrnd', 'the covariance must be a real matrix'); if d == 1 && size(S, 2) > 1, d = size(S, 2); S = diag(S); end, if iscolumn(m) && numel(m) == d, m = m.'; end, el_check(size(m, 2) == d && size(S, 2) == d, 'mvnrnd', 'the mean must have one value for each row of the covariance'); if nargin < 3, n = size(m, 1); end, el_check(any(size(m, 1) == [1 n]), 'mvnrnd', 'the number of samples does not belong to the means');
  [R, bad] = chol(S); if bad, [V, e] = eig((S + S.') / 2, 'vector'); el_check(all(e >= -1e-10 * max(abs(e))), 'mvnrnd', 'the covariance must be positive semidefinite'); R = (V .* sqrt(max(e, 0)).').'; end, r = m + randn(n, d) * R;
end
)EL";

static constexpr const char distributionTests[] = R"EL(
% ---- estimates ----
function [x, a] = el_sample(name, x, a), el_check(isnumeric(x) && isvector(x) && isreal(x), name, 'a real vector is needed'); if isempty(a), a = 0.05; end, el_check(isnumeric(a) && isscalar(a) && a > 0 && a < 1, name, 'alpha must be between 0 and 1'); x = double(x(~isnan(x))); x = x(:); el_check(~isempty(x), name, 'there are no values'); end
function [m, s, mi, si] = normfit(x, a)
  if nargin < 2, a = []; end, if ismatrix(x) && ~isvector(x), k = size(x, 2); m = zeros(1, k); s = m; mi = zeros(2, k); si = mi; for j = 1:k, [m(j), s(j), mi(:, j), si(:, j)] = normfit(x(:, j), a); end, return; end
  [x, a] = el_sample('normfit', x, a); n = numel(x); m = mean(x); s = std(x); mi = m + [-1; 1] * tinv(1 - a / 2, n - 1) * s / sqrt(n); si = s * sqrt((n - 1) ./ chi2inv([1 - a / 2; a / 2], n - 1));
end
function [m, mi] = expfit(x, a), if nargin < 2, a = []; end, [x, a] = el_sample('expfit', x, a); n = numel(x); m = mean(x); mi = m * 2 * n ./ chi2inv([1 - a / 2; a / 2], 2 * n); end
function [m, mi] = poissfit(x, a), if nargin < 2, a = []; end, [x, a] = el_sample('poissfit', x, a); n = numel(x); m = mean(x); s = sum(x); mi = [chi2inv(a / 2, 2 * s); chi2inv(1 - a / 2, 2 * s + 2)] / (2 * n); if s == 0, mi(1) = 0; end, end
% Newton's method for the shape. The intervals come from the information matrix, for the logarithms of the parameters. Ref: Choi & Wette, Technometrics 11 (1969) 683. https://doi.org/10.1080/00401706.1969.10490731
function [p, ci] = gamfit(x, al)
  if nargin < 2, al = []; end, [x, al] = el_sample('gamfit', x, al); ci = []; el_check(all(x > 0), 'gamfit', 'the values must be positive'); s = log(mean(x)) - mean(log(x)); if s <= 0, p = [inf 0]; ci = [p; p]; return; end, a = (3 - s + sqrt((s - 3)^2 + 24 * s)) / (12 * s);
  for j = 1:50, d = (log(a) - psi(a) - s) / (1 / a - psi(1, a)); while a - d <= 0, d = d / 2; end, a = a - d; if abs(d) <= 4 * eps * a, break; end, end, p = [a, mean(x) / a]; C = inv(numel(x) * [psi(1, a), 1 / p(2); 1 / p(2), a / p(2)^2]); ci = p .* exp([-1; 1] * norminv(1 - al / 2) * sqrt(diag(C)).' ./ p);
end
function p = wblfit(x)
  x = el_sample('wblfit', x, []); el_check(all(x > 0), 'wblfit', 'the values must be positive'); c = max(x); y = log(x / c); el_check(any(y ~= y(1)), 'wblfit', 'the values must be different'); f = @(b) sum(y .* exp(b * y)) / sum(exp(b * y)) - 1 / b - mean(y); a = 1; while f(a) > 0, a = a / 2; end, b = 2 * a; while f(b) < 0, b = 2 * b; end, b = fzero(f, [a b], optimset('TolX', eps)); p = [c * mean(exp(b * y))^(1 / b), b];
end
% The steps of the distribution of a sample with the intervals of Greenwood's formula.
function [f, x, lo, up] = ecdf(y, varargin)
  a = 0.05; for j = 1:2:numel(varargin), el_check(strcmpi(char(varargin{j}), 'alpha'), 'ecdf', 'the only option is ''Alpha'''); a = varargin{j+1}; end, [y, a] = el_sample('ecdf', y, a); n = numel(y); y = sort(y); i = [find(diff(y) > 0); n]; x = [y(1); y(i)]; f = [0; i / n]; w = sqrt(f .* (1 - f) / n) * norminv(1 - a / 2); lo = max(f - w, 0); up = min(f + w, 1); if nargout == 0, stairs(x, f); clear('f'); end
end
% The normal kernel; the width comes from the median of the distances to the median. Ref: Silverman, Density Estimation for Statistics and Data Analysis (1986) 45.
function [f, x, b] = ksdensity(y, varargin)
  x = []; if ~isempty(varargin) && isnumeric(varargin{1}), x = varargin{1}; varargin(1) = []; end, b = []; w = []; what = 'pdf'; y = double(y(:)); keep = ~isnan(y); n = numel(y); many = 100;
  for j = 1:2:numel(varargin), v = varargin{j+1}; switch lower(char(varargin{j})), case {'bandwidth', 'width'}, b = v; case 'weights', el_check(numel(v) == n && all(v(:) >= 0), 'ksdensity', 'there must be one nonnegative weight for each value'); w = double(v(:)); case 'function', what = lower(char(v)); case 'npoints', many = v; case 'kernel', el_check(strcmpi(char(v), 'normal'), 'ksdensity', 'only the normal kernel is supported'); otherwise, el_check(false, 'ksdensity', ['the option ''' char(varargin{j}) ''' is not supported']); end, end
  y = y(keep); n = numel(y); el_check(n > 0, 'ksdensity', 'there are no values'); if isempty(w), w = ones(n, 1); else, w = w(keep); end, w = w / sum(w); if isempty(b), s = median(abs(y - median(y))) / 0.6745; if s <= 0, s = max(y) - min(y); end, if s <= 0, s = 1; end, b = s * (4 / (3 * n))^(1/5); end
  if isempty(x), x = linspace(min(y) - 3 * b, max(y) + 3 * b, many); end, el_check(any(strcmp(what, {'pdf', 'cdf', 'survivor'})), 'ksdensity', 'the function must be ''pdf'', ''cdf'' or ''survivor'''); f = zeros(size(x)); for j = 1:numel(x), t = (x(j) - y) / b; switch what, case 'pdf', f(j) = sum(w .* exp(-t.^2 / 2)) / (b * sqrt(2 * pi)); case 'cdf', f(j) = sum(w .* erfc(-t / sqrt(2))) / 2; otherwise, f(j) = sum(w .* erfc(t / sqrt(2))) / 2; end, end
  if nargout == 0, plot(x, f); clear('f'); end
end
% ---- tests ----
function o = el_testoptions(name, a, o)
  names = fieldnames(o); if ~isempty(a) && (isnumeric(a{1}) || isempty(a{1})), if ~isempty(a{1}), o.alpha = a{1}; end, a(1) = []; if ~isempty(a) && (ischar(a{1}) || isstring(a{1})) && any(strcmpi(char(a{1}), {'both', 'left', 'right', 'larger', 'smaller', 'unequal'})), o.tail = char(a{1}); a(1) = []; elseif ~isempty(a) && isempty(a{1}), a(1) = []; elseif strcmp(name, 'kstest') && ~isempty(a) && isnumeric(a{1}), o.tail = a{1}; a(1) = []; end, end
  if ~isempty(a) && isfield(o, 'vartype') && any(strcmpi(char(a{1}), {'equal', 'unequal'})), o.vartype = char(a{1}); a(1) = []; end, if ~isempty(a) && isnumeric(a{1}) && isfield(o, 'dim'), o.dim = a{1}; a(1) = []; end
  el_check(mod(numel(a), 2) == 0, name, 'the options are needed with values'); for j = 1:2:numel(a), k = lower(char(a{j})); el_check(any(strcmp(k, names)), name, ['unknown option ''' char(a{j}) '''']); o.(k) = a{j+1}; end, if isnumeric(o.tail), k = {'smaller', 'both', 'larger'}; el_check(isscalar(o.tail) && any(o.tail == -1:1), name, 'a number for the tail must be -1, 0 or 1'); o.tail = k{o.tail + 2}; end, o.tail = lower(char(o.tail)); el_check(isnumeric(o.alpha) && isscalar(o.alpha) && o.alpha > 0 && o.alpha < 1, name, 'alpha must be between 0 and 1');
end
function [h, p, ci, stats] = ttest(x, m, varargin)
  if nargin < 2 || isempty(m), m = 0; end, if ischar(m) || isstring(m), varargin = [{m} varargin]; m = 0; end, o = el_testoptions('ttest', varargin, struct('alpha', 0.05, 'dim', [], 'tail', 'both')); if ~isscalar(m), el_check(isequal(size(x), size(m)), 'ttest', 'paired samples must have the same size'); x = x - m; m = 0; end
  if isempty(o.dim), o.dim = el_dim(x); end, n = sum(~isnan(x), o.dim); a = mean(x, o.dim, 'omitnan'); s = std(x, 0, o.dim, 'omitnan'); [h, p, ci, stats] = el_ttail('ttest', a - m, a, s ./ sqrt(n), n - 1, s, o);
end
function [h, p, ci, stats] = ttest2(x, y, varargin)
  o = el_testoptions('ttest2', varargin, struct('alpha', 0.05, 'dim', [], 'tail', 'both', 'vartype', 'equal')); if isempty(o.dim), o.dim = el_dim(x); if o.dim == 2 && isvector(y) && iscolumn(y), y = y.'; elseif o.dim == 1 && iscolumn(x) && isrow(y), y = y.'; end, end, d = o.dim; n = sum(~isnan(x), d); k = sum(~isnan(y), d); u = var(x, 0, d, 'omitnan'); v = var(y, 0, d, 'omitnan'); a = mean(x, d, 'omitnan') - mean(y, d, 'omitnan');
  if strcmpi(char(o.vartype), 'unequal'), se = sqrt(u ./ n + v ./ k); f = se.^4 ./ ((u ./ n).^2 ./ (n - 1) + (v ./ k).^2 ./ (k - 1)); s = cat(d, sqrt(u), sqrt(v)); else, el_check(strcmpi(char(o.vartype), 'equal'), 'ttest2', 'the type of the variance must be ''equal'' or ''unequal'''); f = n + k - 2; s = sqrt(((n - 1) .* u + (k - 1) .* v) ./ f); se = s .* sqrt(1 ./ n + 1 ./ k); end, [h, p, ci, stats] = el_ttail('ttest2', a, a, se, f, s, o);
end
function [h, p, ci, stats] = el_ttail(name, d, a, se, f, s, o)
  t = d ./ se; switch o.tail, case 'both', p = 2 * tcdf(-abs(t), f); w = tinv(1 - o.alpha / 2, f) .* se; lo = a - w; up = a + w; case 'right', p = tcdf(-t, f); lo = a - tinv(1 - o.alpha, f) .* se; up = inf(size(a)); case 'left', p = tcdf(t, f); lo = -inf(size(a)); up = a + tinv(1 - o.alpha, f) .* se; otherwise, el_check(false, name, 'the tail must be ''both'', ''left'' or ''right'''); end
  h = double(p <= o.alpha); h(isnan(p)) = NaN; ci = cat(o.dim, lo, up); stats = struct('tstat', t, 'df', f .* ones(size(t)), 'sd', s);
end
% The normal value and the p-value of a statistic with the mean 0, with a correction for a step of one half.
function [p, z] = el_ztail(d, s, tail, step), switch tail, case 'both', z = (d - step * sign(d)) / s; p = 2 * normcdf(-abs(z)); case 'right', z = (d - step) / s; p = normcdf(-z); otherwise, z = (d + step) / s; p = normcdf(z); end, p = min(p, 1); end
function [x, m] = el_signeddiff(name, x, y), el_check(isnumeric(x) && isvector(x) && isreal(x) && isnumeric(y) && (isscalar(y) || numel(y) == numel(x)), name, 'two vectors of the same length are needed'); x = double(x(:)) - double(y(:)); x = x(~isnan(x) & x ~= 0); m = numel(x); end
function o = el_rankoptions(name, a), o = el_testoptions(name, a, struct('alpha', 0.05, 'method', '', 'tail', 'both')); el_check(any(strcmp(o.tail, {'both', 'left', 'right'})), name, 'the tail must be ''both'', ''left'' or ''right'''); el_check(any(strcmpi(char(o.method), {'', 'exact', 'approximate'})), name, 'the method must be ''exact'' or ''approximate'''); end
% The number of positive differences against the binomial distribution.
function [p, h, stats] = signtest(x, y, varargin)
  if nargin < 2 || isempty(y), y = 0; end, o = el_rankoptions('signtest', varargin); [x, n] = el_signeddiff('signtest', x, y); k = sum(x > 0); z = NaN;
  if strcmpi(o.method, 'approximate') || isempty(o.method) && n > 99, [p, z] = el_ztail(k - n / 2, sqrt(n) / 2, o.tail, 0.5); else, switch o.tail, case 'both', p = min(1, 2 * binocdf(min(k, n - k), n, 0.5)); case 'right', p = binocdf(k - 1, n, 0.5, 'upper'); otherwise, p = binocdf(k, n, 0.5); end, end, if n == 0, p = 1; end, h = p <= o.alpha; stats = struct('zval', z, 'sign', k);
end
% The sum of the ranks of the positive differences. The exact distribution counts the subsets of the ranks. Ref: Wilcoxon, Biometrics Bull. 1 (1945) 80. https://doi.org/10.2307/3001968
function [p, h, stats] = signrank(x, y, varargin)
  if nargin < 2 || isempty(y), y = 0; end, o = el_rankoptions('signrank', varargin); [x, n] = el_signeddiff('signrank', x, y); [r, t] = tiedrank(abs(x)); w = sum(r(x > 0)); stats = struct('signedrank', w);
  if n == 0, p = 1; elseif strcmpi(o.method, 'exact') || isempty(o.method) && n <= 15, p = el_counttail(el_subsets(round(2 * r), n, false), round(2 * w), o.tail); else, [p, z] = el_ztail(w - n * (n + 1) / 4, sqrt((n * (n + 1) * (2 * n + 1) - t) / 24), o.tail, 0.5); stats = struct('zval', z, 'signedrank', w); end, h = p <= o.alpha;
end
% The sum of the ranks of the first sample. Ref: Mann & Whitney, Ann. Math. Stat. 18 (1947) 50. https://doi.org/10.1214/aoms/1177730491
function [p, h, stats] = ranksum(x, y, varargin)
  el_check(nargin > 1 && isnumeric(x) && isnumeric(y) && isvector(x) && isvector(y), 'ranksum', 'two vectors are needed'); o = el_rankoptions('ranksum', varargin); x = x(~isnan(x)); y = y(~isnan(y)); n = numel(x); m = numel(y); N = n + m; el_check(n > 0 && m > 0, 'ranksum', 'there are no values'); [r, t] = tiedrank([reshape(x, [], 1); reshape(y, [], 1)]); w = sum(r(1:n)); stats = struct('ranksum', w);
  if strcmpi(o.method, 'exact') || isempty(o.method) && min(n, m) < 10 && N < 20, p = el_counttail(el_subsets(round(2 * r), n, true), round(2 * w), o.tail); else, [p, z] = el_ztail(w - n * (N + 1) / 2, sqrt(n * m / 12 * (N + 1 - 2 * t / (N * (N - 1)))), o.tail, 0.5); stats = struct('zval', z, 'ranksum', w); end, h = p <= o.alpha;
end
% The numbers of subsets with the sums 0, 1, 2 ...; of all sizes, or only those with k elements.
function c = el_subsets(r, k, sized)
  s = sum(r) + 1; if ~sized, c = [1 zeros(1, s - 1)]; for j = 1:numel(r), c(r(j)+1:end) = c(r(j)+1:end) + c(1:end-r(j)); end, return; end, C = zeros(k + 1, s); C(1, 1) = 1; for j = 1:numel(r), for q = min(j, k):-1:1, C(q+1, r(j)+1:end) = C(q+1, r(j)+1:end) + C(q, 1:end-r(j)); end, end, c = C(k+1, :);
end
function p = el_counttail(c, w, tail), c = c / sum(c); lo = sum(c(1:w+1)); up = sum(c(w+1:end)); switch tail, case 'both', p = min(1, 2 * min(lo, up)); case 'right', p = up; otherwise, p = lo; end, end
% One sample against a distribution. Exact p-values: Marsaglia, Tsang & Wang, J. Stat. Softw. 8 (2003) 18, https://doi.org/10.18637/jss.v008.i18; one side: Birnbaum & Tingey, Ann. Math. Stat. 22 (1951) 592, https://doi.org/10.1214/aoms/1177729550
function [h, p, d, cv] = kstest(x, varargin)
  F = []; if ~isempty(varargin) && isnumeric(varargin{1}) && ~isscalar(varargin{1}), F = varargin{1}; varargin(1) = []; end, o = el_testoptions('kstest', varargin, struct('alpha', 0.05, 'tail', 'unequal', 'cdf', [])); if isempty(F), F = o.cdf; end, x = sort(el_sample('kstest', x, [])); n = numel(x);
  if isempty(F), f = normcdf(x); elseif isa(F, 'function_handle'), f = reshape(F(x), [], 1); else, el_check(size(F, 2) == 2, 'kstest', 'the distribution must be a matrix with two columns'); [u, i] = unique(F(:, 1)); el_check(min(x) >= u(1) && max(x) <= u(end), 'kstest', 'the distribution must be given for all values'); f = interp1(u, F(i, 2), x); end
  up = max((1:n).' / n - f); lo = max(f - (0:n-1).' / n); switch o.tail, case {'unequal', 'both'}, d = max(up, lo); P = @(q) el_ksboth(n, q); case 'larger', d = up; P = @(q) el_ksone(n, q); case 'smaller', d = lo; P = @(q) el_ksone(n, q); otherwise, el_check(false, 'kstest', 'the tail must be ''unequal'', ''larger'' or ''smaller'''); end
  p = P(d); h = p <= o.alpha; if nargout > 3, cv = fzero(@(q) P(q) - o.alpha, [0.5 / n, 1 - 1e-12]); end
end
function p = el_ksone(n, d), if d <= 0, p = 1; elseif d >= 1, p = 0; else, j = (0:floor(n * (1 - d))).'; u = d + j / n; q = log(max(1 - u, 0)) .* (n - j); q(n == j) = 0; p = d * sum(exp(gammaln(n + 1) - gammaln(j + 1) - gammaln(n - j + 1) + q + (j - 1) .* log(u))); p = min(max(p, 0), 1); end, end
function p = el_ksboth(n, d)
  if d * n <= 0.5, p = 1; return; elseif d >= 1, p = 0; return; end, if n * d^2 > 4 || n > 10000, if n * d^2 > 2, p = 2 * el_ksone(n, d); else, p = el_kslimit((sqrt(n) + 0.12 + 0.11 / sqrt(n)) * d); end, p = min(p, 1); return; end
  k = ceil(n * d); m = 2 * k - 1; h = k - n * d; [i, j] = ndgrid(1:m); H = double(i - j + 1 >= 0); v = 1 - h.^(1:m).'; H(:, 1) = v; H(m, :) = flip(v).'; H(m, 1) = 1 - 2 * h^m + max(2 * h - 1, 0)^m; q = i - j + 1; H(q > 0) = H(q > 0) ./ gamma(q(q > 0) + 1);
  Q = eye(m); e = 0; B = H; b = 0; w = n; while w > 0, if mod(w, 2), Q = Q * B; e = e + b; s = max(Q(:)); Q = Q / s; e = e + log(s); end, w = floor(w / 2); if w > 0, B = B * B; b = 2 * b; s = max(B(:)); B = B / s; b = b + log(s); end, end, p = min(max(1 - Q(k, k) * exp(e + gammaln(n + 1) - n * log(n)), 0), 1);
end
function p = el_kslimit(t), if t < 0.2, p = 1; elseif t < 1, j = 1:2:9; p = 1 - sqrt(2 * pi) / t * sum(exp(-j.^2 * pi^2 / (8 * t^2))); else, j = 1:20; p = 2 * sum((-1).^(j - 1) .* exp(-2 * j.^2 * t^2)); end, p = min(max(p, 0), 1); end
% The p-value of two samples is the limit for many values with a correction for the size.
function [h, p, d] = kstest2(x, y, varargin)
  o = el_testoptions('kstest2', varargin, struct('alpha', 0.05, 'tail', 'unequal')); x = sort(el_sample('kstest2', x, [])); y = sort(el_sample('kstest2', y, [])); n = numel(x); m = numel(y); u = unique([x; y]); a = cumsum(histc(x, u)) / n; b = cumsum(histc(y, u)) / m; a = a(:) - b(:); switch o.tail, case {'unequal', 'both'}, d = max(abs(a)); case 'larger', d = max(max(a), 0); case 'smaller', d = max(max(-a), 0); otherwise, el_check(false, 'kstest2', 'the tail must be ''unequal'', ''larger'' or ''smaller'''); end
  e = n * m / (n + m); t = (sqrt(e) + 0.12 + 0.11 / sqrt(e)) * d; if any(strcmp(o.tail, {'unequal', 'both'})), p = el_kslimit(t); else, p = min(exp(-2 * t^2), 1); end, h = p <= o.alpha;
end
% ---- one-way analysis of variance ----
function [x, g, names] = el_testgroups(name, x, group)
  el_check(isnumeric(x) && isreal(x) && ismatrix(x), name, 'a real vector or matrix is needed'); x = double(x);
  if isempty(group) || ~isvector(x), [n, k] = size(x); if isvector(x) && isempty(group), x = x(:); n = numel(x); k = 1; end, g = repelem((1:k).', n); if isempty(group), names = cellstr(num2str((1:k).')); names = strtrim(names); else, if ischar(group), group = cellstr(group); end, el_check(numel(group) == k, name, 'there must be one name for each column'); names = cellstr(group); names = names(:); end, x = x(:);
  else, x = x(:); if ischar(group), group = cellstr(group); end, if iscell(group) || isstring(group), [names, ~, g] = unique(cellstr(group), 'stable'); names = names(:); else, group = double(group(:)); x(isnan(group)) = NaN; [u, ~, g] = unique(group); u = u(~isnan(u)); names = strtrim(cellstr(num2str(u(:)))); end, g = g(:); el_check(numel(g) == numel(x), name, 'there must be one group for each value'); end
  k = ~isnan(x); x = x(k); g = g(k);
end
function t = el_anovatab(head, last, first, v), e = char(zeros(1, 0)); t = {'Source', 'SS', 'df', 'MS', head, last; first, v(1), v(2), v(1) / v(2), v(3), v(4); 'Error', v(5), v(6), v(5) / v(6), e, e; 'Total', v(1) + v(5), v(2) + v(6), e, e, e}; end
function el_showtable(show, t), if strcmpi(char(show), 'off'), return; end, for i = 1:size(t, 1), s = cellfun(@(c) num2str(c), t(i, :), 'UniformOutput', false); fprintf('%-10s', s{1}); fprintf('%14s', s{2:end}); fprintf('\n'); end, end
function [p, t, stats] = anova1(x, group, show)
  if nargin < 2, group = []; end, if nargin < 3, show = 'on'; end, [x, g, names] = el_testgroups('anova1', x, group); k = numel(names); n = accumarray(g, 1, [k 1]); a = accumarray(g, x, [k 1]) ./ n; r = x - a(g); sse = sum(r.^2); i = n > 0; ssa = sum(n(i) .* (a(i) - mean(x)).^2); u = sum(i) - 1; v = numel(x) - sum(i);
  F = (ssa / u) / (sse / v); p = fcdf(F, u, v, 'upper'); t = el_anovatab('F', 'Prob>F', 'Groups', [ssa u F p sse v]); stats = struct('gnames', {names}, 'n', n.', 'source', 'anova1', 'means', a.', 'df', v, 's', sqrt(sse / v)); el_showtable(show, t);
end
% Ref: Kruskal & Wallis, J. Am. Stat. Assoc. 47 (1952) 583. https://doi.org/10.1080/01621459.1952.10483441
function [p, t, stats] = kruskalwallis(x, group, show)
  if nargin < 2, group = []; end, if nargin < 3, show = 'on'; end, [x, g, names] = el_testgroups('kruskalwallis', x, group); k = numel(names); N = numel(x); [r, c] = tiedrank(x); n = accumarray(g, 1, [k 1]); a = accumarray(g, r, [k 1]) ./ n; i = n > 0; ssa = sum(n(i) .* (a(i) - (N + 1) / 2).^2); sse = sum((r - a(g)).^2); u = sum(i) - 1; H = 12 * ssa / (N * (N + 1)); if c > 0, H = H / (1 - 2 * c / (N^3 - N)); end
  p = chi2cdf(H, u, 'upper'); t = el_anovatab('Chi-sq', 'Prob>Chi-sq', 'Groups', [ssa u H p sse N - sum(i)]); stats = struct('gnames', {names}, 'n', n.', 'source', 'kruskalwallis', 'meanranks', a.', 'sumt', 2 * c); el_showtable(show, t);
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryDistributions_H
