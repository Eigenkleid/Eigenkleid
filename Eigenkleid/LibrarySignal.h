// Eigenkleid: filter design, filtering and spectra in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibrarySignal_H
#define Eigenkleid_LibrarySignal_H

namespace Eigenkleid {
namespace internal {

// ---- Butterworth filters and the forms of a filter ----
static constexpr const char signalFilters[] = R"EL(
function tf = el_iscount(x, least), tf = isnumeric(x) && isscalar(x) && isreal(x) && x >= least && x == fix(x) && isfinite(x); end
function el_coefs(name, varargin), for k = 1:numel(varargin), c = varargin{k}; el_check(isnumeric(c) && isvector(c) && ~isempty(c) && all(isfinite(c)), name, 'the coefficients must be nonempty numeric vectors of finite values'); end, end
% The edges of a filter as analog frequencies. The bilinear transform s = (z - 1) / (z + 1) maps the angle pi * w to tan(pi * w / 2).
function w = el_edges(name, w, analog)
  el_check(isfloat(w) && isreal(w) && any(numel(w) == [1 2]) && all(w > 0 & isfinite(w)), name, 'the frequencies must be one or two positive floating point numbers'); w = reshape(double(w), 1, []);
  if ~analog, el_check(all(w < 1), name, 'the frequencies must be less than 1, the half of the sampling rate'); w = tan(pi * w / 2); end
end
% The solutions of s^2 - 2 q s + c = 0 for each q; the one with cancellation comes from the product of both.
function s = el_bandroots(q, c), r = sqrt(q .^ 2 - c); k = real(conj(q) .* r) < 0; r(k) = -r(k); s = q + r; s = [s; c ./ s]; end
% Ref: Smith, Introduction to Digital Filters (2007), Butterworth Lowpass Design and The Bilinear Transform.
function varargout = butter(n, w, varargin)
  narginchk(2, 4); el_check(nargout < 4, 'butter', 'only the coefficients, or the zeros, poles and gain, are supported as outputs'); el_check(isfloat(n) && el_iscount(n, 1), 'butter', 'the order must be a positive integer in floating point'); analog = false; type = ''; n = double(n);
  for k = 1:numel(varargin)
    o = varargin{k}; el_check(el_istext(o), 'butter', 'the options must be text'); o = lower(char(o)); if strcmp(o, 's'), analog = true; elseif strcmp(o, 'z'), else, el_check(any(strcmp(o, {'low', 'high', 'bandpass', 'stop'})), 'butter', 'the type must be low, high, bandpass or stop'); type = o; end
  end
  w = el_edges('butter', w, analog); band = numel(w) == 2; if isempty(type), if band, type = 'bandpass'; else, type = 'low'; end, end
  el_check(band == any(strcmp(type, {'bandpass', 'stop'})), 'butter', 'bandpass and stop need two frequencies, low and high need one'); el_check(~band || w(1) < w(2), 'butter', 'the frequencies must increase');
  t = pi * (1:2:n-1)' / (2 * n); p = -sin(t) + 1i * cos(t); if mod(n, 2), r = -1; else, r = zeros(0, 1); end  % the upper half of the poles, and the real one
  % The lowpass filter with the edge 1 changes with s -> s / w, w / s, (s^2 + w1 w2) / (b s) or b s / (s^2 + w1 w2) and b = w2 - w1.
  c = prod(w); b = w(end) - w(1);
  switch type
    case 'low', z = zeros(0, 1); p = p * w; r = r * w; g = w ^ n;
    case 'high', z = zeros(n, 1); p = w ./ p; r = w ./ r; g = 1;
    case 'bandpass', z = zeros(n, 1); p = el_bandroots(b / 2 * p, c); r = el_bandroots(complex(b / 2 * r), c); g = b ^ n;
    case 'stop', z = repmat([1i; -1i] * sqrt(c), n, 1); p = el_bandroots(b / 2 ./ p, c); r = el_bandroots(complex(b / 2 ./ r), c); g = 1;
  end
  p = [p; conj(p); r];
  if ~analog, g = g * real(prod(1 - z) / prod(1 - p)); z = [(1 + z) ./ (1 - z); -ones(numel(p) - numel(z), 1)]; p = (1 + p) ./ (1 - p); end
  if nargout == 3, varargout = {z, p, g}; else, [B, A] = zp2tf(z, p, g); varargout = {B, A}; end
end
% The order that has at most rp dB of loss in the passband and at least rs dB in the stopband. With e = 10^(r/10) - 1, the
% loss is r at the frequency e^(1/2n) of the lowpass filter with the edge 1; the edges w meet rp exactly.
function [n, w] = buttord(wp, ws, rp, rs, opt)
  narginchk(4, 5); analog = false; if nargin > 4, el_check(el_istext(opt) && any(strcmpi(opt, {'s', 'z'})), 'buttord', 'the last argument must be ''s'' or ''z'''); analog = strcmpi(opt, 's'); end
  wp = el_edges('buttord', wp, analog); ws = el_edges('buttord', ws, analog); el_check(numel(wp) == numel(ws), 'buttord', 'the passband and the stopband must have the same number of frequencies');
  el_check(isnumeric(rp) && isnumeric(rs) && isscalar(rp) && isscalar(rs) && isreal(rp) && isreal(rs) && rp > 0 && rs > rp && isfinite(rs), 'buttord', 'the losses must be positive, and the loss of the stopband the larger one');
  if isscalar(wp), stop = wp > ws; q = ws / wp; if stop, q = 1 / q; end
  else
    el_check(wp(1) < wp(2) && ws(1) < ws(2), 'buttord', 'the frequencies must increase'); stop = wp(1) < ws(1); el_check(stop && wp(2) > ws(2) || ws(1) < wp(1) && ws(2) > wp(2), 'buttord', 'one band must be inside of the other one');
    % For a stopband, an edge of the passband moves inward. The losses at both edges of the stopband are then equal and the
    % order is the lowest one: at fixed p2, the loss at s1 falls with p1 and that at s2 grows, and they agree at p1 p2 = s1 s2.
    if stop, c = prod(ws); if prod(wp) < c, wp(1) = c / wp(2); else, wp(2) = c / wp(1); end, end
    c = prod(wp); b = wp(2) - wp(1); q = abs(ws .^ 2 - c) ./ (b * ws); if stop, q = 1 ./ q; end, q = min(q);
  end
  el_check(q > 1, 'buttord', 'the passband and the stopband must be apart'); ep = 10 ^ (double(rp) / 10) - 1; n = ceil(log((10 ^ (double(rs) / 10) - 1) / ep) / (2 * log(q))); e = ep ^ (-1 / (2 * n)); if stop, e = 1 / e; end
  if isscalar(wp), w = wp * e; else, h = b * e / 2; r = sqrt(h ^ 2 + c); w = [c / (h + r), h + r]; end, if ~analog, w = 2 / pi * atan(w); end
end
function [z, p, k] = tf2zp(b, a)
  narginchk(2, 2); el_coefs('tf2zp', b, a); b = double(b(:)); a = double(a(:)); el_check(any(a), 'tf2zp', 'the denominator must not be zero'); i = find(b, 1); j = find(a, 1); z = roots(b); p = roots(a); if isempty(i), k = 0; else, k = b(i) / a(j); end
end
% The coefficients of a polynomial from its roots; they are real when each complex root has its conjugate.
function c = el_poly(r), c = poly(r); if isreal(r) || isempty(r), return; end, u = r(imag(r) > 0); v = conj(r(imag(r) < 0)); if numel(u) == numel(v) && all(abs(sort(u) - sort(v)) <= 100 * eps * max(abs(r))), c = real(c); end, end
function [b, a] = zp2tf(z, p, k)
  narginchk(3, 3); el_check(isnumeric(z) && (isempty(z) || isvector(z)) && isnumeric(p) && (isempty(p) || isvector(p)) && isnumeric(k) && isscalar(k), 'zp2tf', 'the zeros and the poles must be vectors and the gain a scalar');
  a = el_poly(double(p(:))); b = double(k) * el_poly(double(z(:))); b = [zeros(1, numel(a) - numel(b)) b];
end
% Each row [b0 b1 b2 1 a1 a2] is a section in powers of 1/z. Without the output g, the first section has the gain.
function [s, g] = tf2sos(b, a)
  narginchk(2, 2); el_coefs('tf2sos', b, a); b = double(b(:)); a = double(a(:)); el_check(a(1) ~= 0 && b(1) ~= 0, 'tf2sos', 'the first coefficients must not be zero'); n = max(numel(a), numel(b)); b = [b; zeros(n - numel(b), 1)]; a = [a; zeros(n - numel(a), 1)]; [z, p, k] = tf2zp(b, a);
  if nargout > 1, [s, g] = zp2sos(z, p, k); else, s = zp2sos(z, p, k); end
end
% The pair of poles nearest to the unit circle gets the nearest zeros, then the next pair; it is the last section.
function [s, g] = zp2sos(z, p, k)
  narginchk(2, 3); if nargin < 3, k = 1; end, el_check(isnumeric(z) && (isempty(z) || isvector(z)) && isnumeric(p) && (isempty(p) || isvector(p)) && isnumeric(k) && isscalar(k) && isreal(k), 'zp2sos', 'the zeros and the poles must be vectors and the gain a real scalar');
  z = double(z(:)); p = double(p(:)); n = max(numel(z), numel(p)); n = max(n + mod(n, 2), 2); z = [z; zeros(n - numel(z), 1)]; p = [p; zeros(n - numel(p), 1)]; z = el_halves(z); p = el_halves(p); s = zeros(n / 2, 6);
  for j = n/2:-1:1
    [~, i] = min(abs(1 - abs(p))); u = p(i); p(i) = [];
    if imag(u) == 0, q = find(imag(p) == 0); [~, i] = min(abs(1 - abs(p(q)))); u = [u; p(q(i))]; p(q(i)) = []; else, u = [u; conj(u)]; end
    % Real zeros go in twos, so that no zero is left alone.
    [~, i] = min(abs(z - u(1))); v = z(i); z(i) = []; if imag(v) == 0, q = find(imag(z) == 0); [~, i] = min(abs(z(q) - u(end))); v = [v; z(q(i))]; z(q(i)) = []; else, v = [v; conj(v)]; end
    s(j, :) = [1 -real(sum(v)) real(prod(v)) 1 -real(sum(u)) real(prod(u))];
  end
  g = double(k); if nargout < 2, s(1, 1:3) = g * s(1, 1:3); end
end
% The real numbers and one of each pair of conjugates.
function r = el_halves(r), if ~isreal(r), try, r = cplxpair(r); catch, error('Eigenkleid:zp2sos:badInput', 'zp2sos: the complex zeros and poles must come in pairs of conjugates'); end, r = r(imag(r) >= 0); end, end
function [b, a] = sos2tf(s, g)
  narginchk(1, 2); el_check(isnumeric(s) && ismatrix(s) && size(s, 2) == 6 && ~isempty(s), 'sos2tf', 'the sections must be a matrix with six columns'); b = 1; a = 1; if nargin > 1, el_check(isnumeric(g) && ~isempty(g), 'sos2tf', 'the gain must be numeric'); b = prod(double(g(:))); end
  s = double(s); for k = 1:size(s, 1), b = conv(b, s(k, 1:3)); a = conv(a, s(k, 4:6)); end
end
)EL";

// ---- filtering, sampling rates and peaks ----
static constexpr const char signalSamples[] = R"EL(
function [n, p] = el_rate(name, x, n, p)
  el_check(isnumeric(x) || islogical(x), name, 'the signal must be numeric'); el_check(el_iscount(n, 1), name, 'the factor must be a positive integer'); el_check(el_iscount(p, 0) && p < n, name, 'the phase must be an integer from 0 to the factor minus 1'); n = double(n); p = double(p);
end
function y = upsample(x, n, p)
  narginchk(2, 3); if nargin < 3, p = 0; end, [n, p] = el_rate('upsample', x, n, p); row = isrow(x); if row, x = x.'; end, s = size(x); s(1) = n * s(1); y = zeros(s, 'like', x); y(p+1:n:end, :) = x(:, :); if row, y = y.'; end
end
function y = downsample(x, n, p)
  narginchk(2, 3); if nargin < 3, p = 0; end, [n, p] = el_rate('downsample', x, n, p); if isrow(x), y = x(p+1:n:end); return; end, s = size(x); y = x(p+1:n:end, :); s(1) = size(y, 1); y = reshape(y, s);
end
% The window method: the ideal response times a window, by default a Hamming window. The gain is 1 in the middle of the passband; for a stopband, at the frequency 0.
function b = fir1(n, w, varargin)
  narginchk(2, 5); el_check(el_iscount(n, 0), 'fir1', 'the order must be a nonnegative integer'); el_check(isnumeric(w) && isreal(w) && any(numel(w) == [1 2]) && all(w > 0 & w < 1) && w(1) <= w(end), 'fir1', 'one or two increasing frequencies between 0 and 1 are needed'); w = double(w(:).'); n = double(n);
  type = ''; win = []; scale = true;
  for k = 1:numel(varargin)
    o = varargin{k}; if isnumeric(o), if ~isempty(o), win = double(o(:)); end, continue; end, el_check(el_istext(o), 'fir1', 'an option must be text or a window');
    switch lower(char(o)), case {'low', 'high', 'bandpass', 'stop'}, type = lower(char(o)); case 'scale', scale = true; case 'noscale', scale = false; otherwise, error('Eigenkleid:fir1:badOption', 'fir1: the option ''%s'' is not known', char(o)); end
  end
  if isempty(type), if isscalar(w), type = 'low'; else, type = 'bandpass'; end, end, el_check(numel(w) == 1 + any(strcmp(type, {'bandpass', 'stop'})), 'fir1', 'bandpass and stop need two frequencies, low and high need one');
  if mod(n, 2) && any(strcmp(type, {'high', 'stop'})), n = n + 1; end  % a symmetric filter of odd order is zero at the highest frequency
  if isempty(win), win = hamming(n + 1); end, el_check(isreal(win) && numel(win) == n + 1, 'fir1', sprintf('the window must be a real vector with %d values', n + 1)); t = (0:n) - n / 2; h = @(f) f * sinc(f * t);
  switch type, case 'low', b = h(w); f = 0; case 'high', b = h(1) - h(w); f = 1; case 'bandpass', b = h(w(2)) - h(w(1)); f = mean(w); case 'stop', b = h(1) - h(w(2)) + h(w(1)); f = 0; end
  b = b .* win.'; if scale, b = b / sum(b .* cos(pi * f * t)); end
end
% x with p new samples for each q samples. The lowpass filter h runs at the rate of p samples for each one of x. Its default has 2 n max(p, q) + 1 values and a Kaiser window.
function [y, h] = resample(x, p, q, n, beta)
  narginchk(3, 5); el_check(isfloat(x) && ismatrix(x), 'resample', 'the signal must be a vector or matrix in floating point'); el_check(el_iscount(p, 1) && el_iscount(q, 1), 'resample', 'the factors must be positive integers'); g = gcd(double(p), double(q)); p = double(p) / g; q = double(q) / g;
  if nargin < 4 || isempty(n), n = 10; end, if nargin < 5 || isempty(beta), beta = 5; end
  if isscalar(n)
    el_check(el_iscount(n, 0), 'resample', 'the length of the filter must be a nonnegative integer'); el_check(isnumeric(beta) && isscalar(beta) && isreal(beta) && beta >= 0, 'resample', 'the parameter of the window must be a nonnegative number'); m = max(p, q); k = double(n) * m;
    if m == 1, h = 1; else, h = kaiser(2 * k + 1, double(beta)).' .* sinc((-k:k) / m); h = p * h / sum(h); end
  else, el_check(isnumeric(n) && isvector(n) && ~isempty(n), 'resample', 'the filter must be a vector'); h = double(reshape(n, 1, [])); end
  if isempty(x), y = x; return; end, row = isrow(x); if row, x = x.'; end, L = size(x, 1); N = ceil(L * p / q); y = zeros(N, size(x, 2), 'like', x);
  % The output at the time t is the sum of h(j) x((t - j) / p) over the j that make (t - j) / p a whole number; outputs in steps of p use the same values of h.
  t = (0:N-1) * q + floor(numel(h) / 2); K = ceil(numel(h) / p); f = [h zeros(1, K * p - numel(h))]; z = [zeros(K, size(x, 2)); x; zeros(max(floor(t(end) / p) + 1 - L, 0), size(x, 2))];
  for i = 1:min(p, N), o = i:p:N; k = floor(t(o) / p) + 1 + K - (0:K-1)'; c = f(mod(t(i), p) + 1:p:end); for j = 1:size(x, 2), y(o, j) = c * reshape(z(k, j), size(k)); end, end, if row, y = y.'; end
end
% The zeros of 1 + e^2 T(s / i)^2 with the Chebyshev polynomial T(cos u) = cos(n u) are at cos u = s / i with u = (2 k - 1) pi / (2 n) + i asinh(1 / e) / n. The loss in the passband is at most r dB.
function [z, p, k] = el_chebyshev(n, r, w)
  e = sqrt(10 ^ (r / 10) - 1); a = asinh(1 / e) / n; t = pi * (1:2:2*n-1)' / (2 * n); p = tan(pi * w / 2) * (-sinh(a) * sin(t) + 1i * cosh(a) * cos(t)); p = (p + conj(flipud(p))) / 2;
  k = real(prod(-p) / prod(1 - p)); if mod(n, 2) == 0, k = k / sqrt(1 + e ^ 2); end, z = -ones(n, 1); p = (1 + p) ./ (1 - p);
end
% As filtfilt, with sections and m more samples at each end.
function y = el_zerophase(s, x, m)
  L = size(x, 1); y = [2 * x(1, :) - x(m+1:-1:2, :); x; 2 * x(end, :) - x(end-1:-1:end-m, :)];
  for k = 1:2, u = y(1, :); for j = 1:size(s, 1), b = s(j, 1:3); a = s(j, 4:6); g = sum(b) / sum(a); c = b - g * a; y = filter(b, a, y, [c(2) + c(3); c(3)] * u); u = g * u; end, y = flipud(y); end, y = y(m+1:m+L, :);
end
% Every r-th sample after a lowpass filter without a shift: a Chebyshev filter of order 8 with 0.05 dB and the edge 0.8 / r, or with 'fir' one of order 30 from fir1.
function y = decimate(x, r, varargin)
  narginchk(2, 4); el_check(isfloat(x) && isvector(x) && ~isempty(x), 'decimate', 'the signal must be a nonempty vector in floating point'); el_check(el_iscount(r, 1), 'decimate', 'the factor must be a positive integer'); r = double(r); n = []; fir = false;
  for k = 1:numel(varargin), o = varargin{k}; if el_istext(o), el_check(any(strcmpi(o, {'iir', 'fir'})), 'decimate', 'the filter must be ''iir'' or ''fir'''); fir = strcmpi(o, 'fir'); else, el_check(el_iscount(o, 1), 'decimate', 'the order must be a positive integer'); n = double(o); end, end
  if r == 1, y = x; return; end, if isempty(n), if fir, n = 30; else, n = 8; end, end, v = double(x(:)); m = 3 * n; if fir, m = n; end, el_check(numel(v) > m, 'decimate', sprintf('the signal must have more than %d samples', m));
  if fir, h = fir1(n, 1 / r); v = conv([2 * v(1) - v(m+1:-1:2); v; 2 * v(end) - v(end-1:-1:end-m)], h(:)); v = v(m + floor(n / 2) + (1:numel(x))); else, [z, p, k] = el_chebyshev(n, 0.05, 0.8 / r); v = el_zerophase(zp2sos(z, p, k), v, m); end
  y = cast(v(1:r:end), 'like', x); if isrow(x), y = y.'; end
end
% The analytic signal: twice the positive frequencies, and nothing of the negative ones. The frequencies 0 and, for an even n, n / 2 have no partner.
function y = hilbert(x, n)
  narginchk(1, 2); el_check(isfloat(x), 'hilbert', 'the signal must be in floating point'); if ~isreal(x), warning('Eigenkleid:hilbert:complexInput', 'hilbert: only the real part of the signal is used'); x = real(x); end, if isempty(x), y = x; return; end
  row = isrow(x); if row, x = x.'; end, if nargin < 2 || isempty(n), n = size(x, 1); end, el_check(el_iscount(n, 1), 'hilbert', 'the length must be a positive integer'); n = double(n);
  w = zeros(n, 1); w(1) = 1; w(2:ceil(n / 2)) = 2; if mod(n, 2) == 0, w(n/2+1) = 1; end, y = ifft(fft(x, n, 1) .* w, [], 1); if row, y = y.'; end
end
% The median of n samples around each one, with zeros outside of the signal. For an even n, the window has one more sample before.
function y = medfilt1(x, n, blk, dim)
  narginchk(1, 4); el_check(isfloat(x) && isreal(x), 'medfilt1', 'the signal must be real and in floating point'); if nargin < 2 || isempty(n), n = 3; end, if nargin < 4 || isempty(dim), dim = el_dim(x); end
  el_check(el_iscount(n, 1), 'medfilt1', 'the length of the window must be a positive integer'); el_check(el_iscount(dim, 1), 'medfilt1', 'the dimension must be a positive integer'); if isempty(x), y = x; return; end, n = double(n); s = size(x); s(end+1:dim) = 1; o = [dim 1:dim-1 dim+1:numel(s)];
  v = permute(x, o); q = size(v); L = q(1); v = reshape(v, L, []); y = v; h = floor(n / 2); step = max(1, floor(1e6 / n));
  for c = 1:size(v, 2), u = [zeros(h, 1); v(:, c); zeros(n - 1 - h, 1)]; for i = 1:step:L, k = i:min(i + step - 1, L); y(k, c) = median(reshape(u((0:n-1)' + k), n, []), 1); end, end, y = ipermute(reshape(y, q), o);
end
% A peak is higher than the samples on both sides; for a flat one, the first sample counts. The highest peaks remove those that are nearer than the distance.
function [v, at] = findpeaks(x, varargin)
  narginchk(1, 5); el_check(isnumeric(x) && isreal(x) && isvector(x) && numel(x) > 2, 'findpeaks', 'the signal must be a real vector with at least three samples'); el_check(mod(numel(varargin), 2) == 0, 'findpeaks', 'options must be given as name and value pairs'); low = -Inf; dist = 0;
  for k = 1:2:numel(varargin)
    el_check(el_istext(varargin{k}), 'findpeaks', 'the name of an option must be text'); q = varargin{k+1}; el_check(isnumeric(q) && isscalar(q) && isreal(q), 'findpeaks', 'the value of an option must be a real number');
    switch lower(char(varargin{k})), case 'minpeakheight', low = q; case 'minpeakdistance', el_check(q >= 0, 'findpeaks', 'the distance must not be negative'); dist = double(q); otherwise, error('Eigenkleid:findpeaks:badOption', 'findpeaks: the option ''%s'' is not supported', char(varargin{k})); end
  end
  y = x(:); if ~isfloat(y), y = double(y); end, first = [1; find(y(2:end) ~= y(1:end-1)) + 1]; u = y(first); j = find(u(2:end-1) > u(1:end-2) & u(2:end-1) > u(3:end)) + 1; at = first(j); at = at(y(at) >= low);
  if dist > 1 && numel(at) > 1, at = at(el_peakorder(at, y(at), dist)); end, v = x(at); if isrow(x), at = at.'; v = reshape(v, 1, []); else, v = v(:); end
end
function keep = el_peakorder(at, h, dist)
  n = numel(at); keep = true(n, 1); [~, o] = sort(h, 'descend');
  for i = o', if keep(i), k = i - 1; while k > 0 && at(i) - at(k) < dist, keep(k) = false; k = k - 1; end, k = i + 1; while k <= n && at(k) - at(i) < dist, keep(k) = false; k = k + 1; end, end, end
end
)EL";

// ---- spectra of segments ----
static constexpr const char signalSpectra[] = R"EL(
% The arguments (window, overlap, frequencies, rate, options) of pwelch and spectrogram for signals with n samples.
function s = el_segments(name, n, real_, a)
  k = find(cellfun(@el_istext, a), 1); o = {}; if ~isempty(k), o = a(k:end); a = a(1:k-1); end, el_check(numel(a) < 5, name, 'too many input arguments'); given = numel(a) > 3; a(end+1:4) = {[]}; [w, v, f, fs] = a{:};
  s.half = real_; s.center = false; s.power = false; s.onY = false; s.floor = 0; k = 1;
  while k <= numel(o)
    el_check(el_istext(o{k}), name, 'the options must be text'); t = lower(char(o{k}));
    if strcmp(t, 'onesided'), el_check(real_, name, 'the spectrum of a complex signal has two sides'); s.half = true; elseif strcmp(t, 'twosided'), s.half = false; elseif strncmp(t, 'centered', max(numel(t), 4)), s.half = false; s.center = true;
    elseif strcmp(t, 'psd'), s.power = false; elseif strcmp(t, 'power'), s.power = true; elseif strcmp(name, 'spectrogram') && any(strcmp(t, {'xaxis', 'yaxis'})), s.onY = strcmp(t, 'yaxis');
    elseif strcmp(name, 'spectrogram') && strcmp(t, 'minthreshold'), k = k + 1; el_check(k <= numel(o) && isnumeric(o{k}) && isscalar(o{k}) && isreal(o{k}), name, 'MinThreshold needs a real number in dB'); s.floor = 10 ^ (double(o{k}) / 10);
    else, error(['Eigenkleid:' name ':badOption'], '%s: the option ''%s'' is not known', name, t); end, k = k + 1;
  end
  % Without a window, eight segments that share the half of their samples.
  if isempty(w), if isempty(v), w = floor(n / 4.5); else, w = floor((n + 7 * double(v(1))) / 8); end, w = max(w, 1); end, el_check(isnumeric(w) && isreal(w) && isvector(w), name, 'the window must be a length or a real vector');
  if isscalar(w), el_check(el_iscount(w, 1), name, 'the length of the window must be a positive integer'); w = hamming(w); end, s.w = double(w(:)); s.L = numel(w); el_check(s.L <= n, name, 'the window must not be longer than the signal');
  if isempty(v), v = floor(s.L / 2); end, el_check(el_iscount(v, 0) && v < s.L, name, 'the overlap must be a nonnegative integer less than the length of the window'); s.hop = s.L - double(v); s.n = floor((n - s.L) / s.hop) + 1;
  s.fs = 2 * pi; if given, s.fs = 1; end, if ~isempty(fs), el_check(isnumeric(fs) && isscalar(fs) && isreal(fs) && fs > 0, name, 'the sampling rate must be a positive number'); s.fs = double(fs); end
  if isempty(f), f = max(256, 2 ^ nextpow2(s.L)); end, el_check(isnumeric(f) && isreal(f) && isvector(f), name, 'the frequencies must be their number or a real vector'); s.list = ~isscalar(f); f = double(f(:));
  if s.list, s.half = false; s.center = false; s.f = f; s.E = exp(-2i * pi / s.fs * f * (0:s.L-1)); s.k = (1:numel(f))'; return; end
  el_check(el_iscount(f, 1), name, 'the number of frequencies must be a positive integer'); s.N = f; j = (0:f-1)'; if s.half, j = (0:floor(f / 2))'; elseif s.center, j = (ceil(-(f - 1) / 2):floor(f / 2))'; end, s.k = mod(j, f) + 1; s.f = j * s.fs / f;
end
% The transforms of the segments i of a column. With fewer frequencies than samples, the samples with the same phase add up.
function X = el_transforms(s, x, i)
  x = reshape(x((1:s.L)' + (i - 1) * s.hop), s.L, []) .* s.w; if s.list, X = s.E * x; return; end
  if s.N < s.L, m = ceil(s.L / s.N); x(end+1:m*s.N, :) = 0; x = reshape(sum(reshape(x, s.N, m, []), 2), s.N, []); end, X = fft(x, s.N, 1); X = X(s.k, :);
end
% From squared amplitudes to a density, or to the power of a sine at its frequency; one side stands for both, but not at 0 and at the half of the rate.
function P = el_density(s, P)
  if s.power, P = P / sum(s.w) ^ 2; else, P = P / (s.fs * sum(s.w .^ 2)); end, if s.half, j = 2:numel(s.k) - (mod(s.N, 2) == 0); P(j, :) = 2 * P(j, :); end
end
% Ref: Smith, Spectral Audio Signal Processing (2011), Welch's Method.
function [P, f] = pwelch(x, varargin)
  narginchk(1, Inf); el_check(isfloat(x) && ismatrix(x) && ~isempty(x), 'pwelch', 'the signal must be a nonempty vector or matrix in floating point'); if isvector(x), x = x(:); end, s = el_segments('pwelch', size(x, 1), isreal(x), varargin);
  P = zeros(numel(s.f), size(x, 2), 'like', real(x)); step = max(1, floor(1e6 / s.L)); for c = 1:size(x, 2), for i = 1:step:s.n, P(:, c) = P(:, c) + sum(abs(el_transforms(s, x(:, c), i:min(i + step - 1, s.n))) .^ 2, 2); end, end
  P = el_density(s, P / s.n); f = s.f; if nargout == 0, plot(f, 10 * log10(P)); xlabel('Frequency'); ylabel('Power / frequency (dB)'); grid('on'); clear('P'); end
end
% Ref: Smith, Spectral Audio Signal Processing (2011), The Short-Time Fourier Transform.
% A cosine whose frequency goes from f0 at time 0 to f1 at time t1; its phase is the integral of the frequency.
function y = chirp(t, f0, t1, f1, form, phase, shape)
  el_check(nargin > 0, 'chirp', 'the times are needed'); if nargin < 2 || isempty(f0), f0 = 0; end, if nargin < 3 || isempty(t1), t1 = 1; end, if nargin < 4 || isempty(f1), f1 = 100; end, if nargin < 5 || isempty(form), form = 'linear'; end, if nargin < 6 || isempty(phase), phase = 0; end, if nargin < 7, shape = ''; end
  el_check(all(cellfun(@(q) isnumeric(q) && isreal(q), {t, f0, t1, f1, phase})) && all(cellfun(@isscalar, {f0, t1, f1, phase})) && t1 ~= 0, 'chirp', 'the times and the frequencies must be real, and t1 not zero'); k = find(strncmpi(char(form), {'linear', 'quadratic', 'logarithmic'}, numel(char(form)))); el_check(isscalar(k), 'chirp', 'the sweep must be linear, quadratic or logarithmic');
  el_check(isempty(shape) || k == 2 && any(strcmpi(shape, {'convex', 'concave'})), 'chirp', 'the shape of a quadratic sweep must be convex or concave'); d = f1 - f0;
  if k == 1, p = f0 * t + d / (2 * t1) * t.^2;
  elseif k == 2, if ~isempty(shape) && (d > 0) ~= strcmpi(shape, 'convex') && d ~= 0, p = f1 * t - d / (3 * t1^2) * (t1^3 - (t1 - t).^3); else, p = f0 * t + d / (3 * t1^2) * t.^3; end
  else, el_check(f0 > 0 && f1 > 0, 'chirp', 'the frequencies of a logarithmic sweep must be positive'); if d == 0, p = f0 * t; else, p = f0 * t1 / log(f1 / f0) * ((f1 / f0).^(t / t1) - 1); end, end
  y = cos(2 * pi * p + phase * pi / 180);
end
function [S, f, t, P] = spectrogram(x, varargin)
  narginchk(1, Inf); el_check(isfloat(x) && isvector(x) && ~isempty(x), 'spectrogram', 'the signal must be a nonempty vector in floating point'); x = x(:); s = el_segments('spectrogram', numel(x), isreal(x), varargin);
  S = el_transforms(s, x, 1:s.n); f = s.f; t = ((0:s.n-1) * s.hop + s.L / 2) / s.fs; if nargout > 0 && nargout < 4, return; end, P = el_density(s, abs(S) .^ 2); P(P < s.floor) = 0;
  if nargout == 0, if s.onY, imagesc(t, f, 10 * log10(P + realmin)); set(gca, 'YDir', 'normal'); xlabel('Time'); ylabel('Frequency'); else, imagesc(f, t, 10 * log10(P.' + realmin)); set(gca, 'YDir', 'normal'); xlabel('Frequency'); ylabel('Time'); end, colorbar; clear('S'); end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibrarySignal_H
