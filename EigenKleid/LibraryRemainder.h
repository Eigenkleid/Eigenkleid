// EigenKleid: script functions for complex integers, and the settings of the sparse solvers.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryRemainder_H
#define EigenKleid_LibraryRemainder_H

namespace EigenKleid {
namespace internal {

static constexpr const char scriptRemainder[] = R"EL(
% The greatest common divisor of complex integers, by division with the nearest complex integer.
function varargout = el_gaussgcd(varargin)
  el_check(nargout <= nargin + 1, 'gcd', 'too many outputs'); el_check(all(cellfun(@(x) isfloat(x) && all(isfinite(x(:))) && all(real(x(:)) == fix(real(x(:)))) && all(imag(x(:)) == fix(imag(x(:)))), varargin)), 'gcd', 'the inputs must be complex integers');
  g = varargin{1}; f = cell(1, nargin); f{1} = ones(size(g));
  for k = 2:nargin
    b = varargin{k}; if isscalar(g) && ~isscalar(b), g = repmat(g, size(b)); for j = 1:k-1, f{j} = repmat(f{j}, size(b)); end, elseif isscalar(b), b = repmat(b, size(g)); end, el_check(isequal(size(g), size(b)), 'gcd', 'the inputs must have the same size or be scalars');
    x = ones(size(g)); y = zeros(size(g)); for i = 1:numel(g), [g(i), x(i), y(i)] = el_gausspair(g(i), b(i)); end, for j = 1:k-1, f{j} = f{j} .* x; end, f{k} = y;
  end
  varargout = [{g} f]; varargout = varargout(1:max(nargout, 1));
end
function [a, x, y] = el_gausspair(a, b)
  x = 1; y = 0; u = 0; v = 1; size2 = @(z) real(z) * real(z) + imag(z) * imag(z); if size2(b) > size2(a), [a, b] = deal(b, a); [x, u] = deal(u, x); [y, v] = deal(v, y); end
  while b ~= 0
    % The nearest complex integer, with halves up, from whole numbers: a complex division can round differently on each computer.
    d = size2(b); q = complex(floor((2 * (real(a) * real(b) + imag(a) * imag(b)) + d) / (2 * d)), floor((2 * (imag(a) * real(b) - real(a) * imag(b)) + d) / (2 * d))); [a, b] = deal(b, a - q * b); [x, u] = deal(u, x - q * u); [y, v] = deal(v, y - q * v);
  end
end
function t = el_turntriangles(x, y, t), k = (x(t(:, 2)) - x(t(:, 1))) .* (y(t(:, 3)) - y(t(:, 1))) < (x(t(:, 3)) - x(t(:, 1))) .* (y(t(:, 2)) - y(t(:, 1))); t(k, [2 3]) = t(k, [3 2]); end
% A cubic surface on each triangle, cut at its centroid, with continuous first derivatives. The gradients at the points make
% the integral of the squared second derivatives along the edges small.
% Ref: Nielson, Math. Comput. 40 (1983) 253; Alfeld, Comput. Aided Geom. Des. 1 (1984) 169.
% https://doi.org/10.1090/s0025-5718-1983-0679444-7
% https://doi.org/10.1016/0167-8396(84)90029-3
function r = el_cloughtocher(x, y, v, xq, yq)
  t = delaunay(x, y); n = numel(x); used = unique(t(:)); E = unique(sort([t(:, [1 2]); t(:, [2 3]); t(:, [3 1])], 2), 'rows'); a = E(:, 1); b = E(:, 2); dx = x(b) - x(a); dy = y(b) - y(a); c = 1 ./ hypot(dx, dy).^3; df = v(b) - v(a);
  G = @(i, j, w) sparse([i; i; i + n; i + n], [j; j + n; j; j + n], [w .* dx .* dx; w .* dx .* dy; w .* dy .* dx; w .* dy .* dy], 2 * n, 2 * n); A = G(a, a, 2 * c) + G(b, b, 2 * c) + G(a, b, c) + G(b, a, c); R = accumarray([a; b; a + n; b + n], 3 * [c .* df .* dx; c .* df .* dx; c .* df .* dy; c .* df .* dy], [2 * n 1]);
  k = [used; used + n]; g = zeros(2 * n, 1, 'like', v); g(k) = A(k, k) \ R(k); gx = g(1:n); gy = g(n+1:2*n);
  [s, L] = tsearchn([x y], t, [xq yq]); r = NaN(numel(xq), 1); if ~isreal(v), r = complex(r); end, in = find(~isnan(s)); if isempty(in), return; end, T = t(s(in), :); L = L(in, :); [~, q] = min(L, [], 2);
  m = numel(in); at = (1:m)'; P = [2 3 1; 3 1 2; 1 2 3]; P = P(q, :); I = zeros(m, 3); M = I; for j = 1:3, I(:, j) = T(at + (P(:, j) - 1) * m); M(:, j) = L(at + (P(:, j) - 1) * m); end   % the query is in the part at the edge of the first two corners
  pick = @(w, j) reshape(w(I(:, j)), [], 1); X = [pick(x, 1) pick(x, 2) pick(x, 3)]; Y = [pick(y, 1) pick(y, 2) pick(y, 3)]; F = [pick(v, 1) pick(v, 2) pick(v, 3)]; U = [pick(gx, 1) pick(gx, 2) pick(gx, 3)]; W = [pick(gy, 1) pick(gy, 2) pick(gy, 3)]; X0 = sum(X, 2) / 3; Y0 = sum(Y, 2) / 3;
  e = @(i, j) F(:, i) + (U(:, i) .* (X(:, j) - X(:, i)) + W(:, i) .* (Y(:, j) - Y(:, i))) / 3; o = F + (U .* (X0 - X) + W .* (Y0 - Y)) / 3;
  mid = @(i, j) el_ctmiddle(X(:, i), Y(:, i), X(:, j), Y(:, j), X0, Y0, F(:, i), F(:, j), e(i, j), e(j, i), o(:, i), o(:, j)); m12 = mid(1, 2); m23 = mid(2, 3); m31 = mid(3, 1);
  d1 = (o(:, 1) + m12 + m31) / 3; d2 = (o(:, 2) + m12 + m23) / 3; d3 = (o(:, 3) + m23 + m31) / 3; f0 = (d1 + d2 + d3) / 3; w = 3 * M(:, 3); u1 = M(:, 1) - M(:, 3); u2 = M(:, 2) - M(:, 3);
  r(in) = F(:, 1) .* u1.^3 + F(:, 2) .* u2.^3 + f0 .* w.^3 + 3 * (e(1, 2) .* u1.^2 .* u2 + e(2, 1) .* u1 .* u2.^2 + o(:, 1) .* u1.^2 .* w + o(:, 2) .* u2.^2 .* w + d1 .* u1 .* w.^2 + d2 .* u2 .* w.^2) + 6 * m12 .* u1 .* u2 .* w;
end
% The middle coefficient that makes the derivative across the edge linear along the edge.
function m = el_ctmiddle(x1, y1, x2, y2, x0, y0, f1, f2, e12, e21, o1, o2)
  s = ((x0 - x1) .* (x2 - x1) + (y0 - y1) .* (y2 - y1)) ./ ((x2 - x1).^2 + (y2 - y1).^2); m = e12 + s .* (e21 - e12) + ((o1 - f1) - s .* (e12 - f1) + (o2 - e21) - s .* (f2 - e21)) / 2;
end
% The settings are kept for the session. piv_tol is the pivot threshold of lu(S) with four outputs; the others have no use here.
function varargout = spparms(varargin)
  persistent now; names = {'spumoni', 'ths_rel', 'ths_abs', 'exact_d', 'supernd', 'rreduce', 'wh_frac', 'autommd', 'autoamd', 'piv_tol', 'bandden', 'umfpack', 'sym_tol'}; start = [0 1 1 0 3 3 0.5 1 1 0.1 0.5 1 0.001]'; if isempty(now), now = start; end
  el_check(nargin < 3 && nargout < 3, 'spparms', 'too many arguments');
  if nargin == 0
    if nargout == 0, for k = 1:13, fprintf('%-8s %g\n', names{k}, now(k)); end, elseif nargout == 1, varargout = {now}; else, varargout = {char(names), now}; end, return;
  end
  a = varargin{1};
  if nargin == 1 && isnumeric(a), el_check(isreal(a) && numel(a) <= 13, 'spparms', 'at most 13 real values are possible'); now(1:numel(a)) = double(a(:)); return; end
  el_check(ischar(a) || isstring(a), 'spparms', 'the name of a setting is needed'); a = lower(char(a));
  if nargin == 1 && strcmp(a, 'default'), now = start; return; elseif nargin == 1 && strcmp(a, 'tight'), now = start; now(3:6) = [0 1 1 1]; return; end
  k = find(strcmp(names, a)); el_check(~isempty(k), 'spparms', 'unknown setting'); if nargin == 1, varargout = {now(k)}; return; end
  b = varargin{2}; el_check(isnumeric(b) && isscalar(b) && isreal(b), 'spparms', 'the value must be a real number'); now(k) = double(b);
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryRemainder_H
