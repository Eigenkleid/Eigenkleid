// EigenKleid: roots, minima and their options, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryOptimization_H
#define EigenKleid_LibraryOptimization_H

namespace EigenKleid {
namespace internal {

static constexpr const char scriptOptimization[] = R"EL(
function n = el_optnames()
  n = {'ActiveConstrTol', 'Algorithm', 'AutoScaling', 'ComplexEqn', 'DerivativeCheck', 'Diagnostics', 'DiffMaxChange', 'DiffMinChange', 'Display', 'FinDiffRelStep', 'FinDiffType', 'FunValCheck', 'GradConstr', 'GradObj', 'HessFcn', 'Hessian', 'HessMult', 'HessPattern', 'HessUpdate', 'InitBarrierParam', 'InitTrustRegionRadius', 'InitialHessMatrix', 'InitialHessType', 'Jacobian', 'JacobMult', 'JacobPattern', 'LargeScale', 'LevenbergMarquardt', 'LineSearchType', 'MaxFunEvals', 'MaxIter', 'MaxPCGIter', 'MaxProjCGIter', 'MaxSQPIter', 'MaxTime', 'MeritFunction', 'MinAbsMax', 'NonlEqnAlgorithm', 'ObjectiveLimit', 'OutputFcn', 'PlotFcns', 'PrecondBandWidth', 'RelLineSrchBnd', 'RelLineSrchBndDuration', 'ScaleProblem', 'Simplex', 'SubproblemAlgorithm', 'TolCon', 'TolConSQP', 'TolFun', 'TolPCG', 'TolProjCG', 'TolProjCGAbs', 'TolX', 'TypicalX', 'Updating', 'UseParallel'};
end
% The full name of an option; the start of a name is enough when only one name has it.
function n = el_optname(n, name)
  el_check((ischar(n) || isstring(n)) && isvarname(char(n)), name, 'an option name is needed'); n = char(n); c = el_optnames(); k = find(strcmpi(c, n)); if isempty(k), k = find(strncmpi(c, n, numel(n))); end
  if isscalar(k), n = c{k}; elseif isempty(k), warning(['EigenKleid:' name ':unknownOption'], '%s: unknown option ''%s''', name, n); else, error(['EigenKleid:' name ':ambiguousOption'], '%s: the option ''%s'' is ambiguous', name, n); end
end
% Later options replace earlier ones; an empty value in a structure does not replace a value.
function o = el_optmerge(o, s), f = fieldnames(s); for j = 1:numel(f), if ~isfield(o, f{j}) || ~isempty(s.(f{j})), o.(f{j}) = s.(f{j}); end, end, end
function o = optimset(varargin)
  o = struct(); k = 1;
  if nargin == 0, n = el_optnames(); for j = 1:numel(n), o.(n{j}) = []; end, return; end
  if nargin == 1 && ~isstruct(varargin{1}), o = el_optdefaults(varargin{1}); return; end
  while k <= nargin
    if isstruct(varargin{k}), o = el_optmerge(o, varargin{k}); k = k + 1;
    elseif k == 1 && mod(nargin, 2) == 1, o = el_optdefaults(varargin{1}); k = 2;
    else, el_check(k < nargin, 'optimset', 'options must be given as name and value pairs'); o.(el_optname(varargin{k}, 'optimset')) = varargin{k+1}; k = k + 2; end
  end
end
function o = el_optdefaults(f)
  if isa(f, 'function_handle'), f = func2str(f); end, el_check(ischar(f) || isstring(f), 'optimset', 'the name of a function or an option is needed');
  f = char(f); o = struct('Display', 'notify', 'FunValCheck', 'off', 'OutputFcn', [], 'PlotFcns', []);
  switch lower(char(f))
    case 'fzero', o.TolX = eps;
    case 'fminbnd', o.MaxFunEvals = 500; o.MaxIter = 500; o.TolX = 1e-4;
    case 'fminsearch', o.MaxFunEvals = '200*numberofvariables'; o.MaxIter = '200*numberofvariables'; o.TolFun = 1e-4; o.TolX = 1e-4;
    case 'lsqnonneg', o = struct('Display', 'notify', 'TolX', '10*eps*norm(c,1)*length(c)');
    case {'linprog', 'quadprog'}, o.Display = 'final'; o.MaxIter = []; o.TolFun = []; if lower(f(1)) == 'l', o.Algorithm = 'dual-simplex'; else, o.Algorithm = 'interior-point-convex'; end
    case {'fsolve', 'fminunc', 'lsqnonlin', 'lsqcurvefit', 'fmincon'}, o.Display = 'final'; o.MaxFunEvals = '100*numberofvariables'; o.MaxIter = 400; o.TolFun = 1e-6; o.TolX = 1e-6; if strcmpi(f, 'fmincon'), o.Algorithm = 'interior-point'; end
    otherwise, error('EigenKleid:optimset:noDefaults', 'optimset: no default options for the function ''%s''', char(f));
  end
end
function v = optimget(o, name, d)
  el_check(nargin > 1 && isstruct(o) && (ischar(name) || isstring(name)), 'optimget', 'a structure and an option name are needed'); if nargin < 3, d = []; end
  if isfield(o, name), v = o.(char(name)); if isempty(v), v = d; end, else, v = el_opt(o, el_optname(name, 'optimget'), d); end
end
% An option with a number; a text such as '200*numberofvariables' stands for the default.
function v = el_optnumber(o, name, v), w = el_opt(o, name, v); if isnumeric(w), v = double(w); end, end
% The parts of a problem structure.
function [f, x, o] = el_problem(p, name)
  el_check(isstruct(p) && isfield(p, 'objective') && isfield(p, 'x0'), name, 'a function and a start point are needed'); f = p.objective; x = p.x0; o = struct(); if isfield(p, 'options') && ~isempty(p.options), o = p.options; end
end
% Calls the output functions; true when one of them asks to stop.
function stop = el_optout(o, x, values, state)
  stop = false; f = el_opt(o, 'OutputFcn', {}); if ~iscell(f), f = {f}; end
  for k = 1:numel(f), g = f{k}; if ischar(g), g = str2func(g); end, if strcmp(state, 'done'), g(x, values, state); else, stop = any(g(x, values, state)) || stop; end, end
end
function y = el_checkedvalue(f, x, name)
  y = f(x); el_check(isreal(y), name, 'the function value is not real'); el_check(~any(isnan(y(:))), name, 'the function value is NaN'); el_check(all(isfinite(y(:))), name, 'the function value is infinite');
end
% Ref: Brent, Algorithms for Minimization without Derivatives (1973), Ch. 4.
function [b, fb, flag, out] = fzero(f, x, o)
  if nargin == 1, [f, x, o] = el_problem(f, 'fzero'); end, if nargin < 3 && ~exist('o', 'var') || isempty(o), o = struct(); end, if ischar(f) || isstring(f), f = str2func(char(f)); end
  el_check(isa(f, 'function_handle') && isnumeric(x) && isreal(x) && any(numel(x) == [1 2]) && all(isfinite(x(:))), 'fzero', 'a function and one or two finite real numbers are needed');
  tol = el_optnumber(o, 'TolX', eps); most = el_optnumber(o, 'MaxIter', Inf); lim = el_optnumber(o, 'MaxFunEvals', Inf); if strcmpi(el_opt(o, 'FunValCheck', 'off'), 'on'), h = f; f = @(z) el_checkedvalue(h, z, 'fzero'); end
  flag = 1; it = 0; tries = 0; ne = 1; x = double(x); say = ~isempty(el_opt(o, 'OutputFcn', [])); a = x(1); fa = f(a); b = a; fb = fa;
  if say, v = struct('funccount', ne, 'fval', fa, 'iteration', 0, 'intervaliteration', 0, 'procedure', 'initial'); if el_optout(o, a, v, 'init'), b = NaN; fb = NaN; flag = -1; out = el_zeroout(0, 0, ne, 'stopped by the output function'); return; end, end
  if isscalar(x)
    d = max(abs(x) / 50, 1 / 50);
    while fa ~= 0 && sign(fa) == sign(fb) && isfinite(d) && isfinite(fa) && isfinite(fb)
      tries = tries + 1; a = x - d; fa = f(a); ne = ne + 1; if sign(fa) ~= sign(fb), break; end
      b = x + d; fb = f(b); ne = ne + 1; d = d * sqrt(2);
    end
    if fa ~= 0 && fb ~= 0 && (~isfinite(d) || ~isreal(fa) || ~isreal(fb) || ~isfinite(fa) || ~isfinite(fb)) && tries > 0, b = NaN; fb = NaN; flag = -6; out = el_zeroout(tries, 0, ne, 'no change of sign was found'); return; end
  else, b = x(2); fb = f(b); ne = 2; end
  el_check(isreal(fa) && isreal(fb) && isfinite(fa) && isfinite(fb), 'fzero', 'the function values must be finite and real');
  if fa == 0, b = a; fb = fa; out = el_zeroout(tries, 0, ne, 'the start point is a zero'); return; end
  if fb ~= 0 && sign(fa) == sign(fb), error('EigenKleid:fzero:ValuesAtEndPtsSameSign', 'fzero: the function values at the interval end points must differ in sign'); end
  c = a; fc = fa; d = b - a; e = d; big = max(abs(fa), abs(fb)); how = 'bisection';
  while fb ~= 0
    if sign(fb) == sign(fc), c = a; fc = fa; d = b - a; e = d; end
    if abs(fc) < abs(fb), a = b; b = c; c = a; fa = fb; fb = fc; fc = fa; end
    m = (c - b) / 2; t = max(2 * tol * max(abs(b), 1), eps * abs(b)); if abs(m) <= t, break; end
    if it >= most || ne >= lim, flag = 0; break; end
    if abs(e) < t || abs(fa) <= abs(fb), d = m; e = m; how = 'bisection';
    else
      s = fb / fa;
      if a == c, p = 2 * m * s; q = 1 - s; else, q = fa / fc; r = fb / fc; p = s * (2 * m * q * (q - r) - (b - a) * (r - 1)); q = (q - 1) * (r - 1) * (s - 1); end
      if p > 0, q = -q; else, p = -p; end
      if 2 * p < min(3 * m * q - abs(t * q), abs(e * q)), e = d; d = p / q; how = 'interpolation'; else, d = m; e = m; how = 'bisection'; end
    end
    a = b; fa = fb; if abs(d) > t, b = b + d; else, b = b + sign(m) * t; end
    fb = f(b); it = it + 1; ne = ne + 1;
    if say, v = struct('funccount', ne, 'fval', fb, 'iteration', it, 'intervaliteration', tries, 'procedure', how); if el_optout(o, b, v, 'iter'), flag = -1; break; end, end
  end
  if flag == 1 && abs(fb) > big, flag = -5; end
  text = {'the function has a singular point', '', '', '', 'stopped by the output function', 'the largest number of steps was reached', 'a zero was found'}; out = el_zeroout(tries, it, ne, text{flag + 6});
  if say, el_optout(o, b, struct('funccount', ne, 'fval', fb, 'iteration', it, 'intervaliteration', tries, 'procedure', how), 'done'); end
end
function out = el_zeroout(tries, it, ne, message), out = struct('intervaliterations', tries, 'iterations', it, 'funcCount', ne, 'algorithm', 'bisection, interpolation', 'message', message); end
% Ref: Lagarias, Reeds, Wright & Wright, SIAM J. Optim. 9 (1998) 112.
% https://doi.org/10.1137/s1052623496303470
function [x, fval, flag, out] = fminsearch(f, x0, o)
  if nargin == 1, [f, x0, o] = el_problem(f, 'fminsearch'); elseif nargin < 3 || isempty(o), o = struct(); end, if ischar(f) || isstring(f), f = str2func(char(f)); end
  n = numel(x0); tx = el_optnumber(o, 'TolX', 1e-4); tf = el_optnumber(o, 'TolFun', 1e-4); mi = el_optnumber(o, 'MaxIter', 200 * n); me = el_optnumber(o, 'MaxFunEvals', 200 * n); say = ~isempty(el_opt(o, 'OutputFcn', []));
  if strcmpi(el_opt(o, 'FunValCheck', 'off'), 'on'), h = f; f = @(z) el_checkedvalue(h, z, 'fminsearch'); end
  v = repmat(x0(:), 1, n + 1); for j = 1:n, if v(j, j+1) ~= 0, v(j, j+1) = 1.05 * v(j, j+1); else, v(j, j+1) = 0.00025; end, end
  g = @(y) f(reshape(y, size(x0))); fv = zeros(1, n + 1); for j = 1:n+1, fv(j) = g(v(:, j)); end
  ne = n + 1; flag = 0; it = 0; how = 'initial simplex'; if say && el_optout(o, x0, struct('funccount', ne, 'fval', fv(1), 'iteration', 0, 'procedure', how), 'init'), flag = -1; end
  while flag == 0
    [fv, p] = sort(fv); v = v(:, p);
    if say && it > 0 && el_optout(o, reshape(v(:, 1), size(x0)), struct('funccount', ne, 'fval', fv(1), 'iteration', it, 'procedure', how), 'iter'), flag = -1; break; end
    if max(abs(fv(1) - fv(2:end))) <= tf && max(max(abs(v(:, 2:end) - v(:, 1)))) <= tx, flag = 1; break; end
    if ne >= me || it >= mi, break; end, it = it + 1;
    c = mean(v(:, 1:n), 2); xr = 2 * c - v(:, end); fr = g(xr); ne = ne + 1; how = 'reflect';
    if fr < fv(1)
      xe = 3 * c - 2 * v(:, end); fe = g(xe); ne = ne + 1; if fe < fr, v(:, end) = xe; fv(end) = fe; how = 'expand'; else, v(:, end) = xr; fv(end) = fr; end
    elseif fr < fv(n), v(:, end) = xr; fv(end) = fr;
    else
      if fr < fv(end), xc = 1.5 * c - 0.5 * v(:, end); lim = fr; ok = 1; how = 'contract outside'; else, xc = 0.5 * c + 0.5 * v(:, end); lim = fv(end); ok = 0; how = 'contract inside'; end
      fc = g(xc); ne = ne + 1;
      if fc < lim || ok && fc <= lim, v(:, end) = xc; fv(end) = fc;
      else, how = 'shrink'; for j = 2:n+1, v(:, j) = v(:, 1) + 0.5 * (v(:, j) - v(:, 1)); fv(j) = g(v(:, j)); end, ne = ne + n; end
    end
  end
  x = reshape(v(:, 1), size(x0)); fval = fv(1); text = {'stopped by the output function', 'the largest number of steps was reached', 'the simplex and its function values are within the tolerances'};
  out = struct('iterations', it, 'funcCount', ne, 'algorithm', 'Nelder-Mead simplex direct search', 'message', text{flag + 2}); if say, el_optout(o, x, struct('funccount', ne, 'fval', fval, 'iteration', it, 'procedure', how), 'done'); end
end
% Ref: Brent, Algorithms for Minimization without Derivatives (1973), Ch. 5.
function [x, fx, flag, out] = fminbnd(f, a, b, o)
  if nargin == 1, p = f; el_check(isstruct(p) && all(isfield(p, {'objective', 'x1', 'x2'})), 'fminbnd', 'a function and two bounds are needed'); f = p.objective; a = p.x1; b = p.x2; o = struct(); if isfield(p, 'options'), o = p.options; end
  elseif nargin < 4 || isempty(o), o = struct(); end
  if ischar(f) || isstring(f), f = str2func(char(f)); end, el_check(isfloat(a) && isfloat(b) && isscalar(a) && isscalar(b) && isreal(a) && isreal(b) && isfinite(a) && isfinite(b) && a <= b, 'fminbnd', 'the bounds must be increasing finite scalars');
  tx = el_optnumber(o, 'TolX', 1e-4); mi = el_optnumber(o, 'MaxIter', 500); me = el_optnumber(o, 'MaxFunEvals', 500); say = ~isempty(el_opt(o, 'OutputFcn', [])); if strcmpi(el_opt(o, 'FunValCheck', 'off'), 'on'), h = f; f = @(z) el_checkedvalue(h, z, 'fminbnd'); end
  c = (3 - sqrt(5)) / 2; x = a + c * (b - a); w = x; v = x; fx = f(x); fw = fx; fv = fx; d = 0; e = 0; flag = 0; it = 0; ne = 1; how = 'initial';
  if say && el_optout(o, x, struct('funccount', ne, 'fval', fx, 'iteration', 0, 'procedure', how), 'init'), flag = -1; end
  while flag == 0
    m = (a + b) / 2; t = sqrt(eps) * abs(x) + max(tx / 3, realmin); if abs(x - m) <= 2 * t - (b - a) / 2, flag = 1; break; end, if it >= mi || ne >= me, break; end, gold = true;
    if abs(e) > t
      r = (x - w) * (fx - fv); q = (x - v) * (fx - fw); p = (x - v) * q - (x - w) * r; q = 2 * (q - r); if q > 0, p = -p; end, q = abs(q); r = e; e = d;
      if abs(p) < abs(q * r / 2) && p > q * (a - x) && p < q * (b - x), d = p / q; u = x + d; gold = false; how = 'parabolic'; if u - a < 2 * t || b - u < 2 * t, d = t * (sign(m - x) + (m == x)); end, end
    end
    if gold, how = 'golden'; if x >= m, e = a - x; else, e = b - x; end, d = c * e; end
    if abs(d) >= t, u = x + d; else, u = x + t * (sign(d) + (d == 0)); end, fu = f(u); it = it + 1; ne = ne + 1;
    if fu <= fx, if u >= x, a = x; else, b = x; end, v = w; fv = fw; w = x; fw = fx; x = u; fx = fu;
    else, if u < x, a = u; else, b = u; end, if fu <= fw || w == x, v = w; fv = fw; w = u; fw = fu; elseif fu <= fv || v == x || v == w, v = u; fv = fu; end, end
    if say && el_optout(o, x, struct('funccount', ne, 'fval', fx, 'iteration', it, 'procedure', how), 'iter'), flag = -1; end
  end
  text = {'stopped by the output function', 'the largest number of steps was reached', 'the interval is within the tolerance'}; out = struct('iterations', it, 'funcCount', ne, 'algorithm', 'golden section search, parabolic interpolation', 'message', text{flag + 2});
  if say, el_optout(o, x, struct('funccount', ne, 'fval', fx, 'iteration', it, 'procedure', how), 'done'); end
end
% Ref: More, Lect. Notes Math. 630 (1978) 105.
% https://doi.org/10.1007/bfb0067700
function [x, fval, flag, out, J] = fsolve(fun, x0, o)
  if nargin == 1, [fun, x0, o] = el_problem(fun, 'fsolve'); elseif nargin < 3 || isempty(o), o = struct(); end, if ischar(fun) || isstring(fun), fun = str2func(char(fun)); end
  el_check(isa(fun, 'function_handle') && isnumeric(x0) && ~isempty(x0), 'fsolve', 'a function and a start point are needed'); shape = size(x0); x = double(x0(:)); n = numel(x);
  tx = el_optany(o, {'StepTolerance', 'TolX'}, 1e-6); tf = el_optany(o, {'FunctionTolerance', 'TolFun'}, 1e-6); mi = el_optany(o, {'MaxIterations', 'MaxIter'}, 400); if ~isnumeric(mi), mi = 400; end, me = el_optany(o, {'MaxFunctionEvaluations', 'MaxFunEvals'}, 100 * n); if ~isnumeric(me), me = 100 * n; end
  user = el_opton(el_optany(o, {'SpecifyObjectiveGradient', 'Jacobian'}, false)); central = strcmpi(el_optany(o, {'FiniteDifferenceType', 'FinDiffType'}, 'forward'), 'central'); say = ~isempty(el_opt(o, 'OutputFcn', []));
  part = ~el_opton(el_opt(o, 'ComplexEqn', false)) && isreal(x); check = strcmpi(el_opt(o, 'FunValCheck', 'off'), 'on');   % real unknowns: a complex equation gives two real ones
  y0 = fun(reshape(x, shape)); ne = 1; r = el_solveparts(y0, part); if check, el_check(all(isfinite(r)), 'fsolve', 'the function value is not finite'); end
  J = el_solvejacobian(fun, x, r, shape, part, user, central); if ~user, ne = ne + n * (1 + central); end, f = real(r' * r); mu = 1e-3; it = 0; flag = 9; g = J' * r;
  if say && el_optout(o, reshape(x, shape), struct('funccount', ne, 'fval', y0, 'iteration', 0, 'procedure', ''), 'init'), flag = -1; end
  while flag == 9
    if f == 0 || norm(g, inf) <= tf * sqrt(f), flag = 1; break; end
    if it >= mi || ne >= me, flag = 0; break; end
    it = it + 1; K = J' * J; D = max(real(diag(K)), eps * max(max(real(diag(K))), realmin)); ok = false;
    for j = 1:40
      d = -[J; diag(sqrt(mu * D))] \ [r; zeros(n, 1)]; z = x + d; v = fun(reshape(z, shape)); ne = ne + 1; q = el_solveparts(v, part); fq = real(q' * q);
      if all(isfinite(q)) && fq < f, ok = true; mu = max(mu / 10, 1e-18); break; end, if norm(d) <= eps * norm(x), break; end, mu = max(mu * 10, 1e-12);
    end
    if ~ok, flag = 2; break; end
    step = norm(d) / max(norm(x), 1); x = z; old = f; f = fq; r = q; J = el_solvejacobian(fun, x, r, shape, part, user, central); if ~user, ne = ne + n * (1 + central); end, g = J' * r;
    if say && el_optout(o, reshape(x, shape), struct('funccount', ne, 'fval', v, 'iteration', it, 'procedure', ''), 'iter'), flag = -1; break; end
    if step <= tx * 1e-3, flag = 2; elseif old - f <= 1e-6 * tf * old, flag = 3; end
  end
  if flag == 2 && f < sqrt(tf) && (f == 0 || norm(g, inf) <= tf), flag = 1; end, if flag > 0 && f >= sqrt(tf), flag = -2; end
  x = reshape(x, shape); fval = fun(x); text = {'the steps ended at a point that is not a solution', 'stopped by the output function', 'the largest number of steps was reached', 'the equations are solved', 'the step is within the tolerance', 'the change of the residual is within the tolerance'};
  out = struct('iterations', it, 'funcCount', ne, 'algorithm', 'levenberg-marquardt', 'firstorderopt', norm(g, inf), 'message', text{flag + 3}); if say, el_optout(o, x, struct('funccount', ne, 'fval', fval, 'iteration', it, 'procedure', ''), 'done'); end
end
function r = el_solveparts(y, part), r = full(double(y(:))); if part && ~isreal(r), r = [real(r); imag(r)]; end, end
function J = el_solvejacobian(fun, x, r, shape, part, user, central)
  if user, [~, J] = fun(reshape(x, shape)); J = full(double(J)); if part && ~isreal(J), J = [real(J); imag(J)]; end, return; end
  n = numel(x); J = zeros(numel(r), n, 'like', r); if ~isreal(x), J = complex(J); end, h = eps^(1 / (2 + central)) * max(abs(x), 1);
  for k = 1:n
    y = x; y(k) = x(k) + h(k); v = el_solveparts(fun(reshape(y, shape)), part); s = y(k) - x(k); u = r; if central, y(k) = x(k) - h(k); u = el_solveparts(fun(reshape(y, shape)), part); s = 2 * s; end
    if numel(v) ~= numel(r), v(end+1:numel(r)) = 0; r(end+1:numel(v)) = 0; u(end+1:numel(v)) = 0; J(end+1:numel(v), :) = 0; end, J(:, k) = (v - u) / s;
  end
  J = J(1:numel(r), :);
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryOptimization_H
