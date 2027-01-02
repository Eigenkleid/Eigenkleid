// Eigenkleid: solvers, optimizers, interpolation, splines, signal and file functions in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryToolbox_H
#define Eigenkleid_LibraryToolbox_H

namespace Eigenkleid {
namespace internal {

// ---- linear systems, matrix functions and pages ----
static constexpr const char toolboxLinear[] = R"EL(
function [f, ft] = el_operator(A, n, name, two, extra)
  if nargin < 5, extra = {}; end
  if isa(A, 'function_handle') || (ischar(A) || isstring(A)) && ~isempty(A)
    if ~isa(A, 'function_handle'), A = str2func(char(A)); end
    if two, f = @(x) A(x, 'notransp', extra{:}); ft = @(x) A(x, 'transp', extra{:}); elseif isempty(extra), f = A; ft = []; else, f = @(x) A(x, extra{:}); ft = []; end
  else
    el_check(isnumeric(A) || islogical(A), name, 'A must be a numeric matrix or a function handle');
    el_check(ismatrix(A) && size(A, 1) == n && size(A, 2) == n, name, 'A must be a square matrix with as many rows as b');
    f = @(x) A * x; ft = []; if two, B = A'; ft = @(x) B * x; end
  end
end
function [f, ft] = el_precond(M, n, name, two, extra)
  if isempty(M) && ~isa(M, 'function_handle'), f = @(x) x; ft = f; return; end
  if isa(M, 'function_handle') || ischar(M) || isstring(M), [f, ft] = el_operator(M, n, name, two, extra); return; end
  el_check(isnumeric(M) && isequal(size(M), [n n]), name, 'the preconditioner must be a square matrix of the size of A or a function handle');
  d = decomposition(M, 'CheckCondition', false); f = @(x) d \ x; ft = []; if two, e = decomposition(M', 'CheckCondition', false); ft = @(x) e \ x; end
end
function s = el_ksetup(name, two, A, b, varargin)
  el_check(isnumeric(b) && iscolumn(b), name, 'b must be a numeric column vector');
  a = [varargin(1:min(end, 5)) cell(1, 5)]; extra = varargin(6:end); s.single = isa(A, 'single') || isa(b, 'single'); n = numel(b); s.name = name; s.n = n; s.b = full(double(b)); [s.A, s.At] = el_operator(A, n, name, two, extra);
  s.tol = 1e-6; if ~isempty(a{1}), s.tol = max(double(a{1}), eps); el_check(isscalar(a{1}) && isreal(a{1}), name, 'tol must be a real scalar'); end
  s.maxit = min(n, 20); if ~isempty(a{2}), s.maxit = double(a{2}); el_check(isscalar(a{2}) && s.maxit >= 0 && s.maxit == floor(s.maxit), name, 'maxit must be a nonnegative integer'); end
  [m1, t1] = el_precond(a{3}, n, name, two, extra); [m2, t2] = el_precond(a{4}, n, name, two, extra); s.M = @(x) m2(m1(x)); s.Mt = []; if two, s.Mt = @(x) t1(t2(x)); end
  s.x = zeros(n, 1); if ~isempty(a{5}), el_check(isnumeric(a{5}) && numel(a{5}) == n, name, 'x0 must be a vector with one element for each row of b'); s.x = double(a{5}(:)); end
  s.nb = norm(s.b); s.flag = 1; s.iter = 0; s.relres = 0; s.resvec = 0; s.done = s.nb == 0;
  if s.done, s.flag = 0; s.x = zeros(n, 1); return; end
  s.r = s.b - s.A(s.x); s.resvec = norm(s.r); s.relres = s.resvec / s.nb; if s.relres <= s.tol, s.flag = 0; s.done = true; end
end
function varargout = el_kfinish(s, x, best, bestat, nout)
  if s.flag ~= 0 && ~s.done, x = best; s.iter = bestat; s.relres = norm(s.b - s.A(x)) / s.nb; end
  why = {'the maximum number of iterations was reached', 'the system involving the preconditioner was ill conditioned', 'the method stagnated', 'a scalar quantity became too small or too large to continue computing'};
  if nout < 2 && s.flag, warning(['Eigenkleid:' s.name ':notConverged'], '%s did not reach the tolerance %g because %s; the relative residual is %g', s.name, s.tol, why{s.flag}, s.relres); end
  if s.single, x = single(x); end, varargout = {x, s.flag, s.relres, s.iter, s.resvec(:)};
end
% Ref: Fletcher, Lect. Notes Math. 506 (1976) 73; Barrett et al., Templates (1994) Fig. 2.7.
% https://doi.org/10.1007/bfb0080116 https://doi.org/10.1137/1.9781611971538
function varargout = bicg(A, b, varargin)
  s = el_ksetup('bicg', true, A, b, varargin{:}); x = s.x; best = x; at = 0; low = s.resvec(1); stag = 0;
  if ~s.done
    r = s.r; rt = r; rho = 1;
    for k = 1:s.maxit
      z = s.M(r); zt = s.Mt(rt); if ~all(isfinite(z)) || ~all(isfinite(zt)), s.flag = 2; break; end
      old = rho; rho = rt' * z; if rho == 0 || ~isfinite(rho), s.flag = 4; break; end
      if k == 1, p = z; pt = zt; else, beta = rho / old; p = z + beta * p; pt = zt + conj(beta) * pt; end
      q = s.A(p); qt = s.At(pt); d = pt' * q; if d == 0 || ~isfinite(d), s.flag = 4; break; end
      alpha = rho / d; if norm(alpha * p) < eps * norm(x), stag = stag + 1; else, stag = 0; end
      x = x + alpha * p; r = r - alpha * q; rt = rt - conj(alpha) * qt; nr = norm(r);
      if nr <= s.tol * s.nb, nr = norm(s.b - s.A(x)); end, s.resvec(end+1) = nr;
      if nr <= s.tol * s.nb, s.flag = 0; s.iter = k; s.relres = nr / s.nb; break; end
      if nr < low, low = nr; best = x; at = k; end, if stag >= 3, s.flag = 3; break; end
    end
  end
  [varargout{1:max(nargout, 1)}] = el_kfinish(s, x, best, at, nargout);
end
% Ref: Sonneveld, SIAM J. Sci. Stat. Comput. 10 (1989) 36; Barrett et al., Templates (1994) Fig. 2.9.
% https://doi.org/10.1137/0910004 https://doi.org/10.1137/1.9781611971538
function varargout = cgs(A, b, varargin)
  s = el_ksetup('cgs', false, A, b, varargin{:}); x = s.x; best = x; at = 0; low = s.resvec(1); stag = 0;
  if ~s.done
    r = s.r; rt = r; rho = 1;
    for k = 1:s.maxit
      old = rho; rho = rt' * r; if rho == 0 || ~isfinite(rho), s.flag = 4; break; end
      if k == 1, u = r; p = u; else, beta = rho / old; u = r + beta * q; p = u + beta * (q + beta * p); end
      h = s.M(p); if ~all(isfinite(h)), s.flag = 2; break; end
      v = s.A(h); d = rt' * v; if d == 0 || ~isfinite(d), s.flag = 4; break; end
      alpha = rho / d; q = u - alpha * v; h = s.M(u + q); if ~all(isfinite(h)), s.flag = 2; break; end
      if norm(alpha * h) < eps * norm(x), stag = stag + 1; else, stag = 0; end
      x = x + alpha * h; r = r - alpha * s.A(h); nr = norm(r); if nr <= s.tol * s.nb, nr = norm(s.b - s.A(x)); end, s.resvec(end+1) = nr;
      if nr <= s.tol * s.nb, s.flag = 0; s.iter = k; s.relres = nr / s.nb; break; end
      if nr < low, low = nr; best = x; at = k; end, if stag >= 3, s.flag = 3; break; end
    end
  end
  [varargout{1:max(nargout, 1)}] = el_kfinish(s, x, best, at, nargout);
end
function varargout = pageeig(A, varargin)
  el_check(isfloat(A) && size(A, 1) == size(A, 2), 'pageeig', 'the pages must be square matrices'); s = size(A); n = s(1); no = max(nargout, 1);
  B = {}; o = varargin; if ~isempty(o) && isnumeric(o{1}), B = o{1}; o(1) = []; el_check(isequal(size(B), s), 'pageeig', 'A and B must have the same size'); B = {B}; end
  varargout = cell(1, no); for j = 1:no, if no == 1 && ~any(strcmp(o, 'matrix')), varargout{j} = zeros([n 1 s(3:end)], 'like', A); else, varargout{j} = zeros(s, 'like', A); end, end
  if no > 1 && any(strcmp(o, 'vector')), varargout{2} = zeros([n 1 s(3:end)], 'like', A); end
  for k = 1:prod(s(3:end)), c = cell(1, no); q = B; if ~isempty(q), q = {B{1}(:, :, k)}; end, [c{:}] = eig(A(:, :, k), q{:}, o{:}); for j = 1:no, varargout{j}(:, :, k) = c{j}; end, end
end
% Ref: Al-Mohy & Higham, SIAM J. Sci. Comput. 33 (2011) 488.
% https://doi.org/10.1137/100788860
function F = expmv(A, b, t, varargin)
  if nargin < 3, t = 1; end, el_check(isnumeric(b) && ismatrix(b) && isvector(t) && isnumeric(t), 'expmv', 'b must be a matrix and t a vector'); el_check(isscalar(t) || iscolumn(b), 'expmv', 'b must be a column when t is a vector');
  n = size(b, 1); mu = 0;
  if isa(A, 'function_handle'), f = @(x) A('notransp', x); g = @(x) A('transp', x); else
    el_check(isnumeric(A) && isequal(size(A), [n n]), 'expmv', 'A must be a square matrix with as many rows as b'); mu = full(trace(A)) / max(n, 1); A = A - mu * speye(n); if ~issparse(A), A = full(A); end, f = @(x) A * x; g = @(x) A' * x; end
  if n == 0, F = b; return; end
  nrm = el_normest1(f, g, n); F = zeros(n, size(b, 2) * numel(t)); if ~isreal(b), F = complex(F); end, x = b; now = 0;
  for k = 1:numel(t)
    h = t(k) - now; now = t(k); steps = max(1, ceil(abs(h) * nrm / 9.9)); h = h / steps;
    for j = 1:steps
      c = x; last = norm(c, inf); tail = 10 * abs(h) * nrm;  % bounds the ratio of a term to the one before it
      for m = 1:100, c = f(c) * (h / m); x = x + c; new = norm(c, inf); small = 2^-53 * norm(x, inf); if last + new <= small || (tail < m && norm(c, 1) * tail / m <= small), break; end, last = new; end
      x = x * exp(mu * h);
    end
    if isscalar(t), F = x; else, F(:, k) = x; end
  end
end
% Ref: Higham, ACM TOMS 14 (1988) 381.
% https://doi.org/10.1145/50063.214386
function e = el_normest1(f, g, n)
  x = ones(n, 1) / n; e = 0; w = f((-1).^(0:n-1)' .* (1 + (0:n-1)' / max(n - 1, 1))); alt = 2 * norm(w, 1) / (3 * n);
  for k = 1:5
    y = f(x); new = norm(y, 1); if k > 1 && new <= e, break; end, e = new; s = y ./ abs(y); s(y == 0) = 1; z = g(s); [m, j] = max(abs(z)); if k > 1 && m <= abs(z' * x), break; end, x = zeros(n, 1); x(j) = 1;
  end
  e = max(e, alt);
end
% Ref: Lawson & Hanson, Solving Least Squares Problems (1995) Ch. 23.
% https://doi.org/10.1137/1.9781611971217
function [x, resnorm, r, flag, out, lambda] = lsqnonneg(C, d, o, varargin)
  el_check(isempty(varargin) || isstruct(varargin{1}) || isempty(varargin{1}), 'lsqnonneg', 'the options must be a struct');
  if nargin < 3 || isempty(o), o = struct(); elseif isnumeric(o), if nargin > 3, o = varargin{1}; if isempty(o), o = struct(); end, else, o = struct(); end, end
  el_check(isnumeric(C) && isreal(C) && isreal(d) && size(C, 1) == numel(d), 'lsqnonneg', 'C and d must be real and have the same number of rows');
  C = double(C); d = double(d(:)); n = size(C, 2); x = zeros(n, 1); in = false(n, 1); tol = el_opt(o, 'TolX', 10 * eps * norm(C, 1) * max(size(C))); if ischar(tol), tol = 10 * eps * norm(C, 1) * max(size(C)); end
  r = d; w = C' * r; flag = 1; it = 0; lim = max(10 * n, 10);
  while any(~in & w > tol)
    c = w; c(in) = -inf; [~, j] = max(c); in(j) = true;
    while true
      it = it + 1; if it > lim, flag = 0; break; end
      z = zeros(n, 1); z(in) = C(:, in) \ d; if all(z(in) > 0), break; end
      q = in & z <= 0; x = x + min(x(q) ./ (x(q) - z(q))) * (z - x); in(in & x <= tol * 0 + eps * max(abs(x))) = false; x(~in) = 0;
    end
    if ~flag, break; end, x = z; r = d - C * x; w = C' * r;
  end
  r = d - C * x; resnorm = r' * r; lambda = w; lambda(in) = 0; out = struct('iterations', it, 'algorithm', 'active-set');
end
)EL";

// ---- optimization ----
static constexpr const char toolboxOptim[] = R"EL(
function o = optimoptions(solver, varargin)
  if isstruct(solver), o = solver; else
    if isa(solver, 'function_handle'), solver = func2str(solver); end, solver = char(solver);
    el_check(any(strcmp(solver, {'fminunc', 'fmincon', 'lsqnonlin', 'lsqcurvefit', 'fsolve', 'fminsearch', 'lsqlin', 'quadprog', 'linprog', 'intlinprog'})), 'optimoptions', 'unknown solver'); o = struct('SolverName', solver); if strcmp(solver, 'linprog'), o.Algorithm = 'dual-simplex'; end, end
  el_check(mod(numel(varargin), 2) == 0, 'optimoptions', 'options must be given as name and value pairs');
  for k = 1:2:numel(varargin), n = char(varargin{k}); el_check(isvarname(n), 'optimoptions', 'invalid option name'); o.(n) = varargin{k+1}; for m = find(strcmp(n, el_optaliases(1))), c = el_optaliases(2); o.(c{m}) = varargin{k+1}; end, end
  if strcmp(el_opt(o, 'SolverName', ''), 'fmincon'), old = el_optaliases(1); new = el_optaliases(2); for k = 1:4, if ~isfield(o, new{k}), o.(new{k}) = el_opt(o, old{k}, 1e-6); end, end, end  % the tolerances that the solver uses
end
% Older option names and the present name of each.
function c = el_optaliases(k), c = {'TolX', 'TolFun', 'TolFun', 'TolCon', 'MaxIter', 'MaxFunEvals'; 'StepTolerance', 'OptimalityTolerance', 'FunctionTolerance', 'ConstraintTolerance', 'MaxIterations', 'MaxFunctionEvaluations'}; c = c(k, :); end
% The value of the first of the names that o has with another value than the default v; older and newer names are equal.
function v = el_optany(o, names, v)
  for k = 1:numel(names), w = el_opt(o, names{k}, []); if ~isempty(w) && ~isequal(w, v), v = w; return; end, end
end
function tf = el_opton(v), tf = (ischar(v) || isstring(v)) && strcmpi(v, 'on') || (islogical(v) || isnumeric(v)) && ~isempty(v) && v(1) ~= 0; end
function s = el_optsetup(o, n)
  s.tx = el_optany(o, {'StepTolerance', 'TolX'}, 1e-6); s.tf = el_optany(o, {'FunctionTolerance', 'TolFun'}, 1e-6); s.tg = el_optany(o, {'OptimalityTolerance', 'TolFun'}, 1e-6);
  s.maxit = el_optany(o, {'MaxIterations', 'MaxIter'}, 400); s.maxf = el_optany(o, {'MaxFunctionEvaluations', 'MaxFunEvals'}, 100 * n);
  if ischar(s.maxit), s.maxit = 400; end, if ischar(s.maxf), s.maxf = 100 * n; end
  s.central = strcmpi(el_optany(o, {'FiniteDifferenceType', 'FinDiffType'}, 'forward'), 'central'); s.grad = el_opton(el_optany(o, {'SpecifyObjectiveGradient', 'GradObj'}, false));
end
% The value of an objective function. An imaginary part of the size of the rounding error is left out.
function f = el_realvalue(f)
  if ~isreal(f) && isscalar(f) && abs(imag(f)) <= 1e-10 * (1 + abs(real(f))), f = real(f); end, el_check(isscalar(f) && isreal(f), 'optim', 'the objective function must return a real scalar'); f = full(double(f));
end
function [f, g, H, ne] = el_objective(fun, x, shape, s, lo, hi)
  H = []; ne = 1;
  if s.grad, if s.hess, [f, g, H] = fun(reshape(x, shape)); else, [f, g] = fun(reshape(x, shape)); end, g = full(double(g(:)));
  else
    f = fun(reshape(x, shape)); if nargout < 2, return; end, n = numel(x); g = zeros(n, 1);
    if s.central, h = eps^(1/3) * max(abs(x), 1); else, h = sqrt(eps) * max(abs(x), 1); end
    for k = 1:n
      y = x; up = x(k) + h(k) <= hi(k); down = x(k) - h(k) >= lo(k);
      if s.central && up && down, y(k) = x(k) + h(k); a = fun(reshape(y, shape)); p = y(k); y(k) = x(k) - h(k); g(k) = (a - fun(reshape(y, shape))) / (p - y(k)); ne = ne + 2;
      else, if up, y(k) = x(k) + h(k); else, y(k) = x(k) - h(k); end, g(k) = (fun(reshape(y, shape)) - f) / (y(k) - x(k)); ne = ne + 1; end
    end
  end
  f = el_realvalue(f);
end
% Projected quasi-Newton or Newton steps with a weak Wolfe search. Ref: Bertsekas, SIAM J. Control Optim. 20 (1982)
% 221; Nocedal & Wright, Numerical Optimization (2006) Ch. 6; Lewis & Overton, Math. Program. 141 (2013) 135.
% https://doi.org/10.1137/0320018 https://doi.org/10.1007/978-0-387-40065-5 https://doi.org/10.1007/s10107-012-0514-2
function [x, f, flag, out, g, B] = el_minimize(fun, x0, lo, hi, s, hessian, product)
  shape = size(x0); n = numel(x0); x = min(max(double(x0(:)), lo), hi); el_check(isreal(x), 'optim', 'the start point must be real');
  s.hess = s.grad && isequal(hessian, 'output'); newton = s.hess || isa(hessian, 'function_handle');
  [f, g, H, ne] = el_objective(fun, x, shape, s, lo, hi); el_check(isfinite(f), 'optim', 'the objective function is not finite at the start point');
  B = eye(n); flag = 0; it = 0; scaled = false; g0 = max(1, norm(g, inf)); df = inf; near = false;
  while true
    fixed = (x <= lo & g > 0) | (x >= hi & g < 0); pg = g; pg(fixed) = 0; near = norm(pg, inf) <= s.tg * g0;
    % A gradient that is small only beside that of the start can be far from a minimum: go on while the objective falls.
    if near && (norm(pg, inf) <= s.tg || df <= 1e-6 * abs(f) || it >= s.maxit || ne >= s.maxf), flag = 1; break; end
    if it >= s.maxit || ne >= s.maxf, break; end, it = it + 1; free = ~fixed; d = zeros(n, 1);
    if newton
      if ~s.hess, H = hessian(reshape(x, shape), struct('ineqnonlin', [], 'eqnonlin', [])); end
      if ~isempty(product), d(free) = el_cgstep(@(p) el_part(product(H, el_spread(p, free)), free), -g(free));
      else, K = H(free, free); K = (K + K') / 2; [R, bad] = chol(K); if bad, d(free) = el_cgstep(@(p) K * p, -g(free)); else, d(free) = -(R \ (R' \ g(free))); end, end
    else
      K = B(free, free); d(free) = -(K \ g(free)); if ~all(isfinite(d)), B = eye(n); d(free) = -g(free); end
    end
    if d' * g >= 0, d = zeros(n, 1); d(free) = -g(free); B = eye(n); scaled = false; end
    a = 0; b = inf; t = 1; if ~newton && ~scaled, t = min(1, 1 / norm(d, 1)); end, ok = false;
    for j = 1:60
      y = min(max(x + t * d, lo), hi); [fy, gy, Hy, more] = el_objective(fun, y, shape, s, lo, hi); ne = ne + more; p = y - x;
      if ~isfinite(fy) || fy > f + 1e-4 * (g' * p), b = t; elseif gy' * p < 0.9 * (g' * p) && all(y == x + t * d), a = t; ok = true; ky = y; kf = fy; kg = gy; kH = Hy; else, ok = true; ky = y; kf = fy; kg = gy; kH = Hy; break; end
      if isinf(b), t = 2 * a; else, t = (a + b) / 2; end, if t * norm(d, inf) <= eps * max(1, norm(x, inf)), break; end
    end
    if ~ok, flag = 5; break; end
    p = ky - x; q = kg - g; df = f - kf; x = ky; f = kf; g = kg; H = kH;
    if ~newton && p' * q > eps * norm(p) * norm(q)
      if ~scaled, B = (q' * q) / (p' * q) * eye(n); scaled = true; end, u = B * p; B = B - (u * u') / (p' * u) + (q * q') / (p' * q); B = (B + B') / 2;
    end
    if norm(p ./ max(abs(x), 1), inf) <= s.tx && s.tx > 0, flag = 2; break; end, if df <= s.tf * max(1, abs(f)) * eps^0.25, flag = 3; break; end
  end
  if near, flag = 1; end, if newton && ~isempty(H) && isnumeric(H), B = H; end
  t = {'The number of iterations reached the limit.', 'Local minimum found.', 'The last step was smaller than the tolerance.', 'The objective changed less than the tolerance.', '', 'No step along the search direction made the objective smaller.', 'The number of function evaluations reached the limit.'};
  if flag == 0 && it < s.maxit, k = 7; else, k = flag + 1; end
  x = reshape(x, shape); g = reshape(g, n, 1); out = struct('iterations', it, 'funcCount', ne, 'firstorderopt', norm(pg, inf), 'algorithm', 'quasi-newton', 'message', t{k});
end
function y = el_spread(p, free), y = zeros(numel(free), 1); y(free) = p; end
function y = el_part(p, free), y = p(free); end
% Ref: Steihaug, SIAM J. Numer. Anal. 20 (1983) 626.
% https://doi.org/10.1137/0720042
function x = el_cgstep(A, b)
  x = zeros(size(b)); r = b; p = r; rr = r' * r; lim = min(0.1, rr^0.25)^2 * rr * 1e-4;
  for k = 1:2 * numel(b)
    q = A(p); c = p' * q; if c <= 0, if k == 1, x = b; end, return; end
    a = rr / c; x = x + a * p; r = r - a * q; new = r' * r; if new <= lim, return; end, p = r + new / rr * p; rr = new;
  end
end
function [x, f, flag, out, g, B] = fminunc(fun, x0, o)
  if nargin < 3, o = struct(); end, if isstruct(fun), o = fun.options; x0 = fun.x0; fun = fun.objective; end, if ischar(fun), fun = str2func(fun); end
  el_check(isa(fun, 'function_handle') && isnumeric(x0) && ~isempty(x0), 'fminunc', 'a function handle and a start point are needed'); s = el_optsetup(o, numel(x0)); n = numel(x0);
  h = []; if any(strcmpi(el_optany(o, {'HessianFcn', 'Hessian'}, ''), {'objective', 'on', 'user-supplied'})), h = 'output'; end
  [x, f, flag, out, g, B] = el_minimize(fun, x0, -inf(n, 1), inf(n, 1), s, h, el_optany(o, {'HessianMultiplyFcn', 'HessMult'}, []));
end
function b = el_bounds(b, n, v, name)
  if isempty(b), b = v * ones(n, 1); else, el_check(isnumeric(b) && numel(b) <= n, name, 'the bounds must not have more elements than the start point'); b = [double(b(:)); v * ones(n - numel(b), 1)]; end
end
% Ref: More, Lect. Notes Math. 630 (1978) 105; bounds by projection.
% https://doi.org/10.1007/bfb0067700
function [x, resnorm, r, flag, out, lambda, J] = lsqnonlin(fun, x0, lb, ub, varargin)
  if nargin < 3, lb = []; end, if nargin < 4, ub = []; end, o = struct(); if ~isempty(varargin) && isstruct(varargin{end}), o = varargin{end}; end, if ischar(fun), fun = str2func(fun); end
  n = numel(x0); lo = el_bounds(lb, n, -inf, 'lsqnonlin'); hi = el_bounds(ub, n, inf, 'lsqnonlin'); s = el_optsetup(o, n); user = el_opton(el_optany(o, {'SpecifyObjectiveGradient', 'Jacobian'}, false)); shape = size(x0);
  x = min(max(double(x0(:)), lo), hi); mu = 1e-3; flag = 0; ne = 0; r = []; it = 0;
  while true
    if user, [r, J] = fun(reshape(x, shape)); r = double(r(:)); else
      r = fun(reshape(x, shape)); r = double(r(:)); J = zeros(numel(r), n); h = sqrt(eps) * max(abs(x), 1);
      for k = 1:n, y = x; y(k) = y(k) + h(k); if y(k) > hi(k), y(k) = x(k) - h(k); end, v = fun(reshape(y, shape)); J(:, k) = (double(v(:)) - r) / (y(k) - x(k)); end, ne = ne + n; end
    ne = ne + 1; f = r' * r; if ~isreal(r), f = real(f); end, g = real(J' * r); K = real(J' * J); fixed = (x <= lo & g > 0) | (x >= hi & g < 0); free = ~fixed; pg = g; pg(fixed) = 0;
    if norm(pg, inf) <= s.tg * 1e-4, flag = 1; break; end, if it >= s.maxit || ne >= s.maxf, break; end, it = it + 1; ok = false;
    for j = 1:40
      d = zeros(n, 1); D = diag(max(diag(K), eps)); d(free) = -(K(free, free) + mu * D(free, free)) \ g(free); y = min(max(x + d, lo), hi); v = fun(reshape(y, shape)); v = double(v(:)); ne = ne + 1; fy = real(v' * v);
      if isfinite(fy) && fy < f, ok = true; mu = max(mu / 10, 1e-15); break; end, mu = mu * 10;
    end
    if ~ok, flag = 1; break; end, st = norm(y - x) / max(norm(x), 1); x = y; if f - fy <= s.tf * f * 1e-4, flag = 3; r = v; f = fy; break; end, if st <= s.tx * 1e-3, flag = 2; r = v; f = fy; break; end
  end
  x = reshape(x, shape); resnorm = f; r = reshape(r, size(fun(x))); out = struct('iterations', it, 'funcCount', ne, 'algorithm', 'levenberg-marquardt'); lambda = struct('lower', max(g, 0) .* fixed, 'upper', max(-g, 0) .* fixed);
end
function varargout = lsqcurvefit(fun, x0, xd, yd, varargin)
  if ischar(fun), fun = str2func(fun); end, el_check(isnumeric(yd), 'lsqcurvefit', 'the data must be numeric'); o = {}; if ~isempty(varargin), o = varargin; end
  if ~isempty(o) && isstruct(o{end}) && el_opton(el_optany(o{end}, {'SpecifyObjectiveGradient', 'Jacobian'}, false)), g = @(x) el_curve(fun, x, xd, yd); else, g = @(x) fun(x, xd) - yd; end
  [varargout{1:max(nargout, 1)}] = lsqnonlin(g, x0, o{:});
end
function [r, J] = el_curve(fun, x, xd, yd), [r, J] = fun(x, xd); r = r - yd; end
)EL";

// ---- interpolation and splines ----
static constexpr const char toolboxInterp[] = R"EL(
% Positions and weights of the grid points that give the value at q. Cubic: Keys, IEEE Trans. ASSP 29 (1981) 1153.
function [I, W] = el_gridweights(x, q, method)
  x = x(:); q = q(:); n = numel(x); [~, p] = sort([x; q]); c = cumsum(p <= n); k = zeros(n + numel(q), 1); k(p) = c; k = min(max(k(n+1:end), 1), n - 1); h = x(k+1) - x(k); t = (q - x(k)) ./ h;
  switch method
    case 'nearest', I = k + (t >= 0.5); W = ones(size(t)); W(isnan(t)) = NaN;
    case 'previous', I = k + (t >= 1); W = ones(size(t));
    case 'next', I = k + (t > 0); W = ones(size(t));
    case 'linear', I = [k, k + 1]; W = [1 - t, t];
    otherwise
      I = [k - 1, k, k + 1, k + 2]; W = [(-t.^3 + 2*t.^2 - t) / 2, (3*t.^3 - 5*t.^2 + 2) / 2, (-3*t.^3 + 4*t.^2 + t) / 2, (t.^3 - t.^2) / 2];
      a = k == 1; W(a, 2:4) = W(a, 2:4) + W(a, 1) .* [3 -3 1]; W(a, 1) = 0; I(a, 1) = 1; a = k == n - 1; W(a, 1:3) = W(a, 1:3) + W(a, 4) .* [1 -3 3]; W(a, 4) = 0; I(a, 4) = n;
  end
end
% Values at the rows of Q of the tensor interpolant on the grid x{1}, x{2}, ...
% The formulas between neighbors take V with more dimensions than the grid, and give one column for each value at a point.
function r = el_gridinterp(x, V, Q, method, extrap)
  d = numel(x); s = cellfun(@numel, x); m = size(Q, 1); if isinteger(V) || islogical(V), V = double(V); end, n = numel(V) / prod(s); r = zeros(m, n, 'like', V); inside = true(m, 1);
  for j = 1:d, inside = inside & Q(:, j) >= x{j}(1) & Q(:, j) <= x{j}(end); end
  if strcmp(method, 'cubic') && any(cellfun(@(v) numel(v) < 3 || any(abs(diff(v(:), 2)) > 1e-9 * (max(v) - min(v))), x)), method = 'spline'; end
  if any(strcmp(method, {'spline', 'makima', 'pchip'}))
    if ~strcmp(method, 'spline'), r = el_localgrid(x, V, Q, method); if ~strcmp(extrap, method), r(~inside) = NaN; end, else, rest = prod(s(2:end)); chunk = max(1, floor(4e6 / rest));
    for a = 1:chunk:m
      q = a:min(m, a + chunk - 1); T = reshape(V, s(1), []); T = el_splinematrix(x{1}, Q(q, 1)) * T;
      for j = 2:d, S = el_splinematrix(x{j}, Q(q, j)); T = reshape(sum(reshape(T, numel(q), s(j), []) .* S, 2), numel(q), []); end, r(q) = T;
    end, end
  else
    I = cell(1, d); W = I; for j = 1:d, [I{j}, W{j}] = el_gridweights(x{j}, Q(:, j), method); end
    w = cellfun(@(v) size(v, 2), I); step = [1 cumprod(s(1:end-1))]; c = zeros(1, d);
    for k = 0:prod(w) - 1
      p = ones(m, 1); f = ones(m, 1); a = k; for j = 1:d, c(j) = mod(a, w(j)) + 1; a = floor(a / w(j)); p = p + (I{j}(:, c(j)) - 1) * step(j); f = f .* W{j}(:, c(j)); end
      if n > 1, v = reshape(V(p + (0:n-1) * prod(s)), m, n) .* f; v(f == 0, :) = 0; else, v = reshape(V(p), m, 1) .* f; v(f == 0) = 0; end, r = r + v;
    end
  end
  if ~isreal(V) && isnumeric(extrap) && isnan(extrap), extrap = complex(NaN, NaN); end
  if isnumeric(extrap), r(~inside, :) = extrap; elseif strcmp(extrap, 'none'), r(~inside, :) = NaN; elseif ~strcmp(extrap, method)
    if any(~inside) && any(strcmp(extrap, {'nearest', 'linear', 'cubic', 'spline', 'pchip', 'makima'})), if strcmp(extrap, 'nearest'), for j = 1:d, Q(:, j) = min(max(Q(:, j), x{j}(1)), x{j}(end)); end, end, r(~inside, :) = el_gridinterp(x, V, Q(~inside, :), extrap, extrap); end, end
  r(any(isnan(Q), 2), :) = NaN;
end
% Piecewise cubic interpolation with slopes from the neighboring points, one dimension after the other.
function r = el_localgrid(x, V, Q, method)
  d = numel(x); if d == 2, r = el_bicubic(x{1}, x{2}, V, Q, method); return; end, if d > 2, x = flip(x); V = permute(V, d:-1:1); Q = Q(:, d:-1:1); end, s = cellfun(@numel, x); m = size(Q, 1); rest = prod(s(2:end)); chunk = max(1, floor(4e6 / rest)); r = zeros(m, 1, 'like', V); V = reshape(V, s(1), []); S = el_localslopes(x{1}, V, method);
  for a = 1:chunk:m
    q = a:min(m, a + chunk - 1); n = numel(q); T = el_cubicpieces(x{1}, V, S, Q(q, 1), 0);
    for j = 2:numel(x), T = reshape(permute(reshape(T, n, s(j), []), [2 1 3]), s(j), []); T = reshape(el_cubicpieces(x{j}, T, el_localslopes(x{j}, T, method), Q(q, j), n), n, []); end, r(q) = T;
  end
end
% A bicubic surface. The mixed derivative is the mean of its two estimates, so that x and y have the same role.
function r = el_bicubic(y, x, V, Q, method)
  m = size(Q, 1); chunk = max(1, floor(4e6 / size(V, 2))); r = zeros(m, 1, 'like', V); D = el_localslopes(y, V, method); X = el_localslopes(x, V.', method).'; C = (el_localslopes(x, D.', method).' + el_localslopes(y, X, method)) / 2;
  for a = 1:chunk:m, q = a:min(m, a + chunk - 1); T = el_cubicpieces(y, V, D, Q(q, 1), 0).'; S = el_cubicpieces(y, X, C, Q(q, 1), 0).'; r(q) = el_cubicpieces(x, T, S, Q(q, 2), numel(q)); end
end
% The cubic through the values and slopes at x. Each column of Y at each q; or, for n > 0, the column j at the element mod(j, n) of q.
function v = el_cubicpieces(x, Y, S, q, n)
  x = x(:); m = numel(x); k = min(max(sum(q(:).' >= x, 1).', 1), m - 1); h = x(k+1) - x(k); t = (q(:) - x(k)) ./ h;
  if n > 0, c = size(Y, 2) / n; k = repmat(k, c, 1) + (0:size(Y, 2) - 1)' * m; h = repmat(h, c, 1); t = repmat(t, c, 1); y0 = Y(k); y1 = Y(k+1); d0 = S(k); d1 = S(k+1); y0 = y0(:); y1 = y1(:); d0 = d0(:); d1 = d1(:); else, y0 = Y(k, :); y1 = Y(k+1, :); d0 = S(k, :); d1 = S(k+1, :); end
  v = (1 + 2 * t) .* (1 - t).^2 .* y0 + t .* (1 - t).^2 .* h .* d0 + t.^2 .* (3 - 2 * t) .* y1 + t.^2 .* (t - 1) .* h .* d1;
end
% Ref: Fritsch & Butland, SIAM J. Sci. Stat. Comput. 5 (1984) 300; Akima, J. ACM 17 (1970) 589.
% https://doi.org/10.1137/0905021
% https://doi.org/10.1145/321607.321609
% The weights of makima have the mean of two slopes added, as the option makima of Akima1DInterpolator in SciPy.
function S = el_localslopes(x, Y, method)
  if ~isreal(Y), S = complex(el_localslopes(x, real(Y), method), el_localslopes(x, imag(Y), method)); return; end
  h = diff(x(:)); n = numel(x); d = diff(Y, 1, 1) ./ h; if n == 2, S = [d; d]; return; end, S = zeros(size(Y), 'like', Y);
  if strcmp(method, 'makima')
    a = 2 * d(1, :) - d(2, :); b = 2 * d(end, :) - d(end-1, :); d = [2 * a - d(1, :); a; d; b; 2 * b - d(end, :)]; w = abs(diff(d, 1, 1)) + abs(d(1:end-1, :) + d(2:end, :)) / 2; u = w(3:n+2, :); v = w(1:n, :); S = (u .* d(2:n+1, :) + v .* d(3:n+2, :)) ./ (u + v); S(u + v == 0) = 0; return;
  end
  p = d(1:n-2, :); q = d(2:n-1, :); a = 2 * h(2:n-1) + h(1:n-2); b = h(2:n-1) + 2 * h(1:n-2); s = (a + b) ./ (a ./ p + b ./ q); s(p .* q <= 0) = 0; S(2:n-1, :) = s;
  S(1, :) = el_endslope(h(1), h(2), d(1, :), d(2, :)); S(n, :) = el_endslope(h(n-1), h(n-2), d(n-1, :), d(n-2, :));
end
function s = el_endslope(h, g, d, e), s = ((2 * h + g) * d - h * e) / (h + g); s(sign(s) ~= sign(d)) = 0; k = sign(d) ~= sign(e) & abs(s) > 3 * abs(d); s(k) = 3 * d(k); end
function S = el_splinematrix(x, q)
  n = numel(x); if n == 2, [I, W] = el_gridweights(x, q, 'linear'); S = zeros(numel(q), 2); S(:, 1) = W(:, 1); S(:, 2) = W(:, 2); return; end
  S = zeros(numel(q), n); for k = 1:n, e = zeros(n, 1); e(k) = 1; S(:, k) = interp1(x(:), e, q(:), 'spline'); end
end
function x = el_gridvectors(c, s, name)
  d = numel(c); x = cell(1, d);
  for j = 1:d
    g = double(c{j}); if isvector(g) && numel(g) == s(j), x{j} = g(:); else
      el_check(isequal(size(g), s), name, 'the grid must have the size of the values'); k = repmat({1}, 1, d); k{j} = ':'; x{j} = reshape(g(k{:}), [], 1); end
    el_check(numel(x{j}) > 1 && all(diff(x{j}) > 0) || all(diff(x{j}) < 0), name, 'the grid vectors must be monotonic with at least two points');
  end
end
function [Q, shape] = el_queries(c, name)
  v = cellfun(@isvector, c); s = cellfun(@numel, c); same = all(cellfun(@(q) isequal(size(q), size(c{1})), c));
  if ~same && all(v) && ~(all(s == s(1)) && all(cellfun(@isrow, c) == isrow(c{1}))), g = cell(1, numel(c)); [g{:}] = ndgrid(c{:}); c = g; else, el_check(same, name, 'the query points must have the same size'); end
  shape = size(c{1}); c = cellfun(@(q) double(q(:)), c, 'UniformOutput', false); Q = [c{:}];
end
function r = interpn(varargin), r = el_interpn('interpn', varargin); end
function r = el_interpn(name, a)
  method = 'linear'; extrap = []; k = find(cellfun(@(q) ischar(q) || isstring(q), a), 1);
  if ~isempty(k), method = lower(char(a{k})); if numel(method) > 1 && method(1) == '*', method = method(2:end); end, if numel(a) > k, extrap = a{k+1}; end, a = a(1:k-1); elseif mod(numel(a), 2) == 0 && numel(a) > 2, extrap = a{end}; a = a(1:end-1); end
  el_check(any(strcmp(method, {'linear', 'nearest', 'cubic', 'spline', 'pchip', 'makima'})), name, 'unknown method'); if isempty(extrap), extrap = NaN; if strcmp(method, 'spline'), extrap = 'spline'; end, end
  if numel(a) == 1, a{2} = 1; end
  if numel(a) == 2 && isscalar(a{2}) && ~isvector(a{1}), V = a{1}; d = ndims(V); s = size(V); q = arrayfun(@(m) 1:2^-a{2}:m, s, 'UniformOutput', false); g = cell(1, d); [g{:}] = ndgrid(q{:}); x = arrayfun(@(m) (1:m)', s, 'UniformOutput', false); q = g;
  else
    d = (numel(a) - 1) / 2;
    if d == floor(d) && (isvector(a{1}) || d > 1 && ndims(a{1}) == d), V = a{d+1}; s = size(V); if d == 1, s = numel(V); end, x = el_gridvectors(a(1:d), s, name); q = a(d+2:end);
    else, V = a{1}; d = numel(a) - 1; s = size(V); el_check(d == ndims(V), name, 'the number of arguments does not match the dimensions'); x = arrayfun(@(m) (1:m)', s, 'UniformOutput', false); q = a(2:end); end
  end
  for j = 1:numel(x), if x{j}(1) > x{j}(end), x{j} = flip(x{j}); V = flip(V, j); end, end
  [Q, shape] = el_queries(q, name); r = reshape(el_gridinterp(x, V, Q, method, extrap), shape);
end
function r = interp2(varargin), r = el_interpxy('interp2', 2, varargin); end
function r = interp3(varargin), r = el_interpxy('interp3', 3, varargin); end
% The first two dimensions of the arguments are (y, x).
function r = el_interpxy(name, d, a)
  k = find(cellfun(@(q) ischar(q) || isstring(q), a), 1); if isempty(k), k = numel(a) + 1; end, c = a(1:k-1); o = a(k:end); if isempty(o) && any(numel(c) == [d + 2, 2 * d + 2]), o = {'linear', c{end}}; c = c(1:end-1); end
  el_check(numel(c) > 0 && (isnumeric(c{1}) || islogical(c{1})), name, 'the first argument must be numeric');
  if numel(c) <= d + 1, el_check(ndims(c{1}) == d, name, 'the values must have the dimension of the grid'); end
  if numel(c) == 2, el_check(isscalar(c{2}) && isreal(c{2}) && c{2} >= 0 && c{2} == floor(c{2}), name, 'the number of refinements must be a nonnegative integer'); end
  if numel(c) <= 2 && numel(c) < d + 1, r = el_interpn(name, [c o]); return; end
  if numel(c) == 2 * d + 1
    c = c([2 1 3:d+1, d+1+[2 1 3:d]]); V = c{d+1}; el_check(ndims(V) == d, name, 'the values must have the dimension of the grid'); x = el_gridvectors(c(1:d), size(V), name); q = c(d+2:end);
  else, el_check(numel(c) == d + 1, name, 'invalid number of arguments'); V = c{1}; s = size(V); x = arrayfun(@(m) (1:m)', s, 'UniformOutput', false); p = [2 1 3:d]; q = c(1 + p); end
  if d == 2 && all(cellfun(@isvector, q)) && iscolumn(q{1}) && isrow(q{2}) && numel(q{1}) + numel(q{2}) > 2, [q{1}, q{2}] = ndgrid(q{1}, q{2}); end
  r = el_interpn(name, [x {V} q o]);
end
% B-splines of order k on the knots t at the points x. Ref: de Boor, A Practical Guide to Splines (1978) Ch. IX-X.
% https://doi.org/10.1007/978-1-4612-6333-3
function N = el_bsplines(t, k, x, d)
  if nargin < 4, d = 0; end, t = t(:).'; x = x(:); m = numel(t) - 1; N = double(x >= t(1:m) & x < t(2:m+1)); e = find(t(1:m) < t(2:m+1), 1, 'last'); N(x == t(end), e) = 1;
  for j = 2:k
    m = numel(t) - j; a = t(j:j+m-1) - t(1:m); b = t(j+1:j+m) - t(2:m+1);
    if j > k - d  % the derivative. Ref: de Boor, B(asic)-Spline Basics, revised MRC Tech. Rep. 2952 (1986), eq. 10.4.
      L = repmat((j - 1) ./ a, numel(x), 1); R = -repmat((j - 1) ./ b, numel(x), 1);
    else, L = (x - t(1:m)) ./ a; R = (t(j+1:j+m) - x) ./ b; end
    L(:, a == 0) = 0; R(:, b == 0) = 0; N = L .* N(:, 1:m) + R .* N(:, 2:m+1);
  end
end
function k = augknt(k, n, m), if nargin < 3, m = 1; end, k = sort(k(:).'); u = unique(k); i = repmat(u(2:end-1), m, 1); k = [u(1) * ones(1, n), i(:).', u(end) * ones(1, n)]; end
function t = aptknt(x, k), x = x(:).'; n = numel(x); el_check(n >= k && all(diff(x) >= 0), 'aptknt', 'at least k increasing points are needed'); i = zeros(1, n - k); for j = 1:n-k, i(j) = mean(x(j+1:j+k-1)); end, t = [x(1) * ones(1, k), i, x(n) * ones(1, k)]; end
% The knots of the interpolation with the smallest error bound, by Newton steps. Ref: de Boor, ibid., Ch. XIII.
function t = optknt(x, k, maxiter)
  if nargin < 3, maxiter = 10; end, x = x(:).'; n = numel(x); el_check(isscalar(k) && k == floor(k) && k > 1 && n >= k && all(diff(x) > 0), 'optknt', 'at least k increasing points and an order above 1 are needed'); m = n - k; z = zeros(1, m); for j = 1:m, z(j) = mean(x(j+1:j+k-1)); end
  if k > 2 && m > 0
    s = (-1).^(0:m-1); up = [x, x(n) + (1:k) * (x(n) - x(1))]; w = k ./ (x(k+1:n) - x(1:m));
    for it = 1:max(maxiter, 1)
      B = el_bsplines(x, k, z).'; C = el_bsplines(up, k + 1, z).'; C = flip(cumsum(flip(C, 1), 1), 1); F = 2 * C(1:m, :) * s.' + (-1)^m; J = 2 * (w.' .* B) .* s; d = -(J \ F).';
      a = 1; lim = [x(1) z x(n)]; while a > 1e-10 && any(diff([x(1), z + a * d, x(n)]) <= 0.1 * diff(lim)), a = a / 2; end, z = z + a * d; if norm(d, inf) <= 1e-12 * (x(n) - x(1)), break; end
    end
  end
  t = [x(1) * ones(1, k), z, x(n) * ones(1, k)];
end
function s = spmak(t, c), t = t(:).'; if isvector(c), c = c(:).'; end, el_check(numel(t) > size(c, 2), 'spmak', 'there must be more knots than coefficients'); s = struct('form', 'B-', 'knots', t, 'coefs', c, 'number', size(c, 2), 'order', numel(t) - size(c, 2), 'dim', size(c, 1)); end
% The value j of a repeated site is the derivative of order j - 1.
function s = spapi(t, x, y)
  x = x(:).'; n = numel(x); if isvector(y), y = y(:).'; end, el_check(size(y, 2) == n, 'spapi', 'there must be one value for each site'); [x, p] = sort(x); y = y(:, p);
  r = zeros(1, n); for j = 2:n, if x(j) == x(j-1), r(j) = r(j-1) + 1; end, end
  if isscalar(t), el_check(max(r) < t, 'spapi', 'a site is repeated more often than the order'); t = aptknt(x, t); end, t = t(:).';
  k = numel(t) - n; el_check(k > 0, 'spapi', 'there must be more knots than sites'); el_check(max(r) < k, 'spapi', 'a site is repeated more often than the order');
  N = zeros(n); for j = 0:max(r), N(r == j, :) = el_bsplines(t, k, x(r == j), j); end
  e = find(x == t(end)); ok = diag(N).' ~= 0 | (x > t(1:n) & x < t(k+1:k+n)); ok(e) = diag(fliplr(N(e, e))) ~= 0;
  el_check(all(ok), 'spapi', 'the sites and knots do not satisfy the Schoenberg-Whitney conditions'); s = spmak(t, (sparse(N) \ y.').');
end
function v = fnval(f, x, varargin)
  if isstruct(x), [f, x] = deal(x, f); end, el_check(isstruct(f) && isfield(f, 'form'), 'fnval', 'the argument must be a spline'); if strcmp(f.form, 'pp'), v = ppval(f, x); return; end
  N = el_bsplines(f.knots, f.order, x); v = f.coefs * N.'; if f.dim == 1, v = reshape(v, size(x)); elseif ~isvector(x), v = reshape(v, [f.dim size(x)]); end
end
function g = fnder(f, n)
  if nargin < 2, n = 1; end, g = f; el_check(isscalar(n) && n >= 0 && n == floor(n), 'fnder', 'the order must be a nonnegative integer');
  for j = 1:n
    k = g.order; if strcmp(g.form, 'pp'), c = g.coefs; if k == 1, c = 0 * c; else, c = c(:, 1:k-1) .* (k-1:-1:1); end, g = mkpp(g.breaks, c, g.dim);
    elseif k == 1, g.coefs = 0 * g.coefs; else, t = g.knots; m = g.number; w = t(k+1:k+m-1) - t(2:m); c = (k - 1) * diff(g.coefs, 1, 2) ./ w; c(:, w == 0) = 0; g = spmak(t(2:end-1), c); end
  end
end
% The integral that is zero at the left end. Ref: de Boor, B(asic)-Spline Basics, the inverse of eq. 10.3.
function g = fnint(f)
  el_checkspline(f, 'fnint'); if strcmp(f.form, 'pp'), g = ppint(f); return; end
  k = f.order; n = f.number; t = f.knots; e = max(k + 1 - sum(t == t(end)), 0); c = [zeros(f.dim, 1), cumsum(f.coefs .* (t(k+1:k+n) - t(1:n)) / k, 2)];
  t = [t(1), t, repmat(t(end), 1, e)]; g = spmak(t, [c, repmat(c(:, end), 1, numel(t) - k - 1 - size(c, 2))]);
end
function el_checkspline(f, name), el_check(isstruct(f) && isfield(f, 'form') && any(strcmp(f.form, {'pp', 'B-'})), name, 'the argument must be a spline'); end
% The part of a piecewise polynomial on the interval i. The first and the last polynomial continue outside the breaks.
function g = fnbrk(f, i)
  el_checkspline(f, 'fnbrk'); el_check(strcmp(f.form, 'pp'), 'fnbrk', 'only piecewise polynomials are supported'); el_check(isnumeric(i) && numel(i) == 2 && i(1) < i(2), 'fnbrk', 'the second argument must be an interval [a b] with a < b');
  [b, c, L, k, d] = unmkpp(f); m = prod(d); b = b(2:L); b = [i(1), b(b > i(1) & b < i(2)), i(2)]; a = b(1:end-1); r = max(sum(f.breaks(1:L).' <= a, 1), 1);
  c = c(reshape((1:m).' + (r - 1) * m, [], 1), :); h = repelem((a - f.breaks(r)).', m, 1); for j = k:-1:2, for q = 2:j, c(:, q) = c(:, q) + h .* c(:, q-1); end, end, g = mkpp(b, c, d);
end
function p = csapi(x, y), p = el_piecewise('csapi', x, y); end
% The natural cubic spline curve through the columns of p, with centripetal parameters.
% Ref: Floater, Comput. Aided Geom. Des. 25 (2008) 148, Sec. 1. https://doi.org/10.1016/j.cagd.2007.08.001
% Ref: Reinsch, Numer. Math. 10 (1967) 177, eq. 8-10. https://doi.org/10.1007/BF02162161
function f = cscvn(p)
  el_check(isnumeric(p) && ismatrix(p) && size(p, 2) > 1, 'cscvn', 'the argument must be a matrix with at least two columns'); y = double(p).'; [n, m] = size(y); h = sum(diff(y, 1, 1).^2, 2).^(1/4); el_check(all(h > 0 & isfinite(h)), 'cscvn', 'neighboring points must be finite and different');
  s = diff(y, 1, 1) ./ h; c = zeros(n, m); if n > 2, u = h(1:n-2); v = h(2:n-1); c(2:n-1, :) = full(spdiags([v, 2 * (u + v), u] / 3, -1:1, n - 2, n - 2) \ diff(s, 1, 1)); end
  d = diff(c, 1, 1) ./ (3 * h); w = {d, c(1:n-1, :), s - h .* (c(1:n-1, :) + h .* d), y(1:n-1, :)}; for j = 1:4, w{j} = reshape(w{j}.', [], 1); end, f = mkpp([0; cumsum(h)], [w{:}], m);
end
% The points of the graph of a function or of a curve; a call without an output plots them.
function p = fnplt(f)
  el_checkspline(f, 'fnplt'); if strcmp(f.form, 'pp'), t = f.breaks; else, t = f.knots; end, m = prod(f.dim); el_check(m <= 3, 'fnplt', 'the values must have at most three components');
  x = unique([linspace(t(1), t(end), 101), t]); v = fnval(f, x); if m == 1, v = [x; v]; end
  if nargout > 0, p = v; elseif m == 3, plot3(v(1, :), v(2, :), v(3, :)); else, plot(v(1, :), v(2, :)); end
end
function [v, c] = voronoin(X, varargin)
  el_check(isnumeric(X) && isreal(X) && size(X, 2) == 2, 'voronoin', 'only points in the plane are supported'); t = delaunay(X); a = X(t(:, 1), :); b = X(t(:, 2), :) - a; d = X(t(:, 3), :) - a; w = 2 * (b(:, 1) .* d(:, 2) - b(:, 2) .* d(:, 1)); nb = sum(b.^2, 2); nd = sum(d.^2, 2);
  z = a + [d(:, 2) .* nb - b(:, 2) .* nd, b(:, 1) .* nd - d(:, 1) .* nb] ./ w; [~, i, j] = uniquetol(z, 1e-10, 'ByRows', true); v = [inf inf; z(i, :)]; j = j(:) + 1; n = size(X, 1); c = cell(n, 1); E = sort([t(:, [1 2]); t(:, [2 3]); t(:, [3 1])], 2); [E, ~, m] = unique(E, 'rows'); h = E(accumarray(m(:), 1) == 1, :); T = [t(:) repmat((1:size(t, 1))', 3, 1)]; T = accumarray(T(:, 1), T(:, 2), [n 1], @(q) {q}); hull = ismember(1:n, h(:));
  for k = 1:n, q = unique(j(T{k})); u = v(q, :) - X(k, :); [~, o] = sort(atan2(u(:, 2), u(:, 1))); c{k} = reshape(q(o), 1, []); if hull(k), c{k} = [1 c{k}]; end, end
end
)EL";

// ---- graphs, signals and small numeric functions ----
static constexpr const char toolboxSignal[] = R"EL(
function c = conv2(a, b, varargin)
  shape = 'full'; if ~isempty(varargin) && (ischar(varargin{end}) || isstring(varargin{end})), shape = lower(char(varargin{end})); varargin(end) = []; end
  if ~isempty(varargin), el_check(isscalar(varargin) && isvector(a) && isvector(b), 'conv2', 'the first two arguments must be vectors'); if isempty(a) || isempty(b), c = []; return; end, c = conv2(conv2(varargin{1}, a(:), shape), b(:).', shape); return; end
  el_check((isnumeric(a) || islogical(a)) && (isnumeric(b) || islogical(b)) && ismatrix(a) && ismatrix(b), 'conv2', 'the arguments must be matrices'); if ~isa(a, 'single'), a = double(a); end, if ~isa(b, 'single'), b = double(b); end
  el_check(any(strcmp(shape, {'full', 'same', 'valid'})), 'conv2', 'unknown shape'); c = convn(a, b, shape);
end
function varargout = islocalmax(A, varargin), [varargout{1:max(nargout, 1)}] = el_localmax('islocalmax', A, varargin{:}); end
function varargout = islocalmin(A, varargin), [varargout{1:max(nargout, 1)}] = el_localmax('islocalmin', -double(A), varargin{:}); end
function [tf, P] = el_localmax(name, A, varargin)
  el_check((isnumeric(A) || islogical(A)) && isreal(A), name, 'the input must be real'); dim = find(size(A) ~= 1, 1); if isempty(dim), dim = 1; end, low = 0; sel = 'center'; o = varargin; if ~isempty(o) && isnumeric(o{1}), dim = o{1}; o(1) = []; end
  for k = 1:2:numel(o), switch lower(char(o{k})), case 'minprominence', low = o{k+1}; case 'flatselection', sel = lower(char(o{k+1})); otherwise, error(['Eigenkleid:' name ':badOption'], '%s: the option ''%s'' is not supported', name, char(o{k})); end, end
  p = [dim, setdiff(1:max(ndims(A), dim), dim)]; B = permute(double(A), p); s = size(B); tf = false(s); P = zeros(s);
  for c = 1:prod(s(2:end)) * (s(1) > 2)
    x = B(:, c); n = numel(x); a = [1; find(diff(x) ~= 0) + 1]; b = [a(2:end) - 1; n]; v = x(a); m = numel(v); k = find([false; v(2:m-1) > v(1:m-2) & v(2:m-1) > v(3:m); false]);
    for i = k.'
      if nargout > 1 || low > 0, l = find(v(1:i-1) > v(i), 1, 'last'); if isempty(l), l = 1; end, r = i + find(v(i+1:m) > v(i), 1); if isempty(r), r = m; end, h = v(i) - max(min(v(l:i)), min(v(i:r))); else, h = inf; end
      if h < low, continue; end, switch sel, case 'center', j = floor((a(i) + b(i)) / 2); case 'first', j = a(i); case 'last', j = b(i); otherwise, j = a(i):b(i); end, tf(j, c) = true; P(j, c) = h;
    end
  end
  tf = ipermute(tf, p); P = ipermute(P, p);
end
function r = rms(x, varargin), el_check(isnumeric(x), 'rms', 'the input must be numeric'); r = sqrt(mean(abs(x).^2, varargin{:})); end
function varargout = gradient(f, varargin)
  if isa(f, 'function_handle'), error('Eigenkleid:gradient:notSupported', 'gradient: function handles are not supported'); end
  el_check(isfloat(f), 'gradient', 'the input must be a floating point array');
  if isvector(f) && ~isempty(f), dims = find(size(f) ~= 1); if isempty(dims), dims = 1; end, else, dims = [2 1 3:ndims(f)]; end, h = varargin; if isempty(h), h = {1}; end, if isscalar(h), h = repmat(h, 1, numel(dims)); end
  el_check(numel(h) == numel(dims), 'gradient', 'one spacing for each dimension is needed'); varargout = cell(1, max(nargout, 1));
  for k = 1:numel(varargout)
    d = dims(k); n = size(f, d); p = [d, setdiff(1:ndims(f), d)]; v = permute(f, p); s = size(v); v = reshape(v, n, []); x = h{k}; if isscalar(x), x = (0:n-1)' * x; else, x = x(:); end, g = zeros(size(v), 'like', v);
    if n > 1, g(1, :) = (v(2, :) - v(1, :)) / (x(2) - x(1)); g(n, :) = (v(n, :) - v(n-1, :)) / (x(n) - x(n-1)); g(2:n-1, :) = (v(3:n, :) - v(1:n-2, :)) ./ (x(3:n) - x(1:n-2)); end, varargout{k} = ipermute(reshape(g, s), p);
  end
end
function b = padarray(a, n, varargin)
  v = 0; way = 'both'; for k = 1:numel(varargin), o = varargin{k}; if ischar(o) || isstring(o), if any(strcmpi(o, {'pre', 'post', 'both'})), way = lower(char(o)); else, v = lower(char(o)); end, else, v = o; end, end
  el_check(isnumeric(n) && all(n >= 0) && all(n == floor(n)), 'padarray', 'the padding must be nonnegative integers'); d = max(ndims(a), numel(n)); n(end+1:d) = 0; s = size(a); s(end+1:d) = 1; i = cell(1, d); j = i;
  for k = 1:d
    pre = n(k) * ~strcmp(way, 'post'); post = n(k) * ~strcmp(way, 'pre'); i{k} = pre + (1:s(k)); q = 1-pre:s(k)+post; m = s(k); t(k) = pre + s(k) + post;
    if ischar(v), switch v, case 'replicate', q = min(max(q, 1), m); case 'circular', q = mod(q - 1, m) + 1; case 'symmetric', q = mod(q - 1, 2 * m) + 1; q = min(q, 2 * m + 1 - q); otherwise, error('Eigenkleid:padarray:badOption', 'padarray: unknown method'); end, j{k} = q; end
  end
  if ischar(v), b = a(j{:}); else, b = repmat(cast(v, class(a)), t); b(i{:}) = a; end
end
% Ref: Abramowitz & Stegun (1964) 7.3; the continued fraction of erfc for large arguments, 7.1.14.
function [c, s] = el_fresnel(x)
  c = zeros(size(x)); s = c; a = abs(x); k = a < 1.8; t = pi / 2 * a(k).^2; u = a(k); f = u; g = zeros(size(u)); for n = 1:40, u = u .* t / n; m = u / (2 * n + 1); switch mod(n, 4), case 0, f = f + m; case 1, g = g + m; case 2, f = f - m; case 3, g = g - m; end, end, c(k) = f; s(k) = g;
  k = a >= 1.8 & isfinite(a); z = sqrt(pi) / 2 * (1 - 1i) * a(k); w = zeros(size(z)); for n = 120:-1:1, w = (n / 2) ./ (z + w); end, e = (1 + 1i) / 2 * (1 - exp(-1i * 0 - z.^2) ./ (sqrt(pi) * (z + w))); c(k) = real(e); s(k) = imag(e); c(isinf(a)) = 0.5; s(isinf(a)) = 0.5; c(isnan(x)) = NaN; s(isnan(x)) = NaN; c = c .* sign(x); s = s .* sign(x);
end
function c = fresnelc(x), el_check(isreal(x), 'fresnelc', 'the argument must be real'); c = el_fresnel(x); end
function s = fresnels(x), el_check(isreal(x), 'fresnels', 'the argument must be real'); [~, s] = el_fresnel(x); end
function f = fibonacci(n)
  el_check(isnumeric(n) && all(n(:) >= 0 & n(:) == floor(n(:))), 'fibonacci', 'the argument must be a nonnegative integer'); f = zeros(size(n)); for k = 1:numel(n), a = 0; b = 1; for j = 1:n(k), [a, b] = deal(b, a + b); end, f(k) = a; end
end
% Ref: Abramowitz & Stegun (1964) 17.6, the arithmetic-geometric mean.
function [k, e] = ellipke(m, varargin)
  el_check(isempty(varargin) || isnumeric(varargin{1}) && isreal(varargin{1}) && isscalar(varargin{1}) && varargin{1} > 0, 'ellipke', 'the tolerance must be a positive real scalar');
  el_check(isreal(m) && all(m(:) <= 1), 'ellipke', 'the parameter must be real and at most 1'); a = ones(size(m)); b = sqrt(1 - m); s = m / 2; p = 1; for j = 1:40, c = (a - b) / 2; [a, b] = deal((a + b) / 2, sqrt(a .* b)); s = s + p * c.^2; p = 2 * p; if all(abs(c(:)) <= eps * a(:)), break; end, end, k = pi ./ (2 * a); e = k .* (1 - s); k(m == 1) = inf; e(m == 1) = 1;
end
% Ref: Kaiser & Schafer, IEEE Trans. ASSP 28 (1980) 105.
% https://doi.org/10.1109/tassp.1980.1163349
function w = kaiser(n, beta), if nargin < 2, beta = 0.5; end, el_check(isscalar(n) && isscalar(beta) && isreal(beta), 'kaiser', 'the length and the shape must be real scalars'); w = ones(n, 1); if n > 1, r = 2 * (0:n-1)' / (n - 1) - 1; w = el_i0(beta * sqrt(max(1 - r.^2, 0))) / el_i0(beta); end, end
function s = el_i0(x), s = ones(size(x)); t = s; q = x.^2 / 4; for k = 1:500, t = t .* q / k^2; s = s + t; if all(t(:) <= eps * s(:)), break; end, end, end
% Ref: Makhoul, Proc. IEEE 63 (1975) 561.
% https://doi.org/10.1109/proc.1975.9792
function [a, g] = lpc(x, p)
  if isvector(x), x = x(:); end, n = size(x, 1); if nargin < 2, p = n - 1; end, el_check(isscalar(p) && p >= 0 && p == floor(p), 'lpc', 'the order must be a nonnegative integer'); m = size(x, 2); a = zeros(m, p + 1); g = zeros(m, 1); F = ifft(abs(fft(x, 2^nextpow2(2 * n - 1))).^2);
  for c = 1:m
    r = F(1:min(p+1, n), c) / n; r(end+1:p+1) = 0; if isreal(x), r = real(r); end, h = 1; e = real(r(1)); for k = 1:p, q = -(r(k+1:-1:2).' * h(:)) / e; h = [h; 0] + q * [0; conj(h(end:-1:1))]; e = e * (1 - abs(q)^2); end, a(c, :) = h.'; g(c) = e;
  end
end
function [r, lags] = xcorr(x, varargin)
  y = x; o = varargin; if ~isempty(o) && isnumeric(o{1}) && (~isscalar(o{1}) || isscalar(x)), y = o{1}; o(1) = []; end, el_check(isvector(x) && isvector(y), 'xcorr', 'only vectors are supported'); n = max(numel(x), numel(y)); L = n - 1; s = 'none'; for k = 1:numel(o), if isnumeric(o{k}), L = o{k}; else, s = lower(char(o{k})); end, end
  N = 2^nextpow2(2 * n - 1); r = ifft(fft(x(:), N) .* conj(fft(y(:), N))); if isreal(x) && isreal(y), r = real(r); end, lags = -L:L; q = zeros(2 * L + 1, 1); k = abs(lags) < n; q(k) = r(mod(lags(k), N) + 1); r = q;
  switch s, case 'none', case 'biased', r = r / n; case 'unbiased', r = r ./ max(n - abs(lags'), 1); case {'coeff', 'normalized'}, r = r / (norm(x(:)) * norm(y(:))); otherwise, error('Eigenkleid:xcorr:badOption', 'xcorr: unknown scaling'); end, if isrow(x), r = r.'; end
end
function y = interpft(x, n, dim)
  if nargin < 3, dim = find(size(x) ~= 1, 1); if isempty(dim), dim = 1; end, end, el_check(isscalar(n) && n > 0 && n == floor(n) && isscalar(dim) && any(dim == 1:ndims(x)), 'interpft', 'invalid length or dimension'); m = size(x, dim); p = [dim, setdiff(1:max(ndims(x), dim), dim)]; v = permute(x, p); s = size(v); inc = 1; q = n; if n < m, inc = floor(m / n) + 1; q = inc * n; end, F = fft(reshape(v, m, [])); h = ceil((m + 1) / 2); G = [F(1:h, :); zeros(q - m, size(F, 2)); F(h+1:m, :)]; if mod(m, 2) == 0 && q > m, G(h, :) = G(h, :) / 2; G(h + q - m, :) = G(h, :); end
  y = ifft(G) * q / m; if isreal(x), y = real(y); end, y = y(1:inc:end, :); s(1) = n; y = ipermute(reshape(y, s), p);
end
% Ref: Savitzky & Golay, Anal. Chem. 36 (1964) 1627.
% https://doi.org/10.1021/ac60214a047
function y = sgolayfilt(x, k, f)
  el_check(mod(f, 2) == 1 && k < f, 'sgolayfilt', 'the frame must be odd and longer than the order'); h = (f - 1) / 2; V = (-h:h)'.^(0:k); B = V * pinv(V); r = isrow(x); if r, x = x.'; end, n = size(x, 1); el_check(n >= f, 'sgolayfilt', 'the signal is shorter than the frame'); y = conv2(x, B(h+1, end:-1:1).', 'same'); y(1:h, :) = B(1:h, :) * x(1:f, :); y(n-h+1:n, :) = B(h+2:f, :) * x(n-f+1:n, :); if r, y = y.'; end
end
% Ref: Gustafsson, IEEE Trans. Signal Process. 44 (1996) 988.
% https://doi.org/10.1109/78.492552
function y = filtfilt(b, a, x)
  r = isrow(x); if r, x = x.'; end, b = b(:); a = a(:); m = max(numel(a), numel(b)); b = [b; zeros(m - numel(b), 1)] / a(1); a = [a; zeros(m - numel(a), 1)] / a(1); if m == 1, y = b ^ 2 * x; if r, y = y.'; end, return; end, e = 3 * (m - 1); n = size(x, 1); el_check(n > e, 'filtfilt', 'the signal is too short for the filter');
  z = (eye(m - 1) - [-a(2:m), [eye(m - 2); zeros(1, m - 2)]]) \ (b(2:m) - b(1) * a(2:m)); y = zeros(size(x), 'like', x); for c = 1:size(x, 2), v = [2 * x(1, c) - x(e+1:-1:2, c); x(:, c); 2 * x(n, c) - x(n-1:-1:n-e, c)]; v = filter(b, a, v, z * v(1)); v = flip(v); v = flip(filter(b, a, v, z * v(1))); y(:, c) = v(e+1:e+n); end, if r, y = y.'; end
end
% A zero-phase elliptic filter in second-order sections. Ref: Orfanidis, Lecture Notes on Elliptic Filter Design (2006).
function y = lowpass(x, fpass, varargin)
  fs = 2; o = varargin; if ~isempty(o) && isnumeric(o{1}), fs = o{1}; o(1) = []; end, st = 0.85; As = 60; el_check(isnumeric(x) && isscalar(fpass) && isreal(fpass) && fpass > 0 && fpass < fs / 2, 'lowpass', 'the pass frequency must be below half the sample rate');
  for k = 1:2:numel(o), switch lower(char(o{k})), case 'steepness', st = o{k+1}; case 'stopbandattenuation', As = o{k+1}; case 'impulseresponse', if ~any(strcmpi(char(o{k+1}), {'iir', 'auto'})), error('Eigenkleid:lowpass:notSupported', 'lowpass: only the impulse response iir is supported'); end, otherwise, error('Eigenkleid:lowpass:badOption', 'lowpass: unknown option'); end, end
  el_check(isscalar(st) && st >= 0.5 && st < 1, 'lowpass', 'the steepness must be in [0.5, 1)'); fstop = fpass + (1 - st) * (fs / 2 - fpass); Wp = tan(pi * fpass / fs); Ws = tan(pi * fstop / fs); ep = sqrt(10^(0.1 / 20) - 1); k = Wp / Ws; k1 = ep / sqrt(10^(As / 20) - 1);
  R = ellipke(1 - k1^2) / ellipke(k1^2); N = ceil(R / (ellipke(1 - k^2) / ellipke(k^2))); N = N + 1 - mod(N, 2); L = (N - 1) / 2; u = (2 * (1:L) - 1) / N; kc = sqrt(1 - k1^2); k = sqrt(1 - (kc^N * prod(el_ellipcd(u - 1, kc))^4)^2); v = -1i * el_ellipasn(1i / ep, k1) / N; z = 1i * Wp ./ (k * el_ellipcd(u, k)); p = 1i * Wp * el_ellipcd(u - 1i * v, k); S = zeros(0, 6);
  q = real(1i * Wp * el_ellipcd(1i * v - 1, k)); q = (1 + q) / (1 - q); S = [(1 - q) / 2 * [1 1 0], 1, -q, 0];
  for j = 1:L, a = (1 + z(j)) / (1 - z(j)); q = (1 + p(j)) / (1 - p(j)); b = [1, -2 * real(a), abs(a)^2]; a = [1, -2 * real(q), abs(q)^2]; S(end+1, :) = [b * sum(a) / sum(b), a]; end
  r = isrow(x); if r, x = x.'; end, n = size(x, 1); e = min(n - 1, ceil(12 / max(1 - max(abs(roots(S(end, 4:6)))), 1e-4))); y = zeros(size(x));
  for c = 1:size(x, 2), v = [2 * x(1, c) - x(e+1:-1:2, c); x(:, c); 2 * x(n, c) - x(n-1:-1:n-e, c)]; for way = 1:2, for j = 1:size(S, 1), v = el_section(S(j, 1:3), S(j, 4:6), v); end, v = flip(v); end, y(:, c) = v(e+1:e+n); end, if r, y = y.'; end
end
function y = el_section(b, a, x), g = sum(b) / sum(a); z = [g - b(1); b(3) - a(3) * g]; y = filter(b, a, x, z * x(1)); end
function v = el_landen(k), v = []; while k > eps, k = (k / (1 + sqrt(1 - k^2)))^2; v(end+1) = k; end, end
function w = el_ellipcd(u, k), w = cos(u * pi / 2); for q = flip(el_landen(k)), w = (1 + q) * w ./ (1 + q * w.^2); end, end
function u = el_ellipasn(w, k), v = [k el_landen(k)]; for n = 2:numel(v), w = 2 * w ./ ((1 + v(n)) * (1 + sqrt(1 - w.^2 * v(n-1)^2))); end, u = 2 / pi * asin(w); end
function t = timeit(f, varargin), el_check(isa(f, 'function_handle'), 'timeit', 'a function handle is needed'); f(); n = 1; while true, s = tic; for k = 1:n, f(); end, d = toc(s); if d > 1e-3 || n > 1e6, break; end, n = 10 * n; end, r = zeros(1, 7); for j = 1:7, s = tic; for k = 1:n, f(); end, r(j) = toc(s) / n; end, t = median(r); end
function s = replace(s, old, new), el_check(ischar(s) || isstring(s) || iscellstr(s), 'replace', 'the first argument must be text'); old = cellstr(old); new = cellstr(new); el_check(isscalar(new) || numel(new) == numel(old), 'replace', 'the numbers of old and new texts must match'); if isscalar(new), new = repmat(new, size(old)); end, [~, p] = sort(cellfun(@numel, old), 'descend'); if isscalar(old), s = strrep(s, old{1}, new{1}, 'overlaps', false); return; end, e = strjoin(cellfun(@(t) regexptranslate('escape', t), old(p), 'UniformOutput', false), '|'); c = cellstr(s); for k = 1:numel(c), [m, r] = regexp(c{k}, e, 'match', 'split'); for j = 1:numel(m), m{j} = new{find(strcmp(old, m{j}), 1)}; end, q = [r; [m {''}]]; c{k} = [q{:}]; end, if ischar(s), s = c{1}; elseif isstring(s), s = reshape(string(c), size(s)); else, s = c; end, end
% The texts of dates, durations and categories for jsonencode, empty for a missing one.
function c = el_jsontexts(x)
  gone = ismissing(x); some = ~gone; f = {};
  if isa(x, 'datetime'), f = 'yyyy-MM-dd''T''HH:mm:ss'; s = second(x); if any(s(some) ~= fix(s(some))), f = [f '.SSS']; end, if ~isempty(x.TimeZone), f = [f 'XXX']; end, f = {f}; elseif isa(x, 'duration'), s = seconds(x); f = {'hh:mm:ss'}; if any(s(some) ~= fix(s(some))), f = {'hh:mm:ss.SSS'}; end, end
  c = cellstr(x, f{:}); c(gone) = {''};
end
function n = gpuDeviceCount(varargin), n = 0; end
function tf = canUseGPU(), tf = false; end
function g = gpuDevice(varargin), if nargin == 1 && isempty(varargin{1}), g = []; return; end, error('Eigenkleid:gpuDevice:noDevice', 'No supported GPU device is available'); end
function c = classUnderlying(x), c = class(x); if isa(x, 'dlarray'), c = class(extractdata(x)); elseif isa(x, 'gpuArray'), c = underlyingType(x); end, end
)EL";

// ---- files and tables ----
static constexpr const char toolboxFiles[] = R"EL(
function varargout = importdata(file, delim, nh)
  [~, ~, ext] = fileparts(char(file)); if strcmpi(ext, '.mat'), s = load(char(file), '-mat'); f = fieldnames(s); if isscalar(f), s = s.(f{1}); end, varargout = {s, '', 0}; return; end
  if any(strcmpi(ext, {'.png', '.jpg', '.jpeg', '.bmp', '.gif', '.tif', '.tiff', '.pgm', '.ppm'})), varargout = {imread(char(file)), '', 0}; return; end
  t = strrep(fileread(char(file)), sprintf('\r'), ''); l = strsplit(t, newline, 'CollapseDelimiters', false); if ~isempty(l) && isempty(l{end}), l(end) = []; end
  if nargin < 2, delim = ''; else, delim = sprintf(char(delim)); end, given = nargin > 2; if ~given, nh = 0; while nh < numel(l) && (isempty(strtrim(l{nh+1})) || any(isnan(el_numbers(l{nh+1}, delim)))), nh = nh + 1; end, end
  if nh >= numel(l) && nh > 0, varargout = {l(:), delim, nh}; return; end
  if isempty(delim) && nh < numel(l), c = {',', sprintf('\t'), ';', ':', ' '}; k = find(cellfun(@(x) any(strtrim(l{nh+1}) == x), c), 1); if ~isempty(k), delim = c{k}; end, end
  if ~given, nh = 0; while nh < numel(l) && (isempty(strtrim(l{nh+1})) || any(isnan(el_numbers(l{nh+1}, delim)))), nh = nh + 1; end, end
  rows = cellfun(@(s) el_numbers(s, delim), l(nh+1:end), 'UniformOutput', false); rows = rows(~cellfun(@isempty, rows)); n = max([0 cellfun(@numel, rows)]); d = NaN(numel(rows), n); for k = 1:numel(rows), d(k, 1:numel(rows{k})) = rows{k}; end
  if nh == 0, r = d; else, r = struct('data', d, 'textdata', {l(1:nh)'}); if any(strcmp(delim, {'', ' '})), h = strsplit(strtrim(l{nh})); else, h = strtrim(strsplit(l{nh}, delim, 'CollapseDelimiters', false)); end, if numel(h) == n && n > 1, r.colheaders = h; end, end, varargout = {r, delim, nh};
end
function v = el_numbers(s, delim)
  if any(strcmp(delim, {'', ' '})), s = strtrim(strrep(strrep(s, ',', ' '), sprintf('\t'), ' ')); if isempty(s), v = []; return; end, c = regexp(s, ' +', 'split'); else, if isempty(strtrim(s)), v = []; return; end, c = strsplit(s, delim, 'CollapseDelimiters', false); end, v = str2double(c); e = cellfun(@isempty, strtrim(c)); v(e) = NaN;
end
function varargout = textread(file, varargin), id = fopen(char(file), 'r'); el_check(id >= 0, 'textread', 'the file cannot be opened'); done = onCleanup(@() fclose(id)); o = varargin; if isempty(o) && nargout < 2, varargout = {load(char(file), '-ascii')}; return; end, if isempty(o), o = {'%f'}; end, k = 2; while k < numel(o), if strcmpi(o{k}, 'bufsize'), o(k:k+1) = []; else, k = k + 2; end, end, c = textscan(id, o{:}); varargout = c; end
function s = el_optstruct(o, name, known, s), el_check(mod(numel(o), 2) == 0, name, 'options must be given as name and value pairs'); for k = 1:2:numel(o), j = find(strcmpi(known, char(o{k})), 1); if isempty(j), error(['Eigenkleid:' name ':badOption'], '%s: the option ''%s'' is not supported', name, char(o{k})); end, s.(known{j}) = o{k+1}; end, end
function o = delimitedTextImportOptions(varargin)
  s = el_optstruct(varargin, 'delimitedTextImportOptions', {'NumVariables', 'Delimiter', 'VariableNames', 'VariableTypes', 'DataLines', 'ExtraColumnsRule', 'EmptyLineRule', 'VariableNamesLine', 'LineEnding'}, struct('NumVariables', 0)); o = struct('Delimiter', ',', 'VariableNames', {{}}, 'VariableTypes', {{}}, 'DataLines', [1 Inf], 'ExtraColumnsRule', 'addvars', 'EmptyLineRule', 'skip', 'VariableNamesLine', 0, 'LineEnding', newline); n = s.NumVariables; o.VariableNames = arrayfun(@(k) sprintf('Var%d', k), 1:n, 'UniformOutput', false); o.VariableTypes = repmat({'char'}, 1, n); f = fieldnames(s); for k = 1:numel(f), if ~strcmp(f{k}, 'NumVariables'), o.(f{k}) = s.(f{k}); end, end
end
% The fields of delimited text in one column of cells for each line; quoted fields can hold delimiters and line ends.
function rows = el_fields(t, delim)
  t = strrep(t, sprintf('\r\n'), newline); if ~isempty(t) && t(end) ~= newline, t(end+1) = newline; end, if ~any(t == '"'), l = strsplit(t(1:end-1), newline, 'CollapseDelimiters', false); rows = cellfun(@(s) strsplit(s, delim, 'CollapseDelimiters', false), l, 'UniformOutput', false); return; end
  out = mod(cumsum(t == '"'), 2) == 0; e = find(t == newline & out); d = find(ismember(t, delim) & out); cut = sort([e d]); last = t(cut) == newline; from = [1 cut(1:end-1) + 1]; rows = cell(1, numel(e)); f = arrayfun(@(a, b) t(a:b-1), from, cut, 'UniformOutput', false); q = cellfun(@(s) numel(s) > 1 && s(1) == '"' && s(end) == '"', f); f(q) = cellfun(@(s) strrep(s(2:end-1), '""', '"', 'overlaps', false), f(q), 'UniformOutput', false); b = find(last); a = [1 b(1:end-1) + 1]; for k = 1:numel(b), rows{k} = f(a(k):b(k)); end
end
% The options that readtable takes as its second argument, after a look at the file.
function o = detectImportOptions(file, varargin)
  s = el_optstruct(varargin, 'detectImportOptions', {'Delimiter', 'FileType', 'NumHeaderLines', 'TextType', 'ReadVariableNames'}, struct('Delimiter', '', 'NumHeaderLines', 0, 'TextType', 'char', 'ReadVariableNames', []));
  t = fileread(char(file)); d = el_delimiter(s.Delimiter, file, t); r = el_fields(t, d); r = r(s.NumHeaderLines+1:end); T = readtable(file, 'Delimiter', s.Delimiter, 'NumHeaderLines', s.NumHeaderLines, 'TextType', s.TextType, 'ReadVariableNames', s.ReadVariableNames); n = width(T); h = s.ReadVariableNames; if isempty(h), h = ~isempty(r) && all(isnan(str2double(r{1}))); end
  o = delimitedTextImportOptions('NumVariables', n, 'Delimiter', d, 'VariableNames', T.Properties.VariableNames); o.DataLines = [s.NumHeaderLines + 1 + el_opton(h), Inf]; if el_opton(h), o.VariableNamesLine = s.NumHeaderLines + 1; end
  for k = 1:n, c = class(T{:, k}); if strcmp(c, 'cell'), c = 'char'; end, o.VariableTypes{k} = c; end
end
function o = setvartype(o, names, type)
  el_check(isstruct(o) && isfield(o, 'VariableTypes'), 'setvartype', 'the first argument must be import options'); if nargin < 3, type = names; k = 1:numel(o.VariableTypes); elseif isnumeric(names), k = names; else, names = cellstr(names); [tf, k] = ismember(names, o.VariableNames); if ~all(tf), error('Eigenkleid:setvartype:badVariable', 'setvartype: there is no variable ''%s''', names{find(~tf, 1)}); end, end
  type = cellstr(type); if isscalar(type), type = repmat(type, 1, numel(k)); end, el_check(numel(type) == numel(k), 'setvartype', 'the numbers of variables and types must match'); o.VariableTypes(k) = type;
end
% With more than one delimiter, the text gets the first one everywhere; joined ones count as one.
function [t, d] = el_onedelimiter(t, d, join)
  if iscell(d) || isstring(d) && ~isscalar(d), d = cellfun(@(x) el_delimiter(x, '', ''), cellstr(d), 'UniformOutput', false); d = [d{:}]; end, if numel(d) > 1 && ~ischar(d) || iscell(d), d = char(d); end
  if numel(d) > 1 && (join || d(1) ~= '\\'), for k = 2:numel(d), t(t == d(k)) = d(1); end, d = d(1); end, if join && isscalar(d), e = regexptranslate('escape', d); t = regexprep(t, ['(' e ')+'], strrep(strrep(d, '\', '\\'), '$', '\$')); end
end
function d = el_delimiter(d, file, t), if isempty(d), [~, ~, x] = fileparts(char(file)); l = t(1:min([find(t == newline, 1) numel(t)])); if strcmpi(x, '.csv') || any(l == ','), d = ','; elseif any(l == sprintf('\t')), d = sprintf('\t'); elseif any(l == ';'), d = ';'; else, d = ' '; end, return; end, d = char(d); if numel(d) > 1 && d(1) ~= '\', k = find(strcmpi(d, {'comma', 'tab', 'space', 'semi', 'bar'}), 1); c = {',', sprintf('\t'), ' ', ';', '|'}; if ~isempty(k), d = c{k}; end, end, d = sprintf(d); end
function T = readtable(file, varargin)
  t = fileread(char(file)); o = []; if ~isempty(varargin) && isstruct(varargin{1}), o = varargin{1}; varargin(1) = []; end
  s = el_optstruct(varargin, 'readtable', {'Delimiter', 'ReadVariableNames', 'FileType', 'TextType', 'PreserveVariableNames', 'VariableNamingRule', 'ReadRowNames', 'NumHeaderLines', 'HeaderLines', 'TreatAsEmpty', 'MissingRule', 'ConsecutiveDelimitersRule', 'ExpectedNumVariables'}, struct('Delimiter', '', 'ReadVariableNames', [], 'TextType', 'char', 'ReadRowNames', false, 'NumHeaderLines', 0, 'HeaderLines', 0, 'TreatAsEmpty', {{}}, 'MissingRule', 'fill', 'ConsecutiveDelimitersRule', 'split', 'ExpectedNumVariables', [], 'PreserveVariableNames', false, 'VariableNamingRule', 'modify', 'FileType', 'text'));
  s.NumHeaderLines = max(s.NumHeaderLines, s.HeaderLines); el_check(any(strcmpi(s.MissingRule, {'fill', 'omitrow'})) && any(strcmpi(s.ConsecutiveDelimitersRule, {'split', 'join'})), 'readtable', 'this rule is not supported'); joined = strcmpi(s.ConsecutiveDelimitersRule, 'join'); if joined || iscell(s.Delimiter), [t, s.Delimiter] = el_onedelimiter(t, s.Delimiter, joined); end
  if ~isempty(o), delim = sprintf(char(o.Delimiter)); r = el_fields(t, delim); r = r(o.DataLines(1):min(end, o.DataLines(2))); names = cellstr(o.VariableNames); types = cellstr(o.VariableTypes); else
    delim = el_delimiter(s.Delimiter, file, t); r = el_fields(t, delim); r = r(s.NumHeaderLines+1:end); h = s.ReadVariableNames; if isempty(h), h = ~isempty(r) && all(isnan(str2double(r{1}))); end, n = numel(r{1});
    if h, names = strtrim(r{1}); r = r(2:end); if ~el_opton(s.PreserveVariableNames) && ~strcmpi(s.VariableNamingRule, 'preserve'), names = matlab.lang.makeValidName(names); end, else, names = arrayfun(@(k) sprintf('Var%d', k), 1:n, 'UniformOutput', false); end, types = {}; end
  r = r(~cellfun(@(c) isscalar(c) && isempty(strtrim(c{1})), r)); n = numel(names); m = numel(r); w = cellfun(@numel, r); if ~isempty(o) && strcmp(o.ExtraColumnsRule, 'error') && any(w > n), error('Eigenkleid:readtable:extraColumns', 'readtable: a line has more columns than variables'); end
  c = repmat({''}, m, n); for k = 1:m, j = min(w(k), n); c(k, 1:j) = r{k}(1:j); end, if ~isempty(s.TreatAsEmpty), c(ismember(strtrim(c), cellstr(s.TreatAsEmpty))) = {''}; end, if strcmpi(s.MissingRule, 'omitrow'), c = c(~any(cellfun(@isempty, strtrim(c)), 2), :); end, v = cell(1, n);
  for k = 1:n
    x = c(:, k); if isempty(types), d = str2double(x); e = cellfun(@isempty, strtrim(x)); if all(~isnan(d) | e | strcmpi(strtrim(x), 'nan')) && ~all(e), type = 'double'; else, type = char(s.TextType); end, else, type = types{k}; end
    switch type, case 'double', v{k} = str2double(x); case 'single', v{k} = single(str2double(x)); case 'string', v{k} = string(x); case 'char', v{k} = x; case 'logical', d = str2double(x); v{k} = d == 1 | strcmpi(x, 'true') | strcmpi(x, 't'); otherwise, d = str2double(x); d(isnan(d)) = 0; v{k} = cast(d, type); end
  end
  T = table(v{:}, 'VariableNames', names); if el_opton(s.ReadRowNames), rn = c(:, 1); T = T(:, 2:n); T.Properties.RowNames = rn; end
end
% Text in the format of the Protein Data Bank. Ref: wwPDB, Protein Data Bank Contents Guide, version 3.3, sections 2, 3 and 9.
function s = pdbread(file)
  el_check(nargin == 1 && el_istext(file), 'pdbread', 'the name of a file is needed'); el_check(exist(char(file), 'file') == 2, 'pdbread', 'the file does not exist'); l = char(regexp(fileread(char(file)), '\r?\n', 'split')'); l(:, end+1:80) = ' '; t = cellstr(l(:, 1:6)); s = struct();
  k = find(strcmp(t, 'HEADER'), 1); if ~isempty(k), s.Header = struct('classification', strtrim(l(k, 11:50)), 'depDate', strtrim(l(k, 51:59)), 'idCode', strtrim(l(k, 63:66))); end
  k = strcmp(t, 'TITLE'); if any(k), s.Title = strjoin(strtrim(cellstr(l(k, 11:80)))', ' '); end
  q = l(strcmp(t, 'SEQRES'), :); if ~isempty(q), [~, i, j] = unique(q(:, 12), 'stable'); s.Sequence = struct('NumOfResidues', num2cell(str2double(cellstr(q(i, 14:17))))', 'ChainID', cellstr(q(i, 12))', 'ResidueNames', arrayfun(@(n) strjoin(regexp(reshape([q(j == n, 20:70), repmat(' ', nnz(j == n), 1)]', 1, []), '\S+', 'match'), ' '), 1:numel(i), 'UniformOutput', false)); end
  el_check(any(strcmp(t, 'ATOM') | strcmp(t, 'HETATM')), 'pdbread', 'the file has no atoms'); m = max(cumsum(strcmp(t, 'MODEL')), 1); kinds = {'ATOM', 'Atom'; 'HETATM', 'HeterogenAtom'; 'TER', 'Terminal'};
  for n = 1:max(m), for k = 1:3, if any(strcmp(t, kinds{k, 1})), s.Model(n).(kinds{k, 2}) = el_pdbatoms(l(strcmp(t, kinds{k, 1}) & m == n, :), k < 3); end, end, end
end
function a = el_pdbatoms(l, whole)
  if isempty(l), a = el_pdbatoms(repmat(' ', 1, 80), whole); a = a(1, false); return; end, c = @(i, j) strtrim(cellstr(l(:, i:j)))'; d = @(i, j) num2cell(str2double(cellstr(l(:, i:j))))';
  if whole, a = struct('AtomSerNo', d(7, 11), 'AtomName', c(13, 16), 'altLoc', c(17, 17), 'resName', c(18, 20), 'chainID', c(22, 22), 'resSeq', d(23, 26), 'iCode', c(27, 27), 'X', d(31, 38), 'Y', d(39, 46), 'Z', d(47, 54), 'occupancy', d(55, 60), 'tempFactor', d(61, 66), 'segID', c(73, 76), 'element', c(77, 78), 'charge', c(79, 80)); else, a = struct('SerialNo', d(7, 11), 'resName', c(18, 20), 'chainID', c(22, 22), 'resSeq', d(23, 26), 'iCode', c(27, 27)); end
end
function M = readmatrix(file, varargin)
  s = el_optstruct(varargin, 'readmatrix', {'Delimiter', 'NumHeaderLines', 'FileType', 'CommentStyle'}, struct('Delimiter', '', 'NumHeaderLines', [], 'FileType', 'text', 'CommentStyle', {{}})); t = el_uncomment(fileread(char(file)), s.CommentStyle); d = el_delimiter(s.Delimiter, file, t); r = el_fields(t, d); if strcmp(d, ' '), r = cellfun(@(c) c(~cellfun(@isempty, c)), r, 'UniformOutput', false); end, if ~isempty(s.NumHeaderLines), r = r(s.NumHeaderLines+1:end); else, while ~isempty(r) && all(isnan(str2double(r{1}))) && numel(r) > 1, r(1) = []; end, end, r = r(~cellfun(@(c) isempty(c) || isscalar(c) && isempty(strtrim(c{1})), r)); M = NaN(numel(r), max([0 cellfun(@numel, r)])); for k = 1:numel(r), M(k, 1:numel(r{k})) = str2double(r{k}); end
end
% Text without its comments: from a mark to the end of the line, or between two marks.
function t = el_uncomment(t, c)
  if isempty(c), return; end, el_check(el_istext(c) && isscalar(string(c)) || (iscellstr(c) || isstring(c)) && any(numel(c) == [1 2]), 'readmatrix', 'CommentStyle must be one or two texts'); c = regexptranslate('escape', cellstr(c)); if isscalar(c), t = regexprep(t, [c{1} '[^\r\n]*'], ''); else, t = regexprep(t, ['(?s)' c{1} '.*?' c{2}], ''); end
end
function writematrix(M, file, varargin)
  if nargin < 2, file = 'M.txt'; end, el_check(isnumeric(M) || islogical(M), 'writematrix', 'the matrix must be numeric'); el_check(ismatrix(M), 'writematrix', 'the array must have two dimensions'); s = el_optstruct(varargin, 'writematrix', {'Delimiter', 'WriteMode', 'FileType'}, struct('Delimiter', ',', 'WriteMode', 'overwrite', 'FileType', 'text')); d = el_delimiter(s.Delimiter, file, ''); if strcmpi(s.WriteMode, 'append'), m = 'a'; else, m = 'w'; end
  id = fopen(char(file), m); el_check(id >= 0, 'writematrix', 'the file cannot be opened'); done = onCleanup(@() fclose(id)); for k = 1:size(M, 1), fprintf(id, '%s\n', strjoin(arrayfun(@(x) sprintf('%.15g', x), double(M(k, :)), 'UniformOutput', false), d)); end
end
function writetable(T, file, varargin)
  el_check(istable(T), 'writetable', 'the first argument must be a table'); if nargin < 2, file = 'T.txt'; end, s = el_optstruct(varargin, 'writetable', {'Delimiter', 'WriteVariableNames', 'WriteRowNames', 'FileType'}, struct('Delimiter', ',', 'WriteVariableNames', true, 'WriteRowNames', false, 'FileType', 'text')); d = el_delimiter(s.Delimiter, file, ''); n = T.Properties.VariableNames; c = cell(height(T), 0); h = {}; if el_opton(s.WriteRowNames), c = T.Properties.RowNames(:); h = {'Row'}; end
  for k = 1:numel(n), v = T.(n{k}); for j = 1:size(v, 2), if iscell(v), q = v(:, j); elseif isstring(v), q = cellstr(v(:, j)); elseif ischar(v), q = cellstr(v); else, q = arrayfun(@(x) sprintf('%.15g', x), double(v(:, j)), 'UniformOutput', false); end, c(:, end+1) = cellfun(@(x) el_quoted(x, d), q, 'UniformOutput', false); if size(v, 2) > 1 && ~ischar(v), h{end+1} = sprintf('%s_%d', n{k}, j); else, h{end+1} = n{k}; end, if ischar(v), break; end, end, end
  id = fopen(char(file), 'w'); el_check(id >= 0, 'writetable', 'the file cannot be opened'); done = onCleanup(@() fclose(id)); if el_opton(s.WriteVariableNames), fprintf(id, '%s\n', strjoin(h, d)); end, for k = 1:size(c, 1), fprintf(id, '%s\n', strjoin(c(k, :), d)); end
end
function x = el_quoted(x, d), if isnumeric(x), x = sprintf('%.15g', x); end, x = char(x); if any(ismember(x, [d '"' newline])), x = ['"' strrep(x, '"', '""') '"']; end, end
function T = array2table(A, varargin)
  s = el_optstruct(varargin, 'array2table', {'VariableNames', 'RowNames'}, struct('VariableNames', {{}}, 'RowNames', {{}})); el_check(ismatrix(A), 'array2table', 'the array must have two dimensions'); n = cellstr(s.VariableNames); if isempty(s.VariableNames), n = arrayfun(@(k) sprintf('Var%d', k), 1:size(A, 2), 'UniformOutput', false); end, c = arrayfun(@(k) A(:, k), 1:size(A, 2), 'UniformOutput', false); T = table(c{:}, 'VariableNames', n); if ~isempty(s.RowNames), T.Properties.RowNames = cellstr(s.RowNames); end
end
function A = table2array(T), el_check(istable(T), 'table2array', 'the argument must be a table'); c = cellfun(@(n) T.(n), T.Properties.VariableNames, 'UniformOutput', false); A = [c{:}]; end
function run(file)
  file = char(file); [d, n, x] = fileparts(file); if ~isempty(x) && ~strcmp(x, '.m'), error('Eigenkleid:run:badFile', 'run: %s is not a script', file); end, if isempty(d), f = which(n); else, f = fullfile(d, [n '.m']); end, if isempty(f) || exist(f, 'file') ~= 2, error('Eigenkleid:run:notFound', 'run: %s not found', file); end, evalin('caller', fileread(f));
end
function [s, r] = system(cmd, varargin), el_check(ischar(cmd) || isstring(cmd), 'system', 'the command must be text'); [s, r] = el_system(char(cmd), nargout < 2 || any(strcmp(varargin, '-echo'))); if nargout < 1, clear('s'); end, end
function varargout = unix(varargin), el_check(nargin > 0 && ~ispc, 'unix', 'a command and a Unix system are needed'); [varargout{1:nargout}] = system(varargin{:}); end
% Elementwise functions expand the sizes themselves; another function gets one column (or one row element) of each input.
function c = bsxfun(f, a, b)
  el_check(nargin == 3, 'bsxfun', 'a function and two arrays are needed'); if ischar(f) || isstring(f), f = str2func(char(f)); end
  el_check(isa(f, 'function_handle'), 'bsxfun', 'the first argument must be a function');
  if isobject(a) || isobject(b) || any(strcmp(func2str(f), {'plus', 'minus', 'times', 'rdivide', 'ldivide', 'power', 'eq', 'ne', 'lt', 'le', 'gt', 'ge', 'and', 'or', 'xor', 'max', 'min', 'rem', 'mod', 'atan2', 'hypot'}))
    c = f(a, b); return; end
  n = max(ndims(a), ndims(b)); sa = [size(a), ones(1, n - ndims(a))]; sb = [size(b), ones(1, n - ndims(b))];
  el_check(all(sa == sb | sa == 1 | sb == 1), 'bsxfun', 'the sizes of the arrays do not match');
  s = sa; s(sa == 1) = sb(sa == 1); if any(s == 0), c = zeros(s); return; end
  ka = repmat(reshape(1:prod(sa(2:end)), [1, sa(2:end)]), [1, s(2:end) ./ sa(2:end)]); kb = repmat(reshape(1:prod(sb(2:end)), [1, sb(2:end)]), [1, s(2:end) ./ sb(2:end)]);
  c = cell(1, numel(ka)); for k = 1:numel(ka), c{k} = f(a(:, ka(k)), b(:, kb(k))); end
  c = [c{:}]; c = reshape(c, [size(c, 1), s(2:end)]);
end
function l = lcm(varargin)
  el_check(nargin > 1, 'lcm', 'at least two inputs are needed'); l = varargin{1};
  for k = 2:nargin, g = gcd(l, varargin{k}); g(g == 0) = 1; l = l .* (varargin{k} ./ g); end
end
% Puts a dot before each ^, * and / that has none.
function s = vectorize(s)
  if isa(s, 'inline'), n = argnames(s); s = inline(vectorize(formula(s)), n{:}); return; end
  if isa(s, 'function_handle'), s = func2str(s); end
  el_check(ischar(s) || isstring(s), 'vectorize', 'the input must be text or an anonymous function'); t = char(s); if isempty(t), return; end
  d = ismember(t, '^*/') & ~ismember([' ', t(1:end-1)], '.*'); r = repmat('.', 1, numel(t) + sum(d)); r((1:numel(t)) + cumsum(d)) = t;
  if isstring(s), s = string(r); else, s = r; end
end
% The products of the table in Release.h, all with the version of the release.
function v = ver(name)
  [t, d, r] = el_release(); p = el_products(); v = struct('Name', p(:, 2), 'Version', t, 'Release', ['(' r ')'], 'Date', d).';
  if nargin, el_check(ischar(name) || isstring(name), 'ver', 'the name must be a text'); name = lower(char(name)); if strcmp(name, 'distcomp'), name = 'parallel'; end, v = v(strcmp(p(:, 1), name)); if isempty(v), v = repmat(v, 0, 0); end, end
  if nargout == 0, fprintf('%s, version %s\n', 'Eigenkleid', version()); for q = v, fprintf('%-50s Version %-10s %s\n', q.Name, q.Version, q.Release); end, clear('v'); end
end
function [v, d] = version(varargin)
  el_check(nargin < 2 && (nargin == 0 || any(strcmpi(varargin{1}, {'-release', '-date', '-description', '-java', '-blas', '-lapack'}))), 'version', 'invalid option');
  el_check(nargin == 0 || nargout < 2, 'version', 'an option gives only one output');
  [n, d, r] = el_release(); v = [n '.0 (' r ') Eigenkleid'];
  if nargin && strcmpi(varargin{1}, '-release'), v = r(2:end); elseif nargin && strcmpi(varargin{1}, '-description'), v = ''; elseif nargin && strcmpi(varargin{1}, '-date'), v = d; end
end
function r = matlabRelease(), narginchk(0, 0); [~, d, n] = el_release(); r = struct('Release', string(n), 'Stage', "release", 'Update', 0, 'Date', datetime(d, 'InputFormat', 'dd-MMM-yyyy')); end
% Whether the release here is older than the given one, or than an update of the same one.
function tf = isMATLABReleaseOlderThan(name, stage, update)
  narginchk(1, 3); el_check(ischar(name) || isstring(name) && isscalar(name), 'isMATLABReleaseOlderThan', 'the release must be a text'); q = regexp(char(name), '^R(\d{4})([ab])$', 'tokens', 'once'); el_check(~isempty(q), 'isMATLABReleaseOlderThan', 'the release must be a name such as R2026b'); if nargin > 1, el_check(any(strcmpi(stage, {'release', 'prerelease'})), 'isMATLABReleaseOlderThan', 'the stage must be release or prerelease'); end, if nargin < 2, stage = 'release'; end, if nargin < 3, update = 0; end, el_check(isnumeric(update) && isscalar(update) && update >= 0, 'isMATLABReleaseOlderThan', 'the update must be a nonnegative number');
  [~, ~, r] = el_release(); a = str2double(r(2:5)) * 2 + (r(6) == 'b'); b = str2double(q{1}) * 2 + (lower(q{2}) == 'b'); tf = a < b || a == b && strcmpi(stage, 'release') && update > 0;
end
function tf = verLessThan(product, wanted)
  narginchk(2, 2); el_check((ischar(product) || isstring(product)) && (ischar(wanted) || isstring(wanted)), 'verLessThan', 'a product and a version are needed'); v = ver(product); el_check(~isempty(v), 'verLessThan', ['the product ' char(product) ' was not found']);
  a = el_verparts(v.Version); b = el_verparts(wanted); n = max(numel(a), numel(b)); a(end+1:n) = 0; b(end+1:n) = 0; k = find(a ~= b, 1); tf = ~isempty(k) && a(k) < b(k);
end
function v = el_verparts(s), v = regexp(char(s), '^\s*\d+(\.\d+)*', 'match', 'once'); el_check(~isempty(v), 'verLessThan', 'the version must be a number such as 9.1'); v = str2double(strsplit(v, '.')); end
% The features have the names of the products' licenses, in any case. [ok, message] = license('checkout', feature).
function varargout = license(action, feature, toggle)
  if nargin == 0, varargout = {'Eigenkleid'}; return; end, el_check((ischar(action) || isstring(action)) && any(strcmp(action, {'inuse', 'test', 'checkout'})), 'license', 'unknown action'); el_check(nargin < 3 || any(strcmp(toggle, {'enable', 'disable'})), 'license', 'the toggle must be enable or disable'); p = el_products(); p = p(:, 3);
  if nargin < 2, el_check(strcmp(action, 'inuse'), 'license', 'the name of a feature is needed'); varargout = {struct('feature', lower(p), 'user', '')}; return; end, el_check(ischar(feature) || isstring(feature), 'license', 'the feature must be a text'); has = any(strcmpi(p, feature)); if strcmp(action, 'inuse'), q = lower(p(strcmpi(p, feature))); varargout = {struct('feature', q, 'user', '')}; else, message = ''; if ~has, message = ['There is no product with the license ' char(feature)]; end, varargout = {has, message}; end
end
% The folder of a toolbox; toolboxdir('') is the folder of all toolboxes. Eigenkleid has none, so it need not exist.
function d = toolboxdir(name)
  el_check(ischar(name) || (isstring(name) && isscalar(name)), 'toolboxdir', 'the name must be text');
  d = fullfile(matlabroot, 'toolbox');
  if ~isempty(char(name)), d = fullfile(d, char(name)); if ~exist(d, 'dir'), error('Eigenkleid:toolboxdir:notFound', 'toolboxdir: there is no toolbox "%s"', char(name)); end, end
end
% The folder for the files of the user, which is not set here unless userpath(folder) sets it.
function p = userpath(folder)
  persistent now; if isempty(now), now = ''; end, p = now; if nargin == 0, return; end, el_check(ischar(folder) || (isstring(folder) && isscalar(folder)), 'userpath', 'the folder must be text'); folder = char(folder);
  if any(strcmp(folder, {'reset', 'clear'})), now = ''; else, el_check(isfolder(folder), 'userpath', 'the folder does not exist'); now = folder; addpath(folder); end, p = now; if nargout == 0, clear('p'); end
end
function f = fields(varargin), f = fieldnames(varargin{:}); end  % the older name
% A file is clean when it can be compiled.
function m = checkcode(file, varargin)
  m = struct('message', {}, 'line', {}, 'column', {}, 'fix', {}); [ok, why, line] = el_compiles(fileread(char(file))); if ~ok, m = struct('message', why, 'line', line, 'column', [1 1], 'fix', 0); end
end
function varargout = axtoolbar(varargin)
  a = varargin; if ~isempty(a) && isobject(a{1}), el_check(isgraphics(a{1}, 'axes'), 'axtoolbar', 'axes are needed'); a(1) = []; end, b = {}; if ~isempty(a), b = cellstr(a{1}); end, if nargout > 0, varargout = {struct('Buttons', {b}, 'Visible', 'on')}; end
end
function varargout = xmlread(file, varargin)
  el_check(nargin < 2 || nargin == 3 && strcmpi(varargin{1}, 'XMLEngine'), 'xmlread', 'unknown option'); varargout{1} = el_xmlparse(fileread(char(file)), char(file));
end
function d = el_xmlparse(t, file)
  k = regexp(t, '<!--.*?-->|<!\[CDATA\[.*?\]\]>|<\?.*?\?>|<![^>]*>|<(?:[^<>"'']|"[^"]*"|''[^'']*'')*>|[^<]+', 'match'); used = sum(cellfun(@numel, k)); if used ~= numel(t), error('Eigenkleid:xmlread:malformed', 'xmlread: %s is not well-formed', file); end
  names = {''}; attrs = {[]}; kids = {{}};
  for j = 1:numel(k)
    s = k{j}; node = [];
    if strncmp(s, '<!--', 4), node = matlab.io.xml.dom.Comment(s(5:end-3)); elseif strncmp(s, '<![CDATA[', 9), node = matlab.io.xml.dom.CDATASection(s(10:end-3)); elseif strncmp(s, '<?', 2) || strncmp(s, '<!', 2), continue;
    elseif strncmp(s, '</', 2), if numel(names) < 2 || ~strcmp(strtrim(s(3:end-1)), names{end}), error('Eigenkleid:xmlread:malformed', 'xmlread: the end tag %s does not match', s); end, node = matlab.io.xml.dom.Element(names{end}, attrs{end}, kids{end}); names(end) = []; attrs(end) = []; kids(end) = [];
    elseif s(1) == '<'
      e = s(end-1) == '/'; b = s(2:end-1-e); n = regexp(b, '^[^\s/>]+', 'match', 'once'); a = regexp(b(numel(n)+1:end), '([^\s=]+)\s*=\s*("[^"]*"|''[^'']*'')', 'tokens'); if isempty(n), error('Eigenkleid:xmlread:malformed', 'xmlread: a tag has no name'); end, q = cell(numel(a), 2); for i = 1:numel(a), q{i, 1} = a{i}{1}; q{i, 2} = el_xmltext(a{i}{2}(2:end-1)); end, if e, node = matlab.io.xml.dom.Element(n, q, {}); else, names{end+1} = n; attrs{end+1} = q; kids{end+1} = {}; end
    else, if numel(names) == 1 && isempty(strtrim(s)), continue; end, node = matlab.io.xml.dom.Text(el_xmltext(s)); end
    if ~isempty(node), kids{end}{end+1} = node; end
  end
  if numel(names) > 1, error('Eigenkleid:xmlread:malformed', 'xmlread: the element %s is not closed', names{end}); end, d = matlab.io.xml.dom.Document(kids{1});
end
% The elements with a name below a node, with their parents.
function c = el_xmlfind(p, n), l = p.Children; c = {}; for k = 1:numel(l), e = l(k); e.Up = p; if isa(e, 'matlab.io.xml.dom.Element'), if strcmp(n, '*') || strcmp(e.TagName, n), c{end+1} = e; end, c = [c el_xmlfind(e, n)]; end, end, end
function s = el_xmltext(s)
  if ~any(s == '&'), return; end, [m, r] = regexp(s, '&[^;\s]+;', 'match', 'split'); for k = 1:numel(m), e = m{k}(2:end-1); j = find(strcmp(e, {'lt', 'gt', 'amp', 'quot', 'apos'}), 1); if ~isempty(j), c = '<>&"'''; m{k} = c(j); elseif strncmp(e, '#x', 2), m{k} = char(hex2dec(e(3:end))); elseif e(1) == '#', m{k} = char(str2double(e(2:end))); end, end, q = [r; [m {''}]]; s = [q{:}];
end
)EL";

// ---- classes ----
static constexpr const char toolboxClasses[] = R"EL(
% Data with a time for each sample, which is a row of the data, or the last index of an array whose first dimension does not
% have this length.
classdef timeseries
  properties, Name = 'unnamed'; Data = []; Time = zeros(0, 1); end
  properties (Dependent, SetAccess = private), TimeInfo, Length, end
  methods
    function t = timeseries(data, varargin)
      if nargin == 0, return; end, a = varargin; el_check(isnumeric(data) || islogical(data), 'timeseries', 'the data must be numeric or logical'); n = size(data, 1); if isvector(data), n = numel(data); if isrow(data), data = data(:); end, elseif n == 1, n = size(data, ndims(data)); end
      time = (0:n-1).'; if ~isempty(a) && isnumeric(a{1}), time = double(a{1}(:)); a(1) = []; end, el_check(any(numel(time) == [size(data, 1), size(data, ndims(data))]), 'timeseries', 'one time for each sample is needed');
      el_check(mod(numel(a), 2) == 0, 'timeseries', 'an option needs a value'); for k = 1:2:numel(a), el_check(strcmpi(a{k}, 'Name'), 'timeseries', 'the only option is Name'); t.Name = char(a{k+1}); end
      [t.Time, p] = sort(time); if ~issorted(time), if numel(time) == size(data, 1), s = size(data); data = reshape(data(p, :), s); else, s = size(data); data = reshape(data, [], s(end)); data = reshape(data(:, p), s); end, end, t.Data = data;
    end
    function n = get.Length(t), n = numel(t.Time); end
    function s = get.TimeInfo(t)
      d = diff(t.Time); same = ~isempty(d) && all(abs(d - d(1)) <= 4 * eps(max(abs(t.Time)))); step = NaN; if same, step = d(1); end, first = []; last = []; if ~isempty(t.Time), first = t.Time(1); last = t.Time(end); end
      s = struct('Units', 'seconds', 'Start', first, 'End', last, 'Increment', step, 'Length', numel(t.Time), 'isUniform', same);
    end
  end
end
classdef griddedInterpolant
  properties, GridVectors = {}; Values = []; Method = 'linear'; ExtrapolationMethod = 'linear'; end
  methods
    function F = griddedInterpolant(varargin)
      a = varargin; if isempty(a), return; end, k = find(cellfun(@(q) ischar(q) || isstring(q), a), 1); if ~isempty(k), F.Method = lower(char(a{k})); F.ExtrapolationMethod = F.Method; if numel(a) > k, F.ExtrapolationMethod = lower(char(a{k+1})); end, a = a(1:k-1); end
      el_check(any(strcmp(F.Method, {'linear', 'nearest', 'next', 'previous', 'cubic', 'spline', 'pchip', 'makima'})), 'griddedInterpolant', 'unknown or unsupported method'); V = a{end}; s = size(V); if isvector(V), s = numel(V); end, d = numel(s); if numel(a) > 1 && iscell(a{1}) && numel(a{1}) < ndims(V), d = numel(a{1}); s = size(V); s = s(1:d); end  % the other dimensions are values at one point
       if numel(a) == 1, x = arrayfun(@(m) (1:m)', s, 'UniformOutput', false); else, if iscell(a{1}), x = a{1}; else, x = a(1:end-1); end, el_check(numel(x) == d, 'griddedInterpolant', 'the grid must have the dimension of the values'); x = el_gridvectors(x, s, 'griddedInterpolant'); end, el_check(all(cellfun(@(v) all(diff(v) > 0), x)), 'griddedInterpolant', 'the grid vectors must increase'); F.GridVectors = x; F.Values = V;
    end
    function varargout = subsref(F, s)
      if ~strcmp(s(1).type, '()'), [varargout{1:max(nargout, 1)}] = builtin('subsref', F, s); return; end, d = numel(F.GridVectors); q = s(1).subs;
      if isscalar(q) && iscell(q{1}), g = cell(1, d); if d == 1, g = q{1}; else, [g{:}] = ndgrid(q{1}{:}); end, Q = cellfun(@(v) double(v(:)), g, 'UniformOutput', false); Q = [Q{:}]; shape = size(g{1});
      elseif isscalar(q) && d > 1, Q = double(q{1}); el_check(size(Q, 2) == d, 'griddedInterpolant', 'one column for each dimension is needed'); shape = [size(Q, 1) 1]; else, el_check(numel(q) == d, 'griddedInterpolant', 'one argument for each dimension is needed'); [Q, shape] = el_queries(q, 'griddedInterpolant'); end
      more = size(F.Values); more = more(d+1:end); if d == 1 && isvector(F.Values), more = []; end
      if isempty(more), varargout{1} = reshape(el_gridinterp(F.GridVectors, F.Values, Q, F.Method, F.ExtrapolationMethod), shape); return; end
      near = {'linear', 'nearest', 'next', 'previous', 'none'}; if any(strcmp(F.Method, near)) && any(strcmp(F.ExtrapolationMethod, near)), r = el_gridinterp(F.GridVectors, F.Values, Q, F.Method, F.ExtrapolationMethod); else, z = size(F.Values); V = reshape(F.Values, [prod(z(1:d)), prod(more)]); r = zeros(size(Q, 1), size(V, 2)); for k = 1:size(V, 2), r(:, k) = el_gridinterp(F.GridVectors, reshape(V(:, k), [z(1:d) 1]), Q, F.Method, F.ExtrapolationMethod); end, end, if numel(shape) == 2 && shape(2) == 1, shape = shape(1); end, varargout{1} = reshape(r, [shape more]);
    end
  end
end
)EL";

// ---- datastores of arrays; the behavior is that of RunMat's tests ----
static constexpr const char dataStoreClass[] = R"EL(
classdef arrayDatastore < handle
  properties, ReadSize = 1; end
  properties (SetAccess = private), Data = []; OutputType = 'cell'; IterationDimension = 1; end
  properties (Access = private), Order = []; At = 0; end
  methods
    function d = arrayDatastore(x, varargin)
      if nargin == 0, return; end, el_check(mod(numel(varargin), 2) == 0, 'arrayDatastore', 'options must be pairs of names and values'); d.Data = x;
      for k = 1:2:numel(varargin)
        v = varargin{k+1};
        switch lower(char(varargin{k}))
          case 'readsize', d.ReadSize = v;
          case 'outputtype', v = lower(char(v)); el_check(any(strcmp(v, {'cell', 'same'})), 'arrayDatastore', 'OutputType must be cell or same'); d.OutputType = v;
          case 'iterationdimension', el_check(isnumeric(v) && isscalar(v) && v >= 1 && v == fix(v) && (v == 1 || ~istabular(x)), 'arrayDatastore', 'IterationDimension must be a positive integer, and 1 for a table'); d.IterationDimension = double(v);
          otherwise, error('Eigenkleid:arrayDatastore:badOption', 'Unknown option %s', char(varargin{k}));
        end
      end
      d.Order = 1:size(x, d.IterationDimension);
    end
    function set.ReadSize(d, n), el_check(isnumeric(n) && isscalar(n) && n >= 1 && n == fix(n), 'arrayDatastore', 'ReadSize must be a positive integer'); d.ReadSize = double(n); end
    function tf = hasdata(d), tf = d.At < numel(d.Order); end
    function reset(d), d.At = 0; end
    function n = numobservations(d), n = numel(d.Order); end
    function n = numpartitions(d), n = numel(d.Order); end
    function x = read(d), el_check(hasdata(d), 'arrayDatastore', 'there are no more data; use reset'); n = min(d.ReadSize, numel(d.Order) - d.At); x = pack(d, d.At + (1:n)); d.At = d.At + n; end
    function x = readall(d), x = pack(d, 1:numel(d.Order)); end
    function x = preview(d), x = pack(d, 1:min(d.ReadSize, numel(d.Order))); end
    function s = subset(d, k), s = arrayDatastore(d.Data, 'ReadSize', d.ReadSize, 'OutputType', d.OutputType, 'IterationDimension', d.IterationDimension); s.Order = d.Order(k); end
    function s = shuffle(d), s = subset(d, randperm(numel(d.Order))); end
    function s = partition(d, n, k), s = subset(d, el_dspart(numel(d.Order), n, k)); end
    function c = el_dsobservations(d, k)
      c = cell(numel(k), 1); i = repmat({':'}, 1, max(ndims(d.Data), d.IterationDimension)); for j = 1:numel(c), i{d.IterationDimension} = d.Order(k(j)); c{j} = d.Data(i{:}); end
    end
  end
  methods (Access = private)
    function x = pack(d, k)
      if strcmp(d.OutputType, 'cell'), x = el_dsobservations(d, k); return; end
      i = repmat({':'}, 1, max(ndims(d.Data), d.IterationDimension)); i{d.IterationDimension} = d.Order(k); x = d.Data(i{:});
    end
  end
end
)EL";
static constexpr const char dataStoreFunctions[] = R"EL(
% The elements of part k of n parts of m elements; the first parts are longer by one if necessary.
function r = el_dspart(m, n, k), q = floor(m / n); e = mod(m, n); r = (k - 1) * q + min(k - 1, e) + (1:q + (k <= e)); end
)EL";

// ---- the hash functions that programs take from Java ----
static constexpr const char toolboxDigest[] = R"EL(
% There is no Java here; this class has the name and the methods that programs for a hash call.
classdef MessageDigest < handle
  properties (Access = private), Name = ''; Data = zeros(0, 1, 'uint8'); end
  methods (Static)
    function m = getInstance(name)
      n = upper(strrep(char(name), '-', '')); k = find(strcmp(n, {'MD5', 'SHA', 'SHA1', 'SHA256'})); el_check(isscalar(k), 'MessageDigest', 'the algorithm must be MD5, SHA-1 or SHA-256'); names = {'MD5', 'SHA-1', 'SHA-1', 'SHA-256'}; m = java.security.MessageDigest(); m.Name = names{k};
    end
  end
  methods
    function update(m, b), el_check(isa(b, 'uint8') || isa(b, 'int8'), 'MessageDigest', 'the data must be bytes'); m.Data = [m.Data; typecast(b(:), 'uint8')]; end
    % The hash as int8 numbers, as the bytes of Java are. The next message starts empty.
    function h = digest(m, b), if nargin > 1, update(m, b); end, h = typecast(el_digest(m.Data, m.Name), 'int8'); reset(m); end
    function reset(m), m.Data = zeros(0, 1, 'uint8'); end
    function s = getAlgorithm(m), s = m.Name; end
  end
end
)EL";

// ---- XML documents, in the package matlab.io.xml.dom ----
static constexpr const char toolboxXml[] = R"EL(
% Nodes are values, and know their parent when they come out of it or out of a list of elements.
classdef Node
  properties (Hidden), Up = []; end
  methods, function p = getParentNode(n), p = n.Up; end, end
end
classdef NodeList
  properties (Hidden), Items = {}; Up = []; end
  properties (Dependent), Length, end
  methods
    function l = NodeList(c), if nargin, l.Items = c; end, end
    function n = get.Length(l), n = numel(l.Items); end
    function n = numel(l, varargin), n = numel(l.Items); end
    function n = length(l), n = numel(l.Items); end
    function n = getLength(l), n = numel(l.Items); end
    function tf = isempty(l), tf = isempty(l.Items); end
    function varargout = size(l, varargin), [varargout{1:max(nargout, 1)}] = size(l.Items, varargin{:}); end
    % [] for a number outside of the list, as null in the DOM.
    function n = item(l, k), n = []; if k >= 0 && k < numel(l.Items), n = l.Items{k+1}; if isobject(l.Up), n.Up = l.Up; end, end, end
    function varargout = subsref(l, s), if strcmp(s(1).type, '()') && isscalar(s(1).subs) && isscalar(s(1).subs{1}), r = l.Items{s(1).subs{1}}; if isobject(l.Up), r.Up = l.Up; end, if numel(s) > 1, [varargout{1:max(nargout, 1)}] = subsref(r, s(2:end)); else, varargout{1} = r; end, else, [varargout{1:max(nargout, 1)}] = builtin('subsref', l, s); end, end
  end
end
classdef Attr
  properties, Name = ''; Value = ''; end
  methods, function a = Attr(n, v), if nargin, a.Name = n; a.Value = v; end, end, function n = getName(a), n = a.Name; end, function v = getValue(a), v = a.Value; end, function s = toString(a), s = [a.Name '="' a.Value '"']; end, end
end
classdef Text < matlab.io.xml.dom.Node
  properties, TextContent = ''; end
  methods, function n = getLength(t), n = 0; end, function tf = hasChildNodes(t), tf = false; end, function tf = hasAttributes(t), tf = false; end, function t = Text(s), if nargin, t.TextContent = s; end, end, function s = getTextContent(t), s = t.TextContent; end, function s = getData(t), s = t.TextContent; end, function s = getNodeName(t), s = '#text'; end, end
end
classdef CDATASection < matlab.io.xml.dom.Node
  properties, TextContent = ''; end
  methods, function n = getLength(t), n = 0; end, function tf = hasChildNodes(t), tf = false; end, function tf = hasAttributes(t), tf = false; end, function t = CDATASection(s), if nargin, t.TextContent = s; end, end, function s = getTextContent(t), s = t.TextContent; end, function s = getData(t), s = t.TextContent; end, function s = getNodeName(t), s = '#cdata-section'; end, end
end
classdef Comment < matlab.io.xml.dom.Node
  properties, TextContent = ''; end
  methods, function n = getLength(t), n = 0; end, function tf = hasChildNodes(t), tf = false; end, function tf = hasAttributes(t), tf = false; end, function t = Comment(s), if nargin, t.TextContent = s; end, end, function s = getTextContent(t), s = t.TextContent; end, function s = getData(t), s = t.TextContent; end, function s = getNodeName(t), s = '#comment'; end, end
end
classdef Element < matlab.io.xml.dom.Node
  properties, TagName = ''; Children; end
  properties (Hidden), Pairs = cell(0, 2); end
  properties (Dependent), HasAttributes, TextContent, end
  methods
    function e = Element(n, a, c), e.Children = matlab.io.xml.dom.NodeList(); if nargin, e.TagName = n; if ~isempty(a), e.Pairs = a; end, e.Children = matlab.io.xml.dom.NodeList(c); end, end
    function tf = get.HasAttributes(e), tf = ~isempty(e.Pairs); end
    function s = get.TextContent(e), s = getTextContent(e); end
    function s = getTextContent(e), s = ''; for k = 1:numel(e.Children), c = e.Children(k); if ~isa(c, 'matlab.io.xml.dom.Comment'), s = [s getTextContent(c)]; end, end, end
    function tf = hasAttributes(e), tf = ~isempty(e.Pairs); end
    function n = getNodeName(e), n = e.TagName; end
    function n = getTagName(e), n = e.TagName; end
    function l = getChildNodes(e), l = e.Children; l.Up = e; end
    function n = getLength(e), n = numel(e.Children); end  % a node is also the list of its children
    function c = item(e, k), c = item(getChildNodes(e), k); end
    function tf = hasChildNodes(e), tf = numel(e.Children) > 0; end
    function l = getAttributes(e), p = e.Pairs; l = matlab.io.xml.dom.NodeList(arrayfun(@(k) matlab.io.xml.dom.Attr(p{k, 1}, p{k, 2}), 1:size(p, 1), 'UniformOutput', false)); end
    function v = getAttribute(e, n), k = find(strcmp(e.Pairs(:, 1), char(n)), 1); v = ''; if ~isempty(k), v = e.Pairs{k, 2}; end, end
    function tf = hasAttribute(e, n), tf = any(strcmp(e.Pairs(:, 1), char(n))); end
    function l = getElementsByTagName(e, n), l = matlab.io.xml.dom.NodeList(el_xmlfind(e, char(n))); end
  end
end
classdef Document < matlab.io.xml.dom.Node
  properties, Children; end
  methods
    function d = Document(c), d.Children = matlab.io.xml.dom.NodeList(); if nargin, d.Children = matlab.io.xml.dom.NodeList(c); end, end
    function e = getDocumentElement(d), for k = 1:numel(d.Children), e = d.Children(k); if isa(e, 'matlab.io.xml.dom.Element'), e.Up = d; return; end, end, e = []; end
    function l = getChildNodes(d), l = d.Children; l.Up = d; end
    function n = getLength(d), n = numel(d.Children); end
    function c = item(d, k), c = item(getChildNodes(d), k); end
    function tf = hasChildNodes(d), tf = numel(d.Children) > 0; end
    function n = getNodeName(d), n = '#document'; end
    function l = getElementsByTagName(d, n), l = matlab.io.xml.dom.NodeList(el_xmlfind(d, char(n))); end
  end
end
classdef Parser
  methods
    function d = parseFile(p, file), d = el_xmlparse(fileread(char(file)), char(file)); end
    function d = parseString(p, text), d = el_xmlparse(char(text), 'the text'); end
  end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryToolbox_H
