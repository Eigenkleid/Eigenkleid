// EigenKleid: graphics functions in the interpreted language that change figures, axes and patches.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryGraphicsTools_H
#define EigenKleid_LibraryGraphicsTools_H

namespace EigenKleid {
namespace internal {

static constexpr const char graphicsTools[] = R"EL(
% ---- light on surfaces ----
% The unit vector of a direction: [azimuth elevation] in degrees, as in view, or [x y z].
function v = el_direction(v, name)
  el_check(isnumeric(v) && isreal(v) && any(numel(v) == [2 3]), name, 'a direction needs two angles or three coordinates'); v = double(v(:).'); if numel(v) == 2, v = v * pi / 180; v = [sin(v(1)) * cos(v(2)), -cos(v(1)) * cos(v(2)), sin(v(2))]; end, v = v / norm(v);
end
function r = diffuse(nx, ny, nz, light)
  narginchk(4, 4); [nx, ny, nz] = el_unitnormals(nx, ny, nz, 'diffuse'); s = el_direction(light, 'diffuse'); r = max(s(1) * nx + s(2) * ny + s(3) * nz, 0);
end
% The part of the light that a mirror sends to the viewer, with an exponent for the size of the spot.
function r = specular(nx, ny, nz, light, viewer, spot)
  narginchk(5, 6); if nargin < 6, spot = 10; end, el_check(isnumeric(spot) && isreal(spot) && isscalar(spot) && spot > 0, 'specular', 'the exponent must be a positive number'); [nx, ny, nz] = el_unitnormals(nx, ny, nz, 'specular'); s = el_direction(light, 'specular'); v = el_direction(viewer, 'specular');
  a = s(1) * nx + s(2) * ny + s(3) * nz; b = v(1) * nx + v(2) * ny + v(3) * nz; r = max(2 * a .* b - s * v.', 0) .^ double(spot); r(a < 0) = 0;
end
function [x, y, z] = el_unitnormals(x, y, z, name), el_check(isnumeric(x) && isnumeric(y) && isnumeric(z) && isequal(size(x), size(y), size(z)), name, 'the normals must be three arrays of the same size'); d = sqrt(double(x) .^ 2 + double(y) .^ 2 + double(z) .^ 2); d(d == 0) = 1; x = double(x) ./ d; y = double(y) ./ d; z = double(z) ./ d; end
% surfl(x, y, z, light, [ambient diffuse specular spot]): a surface with the brightness as color, or with a light.
function varargout = surfl(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n > 0, 'surfl', 'z is needed'); q = a(1:n); a = a(n+1:end); m = 1; if n >= 3 && ~(isvector(q{2}) && any(numel(q{2}) == [2 3]) && ~isvector(q{1})), m = 3; end, el_check(n <= m + 2, 'surfl', 'too many arguments'); p = q(m+1:end); q = q(1:m); how = 'cdata';
  if mod(numel(a), 2) == 1, el_check(el_istext(a{1}) && any(strcmpi(a{1}, {'light', 'cdata'})), 'surfl', 'the lighting must be light or cdata'); how = lower(char(a{1})); a(1) = []; end, el_check(ismatrix(q{m}) && all(size(q{m}) > 1), 'surfl', 'z must be a matrix'); el_check(m == 1 || isvector(q{1}) && isvector(q{2}) && numel(q{1}) == size(q{3}, 2) && numel(q{2}) == size(q{3}, 1) || isequal(size(q{1}), size(q{2}), size(q{3})), 'surfl', 'the sizes of x, y and z do not agree');
  held = ishold(ax); k = [0.55 0.6 0.4 10]; if numel(p) > 1, k = double(p{2}(:).'); el_check(isreal(k) && numel(k) == 4, 'surfl', 'the four numbers for the reflection are needed'); end, h = surf(ax, q{:}); v = get(ax, 'View'); s = [v(1) + 45, v(2)]; if ~isempty(p) && ~isempty(p{1}), s = p{1}; end, el_direction(s, 'surfl');
  if strcmp(how, 'light'), light('Parent', ax, 'Position', el_direction(s, 'surfl')); set(h, 'AmbientStrength', k(1), 'DiffuseStrength', k(2), 'SpecularStrength', k(3), 'SpecularExponent', k(4), 'FaceLighting', 'phong');
  else  % the normals of the surface as it appears, with axes of about the same length
    d = get(ax, 'DataAspectRatio'); if strcmp(get(ax, 'DataAspectRatioMode'), 'auto'), d = [1 1 1]; w = {'XData', 'YData', 'ZData'}; for j = 1:3, u = double(get(h, w{j})); u = u(isfinite(u)); if ~isempty(u) && max(u) > min(u), d(j) = max(u) - min(u); end, end, end
    if m == 1, [x, y] = meshgrid(1:size(q{1}, 2), 1:size(q{1}, 1)); q = {x, y, q{1}}; end, [nx, ny, nz] = surfnorm(double(q{1}) / d(1), double(q{2}) / d(2), double(q{3}) / d(3)); set(h, 'CData', (k(1) + k(2) * diffuse(nx, ny, nz, s) + k(3) * specular(nx, ny, nz, s, v, k(4))) / sum(k(1:3))); if ~held, set(ax, 'CLim', [0 1]); end
  end, if ~isempty(a), set(h, a{:}); end, if nargout > 0, varargout = {h}; end
end
% ---- patches ----
% Fewer triangles: r is the part that stays, or for r > 1 their number.
function varargout = reducepatch(varargin)
  a = varargin; el_check(nargin > 0, 'reducepatch', 'a patch is needed'); while ~isempty(a) && el_istext(a{end}), el_check(any(strcmpi(a{end}, {'fast', 'verbose'})), 'reducepatch', 'the option must be fast or verbose'); a(end) = []; end, el_check(~isempty(a), 'reducepatch', 'a patch is needed'); p = []; r = 0.5;
  if el_ish(a{1}, 'patch'), p = a{1}; f = get(p, 'Faces'); v = get(p, 'Vertices'); a(1) = []; elseif isstruct(a{1}), el_check(isscalar(a{1}) && all(isfield(a{1}, {'faces', 'vertices'})), 'reducepatch', 'the structure needs the fields faces and vertices'); f = a{1}.faces; v = a{1}.vertices; a(1) = []; else, el_check(numel(a) > 1, 'reducepatch', 'a patch, or faces and vertices are needed'); [f, v] = deal(a{1:2}); a(1:2) = []; end
  el_check(numel(a) < 2, 'reducepatch', 'too many arguments'); if ~isempty(a), r = a{1}; end, el_check(isnumeric(r) && isreal(r) && isscalar(r) && r > 0, 'reducepatch', 'the reduction must be a positive number'); f = double(f); v = double(v); el_check(isreal(v) && any(size(v, 2) == [2 3]) && ismatrix(f) && (isempty(f) || size(f, 2) > 2), 'reducepatch', 'the faces need three points or more, and the vertices two or three columns'); d = size(v, 2); if d == 2, v(:, 3) = 0; end
  t = zeros(0, 3); for k = 3:size(f, 2), u = f(:, [1 k-1 k]); t = [t; u(~any(isnan(u), 2), :)]; end, t = t(t(:, 1) ~= t(:, 2) & t(:, 2) ~= t(:, 3) & t(:, 1) ~= t(:, 3), :); el_check(all(t(:) >= 1 & t(:) <= size(v, 1) & t(:) == fix(t(:))), 'reducepatch', 'the faces refer to vertices that do not exist');
  n = r; if r <= 1, n = r * size(t, 1); end, [f, v] = el_simplify(t, v, floor(n)); v = v(:, 1:d); if nargout > 1, varargout = {f, v}; elseif nargout == 1 || isempty(p), varargout = {struct('faces', f, 'vertices', v)}; else, set(p, 'Faces', f, 'Vertices', v); end
end
% The rectangles between the points of a surface as faces, or two triangles for each.
function varargout = surf2patch(varargin)
  a = varargin; three = false; if ~isempty(a) && el_istext(a{end}), el_check(strncmpi(a{end}, 'triangles', 1), 'surf2patch', 'the option must be triangles'); three = true; a(end) = []; end, c = [];
  if isscalar(a) && el_ish(a{1}, 'surface'), c = get(a{1}, 'CData'); a = {get(a{1}, 'XData'), get(a{1}, 'YData'), get(a{1}, 'ZData')}; elseif any(numel(a) == [2 4]), c = a{end}; a(end) = []; end, el_check(any(numel(a) == [1 3]) && all(cellfun(@(q) isnumeric(q) && isreal(q) && ismatrix(q), a)), 'surf2patch', 'a surface, z, or x, y and z are needed'); z = double(a{end}); [m, n] = size(z); el_check(m > 1 && n > 1, 'surf2patch', 'z must have at least two rows and two columns');
  if isscalar(a), [x, y] = meshgrid(1:n, 1:m); else, x = double(a{1}); y = double(a{2}); if isvector(x) && isvector(y) && numel(x) == n && numel(y) == m, [x, y] = meshgrid(x, y); end, end, el_check(isequal(size(x), size(y), size(z)), 'surf2patch', 'the sizes of x, y and z do not agree'); if isempty(c), c = z; end, el_check(size(c, 1) == m && size(c, 2) == n && any(size(c, 3) == [1 3]), 'surf2patch', 'the size of the colors does not agree with z');
  k = reshape((1:m-1)' + (0:n-2) * m, [], 1); f = [k, k + m, k + m + 1, k + 1]; if three, f = [f(:, [1 2 3]); f(:, [1 3 4])]; end, v = [x(:) y(:) z(:)]; c = reshape(double(c), m * n, []); if nargout > 1, varargout = {f, v, c}; else, varargout = {struct('faces', f, 'vertices', v, 'facevertexcdata', c)}; end
end
% ---- figures and axes ----
% Two axes in one place: that of the second curves has its scale on the right side and no background.
function varargout = plotyy(varargin)
  a = varargin; ax = []; if ~isempty(a) && el_ish(a{1}, 'axes'), ax = a{1}; a(1) = []; end, el_check(any(numel(a) == 4:6) && all(cellfun(@isnumeric, a(1:4))), 'plotyy', 'x1, y1, x2 and y2 are needed'); f = {@plot, @plot}; for k = 5:numel(a), el_check(el_istext(a{k}) || isa(a{k}, 'function_handle'), 'plotyy', 'the functions must be names or handles'); f(k-4:2) = a(k); end
  if isempty(ax), if isempty(get(groot, 'CurrentFigure')) || strcmp(get(gcf, 'NextPlot'), 'replacechildren'), figure; end, ax = gca; end, for k = 1:2, if ~isa(f{k}, 'function_handle'), el_check(exist(char(f{k})) > 0, 'plotyy', ['the function ' char(f{k}) ' does not exist']); f{k} = str2func(char(f{k})); end, end
  g = ancestor(ax, 'figure'); axes(ax); h1 = f{1}(a{1:2}); c = get(ax, 'ColorOrder'); n = min(numel(h1), size(c, 1) - 1); ax(2) = axes('Parent', get(ax, 'Parent'), 'Units', get(ax, 'Units'), 'Position', get(ax, 'Position')); set(ax(2), 'ColorOrder', c([n+1:end 1:n], :)); held = get(ax(2), 'NextPlot'); set(ax(2), 'NextPlot', 'add'); h2 = f{2}(a{3:4}); set(ax(2), 'NextPlot', held);
  set(ax(1), 'YAxisLocation', 'left', 'YColor', c(1, :), 'Box', 'off'); set(ax(2), 'YAxisLocation', 'right', 'Color', 'none', 'YColor', c(n+1, :), 'Box', 'off'); x = [double(a{1}(:)); double(a{3}(:))]; x = x(isfinite(x)); if ~isempty(x) && max(x) > min(x) && all(strcmp(get(ax, 'XLimMode'), 'auto')), set(ax, 'XLim', [min(x) max(x)]); end, set(g, 'CurrentAxes', ax(1)); if nargout > 0, varargout = {ax, h1, h2}; end
end
% Two y-axes in one axes: the properties of the side that is not active are in the application data.
function yyaxis(varargin)
  [ax, a] = el_axarg(varargin); el_check(isscalar(a) && el_istext(a{1}) && any(strcmpi(a{1}, {'left', 'right'})), 'yyaxis', 'the side must be left or right'); k = 1 + strcmpi(a{1}, 'right'); was = el_yside(ax, k); if was == k, return; end
  names = {'YLim', 'YTick', 'YTickLabel', 'YTickLabelRotation', 'YScale', 'YDir', 'YColor', 'YMinorTick', 'YLabel', 'ColorOrder', 'ColorOrderIndex', 'YAxisLocation', 'YLimMode', 'YTickMode', 'YTickLabelMode'};
  if was == 0
    c = get(ax, 'ColorOrder'); c = c([1 min(2, end)], :); set(ax, 'YAxisLocation', 'left', 'YColor', c(1, :), 'ColorOrder', c(1, :), 'ColorOrderIndex', 1); sides = {[], {[0 1], [], {}, 0, 'linear', 'normal', c(2, :), 'off', el_gnew('text', ax, 'HandleVisibility', 'off'), c(2, :), 1, 'right', 'auto', 'auto', 'auto'}}; was = 1;
  else, sides = getappdata(ax, 'YSides'); end
  if was ~= k, sides{was} = get(ax, names); p = [names; sides{k}]; set(ax, p{:}); end, setappdata(ax, 'YSides', sides);
end
% The box of the plot in the units of the axes; with fixed proportions it is smaller than the position.
function p = tightPosition(ax, varargin)
  el_check(nargin > 0 && el_ish(ax, 'axes') && isscalar(ax), 'tightPosition', 'axes are needed'); s = el_optstruct(varargin, 'tightPosition', {'IncludeLabels'}, struct('IncludeLabels', false)); p = get(ax, 'Position'); r = [];
  if strcmp(get(ax, 'PlotBoxAspectRatioMode'), 'manual'), r = get(ax, 'PlotBoxAspectRatio'); elseif strcmp(get(ax, 'DataAspectRatioMode'), 'manual') && strcmp(get(ax, 'XLimMode'), 'manual') && strcmp(get(ax, 'YLimMode'), 'manual'), d = get(ax, 'DataAspectRatio'); r = [diff(get(ax, 'XLim')) / d(1), diff(get(ax, 'YLim')) / d(2)]; end
  if ~isempty(r) && isequal(mod(get(ax, 'View'), 180), [0 90])
    u = get(ax, 'Units'); set(ax, 'Units', 'points'); q = get(ax, 'Position'); set(ax, 'Units', u); w = q(3:4); w = min(w, w([2 1]) .* [r(1) / r(2), r(2) / r(1)]) ./ w .* p(3:4); p = [p(1:2) + (p(3:4) - w) / 2, w];
  end
  if el_opton(s.IncludeLabels), t = get(ax, 'TightInset'); p = p + [-t(1:2), t(1:2) + t(3:4)]; end
end
% Moves objects among the children of their parent; the first child is on top.
function uistack(h, how, n)
  narginchk(1, 3); if nargin < 2, how = 'up'; end, if nargin < 3, n = 1; end, el_check(~isempty(h) && all(isgraphics(h(:))), 'uistack', 'graphics objects are needed'); el_check(el_istext(how) && any(strcmpi(how, {'up', 'down', 'top', 'bottom'})), 'uistack', 'the direction must be up, down, top or bottom'); el_check(isnumeric(n) && isscalar(n) && n >= 0 && n == fix(n), 'uistack', 'the number of steps must be a nonnegative integer');
  p = get(h(1), 'Parent'); for k = 2:numel(h), el_check(isequal(get(h(k), 'Parent'), p), 'uistack', 'the objects must have the same parent'); end, c = allchild(p); m = numel(c); in = false(1, m); for k = 1:numel(h), for j = 1:m, in(j) = in(j) || isequal(c(j), h(k)); end, end, o = 1:m;
  switch lower(char(how)), case 'top', o = [o(in) o(~in)]; case 'bottom', o = [o(~in) o(in)]; case 'up', for s = 1:min(n, m), for j = 2:m, if in(o(j)) && ~in(o(j-1)), o([j-1 j]) = o([j j-1]); end, end, end, otherwise, for s = 1:min(n, m), for j = m-1:-1:1, if in(o(j)) && ~in(o(j+1)), o([j j+1]) = o([j+1 j]); end, end, end, end, set(p, 'Children', c(o));
end
function varargout = alim(varargin), [varargout{1:max(nargout, isempty(varargin) || nargin == 1 && isobject(varargin{1}))}] = el_limits('A', varargin); end
% The ticks of a polar plot.
function varargout = rticks(varargin), [varargout{1:max(nargout, el_polarasks(varargin))}] = el_polarticks('rticks', varargin); end
function varargout = thetaticks(varargin), [varargout{1:max(nargout, el_polarasks(varargin))}] = el_polarticks('thetaticks', varargin); end
function tf = el_polarasks(a), tf = isempty(a) || isscalar(a) && el_ish(a{1}); end
function varargout = el_polarticks(name, a)
  [ax, a] = el_axarg(a); el_check(numel(a) < 2, name, 'too many arguments'); r = getappdata(ax, 'el_polar'); el_check(~isempty(r), name, 'the axes have no polar plot'); varargout = {};
  if ~isempty(a), v = a{1}; if el_istext(v), el_check(strcmpi(v, 'auto'), name, 'the ticks must be a vector or auto'); v = []; else, el_check(isnumeric(v) && isreal(v) && (isempty(v) || isvector(v)) && all(diff(double(v(:))) > 0), name, 'the ticks must be increasing numbers'); v = double(v(:).'); if isempty(v), v = zeros(1, 0); end, end, r.(name) = v; setappdata(ax, 'el_polar', r); if nargout == 0, return; end, end
  v = r.(name); if isequal(size(v), [0 0]), if name(1) == 't', v = 0:30:330; else, m = max(r.radius, realmin); d = 10 ^ floor(log10(m / 2)); q = d * [1 2 5 10 20]; d = q(find(m ./ q <= 5, 1)); v = d * (0:ceil(m / d - 1e-9)); end, end, varargout = {v};
end
% The size and the place of a figure on paper, in inches.
function varargout = orient(varargin)
  a = varargin; f = []; if ~isempty(a) && el_ish(a{1}), f = ancestor(a{1}, 'figure'); a(1) = []; end, if isempty(f), f = gcf; end, el_check(numel(a) < 2, 'orient', 'a figure and an orientation are the arguments');
  if isempty(a), p = get(f, 'PaperPosition'); s = get(f, 'PaperSize'); r = get(f, 'PaperOrientation'); if strcmp(r, 'portrait') && all(abs(p - [0.25 0.25 s - 0.5]) < 1e-6), r = 'tall'; end, varargout = {r}; return; end
  el_check(el_istext(a{1}) && any(strcmpi(a{1}, {'portrait', 'landscape', 'tall'})), 'orient', 'the orientation must be portrait, landscape or tall'); how = lower(char(a{1})); s = sort(get(f, 'PaperSize')); if how(1) == 'l', s = fliplr(s); end, p = [0.25 0.25 s - 0.5]; o = how;
  if how(1) == 'p', w = s(1) * 0.684; h = w * 0.75; p = [(s(1) - w) / 2, (s(2) - h) / 2, w, h]; elseif how(1) == 't', o = 'portrait'; end, set(f, 'PaperOrientation', o, 'PaperSize', s, 'PaperPosition', p);
end
% The complement of the colors, or a background color with lines and texts that contrast with it.
function whitebg(varargin)
  a = varargin; f = []; if ~isempty(a) && isobject(a{1}), f = a{1}; a(1) = []; for k = 1:numel(f), el_check(el_ish(f(k), 'figure'), 'whitebg', 'the first argument must be a figure'); end, end, if isempty(f), f = gcf; end, el_check(numel(a) < 2 && (isempty(a) || el_istext(a{1}) || isnumeric(a{1}) && numel(a{1}) == 3), 'whitebg', 'figures and a color are the arguments');
  for k = 1:numel(f)
    x = findall(f(k), 'Type', 'axes'); for j = numel(x):-1:1, if ischar(get(x(j), 'Color')), x(j) = []; end, end, if isempty(a), b = 1 - get(f(k), 'Color'); set(f(k), 'Color', b); else, t = line([0 1], [0 1], 'Parent', axes('Parent', f(k), 'Visible', 'off'), 'Color', a{1}); b = get(t, 'Color'); delete(get(t, 'Parent')); if ischar(b), continue; end, set(f(k), 'Color', b); end
    for j = 1:numel(x)
      if isempty(a), c = 1 - get(x(j), 'Color'); else, c = b; end, set(x(j), 'Color', c); dark = c * [0.299; 0.587; 0.114] < 0.5; ink = 0.15 + 0.7 * dark; set(x(j), 'XColor', ink * [1 1 1], 'YColor', ink * [1 1 1], 'ZColor', ink * [1 1 1]); q = [findall(x(j), 'Type', 'line'); findall(x(j), 'Type', 'text')]; for i = 1:numel(q), u = get(q(i), 'Color'); if isnumeric(u) && norm(u - (1 - dark) * [1 1 1]) > 1.7, set(q(i), 'Color', 1 - u); end, end
    end
  end
end
% Moves the camera, without a turn, until the objects or axes fill the view.
function camlookat(h)
  narginchk(0, 1); if nargin == 0, h = gca; end, if isempty(h), return; end, el_check(isobject(h) && all(isgraphics(h(:))), 'camlookat', 'the arguments must be graphics objects'); ax = ancestor(h(1), 'axes'); el_check(~isempty(ax), 'camlookat', 'the objects must be in axes'); q = h(:); if el_ish(h(1), 'axes'), q = allchild(ax); end, low = Inf(1, 3); high = -low;
  for k = 1:numel(q), for d = 1:3, n = char('W' + d); if ~isprop(q(k), [n 'Data']) || any(strcmp(get(q(k), 'Type'), {'text'})), continue; end, v = double(get(q(k), [n 'Data'])); v = v(isfinite(v)); if isempty(v), v = 0; end, low(d) = min(low(d), min(v(:))); high(d) = max(high(d), max(v(:))); end, end, if ~all(isfinite(low)), return; end
  s = get(ax, 'DataAspectRatio'); c = (low + high) / 2; r = norm((high - low) ./ s) / 2; if r == 0, r = 1; end, v = (get(ax, 'CameraPosition') - get(ax, 'CameraTarget')) ./ s; v = v / norm(v) * r / sin(get(ax, 'CameraViewAngle') * pi / 360); set(ax, 'CameraTarget', c, 'CameraPosition', c + v .* s);
end
% ---- matrices for transformations ----
% makehgtform('translate', v, 'scale', s, 'xrotate', t, 'yrotate', t, 'zrotate', t, 'axisrotate', axis, t, ...): the
% product in this order.
function M = makehgtform(varargin)
  M = eye(4); a = varargin; el_check(all(cellfun(@(q) el_istext(q) || isnumeric(q) && isreal(q), a)), 'makehgtform', 'names and real numbers are needed');
  while ~isempty(a)
    el_check(el_istext(a{1}), 'makehgtform', 'the name of a transformation is needed'); name = lower(char(a{1})); a(1) = []; n = 0; while n < numel(a) && isnumeric(a{n+1}), n = n + 1; end, v = cellfun(@(q) double(q(:).'), a(1:n), 'UniformOutput', false); v = [v{:}]; a(1:n) = []; T = eye(4);
    switch name
      case 'translate', el_check(numel(v) == 3, 'makehgtform', 'translate needs three numbers'); T(1:3, 4) = v; case 'scale', el_check(any(numel(v) == [1 3]) && all(v ~= 0), 'makehgtform', 'scale needs one or three numbers that are not zero'); T(1:3, 1:3) = diag(v .* [1 1 1]);
      case {'xrotate', 'yrotate', 'zrotate', 'axisrotate'}, el_check(numel(v) == 1 + 3 * (name(1) == 'a'), 'makehgtform', [name ' needs an angle, and an axis for axisrotate']); if name(1) == 'a', el_check(any(v(1:3)), 'makehgtform', 'the axis must not be zero'); u = v(1:3) / norm(v(1:3)); else, u = double('xyz' == name(1)); end, t = v(end); K = [0 -u(3) u(2); u(3) 0 -u(1); -u(2) u(1) 0]; T(1:3, 1:3) = cos(t) * eye(3) + sin(t) * K + (1 - cos(t)) * (u.' * u);
      otherwise, error('EigenKleid:makehgtform:badInput', 'makehgtform: the transformation ''%s'' is not known', name);
    end, M = M * T;
  end
end
% The parallel projection for a view: the first two rows give the place on the screen.
function T = viewmtx(az, el, angle, varargin)
  narginchk(2, 4); el_check(isnumeric(az) && isscalar(az) && isnumeric(el) && isscalar(el), 'viewmtx', 'the azimuth and the elevation must be numbers'); el_check(nargin < 3 || isequal(double(angle), 0), 'viewmtx', 'only the parallel projection is supported'); a = double(az) * pi / 180; e = double(el) * pi / 180; T = [cos(a) sin(a) 0 0; -sin(e)*sin(a) sin(e)*cos(a) cos(e) 0; cos(e)*sin(a) -cos(e)*cos(a) sin(e) 0; 0 0 0 1];
end
% ---- movies, data tips and variables ----
% Shows the frames one after the other: forward, or with a negative number also backward, n(1) times, in the order n(2:end).
function movie(varargin)
  a = varargin; h = []; if ~isempty(a) && isobject(a{1}) && ~isstruct(a{1}), h = a{1}; el_check(el_ish(h), 'movie', 'a figure or axes are needed'); a(1) = []; end, el_check(any(numel(a) == 1:4 - isempty(h)), 'movie', 'the frames, the number of times and the frames in a second are the arguments'); m = a{1}; n = 1; rate = 12; if numel(a) > 1, n = a{2}; end, if numel(a) > 2, rate = a{3}; end
  el_check(isstruct(m) && all(isfield(m, {'cdata', 'colormap'})), 'movie', 'the frames must be a structure array with cdata and colormap'); el_check(numel(m) > 1, 'movie', 'two frames or more are needed'); el_check(isnumeric(n) && isreal(n) && isvector(n) && n(1) ~= 0 && n(1) == fix(n(1)), 'movie', 'the number of times must be an integer that is not zero'); el_check(isnumeric(rate) && isreal(rate) && isscalar(rate) && rate > 0, 'movie', 'the frames in a second must be a positive number');
  o = double(n(2:end)); el_check(all(o >= 1 & o <= numel(m) & o == fix(o)), 'movie', 'the order must have numbers of frames'); if isempty(o), o = 1:numel(m); end, if n(1) < 0, o = [o fliplr(o)]; end, if isempty(h), ax = gca; elseif el_ish(h, 'axes'), ax = h; else, figure(h); ax = gca; end, o = repmat(o(:).', 1, abs(n(1))); p = [];
  shown = el_uishown() && strcmp(get(ancestor(ax, 'figure'), 'Visible'), 'on'); if ~shown, o = o(end); end, for k = o, if isempty(m(k).cdata), continue; end, if isempty(p) || ~isgraphics(p), p = image('Parent', ax, 'CData', m(k).cdata); set(ax, 'YDir', 'reverse'); else, set(p, 'CData', m(k).cdata); end, if ~isempty(m(k).colormap), colormap(ax, m(k).colormap); end, if shown, drawnow; pause(1 / double(rate)); end, end
end
% The states of the figure in which a mouse zooms, moves and turns the view. They keep their properties, but nothing acts on
% them, because the figures have no such tools.
function varargout = zoom(varargin), [varargout{1:nargout}] = el_mousemode('zoom', varargin, nargout); end
function varargout = pan(varargin), [varargout{1:nargout}] = el_mousemode('pan', varargin, nargout); end
function varargout = rotate3d(varargin), [varargout{1:nargout}] = el_mousemode('rotate3d', varargin, nargout); end
function varargout = el_mousemode(name, a, n)
  f = []; if ~isempty(a) && (isobject(a{1}) || isnumeric(a{1}) && numel(a) > 1), el_check(isscalar(a{1}) && ishghandle(a{1}), name, 'a figure or axes are needed'); f = ancestor(a{1}, 'figure'); a(1) = []; end, varargout = {};
  if isempty(f), f = gcf; end, key = ['el_mode_' name]; d = getappdata(f, key); if isempty(d), d = el_modeobject(f); setappdata(f, key, d); end
  if isscalar(a) && el_istext(a{1}) && any(strcmpi(a{1}, {'on', 'off'})), d.Enable = lower(char(a{1})); elseif numel(a) == 2, set(d, a{:}); elseif isempty(a) && n == 0, if strcmp(d.Enable, 'on'), d.Enable = 'off'; else, d.Enable = 'on'; end, end
  if n > 0, varargout = {d}; end
end
classdef el_modeobject < handle
  properties, Enable = 'off'; Direction = 'in'; Motion = 'both'; ActionPreCallback = []; ActionPostCallback = []; ButtonDownFilter = []; end
  properties (SetAccess = private), FigureHandle = []; end
  methods
    function d = el_modeobject(f), d.FigureHandle = f; end
    function setAxesZoomMotion(d, ax, motion), el_check(el_istext(motion) && any(strcmpi(motion, {'horizontal', 'vertical', 'both'})), 'setAxesZoomMotion', 'the motion must be horizontal, vertical or both'); el_check(all(isgraphics(ax(:))), 'setAxesZoomMotion', 'axes are needed'); end
    function setAllowAxesRotate(d, ax, allow), el_check(isempty(ax) || all(isgraphics(ax(:))), 'setAllowAxesRotate', 'axes are needed'); el_check(isscalar(allow), 'setAllowAxesRotate', 'the last argument must be true or false'); end
    function set(d, varargin), el_check(mod(numel(varargin), 2) == 0, 'set', 'property names and values must come in pairs'); for k = 1:2:numel(varargin), d.(varargin{k}) = varargin{k+1}; end, end
    function v = get(d, name), v = d.(name); end
  end
end
% The state of data tips. Without a mouse nothing selects a point.
function varargout = datacursormode(varargin)
  a = varargin; f = []; if ~isempty(a) && isobject(a{1}), f = ancestor(a{1}, 'figure'); a(1) = []; end, if isempty(f), f = gcf; end, d = getappdata(f, 'el_datacursor'); if isempty(d), d = el_datacursor(f); setappdata(f, 'el_datacursor', d); end
  if ~isempty(a), el_check(isscalar(a) && el_istext(a{1}) && any(strcmpi(a{1}, {'on', 'off', 'toggle'})), 'datacursormode', 'the mode must be on, off or toggle'); if strcmpi(a{1}, 'toggle'), a{1} = 'on'; if strcmp(d.Enable, 'on'), a{1} = 'off'; end, end, d.Enable = lower(char(a{1})); elseif nargout == 0 && nargin == 0, d.Enable = 'on'; end, if nargout > 0, varargout = {d}; end
end
classdef el_datacursor < handle
  properties, Enable = 'off'; SnapToDataVertex = 'on'; DisplayStyle = 'datatip'; UpdateFcn = []; end
  properties (SetAccess = private), Figure = []; end
  methods
    function d = el_datacursor(f), d.Figure = f; end
    function s = getCursorInfo(d), s = struct('Target', {}, 'Position', {}); end
    function removeAllDataCursors(d), end
    function set(d, varargin), for k = 1:2:numel(varargin), d.(varargin{k}) = varargin{k+1}; end, end
    function v = get(d, name), v = d.(name); end
  end
end
% There is no editor for variables, so only the name is checked.
function openvar(name, varargin)
  narginchk(1, 1); el_check(el_istext(name), 'openvar', 'the name must be a text'); el_check(isvarname(char(name)) && evalin('caller', ['exist(''' char(name) ''', ''var'')']) == 1, 'openvar', 'there is no variable of this name');
end
% ---- two old names ----
function y = filter2(b, x, shape), narginchk(2, 3); if nargin < 3, shape = 'same'; end, el_check(ismatrix(b) && ismatrix(x), 'filter2', 'the filter and the data must be matrices'); y = conv2(double(x), rot90(double(b), 2), shape); end
% Linear interpolation of the columns of y at xi, NaN outside of x.
function yi = interp1q(x, y, xi), narginchk(3, 3); if isvector(y), y = y(:); end, xi = xi(:); yi = interp1(x(:), y, xi); if isscalar(xi), yi = reshape(yi, 1, []); end, end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryGraphicsTools_H
