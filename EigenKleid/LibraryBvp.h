// EigenKleid: solvers for boundary value problems, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryBvp_H
#define EigenKleid_LibraryBvp_H

namespace EigenKleid {
namespace internal {

static constexpr const char scriptBvp[] = R"EL(
function c = el_bvpnames(), c = {'AbsTol', 'BCJacobian', 'FJacobian', 'NMax', 'RelTol', 'SingularTerm', 'Stats', 'Vectorized'}; end
function o = bvpset(varargin), o = el_optset('bvpset', el_bvpnames(), varargin{:}); end
function v = bvpget(o, name, d)
  el_check(nargin > 1, 'bvpget', 'an options structure and an option name are needed'); if nargin < 3, d = []; end, v = el_optget('bvpget', el_bvpnames(), o, name, d);
end
% ---- guesses ----
% The function stays in the structure, because bvp5c also needs values between the mesh points.
function s = bvpinit(x, y, par, varargin)
  el_check(nargin > 1 && isnumeric(x) && isreal(x) && isvector(x) && numel(x) > 1, 'bvpinit', 'the mesh must be a vector with at least two real numbers'); x = double(x(:).');
  el_check(all(diff(x) > 0) || all(diff(x) < 0), 'bvpinit', 'the mesh must be strictly increasing or decreasing');
  if ischar(y) || isstring(y), y = str2func(char(y)); end
  if isa(y, 'function_handle'), v = el_bvpguess(y, x, varargin); else, el_check(isnumeric(y) && isvector(y), 'bvpinit', 'the guess must be a vector or a function handle'); v = repmat(y(:), 1, numel(x)); end
  s = struct('solver', 'bvpinit', 'x', x, 'y', v, 'yinit', {y}); if ~isempty(varargin), s.yinitargs = varargin; end
  if nargin > 2 && ~isempty(par), el_check(isnumeric(par) && isvector(par), 'bvpinit', 'the parameters must be a numeric vector'); s.parameters = par(:); end
end
function v = el_bvpguess(f, x, extra), v = cell(1, numel(x)); for j = 1:numel(x), v{j} = reshape(f(x(j), extra{:}), [], 1); end, v = [v{:}]; end
% A guess on a longer interval: a value for the new end point, or extrapolation.
% Ref: Kierzenka & Shampine, J. Numer. Anal. Ind. Appl. Math. 3 (2008) 27, Sect. 5.2.
function s = bvpxtend(sol, xnew, y, par)
  el_check(nargin > 1 && isstruct(sol) && all(isfield(sol, {'x', 'y', 'yp', 'solver'})), 'bvpxtend', 'a solution of bvp4c or bvp5c is needed'); el_check(isnumeric(xnew) && isscalar(xnew), 'bvpxtend', 'one new point is needed');
  x = sol.x; dir = sign(x(end) - x(1)); first = dir * xnew < dir * x(1); el_check(first || dir * xnew > dir * x(end), 'bvpxtend', 'the new point must be outside of the interval');
  if nargin < 3 || isempty(y), y = 'constant'; end, m = numel(x); if first, e = 1; j = 1; else, e = m; j = m - 1; end
  if isnumeric(y), el_check(numel(y) == size(sol.y, 1), 'bvpxtend', 'the guess must have one value for each component'); y = y(:); yp = (y - sol.y(:, e)) / (xnew - x(e));
  else
    kind = validatestring(y, {'constant', 'linear', 'solution'}); y = sol.y(:, e); yp = zeros(size(y));
    if strcmp(kind, 'linear'), yp = sol.yp(:, e); y = y + (xnew - x(e)) * yp; elseif strcmp(kind, 'solution'), [y, yp] = el_bvpvalues(sol, j, xnew); end
  end
  s = struct('solver', 'bvpxtend'); if first, s.x = [xnew x]; s.y = [y sol.y]; s.yp = [yp sol.yp]; else, s.x = [x xnew]; s.y = [sol.y y]; s.yp = [sol.yp yp]; end
  if nargin > 3, s.parameters = par(:); elseif isfield(sol, 'parameters'), s.parameters = sol.parameters; end
end
% ---- continuous extension ----
% The cubic polynomial with the values y0, y1 and the slopes f0, f1 at the ends of a step h; with ym, the quartic polynomial
% that also has the value ym at the midpoint. s is the position in the step, from 0 to 1.
function [v, d] = el_bvpeval(h, y0, y1, f0, f1, ym, s)
  a = h .* f0; b = h .* f1; c = 3 * (y1 - y0) - 2 * a - b; e = 2 * (y0 - y1) + a + b; v = y0 + s .* (a + s .* (c + s .* e)); d = (a + s .* (2 * c + 3 * s .* e)) ./ h;
  if ~isempty(ym), w = 16 * (ym - (y0 + y1) / 2 - (a - b) / 8); u = s .* (1 - s); v = v + u .^ 2 .* w; d = d + 2 * u .* (1 - 2 * s) .* w ./ h; end
end
% Values and slopes of a solution at the points q of its interval j.
function [v, d] = el_bvpvalues(sol, j, q)
  ym = []; if isfield(sol, 'idata') && isfield(sol.idata, 'ymid'), ym = sol.idata.ymid(:, j); end
  h = sol.x(j+1) - sol.x(j); [v, d] = el_bvpeval(h, sol.y(:, j), sol.y(:, j+1), sol.yp(:, j), sol.yp(:, j+1), ym, (q - sol.x(j)) / h);
end
% ---- solvers ----
% The three-point Lobatto IIIa formula (order 4), also known as the Simpson method, with a control of the residual.
% Ref: Kierzenka & Shampine, ACM Trans. Math. Softw. 27 (2001) 299. https://doi.org/10.1145/502800.502801
function sol = bvp4c(f, bc, init, varargin), sol = el_bvp('bvp4c', f, bc, init, varargin{:}); end
% The four-point Lobatto IIIa formula (order 5, collocation) with a control of the residual times the step.
% Ref: Kierzenka & Shampine, J. Numer. Anal. Ind. Appl. Math. 3 (2008) 27.
function sol = bvp5c(f, bc, init, varargin), sol = el_bvp('bvp5c', f, bc, init, varargin{:}); end
% Unknown parameters are components with the derivative zero. Y has the values at the points T: the mesh for bvp4c, all
% collocation points for bvp5c, p.e in each step. H are the slopes at the midpoints, S the values there; bvp4c has no S.
function sol = el_bvp(name, f, bc, init, o, varargin)
  f = el_odefun(f, name); bc = el_odefun(bc, name); if nargin < 5 || isempty(o), o = struct(); end, el_check(isstruct(o), name, 'the options must be a structure of bvpset');
  el_check(isstruct(init) && isscalar(init) && all(isfield(init, {'x', 'y'})), name, 'the guess must be a structure of bvpinit or a solution'); x = double(init.x(:).');
  el_check(numel(x) > 1 && isnumeric(init.y) && size(init.y, 2) == numel(x) && size(init.y, 1) > 0, name, 'the guess must have a column of y for each mesh point');
  el_check(all(diff(x) > 0) || all(diff(x) < 0), name, 'the mesh must be strictly increasing or decreasing; problems with more than two points are not supported');
  el_check(isempty(el_opt(o, 'SingularTerm', [])), name, 'the option SingularTerm is not supported');
  n = size(init.y, 1); par = el_opt(init, 'parameters', []); par = double(par(:)); m = numel(par); p = struct('name', name, 'f', f, 'bc', bc, 'n', n, 'm', m); p.extra = varargin; p.vec = el_odeon(o, 'Vectorized');
  p.rt = double(el_opt(o, 'RelTol', 1e-3)); el_check(isscalar(p.rt) && isreal(p.rt) && p.rt > 0, name, 'RelTol must be a positive scalar'); p.rt = max(p.rt, 100 * eps);
  at = double(el_opt(o, 'AbsTol', 1e-6)); at = at(:); el_check(isreal(at) && all(at >= 0) && any(numel(at) == [1 n]), name, 'AbsTol must be a nonnegative scalar or a vector with one value for each component');
  p.th = max([at .* ones(n, 1); max(at) * ones(m, 1)] / p.rt, realmin); p.fj = el_opt(o, 'FJacobian', []); p.bj = el_opt(o, 'BCJacobian', []); p.count = [0 0];
  nmax = el_opt(o, 'NMax', floor(10000 / n)); el_check(isscalar(nmax) && nmax >= 1, name, 'NMax must be a positive scalar');
  if strcmp(name, 'bvp4c'), p.e = 1; p.c = 0; p.order = 7 / 2;  % the orders of the residual norms
  else, p.e = 3; p.c = [0 (5 - sqrt(5)) / 10 (5 + sqrt(5)) / 10]; p.order = 5; c = [p.c 1]; k = 1:4; p.A = (c(2:4)' .^ k ./ k) / (c' .^ (k - 1)); p.B = inv(p.A(:, 2:4)); end  % integrals of the Lagrange polynomials
  T = el_bvpnodes(p, x); known = el_opt(init, 'solver', '');
  if isa(el_opt(init, 'yinit', []), 'function_handle'), Y = el_bvpguess(init.yinit, T, el_opt(init, 'yinitargs', {})); elseif any(strcmp(known, {'bvp4c', 'bvp5c'})), Y = deval(init, T); else, Y = interp1(x(:), init.y.', T(:)).'; if n == 1, Y = Y(:).'; end, end
  Y = [double(Y); repmat(par, 1, numel(T))]; el_bvpsizes(p, T, Y); rmax = Inf; fails = 0;
  for it = 1:200
    [F, Y, H, ok, p] = el_bvpnewton(p, x, T, Y);
    if p.singular, error(['EigenKleid:' name ':singularJacobian'], '%s: the Jacobian of the algebraic equations is singular; the guess may be too far from a solution, or there is no isolated solution', name); end
    fails = (fails + 1) * ~ok; if fails > 8, error(['EigenKleid:' name ':notConverged'], '%s: Newton''s method does not converge on a mesh of %d points; the guess may be too far from a solution', name, numel(x)); end
    [r, S, p] = el_bvpresidual(p, x, Y, F, H); rmax = max(r); if ok && rmax <= p.rt, break; end
    if ~ok && rmax <= p.rt, continue; end, y = el_bvpmesh(p, x, r / p.rt, it); if ~ok && numel(y) > nmax && fails < 6, continue; end  % only the algebraic equations are not solved yet
    if numel(y) > nmax || it == 200 || any(diff(y) == 0), warning(['EigenKleid:' name ':RelTolNotMet'], '%s: the tolerance cannot be met with %d mesh points; the largest residual is %g', name, nmax, rmax); break; end
    T = el_bvpnodes(p, y); Y = el_bvpat(p, x, Y, F, S, T); x = y;
  end
  e = 1:p.e:size(Y, 2); sol = struct('solver', name, 'x', x, 'y', Y(1:n, e), 'yp', F(1:n, e)); if ~isempty(S), sol.idata = struct('ymid', S(1:n, :)); end, if m, sol.parameters = Y(n+1:end, 1); end
  sol.stats = struct('nmeshpoints', numel(x), 'maxerr', rmax, 'nODEevals', p.count(1), 'nBCevals', p.count(2));
  if el_odeon(o, 'Stats'), fprintf('Mesh points:                   %d\nLargest residual:              %.3e\nCalls of the ODE function:     %d\nCalls of the boundary function: %d\n', numel(x), rmax, p.count); end
end
function T = el_bvpnodes(p, x), T = [reshape(x(1:end-1) + diff(x) .* p.c', 1, []), x(end)]; end
function el_bvpsizes(p, T, Y)
  v = p.f(T(1), Y(1:p.n, 1), el_bvppar(p, Y){:}); el_check(numel(v) == p.n, p.name, sprintf('the function returns %d values, but the guess has %d components', numel(v), p.n));
  v = el_bvpbc(p, Y(:, 1), Y(:, end)); el_check(numel(v) == p.n + p.m, p.name, sprintf('the boundary function returns %d values, but %d are needed', numel(v), p.n + p.m));
end
function a = el_bvppar(p, Y), a = p.extra; if p.m, a = [{Y(p.n+1:end, 1)}, a]; end, end
function F = el_bvpf(p, T, Y)
  a = el_bvppar(p, Y); n = p.n; F = zeros(n + p.m, numel(T));
  if p.vec, F(1:n, :) = p.f(T, Y(1:n, :), a{:}); else, f = p.f; for j = 1:numel(T), F(1:n, j) = f(T(j), Y(1:n, j), a{:}); end, end
end
function r = el_bvpbc(p, ya, yb), a = el_bvppar(p, ya); r = p.bc(ya(1:p.n), yb(1:p.n), a{:}); r = r(:); end
% Derivatives of f at all points, by forward differences unless the user gives them.
function [J, p] = el_bvpjacobian(p, T, Y, F)
  n = p.n; N = n + p.m; k = numel(T); J = zeros(N, N, k); g = p.fj;
  if isempty(g)
    for j = 1:N, Z = Y; Z(j, :) = Y(j, :) + sqrt(eps) * max(abs(Y(j, :)), max(p.th(j), 1e-5)); J(:, j, :) = reshape((el_bvpf(p, T, Z) - F) ./ (Z(j, :) - Y(j, :)), N, 1, k); end, p.count(1) = p.count(1) + N * k;
  elseif isa(g, 'function_handle')
    a = el_bvppar(p, Y); for j = 1:k, if p.m, [A, B] = g(T(j), Y(1:n, j), a{:}); J(1:n, :, j) = [full(A), full(B)]; else, J(:, :, j) = full(g(T(j), Y(:, j), a{:})); end, end
  else, if ~iscell(g), g = {g}; end, J(1:n, :, :) = repmat(full([g{:}]), 1, 1, k); end
end
function [A, B, p] = el_bvpbcjacobian(p, ya, yb)
  n = p.n; N = n + p.m; A = zeros(N); B = A; g = p.bj;
  if isempty(g)
    r = el_bvpbc(p, ya, yb); d = sqrt(eps) * max(abs([ya yb]), max(p.th, 1e-5)); p.count(2) = p.count(2) + 1 + N + n;
    for j = 1:N, z = ya; z(j) = z(j) + d(j, 1); A(:, j) = (el_bvpbc(p, z, yb) - r) / (z(j) - ya(j)); end, for j = 1:n, z = yb; z(j) = z(j) + d(j, 2); B(:, j) = (el_bvpbc(p, ya, z) - r) / (z(j) - yb(j)); end
  else
    if isa(g, 'function_handle'), a = el_bvppar(p, ya); c = cell(1, 2 + (p.m > 0)); [c{:}] = g(ya(1:n), yb(1:n), a{:}); g = c; end
    A(:, 1:n) = g{1}; B(:, 1:n) = g{2}; if p.m, A(:, n+1:N) = g{3}; end
  end
end
% Residuals of the boundary conditions, then those of the formula in each step (also as C, an array of N x p.e x steps).
function [R, C, H, p] = el_bvpequations(p, x, Y, F)
  N = size(Y, 1); k = numel(x) - 1; h = diff(x); H = [];
  if p.e == 1
    i = 1:k; j = i + 1; S = (Y(:, i) + Y(:, j)) / 2 - h .* (F(:, j) - F(:, i)) / 8; H = el_bvpf(p, x(i) + h / 2, S); p.count(1) = p.count(1) + k; C = reshape(Y(:, j) - Y(:, i) - h / 6 .* (F(:, i) + 4 * H + F(:, j)), N, 1, k);
  else
    j = 1:3*k; K = cat(2, reshape(F(:, j), N, 3, k), reshape(F(:, 4:3:end), N, 1, k)); C = reshape(Y(:, 2:end), N, 3, k) - reshape(Y(:, 1:3:end-1), N, 1, k) - reshape(h, 1, 1, k) .* pagemtimes(K, p.A');
  end
  R = [el_bvpbc(p, Y(:, 1), Y(:, end)); C(:)]; p.count(2) = p.count(2) + 1;
end
% The factorized matrix of the linear system, with the largest entry 1 in each row.
function [M, D, p] = el_bvpmatrix(p, x, T, Y, F, H)
  [J, p] = el_bvpjacobian(p, T, Y, F); [A, B, p] = el_bvpbcjacobian(p, Y(:, 1), Y(:, end)); N = size(Y, 1); k = numel(x) - 1; e = p.e; I = eye(N);
  if e == 1
    h = reshape(diff(x), 1, 1, k); P = J(:, :, 1:k); Q = J(:, :, 2:end); G = (P + Q) / 2; t = 1:k;  % the average of slowly changing Jacobians serves at the midpoint
    if isempty(p.fj), t = find(max(sum(abs(Q - P), 1), [], 2) > 0.25 * (max(sum(abs(P), 1), [], 2) + max(sum(abs(Q), 1), [], 2))); t = t(:).'; end
    if ~isempty(t), d = diff(x); S = (Y(:, t) + Y(:, t+1)) / 2 - d(t) .* (F(:, t+1) - F(:, t)) / 8; [G(:, :, t), p] = el_bvpjacobian(p, x(t) + d(t) / 2, S, H(:, t)); end
    V = reshape(cat(4, -I - h / 6 .* P - 2 / 3 * h .* pagemtimes(G, I / 2 + h / 8 .* P), I - h / 6 .* Q - 2 / 3 * h .* pagemtimes(G, I / 2 - h / 8 .* Q)), N, N, k, 2); V = permute(V, [1 2 5 4 3]);
  else
    h = reshape(diff(x), 1, 1, 1, 1, k); V = I .* reshape([-ones(3, 1), eye(3)], 1, 1, 3, 4) - h .* reshape(p.A, 1, 1, 3, 4) .* reshape(J(:, :, (1:4)' + 3 * (0:k-1)), N, N, 1, 4, k);
  end
  z = zeros(N, N, e, e + 1, k); i = z + (1:N)' + N * reshape(1:e, 1, 1, e) + e * N * reshape(0:k-1, 1, 1, 1, 1, k); j = z + (1:N) + N * reshape((0:e)' + e * (0:k-1), 1, 1, 1, e + 1, k); [a, b] = ndgrid(1:N, 1:N); s = N * (e * k + 1);
  M = sparse([a(:); a(:); i(:)], [b(:); b(:) + s - N; j(:)], [A(:); B(:); V(:)], s, s); D = full(1 ./ max(abs(M), [], 2)); if ~all(isfinite(D)), return; end
  try, M = decomposition(spdiags(D, 0, s, s) * M); u = M \ cos((1:s)'); catch, u = Inf; end, if ~(max(abs(u)) < 1e14), D(:) = NaN; end  % singular to working precision
end
% At most eight steps of Newton's method (the paper has four), which keeps a matrix as long as the corrections shrink fast. A weak
% line search takes shorter steps, down to 1/16, until the simplified correction shrinks. When the method does not converge, a
% new mesh is better than more steps.
% Ref: Kierzenka & Shampine (2001), Sect. 4.1; Ascher, Mattheij & Russell, Numerical Solution of Boundary Value Problems
% (1995), Sect. 8.1. https://doi.org/10.1137/1.9781611971231
function [F, Y, H, ok, p] = el_bvpnewton(p, x, T, Y)
  ok = false; p.singular = false; lim = max(p.rt / 10, 50 * eps); F = el_bvpf(p, T, Y); p.count(1) = p.count(1) + numel(T); [R, ~, H, p] = el_bvpequations(p, x, Y, F); fresh = false; d = [];
  for it = 1:8
    if isempty(d)
      if ~all(isfinite(R)) || ~all(isfinite(F), 'all'), return; end, [M, D, p] = el_bvpmatrix(p, x, T, Y, F, H); fresh = true; p.singular = ~all(isfinite(D)); if p.singular, return; end, d = reshape(-(M \ (D .* R)), size(Y));
    end
    w = 1; e = max(max(abs(Y), [], 2), p.th); nd = norm(d ./ e, 'fro');  % one weight for each component, the same for both corrections
    while true
      Z = Y + w * d; G = el_bvpf(p, T, Z); p.count(1) = p.count(1) + numel(T); [Q, C, K, p] = el_bvpequations(p, x, Z, G);
      if all(isfinite(Q)), g = reshape(-(M \ (D .* Q)), size(Y)); ng = norm(g ./ e, 'fro'); last = max(abs(g) ./ max(abs(Z), p.th), [], 'all') <= lim; if last || ng <= (1 - w / 4) * nd, break; end, end
      if w <= 1 / 16 && fresh && all(isfinite(Q)), break; end, w = w / 2; if w < 0.01, break; end
    end
    if w < 0.01, if fresh, return; end, d = []; continue; end, Y = Z; F = G; R = Q; H = K;
    if last && el_bvpcollocation(p, x, Y, C, H) <= lim, ok = true; return; end
    if w == 1 && ng < 0.1 * nd, d = g; fresh = false; else, d = []; end
  end
end
% The largest residual at the interior collocation points, which the algebraic equations should make zero.
function r = el_bvpcollocation(p, x, Y, C, H)
  if p.e == 1, C = max(abs(reshape(C, size(H))) - 20 * eps(max(abs(Y(:, 1:end-1)), abs(Y(:, 2:end)))), 0); r = max(1.5 * C ./ abs(diff(x)) ./ (abs(H) + p.th), [], 'all');  % apart from rounding errors
 
  else, C = pagemtimes(C, p.B'); r = max(abs(C(:, 1:2, :)) ./ max(abs(reshape(Y(:, setdiff(1:end-1, 1:3:end)), size(Y, 1), 2, [])), p.th), [], 'all'); end
end
% The size of the residual in each step. bvp4c: the L2 norm by the five-point Lobatto formula, relative to the slope. bvp5c: the
% largest value times the step, at the midpoint, where it is largest for small steps, and when that is small enough also at the
% other two extrema.
function [r, S, p] = el_bvpresidual(p, x, Y, F, H)
  h = diff(x); i = 1:p.e:size(Y, 2) - 1; j = i + p.e; t = x(1:end-1); S = [];
  if p.e == 1
    m = 1.5 * (Y(:, j) - Y(:, i)) ./ h - (F(:, i) + F(:, j)) / 4 - H; r = 16 / 45 * sum((m ./ (abs(H) + p.th)) .^ 2, 1);
    for u = 0.5 + [-0.5 0.5] * sqrt(3 / 7), [v, d] = el_bvpeval(h, Y(:, i), Y(:, j), F(:, i), F(:, j), S, u); g = el_bvpf(p, t + u * h, v); r = r + 49 / 180 * sum(((d - g) ./ (abs(g) + p.th)) .^ 2, 1); end
    r = sqrt(abs(h) .* r); p.count(1) = p.count(1) + 2 * numel(h);
  else
    s = 15 * sqrt(5); S = Y(:, i) + h / 192 .* (17 * F(:, i) + (40 + s) * F(:, i+1) + (40 - s) * F(:, i+2) - F(:, j)); r = zeros(1, numel(h));
    for u = [0.5, 0.5 - sqrt(15) / 10, 0.5 + sqrt(15) / 10]
      [v, d] = el_bvpeval(h, Y(:, i), Y(:, j), F(:, i), F(:, j), S, u); g = el_bvpf(p, t + u * h, v); p.count(1) = p.count(1) + numel(h); r = max(r, max(abs(h) .* abs(d - g) ./ max(abs(v), p.th), [], 1, 'includenan')); if u == 0.5 && ~all(r <= p.rt), break; end
    end
  end
  r(isnan(r)) = Inf;
end
function v = el_bvpat(p, x, Y, F, S, t)
  dir = sign(x(end) - x(1)); j = min(discretize(dir * t, dir * x), numel(x) - 1); h = diff(x); i = p.e * (j - 1) + 1; if ~isempty(S), S = S(:, j); end, v = el_bvpeval(h(j), Y(:, i), Y(:, i + p.e), F(:, i), F(:, i + p.e), S, (t - x(j)) ./ h(j));
end
% A new mesh from the residuals r in units of the tolerance: one more point in each step above it, two where one would not be
% enough, and two steps instead of three where this keeps the residual below one half.
% Ref: Kierzenka & Shampine (2001), Sect. 4.2.
function y = el_bvpmesh(p, x, r, it)
  h = diff(x); k = numel(h); n = 1 + (r > 1) + (r > 100); y = cell(1, k); i = 1; c = r ./ abs(h) .^ p.order;
  while i <= k
    if it < 20 && i < k - 1 && max(r(i:i+2)) <= 1, H = (x(i+3) - x(i)) / 2; else, H = NaN; end
    if max(c(i:min(i+2, k))) * abs(H) ^ p.order < 0.5, y{i} = [x(i), x(i) + H]; i = i + 3; else, y{i} = x(i) + h(i) * (0:n(i)-1) / n(i); i = i + 1; end
  end
  y = [y{:}, x(end)];
end
% ---- examples ----
function d = vdp1(~, y), d = [y(2); (1 - y(1)^2) * y(2) - y(1)]; end  % the equation of van der Pol
function d = vdp1000(~, y), d = [y(2); 1000 * (1 - y(1)^2) * y(2) - y(1)]; end
function d = twoode(~, y), d = [y(2); -abs(y(1))]; end  % y'' + |y| = 0 with y(0) = 0, y(4) = -2 has two solutions
function r = twobc(ya, yb), r = [ya(1); yb(1) + 2]; end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryBvp_H
