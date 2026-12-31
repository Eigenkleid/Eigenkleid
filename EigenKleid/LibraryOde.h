// EigenKleid: solvers for ordinary differential equations, written in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryOde_H
#define EigenKleid_LibraryOde_H

namespace EigenKleid {
namespace internal {

static constexpr const char scriptOde[] = R"EL(
% ---- options ----
function c = el_odenames()
  c = {'AbsTol', 'BDF', 'Events', 'InitialSlope', 'InitialStep', 'JConstant', 'JPattern', 'Jacobian', 'MStateDependence', 'Mass', 'MassSingular', ...
       'MaxOrder', 'MaxStep', 'MvPattern', 'NonNegative', 'NormControl', 'OutputFcn', 'OutputSel', 'Refine', 'RelTol', 'Stats', 'Vectorized'};
end
% The known name that p abbreviates; p itself when there is none.
function p = el_odename(p, known, name)
  p = char(p); k = find(strcmpi(known, p)); if isempty(k), k = find(strncmpi(known, p, numel(p))); end
  if numel(k) > 1, error(['EigenKleid:' name ':ambiguousOption'], '%s: the option ''%s'' is ambiguous: %s', name, p, strjoin(known(k), ', ')); end
  if ~isempty(k), p = known{k}; end
end
function o = odeset(varargin), o = el_optset('odeset', el_odenames(), varargin{:}); end
function v = odeget(o, name, d)
  el_check(nargin > 1, 'odeget', 'an options structure and an option name are needed'); if nargin < 3, d = []; end, v = el_optget('odeget', el_odenames(), o, name, d);
end
function o = el_optset(caller, known, varargin)
  o = cell2struct(cell(numel(known), 1), known(:), 1); k = 1; m = numel(varargin);
  while k <= m && isstruct(varargin{k}) || k <= m && isempty(varargin{k}) && k < 3
    if isstruct(varargin{k})  % fields with other names stay as they are
      f = fieldnames(varargin{k}); for j = 1:numel(f), v = varargin{k}.(f{j}); n = [known(strcmpi(f{j}, known)), f(j)]; if ~isempty(v) || ~isfield(o, n{1}), o.(n{1}) = v; end, end
    end
    k = k + 1;
  end
  a = varargin(k:end); el_check(mod(numel(a), 2) == 0, caller, 'options must be given as name and value pairs');
  for k = 1:2:numel(a)
    el_check(ischar(a{k}) && ~isempty(a{k}) || isstring(a{k}) && isscalar(a{k}), caller, 'the name of an option must be text'); p = el_odename(a{k}, known, caller);
    if ~any(strcmp(known, p)), el_check(isvarname(p), caller, 'invalid option name'); warning(['EigenKleid:' caller ':unknownOption'], '%s: unknown option ''%s''', caller, p); end
    o.(p) = a{k+1};
  end
end
function v = el_optget(caller, all, o, name, d)
  el_check((isstruct(o) || isempty(o)) && (ischar(name) || isstring(name)), caller, 'an options structure and an option name are needed');
  v = d; if isempty(o), return; end
  known = fieldnames(o); p = el_odename(name, [known; setdiff(all(:), known)], caller);
  if isfield(o, p), if ~isempty(o.(p)), v = o.(p); end
  elseif ~any(strcmp(all, p)), error(['EigenKleid:' caller ':unknownOption'], '%s: unknown option ''%s''', caller, p); end
end
function tf = el_odeon(o, name), v = el_opt(o, name, 'off'); tf = strcmpi(v, 'on') || strcmpi(v, 'yes') || (islogical(v) || isnumeric(v)) && isscalar(v) && v; end
% ---- solvers ----
% Ref: Dormand & Prince, J. Comput. Appl. Math. 6 (1980) 19. https://doi.org/10.1016/0771-050X(80)90013-3
% Interpolant. Ref: Shampine, Math. Comput. 46 (1986) 135. https://doi.org/10.1090/S0025-5718-1986-0815836-3
function varargout = ode45(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode45', nargout, f, span, y0, varargin{:}); end
% Own pairs of the orders 8 and 7, and 9 and 8, see el_ode78 and el_ode89.
function varargout = ode78(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode78', nargout, f, span, y0, varargin{:}); end
function varargout = ode89(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode89', nargout, f, span, y0, varargin{:}); end
% Ref: Shampine & Gordon, Computer Solution of Ordinary Differential Equations (1975).
function varargout = ode113(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode113', nargout, f, span, y0, varargin{:}); end
% Ref: Bogacki & Shampine, Appl. Math. Lett. 2 (1989) 321. https://doi.org/10.1016/0893-9659(89)90079-7
function varargout = ode23(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode23', nargout, f, span, y0, varargin{:}); end
% Ref: Shampine & Reichelt, SIAM J. Sci. Comput. 18 (1997) 1. https://doi.org/10.1137/S1064827594276424
function varargout = ode23s(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode23s', nargout, f, span, y0, varargin{:}); end
function varargout = ode15s(f, span, y0, varargin), [varargout{1:nargout}] = el_ode('ode15s', nargout, f, span, y0, varargin{:}); end
% Checks the arguments, runs the solver and arranges its outputs. p holds the problem, s the state of the output.
function varargout = el_ode(name, nout, f, span, y0, varargin)
  if ischar(f) || isstring(f), f = str2func(char(f)); end
  el_check(isa(f, 'function_handle'), name, 'the first input must be a function handle');
  el_check(isnumeric(span) && isreal(span) && isvector(span) && numel(span) > 1, name, 'the time span must be a vector with at least two real numbers'); span = span(:).'; if ~isfloat(span), span = double(span); end
  el_check(all(diff(span) > 0) || all(diff(span) < 0), name, 'the time span must be strictly increasing or decreasing');
  el_check(isnumeric(y0) && (isvector(y0) || isempty(y0)), name, 'the initial values must be a numeric vector'); y0 = y0(:); if ~isfloat(y0), y0 = double(y0); end
  o = []; extra = varargin; if ~isempty(extra) && (isstruct(extra{1}) || isempty(extra{1})), o = extra{1}; extra(1) = []; end, if isempty(o), o = struct(); end
  n = numel(y0); p = struct('name', name, 'n', n, 'span', span, 't0', span(1), 'tf', span(end), 'dir', sign(span(end) - span(1)), 'y0', y0, 'options', o);
  p.extra = extra; if isempty(extra), p.f = f; else, p.f = @(t, y) f(t, y, extra{:}); end
  p.rt = double(el_opt(o, 'RelTol', 1e-3)); p.at = double(el_opt(o, 'AbsTol', 1e-6)); p.at = p.at(:); el_check(isscalar(p.rt) && isreal(p.rt) && p.rt > 0, name, 'RelTol must be a positive scalar');
  el_check(isreal(p.at) && all(p.at >= 0) && any(numel(p.at) == [1 n]), name, 'AbsTol must be a nonnegative scalar or a vector with one value for each component'); p.rt = max(p.rt, 100 * eps(class(y0)));
  p.normc = el_odeon(o, 'NormControl'); el_check(~p.normc || isscalar(p.at), name, 'AbsTol must be a scalar with NormControl'); p.at = max(p.at, realmin);
  p.hmax = el_opt(o, 'MaxStep', 0.1 * abs(p.tf - p.t0)); el_check(isscalar(p.hmax) && isreal(p.hmax) && p.hmax > 0, name, 'MaxStep must be a positive scalar'); p.hmax = min(double(p.hmax), abs(p.tf - p.t0));
  p.h0 = el_opt(o, 'InitialStep', []); el_check(isempty(p.h0) || isscalar(p.h0) && isreal(p.h0) && p.h0 ~= 0, name, 'InitialStep must be a positive scalar'); p.h0 = abs(double(p.h0));
  p.nonneg = el_opt(o, 'NonNegative', []); p.nonneg = p.nonneg(:); el_check(all(p.nonneg >= 1 & p.nonneg <= n & p.nonneg == fix(p.nonneg)), name, 'NonNegative must hold component numbers');
  if ~isempty(p.nonneg), g = p.f; p.f = @(t, y) el_odenonneg(g(t, y), y, p.nonneg); end
  p.M = el_opt(o, 'Mass', []); p.massfn = isa(p.M, 'function_handle') || ischar(p.M);
  if p.massfn
    if ischar(p.M), p.M = str2func(p.M); end, m = p.M; k = nargin(m); if k == 1 || strcmpi(el_opt(o, 'MStateDependence', 'weak'), 'none') && k >= 0 && k < 2, m = @(t, y) m(t); elseif ~isempty(extra) && (k < 0 || k > 2), m = @(t, y) m(t, y, extra{:}); end, p.M = m;
  elseif ~isempty(p.M), if isscalar(p.M), p.M = p.M * eye(n); end, el_check(isnumeric(p.M) && isequal(size(p.M), [n n]), name, 'the mass matrix must have one row and one column for each component'); end
  s = struct('T', p.t0, 'Y', y0, 'X', p.t0, 'XY', y0, 'next', 2, 'stop', false, 'ie', [], 'xe', [], 'ye', zeros(n, 0)); s.idata = struct();
  s.stats = struct('nsteps', 0, 'nfailed', 0, 'nfevals', 0, 'npds', 0, 'ndecomps', 0, 'nsolves', 0); s.sol = nout == 1; s.data = {}; s.count = 1; s.steps = 1;
  s.refine = el_opt(o, 'Refine', 1 + 3 * strcmp(name, 'ode45') + 7 * any(strcmp(name, {'ode78', 'ode89'}))); el_check(isscalar(s.refine) && s.refine >= 1 && s.refine == fix(s.refine), name, 'Refine must be a positive integer');
  p.events = el_opt(o, 'Events', []); if ~isempty(p.events), g = el_odefun(p.events, name); p.events = @(t, y) el_odeevent(g, t, y, extra); s.ev = p.events(p.t0, y0); end
  out = el_opt(o, 'OutputFcn', []); if nout == 0 && isempty(out), out = @el_odeplot; end
  p.out = out; if ~isempty(out), out = el_odefun(out, name); p.sel = el_opt(o, 'OutputSel', 1:n); p.out = @(t, y, flag) out(t, y, flag, extra{:}); p.out(span([1 end], :)', y0(p.sel), 'init'); end
  f0 = p.f(p.t0, y0); if numel(f0) ~= n, error(['EigenKleid:' name ':sizeMismatch'], '%s: the function returns %d values, but there are %d initial values', name, numel(f0), n); end
  s.stats.nfevals = 1; p.f = el_odecolumn(p.f);
  switch name, case 'ode23s', s = el_oderosenbrock(p, s, f0(:)); case 'ode15s', s = el_odendf(p, s, f0(:)); case 'ode113', s = el_odeadams(p, s, f0(:)); otherwise, s = el_oderk(p, s, f0(:)); end
  if ~isempty(p.out), p.out([], [], 'done'); end
  if el_odeon(o, 'Stats')
    fprintf('Number of successful steps: %d\nNumber of failed attempts:  %d\nNumber of function calls:   %d\n', s.stats.nsteps, s.stats.nfailed, s.stats.nfevals);
    if s.stats.ndecomps, fprintf('Number of partial derivatives: %d\nNumber of LU decompositions:   %d\nNumber of linear solutions:    %d\n', s.stats.npds, s.stats.ndecomps, s.stats.nsolves); end
  end
  if nout == 1
    if isempty(fieldnames(o)), o = []; end
    r = struct('solver', name, 'extdata', struct('odefun', f, 'options', o), 'x', s.X(1:s.steps), 'y', s.XY(:, 1:s.steps)); r.extdata.varargin = extra;
    if ~isempty(p.events), r.xe = s.xe; r.ye = s.ye; r.ie = s.ie; end, r.stats = s.stats; r.idata = s.idata; r.idata.k = s.data(1:s.steps-1); varargout = {r};
  else
    varargout = {s.T(1:s.count).', s.Y(:, 1:s.count).', s.xe.', s.ye.', s.ie.'}; varargout = varargout(1:max(min(nout, 5), 1)); el_check(nout < 6, name, 'too many output arguments');
  end
end
function f = el_odefun(f, name), if ischar(f) || isstring(f), f = str2func(char(f)); end, el_check(isa(f, 'function_handle'), name, 'a function handle is needed'); end
function g = el_odecolumn(f), g = @(t, y) reshape(f(t, y), [], 1); end
function f = el_odenonneg(f, y, k), k = k(y(k) <= 0); f(k) = max(f(k), 0); end
function r = el_odeplot(t, y, flag, varargin)
  persistent T Y; r = false;
  if strcmp(flag, 'init'), T = t(1); Y = y(:); elseif strcmp(flag, 'done'), plot(T, Y.', '-o'); T = []; Y = []; else, T = [T t]; Y = [Y y]; end
end
function e = el_odeevent(g, t, y, extra)
  [v, stop, d] = g(t, y, extra{:}); v = v(:); if isempty(d), d = zeros(size(v)); end, if isempty(stop), stop = zeros(size(v)); end
  e = struct('v', v, 'stop', stop(:) ~= 0, 'dir', d(:));
end
% Largest weighted error, or the ratio of norms with NormControl.
function r = el_odenorm(p, e, y, yn)
  if isempty(e), r = 0; elseif p.normc, r = norm(e) / max(max(norm(y), norm(yn)), p.at / p.rt); else, r = norm(e ./ max(max(abs(y), abs(yn)), p.at / p.rt), Inf); end
end
function h = el_odefirst(p, y, f0, order)
  if ~isempty(p.h0), h = min(p.h0, p.hmax); return; end
  r = el_odenorm(p, f0, y, y) / (0.8 * p.rt^(1 / order)); h = min(p.hmax, abs(p.span(2) - p.t0)); if h * r > 1, h = 1 / r; end, h = max(h, 16 * eps(p.t0));
end
% Takes over an accepted step from t to tn with interpolation data k: events, output times and the output function.
function [s, stop] = el_odeaccept(p, s, t, y, tn, yn, k)
  if any(strcmp(p.name, {'ode78', 'ode89'})) && (s.sol || ~isempty(p.events) || numel(p.span) == 2 && s.refine > 1 || numel(p.span) > 2 && p.dir * (tn - p.span(s.next)) > 0)
    [A, c] = el_odepair(p.name); m = size(k, 2); for j = m+1:numel(c), k(:, j) = p.f(t + (tn - t) * c(j), y + (tn - t) * (k * A(j, 1:j-1).')); end, s.stats.nfevals = s.stats.nfevals + numel(c) - m;  % the stages of the interpolant
  end
  stop = false; s.stats.nsteps = s.stats.nsteps + 1; te = tn; ye = yn;
  if ~isempty(p.events), [s, stop, te, ye] = el_odelocate(p, s, t, y, tn, yn, k); end
  if s.sol
    s.steps = s.steps + 1; if s.steps > numel(s.X), m = 2 * numel(s.X) + 20; s.X(m) = 0; s.XY(p.n, m) = 0; s.data{m} = []; end
    s.X(s.steps) = te; s.XY(:, s.steps) = ye; s.data{s.steps - 1} = {tn - t, k, yn};
  end
  if numel(p.span) > 2
    q = []; while s.next <= numel(p.span) && p.dir * (te - p.span(s.next)) >= 0, q(end+1) = p.span(s.next); s.next = s.next + 1; end
    if stop && (isempty(q) || q(end) ~= te), q(end+1) = te; end
  else, q = [t + (1:s.refine-1) / s.refine * (te - t), te]; end
  if ~isempty(q)
    v = zeros(p.n, numel(q), 'like', yn); j = q == te; if any(j), v(:, j) = ye; end, if any(~j), v(:, ~j) = el_odeinterp(p.name, t, y, tn, yn, k, q(~j), p.nonneg); end
    if ~s.sol
      m = s.count + numel(q); if m > numel(s.T), s.T(2 * m + 20) = 0; if p.n, s.Y(p.n, 2 * m + 20) = 0; end, end
      s.T(s.count+1:m) = q; s.Y(:, s.count+1:m) = v; s.count = m;
    end
    if ~isempty(p.out), r = p.out(q, v(p.sel, :), ''); if ~isempty(r) && any(r), stop = true; end, end
  end
end
% Roots of the event functions in a step. A zero at the start is reported, but it does not stop the solver.
% Ref: Shampine & Thompson, Comput. Math. Appl. 39 (2000) 43.
% https://doi.org/10.1016/S0898-1221(00)00045-6
function [s, stop, te, ye] = el_odelocate(p, s, t, y, tn, yn, k)
  stop = false; te = tn; ye = yn; a = s.ev; first = t == p.t0; at = t; parts = 4;
  for j = 1:parts
    if j == parts, bt = tn; by = yn; else, bt = t + j / parts * (tn - t); by = el_odeinterp(p.name, t, y, tn, yn, k, bt, p.nonneg); end
    b = p.events(bt, by); hit = find(a.v .* b.v < 0 & a.dir .* (b.v - a.v) >= 0 | b.v == 0 & a.v ~= 0 & a.dir .* (b.v - a.v) >= 0 | first & j == 1 & a.v == 0 & b.v ~= 0 & a.dir .* b.v >= 0); root = zeros(size(hit));
    for i = 1:numel(hit), if a.v(hit(i)) == 0, root(i) = t; else, root(i) = el_oderoot(p, hit(i), t, y, tn, yn, k, at, a.v(hit(i)), bt, b.v(hit(i))); end, end
    [root, o] = sort(p.dir * root); root = p.dir * root; hit = hit(o);
    for i = 1:numel(hit)
      if root(i) == bt, z = by; elseif root(i) == t, z = y; else, z = el_odeinterp(p.name, t, y, tn, yn, k, root(i), p.nonneg); end
      s.ie(end+1) = hit(i); s.xe(end+1) = root(i); s.ye(:, end+1) = z;
      if b.stop(hit(i)) && ~(first && root(i) == t), stop = true; te = root(i); ye = z; return; end
    end
    a = b; at = bt;
  end
  s.ev = a;
end
% A root in the bracket [a, b] by the Illinois variant of the secant method.
function r = el_oderoot(p, i, t, y, tn, yn, k, a, fa, b, fb)
  side = 0; r = b; tol = 4 * eps(max(abs(t), abs(tn)));
  for it = 1:100
    if fb == 0, r = b; return; end, if abs(b - a) <= tol, r = b; return; end
    r = b - fb * (b - a) / (fb - fa); if abs(r - a) < tol / 2 || abs(r - b) < tol / 2 || mod(it, 8) == 0, r = (a + b) / 2; end
    e = p.events(r, el_odeinterp(p.name, t, y, tn, yn, k, r, p.nonneg)); v = e.v(i); if v == 0, return; end
    if v * fb > 0, b = r; fb = v; if side == 1, fa = fa / 2; end, side = 1; else, a = r; fa = v; if side == 2, fb = fb / 2; end, side = 2; end
  end
end
% Values, and derivatives when wanted, at the row of times q inside a step.
function [v, d] = el_odeinterp(name, t, y, tn, yn, k, q, nonneg)
  h = tn - t; r = (q - t) / h;
  switch name
    case 'ode45'
      D = [1 -183/64 37/12 -145/128; 0 0 0 0; 0 1500/371 -1000/159 1000/371; 0 -125/32 125/12 -375/64; 0 9477/3392 -729/106 25515/6784; 0 -11/7 11/3 -55/28; 0 3/2 -4 5/2];
      v = y + h * (k * (D * r .^ ((1:4)'))); if nargout > 1, d = k * (D * ((1:4)' .* r .^ ((0:3)'))); end
    case {'ode78', 'ode89'}
      [~, ~, ~, D] = el_odepair(name); m = size(D, 2); x = 2 * r - 1; W = D * x .^ ((0:m-1)'); v = y + h * (k * (W .* r)); if nargout > 1, d = k * (W + D(:, 2:m) * ((1:m-1)' .* x .^ ((0:m-2)')) .* (2 * r)); end
    case 'ode23'  % cubic Hermite interpolation
      D = [1 -4/3 5/9; 0 1 -2/3; 0 4/3 -8/9; 0 -1 1]; v = y + h * (k * (D * r .^ ((1:3)'))); if nargout > 1, d = k * (D * ((1:3)' .* r .^ ((0:2)'))); end
    case 'ode23s'
      g = 1 / (2 + sqrt(2)); v = y + h / (1 - 2 * g) * (k(:, 1) * (r .* (1 - r)) + k(:, 2) * (r .* (r - 2 * g)));
      if nargout > 1, d = (k(:, 1) * (1 - 2 * r) + k(:, 2) * (2 * r - 2 * g)) / (1 - 2 * g); end
    case 'ode113'  % the polynomial through the slopes k{2} at the times k{1}, and its integral from tn, by Gauss-Legendre
      x = k{1}; m = numel(x); a = [0 0.405845151377397166906606412076961 0.741531185599394439863864773280788 0.949107912342758524526189684047851]; b = [0.417959183673469387755102040816327 0.381830050505118944950369775488975 0.279705391489276667901467771423780 0.129484966168869693270611432679082];
      a = [-a(4:-1:2) a]; b = [b(4:-1:2) b]; W = zeros(m, numel(q)); L = W; for j = 1:m, o = x([1:j-1 j+1:m]); e = prod(x(j) - o); for i = 1:7, W(j, :) = W(j, :) + b(i) / 2 * prod(tn + (q - tn) * (1 + a(i)) / 2 - o.', 1) / e; end, if nargout > 1, L(j, :) = prod(q - o.', 1) / e; end, end
      v = yn + (k{2} * W) .* (q - tn); if nargout > 1, d = k{2} * L; end
    case 'ode15s'  % backward differences for the constant step k{2}
      m = size(k{1}, 2); u = (q - tn) / k{2}; c = cumprod((u + (0:m-1)') ./ (1:m)', 1); v = yn + k{1} * c;
      if nargout > 1, c = [ones(1, numel(u)); c]; e = zeros(m + 1, numel(u)); for j = 1:m, e(j+1, :) = (e(j, :) .* (u + j - 1) + c(j, :)) / j; end, d = k{1} * e(2:end, :) / k{2}; end
  end
  if ~isempty(nonneg), v(nonneg, :) = max(v(nonneg, :), 0); end
end
function el_odefailed(name, t), warning(['EigenKleid:' name ':IntegrationTolNotMet'], '%s: the tolerance cannot be met without a step smaller than the smallest one at t = %g', name, t); end
% f for M y' = f with a mass matrix that is a function, or that an explicit method has to invert.
function g = el_odemass(f, M, massfn), if massfn, g = @(t, y) full(M(t, y) \ f(t, y)); else, M = decomposition(M); g = @(t, y) full(M \ f(t, y)); end, end
% Coefficients of ode78 and ode89: pairs of the orders 8 and 7 with 13 stages, and 9 and 8 with 16 stages, then the stage at the
% new point, and 4 or 5 stages for an interpolant of order 7 or 8. They were derived for EigenKleid from the order conditions by
% tests/manual/ode_coefficients.py.
% Ref: Butcher, J. Austral. Math. Soc. 3 (1963) 185. https://doi.org/10.1017/S1446788700027932
% Ref: Hairer, Norsett & Wanner, Solving Ordinary Differential Equations I (1993), Ch. II.
% https://doi.org/10.1007/978-3-540-78862-1
function [A, c, E, D] = el_odepair(name), if strcmp(name, 'ode78'), [A, c, E, D] = el_ode78(); else, [A, c, E, D] = el_ode89(); end, end
function [A, c, E, D] = el_ode78()
  persistent a w e d
  if isempty(a)
    a = zeros(18, 17); w = zeros(1, 18); e = zeros(14, 1); d = zeros(18, 7);
    w([2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18]) = [.25 .29950219540490125 .44925329310735185 .19219392218496337 ...
      .5285332860086492 .9014704320607326 .175 .925 .475 .875 1.0 1.0 1.0 .66 .74 .41 .22];
    e([1 6 7 8 9 10 11 12 13]) = [.00017652983846765222 -.023422967419174868 -.8852946473649417 ...
      -.0009689527281649952 .5181505178591005 .018406189827138496 .4029533299875749 .05969554020140136 ...
      -.08969554020140136];
    a(2, [1]) = [.25];
    a(3, [1 2]) = [.12009906530018995 .1794031301047113];
    a(4, [1 3]) = [.11231332327683796 .3369399698305139];
    a(5, [1 3 4]) = [.10700401701561531 .13223671731448478 -.04704681214513673];
    a(6, [1 4 5]) = [.06088496186864342 .19370836943692477 .2739399547030811];
    a(7, [1 4 5 6]) = [-.24318007237877928 -3.317940080898648 1.3727435388906788 3.089847046447481];
    a(8, [1 4 5 6 7]) = [.07324734905230366 -.0517597163669064 .12670306314670352 .026689834326593078 ...
      .0001194698413061476];
    a(9, [1 4 5 6 7 8]) = [-.38993895556647024 -4.947383647972196 2.3149148584281467 4.358293253386523 ...
      -.03588550827600297 -.375];
    a(10, [1 4 5 6 7 8 9]) = [-.01212020487231248 .13663919299813038 -1.25746371897759 .0659394883171991 -.1 ...
      1.5606069917903633 .08139825074420973];
    a(11, [1 4 5 6 7 8 9 10]) = [-.09668470489760968 -1.913416190985158 .8945614775557841 1.8086494859157216 ...
      .14793794565476914 -.03456939057639072 -.1006653440460845 .16918672137896806];
    a(12, [1 4 5 6 7 8 9 10 11]) = [-.25035846406169676 -1.4792478746664857 -.7181718076637463 2.4695487614681384 ...
      -2.6056475859586805 1.809789142356206 1.247630338254403 -1.0370982550070602 1.5635557452789222];
    a(13, [1 4 5 6 7 8 9 10 11]) = [-.4745214658649564 -5.434259007928468 3.0336215749145286 4.585291726167939 ...
      -.32488329582625247 -.787951553065985 -.03844701487783308 -.03789527837011193 .47904431485113885];
    a(14, [1 6 7 8 9 10 11 12]) = [.050724782823842414 .24765499144408393 -.6268968851403961 .2754229296567403 ...
      .12399292575409358 .12270727646479489 .7466984387954396 .05969554020140136];
    a(15, [1 6 7 8 9 10 11 12 13 14]) = [.04990013364780451 .14397737124348747 .0043615567894940395 .27727379107224576 ...
      .0026493307098913827 .17938920088542515 .006885424273691414 -.0014789362073465728 -.0014789362073465728 ...
      -.0014789362073465728];
    a(16, [1 6 7 8 9 10 11 12 13 14 15]) = [.04975929199402802 .202032875991788 .005787468332623797 .27887580169722465 ...
      -.011309928805191589 .1343297092151983 .041523599793799944 -.03829678907982943 .010490156789634254 ...
      .020687649254250658 .0461201648164734];
    a(17, [1 6 7 8 9 10 11 12 13 14 15]) = [.05057044181612346 .10145709370140006 .004493202130527747 ...
      .27463108637077815 -.01823965121997189 .054171992352728446 .03788598459882872 .0006860338516390212 ...
      .0026984699550669134 -.006367847281679695 -.09198680627544094];
    a(18, [1 6 7 8 9 10 11 12 13 14 15]) = [.06212817911521902 -.05770147413798123 -.008435600649663193 ...
      .17959817217438134 -.0001548191019760093 -.015398059213337907 -.021553096324837224 .013966112289431336 ...
      .004923998139023145 -.00892793844550064 .07155452615524135];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 1) = [.11003243736368233 .21288468072451103 .013726521960613632 ...
      .3957750180183637 -.06591689557622964 .1113937621785401 .12753748962830444 -.006988058072255627 ...
      .015245917006391635 -.01058680929916788 -.15236749704039587 .06609162715639959 .18317180595124258];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 2) = [-.1322838656922885 -.0657920200756343 -.034108100187769275 ...
      .20692092323949096 .2971114559767871 .01090660123210354 -.47310547278216275 -.033736512343853824 ...
      -.07794397613353747 .09332144562286167 .45006164155957173 .7983105564333531 -1.0396626768489219];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 3) = [.07696355529844558 .16857776817532297 -.056701750106203756 ...
      1.0585922821278124 .5741584841050198 .1908150521839185 -.8806315373591116 -.08678272352780553 ...
      -.15367802321782814 .18945983806964928 .9212458318039912 -1.3931352008409494 -.6088835767122613];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 4) = [-.0034477316827649317 -1.4762936225281498 -.030487078016400326 ...
      -3.457086528859662 -.1418183778338046 -.8705907317822289 .05408030555968396 .1261384401678533 ...
      .052762785522829564 -.14485259446546384 .7858436192372034 .9015670968848738 4.20418441779603];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 5) = [.18576837936388904 1.427710500220902 .28123352915767225 ...
      .5671829941356279 -2.196294590538733 .45969308496590483 3.604648492064059 .18069762591896318 .5664656226431828 ...
      -.6389495450220544 -3.0713560748431417 .08980731046112002 -1.4566073285273917];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 6) = [-.3389721657049311 1.6746908867336383 .08291057845906463 ...
      3.388240185126314 -.2874733308695081 .9141400559283951 .6413677747156119 -.08492503941301119 ...
      .058794561243934625 .05153114884260218 -1.235905260796775 -1.699877653318227 -3.1645217409471087];
    d([1 6 7 8 9 10 11 12 13 14 16 17 18], 7) = [.15253183949842697 -1.676564335364255 -.21981554232463432 ...
      -1.8834755753821824 1.555798208182353 -.7074486218634101 -2.6292698056809467 -.07945854370459031 ...
      -.39440724220372086 .460076516251573 2.302477740079546 1.2372362632234297 1.8823190992884105];
  end
  A = a; c = w; E = e; D = d;
end
function [A, c, E, D] = el_ode89()
  persistent a w e d
  if isempty(a)
    a = zeros(22, 21); w = zeros(1, 22); e = zeros(17, 1); d = zeros(22, 8);
    w([2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22]) = [.04 .16265267754857618 .24397901632286426 ...
      .5870171821301997 .6970829037796122 .2929170962203878 .825 .61875 .775 .1 .3410483180421034 .3 .675 1.0 1.0 ...
      1.0 .22 .39 .82 .57 .19];
    e([1 8 9 10 11 12 13 14 15 16]) = [-.0014826071612174655 .09846714924480801 -.20629538305843184 ...
      -.21371002084729723 .006395780517091213 .09353268816277974 -.07882407171861634 .3039164648608839 ...
      .041342100501552244 -.043342100501552246];
    a(2, [1]) = [.04];
    a(3, [1 2]) = [-.16804599137293755 .3306986689215137];
    a(4, [1 3]) = [.060994754080716064 .1829842622421482];
    a(5, [1 3 4]) = [.5206463095958338 -1.9194456336938637 1.9858165062282296];
    a(6, [1 4 5]) = [.07572477972605907 .35502057742786464 .2663375466256885];
    a(7, [1 4 5 6]) = [.09224726018967325 .22777385313221785 -.05652912505177124 .029425107950267943];
    a(8, [1 6 7]) = [.09166666666666666 .3105325267278855 .42280080660544783];
    a(9, [1 6 7 8]) = [.091845703125 .1490359339766285 .4213742222733715 -.043505859375];
    a(10, [1 6 7 8 9]) = [.09176577857116021 .28021095564539367 .4220032446821717 -.0333860349888399 ...
      .014406056090114304];
    a(11, [1 6 7 8 9 10]) = [.06832209131124659 .01724174214206605 .06118026194328723 -.09209571933081494 ...
      -.10170746589353306 .14705908982774812];
    a(12, [1 6 7 8 9 10 11]) = [-.001809582015816511 .06493085480804058 .08626084897319357 .1077767989570317 ...
      .048814867537238925 -.2 .23507452978241514];
    a(13, [1 6 7 8 9 10 11 12]) = [-.087230032452073 -.2601392115514326 -.6191148023977241 .0999561698576378 ...
      .24564506408514947 -.06331711701144603 .4702699534033547 .5139299760665338];
    a(14, [1 6 7 8 9 10 11 12 13]) = [.05942468486140894 .014069884617349645 .06396418121323001 -.03320623956100355 ...
      .16033035916373362 .0367008865189189 .08562459281736211 .09807998000160666 .19001167036739366];
    a(15, [1 6 7 8 9 10 11 12 13 14]) = [-.20500633270260793 -.700574122878334 -.8742575981709776 2.1793782045025005 ...
      -1.1505314748110875 -3.3541790127796314 .7924635506765263 1.8753999437550926 -1.0501488985477772 ...
      3.487455740956296];
    a(16, [1 6 7 8 9 10 11 12 13 14]) = [-.2612138363774091 -1.339356733447281 -2.1901364042044973 1.857294947659092 ...
      1.4139967063215295 -2.127379923895166 .8755272255050124 .11991846763712823 1.603733165529329 ...
      1.0476163852722622];
    a(17, [1 8 9 10 11 12 13 14 15]) = [.026769316304072508 .6263206852191375 .05899417188811305 -.6536877465236334 ...
      .16899832054822878 .2292377722782814 .05839846982323087 .44362690996101706 .041342100501552244];
    a(18, [1 8 9 10 11 12 13 14 15 16 17]) = [.025975733217570657 -.001999366774158653 -.010061257752491561 ...
      .005775890685060872 .16555050846206762 .0020726199438832298 .031030360439263105 .0019322115707060296 ...
      -9.22332639670972e-05 -9.22332639670972e-05 -9.22332639670972e-05];
    a(19, [1 8 9 10 11 12 13 14 15 16 17 18]) = [.03484354335624554 .025736332028545937 .03589177772118229 ...
      -.031959414801269966 .1257441082272085 .06432353761152816 .03472379121893915 -.019013688935763436 ...
      -.002607818954991409 .0024316261327020174 -.0011736922717927745 .121059898667466];
    a(20, [1 8 9 10 11 12 13 14 15 16 17 18]) = [.023188124903933106 .06934440438262753 .2043768758006785 ...
      -.02077131694671336 .18729562880599848 .19305491300300598 .1347867058716579 .08479328468273849 ...
      -.040039131138902985 .04189882104004229 -.003496297010314059 -.05443201339475189];
    a(21, [1 8 9 10 11 12 13 14 15 16 17 18]) = [.031545044251768156 .10211018329261082 .19642984713591857 ...
      -.15326204212360767 .14683564277764735 .19268772844192755 .046645689698247346 -.03827552641944534 ...
      -.08171382487087095 .05797910365356444 .019794646498807533 .04922350766343219];
    a(22, [1 8 9 10 11 12 13 14 15 16 17 18]) = [.023207648849642777 -.05251767639874863 -.058770242713816 ...
      .06865435799456115 .18049886791394124 .006699908239399313 .07695521683178115 .024425137634051977 ...
      .06100067402443579 -.04830182910987826 -.010084307581816368 -.08176775568355413];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 1) = [.05291546741293872 .25329229133459946 .3327844137232873 ...
      -.18256795660133313 .337844853277733 .23663472897107588 .2006566917046499 .0019154905500208253 ...
      -.04365416545000987 .05726329105483256 -.017079248040129634 .13331569839196253 -.15498670246042684 ...
      -.2137235182303223 .005388664361121587];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 2) = [-.08683419902039065 .49705380560719964 .2965745521709739 ...
      -.30334610745889334 -.11333027655750598 -.13944283316666006 .09098608878702982 -.0971964406251264 ...
      .004195410848983547 .05567358784078922 -.06761590229153273 .12979164892616152 -.31263748208974557 ...
      .5090695514571623 -.46294140442844517];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 3) = [.14201786584168122 -1.1920378940066445 -.9556155216221804 ...
      .7650466619757461 -.2601066350905913 -.0792482532833461 -.42570405976707815 .16407249905726437 ...
      .05152797131454271 -.17239010415328135 .14122188617812217 -1.5717121188392134 .7161226472075944 ...
      1.4436896668570285 1.2331153883303558];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 4) = [.24966774519390975 -8.284246350336408 -6.863456218773345 ...
      5.351902315575869 -2.294339803680634 -.9297253096784134 -3.1478400031191835 1.0755541524579544 ...
      .4142456539207488 -1.2333490967411231 .9399594018499751 3.5299751582876477 5.191347807556474 ...
      2.1155298009037073 3.8847747465828215];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 5) = [-.5391720369568694 4.977040829458028 5.464156789641562 ...
      -3.4203675178565955 4.293365560188349 2.8250337432446466 3.028918912934905 -.2696029107006061 ...
      -.5866362624065368 .9543160348373414 -.4831118800790332 -.31984376048126417 -2.5591725593329127 ...
      -5.467620345564993 -7.8973045969260225];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 6) = [-.29021157951329224 13.349508300753197 9.680509774635803 ...
      -8.412871733440257 .6966423855926402 -.8350144451216684 3.9016082834345536 -2.121464432635522 ...
      -.31993960926683035 1.7679725997935951 -1.6751652449821741 -4.386004360369976 -7.852895796544707 ...
      -2.536856689636999 -.9658174526983614];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 7) = [.8588375535157705 -3.805775255186788 -4.642881527104672 ...
      2.6860642781768997 -4.291842487967161 -2.9444005918648273 -2.7101187767603188 .07653382930868015 ...
      .5655761000499002 -.8036939007956151 .3589692419410407 1.7582401809285149 1.998036614585745 4.237654196938286 ...
      6.658800544234545];
    d([1 8 9 10 11 12 13 14 15 16 17 19 20 21 22], 8) = [-.35801259362430116 -5.3304946827831525 -2.91371971374127 ...
      3.2140078581547127 1.790243589198073 1.9415383404049211 -.7504421249137437 1.113868496207781 ...
      -.11198124921130895 -.5544941371697035 .8028217454237319 .7262375531561673 2.9741854710779783 ...
      -.08774266272387064 -2.456015889456015];
  end
  A = a; c = w; E = e; D = d;
end
% Explicit pairs whose last stage is the first of the next step.
% The next step has the factor min(5, max(0.1, 0.8 (tol / err)^(1 / order))), and it does not grow after a failed one.
% Ref: Hairer, Norsett & Wanner, Solving Ordinary Differential Equations I (1993), Sect. II.4, (4.12) and (4.13).
% https://doi.org/10.1007/978-3-540-78862-1
% Not as there: the tolerance is max(AbsTol, RelTol * |y|) and not their sum, and err is the largest weighted component.
% Nonnegative components. Ref: Shampine et al., Appl. Math. Comput. 170 (2005) 556. https://doi.org/10.1016/j.amc.2004.12.011
function s = el_oderk(p, s, f0)
  if strcmp(p.name, 'ode23')
    A = [0 0 0; 1/2 0 0; 0 3/4 0; 2/9 1/3 4/9]; c = [0 1/2 3/4 1]; E = [-5/72; 1/12; 1/9; -1/8]; order = 3;
  elseif any(strcmp(p.name, {'ode78', 'ode89'}))
    [A, c, E] = el_odepair(p.name); m = numel(E); A = A(1:m, 1:m-1); c = c(1:m); order = 8 + strcmp(p.name, 'ode89');
  else
    A = [0 0 0 0 0 0; 1/5 0 0 0 0 0; 3/40 9/40 0 0 0 0; 44/45 -56/15 32/9 0 0 0; 19372/6561 -25360/2187 64448/6561 -212/729 0 0; 9017/3168 -355/33 46732/5247 49/176 -5103/18656 0; 35/384 0 500/1113 125/192 -2187/6784 11/84];
    c = [0 1/5 3/10 4/5 8/9 1 1]; E = [71/57600; 0; -71/16695; 71/1920; -17253/339200; 22/525; -1/40]; order = 5;
  end
  f = p.f; if ~isempty(p.M), f = el_odemass(f, p.M, p.massfn); p.f = f; f0 = f(p.t0, p.y0); s.stats.nfevals = 2; end
  m = numel(c); u = 1:m-(E(m) == 0); A = A'; t = p.t0; y = p.y0; K = zeros(p.n, m, 'like', y + f0); K(:, 1) = f0; h = el_odefirst(p, y, f0, order);
  while p.dir * (p.tf - t) > 0
    failed = false; least = 16 * eps(t); h = min(max(h, least), p.hmax); if 1.1 * h >= abs(p.tf - t), h = abs(p.tf - t); end
    while true
      d = p.dir * h; tn = t + d; if h == abs(p.tf - t), tn = p.tf; end, d = tn - t;
      for j = 2:m-1, K(:, j) = f(t + d * c(j), y + d * (K(:, 1:j-1) * A(1:j-1, j))); end
      yn = y + d * (K(:, 1:m-1) * A(:, m)); if E(m), K(:, m) = f(tn, yn); end, s.stats.nfevals = s.stats.nfevals + numel(u) - 1; er = h * el_odenorm(p, K(:, u) * E(u), y, yn); reset = false;
      if ~isempty(p.nonneg) && er <= p.rt && any(yn(p.nonneg) < 0)
        w = zeros(p.n, 1); w(p.nonneg) = max(-yn(p.nonneg), 0); e = el_odenorm(p, w, y, yn); if e > p.rt, er = e; else, yn(p.nonneg) = max(yn(p.nonneg), 0); reset = true; end
      end
      if er <= p.rt, break; end
      s.stats.nfailed = s.stats.nfailed + 1; if h <= least || p.n == 0, el_odefailed(p.name, t); return; end
      if failed || isnan(er), h = max(least, h / 2); else, h = max(least, h * max(0.1, 0.8 * (p.rt / er)^(1 / order))); end, failed = true;
    end
    if E(m) == 0, K(:, m) = f(tn, yn); s.stats.nfevals = s.stats.nfevals + 1; end  % the error does not need this stage
    [s, stop] = el_odeaccept(p, s, t, y, tn, yn, K); if stop, return; end
    t = tn; y = yn; if reset, K(:, 1) = f(t, y); s.stats.nfevals = s.stats.nfevals + 1; else, K(:, 1) = K(:, m); end
    if ~failed, r = 1.25 * (er / p.rt)^(1 / order); if r > 0.2, h = h / r; else, h = 5 * h; end, end
  end
end
% Adams-Bashforth-Moulton formulas of orders 1 to 13 that evaluate, correct and evaluate again. P has the scaled divided
% differences of the slopes at the last points X, F the slopes.
% Ref: Hairer, Norsett & Wanner, Solving Ordinary Differential Equations I (1993), Sect. III.5; Shampine & Gordon (1975), Ch. 7.
% https://doi.org/10.1007/978-3-540-78862-1
function s = el_odeadams(p, s, f0)
  f = p.f; if ~isempty(p.M), f = el_odemass(f, p.M, p.massfn); f0 = f(p.t0, p.y0); s.stats.nfevals = 2; end
  % A step may use a quarter of the tolerance: measured on eight problems, the largest error in units of the tolerance is
  % then about that of ode45, for a tenth more calls.
  lim = max(p.rt / 4, 20 * eps(class(p.y0))); top = 12; gs = 1; for m = 1:top+1, gs(m+1) = -sum(gs ./ (m+1:-1:2)); end, gs = abs(gs);   % error constants for equal steps
  t = p.t0; y = p.y0; h = el_odefirst(p, y, f0, 2); if isempty(p.h0), h = h / 4; end, k = 1; P = f0; F = f0; X = t; starting = true; same = 0;
  while p.dir * (p.tf - t) > 0
    fails = 0; least = 16 * eps(t); h = min(max(h, least), p.hmax);
    while true
      if 1.1 * h >= abs(p.tf - t), h = abs(p.tf - t); tn = p.tf; else, tn = t + p.dir * h; end, d = tn - t;
      m = min(k + 1, size(P, 2)); beta = ones(1, m); for j = 2:m, beta(j) = beta(j-1) * (tn - X(j-1)) / (t - X(j)); end, S = P(:, 1:m) .* beta;
      q = 1:k+2; c = 1 ./ q; g = zeros(1, k + 1); g(1) = 1; c = 1 ./ (q .* (q + 1)); g(2) = c(1); for j = 2:k, c = c(1:end-1) - c(2:end) * d / (tn - X(j)); g(j+1) = c(1); end
      z = y + d * (S(:, 1:k) * g(1:k).'); w = f(tn, z); D = [w, w - cumsum(S(:, 1:k), 2)]; yn = z + d * g(k+1) * D(:, k+1); s.stats.nfevals = s.stats.nfevals + 1;
      er = el_odenorm(p, d * (g(k+1) - g(k)) * D(:, k+1), y, yn); lower = false; e1 = Inf;
      if k > 1, e1 = el_odenorm(p, d * gs(k) * D(:, k), y, yn); if k == 2, lower = e1 <= er / 2; else, lower = max(e1, el_odenorm(p, d * gs(k-1) * D(:, k-1), y, yn)) <= er; end, end, reset = false;
      if ~isempty(p.nonneg) && er <= lim && any(yn(p.nonneg) < 0)
        u = zeros(p.n, 1); u(p.nonneg) = max(-yn(p.nonneg), 0); e = el_odenorm(p, u, y, yn); if e > lim, er = e; else, yn(p.nonneg) = max(yn(p.nonneg), 0); reset = true; end
      end
      if er <= lim, break; end
      s.stats.nfailed = s.stats.nfailed + 1; if h <= least || p.n == 0, el_odefailed(p.name, t); return; end
      starting = false; same = 0; fails = fails + 1; if lower, k = k - 1; end, r = 0.5; if fails > 2, k = 1; r = max(0.01, min(0.5, sqrt(lim / (2 * er)))); if isnan(r), r = 0.1; end, end, h = max(least, r * h);
    end
    [s, stop] = el_odeaccept(p, s, t, y, tn, yn, {[tn X(1:k)], [w F(:, 1:k)]}); if stop, return; end
    w = f(tn, yn); s.stats.nfevals = s.stats.nfevals + 1; P = [w, w - cumsum(S, 2)]; X = [tn X]; F = [w F]; X = X(1:min(end, top + 2)); F = F(:, 1:min(end, top + 2)); t = tn; y = yn;
    if reset, k = 1; P = w; X = t; F = w; same = 0; continue; end
    old = k; same = same + 1;
    if starting && ~lower && k < top, k = k + 1; h = 2 * h; continue; end, starting = false;
    if lower, k = k - 1; er = e1;
    elseif same > k && k < top && size(P, 2) > k + 1
      e2 = el_odenorm(p, d * gs(k+2) * P(:, k+2), y, y);
      if k > 1 && e1 <= min(er, e2), k = k - 1; er = e1; elseif k > 1 && e2 < er || k == 1 && e2 < er / 2, k = k + 1; er = e2; end
    end
    if lim >= er * 2^(k + 1), h = 2 * h; same = 0; elseif lim < 2 * er, h = h * max(0.5, min(0.9, (lim / (2 * er))^(1 / (k + 1)))); same = 0; end, if k ~= old, same = 0; end
  end
end
% ---- implicit methods ----
% The Jacobian: given, or by forward differences in groups of independent columns.
% Ref: Curtis et al., IMA J. Appl. Math. 13 (1974) 117. https://doi.org/10.1093/imamat/13.1.117
function j = el_odejacobian(p)
  j = struct('fixed', [], 'fun', [], 'group', 1:p.n, 'pattern', el_opt(p.options, 'JPattern', []), 'constant', el_odeon(p.options, 'JConstant'), 'vector', el_odeon(p.options, 'Vectorized') && ~p.massfn && isempty(p.nonneg));
  v = el_opt(p.options, 'Jacobian', []);
  if ~isempty(v) && ~p.massfn
    if isnumeric(v), el_check(isequal(size(v), [p.n p.n]), p.name, 'the Jacobian must have one row and one column for each component'); j.fixed = v; j.constant = true;
    else, g = el_odefun(v, p.name); extra = p.extra; if isempty(extra) || nargin(g) == 2, j.fun = g; else, j.fun = @(t, y) g(t, y, extra{:}); end, end
  elseif ~isempty(j.pattern)
    el_check(isequal(size(j.pattern), [p.n p.n]), p.name, 'JPattern must have one row and one column for each component'); S = sparse(j.pattern ~= 0); j.pattern = S; group = zeros(1, p.n); g = 0;
    while any(group == 0), g = g + 1; used = false(p.n, 1); for k = find(group == 0), r = find(S(:, k)); if ~any(used(r)), used(r) = true; group(k) = g; end, end, end, j.group = group;
  end
end
function [J, s] = el_odepartial(p, s, j, f, t, y, f0)
  s.stats.npds = s.stats.npds + 1;
  if ~isempty(j.fixed), J = j.fixed; return; end, if ~isempty(j.fun), J = j.fun(t, y); return; end
  d = sqrt(eps(class(y))) * max(abs(y), max(p.at / p.rt, 1e-6 * norm(y, Inf))); d(real(f0) < 0) = -d(real(f0) < 0); d = (y + d) - y; m = max(j.group); W = repmat(y, 1, m);
  for k = 1:p.n, W(k, j.group(k)) = y(k) + d(k); end
  if j.vector, F = f(t, W); F = reshape(F, p.n, m); else, F = zeros(p.n, m, 'like', f0); for k = 1:m, F(:, k) = f(t, W(:, k)); end, end
  s.stats.nfevals = s.stats.nfevals + m; F = F - f0;
  if isempty(j.pattern), J = F ./ d.'; else, [r, c] = find(j.pattern); J = sparse(r, c, F(sub2ind(size(F), r, reshape(j.group(c), [], 1))) ./ d(c), p.n, p.n); end
end
% A Rosenbrock pair of orders 2 and 3. Ref: Shampine & Reichelt (1997), Sect. 3. The steps are chosen as in el_oderk.
function s = el_oderosenbrock(p, s, f0)
  f = p.f; M = p.M; if p.massfn, f = el_odemass(f, M, true); f0 = f(p.t0, p.y0); M = []; end, if isempty(M), M = speye(p.n); if p.n < 50, M = full(M); end, end
  g = 1 / (2 + sqrt(2)); e32 = 6 + sqrt(2); t = p.t0; y = p.y0; j = el_odejacobian(p); J = []; order = 3;
  slope = M \ f0; h = el_odefirst(p, y, slope, order);
  while p.dir * (p.tf - t) > 0
    if isempty(J) || ~j.constant, [J, s] = el_odepartial(p, s, j, f, t, y, f0); end
    dt = p.dir * min(sqrt(eps) * max(abs(t), abs(p.tf - p.t0)), abs(p.tf - t)); T = (f(t + dt, y) - f0) / dt; s.stats.nfevals = s.stats.nfevals + 1;
    failed = false; least = 16 * eps(t); h = min(max(h, least), p.hmax); if 1.1 * h >= abs(p.tf - t), h = abs(p.tf - t); end
    while true
      d = p.dir * h; tn = t + d; if h == abs(p.tf - t), tn = p.tf; end, d = tn - t; W = decomposition(M - d * g * J); s.stats.ndecomps = s.stats.ndecomps + 1;
      k1 = W \ (f0 + d * g * T); f1 = f(t + d / 2, y + d / 2 * k1); k2 = W \ (f1 - M * k1) + k1; yn = y + d * k2; f2 = f(tn, yn);
      k3 = W \ (f2 - e32 * (M * k2 - f1) - 2 * (M * k1 - f0) + d * g * T); s.stats.nfevals = s.stats.nfevals + 2; s.stats.nsolves = s.stats.nsolves + 3; er = h / 6 * el_odenorm(p, k1 - 2 * k2 + k3, y, yn);
      if er <= p.rt, break; end
      s.stats.nfailed = s.stats.nfailed + 1; if h <= least, el_odefailed(p.name, t); return; end
      if failed || isnan(er), h = max(least, h / 2); else, h = max(least, h * max(0.1, 0.8 * (p.rt / er)^(1 / order))); end, failed = true;
    end
    [s, stop] = el_odeaccept(p, s, t, y, tn, yn, [k1 k2]); if stop, return; end
    t = tn; y = yn; f0 = f2; if ~failed, r = 1.25 * (er / p.rt)^(1 / order); if r > 0.2, h = h / r; else, h = 5 * h; end, end
  end
end
% Numerical differentiation formulas of orders 1 to 5 in backward differences, with steps that change rarely.
% Ref: Shampine & Reichelt (1997), Sect. 2.
function s = el_odendf(p, s, f0)
  f = p.f; M = p.M; if p.massfn, f = el_odemass(f, M, true); f0 = f(p.t0, p.y0); M = []; end, if isempty(M), M = speye(p.n); if p.n < 50, M = full(M); end, end
  top = el_opt(p.options, 'MaxOrder', 5); el_check(isscalar(top) && any(top == 1:5), p.name, 'MaxOrder must be an integer from 1 to 5');
  G = cumsum(1 ./ (1:5)); kappa = [-0.1850 -1/9 -0.0823 -0.0415 0]; if el_odeon(p.options, 'BDF'), kappa(:) = 0; end, a = 1 ./ (G .* (1 - kappa)); ec = kappa .* G + 1 ./ (2:6);
  t = p.t0; y = p.y0; j = el_odejacobian(p); [f0, y, slope] = el_odeconsistent(p, f, M, f0, y); if any(y ~= p.y0), s.Y(:, 1) = y; s.XY(:, 1) = y; end
  h = el_odefirst(p, y, slope, 2); if isempty(p.h0), h = min(h, 0.5 * sqrt(p.rt) / max(el_odenorm(p, slope, y, y), realmin)); h = max(min(h, p.hmax), 16 * eps(t)); end
  k = 1; D = zeros(p.n, 7, 'like', y + slope); D(:, 1) = p.dir * h * slope; [J, s] = el_odepartial(p, s, j, f, t, y, f0); fresh = true; W = []; used = h; same = 0;
  while p.dir * (p.tf - t) > 0
    least = 16 * eps(t); h = min(max(h, least), p.hmax); if 1.1 * h >= abs(p.tf - t), h = abs(p.tf - t); end
    if h ~= used, D(:, 1:k) = el_oderescale(D(:, 1:k), h / used); used = h; W = []; same = 0; end
    failures = 0;
    while true
      d = p.dir * h; tn = t + d; if h == abs(p.tf - t), tn = p.tf; end
      if isempty(W), W = decomposition(M - d * a(k) * J); s.stats.ndecomps = s.stats.ndecomps + 1; end
      guess = y + sum(D(:, 1:k), 2); psi = D(:, 1:k) * (G(1:k)' * a(k)); c = zeros(p.n, 1); yn = guess; good = false; last = 0; rate = [];
      for it = 1:4  % simplified Newton iteration
        v = W \ (d * a(k) * f(tn, yn) - M * (psi + c)); s.stats.nfevals = s.stats.nfevals + 1; s.stats.nsolves = s.stats.nsolves + 1; e = el_odenorm(p, v, y, yn); c = c + v; yn = guess + c;
        if ~isfinite(e), break; end
        if e <= 100 * eps(class(y)), good = true; break; end
        if it > 1, rate = e / last; if rate >= 0.9, break; end, if e * rate / (1 - rate) <= 0.05 * p.rt, good = true; break; end, if it < 4 && e * rate^(4 - it) / (1 - rate) > 5 * p.rt, break; end, elseif e <= 0.01 * p.rt, good = true; break; end
        last = e;
      end
      if ~good
        s.stats.nfailed = s.stats.nfailed + 1;
        if ~fresh && ~j.constant, s.stats.nfevals = s.stats.nfevals + 1; [J, s] = el_odepartial(p, s, j, f, t, y, f(t, y)); fresh = true; W = []; continue; end
        if h <= least, el_odefailed(p.name, t); return; end
        r = max(0.3 * h, least); D(:, 1:k) = el_oderescale(D(:, 1:k), r / h); h = r; used = h; W = []; same = 0; continue;
      end
      er = ec(k) * el_odenorm(p, c, y, yn);
      if er <= p.rt, break; end
      s.stats.nfailed = s.stats.nfailed + 1; failures = failures + 1; if h <= least, el_odefailed(p.name, t); return; end
      r = h / 2; m = k; if failures == 1, r = h * max(0.1, 0.833 * (p.rt / er)^(1 / (k + 1))); if k > 1, e = ec(k - 1) * el_odenorm(p, D(:, k) + c, y, yn); q = h * max(0.1, 0.769 * (p.rt / e)^(1 / k)); if q > r, r = min(h, q); m = k - 1; end, end, end
      r = max(r, least); k = m; D(:, 1:k) = el_oderescale(D(:, 1:k), r / h); h = r; used = h; W = []; same = 0;
    end
    D(:, k+2) = c - D(:, k+1); D(:, k+1) = c; for m = k:-1:1, D(:, m) = D(:, m) + D(:, m+1); end
    if ~isempty(p.nonneg) && any(yn(p.nonneg) < 0), yn(p.nonneg) = max(yn(p.nonneg), 0); end
    [s, stop] = el_odeaccept(p, s, t, y, tn, yn, {D(:, 1:k), d}); if stop, return; end
    t = tn; y0 = y; y = yn; same = same + 1; fresh = false; if j.constant, fresh = true; end
    if same >= k + 2  % choose the order and the step for the next steps
      q = h / max(1.2 * (er / p.rt)^(1 / (k + 1)), 0.1); m = k;
      if k > 1, e = ec(k - 1) * el_odenorm(p, D(:, k), y0, y); r = h / max(1.3 * (e / p.rt)^(1 / k), 0.1); if r > q, q = r; m = k - 1; end, end
      if k < top, e = ec(k + 1) * el_odenorm(p, D(:, k+2), y0, y); r = h / max(1.4 * (e / p.rt)^(1 / (k + 2)), 0.1); if r > q, q = r; m = k + 1; end, end
      if q > h, h = q; if m ~= k, k = m; W = []; end, same = 0; end
    end
  end
end
% Backward differences for a step that is r times the present one.
function D = el_oderescale(D, r)
  k = size(D, 2); i = (1:k)'; m = 1:k; R = cumprod((i - 1 - r * m) ./ i, 1); U = cumprod((i - 1 - m) ./ i, 1); D = D * (R * U);
end
% Consistent initial values and slope for a singular mass matrix A. The algebraic equations are N' f = 0 with N' A = 0;
% Newton's method changes only the components that A y' does not determine.
% Ref: Shampine et al., SIAM Rev. 41 (1999) 538. https://doi.org/10.1137/S003614459933425X
function [f0, y, slope] = el_odeconsistent(p, f, M, f0, y)
  slope = el_opt(p.options, 'InitialSlope', []); slope = slope(:); if isempty(p.M) || p.massfn, if isempty(slope), slope = f0; end, return; end
  A = full(M); if rcond(A) > eps, if isempty(slope), slope = A \ f0; end, return; end
  N = null(A'); Z = null(A); j = el_odejacobian(p); s = struct('stats', struct('npds', 0, 'nfevals', 0)); [J, s] = el_odepartial(p, s, j, f, p.t0, y, f0);
  for it = 1:20
    r = N' * f0; if norm(r) <= 10 * eps * max(norm(f0), norm(J, 1) * norm(y)), break; end
    y = y - Z * ((N' * J * Z) \ r); f0 = f(p.t0, y); [J, s] = el_odepartial(p, s, j, f, p.t0, y, f0);
  end
  d = p.dir * sqrt(eps) * max(abs(p.t0), min(1, abs(p.tf - p.t0))); if isempty(slope), slope = [A; N' * J] \ [f0; -N' * (f(p.t0 + d, y) - f0) / d]; end
end
% ---- solution structures ----
function [v, d] = deval(sol, q, idx)
  if isstruct(q), [sol, q] = deal(q, sol); end, el_check(isstruct(sol) && all(isfield(sol, {'x', 'y', 'solver'})), 'deval', 'a solution structure of a solver is needed');
  el_check(isnumeric(q) && isreal(q), 'deval', 'the points must be real'); q = q(:).'; x = sol.x; dir = sign(x(end) - x(1)); n = size(sol.y, 1); if nargin < 3, idx = 1:n; end
  if any(dir * q < dir * x(1)) || any(dir * q > dir * x(end)), error('EigenKleid:deval:outside', 'deval: the points must be in the interval of the solution'); end
  v = zeros(n, numel(q), 'like', sol.y); d = v; k = min(max(sum(dir * x(:) <= dir * q, 1), 1), numel(x) - 1);
  if any(strcmp(sol.solver, {'bvp4c', 'bvp5c'}))
    for j = unique(k), i = k == j; [v(:, i), d(:, i)] = el_bvpvalues(sol, j, q(i)); end, v = v(idx, :); d = d(idx, :); return
  end
  nn = el_opt(sol.extdata.options, 'NonNegative', []);
  for j = unique(k), i = k == j; c = sol.idata.k{j}; [v(:, i), d(:, i)] = el_odeinterp(sol.solver, x(j), sol.y(:, j), x(j) + c{1}, c{3}, c{2}, q(i), nn); end
  v = v(idx, :); d = d(idx, :);
end
% Consistent initial values for f(t, y, y') = 0 by Newton's method with the smallest changes of the free components.
function [y, yp, res] = decic(f, t0, y0, fixed, yp0, fixedp, o)
  el_check(nargin > 5, 'decic', 'six inputs are needed'); if ischar(f) || isstring(f), f = str2func(char(f)); end, el_check(isa(f, 'function_handle'), 'decic', 'the first input must be a function handle');
  el_check(isnumeric(t0) && isscalar(t0), 'decic', 'the initial time must be a numeric scalar'); n = numel(y0); if isempty(fixed), fixed = zeros(n, 1); end, if isempty(fixedp), fixedp = zeros(n, 1); end
  el_check(all(cellfun(@(q) (isnumeric(q) || islogical(q)) && isvector(q), {y0, fixed, yp0, fixedp})), 'decic', 'the initial values and the masks must be numeric vectors');
  el_check(numel(fixed) == n && numel(yp0) == n && numel(fixedp) == n, 'decic', 'the initial values and the masks must have the same length');
  el_check(all(fixed(:) == 0 | fixed(:) == 1) && all(fixedp(:) == 0 | fixedp(:) == 1), 'decic', 'the masks must hold 0 and 1 only'); el_check(sum(fixed(:)) + sum(fixedp(:)) <= n, 'decic', 'at most as many values as components can be fixed');
  if nargin < 7, o = struct(); end, rt = el_opt(o, 'RelTol', 1e-3); at = el_opt(o, 'AbsTol', 1e-6); z = [y0(:); yp0(:)]; free = find([fixed(:); fixedp(:)] == 0); g = @(z) reshape(f(t0, z(1:n), z(n+1:end)), [], 1); r = g(z); res = norm(r);
  for it = 1:50
    if res == 0, break; end, J = zeros(numel(r), numel(free)); for k = 1:numel(free), w = z; d = sqrt(eps) * max(abs(z(free(k))), 1); w(free(k)) = w(free(k)) + d; J(:, k) = (g(w) - r) / d; end
    step = -pinv(J) * r; a = 1; while true, w = z; w(free) = z(free) + a * step; rn = g(w); if norm(rn) < res || a < 1e-4, break; end, a = a / 2; end
    if norm(rn) >= res, break; end, z = w; r = rn; res = norm(r); if a == 1 && norm(step) <= 1e-3 * min(rt * norm(z), max(at)) && res <= 1e-10, break; end
  end
  y = reshape(z(1:n), size(y0)); yp = reshape(z(n+1:end), size(yp0));
  if res > max(1e-3 * rt, 1e-6), error('EigenKleid:decic:noConvergence', 'decic: no consistent initial values were found'); end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryOde_H
