// Eigenkleid: filters, sizes, shapes, colors and display of images in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryImageScript_H
#define Eigenkleid_LibraryImageScript_H

namespace Eigenkleid {
namespace internal {

// ---- filters and sizes ----
static constexpr const char imageFilters[] = R"EL(
function el_checkimage(a, name), el_check((isnumeric(a) || islogical(a)) && isreal(a) && ~issparse(a), name, 'the image must be a full real numeric or logical array'); end
% Correlation, or with 'conv' convolution. The middle of the filter is its element (n + 1) / 2, rounded down, also after the turn for a convolution.
function b = imfilter(a, h, varargin)
  narginchk(2, Inf); el_checkimage(a, 'imfilter'); el_check((isnumeric(h) || islogical(h)) && ~isempty(h), 'imfilter', 'the filter must be a nonempty numeric array'); pad = 0; whole = false; turn = false;
  for k = 1:numel(varargin)
    o = varargin{k}; if isnumeric(o) || islogical(o), el_check(isscalar(o), 'imfilter', 'the value outside of the image must be a scalar'); pad = double(o); continue; end, el_check(el_istext(o), 'imfilter', 'an option must be text or a number'); o = lower(char(o));
    switch o, case {'replicate', 'symmetric', 'circular'}, pad = o; case 'full', whole = true; case 'same', whole = false; case 'conv', turn = true; case 'corr', turn = false; otherwise, error('Eigenkleid:imfilter:badOption', 'imfilter: the option ''%s'' is not known', o); end
  end
  if isempty(a), b = a; return; end, x = a; if ~isfloat(x), x = double(x); end, h = full(double(h)); d = max(ndims(x), ndims(h)); s = size(h); s(end+1:d) = 1; if ~turn, for k = 1:d, h = flip(h, k); end, end
  if whole, pre = s - 1; post = pre; else, pre = floor((s - 1) / 2); post = s - 1 - pre; end
  n = size(x); n(end+1:d) = 1; i = cell(1, d);
  for k = 1:d
    q = 1 - pre(k):n(k) + post(k); if ischar(pad), switch pad, case 'replicate', q = min(max(q, 1), n(k)); case 'circular', q = mod(q - 1, n(k)) + 1; case 'symmetric', q = mod(q - 1, 2 * n(k)) + 1; q = min(q, 2 * n(k) + 1 - q); end, end, i{k} = q;
  end
  if ischar(pad), x = x(i{:}); else, y = repmat(cast(pad, 'like', x), n + pre + post); j = cell(1, d); for k = 1:d, j{k} = pre(k) + (1:n(k)); end, y(j{:}) = x; x = y; end
  b = convn(x, h, 'valid'); if islogical(a), b = b >= 0.5; else, b = cast(b, class(a)); end
end
function h = fspecial(type, varargin)
  narginchk(1, 3); el_check(el_istext(type), 'fspecial', 'the type must be text'); type = lower(char(type)); a = varargin; n = [3 3]; s = 0.5;
  if any(strcmp(type, {'laplacian', 'unsharp'})), s = 0.2; if ~isempty(a), s = a{1}; end, el_check(numel(a) < 2 && isnumeric(s) && isscalar(s) && s >= 0 && s <= 1, 'fspecial', 'the shape must be a number from 0 to 1'); s = double(s);
  else, if ~isempty(a) && ~isempty(a{1}), n = double(a{1}); el_check(isnumeric(a{1}) && isreal(n) && any(numel(n) == [1 2]) && all(n >= 1 & n == fix(n)), 'fspecial', 'the size must be one or two positive integers'); if isscalar(n), n = [n n]; end, end
    if numel(a) > 1, s = double(a{2}); el_check(isscalar(s) && isreal(s) && s > 0, 'fspecial', 'the standard deviation must be positive'); end, end
  [x, y] = meshgrid((1:n(2)) - (n(2) + 1) / 2, (1:n(1)) - (n(1) + 1) / 2); r = x .^ 2 + y .^ 2; g = exp(-r / (2 * s ^ 2)); g(g < eps * max(g(:))) = 0; g = g / sum(g(:)); L = [s 1-s s; 1-s -4 1-s; s 1-s s] / (s + 1);
  switch type
    case 'average', h = ones(n) / prod(n); case 'gaussian', h = g; case 'laplacian', h = L; case 'unsharp', h = -L; h(5) = h(5) + 1;
    case 'prewitt', h = [1 1 1; 0 0 0; -1 -1 -1]; case 'sobel', h = [1 2 1; 0 0 0; -1 -2 -1]; otherwise, error('Eigenkleid:fspecial:badOption', 'fspecial: the type ''%s'' is not supported', type);
  end
end
% Each new pixel is a weighted mean of the pixels near its place u; the kernel is wider for a smaller image, against aliasing. The image is mirrored at its edges.
function b = imresize(a, m, varargin)
  narginchk(2, Inf); el_checkimage(a, 'imresize'); el_check(isnumeric(m) && isreal(m) && any(numel(m) == [1 2]) && all(m > 0 | isnan(m)) && ~all(isnan(m)), 'imresize', 'the size must be a positive factor or [rows columns]'); m = double(m(:).'); type = 'bicubic'; smooth = true; o = varargin;
  if mod(numel(o), 2), type = o{1}; o(1) = []; end
  for k = 1:2:numel(o), el_check(el_istext(o{k}), 'imresize', 'the name of an option must be text'); switch lower(char(o{k})), case 'method', type = o{k+1}; case 'antialiasing', smooth = logical(o{k+1}); otherwise, error('Eigenkleid:imresize:badOption', 'imresize: the option ''%s'' is not supported', char(o{k})); end, end
  el_check(el_istext(type), 'imresize', 'the method must be text');
  switch lower(char(type))
    case 'nearest', w = 0; f = []; case 'bilinear', w = 2; f = @(x) max(1 - abs(x), 0);
    case 'bicubic', w = 4; f = @(x) (abs(x) <= 1) .* (1.5 * abs(x) .^ 3 - 2.5 * x .^ 2 + 1) + (abs(x) > 1 & abs(x) <= 2) .* (-0.5 * abs(x) .^ 3 + 2.5 * x .^ 2 - 4 * abs(x) + 2);
    otherwise, error('Eigenkleid:imresize:badOption', 'imresize: the method ''%s'' is not supported', char(type));
  end
  s = size(a); n = s(1:2); if isscalar(m), q = [m m]; else, q = m ./ n; if any(isnan(q)), q(isnan(q)) = q(~isnan(q)); end, end, z = q .* n; m = ceil(z - 1e-9 * max(z, 1)); if isempty(a), b = zeros([m s(3:end)], 'like', a); return; end
  if w == 0, i = cell(1, 2); for k = 1:2, i{k} = min(max(floor((1:m(k)) / q(k) + 0.5 * (1 - 1 / q(k)) + 0.5), 1), n(k)); end, b = reshape(a(i{1}, i{2}, :), [m s(3:end)]); return; end
  R = el_resizing(n(1), m(1), q(1), f, w, smooth); C = el_resizing(n(2), m(2), q(2), f, w, smooth).'; x = double(a); b = zeros([m s(3:end)]); for k = 1:prod(s(3:end)), b(:, :, k) = R * x(:, :, k) * C; end, if islogical(a), b = b > 0.5; else, b = cast(b, class(a)); end
end
function W = el_resizing(n, m, q, f, w, smooth)
  if smooth && q < 1, g = @(x) f(q * x); w = w / q; else, g = f; end, u = (1:m)' / q + 0.5 * (1 - 1 / q); i = floor(u - w / 2) + (0:ceil(w) + 1); v = g(u - i); v = v ./ sum(v, 2); i = mod(i - 1, 2 * n) + 1; W = sparse(repmat((1:m)', 1, size(i, 2)), min(i, 2 * n + 1 - i), v, m, n);
end
% The counts of the values nearest to n equally spaced ones over the range of the class; without an output, a plot.
function [c, x] = imhist(a, n)
  narginchk(1, 2); el_checkimage(a, 'imhist'); map = nargin > 1 && ismatrix(n) && size(n, 2) == 3; if nargin < 2, n = 256; if islogical(a), n = 2; end, end, lo = 0; hi = 1; v = double(a(:));
  if map, el_check(iscolormap(n), 'imhist', 'the color map must have three columns'); k = v + ~isfloat(a); n = size(n, 1); x = (1:n)';
  else, el_check(el_iscount(n, 1), 'imhist', 'the number of bins must be a positive integer'); n = double(n); if isinteger(a), lo = double(intmin(class(a))); hi = double(intmax(class(a))); end, x = linspace(lo, hi, n)'; k = round((min(max(v, lo), hi) - lo) / (hi - lo) * (n - 1)) + 1; k(isnan(k)) = 1; end
  c = accumarray(min(max(k, 1), n), 1, [n 1]); if nargout == 0, stem(x, c, 'Marker', 'none'); clear('c'); end
end
function b = mat2gray(a, lim)
  narginchk(1, 2); el_checkimage(a, 'mat2gray'); b = double(a); if nargin < 2 || isempty(lim), lim = [min(b(:)) max(b(:))]; else, el_check(isnumeric(lim) && numel(lim) == 2 && isreal(lim), 'mat2gray', 'the limits must be two numbers'); lim = double(lim); end
  if isempty(b), return; end, if lim(1) == lim(2), b = double(b > lim(1)); else, b = min(max((b - lim(1)) / (lim(2) - lim(1)), 0), 1); end
end
)EL";

// ---- shapes ----
static constexpr const char imageShapes[] = R"EL(
function n = el_hood(se, name)
  if isa(se, 'strel'), n = double(se.Neighborhood); return; end, el_check((isnumeric(se) || islogical(se)) && isreal(se), name, 'the neighborhood must be a strel object or an array'); n = double(full(se) ~= 0);
end
function b = imdilate(a, se), narginchk(2, 2); el_checkimage(a, 'imdilate'); b = el_morph(a, el_hood(se, 'imdilate'), true); end
function b = imerode(a, se), narginchk(2, 2); el_checkimage(a, 'imerode'); b = el_morph(a, el_hood(se, 'imerode'), false); end
function b = imopen(a, se), narginchk(2, 2); el_checkimage(a, 'imopen'); n = el_hood(se, 'imopen'); b = el_morph(el_morph(a, n, false), n, true); end
function b = imclose(a, se), narginchk(2, 2); el_checkimage(a, 'imclose'); n = el_hood(se, 'imclose'); b = el_morph(el_morph(a, n, true), n, false); end
% The distance to the nearest nonzero element, and its index, which is 0 without one.
function [d, i] = bwdist(bw, metric)
  narginchk(1, 2); el_checkimage(bw, 'bwdist'); if nargin < 2, metric = 'euclidean'; end, el_check(el_istext(metric), 'bwdist', 'the metric must be text'); metric = lower(char(metric)); k = find(strcmp(metric, {'euclidean', 'cityblock', 'chessboard', 'quasi-euclidean'}));
  if isempty(k), error('Eigenkleid:bwdist:badOption', 'bwdist: the metric ''%s'' is not known', metric); end, [d, i] = el_distance(double(bw), k - 1); if k == 1, d = sqrt(d); end, d = single(d); i = uint32(i);
end
function [L, n] = bwlabel(bw, conn)
  narginchk(1, 2); el_checkimage(bw, 'bwlabel'); el_check(ismatrix(bw), 'bwlabel', 'the image must be a matrix'); if nargin < 2, conn = 8; end, el_check(isnumeric(conn) && isscalar(conn) && any(conn == [4 8]), 'bwlabel', 'the number of neighbors must be 4 or 8'); [L, n] = el_components(double(bw), conn == 8);
end
)EL";

static constexpr const char imageStrel[] = R"EL(
classdef strel
  properties (SetAccess = private), Neighborhood = true; Dimensionality = 2; end
  methods
    % Disks, spheres and diamonds have the elements with a distance of at most r from the middle.
    function s = strel(type, a, b)
      if nargin == 0, return; end, narginchk(1, 3); if isnumeric(type) || islogical(type), el_check(nargin == 1, 'strel', 'too many input arguments'); a = type; type = 'arbitrary'; end, el_check(el_istext(type), 'strel', 'the shape must be text or an array'); type = lower(char(type)); el_check(exist('a', 'var') == 1, 'strel', 'the size is needed'); el_check((isnumeric(a) || islogical(a)) && isreal(a), 'strel', 'the size must be numeric');
      if strcmp(type, 'arbitrary'), n = full(a) ~= 0;
      else
        two = strcmp(type, 'rectangle'); el_check(numel(a) == 1 + two && all(a >= 0 & a == fix(a)), 'strel', 'the size must be a nonnegative integer, or two of them for a rectangle'); a = double(a); r = -a(1):a(1);
        switch type
          case 'disk', if nargin > 2, el_check(isnumeric(b) && isscalar(b) && any(b == [0 4 6 8]), 'strel', 'the number of lines must be 0, 4, 6 or 8'); end, [x, y] = meshgrid(r, r); n = x .^ 2 + y .^ 2 <= a ^ 2;
          case 'diamond', [x, y] = meshgrid(r, r); n = abs(x) + abs(y) <= a; case 'sphere', [x, y, z] = meshgrid(r, r, r); n = x .^ 2 + y .^ 2 + z .^ 2 <= a ^ 2;
          case 'square', n = true(a); case 'rectangle', n = true(a(1), a(2)); case 'cube', n = true(a, a, a); otherwise, error('Eigenkleid:strel:badOption', 'strel: the shape ''%s'' is not supported', type);
        end
        el_check(nargin < 3 || strcmp(type, 'disk'), 'strel', 'too many input arguments');
      end
      s.Neighborhood = n; s.Dimensionality = ndims(n);
    end
  end
end
)EL";

// ---- colors ----
static constexpr const char imageColors[] = R"EL(
% Linear sRGB to XYZ, divided by the white D65 = [0.3127 0.3290 0.3583] / 0.3290.
% Ref: W3C, CSS Color Module Level 4 (2026), Sections 10.2 and 19. https://www.w3.org/TR/2026/CRD-css-color-4-20261217/
function M = el_srgbmatrix(), M = [506752/1228815 87881/245763 12673/70218; 87098/409605 175762/245763 12673/175545; 7918/409605 87881/737289 1001167/1053270] ./ [0.3127/0.3290; 1; 0.3583/0.3290]; end
function lab = rgb2lab(rgb, varargin)
  narginchk(1, Inf); el_check(isempty(varargin), 'rgb2lab', 'only the white point D65 and the color space sRGB are supported, without options'); [c, map] = el_colors('rgb2lab', {rgb}, {'double', 'single', 'uint8', 'uint16'}); if isinteger(c), c = el_todouble(c); end, s = size(c); c = reshape(permute(c, [1 2 4 3]), [], 3); c = min(max(c, 0), 1);
  k = c <= 0.04045; v = ((c + 0.055) / 1.055) .^ 2.4; v(k) = c(k) / 12.92; t = v * el_srgbmatrix().'; k = t > 216 / 24389; f = (24389 / 27 * t + 16) / 116; f(k) = nthroot(t(k), 3);
  lab = [116 * f(:, 2) - 16, 500 * (f(:, 1) - f(:, 2)), 200 * (f(:, 2) - f(:, 3))]; if map, return; end, s(end+1:4) = 1; lab = permute(reshape(lab, s([1 2 4 3])), [1 2 4 3]);
end
function rgb = lab2rgb(lab, varargin)
  narginchk(1, 3); type = class(lab); if ~isempty(varargin), el_check(numel(varargin) == 2 && el_istext(varargin{1}) && strcmpi(varargin{1}, 'OutputType') && el_istext(varargin{2}) && any(strcmpi(varargin{2}, {'double', 'single', 'uint8', 'uint16'})), 'lab2rgb', 'the only option is OutputType with double, single, uint8 or uint16'); type = lower(char(varargin{2})); end
  [c, map] = el_colors('lab2rgb', {lab}, {'double', 'single'}); s = size(c); c = reshape(permute(c, [1 2 4 3]), [], 3); f = (c(:, 1) + 16) / 116; f = [f + c(:, 2) / 500, f, f - c(:, 3) / 200]; t = f .^ 3; k = t <= 216 / 24389; t(k) = (116 * f(k) - 16) * 27 / 24389;
  v = t / el_srgbmatrix().'; u = 1.055 * max(v, 0) .^ (1 / 2.4) - 0.055; k = v <= 0.0031308; u(k) = 12.92 * v(k); if ~map, s(end+1:4) = 1; u = permute(reshape(u, s([1 2 4 3])), [1 2 4 3]); end
  if any(strcmp(type, {'uint8', 'uint16'})), rgb = el_fromdouble(double(u), type); else, rgb = cast(u, type); end
end
)EL";

// ---- display ----
static constexpr const char imageShow[] = R"EL(
% Makes an image object in the axes; the program that draws the figure shows it.
function varargout = imshow(im, varargin)
  narginchk(1, Inf); map = []; lim = {}; ax = []; x = []; y = []; a = varargin; if el_istext(im), [im, map] = imread(im); end
  el_check((isnumeric(im) || islogical(im)) && ~issparse(im), 'imshow', 'the first argument must be an image or the name of a file'); if ~isreal(im), warning('Eigenkleid:imshow:complexInput', 'imshow: only the real part of the image is shown'); im = real(im); end
  color = ndims(im) == 3; el_check(ismatrix(im) || color && size(im, 3) == 3, 'imshow', 'the image must be M-by-N or M-by-N-by-3'); el_check(~color || any(strcmp(class(im), {'uint8', 'uint16', 'double', 'single'})), 'imshow', 'an image with three channels must be of the class uint8, uint16, single or double');
  if ~isempty(a) && ~el_istext(a{1}), q = a{1}; a(1) = []; if size(q, 2) == 3 && ~isempty(q), map = q; else, lim = {q}; end, end, el_check(mod(numel(a), 2) == 0, 'imshow', 'options must be given as name and value pairs');
  for k = 1:2:numel(a)
    el_check(el_istext(a{k}), 'imshow', 'the name of an option must be text'); q = a{k+1};
    switch lower(char(a{k})), case 'displayrange', lim = {q}; case 'colormap', map = q; case 'parent', ax = q; case 'xdata', x = q; case 'ydata', y = q; case {'initialmagnification', 'border', 'interpolation', 'reduce'}, otherwise, error('Eigenkleid:imshow:badOption', 'imshow: the option ''%s'' is not known', char(a{k})); end
  end
  if ~isempty(map), el_check(iscolormap(map), 'imshow', 'the color map must have three columns'); end, scaled = ~color && isempty(map); r = [0 1];
  if scaled
    if isempty(lim), if isinteger(im), r = double([intmin(class(im)) intmax(class(im))]); end
    elseif isempty(lim{1}), v = double(im(isfinite(im))); if ~isempty(v), r = [min(v) max(v)]; end
    else, r = double(lim{1}); el_check(isnumeric(lim{1}) && isreal(r) && numel(r) == 2 && r(1) <= r(2), 'imshow', 'the display range must be [low high]'); r = r(:).'; end
    if r(1) == r(2), r(2) = r(1) + max(1, eps(r(1))); end
  end
  n = [size(im, 1) size(im, 2)]; if isempty(x), x = [1 n(2)]; end, if isempty(y), y = [1 n(1)]; end, x = double([x(1) x(end)]); y = double([y(1) y(end)]); if isempty(ax), ax = gca; end, held = ishold(ax); kind = 'direct'; if scaled, kind = 'scaled'; end
  h = image(ax, x, y, im, 'CDataMapping', kind); if scaled, colormap(ax, gray(256)); set(ax, 'CLim', r); elseif ~color, colormap(ax, map); end
  if ~held, set(ax, 'Visible', 'off', 'DataAspectRatio', [1 1 1], 'YDir', 'reverse'); if all(n > 0), d = [diff(x) diff(y)] ./ max(n([2 1]) - 1, 1); d(d == 0) = 1; set(ax, 'XLim', sort(x) + abs(d(1)) * [-0.5 0.5], 'YLim', sort(y) + abs(d(2)) * [-0.5 0.5]); end, end
  if nargout > 0, varargout = {h}; end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryImageScript_H
