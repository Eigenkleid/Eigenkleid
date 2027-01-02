// Eigenkleid: numerical integration in one, two and three dimensions, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryQuadrature_H
#define Eigenkleid_LibraryQuadrature_H

namespace Eigenkleid {
namespace internal {

static constexpr const char scriptQuadrature[] = R"EL(
% ---- common parts ----
function f = el_quadfun(f, name)
  if ischar(f) || isstring(f), f = str2func(char(f)); end
  if isa(f, 'inline'), f = @(varargin) feval(f, varargin{:}); end, el_check(isa(f, 'function_handle'), name, 'the integrand must be a function handle');
end
% Options as pairs of a name and a value; the fields of o are the known names and their defaults.
function o = el_quadopts(name, o, a)
  el_check(mod(numel(a), 2) == 0, name, 'the options must be pairs of a name and a value'); known = fieldnames(o);
  for k = 1:2:numel(a)
    p = a{k}; v = a{k+1}; el_check(ischar(p) || isstring(p) && isscalar(p), name, 'the name of an option must be text');
    j = find(strcmpi(known, p)); if isempty(j), error(['Eigenkleid:' name ':badOption'], '%s: unknown option ''%s''', name, char(p)); end
    p = known{j};
    switch p
      case {'AbsTol', 'RelTol'}
        if isempty(v), continue; end
        el_check(isnumeric(v) && isreal(v) && isscalar(v) && v >= 0, name, [p ' must be a real scalar that is not negative']); v = double(v);
      case {'Singular', 'Vectorized', 'FailurePlot', 'ArrayValued', 'Trace'}
        el_check((islogical(v) || isnumeric(v)) && isscalar(v) && any(v == [0 1]), name, [p ' must be a logical value']); v = logical(v);
      case {'MaxFunEvals', 'MaxIntervalCount'}
        el_check(isnumeric(v) && isreal(v) && isscalar(v) && v >= 1 && v == fix(v), name, [p ' must be a positive integer']);
      case 'Method', el_check((ischar(v) || isstring(v)) && any(strcmpi(v, {'auto', 'tiled', 'iterated'})), name, 'unknown method'); v = lower(char(v));
      case 'Waypoints', el_check(isnumeric(v) && (isvector(v) || isempty(v)) && all(isfinite(v(:))), name, 'the way points must be a vector of finite numbers');
    end
    o.(p) = v;
  end
end
function el_quadlimits(name, varargin)
  el_check(all(cellfun(@(q) isnumeric(q) && isreal(q) && isscalar(q), varargin)), name, 'the limits must be real scalars');
end
% A limit as a function that returns values of the size of its first input.
function g = el_quadbound(name, y)
  if isa(y, 'function_handle'), g = @(varargin) y(varargin{:}) + zeros(size(varargin{1})); return; end
  el_quadlimits(name, y); g = @(varargin) y * ones(size(varargin{1}));
end
% The nodes, the weights of the Kronrod rule with 15 points, and their difference to those of the Gauss rule.
function [x, w, d] = el_gk15()
  x = [0.991455371120812639206854697526329 0.949107912342758524526189684047851 0.864864423359769072789712788640926 0.741531185599394439863864773280788 0.586087235467691130294144838693013 0.405845151377397166906606412076961 0.207784955007898467600689403773245 0];
  w = [0.022935322010529224963732008058970 0.063092092629978553290700663189204 0.104790010322250183839876322541518 0.140653259715525918745189590510238 0.169004726639267902826583426598550 0.190350578064785409913256402421014 0.204432940075298892414161999234649 0.209482141084727828012999174891714];
  d = w; d([2 4 6 8]) = d([2 4 6 8]) - [0.129484966168869693270611432679082 0.279705391489276667901467771423780 0.381830050505118944950369775488975 0.417959183673469387755102040816327];
  x = [-x x(7:-1:1)]; w = [w w(7:-1:1)]; d = [d d(7:-1:1)];
end
% The path x(t) and its derivative. Kind 1: finite limits, with weaker singularities at both ends; 2 and 3: one infinite
% limit; 4: two infinite limits; 5: straight lines between the points p.
function [x, d] = el_quadpath(kind, t, a, b, p)
  switch kind
    case 1
      l = b - a; x = a + l * (1 + t).^2 .* (2 - t) / 4; k = t > 0; x(k) = b - l * (1 - t(k)).^2 .* (2 + t(k)) / 4; d = 3 * l / 4 * (1 - t.^2);
    case 2, s = sign(b); x = a + s * (t ./ (1 - t)).^2; d = 2 * s * t ./ (1 - t).^3;
    case 3, s = sign(a); x = b + s * (t ./ (1 - t)).^2; d = -2 * s * t ./ (1 - t).^3;
    case 4, s = sign(b); x = s * t ./ (1 - t.^2); d = s * (1 + t.^2) ./ (1 - t.^2).^2;
    otherwise, k = min(max(ceil(t), 1), numel(p) - 1); d = p(k + 1) - p(k); x = p(k) + (t - k + 1) .* d;
  end
end
% Adaptive Gauss-Kronrod quadrature on all open intervals at once. Ref: Shampine, J. Comput. Appl. Math. 211 (2008) 131.
% https://doi.org/10.1016/j.cam.2006.11.021
function [q, er] = el_quad1(f, a, b, way, at, rt, maxn, av, name)
  single1 = isa(a, 'single') || isa(b, 'single') || isa(way, 'single');
  if isempty(at), if single1, at = 1e-5; else, at = 1e-10; end, end
  if isempty(rt), if single1, rt = 1e-4; else, rt = 1e-6; end, end
  el_check(isnumeric(a) && isscalar(a) && isnumeric(b) && isscalar(b), name, 'the limits must be scalars');
  a = double(a); b = double(b); way = double(way(:).'); inside = isreal([a b way]); p = [];
  if inside && ~isempty(way), v = [a way b]; inside = all(diff(v) >= 0) || all(diff(v) <= 0); if ~inside && any(isinf([a b])), way = sort(way(way > min(a, b) & way < max(a, b))); inside = true; end, end
  if inside && a == b
    q = f(a); if single1, q = single(q); end, q = zeros(size(q), 'like', q); er = 0; return;
  end
  if ~inside
    el_check(all(isfinite([a b])), name, 'the limits of a complex path must be finite'); kind = 5; p = [a way b]; p([false, diff(p) == 0]) = []; e = 0:numel(p)-1;
  elseif isinf(a) && isinf(b), kind = 4; w = sign(b) * way; e = [-1, 2 * w ./ (1 + sqrt(1 + 4 * w.^2)), 1];
  elseif isinf(b), kind = 2; u = sqrt(abs(way - a)); e = [0, u ./ (1 + u), 1];
  elseif isinf(a), kind = 3; u = sqrt(abs(way - b)); e = [0, u ./ (1 + u), 1];
  else, kind = 1; e = [-1, 2 * sin(asin((2 * way - a - b) / (b - a)) / 3), 1]; end
  e = unique(e); n = numel(e) - 1; m = ceil((10 + 10 * (kind == 4)) / n);
  if m > 1, e = [reshape(e(1:end-1) + (0:m-1)' / m .* diff(e), 1, []), e(end)]; end
  [r, w, dw] = el_gk15(); total = e(end) - e(1); lo = e(1:end-1); hi = e(2:end); q = 0; done = 0; doneEr = 0; dims = [];
  while true
    c = (lo + hi) / 2; h = (hi - lo) / 2; n = numel(c); [x, d] = el_quadpath(kind, reshape(c + r' * h, 1, []), a, b, p); if single1, x = single(x); end
    if av
      y = f(x(1)); dims = size(y); y = y(:) * d(1); y(end, 15 * n) = 0; for k = 2:15*n, v = f(x(k)); y(:, k) = v(:) * d(k); end
    else
      y = f(x); if isscalar(y), y = repmat(y, size(x)); end
      if numel(y) ~= numel(x), error(['Eigenkleid:' name ':UnsupportedFunction'], '%s: the integrand must return an array of the size of its input', name); end
      y = reshape(y, 1, []) .* d;
    end
    y = reshape(y, [], 15, n); s = reshape(sum(y .* w, 2), [], n) .* h; ee = max(abs(reshape(sum(y .* dw, 2), [], n) .* h), [], 1);
    q = done + sum(s, 2); er = doneEr + sum(ee); big = max(abs(q)); lim = max(at, rt * big);
    if ~isfinite(er) || any(~isfinite(q)), warning(['Eigenkleid:' name ':NonFiniteValue'], '%s: an infinite or NaN value was encountered', name); break; end
    if er <= lim, break; end
    bad = ee > lim * 2 * h / total; if ~any(bad), break; end
    if any(h(bad) < 50 * eps * max(1, abs(c(bad)))), warning(['Eigenkleid:' name ':MinStepSize'], '%s: the error tolerance was not met, a singularity is possible; the error is about %g', name, er); break; end
    if 2 * sum(bad) > maxn, warning(['Eigenkleid:' name ':MaxIntervalCountReached'], '%s: the error tolerance was not met with %d intervals; the error is about %g', name, maxn, er); break; end
    done = done + sum(s(:, ~bad), 2); doneEr = doneEr + sum(ee(~bad)); lo = [lo(bad); c(bad)]; hi = [c(bad); hi(bad)]; lo = lo(:).'; hi = hi(:).';
  end
  if av, q = reshape(q, dims); end
end
% ---- one dimension ----
function [q, er] = integral(f, a, b, varargin)
  f = el_quadfun(f, 'integral'); o = el_quadopts('integral', struct('AbsTol', [], 'RelTol', [], 'ArrayValued', false, 'Waypoints', []), varargin);
  [q, er] = el_quad1(f, a, b, o.Waypoints, o.AbsTol, o.RelTol, 65536, o.ArrayValued, 'integral');
end
function [q, er] = quadgk(f, a, b, varargin)
  f = el_quadfun(f, 'quadgk'); v = varargin;
  if ~isempty(v) && ~ischar(v{1}) && ~isstring(v{1}), el_check(numel(v) < 3, 'quadgk', 'too many arguments'); n = {'AbsTol', 'Trace'}; if numel(v) == 2 && isempty(v{2}), v(2) = []; end, v = reshape([n(1:numel(v)); v], 1, []); end
  o = el_quadopts('quadgk', struct('AbsTol', [], 'RelTol', [], 'Waypoints', [], 'MaxIntervalCount', 650, 'ArrayValued', false, 'Trace', false), v);
  [q, er] = el_quad1(f, a, b, o.Waypoints, o.AbsTol, o.RelTol, o.MaxIntervalCount, o.ArrayValued, 'quadgk');
  if o.Trace, fprintf('quadgk: q = %.15g, error about %.3g\n', max(abs(q(:))), er); end
end
% Adaptive Lobatto rule with its Kronrod extension. Ref: Gander & Gautschi, BIT 40 (2000) 84.
% https://doi.org/10.1023/A:1022318402393
function [q, n] = quadl(f, a, b, varargin), [q, n] = el_quadold('quadl', f, a, b, varargin{:}); end
% Adaptive Simpson rule with one step of extrapolation. Ref: Gander & Gautschi (2000).
function [q, n] = quad(f, a, b, varargin), [q, n] = el_quadold('quad', f, a, b, varargin{:}); end
function [q, n] = quadv(f, a, b, varargin), [q, n] = el_quadold('quadv', f, a, b, varargin{:}); end
function [q, n] = el_quadold(name, f, a, b, tol, trace, varargin)
  f = el_quadfun(f, name); el_check(isnumeric(a) && isscalar(a) && isnumeric(b) && isscalar(b), name, 'the limits must be scalars');
  if nargin < 5 || isempty(tol), tol = 1e-6; end, if nargin < 6 || isempty(trace), trace = false; end
  el_check(isnumeric(tol) && isreal(tol) && isscalar(tol) && tol >= 0, name, 'the tolerance must be a real scalar that is not negative');
  if ~isempty(varargin), g = f; f = @(x) g(x, varargin{:}); end
  if any(isinf([a b])), [q, ~] = el_quad1(f, a, b, [], double(tol), 1e-10, 650, strcmp(name, 'quadv'), name); n = NaN; return; end
  lobatto = strcmp(name, 'quadl'); each = strcmp(name, 'quadv'); dims = [1 1];
  if lobatto, u = [0 0.5-sqrt(1/6) 0.5-sqrt(0.05) 0.5 0.5+sqrt(0.05) 0.5+sqrt(1/6) 1]; w = [77 432 625 672 625 432 77] / 2940; d = w - [1 0 5 0 5 0 1] / 12; e = [a b];
  else, u = 0:0.25:1; w = [7 32 12 32 7] / 90; d = w - [1 4 2 4 1] / 12; e = [a, a + 0.27158 * (b - a), b - 0.27158 * (b - a), b]; end
  m = numel(u); lo = e(1:end-1); hi = e(2:end); [y, dims] = el_quadeval(f, e, each, dims); n = numel(e);
  % A singular end point is moved into the interval.
  k = [1 numel(e)]; for j = k, if any(~isfinite(y(:, j))), z = e(j) + sign(e(numel(e) + 1 - j) - e(j)) * eps(class(e)) * max(abs(b - a), abs(e(j))); y(:, j) = el_quadeval(f, z, each, dims); n = n + 1; end, end
  left = y(:, 1:end-1); right = y(:, 2:end); q = 0;
  while ~isempty(lo)
    c = numel(lo); x = lo + u(2:m-1)' * (hi - lo); v = reshape(el_quadeval(f, reshape(x, 1, []), each, dims), [], m - 2, c); n = n + numel(x);
    y = cat(2, reshape(left, [], 1, c), v, reshape(right, [], 1, c)); h = hi - lo; s = reshape(sum(y .* w, 2), [], c) .* h; er = max(abs(reshape(sum(y .* d, 2), [], c) .* h), [], 1);
    if trace, fprintf('%8d %16.10f %18.8e %16.10f\n', [repmat(n, 1, c); double(lo); double(h); double(s(1, :))]); end
    small = abs(h) <= 8 * eps(class(h)) * max(abs(lo), abs(hi)); ok = er <= tol | small | ~isfinite(er); q = q + sum(s(:, ok), 2);
    if any(small & er > tol), warning(['Eigenkleid:' name ':MinStepSize'], '%s: the smallest step was reached, a singularity is possible', name); end
    if any(~isfinite(er)), warning(['Eigenkleid:' name ':NonFiniteValue'], '%s: an infinite or NaN value was encountered', name); end
    if n > 1e5 && any(~ok), warning(['Eigenkleid:' name ':MaxFcnCount'], '%s: the largest number of function evaluations was reached', name); q = q + sum(s(:, ~ok), 2); break; end
    x = [lo; x; hi]; x = x(:, ~ok); y = y(:, :, ~ok); lo = reshape(x(1:m-1, :), 1, []); hi = reshape(x(2:m, :), 1, []); left = reshape(y(:, 1:m-1, :), size(y, 1), []); right = reshape(y(:, 2:m, :), size(y, 1), []);
  end
  q = reshape(q, dims);
end
function [y, dims] = el_quadeval(f, x, each, dims)
  if each, y = f(x(1)); dims = size(y); y = y(:); for k = 2:numel(x), v = f(x(k)); y(:, k) = v(:); end, return; end
  y = f(x); if isscalar(y), y = repmat(y, size(x)); end
  el_check(numel(y) == numel(x), 'quad', 'the integrand must return an array of the size of its input'); y = reshape(y, 1, []);
end
% ---- two dimensions ----
% Adaptive product rule with 15 x 15 points on all open rectangles at once, at most 'maxt' rectangles. With 'sing' the substitution
% x = sin(t / 2)^2 weakens singularities on the boundary. The estimates of the errors are scaled with the quality of the
% estimate of the rectangle that was divided. Ref: Shampine, Appl. Math. Comput. 202 (2008) 266.
% https://doi.org/10.1016/j.amc.2008.02.012
function [q, er, count] = el_quad2(f, xa, xb, ya, yb, at, rt, maxt, sing, name)
  r = [0.991455371120812639206854697526329 0.949107912342758524526189684047851 0.864864423359769072789712788640926 0.741531185599394439863864773280788 0.586087235467691130294144838693013 0.405845151377397166906606412076961 0.207784955007898467600689403773245]; r = [-r 0 r(7:-1:1)];
  w = [0.022935322010529224963732008058970 0.063092092629978553290700663189204 0.104790010322250183839876322541518 0.140653259715525918745189590510238 0.169004726639267902826583426598550 0.190350578064785409913256402421014 0.204432940075298892414161999234649]; w = [w 0.209482141084727828012999174891714 w(7:-1:1)];
  g = zeros(1, 15); g(2:2:14) = [0.129484966168869693270611432679082 0.279705391489276667901467771423780 0.381830050505118944950369775488975 0.417959183673469387755102040816327 0.381830050505118944950369775488975 0.279705391489276667901467771423780 0.129484966168869693270611432679082];
  D = w' * w - g' * g; D = D(:).'; if sing, top = pi; else, top = 1; end
  m = 2 + (maxt > 1e4); [i, j] = ndgrid(0:m-1); lx = i(:).' * top / m; ly = j(:).' * top / m; s = repmat(top / (2 * m), 1, m^2); done = 0; doneEr = 0; count = 0; before = []; xa = double(xa); xb = double(xb);
  while true
    n = numel(lx); u = repmat(reshape(lx + s + r' .* s, 1, []), 15, 1); v = reshape(repmat(reshape(ly + s + r' .* s, 15, 1, n), 1, 15), 15, []);
    if sing, X = xa + (xb - xa) * sin(u / 2).^2; jac = (xb - xa) / 2 * sin(u); else, X = xa + (xb - xa) * u; jac = xb - xa; end
    A = ya(X); H = yb(X) - A; if sing, Y = A + H .* sin(v / 2).^2; jac = jac .* H .* sin(v) / 2; else, Y = A + H .* v; jac = jac .* H; end
    Z = f(X, Y); if isscalar(Z), Z = repmat(Z, size(X)); end
    if ~isequal(size(Z), size(X)), error(['Eigenkleid:' name ':UnsupportedFunction'], '%s: the integrand must return an array of the size of its inputs', name); end
    Z = reshape(Z .* jac, 225, n); area = s.^2; part = (w * reshape(w * reshape(Z, 15, []), 15, n)) .* area; ee = abs((D * Z) .* area); count = count + n;
    if ~isempty(before), ratio = 10 * abs(sum(reshape(part, [], 4), 2).' - before) ./ max(beforeEr, realmin); ee = max(ee .* repmat(min(max(ratio, 1e-4), 1), 1, 4), 2 * eps * abs(part)); end
    q = done + sum(part); er = doneEr + sum(ee); lim = max(at, rt * abs(q)) / 8;
    if ~isfinite(q), warning(['Eigenkleid:' name ':NonFiniteValue'], '%s: an infinite or NaN value was encountered', name); return; end
    [v, o] = sort(ee); bad = true(1, n); bad(o(doneEr + cumsum(v) <= lim / 2)) = false;
    if er <= lim || ~any(bad), return; end
    if count + 4 * sum(bad) > maxt, warning(['Eigenkleid:' name ':MaxFunEvals'], '%s: the largest number of function evaluations was reached; the error is about %g', name, er); return; end
    if min(s(bad)) < 1e-14, warning(['Eigenkleid:' name ':MinStepSize'], '%s: the error tolerance was not met, a singularity is possible', name); return; end
    done = done + sum(part(~bad)); doneEr = doneEr + sum(ee(~bad)); before = part(bad); beforeEr = ee(bad); lx = lx(bad); ly = ly(bad); s = s(bad); lx = [lx lx+s lx lx+s]; ly = [ly ly ly+s ly+s]; s = [s s s s] / 2;
  end
end
function v = el_each(g, x), v = zeros(size(x)); for k = 1:numel(x), v(k) = g(x(k)); end, end
function [q, er] = el_iterated2(f, xa, xb, ya, yb, at, rt, name)
  g = @(x) el_quad1(@(y) f(repmat(x, size(y)), y), ya(x), yb(x), [], at / 10, rt / 10, 65536, false, name);
  [q, er] = el_quad1(@(x) el_each(g, x), xa, xb, [], at, rt, 65536, false, name);
end
function [q, er, count] = quad2d(f, xa, xb, ya, yb, varargin)
  if isa(f, 'inline'), f = @(varargin) feval(f, varargin{:}); end, el_check(isa(f, 'function_handle'), 'quad2d', 'the integrand must be a function handle'); el_quadlimits('quad2d', xa, xb);
  o = el_quadopts('quad2d', struct('AbsTol', 1e-10, 'RelTol', 1e-6, 'MaxFunEvals', 5000, 'Singular', true, 'Vectorized', true, 'FailurePlot', false), varargin);
  if ~o.Vectorized, f0 = f; f = @(x, y) arrayfun(f0, x, y); end
  [q, er, count] = el_quad2(f, xa, xb, el_quadbound('quad2d', ya), el_quadbound('quad2d', yb), o.AbsTol, o.RelTol, o.MaxFunEvals, o.Singular, 'quad2d');
end
function [q, er] = integral2(f, xa, xb, ya, yb, varargin)
  if isa(f, 'inline'), f = @(varargin) feval(f, varargin{:}); end, el_check(isa(f, 'function_handle'), 'integral2', 'the integrand must be a function handle'); el_quadlimits('integral2', xa, xb);
  o = el_quadopts('integral2', struct('AbsTol', 1e-10, 'RelTol', 1e-6, 'Method', 'auto', 'Vectorized', true), varargin);
  if ~o.Vectorized, f0 = f; f = @(x, y) arrayfun(f0, x, y); end
  infinite = any(isinf([xa xb])) || isnumeric(ya) && any(isinf(ya)) || isnumeric(yb) && any(isinf(yb)); ya = el_quadbound('integral2', ya); yb = el_quadbound('integral2', yb);
  if strcmp(o.Method, 'iterated') || infinite && strcmp(o.Method, 'auto')
    if nargout > 1, warning('Eigenkleid:integral2:iteratedError', 'integral2: the iterated method estimates the error of the outer integral only'); end
    [q, er] = el_iterated2(f, xa, xb, ya, yb, o.AbsTol, o.RelTol, 'integral2');
  else
    el_check(~infinite, 'integral2', 'the tiled method needs finite limits'); [q, er] = el_quad2(f, xa, xb, ya, yb, o.AbsTol, o.RelTol, 25000, true, 'integral2');
  end
end
function q = dblquad(f, xa, xb, ya, yb, tol, method)
  f = el_quadfun(f, 'dblquad'); el_quadlimits('dblquad', xa, xb, ya, yb); if nargin < 6 || isempty(tol), tol = 1e-6; end, if nargin < 7 || isempty(method), method = @quadl; end
  method = el_quadfun(method, 'dblquad'); q = method(@(y) el_each(@(s) method(@(x) f(x, s), xa, xb, tol), y), ya, yb, tol);
end
function q = triplequad(f, xa, xb, ya, yb, za, zb, tol, method)
  f = el_quadfun(f, 'triplequad'); el_quadlimits('triplequad', xa, xb, ya, yb, za, zb); if nargin < 8 || isempty(tol), tol = 1e-6; end, if nargin < 9 || isempty(method), method = @quadl; end
  method = el_quadfun(method, 'triplequad'); q = method(@(z) el_each(@(s) dblquad(@(x, y) f(x, y, s), xa, xb, ya, yb, tol, method), z), za, zb, tol);
end
% ---- three dimensions ----
function q = integral3(f, xa, xb, ya, yb, za, zb, varargin)
  if isa(f, 'inline'), f = @(varargin) feval(f, varargin{:}); end, el_check(isa(f, 'function_handle'), 'integral3', 'the integrand must be a function handle'); el_quadlimits('integral3', xa, xb);
  o = el_quadopts('integral3', struct('AbsTol', 1e-10, 'RelTol', 1e-6, 'Method', 'auto', 'Vectorized', true), varargin);
  if ~o.Vectorized, f0 = f; f = @(x, y, z) arrayfun(f0, x, y, z); end
  infinite = any(cellfun(@(q) isnumeric(q) && any(isinf(q)), {ya, yb, za, zb})); ya = el_quadbound('integral3', ya); yb = el_quadbound('integral3', yb); za = el_quadbound('integral3', za); zb = el_quadbound('integral3', zb);
  at = o.AbsTol; rt = o.RelTol; iterated = strcmp(o.Method, 'iterated') || infinite && strcmp(o.Method, 'auto'); el_check(iterated || ~infinite, 'integral3', 'the tiled method needs finite limits of y and z');
  q = el_quad1(@(x) el_each(@(s) el_slice(f, s, ya, yb, za, zb, at / 10, rt / 10, iterated), x), xa, xb, [], at, rt, 65536, false, 'integral3');
end
function q = el_slice(f, x, ya, yb, za, zb, at, rt, iterated)
  g = @(y, z) f(repmat(x, size(y)), y, z); lo = @(y) za(repmat(x, size(y)), y); hi = @(y) zb(repmat(x, size(y)), y);
  if iterated, q = el_iterated2(g, ya(x), yb(x), lo, hi, at, rt, 'integral3'); else, q = el_quad2(g, ya(x), yb(x), lo, hi, at, rt, 25000, true, 'integral3'); end
end
function varargout = humps(x)
  if nargin == 0, x = 0:0.05:1; end, y = 1 ./ ((x - 0.3).^2 + 0.01) + 1 ./ ((x - 0.9).^2 + 0.04) - 6;
  if nargout < 2, varargout = {y}; else, varargout = {x, y}; end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryQuadrature_H
