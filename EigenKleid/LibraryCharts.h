// EigenKleid: script functions for charts that compute their shapes: sectors, arrows, triangles, tubes and rotations.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryCharts_H
#define EigenKleid_LibraryCharts_H

namespace EigenKleid {
namespace internal {

static constexpr const char scriptCharts[] = R"EL(
% Starts a chart: held is true when the axes keep their children.
function held = el_newchart(ax), held = ishold(ax); newplot(ax); end
function el_endchart(ax, held, space), if ~held && space, set(ax, 'View', [-37.5 30], 'XGrid', 'on', 'YGrid', 'on', 'ZGrid', 'on'); end, end
% ---- arrows ----
function varargout = compass(varargin), h = el_arrows('compass', varargin); if nargout > 0, varargout = {h}; end, end
function varargout = feather(varargin), h = el_arrows('feather', varargin); if nargout > 0, varargout = {h}; end, end
% A line for each arrow: tail, tip, one side of the head, tip, other side. The tails of feather are at 1, 2, ... on the axis.
function h = el_arrows(name, a)
  [ax, a] = el_axarg(a); [n, a] = el_leading(a); el_check(any(n == [1 2]) && numel(a) <= n + 1, name, 'the components and at most one line specification are needed'); if n == 1, z = double(a{1}(:)); u = real(z); v = imag(z); else, u = double(a{1}); v = double(a{2}); if isscalar(u), u = repmat(u, size(v)); elseif isscalar(v), v = repmat(v, size(u)); end, el_check(isequal(size(u), size(v)) || isvector(u) && isvector(v) && numel(u) == numel(v), name, 'the components must have the same size'); u = u(:); v = v(:); end
  s = {}; if numel(a) > n, [ok, s] = el_linespec(a{n+1}); el_check(ok, name, 'invalid line specification'); end, held = el_newchart(ax); x0 = zeros(size(u)); if name(1) == 'f', x0 = (1:numel(u))'; end, h = [];
  for k = 1:numel(u), x = [0 1 0.85 1 0.85]; y = [0 0 0.08 0 -0.08]; h = [h; el_gnew('line', ax, 'Color', el_nextcolor(ax), 'XData', x0(k) + x * u(k) - y * v(k), 'YData', x * v(k) + y * u(k), s{:})]; end
  if name(1) == 'c' && ~held, set(ax, 'DataAspectRatio', [1 1 1]); end
end
function varargout = polar(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(any(n == [1 2]) && numel(a) <= n + 1, 'polar', 'angles and radii are needed'); if n == 1, r = a{1}; if isreal(r), if isvector(r), r = r(:); end, t = repmat((1:size(r, 1))', 1, size(r, 2)); else, t = real(r); r = imag(r); end, else, t = a{1}; r = a{2}; if isvector(t) && isvector(r), t = t(:); r = r(:); end, end
  el_check(isreal(t) && isreal(r) && size(t, 1) == size(r, 1), 'polar', 'the angles and radii must be real and have the same size'); held = ishold(ax); h = plot(ax, r .* cos(t), r .* sin(t), a{n+1:end}); set(ax, 'DataAspectRatio', [1 1 1]); m = max([0; abs(double(r(isfinite(r))))]); p = getappdata(ax, 'el_polar'); if held && ~isempty(p), p.radius = max(p.radius, m); else, p = struct('radius', m, 'rticks', [], 'thetaticks', []); end, setappdata(ax, 'el_polar', p); if nargout > 0, varargout = {h}; end
end
function varargout = stem3(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n == 1 || n == 3, 'stem3', 'z, or x, y and z are needed'); q = a(1:n); a = a(n+1:end); el_check(all(cellfun(@isreal, q)), 'stem3', 'x, y and z must be real'); z = q{n};
  if n == 1, if isvector(z), x = 1:numel(z); y = ones(1, numel(z)); else, [x, y] = meshgrid(1:size(z, 2), 1:size(z, 1)); end, else, x = q{1}; y = q{2}; if isvector(x) && isvector(y) && ~isvector(z) && numel(x) == size(z, 2) && numel(y) == size(z, 1), [x, y] = meshgrid(x, y); end, end
  el_check(numel(x) == numel(z) && numel(y) == numel(z) && (isvector(z) || isequal(size(x), size(z)) && isequal(size(y), size(z))), 'stem3', 'the sizes of x, y and z do not agree'); p = {};
  while ~isempty(a) && (ischar(a{1}) || isstring(a{1})), if any(strcmpi(a{1}, {'filled', 'fill'})), p = [p {'MarkerFaceColor', 'auto'}]; a(1) = []; continue; end, [ok, s] = el_linespec(a{1}); if ~ok, break; end, p = [p s]; a(1) = []; end, el_check(mod(numel(a), 2) == 0, 'stem3', 'property names and values must come in pairs');
  held = el_newchart(ax); h = el_gnew('stem', ax, 'Color', el_nextcolor(ax), 'XData', double(x(:).'), 'YData', double(y(:).'), 'ZData', double(z(:).'), p{:}, a{:}); el_endchart(ax, held, true); if nargout > 0, varargout = {h}; end
end
% ---- sectors ----
function varargout = pie(varargin), h = el_pie('pie', varargin, 0); if nargout > 0, varargout = {h}; end, end
function varargout = pie3(varargin), h = el_pie('pie3', varargin, 0.35); if nargout > 0, varargout = {h}; end, end
% The sectors go around from the top, against the clock. Values with a sum below 1 are parts of the circle.
function h = el_pie(name, a, high)
  [ax, a] = el_axarg(a); el_check(any(numel(a) == 1:3) && (isnumeric(a{1}) || islogical(a{1})), name, 'values are needed'); x = double(a{1}(:)); el_check(isreal(x) && ~isempty(x) && all(isfinite(x)) && all(x >= 0) && any(x), name, 'the values must be finite, not negative, and not all zero'); out = zeros(size(x)); labels = {}; m = numel(x);
  for k = 2:numel(a), if iscell(a{k}) || isstring(a{k}) || ischar(a{k}), labels = cellstr(a{k}); el_check(numel(labels) == m, name, 'there must be a label for each value'); else, out = a{k}(:) ~= 0; el_check(numel(out) == m, name, 'there must be an offset for each value'); end, end
  if sum(x) > 1 + sqrt(eps), x = x / sum(x); end, if isempty(labels), labels = arrayfun(@(q) sprintf('%d%%', round(100 * q)), x, 'UniformOutput', false); small = x > 0 & x < 0.01; labels(small) = {'< 1%'}; end
  held = el_newchart(ax); t = pi / 2; h = [];
  for k = 1:m
    if x(k) == 0, continue; end, n = max(1, ceil(100 * x(k))); q = t + linspace(0, 2 * pi * x(k), n + 1); c = (q(1) + q(end)) / 2; dx = 0.1 * out(k) * cos(c); dy = 0.1 * out(k) * sin(c); px = dx + [0 cos(q) 0]; py = dy + [0 sin(q) 0]; t = q(end);
    if high == 0, h = [h, el_piepart(ax, px, py, [], k), el_gnew('text', ax, 'Position', [dx + 1.2 * cos(c), dy + 1.2 * sin(c), 0], 'String', labels{k}, 'HorizontalAlignment', 'center')];
    else, z = zeros(size(px)); h = [h, el_piepart(ax, px, py, z, k), el_gnew('surface', ax, 'XData', [px; px], 'YData', [py; py], 'ZData', [z; z + high], 'CData', k * ones(2, numel(px))), el_piepart(ax, px, py, z + high, k), el_gnew('text', ax, 'Position', [dx + 1.25 * cos(c), dy + 1.25 * sin(c), high], 'String', labels{k}, 'HorizontalAlignment', 'center')]; end
  end
  if ~held, set(ax, 'DataAspectRatio', [1 1 1], 'Visible', 'off'); if high > 0, set(ax, 'View', [-37.5 30]); end, end
end
function h = el_piepart(ax, x, y, z, k), v = [x(:) y(:) z(:)]; p = {'XData', x(:), 'YData', y(:)}; if ~isempty(z), p = [p {'ZData', z(:)}]; end, h = el_gnew('patch', ax, p{:}, 'Vertices', v, 'Faces', 1:numel(x), 'CData', k, 'FaceVertexCData', repmat(k, numel(x), 1), 'FaceColor', 'flat'); end
% ---- triangles ----
function varargout = trisurf(varargin), h = el_trichart('trisurf', varargin); if nargout > 0, varargout = {h}; end, end
function varargout = trimesh(varargin), h = el_trichart('trimesh', varargin); if nargout > 0, varargout = {h}; end, end
function h = el_trichart(name, a)
  [ax, a] = el_axarg(a); [n, a] = el_leading(a); el_check(n >= 3 + (name(4) == 's') && n <= 5, name, 'the triangles and their points are needed'); T = double(a{1}); x = double(a{2}(:)); y = double(a{3}(:)); m = numel(x); el_check(numel(y) == m, name, 'x and y must have the same number of elements'); el_check(isreal(T) && all(T(:) >= 1 & T(:) <= m & T(:) == fix(T(:))), name, 'the triangles refer to points that do not exist');
  if n == 3, el_check(name(4) == 'm', name, 'z is needed'); h = triplot(T, x, y, a{4:end}); return; end, z = double(a{4}(:)); el_check(numel(z) == m, name, 'z must have one element for each point'); c = z; k = size(T, 1);
  if n == 5, c = double(a{5}); if isvector(c) && ~(size(c, 2) == 3 && any(size(c, 1) == [m k])), c = c(:); end, el_check(any(size(c, 1) == [m k]), name, 'the numbers of colors and points or triangles do not agree'); el_check(any(size(c, 2) == [1 3]), name, 'the colors must have one or three columns'); end
  face = 'flat'; edge = [0 0 0]; if name(4) == 'm', face = 'none'; edge = 'flat'; end, a = a(n+1:end); el_check(mod(numel(a), 2) == 0, name, 'property names and values must come in pairs'); held = el_newchart(ax); h = patch(ax, 'Faces', T, 'Vertices', [x y z], 'FaceVertexCData', c, 'FaceColor', face, 'EdgeColor', edge, a{:}); el_endchart(ax, held, true);
end
function varargout = triplot(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n == 3, 'triplot', 'the triangles, x and y are needed'); T = double(a{1}); x = double(a{2}(:)); y = double(a{3}(:)); el_check(numel(x) == numel(y) && all(T(:) >= 1 & T(:) <= numel(x) & T(:) == fix(T(:))), 'triplot', 'the triangles refer to points that do not exist');
  E = unique(sort([T(:, [1 2]); T(:, [2 3]); T(:, [3 1])], 2), 'rows'); e = [E, E(:, 1)].'; X = x(e); Y = y(e); X = reshape(X, 3, []); Y = reshape(Y, 3, []); X(3, :) = NaN; Y(3, :) = NaN; h = plot(ax, X(:), Y(:), a{4:end}); if nargout > 0, varargout = {h}; end
end
% ---- streams ----
function varargout = streamline(varargin)
  [ax, a] = el_axarg(varargin); el_check(~isempty(a), 'streamline', 'a field and start points, or lines, are needed'); if iscell(a{1}), el_check(isscalar(a), 'streamline', 'too many arguments'); L = a{1}; else, L = el_streamlines('streamline', a); end
  held = el_newchart(ax); h = []; space = false; for k = 1:numel(L), q = L{k}; if isempty(q), continue; end, p = {'XData', q(:, 1).', 'YData', q(:, 2).'}; if size(q, 2) > 2, p = [p {'ZData', q(:, 3).'}]; space = true; end, h = [h; el_gnew('line', ax, 'Color', [0 0 1], p{:})]; end, if ~held && space, set(ax, 'View', [-37.5 30]); end, if nargout > 0, varargout = {h}; end
end
function L = el_streamlines(name, a)
  el_check(all(cellfun(@isnumeric, a)) && ndims(a{1}) <= 3, name, 'the field must be numeric, in two or three dimensions'); n = numel(a); space = any(n == [6 7]) && ndims(a{1}) == 3 || any(n == [9 10]); if space, L = stream3(a{:}); else, L = stream2(a{:}); end
end
% The lines of the arguments, and the arrays after them at the points of the lines. count is the number of those arrays.
function [L, W, rest] = el_streamfield(name, a, count)
  W = {}; if iscell(a{1}), L = a{1}; a(1) = []; el_check(all(cellfun(@(q) isnumeric(q) && ismatrix(q) && size(q, 2) == 3, L)), name, 'the lines must have three columns');
    if numel(a) >= count + 3 && ~iscell(a{1}), G = a(1:3); for j = 1:count, W{j} = el_alonglines(L, G, a{3+j}); end, a(1:count+3) = []; elseif numel(a) >= count && count > 0 && ~iscell(a{1}) && ndims(a{1}) == 3, for j = 1:count, W{j} = el_alonglines(L, {}, a{j}); end, a(1:count) = []; end, rest = a; return;
  end
  el_check(numel(a) >= 6 && all(cellfun(@isnumeric, a)), name, 'lines, or a field and start points, are needed'); rest = {}; if any(numel(a) == [7 10]), rest = a(end); a(end) = []; end, el_check(any(numel(a) == [6 9]), name, 'invalid number of arguments'); L = stream3(a{:}); G = {}; if numel(a) == 9, G = a(1:3); end, F = a(end-5:end-3);
  if count == 1, W = {el_alonglines(L, G, divergence(G{:}, F{:}))}; else, [~, ~, ~, w] = curl(G{:}, F{:}); W = {el_alonglines(L, G, w)}; end, W{end+1} = el_alonglines(L, G, sqrt(F{1}.^2 + F{2}.^2 + F{3}.^2));
end
function w = el_alonglines(L, G, V), w = cell(size(L)); for k = 1:numel(L), q = L{k}; if isempty(q), w{k} = zeros(0, 1); elseif isempty(G), w{k} = interp3(V, q(:, 1), q(:, 2), q(:, 3)); else, w{k} = interp3(G{:}, V, q(:, 1), q(:, 2), q(:, 3)); end, end, end
% Unit tangents T and unit normals N along a line. N turns as little as possible.
% Ref: Wang et al., ACM Trans. Graph. 27 (2008) 1.
% https://doi.org/10.1145/1330511.1330513
function [T, N] = el_lineframe(P)
  n = size(P, 1); d = diff(P, 1, 1); d = d ./ max(sqrt(sum(d.^2, 2)), realmin); T = [d; d(end, :)]; T(2:n-1, :) = d(1:n-2, :) + d(2:n-1, :); s = sqrt(sum(T.^2, 2)); T(s == 0, :) = 1; T = T ./ sqrt(sum(T.^2, 2)); [~, k] = min(abs(T(1, :))); e = zeros(1, 3); e(k) = 1; N = zeros(n, 3); r = e - (e * T(1, :)') * T(1, :); N(1, :) = r / norm(r);
  for k = 1:n-1
    v = P(k+1, :) - P(k, :); c = v * v'; if c == 0, N(k+1, :) = N(k, :); continue; end, r = N(k, :) - 2 / c * (v * N(k, :)') * v; t = T(k, :) - 2 / c * (v * T(k, :)') * v; v = T(k+1, :) - t; c = v * v'; if c > 0, r = r - 2 / c * (v * r') * v; end, r = r - (r * T(k+1, :)') * T(k+1, :); N(k+1, :) = r / norm(r);
  end
end
function w = el_streamwidth(L), P = cat(1, L{:}); w = 1; if ~isempty(P), w = max(max(P, [], 1) - min(P, [], 1)) / 40; if w == 0, w = 1; end, end, end
% Tubes of constant flow: for a field, the cross-section A changes along the line as A' = A * divergence / speed.
function varargout = streamtube(varargin)
  [ax, a] = el_axarg(varargin); el_check(~isempty(a), 'streamtube', 'lines, or a field and start points, are needed'); o = [1 20];
  if any(numel(a) == [3 6] & iscell(a{1})) || any(numel(a) == [7 10]) && ~iscell(a{1}) || ~iscell(a{1}) && numel(a) == 3, q = a{end}; el_check(isnumeric(q) && any(numel(q) == [1 2]), 'streamtube', 'the options must have one or two elements'); el_check(isreal(q(1)) && q(1) > 0, 'streamtube', 'the scale must be positive'); o(1) = q(1); if numel(q) > 1, el_check(isreal(q) && q(2) > 2 && q(2) == fix(q(2)), 'streamtube', 'a tube needs at least three points around it'); o(2) = q(2); end, a(end) = []; end
  [L, W, rest] = el_streamfield('streamtube', a, 1); el_check(numel(rest) < 2, 'streamtube', 'too many arguments'); w = el_streamwidth(L); held = el_newchart(ax); h = []; D = cell(size(L));
  for k = 1:numel(L)
    P = L{k}; m = size(P, 1); if m < 2, continue; end, f = w * ones(m, 1);
    if ~isempty(rest), f = rest{1}; if iscell(f), f = f{k}; end, if isscalar(f), f = f * ones(m, 1); end, f = double(f(:)); el_check(numel(f) == m, 'streamtube', 'there must be one width for each point of a line');
    elseif ~isempty(W), u = 1; if numel(W) > 1, u = max(W{2}{k}, realmin); end, g = W{1}{k} ./ u; g(~isfinite(g)) = 0; s = [0; cumsum(sqrt(sum(diff(P, 1, 1).^2, 2)))]; f = w * exp(cumtrapz(s, g) / 2); end
    [T, N] = el_lineframe(P); B = cross(T, N, 2); t = linspace(0, 2 * pi, o(2) + 1); c = cos(t); c(end) = 1; s = sin(t); s(end) = 0; r = o(1) * f / 2; h = [h; el_gnew('surface', ax, 'XData', P(:, 1) + r .* (N(:, 1) * c + B(:, 1) * s), 'YData', P(:, 2) + r .* (N(:, 2) * c + B(:, 2) * s), 'ZData', P(:, 3) + r .* (N(:, 3) * c + B(:, 3) * s), 'CData', repmat(f, 1, o(2) + 1))];
  end
  el_endchart(ax, held, true); if nargout > 0, varargout = {h}; end
end
% Ribbons that turn with the flow: the angle changes along the line by the angular velocity divided by the speed.
function varargout = streamribbon(varargin)
  [ax, a] = el_axarg(varargin); el_check(~isempty(a), 'streamribbon', 'lines, or a field and start points, are needed'); w = [];
  if iscell(a{1}) && any(numel(a) == [3 4 7]) && ~(numel(a) == 3 && ndims(a{3}) == 3) || ~iscell(a{1}) && any(numel(a) == [4 7 10]), w = a{end}; el_check(isnumeric(w) && isscalar(w) && isreal(w) && w > 0, 'streamribbon', 'the width must be a positive number'); a(end) = []; end
  [L, W, rest] = el_streamfield('streamribbon', a, 2); el_check(numel(rest) < 2, 'streamribbon', 'too many arguments'); if isempty(w), w = 2 * el_streamwidth(L); end, held = el_newchart(ax); h = [];
  for k = 1:numel(L)
    P = L{k}; m = size(P, 1); if m < 2, continue; end, t = zeros(m, 1); if ~isempty(rest), t = rest{1}; if iscell(t), t = t{k}; end, t = double(t(:)); el_check(numel(t) == m, 'streamribbon', 'there must be one angle for each point of a line'); elseif ~isempty(W), g = W{1}{k} ./ max(W{2}{k}, realmin); g(~isfinite(g)) = 0; t = cumtrapz([0; cumsum(sqrt(sum(diff(P, 1, 1).^2, 2)))], g); end
    [T, N] = el_lineframe(P); B = cross(T, N, 2); E = w / 2 * (cos(t) .* N + sin(t) .* B); h = [h; el_gnew('surface', ax, 'XData', [P(:, 1) - E(:, 1), P(:, 1) + E(:, 1)], 'YData', [P(:, 2) - E(:, 2), P(:, 2) + E(:, 2)], 'ZData', [P(:, 3) - E(:, 3), P(:, 3) + E(:, 3)], 'CData', [t t])];
  end
  el_endchart(ax, held, true); if nargout > 0, varargout = {h}; end
end
% ---- rotation and light ----
% The direction is a vector, or two angles in degrees: from the x axis, and up from the plane of x and y.
function rotate(h, direction, angle, origin)
  el_check(nargin > 2, 'rotate', 'objects, a direction and an angle are needed'); el_check(isobject(h) && ~isempty(h) && all(isgraphics(h(:))), 'rotate', 'the first argument must be graphics objects'); h = h(:); ax = ancestor(h(1), 'axes');
  for k = 1:numel(h), el_check(any(strcmp(get(h(k), 'Type'), {'image', 'line', 'patch', 'surface'})), 'rotate', 'only images, lines, patches and surfaces can be rotated'); el_check(isequal(ancestor(h(k), 'axes'), ax), 'rotate', 'the objects must be in the same axes'); end
  el_check(isnumeric(direction) && isreal(direction) && any(numel(direction) == [2 3]), 'rotate', 'the direction must have two or three numbers'); el_check(isnumeric(angle) && isreal(angle) && isscalar(angle), 'rotate', 'the angle must be a real number'); if nargin < 4, origin = [mean(xlim(ax)), mean(ylim(ax)), mean(zlim(ax))]; if isequal(get(ax, 'View'), [0 90]) && all(arrayfun(@(q) ~isprop(q, 'ZData') || isempty(get(q, 'ZData')), h)), origin(3) = 0; end, end, el_check(isnumeric(origin) && isreal(origin) && numel(origin) == 3, 'rotate', 'the origin must have three numbers');
  u = double(direction(:).'); if numel(u) == 2, u = [cosd(u(2)) * cosd(u(1)), cosd(u(2)) * sind(u(1)), sind(u(2))]; end, if ~any(u), return; end, u = u / norm(u); c = cosd(double(angle)); s = sind(double(angle)); R = c * eye(3) + s * [0 -u(3) u(2); u(3) 0 -u(1); -u(2) u(1) 0] + (1 - c) * (u' * u); o = double(origin(:).');
  for k = 1:numel(h)
    q = h(k); x = double(get(q, 'XData')); y = double(get(q, 'YData')); z = []; if isprop(q, 'ZData'), z = double(get(q, 'ZData')); end, if strcmp(get(q, 'Type'), 'surface') && isvector(x) && isvector(y) && ~isvector(z), [x, y] = meshgrid(x, y); end, flat = isempty(z); if flat, z = zeros(size(x)); end
    if strcmp(get(q, 'Type'), 'patch') && ~isempty(get(q, 'Vertices')), V = double(get(q, 'Vertices')); two = size(V, 2) == 2; if two, V(:, 3) = 0; end, V = (V - o) * R.' + o; if two && all(abs(V(:, 3)) <= 1e-12 * max(1, max(abs(V(:))))), V = V(:, 1:2); end, set(q, 'Vertices', V); end
    if ~isempty(x), v = ([x(:) y(:) z(:)] - o) * R.' + o; set(q, 'XData', reshape(v(:, 1), size(x)), 'YData', reshape(v(:, 2), size(x))); if ~flat || any(abs(v(:, 3)) > 1e-12 * max(1, max(abs(v(:))))), set(q, 'ZData', reshape(v(:, 3), size(x))); end, end
  end
end
% The angles are those of view: the light comes from the direction of a camera at this place.
function varargout = lightangle(varargin)
  a = varargin; el_check(any(nargin == 1:3), 'lightangle', 'invalid number of arguments');
  if nargin == 1, el_check(el_ish(a{1}, 'light'), 'lightangle', 'the argument must be a light'); el_check(nargout < 3, 'lightangle', 'too many outputs'); p = get(a{1}, 'Position'); az = atan2(p(1), -p(2)) * 180 / pi; el = atan2(p(3), hypot(p(1), p(2))) * 180 / pi; if nargout < 2, varargout = {[az el]}; else, varargout = {az, el}; end, return; end
  h = []; ax = []; if nargin == 3, if el_ish(a{1}, 'light'), h = a{1}; else, el_check(el_ish(a{1}, 'axes'), 'lightangle', 'the first argument must be axes or a light'); ax = a{1}; end, a(1) = []; end, el_check(nargout < 2, 'lightangle', 'too many outputs'); el_check(all(cellfun(@(q) isnumeric(q) && isscalar(q) && isreal(q), a)), 'lightangle', 'the angles must be real numbers');
  p = [cosd(a{2}) * sind(a{1}), -cosd(a{2}) * cosd(a{1}), sind(a{2})]; if isempty(h), if isempty(ax), ax = gca; end, h = el_gnew('light', ax, 'Style', 'infinite', 'Position', p); else, q = get(h, 'Position'); set(h, 'Position', max(norm(q), realmin) * p); end, if nargout > 0, varargout = {h}; end
end
function varargout = ztickangle(varargin), varargout = el_wrap('ZTickLabelRotation', varargin); end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryCharts_H
