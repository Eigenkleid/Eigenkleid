// Eigenkleid: plot functions written in the interpreted language; they make graphics objects and draw nothing.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryGraphicsScript_H
#define Eigenkleid_LibraryGraphicsScript_H

namespace Eigenkleid {
namespace internal {

static constexpr const char graphicsFunctions[] = R"EL(
% ---- arguments ----
function tf = el_ish(a, type), tf = isscalar(a) && isobject(a) && isgraphics(a) && (nargin < 2 || strcmp(get(a, 'Type'), type)); end
% The axes, group or transform that gets the new objects: the first argument, the property Parent, or the current axes.
function [ax, a] = el_axarg(a)
  ax = []; if ~isempty(a) && el_ish(a{1}) && any(strcmp(get(a{1}, 'Type'), {'axes', 'hggroup', 'hgtransform'})), ax = a{1}; a(1) = []; return; end
  for k = 1:numel(a) - 1, if (ischar(a{k}) || isstring(a{k})) && strcmpi(a{k}, 'Parent'), ax = a{k+1}; a(k:k+1) = []; return; end, end
  ax = gca;
end
function varargout = hggroup(varargin), [ax, a] = el_axarg(varargin); h = el_gnew('hggroup', ax, a{:}); if nargout > 0, varargout = {h}; end, end
function varargout = hgtransform(varargin), [ax, a] = el_axarg(varargin); h = el_gnew('hgtransform', ax, a{:}); if nargout > 0, varargout = {h}; end, end
function h = gobjects(varargin)
  n = varargin; if isscalar(n) && isscalar(n{1}), n = {n{1}, n{1}}; elseif isempty(n), n = {0, 0}; end
  n = num2cell(max(0, double([n{:}]))); h = repmat(el_gnew('placeholder', []), n{:});
end
function [n, a] = el_leading(a), n = 0; while n < numel(a) && (isnumeric(a{n+1}) || islogical(a{n+1})), n = n + 1; end, end
function [ok, p] = el_linespec(s)
  p = {}; ok = false; if ~(ischar(s) || isstring(s)), return; end, s = char(s); if isempty(s), ok = true; return; end
  line = ''; for t = {'--', '-.', '-', ':'}, k = strfind(s, t{1}); if ~isempty(k), line = t{1}; s(k(1):k(1)+numel(t{1})-1) = ''; break; end, end
  mark = ''; col = []; for t = {'diamond', 'square', 'pentagram', 'hexagram'}, s = strrep(s, t{1}, t{1}(1)); end
  for c = s
    if any(c == '+o*.xsd^v><ph|_') && isempty(mark), mark = c;
    elseif any(c == 'rgbcmykw') && isempty(col), t = [1 0 0; 0 1 0; 0 0 1; 0 1 1; 1 0 1; 1 1 0; 0 0 0; 1 1 1]; col = t('rgbcmykw' == c, :);
    else, p = {}; return; end
  end
  ok = true; if ~isempty(mark), p = {'Marker', mark}; if isempty(line), line = 'none'; end, end
  if ~isempty(line), p = [p {'LineStyle', line}]; end, if ~isempty(col), p = [p {'Color', col}]; end
end
% The groups of data with their line specifications, and the pairs after them; n is the number of coordinates.
function [g, p] = el_groups(a, n, name)
  g = {}; k = 1;
  while k <= numel(a) && (isnumeric(a{k}) || islogical(a{k}))
    d = {}; while k <= numel(a) && numel(d) < n && (isnumeric(a{k}) || islogical(a{k})), d{end+1} = double(full(a{k})); k = k + 1; end
    s = {}; if k <= numel(a), [ok, q] = el_linespec(a{k}); if ok, s = q; k = k + 1; end, end
    g(end+1, :) = {d, s};
  end
  for q = 1:size(g, 1), el_check(all(cellfun(@ismatrix, g{q, 1})), name, 'the data must be vectors or matrices'); end
  p = a(k:end); el_check(~isempty(g) || ~isempty(p), name, 'data is needed');
  if ~isempty(p) && ~isstruct(p{1}), el_check((ischar(p{1}) || isstring(p{1})) && mod(numel(p), 2) == 0, name, 'property names and values must come in pairs'); end
end
function c = el_nextcolor(ax), ax = ancestor(ax, 'axes'); o = get(ax, 'ColorOrder'); k = get(ax, 'ColorOrderIndex'); c = o(mod(k - 1, size(o, 1)) + 1, :); set(ax, 'ColorOrderIndex', k + 1); end
% Makes one object for each column of the data.
function h = el_curves(ax, type, d, s, p, name)
  if numel(d) == 1, y = d{1}; if isreal(y), if isvector(y), y = y(:); end, x = (1:size(y, 1))'; else, x = real(y); y = imag(y); end, else, x = d{1}; y = d{2}; end
  z = []; if numel(d) > 2, z = d{3}; end
  if isvector(x), x = x(:); end
  if isvector(y) && ~(size(x, 1) == size(y, 1) && size(x, 2) > 1), y = y(:); end
  if isvector(z), z = z(:); end
  if isscalar(x) && isvector(y), y = y(:).'; elseif isscalar(y) && isvector(x), x = x(:).'; end  % one point in each curve
  if size(x, 2) == 1 && size(y, 2) > 1 && size(y, 1) ~= numel(x), y = y.'; end
  el_check(size(x, 1) == size(y, 1) && (isempty(z) || size(z, 1) == size(x, 1)) || isempty(x) && isempty(y), name, 'the vectors must have the same length');
  n = max([size(x, 2) size(y, 2) size(z, 2)]); el_check(all(ismember([size(x, 2) size(y, 2) size(z, 2)], [0 1 n])), name, 'the matrices must have the same number of columns'); el_checkcount(n);
  h = [];
  for k = 1:n
    q = {'XData', real(x(:, min(k, end))).', 'YData', real(y(:, min(k, end))).'}; if ~isempty(z), q = [q {'ZData', real(z(:, min(k, end))).'}]; end
    h = [h; el_gnew(type, ax, 'Color', el_nextcolor(ax), q{:}, s{:}, p{:})];
  end
end
function varargout = el_chart(type, n, name, a, view3)
  [ax, a] = el_axarg(a); [g, p] = el_groups(a, n, name); held = ishold(ax); newplot(ax); h = [];
  if n == 3, for k = 1:size(g, 1), el_check(numel(g{k, 1}) == 3, name, 'x, y and z are needed'); end, end
  if isempty(g), h = el_gnew(type, ax, p{:}); end
  for k = 1:size(g, 1), h = [h; el_curves(ax, type, g{k, 1}, g{k, 2}, p, name)]; end
  if view3 && ~held, set(ax, 'View', [-37.5 30]); end
  if nargout > 0, varargout = {h}; else, varargout = {}; end
end
% ---- lines ----
function varargout = plot(varargin), [varargout{1:nargout}] = el_chart('line', 2, 'plot', varargin, false); end
function varargout = plot3(varargin), [varargout{1:nargout}] = el_chart('line', 3, 'plot3', varargin, true); end
function varargout = stairs(varargin), [varargout{1:nargout}] = el_chart('stair', 2, 'stairs', varargin, false); end
function varargout = stem(varargin), el_check(el_leading(varargin) < 3, 'stem', 'z is not possible in two dimensions'); [varargout{1:nargout}] = el_chart('stem', 2, 'stem', varargin, false); end
function varargout = area(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n >= 1 && n <= 3 && all(cellfun(@isreal, a(1:n))), 'area', 'real x and y are needed'); b = {};
  if n == 3 || n == 2 && isscalar(a{2}) && ~isscalar(a{1}), el_check(isscalar(a{n}), 'area', 'the base value must be a scalar'); b = {'BaseValue', a{n}}; a(n) = []; end
  h = el_chart('area', 2, 'area', [{ax} a b], false); if nargout > 0, varargout = {h}; end
end
% Ticks at the bars, when there are few and their places are whole numbers.
function el_barticks(h, held, d), if held || isempty(h), return; end, x = unique(get(h(1), 'XData')); if ~isempty(x) && numel(x) < 16 && all(x == fix(x)), set(ancestor(h(1), 'axes'), [d 'Tick'], reshape(double(x), 1, [])); end, end
function el_barx(a, name), [ax, a] = el_axarg(a); if el_leading(a) > 1 && ~isscalar(a{2}), el_check(numel(unique(a{1}(:))) == numel(a{1}), name, 'the values of x must be unique'); end, end
function varargout = bar(varargin), if nargout > 1, [varargout{1:2}] = el_bars('bar', varargin); return; end, el_barx(varargin, 'bar'); held = ishold(el_axarg(varargin)); h = el_chart('bar', 2, 'bar', el_bararg(varargin), false); el_barticks(h, held, 'X'); if nargout > 0, varargout = {h}; end, end
function varargout = barh(varargin), if nargout > 1, [y, x] = el_bars('barh', varargin); varargout = {x, y}; return; end, el_barx(varargin, 'barh'); held = ishold(el_axarg(varargin)); h = el_chart('bar', 2, 'barh', [el_bararg(varargin) {'Horizontal', 'on'}], false); el_barticks(h, held, 'Y'); if nargout > 0, varargout = {h}; end, end
% The width and the style, which can come before or after the color, become properties.
function a = el_bararg(a)
  [ax, a] = el_axarg(a); n = el_leading(a); d = a(1:n); r = a(n+1:end); p = {}; c = {};
  if n == 3 || n == 2 && isscalar(d{2}) && ~isscalar(d{1}), p = {'BarWidth', double(d{n})}; d(n) = []; end
  while ~isempty(r) && (ischar(r{1}) || isstring(r{1}))
    if any(strcmpi(r{1}, {'grouped', 'stacked'})), p = [p {'BarLayout', lower(char(r{1}))}]; elseif any(strcmpi(r{1}, {'hist', 'histc'})), p = [p {'BarWidth', 1}];
    elseif isempty(c) && el_linespec(r{1}), c = r(1); else, break; end, r(1) = [];
  end
  a = [{ax} d c p r];
end
function varargout = semilogx(varargin), [varargout{1:nargout}] = el_logchart({'XScale'}, 'semilogx', varargin); end
function varargout = semilogy(varargin), [varargout{1:nargout}] = el_logchart({'YScale'}, 'semilogy', varargin); end
function varargout = loglog(varargin), [varargout{1:nargout}] = el_logchart({'XScale', 'YScale'}, 'loglog', varargin); end
function varargout = el_logchart(s, name, a)
  [ax, a] = el_axarg(a); held = ishold(ax); h = el_chart('line', 2, name, [{ax} a], false);
  if ~held, for k = 1:numel(s), set(ax, s{k}, 'log'); end, end, if nargout > 0, varargout = {h}; end
end
function varargout = line(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); h = [];
  if n > 0, el_check(n == 2 || n == 3, 'line', 'x and y, or x, y and z, are needed'); h = el_curves(ax, 'line', a(1:n), {}, a(n+1:end), 'line'); else, h = el_gnew('line', ax, a{:}); end
  if nargout > 0, varargout = {h}; end
end
function varargout = scatter(varargin), [varargout{1:nargout}] = el_scatter(2, varargin); end
function varargout = scatter3(varargin), [varargout{1:nargout}] = el_scatter(3, varargin); end
function varargout = el_scatter(n, a)
  [ax, a] = el_axarg(a); [m, a] = el_leading(a); el_check(m >= n && m <= n + 2, 'scatter', 'the coordinates are needed'); held = ishold(ax); newplot(ax);
  p = {'XData', a{1}(:)', 'YData', a{2}(:)', 'SizeData', 36, 'CData', el_nextcolor(ax), 'Marker', 'o'}; if n == 3, p = [p {'ZData', a{3}(:)'}]; if ~held, set(ax, 'View', [-37.5 30]); end, end
  if m > n && ~isempty(a{n+1}), p = [p {'SizeData', a{n+1}}]; end, if m > n + 1, p = [p {'CData', a{n+2}}]; end, a = a(m+1:end);
  while mod(numel(a), 2), if strcmp(a{1}, 'filled'), p = [p {'MarkerFaceColor', 'flat'}]; else, [ok, q] = el_linespec(a{1}); el_check(ok, 'scatter', 'invalid argument'); q(strcmp(q, 'Color')) = {'CData'}; p = [p q]; end, a(1) = []; end
  h = el_gnew('scatter', ax, p{:}, a{:}); if nargout > 0, varargout = {h}; end
end
function varargout = errorbar(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(any(n == [2 3 4 6]), 'errorbar', 'data and errors are needed'); el_check(all(cellfun(@(q) numel(q) == numel(a{1}), a(1:n))), 'errorbar', 'the arguments must have the same size');
  if n == 2, x = 1:numel(a{1}); y = a{1}; lo = a{2}; hi = lo; else, x = a{1}; y = a{2}; lo = a{3}; hi = a{min(n, 4)}; end, left = []; right = []; if n == 6, left = a{5}; right = a{6}; end
  a = a(n+1:end); s = {}; way = '';
  for k = 1:2  % the direction and the line specification, in any order
    if isempty(a) || ~el_istext(a{1}), break; end
    if isempty(way) && any(strcmpi(a{1}, {'vertical', 'horizontal', 'both'})), way = lower(char(a{1})); a(1) = []; elseif isempty(s), [ok, q] = el_linespec(a{1}); if ~ok, break; end, s = q; a(1) = []; end
  end
  el_check(isempty(way) || n < 6, 'errorbar', 'a direction is not possible with six arrays'); if any(strcmp(way, {'horizontal', 'both'})), left = lo; right = hi; end, if strcmp(way, 'horizontal'), lo = []; hi = []; end, newplot(ax);
  h = el_gnew('errorbar', ax, 'Color', el_nextcolor(ax), 'XData', x(:)', 'YData', y(:)', 'YNegativeDelta', lo(:)', 'YPositiveDelta', hi(:)', 'XNegativeDelta', left(:)', 'XPositiveDelta', right(:)', s{:}, a{:}); if nargout > 0, varargout = {h}; end
end
function varargout = quiver(varargin), [varargout{1:nargout}] = el_quiver(2, varargin); end
function varargout = quiver3(varargin), [varargout{1:nargout}] = el_quiver(3, varargin); end
function varargout = el_quiver(n, a)
  [ax, a] = el_axarg(a); [m, a] = el_leading(a); el_check(any(m == [n + (n == 3), n + 1, 2 * n, 2 * n + 1]), 'quiver', 'the positions and the vectors are needed');
  if n == 3 && m < 2 * n, [x, y] = meshgrid(1:size(a{1}, 2), 1:size(a{1}, 1)); a = [{x, y} a]; m = m + 2; end
  c = (m >= 2 * n) * n; if mod(m, 2), s = a{m}; el_check(isscalar(s) && isreal(s) && s >= 0, 'quiver', 'the scale must be a nonnegative scalar'); end
  u = size(a{c + 1}); el_check(all(cellfun(@(q) isequal(size(q), u), a(c+1:c+n))), 'quiver', 'the components must have the same size');
  if c, w = [u(2) u(1) prod(u)]; full = isequal(size(a{1}), size(a{2})) && isequal(size(a{1}), u); el_check(full || isvector(a{1}) && isvector(a{2}) && numel(a{1}) == w(1) && numel(a{2}) == w(2), 'quiver', 'the sizes of the positions and the components do not agree'); if n == 3, el_check(isequal(size(a{3}), u), 'quiver', 'the sizes of the positions and the components do not agree'); end, end
  newplot(ax); d = {'XData', 'YData', 'ZData', 'UData', 'VData', 'WData'}; p = {};
  if m >= 2 * n, for k = 1:n, p = [p {d{k}, a{k}, d{k+3}, a{n+k}}]; end, else, [x, y] = meshgrid(1:size(a{1}, 2), 1:size(a{1}, 1)); p = {'XData', x, 'YData', y}; for k = 1:n, p = [p {d{k+3}, a{k}}]; end, end
  a = a(m+1:end); if ~isempty(a), [ok, q] = el_linespec(a{1}); if ok, p = [p q]; a(1) = []; end, end
  h = el_gnew('quiver', ax, 'Color', el_nextcolor(ax), p{:}, a{:}); if nargout > 0, varargout = {h}; end
end
function varargout = xline(varargin), [varargout{1:nargout}] = el_constant('x', varargin); end
function varargout = yline(varargin), [varargout{1:nargout}] = el_constant('y', varargin); end
function varargout = el_constant(d, a)
  [ax, a] = el_axarg(a); el_check(~isempty(a) && isnumeric(a{1}), [d 'line'], 'a value is needed'); el_check(isreal(a{1}) && isvector(a{1}), [d 'line'], 'the value must be a real scalar or vector'); v = a{1}; a(1) = []; s = {}; if ~isempty(a), [ok, q] = el_linespec(a{1}); if ok, s = q; a(1) = []; end, end
  if mod(numel(a), 2), s = [s {'Label', a{1}}]; a(1) = []; end, h = []; for t = v(:)', h = [h; el_gnew('constantline', ax, 'InterceptAxis', d, 'Value', t, s{:}, a{:})]; end, if nargout > 0, varargout = {h}; end
end
function varargout = refline(varargin)
  [ax, a] = el_axarg(varargin); el_check(any(numel(a) == [1 2]) && numel([a{:}]) == 2, 'refline', 'the slope and the intercept are needed'); c = [a{:}]; x = get(ax, 'XLim');
  h = el_gnew('line', ax, 'XData', x, 'YData', c(1) * x + c(2), 'Color', el_nextcolor(ax)); if nargout > 0, varargout = {h}; end
end
% ---- histograms ----
function varargout = histogram(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n == 1 || n == 2, 'histogram', 'data is needed'); newplot(ax); x = a{1}; e = []; b = max(1, ceil(sqrt(numel(x)))); if n == 2, if isscalar(a{2}), b = a{2}; else, e = a{2}; end, end
  a = a(n+1:end); for k = 1:2:numel(a) - 1, if strcmpi(a{k}, 'NumBins'), b = a{k+1}; elseif strcmpi(a{k}, 'BinEdges'), e = a{k+1}; end, end
  v = double(x(isfinite(x))); v = v(:); if isempty(e), lo = min(v); hi = max(v); if isempty(v), lo = 0; hi = 1; elseif lo == hi, lo = lo - 0.5; hi = hi + 0.5; end, e = linspace(lo, hi, b + 1); end
  c = zeros(1, numel(e) - 1); for k = 1:numel(c), c(k) = sum(v >= e(k) & (v < e(k+1) | k == numel(c) & v == e(k+1))); end
  h = el_gnew('histogram', ax, 'Data', x, 'NumBins', numel(c), 'BinEdges', e, 'Values', c, 'BinCounts', c, 'BinWidth', e(2) - e(1), 'Normalization', 'count', 'FaceColor', 'auto', 'EdgeColor', [0 0 0], 'FaceAlpha', 0.6, a{:});
  if nargout > 0, varargout = {h}; end
end
% ---- faces ----
function varargout = patch(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); p = {};
  if n == 0 && ~isempty(a) && isstruct(a{1}), s = a{1}; a(1) = []; for f = fieldnames(s)', if any(strcmpi(f{1}, {'faces', 'vertices', 'facevertexcdata'})), p = [p {f{1}, s.(f{1})}]; end, end, end
  if n > 0
    c = {}; if n < numel(a) && mod(numel(a) - n, 2) == 1, c = a(n+1); a(n+1) = []; elseif n > 2, c = a(n); n = n - 1; a(n+1) = []; end
    el_check(n == 2 || n == 3, 'patch', 'x, y and a color, or x, y, z and a color, are needed');
    for k = 1:n, if isvector(a{k}), a{k} = a{k}(:); end, el_check(isequal(size(a{k}), size(a{1})), 'patch', 'the coordinates must have the same size'); end
    x = a{1}; v = [x(:) a{2}(:)]; p = {'XData', x, 'YData', a{2}}; if n == 3, v = [v a{3}(:)]; p = [p {'ZData', a{3}}]; end
    p = [p {'Vertices', v, 'Faces', reshape(1:numel(x), size(x))'}];
    if ~isempty(c), c = c{1}; if ischar(c) || isstring(c), el_check(isscalar(char(c)) && any(char(c) == 'rgbcmykw') || any(strcmp(c, {'none', 'flat', 'interp', 'red', 'green', 'blue', 'cyan', 'magenta', 'yellow', 'black', 'white'})) || strncmp(c, '#', 1), 'patch', 'invalid color'); else, w = [size(x, 2) numel(x) 1]; el_check(isnumeric(c) && (ndims(c) == 3 && size(c, 3) == 3 && any(size(c, 1) * size(c, 2) == w) || ismatrix(c) && (any(numel(c) == w) || isequal(size(c), [1 3]))), 'patch', 'the color does not agree with the coordinates'); end, if ischar(c) || isstring(c) || isequal(size(c), [1 3]) && size(x, 2) ~= 3, if ~isnumeric(c), [ok, q] = el_linespec(c); if ok && numel(q) == 2, c = q{2}; end, end, p = [p {'FaceColor', c}]; else, p = [p {'CData', c, 'FaceVertexCData', c(:)}]; end, end
    a = a(n+1:end);
  end
  h = el_gnew('patch', ax, p{:}, a{:}); f = get(h, 'Faces'); v = get(h, 'Vertices');
  if isempty(f) && ~isempty(get(h, 'XData')), x = get(h, 'XData'); y = get(h, 'YData'); z = get(h, 'ZData'); if isvector(x), x = x(:); end, f = reshape(1:numel(x), size(x))'; v = [x(:) y(:) z(:)]; set(h, 'Faces', f, 'Vertices', v);
  elseif ~isempty(f) && isempty(get(h, 'XData')) && ~isempty(v), k = f'; ok = isfinite(k); d = {'XData', 'YData', 'ZData'}; for j = 1:size(v, 2), q = nan(size(k)); q(ok) = v(k(ok), j); set(h, d{j}, q); end, end
  if nargout > 0, varargout = {h}; end
end
function varargout = fill(varargin), [varargout{1:nargout}] = el_fill(2, varargin); end
function varargout = fill3(varargin), [varargout{1:nargout}] = el_fill(3, varargin); end
function varargout = el_fill(n, a)
  [ax, a] = el_axarg(a); newplot(ax); h = []; q = {}; k = 1; g = {};
  while k + n <= numel(a) && isnumeric(a{k}), g{end+1} = a(k:k+n); k = k + n + 1; end, q = a(k:end); el_check(~isempty(g), 'fill', 'the coordinates and a color are needed');
  for j = 1:numel(g), h = [h; patch(ax, g{j}{:}, q{:})]; end, if nargout > 0, varargout = {h}; end
end
function varargout = rectangle(varargin), [ax, a] = el_axarg(varargin); h = el_gnew('rectangle', ax, 'Position', [0 0 1 1], 'Curvature', [0 0], 'FaceColor', 'none', 'EdgeColor', [0 0 0], a{:}); if nargout > 0, varargout = {h}; end, end
function varargout = surface(varargin), [ax, a] = el_axarg(varargin); h = el_surface(ax, a, 'surface'); if nargout > 0, varargout = {h}; end, end
function h = el_surface(ax, a, name)
  [n, a] = el_leading(a); p = {}; el_check(n <= 4, name, 'too many arrays');
  if n > 0
    if n < 3, z = a{1}; [x, y] = deal(1:size(z, 2), (1:size(z, 1))'); c = a{n}; else, [x, y, z] = deal(a{1:3}); c = a{n}; end
    el_check(ismatrix(z) && ~isvector(z), name, 'z must be a matrix'); el_check(any(numel(x) == [size(z, 2) numel(z)]) && any(numel(y) == [size(z, 1) numel(z)]), name, 'the sizes of x, y and z do not agree');
    p = {'XData', x, 'YData', y, 'ZData', z, 'CData', c};
  end
  h = el_gnew('surface', ax, p{:}, a{n+1:end});
end
function varargout = el_surf(name, a, extra)
  [ax, a] = el_axarg(a); [n, a] = el_leading(a); el_check(n > 0, name, 'data is needed'); held = ishold(ax); newplot(ax); h = el_surface(ax, [a(1:n) extra a(n+1:end)], name);
  if ~held, set(ax, 'View', [-37.5 30], 'XGrid', 'on', 'YGrid', 'on', 'ZGrid', 'on'); end, if nargout > 0, varargout = {h}; end
end
function varargout = surf(varargin), [varargout{1:nargout}] = el_surf('surf', varargin, {}); end
% The surface or mesh with its contours, which have no height of their own here.
function varargout = surfc(varargin), h = el_surfcontour(@surf, varargin); if nargout > 0, varargout = {h}; end, end
function varargout = meshc(varargin), h = el_surfcontour(@mesh, varargin); if nargout > 0, varargout = {h}; end, end
function h = el_surfcontour(f, a)
  h = f(a{:}); ax = ancestor(h, 'axes'); x = get(h, 'XData'); y = get(h, 'YData'); z = get(h, 'ZData'); held = ishold(ax); hold(ax, 'on'); [~, c] = contour(ax, x, y, z); if ~held, hold(ax, 'off'); end, h = [h; c];
end
% The path of a comet as it stands at the end; there is no animation.
function comet(varargin), [ax, a] = el_axarg(varargin); if isscalar(a), a = {1:numel(a{1}), a{1}}; end, plot(ax, a{1:2}); end
function comet3(varargin), [ax, a] = el_axarg(varargin); if isscalar(a), a = {1:numel(a{1}), 1:numel(a{1}), a{1}}; end, plot3(ax, a{1:3}); end
function varargout = mesh(varargin), [varargout{1:nargout}] = el_surf('mesh', varargin, {'FaceColor', [1 1 1], 'EdgeColor', 'flat'}); end
% A mesh with lines along the rows only, whose two ends go down to the least value in one more column on each side.
function varargout = waterfall(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n > 0 && n <= 4, 'waterfall', 'one to four arrays are needed'); if n < 3, z = a{1}; [x, y] = deal(1:size(z, 2), (1:size(z, 1))'); else, [x, y, z] = deal(a{1:3}); end, c = a{n};
  el_check(ismatrix(z) && ~isvector(z) && ~isempty(z), 'waterfall', 'z must be a matrix'); el_check(any(numel(x) == [size(z, 2) numel(z)]) && any(numel(y) == [size(z, 1) numel(z)]) && isequal(size(c), size(z)), 'waterfall', 'the sizes of x, y, z and the colors do not agree');
  e = @(m) m(:, [1 1:end end]); if isvector(x), x = x(:).'; end, if ~isvector(y), y = e(y); end, low = repmat(min(z(:)), size(z, 1), 1);
  [varargout{1:nargout}] = el_surf('waterfall', [{ax, e(x), y, [low z low], e(c)} a(n+1:end)], {'FaceColor', [1 1 1], 'EdgeColor', 'flat', 'MeshStyle', 'row'});
end
function varargout = pcolor(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); el_check(n == 1 || n == 3, 'pcolor', 'data is needed'); held = ishold(ax); newplot(ax); c = a{n}; if n == 1, x = 1:size(c, 2); y = (1:size(c, 1))'; else, x = a{1}; y = a{2}; end
  h = el_surface(ax, [{x, y, zeros(size(c)), c} a(n+1:end)], 'pcolor'); if ~held, set(ax, 'XLimitMethod', 'tight', 'YLimitMethod', 'tight'); end, if nargout > 0, varargout = {h}; end
end
function varargout = image(varargin), [varargout{1:nargout}] = el_image(varargin, {}); end
function varargout = imagesc(varargin), [varargout{1:nargout}] = el_image(varargin, {'CDataMapping', 'scaled'}); end
function varargout = el_image(a, p)
  [ax, a] = el_axarg(a); [n, a] = el_leading(a);
  if n == 0, h = el_gnew('image', ax, p{:}, a{:}); if nargout > 0, varargout = {h}; end, return; end
  el_check(n <= 4 && isreal(a{n - (n == 2 || n == 4)}), 'image', 'real data is needed'); held = ishold(ax); newplot(ax); if n < 3, c = a{1}; x = [1 size(c, 2)]; y = [1 size(c, 1)]; else, [x, y, c] = deal(a{1:3}); end
  h = el_gnew('image', ax, 'XData', double(x(:)'), 'YData', double(y(:)'), 'CData', c, p{:}, a{n+1:end}); if n == 2 || n == 4, set(ax, 'CLim', a{n}); end
  if ~held, set(ax, 'YDir', 'reverse', 'Layer', 'top', 'Box', 'on', 'XLimitMethod', 'tight', 'YLimitMethod', 'tight'); end, if nargout > 0, varargout = {h}; end
end
function varargout = contour(varargin), h = el_contour(varargin, 'off', false); varargout = el_contourout(h, nargout); end
function varargout = contourf(varargin), h = el_contour(varargin, 'on', false); varargout = el_contourout(h, nargout); end
function varargout = contour3(varargin), h = el_contour(varargin, 'off', true); varargout = el_contourout(h, nargout); end
function c = el_contourout(h, n), c = {}; if n > 0, v = get(h, 'LevelList'); if isscalar(v), v = [v v]; end, c = {contourc(get(h, 'XData'), get(h, 'YData'), get(h, 'ZData'), v), h}; end, end
function h = el_contour(a, filled, view3)
  [ax, a] = el_axarg(a); [n, a] = el_leading(a); el_check(n >= 1 && n <= 4, 'contour', 'data is needed'); held = ishold(ax); newplot(ax);
  if n < 3, z = a{1}; x = 1:size(z, 2); y = 1:size(z, 1); else, [x, y, z] = deal(a{1:3}); end, el_check(ismatrix(z) && ~isvector(z), 'contour', 'z must be a matrix');
  el_check(any(numel(x) == [size(z, 2) numel(z)]) && any(numel(y) == [size(z, 1) numel(z)]), 'contour', 'the sizes of x, y and z do not agree');
  v = 8; if n == 2 || n == 4, v = a{n}; end, m = {'LevelListMode', 'manual'}; if isscalar(v), t = linspace(min(z(:)), max(z(:)), v + 2); v = t(2:end-1); m = {'LevelListMode', 'auto'}; end
  a = a(n+1:end); s = {}; if ~isempty(a), [ok, q] = el_linespec(a{1}); if ok, s = q; a(1) = []; end, end
  h = el_gnew('contour', ax, 'XData', x, 'YData', y, 'ZData', z, 'LevelList', reshape(unique(v), 1, []), m{:}, 'Fill', filled, 'EdgeColor', 'flat', 'ShowText', 'off', s{:}, a{:});
  if view3 && ~held, set(ax, 'View', [-37.5 30]); end, if ~held, set(ax, 'Box', 'on', 'Layer', 'top', 'XLimitMethod', 'tight', 'YLimitMethod', 'tight'); end
end
function varargout = spy(varargin)
  el_check(nargin > 0 && nargin < 5 && el_leading(varargin) < 3, 'spy', 'a matrix is needed'); [ax, a] = el_axarg(varargin); S = a{1}; s = {'Marker', '.', 'LineStyle', 'none', 'Color', el_nextcolor(ax)}; for k = 2:numel(a), if isnumeric(a{k}), s = [s {'MarkerSize', a{k}}]; else, [ok, q] = el_linespec(a{k}); el_check(ok, 'spy', 'invalid argument'); s = [s q]; end, end
  newplot(ax); [i, j] = find(S); el_gnew('line', ax, 'XData', j(:)', 'YData', i(:)', s{:}); set(ax, 'XLim', [0 size(S, 2) + 1], 'YLim', [0 size(S, 1) + 1], 'YDir', 'reverse', 'PlotBoxAspectRatio', [size(S, 2) + 1, size(S, 1) + 1, 1]); xlabel(ax, ['nz = ' int2str(nnz(S))]);
end
function varargout = isosurface(varargin)
  [X, Y, Z, V, r, t] = el_volume('isosurface', varargin); for k = 1:numel(t), el_check(any(strcmpi(t{k}, {'noshare', 'n', 'verbose', 'v'})), 'isosurface', 'unknown option'); end, el_check(numel(r) < 3, 'isosurface', 'too many arguments');
  iso = el_volumelevel(r, V); K = []; for k = 1:numel(r), if ndims(r{k}) == 3, K = double(r{k}); el_check(isequal(size(K), size(V)), 'isosurface', 'the colors must have the size of the volume'); end, end, el_check(nargout < 3 || ~isempty(K), 'isosurface', 'the third output needs an array of colors'); [m, n, p] = size(V);
  own = any(strcmpi(t, 'noshare') | strcmpi(t, 'n')); [F, i1, i2] = el_marchingcubes(double(V), iso, ~own); u = double(V(i1)); u = u(:); w = double(V(i2)); w = w(:); u = (iso - u) ./ (w - u); W = [X(i1(:)) Y(i1(:)) Z(i1(:))]; W = reshape(W, [], 3); W = W + u .* (reshape([X(i2(:)) Y(i2(:)) Z(i2(:))], [], 3) - W);
  c = []; if ~isempty(K), c = reshape(K(i1), [], 1); c = c + u .* (reshape(K(i2), [], 1) - c); end
  if nargout == 3, varargout = {F, W, c}; elseif nargout == 2, varargout = {F, W}; elseif nargout == 1, q = struct('vertices', W, 'faces', F); if ~isempty(K), q.facevertexcdata = c; end, varargout = {q}; else, patch('Faces', F, 'Vertices', W); end
end
% Planes through a volume, or one surface through it, as surfaces with the values as colors. The handles are in the order
% of the planes for x, y and z.
function varargout = slice(varargin)
  [ax, a] = el_axarg(varargin); method = 'linear'; if ~isempty(a) && (ischar(a{end}) || isstring(a{end})), method = lower(char(a{end})); a(end) = []; end, el_check(any(strcmp(method, {'linear', 'cubic', 'nearest'})), 'slice', 'unknown method');
  el_check(any(numel(a) == [4 7]), 'slice', 'a volume and the places of the slices for x, y and z are needed'); s = cellfun(@double, a(end-2:end), 'UniformOutput', false); [X, Y, Z, V] = el_volume('slice', a(1:end-3)); g = {X(1, :, 1), Y(:, 1, 1).', reshape(Z(1, 1, :), 1, [])}; p = {};
  if all(cellfun(@(q) ismatrix(q) && min(size(q)) > 1, s)), el_check(isequal(size(s{1}), size(s{2}), size(s{3})), 'slice', 'the parts of the surface must have the same size'); p = {s};
  else
    el_check(all(cellfun(@(q) isempty(q) || isvector(q), s)), 'slice', 'the places of the slices must be vectors');
    for v = reshape(s{1}, 1, []), [y, z] = ndgrid(g{2}, g{3}); p{end+1} = {repmat(v, size(y)), y, z}; end
    for v = reshape(s{2}, 1, []), [x, z] = ndgrid(g{1}, g{3}); p{end+1} = {x, repmat(v, size(x)), z}; end
    for v = reshape(s{3}, 1, []), [x, y] = meshgrid(g{1}, g{2}); p{end+1} = {x, y, repmat(v, size(x))}; end
  end
  held = ishold(ax); newplot(ax); h = []; for k = 1:numel(p), q = p{k}; h = [h, el_gnew('surface', ax, 'XData', q{1}, 'YData', q{2}, 'ZData', q{3}, 'CData', interp3(g{:}, V, q{:}, method))]; end
  if ~held, set(ax, 'View', [-37.5 30], 'XGrid', 'on', 'YGrid', 'on', 'ZGrid', 'on'); end, if nargout > 0, varargout = {h}; end
end
% ---- text ----
function varargout = text(varargin)
  [ax, a] = el_axarg(varargin); [n, a] = el_leading(a); if n == 0, h = el_gnew('text', ax, a{:}); if nargout > 0, varargout = {h}; end, return; end
  el_check(any(n == [2 3]) && numel(a) > n, 'text', 'the position and the text are needed'); q = [a{1}(:) a{2}(:)]; if n == 3, q = [q a{3}(:)]; else, q(:, 3) = 0; end, s = a{n+1}; a = a(n+2:end); h = []; if size(q, 1) > 1, m = size(s, 1); if iscell(s) || isstring(s), m = numel(s); end, el_check(m == 1 || m == size(q, 1), 'text', 'the numbers of positions and texts do not agree'); end
  for k = 1:size(q, 1), t = s; if size(q, 1) > 1, if iscell(s), t = s{min(k, end)}; elseif isstring(s), t = s(min(k, end)); elseif size(s, 1) == size(q, 1), t = s(k, :); end, end, h = [h; el_gnew('text', ax, 'Position', q(k, :), 'String', t, a{:})]; end
  if nargout > 0, varargout = {h}; end
end
function varargout = el_label(prop, a)
  [ax, a] = el_axarg(a); el_check(~isempty(a), lower(prop), 'the text is needed'); h = get(ax, prop); s = a{1}; if isnumeric(s), s = num2str(s); end, a(1) = []; if mod(numel(a), 2), a(1) = []; end, set(h, 'String', s, a{:}); if nargout > 0, varargout = {h}; end
end
function varargout = title(varargin), [varargout{1:nargout}] = el_label('Title', varargin); end
function varargout = xlabel(varargin), [varargout{1:nargout}] = el_label('XLabel', varargin); end
function varargout = ylabel(varargin), [varargout{1:nargout}] = el_label('YLabel', varargin); end
function varargout = zlabel(varargin), [varargout{1:nargout}] = el_label('ZLabel', varargin); end
function varargout = sgtitle(varargin)
  a = varargin; f = []; if ~isempty(a) && el_ish(a{1}), f = a{1}; a(1) = []; end, el_check(~isempty(a), 'sgtitle', 'the text is needed'); if isempty(f), f = gcf; end, delete(findall(f, 'Type', 'subplottext')); h = el_gnew('subplottext', f, 'String', a{1}, 'FontSize', 13, 'Interpreter', 'tex', a{2:end}); if nargout > 0, varargout = {h}; end
end
function varargout = legend(varargin)
  a = varargin; ax = []; if ~isempty(a) && el_ish(a{1}, 'axes'), ax = a{1}; a(1) = []; end, if isempty(ax), ax = gca; end, f = ancestor(ax, 'figure'); old = findall(f, 'Type', 'legend'); for k = numel(old):-1:1, if ~isequal(get(old(k), 'Axes'), ax), old(k) = []; end, end
  if isscalar(a) && ischar(a{1}) && any(strcmpi(a{1}, {'off', 'hide', 'show', 'toggle', 'boxon', 'boxoff'}))
    if strcmpi(a{1}, 'off'), delete(old); set(ax, 'Legend', []); return; elseif ~strcmpi(a{1}, 'show'), v = {'off', 'on'}; if ~isempty(old), if strncmpi(a{1}, 'box', 3), set(old, 'Box', lower(a{1}(4:end))); else, set(old, 'Visible', 'off'); end, end, return; end, a = {};
  end
  h = []; if ~isempty(a) && isobject(a{1}) && all(isgraphics(a{1}(:))), h = a{1}(:); a(1) = []; end
  names = {'location', 'orientation', 'interpreter', 'fontsize', 'fontname', 'fontweight', 'box', 'position', 'units', 'textcolor', 'color', 'edgecolor', 'linewidth', 'numcolumns', 'iconcolumnwidth', 'autoupdate', 'string', 'visible', 'tag', 'title', 'direction', 'backgroundalpha'};
  k = 1; s = {}; while k <= numel(a) && ~((ischar(a{k}) || isstring(a{k}) && isscalar(a{k})) && any(strcmpi(a{k}, names)) && mod(numel(a) - k, 2) == 1), t = a{k}; if iscell(t) || isstring(t), s = [s reshape(cellstr(t), 1, [])]; else, el_check(ischar(t), 'legend', 'the labels must be text'); s = [s reshape(cellstr(t), 1, [])]; end, k = k + 1; end, p = a(k:end);
  if isempty(h), h = findobj(get(ax, 'Children'), 'flat', '-property', 'DisplayName'); h = h(end:-1:1); end
  if isempty(s), for k = 1:numel(h), t = get(h(k), 'DisplayName'); if isempty(t), t = ['data' int2str(k)]; end, s{k} = t; end, else, for k = 1:min(numel(h), numel(s)), set(h(k), 'DisplayName', s{k}); end, end
  delete(old); g = el_gnew('legend', get(ax, 'Parent'), 'Axes', ax, 'String', s, p{:}); set(ax, 'Legend', g); if nargout > 0, varargout = {g}; end
end
function varargout = colorbar(varargin)
  [ax, a] = el_axarg(varargin); f = ancestor(ax, 'figure'); old = findall(f, 'Type', 'colorbar'); for k = numel(old):-1:1, if ~isequal(get(old(k), 'Axes'), ax), old(k) = []; end, end, delete(old); if isscalar(a) && any(strcmpi(a{1}, {'off', 'hide', 'delete'})), return; end
  if ~isempty(a) && any(strcmpi(a{1}, {'peer', 'location'})), el_check(numel(a) > 1, 'colorbar', 'a value is needed'); if strcmpi(a{1}, 'peer'), el_check(el_ish(a{2}, 'axes'), 'colorbar', 'the axes are not valid'); ax = a{2}; a(1:2) = []; end, end
  if mod(numel(a), 2), a = [{'Location'} a]; end, el_check(all(cellfun(@(q) ischar(q) || isstring(q), a(1:2:end))), 'colorbar', 'the property names must be text');
  for k = 1:2:numel(a), if strcmpi(a{k}, 'Location'), el_check(any(strcmpi(a{k+1}, {'north', 'south', 'east', 'west', 'northoutside', 'southoutside', 'eastoutside', 'westoutside', 'manual', 'layout'})), 'colorbar', 'unknown location'); end, end, h = el_gnew('colorbar', get(ax, 'Parent'), 'Axes', ax, 'Limits', clim(ax), a{:}); if nargout > 0, varargout = {h}; end
end
% ---- axes ----
function varargout = hold(varargin)
  a = varargin; ax = []; if ~isempty(a) && el_ish(a{1}), ax = a{1}; a(1) = []; end, if isempty(ax), ax = gca; end
  if isempty(a), on = ~ishold(ax); else, s = lower(char(a{1})); el_check(any(strcmp(s, {'on', 'off', 'all'})), 'hold', 'the option must be on or off'); on = ~strcmp(s, 'off'); end, if on, set(ax, 'NextPlot', 'add'); else, set(ax, 'NextPlot', 'replace'); end
end
function tf = ishold(ax), if nargin == 0, ax = gca; end, tf = ~el_ish(ax, 'axes') || strcmp(get(ax, 'NextPlot'), 'add'); end  % a group keeps what it has
function varargout = subplot(varargin)
  a = varargin; if nargin == 1 && el_ish(a{1}, 'axes'), axes(a{1}); if nargout > 0, varargout = a(1); end, return; end
  if nargin > 1 && strcmpi(a{1}, 'Position'), q = a{2}; a = a(3:end); p = [];
  else
    if ~isempty(a) && isnumeric(a{1}) && isscalar(a{1}) && a{1} > 99 && (numel(a) < 2 || ~isnumeric(a{2})), d = a{1}; a = [{floor(d / 100), mod(floor(d / 10), 10), mod(d, 10)} a(2:end)]; end
    el_check(numel(a) >= 3 && isnumeric(a{1}) && isnumeric(a{2}) && isnumeric(a{3}), 'subplot', 'the numbers of rows and columns and the position are needed'); [m, n, p] = deal(a{1:3}); a = a(4:end);
    el_check(all(p >= 1 & p <= m * n & p == fix(p)), 'subplot', 'the position is out of range'); c = mod(p - 1, n); r = floor((p - 1) / n); w = 0.775 / (n + 0.25 * (n - 1)); h = 0.815 / (m + 0.35 * (m - 1)); x = 0.13 + c * 1.25 * w; y = 0.925 - h - r * 1.35 * h; q = [min(x) min(y) max(x) - min(x) + w, max(y) - min(y) + h];
  end
  f = gcf; ax = []; if ~isempty(a) && mod(numel(a), 2), if el_ish(a{1}, 'axes'), ax = a{1}; set(ax, 'Parent', f, 'Position', q); end, a(1) = []; end
  if isempty(ax), for k = get(f, 'Children')', if ~strcmp(get(k, 'Type'), 'axes'), continue; end, o = get(k, 'Position'); if max(abs(o - q)) < 1e-6, ax = k; elseif min(o(1) + o(3), q(1) + q(3)) - max(o(1), q(1)) > 1e-6 && min(o(2) + o(4), q(2) + q(4)) - max(o(2), q(2)) > 1e-6, delete(k); end, end, end
  if isempty(ax), ax = axes('Parent', f, 'Position', q); end, axes(ax); if ~isempty(a), set(ax, a{:}); end, if nargout > 0, varargout = {ax}; end
end
function varargout = tiledlayout(varargin)
  a = varargin; f = []; if ~isempty(a) && el_ish(a{1}), f = a{1}; a(1) = []; end, if isempty(f), f = gcf; end, s = [1 1]; if numel(a) > 1 && isnumeric(a{1}), s = [a{1:2}]; a = a(3:end); elseif ~isempty(a) && (ischar(a{1}) && strcmp(a{1}, 'flow') || isnumeric(a{1})), a(1) = []; s = [1 1e6]; end
  t = el_gnew('tiledlayout', f, 'GridSize', s, 'TileSpacing', 'loose', 'Padding', 'loose', a{:}); for n = {'Title', 'Subtitle', 'XLabel', 'YLabel'}, set(t, n{1}, el_gnew('text', [], 'HandleVisibility', 'off')); end, if nargout > 0, varargout = {t}; end
end
function varargout = nexttile(varargin)
  a = varargin; t = []; if ~isempty(a) && el_ish(a{1}), t = a{1}; a(1) = []; end, if isempty(t), t = findobj(gcf, 'Type', 'tiledlayout'); if isempty(t), t = tiledlayout('flow'); end, t = t(1); end
  k = findobj(t, '-depth', 1, 'Type', 'axes'); used = arrayfun(@(x) getappdata(x, 'Tile'), k); n = 1; while any(used == n), n = n + 1; end, if ~isempty(a) && isscalar(a{1}) && isnumeric(a{1}), n = a{1}; end, ax = k(used == n); if isempty(ax), ax = axes(t); setappdata(ax, 'Tile', n); else, axes(ax(1)); end, if nargout > 0, varargout = {ax(1)}; end
end
function varargout = el_limits(d, a)
  [ax, a] = el_axarg(a); p = [d 'Lim']; if isempty(a), varargout = {get(ax, p)}; return; end, v = a{1}; varargout = {};
  if isnumeric(v), el_check(numel(v) == 2 && v(1) < v(2), lower(p), 'the limits must be two increasing numbers'); o = get(ax, p); v(isinf(v)) = o(isinf(v)); set(ax, p, reshape(double(v), 1, []));
  elseif strcmpi(v, 'mode'), varargout = {get(ax, [p 'Mode'])}; elseif strcmpi(v, 'manual'), set(ax, p, get(ax, p)); else, el_check(any(strcmpi(v, {'auto', 'tight', 'padded', 'tickaligned'})), lower(p), 'invalid option'); set(ax, [p 'Mode'], 'auto'); if ~strcmpi(v, 'auto'), set(ax, [d 'LimitMethod'], lower(char(v))); end, end
  if nargout > 0 && isempty(varargout), varargout = {get(ax, p)}; end
end
function varargout = xlim(varargin), [varargout{1:max(nargout, isempty(varargin) || nargin == 1 && isobject(varargin{1}))}] = el_limits('X', varargin); end
function varargout = ylim(varargin), [varargout{1:max(nargout, isempty(varargin) || nargin == 1 && isobject(varargin{1}))}] = el_limits('Y', varargin); end
function varargout = zlim(varargin), [varargout{1:max(nargout, isempty(varargin) || nargin == 1 && isobject(varargin{1}))}] = el_limits('Z', varargin); end
function varargout = clim(varargin)
  [ax, a] = el_axarg(varargin); if ~isempty(a), if isnumeric(a{1}), el_check(numel(a{1}) == 2 && a{1}(1) < a{1}(2), 'clim', 'the limits must be two increasing numbers'); set(ax, 'CLim', reshape(double(a{1}), 1, [])); else, set(ax, 'CLimMode', lower(a{1})); end, if nargout == 0, return; end, end
  varargout = {get(ax, 'CLim')};
end
function varargout = caxis(varargin), if nargout > 0 || nargin == 0, varargout = {clim(varargin{:})}; else, clim(varargin{:}); end, end
function varargout = el_getset(p, a), [ax, a] = el_axarg(a); if isempty(a), varargout = {get(ax, p)}; return; end, if (ischar(a{1}) || isstring(a{1})) && any(strcmpi(a{1}, {'auto', 'manual'})), set(ax, [p 'Mode'], lower(char(a{1}))); else, set(ax, p, a{1}); end, varargout = {}; end
function varargout = daspect(varargin), varargout = el_wrap('DataAspectRatio', varargin); end
function varargout = pbaspect(varargin), varargout = el_wrap('PlotBoxAspectRatio', varargin); end
function varargout = campos(varargin), varargout = el_wrap('CameraPosition', varargin); end
function varargout = camtarget(varargin), varargout = el_wrap('CameraTarget', varargin); end
function varargout = camup(varargin), varargout = el_wrap('CameraUpVector', varargin); end
function varargout = camva(varargin), varargout = el_wrap('CameraViewAngle', varargin); end
function varargout = xticks(varargin), varargout = el_wrap('XTick', varargin); end
function varargout = yticks(varargin), varargout = el_wrap('YTick', varargin); end
function varargout = zticks(varargin), varargout = el_wrap('ZTick', varargin); end
function varargout = xticklabels(varargin), varargout = el_wrap('XTickLabel', varargin); end
function varargout = yticklabels(varargin), varargout = el_wrap('YTickLabel', varargin); end
function varargout = zticklabels(varargin), varargout = el_wrap('ZTickLabel', varargin); end
function varargout = xtickangle(varargin), varargout = el_wrap('XTickLabelRotation', varargin); end
function varargout = ytickangle(varargin), varargout = el_wrap('YTickLabelRotation', varargin); end
function c = el_wrap(p, a), [ax, a] = el_axarg(a); el_check(numel(a) < 2, lower(p), 'too many arguments'); if ~isempty(a) && ~isempty(strfind(p, 'Rotation')), el_check(isnumeric(a{1}) && isscalar(a{1}) && isfinite(a{1}), lower(p), 'the angle must be a finite number'); end, if isempty(a), c = {get(ax, p)}; else, el_getset(p, [{ax} a]); c = {}; end, end
function varargout = axis(varargin)
  [ax, a] = el_axarg(varargin); if isempty(a) || nargout > 0 && isempty(a), v = [get(ax, 'XLim') get(ax, 'YLim')]; q = get(ax, 'View'); if q(2) ~= 90, v = [v get(ax, 'ZLim')]; end, varargout = {v}; return; end
  for k = 1:numel(a)
    v = a{k};
    if isnumeric(v), el_check(any(numel(v) == [4 6 8]) && v(1) < v(2) && v(3) < v(4), 'axis', 'the limits must be increasing pairs'); set(ax, 'XLim', v(1:2), 'YLim', v(3:4)); if numel(v) > 4, set(ax, 'ZLim', v(5:6)); end, if numel(v) > 6, set(ax, 'CLim', v(7:8)); end, continue; end
    switch lower(char(v))
      case {'auto', 'auto x', 'auto y', 'auto xy'}, for d = 'XYZ', set(ax, [d 'LimMode'], 'auto'); end
      case {'tight', 'tickaligned', 'padded'}, for d = 'XYZ', set(ax, [d 'LimMode'], 'auto', [d 'LimitMethod'], lower(char(v))); end
      case 'manual', for d = 'XYZ', set(ax, [d 'Lim'], get(ax, [d 'Lim'])); end
      case 'equal', set(ax, 'DataAspectRatio', [1 1 1]);
      case 'image', set(ax, 'DataAspectRatio', [1 1 1]); for d = 'XYZ', set(ax, [d 'LimMode'], 'auto', [d 'LimitMethod'], 'tight'); end
      case 'square', set(ax, 'PlotBoxAspectRatio', [1 1 1]);
      case 'normal', set(ax, 'PlotBoxAspectRatioMode', 'auto', 'DataAspectRatioMode', 'auto');
      case 'vis3d', set(ax, 'PlotBoxAspectRatioMode', 'manual', 'DataAspectRatioMode', 'manual', 'CameraViewAngleMode', 'manual');
      case {'on', 'off'}, set(ax, 'Visible', lower(char(v)));
      case 'ij', set(ax, 'YDir', 'reverse');
      case 'xy', set(ax, 'YDir', 'normal');
      case 'fill'
      otherwise, error('Eigenkleid:axis:badOption', 'axis: unknown option ''%s''', char(v));
    end
  end
end
function grid(varargin)
  [ax, a] = el_axarg(varargin); if isempty(a), v = 'on'; if strcmp(get(ax, 'XGrid'), 'on'), v = 'off'; end, else, v = lower(char(a{1})); end
  if strcmp(v, 'minor'), v = 'on'; if strcmp(get(ax, 'XMinorGrid'), 'on'), v = 'off'; end, set(ax, 'XMinorGrid', v, 'YMinorGrid', v, 'ZMinorGrid', v); return; end, el_check(any(strcmp(v, {'on', 'off'})), 'grid', 'the option must be on, off or minor'); set(ax, 'XGrid', v, 'YGrid', v, 'ZGrid', v);
end
function box(varargin), [ax, a] = el_axarg(varargin); if isempty(a), v = 'on'; if strcmp(get(ax, 'Box'), 'on'), v = 'off'; end, else, v = lower(char(a{1})); end, el_check(any(strcmp(v, {'on', 'off'})), 'box', 'the option must be on or off'); set(ax, 'Box', v); end
function varargout = view(varargin)
  [ax, a] = el_axarg(varargin); if isempty(a), v = get(ax, 'View'); if nargout > 1, varargout = {v(1), v(2)}; else, varargout = {viewmtx(v(1), v(2))}; end, return; end
  if numel(a) == 2, v = [a{1} a{2}]; elseif isequal(a{1}, 2), v = [0 90]; elseif isequal(a{1}, 3), v = [-37.5 30]; else, v = double(a{1}(:)'); end, el_check(any(numel(v) == [2 3]), 'view', 'two angles or a direction are needed');
  if numel(v) == 3, v = [atan2(v(2), v(1)) * 180 / pi + 90, atan2(v(3), hypot(v(1), v(2))) * 180 / pi]; end, set(ax, 'View', v); varargout = {};
end
function linkaxes(varargin), el_check(nargin > 0 && nargin < 3, 'linkaxes', 'the axes are needed'); end
function varargout = linkprop(varargin), el_check(nargin == 2 && numel(varargin{1}) > 1 && (ischar(varargin{2}) || iscellstr(varargin{2}) || isstring(varargin{2})), 'linkprop', 'two or more handles and the property names are needed'); varargout = {el_gnew('listener', [])}; end
% ---- colors and light ----
function varargout = colormap(varargin)
  a = varargin; t = []; if ~isempty(a) && el_ish(a{1}), t = a{1}; a(1) = []; end, if isempty(t), t = gca; end
  if isempty(a), m = get(t, 'Colormap'); if isempty(m) && strcmp(get(t, 'Type'), 'axes'), m = get(ancestor(t, 'figure'), 'Colormap'); end, if isempty(m), m = parula(256); end, varargout = {m}; return; end
  m = a{1}; if ischar(m) || isstring(m), if strcmpi(m, 'default'), m = []; elseif isvarname(char(m)), m = feval(char(m), 256); else, m = eval(char(m)); end, end, if ~isempty(m), el_check(ismatrix(m) && isreal(m) && size(m, 2) == 3 && all(m(:) >= 0 & m(:) <= 1), 'colormap', 'the map must have three columns with values from 0 to 1'); end, set(t, 'Colormap', m); if nargout > 0, varargout = {m}; end
end
function varargout = colororder(varargin)
  a = varargin; t = []; if ~isempty(a) && el_ish(a{1}), t = a{1}; a(1) = []; end, if isempty(t), t = gca; end, el_check(numel(a) < 2, 'colororder', 'too many arguments'); if strcmp(get(t, 'Type'), 'figure'), ax = findobj(t, 'Type', 'axes'); if isempty(ax), ax = axes('Parent', t); end, else, ax = t; end
  if ~isempty(a), m = a{1}; if (ischar(m) || isstring(m)) && isscalar(string(m)) && strcmpi(m, 'default'), m = get(groot, 'defaultAxesColorOrder'); end, el_check(isnumeric(m) && isreal(m) && ismatrix(m) && ~isempty(m) && size(m, 2) == 3 && all(m(:) >= 0 & m(:) <= 1), 'colororder', 'the colors must be rows of three values from 0 to 1'); set(ax, 'ColorOrder', double(m)); end
  if isempty(a) || nargout > 0, varargout = {get(ax(1), 'ColorOrder')}; end
end
function varargout = alphamap(varargin), f = gcf; if nargin > 0, m = varargin{1}; if ischar(m) || isstring(m), m = []; end, set(f, 'Alphamap', reshape(m, 1, [])); if nargout == 0, return; end, end, m = get(f, 'Alphamap'); if isempty(m), m = linspace(0, 1, 64); end, varargout = {m}; end
% How opaque the faces are, for all objects of the axes or for the given ones: a number from 0 to 1 or a name.
function alpha(varargin)
  a = varargin; h = []; if ~isempty(a) && isobject(a{1}), h = a{1}; el_check(all(isgraphics(h(:))), 'alpha', 'the first argument must be a graphics object'); a(1) = []; end, el_check(isscalar(a), 'alpha', 'one value is needed'); if isempty(h), h = gca; end, v = a{1};
  if ischar(v) || isstring(v), v = lower(char(v)); el_check(any(strcmp(v, {'clear', 'opaque', 'flat', 'interp', 'texture'})), 'alpha', 'unknown option'); if strcmp(v, 'clear'), v = 0; elseif strcmp(v, 'opaque'), v = 1; end
  else, el_check(isnumeric(v) && isreal(v) && isscalar(v) && v >= 0 && v <= 1, 'alpha', 'the value must be a number from 0 to 1'); v = double(v); end
  for k = 1:numel(h), set(findobj(h(k), '-property', 'FaceAlpha'), 'FaceAlpha', v); if isnumeric(v), set(findobj(h(k), 'Type', 'image'), 'AlphaData', v); end, end
end
function varargout = light(varargin), [ax, a] = el_axarg(varargin); h = el_gnew('light', ax, a{:}); if nargout > 0, varargout = {h}; end, end
function varargout = camlight(varargin)
  a = varargin; if ~isempty(a) && (el_ish(a{1}, 'light') || el_ish(a{1}, 'axes')), a(1) = []; end, k = 0; while k < numel(a) && isnumeric(a{k+1}) && isscalar(a{k+1}), k = k + 1; end, el_check(k == 0 || k == 2, 'camlight', 'two angles are needed'); a = a(k+1:end);
  el_check(numel(a) < 3 && all(cellfun(@(q) any(strcmpi(q, {'headlight', 'left', 'right', 'local', 'infinite'})), a)), 'camlight', 'invalid argument'); h = el_gnew('light', gca, 'Style', 'local'); if nargout > 0, varargout = {h}; end, end
function lighting(s), el_check((ischar(s) || isstring(s)) && any(strcmpi(s, {'flat', 'gouraud', 'phong', 'none'})), 'lighting', 'unknown option'); set(findobj(gca, '-property', 'FaceLighting'), 'FaceLighting', s); end
function shading(s), h = findobj(gca, 'Type', 'surface', '-or', 'Type', 'patch'); switch s, case 'flat', set(h, 'FaceColor', 'flat', 'EdgeColor', 'none'); case 'interp', set(h, 'FaceColor', 'interp', 'EdgeColor', 'none'); case 'faceted', set(h, 'FaceColor', 'flat', 'EdgeColor', [0 0 0]); otherwise, error('Eigenkleid:shading:badOption', 'shading: unknown option'); end, end
function varargout = material(varargin)
  names = {'shiny'; 'dull'; 'metal'; 'default'}; values = [0.3 0.6 0.9 20 1; 0.3 0.8 0 10 1; 0.3 0.3 1 25 0.5; 0.3 0.6 0.9 10 1];
  if nargout > 0  % the names, or the values of one of them
    el_check(nargout < 2 && nargin < 2, 'material', 'too many arguments'); if nargin == 0, varargout = {names}; return; end, el_check(ischar(varargin{1}) || isstring(varargin{1}), 'material', 'the name of a material is needed'); k = find(strcmpi(names, varargin{1})); el_check(~isempty(k), 'material', 'unknown material'); varargout = {num2cell(values(k, :))}; return;
  end
  h = gca; a = varargin; if numel(a) > 1, h = a{1}; a(1) = []; end, el_check(~isempty(a), 'material', 'a material is needed'); m = a{1}; if ~isnumeric(m), switch lower(char(m)), case 'shiny', m = [0.3 0.6 0.9 20 1]; case 'dull', m = [0.3 0.8 0 10 1]; case 'metal', m = [0.3 0.3 1 25 0.5]; case 'default', m = [0.3 0.6 0.9 10 1]; otherwise, error('Eigenkleid:material:badOption', 'material: unknown option'); end, end
  el_check(any(numel(m) == [3 4 5]), 'material', 'three to five numbers are needed'); p = {'AmbientStrength', 'DiffuseStrength', 'SpecularStrength', 'SpecularExponent', 'SpecularColorReflectance'}; for k = 1:numel(m), set(findobj(h, '-property', p{k}), p{k}, m(k)); end
end
function camorbit(varargin)
  [ax, a] = el_axarg(varargin); el_check(numel(a) >= 2 && numel(a) < 5 && isnumeric(a{1}) && isscalar(a{1}) && isnumeric(a{2}) && isscalar(a{2}), 'camorbit', 'two angles are needed');
  if numel(a) > 2, s = a{3}; el_check(any(strcmp(s, {'data', 'camera'})), 'camorbit', 'the coordinate system must be data or camera'); if numel(a) > 3, d = a{4}; el_check(strcmp(s, 'data') && (isnumeric(d) && numel(d) == 3 || any(strcmp(d, {'x', 'y', 'z'}))), 'camorbit', 'invalid direction'); end, end
end
function varargout = camproj(varargin)
  [ax, a] = el_axarg(varargin); el_check(numel(a) < 2, 'camproj', 'too many arguments'); if isempty(a), varargout = {get(ax, 'Projection')}; return; end
  el_check(el_istext(a{1}) && any(strcmpi(a{1}, {'orthographic', 'perspective'})), 'camproj', 'the projection must be orthographic or perspective'); set(ax, 'Projection', lower(char(a{1}))); varargout = {};
end
function camzoom(varargin), [ax, a] = el_axarg(varargin); el_check(numel(a) == 1 && isnumeric(a{1}) && isscalar(a{1}), 'camzoom', 'a factor is needed'); end
function camroll(varargin), [ax, a] = el_axarg(varargin); el_check(numel(a) == 1 && isnumeric(a{1}) && isscalar(a{1}), 'camroll', 'an angle is needed'); end
% ---- shapes ----
function varargout = sphere(varargin), n = 20; if nargin > 0, n = varargin{1}; end, t = (-n:2:n) / n * pi; p = (-n:2:n)' / n * pi / 2; c = cos(p); c([1 end]) = 0; s = sin(t); s([1 end]) = 0; x = c * cos(t); y = c * s; z = sin(p) * ones(1, n + 1); if nargout == 0, surf(x, y, z); else, varargout = {x, y, z}; end, end
function varargout = ellipsoid(xc, yc, zc, a, b, c, n), if nargin < 7, n = 20; end, [x, y, z] = sphere(n); x = a * x + xc; y = b * y + yc; z = c * z + zc; if nargout == 0, surf(x, y, z); else, varargout = {x, y, z}; end, end
function varargout = cylinder(r, n), if nargin < 1, r = [1 1]; end, if nargin < 2, n = 20; end, el_check(isvector(r) && ~isempty(r), 'cylinder', 'the radius must be a scalar or a vector'); r = r(:); if isscalar(r), r = [r; r]; end, t = (0:n) / n * 2 * pi; s = sin(t); s(end) = 0; x = r * cos(t); y = r * s; z = (0:numel(r) - 1)' / (numel(r) - 1) * ones(1, n + 1); if nargout == 0, surf(x, y, z); else, varargout = {x, y, z}; end, end
% ---- annotations and modes ----
function varargout = annotation(varargin), a = varargin; f = []; if ~isempty(a) && el_ish(a{1}), f = a{1}; a(1) = []; end, if isempty(f), f = gcf; end, el_check(~isempty(a) && (ischar(a{1}) || isstring(a{1})), 'annotation', 'the type is needed'); el_check(any(strcmpi(a{1}, {'line', 'arrow', 'doublearrow', 'textarrow', 'textbox', 'ellipse', 'rectangle'})), 'annotation', 'unknown type'); p = {}; k = 2; if numel(a) > 1 && isnumeric(a{2}), if numel(a) > 2 && isnumeric(a{3}), el_check(numel(a{2}) == 2 && numel(a{3}) == 2, 'annotation', 'x and y must have two elements'); p = {'X', a{2}, 'Y', a{3}}; k = 4; else, el_check(numel(a{2}) == 4, 'annotation', 'the position must have four elements'); p = {'Position', a{2}}; k = 3; end, end, h = el_gnew([lower(char(a{1})) 'shape'], f, p{:}, a{k:end}); if nargout > 0, varargout = {h}; end, end
function refresh(varargin), end
function shg(varargin), end
function cameratoolbar(varargin), end
% ---- output and input that need a display ----
function el_nodisplay(name), error('Eigenkleid:graphics:noDisplay', '%s: this needs a display or an image, which is not available', name); end
function varargout = getframe(varargin), el_nodisplay('getframe'); end
function varargout = VideoWriter(varargin), el_nodisplay('VideoWriter'); end
function print(varargin), el_nodisplay('print'); end
function saveas(varargin), el_nodisplay('saveas'); end
function exportgraphics(varargin), el_nodisplay('exportgraphics'); end
% ---- graphics objects in files ----
function f = el_figfile(f, name), el_check(ischar(f) && ~isempty(f) || isstring(f) && isscalar(f), name, 'the name of the file must be text'); f = char(f); [~, ~, x] = fileparts(f); if isempty(x), f = [f '.fig']; end, end
function hgsave(varargin)
  narginchk(1, Inf); a = varargin; if ischar(a{1}) || isstring(a{1}), h = gcf; else, h = a{1}; a(1) = []; end, el_check(~isempty(a), 'hgsave', 'the name of the file is needed');
  for k = 2:numel(a), el_check(strncmp(a{k}, '-', 1), 'hgsave', 'the options must start with a minus sign'); end, el_storefig('hgsave', h, a{1});
end
function savefig(varargin)
  narginchk(1, 3); a = varargin; if ischar(a{1}) || isstring(a{1}), h = gcf; else, h = a{1}; a(1) = []; end, el_check(~isempty(a), 'savefig', 'the name of the file is needed');
  el_check(isscalar(a) || numel(a) == 2 && strcmpi(a{2}, 'compact'), 'savefig', 'the only option is ''compact'''); el_check(all(isgraphics(h(:), 'figure')), 'savefig', 'the first argument must be a figure'); el_storefig('savefig', h, a{1});
end
function el_storefig(name, h, file)
  file = el_figfile(file, name); el_check(~isempty(h) && all(isgraphics(h(:))) && ~any(isgraphics(h(:), 'root')), name, 'the first argument must be a graphics object'); EigenkleidObjects = cell(size(h)); left = {};
  for k = 1:numel(h), [EigenkleidObjects{k}, s] = el_gpack(h(k)); left = union(left, s); end, save(file, 'EigenkleidObjects');
  if ~isempty(left), warning('Eigenkleid:hgsave:notStored', '%s: a file cannot hold the values of: %s', name, strjoin(left, ', ')); end
end
% The structure of properties replaces values of the loaded objects; old has the values from the file.
function [h, old] = hgload(file, props)
  narginchk(1, 2); if nargin > 1, el_check(isstruct(props) && isscalar(props), 'hgload', 'the properties must be a structure'); end, f = el_figfile(file, 'hgload'); if ~isfile(f) && isfile(char(file)), f = char(file); end
  if ~isfile(f), w = which(f); if isempty(w), error('Eigenkleid:hgload:fileNotFound', 'hgload: there is no file ''%s''', f); end, f = w; end
  s = load(f, '-mat'); for o = {'EigenLabObjects', 'EigenKleidObjects'}, if isfield(s, o{1}), s.EigenkleidObjects = s.(o{1}); end, end  % files from before the project was renamed: old-name
  if ~isfield(s, 'EigenkleidObjects') || ~iscell(s.EigenkleidObjects), error('Eigenkleid:hgload:badFile', 'hgload: the file ''%s'' does not hold graphics objects of this program', f); end
  c = s.EigenkleidObjects; h = gobjects(size(c)); old = cell(size(c)); [ok, a] = fileattrib(f); if ok, f = a.Name; end
  for k = 1:numel(c)
    h(k) = el_gunpack(c{k}); if isgraphics(h(k), 'figure'), set(h(k), 'FileName', f); end, old{k} = struct();
    if nargin > 1, for n = fieldnames(props)', if isprop(h(k), n{1}), old{k}.(n{1}) = get(h(k), n{1}); end, set(h(k), n{1}, props.(n{1})); end, end
  end
end
% 'reuse' takes a figure that already came from the same file.
function varargout = openfig(file, varargin)
  narginchk(1, 3); p = {}; reuse = false; for k = 1:numel(varargin), switch lower(char(varargin{k})), case 'reuse', reuse = true; case 'new', reuse = false; case 'visible', p = {'Visible', 'on'}; case 'invisible', p = {'Visible', 'off'}; case 'auto', otherwise, error('Eigenkleid:openfig:badOption', 'openfig: the option ''%s'' is not known', char(varargin{k})); end, end
  h = []; if reuse, f = el_figfile(file, 'openfig'); if isfile(f), [~, a] = fileattrib(f); f = a.Name; else, f = which(f); end, if ~isempty(f), h = findall(groot, 'Type', 'figure', 'FileName', f); end, end
  if isempty(h), h = hgload(file); else, h = h(1); figure(h); end, if ~isempty(p), set(h, p{:}); end, if nargout > 0, varargout = {h}; end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryGraphicsScript_H
