// Eigenkleid: polynomials, piecewise polynomials and interpolation in one dimension, in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryPolynomial_H
#define Eigenkleid_LibraryPolynomial_H

namespace Eigenkleid {
namespace internal {

static constexpr const char scriptPolynomial[] = R"EL(
% ---- interpolation ----
function yi = interp1(x, varargin)
  method = 'linear'; extrap = NaN; args = varargin; form = false; k = find(cellfun(@(a) ischar(a) || isstring(a), args), 1);
  if ~isempty(k)
    method = lower(char(args{k})); rest = args(k+1:end); args = args(1:k-1);
    if any(strcmp(method, {'extrap', 'pp'})), rest = [{method} rest]; method = 'linear'; end
    if ~isempty(rest) && strcmpi(rest{1}, 'pp'), form = true; elseif ~isempty(rest), extrap = rest{1}; end
  elseif numel(args) >= 3, if ~isempty(args{3}), method = args{3}; end, if numel(args) > 3, extrap = args{4}; end, args = args(1:2); end
  if isempty(args), error('Eigenkleid:minrhs', 'Not enough input arguments'); end
  if form, el_check(numel(args) == 1, 'interp1', 'the form pp needs X and Y only'); y = args{1}; xi = [];
  elseif numel(args) == 1, xi = args{1}; y = x; if isvector(y), x = 1:numel(y); else, x = 1:size(y, 1); end, else, y = args{1}; xi = args{2}; end
  if ischar(method) && ~isempty(method) && method(1) == '*', method = method(2:end); end  % the points have equal distances; nothing depends on it
  x = x(:); vec = isvector(y); if vec, y = y(:); end
  sy = size(y); y = reshape(y, sy(1), []); n = numel(x);
  if sy(1) ~= n, error('Eigenkleid:interp1:sizeMismatch', 'interp1: X and Y must have the same length'); end
  if n < 2, error('Eigenkleid:interp1:NotEnoughPts', 'interp1: at least two points are needed'); end
  [x, p] = sort(x); y = y(p, :);
  if any(diff(x) <= 0), error('Eigenkleid:interp1:repeatedX', 'interp1: the sample points must be distinct'); end
  d = [];
  switch method
    case {'linear', 'nearest', 'previous', 'next'}
    case {'pchip', 'cubic'}, d = el_pchipslope(x, y); if isequaln(extrap, NaN) && isempty(find(strcmp(varargin, 'extrap'), 1)), extrap = 'extrap'; end
    case 'makima', d = el_localslopes(x, y, method); if isequaln(extrap, NaN) && isempty(find(strcmp(varargin, 'extrap'), 1)), extrap = 'extrap'; end
    case 'spline', d = el_splinepieces(x, y); if isequaln(extrap, NaN), extrap = 'extrap'; end
    otherwise, error('Eigenkleid:interp1:InvalidMethod', 'interp1: invalid method ''%s''', method);
  end
  if form, yi = el_interppp(method, x, y, d, sy(2:end)); return; end
  q = xi(:); b = el_bracket(x, q); h = x(b+1) - x(b); t = (q - x(b)) ./ h;
  switch method
    case 'linear', r = y(b, :) + t .* (y(b+1, :) - y(b, :));
    case 'nearest', r = y(min(max(b + (t >= 0.5), 1), n), :);
    case 'previous', r = y(b + (t >= 1), :);
    case 'next', r = y(b + (t > 0), :);
    otherwise, r = el_hermite(x, y, d, b, q);
  end
  if any(strcmp(method, {'linear', 'pchip', 'cubic', 'makima', 'spline'})), k = q == x(end); if any(k), r(k, :) = repmat(y(end, :), sum(k), 1); end, end
  if isnumeric(extrap), r(q < x(1) | q > x(end), :) = extrap; end
  r(isnan(q), :) = NaN;
  if vec, yi = reshape(r, size(xi)); elseif isvector(xi), yi = reshape(r, [numel(xi) sy(2:end)]); else, yi = reshape(r, [size(xi) sy(2:end)]); end
end
% The interval of each point, from 1 to n - 1.
function b = el_bracket(x, q)
  n = numel(x); [~, p] = sort([x; q]); c = cumsum(p <= n); b = zeros(numel(q), 1); k = p > n; b(p(k) - n) = c(k);
  b = min(max(b, 1), n - 1);
end
% The coefficients of the cubic pieces from the values and the slopes d, by falling powers of the distance.
function [c3, c2, c1, c0] = el_cubics(x, y, d)
  if iscell(d), [c3, c2, c1, c0] = d{:}; return; end  % of a spline
  h = diff(x); s = diff(y, 1, 1) ./ h; c1 = d(1:end-1, :); e = d(2:end, :); c0 = y(1:end-1, :); c2 = (3 * s - 2 * c1 - e) ./ h; c3 = (c1 + e - 2 * s) ./ h.^2;
end
function r = el_hermite(x, y, d, b, q), [c3, c2, c1, c0] = el_cubics(x, y, d); u = q - x(b); r = c0(b, :) + u .* (c1(b, :) + u .* (c2(b, :) + u .* c3(b, :))); end
function p = el_interppp(method, x, y, d, dims)
  n = numel(x); row = @(c) reshape(c.', [], 1);
  switch method
    case 'nearest', p = mkpp([x(1); (x(1:n-1) + x(2:n)) / 2; x(n)], row(y), dims);
    case 'previous', p = mkpp([x; 2 * x(n) - x(n-1)], row(y), dims);
    case 'next', p = mkpp([2 * x(1) - x(2); x + eps(x)], row(y), dims);  % the pieces are closed at the left end
    case 'linear', p = mkpp(x, [row(diff(y, 1, 1) ./ diff(x)), row(y(1:n-1, :))], dims);
    otherwise, [c3, c2, c1, c0] = el_cubics(x, y, d); p = mkpp(x, [row(c3), row(c2), row(c1), row(c0)], dims);
  end
end
% Ref: Fritsch & Butland, SIAM J. Sci. Stat. Comput. 5 (1984).
% https://doi.org/10.1137/0905021
function d = el_pchipslope(x, y)
  h = diff(x); s = diff(y, 1, 1) ./ h; n = numel(x);
  if n == 2, d = [s; s]; return; end
  if ~isreal(y), d = complex(el_pchipslope(x, real(y)), el_pchipslope(x, imag(y))); return; end
  w1 = 2*h(2:end) + h(1:end-1); w2 = h(2:end) + 2*h(1:end-1); a = s(1:end-1, :); b = s(2:end, :);
  m = (w1 + w2) ./ (w1 ./ a + w2 ./ b); m(a .* b <= 0) = 0;
  d = [el_pchipend(h(1), h(2), s(1, :), s(2, :)); m; el_pchipend(h(end), h(end-1), s(end, :), s(end-1, :))];
end
function d = el_pchipend(h1, h2, s1, s2)
  d = ((2*h1 + h2) * s1 - h1 * s2) / (h1 + h2); k = sign(d) ~= sign(s1); d(k) = 0;
  k = ~k & sign(s1) ~= sign(s2) & abs(d) > abs(3*s1); d(k) = 3 * s1(k);
end
% Not-a-knot end conditions, or the given slopes at both ends. Ref: de Boor, A Practical Guide to Splines (1978).
% https://doi.org/10.1007/978-1-4612-6333-3
function c = el_splinepieces(x, y, first, last)
  h = diff(x); s = diff(y, 1, 1) ./ h; n = numel(x);
  if nargin > 2
    A = spdiags([[h; 0] 2 * ([h; 0] + [0; h]) [0; h]], -1:1, n, n); m = full(A \ (3 * diff([first; s; last], 1, 1)));
  elseif n == 2, m = zeros(size(y));
  elseif n == 3, m = repmat((s(2, :) - s(1, :)) / (x(3) - x(1)), 3, 1);
  else  % the first two and the last two pieces are one polynomial each, which gives the first and the last value
    r = 3 * diff(s, 1, 1); u = h(1); v = h(2); w = h(n-2); z = h(n-1); r(1, :) = r(1, :) * (v / (u + v)); r(end, :) = r(end, :) * (w / (w + z));
    lower = h(2:n-1); upper = h(1:n-2); mid = 2 * (upper + lower); mid(1) = u + 2 * v; mid(end) = z + 2 * w; upper(2) = v - u; lower(n-3) = w - z;
    m = full(spdiags([lower mid upper], -1:1, n - 2, n - 2) \ r); m = [m(1, :) + (m(1, :) - m(2, :)) * (u / v); m; m(end, :) + (m(end, :) - m(end-1, :)) * (z / w)];
  end
  a = m(1:end-1, :); b = m(2:end, :); c = {(b - a) ./ (3 * h), a, s - h .* (2 * a + b) / 3, y(1:end-1, :)};
end
function yi = spline(x, y, xi), p = el_piecewise('spline', x, y); if nargin < 3, yi = p; else, yi = ppval(p, xi); end, end
function yi = pchip(x, y, xi), p = el_piecewise('pchip', x, y); if nargin < 3, yi = p; else, yi = ppval(p, xi); end, end
% The points are in the last dimension of y. A spline can have the slopes at the ends as the first and the last value.
function p = el_piecewise(name, x, y)
  el_check(isnumeric(x) && isvector(x) && isnumeric(y), name, 'X must be a numeric vector and Y a numeric array'); x = x(:); n = numel(x); el_check(n > 1, name, 'at least two points are needed'); if isvector(y), dims = 1; y = y(:); else, s = size(y); dims = s(1:end-1); y = reshape(y, [], s(end)).'; end
  y = full(y); clamped = strcmp(name, 'spline') && size(y, 1) == n + 2; el_check(clamped || size(y, 1) == n, name, 'the last dimension of Y must have one value for each point'); ends = {}; if clamped, ends = {y(1, :), y(end, :)}; y = y(2:end-1, :); end
  [x, o] = sort(x); y = y(o, :); k = ~any(isnan(y), 2) & ~isnan(x); x = x(k); y = y(k, :); el_check(numel(x) > 1 && all(diff(x) > 0), name, 'at least two different points are needed, and each only once');
  if any(strcmp(name, {'spline', 'csapi'})), d = el_splinepieces(x, y, ends{:}); else, d = el_pchipslope(x, y); end, p = el_interppp(name, x, y, d, dims);
end
% ---- piecewise polynomials ----
function p = mkpp(b, c, d)
  if nargin < 3, d = 1; end, L = numel(b) - 1; el_check(L >= 1 && mod(numel(c), L * prod(d)) == 0, 'mkpp', 'the number of coefficients does not match the breaks'); p = struct('form', 'pp', 'breaks', b(:).', 'coefs', reshape(c, L * prod(d), []), 'pieces', L, 'order', numel(c) / (L * prod(d)), 'dim', d);
end
function [b, c, L, k, d] = unmkpp(p), el_check(isstruct(p) && isfield(p, 'form') && strcmp(p.form, 'pp'), 'unmkpp', 'the argument must be a piecewise polynomial'); b = p.breaks; c = p.coefs; L = p.pieces; k = p.order; d = p.dim; end
function v = ppval(p, x)
  if isstruct(x), [p, x] = deal(x, p); end, [b, c, L, k, d] = unmkpp(p); m = prod(d); q = x(:).'; [~, i] = sort([b(1:L) q]); r = zeros(size(i)); r(i) = cumsum(i <= L); r = max(r(L+1:end), 1); t = q - b(r); v = zeros(m, numel(q));
  for j = 1:m, w = zeros(size(q)); for n = 1:k, w = w .* t + reshape(c((r - 1) * m + j, n), 1, []); end, v(j, :) = w; end
  if m == 1, v = reshape(v, size(x)); elseif isvector(x), v = reshape(v, [d numel(x)]); else, v = reshape(v, [d size(x)]); end
end
function p = ppder(p, m)
  [b, c, L, k, d] = unmkpp(p); if nargin < 2, m = 1; end, el_check(isscalar(m) && m >= 1 && m == fix(m), 'ppder', 'the order must be a positive integer'); if m >= k, p = mkpp(b([1 end]), zeros(prod(d), 1), d); return; end
  for j = 1:m, c = c(:, 1:k-1) .* (k-1:-1:1); k = k - 1; end, p = mkpp(b, c, d);
end
function p = ppint(p, c0)
  [b, c, L, k, d] = unmkpp(p); if nargin < 2, c0 = 0; end, m = prod(d); c = [c ./ (k:-1:1), zeros(m * L, 1)]; h = repelem(diff(b(:)), m, 1); w = zeros(m * L, 1); for j = 1:k+1, w = w .* h + c(:, j); end
  w = cumsum(reshape(w, m, L), 2); c(:, k+1) = reshape([zeros(m, 1), w(:, 1:L-1)], [], 1) + c0; p = mkpp(b, c, d);
end
% ---- polynomials ----
function c = conv(a, b, shape)
  if ~isvector(a) || ~isvector(b), error('Eigenkleid:conv:AorBNotVector', 'conv: the inputs must be vectors'); end
  if isinteger(a), a = double(a); end, if isinteger(b), b = double(b); end
  if nargin < 3, shape = 'full'; end
  if any(strcmp(shape, {'full', 'same', 'valid'})) && (isempty(a) || isempty(b)), c = []; return; end
  x = a(:); y = b(:); m = numel(x); n = numel(y); if m < n, t = x; x = y; y = t; end
  k = numel(x); c = zeros(m + n - 1, 1); if isa(x, 'single') || isa(y, 'single'), c = single(c); end
  for j = 1:numel(y), c(j:j+k-1) = c(j:j+k-1) + x * y(j); end
  row = isrow(a); if m <= n, row = isrow(b); end
  switch shape
    case 'same', f = ceil((n + 1) / 2); c = c(f:f+m-1); row = isrow(a);
    case 'valid', if m >= n, c = c(n:m); else, c = zeros(0, 1); end
    case 'full'
    otherwise, error('Eigenkleid:conv:unknownShape', 'conv: the shape must be ''full'', ''same'' or ''valid''');
  end
  if row, c = c.'; end
end
function [q, r] = deconv(b, a)
  el_check(isvector(a) && isvector(b), 'deconv', 'the inputs must be vectors');
  if a(1) == 0, error('Eigenkleid:deconv:ZeroCoef1', 'deconv: the first coefficient of A must not be zero'); end
  nb = numel(b); na = numel(a);
  if na > nb, q = 0; r = b; return; end
  r = b; q = zeros(1, nb - na + 1); if iscolumn(b) && ~isscalar(b), q = q.'; end
  for k = 1:numel(q)
    q(k) = r(k) / a(1); r(k:k+na-1) = r(k:k+na-1) - reshape(q(k) * a, size(r(k:k+na-1)));
  end
  r = b - reshape(conv(a, q), size(b)); r(1:numel(q)) = 0;
end
function [y, dy] = polyval(p, x, S, mu)
  el_check(isfloat(p) && isfloat(x), 'polyval', 'the inputs must be single or double'); el_check(isvector(p) || isempty(p), 'polyval', 'the coefficients must be a vector'); el_check(nargout < 2 || nargin > 2 && ~isempty(S), 'polyval', 'the error estimate needs the structure of polyfit');
  if nargin > 3, el_check(isfloat(mu) && numel(mu) == 2, 'polyval', 'MU must have the mean and the scale'); x = (x - mu(1)) / mu(2); end, y = zeros(size(x)); if isa(p, 'single') || isa(x, 'single'), y = single(y); end, for k = 1:numel(p), y = y .* x + p(k); end
  if nargout > 1, V = el_vandermonde(x(:), numel(p) - 1); k = find(p(:) ~= 0 | size(S.R, 2) == numel(p)); V = V(:, k); E = V / S.R; dy = reshape(sqrt(1 + sum(abs(E).^2, 2)) * S.normr / sqrt(S.df), size(x)); end
end
function V = el_vandermonde(x, n), V = ones(numel(x), n + 1, 'like', x); for j = n:-1:1, V(:, j) = x .* V(:, j+1); end, end
% The degree can also be a logical vector that selects the coefficients.
function [p, S, mu] = polyfit(x, y, n)
  el_check(numel(x) == numel(y), 'polyfit', 'X and Y must have the same size'); use = []; if islogical(n) && ~isscalar(n), use = find(n(:).'); n = numel(n) - 1; end
  el_check(isscalar(n) && isreal(n) && n >= 0 && n == fix(n), 'polyfit', 'the degree must be a nonnegative integer'); n = double(n); if isempty(use), use = 1:n+1; end
  form = size(y); x = x(:); y = y(:); mu = []; if nargout > 2, el_check(numel(x) > 2, 'polyfit', 'scaling needs more than two points'); mu = [mean(x); std(x)]; x = (x - mu(1)) / mu(2); end, V = el_vandermonde(x, n); V = V(:, use); [Q, R] = qr(V, 0); c = R \ (Q' * y); p = zeros(1, n + 1, 'like', c); p(use) = c.';
  if nargout > 1, f = V * c; r = y - f; m = numel(use); S = struct('R', R, 'df', max(numel(y) - m, 0), 'normr', norm(r), 'rsquared', 1 - norm(r)^2 / norm(y - mean(y))^2, 'yf', reshape(f, form), 'V', V); if size(R, 1) == m, C = R \ eye(m); S.C = C * C'; end, end
end
function r = roots(p)
  el_check(isnumeric(p) && (isvector(p) || isempty(p)), 'roots', 'the input must be a numeric vector');
  p = p(:).'; if any(~isfinite(p)), error('Eigenkleid:roots:NonFiniteInput', 'roots: the input must be finite'); end
  k = find(p); if isempty(k), r = zeros(0, 1); return; end
  z = numel(p) - k(end); p = p(k(1):k(end)); while numel(p) > 1 && any(isinf(p(2:end) / p(1))), p = p(2:end); end  % roots that overflow
  if numel(p) > 1, r = eig(compan(p)); else, r = zeros(0, 1); end
  r = [r; zeros(z, 1)];
end
function A = compan(c)
  el_check(isnumeric(c) && isvector(c), 'compan', 'the input must be a numeric vector'); c = c(:).'; n = numel(c) - 1; if n == 0, A = []; return; end, A = diag(ones(1, n - 1, 'like', c), -1); A(1, :) = -c(2:end) / c(1);
end
function Y = polyvalm(p, X)
  el_check(isnumeric(p) && (isvector(p) || isempty(p)), 'polyvalm', 'the coefficients must be a vector'); el_check(isnumeric(X) && ismatrix(X) && size(X, 1) == size(X, 2), 'polyvalm', 'X must be a square matrix'); I = eye(size(X), 'like', X); Y = zeros(size(X), 'like', X); for k = 1:numel(p), Y = Y * X + p(k) * I; end
end
% The first companion linearization. Ref: Tisseur & Meerbergen, SIAM Rev. 43 (2001) 235.
% https://doi.org/10.1137/S0036144500381988
function [V, e] = polyeig(varargin)
  el_check(nargin > 0 && all(cellfun(@(c) isnumeric(c) && ismatrix(c) && size(c, 1) == size(c, 2), varargin)), 'polyeig', 'the coefficients must be square matrices'); el_check(all(cellfun(@(c) isequal(size(c), size(varargin{1})), varargin)), 'polyeig', 'the coefficients must have the same size');
  n = size(varargin{1}, 1); m = nargin - 1; if m == 0, V = zeros(0, 1); e = V; return; end, A = eye(n * m); A(1:n, 1:n) = varargin{1}; B = diag(ones(1, n * (m - 1)), -n); if m == 1, B = zeros(n); end, for k = 1:m, B(1:n, (k-1)*n+1:k*n) = -varargin{k+1}; end
  if nargout < 2, V = eig(A, B); V = V(:); return; end
  [Z, D] = eig(A, B); e = diag(D); V = zeros(n, n * m, 'like', Z);
  for j = 1:n*m  % the block with the smallest residual
    best = Inf; for k = 1:m, z = Z((k-1)*n+1:k*n, j); if ~any(z), continue; end, z = z / norm(z); r = zeros(n, 1); if isfinite(e(j)), for i = m+1:-1:1, r = r * e(j) + varargin{i} * z; end, else, r = varargin{end} * z; end, if norm(r) < best, best = norm(r); V(:, j) = z; end, end
  end
end
% The multiplicities of the poles, which are grouped and sorted by descending magnitude. The tolerance is relative to the
% first pole of a group, and absolute where one of the two poles is 0.
function [m, i] = mpoles(p, tol, reorder)
  el_check(isfloat(p) && (isvector(p) || isempty(p)), 'mpoles', 'the poles must be a single or double vector'); if nargin < 2 || isempty(tol), tol = 0.001; end, el_check(isnumeric(tol) && isscalar(tol) && isreal(tol) && tol > 0, 'mpoles', 'the tolerance must be a positive real scalar');
  if nargin < 3 || isempty(reorder), reorder = true; end, el_check((isnumeric(reorder) || islogical(reorder)) && isscalar(reorder), 'mpoles', 'the third input must be a logical scalar');
  n = numel(p); p = p(:); o = (1:n)'; if reorder, [~, o] = sort(-abs(p)); end, m = zeros(n, 1, 'like', real(p)); i = zeros(n, 1); k = 0;
  while ~isempty(o), a = p(o(1)); d = abs(p(o) - a); if a ~= 0, nz = p(o) ~= 0; d(nz) = d(nz) / abs(a); end, g = d < tol; g(1) = true; c = sum(g); i(k+1:k+c) = o(g); m(k+1:k+c) = 1:c; k = k + c; o = o(~g); end
end
% Partial fractions, and with three or four inputs the polynomials again. The residues solve a linear system.
% Ref: Mahoney & Sivazlian, J. Comput. Appl. Math. 9 (1983) 247. https://doi.org/10.1016/0377-0427(83)90018-3
function varargout = residue(b, a, k, e)
  if nargin > 2
    r = b(:); p = a(:); n = numel(p); el_check(numel(r) == n, 'residue', 'there must be one residue for each pole'); if nargin < 4 || isempty(e), [m, i] = mpoles(p, 0.001, false); e = zeros(n, 1); e(i) = m; end
    A = poly(p); if isscalar(p), A = [1 -p]; end, B = zeros(1, n); for j = 1:n, B = B + r(j) * el_without(p, p(j), e(j)); end, if ~isempty(k), c = conv(k(:).', A); m = max(numel(c), n); B = [zeros(1, m - n) B] + [zeros(1, m - numel(c)) c]; end
    f = find(B, 1); if isempty(f), f = numel(B); end, B = B(f:end); if el_paired(p) && max([0 abs(imag(B))]) <= 1e-10 * max(abs(B)), B = real(B); end, varargout = {B, A}; return;
  end
  el_check(isvector(b) && isvector(a) && any(a), 'residue', 'the inputs must be vectors, and A must not be zero'); b = b(:).'; a = a(:).'; a = a(find(a, 1):end); f = find(b, 1); if isempty(f), b = 0; else, b = b(f:end); end, b = b / a(1); a = a / a(1); n = numel(a) - 1;
  if numel(b) > n, [k, c] = deconv(b, a); c = c(end-n+1:end); else, k = []; c = [zeros(1, n - numel(b)) b]; end
  p = roots(a); [m, i] = mpoles(p); p = p(i); s = find(m == 1); t = [s(2:end) - 1; n]; g = zeros(numel(s), 1); for j = 1:numel(s), g(j) = mean(p(s(j):t(j))); end, if isreal(a), z = abs(imag(g)) <= 1e-8 * abs(g); g(z) = real(g(z)); end
  [~, o] = sortrows([-round(abs(g) / max([abs(g); realmin]) * 1e8), -imag(g)]); q = zeros(n, 1); e = q; w = 0; for j = o(:).', l = t(j) - s(j) + 1; q(w+1:w+l) = g(j); e(w+1:w+l) = 1:l; w = w + l; end
  M = zeros(n); for j = 1:n, M(:, j) = el_without(q, q(j), e(j)).'; end, u = max(abs(M), [], 1); u(u == 0) = 1; r = ((M ./ u) \ c.') ./ u.'; if isreal(a) && isreal(b), r(imag(q) == 0) = real(r(imag(q) == 0)); end
  varargout = {r, q, k, e};
end
% The coefficients of the product of (s - p) without m of the poles nearest to z, with leading zeros.
function c = el_without(p, z, m)
  n = numel(p); [~, o] = sort(abs(p - z)); v = p(o(m+1:end)); c = 1; for k = 1:numel(v), c = [c 0] - v(k) * [0 c]; end, c = [zeros(1, n - numel(c)) c];
end
function tf = el_paired(p), a = sort(p(imag(p) > 0)); b = sort(conj(p(imag(p) < 0))); tf = numel(a) == numel(b) && all(abs(a - b) <= 1e-8 * abs(a)); end
% Ref: Golub & Van Loan, Matrix Computations, 4th ed. (2013), 9.3.1.
function [num, den] = padecoef(T, n)
  if nargin < 2, n = 1; end, el_check(isnumeric(T) && isreal(T) && isscalar(T) && T >= 0, 'padecoef', 'the delay must be a scalar that is not negative'); el_check(isnumeric(n) && isreal(n) && isscalar(n) && n >= 0 && n == fix(n), 'padecoef', 'the order must be a nonnegative integer');
  n = double(n); c = ones(1, n + 1); for k = n-1:-1:0, c(n + 1 - k) = c(n - k) * (2 * n - k) * (k + 1) / (n - k); end, k = n:-1:0; num = c .* (-T).^k; den = c .* T.^k;
end
function [q, d] = polyder(p, a)
  el_check(isvector(p) && (nargin < 2 || isvector(a)), 'polyder', 'the input must be a vector'); if nargin > 1 && nargout < 2, p = conv(p, a); end
  if nargout < 2, q = el_derivative(p); return; end, el_check(nargin > 1, 'polyder', 'a quotient needs two polynomials'); u = conv(el_derivative(p), a); v = conv(p, el_derivative(a)); m = max(numel(u), numel(v)); q = [zeros(1, m - numel(u)) u(:).'] - [zeros(1, m - numel(v)) v(:).']; k = find(q, 1); if isempty(k), k = m; end, q = q(k:end); d = conv(a, a);
end
function q = el_derivative(p)
  p = p(:).'; n = numel(p) - 1; if n < 0, q = []; elseif n < 1, q = 0; else, q = p(1:n) .* reshape(n:-1:1, size(p(1:n))); end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryPolynomial_H
