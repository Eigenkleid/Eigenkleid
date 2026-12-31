// EigenKleid: linear and quadratic programs.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryProgramming_H
#define EigenKleid_LibraryProgramming_H

#include <Eigen/SparseCholesky>
#if __has_include(<Eigen/src/SparseCholesky/MultifrontalLDLT.h>)
#define EIGENKLEID_MULTIFRONTAL
#endif

#include "IntegerProgram.h"

namespace EigenKleid {
namespace internal {

// ---- linear programs ----
static constexpr const char programmingLinear[] = R"EL(
% The parts of a problem that linprog and quadprog share: rows, bounds and options, with all sizes checked.
function p = el_program(name, n, a)
  a(end+1:9) = {[]}; if isstruct(a{7}) && isempty(a{8}), a([7 8]) = {[], a{7}}; end
  [p.A, p.b] = el_programrows(name, a{1}, a{2}, n, 'A', 'b'); [p.E, p.e] = el_programrows(name, a{3}, a{4}, n, 'Aeq', 'beq'); p.lo = el_programbound(name, a{5}, n, -inf); p.hi = el_programbound(name, a{6}, n, inf);
  p.x0 = a{7}; p.o = a{8}; if isempty(p.o), p.o = struct(); end, el_check(isstruct(p.o), name, 'the options must come from optimoptions or optimset');
  p.show = lower(char(el_optany(p.o, {'Display'}, 'final'))); el_check(any(strcmp(p.show, {'off', 'none', 'final', 'final-detailed', 'iter', 'iter-detailed', 'notify'})), name, 'invalid value of the option Display');
  p.maxit = el_optany(p.o, {'MaxIterations', 'MaxIter'}, inf); if ~isnumeric(p.maxit), p.maxit = inf; end
end
function el_programreal(name, v, what), el_check(isfloat(v) && isreal(v), name, [what ' must be a real array of doubles']); el_check(~any(isnan(nonzeros(v))), name, [what ' must not have NaN values']); end
function [A, b] = el_programrows(name, A, b, n, na, nb)
  if isempty(A) && isempty(b), A = sparse(0, n); b = zeros(0, 1); return; end
  el_programreal(name, A, na); el_programreal(name, b, nb); el_check(size(A, 2) == n, name, ['the number of columns of ' na ' must be the number of variables']);
  el_check(numel(b) == size(A, 1), name, ['the number of rows of ' na ' must be the number of elements of ' nb]); el_check(all(isfinite(nonzeros(A))), name, [na ' must be finite']); A = sparse(double(A)); b = full(double(b(:)));
end
function b = el_programbound(name, b, n, v)
  if isempty(b), b = v * ones(n, 1); return; end, el_programreal(name, b, 'the bounds'); el_check(numel(b) <= n, name, 'the bounds must not have more elements than there are variables');
  b = [full(double(b(:))); v * ones(n - numel(b), 1)];
end
% The arguments of a problem structure.
function a = el_programfields(name, s, first)
  names = [first {'Aineq', 'bineq', 'Aeq', 'beq', 'lb', 'ub', 'x0', 'options'}]; a = cell(1, numel(names)); for k = 1:numel(names), a{k} = el_opt(s, names{k}, []); end
  el_check(isfield(s, 'options') && isfield(s, 'solver'), name, 'the problem structure needs the fields solver and options');
end
function out = el_programend(p, flag, out)
  t = {'The problem is not convex.', '', '', 'The problem is unbounded.', 'No feasible solution found.', '', 'The number of iterations reached the limit.', 'Optimal solution found.'}; if isempty(out.message), out.message = t{flag + 7}; end
  if any(strcmp(p.show, {'final', 'final-detailed', 'iter', 'iter-detailed'})) || (strcmp(p.show, 'notify') && flag < 1), fprintf('\n%s\n\n', out.message); end
end
function v = el_programviolation(p, x), v = full(max([0; p.A * x - p.b; abs(p.E * x - p.e); p.lo - x; x - p.hi])); end
function l = el_programlambda(), l = struct('lower', [], 'upper', [], 'eqlin', [], 'ineqlin', []); end
function [x, f, flag, out, lambda] = linprog(c, varargin)
  if isstruct(c), a = el_programfields('linprog', c, {'f'}); c = a{1}; a(1) = []; else, a = varargin; end
  el_check(numel(a) >= 2 && numel(a) < 9, 'linprog', 'the costs and the constraints are needed'); n = max([numel(c), size(a{1}, 2), size(el_programpart(a, 3), 2)]); if isempty(c), c = zeros(n, 1); end
  el_programreal('linprog', c, 'f'); el_check(numel(c) == n && all(isfinite(c(:))), 'linprog', 'f must have one finite value for each variable'); c = full(double(c(:))); p = el_program('linprog', n, a);
  m = numel(p.b); [x, status, it, d, y] = el_simplex([p.A; p.E], c, [-inf(m, 1); p.e], [p.b; p.e], p.lo, p.hi, p.maxit); flags = [1 -2 -3 0 0]; flag = flags(status + 1); lambda = el_programlambda(); f = [];
  out = struct('iterations', it, 'algorithm', 'dual-simplex', 'constrviolation', [], 'firstorderopt', [], 'message', '');
  if flag == 1
    x = min(max(x, p.lo), p.hi); f = c' * x; lambda.lower = max(d, 0); lambda.upper = max(-d, 0); lambda.ineqlin = max(y(1:m, 1), 0); lambda.eqlin = y(m+1:end, 1); out.constrviolation = el_programviolation(p, x);
    out.firstorderopt = norm(c + p.A' * lambda.ineqlin + p.E' * lambda.eqlin - lambda.lower + lambda.upper, inf);
  else, x = []; end
  if status == 4, out.message = 'Rounding errors stopped the calculation.'; end
  out = el_programend(p, flag, out);
end
function v = el_programpart(a, k), if numel(a) >= k, v = a{k}; else, v = []; end, end
)EL";

// ---- linear programs with integer variables ----
static constexpr const char programmingInteger[] = R"EL(
function [x, f, flag, out] = intlinprog(c, varargin)
  if isstruct(c), a = el_programfields('intlinprog', c, {'f', 'intcon'}); c = a{1}; a(1) = []; else, a = varargin; end
  el_check(numel(a) >= 3 && numel(a) < 10, 'intlinprog', 'the costs, the integer variables and the constraints are needed'); k = a{1}; a(1) = []; n = max([numel(c), size(a{1}, 2), size(el_programpart(a, 3), 2)]); if isempty(c), c = zeros(n, 1); end
  el_programreal('intlinprog', c, 'f'); el_check(numel(c) == n && all(isfinite(c(:))), 'intlinprog', 'f must have one finite value for each variable'); c = full(double(c(:))); p = el_program('intlinprog', n, a); k = double(k(:));
  el_check(isreal(k) && all(k == round(k) & k >= 1 & k <= n) && numel(unique(k)) == numel(k), 'intlinprog', 'intcon must have different numbers of variables'); whole = zeros(n, 1); whole(k) = 1; m = numel(p.b);
  o = [el_programlimit(p.o, {'RelativeGapTolerance', 'TolGapRel'}, 1e-6), el_programlimit(p.o, {'AbsoluteGapTolerance', 'TolGapAbs'}, 1e-9), el_programlimit(p.o, {'MaxNodes'}, inf), el_programlimit(p.o, {'MaxTime'}, 7200)];
  if ~isempty(p.x0), el_programreal('intlinprog', p.x0, 'x0'); el_check(numel(p.x0) == n, 'intlinprog', 'x0 must have one value for each variable'); end
  [x, status, nodes, bound, found] = el_branch([p.A; p.E], c, [-inf(m, 1); p.e], [p.b; p.e], p.lo, p.hi, whole, o, full(double(p.x0(:)))); flags = [1 -2 -3 0 0]; flag = flags(status + 1); if ~found || flag < 0, x = []; f = []; else, f = c' * x; if flag == 0, flag = 2; end, end
  out = struct('relativegap', [], 'absolutegap', [], 'numfeaspoints', found, 'numnodes', nodes, 'constrviolation', [], 'message', ''); if ~isempty(x), out.absolutegap = max(f - bound, 0); out.relativegap = out.absolutegap / max(1, abs(f)); out.constrviolation = el_programviolation(p, x); end
  if flag == 2 || flag == 0, t = {'The search stopped before it found a solution.', 'The search stopped at a limit; the solution may not be the best one.'}; out.message = t{1 + (flag > 0)}; if status == 4, out.message = strrep(strrep(out.message, ' at a limit', ''), 'stopped', 'stopped because of rounding errors'); end, if any(strcmp(p.show, {'final', 'final-detailed', 'iter', 'iter-detailed'})), fprintf('\n%s\n\n', out.message); end, else, out = el_programend(p, flag, out); end
end
function v = el_programlimit(o, names, v), w = el_optany(o, names, v); if isnumeric(w) && isscalar(w), v = double(w); end, end
)EL";

// ---- convex quadratic programs ----
static constexpr const char programmingQuadratic[] = R"EL(
function [x, f, flag, out, lambda] = quadprog(H, c, varargin)
  if isstruct(H), a = el_programfields('quadprog', H, {'H', 'f'}); H = a{1}; c = a{2}; a(1:2) = []; else, el_check(nargin >= 2 && nargin < 11, 'quadprog', 'the matrix H and the vector f are needed'); a = varargin; end
  n = max([size(H, 2), numel(c), size(el_programpart(a, 1), 2), size(el_programpart(a, 3), 2)]); if isempty(H), H = sparse(n, n); end, if isempty(c), c = zeros(n, 1); end, el_programreal('quadprog', H, 'H'); el_programreal('quadprog', c, 'f');
  el_check(isequal(size(H), [n n]) && all(isfinite(nonzeros(H))), 'quadprog', 'H must be a finite square matrix with one row for each variable'); el_check(numel(c) == n && all(isfinite(c(:))), 'quadprog', 'f must have one finite value for each variable');
  c = full(double(c(:))); H = sparse(double(H)); H = (H + H') / 2; p = el_program('quadprog', n, a); out = struct('message', '', 'algorithm', 'interior-point-convex', 'firstorderopt', [], 'constrviolation', [], 'iterations', 0, 'linearsolver', 'sparse', 'cgiterations', []);
  if nnz(H) == 0
    m = numel(p.b); [x, status, out.iterations, d, y] = el_simplex([p.A; p.E], c, [-inf(m, 1); p.e], [p.b; p.e], p.lo, p.hi, p.maxit); flags = [1 -2 -3 0 0]; flag = flags(status + 1); if flag == 1, zl = max(d, 0); zu = max(-d, 0); z = max(y(1:m, 1), 0); y = y(m+1:end, 1); end
  else
    [~, bad] = chol(H + 4 * n * eps * norm(H, 1) * speye(n)); if bad, flag = -6; elseif any(p.lo > p.hi), flag = -2; else, [x, y, z, zl, zu, flag, out.iterations] = el_interior(H, c, p, min(p.maxit, 200)); end
  end
  lambda = el_programlambda(); f = [];
  if flag == 1
    f = full(x' * H * x / 2 + c' * x); lambda = struct('lower', zl, 'upper', zu, 'eqlin', y, 'ineqlin', z); out.constrviolation = el_programviolation(p, x); out.firstorderopt = full(norm(H * x + c + p.A' * z + p.E' * y - zl + zu, inf));
  else, x = []; end
  out = el_programend(p, flag, out);
end
% min x' * H * x / 2 + c' * x with E * x = e, A * x <= b and bounds.
% Ref: Mehrotra, SIAM J. Optim. 2 (1992) 575, for linear programs; for quadratic ones and with the start point used here:
% Nocedal & Wright, Numerical Optimization (2006), Algorithm 16.4.
% https://doi.org/10.1137/0802028
% https://doi.org/10.1007/978-0-387-40065-5
function [x, y, z, zl, zu, flag, it] = el_interior(H, c, p, maxit)
  n = numel(c); I = speye(n); fixed = p.lo == p.hi; kl = find(isfinite(p.lo) & ~fixed); ku = find(isfinite(p.hi) & ~fixed); keep = isfinite(p.b); E = [p.E; I(fixed, :)]; e = [p.e; p.lo(fixed, 1)]; A = p.A(keep, :);
  G = [A; -I(kl, :); I(ku, :)]; g = [p.b(keep, 1); -p.lo(kl, 1); p.hi(ku, 1)]; ma = size(A, 1); me = numel(e); m = numel(g); r = 1:ma; q = ma+1:m; rowsize = max(1, full(max(abs(A), [], 2))); if isempty(rowsize), rowsize = zeros(0, 1); end
  D = spdiags([1 ./ rowsize; ones(m - ma, 1)], 0, m, m); G = D * G; g = D * g; A = G(r, :); B = G(q, :); t = max(1, norm(c, inf)); H = H / t; c = c / t;  % the units
  x = zeros(n, 1); y = zeros(me, 1); s = ones(m, 1); z = ones(m, 1) / max(1, norm([e; g], inf)); flag = 0; nc = 1 + norm(c, inf); ng = 1 + norm([e; g], inf); best = inf; slow = 0; F = []; central = false;
  ma = size(A, 1); K = [H + 1e-12 * speye(n), E', A'; E, -1e-12 * speye(me), sparse(me, ma); A, sparse(ma, me + ma)]; bounds = (B .* B)'; N = n + me + ma;  % the steps change only the diagonal, as each row of B is one bound
  for it = 0:maxit
    rd = H * x + c + E' * y + G' * z; re = E * x - e; rg = G * x + s - g; mu = s' * z / max(m, 1); small = max([norm(rd, inf) / nc, norm([re; rg], inf) / ng, m * mu / (1 + abs(c' * x))]); if ~all(isfinite([rd; re; rg; z])), break; end
    if small <= 1e-10, flag = 1; break; end, if small < 0.9 * best, best = small; slow = 0; keepit = {x, y, s, z}; else, slow = slow + 1; end
    if it == maxit || slow > 15 || (slow > 2 && best <= 1e-7) || ~isfinite(small) || norm(x, inf) > 1e12, break; end
    w = min(z ./ s, 1e14); F = el_symmetric(K + spdiags([bounds * w(q, 1); zeros(me, 1); -1 ./ w(r, 1)], 0, N, N), n, F);
    [dx, dy, dz, ds] = el_interiorstep(F, B, G, z, w, rd, re, rg, s .* z, r, q);
    if it == 0, s = max(1, abs(s + ds)); z = max(1, abs(z + dz)); best = inf; continue; end  % the start of p. 484; the first z has the unit of the costs over that of the constraints, or far bounds give large multipliers
    a = el_interiorlength(s, ds, z, dz, 1); sigma = ((s + a * ds)' * (z + a * dz) / max(m, 1) / max(mu, realmin))^3;
% The second-order term can lead to a cycle far from the central path. Without progress the steps follow the path: they
    % keep all products s .* z above a part of their mean, once these are there. Ref: Nocedal & Wright (2006), Algorithm 14.2.
    central = slow > 2 || (central && slow > 0); if central, ds = 0; if min(s .* z) < 1e-3 * mu, sigma = 0.9; else, sigma = max(sigma, 0.2); end, end
    [dx, dy, dz, ds] = el_interiorstep(F, B, G, z, w, rd, re, rg, s .* z + ds .* dz - sigma * mu, r, q);
    a = el_interiorlength(s, ds, z, dz, 1 - min(0.01, max(1e-5, 0.1 * mu)));
    if central && sigma < 0.9, for j = 1:20, sz = (s + a * ds) .* (z + a * dz); if min(sz) >= 1e-3 * mean(sz), break; end, a = 0.8 * a; end, end
    x = x + a * dx; y = y + a * dy; z = z + a * dz; s = s + a * ds;
  end
  if ~flag && best <= 1e-7, flag = 1; [x, y, s, z] = keepit{:}; end
  if flag == 1, [x, y, z] = el_interiorend(H, c, E, e, G, g, x, y, z, z > s); elseif it < maxit || maxit >= 200, flag = el_programkind(H, c, p); end
  z = t * (D * z); y = t * y; zl = zeros(n, 1); zu = zl; zl(kl) = z(ma+1:ma+numel(kl), 1); zu(ku) = z(ma+numel(kl)+1:end, 1); k = size(p.E, 1); v = zeros(n, 1); v(fixed) = y(k+1:end, 1); zl = zl + max(-v, 0); zu = zu + max(v, 0); y = y(1:k, 1); w = zeros(numel(p.b), 1); w(keep) = z(r, 1); z = w;
end
function F = el_interiorfactor(H, B, E, A, w, r, q, old)
  n = size(H, 1); me = size(E, 1); ma = numel(r); K = [H + B' * (w(q, 1) .* B) + 1e-12 * speye(n), E', A'; E, -1e-12 * speye(me), sparse(me, ma); A, sparse(ma, me), spdiags(-1 ./ w(r, 1), 0, ma, ma)]; F = el_symmetric(K, n, old);
end
function [dx, dy, dz, ds] = el_interiorstep(F, B, G, z, w, rd, re, rg, rc, r, q)
  h = rg - rc ./ z; v = el_solve(F, [-rd - B' * (w(q, 1) .* h(q, 1)); -re; -h(r, 1)]); n = numel(rd); k = n + numel(re); dx = v(1:n, 1); dy = v(n+1:k, 1); dz = zeros(size(z)); dz(r) = v(k+1:end, 1); dz(q) = w(q, 1) .* (B * dx + h(q, 1)); ds = -rg - G * dx;
end
% The longest step up to 1 that uses the part t of the way to the first bound.
function a = el_interiorlength(s, ds, z, dz, t), j = ds < 0; k = dz < 0; a = min([1; -t * s(j, 1) ./ ds(j, 1); -t * z(k, 1) ./ dz(k, 1)]); end
% The factors of a matrix [P, B'; B, -Q] with P of size n; old are those of the last similar matrix or [].
function F = el_symmetric(K, n, old, shift), if ~all(isfinite(nonzeros(K))), F = []; elseif size(K, 1) < 60 || nnz(K) > 0.2 * numel(K), F = decomposition(full(K), 'lu'); elseif nargin < 4, F = el_quasidefinite(K, n, old); else, F = el_quasidefinite(K, n, old, shift); end, end
function v = el_solve(F, b), if isempty(F), v = NaN(size(b)); elseif isa(F, 'decomposition'), v = F \ b; else, v = el_quasidefinite(F, b); end, end
% The exact solution for the constraints that are active, when it is a better one.
function [x, y, z] = el_interiorend(H, c, E, e, G, g, x, y, z, on)
  n = numel(c); C = [E; G(on, :)]; d = [e; g(on, 1)]; k = numel(d); K = [H, C'; C, sparse(k, k)]; R = K + spdiags([1e-9 * ones(n, 1); -1e-9 * ones(k, 1)], 0, n + k, n + k);
  F = el_symmetric(R, n, [], 1e-8); b = [-c; d]; v = [x; y; z(on, 1)]; for j = 1:8, u = b - K * v; if norm(u, inf) < 1e-15, break; end, v = v + el_solve(F, u); end
  xn = v(1:n, 1); w = v(n+numel(e)+1:end, 1); zn = zeros(size(z)); zn(on) = w; yn = v(n+1:n+numel(e), 1); err = @(x, y, z) max([norm(H * x + c + E' * y + G' * z, inf), norm(E * x - e, inf), max([0; G * x - g]), max([0; -z]), norm(z .* (G * x - g), inf)]);
  if all(isfinite(v)) && err(xn, yn, max(zn, 0)) <= err(x, y, z), x = xn; y = yn; z = max(zn, 0); end
end
% Why there is no solution: the rows have none, or the objective falls without end along a direction.
function flag = el_programkind(H, c, p)
  n = numel(c); m = numel(p.b); [~, status] = el_simplex([p.A; p.E], zeros(n, 1), [-inf(m, 1); p.e], [p.b; p.e], p.lo, p.hi, inf); if status == 1, flag = -2; return; end
  lo = -ones(n, 1); hi = ones(n, 1); lo(isfinite(p.lo)) = 0; hi(isfinite(p.hi)) = 0; k = isfinite(p.b); [x, status] = el_simplex([p.A(k, :); p.E; H], c, [-inf(nnz(k), 1); zeros(size(p.E, 1) + n, 1)], zeros(nnz(k) + size(p.E, 1) + n, 1), lo, hi, inf); flag = 0; if status == 0 && c' * x < -1e-8 * (1 + norm(c, 1)), flag = -3; end
end
)EL";

// Solves with a sparse matrix K = [P, B'; B, -Q], where P and Q are positive semidefinite and P has the size n. After
// a small change of the diagonal it is quasidefinite: it has factors L * D * L' for every order of the rows. Steps of
// refinement remove the effect of the change. When they do not converge, the change is made larger, and at last an LU
// factorization with pivoting is used.
// Ref: Vanderbei, SIAM J. Optim. 5 (1995) 100, Theorem 2. https://doi.org/10.1137/0805005
class QuasidefiniteSolver : public HandleObject {
 public:
  using Matrix = Eigen::SparseMatrix<double, Eigen::ColMajor, int>;
  using Vec = Eigen::VectorXd;
  // A solver for a matrix with the same places of the nonzeros gives its symbolic analysis; it makes a new one when it
  // is used again.
  QuasidefiniteSolver(Matrix K, Eigen::Index n, const QuasidefiniteSolver* like, double shift)
      : m_K(std::move(K)), m_n(n), m_shift(shift) {
    // Rows and columns with the largest element near 1; the matrix stays symmetric.
    // Ref: Knight et al., SIAM J. Matrix Anal. Appl. 35 (2014) 931, Algorithm 1. https://doi.org/10.1137/110825753
    m_scale = Vec::Ones(m_K.rows());
    for (int pass = 0; pass < 4; ++pass) {
      Vec most = Vec::Zero(m_K.rows());
      for (int c = 0; c < m_K.outerSize(); ++c)
        for (Matrix::InnerIterator it(m_K, c); it; ++it) most[c] = std::max(most[c], std::abs(it.value()));
      const Vec s = most.unaryExpr([](double v) { return v > 0 ? 1 / std::sqrt(v) : 1.0; });
      for (int c = 0; c < m_K.outerSize(); ++c)
        for (Matrix::InnerIterator it(m_K, c); it; ++it) it.valueRef() *= s[c] * s[it.row()];
      m_scale = m_scale.cwiseProduct(s);
    }
    if (like && samePlaces(m_K, like->m_K)) m_ldl = std::move(like->m_ldl);
    factor();
  }
  std::string className() const override { return "el_quasidefinite"; }
  Vec solve(const Vec& given) const {
    const Vec b = m_scale.cwiseProduct(given);
    const double size = b.lpNorm<Eigen::Infinity>();
    Vec best = Vec::Constant(b.size(), std::numeric_limits<double>::quiet_NaN());
    double least = std::numeric_limits<double>::infinity();
    if (!b.allFinite()) return best;
    if (!m_ldl) factor();
    while (m_ldl->info() == Eigen::Success) {
      Vec v = m_ldl->solve(b), r = b - m_K * v;
      double last = r.lpNorm<Eigen::Infinity>();
      for (int k = 0; k < 20 && last > 1e-14 * size; ++k) {
        const Vec better = v + m_ldl->solve(r), rest = b - m_K * better;
        const double now = rest.lpNorm<Eigen::Infinity>();
        if (!(now < 0.7 * last)) break;
        v = better;
        r = rest;
        last = now;
      }
      if (last < least) best = v, least = last;
      // Good for the right side, or as good as rounding permits.
      if (least <= std::max(1e-8 * size, 1e-12 * best.lpNorm<Eigen::Infinity>())) return m_scale.cwiseProduct(best);
      if (m_shift >= largest) break;
      m_shift *= 100;
      factor();
    }
    // For a large matrix a less exact solution is better than the time of the other factorization.
    if (m_K.rows() <= 5000 || !best.allFinite()) {
      Eigen::SparseLU<Matrix, Eigen::COLAMDOrdering<int>> lu(m_K);
      if (lu.info() == Eigen::Success) best = lu.solve(b);
    }
    return m_scale.cwiseProduct(best);
  }

 private:
  Matrix m_K;
  Eigen::Index m_n;
  Vec m_scale;
  static constexpr double largest = 1e-5;
  mutable double m_shift;  // the first change
#ifdef EIGENKLEID_MULTIFRONTAL
  using Factors = Eigen::MultifrontalLDLT<Matrix>;
#else
  using Factors = Eigen::SimplicialLDLT<Matrix, Eigen::Lower, Eigen::AMDOrdering<int>>;
#endif
  mutable std::unique_ptr<Factors> m_ldl;

  static bool samePlaces(const Matrix& a, const Matrix& b) {
    return a.rows() == b.rows() && a.nonZeros() == b.nonZeros() &&
           std::equal(a.outerIndexPtr(), a.outerIndexPtr() + a.outerSize() + 1, b.outerIndexPtr()) &&
           std::equal(a.innerIndexPtr(), a.innerIndexPtr() + a.nonZeros(), b.innerIndexPtr());
  }

  // K with at least this size of the diagonal elements, with the sign of their block.
  Matrix shifted(double shift) const {
    Matrix D(m_K.rows(), m_K.cols());
    D.setIdentity();
    for (Eigen::Index k = 0; k < m_K.rows(); ++k) {
      const double d = m_K.coeff(int(k), int(k)), sign = k < m_n ? 1 : -1;
      D.coeffRef(int(k), int(k)) = sign * std::max(shift < 1 ? shift / 100 : 1, shift - sign * d);
    }
    return m_K + D;
  }
  // A larger change when a pivot is 0.
  void factor() const {
    if (!m_ldl) {
      m_ldl = std::make_unique<Factors>();
#ifdef EIGENKLEID_MULTIFRONTAL
      m_ldl->setPivotThreshold(1e-8);  // quasidefinite: larger pivots only add fill
#endif
      m_ldl->analyzePattern(shifted(1));
    }
    while (true) {
      m_ldl->factorize(shifted(m_shift));
      if (m_ldl->info() == Eigen::Success || m_shift >= largest) return;
      m_shift *= 100;
    }
  }
};

// ---- nonlinear programs ----
static constexpr const char programmingNonlinear[] = R"EL(
function [x, f, flag, out, lambda, g, W] = fmincon(fun, x0, varargin)
  if isstruct(fun), p = fun; o = el_opt(p, 'options', struct()); a = {el_opt(p, 'Aineq', []), el_opt(p, 'bineq', []), el_opt(p, 'Aeq', []), el_opt(p, 'beq', []), el_opt(p, 'lb', []), el_opt(p, 'ub', []), el_opt(p, 'nonlcon', []), o}; x0 = p.x0; fun = p.objective; else, a = varargin; end
  extra = a(9:end); a(9:end) = []; a(end+1:8) = {[]}; if ischar(fun) || isstring(fun), fun = str2func(char(fun)); end, el_check(isa(fun, 'function_handle') && isfloat(x0) && ~isempty(x0), 'fmincon', 'a function handle and a start point are needed');
  o = a{8}; if isempty(o), o = struct(); end, n = numel(x0); s = el_optsetup(o, n); con = a{7}; if ischar(con) || isstring(con), con = str2func(char(con)); end, el_check(isempty(con) || isa(con, 'function_handle'), 'fmincon', 'the constraints must be a function handle');
  if ~isempty(extra), given = fun; fun = @(x) given(x, extra{:}); if ~isempty(con), limits = con; con = @(x) limits(x, extra{:}); end, end  % parameters of both functions
  if isfield(o, 'Display') == 0, o.Display = 'off'; end, p = el_program('fmincon', n, [a(1:6), {[], o}]);
  if any(p.lo > p.hi), x = reshape(double(x0), size(x0)); f = []; flag = -2; lambda = el_programlambda(); g = []; W = []; out = el_programend(p, flag, struct('iterations', 0, 'funcCount', 0, 'constrviolation', max(p.lo - p.hi), 'stepsize', [], 'algorithm', 'interior-point', 'firstorderopt', [], 'cgiterations', 0, 'message', '')); return; end
  h = el_optany(o, {'HessianFcn', 'HessFcn', 'Hessian'}, []); if (ischar(h) || isstring(h)) && any(strcmpi(h, {'objective', 'on', 'user-supplied'})), h = 'output'; elseif ~isa(h, 'function_handle'), h = []; end, l = struct('eqlin', zeros(numel(p.e), 1), 'eqnonlin', zeros(0, 1), 'ineqlin', zeros(numel(p.b), 1), 'lower', [], 'upper', [], 'ineqnonlin', zeros(0, 1));
  if isempty(con) && isempty(p.b) && isempty(p.e)
    [x, f, flag, out, g, W] = el_minimize(fun, x0, p.lo, p.hi, s, h, el_optany(o, {'HessianMultiplyFcn', 'HessMult'}, [])); lambda = l; lambda.lower = max(g, 0) .* (x(:) <= p.lo); lambda.upper = max(-g, 0) .* (x(:) >= p.hi); return;
  end
  [x, f, flag, out, lambda, g, W] = el_constrained(fun, x0, con, p, s, o, h, l);
  % Active-set steps reach a point that satisfies the first-order test also at kinks and on strongly curved constraints.
  maxit = el_programlimit(o, {'MaxIterations', 'MaxIter'}, 1000); maxf = el_programlimit(o, {'MaxFunctionEvaluations', 'MaxFunEvals'}, max(3000, 100 * n)); tol = el_programlimit(o, {'ConstraintTolerance', 'TolCon'}, 1e-6); from = {x, x0};
  for k = 1:2
    if flag == 1 || (k == 2 && flag > 0) || n > 200 || out.iterations >= maxit || out.funcCount >= maxf || ~all(isfinite(from{k}(:))), continue; end
    r = cell(1, 7); [r{:}] = el_sequence(fun, from{k}, con, p, s, o, l, out); a = max(r{4}.constrviolation, tol); b = max(out.constrviolation, tol); used = r{4};
    if a < b || a == b && a == tol && (r{3} == 1 && r{2} <= f + 1e-6 * max(1, abs(f)) || r{2} < f), [x, f, flag, out, lambda, g, W] = r{:}; end, out.funcCount = used.funcCount; out.iterations = used.iterations;
  end
  out = el_programend(p, flag, out);
end
% The result of the sequential method in the form of fmincon; used has the counts of the search before it.
function [x, f, flag, out, lambda, g, W] = el_sequence(fun, x0, con, p, st, o, lambda, used)
  n = numel(x0); st.hess = false; maxit = el_programlimit(o, {'MaxIterations', 'MaxIter'}, 1000); maxf = el_programlimit(o, {'MaxFunctionEvaluations', 'MaxFunEvals'}, max(3000, 100 * n)); tolc = el_programlimit(o, {'ConstraintTolerance', 'TolCon'}, 1e-6);
  [x, f, flag, it, ne, viol, last, first, w, g, W, why] = el_sequential(fun, double(x0(:)), con, p, st, el_opton(el_optany(o, {'SpecifyConstraintGradient', 'GradConstr'}, false)), tolc, maxit - used.iterations, maxf - used.funcCount, size(x0));
  if flag == 0 && viol > tolc && it + used.iterations < maxit && ne + used.funcCount < maxf, flag = -2; end, x = reshape(x, size(x0)); k = isfinite(p.b); a = nnz(k); mc = numel(w.z) - a; mh = numel(w.y) - numel(p.e);
  lambda.ineqnonlin = w.z(1:mc, 1); lambda.ineqlin(k) = w.z(mc+1:end, 1); lambda.eqnonlin = w.y(1:mh, 1); lambda.eqlin = w.y(mh+1:end, 1); lambda.lower = w.lower; lambda.upper = w.upper;
  out = struct('iterations', it + used.iterations, 'funcCount', ne + used.funcCount, 'constrviolation', viol, 'stepsize', last, 'algorithm', 'sqp', 'firstorderopt', first, 'cgiterations', 0, 'message', why);
end
% The values of the nonlinear constraints c <= 0 and ceq = 0, and their derivatives with one row for each constraint.
function [c, q, J, K, ne] = el_constraints(con, x, shape, given, lo, hi)
  n = numel(x); ne = 0; J = sparse(0, n); K = J; if isempty(con), c = zeros(0, 1); q = c; return; end
  if given && nargout > 2, [c, q, J, K] = con(reshape(x, shape)); J = sparse(J).'; K = sparse(K).'; else, [c, q] = el_dealt(con, reshape(x, shape), 2); end
  c = full(double(c(:))); q = full(double(q(:))); el_check(isreal(c) && isreal(q), 'fmincon', 'the constraints must be real'); if isempty(c), c = zeros(0, 1); end, if isempty(q), q = zeros(0, 1); end
  if given, if isempty(J), J = sparse(0, n); end, if isempty(K), K = sparse(0, n); end, return; end, if nargout < 3, return; end
  J = zeros(numel(c), n); K = zeros(numel(q), n); d = eps^(1/3) * max(abs(x), 1); near = min(x - lo, hi - x) / 2; k = near > 1e-3 * d; d(k) = min(d(k), near(k)); ne = 2 * n;  % between the bounds when x is not too close to one
  for k = 1:n, y = x; y(k) = x(k) + d(k); up = y(k); [a, b] = con(reshape(y, shape)); y(k) = x(k) - d(k); [u, v] = con(reshape(y, shape)); J(:, k) = (a(:) - u(:)) / (up - y(k)); K(:, k) = (b(:) - v(:)) / (up - y(k)); end
  J(imag(J) ~= 0) = NaN; K(imag(K) ~= 0) = NaN; J = sparse(real(J)); K = sparse(real(K));  % a point beside x can be outside of the domain
end
% Sequential quadratic programming: steps from quadratic programs, a line search for the l1 merit function with a weight for
% each constraint, a second-order correction, and an l1 penalty where the linear constraints of a step have no solution.
% Ref: Powell, Lect. Notes Math. 630 (1978) 144; for the penalty and the tests at the end: Gill et al., SIAM Rev. 47 (2005) 99,
% sections 1.1 and 2.11.
% https://doi.org/10.1007/bfb0067703
% https://doi.org/10.1137/s0036144504446096
function [x, f, flag, it, ne, viol, last, first, w, g, W, why] = el_sequential(fun, x, con, p, st, given, tolc, maxit, maxf, shape)
  n = numel(x); none = inf(n, 1); keep = isfinite(p.b); A = p.A(keep, :); b = p.b(keep, 1); x = min(max(x, p.lo), p.hi); [f, g, ~, ne] = el_objective(fun, x, shape, st, -none, none); [c, h, J, K, more] = el_constraints(con, x, shape, given, p.lo, p.hi); ne = ne + more;
  t = max(1, norm(g, inf) / 100); f = f / t; g = g / t; mc = numel(c); mh = numel(h); v = [c; A * x - b]; e = [h; p.E * x - p.e]; m = numel(v); me = numel(e); nv = zeros(m, 1); nu = zeros(me, 1); W = eye(n); fresh = true; flag = 0; why = ''; last = 0; z = nv; y = nu; first = inf; again = 0; small = 0; short = 0; flat = 0; zl = zeros(n, 1); zu = zl;
  for it = 0:maxit
    G = [J; A]; E = [K; p.E]; viol = max([0; abs(e); v]); if ~all(isfinite([g; v; e; nonzeros(G); nonzeros(E)])), if it, x = old; f = oldf; viol = before; end, why = 'The search stopped at a point where the functions or their derivatives are not finite.'; break; end
    q = struct('A', G, 'b', -v, 'E', E, 'e', -e, 'lo', p.lo - x, 'hi', p.hi - x); [d, y, z, zl, zu, ok] = el_interior(sparse(W), g, q, 100); relaxed = ok ~= 1;
    if relaxed  % the linear constraints exclude each other: their violation gets a price
      r = 10 * max([1; nv; nu; norm(g, inf)]); k = 1:mc; ke = 1:mh; no = sparse(numel(b), mc + 2 * mh); u = zeros(mc + 2 * mh, 1);
      q = struct('A', [[J, -speye(mc), sparse(mc, 2 * mh)]; [A, no]], 'b', -v, 'E', [[K, sparse(mh, mc), -speye(mh), speye(mh)]; [p.E, sparse(numel(p.e), mc + 2 * mh)]], 'e', -e, 'lo', [p.lo - x; u], 'hi', [p.hi - x; u + inf]);
      [d, y, z, zl, zu, ok] = el_interior(blkdiag(sparse(W), 1e-8 * speye(numel(u))), [g; r + u], q, 100); if ok ~= 1, if ok == -2, flag = -2; end, why = 'The step could not be found.'; break; end, d = d(1:n, 1); zl = zl(1:n, 1); zu = zu(1:n, 1);
    end
    unit = max(1, (sum(abs(y)) + sum(z)) / max(1, m + me) / 100); rd = g + G' * z + E' * y - zl + zu; first = max(norm(rd, inf), norm(z .* v, inf)) / unit;
    if first <= st.tg && viol <= tolc, flag = 1; why = 'Local minimum found that satisfies the constraints.'; break; end
    if flat > 4 && viol <= tolc, flag = 3; why = 'The objective changes less than the tolerance, and the constraints are satisfied.'; break; end
    if (short > 10 || small > 1) && again == 0, W = eye(n); fresh = true; again = 1; short = 0; small = 0; continue; end  % a large W also gives small steps
    if short > 10, why = 'The search made no more progress before it reached the tolerances.'; break; end
    if small > 1 && viol <= tolc, flag = 2; why = 'The steps are smaller than the tolerance, and the constraints are satisfied.'; break; end
    if it == maxit, why = 'The number of iterations reached the limit.'; break; elseif ne >= maxf, why = 'The number of function evaluations reached the limit.'; break; end
    nv = max(z, (nv + z) / 2); nu = max(abs(y), (nu + abs(y)) / 2); price = @(v, e) nv' * max(v, 0) + nu' * abs(e); now = f + price(v, e); fall = g' * d - now + f; if relaxed, fall = fall + price(v + G * d, e + E * d); end
    a = 1; done = false; tiny = 10 * eps * max(1, abs(now));
    for j = 1:25
      xn = min(max(x + a * d, p.lo), p.hi); fn = el_value(fun, xn, shape) / t; [cn, hn] = el_constraints(con, xn, shape, given); vn = [cn; A * xn - b]; en = [hn; p.E * xn - p.e]; ne = ne + 1; new = fn + price(vn, en);
      if isfinite(new) && new <= now + 1e-4 * a * min(fall, 0) + tiny, done = true; break; end
      if j == 1 && ~relaxed && all(isfinite([vn; en]))  % a second-order correction
        q = struct('A', G, 'b', G * d - vn, 'E', E, 'e', E * d - en, 'lo', p.lo - x, 'hi', p.hi - x); [s, ~, ~, ~, ~, ok] = el_interior(sparse(W), g, q, 50);
        if ok == 1, xs = min(max(x + s, p.lo), p.hi); fn = el_value(fun, xs, shape) / t; [cn, hn] = el_constraints(con, xs, shape, given); ne = ne + 1; new = fn + price([cn; A * xs - b], [hn; p.E * xs - p.e]); if isfinite(new) && new <= now + 1e-4 * fall + tiny, xn = xs; done = true; break; end, end
      end
      if isfinite(new) && fall < 0, a = max(a / 10, min(a / 2, -a^2 * fall / 2 / (new - now - a * fall))); else, a = a / 4; end
    end
    if ~done, if fresh || again > 5, if viol <= tolc, flag = 2; why = 'The search found no better point near this one, and the constraints are satisfied.'; else, why = 'The search made no more progress before it reached the tolerances.'; end, break; end, W = eye(n); fresh = true; again = again + 1; continue; end
    old = x; oldf = f; before = viol; oldg = g + G' * z + E' * y; x = xn; last = a; if now - new <= tiny, flat = flat + 1; else, flat = 0; end, if a < 1e-3, short = short + 1; else, short = 0; end, if norm((x - old) ./ max(abs(x), 1), inf) <= st.tx, small = small + 1; else, small = 0; end
    [f, g, ~, more] = el_objective(fun, x, shape, st, -none, none); ne = ne + more; f = f / t; g = g / t; [c, h, J, K, more] = el_constraints(con, x, shape, given, p.lo, p.hi); ne = ne + more; v = [c; A * x - b]; e = [h; p.E * x - p.e];
    d = x - old; u = g + [J; A]' * z + [K; p.E]' * y - oldg; if fresh && d' * u > 0, W = max(1e-4, (u' * u) / (d' * u)) * eye(n); end, fresh = false;
    w = W * d; k = d' * w; if d' * u < 0.2 * k, r = 0.8 * k / (k - d' * u); u = r * u + (1 - r) * w; end, if k > 0 && d' * u > 0, W = W - (w * w') / k + (u * u') / (d' * u); W = (W + W') / 2; end
  end
  w = struct('z', t * z, 'y', t * y, 'lower', t * zl, 'upper', t * zu); f = t * f; g = t * g; W = t * W; first = t * first;
end
% A primal-dual interior point method with a line search for the l1 merit function.
% Ref: Nocedal & Wright (2006), Algorithm 19.2, with eq. 18.36 for the penalty nu and 19.25 for the shift; without second
% derivatives with the damped update of Powell, Lect. Notes Math. 630 (1978) 144.
% https://doi.org/10.1007/bfb0067703
function [x, f, flag, out, lambda, g, W] = el_constrained(fun, x0, con, p, st, o, hessian, l)
  shape = size(x0); n = numel(x0); I = speye(n); x = min(max(double(x0(:)), p.lo), p.hi); none = inf(n, 1); fixed = p.lo == p.hi; kl = find(isfinite(p.lo) & ~fixed); ku = find(isfinite(p.hi) & ~fixed); keep = isfinite(p.b); given = el_opton(el_optany(o, {'SpecifyConstraintGradient', 'GradConstr'}, false));
  st.hess = st.grad && isequal(hessian, 'output'); exact = st.hess || isa(hessian, 'function_handle'); LA = p.A(keep, :); Lb = p.b(keep, 1); E2 = [p.E; I(fixed, :)]; e2 = [p.e; p.lo(fixed, 1)]; B = [-I(kl, :); I(ku, :)]; bb = [-p.lo(kl, 1); p.hi(ku, 1)];
  maxit = el_optany(o, {'MaxIterations', 'MaxIter'}, 1000); if ~isnumeric(maxit), maxit = 1000; end, maxf = el_optany(o, {'MaxFunctionEvaluations', 'MaxFunEvals'}, max(3000, 100 * n)); if ~isnumeric(maxf), maxf = 3000; end, tolc = el_optany(o, {'ConstraintTolerance', 'TolCon'}, 1e-6);
  [f, g, H, ne] = el_objective(fun, x, shape, st, -none, none); [c, h, J, K, more] = el_constraints(con, x, shape, given, p.lo, p.hi); ne = ne + more; el_check(isfinite(f) && all(isfinite([c; h])), 'fmincon', 'the functions are not finite at the start point');
  % On a bound a derivative can be infinite, as that of sqrt(x) at 0. The search then starts inside of the bounds, and slack variables that are the distances keep it there.
  inside = ~all(isfinite([g; nonzeros(J); nonzeros(K)])) && all(isfinite(x));
  if inside
    gap = min(0.01 * max(1, abs(x)), 0.25 * (p.hi - p.lo)); gap(fixed) = 0; x = min(max(x, p.lo + gap), p.hi - gap);
    [f, g, H, more] = el_objective(fun, x, shape, st, -none, none); [c, h, J, K, extra] = el_constraints(con, x, shape, given, p.lo, p.hi); ne = ne + more + extra; el_check(isfinite(f) && all(isfinite([c; h])), 'fmincon', 'the functions are not finite at the start point');
  end
  t = max(1, norm(g, inf) / 100); f = f / t; g = g / t; G = [J; LA; B]; v = [c; LA * x - Lb; B * x - bb]; E = [K; E2]; e = [h; E2 * x - e2]; mc = numel(c); mh = numel(h); m = numel(v); r = 1:m - size(B, 1); q = numel(r)+1:m; s = max(-v, 1); if inside, s(q) = -v(q, 1); end, z = ones(m, 1); y = zeros(numel(e), 1); W = I; nu = 1; flag = 0; mu = 1; best = inf; slow = 0; last = 0; again = 0; stuck = 0; why = ''; viol = 0; small = [0 0]; F = [];
  for it = 0:maxit
    rd = g + E' * y + G' * z; rg = v + s; if ~all(isfinite([rd; e; rg; z; y])), diverged = ~all(isfinite(x)) || all(isfinite([g; e; v; nonzeros(G); nonzeros(E)])); if it, x = old; end, f = el_value(fun, x, shape) / t;
      if viol > tolc && diverged, flag = -2; else, why = 'The search stopped at a point where the functions or their derivatives are not finite.'; end, break;  % constraints without a solution give multipliers and steps without a limit
    end, unit = max(1, (sum(abs(y)) + sum(z)) / max(1, numel(y) + m) / 100); viol = max([0; abs(e); v]); err = max([norm(rd, inf) / unit; norm(e, inf); norm(rg, inf); norm(s .* z, inf) / unit]);
    if err < 0.9 * best, best = err; slow = 0; else, slow = slow + 1; end, good = norm(rd, inf) / unit <= st.tg && viol <= tolc && norm(s .* z, inf) / unit <= st.tg; if err <= 1e-9 || (good && (slow > 2 || it == maxit)), flag = 1; why = 'Local minimum found that satisfies the constraints.'; break; end
    if it == maxit, why = 'The number of iterations reached the limit.'; break; elseif ne >= maxf, why = 'The number of function evaluations reached the limit.'; break; end
    % The error can stay above the tolerance, for example because of rounding in the differences that give the gradient.
    if slow > 8 && viol <= tolc && norm(s .* z, inf) / unit <= max(st.tg, 1e-9)
      if small(1) > 2, flag = 2; why = 'The steps are smaller than the tolerance, and the constraints are satisfied.'; break; end
      if small(2) > 2, flag = 3; why = 'The objective changes less than the tolerance, and the constraints are satisfied.'; break; end
    end
    if slow > 60 || ~isfinite(err), if viol > tolc, flag = -2; else, why = 'The search made no more progress before it reached the tolerances.'; end, break; end
    % Steps near 0 mean that the slack variables block the way: they and the multipliers start again from this point.
    if last < 1e-6, stuck = stuck + 1; else, stuck = 0; end
    if stuck > 2 && it && again < 5, again = again + 1; stuck = 0; s = max(-v, 1); if inside, s(q) = -v(q, 1); end, z = ones(m, 1); y = zeros(numel(e), 1); rd = g + G' * z; rg = v + s; nu = 1; best = inf; slow = 0; if ~exact, W = I; end, end
    if exact
      if ~st.hess, H = hessian(reshape(x, shape), struct('ineqnonlin', t * z(1:mc, 1), 'eqnonlin', t * y(1:mh, 1))); end, W = sparse(double(H)) / t; W = (W + W') / 2;
    end
    if m, mu = max(1e-13, 0.1 * (s' * z) / m); if last < 0.1 && it, mu = min(10 * mu, 1); end, else, mu = 0; end, w = z ./ s; shift = 0;
    for j = 1:25  % a multiple of I makes the step a direction of descent
      F = el_interiorfactor(W + shift * I, B, E, G(r, :), w, r, q, F); [dx, dy, dz, ds] = el_interiorstep(F, B, G, z, w, rd, e, rg, s .* z - mu, r, q); curve = dx' * (W * dx) + shift * (dx' * dx) + sum(w .* (G * dx).^2);
      if all(isfinite(dx)) && curve >= 1e-12 * (dx' * dx), break; end, shift = max(10 * shift, 1e-6 * max(1, norm(W, 1)));
    end
    ap = el_interiorlength(s, ds, z, max(dz, 0), 0.995); ad = el_interiorlength(s, max(ds, 0), z, dz, 0.995); short = sum(abs(e)) + sum(abs(rg)); slope = g' * dx - mu * sum(ds ./ s); if short > 0, nu = max(nu, (slope + max(dx' * (W * dx), 0) / 2) / (0.9 * short)); end
    now = f - mu * sum(log(s)) + nu * short; fall = slope - nu * short; a = ap;
    tried = false; enough = 1e-4 * fall; tiny = 10 * eps * abs(now);
    for j = 1:30
      xn = x + a * dx; sn = s + a * ds; [fn, vn, en, new] = el_merit(fun, con, xn, sn, shape, given, t, mu, nu, LA, Lb, B, bb, E2, e2); ne = ne + 1; if isfinite(new) && new <= now + a * enough + tiny, break; end
      % When the constraints are worse after the first step, a second-order correction. Ref: Nocedal & Wright (2006), Algorithm 15.2.
      if ~tried && all(isfinite([vn; en])) && sum(abs(en)) + sum(abs(vn + sn)) > (1 - a) * short
        tried = true; [px, ~, ~, ps] = el_interiorstep(F, B, G, z, w, zeros(n, 1), en, vn + sn, zeros(m, 1), r, q);
        if all(sn + ps > 0.005 * s), [~, ~, ~, new] = el_merit(fun, con, xn + px, sn + ps, shape, given, t, mu, nu, LA, Lb, B, bb, E2, e2); ne = ne + 1; if isfinite(new) && new <= now + a * enough + tiny, xn = xn + px; sn = sn + ps; break; end, end
      end
      a = a / 2;
    end
    last = a; old = x; oldf = f; oldg = g + E' * (y + ad * dy) + G' * (z + ad * dz); x = xn; s = max(sn, realmin); y = y + ad * dy; z = z + ad * dz; [f, g, H, more] = el_objective(fun, x, shape, st, -none, none); ne = ne + more; f = f / t; g = g / t;
    tests = [norm((x - old) ./ max(abs(x), 1), inf) <= st.tx, abs(f - oldf) <= st.tf * max(1 / t, abs(f))]; small = (small + 1) .* tests;  % how many steps in a row were small
    [c, h, J, K, more] = el_constraints(con, x, shape, given, p.lo, p.hi); ne = ne + more; G = [J; LA; B]; v = [c; LA * x - Lb; B * x - bb]; E = [K; E2]; e = [h; E2 * x - e2]; s = max(s, -v);
    if ~exact
      d = x - old; u = g + E' * y + G' * z - oldg; b = W * d; k = d' * b; if d' * u < 0.2 * k, th = 0.8 * k / (k - d' * u); u = th * u + (1 - th) * b; end
      if k > 0 && d' * u > 0, if it == 0, W = (u' * u) / (d' * u) * I; b = W * d; k = d' * b; end, W = full(W) - (b * b') / k + (u * u') / (d' * u); W = sparse((W + W') / 2); end
    end
  end
  z = t * z; y = t * y; f = t * f; g = t * g; W = full(t * W); lambda = l; lambda.ineqnonlin = z(1:mc, 1); a = numel(Lb); w = zeros(numel(p.b), 1); w(keep) = z(mc+1:mc+a, 1); lambda.ineqlin = w; lambda.eqnonlin = y(1:mh, 1); k = numel(p.e); lambda.eqlin = y(mh+1:mh+k, 1);
  u = zeros(n, 1); u(fixed) = y(mh+k+1:end, 1); lo = max(-u, 0); hi = max(u, 0); lo(kl) = z(mc+a+1:mc+a+numel(kl), 1); hi(ku) = z(mc+a+numel(kl)+1:end, 1); lambda.lower = lo; lambda.upper = hi; x = reshape(min(max(x, p.lo), p.hi), shape);
  out = struct('iterations', it, 'funcCount', ne, 'constrviolation', viol, 'stepsize', last, 'algorithm', 'interior-point', 'firstorderopt', norm(t * rd, inf), 'cgiterations', 0, 'message', why);
end
function [f, v, e, phi] = el_merit(fun, con, x, s, shape, given, t, mu, nu, LA, Lb, B, bb, E2, e2)
  f = el_value(fun, x, shape) / t; [c, h] = el_constraints(con, x, shape, given); v = [c; LA * x - Lb; B * x - bb]; e = [h; E2 * x - e2]; phi = f - mu * sum(log(s)) + nu * (sum(abs(e)) + sum(abs(v + s)));
end
function [f, x] = el_value(fun, x, shape), f = el_realvalue(el_dealt(fun, reshape(x, shape), 1)); end
% The first n outputs. A handle such as @(x) deal(f(x), g(x)) gives only all of its outputs together.
function varargout = el_dealt(fun, x, n)
  try, [varargout{1:n}] = fun(x);
  catch e
    if ~strcmp(e.identifier, 'EigenKleid:deal:narginNargoutMismatch'), rethrow(e); end
    try, [varargout{1:2*n}] = fun(x); catch, if n > 1, rethrow(e); end, [varargout{1:3}] = fun(x); end
  end
end
)EL";

template <typename Config>
void Lib<Config>::registerProgramming(In& in) {
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse) {
    const auto vector = [](const Array& a) {
      const std::vector<double> v = a.full().template convertedTo<double>();
      return Simplex::Vec(Eigen::Map<const Simplex::Vec>(v.data(), Eigen::Index(v.size())));
    };
    const auto column = [](const Simplex::Vec& v) {
      return Array::make(ClassId::Double, {v.size(), 1}, std::vector<double>(v.data(), v.data() + v.size()));
    };
    // F = el_quasidefinite(K, n, F of a similar matrix) and x = el_quasidefinite(F, b)
    in.addFunction(
        "el_quasidefinite",
        [vector, column](In&, Values& a, int) {
          nargs(a, 2, 4);
          if (a[0].is(ClassId::Object))
            return one(column(dynamic_cast<const QuasidefiniteSolver&>(*a[0].object()).solve(vector(a[1]))));
          return one(Array::object(std::make_shared<QuasidefiniteSolver>(
              SparseOps<Config>::template storageAs<double>(a[0]).template cast<double>(), count(a[1]),
              a.size() > 2 && a[2].is(ClassId::Object) ? dynamic_cast<const QuasidefiniteSolver*>(a[2].object().get())
                                                       : nullptr,
              a.size() > 3 ? num(a[3]) : 1e-12)));
        },
        true);
    // [x, status, iterations, d, y] = el_simplex(A, c, rowLo, rowHi, lo, hi, maxIterations)
    in.addFunction(
        "el_simplex",
        [vector, column](In& in, Values& a, int) -> Values {
          nargs(a, 7, 7);
          const Simplex::Columns A = SparseOps<Config>::template storageAs<double>(
              a[0].isSparse() ? a[0] : SparseOps<Config>::fromDense(a[0]));
          Simplex s(A, vector(a[1]), vector(a[2]), vector(a[3]), vector(a[4]), vector(a[5]));
          if (const double limit = num(a[6]); std::isfinite(limit)) s.maxIterations = size_t(std::max(limit, 0.0));
          s.check = [&in] { in.checkInterrupt(); };
          const Simplex::Status status = s.solve();
          return {column(s.x()), number(double(status)), number(double(s.iterations())), column(s.reducedCosts()),
                  column(s.multipliers())};
        },
        true);
    // [x, status, nodes, bound, solutions] = el_branch(A, c, rowLo, rowHi, lo, hi, whole, [gaps, nodes, seconds], x0)
    in.addFunction(
        "el_branch",
        [vector, column](In& in, Values& a, int) -> Values {
          nargs(a, 9, 9);
          const Simplex::Columns A =
              SparseOps<Config>::template storageAs<double>(a[0].isSparse() ? a[0] : SparseOps<Config>::fromDense(a[0]))
                  .template cast<double>();
          IntegerProgram::Problem p{A, vector(a[1]), vector(a[2]), vector(a[3]), vector(a[4]), vector(a[5]), {}};
          for (double v : a[6].full().template convertedTo<double>()) p.whole.push_back(v != 0);
          IntegerProgram b(std::move(p));
          const Simplex::Vec o = vector(a[7]);
          b.relativeGap = o[0];
          b.absoluteGap = o[1];
          b.maxNodes = std::isfinite(o[2]) ? size_t(std::max(o[2], 0.0)) : size_t(1e7);
          if (std::isfinite(o[2])) b.maxOpenNodes = b.maxNodes;
          b.maxSeconds = o[3];
          b.check = [&in] { in.checkInterrupt(); };
          const BranchAndBound::Status status = b.solve(vector(a[8]));
          return {column(b.x()), number(double(status)), number(double(b.nodes())), number(b.bound()),
                  number(double(b.solutions()))};
        },
        true);
    for (const char* s : {programmingLinear, programmingInteger, programmingQuadratic, programmingNonlinear})
      in.addScriptFunctions(s);
  }
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryProgramming_H
