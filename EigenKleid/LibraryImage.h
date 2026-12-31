// EigenKleid: color maps, conversion of images and of audio data, windows and spectra.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryImage_H
#define EigenKleid_LibraryImage_H

#include "LibraryMath.h"

#include "LibraryMorphology.h"

namespace EigenKleid {
namespace internal {

// ---- color maps ----
static constexpr const char imageMaps[] = R"EL(
% Number of colors from the optional argument of a map.
function n = el_mapsize(name, a)
  el_check(numel(a) < 2, name, 'too many input arguments'); if isempty(a), n = 256; return; end, n = a{1};
  el_check((isnumeric(n) || islogical(n) || ischar(n)) && isscalar(n) && isreal(n) && double(n) == fix(double(n)), name, 'the number of colors must be an integer scalar'); n = max(double(n), 0);
end
function r = el_ramp(n), r = (0:n-1)' / max(n - 1, 1); end
function m = gray(varargin), m = repmat(el_ramp(el_mapsize('gray', varargin)), 1, 3); end
function m = white(varargin), m = ones(el_mapsize('white', varargin), 3); end
function m = hot(varargin)
  n = el_mapsize('hot', varargin); k = fix(3 * n / 8); i = (1:n)'; m = min(max([i / k, (i - k) / k, (i - 2 * k) / (n - 2 * k)], 0), 1);
end
function m = cool(varargin), r = el_ramp(el_mapsize('cool', varargin)); m = [r, 1 - r, ones(size(r))]; end
function m = autumn(varargin), r = el_ramp(el_mapsize('autumn', varargin)); m = [ones(size(r)), r, zeros(size(r))]; end
function m = spring(varargin), r = el_ramp(el_mapsize('spring', varargin)); m = [ones(size(r)), r, 1 - r]; end
function m = summer(varargin), r = el_ramp(el_mapsize('summer', varargin)); m = [r, 0.5 + r / 2, 0.4 * ones(size(r))]; end
function m = winter(varargin), r = el_ramp(el_mapsize('winter', varargin)); m = [zeros(size(r)), r, 1 - r / 2]; end
function m = bone(varargin), n = el_mapsize('bone', varargin); m = (7 * gray(n) + fliplr(hot(n))) / 8; end
function m = pink(varargin), n = el_mapsize('pink', varargin); m = sqrt((2 * gray(n) + hot(n)) / 3); end
function m = copper(varargin), m = min(el_ramp(el_mapsize('copper', varargin)) .* [1.25 0.7812 0.4975], 1); end
function m = flag(varargin), c = [1 0 0; 1 1 1; 0 0 1; 0 0 0]; m = c(mod(0:el_mapsize('flag', varargin)-1, 4) + 1, :); end
function m = prism(varargin), c = [1 0 0; 1 0.5 0; 1 1 0; 0 1 0; 0 0 1; 2/3 0 1]; m = c(mod(0:el_mapsize('prism', varargin)-1, 6) + 1, :); end
function m = lines(varargin), n = el_mapsize('lines', varargin); o = get(groot, 'defaultAxesColorOrder'); m = o(mod(0:n-1, size(o, 1)) + 1, :); end
function m = hsv(varargin), n = el_mapsize('hsv', varargin); m = ones(n, 3); m(:, 1) = (0:n-1)' / max(n, 1); m = hsv2rgb(m); end
% Three equal trapezoids, each shifted by a quarter of the map.
function m = jet(varargin)
  n = el_mapsize('jet', varargin); k = ceil(n / 4); i = (1:n)' - ceil(k / 2) + (mod(n, 4) == 1); j = [i - k, i, i + k]; m = max(min(min(j, 3 * k - j) / k, 1), 0);
end
% Evenly spaced colors, and then ramps of red, green, blue and gray.
function m = colorcube(varargin)
  n = el_mapsize('colorcube', varargin); if n < 9, m = gray(n); return; end
  k = round(n ^ (1/3)); if k ^ 3 == n, b = k - 1; else, k = k - (k ^ 3 > n); b = k; end, [g, r, b] = ndgrid(el_ramp(k), el_ramp(k), el_ramp(b)); m = [r(:) g(:) b(:)];
  m(all(m == m(:, 1), 2) | sum(m > 0, 2) < 2, :) = []; q = n - size(m, 1); k = floor((q - 1) / 4); t = (1:k)' / k; z = zeros(k, 1); m = [m; t z z; z t z; z z t; gray(q - 3 * k)];
end
% Colors from blue over green to yellow; they are not the values of the original map.
function m = parula(varargin), m = interp1([0 1 2 3]' / 3, [0.2 0.15 0.65; 0.05 0.5 0.85; 0.3 0.75 0.5; 1 0.95 0.1], el_ramp(el_mapsize('parula', varargin))); m = reshape(m, [], 3); end
% The colors are by A. Mikhailov, Google, under the Apache License 2.0; see the file NOTICE.
function m = turbo(varargin)
  n = el_mapsize('turbo', varargin); c = [ ...
    18995 7176 23217; 19483 8339 26149; 19956 9498 29024; 20415 10652 31844; 20860 11802 34607; 21291 12947 37314; ...
    21708 14087 39964; 22111 15223 42558; 22500 16354 45096; 22875 17481 47578; 23236 18603 50004; ...
    23582 19720 52373; 23915 20833 54686; 24234 21941 56942; 24539 23044 59142; 24830 24143 61286; ...
    25107 25237 63374; 25369 26327 65406; 25618 27412 67381; 25853 28492 69300; 26074 29568 71162; ...
    26280 30639 72968; 26473 31706 74718; 26652 32768 76412; 26816 33825 78050; 26967 34878 79631; ...
    27103 35926 81156; 27226 36970 82624; 27334 38008 84037; 27429 39043 85393; 27509 40072 86692; ...
    27576 41097 87936; 27628 42118 89123; 27667 43134 90254; 27691 44145 91328; 27701 45152 92347; ...
    27698 46153 93309; 27680 47151 94214; 27648 48144 95064; 27603 49132 95857; 27543 50115 96594; ...
    27469 51094 97275; 27381 52069 97899; 27273 53040 98461; 27106 54015 98930; 26878 54995 99303; ...
    26592 55979 99583; 26252 56967 99773; 25862 57958 99876; 25425 58950 99896; 24946 59943 99835; ...
    24427 60937 99697; 23874 61931 99485; 23288 62923 99202; 22676 63913 98851; 22039 64901 98436; ...
    21382 65886 97959; 20708 66866 97423; 20021 67842 96833; 19326 68812 96190; 18625 69775 95498; ...
    17923 70732 94761; 17223 71680 93981; 16529 72620 93161; 15844 73551 92305; 15173 74472 91416; ...
    14519 75381 90496; 13886 76279 89550; 13278 77165 88580; 12698 78037 87590; 12151 78896 86581; ...
    11639 79740 85559; 11167 80569 84525; 10738 81381 83484; 10357 82177 82437; 10026 82955 81389; 9750 83714 80342; ...
    9532 84455 79299; 9377 85175 78264; 9287 85875 77240; 9267 86554 76230; 9320 87211 75237; 9451 87844 74265; ...
    9662 88454 73316; 9958 89040 72393; 10342 89600 71500; 10815 90142 70599; 11374 90673 69651; 12014 91193 68660; ...
    12733 91701 67627; 13526 92197 66556; 14391 92680 65448; 15323 93151 64308; 16319 93609 63137; ...
    17377 94053 61938; 18491 94484 60713; 19659 94901 59466; 20877 95304 58199; 22142 95692 56914; ...
    23449 96065 55614; 24797 96423 54303; 26180 96765 52981; 27597 97092 51653; 29042 97403 50321; ...
    30513 97697 48987; 32006 97974 47654; 33517 98234 46325; 35043 98477 45002; 36581 98702 43688; ...
    38127 98909 42386; 39678 99098 41098; 41229 99268 39826; 42778 99419 38575; 44321 99551 37345; ...
    45854 99663 36140; 47375 99755 34963; 48879 99828 33816; 50362 99879 32701; 51822 99910 31622; ...
    53255 99919 30581; 54658 99907 29581; 56026 99873 28623; 57357 99817 27712; 58646 99739 26849; ...
    59891 99638 26038; 61088 99514 25280; 62233 99366 24579; 63323 99195 23937; 64362 98999 23356; ...
    65394 98775 22835; 66428 98524 22370; 67462 98246 21960; 68494 97941 21602; 69525 97610 21294; ...
    70553 97255 21032; 71577 96875 20815; 72596 96470 20640; 73610 96043 20504; 74617 95593 20406; ...
    75617 95121 20343; 76608 94627 20311; 77591 94113 20310; 78563 93579 20336; 79524 93025 20386; ...
    80473 92452 20459; 81410 91861 20552; 82333 91253 20663; 83241 90627 20788; 84133 89986 20926; ...
    85010 89328 21074; 85868 88655 21230; 86709 87968 21391; 87530 87267 21555; 88331 86553 21719; ...
    89112 85826 21880; 89870 85087 22038; 90605 84337 22188; 91317 83576 22328; 92004 82806 22456; ...
    92666 82025 22570; 93301 81236 22667; 93909 80439 22744; 94489 79634 22800; 95039 78823 22831; ...
    95560 78005 22836; 96049 77181 22811; 96507 76352 22754; 96931 75519 22663; 97323 74682 22536; ...
    97679 73842 22369; 98000 73000 22161; 98289 72140 21918; 98549 71250 21650; 98781 70330 21358; ...
    98986 69382 21043; 99163 68408 20706; 99314 67408 20348; 99438 66386 19971; 99535 65341 19577; ...
    99607 64277 19165; 99654 63193 18738; 99675 62093 18297; 99672 60977 17842; 99644 59846 17376; ...
    99593 58703 16899; 99517 57549 16412; 99419 56386 15918; 99297 55214 15417; 99153 54036 14910; ...
    98987 52854 14398; 98799 51667 13883; 98590 50479 13367; 98360 49291 12849; 98108 48104 12332; ...
    97837 46920 11817; 97545 45740 11305; 97234 44565 10797; 96904 43399 10294; 96555 42241 9798; 96187 41093 9310; ...
    95801 39958 8831; 95398 38836 8362; 94977 37729 7905; 94538 36638 7461; 94084 35566 7031; 93612 34513 6616; ...
    93125 33482 6218; 92623 32473 5837; 92105 31489 5475; 91572 30530 5134; 91024 29599 4814; 90463 28696 4516; ...
    89888 27824 4243; 89298 26981 3993; 88691 26152 3753; 88066 25334 3521; 87422 24526 3297; 86760 23730 3082; ...
    86079 22945 2875; 85380 22170 2677; 84662 21407 2487; 83926 20654 2305; 83172 19912 2131; 82399 19182 1966; ...
    81608 18462 1809; 80799 17753 1660; 79971 17055 1520; 79125 16368 1387; 78260 15693 1264; 77377 15028 1148; ...
    76476 14374 1041; 75556 13731 942; 74617 13098 851; 73661 12477 769; 72686 11867 695; 71692 11268 629; ...
    70680 10680 571; 69650 10102 522; 68602 9536 481; 67535 8980 449; 66449 8436 424; 65345 7902 408; ...
    64223 7380 401; 63082 6868 401; 61923 6367 410; 60746 5878 427; 59550 5399 453; 58336 4931 486; 57103 4474 529; ...
    55852 4028 579; 54583 3593 638; 53295 3169 705; 51989 2756 780; 50664 2354 863; 49321 1963 955; 47960 1583 1055] / 1e5; if n == 0, m = zeros(0, 3); elseif n == 1, m = c(256, :); else, m = interp1(1:256, c, linspace(1, 256, n)'); end
end
function tf = iscolormap(m), el_check(nargin == 1, 'iscolormap', 'a map is needed'); tf = isfloat(m) && isreal(m) && ismatrix(m) && size(m, 1) > 0 && size(m, 2) == 3; end
function el_checkmap(m, name), el_check(iscolormap(m) && all(m(:) >= 0 & m(:) <= 1), name, 'the color map must have three columns with values from 0 to 1'); end
% A map with the power 1 - beta, or 1 / (1 + beta) for a negative beta, of its values.
function r = brighten(varargin)
  a = varargin; el_check(any(numel(a) == [1 2]), 'brighten', 'a map and a number, or only a number, are needed'); beta = a{end}; el_check(isfloat(beta) && isscalar(beta) && isreal(beta) && abs(beta) < 1, 'brighten', 'the number must be between -1 and 1'); h = {};
  if numel(a) == 2 && (isfloat(a{1}) && size(a{1}, 2) == 3), m = a{1}; el_checkmap(m, 'brighten'); else, h = a(1:end-1); m = colormap(h{:}); end
  if beta > 0, m = m .^ (1 - beta); else, m = m .^ (1 / (1 + beta)); end
  if nargout > 0 || numel(a) == 2 && isempty(h), r = m; else, colormap(h{:}, m); end
end
% A gray map that gives the values of x equal shares.
function m = contrast(x, n)
  el_check(nargin > 0 && (isnumeric(x) || islogical(x)) && isreal(x), 'contrast', 'a real image is needed'); if nargin < 2, n = 256; end, n = el_mapsize('contrast', {n}); x = double(x(isfinite(x))); lo = min(x(:)); r = max(x(:)) - lo; if isempty(r) || r == 0, r = 1; end
  k = ceil((x(:) - lo) / r * (n - 1) * (1 - 2 * eps)) + 1; c = (1:n)' + cumsum(accumarray(k(:), 1, [n 1])); m = repmat((c - c(1)) / max(c(end) - c(1), 1), 1, 3);
end
function varargout = rgbplot(m, style)
  el_check(nargin > 0 && iscolormap(m), 'rgbplot', 'the first argument must be a color map'); if nargin < 2, style = 'profile'; end, el_check((ischar(style) || isstring(style)) && any(strcmpi(style, {'profile', 'composite'})), 'rgbplot', 'the style must be profile or composite'); n = size(m, 1);
  if strcmpi(style, 'profile'), h = plot((1:n)', m(:, 1), 'r', (1:n)', m(:, 2), 'g', (1:n)', m(:, 3), 'b'); else, h = image(1:n); colormap(m); end, if nargout > 0, varargout = {h}; end
end
)EL";

// ---- images ----
static constexpr const char imageConvert[] = R"EL(
function d = im2double(x, form)
  el_check(nargin > 0, 'im2double', 'an image is needed'); el_check(nargin < 2 || (ischar(form) || isstring(form)) && strcmpi(form, 'indexed'), 'im2double', 'the second argument must be ''indexed''');
  if nargin > 1, u = isa(x, 'uint8') || isa(x, 'uint16'); el_check(isfloat(x) || islogical(x) || u, 'im2double', 'an indexed image must be floating point or of an unsigned integer class'); d = double(x) + u; return; end
  el_check(isfloat(x) || islogical(x) || any(strcmp(class(x), {'uint8', 'uint16', 'int16'})), 'im2double', 'unsupported class of the image'); d = el_todouble(x);
end
function r = im2uint8(x, form), if nargin < 2, form = ''; end, r = el_imageclass('im2uint8', x, form, 'uint8'); end
function r = im2uint16(x, form), if nargin < 2, form = ''; end, r = el_imageclass('im2uint16', x, form, 'uint16'); end
% An image in another integer class. The range of the class stands for 0 to 1; an indexed image keeps its colors, and its first
% index is 0 for integers and 1 for floating point.
function r = el_imageclass(name, x, form, c)
  el_check(isempty(form) || (ischar(form) || isstring(form)) && strcmpi(form, 'indexed'), name, 'the second argument must be ''indexed'''); el_check(isfloat(x) || islogical(x) || any(strcmp(class(x), {'uint8', 'uint16', 'int16'})), name, 'unsupported class of the image');
  if ~isempty(form), k = double(x) - isfloat(x); el_check(all(k(:) >= 0 & k(:) <= double(intmax(c)) & k(:) == fix(k(:))), name, 'an index does not fit the class'); r = cast(k, c); return; end
  if isa(x, 'uint16') && strcmp(c, 'uint8'), r = uint8(floor((double(x) + 128) / 256)); return; end  % as RunMat: the high byte, rounded
  r = cast(double(intmax(c)) * el_todouble(x), c);
end
% Integers become numbers from 0 to 1.
function d = el_todouble(x), d = double(x); if isinteger(x), lo = double(intmin(class(x))); d = (d - lo) / (double(intmax(class(x))) - lo); end, end
function x = el_fromdouble(d, c), if any(strcmp(c, {'double', 'single'})), x = cast(d, c); else, lo = double(intmin(c)); x = cast(d * (double(intmax(c)) - lo) + lo, c); end, end
% The colors of a map or an image as an array of size m-by-n-by-3-by-k; back restores the form of a map.
function [r, map] = el_colors(name, a, classes)
  if numel(a) == 3, el_check(isequal(size(a{1}), size(a{2})) && isequal(size(a{1}), size(a{3})), name, 'the three channels must have the same size'); r = cat(3, a{:}); else, el_check(isscalar(a), name, 'one image or three channels are needed'); r = a{1}; end
  el_check(any(strcmp(class(r), classes)), name, ['unsupported class ''' class(r) '''']); el_check(isreal(r), name, 'the colors must be real'); r = full(r); map = ismatrix(r); el_check(map && size(r, 2) == 3 || size(r, 3) == 3 && ndims(r) < 5, name, 'the colors must have three columns or three channels'); if map, r = reshape(r, [], 1, 3); end
end
function c = hsv2rgb(varargin)
  el_check(nargin > 0, 'hsv2rgb', 'colors are needed'); [h, map] = el_colors('hsv2rgb', varargin, {'double', 'single', 'uint8', 'uint16', 'int8', 'int16'}); if isinteger(h), h = el_todouble(h); end
  H = mod(h(:, :, 1, :), 1) * 6; H(h(:, :, 1, :) == 1) = 0; S = h(:, :, 2, :); V = h(:, :, 3, :); f = @(n) V - V .* S .* max(min(min(mod(n + H, 6), 4 - mod(n + H, 6)), 1), 0); c = cat(3, f(5), f(3), f(1)); if map, c = reshape(c, [], 3); end, if nargin == 1 && issparse(varargin{1}), c = sparse(c); end
end
function h = rgb2hsv(varargin)
  el_check(nargin > 0, 'rgb2hsv', 'colors are needed'); [r, map] = el_colors('rgb2hsv', varargin, {'double', 'single', 'uint8', 'uint16'}); if isinteger(r), r = el_todouble(r); end
  V = max(r, [], 3); C = V - min(r, [], 3); R = r(:, :, 1, :); G = r(:, :, 2, :); B = r(:, :, 3, :); H = zeros(size(V), 'like', r); S = H; k = C > 0 & V == B; H(k) = 4 + (R(k) - G(k)) ./ C(k); k = C > 0 & V == G; H(k) = 2 + (B(k) - R(k)) ./ C(k); k = C > 0 & V == R; H(k) = mod((G(k) - B(k)) ./ C(k), 6);
  k = V > 0; S(k) = C(k) ./ V(k); h = cat(3, H / 6, S, V); if map, h = reshape(h, [], 3); end, if nargin == 1 && issparse(varargin{1}), h = sparse(h); end
end
% The luminance; a map gives a column.
function g = rgb2gray(varargin)
  el_check(nargin == 1, 'rgb2gray', 'an image or a map is needed'); [r, map] = el_colors('rgb2gray', varargin, {'double', 'single', 'uint8', 'uint16', 'int8', 'int16'}); c = class(r); if isinteger(r), r = el_todouble(r); end
  g = el_fromdouble(0.298936 * r(:, :, 1, :) + 0.587043 * r(:, :, 2, :) + 0.114021 * r(:, :, 3, :), c); if map, g = g(:); end
end
% Row numbers of the map for the indices in x; integers count from 0. Indices outside the map become its ends.
function k = el_indices(name, x, m)
  el_check(any(strcmp(class(x), {'double', 'single', 'uint8', 'uint16', 'logical'})) && isreal(x) && ~issparse(x) && (ismatrix(x) || ndims(x) == 4 && size(x, 3) == 1), name, 'the first argument must be an indexed image'); el_check(iscolormap(m), name, 'the second argument must be a color map'); n = size(m, 1);
  k = double(x); el_check(all(k(:) == fix(k(:)) | isnan(k(:))), name, 'the first argument must be an indexed image'); if ~isfloat(x), k = k + 1; end, bad = k < 1 | k > n | isnan(k); if any(bad(:)), warning(['EigenKleid:' name ':outsideMap'], '%s: the image has indices outside of the color map', name); k(isnan(k)) = n; k = min(max(k, 1), n); end
end
function varargout = ind2rgb(x, m)
  el_check(nargin == 2, 'ind2rgb', 'an image and a map are needed'); k = el_indices('ind2rgb', x, m); c = cell(1, 3); for j = 1:3, c{j} = reshape(m(k, j), size(k)); end, if nargout < 2, varargout = {cat(3, c{:})}; else, varargout = c; end
end
function g = ind2gray(x, m)
  el_check(nargin == 2, 'ind2gray', 'an image and a map are needed'); k = el_indices('ind2gray', x, m); g = rgb2gray(double(m)); g = reshape(g(k), size(k)); c = class(x); if islogical(x), c = 'double'; end, g = el_fromdouble(g, c);
end
function [x, m] = gray2ind(I, n)
  el_check(nargin > 0, 'gray2ind', 'an image is needed'); if nargin < 2, n = 64; if islogical(I), n = 2; end, end, el_check((isnumeric(I) || islogical(I)) && isreal(I) && ~issparse(I) && (ismatrix(I) || size(I, 3) == 1), 'gray2ind', 'the image must be grayscale or binary');
  el_check(isnumeric(n) && isscalar(n) && isreal(n) && n >= 1 && n <= 65536 && n == fix(n), 'gray2ind', 'the number of gray values must be an integer from 1 to 65536'); el_check(isfloat(I) || islogical(I) || any(strcmp(class(I), {'uint8', 'uint16', 'int16'})), 'gray2ind', 'unsupported class of the image'); n = double(n); I = el_todouble(I);
  el_check(all(I(:) >= 0 & I(:) <= 1), 'gray2ind', 'a floating point image must have values from 0 to 1'); x = I * (n - 1); if n <= 256, x = uint8(x); else, x = uint16(x); end, m = gray(n);
end
% Indices of the smallest class for a map with n colors; wide allows uint16.
function x = el_toindex(k, n, wide), if n <= 256, x = uint8(k - 1); elseif wide && n <= 65536, x = uint16(k - 1); else, x = k; end, end
function [x, m] = rgb2ind(varargin)
  el_check(any(nargin == [1 3]), 'rgb2ind', 'an image or three channels are needed'); if nargin == 3, el_check(isequal(size(varargin{1}), size(varargin{2})) && isequal(size(varargin{1}), size(varargin{3})), 'rgb2ind', 'the three channels must have the same size'); r = cat(3, varargin{:}); else, r = varargin{1}; end
  el_check((isfloat(r) || isa(r, 'uint8') || isa(r, 'uint16')) && isreal(r) && size(r, 3) == 3 && ndims(r) < 5, 'rgb2ind', 'the image must have three channels'); if isinteger(r), r = el_todouble(r); end, [k, m] = el_uniquecolors(r); x = el_toindex(k, size(m, 1), true);
end
function [k, m] = el_uniquecolors(r)
  s = size(r); s(end+1:4) = 1; [m, ~, k] = unique(reshape(permute(r, [1 2 4 3]), [], 3), 'rows'); k = reshape(k, s([1 2 4])); k = reshape(k, [s(1:2) 1 s(4)]);
end
function [y, m] = cmunique(x, m)
  el_check(nargin > 0, 'cmunique', 'an image is needed'); el_check(any(strcmp(class(x), {'double', 'single', 'uint8', 'uint16'})) && isreal(x), 'cmunique', 'unsupported class of the image');
  if nargin > 1, el_checkmap(m, 'cmunique'); k = el_indices('cmunique', x, m); [m, ~, j] = unique(m, 'rows'); k = reshape(j(k), size(k));
  else, x = el_todouble(x); el_check(ismatrix(x) || ndims(x) == 3 && size(x, 3) == 3, 'cmunique', 'the image must be grayscale or have three channels'); if ismatrix(x), x = repmat(x, [1 1 3]); end, [k, m] = el_uniquecolors(x); end, y = el_toindex(k, size(m, 1), false);
end
function [y, m] = cmpermute(x, m, order)
  el_check(nargin > 1, 'cmpermute', 'an image and a map are needed'); el_check(any(strcmp(class(x), {'double', 'single', 'uint8'})), 'cmpermute', 'unsupported class of the image'); el_checkmap(m, 'cmpermute'); n = size(m, 1); if nargin < 3, order = randperm(n); end
  el_check(isnumeric(order) && isvector(order) && numel(order) == n && isequal(sort(double(order(:))), (1:n)'), 'cmpermute', 'the order must have each index of the map once'); el_check(isreal(x) && ~issparse(x) && all(x(:) == fix(x(:)) & x(:) >= isfloat(x)) && all(double(x(:)) < n + isfloat(x)), 'cmpermute', 'the first argument must be an indexed image');
  p(order) = 1:n; m = m(order, :); if isfloat(x), y = cast(reshape(p(x), size(x)), class(x)); else, y = cast(reshape(p(double(x) + 1), size(x)) - 1, class(x)); end
end
% Colors of a map for an image; the error of each pixel goes to its neighbours.
% Ref: Floyd & Steinberg, Proc. SID 17 (1976) 75.
function x = dither(I, m, qm, qe)
  el_check(any(nargin == [1 2 4]), 'dither', 'an image, and with a map the two numbers of bits, are needed'); el_check(any(strcmp(class(I), {'double', 'single', 'uint8', 'uint16', 'logical'})) && isreal(I) && (ismatrix(I) || ndims(I) == 3 && size(I, 3) == 3), 'dither', 'the image must be grayscale or have three channels'); I = el_todouble(I);
  if nargin == 1, el_check(ismatrix(I), 'dither', 'an image with three channels needs a map'); m = [0 0 0; 1 1 1]; else, el_checkmap(m, 'dither'); el_check(size(m, 1) > 1 && size(m, 1) <= 65536, 'dither', 'the map must have from 2 to 65536 colors'); end, if nargin < 4, qm = 5; qe = 8; end
  el_check(isscalar(qm) && isscalar(qe) && isreal(qm) && isreal(qe) && qm == fix(qm) && qe == fix(qe) && qm > 0 && qe > 0 && qe <= 16, 'dither', 'the numbers of bits must be positive integers'); if ismatrix(I), I = repmat(I, [1 1 3]); end
  x = el_dither(I, double(m), qe >= qm); if size(m, 1) <= 256, x = uint8(x); else, x = uint16(x); end
end
function f = im2frame(x, m)
  el_check(nargin > 0, 'im2frame', 'an image is needed'); el_check(ndims(x) < 5, 'im2frame', 'the image must have at most four dimensions'); el_check(any(size(x, 3) == [1 3]), 'im2frame', 'the image must be indexed or have three channels'); if size(x, 3) == 3, m = []; else, el_check(nargin > 1, 'im2frame', 'an indexed image needs a map'); end
  if nargin > 1 && size(x, 3) == 1, el_check(iscolormap(m), 'im2frame', 'the second argument must be a color map'); end, c = cell(1, size(x, 4)); for k = 1:numel(c), c{k} = x(:, :, :, k); end, f = struct('cdata', c, 'colormap', m);
end
function [x, m] = frame2im(f), el_check(nargin == 1 && isstruct(f) && all(isfield(f, {'cdata', 'colormap'})), 'frame2im', 'a frame with the fields cdata and colormap is needed'); x = cat(4, f.cdata); m = f(1).colormap; end
)EL";

// ---- audio data, windows and spectra ----
static constexpr const char imageSignal[] = R"EL(
function b = el_audiobits(name, a), b = 0; if ~isempty(a) && ~isempty(a{1}), b = a{1}; end, el_check(isnumeric(b) && isscalar(b) && any(b == [0 8 16]), name, 'the number of bits must be 0, 8 or 16'); end
% Ref: ITU-T Recommendation G.711 (1988), Table 2.
function y = lin2mu(x, varargin)
  el_check(nargin > 0 && isnumeric(x) && isreal(x), 'lin2mu', 'the data must be real numbers'); b = el_audiobits('lin2mu', varargin); x = double(x) * 2 ^ (15 - (b > 0) * (b - 1)); a = min(abs(x), 32635) + 132; e = floor(log2(a)) - 7; y = 255 - 16 * e - floor(a ./ 2 .^ (e + 3)) + 16; y(x < 0) = y(x < 0) - 128; y(isnan(x)) = NaN;
end
function y = mu2lin(x, varargin)
  el_check(nargin > 0 && isnumeric(x) && isreal(x), 'mu2lin', 'the data must be real numbers'); b = el_audiobits('mu2lin', varargin); x = double(x); s = x < 128; q = 255 - x - 128 * s; e = floor(q / 16); y = 4 * ((2 * (q - 16 * e) + 33) .* 2 .^ e - 33); y(s) = -y(s); if b == 0, y = y / 32768; elseif b == 8, y = round(y / 256); end
end
% Windows. Ref: Harris, Proc. IEEE 66 (1978) 51, doi:10.1109/PROC.1978.10837, for the cosine sums, the triangle and the
% windows of Gauss, Tukey, Bohman and Parzen (de la Valle-Poussin). The numbers of nuttallwin, flattopwin and barthannwin
% are those of SciPy.
% A sum of cosines; c has the factors with alternating signs.
function w = el_window(name, n, opt, c)
  type = 'double'; opt = cellfun(@char, opt, 'UniformOutput', false); if ~isempty(opt) && any(strcmp(opt{end}, {'double', 'single'})), type = opt{end}; opt(end) = []; end
  el_check((isnumeric(n) || islogical(n)) && isscalar(n) && isreal(n) && n >= 0 && n == fix(n), name, 'the length must be a nonnegative integer'); el_check(isempty(opt) || isscalar(opt) && (ischar(opt{1}) || isstring(opt{1})) && any(strcmp(opt{1}, {'periodic', 'symmetric'})), name, 'the sampling must be periodic or symmetric');
  n = double(n); m = n - 1; if ~isempty(opt) && strcmp(opt{1}, 'periodic'), m = n; end, w = ones(n, 1); if n > 1, t = 2 * pi * (0:n-1)' / m; w = c(1) - c(2) * cos(t); for k = 3:numel(c), w = w + (-1) ^ (k - 1) * c(k) * cos((k - 1) * t); end, end, w = cast(w, type);
end
function w = hann(n, varargin), w = el_window('hann', n, varargin, [0.5 0.5]); end
function w = hanning(n, varargin), w = el_window('hanning', n, varargin, [0.5 0.5]); end
function w = hamming(n, varargin), w = el_window('hamming', n, varargin, [0.54 0.46]); end
function w = blackman(n, varargin), w = el_window('blackman', n, varargin, [0.42 0.5 0.08]); end
function w = bartlett(n), w = el_window('bartlett', n, {}, [1 0]); if n > 1, n = double(n); w = 1 - abs(2 * (0:n-1)' / (n - 1) - 1); end, end
function w = blackmanharris(n, varargin), w = el_window('blackmanharris', n, varargin, [0.35875 0.48829 0.14128 0.01168]); end
function w = nuttallwin(n, varargin), w = el_window('nuttallwin', n, varargin, [0.3635819 0.4891775 0.1365995 0.0106411]); end
function w = flattopwin(n, varargin), w = el_window('flattopwin', n, varargin, [0.21557895 0.41663158 0.277263158 0.083578947 0.006947368]); end
function w = rectwin(n), w = el_window('rectwin', n, {}, [1 0]); end
function w = boxcar(n), w = el_window('boxcar', n, {}, [1 0]); end
function w = triang(n), w = el_window('triang', n, {}, [1 0]); n = double(n); k = (1:n)'; if mod(n, 2), w = 2 * min(k, n + 1 - k) / (n + 1); else, w = (2 * min(k, n + 1 - k) - 1) / n; end, end
% The places from -1 to 1; a window of one point has 0.
function x = el_windowx(name, n), el_window(name, n, {}, [1 0]); n = double(n); x = zeros(n, 1); if n > 1, x = (2 * (0:n-1)' - (n - 1)) / (n - 1); end, end
function w = gausswin(n, a), if nargin < 2, a = 2.5; end, el_check(isnumeric(a) && isscalar(a) && isreal(a), 'gausswin', 'the width must be a real number'); w = exp(-(double(a) * el_windowx('gausswin', n)) .^ 2 / 2); end
function w = bohmanwin(n), x = abs(el_windowx('bohmanwin', n)); w = (1 - x) .* cos(pi * x) + sin(pi * x) / pi; if n > 1, w([1 end]) = 0; end, end
function w = barthannwin(n), x = el_windowx('barthannwin', n) / 2; w = 0.62 - 0.48 * abs(x) + 0.38 * cos(2 * pi * x); if n > 1, w([1 end]) = 0; end, end
function w = parzenwin(n), el_window('parzenwin', n, {}, [1 0]); n = double(n); x = abs(2 * (0:n-1)' - (n - 1)) / n; w = 2 * (1 - x) .^ 3; k = x <= 0.5 & abs(2 * (0:n-1)' - (n - 1)) <= (n - 1) / 2; w(k) = 1 - 6 * x(k) .^ 2 .* (1 - x(k)); end
% Flat in the middle, with cosine edges of the part r of the length.
function w = tukeywin(n, r)
  if nargin < 2, r = 0.5; end, el_check(isnumeric(r) && isscalar(r) && isreal(r), 'tukeywin', 'the part of the edges must be a real number'); if r >= 1, w = el_window('tukeywin', n, {}, [0.5 0.5]); return; end, x = abs(el_windowx('tukeywin', n)); w = ones(size(x)); if r <= 0 || n < 2, return; end, k = x > 1 - r; w(k) = (1 + cos(pi * (x(k) - 1 + r) / double(r))) / 2; w([1 end]) = 0;
end
function w = window(f, n, varargin), narginchk(2, Inf); el_check(isa(f, 'function_handle') || ischar(f) || isstring(f), 'window', 'the window must be a name or a function'); if ~isa(f, 'function_handle'), f = str2func(char(f)); end, w = f(n, varargin{:}); end
% Puts p - 1 zeros after each element, applies the filter h, and takes each element number q.
function y = upfirdn(x, h, p, q)
  narginchk(2, 4); if nargin < 3, p = 1; end, if nargin < 4, q = 1; end, el_check(isnumeric(x) && ismatrix(x) && isnumeric(h) && ismatrix(h) && ~isempty(h), 'upfirdn', 'the signal and the filter must be numeric'); el_check(isscalar(p) && isscalar(q) && p >= 1 && q >= 1 && p == fix(p) && q == fix(q), 'upfirdn', 'the factors must be positive integers'); row = isrow(x); if row, x = x.'; end, if isvector(h), h = h(:); end, n = size(x, 1); c = max(size(x, 2), size(h, 2)); el_check(any(size(x, 2) == [1 c]) && any(size(h, 2) == [1 c]), 'upfirdn', 'the numbers of columns of the signal and the filter do not agree');
  m = (n - 1) * p + size(h, 1); u = zeros(m * (n > 0), size(x, 2), 'like', x); if n > 0, u(1:p:(n-1)*p+1, :) = x; end, y = zeros(m * (n > 0), c); for k = 1:c, y(:, k) = filter(h(:, min(k, end)), 1, u(:, min(k, end))); end, y = y(1:q:end, :); if row && c == 1, y = y.'; end
end
% A filter of order n whose gain goes through the points (f, m), with f from 0 to 1. Its response on a grid is transformed
% back and multiplied with a window.
function b = fir2(n, f, m, varargin)
  narginchk(3, 6); f = double(f(:).'); m = double(m(:).'); el_check(isnumeric(n) && isscalar(n) && n >= 1 && n == fix(n), 'fir2', 'the order must be a positive integer'); el_check(numel(f) == numel(m) && numel(f) > 1 && f(1) == 0 && f(end) == 1 && all(diff(f) >= 0), 'fir2', 'the frequencies must rise from 0 to 1, with a gain for each'); if mod(n, 2) && m(end) ~= 0, n = n + 1; end
  g = 512; if n >= 1024, g = 2 ^ nextpow2(n + 1); end, w = []; lap = []; for k = 1:numel(varargin), v = varargin{k}; if isa(v, 'function_handle') || ischar(v) || isstring(v), w = window(v, n + 1); elseif isscalar(v) && isempty(lap) && k < 3, if k == 1, g = double(v); else, lap = double(v); end, else, w = v; end, end, if isempty(lap), lap = fix(g / 25); end, if isempty(w), w = hamming(n + 1); end, el_check(numel(w) == n + 1, 'fir2', 'the window must have one element more than the order'); el_check(g + 1 > (n + 1) / 2, 'fir2', 'the grid is too small');
  x = linspace(0, 1, g + 1); j = find(diff(f) == 0); for k = j, f(k) = max(f(k) - lap / g / 2, 0); f(k+1) = min(f(k+1) + lap / g / 2, 1); end, el_check(all(diff(f) >= 0), 'fir2', 'the steps are too near to each other'); [f, i] = unique(f); h = interp1(f, m(i), x); h = h .* exp(-1i * pi * x * n / 2); b = real(ifft([h conj(h(end-1:-1:2))])); b = b(1:n+1) .* w(:).';
end
% A filter of order n with the least weighted squared error in the bands f(1:2), f(3:4), ..., where the wanted gain is
% linear from a(1) to a(2) and so on. The integrals are exact.
function b = firls(n, f, a, w, kind)
  narginchk(3, 5); el_check(nargin < 5 && (nargin < 4 || isnumeric(w)), 'firls', 'only filters with an even response are supported'); f = double(f(:)).'; a = double(a(:)).'; el_check(isnumeric(n) && isscalar(n) && n >= 1 && n == fix(n), 'firls', 'the order must be a positive integer'); el_check(numel(f) == numel(a) && mod(numel(f), 2) == 0 && ~isempty(f) && all(diff(f) >= 0) && f(1) >= 0 && f(end) <= 1, 'firls', 'the frequencies must rise from 0 to 1, in pairs, with a gain for each'); if nargin < 4 || isempty(w), w = ones(1, numel(f) / 2); end, el_check(numel(w) == numel(f) / 2 && all(w >= 0), 'firls', 'there must be a nonnegative weight for each band');
  if mod(n, 2) && f(end) == 1 && a(end) ~= 0, n = n + 1; end, odd = mod(n, 2); t = (0:floor(n / 2))' + odd / 2; m = numel(t); Q = zeros(m); r = zeros(m, 1); s = @(x, k) x * sinc(k * x);
  for k = 1:2:numel(f), u = f(k); v = f(k+1); if v == u, continue; end, g = w((k + 1) / 2); Q = Q + g / 2 * (s(v, t - t') - s(u, t - t') + s(v, t + t') - s(u, t + t')); c = (a(k+1) - a(k)) / (v - u); d = a(k) - c * u; r = r + g * (d * (s(v, t) - s(u, t)) + c * (el_firlsline(v, t) - el_firlsline(u, t))); end
  h = Q \ r; h = h(:).'; if odd, b = [fliplr(h) h] / 2; else, b = [fliplr(h(2:end)) / 2, h(1), h(2:end) / 2]; end
end
function y = el_firlsline(x, t), p = pi * t; y = x ^ 2 / 2 * ones(size(t)); k = t ~= 0; y(k) = x * sin(p(k) * x) ./ p(k) + (cos(p(k) * x) - 1) ./ p(k) .^ 2; end
function y = detrend(x, p)
  if nargin < 2, p = 1; elseif ischar(p) || isstring(p), el_check(any(strcmpi(p, {'constant', 'linear'})), 'detrend', 'the order must be constant, linear or a nonnegative integer'); p = double(strcmpi(p, 'linear')); end
  el_check(nargin > 0 && isnumeric(x) && ismatrix(x) && ~isempty(x), 'detrend', 'the data must be a numeric vector or matrix'); el_check(isnumeric(p) && isscalar(p) && isreal(p) && p >= 0 && p == fix(p), 'detrend', 'the order must be constant, linear or a nonnegative integer');
  if ~isfloat(x), x = double(x); end, y = x; if isrow(y), y = y.'; end, n = size(y, 1); t = 2 * el_ramp(n) - 1; [Q, ~] = qr(t .^ (0:min(p, n - 1)), 0); y = y - Q * (Q' * y); y = reshape(y, size(x));
end
% The spectrum of a real vector has the frequencies up to the half of the sampling rate.
function [P, w] = periodogram(x, varargin)
  el_check(nargin > 0 && nargin < 6, 'periodogram', 'one to five arguments are needed'); a = varargin; half = isreal(x); k = cellfun(@(s) ischar(s) || isstring(s), a); el_check(sum(k) < 2, 'periodogram', 'only one range can be given');
  for s = a(k), el_check(any(strcmp(s{1}, {'onesided', 'twosided'})), 'periodogram', 'the range must be onesided or twosided'); half = strcmp(s{1}, 'onesided'); end, a = [a(~k) cell(1, 3)]; el_check(numel(a) < 7, 'periodogram', 'too many input arguments'); [win, N, fs] = a{1:3};
  el_check(isnumeric(x) && isvector(x), 'periodogram', 'the data must be a vector'); x = double(x(:)); n = numel(x); if isempty(win), win = ones(n, 1); end, el_check(isnumeric(win) && isvector(win) && numel(win) == n, 'periodogram', 'the window must be a vector with the length of the data'); win = double(win(:));
  if isempty(N), N = max(256, 2 ^ nextpow2(n)); end, el_check(isnumeric(N) && isscalar(N) && isreal(N) && N >= 1 && N == fix(N), 'periodogram', 'the number of frequencies must be a positive integer'); f = 2 * pi; if ~isempty(fs), f = fs; end, el_check(isnumeric(f) && isscalar(f) && isreal(f) && f > 0, 'periodogram', 'the sampling rate must be a positive number');
  x = x .* win; m = ceil(n / N); x(end+1:m*N) = 0; P = abs(fft(sum(reshape(x, N, m), 2))) .^ 2 / (sum(win .^ 2) * f); w = (0:N-1)' * f / N; if half, k = floor(N / 2) + 1; P = P(1:k); w = w(1:k); i = 2:k - (mod(N, 2) == 0); P(i) = 2 * P(i); end
  if nargout == 0, plot(w, 10 * log10(P)); xlabel('Frequency'); ylabel('Power / frequency (dB)'); grid('on'); clear('P'); end
end
% Overlap and add. Ref: Oppenheim & Schafer, Discrete-Time Signal Processing (2010) Ch. 8.
function y = fftfilt(b, x, n)
  el_check(nargin > 1 && isnumeric(b) && isnumeric(x) && ismatrix(x), 'fftfilt', 'the coefficients and a numeric vector or matrix are needed'); el_check(isvector(b), 'fftfilt', 'the coefficients must be a vector'); row = isrow(x); if row, x = x.'; end, b = double(b(:)); [r, c] = size(x); m = numel(b);
  if nargin < 3, n = max(4 * m, 256); if r < n, n = r + m - 1; end, end, el_check(isnumeric(n) && isscalar(n) && isreal(n) && n >= 1 && n == fix(n), 'fftfilt', 'the length must be a positive integer'); n = 2 ^ nextpow2(max(double(n), m)); if n < m + 1 && r > 1, n = 2 * n; end
  L = n - m + 1; B = fft(b, n); y = zeros(r + m - 1, c); for k = 1:L:r, i = k:min(k + L - 1, r); z = ifft(fft(double(x(i, :)), n, 1) .* B, [], 1); j = 1:numel(i) + m - 1; y(k - 1 + j, :) = y(k - 1 + j, :) + z(j, :); end, y = y(1:r, :);
  if isreal(b) && isreal(x), y = real(y); end, if all(b == fix(b)) && all(x(:) == fix(x(:))), y = round(y); end, if row, y = y.'; end, if isa(x, 'single'), y = single(y); end
end
% The response b(i w) / a(i w) at the angular frequencies w, or at 200 or n frequencies around the roots.
function varargout = freqs(b, a, w)
  narginchk(2, 3); el_check(isnumeric(b) && isnumeric(a) && isvector(b) && isvector(a) && any(a), 'freqs', 'the coefficients must be vectors with a nonzero denominator'); b = double(b); a = double(a);
  if nargin < 3, w = 200; end, el_check(isnumeric(w) && isreal(w) && (isvector(w) || isempty(w)), 'freqs', 'the frequencies must be a real vector'); if isscalar(w) && w >= 2 && w == fix(w), r = abs([roots(b); roots(a)]); r = r(r > 0); if isempty(r), r = 1; end, w = logspace(floor(log10(min(r) / 2)), ceil(log10(max(r) * 2)), w); end
  x = 1i * double(w); h = polyval(b, x) ./ polyval(a, x); if nargout > 0, varargout = {h, w}; return; end
  subplot(2, 1, 1); loglog(w, abs(h)); xlabel('Frequency (rad/s)'); ylabel('Magnitude'); grid('on'); subplot(2, 1, 2); semilogx(w, unwrap(angle(h(:))) * 180 / pi); xlabel('Frequency (rad/s)'); ylabel('Phase (degrees)'); grid('on');
end
% Polynomials b and a with a(1) = 1, so that b(i w) / a(i w) is near to h. Without a number of steps they make the sum of wt |a h - b|^2 small, a linear problem; the steps of the Gauss-Newton method then make the sum of wt |b / a - h|^2 small. The powers are scaled by the largest frequency.
function [b, a] = invfreqs(h, w, nb, na, wt, steps, tol)
  narginchk(4, 7); if nargin < 5 || isempty(wt), wt = ones(size(w)); end, if nargin < 6 || isempty(steps), steps = 0; end, if nargin < 7 || isempty(tol), tol = 0.01; end, el_check(isfloat(h) && isfloat(w) && isreal(w) && numel(h) == numel(w) && isequal(numel(wt), numel(w)) && all(wt(:) >= 0) && any(w(:)), 'invfreqs', 'the response, the frequencies and the weights must have the same number of elements'); el_check(isscalar(nb) && isscalar(na) && all([nb na] >= 0 & [nb na] == fix([nb na])), 'invfreqs', 'the degrees must be nonnegative integers');
  h = double(h(:)); w = double(w(:)); r = sqrt(double(wt(:))); c = max(abs(w)); x = 1i * w / c; P = x .^ (nb:-1:0); Q = x .^ (na:-1:0); H = h .* Q; v = el_realsolve(r .* [P, -H(:, 2:end)], r .* H(:, 1)); b = v(1:nb+1); a = [1; v(nb+2:end)]; f = @(b, a) r .* ((P * b) ./ (Q * a) - h);
  for k = 1:steps
    e = f(b, a); q = Q * a; d = el_realsolve(r .* [P ./ q, -(P * b) .* Q(:, 2:end) ./ q .^ 2], -e); s = 1; while s > 1e-6 && ~(norm(f(b + s * d(1:nb+1), a + s * [0; d(nb+2:end)])) < norm(e)), s = s / 2; end, if s <= 1e-6, break; end, b = b + s * d(1:nb+1); a = a + s * [0; d(nb+2:end)]; if norm(e) - norm(f(b, a)) <= tol * 1e-2 * norm(e), break; end
  end
  b = (b .* c .^ (na - (nb:-1:0)')).'; a = (a .* c .^ (0:na)').';
end
function x = el_realsolve(A, b), x = [real(A); imag(A)] \ [real(b); imag(b)]; end
function [h, w] = freqz(b, varargin)
  el_check(nargin > 0 && nargin < 6, 'freqz', 'one to five arguments are needed'); o = varargin; whole = cellfun(@(s) ischar(s) || isstring(s), o); el_check(all(cellfun(@(s) any(strcmp(s, {'whole', 'half'})), o(whole))), 'freqz', 'the range must be whole or half'); part = 1 + any(strcmp(o(whole), 'whole')); o = [o(~whole) cell(1, 3)]; [a, n, fs] = o{1:3};
  if isempty(a), a = 1; end, if isempty(n), n = 512; end, el_check(isnumeric(b) && isvector(b) && isnumeric(a) && isvector(a), 'freqz', 'the coefficients must be vectors'); el_check(isnumeric(n) && isreal(n) && isvector(n) && (~isscalar(n) || n >= 1 && n == fix(n)), 'freqz', 'the number of frequencies must be a positive integer'); f = 2 * pi; if ~isempty(fs), f = fs; end
  if isscalar(n), w = (0:n-1)' * part * f / (2 * n); else, w = double(n); end, z = exp(-2i * pi * w / f); h = polyval(b(end:-1:1), z) ./ polyval(a(end:-1:1), z);
  if nargout == 0, subplot(2, 1, 1); plot(w, 20 * log10(abs(h))); grid('on'); ylabel('Magnitude (dB)'); subplot(2, 1, 2); plot(w, unwrap(angle(h)) * 180 / pi); grid('on'); xlabel('Frequency'); ylabel('Phase (degrees)'); clear('h'); end
end
% Phases along dim without jumps of more than tol; values that are not finite are left out.
function q = unwrap(p, tol, dim)
  el_check(nargin > 0 && (isnumeric(p) || islogical(p)), 'unwrap', 'the phases must be numeric'); if nargin < 2 || isempty(tol), tol = pi; end, if nargin < 3, dim = el_dim(p); end, el_check(isnumeric(dim) && isscalar(dim) && dim >= 1 && dim == fix(dim), 'unwrap', 'the dimension must be a positive integer'); q = p; if size(p, dim) < 2, return; end
  if ~all(isfinite(p(:)))
    s = size(p); k = [dim 1:dim-1 dim+1:numel(s)]; q = permute(p, k); for j = 1:numel(q) / s(dim), i = isfinite(q(:, j)); if any(i), q(i, j) = unwrap(q(i, j), tol, 1); end, end, q = ipermute(q, k); return;
  end
  d = diff(p, 1, dim); w = mod(d + pi, 2 * pi) - pi; w(w == -pi & d > 0) = pi; c = w - d; c(abs(d) < max(tol, pi)) = 0; s = size(p); s(dim) = 1; q = p + cat(dim, zeros(s), cumsum(c, dim));
end
)EL";

template <typename Config>
void Lib<Config>::registerImage(In& in) {
  // Indices from 0 of the nearest colors in the map C-by-3 for an image M-by-N-by-3, row by row. When the last argument
  // is true, the error of a pixel goes to the next ones with the weights 7, 3, 5 and 1 of 16.
  in.addFunction("el_dither", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    std::vector<double> v = a[0].convertedTo<double>();
    const std::vector<double> map = a[1].convertedTo<double>();
    const bool diffuse = O::isTrue(a[2]);
    const Eigen::Index m = a[0].dim(0), n = a[0].dim(1), colors = a[1].rows(), plane = m * n;
    std::vector<double> index(static_cast<size_t>(plane));
    const auto pass = [&](Eigen::Index i, Eigen::Index j, int k, double e) {
      if (i < m && j >= 0 && j < n) v[size_t(i + j * m + k * plane)] += e;
    };
    for (Eigen::Index i = 0; i < m; ++i)
      for (Eigen::Index j = 0; j < n; ++j) {
        const Eigen::Index at = i + j * m;
        Eigen::Index best = 0;
        double least = std::numeric_limits<double>::infinity();
        for (Eigen::Index c = 0; c < colors; ++c) {
          double d = 0;
          for (int k = 0; k < 3; ++k) {
            const double e = v[size_t(at + k * plane)] - map[size_t(c + k * colors)];
            d += e * e;
          }
          if (d <= least + 1e-12) {  // the last one of equal distances
            least = std::min(d, least);
            best = c;
          }
        }
        index[size_t(at)] = double(best);
        if (!diffuse) continue;
        for (int k = 0; k < 3; ++k) {
          const double e = (v[size_t(at + k * plane)] - map[size_t(best + k * colors)]) / 16;
          pass(i, j + 1, k, 7 * e);
          pass(i + 1, j - 1, k, 3 * e);
          pass(i + 1, j, k, 5 * e);
          pass(i + 1, j + 1, k, e);
        }
      }
    return one(Array::make(ClassId::Double, {m, n}, std::move(index)));
  });
  // b = el_morph(a, neighborhood, dilate) has the class of a.
  in.addFunction("el_morph", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    const bool dilate = O::isTrue(a[2]);
    const size_t d = std::max(a[0].dims().size(), a[1].dims().size());
    const morphology::Sizes s = morphology::sizesOf(a[0].dims(), d), h = morphology::sizesOf(a[1].dims(), d);
    const auto offsets = morphology::offsetsOf(a[1].convertedTo<double>(), h, dilate);
    const Array x = a[0].full();
    return one(x.visitArithmetic([&](auto tag) -> Array {
      using T = decltype(tag);
      if constexpr (is_complex<T>::value) {
        raise("The image must be real", "EigenKleid:imdilate:badInput");
        return Array();
      } else {
        using Limits = std::numeric_limits<T>;
        const std::vector<T> v = x.convertedTo<T>();
        const T low = Limits::has_infinity ? T(-Limits::infinity()) : Limits::lowest();
        const T high = x.is(ClassId::Logical) ? T(1) : Limits::has_infinity ? Limits::infinity() : Limits::max();
        return Array::make(x.classId(), x.dims(),
                           dilate ? morphology::extreme<T, true>(v, s, offsets, low)
                                  : morphology::extreme<T, false>(v, s, offsets, high));
      }
    }));
  });
  // [d, index] = el_distance(bw, metric): squared Euclidean, city block, chessboard and quasi-Euclidean distances.
  in.addFunction("el_distance", [](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    morphology::Distances r = morphology::distances(a[0].convertedTo<double>(), morphology::sizesOf(a[0].dims(), 2),
                                                    morphology::Metric(toInt(a[1])));
    std::vector<double> index;
    for (const Eigen::Index k : r.nearest) index.push_back(double(k + 1));
    return {Array::make(ClassId::Double, a[0].dims(), std::move(r.value)),
            Array::make(ClassId::Double, a[0].dims(), std::move(index))};
  });
  in.addFunction("el_components", [](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    std::vector<double> out;
    const double n = morphology::label(a[0].convertedTo<double>(), a[0].rows(), O::isTrue(a[1]), out);
    return {Array::make(ClassId::Double, a[0].dims(), std::move(out)), number(n)};
  });
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse) {
    in.setSubject("signal");
    for (const char* s : {imageSignal, signalFilters, signalSamples, signalSpectra}) in.addScriptFunctions(s);
    in.setSubject("matlab/images");
    for (const char* s : {imageMaps, imageConvert, imageFilters, imageShapes, imageColors, imageShow})
      in.addScriptFunctions(s);
  }
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse && Config::classdef)
    in.addScriptFunctions(imageStrel);
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryImage_H
