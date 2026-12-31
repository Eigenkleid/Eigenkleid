// Eigenkleid: automatic differentiation: dlarray, dlfeval, dlgradient and dljacobian, in the math language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryAutodiff_H
#define Eigenkleid_LibraryAutodiff_H

namespace Eigenkleid {
namespace internal {

// dlfeval records each operation on a tape. dlgradient goes back over it (reverse mode), dljacobian forward with sparse
// Jacobians. Ref: Griewank & Walther, Evaluating Derivatives (2008) Ch. 3. https://doi.org/10.1137/1.9780898717761
//
// A dlarray has a value V, labels F and the number N of its node on the tape, 0 for a constant. A node has one edge for
// each traced operand: {node of the operand, kind, size of the operand, data}. The kind names a linear map, which
// el_dlpush applies to a Jacobian and el_dlpull, as the adjoint, to a gradient.
static constexpr const char autodiffClass[] = R"EL(
classdef dlarray
  properties (Hidden), V = []; F = ''; N = 0; end
  properties (Dependent), Data, Format, Labels, end
  methods
    function d = dlarray(x, f, n)
      if nargin == 0, return; end
      if nargin == 3, d.V = x; d.F = f; d.N = n; return; end
      if isa(x, 'dlarray'), d = x;
      else, el_check(isfloat(x) || islogical(x), 'dlarray', 'the data must be floating-point numbers'); if issparse(x), x = full(x); end, d.V = x; end
      if nargin == 2, d = el_dllabel(d, f); end
    end
    function x = get.Data(d), x = d.V; end
    function f = get.Format(d), f = d.F; end
    function f = get.Labels(d), f = d.F; end
    function x = extractdata(d), x = d.V; end
    function f = dims(d), f = d.F; end
    function k = finddim(d, f), k = find(d.F == char(f)); end
    function x = stripdims(d), x = dlarray(d.V, '', d.N); end
    function varargout = size(d, varargin), [varargout{1:max(nargout, 1)}] = size(d.V, varargin{:}); end
    function n = numel(d, varargin), n = numel(d.V); end
    function n = ndims(d), n = ndims(d.V); end
    function n = length(d), n = length(d.V); end
    function tf = isempty(d), tf = isempty(d.V); end
    function tf = isreal(d), tf = isreal(d.V); end
    function tf = isnumeric(d), tf = true; end
    function tf = isfloat(d), tf = true; end
    function tf = isscalar(d), tf = isscalar(d.V); end
    function tf = isvector(d), tf = isvector(d.V); end
    function tf = isrow(d), tf = isrow(d.V); end
    function tf = iscolumn(d), tf = iscolumn(d.V); end
    function k = end(d, i, n), if n == 1, k = numel(d.V); else, k = size(d.V, i); if i == n, s = size(d.V); k = prod(s(i:end)); end, end, end
    function r = zeros(varargin), r = dlarray(zeros(varargin{1:end-2})); end
    function r = ones(varargin), r = dlarray(ones(varargin{1:end-2})); end
    function varargout = subsref(d, s)
      if ~strcmp(s(1).type, '()'), [varargout{1:max(nargout, 1)}] = builtin('subsref', d, s); return; end
      i = s(1).subs; if isscalar(i) && isequal(i{1}, ':'), r = el_dlop(d.V(:), '', {d.N, 'same', size(d.V)});
      else, k = reshape(1:numel(d.V), size(d.V)); r = el_dlpick(d, k(i{:})); if numel(i) == numel(d.F), r.F = d.F; end, end
      if numel(s) > 1, [varargout{1:max(nargout, 1)}] = subsref(r, s(2:end)); else, varargout{1} = r; end
    end
    function d = subsasgn(d, s, v)
      if ~strcmp(s(1).type, '()'), d = builtin('subsasgn', d, s, v); return; end
      if ~isa(d, 'dlarray'), d = dlarray(d); end, [w, m] = el_dlparts(v); x = d.V; n = numel(x); x(s(1).subs{:}) = w;
      if d.N == 0 && m == 0, d.V = x; return; end
      % The place in v of each new element, and the old elements that stay.
      new = zeros(size(d.V)); if isscalar(w), new(s(1).subs{:}) = 1; else, new(s(1).subs{:}) = reshape(1:numel(w), size(w)); end, j = find(new); e = {m, 'index', size(w), new(j), j};
      if d.N == 0, d = el_dlop(x, d.F, e); return; end
      if isequal(size(x), size(d.V)), old = find(~new); k = old;
      else, old = zeros(size(x)); c = cell(1, ndims(d.V)); for k = 1:numel(c), c{k} = 1:size(d.V, k); end, if n > 0, old(c{:}) = reshape(1:n, size(d.V)); end, old(new > 0) = 0; k = find(old); old = old(k); end
      d = el_dlop(x, d.F, {d.N, 'index', size(d.V), old, k}, e);
    end
    % Helpers. They are methods because access to a property from outside goes through subsref.
    function [v, n, f] = el_dlget(d), v = d.V; n = d.N; f = d.F; end
    function d = el_dltrace(d), el_check(isreal(d.V), 'dlfeval', 'only derivatives for real inputs are supported'); d.N = el_dlleaf(d.V, {d.N, 'leaf', size(d.V)}); end
    function d = el_dlconstant(d), d.N = 0; end
    function [x, m, y, n, f] = el_dlpair(a, b)
      f = ''; g = ''; if isa(a, 'dlarray'), x = a.V; m = a.N; f = a.F; else, x = a; m = 0; end, if isa(b, 'dlarray'), y = b.V; n = b.N; g = b.F; else, y = b; n = 0; end
      if ~isempty(f) && ~isempty(g) && ~strcmp(f, g)
        u = ''; for l = 'SCBTU', u = [u repmat(l, 1, max(sum(f == l), sum(g == l)))]; end, a = el_dlexpand(a, u); b = el_dlexpand(b, u); f = u; x = a.V; m = a.N; y = b.V; n = b.N;
      end
      if isempty(f), f = g; end
    end
    function r = el_dlmap(a, v, g), r = dlarray(v, a.F, el_dladd(v, {a.N, 'scale', size(a.V), g})); end
    function r = el_dlpick(d, k), v = d.V; v = reshape(v(k), size(k)); r = dlarray(v, '', el_dladd(v, {d.N, 'index', size(d.V), k(:), []})); end
    function r = plus(a, b), [x, m, y, n, f] = el_dlpair(a, b); r = el_dlop(x + y, f, {m, 'scale', size(x), 1}, {n, 'scale', size(y), 1}); end
    function r = minus(a, b), [x, m, y, n, f] = el_dlpair(a, b); r = el_dlop(x - y, f, {m, 'scale', size(x), 1}, {n, 'scale', size(y), -1}); end
    function r = uplus(a), r = a; end
    function r = uminus(a), r = el_dlmap(a, -a.V, -1); end
    function r = times(a, b), [x, m, y, n, f] = el_dlpair(a, b); r = el_dlop(x .* y, f, {m, 'scale', size(x), y}, {n, 'scale', size(y), x}); end
    function r = rdivide(a, b), [x, m, y, n, f] = el_dlpair(a, b); r = el_dlop(x ./ y, f, {m, 'scale', size(x), 1 ./ y}, {n, 'scale', size(y), -x ./ y.^2}); end
    function r = ldivide(a, b), r = b ./ a; end
    function r = power(a, b)
      [x, m, y, n, f] = el_dlpair(a, b); v = x.^y; g = 0; h = 0;
      if m > 0, g = y .* x.^(y - 1); g(y + zeros(size(v)) == 0) = 0; end, if n > 0, h = v .* log(x); end
      r = el_dlop(v, f, {m, 'scale', size(x), g}, {n, 'scale', size(y), h});
    end
    function r = mtimes(a, b), if isscalar(a) || isscalar(b), r = a .* b; return; end, [x, m] = el_dlparts(a); [y, n] = el_dlparts(b); r = el_dlop(full(x * y), '', {m, 'left', size(x), y}, {n, 'right', size(y), x}); end
    function r = mrdivide(a, b), if ~isscalar(b), error('Eigenkleid:dlarray:notSupported', 'Matrix division of a dlarray is not supported'); end, r = a ./ b; end
    function r = mpower(a, b), el_check(isscalar(a) && isscalar(b), 'dlarray', 'only scalar powers are supported'); r = a.^b; end
    function r = transpose(a), if isvector(a.V), r = el_dlop(a.V.', '', {a.N, 'same', size(a.V)}); return; end, k = reshape(1:numel(a.V), size(a.V)); r = el_dlpick(a, k.'); end
    function r = ctranspose(a), r = conj(transpose(a)); end
    function r = permute(a, p), k = reshape(1:numel(a.V), size(a.V)); r = el_dlpick(a, permute(k, p)); end
    function r = reshape(a, varargin), r = el_dlop(reshape(a.V, varargin{:}), '', {a.N, 'same', size(a.V)}); end
    function r = repmat(a, varargin), k = reshape(1:numel(a.V), size(a.V)); r = el_dlpick(a, repmat(k, varargin{:})); if ndims(r) <= numel(a.F), r.F = a.F; end, end
    function r = squeeze(a), v = squeeze(a.V); f = a.F; if ndims(a.V) > 2, f = f(size(a.V, 1:numel(f)) ~= 1); end, if numel(f) < 2 && ndims(a.V) > 2, f = ''; end, r = el_dlop(v, f, {a.N, 'same', size(a.V)}); end
    function r = cat(d, varargin)
      n = numel(varargin); p = cell(1, n); o = p; m = zeros(1, n); f = ''; t = 0;
      for j = 1:n, [p{j}, m(j)] = el_dlparts(varargin{j}); o{j} = reshape(t + (1:numel(p{j})), size(p{j})); t = t + numel(p{j}); if isempty(f) && isa(varargin{j}, 'dlarray'), f = varargin{j}.F; end, end
      o = cat(d, o{:}); at(o(:)) = 1:numel(o); t = 0; e = cell(1, n);
      for j = 1:n, k = numel(p{j}); e{j} = {m(j), 'index', size(p{j}), (1:k)', reshape(at(t + (1:k)), [], 1)}; t = t + k; end
      r = el_dlop(cat(d, p{:}), f, e{:});
    end
    function r = horzcat(varargin), r = cat(2, varargin{:}); end
    function r = vertcat(varargin), r = cat(1, varargin{:}); end
    function r = sum(a, d)
      x = a.V; f = a.F; if nargin < 2, d = find(size(x) ~= 1, 1); if isempty(d), d = 1; end, end
      if ischar(d) || isstring(d), v = sum(x(:)); f = ''; else, v = x; for k = d(:)', v = sum(v, k); end, end
      r = el_dlop(v, f, {a.N, 'sum', size(x)});
    end
    function r = mean(a, varargin), s = sum(a, varargin{:}); r = s * (numel(s) / numel(a)); end
    function r = dot(a, b), r = sum(conj(a) .* b); end
    function r = norm(a, p), el_check(isvector(a) && (nargin < 2 || isequal(p, 2)), 'dlarray', 'only the 2-norm of a vector is supported'); r = sqrt(sum(abs(a).^2, 'all')); end
    function r = real(a), r = el_dlop(real(a.V), a.F, {a.N, 'real', size(a.V)}); end
    function r = imag(a), r = el_dlop(imag(a.V), a.F, {a.N, 'imag', size(a.V)}); end
    function r = conj(a), r = el_dlop(conj(a.V), a.F, {a.N, 'conj', size(a.V)}); end
    function r = abs(a), v = abs(a.V); g = conj(a.V) ./ v; g(v == 0) = 0; r = real(el_dlmap(a, v, g)); end
    function r = exp(a), v = exp(a.V); r = el_dlmap(a, v, v); end
    function r = log(a), r = el_dlmap(a, log(a.V), 1 ./ a.V); end
    function r = sqrt(a), v = sqrt(a.V); r = el_dlmap(a, v, 0.5 ./ v); end
    function r = sin(a), r = el_dlmap(a, sin(a.V), cos(a.V)); end
    function r = cos(a), r = el_dlmap(a, cos(a.V), -sin(a.V)); end
    function r = tan(a), v = tan(a.V); r = el_dlmap(a, v, 1 + v.^2); end
    function r = tanh(a), v = tanh(a.V); r = el_dlmap(a, v, 1 - v.^2); end
    function r = sinh(a), r = el_dlmap(a, sinh(a.V), cosh(a.V)); end
    function r = cosh(a), r = el_dlmap(a, cosh(a.V), sinh(a.V)); end
    function r = atan2(a, b), [y, m, x, n, f] = el_dlpair(a, b); q = x.^2 + y.^2; r = el_dlop(atan2(y, x), f, {m, 'scale', size(y), x ./ q}, {n, 'scale', size(x), -y ./ q}); end
    function r = eq(a, b), r = el_dlparts(a) == el_dlparts(b); end
    function r = ne(a, b), r = el_dlparts(a) ~= el_dlparts(b); end
    function r = lt(a, b), r = el_dlparts(a) < el_dlparts(b); end
    function r = gt(a, b), r = el_dlparts(a) > el_dlparts(b); end
    function r = le(a, b), r = el_dlparts(a) <= el_dlparts(b); end
    function r = ge(a, b), r = el_dlparts(a) >= el_dlparts(b); end
    function [r, k] = max(a, varargin), [r, k] = el_dlextreme(@max, @gt, a, varargin{:}); end
    function [r, k] = min(a, varargin), [r, k] = el_dlextreme(@min, @lt, a, varargin{:}); end
    function r = softmax(a, varargin)
      f = a.F; if ~isempty(varargin), el_check(numel(varargin) == 2 && strcmpi(varargin{1}, 'DataFormat'), 'softmax', 'the only option is DataFormat'); if isempty(f), f = char(varargin{2}); end, end
      c = find(f == 'C'); el_check(isscalar(c), 'softmax', 'data without labels needs the option DataFormat with one label C'); e = exp(a - max(a.V, [], c)); r = e ./ sum(e, c);
    end
  end
end
)EL";

static constexpr const char autodiffFunctions[] = R"EL(
function [v, n] = el_dlparts(a), if isa(a, 'dlarray'), [v, n] = el_dlget(a); else, v = a; n = 0; end, end
% Gives the array the labels f, which contain its own ones.
function d = el_dlexpand(d, f)
  g = d.F; p = zeros(1, numel(f)); t = numel(g); for k = 1:numel(f), j = find(g == f(k), 1); if isempty(j), t = t + 1; j = t; else, g(j) = '-'; end, p(k) = j; end
  if ~issorted(p), d = permute(d, p); end, d.F = f;
end
% Labels are in the order S, C, B, T, U; the dimensions of the data move with them.
function d = el_dllabel(d, f)
  f = char(f); if isempty(f), d.F = ''; return; end, [ok, p] = ismember(f, 'SCBTU'); el_check(all(ok), 'dlarray', 'the labels are S, C, B, T and U'); el_check(all(sum(f' == 'CBT', 1) <= 1), 'dlarray', 'the labels C, B and T can occur only once');
  if isscalar(f) && isrow(d.V), d = reshape(d, [], 1); end, el_check(ndims(d.V) <= max(numel(f), 2) && (numel(f) > 1 || size(d.V, 2) == 1), 'dlarray', 'each dimension needs a label');
  [~, p] = sort(p); if ~issorted(p), d = permute(d, p); end, d.F = f(p);
end
% max and min. The derivative goes to the selected element; at a tie of two arrays to the constant, or else to the first.
function [r, k] = el_dlextreme(f, better, a, b, d)
  if nargin > 3 && ~isempty(b)
    el_check(nargin == 4, func2str(f), 'a dimension needs an empty second argument'); [x, m, y, n, g] = el_dlpair(a, b); k = [];
    el_check(isreal(x) && isreal(y), func2str(f), 'complex values are not supported'); p = better(x, y) | isnan(y) & ~isnan(x); q = better(y, x) | isnan(x) & ~isnan(y); if m > 0 && n > 0, p = p | x == y; end
    r = el_dlop(f(x, y), g, {m, 'scale', size(x), p}, {n, 'scale', size(y), q}); return;
  end
  el_check(isa(a, 'dlarray'), func2str(f), 'the data must be a dlarray'); [x, ~, g] = el_dlget(a); el_check(isreal(x), func2str(f), 'complex values are not supported');
  if nargin < 5, d = find(size(x) ~= 1, 1); if isempty(d), d = 1; end, elseif ischar(d) || isstring(d), el_check(strcmp(d, 'all'), func2str(f), 'the option must be a dimension or all'); a = reshape(a, [], 1); x = x(:); d = 1; g = ''; end
  el_check(isnumeric(d) && isscalar(d), func2str(f), 'only one dimension is supported'); [v, k] = f(x, [], d); if isempty(v), r = dlarray(v, g, 0); return; end
  % The places of the selected elements in x.
  p = reshape(1:numel(x), size(x)); i = repmat({':'}, 1, max(ndims(x), d)); i{d} = 1; r = dlarray(el_dlpick(a, p(i{:}) + (k - 1) * prod(size(x, 1:d-1))), g);
end
function r = el_dlop(v, f, varargin), r = dlarray(v, f, el_dladd(v, varargin{:})); end

function g = el_dlpull(g, e)
  s = e{3};
  switch e{2}
    case 'scale', if ~isequal(e{4}, 1), g = g .* conj(e{4}); end, for d = find(size(g) ~= [s ones(1, ndims(g) - numel(s))]), g = sum(g, d); end
    case {'same', 'leaf'}, g = reshape(g, s);
    case 'index', if ~isempty(e{5}), g = g(e{5}); end, if isempty(g), g = zeros(s); else, g = reshape(accumarray(e{4}(:), g(:), [prod(s) 1]), s); end
    case 'left', g = g * e{4}';
    case 'right', g = e{4}' * g;
    case 'sum', g = g + zeros(s);
    case 'real', g = real(g);
    case 'imag', g = 1i * real(g);
    case 'conj', g = conj(g);
    case 'dot', g = g * conj(e{4});
    case 'second', error('Eigenkleid:dlgradient:secondDerivative', 'Second derivatives are not supported');
  end
end
function J = el_dlpush(J, e, z)
  s = e{3}; n = prod(z);
  switch e{2}
    case 'scale', if ~isequal(s, z), k = reshape(1:prod(s), s) + zeros(z); J = J(k(:), :); end, if isscalar(e{4}), if e{4} ~= 1, J = e{4} * J; end, else, g = double(e{4}) + zeros(z); J = spdiags(g(:), 0, n, n) * J; end
    case 'index', if isempty(e{5}), J = J(e{4}, :); else, J = sparse(e{5}, e{4}, 1, n, prod(s)) * J; end
    case 'left', y = sparse(double(e{4})).'; if s(1) > 1, y = kron(y, speye(s(1))); end, J = y * J;
    case 'right', x = sparse(double(e{4})); if s(2) > 1, x = kron(speye(s(2)), x); end, J = x * J;
    case 'sum', k = reshape(1:n, z) + zeros(s); J = sparse(k(:), 1:prod(s), 1, n, prod(s)) * J;
    case 'real', if ~isreal(J), J = real(J); end
    case 'imag', J = imag(J);
    case 'conj', J = conj(J);
    case 'dot', J = double(e{4}(:)).' * J;
    case 'second', error('Eigenkleid:dljacobian:secondDerivative', 'Second derivatives are not supported');
  end
end
% The dlarrays in cells, structures, tables and networks, in one order, and the same container with others in their place.
function l = el_dlleaves(c)
  l = {}; if istable(c), c = arrayfun(@(k) c.(k), 1:width(c), 'UniformOutput', false); elseif isstruct(c), c = struct2cell(c); elseif ~iscell(c), c = {c}; end
  for k = 1:numel(c), x = c{k}; if isa(x, 'dlarray'), l{end+1} = x; elseif iscell(x) || isstruct(x) || istable(x) || isa(x, 'dlnetwork'), l = [l el_dlleaves(x)]; end, end
end
function [c, l] = el_dlfill(c, l)
  if isempty(l), return; end
  if isa(c, 'dlarray'), c = l{1}; l(1) = [];
  elseif iscell(c), for k = 1:numel(c), x = c{k}; if isa(x, 'dlarray'), c{k} = l{1}; l(1) = []; elseif iscell(x) || isstruct(x) || istable(x) || isa(x, 'dlnetwork'), [c{k}, l] = el_dlfill(x, l); end, end
  elseif isstruct(c), f = fieldnames(c); [x, l] = el_dlfill(struct2cell(c), l); for k = 1:numel(c), for j = 1:numel(f), c(k).(f{j}) = x{j, k}; end, end
  elseif istable(c), for k = 1:width(c), [c.(k), l] = el_dlfill(c.(k), l); end, end
end

% The input of dlfeval that node n with m elements is a part of, and the places in it; or node n itself.
function [n, k] = el_dlorigin(name, n, m)
  e = el_dlnode(n); el_check(~isempty(e), name, 'the variable must be a traced dlarray inside dlfeval'); k = (1:m)'; first = n;
  while true
    if numel(e) > 1, n = first; k = (1:m)'; return; end, e = e{1};
    switch e{2}
      case 'leaf', return;
      case 'same'
      case 'index', if ~isempty(e{5}), n = first; k = (1:m)'; return; end, k = reshape(e{4}(k), [], 1);
      otherwise, n = first; k = (1:m)'; return;
    end
    n = e{1}; e = el_dlnode(n);
  end
end

function varargout = dlfeval(f, varargin)
  if ischar(f) || isstring(f), f = str2func(char(f)); end, a = varargin; l = el_dlleaves(a);
  el_dlnest(1); stop = onCleanup(@() el_dlnest(-1)); for j = 1:numel(l), l{j} = el_dltrace(l{j}); end, a = el_dlfill(a, l);
  varargout = cell(1, nargout); [varargout{:}] = f(a{:}); if el_dlnest(0) > 1, return; end
  l = el_dlleaves(varargout); for j = 1:numel(l), l{j} = el_dlconstant(l{j}); end, varargout = el_dlfill(varargout, l);
end
function varargout = dlgradient(y, varargin)
  k = find(cellfun(@(v) ischar(v) || isstring(v), varargin), 1); if ~isempty(k), varargin = varargin(1:k-1); end, [v, n] = el_dlparts(y);
  el_check(isa(y, 'dlarray') && isscalar(v) && isreal(v), 'dlgradient', 'the function value must be a real traced scalar'); m = max(nargout, 1); el_check(numel(varargin) >= m, 'dlgradient', 'each output needs a variable');
  c = varargin(1:m); for j = 1:m, el_check(iscell(c{j}) || isstruct(c{j}) || istable(c{j}) || isa(c{j}, 'dlarray'), 'dlgradient', 'the variable must be a traced dlarray inside dlfeval'); end
  l = el_dlleaves(c); t = zeros(1, numel(l)); q = cell(1, numel(l)); x = q; f = q;
  for j = 1:numel(l), [x{j}, k, f{j}] = el_dlget(l{j}); [t(j), q{j}] = el_dlorigin('dlgradient', k, numel(x{j})); end
  [c1, p, e, ~, t, i] = el_dlpath(t, n); A = cell(1, max([i t 1])); keep = false(size(A)); keep(t(t > 0)) = true; if i > 0, A{i} = ones(1, 'like', v); end, last = 0;
  for k = numel(e):-1:1
    if c1(k) ~= last, last = c1(k); g = A{last}; if ~keep(last), A{last} = []; end, end
    h = el_dlpull(g, e{k}); if isempty(A{p(k)}), A{p(k)} = h; else, A{p(k)} = A{p(k)} + h; end
  end
  for j = 1:numel(l)
    s = size(x{j}); if t(j) == 0 || isempty(A{t(j)}), g = zeros(s); else, g = reshape(real(A{t(j)}(q{j})), s); end, if ~islogical(x{j}), g = cast(g, class(x{j})); end
    l{j} = dlarray(g, f{j}, el_dladd(g, {n, 'second', [1 1]}));
  end
  varargout = el_dlfill(c, l);
end
function J = dljacobian(y, x, dim)
  if nargin < 3, dim = 1; end, [v, n] = el_dlparts(y); [w, t] = el_dlparts(x); el_check(isa(y, 'dlarray') && isa(x, 'dlarray') && isvector(v) && isvector(w), 'dljacobian', 'the arguments must be dlarray vectors'); el_check(isscalar(dim) && any(dim == [1 2]), 'dljacobian', 'the operating dimension must be 1 or 2');
  [t, q] = el_dlorigin('dljacobian', t, numel(w)); [c, p, e, z, t, i, m] = el_dlpath(t, n); A = cell(1, i);
  if i > 0
    A{t} = sparse(q, 1:numel(q), 1, m, numel(q)); for k = 1:numel(e), h = el_dlpush(A{p(k)}, e{k}, z{k}); if isempty(A{c(k)}), A{c(k)} = h; else, A{c(k)} = A{c(k)} + h; end, end, G = full(A{i});
  else, G = zeros(numel(v), numel(q));
  end
  J = dlarray(G, '', el_dladd(G, {n, 'second', size(v)}));
end
)EL";

// The tape of the outer dlfeval; inner calls use it too. The number of a node is not used again, so a value from an
// earlier dlfeval is a constant.
class AutodiffTape {
 public:
  struct Node {
    Array size;
    std::vector<Array> edges;
  };

  bool active() const { return m_depth > 0; }
  size_t depth() const { return m_depth; }
  void nest(int step) {
    if (step > 0) ++m_depth;
    if (step < 0 && m_depth > 0 && --m_depth == 0) {
      m_base += m_nodes.size();
      m_nodes.clear();
    }
  }
  // The index of node n, or -1 for a constant.
  std::ptrdiff_t find(double n) const {
    const double k = n - double(m_base) - 1;
    return k >= 0 && k < double(m_nodes.size()) ? std::ptrdiff_t(k) : -1;
  }
  const Node& operator[](size_t k) const { return m_nodes[k]; }
  double add(Node n) {
    m_nodes.push_back(std::move(n));
    return double(m_base + m_nodes.size());
  }
  static double parent(const Array& edge) { return edge.data<Array>()[0].data<double>()[0]; }

 private:
  size_t m_depth = 0, m_base = 0;
  std::vector<Node> m_nodes;
};

template <typename Config>
void Lib<Config>::registerTape(In& in) {
  auto s = std::make_shared<AutodiffTape>();
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f), true); };
  const auto row = [](std::vector<double> v) {
    const Eigen::Index n = Eigen::Index(v.size());
    return Array::make(ClassId::Double, {1, n}, std::move(v));
  };
  const auto sizeOf = [row](const Array& a) { return row(std::vector<double>(a.dims().begin(), a.dims().end())); };
  // el_dlnest(step): one level of dlfeval more or less; the depth
  def("el_dlnest", [s](In&, Values& a, int) {
    nargs(a, 1, 1);
    s->nest(int(num(a[0])));
    return one(number(double(s->depth())));
  });
  // el_dladd(value, edge, ...): a new node, or 0 when all operands are constants
  def("el_dladd", [s, sizeOf](In&, Values& a, int) {
    nargs(a, 1, 1000000);
    AutodiffTape::Node n;
    if (s->active())
      for (size_t k = 1; k < a.size(); ++k)
        if (s->find(s->parent(a[k])) >= 0) n.edges.push_back(a[k]);
    if (n.edges.empty()) return one(number(0));
    n.size = sizeOf(a[0]);
    return one(number(s->add(std::move(n))));
  });
  // el_dlleaf(value, edge): the node of an input
  def("el_dlleaf", [s, sizeOf](In&, Values& a, int) {
    nargs(a, 2, 2);
    return one(number(s->add({sizeOf(a[0]), {a[1]}})));
  });
  def("el_dlnode", [s](In&, Values& a, int) {
    nargs(a, 1, 1);
    const std::ptrdiff_t k = s->find(num(a[0]));
    return one(Array::cellRow(k < 0 ? std::vector<Array>() : (*s)[size_t(k)].edges));
  });
  // [child, parent, edge, size, k, i, m] = el_dlpath(t, n): the edges between the nodes t and node n in the order of
  // the tape. The nodes on these paths have new numbers from 1; k and i are those of t and n, 0 for a node that is not
  // on a path. size has the size of each child, and m is the number of elements of node t(1).
  def("el_dlpath", [s, row](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    const auto& tape = *s;
    std::vector<std::ptrdiff_t> t;
    for (Eigen::Index k = 0; k < a[0].numel(); ++k) t.push_back(tape.find(a[0].template data<double>()[size_t(k)]));
    const std::ptrdiff_t n = tape.find(num(a[1]));
    std::vector<char> from(size_t(n + 1)), to(size_t(n + 1));  // depends on a node of t; node n depends on it
    for (std::ptrdiff_t k : t)
      if (k >= 0 && k <= n) from[size_t(k)] = 1;
    for (size_t k = 0; k < from.size(); ++k)
      for (const Array& e : tape[k].edges) {
        const std::ptrdiff_t p = tape.find(tape.parent(e));
        if (p >= 0 && from[size_t(p)]) from[k] = 1;
      }
    if (n >= 0) to[size_t(n)] = from[size_t(n)];
    for (size_t k = to.size(); k-- > 0;)
      if (to[k])
        for (const Array& e : tape[k].edges) {
          const std::ptrdiff_t p = tape.find(tape.parent(e));
          if (p >= 0 && from[size_t(p)]) to[size_t(p)] = 1;
        }
    std::vector<double> name(to.size()), child, parent, k;
    std::vector<Array> edge, size;
    double count = 0;
    for (size_t j = 0; j < to.size(); ++j) {
      if (!to[j]) continue;
      name[j] = ++count;
      for (const Array& e : tape[j].edges) {
        const std::ptrdiff_t p = tape.find(tape.parent(e));
        if (p < 0 || !to[size_t(p)]) continue;
        child.push_back(count);
        parent.push_back(name[size_t(p)]);
        edge.push_back(e);
        size.push_back(tape[j].size);
      }
    }
    for (std::ptrdiff_t j : t) k.push_back(j >= 0 && j <= n ? name[size_t(j)] : 0);
    double m = 0;
    if (!t.empty() && t[0] >= 0) {
      m = 1;
      for (double d : tape[size_t(t[0])].size.template data<double>()) m *= d;
    }
    return {row(std::move(child)),
            row(std::move(parent)),
            Array::cellRow(std::move(edge)),
            Array::cellRow(std::move(size)),
            row(std::move(k)),
            number(n >= 0 ? name[size_t(n)] : 0),
            number(m)};
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryAutodiff_H
