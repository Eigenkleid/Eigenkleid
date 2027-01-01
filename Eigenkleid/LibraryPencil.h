// Eigenkleid: Hessenberg and generalized Schur forms, generalized singular values, matrix equations, updates of
// Cholesky factors, orderings of sparse matrices, and convolution.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryPencil_H
#define Eigenkleid_LibraryPencil_H

#include <optional>

#include "ComplexQz.h"
#include "LibraryMatrix.h"
#include "Random.h"

namespace Eigenkleid {
namespace internal {

// ---- generalized Schur form ----
static constexpr const char pencilSchur[] = R"EL(
function el_square(a, name, what), el_check(isfloat(a) && ismatrix(a) && size(a, 1) == size(a, 2), name, [what ' must be a square single or double matrix']); end
% [AA, BB, Q, Z, V, W] = qz(A, B, mode) with Q * A * Z = AA and Q * B * Z = BB.
% Ref: Moler & Stewart, SIAM J. Numer. Anal. 10 (1973) 241.
% https://doi.org/10.1137/0710024
function [AA, BB, Q, Z, V, W] = qz(A, B, mode)
  el_check(nargin >= 2, 'qz', 'two matrices are needed'); if nargin < 3, mode = 'complex'; end
  el_check((ischar(mode) || isstring(mode)) && any(strcmp(mode, {'real', 'complex'})), 'qz', 'the mode must be ''real'' or ''complex'''); A = full(A); B = full(B);
  el_square(A, 'qz', 'A'); el_square(B, 'qz', 'B'); el_check(isequal(size(A), size(B)), 'qz', 'A and B must have the same size'); el_check(all(isfinite(A(:))) && all(isfinite(B(:))), 'qz', 'the matrices must be finite');
  if ~isreal(A) || ~isreal(B), mode = 'complex'; end, n = size(A, 1); if nargout < 3, [AA, BB] = el_qz(A, B); Q = eye(n); Z = Q; else, [AA, BB, Q, Z] = el_qz(A, B); end, k = 1;
  while k < n
    if AA(k+1, k) == 0, k = k + 1; continue; end
    e = ordeig(AA(k:k+1, k:k+1), BB(k:k+1, k:k+1));
    if isreal(e)  % a block with real eigenvalues becomes triangular
      if isfinite(e(1)), M = AA(k:k+1, k:k+1) - e(1) * BB(k:k+1, k:k+1); else, M = BB(k:k+1, k:k+1); end, [~, ~, z] = svd(M); z = z(:, 2); y = [AA(k:k+1, k:k+1) * z, BB(k:k+1, k:k+1) * z]; if norm(y(:, 1)) > norm(y(:, 2)), y = y(:, 1); else, y = y(:, 2); end
      [AA, BB, Q, Z] = el_qzturn(AA, BB, Q, Z, k:k+1, [y / norm(y) null(y')], [z null(z')]); AA(k+1, k) = 0; BB(k+1, k) = 0;
    end
    k = k + 2;
  end
  blocks = n > 1 && any(diag(AA, -1)); pair = false(1, n);
  if blocks && strcmp(mode, 'complex'), [AA, BB, q, z] = el_qz(complex(AA), complex(BB)); Q = q * Q; Z = Z * z; end
  if nargout < 5, return; end, S = AA; T = BB; q = Q; z = Z;
  if blocks && strcmp(mode, 'real'), pair(1:n-1) = diag(AA, -1) ~= 0; [S, T, q, z] = el_qz(complex(AA), complex(BB)); q = q * Q; z = Z * z; end
  V = zeros(n, 'like', S(:, []) ); W = V; if ~isreal(S), V = complex(V); W = V; end, tiny = eps(class(S)) * (norm(S, 1) + norm(T, 1)) + realmin(class(S));
  [X, Y] = el_pencilvectors(S, T, tiny); V = z * X; W = q' * Y;
  for k = 1:n, V(:, k) = V(:, k) / max(abs(real(V(:, k))) + abs(imag(V(:, k)))); W(:, k) = W(:, k) / max(abs(real(W(:, k))) + abs(imag(W(:, k)))); end
  if any(pair)  % the vectors of real eigenvalues, up to a factor, are real
    for k = find(~pair & ~[false pair(1:n-1)]), [~, j] = max(abs(V(:, k))); V(:, k) = V(:, k) * (abs(V(j, k)) / V(j, k)); [~, j] = max(abs(W(:, k))); W(:, k) = W(:, k) * (abs(W(j, k)) / W(j, k)); end
  end
  for k = find(pair), if imag(S(k, k) / T(k, k)) < 0, V(:, k) = conj(V(:, k)); W(:, k) = conj(W(:, k)); end, V(:, k:k+1) = [real(V(:, k)) imag(V(:, k))]; W(:, k:k+1) = [real(W(:, k)) imag(W(:, k))]; end, if strcmp(mode, 'real'), V = real(V); W = real(W); end
end
% Multiplies the rows i with u' and the columns i with v.
function [A, B, Q, Z] = el_qzturn(A, B, Q, Z, i, u, v)
  A(i, :) = u' * A(i, :); B(i, :) = u' * B(i, :); Q(i, :) = u' * Q(i, :); A(:, i) = A(:, i) * v; B(:, i) = B(:, i) * v; Z(:, i) = Z(:, i) * v;
end
% Eigenvalues of a quasi-triangular matrix or pair in the order of the diagonal.
function e = ordeig(A, B)
  el_square(A, 'ordeig', 'A'); n = size(A, 1); if nargin < 2, B = eye(n); end, el_square(B, 'ordeig', 'B'); el_check(size(B, 1) == n, 'ordeig', 'A and B must have the same size'); el_check(~any(any(tril(A, -2))) && ~any(any(tril(B, -2))), 'ordeig', 'the matrices must be quasi-triangular'); el_check(isreal(A) && isreal(B) || istriu(A) && istriu(B), 'ordeig', 'complex matrices must be upper triangular');
  e = diag(A) ./ diag(B); s = diag(A, -1); k = 1;
  while k < n
    if s(k) == 0, k = k + 1; continue; end
    p = A(k:k+1, k:k+1); q = B(k:k+1, k:k+1); a = q(1, 1) * q(2, 2) - q(1, 2) * q(2, 1); b = (p(1, 1) * q(2, 2) + p(2, 2) * q(1, 1) - p(1, 2) * q(2, 1) - p(2, 1) * q(1, 2)) / 2; c = p(1, 1) * p(2, 2) - p(1, 2) * p(2, 1); d = b ^ 2 - a * c;
    if isreal(d) && d < 0, r = complex(b / a, sqrt(-d) / abs(a)); e(k) = r; e(k+1) = conj(r); else, d = sqrt(d); if real(conj(b) * d) < 0, d = -d; end, d = b + d; if d == 0, e(k:k+1) = 0; else, e(k) = d / a; e(k+1) = c / d; end, end
    k = k + 2;
  end
end
% Moves the selected eigenvalues to the start with exchanges of neighbours.
% Ref: Kagstrom, in Linear Algebra for Large Scale and Real-Time Applications (1993) 195.
% https://doi.org/10.1007/978-94-015-8196-7_11
function [A, B, Q, Z] = ordqz(A, B, Q, Z, select)
  el_check(nargin == 5, 'ordqz', 'four matrices and a selection are needed'); if isempty(A) && isempty(B), return; end
  el_square(A, 'ordqz', 'A'); n = size(A, 1); el_check(isequal(size(B), [n n]) && isequal(size(Q), [n n]) && isequal(size(Z), [n n]), 'ordqz', 'the matrices must have the same size');
  s = n > 1 && any(diag(A, -1)); el_check(~s || isreal(A) && isreal(B) && isreal(Q) && isreal(Z), 'ordqz', 'complex matrices must be triangular');
  if ischar(select) || isstring(select)
    e = ordeig(A, B);
    switch char(select), case {'S', 'udi'}, select = abs(e) < 1; case {'B', 'udo'}, select = abs(e) >= 1; case {'-', 'lhp'}, select = real(e) < 0; case {'+', 'rhp'}, select = real(e) >= 0;
      otherwise, error('Eigenkleid:ordqz:badKeyword', 'ordqz: unknown keyword ''%s''', char(select)); end
  else
    el_check(isnumeric(select) || islogical(select), 'ordqz', 'the selection must be a keyword or a logical vector'); el_check(isvector(select), 'ordqz', 'the selection must be a vector'); el_check(numel(select) == n, 'ordqz', 'the selection has the wrong number of elements'); select = select(:) ~= 0;
  end
  k = 1; first = []; len = []; while k <= n, w = 1 + (k < n && A(min(k+1, n), k) ~= 0); first(end+1) = k; len(end+1) = w; k = k + w; end
  pick = false(1, numel(len)); for j = 1:numel(len), pick(j) = any(select(first(j):first(j)+len(j)-1)); end, at = 0;
  for j = find(pick)
    at = at + 1;
    for m = j-1:-1:at
      i = sum(len(1:m-1)); p = len(m); q = len(m+1); [A, B, Q, Z] = el_qzswap(A, B, Q, Z, i, p, q); len([m m+1]) = [q p];
    end
  end
end
% Exchanges the diagonal block of size p after row i with the next one, of size q.
function [A, B, Q, Z] = el_qzswap(A, B, Q, Z, i, p, q)
  a = i+1:i+p; b = i+p+1:i+p+q; r = [a b]; Ip = eye(p); Iq = eye(q);  % A11 * R - L * A22 = A12 and B11 * R - L * B22 = B12
  x = [kron(Iq, A(a, a)), -kron(A(b, b).', Ip); kron(Iq, B(a, a)), -kron(B(b, b).', Ip)] \ [reshape(A(a, b), [], 1); reshape(B(a, b), [], 1)];
  [v, ~] = qr([-reshape(x(1:p*q), p, q); Iq]); [u, ~] = qr([-reshape(x(p*q+1:end), p, q); Iq]); [A, B, Q, Z] = el_qzturn(A, B, Q, Z, r, u, v); c = i+1:i+q; d = i+q+1:i+p+q; A(d, c) = 0; B(d, c) = 0;
  for e = {c, d}, k = e{1}; if numel(k) == 2, [t, ~] = qr(B(k, k)); [A, B, Q, Z] = el_qzturn(A, B, Q, Z, k, t, eye(2)); B(k(2), k(1)) = 0; end, end
end
% Adds orthonormal columns, up to n.
function U = el_orthopad(U, n)
  k = size(U, 2); if k < n, [Q, ~] = qr([U zeros(size(U, 1), n - k)], 0); U = [U Q(:, k+1:n)]; end
end
% A = U * C * X', B = V * S * X' and C' * C + S' * S = I, with increasing singular values.
% Ref: Paige & Saunders, SIAM J. Numer. Anal. 18 (1981) 398.
% https://doi.org/10.1137/0718026
function [U, V, X, C, S] = gsvd(A, B, econ)
  el_check(nargin >= 2, 'gsvd', 'two matrices are needed'); if nargin < 3, econ = false; elseif ~islogical(econ), el_check((ischar(econ) || isstring(econ)) && strcmp(econ, 'econ') || isnumeric(econ) && isscalar(econ) && econ == 0, 'gsvd', 'the option must be 0 or ''econ'''); econ = true; end
  el_check(isfloat(A) && ismatrix(A) && isfloat(B) && ismatrix(B), 'gsvd', 'A and B must be real or complex matrices'); el_check(~isempty(A) && ~isempty(B), 'gsvd', 'A and B must not be empty'); el_check(size(A, 2) == size(B, 2), 'gsvd', 'A and B must have the same number of columns');
  A = full(A); B = full(B); el_check(all(isfinite(A(:))) && all(isfinite(B(:))), 'gsvd', 'the matrices must not have Inf or NaN'); if isa(A, 'single') || isa(B, 'single')
    if nargout < 2, U = single(gsvd(double(A), double(B), econ)); return; end, [U, V, X, C, S] = gsvd(double(A), double(B), econ); U = single(U); V = single(V); X = single(X); C = single(C); S = single(S); return;
  end
  [m, n] = size(A); p = size(B, 1);
  if p >= n && ~econ  % B with full rank: the singular values of A / R, where B = Q * R, keep their relative accuracy
    [Q, R] = qr(B); R = R(1:n, :);
    if cond(R) < 1e3
      if nargout < 2, s = svd(A / R); s(s < 4 * eps * max(s)) = 0; U = [zeros(n - numel(s), 1); s(end:-1:1)]; return; end
      [U, D, W] = svd(A / R); k = min(m, n); s = zeros(1, n); s(n-k+1:n) = D((k-1)*(size(D, 1)+1)+1:-size(D, 1)-1:1); s(s < 4 * eps * max(s)) = 0; U(:, 1:k) = U(:, k:-1:1); W = W(:, n:-1:1); h = hypot(1, s); V = Q; V(:, 1:n) = Q(:, 1:n) * W;
      X = (h.' .* (W' * R))'; C = zeros(m, n); S = zeros(p, n); for i = 1:n, S(i, i) = 1 / h(i); end, for i = 1:k, C(i, n-k+i) = s(n-k+i) / h(n-k+i); end, return;
    end
  end
  fa = max(abs(A(:))); fb = max(abs(B(:))); if fa == 0, fa = 1; end, if fb == 0, fb = 1; end, small = econ || nargout < 2;
  [Q, R, e] = qr([A / fa; B / fb], 0); d = abs(R(1:size(R, 1)+1:size(R, 1)*min(size(R)))); r = sum(d > max(m + p, n) * eps(class(A)) * max([d(:); 0])); Q = Q(:, 1:r); X = zeros(n, r, 'like', R); X(e, :) = R(1:r, :)';
  if r == 0, k = [m p]; if small, k = [min(m, n) min(p, n)]; end, U = eye(m, k(1), class(A)); V = eye(p, k(2), class(A)); C = zeros(k(1), 0, class(A)); S = zeros(k(2), 0, class(A)); if nargout < 2, U = zeros(0, 1, class(A)); end, return; end
  if small, [V, S, G] = svd(Q(m+1:end, :), 'econ'); if p < r, [G, ~] = qr(G); [~, k] = max(abs(Q(m+1:end, :) * G), [], 1); end, else, [V, S, G] = svd(Q(m+1:end, :)); end
  k = min(p, r); s = zeros(1, r, class(A)); T = Q(m+1:end, :) * G; g = sum(conj(V(:, 1:k)) .* T(:, 1:k), 1); s(1:k) = abs(g); g(g == 0) = 1; V(:, 1:k) = V(:, 1:k) .* (g ./ abs(g));
  T = Q(1:m, :) * G; T = T(:, r:-1:1); if small, [U, R] = qr(T, 0); else, [U, R] = qr(T); end, k = min(m, r); g = R(1:size(R, 1)+1:size(R, 1)*k); c = zeros(1, r, class(A)); c(r:-1:r-k+1) = abs(g); g(g == 0) = 1; U(:, 1:k) = U(:, 1:k) .* (g ./ abs(g)); U(:, 1:k) = U(:, k:-1:1); c(c < 4 * eps) = 0; s(s < 4 * eps) = 0;
  f = max(fa, fb); a = c * (fa / f); b = s * (fb / f); w = hypot(a, b); w(w == 0) = 1; if nargout < 2, U = ((c ./ s) * (fa / fb)).'; return; end
  if econ, U = el_orthopad(U, min(m, n)); V = el_orthopad(V, min(p, n)); end, X = X * G; a = a ./ w; b = b ./ w; X = X .* (w * f); C = zeros(size(U, 2), r, class(A)); for i = 1:k, C(i, r-k+i) = a(r-k+i); end, S = zeros(size(V, 2), r, class(A)); for i = 1:min(size(V, 2), r), S(i, i) = b(i); end
  T = A' * (U * C) + B' * (V * S);   % C' * C + S' * S = I; taken where it makes both residuals smaller
  if norm(U * C * T' - A, 1) <= norm(U * C * X' - A, 1) && norm(V * S * T' - B, 1) <= norm(V * S * X' - B, 1), X = T; end
end
)EL";

// ---- matrix equations and updates ----
static constexpr const char pencilUpdate[] = R"EL(
% Solves A * X + X * B = C. Ref: Bartels & Stewart, Commun. ACM 15 (1972) 820.
% https://doi.org/10.1145/361573.361582
function X = sylvester(A, B, C)
  el_check(nargin == 3, 'sylvester', 'three matrices are needed'); el_square(A, 'sylvester', 'A'); el_square(B, 'sylvester', 'B'); el_check(isfloat(C) && isequal(size(C), [size(A, 1) size(B, 1)]), 'sylvester', 'the sizes of the matrices do not agree');
  [U, S] = schur(full(A), 'complex'); [V, T] = schur(full(B), 'complex'); F = U' * C * V; Y = complex(zeros(size(F), 'like', F)); I = eye(size(A, 1));
  for k = 1:size(B, 1), Y(:, k) = (S + T(k, k) * I) \ (F(:, k) - Y(:, 1:k-1) * T(1:k-1, k)); end, X = U * Y * V'; if isreal(A) && isreal(B) && isreal(C), X = real(X); end
end
function [U, T] = rsf2csf(U, T)
  el_square(U, 'rsf2csf', 'U'); el_square(T, 'rsf2csf', 'T'); el_check(isequal(size(U), size(T)), 'rsf2csf', 'U and T must have the same size'); if size(T, 1) < 2 || ~any(diag(T, -1)), return; end, [q, T] = schur(T, 'complex'); U = U * q;
end
% The factor of R' * R + x * x', or of R' * R - x * x' with '-'.
% Ref: Stewart, J. Inst. Math. Appl. 23 (1979) 203.
% https://doi.org/10.1093/imamat/23.2.203
function [R, p] = cholupdate(R, x, op)
  if nargin < 3, op = '+'; end, el_check(nargin >= 2, 'cholupdate', 'a factor and a vector are needed'); el_check((ischar(op) || isstring(op)) && any(strcmp(op, {'+', '-'})), 'cholupdate', 'the operation must be + or -'); el_square(R, 'cholupdate', 'R'); n = size(R, 1);
  el_check(isfloat(x) && iscolumn(x) && numel(x) == n, 'cholupdate', 'x must be a column with one element for each row of R');
  if isa(R, 'single') || isa(x, 'single')  % in double, so that the result has the accuracy of single
    [R, p] = cholupdate(double(R), double(x), op); R = single(R); if p && nargout < 2, error('Eigenkleid:cholupdate:notPositive', 'cholupdate: the result is not positive definite'); end, return;
  end
  p = 0; R = triu(full(R)); x = full(x);
  if strcmp(op, '+')
    [~, T] = qr([R; x'], 0); R = triu(T); g = diag(R); g(g == 0) = 1; R = (conj(g) ./ abs(g)) .* R; return;
  end
  if any(diag(R) == 0), p = 2; else, a = R' \ x; r = 1 - a' * a; if ~(r > 0), p = 1; end, end
  if p, if nargout < 2, error('Eigenkleid:cholupdate:notPositive', 'cholupdate: the result is not positive definite'); end, return; end
  r = sqrt(r); w = zeros(1, n, 'like', x);
  for k = n:-1:1, h = hypot(r, abs(a(k))); c = r / h; s = a(k) / h; r = h; t = R(k, k:n); R(k, k:n) = c * t - s * w(k:n); w(k:n) = c * w(k:n) + conj(s) * t; end
  g = diag(R); R = (conj(g) ./ abs(g)) .* R;
end
)EL";

// ---- orderings of sparse matrices and search in triangles ----
static constexpr const char pencilOrder[] = R"EL(
% Elimination tree of a symmetric matrix from its upper triangle, or of A' * A with 'col'; q is a postorder.
% Ref: Liu, SIAM J. Matrix Anal. Appl. 11 (1990) 134.
% https://doi.org/10.1137/0611010
function [p, q] = etree(A, form)
  if nargin < 2, form = 'sym'; end, el_check(nargin >= 1 && issparse(A), 'etree', 'the matrix must be sparse'); el_check((ischar(form) || isstring(form)) && any(strcmpi(form, {'sym', 'symmetric', 'col', 'row'})), 'etree', 'the form must be ''sym'' or ''col'''); form = lower(char(form)); if strcmp(form, 'row'), A = A.'; end
  sym = form(1) == 's'; [m, n] = size(A); el_check(~sym || m == n, 'etree', 'the matrix must be square'); p = zeros(1, n); up = zeros(1, n); last = zeros(1, m); [r, c] = find(A);
  for t = 1:numel(r)
    k = c(t); i = r(t); if ~sym, j = last(i); last(i) = k; i = j; end
    while i ~= 0 && i < k, j = up(i); up(i) = k; if j == 0, p(i) = k; end, i = j; end
  end
  if nargout < 2, return; end
  head = zeros(1, n + 1); next = zeros(1, n); for k = n:-1:1, j = p(k) + 1; next(k) = head(j); head(j) = k; end, q = zeros(1, n); at = 0; stack = zeros(1, n + 1); top = 0; root = head(1);
  while root ~= 0
    top = 1; stack(1) = root; root = next(root);
    while top > 0, k = stack(top); j = head(k + 1); if j == 0, at = at + 1; q(at) = k; top = top - 1; else, head(k + 1) = next(j); top = top + 1; stack(top) = j; end, end
  end
end
% Reverse of the order by levels from a node at the end of the graph.
% Ref: Cuthill & McKee, Proc. 24th Natl. Conf. ACM (1969) 157.
% https://doi.org/10.1145/800195.805928
function p = symrcm(A)
  el_check(nargin == 1 && ismatrix(A) && size(A, 1) == size(A, 2), 'symrcm', 'the matrix must be square'); n = size(A, 1); G = sparse(A ~= 0); G = G | G.'; [r, c] = find(G); k = r ~= c; r = r(k); c = c(k); d = accumarray(c(:), 1, [n 1]); if ~any(d), p = 1:n; return; end
  first = cumsum([1; d]); p = zeros(1, n); at = 0; done = false(1, n); [~, by] = sort(d);
  for s = by.'
    if done(s), continue; end, depth = -1;
    while true  % a node with the largest distance
      [o, level] = el_levels(s, r, first, d, done); if level(end) <= depth, break; end, depth = level(end); far = o(level == depth); [~, i] = min(d(far)); best = o; s = far(i);
    end
    p(at+1:at+numel(best)) = best; at = at + numel(best); done(best) = true;
  end
  p = p(n:-1:1);
end
function [o, level] = el_levels(s, r, first, d, done)
  o = s; level = 0; done(s) = true; k = 1;
  while k <= numel(o), j = r(first(o(k)):first(o(k)+1)-1); j = j(~done(j)); [~, i] = sort(d(j)); j = j(i).'; done(j) = true; o = [o j(:).']; level = [level repmat(level(k) + 1, 1, numel(j))]; k = k + 1; end
end
% The first triangle that contains each point, or NaN.
function k = tsearch(x, y, t, xi, yi)
  el_check(nargin == 5, 'tsearch', 'five arguments are needed'); el_check(isvector(x) && numel(x) == numel(y) && size(t, 2) == 3 && isequal(size(xi), size(yi)), 'tsearch', 'the sizes of the arguments do not agree'); x = double(x(:)); y = double(y(:)); k = NaN(size(xi)); left = true(size(xi)); tol = -1e-12;
  for j = 1:size(t, 1)
    a = [x(t(j, :)) y(t(j, :))]; u = a(2, :) - a(1, :); v = a(3, :) - a(1, :); d = u(1) * v(2) - u(2) * v(1); if d == 0, continue; end, p = xi - a(1, 1); q = yi - a(1, 2);
    b = (p * v(2) - q * v(1)) / d; c = (q * u(1) - p * u(2)) / d; in = left & b >= tol & c >= tol & b + c <= 1 - tol; k(in) = j; left(in) = false; if ~any(left(:)), break; end
  end
end
)EL";

template <typename Config>
void Lib<Config>::registerPencil(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };
  const auto floatClass = [](const Array& x) { return x.is(ClassId::Single) ? ClassId::Single : ClassId::Double; };

  // convn(A, B, shape): the sum over the elements of the smaller array of shifted copies of the other one.
  def("convn", [](In&, Values& a, int) {
    nargs(a, 2, 3);
    const std::string shape = a.size() > 2 ? text(a[2], "Shape") : "full";
    if (shape != "full" && shape != "same" && shape != "valid")
      raise("convn: the shape must be 'full', 'same' or 'valid'", "Eigenkleid:convn:badInput");
    for (size_t k = 0; k < 2; ++k)
      if (!isArithmeticClass(a[k].classId()) || a[k].is(ClassId::Char))
        raise("convn: the arrays must be numeric or logical", "Eigenkleid:convn:badInput");
    const bool single = a[0].is(ClassId::Single) || a[1].is(ClassId::Single);
    const Array x = a[0].full(), y = a[1].full();
    return one(O::withFloatType(single ? ClassId::Single : ClassId::Double, x.isComplex() || y.isComplex(),
                                [&](auto tag) -> Array {
                                  using T = decltype(tag);
                                  std::vector<T> tx, ty;
                                  const std::vector<T>*u = &asVector<T>(x, tx), *v = &asVector<T>(y, ty);
                                  const size_t nd = std::max(x.dims().size(), y.dims().size());
                                  Dims du(nd), dv(nd), d(nd), from(nd, 0), step(nd, 1);
                                  for (size_t k = 0; k < nd; ++k) {
                                    du[k] = x.dim(k);
                                    dv[k] = y.dim(k);
                                    d[k] = shape == "full"   ? std::max<Eigen::Index>(du[k] + dv[k] - 1, 0)
                                           : shape == "same" ? du[k]
                                                             : std::max<Eigen::Index>(du[k] - dv[k] + 1, 0);
                                    from[k] = shape == "full" ? 0 : shape == "same" ? dv[k] / 2 : dv[k] - 1;
                                  }
                                  std::vector<T> r(size_t(numelOf(d)), T(0));
                                  const auto finish = [&] {
                                    return Array::make(single ? ClassId::Single : ClassId::Double, normalized(d),
                                                       std::move(r), is_complex<T>::value);
                                  };
                                  if (r.empty() || u->empty() || v->empty()) return finish();
                                  if (v->size() > u->size()) {
                                    std::swap(u, v);
                                    std::swap(du, dv);
                                  }
                                  for (size_t k = 1; k < nd; ++k) step[k] = step[k - 1] * d[k - 1];
                                  Dims at(nd, 0), i(nd, 0);
                                  for (const T& factor : *v) {
                                    pollInterrupt();
                                    // The part of the shifted copy that is in the result.
                                    Dims lo(nd), hi(nd);
                                    bool inside = factor != T(0);
                                    Eigen::Index source = 0, target = 0, stride = 1;
                                    for (size_t k = 0; k < nd; ++k) {
                                      const Eigen::Index shift = at[k] - from[k];
                                      lo[k] = std::max<Eigen::Index>(0, -shift);
                                      hi[k] = std::min(du[k], d[k] - shift);
                                      inside = inside && lo[k] < hi[k];
                                      source += lo[k] * stride;
                                      target += (lo[k] + shift) * step[k];
                                      stride *= du[k];
                                    }
                                    if (inside) {
                                      i = lo;
                                      const Eigen::Index n = hi[0] - lo[0];
                                      for (size_t k = 0; k < nd;) {
                                        const T* p = u->data() + source;
                                        T* q = r.data() + target;
                                        for (Eigen::Index j = 0; j < n; ++j) q[j] += factor * p[j];
                                        Eigen::Index s = du[0];
                                        for (k = 1; k < nd; ++k) {
                                          if (++i[k] < hi[k]) {
                                            source += s;
                                            target += step[k];
                                            break;
                                          }
                                          source -= (hi[k] - lo[k] - 1) * s;
                                          target -= (hi[k] - lo[k] - 1) * step[k];
                                          i[k] = lo[k];
                                          s *= du[k];
                                        }
                                      }
                                    }
                                    for (size_t k = 0; k < nd; ++k) {
                                      if (++at[k] < dv[k]) break;
                                      at[k] = 0;
                                    }
                                  }
                                  return finish();
                                }));
  });
  // [P, H] = hess(A) with A = P * H * P'.
  def("hess", [floatClass](In&, Values& a, int nargout) {
    nargs(a, 1, 1);
    if (nargout > 2) raise("Too many output arguments", "Eigenkleid:TooManyOutputs");
    requireFloat(a[0], "hess");
    const Array x = a[0].full();
    if (x.ndims() > 2 || x.rows() != x.cols()) raise("Matrix must be square", "Eigenkleid:square");
    return O::withFloatType(floatClass(x), x.isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      std::vector<T> t;
      const Eigen::Index n = x.rows();
      Mat<T> H = Eigen::Map<const Mat<T>>(asVector<T>(x, t).data(), n, n), P = Mat<T>::Identity(n, n);
      if (n > 2) {
        const Eigen::HessenbergDecomposition<Mat<T>> h(H);
        P = h.matrixQ();
        H = h.matrixH();
      }
      const auto make = [&](const Mat<T>& m) {
        return Array::make(floatClass(x), {n, n}, std::vector<T>(m.data(), m.data() + m.size()), is_complex<T>::value);
      };
      return nargout < 2 ? one(make(H)) : Values{make(P), make(H)};
    });
  });
  // [S, T, Q, Z] = el_qz(A, B) with Q * A * Z = S; real matrices give 2-by-2 blocks in S.
  // [X, Y] = el_pencilvectors(S, T, tiny): the right and left eigenvectors of two upper triangular matrices, by
  // substitution in (t_kk S - s_kk T) x = 0. Pivots below tiny become tiny.
  def("el_pencilvectors", [floatClass](In&, Values& a, int) {
    nargs(a, 3, 3);
    const double tiny = num(a[2]);
    return O::withFloatType(floatClass(a[0]), a[0].isComplex() || a[1].isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      std::vector<T> ts, tt;
      const Eigen::Index n = a[0].rows();
      const Eigen::Map<const Mat<T>> P(asVector<T>(a[0], ts).data(), n, n), Q(asVector<T>(a[1], tt).data(), n, n);
      Mat<T> X = Mat<T>::Zero(n, n), Y = Mat<T>::Zero(n, n);
      for (Eigen::Index k = 0; k < n; ++k) {
        const auto top = std::max(std::abs(P(k, k)), std::abs(Q(k, k)));
        const auto scale = top == 0 ? decltype(top)(1) : top;
        const T p = P(k, k) / scale, q = Q(k, k) / scale;
        const auto pivot = [&](Eigen::Index i) {
          const T d = q * P(i, i) - p * Q(i, i);
          return std::abs(d) < tiny ? T(tiny) : d;
        };
        X(k, k) = Y(k, k) = T(1);
        // Column by column from the last one; r has the right side.
        Eigen::Matrix<T, Eigen::Dynamic, 1> r = -(q * P.col(k).head(k) - p * Q.col(k).head(k));
        for (Eigen::Index i = k; i-- > 0;) {
          X(i, k) = r(i) / pivot(i);
          r.head(i) -= X(i, k) * (q * P.col(i).head(i) - p * Q.col(i).head(i));
        }
        // y' (q P - p Q) = 0 from row k on; y is kept conjugated.
        for (Eigen::Index i = k + 1; i < n; ++i) {
          const T v = q * Y.col(k).segment(k, i - k).cwiseProduct(P.col(i).segment(k, i - k)).sum() -
                      p * Y.col(k).segment(k, i - k).cwiseProduct(Q.col(i).segment(k, i - k)).sum();
          Y(i, k) = -v / pivot(i);
        }
      }
      Y = Y.conjugate().eval();
      const ClassId c = floatClass(a[0]);
      const auto make = [&](const Mat<T>& m) {
        return Array::make(c, {n, n}, std::vector<T>(m.data(), m.data() + m.size()), is_complex<T>::value);
      };
      return Values{make(X), make(Y)};
    });
  });
  // Without the outputs Q and Z they are not computed.
  def("el_qz", [floatClass](In&, Values& a, int nargout) {
    nargs(a, 2, 2);
    const Array &x = a[0], &y = a[1];
    const ClassId c = x.is(ClassId::Single) || y.is(ClassId::Single) ? ClassId::Single : floatClass(x);
    return O::withFloatType(c, x.isComplex() || y.isComplex(), [&](auto tag) -> Values {
      using T = decltype(tag);
      std::vector<T> tx, ty;
      const Eigen::Index n = x.rows();
      const Mat<T> A = Eigen::Map<const Mat<T>>(asVector<T>(x, tx).data(), n, n),
                   C = Eigen::Map<const Mat<T>>(asVector<T>(y, ty).data(), n, n);
      const auto make = [&](const Mat<T>& m) {
        return Array::make(c, {n, n}, std::vector<T>(m.data(), m.data() + m.size()), is_complex<T>::value);
      };
      if (n < 2) return Values{make(A), make(C), make(Mat<T>::Identity(n, n)), make(Mat<T>::Identity(n, n))};
      using Solver = std::conditional_t<is_complex<T>::value, ComplexQz<Mat<T>>, Eigen::RealQZ<Mat<T>>>;
      std::optional<Solver> qz(std::in_place, A, C, nargout > 2);
      // The iteration can stagnate when C is nearly singular. Then U * A * W and U * C * W with random unitary U and W
      // start it at another place; the eigenvalues are the same.
      Mat<T> U, W;
      rnd::Twister g(1);
      for (int tries = 0; qz->info() != Eigen::Success && tries < 3 && A.allFinite() && C.allFinite(); ++tries) {
        rnd::Normal normal;
        const auto unitary = [&] {
          Mat<T> m(n, n);
          for (Eigen::Index k = 0; k < m.size(); ++k) m.data()[k] = T(normal(g));
          return Mat<T>(Eigen::HouseholderQR<Mat<T>>(m).householderQ());
        };
        U = unitary();
        W = unitary();
        qz.emplace(Mat<T>(U * A * W), Mat<T>(U * C * W), nargout > 2);
      }
      if (qz->info() != Eigen::Success) raise("qz: the iteration did not converge", "Eigenkleid:qz:noConvergence");
      if (nargout < 3) return Values{make(qz->matrixS()), make(qz->matrixT())};
      Mat<T> Q = qz->matrixQ().adjoint(), Z = qz->matrixZ().adjoint();
      if (U.size()) {
        Q = (Q * U).eval();
        Z = (W * Z).eval();
      }
      return Values{make(qz->matrixS()), make(qz->matrixT()), make(Q), make(Z)};
    });
  });
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse)
    for (const char* s : {pencilSchur, pencilUpdate, pencilOrder}) in.addScriptFunctions(s);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryPencil_H
