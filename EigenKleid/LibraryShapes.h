// EigenKleid: script functions for geometry, differences on grids, and the data of volume and stream plots.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryShapes_H
#define EigenKleid_LibraryShapes_H

namespace EigenKleid {
namespace internal {

// ---- geometry ----
static constexpr const char scriptGeometry[] = R"EL(
function c = el_coords(name, least, a)
  if isscalar(a) && ismatrix(a{1}) && any(size(a{1}, 2) == least:3), x = a{1}; a = cell(1, size(x, 2)); for k = 1:numel(a), a{k} = x(:, k); end, end
  el_check(any(numel(a) == least:3), name, 'invalid number of arguments'); el_samesize(name, a{:}); c = a; k = find(cellfun(@numel, a) ~= 1, 1);
  if ~isempty(k), s = size(a{k}); for j = 1:numel(a), if isscalar(a{j}), c{j} = repmat(a{j}, s); end, end, end
end
function [t, p, r] = cart2sph(varargin), c = el_coords('cart2sph', 3, varargin); h = el_length(c{1:2}); r = el_length(c{:}); p = atan2(c{3}, h); t = atan2(c{2}, c{1}); end
% Without the rounding errors of repeated hypot, but with its range.
function r = el_length(x, varargin), r = double(x).^2; h = abs(x); for k = 1:numel(varargin), r = r + double(varargin{k}).^2; h = hypot(h, varargin{k}); end, r = cast(sqrt(r), class(h)); k = h > 1e150 | h < 1e-150 | isnan(h); r(k) = h(k); end
function [x, y, z] = sph2cart(varargin), c = el_coords('sph2cart', 3, varargin); z = c{3} .* sin(c{2}); h = c{3} .* cos(c{2}); x = h .* cos(c{1}); y = h .* sin(c{1}); end
function [t, r, z] = cart2pol(varargin), c = el_coords('cart2pol', 2, varargin); t = atan2(c{2}, c{1}); r = hypot(c{1}, c{2}); if numel(c) > 2, z = c{3}; end, end
function [x, y, z] = pol2cart(varargin), c = el_coords('pol2cart', 2, varargin); x = c{2} .* cos(c{1}); y = c{2} .* sin(c{1}); if numel(c) > 2, z = c{3}; end, end
function R = rotx(a), [s, c] = el_turn('rotx', a); R = [1 0 0; 0 c -s; 0 s c]; end
function R = roty(a), [s, c] = el_turn('roty', a); R = [c 0 s; 0 1 0; -s 0 c]; end
function R = rotz(a), [s, c] = el_turn('rotz', a); R = [c -s 0; s c 0; 0 0 1]; end
function [s, c] = el_turn(name, a), el_check(isnumeric(a) && isscalar(a) && isreal(a), name, 'the angle must be a real scalar in degrees'); s = sind(a); c = cosd(a); end
function a = polyarea(x, y, dim)
  el_check(nargin > 1 && isequal(size(x), size(y)) || isvector(x) && isvector(y) && numel(x) == numel(y), 'polyarea', 'x and y must have the same size'); if ~isequal(size(x), size(y)), x = x(:); y = y(:); end
  if nargin < 3, dim = el_dim(x); end, k = circshift(1:size(x, dim), -1); s = repmat({':'}, 1, max(ndims(x), dim)); s{dim} = k; a = abs(sum(x .* y(s{:}) - x(s{:}) .* y, dim)) / 2;
end
% The rows are [position size]; the number of dimensions is half the number of columns.
function r = rectint(a, b)
  d = size(a, 2) / 2; el_check(nargin == 2 && isnumeric(a) && isnumeric(b) && ismatrix(a) && ismatrix(b) && d >= 1 && d == fix(d) && size(b, 2) == 2 * d, 'rectint', 'the rectangles must be the rows [x y width height] of two matrices');
  el_check(all(all(a(:, d+1:end) >= 0)) && all(all(b(:, d+1:end) >= 0)), 'rectint', 'the sizes must not be negative'); r = ones(size(a, 1), size(b, 1));
  for k = 1:d, p = b(:, k).'; r = r .* max(min(a(:, k) + a(:, d+k), p + b(:, d+k).') - max(a(:, k), p), 0); end
end
% Counts the edges that a horizontal ray crosses; loops are separated by NaN.
function [in, on] = inpolygon(x, y, xv, yv)
  el_check(nargin == 4 && isnumeric(x) && isnumeric(y) && isreal(x) && isreal(y) && isequal(size(x), size(y)), 'inpolygon', 'x and y must be real and have the same size');
  el_check(isnumeric(xv) && isnumeric(yv) && isreal(xv) && isreal(yv) && numel(xv) == numel(yv) && isvector(xv) && isvector(yv), 'inpolygon', 'the vertices must be real vectors with the same number of elements');
  x = double(x); y = double(y); xv = double(xv(:)); yv = double(yv(:)); in = false(size(x)); on = in; stop = [find(isnan(xv) | isnan(yv)); numel(xv) + 1]; from = 1;
  tol = 4 * eps * max([1; abs(xv(~isnan(xv))); abs(yv(~isnan(yv)))])^2;
  for s = stop.'
    p = from:s-1; from = s + 1; if isempty(p), continue; end, q = p([2:end 1]);
    for k = 1:numel(p)
      a = xv(p(k)); b = yv(p(k)); c = xv(q(k)) - a; d = yv(q(k)) - b; w = c * (y - b) - d * (x - a);
      on = on | abs(w) <= tol & x >= min(a, a + c) - eps(a) & x <= max(a, a + c) + eps(a) & y >= min(b, b + d) - eps(b) & y <= max(b, b + d) + eps(b);
      if d ~= 0, e = (b > y) ~= (yv(q(k)) > y); if d > 0, e = e & w > 0; else, e = e & w < 0; end, in = xor(in, e); end
    end
  end
  in = in | on;
end
function t = delaunayn(x, varargin)
  el_check(isnumeric(x) && isreal(x) && ismatrix(x) && ~isempty(x), 'delaunayn', 'the points must be the rows of a real numeric matrix'); x = double(full(x)); el_check(all(isfinite(x(:))), 'delaunayn', 'the points must be finite');
  el_check(size(x, 1) > size(x, 2), 'delaunayn', 'more points than dimensions are needed'); el_check(size(x, 2) <= 10, 'delaunayn', 'at most 10 dimensions are supported');
  if size(x, 2) == 1, [s, p] = sort(x); p = p([true; diff(s) > 0]); t = [p(1:end-1) p(2:end)]; else, t = el_simplices(x); end
  if isempty(t), error('EigenKleid:delaunayn:degenerate', 'delaunayn: the points are in a line, a plane or a hyperplane'); end
end
% The convex hull in any dimension: the facets that belong to one simplex of the Delaunay triangulation. A facet with
% points on both sides comes from a flat simplex that the triangulation leaves out.
function [f, v] = el_hull(x)
  t = delaunayn(x); x = double(x); n = size(x, 2); f = zeros(0, n); v = 0; for k = 1:n+1, f = [f; t(:, [1:k-1, k+1:n+1])]; end
  [f, ~, j] = unique(sort(f, 2), 'rows'); f = f(accumarray(j, 1) == 1, :); keep = true(size(f, 1), 1); tol = 1e-10 * max(max(abs(x - x(1, :)), [], 1));
  for k = 1:size(f, 1), q = x(f(k, :), :); w = null(q(2:end, :) - q(1, :)); h = (x - q(1, :)) * w(:, 1); keep(k) = size(w, 2) == 1 && (all(h <= tol) || all(h >= -tol)); end, f = f(keep, :);
  if nargout > 1, for k = 1:size(t, 1), v = v + abs(det(x(t(k, 2:end), :) - x(t(k, 1), :))); end, v = v / factorial(n); end
end
function [k, p] = tsearchn(x, t, q)
  el_check(nargin == 3 && isnumeric(x) && isnumeric(t) && isnumeric(q), 'tsearchn', 'points, simplices and query points are needed'); el_check(size(x, 2) == size(q, 2) && size(t, 2) == size(x, 2) + 1, 'tsearchn', 'the numbers of columns do not match');
  el_check(all(t(:) >= 1 & t(:) == fix(t(:)) & t(:) <= size(x, 1)), 'tsearchn', 'the simplices refer to points that do not exist'); [k, p] = el_simplexsearch(double(x), double(t), double(q));
end
function [k, d] = dsearchn(x, varargin)
  el_check(any(numel(varargin) == 1:3), 'dsearchn', 'points and query points are needed'); if isscalar(varargin), q = varargin{1}; t = []; else, t = varargin{1}; q = varargin{2}; end
  el_check(isnumeric(x) && isnumeric(q) && isreal(x) && isreal(q) && size(x, 2) == size(q, 2), 'dsearchn', 'the points must have the same number of columns'); n = size(q, 1); k = zeros(n, 1); d = k; x = double(x).'; q = double(q).';
  for j = 1:n, [d(j), k(j)] = min(sum((x - q(:, j)).^2, 1)); end, d = sqrt(d);
  if numel(varargin) == 3, out = isnan(tsearchn(x.', t, q.')); k(out) = varargin{3}; d(out) = varargin{3}; end
end
function v = griddatan(x, y, q, method, varargin)
  if nargin < 4 || isempty(method), method = 'linear'; end, el_check(nargin > 2 && isnumeric(x) && isnumeric(y) && isnumeric(q) && size(x, 1) > size(x, 2), 'griddatan', 'more points than dimensions are needed');
  el_check(iscolumn(y) && numel(y) == size(x, 1), 'griddatan', 'the values must be a column with one element for each point'); el_check(size(q, 2) == size(x, 2), 'griddatan', 'the points and the query points must have the same number of columns'); el_check(ischar(method) || isstring(method), 'griddatan', 'the method must be text');
  if size(x, 2) == 2 && any(strcmpi(method, {'natural', 'cubic', 'v4'})), v = griddata(x(:, 1), x(:, 2), y, q(:, 1), q(:, 2), method); return; end
  switch lower(char(method))
    case 'nearest', v = y(dsearchn(x, q));
    case 'linear', t = delaunayn(x); [k, p] = tsearchn(x, t, q); v = NaN(size(q, 1), 1); if ~isreal(y), v = complex(v); end, in = ~isnan(k); v(in) = sum(reshape(y(t(k(in), :)), [], size(t, 2)) .* p(in, :), 2);
    otherwise, error('EigenKleid:griddatan:notSupported', 'griddatan: only the methods linear and nearest are supported');
  end
end
% v4: Green functions of the biharmonic operator. Ref: Sandwell, Geophys. Res. Lett. 14 (1987) 139.
% https://doi.org/10.1029/gl014i002p00139
function [vq, xo, yo] = griddata(x, y, v, varargin)
  method = 'linear'; a = varargin; if ~isempty(a) && (ischar(a{end}) || isstring(a{end})), method = a{end}; a(end) = []; end
  if numel(a) == 4   % x, y, z, values and three coordinates of the query points
    q = a(2:4); if ~isequal(size(q{1}), size(q{2}), size(q{3})), [q{1:3}] = meshgrid(q{:}); end
    vq = reshape(griddatan([x(:) y(:) v(:)], a{1}(:), [q{1}(:) q{2}(:) q{3}(:)], method), size(q{1})); xo = q{1}; yo = q{2}; return;
  end
  el_check(numel(a) == 2, 'griddata', 'invalid number of arguments'); xq = a{1}; yq = a{2}; if isvector(x) && isvector(y) && ~isvector(v), [x, y] = meshgrid(x, y); end
  x = x(:); y = y(:); v = v(:); el_check(numel(x) == numel(y) && numel(x) == numel(v), 'griddata', 'the points and values must have the same number of elements');
  if ~isequal(size(xq), size(yq)), [xq, yq] = meshgrid(xq, yq); end, vq = NaN(size(xq)); if ~isreal(v), vq = complex(vq); end, xo = xq; yo = yq;
  switch lower(char(method))
    case 'nearest', for k = 1:numel(xq), [~, j] = min((x - xq(k)).^2 + (y - yq(k)).^2); vq(k) = v(j); end
    case 'v4', g = el_biharmonic(hypot(x - x.', y - y.')); w = g \ v; for k = 1:numel(xq), vq(k) = el_biharmonic(hypot(xq(k) - x.', yq(k) - y.')) * w; end
    case 'linear'
      t = delaunay(x, y);
      for k = 1:size(t, 1)
        a = t(k, 1); b = t(k, 2); c = t(k, 3); in = find(xq >= min(x(t(k, :))) & xq <= max(x(t(k, :))) & yq >= min(y(t(k, :))) & yq <= max(y(t(k, :)))); w = (x(b) - x(a)) * (y(c) - y(a)) - (x(c) - x(a)) * (y(b) - y(a));
        p = ((xq(in) - x(a)) * (y(c) - y(a)) - (yq(in) - y(a)) * (x(c) - x(a))) / w; q = ((yq(in) - y(a)) * (x(b) - x(a)) - (xq(in) - x(a)) * (y(b) - y(a))) / w; ok = p >= -1e-12 & q >= -1e-12 & p + q <= 1 + 1e-12; vq(in(ok)) = v(a) + p(ok) * (v(b) - v(a)) + q(ok) * (v(c) - v(a));
      end
    case 'natural', t = delaunay(x, y); k = tsearchn([x y], t, [xq(:) yq(:)]); [i, j, w] = el_naturalweights(x, y, el_turntriangles(x, y, t), double(xq(:)), double(yq(:)), k); r = accumarray(i, w .* reshape(v(j), [], 1), [numel(xq) 1]); r(isnan(k)) = NaN; vq(:) = r;
    case 'cubic', vq(:) = el_cloughtocher(x, y, double(v), double(xq(:)), double(yq(:)));
    otherwise, error('EigenKleid:griddata:notSupported', 'griddata: the methods are linear, nearest, natural, cubic and v4');
  end
end
function v = griddata3(x, y, z, v, xq, yq, zq, varargin), v = griddata(x, y, z, v, xq, yq, zq, varargin{:}); end
function g = el_biharmonic(r), g = r.^2 .* (log(r) - 1); g(r == 0) = 0; end
% The edges between the points and, for the points on the hull, rays to the outside.
function varargout = voronoi(varargin)
  a = varargin; ax = {}; if ~isempty(a) && isobject(a{1}), ax = a(1); a(1) = []; end, style = {}; if ~isempty(a) && (ischar(a{end}) || isstring(a{end})), style = a(end); a(end) = []; end
  if isscalar(a) && ismatrix(a{1}) && size(a{1}, 2) == 2, a = {a{1}(:, 1), a{1}(:, 2)}; end
  el_check(numel(a) == 2 && isnumeric(a{1}) && isnumeric(a{2}) && isreal(a{1}) && isreal(a{2}) && isvector(a{1}) && isvector(a{2}) && numel(a{1}) == numel(a{2}), 'voronoi', 'x and y must be real vectors with the same number of elements'); x = double(a{1}(:)); y = double(a{2}(:));
  P = unique([x y], 'rows'); el_check(size(P, 1) > 1 && all(isfinite(P(:))), 'voronoi', 'at least two different points are needed'); size0 = max(max(P, [], 1) - min(P, [], 1)); mid = (max(P, [], 1) + min(P, [], 1)) / 2;
  if size(P, 1) == 2
    n = [P(1, 2) - P(2, 2), P(2, 1) - P(1, 1)]; n = n / max(abs(n)) * 1.2 * size0; A = mid - n * sign(n(1) + (n(1) == 0) * n(2)); B = 2 * mid - A;
  else
    T = delaunay(P(:, 1), P(:, 2)); o = P(T(:, 1), :); b = P(T(:, 2), :) - o; d = P(T(:, 3), :) - o; w = 2 * (b(:, 1) .* d(:, 2) - b(:, 2) .* d(:, 1)); nb = sum(b.^2, 2); nd = sum(d.^2, 2); C = o + [d(:, 2) .* nb - b(:, 2) .* nd, b(:, 1) .* nd - d(:, 1) .* nb] ./ w;
    m = size(T, 1); E = [T(:, [1 2]); T(:, [2 3]); T(:, [3 1])]; third = [T(:, 3); T(:, 1); T(:, 2)]; owner = repmat((1:m)', 3, 1); [~, ~, j] = unique(sort(E, 2), 'rows'); [j, p] = sort(j); two = find(diff(j) == 0); hull = true(size(j)); hull([two; two + 1]) = false; hull = p(hull);
    A = C(owner(p(two)), :); B = C(owner(p(two + 1)), :); keep = max(abs(A - B), [], 2) > 1e-10 * size0; A = A(keep, :); B = B(keep, :);
    e = P(E(hull, 2), :) - P(E(hull, 1), :); n = [e(:, 2), -e(:, 1)] ./ hypot(e(:, 1), e(:, 2)); s = sum(n .* (P(third(hull), :) - P(E(hull, 1), :)), 2); n(s > 0, :) = -n(s > 0, :);
    c = C(owner(hull), :); A = [c + n .* (3 * size0 + hypot(c(:, 1) - mid(1), c(:, 2) - mid(2))); A]; B = [c; B];
  end
  vx = [A(:, 1).'; B(:, 1).']; vy = [A(:, 2).'; B(:, 2).']; if nargout > 1, varargout = {vx, vy}; return; end
  if isempty(style), style = {'b-'}; end, h = plot(ax{:}, reshape([vx; NaN(1, size(vx, 2))], [], 1), reshape([vy; NaN(1, size(vy, 2))], [], 1), style{:}, x, y, 'b.'); if nargout > 0, varargout = {h}; end
end
)EL";

// ---- differences, sums and arrays ----
static constexpr const char scriptGrids[] = R"EL(
function [x, y, dim] = el_trapzargs(name, a)
  el_check(any(numel(a) == 1:3), name, 'invalid number of arguments'); x = 1; dim = [];
  if isscalar(a), y = a{1}; elseif numel(a) == 3, [x, y, dim] = deal(a{:}); elseif isscalar(a{2}) && ~isscalar(a{1}), [y, dim] = deal(a{:}); else, [x, y] = deal(a{:}); end
  if isempty(dim), dim = el_dim(y); end, el_check(isnumeric(dim) && isscalar(dim) && dim == fix(dim) && dim >= 1, name, 'the dimension must be a positive integer'); if isempty(x), x = 1; end, n = size(y, dim);
  if ~isscalar(x)
    if isvector(x) && numel(x) == n, r = ones(1, max(ndims(y), max(dim, 2))); r(dim) = n - 1; x = reshape(diff(x(:)), r); else, el_check(isequal(size(x), size(y)), name, 'x must be a vector with one element for each sample, or have the size of y'); x = diff(x, 1, dim); end
  end
  s = repmat({':'}, 1, max(ndims(y), dim)); a = s; a{dim} = 1:n-1; b = s; b{dim} = 2:n; y = (y(a{:}) + y(b{:})) / 2;
end
function z = trapz(varargin), [x, m, dim] = el_trapzargs('trapz', varargin); if isscalar(x), z = x * sum(m, dim); else, z = sum(x .* m, dim); end, end
function z = cumtrapz(varargin), [x, m, dim] = el_trapzargs('cumtrapz', varargin); r = size(m); r(end+1:dim) = 1; r(dim) = 1; z = cat(dim, zeros(r), cumsum(x .* m, dim)); end
% Half the mean of the second derivatives. At the ends the second derivative is extrapolated linearly.
function L = del2(U, varargin)
  el_check(nargin > 0 && isnumeric(U), 'del2', 'a numeric array is needed'); if ~isa(U, 'single'), U = double(U); end, d = ndims(U); h = varargin; if isempty(h), h = {1}; end, if isscalar(h) && isscalar(h{1}), h = repmat(h, 1, d); end
  if isscalar(h) && isvector(U), k = el_dim(U); h = repmat(h, 1, d); if k == 1, h{1} = 1; else, h{2} = 1; end, end
  el_check(numel(h) == d, 'del2', 'one spacing for each dimension is needed'); h = h([2 1 3:d]); L = zeros(size(U), 'like', U);
  for k = 1:d
    n = size(U, k); x = double(h{k}); el_check(isscalar(x) || isvector(x) && numel(x) == n, 'del2', 'a spacing must be a scalar or a vector with one element for each grid point'); if n < 3, continue; end, if isscalar(x), x = (0:n-1) * x; end
    x = x(:); p = [k, 1:k-1, k+1:d]; v = permute(U, p); s = size(v); v = reshape(v, n, []); w = diff(x); D = zeros(size(v), 'like', v); g = diff(v, 1, 1) ./ w; D(2:n-1, :) = 2 * diff(g, 1, 1) ./ (w(1:n-2) + w(2:n-1));
    if n == 3, D([1 3], :) = D([2 2], :); else, D(1, :) = D(2, :) - w(1) / w(2) * (D(3, :) - D(2, :)); D(n, :) = D(n-1, :) + w(n-1) / w(n-2) * (D(n-1, :) - D(n-2, :)); end
    L = L + ipermute(reshape(D, s), p);
  end
  L = L / (2 * d);
end
function [tf, delta] = isuniform(v)
  el_check(nargin == 1 && (isnumeric(v) || islogical(v) || ischar(v)) && isreal(v) && (isvector(v) || isempty(v)), 'isuniform', 'a real vector is needed'); if ~isfloat(v), v = double(v); end, v = v(:); n = numel(v); tf = false; delta = cast(NaN, class(v)); if n < 2 || ~all(isfinite(v)), return; end
  d = diff(v); s = (v(n) - v(1)) / (n - 1); tf = all(abs(d - s) <= 4 * eps(max(abs(v)))) && all(sign(d) == sign(s)); if tf, delta = s; end
end
function y = logspace(a, b, n)
  el_check(nargin > 1 && isscalar(a) && isscalar(b) && isnumeric(a) && isnumeric(b), 'logspace', 'the ends must be numeric scalars'); if nargin < 3, n = 50; end, el_check(isnumeric(n) && isscalar(n) && isreal(n) && ~isnan(n), 'logspace', 'the number of points must be a real scalar');
  if isequal(b, pi), b = log10(b); end, n = max(floor(double(n)), 0); y = linspace(a, b, n);
  if n > 2 && ~all(isfinite([a b])) && a ~= -b && a ~= b, y(2:n-1) = a + (b - a) * (1:n-2) / (n - 1); end, y = 10 .^ y;
end
function p = nextpow2(n)
  el_check(isnumeric(n) && isreal(n), 'nextpow2', 'the input must be real numeric');
  if isfloat(n), [f, p] = log2(abs(n)); p = p - (f == 0.5); p(isinf(n)) = Inf; p(isnan(n)) = NaN; p = cast(p, class(n)); return; end
  a = abs(double(n)); [f, p] = log2(a); p = p - (f == 0.5); p(a == 0) = 0;
  if any(strcmp(class(n), {'int64', 'uint64'})), s = n < 0; q = n; if any(s(:)), q(s) = -q(s); end, up = p < 63 & cast(2 .^ min(p, 62), class(n)) < q; p(up) = p(up) + 1; down = p > 0 & p < 64 & cast(2 .^ max(p - 1, 0), class(n)) >= q; p(down) = p(down) - 1; end
  p = cast(p, class(n));
end
function r = blkdiag(varargin)
  if nargin == 0, r = []; return; end
  el_check(all(cellfun(@(a) (isnumeric(a) || islogical(a)) && ndims(a) == 2, varargin)), 'blkdiag', 'the inputs must be numeric matrices');
  n = numel(varargin); s = cellfun(@(a) size(a, 1), varargin); t = cellfun(@(a) size(a, 2), varargin); c = 'double'; k = find(cellfun(@isinteger, varargin), 1);
  if ~isempty(k), c = class(varargin{k}); elseif any(cellfun(@(a) isa(a, 'single'), varargin)), c = 'single'; end
  if any(cellfun(@issparse, varargin)), r = sparse(sum(s), sum(t)); else, r = zeros(sum(s), sum(t), c); end
  p = cumsum([0 s]); q = cumsum([0 t]);
  for k = 1:n, r(p(k)+1:p(k+1), q(k)+1:q(k+1)) = varargin{k}; end
end
function celldisp(c, name)
  el_check(nargin > 0 && iscell(c), 'celldisp', 'a cell array is needed'); if nargin < 2, name = inputname(1); end, el_check(ischar(name) || isstring(name), 'celldisp', 'the name must be text'); name = char(name); s = size(c); i = cell(1, ndims(c));
  for k = 1:numel(c)
    if isvector(c), at = int2str(k); else, [i{:}] = ind2sub(s, k); at = strjoin(cellfun(@int2str, i, 'UniformOutput', false), ','); end, t = [name '{' at '}'];
    if iscell(c{k}), celldisp(c{k}, t); elseif isempty(c{k}), fprintf('%s = [](%dx%d)\n', t, size(c{k}, 1), size(c{k}, 2)); else, fprintf('%s = \n\n', t); disp(c{k}); fprintf('\n'); end
  end
end
)EL";

// ---- data of plots, volumes and streams ----
static constexpr const char scriptVolumes[] = R"EL(
% Each line has a head (level, number of points) followed by its points.
function [c, v] = contourc(varargin)
  a = varargin; el_check(any(numel(a) == 1:4), 'contourc', 'invalid number of arguments'); v = 10; if any(numel(a) == [2 4]), v = a{end}; a(end) = []; end
  el_check(all(cellfun(@(q) (isnumeric(q) || islogical(q)) && isreal(q) && ismatrix(q), a)) && isnumeric(v) && isreal(v), 'contourc', 'x, y, z and the levels must be real matrices'); z = double(full(a{end})); [m, n] = size(z); el_check(m > 1 && n > 1, 'contourc', 'z must have at least two rows and two columns');
  if isscalar(a), x = 1:n; y = 1:m; else, x = double(a{1}); y = double(a{2}); end
  if isvector(x) && numel(x) == n, x = repmat(reshape(x, 1, []), m, 1); end, if isvector(y) && numel(y) == m, y = repmat(y(:), 1, n); end, el_check(isequal(size(x), size(z)) && isequal(size(y), size(z)), 'contourc', 'the sizes of x, y and z do not agree');
  if isscalar(v), el_check(v >= 1 && v == fix(v), 'contourc', 'the number of levels must be a positive integer'); t = z(isfinite(z)); if isempty(t), t = 0; end, v = linspace(min(t), max(t), v + 2); v = v(2:end-1); if v(1) == v(end), v = v(1); end, else, v = unique(double(v(:).')); end
  c = el_contourlines(x, y, z, v);
end
% Unit normals from the differences along the rows and columns.
function varargout = surfnorm(varargin)
  a = varargin; if ~isempty(a) && isobject(a{1}), a(1) = []; end, el_check(any(numel(a) == [1 3]), 'surfnorm', 'z, or x, y and z are needed'); el_check(all(cellfun(@(q) isnumeric(q) && isreal(q) && ismatrix(q), a)), 'surfnorm', 'x, y and z must be real matrices');
  z = double(a{end}); el_check(all(size(z) > 1), 'surfnorm', 'z must have at least two rows and two columns'); if isscalar(a), [x, y] = meshgrid(1:size(z, 2), 1:size(z, 1)); else, x = double(a{1}); y = double(a{2}); if isvector(x) && isvector(y) && numel(x) == size(z, 2) && numel(y) == size(z, 1), [x, y] = meshgrid(x, y); end, end
  el_check(isequal(size(x), size(z)) && isequal(size(y), size(z)), 'surfnorm', 'x, y and z must have the same size'); [xu, xv] = gradient(x); [yu, yv] = gradient(y); [zu, zv] = gradient(z);
  nx = yu .* zv - zu .* yv; ny = zu .* xv - xu .* zv; nz = xu .* yv - yu .* xv; s = sqrt(nx.^2 + ny.^2 + nz.^2); s(s == 0) = 1; nx = nx ./ s; ny = ny ./ s; nz = nz ./ s;
  if nargout > 0, varargout = {nx, ny, nz}; else, surf(x, y, z); held = ishold; hold('on'); q = NaN(1, numel(z)); t = 0.1 * max([max(x(:)) - min(x(:)), max(y(:)) - min(y(:))]); plot3(reshape([x(:).'; x(:).' + t * nx(:).'; q], [], 1), reshape([y(:).'; y(:).' + t * ny(:).'; q], [], 1), reshape([z(:).'; z(:).' + t * nz(:).'; q], [], 1), 'r-'); if ~held, hold('off'); end, end
end
% The weights are a product of one factor for each dimension; the border values are repeated outside.
function v = smooth3(v, method, n, sd)
  el_check(nargin > 0 && (isnumeric(v) || islogical(v)) && ndims(v) == 3, 'smooth3', 'the data must have three dimensions'); if ~isfloat(v), v = double(v); end, if nargin < 2 || strcmp(method, ':'), method = 'box'; end, if nargin < 3 || ischar(n), n = 3; end, if nargin < 4 || ischar(sd), sd = 0.65; end
  el_check(ischar(method) || isstring(method), 'smooth3', 'the method must be text'); el_check(isnumeric(n) && isreal(n) && any(numel(n) == [1 3]) && all(n(:) >= 1 & mod(n(:), 2) == 1), 'smooth3', 'the sizes must be one or three positive odd integers'); el_check(isnumeric(sd) && isreal(sd) && any(numel(sd) == [1 3]) && all(sd(:) > 0), 'smooth3', 'the deviations must be one or three positive numbers');
  known = {'box', 'gaussian'}; k = find(strncmpi(known, char(method), max(numel(char(method)), 1))); el_check(isscalar(k), 'smooth3', 'unknown method'); if isscalar(n), n = [n n n]; end, if isscalar(sd), sd = [sd sd sd]; end, n = double(n);
  for j = 1:3
    r = (n(j) - 1) / 2; if k == 1, w = ones(1, n(j)); else, w = exp(-(-r:r).^2 / (2 * sd(j)^2)); end, w = w / sum(w); m = size(v, j); s = zeros(size(v), 'like', v); i = {':', ':', ':'}; for q = 1:n(j), i{j} = min(max((1:m) + q - 1 - r, 1), m); s = s + w(q) * v(i{:}); end, v = s;
  end
end
% The arguments (x, y, z, volume, ...): numbers after the volume, text options, and the coordinates as arrays.
function [X, Y, Z, V, rest, text] = el_volume(name, a)
  k = find(cellfun(@(q) ischar(q) || isstring(q), a), 1); text = {}; if ~isempty(k), text = cellfun(@char, a(k:end), 'UniformOutput', false); a = a(1:k-1); end, el_check(~isempty(a) && all(cellfun(@(q) isnumeric(q) || islogical(q), a)), name, 'the volume is needed');
  g = {[], [], []}; if numel(a) > 3, g = a(1:3); a(1:3) = []; end, V = a{1}; rest = a(2:end); if ~isfloat(V), V = double(V); end, el_check(ndims(V) == 3 && all(size(V) > 1) && isreal(V), name, 'the volume must have three dimensions'); s = size(V); o = s([2 1 3]); letters = 'xyz';
  for j = 1:3, if isempty(g{j}), g{j} = 1:o(j); end, if isvector(g{j}), el_check(numel(g{j}) == o(j), name, ['the size of ' letters(j) ' does not match the volume']); r = [1 1 1]; q = [2 1 3]; r(q(j)) = o(j); t = s; t(q(j)) = 1; g{j} = repmat(reshape(double(g{j}), r), t); end, el_check(isequal(size(g{j}), s), name, ['the size of ' letters(j) ' does not match the volume']); end, [X, Y, Z] = deal(g{:});
end
function v = el_volumelevel(rest, V), v = []; for k = 1:numel(rest), if ndims(rest{k}) < 3, v = rest{k}; end, end, if isempty(v), t = V(isfinite(V)); v = (min(t) + max(t)) / 2; end, v = double(v); el_check(isscalar(v), 'isosurface', 'the value must be a scalar'); end
% The parts of the six sides of a volume where the values are above (or below) the level.
function varargout = isocaps(varargin)
  [X, Y, Z, V, rest, text] = el_volume('isocaps', varargin); el_check(numel(rest) < 2, 'isocaps', 'too many arguments'); iso = el_volumelevel(rest, V); below = false; side = 'all'; sides = {'xmin', 'xmax', 'ymin', 'ymax', 'zmin', 'zmax'};
  for k = 1:numel(text), t = lower(text{k}); if any(strcmp(t, {'below', 'b'})), below = true; elseif any(strcmp(t, {'above', 'a'})), below = false; elseif any(strcmp(t, [{'all'} sides])), side = t; else, el_check(strcmp(t, 'verbose'), 'isocaps', 'unknown option'); end, end
  s = size(V); W = zeros(0, 4); F = zeros(0, 3); if below, sgn = -1; else, sgn = 1; end
  for k = 1:6
    if ~any(strcmp(side, {'all', sides{k}})), continue; end, i = {':', ':', ':'}; q = [2 2 1 1 3 3]; j = q(k); if mod(k, 2), i{j} = 1; else, i{j} = s(j); end
    v = squeeze(V(i{:})); G = [reshape(X(i{:}), [], 1) reshape(Y(i{:}), [], 1) reshape(Z(i{:}), [], 1) double(v(:))]; [m, n] = size(v); b = reshape(1:m*n, m, n); b = reshape(b(1:m-1, 1:n-1), [], 1); T = [b b+1 b+m+1; b b+m+1 b+m];
    u = reshape(v(T), [], 3); in = sgn * u > sgn * iso; c = sum(in, 2); A = T(c == 3, :); o = {[1 2 3], [2 3 1], [3 1 2]}; P = G(A.', :); f = reshape(1:3 * size(A, 1), 3, []).';
    for r = 1:3
      p = o{r}; one = T(c == 1 & in(:, r), p); two = T(c == 2 & ~in(:, r), p);                      % the corner r is alone
      a = G(one(:, 1), :); P1 = [a; el_capcut(a, G(one(:, 2), :), iso); el_capcut(a, G(one(:, 3), :), iso)]; w = size(one, 1); f = [f; size(P, 1) + [(1:w)' (1:w)'+w (1:w)'+2*w]]; P = [P; P1];
      a = G(two(:, 1), :); b1 = G(two(:, 2), :); b2 = G(two(:, 3), :); P1 = [el_capcut(a, b1, iso); b1; b2; el_capcut(a, b2, iso)]; w = size(two, 1); e = size(P, 1) + (1:w)'; f = [f; e e+w e+2*w; e e+2*w e+3*w]; P = [P; P1];
    end
    F = [F; f + size(W, 1)]; W = [W; P];
  end
  if isempty(F), F = zeros(0, 3); W = zeros(0, 4); else, [W, ~, j] = unique(W, 'rows'); F = reshape(j(F), [], 3); F = F(F(:, 1) ~= F(:, 2) & F(:, 2) ~= F(:, 3) & F(:, 1) ~= F(:, 3), :); end, c = W(:, 4); W = W(:, 1:3);
  if nargout > 1, varargout = {F, W, c}; elseif nargout == 1, varargout = {struct('faces', F, 'vertices', W, 'facevertexcdata', c)}; else, patch('Faces', F, 'Vertices', W, 'FaceVertexCData', c, 'FaceColor', 'interp', 'EdgeColor', 'none'); end
end
function p = el_capcut(a, b, iso), t = (iso - a(:, 4)) ./ (b(:, 4) - a(:, 4)); p = a + t .* (b - a); p(:, 4) = iso; end
% The vertices of the last argument, a matrix or a patch.
function [p, h] = el_volumepoints(name, q)
  h = []; if isobject(q) && isscalar(q) && isgraphics(q, 'patch'), h = q; p = get(q, 'Vertices'); elseif isstruct(q) && isfield(q, 'vertices'), p = q.vertices; else, p = q; end, el_check(isnumeric(p) && ismatrix(p) && size(p, 2) == 3, name, 'the last argument must be a list of vertices or a patch');
end
% The normals point to smaller values.
function n = isonormals(varargin)
  a = varargin; sgn = -1; if ~isempty(a) && (ischar(a{end}) || isstring(a{end})), el_check(strcmpi(a{end}, 'negate'), 'isonormals', 'unknown option'); sgn = 1; a(end) = []; end, el_check(any(numel(a) == [2 5]), 'isonormals', 'invalid number of arguments'); [p, h] = el_volumepoints('isonormals', a{end}); [X, Y, Z, V] = el_volume('isonormals', a(1:end-1));
  x = reshape(X(1, :, 1), 1, []); y = reshape(Y(:, 1, 1), 1, []); z = reshape(Z(1, 1, :), 1, []); [g1, g2, g3] = gradient(double(V), x, y, z); n = sgn * [interp3(X, Y, Z, g1, p(:, 1), p(:, 2), p(:, 3)), interp3(X, Y, Z, g2, p(:, 1), p(:, 2), p(:, 3)), interp3(X, Y, Z, g3, p(:, 1), p(:, 2), p(:, 3))]; if nargout == 0 && ~isempty(h), set(h, 'VertexNormals', n); clear('n'); end
end
function c = isocolors(varargin)
  a = varargin; el_check(any(numel(a) == [2 4 5 7]), 'isocolors', 'invalid number of arguments'); [p, h] = el_volumepoints('isocolors', a{end}); a(end) = []; g = {}; if any(numel(a) == [4 6]), g = a(1:3); a(1:3) = []; end, c = zeros(size(p, 1), numel(a));
  for k = 1:numel(a), if isempty(g), [X, Y, Z, V] = el_volume('isocolors', a(k)); else, [X, Y, Z, V] = el_volume('isocolors', [g a(k)]); end, c(:, k) = interp3(X, Y, Z, V, p(:, 1), p(:, 2), p(:, 3)); end, if nargout == 0 && ~isempty(h), set(h, 'FaceVertexCData', c); clear('c'); end
end
function varargout = reducevolume(varargin)
  el_check(any(nargin == [2 5]), 'reducevolume', 'a volume and the steps are needed'); r = varargin{end}; el_check(isnumeric(r) && any(numel(r) == [1 3]) && all(r(:) >= 1 & r(:) == fix(r(:))), 'reducevolume', 'the steps must be one or three positive integers'); if isscalar(r), r = [r r r]; end
  [X, Y, Z, V] = el_volume('reducevolume', varargin(1:end-1)); s = size(V); el_check(all(r(:).' <= s([2 1 3])), 'reducevolume', 'a step is larger than the volume'); i = {1:r(2):s(1), 1:r(1):s(2), 1:r(3):s(3)}; v = V(i{:}); if nargout < 2, varargout = {v}; else, varargout = {X(i{:}), Y(i{:}), Z(i{:}), v}; end
end
% factor is the ratio of the areas.
function varargout = shrinkfaces(varargin)
  a = varargin; el_check(any(nargin == 1:3) && nargout < 3, 'shrinkfaces', 'invalid number of arguments'); h = [];
  if isstruct(a{1}), el_check(all(isfield(a{1}, {'faces', 'vertices'})), 'shrinkfaces', 'the structure needs faces and vertices'); F = a{1}.faces; W = a{1}.vertices; a(1) = []; elseif isobject(a{1}), h = a{1}; el_check(isgraphics(h, 'patch'), 'shrinkfaces', 'a patch is needed'); F = get(h, 'Faces'); W = get(h, 'Vertices'); a(1) = []; else, el_check(numel(a) > 1, 'shrinkfaces', 'faces and vertices are needed'); F = a{1}; W = a{2}; a(1:2) = []; end
  s = 0.3; if ~isempty(a), s = a{1}; end, el_check(isnumeric(s) && isscalar(s) && isreal(s) && s > 0, 'shrinkfaces', 'the factor must be a positive scalar'); el_check(any(size(W, 2) == [2 3]), 'shrinkfaces', 'the vertices must have two or three columns'); el_check(size(F, 2) > 2, 'shrinkfaces', 'the faces must have at least three vertices');
  [m, n] = size(F); i = F.'; P = W(i(:), :); c = repelem(reshape(mean(reshape(P, n, m, []), 1), m, []), n, 1); W = c + sqrt(s) * (P - c); F = reshape(1:m*n, n, m).';
  if nargout == 2, varargout = {F, W}; elseif nargout == 1, varargout = {struct('faces', F, 'vertices', W)}; elseif ~isempty(h), set(h, 'Faces', F, 'Vertices', W); else, patch('Faces', F, 'Vertices', W, 'FaceColor', 'none'); end
end
function xy = stream2(varargin), xy = el_stream('stream2', 2, varargin); end
function xyz = stream3(varargin), xyz = el_stream('stream3', 3, varargin); end
% Each step has a fixed length in cells of the grid, with the direction at its middle. The options are [step, number of points].
function lines = el_stream(name, d, a)
  h = 0.1; most = 10000; if any(numel(a) == [2*d+1 3*d+1]), o = a{end}; a(end) = []; el_check(isnumeric(o) && any(numel(o) == [1 2]), name, 'the options must have one or two elements'); h = o(1); if numel(o) > 1, most = o(2); end, end
  el_check(any(numel(a) == [2*d 3*d]), name, 'invalid number of arguments'); el_check(all(cellfun(@(q) isnumeric(q) && isreal(q), a)), name, 'the inputs must be real numbers'); el_check(isreal(h) && h ~= 0 && isfinite(h), name, 'the step must be a nonzero number'); el_check(isreal(most) && most >= 1 && most == fix(most), name, 'the number of points must be a positive integer');
  u = cellfun(@double, a(end-2*d+1:end-d), 'UniformOutput', false); p = cellfun(@double, a(end-d+1:end), 'UniformOutput', false); s = size(u{1}); s(end+1:d) = 1; el_check(all(cellfun(@(q) isequal(size(q), size(u{1})), u)) && ndims(u{1}) <= d && all(cellfun(@(q) isequal(size(q), size(p{1})), p)), name, 'the sizes do not agree'); r = [2 1 3]; r = r(1:d); x = cell(1, d);
  for j = 1:d
    n = s(r(j)); if numel(a) == 2 * d, x{j} = (1:n)'; continue; end, g = double(a{j}); if ~isvector(g), el_check(isequal(size(g), s), name, 'the sizes do not agree'); i = repmat({1}, 1, d); i{r(j)} = ':'; g = g(i{:}); end, el_check(numel(g) == n && all(diff(g(:)) > 0), name, 'the coordinates must increase, with one for each grid point'); x{j} = g(:);
  end
  el_check(all(s > 1), name, 'the field must have at least two points in each dimension'); step = [1 cumprod(s(1:end-1))]; step = step(r); s = s(r); corner = 0; for j = 1:d, corner = [corner, corner + step(j)]; end
  lines = cell(1, numel(p{1}));
  for k = 1:numel(p{1})
    q = zeros(1, d); for j = 1:d, q(j) = el_gridposition(x{j}, p{j}(k)); end, Q = zeros(0, d); m = 0;
    while m < most && all(q >= 1 & q <= s)
      m = m + 1; Q(m, :) = q; if m == most, break; end, v = el_streamdirection(q, u, x, s, step, corner); if isempty(v), break; end, w = q + h / 2 * v;
      if all(w >= 1 & w <= s), t = el_streamdirection(w, u, x, s, step, corner); if ~isempty(t), v = t; end, end, q = q + h * v; q(abs(q - s) < 1e-9) = s(abs(q - s) < 1e-9);
    end
    for j = 1:d, if m > 0, i = min(floor(Q(:, j)), s(j) - 1); Q(:, j) = x{j}(i) + (Q(:, j) - i) .* (x{j}(i+1) - x{j}(i)); end, end, lines{k} = Q;
  end
end
function q = el_gridposition(x, v), if ~(v >= x(1) && v <= x(end)), q = NaN; return; end, i = min(find(x <= v, 1, 'last'), numel(x) - 1); q = i + (v - x(i)) / (x(i+1) - x(i)); end
function v = el_streamdirection(q, u, x, s, step, corner)
  i = min(floor(q), s - 1); t = q - i; at = 1 + sum((i - 1) .* step) + corner; w = 1; for j = 1:numel(q), w = [w * (1 - t(j)), w * t(j)]; end, v = zeros(1, numel(q)); for j = 1:numel(q), v(j) = sum(w .* reshape(u{j}(at), 1, [])) / (x{j}(i(j)+1) - x{j}(i(j))); end, n = norm(v); if n > 0 && isfinite(n), v = v / n; else, v = []; end
end
% The grid and the field: (u, v), (x, y, u, v), (u, v, w) or (x, y, z, u, v, w), with the coordinates as vectors.
function [g, f] = el_field(name, a)
  el_check(any(numel(a) == [2 3 4 6]) && all(cellfun(@isnumeric, a)), name, 'the field and its grid must be numeric arrays'); d = 2 + (mod(numel(a), 3) == 0); f = a(end-d+1:end); el_check(all(cellfun(@(q) isequal(size(q), size(f{1})), f)) && ndims(f{1}) == d, name, 'the parts of the field must have the same size'); s = size(f{1}); o = [2 1 3]; g = cell(1, d);
  for k = 1:d, if numel(a) == d, g{k} = 1; else, x = a{k}; if ~isvector(x), el_check(isequal(size(x), s), name, 'the coordinates must have the size of the field'); i = repmat({1}, 1, d); i{o(k)} = ':'; x = x(i{:}); end, el_check(numel(x) == s(o(k)), name, 'the coordinates must have the size of the field'); g{k} = x(:); end, end
end
% One output is the angular velocity about the direction of the flow (in the plane: about z).
function varargout = curl(varargin)
  [g, f] = el_field('curl', varargin);
  if numel(f) == 2, [~, uy] = gradient(f{1}, g{:}); vx = gradient(f{2}, g{:}); c = {vx - uy}; w = c{1} / 2;
  else, [~, uy, uz] = gradient(f{1}, g{:}); [vx, ~, vz] = gradient(f{2}, g{:}); [wx, wy] = gradient(f{3}, g{:}); c = {wy - vz, uz - wx, vx - uy}; n = sqrt(f{1}.^2 + f{2}.^2 + f{3}.^2); w = (c{1} .* f{1} + c{2} .* f{2} + c{3} .* f{3}) ./ (2 * n); w(n == 0) = 0; end
  if nargout < 2, varargout = {w}; else, varargout = [c {w}]; end
end
function r = divergence(varargin)
  [g, f] = el_field('divergence', varargin); r = gradient(f{1}, g{:}); [~, t] = gradient(f{2}, g{:}); r = r + t; if numel(f) == 3, [~, ~, t] = gradient(f{3}, g{:}); r = r + t; end
end
function varargout = peaks(varargin)
  el_check(nargin < 3 && all(cellfun(@(q) isnumeric(q) && isreal(q), varargin)), 'peaks', 'real numbers are needed');
  if nargin == 2, x = varargin{1}; y = varargin{2}; else, n = 49; if nargin > 0, n = varargin{1}; end, if isscalar(n), n = linspace(-3, 3, n); end, if isvector(n), [x, y] = meshgrid(n); else, x = n; y = n.'; end, end
  z = 3 * (1 - x).^2 .* exp(-x.^2 - (y + 1).^2) - 10 * (x / 5 - x.^3 - y.^5) .* exp(-x.^2 - y.^2) - exp(-(x + 1).^2 - y.^2) / 3; if nargout == 0, surf(x, y, z); elseif nargout == 1, varargout = {z}; else, varargout = {x, y, z}; end
end
% The bins are given by their number or by their centers.
function varargout = rose(varargin)
  a = varargin; if ~isempty(a) && isobject(a{1}), a(1) = []; end, el_check(any(numel(a) == [1 2]) && isnumeric(a{1}) && isreal(a{1}), 'rose', 'real angles are needed'); t = a{1}; n = 20; if numel(a) > 1, n = a{2}; end, el_check(isnumeric(n) && isreal(n) && isvector(n), 'rose', 'the bins must be a number or a vector'); if isvector(t), t = t(:); end, t = double(t);
  if isscalar(n), el_check(n >= 1 && n == fix(n), 'rose', 'the number of bins must be a positive integer'); e = (0:n)' * (2 * pi / n); else, n = sort(mod(double(n(:)), 2 * pi)); e = ([n(end) - 2 * pi; n(1:end-1)] + n) / 2; if e(1) < 0, e = [e(2:end); e(1) + 2 * pi]; end, e = [e; e(1) + 2 * pi]; end
  b = numel(e) - 1; r = zeros(4 * b, size(t, 2)); z = zeros(1, b); th = reshape([z; e(1:b).'; e(2:b+1).'; z], [], 1);
  for k = 1:size(t, 2), q = t(:, k); q = q(isfinite(q)); q = mod(q - e(1), 2 * pi) + e(1); c = zeros(1, b); for j = 1:b, c(j) = sum(q >= e(j) & (q < e(j+1) | j == b)); end, r(:, k) = reshape([z; c; c; z], [], 1); end
  if nargout > 0, varargout = {th, r}; else, plot(r .* cos(th), r .* sin(th)); axis('equal'); end
end
function [l, c, m, message] = colstyle(s)
  el_check(nargin == 1 && (ischar(s) || isstring(s)), 'colstyle', 'the style must be text'); s = char(s); l = []; c = []; m = []; message = [];
  for t = {'--', '-.', '-', ':'}, k = strfind(s, t{1}); if ~isempty(k), l = t{1}; s(k(1):k(1)+numel(t{1})-1) = ''; break; end, end
  for q = s, if any(q == '+o*.xsd^v><ph|_') && isempty(m), m = q; elseif any(q == 'rgbcmykw') && isempty(c), c = q; else, l = []; c = []; m = []; message = ['colstyle: unrecognized format character: ''' q '''']; return; end, end
  if isempty(l) && ~isempty(m), l = 'none'; end
end
% The points are refined where the direction of the curve changes.
function varargout = fplot(f, varargin)
  a = varargin; lim = [-5 5]; el_check(nargin > 0 && (ischar(f) || isstring(f) || isa(f, 'function_handle')), 'fplot', 'a function is needed'); if ~isa(f, 'function_handle'), t = char(f); if isvarname(t), f = str2func(t); else, f = str2func(['@(x) ' vectorize(t)]); end, end
  if ~isempty(a) && isnumeric(a{1}), lim = a{1}; a(1) = []; el_check(isreal(lim) && any(numel(lim) == [2 4]), 'fplot', 'the limits must have two or four elements'); end, el_check(all(cellfun(@(q) ischar(q) || isstring(q) || isnumeric(q) || islogical(q), a)), 'fplot', 'invalid argument');
  if ~isempty(a) && ~(isnumeric(a{1})), [ok, s] = el_linespec(a{1}); if ok, a = [s a(2:end)]; end, end, el_check(mod(numel(a), 2) == 0, 'fplot', 'options must be given as name and value pairs'); x = linspace(double(lim(1)), double(lim(2)), 65)'; y = el_fplotvalues(f, x);
  for it = 1:6
    s = max(y, [], 1) - min(y, [], 1); s(~(s > 0) | ~isfinite(s)) = 1; u = diff(x) / (x(end) - x(1)); w = diff(y, 1, 1) ./ s; g = abs(diff(atan2(w, repmat(u, 1, size(w, 2))), 1, 1)); k = find(max(g, [], 2) > 0.1); if isempty(k), break; end, k = unique([k; k + 1]); n = (x(k) + x(k+1)) / 2; v = el_fplotvalues(f, n); [x, o] = sort([x; n]); y = [y; v]; y = y(o, :);
  end
  if nargout > 1, varargout = {x, y}; return; end, h = plot(x, y, a{:}); if numel(lim) == 4, axis(lim); end, if nargout > 0, varargout = {h}; end
end
function y = el_fplotvalues(f, x)
  y = f(x); if size(y, 1) ~= numel(x) && size(y, 2) == numel(x) && ~isscalar(y), y = y.'; end
  if size(y, 1) ~= numel(x), el_check(isrow(y), 'fplot', 'the function must return one value or one row for each point'); v = zeros(numel(x), numel(f(x(1)))); for k = 1:numel(x), v(k, :) = f(x(k)); end, y = v; end
end
% The corners of the bars: 4 rows, one column for each value of x, one page for each series.
function [xb, yb] = el_bars(name, a)
  [~, a] = el_axarg(a); [n, a] = el_leading(a); el_check(any(n == 1:3), name, 'data is needed'); y = double(a{1}); x = []; width = 0.8; how = 'grouped';
  if n == 3 || n == 2 && ~isscalar(a{2}) || n == 2 && isscalar(a{1}), x = double(a{1}); y = double(a{2}); if n == 3, width = a{3}; end, elseif n == 2, width = a{2}; end
  if isvector(y) && ~(isvector(x) && numel(x) == size(y, 1) && ~isscalar(x) && ~iscolumn(y)), y = y(:); end, m = size(y, 1); c = size(y, 2); if isempty(x), x = 1:m; end, el_check(isvector(x) && numel(x) == m, name, 'x must have one element for each row of y'); x = reshape(x, 1, []);
  for k = n+1:numel(a), if (ischar(a{k}) || isstring(a{k})) && any(strcmpi(a{k}, {'grouped', 'stacked', 'hist', 'histc'})), how = lower(char(a{k})); end, end
  gap = 1; if m > 1, gap = min(diff(sort(x))); end, if any(strcmp(how, {'hist', 'histc'})), width = 1; end, step = 0; w = gap * width;
  if c > 1 && strcmp(how, 'grouped'), step = gap * width * (1 + width) / (2 * c); w = max(gap * width * (3 * width - 1) / (2 * c), 0); elseif c > 1 && strncmp(how, 'hist', 4), step = 0.64 * gap / c; w = step; end
  xb = zeros(4, m, c); yb = xb; base = zeros(1, m);
  for k = 1:c
    mid = x + step * (k - (c + 1) / 2) * ~strcmp(how, 'stacked'); if strcmp(how, 'histc'), mid = x + w * (k - 0.5); end, h = w / 2; v = y(:, k).'; if ~strcmp(how, 'stacked'), base(:) = 0; end
    xb(:, :, k) = [mid - h; mid - h; mid + h; mid + h]; yb(:, :, k) = [base; base + v; base + v; base]; base = base + v;
  end
end
)EL";

// ---- triangulations ----
static constexpr const char geometryClasses[] = R"EL(
% Triangles or tetrahedra: each row of the list has the numbers of the points of one of them.
classdef triangulation
  properties (SetAccess = private), Points, ConnectivityList, end
  methods
    function t = triangulation(list, varargin)
      name = 'triangulation'; el_check(any(nargin == 2:4), name, 'the list of triangles and the points are needed');
      if nargin > 2, el_check(all(cellfun(@(q) isnumeric(q) && numel(q) == numel(varargin{1}), varargin)), name, 'x, y and z must have the same number of elements'); x = cellfun(@(q) q(:), varargin, 'UniformOutput', false); x = [x{:}]; else, x = varargin{1}; end
      el_check(isnumeric(x) && isreal(x) && ismatrix(x) && any(size(x, 2) == [2 3]) && all(isfinite(x(:))), name, 'the points must be the rows of a real matrix with 2 or 3 columns');
      el_check(isnumeric(list) && ismatrix(list) && (size(list, 2) == 3 || size(list, 2) == 4 && size(x, 2) == 3), name, 'the list must have 3 columns for triangles, or 4 for tetrahedra');
      el_check(all(list(:) >= 1 & list(:) == fix(list(:)) & list(:) <= size(x, 1)), name, 'the list refers to points that do not exist'); t.Points = double(x); t.ConnectivityList = double(list);
    end
    % The edges of triangles, or the faces of tetrahedra, that only one of them has. Edges keep the direction of their
    % triangle and follow each other; the corners of faces run counterclockwise as seen from outside. With two outputs,
    % the numbers are those of the second one, which has only the points on the boundary.
    function [f, p] = freeBoundary(t)
      T = t.ConnectivityList; p = t.Points; f = zeros(0, size(T, 2) - 1);
      if size(T, 2) == 3
        for k = 1:3, f = [f; T(:, [k, mod(k, 3) + 1])]; end, f = f(el_once(f), :); n = size(f, 1); o = zeros(n, 1); free = true(n, 1);
        for k = 1:n, j = []; if k > 1, j = find(free & f(:, 1) == f(o(k-1), 2), 1); end, if isempty(j), j = find(free, 1); end, o(k) = j; free(j) = false; end, f = f(o, :);
      else
        q = zeros(0, 1); for k = 1:4, f = [f; T(:, [1:k-1, k+1:4])]; q = [q; T(:, k)]; end, k = el_once(f); f = f(k, :); q = q(k);
        a = p(f(:, 1), :); in = sum(cross(p(f(:, 2), :) - a, p(f(:, 3), :) - a, 2) .* (p(q, :) - a), 2) > 0; f(in, [2 3]) = f(in, [3 2]);
      end
      if nargout > 1, [k, ~, j] = unique(f); f = reshape(j, size(f)); p = p(k, :); end
    end
    % All edges, each one time with the smaller number first.
    function e = edges(t)
      T = t.ConnectivityList; e = zeros(0, 2); for j = 1:size(T, 2), for k = j+1:size(T, 2), e = [e; T(:, [j k])]; end, end, e = unique(sort(e, 2), 'rows');
    end
    % The unit normals of triangles in space. The corners run counterclockwise around them.
    function n = faceNormal(t, k)
      T = t.ConnectivityList; p = t.Points; el_check(size(T, 2) == 3 && size(p, 2) == 3, 'faceNormal', 'triangles with points in three dimensions are needed'); if nargin > 1, T = T(k, :); end
      n = cross(p(T(:, 2), :) - p(T(:, 1), :), p(T(:, 3), :) - p(T(:, 1), :), 2); n = n ./ sqrt(sum(n.^2, 2));
    end
    % The unit normals at the points: the direction of the sum of the unit normals of all triangles there, without weights.
    % NaN for a point without triangles.
    function n = vertexNormal(t, k)
      f = faceNormal(t); T = t.ConnectivityList; n = zeros(size(t.Points)); for j = 1:3, n(:, j) = accumarray(T(:), repmat(f(:, j), 3, 1), [size(n, 1) 1]); end
      n = n ./ sqrt(sum(n.^2, 2)); if nargin > 1, n = n(k, :); end
    end
  end
end
% The rows that no other row equals in another order.
function k = el_once(f), [~, ~, j] = unique(sort(f, 2), 'rows'); n = accumarray(j(:), 1); k = n(j(:)) == 1; end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryShapes_H
