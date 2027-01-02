// Eigenkleid: matrix functions, least squares, norm estimates, special matrices and sparse solvers in the interpreted
// language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryMatrixScript_H
#define Eigenkleid_LibraryMatrixScript_H

namespace Eigenkleid {
namespace internal {

// ---- structure, eigenvalues and matrix functions ----
static constexpr const char scriptMatrixFunctions[] = R"EL(
function varargout = bandwidth(A, type)
  el_check((isnumeric(A) || islogical(A)) && ismatrix(A), 'bandwidth', 'A must be a numeric or logical matrix'); el_check(nargin < 2 || nargout < 2, 'bandwidth', 'one bandwidth has one output');
  if nargin > 1, el_check((ischar(type) || isstring(type)) && any(strcmpi(type, {'lower', 'upper'})), 'bandwidth', 'the type must be ''lower'' or ''upper'''); end
  [i, j] = find(A); d = i(:) - j(:); b = {max([0; d]), max([0; -d])}; if nargin > 1 && strcmpi(type, 'upper'), b = b(2); end, varargout = b(1:max(nargout, 1));
end
function tf = issymmetric(a, varargin), tf = el_issym('issymmetric', a, varargin{:}); end
function tf = ishermitian(a, varargin), tf = ~ischar(a) && el_issym('ishermitian', a, varargin{:}); end
% The options are 'skew' or 'nonskew', and a tolerance relative to the norm.
function tf = el_issym(name, a, varargin)
  skew = false; tol = 0;
  for k = 1:numel(varargin)
    v = varargin{k}; if isnumeric(v), el_check(isscalar(v) && isreal(v) && v >= 0, name, 'the tolerance must be a scalar that is not negative'); tol = v;
    else, el_check((ischar(v) || isstring(v)) && any(strcmp(v, {'skew', 'nonskew'})), name, 'the option must be ''skew'' or ''nonskew'''); skew = strcmp(v, 'skew'); end
  end
  el_check(isnumeric(a) || islogical(a) || ischar(a) || strcmp(name, 'ishermitian'), name, 'the input must be numeric, logical or char'); tf = false; if ~(isnumeric(a) || islogical(a) || ischar(a)) || ndims(a) > 2 || size(a, 1) ~= size(a, 2), return; end
  if strcmp(name, 'ishermitian'), b = a'; else, b = a.'; end, if skew, b = -b; end
  if tol == 0, tf = nnz(a ~= b) == 0; else, a = double(a); tf = full(norm(a - double(b), Inf) <= tol * norm(a, Inf)); end
end
% Condition numbers of the eigenvalues: the products of the norms of the right and left eigenvectors.
function varargout = condeig(A)
  el_check(isnumeric(A) && ismatrix(A) && size(A, 1) == size(A, 2), 'condeig', 'A must be a square numeric matrix'); if isempty(A), varargout = {A, A, A}; if nargout < 2, varargout = {A}; end, return; end
  [V, D] = eig(full(A)); W = inv(V); c = sqrt(sum(abs(V).^2, 1)).' .* sqrt(sum(abs(W).^2, 2)); if nargout < 2, varargout = {c}; else, varargout = {V, D, c}; end
end
% Schur-Parlett algorithm. Ref: Davies & Higham, SIAM J. Matrix Anal. Appl. 25 (2003) 464.
% https://doi.org/10.1137/S0895479802410815
function [F, flag, out] = funm(A, fun, o, varargin)
  el_check((isnumeric(A) || islogical(A)) && ismatrix(A) && size(A, 1) == size(A, 2), 'funm', 'A must be a square numeric matrix'); el_check(isa(fun, 'function_handle') || ischar(fun) || isstring(fun), 'funm', 'the function must be a handle or a name');
  if nargin < 3 || isempty(o), o = struct(); end, p = el_funmoptions(o, size(A, 1)); if ~isfloat(A), A = double(A); end, A = full(A); n = size(A, 1); if ~isa(fun, 'function_handle'), fun = str2func(char(fun)); end
  name = regexprep(func2str(fun), '^@', ''); if strcmp(name, 'logm'), name = 'log'; end, extra = varargin; if any(strcmp(name, {'exp', 'log', 'sin', 'cos', 'sinh', 'cosh'})), g = @(x, k) el_funmderivative(name, x, k); else, g = @(x, k) fun(x, k, extra{:}); end
  flag = 0; out = struct('terms', zeros(0, 1), 'ind', {{}}, 'ord', [], 'T', A); if n == 0, F = A; return; end
  [U, T] = schur(A); if any(any(tril(T, -1))), [U, T] = schur(A, 'complex'); end
  if isempty(p.ord) && ~any(any(triu(T, 1)))
    f = reshape(g(diag(T), 0), [], 1); F = U * (f .* U'); out = struct('terms', ones(n, 1), 'ind', {{1:n}}, 'ord', [], 'T', T);
  else
    ord = p.ord; if isempty(ord), ord = el_funmclusters(diag(T).', p.tolblk); end, [U, T] = el_funmreorder(U, T, ord);
    s = sort(ord, 'descend'); e = [0 find(diff(s)) n]; m = numel(e) - 1; ind = cell(1, m); terms = zeros(1, m); F = zeros(n, 'like', T); for k = 1:m, ind{k} = e(k)+1:e(k+1); end
    for j = 1:m
      J = ind{j}; if strcmp(name, 'log') && numel(J) > 1, B = logm(T(J, J)); else, [B, terms(j), ok] = el_funmatom(T(J, J), g, p); if ~ok, flag = 1; end, end, F(J, J) = B;
      for i = j-1:-1:1  % Parlett's recurrence, block by block
        I = ind{i}; K = e(i+1)+1:e(j); R = F(I, I) * T(I, J) - T(I, J) * F(J, J) + F(I, K) * T(K, J) - T(I, K) * F(K, J); X = zeros(numel(I), numel(J), 'like', F); S = T(I, I);
        for l = 1:numel(J), X(:, l) = (S - T(J(l), J(l)) * eye(numel(I))) \ (R(:, l) + X(:, 1:l-1) * T(J(1:l-1), J(l))); end, F(I, J) = X;
      end
    end
    F = U * F * U'; out = struct('terms', terms, 'ind', {ind}, 'ord', ord, 'T', T);
  end
  if isreal(A) && ~isreal(F) && max(abs(imag(F(:)))) <= 10 * n * eps(class(F)) * norm(F, 1), F = real(F); end
  if p.display > 0, fprintf('funm: %d blocks, largest number of terms %d, exit flag %d\n', numel(out.ind), max(out.terms), flag); end
end
function p = el_funmoptions(o, n)
  el_check(isstruct(o) && isscalar(o), 'funm', 'the options must be a scalar struct'); p = struct('tolblk', 0.1, 'toltay', eps, 'maxterms', 250, 'maxsqrt', 100, 'ord', [], 'display', 0); f = fieldnames(o); positive = @(v) isnumeric(v) && isreal(v) && isscalar(v) && v > 0;
  for k = 1:numel(f)
    v = o.(f{k}); q = lower(f{k}); if isempty(v), continue; end
    switch q
      case {'tolblk', 'toltay'}, el_check(positive(v), 'funm', [f{k} ' must be a positive scalar']); p.(q) = v;
      case {'maxterms', 'maxsqrt'}, el_check(positive(v) && v == fix(v), 'funm', [f{k} ' must be a positive integer']); p.(q) = v;
      case 'ord', el_check((isnumeric(v) || islogical(v)) && isvector(v) && numel(v) == n, 'funm', 'Ord must be a vector with one number for each row of A'); p.ord = double(v(:).');
      case 'display'
        if ischar(v) || isstring(v), j = find(strcmpi(v, {'off', 'on', 'verbose'})); el_check(~isempty(j), 'funm', 'Display must be ''off'', ''on'' or ''verbose'''); p.display = j - 1;
        else, el_check(isnumeric(v) && isreal(v) && isscalar(v) && v >= 0, 'funm', 'Display must be text or a scalar that is not negative'); p.display = v; end
      otherwise, error('Eigenkleid:funm:badOption', 'funm: unknown option ''%s''', f{k});
    end
  end
end
function y = el_funmderivative(name, x, k)
  switch name
    case 'exp', y = exp(x);
    case 'log', if k == 0, y = log(x); else, y = (-1)^(k - 1) * factorial(k - 1) ./ x.^k; end
    case {'sin', 'cos'}, switch mod(k + strcmp(name, 'cos'), 4), case 0, y = sin(x); case 1, y = cos(x); case 2, y = -sin(x); otherwise, y = -cos(x); end
    otherwise, if mod(k + strcmp(name, 'cosh'), 2), y = cosh(x); else, y = sinh(x); end
  end
end
% Numbers of clusters: values with a distance up to d are in one cluster, also through other values.
function c = el_funmclusters(v, d)
  c = zeros(1, numel(v)); m = 0;
  for k = 1:numel(v)
    if c(k), continue; end, m = m + 1; todo = k; c(k) = m;
    while ~isempty(todo), j = find(c == 0 & abs(v - v(todo(1))) <= d); c(j) = m; todo = [todo(2:end) j]; end
  end
end
% Sorts the clusters of a triangular Schur form in descending order of their numbers, by rotations that swap neighbors.
% Ref: Bai & Demmel, Linear Algebra Appl. 186 (1993) 75. https://doi.org/10.1016/0024-3795(93)90286-W
function [U, T] = el_funmreorder(U, T, c)
  n = numel(c);
  for last = n-1:-1:1
    for k = 1:last
      if c(k) >= c(k+1), continue; end
      x = [T(k, k+1); T(k+1, k+1) - T(k, k)]; r = norm(x); if r > 0, x = x / r; a = T(k, k); b = T(k+1, k+1); G = [x(1) -x(2)'; x(2) x(1)']; T(:, [k k+1]) = T(:, [k k+1]) * G; T([k k+1], :) = G' * T([k k+1], :); U(:, [k k+1]) = U(:, [k k+1]) * G; T(k+1, k) = 0; T(k, k) = b; T(k+1, k+1) = a; end
      c([k k+1]) = c([k+1 k]);
    end
  end
end
% Taylor series around the mean of the eigenvalues, with the bound of the paper for the terms that are left out.
function [F, terms, ok] = el_funmatom(T, g, p)
  n = size(T, 1); ok = true; terms = 1; if n == 1, F = g(T, 0); return; end
  v = diag(T); s = mean(v); N = T - s * eye(n); F = g(s, 0) * eye(n); P = N; mu = norm((eye(n) - abs(triu(T, 1))) \ ones(n, 1), Inf); d = zeros(1, 0);
  for k = 1:p.maxterms
    old = F; F = F + g(s, k) * P; P = P * N / (k + 1); terms = k + 1; small = p.toltay * norm(F, Inf);
    if norm(F - old, Inf) <= small
      w = 0; for r = 0:n-1, w = max(w, max(abs(g(v, k + r))) / factorial(r)); end, if w * abs(mu) * norm(P, Inf) <= small, return; end
    end
  end
  ok = false;
end
% ---- systems and least squares ----
function [x, r] = linsolve(A, B, o)
  el_check(isnumeric(A) && isnumeric(B), 'linsolve', 'A and B must be numeric'); if nargin < 3, o = struct(); end, el_check(isstruct(o) && isscalar(o), 'linsolve', 'the options must be a scalar struct');
  f = fieldnames(o); known = {'LT', 'UT', 'UHESS', 'SYM', 'POSDEF', 'RECT', 'TRANSA'}; k = ismember(f, known); if ~all(k), error('Eigenkleid:linsolve:badOption', 'linsolve: unknown option ''%s''', f{find(~k, 1)}); end, on = @(n) isfield(o, n) && ~isempty(o.(n)) && logical(o.(n));
  if on('LT'), A = tril(A); elseif on('UT'), A = triu(A); end, if on('TRANSA'), A = A'; end
  if nargout > 1, w = warning('off', 'all'); restore = onCleanup(@() warning(w)); if size(A, 1) == size(A, 2), r = rcond(A); else, r = rank(A); end, end
  x = A \ B;
end
% Least squares with weights or a covariance matrix, which can be singular.
% Ref: Paige, Math. Comput. 33 (1979) 171. https://doi.org/10.1090/S0025-5718-1979-0514817-3
function [x, sx, mse, S] = lscov(A, b, V, alg)
  el_check(nargin > 1 && isnumeric(A) && isnumeric(b) && ismatrix(A) && ismatrix(b), 'lscov', 'A and B must be numeric matrices'); el_check(size(A, 1) == size(b, 1), 'lscov', 'A and B must have the same number of rows');
  A = full(A); b = full(b); [m, n] = size(A); c = size(b, 2); T = []; if nargin < 3, V = []; end, if nargin > 3, el_check(any(strcmpi(alg, {'chol', 'orth'})), 'lscov', 'the algorithm must be ''chol'' or ''orth'''); end
  if ~isempty(V)
    V = full(V);
    if isvector(V), el_check(numel(V) == m && isreal(V) && all(V(:) >= 0), 'lscov', 'the weights must be a vector with one nonnegative number for each row'); w = sqrt(V(:)); A = w .* A; b = w .* b;
    else, el_check(isequal(size(V), [m m]), 'lscov', 'the covariance must be a square matrix with one row for each row of A'); [E, D] = eig((V + V') / 2); d = diag(D); el_check(all(d >= -m * eps(max(abs(d)))), 'lscov', 'the covariance must be positive semidefinite'); k = d > m * eps(max(abs(d))); T = E(:, k) .* sqrt(d(k)).'; end
  end
  s = sqrt(sum(abs(A).^2, 1)); s(s == 0) = 1; [Q, R, e] = qr(A ./ s, 0); d = abs(diag(R)); if isempty(d), k = 0; else, k = sum(d > max(m, n) * eps(class(R)) * d(1)); end, if k < n, warning('Eigenkleid:lscov:rankDeficient', 'lscov: A has the rank %d, less than its number of columns', k); end
  Q1 = Q(:, 1:k); R = R(1:k, 1:k); e = e(1:k); x = zeros(n, c, 'like', A + b(1:min(m, 1), 1:min(c, 1)));
  if isempty(T), z = Q1' * b; res = sum(abs(b - Q1 * z).^2, 1); H = eye(k);
  else  % the smallest v with A x + T v = b
    Z = null(Q1'); K = Z' * T; v = pinv(K) * (Z' * b); if norm(K * v - Z' * b, 1) > sqrt(eps) * norm(b, 1), warning('Eigenkleid:lscov:inconsistent', 'lscov: B is not consistent with A and the covariance'); end, z = Q1' * (b - T * v); res = sum(abs(v).^2, 1); L = Q1' * T; L = L - (L * orth(K')) * orth(K')'; H = L * L'; end
  x(e, :) = (R \ z) ./ s(e).'; free = m - k; if free > 0, mse = res / free; else, mse = zeros(1, c); end
  if nargout > 1, C = zeros(n); Y = (R \ H) / R'; C(e, e) = Y ./ (s(e).' * s(e)); sx = sqrt(real(diag(C)) * mse); if nargout > 3, S = reshape(C(:) * mse, n, n, c); end, end
end
function [G, y] = planerot(x)
  el_check(isnumeric(x) && isvector(x) && numel(x) == 2, 'planerot', 'the input must be a vector with two elements'); x = x(:);
  if x(2) == 0, G = eye(2, 'like', x); else, G = [x'; -x(2) x(1)] / norm(x); end, y = G * x; if x(2) ~= 0, y(2) = 0; end
end
% Gauss-Jordan elimination with partial pivoting.
function [A, p] = rref(A, tol)
  el_check(isnumeric(A) && ismatrix(A), 'rref', 'the input must be a numeric matrix'); if ~isfloat(A), A = double(A); end, [m, n] = size(A); if nargin < 2, tol = max(m, n) * eps(class(A)) * norm(A, Inf); end, p = zeros(1, 0); i = 1;
  for j = 1:n
    if i > m, break; end, [v, k] = max(abs(A(i:m, j))); k = k + i - 1; if v <= tol, A(i:m, j) = 0; continue; end
    A([i k], j:n) = A([k i], j:n); A(i, j:n) = A(i, j:n) / A(i, j); r = [1:i-1, i+1:m]; A(r, j:n) = A(r, j:n) - A(r, j) * A(i, j:n); p(end+1) = j; i = i + 1;
  end
end
% The largest principal angle, from the sine or the cosine. Ref: Bjorck & Golub, Math. Comput. 27 (1973) 579.
% https://doi.org/10.1090/S0025-5718-1973-0348991-3
function t = subspace(A, B)
  el_check(isfloat(A) && isfloat(B) && ismatrix(A) && ismatrix(B) && size(A, 1) == size(B, 1), 'subspace', 'the inputs must be matrices with the same number of rows'); A = orth(A); B = orth(B); if size(A, 2) < size(B, 2), [A, B] = deal(B, A); end
  C = A' * B; s = norm(B - A * C); if s < 0.7, t = asin(s); else, t = acos(min(min(svd(C)), 1)); end
end
% ---- norm and condition estimates ----
% The operator as a function of a flag and a block of vectors.
function [f, n, re] = el_normop(name, A, extra)
  if isa(A, 'function_handle') || ischar(A), if ischar(A), A = str2func(A); end, f = @(t, x) A(t, x, extra{:}); n = f('dim', []); re = f('real', []); return; end
  el_check(isnumeric(A) && ismatrix(A) && size(A, 1) == size(A, 2), name, 'A must be a square matrix or a function handle'); n = size(A, 1); re = isreal(A); f = @(t, x) el_applyop(A, t, x);
end
function y = el_applyop(A, t, x), if strcmp(t, 'transp'), y = A' * x; else, y = A * x; end, end
function y = el_solveop(d, t, x), if strcmp(t, 'transp'), y = d{2} \ x; else, y = d{1} \ x; end, end
% Ref: Higham & Tisseur, SIAM J. Matrix Anal. Appl. 21 (2000) 1185. https://doi.org/10.1137/S0895479899356080
function [est, v, w, it] = normest1(A, t, X, varargin)
  el_check(nargin > 0, 'normest1', 'a matrix or a function is needed'); [f, n, re] = el_normop('normest1', A, varargin); if nargin < 2 || isempty(t), t = 2; end, if nargin < 3, X = []; end
  el_check(isnumeric(t) && isscalar(t) && t >= 1 && t == fix(t), 'normest1', 'the number of columns must be a positive integer'); el_check(isempty(X) || isequal(size(X), [n t]) || t > n && size(X, 1) == n, 'normest1', 'X0 must have one row for each row of A and one column for each test vector'); t = min(t, n);
  if n <= 4 || t == n  % exact
    Y = full(f('notransp', eye(n))); [est, j] = max([sum(abs(Y), 1), zeros(1, n == 0)]); v = zeros(n, 1); if n, v(j) = 1; end, w = zeros(n, 1); if n, w = Y(:, j); end, it = [0; 1]; return;
  end
  if isempty(X), X = [ones(n, 1), 2 * (rand(n, t - 1) < 0.5) - 1]; if t > 1, X = el_unparallel(X, zeros(n, 0), 2); end, X = X / n; end
  est = 0; old = 0; S = zeros(n, t); hist = zeros(1, 0); ind = zeros(1, t); best = 0; products = 0;
  for k = 1:6
    Y = full(f('notransp', X)); products = products + 1; [now, j] = max(sum(abs(Y), 1)); if now > old || k == 2, est = now; if k > 1, best = ind(j); end, v = X(:, j); w = Y(:, j); end
    if k > 1 && now <= old, est = old; if k == 2, v = v0; w = w0; end, break; end, old = est; v0 = v; w0 = w; if k > 5, break; end
    last = S; S = Y ./ abs(Y); S(Y == 0) = 1;
    if re, if all(any(abs(last' * S) == n, 1)), break; end, if t > 1, S = el_unparallel(S, last, 1); end, end
    Z = full(f('transp', S)); products = products + 1; h = max(abs(Z), [], 2); if k > 1 && max(h) == h(best), break; end
    [~, o] = sort(h, 'descend'); o = o.'; if t > 1 && all(ismember(o(1:t), hist)), break; end, fresh = o(~ismember(o, hist)); m = min(t, numel(fresh)); if m == 0, break; end
    ind = fresh(1:m); ind(m+1:t) = o(1:t-m); X = zeros(n, t); X(ind + n * (0:t-1)) = 1; hist = [hist ind(1:m)];
  end
  it = [k; products];
end
% Replaces columns with entries of +-1 that are parallel to an earlier one or to one of B by random ones.
function S = el_unparallel(S, B, first)
  n = size(S, 1); for j = first:size(S, 2), for r = 1:20, if any(abs(S(:, j)' * [S(:, 1:j-1) B]) == n), S(:, j) = 2 * (rand(n, 1) < 0.5) - 1; else, break; end, end, end
end
function [c, v] = condest(A, varargin)
  el_check(nargin > 0, 'condest', 'a matrix or a function is needed'); op = isa(A, 'function_handle'); a = varargin; g = []; if ~isempty(a) && isa(a{1}, 'function_handle'), g = a{1}; a(1) = []; end, t = []; if ~isempty(a), t = a{1}; a(1) = []; end, if isempty(t), t = 5; end
  el_check(op || isnumeric(A) && ismatrix(A) && size(A, 1) == size(A, 2), 'condest', 'A must be a square matrix or a function handle'); el_check(~op || ~isempty(g), 'condest', 'a function for A needs a function for its inverse');
  if ~isempty(g), c = normest1(A, t, [], a{:}); [e, ~, w] = normest1(g, t, [], a{:}); c = c * e; v = w / norm(w, 1); return; end
  el_check(isempty(a), 'condest', 'too many inputs'); if isempty(A), c = 0; v = []; return; end, [L, U, P] = lu(A); if any(diag(U) == 0), c = Inf; v = []; return; end
  if size(A, 1) <= 100 && ~issparse(A), s = warning('off', 'all'); restore = onCleanup(@() warning(s)); X = U \ (L \ P); [e, j] = max(sum(abs(X), 1)); w = X(:, j);
  else, d = {decomposition(A, 'CheckCondition', false), decomposition(A', 'CheckCondition', false)}; [e, ~, w] = normest1(@(q, x) el_condop(d, size(A, 1), isreal(A), q, x), t); end
  c = full(norm(A, 1)) * e; v = w / norm(w, 1);
end
function y = el_condop(d, n, re, q, x), switch q, case 'dim', y = n; case 'real', y = re; otherwise, y = el_solveop(d, q, x); end, end
function c = tensorprod(a, b, varargin)
  el_check(nargin > 1 && isfloat(a) && isfloat(b), 'tensorprod', 'the inputs must be single or double'); v = varargin; na = [];
  if numel(v) > 1 && (ischar(v{end-1}) || isstring(v{end-1})) && strcmpi(v{end-1}, 'NumDimensionsA'), na = v{end}; v(end-1:end) = []; el_check(isnumeric(na) && isscalar(na) && na >= 1 && na == fix(na), 'tensorprod', 'NumDimensionsA must be a positive integer'); end
  el_check(numel(v) < 3, 'tensorprod', 'too many inputs'); da = []; db = []; if ~isempty(v), da = v{1}; db = da; end, if numel(v) > 1, db = v{2}; end
  if ischar(da) || isstring(da), el_check(strcmp(da, 'all') && numel(v) < 2, 'tensorprod', 'invalid option'); da = 1:max(ndims(a), ndims(b)); db = da; end
  positive = @(d) isnumeric(d) && isreal(d) && ismatrix(d) && all(d(:) >= 1 & d(:) == fix(d(:))) && numel(unique(d)) == numel(d); el_check(positive(da) && positive(db) && numel(da) == numel(db), 'tensorprod', 'the dimensions must be different positive integers, as many for A as for B');
  da = reshape(double(da), 1, []); db = reshape(double(db), 1, []); if isempty(na), na = max([ndims(a) da]); end, el_check(na >= max([1 da find(size(a) ~= 1, 1, 'last')]), 'tensorprod', 'NumDimensionsA is too small'); nb = max([ndims(b) db]);
  sa = arrayfun(@(k) size(a, k), 1:na); sb = arrayfun(@(k) size(b, k), 1:nb); fa = setdiff(1:na, da); fb = setdiff(1:nb, db); if ~isequal(sa(da), sb(db)), error('Eigenkleid:tensorprod:sizeMismatch', 'tensorprod: the contracted dimensions must match'); end
  m = prod(sa(da)); if na > 1, a = permute(a, [fa da]); end, a = reshape(a, prod(sa(fa)), m); b = reshape(permute(b, [db fb]), m, prod(sb(fb))); c = reshape(full(a) * full(b), [sa(fa) sb(fb) 1 1]);
end
)EL";

// ---- special matrices, sparse matrices and solvers ----
static constexpr const char scriptSpecialMatrices[] = R"EL(
function n = el_order(name, n), el_check(isnumeric(n) && isscalar(n) && isreal(n) && n >= 0 && n == fix(n), name, 'the order must be a nonnegative integer'); n = double(n); end
function P = pascal(n, t)
  if nargin < 2, t = 0; end, el_check(isnumeric(n) && isscalar(n) && isnumeric(t) && isscalar(t), 'pascal', 'the inputs must be scalars'); el_check(any(t == [-1 0 1 2]), 'pascal', 'the type must be -1, 0, 1 or 2'); n = el_order('pascal', n);
  P = zeros(n); if n == 0, return; end, P(:, 1) = 1; for j = 2:n, for i = j:n, P(i, j) = P(i-1, j) + P(i-1, j-1); end, end
  switch t
    case 0, P = P * P';
    case 1, P(:, 2:2:n) = -P(:, 2:2:n);
    case 2, P(:, 2:2:n) = -P(:, 2:2:n); P = rot90(P, 3); if mod(n, 2) == 0, P = -P; end
  end
end
function V = vander(c, n)
  el_check(isvector(c) && isnumeric(c), 'vander', 'the input must be a numeric vector'); if nargin < 2, n = numel(c); end, el_check(isnumeric(n) && isscalar(n) && n >= 1 && n == fix(n), 'vander', 'the number of columns must be a positive integer');
  V = ones(numel(c), n, 'like', c); for j = n-1:-1:1, V(:, j) = V(:, j+1) .* c(:); end
end
function W = wilkinson(n), n = el_order('wilkinson', n); W = diag(abs((1-n)/2:(n-1)/2)) + diag(ones(1, max(n - 1, 0)), 1) + diag(ones(1, max(n - 1, 0)), -1); if n < 2, W = zeros(n); end, end
% The exact inverse from products of binomial coefficients. Ref: Choi, Am. Math. Mon. 90 (1983) 301.
% https://doi.org/10.1080/00029890.1983.11971218
function H = invhilb(n, c)
  if nargin < 2, c = 'double'; end, n = el_order('invhilb', n); p = zeros(n, 1); if n, p(1) = n; end, for k = 2:n, p(k) = -p(k-1) * (n - k + 1) * (n + k - 1) / (k - 1)^2; end, H = cast((p * p') ./ ((1:n)' + (0:n-1)), c);
end
% Ref: Paley, J. Math. Phys. 12 (1933) 311. https://doi.org/10.1002/sapm1933121311
function H = hadamard(n)
  n = el_order('hadamard', n); f = [1 12 20 28]; k = find(n >= f & mod(n, f) == 0 & 2.^nextpow2(n ./ f) == n ./ f, 1); el_check(~isempty(k), 'hadamard', 'n must be 2^k times 1, 12, 20 or 28');
  switch f(k), case 1, H = 1; case 12, H = el_paley(11); case 20, H = el_paley(19); case 28, H = el_paley(13); end, for j = 1:log2(n / f(k)), H = [H H; H -H]; end
end
% The construction from the quadratic residues of a prime q: order q + 1 for q = 3 mod 4, and 2 (q + 1) for q = 1 mod 4.
function H = el_paley(q)
  s = -ones(1, q); s(mod((1:q-1).^2, q) + 1) = 1; s(1) = 0; Q = s(mod((0:q-1)' - (0:q-1), q) + 1);
  if mod(q, 4) == 3, H = [1 ones(1, q); ones(q, 1) Q - eye(q)]; else, C = [0 ones(1, q); ones(q, 1) Q]; H = kron(C, [1 1; 1 -1]) + kron(eye(q + 1), [1 -1; -1 -1]); H = H .* H(1, :); H = H .* H(:, 1); end
end
% Ref: Rosser et al., J. Res. Natl. Bur. Stand. 47 (1951) 291. https://doi.org/10.6028/jres.047.037
function R = rosser()
  R = [611 196 -192 407 -8 -52 -49 29; 196 899 113 -192 -71 -43 -8 -44; -192 113 899 196 61 49 8 52; 407 -192 196 611 8 44 59 -23; -8 -71 61 8 411 -599 208 208; -52 -43 49 44 -599 411 208 208; -49 -8 8 59 208 208 99 -911; 29 -44 52 -23 208 208 -911 99];
end
% ---- sparse matrices ----
function p = colperm(S), el_check((isnumeric(S) || islogical(S)) && ismatrix(S), 'colperm', 'the input must be a matrix'); [~, p] = sort(full(sum(S ~= 0, 1))); end
function S = sprandsym(n, d, varargin)
  el_check(isempty(varargin), 'sprandsym', 'a condition number is not supported');
  if nargin == 1, el_check(isnumeric(n) && ismatrix(n) && size(n, 1) == size(n, 2), 'sprandsym', 'the input must be a square matrix'); [i, j] = find(tril(n)); m = size(n, 1);
  else
    m = el_order('sprandsym', n); el_check(isnumeric(d) && isscalar(d) && isreal(d) && d >= 0 && d <= 1, 'sprandsym', 'the density must be a number from 0 to 1'); k = round(d * m^2); pairs = m * (m - 1) / 2; onDiag = min(sum(rand(m, 1) < d), k); onDiag = onDiag + mod(k - onDiag, 2); if onDiag > m, onDiag = onDiag - 2; end, onDiag = max(onDiag, k - 2 * pairs);
    i = reshape(randperm(m, onDiag), [], 1); j = i; q = reshape(randperm(pairs, (k - onDiag) / 2), [], 1);  % position q in the strict lower triangle, by rows
    r = ceil((1 + sqrt(1 + 8 * q)) / 2); r = r - ((r - 1) .* (r - 2) / 2 >= q); r = r + (r .* (r - 1) / 2 < q); i = [i; r]; j = [j; q - (r - 1) .* (r - 2) / 2];
  end
  v = randn(numel(i), 1); o = i ~= j; S = sparse([i(:); j(o)], [j(:); i(o)], [v; v(o)], m, m);
end
% Ref: Freund & Nachtigal, Numer. Math. 60 (1991) 315. https://doi.org/10.1007/BF01385726
% The form without look-ahead is in Barrett et al., Templates (1994) Fig. 2.8. https://doi.org/10.1137/1.9781611971538
function varargout = qmr(A, b, varargin)
  s = el_ksetup('qmr', true, A, b, varargin{:}); x = s.x; best = x; at = 0; low = s.resvec(1); stag = 0;
  if ~s.done
    r = s.r; y = s.M(r); z = r; rho = norm(y); xi = norm(z); v = r; w = r; g = 1; eta = -1; th = 0; ep = 1; d = 0; q = 0; ss = 0; p = 0;
    for k = 1:s.maxit
      if ~all(isfinite(y)), s.flag = 2; break; end, if rho == 0 || xi == 0, s.flag = 4; break; end
      v = v / rho; y = y / rho; w = w / xi; z = z / xi; de = z' * y; if de == 0 || ~isfinite(de), s.flag = 4; break; end
      yt = y; zt = s.Mt(z); if ~all(isfinite(zt)), s.flag = 2; break; end
      if k == 1, p = yt; q = zt; else, p = yt - (xi * de / ep) * p; q = zt - (rho * conj(de / ep)) * q; end
      pt = s.A(p); ep = q' * pt; be = ep / de; if ep == 0 || ~isfinite(ep) || be == 0, s.flag = 4; break; end
      v = pt - be * v; y = s.M(v); old = rho; rho = norm(y); w = s.At(q) - conj(be) * w; z = w; xi = norm(z);
      tp = th; gp = g; th = rho / (gp * abs(be)); g = 1 / sqrt(1 + th^2); eta = -eta * old * g^2 / (be * gp^2);
      if k == 1, d = eta * p; ss = eta * pt; else, d = eta * p + (tp * g)^2 * d; ss = eta * pt + (tp * g)^2 * ss; end
      if norm(d) < eps * norm(x), stag = stag + 1; else, stag = 0; end, x = x + d; r = r - ss; nr = norm(r); if nr <= s.tol * s.nb, nr = norm(s.b - s.A(x)); end, s.resvec(end+1) = nr;
      if nr <= s.tol * s.nb, s.flag = 0; s.iter = k; s.relres = nr / s.nb; break; end, if nr < low, low = nr; best = x; at = k; end, if stag >= 3, s.flag = 3; break; end
    end
  end
  [varargout{1:max(nargout, 1)}] = el_kfinish(s, x, best, at, nargout);
end
% Each iteration has two steps, and the residual is checked after both; iter counts the full iterations.
% Ref: Freund, SIAM J. Sci. Comput. 14 (1993) 470. https://doi.org/10.1137/0914029
function varargout = tfqmr(A, b, varargin)
  s = el_ksetup('tfqmr', false, A, b, varargin{:}); x = s.x; best = x; at = 0; low = s.resvec(1); stag = 0;
  if ~s.done
    r = s.r; w = r; u = r; rt = r; d = 0; mu = s.M(u); v = s.A(mu); au = v; tau = norm(r); th = 0; eta = 0; rho = rt' * r; if ~all(isfinite(mu)), s.flag = 2; s.maxit = 0; end
    for k = 1:s.maxit
      sigma = rt' * v; if sigma == 0 || rho == 0 || ~isfinite(sigma), s.flag = 4; break; end, alpha = rho / sigma; un = u - alpha * v; stop = false;
      for m = 1:2
        if m == 2, u = un; mu = s.M(u); if ~all(isfinite(mu)), s.flag = 2; stop = true; break; end, au = s.A(mu); end
        w = w - alpha * au; d = mu + (th^2 * eta / alpha) * d; th = norm(w) / tau; c = 1 / sqrt(1 + th^2); tau = tau * th * c; eta = c^2 * alpha; if norm(eta * d) < eps * norm(x), stag = stag + 1; else, stag = 0; end, x = x + eta * d;
        nr = norm(s.b - s.A(x)); s.resvec(end+1) = nr; if nr <= s.tol * s.nb, s.flag = 0; s.iter = k - 2 + m; s.relres = nr / s.nb; stop = true; break; end, if nr < low, low = nr; best = x; at = k - 2 + m; end, if tau == 0, break; end
      end
      if stop, break; end, if stag >= 3, s.flag = 3; break; end
      old = rho; rho = rt' * w; beta = rho / old; u = w + beta * u; mu = s.M(u); if ~all(isfinite(mu)), s.flag = 2; break; end, o = au; au = s.A(mu); v = au + beta * (o + beta * v);
    end
  end
  [varargout{1:max(nargout, 1)}] = el_kfinish(s, x, best, at, nargout);
end
% ---- trees ----
% Leaves have the positions 1, 2, ... in postorder, a parent is in the middle of its children.
function [x, y, h, s] = treelayout(p, post)
  el_check(isnumeric(p) && isvector(p) && all(p >= 0 & p == fix(p) & p <= numel(p)), 'treelayout', 'the tree must be a vector of parents'); p = double(p(:).'); n = numel(p); kids = cell(1, n + 1); if nargin < 2, order = n:-1:1; else, order = flip(post(:).'); end, for k = order, kids{p(k) + 1}(end+1) = k; end
  depth = -ones(1, n); x = zeros(1, n); leaf = 0; done = zeros(1, 0); todo = flip(kids{1}); depth(todo) = 0;
  while ~isempty(todo), k = todo(end); todo(end) = []; done(end+1) = k; c = kids{k + 1}; depth(c) = depth(k) + 1; if isempty(c), leaf = leaf + 1; x(k) = leaf; end, todo = [todo flip(c)]; end
  el_check(numel(done) == n, 'treelayout', 'the parents do not form a tree or a forest'); for k = flip(done), c = kids{k + 1}; if ~isempty(c), x(k) = (min(x(c)) + max(x(c))) / 2; end, end
  h = max([depth 0]); y = h - depth + 1; k = kids{1}; s = 0; while numel(k) == 1, s = s + 1; k = kids{k + 1}; end, if n == 0, h = 0; end
end
function treeplot(p, node, edge)
  el_check(isnumeric(p) && isrow(p) && all(p >= 0 & p <= numel(p) & p == fix(p)), 'treeplot', 'the tree must be a row vector of parents'); if nargin < 2, node = 'ko'; end, if nargin < 3, edge = 'r'; end, [x, y] = treelayout(p); k = find(p); n = nan(1, numel(k)); X = [x(k); x(p(k)); n]; Y = [y(k); y(p(k)); n]; plot(X(:), Y(:), edge, x, y, node);
end
function etreeplot(A, varargin)
  el_check(nargin > 0 && nargin < 4, 'etreeplot', 'one to three inputs are needed'); el_check(ismatrix(A) && size(A, 1) == size(A, 2), 'etreeplot', 'the matrix must be square'); if ~issymmetric(A), A = A + A'; end, treeplot(etree(sparse(A)), varargin{:});
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryMatrixScript_H
