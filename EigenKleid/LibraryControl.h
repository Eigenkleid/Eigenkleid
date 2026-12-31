// EigenKleid: transfer functions, state-space models and control design in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryControl_H
#define EigenKleid_LibraryControl_H

namespace EigenKleid {
namespace internal {

// ---- models ----
static constexpr const char controlModels[] = R"EL(
% What transfer functions and state-space models have in common. The functions for models are methods, so that names such as step and zero stay free.
classdef lti
  properties, Ts = 0; end
  methods
    function s = set.Ts(s, v), el_check(isnumeric(v) && isscalar(v) && isreal(v) && v >= 0 && isfinite(v), 'lti', 'the sampling time must be a nonnegative number'); s.Ts = double(v); end
    function p = pole(s), if isa(s, 'tf'), p = roots(s.Denominator{1}); else, p = eig(s.A); end, p = reshape(p, [], 1); end
    function [z, k] = zero(s), if isa(s, 'tf'), z = reshape(roots(s.Numerator{1}), [], 1); k = s.Numerator{1}(1) / s.Denominator{1}(1); else, el_ctlsiso(s, 'zero'); [z, k] = el_ctlzeros(s.A, s.B, s.C, s.D); end, end
    function varargout = pzmap(s)
      p = pole(s); z = zero(s); if nargout > 0, varargout = {p, z}; return; end, plot(real(p), imag(p), 'x', real(z), imag(z), 'o'); xlabel('Real axis'); ylabel('Imaginary axis'); grid('on');
    end
    function k = dcgain(s), if isa(s, 'tf'), x = double(s.Ts > 0); k = polyval(s.Numerator{1}, x) / polyval(s.Denominator{1}, x); else, k = freqresp(s, 0); end, end
    function tf = isstable(s), p = pole(s); if s.Ts > 0, tf = all(abs(p) < 1); else, tf = all(real(p) < 0); end, end
    % The natural frequencies and the damping of the poles; a discrete pole p stands for log(p) / Ts.
    function varargout = damp(s), [varargout{1:nargout}] = el_damping(pole(s), s.Ts); end
    function h = freqresp(s, w)
      el_check(isfloat(w) && (isempty(w) || isvector(w)), 'freqresp', 'the frequencies must be a floating point vector'); w = double(reshape(w, 1, [])); x = 1i * w; if s.Ts > 0, x = exp(x * s.Ts); end
      if isa(s, 'tf'), h = reshape(polyval(s.Numerator{1}, x) ./ polyval(s.Denominator{1}, x), 1, 1, []); return; end
      n = size(s.A, 1); h = complex(zeros([size(s.D) numel(w)])); for k = 1:numel(w), M = x(k) * eye(n) - s.A; if n > 0 && rcond(M) < eps ^ 2, h(:, :, k) = Inf; else, h(:, :, k) = s.C * (M \ s.B) + s.D; end, end, if isreal(s.A) && isreal(s.B) && isreal(s.C) && isreal(s.D) && ~any(w), h = real(h); end
    end
    function varargout = nyquist(varargin)
      [s, spec, w] = el_ctlargs('nyquist', varargin); if nargout > 0, w = el_ctlfreq(s{1}, w, 'nyquist'); h = freqresp(s{1}, w); if size(h, 1) * size(h, 2) == 1, h = h(:); end, varargout = {real(h), imag(h), w}; return; end
      a = {}; for k = 1:numel(s), el_ctlsiso(s{k}, 'nyquist'); h = freqresp(s{k}, el_ctlfreq(s{k}, w, 'nyquist')); h = h(:); h = [conj(h); flipud(h)]; a = [a {real(h), imag(h)} spec{k}]; end, plot(a{:}, -1, 0, 'r+'); xlabel('Real axis'); ylabel('Imaginary axis'); grid('on');
    end
    function varargout = bode(varargin)
      [s, spec, w, more] = el_ctlargs('bode', varargin); if nargout > 0, w = el_ctlfreq(s{1}, w, 'bode'); [m, p] = el_ctlbode(s{1}, w); varargout = {m, p, w}; return; end
      a = {}; b = {}; for k = 1:numel(s), el_ctlsiso(s{k}, 'bode'); v = el_ctlfreq(s{k}, w, 'bode'); [m, p] = el_ctlbode(s{k}, v); a = [a {v, 20 * log10(m(:))} spec{k}]; b = [b {v, p(:)} spec{k}]; end
      subplot(2, 1, 1); semilogx(a{:}, more{:}); ylabel('Magnitude (dB)'); grid('on'); subplot(2, 1, 2); semilogx(b{:}, more{:}); xlabel('Frequency (rad/s)'); ylabel('Phase (degrees)'); grid('on');
    end
    function varargout = step(varargin), [varargout{1:nargout}] = el_ctlresponse('step', varargin); end
    function varargout = impulse(varargin), [varargout{1:nargout}] = el_ctlresponse('impulse', varargin); end
    % The roots of d(s) + k n(s) in one column for each gain; a row follows the root that is nearest to the last one.
    function varargout = rlocus(s, k)
      el_ctlsiso(s, 'rlocus'); s = tf(s); n = s.Numerator{1}; d = s.Denominator{1}; el_check(numel(n) <= numel(d), 'rlocus', 'the numerator must not have a higher degree than the denominator'); if nargin < 2, k = [0 logspace(-3, 3, 126) * max(abs(d)) / max(abs(n))]; end, el_check(isfloat(k) && isvector(k) && isreal(k), 'rlocus', 'the gains must be a real vector');
      k = reshape(k, 1, []); n = [zeros(1, numel(d) - numel(n)) n]; m = numel(d) - 1; r = complex(Inf(m, numel(k)));
      for j = 1:numel(k)
        q = roots(d + k(j) * n); if j == 1, r(1:numel(q), 1) = q; continue; end, open = true(1, m); for i = 1:numel(q), e = abs(r(:, j-1) - q(i)); e(~open) = Inf; f = find(open, 1); [v, b] = min(e); if isfinite(v), f = b; end, r(f, j) = q(i); open(f) = false; end
      end
      if ~any(imag(r(:))), r = real(r); end, if nargout > 0, varargout = {r, k}; return; end, plot(real(r.'), imag(r.')); xlabel('Real axis'); ylabel('Imaginary axis'); grid('on');
    end
    % sign is -1 for a negative feedback of b around a, and 1 for a positive one.
    function s = feedback(a, b, sign)
      if nargin < 3, sign = -1; end, el_check(isnumeric(sign) && isscalar(sign) && abs(sign) == 1, 'feedback', 'the sign must be 1 or -1'); [a, b] = el_ctlpair(a, b, 'feedback');
      if isa(a, 'tf'), n = conv(a.Numerator{1}, b.Denominator{1}); d = conv(a.Denominator{1}, b.Denominator{1}); s = tf(n, el_ctladd(d, -sign * conv(a.Numerator{1}, b.Numerator{1})), a.Ts); return; end
      el_check(size(b.D, 2) == size(a.D, 1) && size(b.D, 1) == size(a.D, 2), 'feedback', 'the numbers of inputs and outputs do not agree'); E = eye(size(a.D, 1)) - sign * a.D * b.D; el_check(rcond(E) > eps, 'feedback', 'the loop has no solution'); M = inv(E); u = eye(size(a.D, 2)) + sign * b.D * M * a.D;
      s = ss([a.A + sign * a.B * b.D * M * a.C, sign * a.B * u * b.C; b.B * M * a.C, b.A + sign * b.B * M * a.D * b.C], [a.B * u; b.B * M * a.D], [M * a.C, sign * M * a.D * b.C], M * a.D, a.Ts);
    end
    function s = series(a, b), s = mtimes(b, a); end
    function s = parallel(a, b), s = plus(a, b); end
    function s = mtimes(a, b)
      [a, b] = el_ctlpair(a, b, 'mtimes'); if isa(a, 'tf'), s = tf(conv(a.Numerator{1}, b.Numerator{1}), conv(a.Denominator{1}, b.Denominator{1}), a.Ts); return; end
      if isscalar(a.D) && size(b.D, 1) > 1 && isempty(a.A), a = ss(a.D * eye(size(b.D, 1)), a.Ts); elseif isscalar(b.D) && size(a.D, 2) > 1 && isempty(b.A), b = ss(b.D * eye(size(a.D, 2)), b.Ts); end
      el_check(size(a.D, 2) == size(b.D, 1), 'mtimes', 'the numbers of inputs and outputs do not agree'); s = ss([b.A, zeros(size(b.A, 1), size(a.A, 1)); a.B * b.C, a.A], [b.B; a.B * b.D], [a.D * b.C, a.C], a.D * b.D, a.Ts);
    end
    function s = plus(a, b)
      [a, b] = el_ctlpair(a, b, 'plus');
      if isa(a, 'tf'), n = a.Numerator{1}; d = a.Denominator{1}; m = b.Numerator{1}; e = b.Denominator{1}; if ~isequal(d, e), n = conv(n, e); m = conv(m, d); d = conv(d, e); end, s = tf(el_ctladd(n, m), d, a.Ts); return; end
      el_check(isequal(size(a.D), size(b.D)), 'plus', 'the numbers of inputs and outputs do not agree'); s = ss(blkdiag(a.A, b.A), [a.B; b.B], [a.C, b.C], a.D + b.D, a.Ts);
    end
    function s = uplus(s), end
    function s = uminus(s), if isa(s, 'tf'), s = tf(-s.Numerator{1}, s.Denominator{1}, s.Ts); else, s = ss(s.A, s.B, -s.C, -s.D, s.Ts); end, end
    function s = minus(a, b), s = plus(a, uminus(b)); end
    function s = times(a, b), el_check(isscalar(a) && isscalar(b), 'times', 'only a number can be the other factor'); s = mtimes(a, b); end
    function s = inv(a)
      if isa(a, 'tf'), el_check(any(a.Numerator{1}), 'inv', 'the model is zero'); s = tf(a.Denominator{1}, a.Numerator{1}, a.Ts); return; end
      el_check(size(a.D, 1) == size(a.D, 2) && rcond(a.D) > eps, 'inv', 'the matrix D must have an inverse'); s = ss(a.A - a.B * (a.D \ a.C), a.B / a.D, -(a.D \ a.C), inv(a.D), a.Ts);
    end
    function s = mrdivide(a, b), [a, b] = el_ctlpair(a, b, 'mrdivide'); s = mtimes(a, inv(b)); end
    function s = mldivide(a, b), [a, b] = el_ctlpair(a, b, 'mldivide'); s = mtimes(inv(a), b); end
    function s = rdivide(a, b), s = mrdivide(a, b); end
    function s = ldivide(a, b), s = mldivide(a, b); end
    function s = mpower(a, n)
      el_check(isnumeric(n) && isscalar(n) && isreal(n) && n == fix(n), 'mpower', 'the exponent must be an integer'); if n < 0, a = inv(a); n = -n; end, if n == 0, s = el_ctlpair(1, a, 'mpower'); return; end, s = a; for k = 2:n, s = mtimes(s, a); end
    end
    function s = power(a, n), s = mpower(a, n); end
    function varargout = ssdata(s), if isa(s, 'tf'), s = ss(s); end, varargout = {s.A, s.B, s.C, s.D, s.Ts}; end
    % Cells as in the properties, or vectors with 'v'.
    function [n, d, Ts] = tfdata(s, form)
      s = tf(s); n = s.Numerator{1}; d = s.Denominator{1}; m = max(numel(n), numel(d)); n = [zeros(1, m - numel(n)) n]; d = [zeros(1, m - numel(d)) d]; Ts = s.Ts; if nargin < 2, n = {n}; d = {d}; else, el_check(el_istext(form) && strcmp(form, 'v'), 'tfdata', 'the option must be ''v'''); end
    end
    % Cancels the zeros that are poles too, up to a relative distance tol.
    function s = minreal(s, tol)
      el_check(isa(s, 'tf'), 'minreal', 'only transfer functions are supported'); if nargin < 2, tol = sqrt(eps); end, z = zero(s); p = pole(s); k = s.Numerator{1}(1) / s.Denominator{1}(1); j = 1; if ~any(s.Numerator{1}), s = tf(0, 1, s.Ts); return; end
      while j <= numel(z), [e, i] = min(abs(p - z(j))); if ~isempty(e) && e <= tol * max(1, abs(z(j))), z(j) = []; p(i) = []; else, j = j + 1; end, end, s = tf(k * el_poly(z), el_poly(p), s.Ts);
    end
  end
end
classdef tf < lti
  properties, Numerator = {0}; Denominator = {1}; end
  properties (Dependent, SetAccess = private), Variable; end
  properties (Dependent, Hidden), num; den; end
  methods
    function s = tf(n, d, Ts)
      if nargin == 0, return; end
      if isa(n, 'zpk'), s = tf(n.Numerator{1}, n.Denominator{1}, n.Ts); return; end, if isa(n, 'tf'), s = n; return; end, if isa(n, 'ss'), el_ctlsiso(n, 'tf'); Ts = n.Ts; [n, d] = ss2tf(n.A, n.B, n.C, n.D); s = tf(n, d, Ts); return; end
      if el_istext(n), el_check(any(strcmp(n, {'s', 'z'})), 'tf', 'the variable must be s or z'); if strcmp(n, 'z'), el_check(nargin > 1, 'tf', 'the variable z needs a sampling time'); s.Ts = d; el_check(d > 0, 'tf', 'the sampling time must be positive'); else, el_check(nargin < 2, 'tf', 'the variable s has no sampling time'); end, s.Numerator = {[1 0]}; return; end
      if nargin < 2, d = 1; end, if iscell(n) && isscalar(n), n = n{1}; end, if iscell(d) && isscalar(d), d = d{1}; end, el_check(~iscell(n) && ~iscell(d), 'tf', 'only one input and one output are supported');
      el_check(isnumeric(n) && isnumeric(d) && isvector(n) && isvector(d) && any(d) && all(isfinite(n)) && all(isfinite(d)), 'tf', 'the coefficients must be finite vectors with a nonzero denominator'); n = double(reshape(n, 1, [])); d = double(reshape(d, 1, []));
      s.Numerator = {n(max([find(n, 1), numel(n) * ~any(n)]):end)}; s.Denominator = {d(find(d, 1):end)}; if nargin > 2, s.Ts = Ts; end
    end
    function v = get.Variable(s), if s.Ts > 0, v = 'z'; else, v = 's'; end, end
    function v = get.num(s), v = s.Numerator; end
    function v = get.den(s), v = s.Denominator; end
    function s = set.num(s, v), s.Numerator = v; end
    function s = set.den(s, v), s.Denominator = v; end
  end
end
% A transfer function that knows its zeros, poles and gain. Operations with it give transfer functions.
classdef zpk < tf
  properties (SetAccess = private), Z = {zeros(0, 1)}; P = {zeros(0, 1)}; K = 0; end
  methods
    function s = zpk(z, p, k, Ts)
      if nargin == 0, z = []; p = []; k = 0; end, if nargin < 4, Ts = 0; end
      if nargin == 1 && isa(z, 'lti'), el_ctlsiso(z, 'zpk'); Ts = z.Ts; p = pole(z); [z, k] = zero(z); elseif nargin == 1, k = z; z = []; p = []; else, el_check(nargin ~= 2, 'zpk', 'zeros, poles and a gain are needed'); end
      if iscell(z) && isscalar(z), z = z{1}; end, if iscell(p) && isscalar(p), p = p{1}; end, el_check(isnumeric(z) && isnumeric(p) && (isempty(z) || isvector(z)) && (isempty(p) || isvector(p)) && isnumeric(k) && isscalar(k), 'zpk', 'the zeros and poles must be vectors, and the gain a number');
      s@tf(double(k) * poly(double(z(:))), poly(double(p(:))), Ts); s.Z = {double(z(:))}; s.P = {double(p(:))}; s.K = double(k);
    end
    function p = pole(s), p = s.P{1}; end
    function [z, k] = zero(s), z = s.Z{1}; k = s.K; end
    function [z, p, k, Ts] = zpkdata(s, form), z = s.Z; p = s.P; k = s.K; Ts = s.Ts; if nargin > 1, el_check(el_istext(form) && strcmp(form, 'v'), 'zpkdata', 'the option must be ''v'''); z = z{1}; p = p{1}; end, end
  end
end
classdef ss < lti
  properties, A = []; B = zeros(0, 1); C = zeros(1, 0); D = 0; end
  properties (Dependent, Hidden), a; b; c; d; end
  methods
    function v = get.a(s), v = s.A; end
    function v = get.b(s), v = s.B; end
    function v = get.c(s), v = s.C; end
    function v = get.d(s), v = s.D; end
    function s = ss(A, B, C, D, Ts)
      if nargin == 0, return; end, if isa(A, 'ss'), s = A; return; end
      if isa(A, 'tf'), t = A.Ts; [A, B, C, D] = tf2ss(A.Numerator{1}, A.Denominator{1}); s = ss(A, B, C, D, t); return; end
      if nargin < 3, if nargin > 1, s.Ts = B; end, D = A; A = []; B = zeros(0, size(D, 2)); C = zeros(size(D, 1), 0); end, el_check(nargin ~= 3, 'ss', 'the matrices A, B, C and D are needed');
      if isempty(A), A = zeros(0); end, el_check(isnumeric(A) && isnumeric(B) && isnumeric(C) && isnumeric(D) && ismatrix(A) && size(A, 1) == size(A, 2), 'ss', 'the matrices must be numeric and A must be square'); if isempty(A), if isempty(B), B = zeros(0, size(D, 2)); end, if isempty(C), C = zeros(size(D, 1), 0); end, end
      if isscalar(D) && D == 0, D = zeros(size(C, 1), size(B, 2)); end, el_check(size(B, 1) == size(A, 1) && size(C, 2) == size(A, 1) && isequal(size(D), [size(C, 1) size(B, 2)]), 'ss', 'the sizes of the matrices do not agree');
      s.A = full(double(A)); s.B = full(double(B)); s.C = full(double(C)); s.D = full(double(D)); if nargin > 4, s.Ts = Ts; end
    end
  end
end
)EL";

// ---- parts of the models' methods, and functions of matrices ----
static constexpr const char controlFunctions[] = R"EL(
function el_ctlsiso(s, name), el_check(isa(s, 'tf') || isscalar(s.D), name, 'only one input and one output are supported'); end
function c = el_ctladd(a, b), n = max(numel(a), numel(b)); c = [zeros(1, n - numel(a)) a] + [zeros(1, n - numel(b)) b]; end
% Both operands as models of one class; a number has the sampling time of the other one.
function [a, b] = el_ctlpair(a, b, name)
  if isnumeric(a), a = el_ctlgain(a, b, name); elseif isnumeric(b), b = el_ctlgain(b, a, name); end, el_check(isa(a, 'lti') && isa(b, 'lti'), name, 'the operands must be models or numbers'); el_check(a.Ts == b.Ts, name, 'the sampling times must agree'); if isa(a, 'ss') || isa(b, 'ss'), a = ss(a); b = ss(b); end
end
% The poles are the eigenvalues of a matrix, or the roots of a polynomial.
function varargout = damp(A), narginchk(1, 1); el_check(isfloat(A) && ismatrix(A) && (isrow(A) || size(A, 1) == size(A, 2)), 'damp', 'a model, a square matrix or a polynomial is needed'); if isrow(A) && ~isscalar(A), p = roots(A); else, p = eig(A); end, [varargout{1:nargout}] = el_damping(p, 0); end
function varargout = el_damping(p, Ts)
  q = p; if Ts > 0, q = log(complex(p)) / Ts; end, w = abs(q); d = -cos(angle(q)); d(w == 0) = -1; [w, i] = sort(w); d = d(i); p = p(i); if nargout > 0, varargout = {w, d, p}; return; end
  fprintf('%24s %12s %12s\n', 'Pole', 'Damping', 'Frequency'); for k = 1:numel(p), fprintf('%24s %12.4g %12.4g\n', num2str(p(k)), d(k), w(k)); end
end
function g = el_ctlgain(k, s, name), if isa(s, 'tf') && isscalar(k), g = tf(k, 1, s.Ts); else, el_check(ismatrix(k) && ~isempty(k), name, 'the gain must be a matrix'); g = ss(k, s.Ts); end, end
% Systems, each with an optional line specification, at most one array, and pairs of names and values for all lines.
function [s, spec, v, more] = el_ctlargs(name, a)
  s = {}; spec = {}; v = []; got = false; more = {};
  for k = 1:numel(a), if got && nargout > 3 && el_istext(a{k}) && mod(numel(a) - k, 2) == 1, more = a(k:end); return; end, if isa(a{k}, 'lti'), s{end+1} = a{k}; spec{end+1} = {}; elseif el_istext(a{k}) && ~isempty(s), spec{end} = a(k); else, el_check(~got && (iscell(a{k}) || isfloat(a{k})) && ~isempty(s), name, 'the arguments must be models, line specifications and one floating point array'); v = a{k}; got = true; end, end
end
% The zeros and the gain of c (s I - A)^-1 b + d. With the first Markov parameter g = c A^(r-1) b that is not zero, the output stays zero for the feedback u = -c A^r x / g on the space where c x = ... = c A^(r-1) x = 0; the zeros are the eigenvalues there.
function [z, g] = el_ctlzeros(A, b, c, d)
  n = size(A, 1); z = zeros(0, 1); g = d; if d ~= 0, if n > 0, z = eig(A - b * c / d); end, return; end, O = zeros(0, n); v = c;
  for r = 1:n, O(r, :) = v; g = v * b; if abs(g) > 10 * n * eps * norm(v) * norm(b), if r == n, return; end, V = null(O); z = eig(V' * (A - b * (v * A) / g) * V); return; end, v = v * A; end, g = 0;
end
function [m, p] = el_ctlbode(s, w)
  h = freqresp(s, w); m = abs(h); if ~isa(s, 'tf') && ~isscalar(s.D) || s.Ts > 0, p = unwrap(angle(h), [], 3) * 180 / pi; return; end
  % The phase is the sum of the angles from the zeros and poles, which are continuous in w; those of a pair in the right half plane have the sum 0 at w = 0.
  [z, k] = zero(s); x = 1i * reshape(w, 1, []); p = pi * (real(k) < 0) + el_ctlangle(x, z) - el_ctlangle(x, pole(s)); p = reshape(p, 1, 1, []) * 180 / pi;
end
function a = el_ctlangle(x, r), a = zeros(size(x)); for k = 1:numel(r), t = angle(x - r(k)); if real(r(k)) > 0, t = mod(t, 2 * pi) - pi * (imag(r(k)) ~= 0); end, a = a + t; end, end
% 200 frequencies from a hundredth of the lowest corner frequency to a hundred times the highest one.
function w = el_ctlfreq(s, w, name)
  if isempty(w)
    r = pole(s); if isa(s, 'tf') || isscalar(s.D), r = [r; zero(s)]; end, if s.Ts > 0, r = log(complex(r(r ~= 0))) / s.Ts; end, r = abs(r); r = r(r > 1e-10 * max([r; 0]) & isfinite(r)); if isempty(r), r = 1; end, w = {min(r) / 100, max(r) * 100}; if s.Ts > 0, w{2} = pi / s.Ts; w{1} = min(w{1}, w{2} / 100); end
  end
  if iscell(w), el_check(numel(w) == 2 && isscalar(w{1}) && isscalar(w{2}) && w{1} > 0 && w{2} > w{1}, name, 'the range must be two increasing positive frequencies'); w = logspace(log10(w{1}), log10(w{2}), 200); end, el_check(isvector(w) && isreal(w), name, 'the frequencies must be a real vector'); w = double(w(:));
end
% The state of a transfer function is scaled, so that the coefficients of fast systems do not differ much.
function [A, B, C, D] = el_ctlstate(s)
  if isa(s, 'ss'), A = s.A; B = s.B; C = s.C; D = s.D; return; end, [A, B, C, D] = tf2ss(s.Numerator{1}, s.Denominator{1}); r = max([abs(eig(A)); 0]); if r > 0 && isfinite(r), q = r .^ -(0:size(A, 1)-1); A = A .* q ./ q'; B = B ./ q'; C = C .* q; end
end
function varargout = el_ctlresponse(kind, a)
  [s, spec, t] = el_ctlargs(kind, a); el_check(~iscell(t) && isreal(t) && all(t(:) >= 0) && all(isfinite(t(:))), kind, 'the times must be nonnegative numbers'); if nargout > 0, [y, t] = el_ctlsimulate(s{1}, t, kind); varargout = {y, t}; return; end
  p = {}; for k = 1:numel(s), el_ctlsiso(s{k}, kind); [y, x] = el_ctlsimulate(s{k}, t, kind); if s{k}.Ts > 0, x = reshape([x'; x' + s{k}.Ts], [], 1); y = reshape([y'; y'], [], 1); end, p = [p {x, y} spec{k}]; end, plot(p{:}); xlabel('Time (seconds)'); ylabel('Amplitude'); grid('on');
end
% The response at the times t, exact up to rounding: the step is a constant input, the impulse a start with x = B. A discrete impulse has the height 1 / Ts.
function [y, t] = el_ctlsimulate(s, t, kind)
  if isa(s, 'tf'), el_check(numel(s.Numerator{1}) <= numel(s.Denominator{1}), kind, 'the numerator must not have a higher degree than the denominator'); end, [A, B, C, D] = el_ctlstate(s); n = size(A, 1); [q, m] = size(D); h = s.Ts; pulse = strcmp(kind, 'impulse');
  if isempty(t) || isscalar(t)
    if isempty(t)
      p = eig(A); if h > 0, t = 100 * h; elseif n == 0, t = 1; elseif all(real(p) < -1e-12 * max(abs(p))), t = 5 / min(-real(p)); elseif max(real(p)) > 1e-12 * max(abs(p)), t = 10 / max(real(p)); else, t = 10; end
    end, if h > 0, t = (0:round(double(t) / h))' * h; else, t = linspace(0, double(t), 101)'; end
  end
  t = double(t(:)); el_check(all(diff(t) > 0), kind, 'the times must increase'); y = zeros(numel(t), q, m); if isreal(A) && isreal(B) && isreal(C) && isreal(D), else, y = complex(y); end
  if h > 0
    k = round(t / h); el_check(all(abs(t - k * h) <= 1e-6 * h), kind, 'the times must be multiples of the sampling time'); x = zeros(n, m); u = eye(m); if pulse, u = u / h; end, j = 1;
    for i = 0:k(end), if i == k(j), y(j, :, :) = C * x + D * u; j = j + 1; end, x = A * x + B * u; if pulse, u = zeros(m); end, end, return;
  end
  if pulse, el_check(~any(D(:)), kind, 'the response has an impulse at 0, because D is not zero'); x = [B; zeros(m)]; else, x = [zeros(n, m); eye(m)]; end, M = [A B; zeros(m, n + m)]; if pulse, M(:, n+1:end) = 0; end, last = 0; d = NaN; E = [C D];
  for j = 1:numel(t), e = t(j) - last; if e > 0, if ~(abs(e - d) <= 1e-12 * t(end)), P = expm(M * e); d = e; end, x = P * x; end, last = t(j); y(j, :, :) = E * x; end
end
% y starts at 0; the times between the samples are interpolated for the rise, not for the settling.
function r = stepinfo(y, varargin)
  narginchk(1, Inf); t = []; f = []; a = varargin; if isa(y, 'lti'), el_ctlsiso(y, 'stepinfo'); f = dcgain(y); s = y; if ~isempty(a) && isnumeric(a{1}), [y, t] = step(s, a{1}); a(1) = []; else, [y, t] = step(s); end, else, if ~isempty(a) && isnumeric(a{1}), t = a{1}; a(1) = []; end, if ~isempty(a) && isnumeric(a{1}), f = a{1}; a(1) = []; end, end
  el_check(isfloat(y) && isvector(y) && isreal(y) && ~isempty(y), 'stepinfo', 'the response must be a real vector or a model'); y = y(:); if isempty(t), t = 0:numel(y) - 1; end, t = double(t(:)); if isempty(f), f = y(end); end, el_check(numel(t) == numel(y) && isscalar(f), 'stepinfo', 'one time for each value and one final value are needed'); tol = 0.02; lim = [0.1 0.9];
  el_check(mod(numel(a), 2) == 0, 'stepinfo', 'options must be given as name and value pairs'); for k = 1:2:numel(a), switch lower(char(a{k})), case 'settlingtimethreshold', tol = a{k+1}; case 'risetimelimits', lim = a{k+1}; otherwise, error('EigenKleid:stepinfo:badOption', 'stepinfo: the option ''%s'' is not known', char(a{k})); end, end
  q = y / f; c = [NaN NaN]; at = 1; for j = 1:2, k = find(q >= lim(j), 1); if isempty(k), at = 1; continue; end, at = k; if k == 1, c(j) = t(1); else, c(j) = t(k-1) + (t(k) - t(k-1)) * (lim(j) - q(k-1)) / (q(k) - q(k-1)); end, end
  if isnan(c(2)), at = 1; end, k = find(~(abs(y - f) <= tol * abs(f)), 1, 'last'); if isempty(k), e = t(1); elseif k == numel(y), e = NaN; else, e = t(k+1); end, [m, k] = max(abs(y));
  r = struct('RiseTime', c(2) - c(1), 'TransientTime', e, 'SettlingTime', e, 'SettlingMin', min(y(at:end)), 'SettlingMax', max(y(at:end)), 'Overshoot', 100 * max(max(q) - 1, 0), 'Undershoot', 100 * max(-min(q), 0), 'Peak', m, 'PeakTime', t(k), 'SteadyStateValue', f);
end
% The response to an input with one row for each time and one column for each input: linear between the samples, or constant with 'zoh'. Ref: Franklin, Powell & Workman, Digital Control (1998) Ch. 6.
function varargout = lsim(s, u, t, x0, hold)
  narginchk(2, 5); el_check(isa(s, 'lti') && isnumeric(u) && ismatrix(u), 'lsim', 'a model and an input are needed'); if nargin < 3, t = []; end, if nargin < 4, x0 = []; end, if nargin < 5, hold = 'foh'; end
  el_check(el_istext(hold) && any(strcmp(hold, {'zoh', 'foh'})), 'lsim', 'the method must be zoh or foh'); if isa(s, 'tf'), el_check(numel(s.Numerator{1}) <= numel(s.Denominator{1}), 'lsim', 'the numerator must not have a higher degree than the denominator'); el_check(isempty(x0) || ~any(x0(:)), 'lsim', 'a start other than 0 needs a state-space model'); x0 = []; end
  [A, B, C, D] = el_ctlstate(s); n = size(A, 1); m = size(D, 2); h = s.Ts; row = isrow(u) && m == 1; u = double(u); if row, u = u.'; end, N = size(u, 1); el_check(size(u, 2) == m, 'lsim', 'the input must have one column for each input of the model'); if isempty(t) && h > 0, t = (0:N-1)' * h; end, t = double(t(:)); el_check(numel(t) == N && N > 0, 'lsim', 'the input must have one row for each time');
  if N > 1, d = (t(end) - t(1)) / (N - 1); el_check(d > 0 && all(abs(diff(t) - d) <= 1e-6 * d), 'lsim', 'the times must be evenly spaced'); el_check(h == 0 || abs(d - h) <= 1e-6 * h, 'lsim', 'the distance of the times must be the sampling time'); else, d = h; end
  if isempty(x0), x = zeros(n, 1); else, x = double(x0(:)); el_check(numel(x) == n, 'lsim', 'the start must have one value for each state'); end
  if h > 0, P = A; F = B; G = 0 * B; elseif strcmp(hold, 'zoh'), [P, F] = el_ctlhold(A, B, d); G = 0 * F; else, [P, F, G] = el_ctlhold(A, B, d); F = F - G; end
  X = zeros(N, n); for k = 1:N, X(k, :) = x.'; if k < N, x = P * x + F * u(k, :).' + G * u(k+1, :).'; end, end, y = X * C.' + u * D.';
  if nargout == 0, if h > 0, stairs(t, y); else, plot(t, y); end, xlabel('Time (seconds)'); ylabel('Amplitude'); grid('on'); else, varargout = {y, t, X}; end
end
% The state after the time h: P x + F u for a constant input u, and G v more when the input rises by v in this time. All follow from one exponential of a block matrix.
function [P, F, G] = el_ctlhold(A, B, h)
  n = size(A, 1); m = size(B, 2); M = expm([A * h, B * h, zeros(n, m); zeros(m, n + m), eye(m); zeros(m, n + 2 * m)]); P = M(1:n, 1:n); F = M(1:n, n+1:n+m); G = M(1:n, n+m+1:end);
end
% Models with a sampling time. Without a method or with 'zoh' the input is constant between the samples, with 'foh' it is linear; 'tustin' puts 2 / h * (z - 1) / (z + 1) for s. The first letter gives the method. G has the start of the new model, G * [x0; u0]. [P, F] = c2d(A, B, h) is for matrices.
function [r, G] = c2d(s, varargin)
  narginchk(2, 4); if ~isa(s, 'lti'), el_check(nargin == 3 && isfloat(s) && isfloat(varargin{1}) && ismatrix(s) && size(s, 1) == size(s, 2) && size(s, 1) == size(varargin{1}, 1), 'c2d', 'a model, or two matrices and a sampling time are needed'); h = el_ctltime(varargin{2}); [r, G] = el_ctlhold(double(s), double(varargin{1}), h); return; end
  h = el_ctltime(varargin{1}); el_check(s.Ts == 0, 'c2d', 'the model has a sampling time'); how = el_ctlmethod('c2d', 'zft', varargin(2:end)); if how == 't' && isa(s, 'tf'), el_check(nargout < 2, 'c2d', 'only a state-space model has a start'); r = el_ctltustin(s, 2 / h * [1 -1], [1 1], h); return; end
  t = isa(s, 'tf'); if t, el_check(nargout < 2, 'c2d', 'only a state-space model has a start'); el_check(numel(s.Numerator{1}) <= numel(s.Denominator{1}), 'c2d', 'the numerator must not have a higher degree than the denominator'); end, [A, B, C, D] = el_ctlstate(s); n = size(A, 1); G = [eye(n), zeros(size(B))];
  if how == 't', M = eye(n) - A * h / 2; P = M \ (eye(n) + A * h / 2); F = M \ B * h; D = D + C * F / 2; C = C / M; G = [M, -B * h / 2]; elseif how == 'z', [P, F] = el_ctlhold(A, B, h); else, [P, F, H] = el_ctlhold(A, B, h); F = F + P * H - H; D = D + C * H; G(:, n+1:end) = -H; end
  if t, [a, b] = ss2tf(P, F, C, D); r = tf(a, b, h); else, r = ss(P, F, C, D, h); end
end
function r = d2c(s, varargin)
  narginchk(1, 2); el_check(isa(s, 'lti') && s.Ts > 0, 'd2c', 'a model with a sampling time is needed'); h = s.Ts; how = el_ctlmethod('d2c', 'zt', varargin); t = isa(s, 'tf'); if how == 't' && t, r = el_ctltustin(s, [h / 2, 1], [-h / 2, 1], 0); return; end
  if t, el_check(numel(s.Numerator{1}) <= numel(s.Denominator{1}), 'd2c', 'the numerator must not have a higher degree than the denominator'); [A, B, C, D] = tf2ss(s.Numerator{1}, s.Denominator{1}); else, A = s.A; B = s.B; C = s.C; D = s.D; end, n = size(A, 1); m = size(B, 2);
  if how == 't', el_check(rcond(A + eye(n)) > eps, 'd2c', 'a pole at -1 has no continuous model'); F = A + eye(n); A = 2 / h * (F \ (A - eye(n))); B = 2 / h * (F \ B); D = D - C * B * h / 2; C = 2 * C / F;
  else, e = eig(A); el_check(~any(imag(e) == 0 & real(e) <= 0), 'd2c', 'a pole that is zero or negative has no continuous model with a constant input between the samples'); M = logm([A, B; zeros(m, n), eye(m)]) / h; if isreal(s.Ts) && isreal(A) && isreal(B), M = real(M); end, A = M(1:n, 1:n); B = M(1:n, n+1:end); end
  if t, [a, b] = ss2tf(A, B, C, D); r = tf(a, b); else, r = ss(A, B, C, D); end
end
function h = el_ctltime(h), el_check(isnumeric(h) && isscalar(h) && isreal(h) && h > 0 && isfinite(h), 'c2d', 'the sampling time must be a positive number'); h = double(h); end
function c = el_ctlmethod(name, known, a)
  c = 'z'; if isempty(a), return; end, el_check(isscalar(a) && el_istext(a{1}) && strlength(a{1}) > 0, name, 'the method must be a text'); m = lower(char(a{1})); c = m(1); if c == 'b', c = 't'; end, el_check(any(c == known), name, ['the method ''' m ''' is not supported']);
end
% The model with the quotient n / d of two polynomials of degree 1 for its variable.
function r = el_ctltustin(s, n, d, Ts)
  a = s.Numerator{1}; b = s.Denominator{1}; N = max(numel(a), numel(b)) - 1; p = zeros(1, N + 1); q = p; f = 1;
  for k = 0:N, g = f; for j = k+1:N, g = conv(g, d); end, if k < numel(a), p = p + a(end - k) * g; end, if k < numel(b), q = q + b(end - k) * g; end, f = conv(f, n); end, g = q(find(q, 1)); r = tf(p / g, q / g, Ts);
end
% Fewer states: 'del' leaves the states in elim out, 'mdc' sets their derivative, or their change in discrete time, to 0 and keeps the gain at frequency 0.
function r = modred(s, elim, how)
  narginchk(2, 3); if nargin < 3, how = 'mdc'; end, el_check(isa(s, 'ss'), 'modred', 'a state-space model is needed'); el_check(el_istext(how) && any(strcmpi(how, {'del', 'truncate', 'mdc', 'matchdc'})), 'modred', 'the method must be del, truncate, mdc or matchdc'); n = size(s.A, 1); if islogical(elim), elim = find(elim); end, el_check(isnumeric(elim) && all(ismember(elim(:), 1:n)), 'modred', 'the numbers of the states are not correct');
  k = setdiff(1:n, elim); e = setdiff(1:n, k); A = s.A(k, k); B = s.B(k, :); C = s.C(:, k); D = s.D;
  if any(strcmpi(how, {'mdc', 'matchdc'})) && ~isempty(e), M = (s.Ts > 0) * eye(numel(e)) - s.A(e, e); el_check(rcond(M) > eps, 'modred', 'the gain at frequency 0 cannot be kept'); X = M \ [s.A(e, k), s.B(e, :)]; H = [s.A(k, e); s.C(:, e)] * X; q = numel(k); A = A + H(1:q, 1:q); B = B + H(1:q, q+1:end); C = C + H(q+1:end, 1:q); D = D + H(q+1:end, q+1:end); end, r = ss(A, B, C, D, s.Ts);
end
% The controllable canonical form.
function [A, B, C, D] = tf2ss(n, d)
  narginchk(2, 2); el_check(isnumeric(n) && isnumeric(d) && isvector(n) && isvector(d) && any(d), 'tf2ss', 'the coefficients must be vectors with a nonzero denominator'); n = double(reshape(n, 1, [])); d = double(reshape(d, 1, [])); d = d(find(d, 1):end); n = n(max([find(n, 1), numel(n) * ~any(n)]):end); m = numel(d) - 1;
  el_check(numel(n) <= m + 1, 'tf2ss', 'the numerator must not have a higher degree than the denominator'); n = [zeros(1, m + 1 - numel(n)) n] / d(1); d = d / d(1); A = [-d(2:end); eye(m - 1, m)]; A = A(1:m, :); B = double((1:m)' == 1); D = n(1); C = n(2:end) - D * d(2:end);
end
% One row of b for each output, for the input k.
function [b, a] = ss2tf(A, B, C, D, k)
  narginchk(4, 5); if nargin < 5, k = 1; end, s = ss(A, B, C, D); el_check(isnumeric(k) && isscalar(k) && any(k == 1:size(s.D, 2)), 'ss2tf', 'the number of the input is not valid'); a = el_poly(eig(s.A)); n = numel(a); b = zeros(size(s.D, 1), n);
  for i = 1:size(s.D, 1), [z, g] = el_ctlzeros(s.A, s.B(:, k), s.C(i, :), s.D(i, k)); q = g * el_poly(z); b(i, n-numel(q)+1:n) = q; end
end
function M = ctrb(A, B), if isa(A, 'lti'), [A, B] = ssdata(A); end, el_check(size(A, 1) == size(A, 2) && size(B, 1) == size(A, 1), 'ctrb', 'the sizes of the matrices do not agree'); M = B; for k = 2:size(A, 1), B = A * B; M = [M B]; end, end
function M = obsv(A, C), if isa(A, 'lti'), [A, ~, C] = ssdata(A); end, el_check(size(A, 1) == size(A, 2) && size(C, 2) == size(A, 1), 'obsv', 'the sizes of the matrices do not agree'); M = C; for k = 2:size(A, 1), C = C * A; M = [M; C]; end, end
% A X + X A' + Q = 0, or A X + X B + C = 0. The matrices are balanced, and two corrections for the residual follow, because the elements of A and B can have very different sizes. Without a unique solution there is an error, not only a warning: it is unique when no sum of an eigenvalue of A and one of B is zero up to rounding errors.
function X = lyap(A, B, C)
  narginchk(2, 3); same = nargin == 2; if same, C = B; B = A'; end, el_check(isfloat(A) && isfloat(B) && isfloat(C) && ismatrix(A) && ismatrix(B) && size(A, 1) == size(A, 2) && size(B, 1) == size(B, 2) && isequal(size(C), [size(A, 1) size(B, 1)]), 'lyap', 'the matrices must be in floating point and their sizes must agree');
  A = full(A); B = full(B); C = full(C); ok = all(isfinite(A(:))) && all(isfinite(B(:))) && all(isfinite(C(:)));
  if ok, [d, F] = el_balancing(A); [e, G] = el_balancing(B); s = abs(eig(F) + eig(G).'); ok = isempty(s) || min(s(:)) > 20 * eps * (norm(F, 1) + norm(G, 1)); end
  if ok, f = @(R) d .* sylvester(F, G, -(R ./ d .* e.')) ./ e.'; X = f(C); ok = all(isfinite(X(:))); end
  if ~ok, error('EigenKleid:lyap:noSolution', 'lyap: the solution does not exist or is not unique'); end, for k = 1:2, X = X + f(A * X + X * B + C); end, if same && isequal(C, C'), X = (X + X') / 2; end
end
% F = A(i, j) d(j) / d(i) with powers of 2 in d, so that the row and the column of each diagonal element have about the same sum.
function [d, A] = el_balancing(A)
  n = size(A, 1); d = ones(n, 1); go = true;
  while go
    go = false; for i = 1:n, o = [1:i-1 i+1:n]; c = sum(abs(A(o, i))); r = sum(abs(A(i, o))); if c == 0 || r == 0, continue; end, f = 2 ^ round(log2(r / c) / 2); if c * f + r / f < 0.95 * (c + r), A(:, i) = A(:, i) * f; A(i, :) = A(i, :) / f; d(i) = d(i) * f; go = true; end, end
  end
end
)EL";

static constexpr const char controlDesign[] = R"EL(
function [K, X, e] = lqr(A, B, varargin)
  narginchk(3, 5); if isa(A, 'lti'), v = [{B} varargin]; h = A.Ts; [A, B] = ssdata(A); if h > 0, [K, X, e] = dlqr(A, B, v{:}); return; end, else, v = varargin; end, el_check(any(numel(v) == [2 3]), 'lqr', 'the weights Q and R are needed'); [X, K, e] = el_riccati('lqr', false, A, B, v{:});
end
function [K, X, e] = dlqr(A, B, Q, R, varargin), narginchk(4, 5); [X, K, e] = el_riccati('dlqr', true, A, B, Q, R, varargin{:}); end
function [X, L, G] = care(A, B, Q, R, varargin), narginchk(3, 5); if nargin < 4 || isempty(R), R = eye(size(B, 2)); end, [X, G, L] = el_riccati('care', false, A, B, Q, R, varargin{:}); end
function [X, L, G] = dare(A, B, Q, R, varargin), narginchk(3, 5); if nargin < 4 || isempty(R), R = eye(size(B, 2)); end, [X, G, L] = el_riccati('dare', true, A, B, Q, R, varargin{:}); end
% The solution X of A' X + X A - (X B + S) R^-1 (B' X + S') + Q = 0, or of the equation for discrete time. The columns of
% [I; X] span the space that belongs to the stable eigenvalues of the pencil M - z N. The ordered Schur vectors give this
% space. The paper uses them for the matrix N \ M; the pencil needs no inverse of F in discrete time.
% Ref: Laub, IEEE Trans. Autom. Control 24 (1979) 913, doi:10.1109/TAC.1979.1102178.
function [X, K, e] = el_riccati(name, discrete, A, B, Q, R, S)
  n = size(A, 1); m = size(B, 2); if nargin < 7 || isempty(S), S = zeros(n, m); end, el_check(isfloat(A) && isfloat(B) && isfloat(Q) && isfloat(R) && isfloat(S), name, 'the matrices must be in floating point'); A = full(A); B = full(B); Q = full(Q); R = full(R); S = full(S);
  el_check(ismatrix(A) && size(A, 2) == n && size(B, 1) == n && isequal(size(Q), [n n]) && isequal(size(R), [m m]) && isequal(size(S), [n m]), name, 'the sizes of the matrices do not agree'); near = @(P) norm(P - P', 1) <= 100 * eps * norm(P, 1);
  el_check(near(Q), name, 'Q must be symmetric'); el_check(near(R), name, 'R must be symmetric and positive definite'); Q = (Q + Q') / 2; R = (R + R') / 2; [~, p] = chol(R); el_check(p == 0, name, 'R must be symmetric and positive definite'); F = A - B * (R \ S'); G = B * (R \ B'); W = Q - S * (R \ S'); I = eye(n); O = zeros(n);
  % X is c times the solution for the matrices c G and W / c, which have the same norm.
  c = sqrt(norm(W, 1) / norm(G, 1)); if ~(c > 0 && isfinite(c)), c = 1; end, G = c * G; W = W / c;
  if discrete, M = [F O; -W I]; N = [I G; O F']; region = 'udi'; else, M = [F -G; -W -F']; N = eye(2 * n); region = 'lhp'; end, [M, N, U, Z] = qz(M, N); [M, N, U, Z] = ordqz(M, N, U, Z, region); v = ordeig(M, N); if discrete, ok = abs(v) < 1; else, ok = real(v) < 0; end
  real_ = isreal(A) && isreal(B) && isreal(Q) && isreal(R) && isreal(S); fail = @() error(['EigenKleid:' name ':noSolution'], '%s: a stabilizing solution does not exist, or rounding errors prevent it', name);
  % The columns of Z have the length 1, so a small singular value of its upper block, and not only a bad condition, means that there is no X.
  if sum(ok) ~= n || n > 0 && min(svd(Z(1:n, 1:n))) < 1e-15, fail(); end, X = c * (Z(n+1:end, 1:n) / Z(1:n, 1:n)); if real_, X = real(X); end, X = (X + X') / 2;
  % Steps of Newton's method for the rounding errors: the correction P solves C' P + P C + E = 0, or C' P C - P + E = 0, with the residual E and the closed loop C = A - B K.
  % From a stable closed loop they converge.
  last = Inf;
  for j = 0:10
    if ~all(isfinite(X(:))), fail(); end, if discrete, K = (R + B' * X * B) \ (B' * X * A + S'); else, K = R \ (B' * X + S'); end, C = A - B * K; e = eig(C);
    % The result is checked itself, so that the answer does not depend on the order of the eigenvalues in the Schur form: the closed loop is stable with a margin for rounding errors, and the residual is small.
    margin = 10 * n * eps; if discrete, stable = all(abs(e) < 1 - margin); else, stable = all(real(e) < -margin * norm(C, 1)); end, if ~stable, fail(); end
    W = K' * R * K - S * K - K' * S' + Q; if discrete, E = C' * X * C - X + W; T = norm(C, 1) ^ 2 * norm(X, 1) + norm(X, 1); else, E = C' * X + X * C + W; T = 2 * norm(C, 1) * norm(X, 1); end
    if discrete, P = E; for k = 1:60, D = C' * P * C; P = P + D; C = C * C; if norm(D, 1) <= eps * norm(P, 1), break; end, end, else, P = lyap(C', E); end, d = norm(P, 1);
    if j == 10 || j > 1 && ~(d < last / 2), break; end, last = d; X = X + (P + P') / 2;
  end
  if ~(norm(E, 1) <= 1e-8 * (T + norm(Q, 1) + norm(K' * R * K, 1) + 2 * norm(S * K, 1))), fail(); end
  if norm(E, 1) > sqrt(eps) * norm(X, 1), warning(['EigenKleid:' name ':inaccurate'], '%s: the problem is badly conditioned; the relative residual of the solution is %.1e', name, norm(E, 1) / norm(X, 1)); end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryControl_H
