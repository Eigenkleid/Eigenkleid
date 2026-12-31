// EigenKleid: polygons with holes, and the boundary of a set of points.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryPolygon_H
#define EigenKleid_LibraryPolygon_H

#include "Polygon.h"

namespace EigenKleid {
namespace internal {

static constexpr const char polygonClass[] = R"EL(
% Regions of the plane. The boundaries are the rows of Vertices, with a row of NaN between two of them: first the outer
% ones, which go clockwise, and then the holes, which go counterclockwise.
classdef polyshape
  properties (SetAccess = private), Vertices = zeros(0, 2); end
  properties (Dependent), NumRegions, NumHoles, end
  properties (SetAccess = private, Hidden), Hole = false(0, 1); Region = zeros(0, 1); end
  methods
    function p = polyshape(varargin)
      if nargin == 0, return; end, a = varargin; n = find(cellfun(@(q) ischar(q) || isstring(q), a), 1); if isempty(n), n = numel(a) + 1; end, o = el_polyoptions(a(n:end), {'Simplify', 'KeepCollinearPoints', 'SolidBoundaryOrientation'}, 'polyshape'); el_check(n == 2 || n == 3, 'polyshape', 'the points must be the rows of a matrix with 2 columns, or two vectors');
      if n == 2, v = a{1}; el_check(isnumeric(v) && ismatrix(v) && (size(v, 2) == 2 || isempty(v)), 'polyshape', 'the points must be the rows of a matrix with 2 columns');
      else
        x = a{1}; y = a{2}; if iscell(x) || iscell(y), el_check(iscell(x) && iscell(y) && numel(x) == numel(y), 'polyshape', 'x and y must have the same boundaries'); q = cell(1, 0); for k = 1:numel(x), el_check(numel(x{k}) == numel(y{k}), 'polyshape', 'x and y must have the same number of points'); q{end+1} = [x{k}(:) y{k}(:); NaN NaN]; end, v = vertcat(q{:});
        else, el_check(isnumeric(x) && isnumeric(y) && numel(x) == numel(y), 'polyshape', 'x and y must have the same number of points'); v = [x(:) y(:)]; end
      end
      if isempty(v), return; end, el_check(isreal(v) && ~any(isinf(v(:))) && isequal(isnan(v(:, 1)), isnan(v(:, 2))), 'polyshape', 'the points must be real and finite, and NaN in both coordinates'); how = 'auto'; if isfield(o, 'SolidBoundaryOrientation'), how = lower(char(o.SolidBoundaryOrientation)); end, el_check(strcmp(how, 'auto'), 'polyshape', 'only the orientation auto is supported');
      if ~isfield(o, 'Simplify') || el_opton(o.Simplify), p = el_polyresult(p, 'simplify', double(v), [], isfield(o, 'KeepCollinearPoints') && el_opton(o.KeepCollinearPoints)); else, p = el_polyresult(p, 'nest', double(v), [], true); end
    end
    function n = get.NumRegions(p), n = nnz(~p.Hole); end
    function n = get.NumHoles(p), n = nnz(p.Hole); end
    function r = union(p, varargin), r = el_polyfold(p, varargin, '|'); end
    function r = intersect(p, varargin), r = el_polyfold(p, varargin, '&'); end
    function r = xor(p, varargin), r = el_polyfold(p, varargin, '^'); end
    function r = subtract(p, varargin), r = el_polyfold(p, varargin, '-'); end
    function r = simplify(p, varargin), r = p; for k = 1:numel(p), r(k) = el_polyresult(p(k), 'simplify', p(k).Vertices, [], el_polykeep(varargin, 'simplify')); end, end
    % The points up to a distance from the region, or for a negative distance those that keep it from the outside.
    % Corners are rounded.
    function r = polybuffer(p, d, varargin)
      el_check(isnumeric(d) && isscalar(d) && isreal(d) && isfinite(d), 'polybuffer', 'the distance must be a real number'); o = el_polyoptions(varargin, {'JointType'}, 'polybuffer'); el_check(~isfield(o, 'JointType') || strcmpi(o.JointType, 'round'), 'polybuffer', 'only round corners are supported');
      r = p; for k = 1:numel(p), r(k) = el_polyresult(p(k), 'buffer', p(k).Vertices, double(d), false); end
    end
    function r = convhull(p)
      r = polyshape(); v = vertcat(p.Vertices); v = v(~isnan(v(:, 1)), :); if size(v, 1) < 3, return; end
      try, k = convhull(v(:, 1), v(:, 2)); catch e, if ~strcmp(e.identifier, 'EigenKleid:convhull:degenerate'), rethrow(e); end, return; end, r = polyshape(v(k(1:end-1), :));
    end
    function r = rmholes(p), r = p; for k = 1:numel(p), l = el_polyloops(p(k)); r(k) = el_polyfrom(l(~p(k).Hole)); end, end
    function r = holes(p), l = el_polyloops(p); l = l(p.Hole); r = polyshape.empty(0, 1); for k = 1:numel(l), r(k, 1) = el_polyfrom(l(k)); end, end
    function r = regions(p), l = el_polyloops(p); r = polyshape.empty(0, 1); for k = 1:p.NumRegions, r(k, 1) = el_polyfrom(l(p.Region == k)); end, end
    function a = area(p), a = zeros(size(p)); for k = 1:numel(p), a(k) = sum(el_polymoments(p(k))(:, 1)); end, end
    function [x, y] = centroid(p)
      x = NaN(size(p)); y = x; for k = 1:numel(p), m = el_polymoments(p(k)); a = sum(m(:, 1)); if a > 0, x(k) = sum(m(:, 2)) / a; y(k) = sum(m(:, 3)) / a; end, end
    end
    % A point on the boundary is inside.
    function tf = isinterior(p, x, y)
      if nargin < 3, el_check(isnumeric(x) && size(x, 2) == 2, 'isinterior', 'the points must have two coordinates'); y = x(:, 2); x = x(:, 1); end, el_check(isnumeric(x) && isnumeric(y) && numel(x) == numel(y), 'isinterior', 'x and y must have the same number of points'); tf = el_polygon('inside', p.Vertices, double([x(:) y(:)]), false);
    end
    function tf = overlaps(p, q)
      if nargin < 2, q = p; tf = true(numel(p)); else, tf = true(numel(p), numel(q)); end, for j = 1:numel(p), for k = 1:numel(q), if nargin > 1 || j ~= k, tf(j, k) = el_polygon('overlap', p(j).Vertices, q(k).Vertices, false); end, end, end
    end
    % The closed boundaries, with NaN between them.
    function [x, y] = boundary(p, k)
      l = el_polyloops(p); if nargin > 1, l = l(k); end, v = zeros(0, 2); for k = 1:numel(l), if k > 1, v = [v; NaN NaN]; end, v = [v; l{k}; l{k}(1, :)]; end, x = v; if nargout > 1, x = v(:, 1); y = v(:, 2); end
    end
    function t = triangulation(p), v = p.Vertices; T = el_polygon('triangles', v, [], false); t = triangulation(T, v(~isnan(v(:, 1)), :)); end
    function tf = isequal(p, varargin), tf = all(cellfun(@(q) isa(q, 'polyshape') && isequal(size(p), size(q)) && all(arrayfun(@(k) isequaln(p(k).Vertices, q(k).Vertices), 1:numel(p))), varargin)); end
  end
  methods (Hidden)
    function p = el_polyresult(p, op, v, w, keep), [p.Vertices, h, r] = el_polygon(op, v, w, keep); p.Hole = h; p.Region = r; end
    function c = el_polyloops(p), v = p.Vertices; c = {}; if isempty(v), return; end, e = [0; find(isnan(v(:, 1))); size(v, 1) + 1]; for k = 1:numel(e)-1, c{k, 1} = v(e(k)+1:e(k+1)-1, :); end, end
    % The area and the first moments of each boundary, negative for holes.
    function m = el_polymoments(p)
      l = el_polyloops(p); m = zeros(numel(l), 3);
      for k = 1:numel(l), o = l{k}(1, :); v = l{k} - o; w = v([2:end 1], :); c = v(:, 1) .* w(:, 2) - w(:, 1) .* v(:, 2); a = sum(c) / 2; m(k, :) = [a, sum((v + w) .* c, 1) / 6 + a * o]; if (a < 0) ~= p.Hole(k), m(k, :) = -m(k, :); end, end
    end
  end
end
)EL";

static constexpr const char polygonFunctions[] = R"EL(
function r = el_polyfold(p, a, op)
  keep = el_polykeep(a(find(cellfun(@(q) ischar(q) || isstring(q), a), 1):end), 'polyshape'); a = a(cellfun(@(q) isa(q, 'polyshape'), a)); if isempty(a), el_check(any(op == '|&'), 'polyshape', 'two polygons are needed'); a = num2cell(p(2:end)); p = p(1); end
  r = p; if isempty(p), r = polyshape(); end
  for j = 1:numel(a), q = a{j}; el_check(isscalar(r) || isscalar(q) || isequal(size(r), size(q)), 'polyshape', 'the arrays of polygons must have the same size'); if isscalar(r), r = repmat(r, size(q)); end, for k = 1:numel(r), r(k) = el_polyresult(r(k), op, r(k).Vertices, q(min(k, end)).Vertices, keep); end, end
end
function p = el_polyfrom(l), v = zeros(0, 2); for k = 1:numel(l), if k > 1, v = [v; NaN NaN]; end, v = [v; l{k}]; end, p = polyshape(); if ~isempty(v), p = polyshape(v, 'KeepCollinearPoints', true); end, end
function keep = el_polykeep(a, name), o = el_polyoptions(a, {'KeepCollinearPoints'}, name); keep = isfield(o, 'KeepCollinearPoints') && el_opton(o.KeepCollinearPoints); end
function o = el_polyoptions(a, names, who)
  o = struct(); el_check(mod(numel(a), 2) == 0, who, 'options must be given as name and value pairs'); for k = 1:2:numel(a), n = find(strcmpi(a{k}, names)); el_check(isscalar(n), who, 'unknown option'); o.(names{n}) = a{k+1}; end
end
% The numbers of the points on a closed curve around all points. The curve is the boundary of the triangles of the
% Delaunay triangulation whose circle is not larger than a limit. For s = 1 the limit is the smallest one that keeps all
% points in one piece without holes, for s = 0 the result is the convex hull, and between them the limit goes through the
% radii in order. This is a choice of its own.
function [k, a] = boundary(x, varargin)
  s = 0.5; n = nargin; if n > 1 && isscalar(varargin{end}) && ~isscalar(x), s = varargin{end}; n = n - 1; end, el_check(n < 3, 'boundary', 'points in space are not supported'); if n == 2, y = varargin{1}; el_check(isnumeric(y) && numel(x) == numel(y), 'boundary', 'x and y must have the same number of points'); x = [x(:) y(:)]; end
  el_check(isnumeric(x) && isreal(x) && ismatrix(x) && size(x, 2) == 2 && all(isfinite(x(:))), 'boundary', 'the points must be real and have two coordinates'); el_check(isnumeric(s) && isreal(s) && s >= 0 && s <= 1, 'boundary', 'the shrink factor must be from 0 to 1');
  k = zeros(0, 1); a = 0; x = double(x); [u, first] = unique(x, 'rows'); if size(u, 1) < 3, return; end
  try, T = delaunay(u(:, 1), u(:, 2)); catch e, if ~strcmp(e.identifier, 'EigenKleid:delaunay:degenerate'), rethrow(e); end, return; end
  p = u(T(:, 1), :); q = u(T(:, 2), :); r = u(T(:, 3), :); l = @(v) sqrt(sum(v.^2, 2)); c = abs((q(:, 1) - p(:, 1)) .* (r(:, 2) - p(:, 2)) - (q(:, 2) - p(:, 2)) .* (r(:, 1) - p(:, 1))); R = l(q - p) .* l(r - q) .* l(p - r) ./ (2 * c); R(c == 0) = Inf;
  limits = unique(R); lo = 1; hi = numel(limits); while lo < hi, m = floor((lo + hi) / 2); if el_onepiece(T(R <= limits(m), :), size(u, 1)), hi = m; else, lo = m + 1; end, end
  j = hi + round((1 - s) * (numel(limits) - hi)); while j < numel(limits) && ~el_onepiece(T(R <= limits(j), :), size(u, 1)), j = j + 1; end, T = T(R <= limits(j), :);
  E = el_rim(T); k = zeros(size(E, 1), 1); next = zeros(size(u, 1), 1); next(E(:, 1)) = E(:, 2); k(1) = E(1, 1); for j = 2:numel(k), k(j) = next(k(j-1)); end, v = u(k, :); w = v([2:end 1], :); a = sum(v(:, 1) .* w(:, 2) - w(:, 1) .* v(:, 2)) / 2; k = first(k([1:end 1])); k = k(:);
end
% The directed edges that only one triangle has; all triangles are turned counterclockwise in advance.
function E = el_rim(T), E = [T(:, [1 2]); T(:, [2 3]); T(:, [3 1])]; [~, ~, g] = unique(sort(E, 2), 'rows'); n = accumarray(g, 1); E = E(n(g) == 1, :); end
% Whether the triangles use all points, and their rim is one simple curve.
function tf = el_onepiece(T, n)
  tf = false; if numel(unique(T)) < n, return; end, E = el_rim(T); if numel(unique(E(:, 1))) < size(E, 1), return; end, next = zeros(n, 1); next(E(:, 1)) = E(:, 2); c = 1; k = next(E(1, 1)); while k ~= E(1, 1), c = c + 1; k = next(k); end, tf = c == size(E, 1);
end
)EL";

template <typename Config>
void Lib<Config>::registerPolygon(In& in) {
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse && Config::classdef) {
    // [V, hole, region] = el_polygon(operation, V, W or a distance or points, keep the points on straight lines)
    in.addFunction(
        "el_polygon",
        [](In&, Values& a, int) -> Values {
          const auto loops = [](const Array& v) {
            std::vector<Polygons::Loop> out;
            const std::vector<double> x = v.full().template convertedTo<double>();
            const size_t n = size_t(v.rows());
            Polygons::Loop l;
            for (size_t k = 0; k <= n; ++k) {
              if (k < n && !std::isnan(x[k])) {
                l.push_back({x[k], x[n + k]});
              } else if (!l.empty()) {
                out.push_back(std::move(l));
                l.clear();
              }
            }
            return out;
          };
          const auto result = [](const Polygons& p) -> Values {
            const Eigen::Index m = Eigen::Index(p.loops.size());
            size_t n = p.loops.empty() ? 0 : p.loops.size() - 1;
            for (const auto& l : p.loops) n += l.size();
            std::vector<double> v(2 * n, std::numeric_limits<double>::quiet_NaN()), region;
            std::vector<uint8_t> hole;
            size_t at = 0;
            for (size_t k = 0; k < p.loops.size(); ++k, ++at) {
              for (const auto& x : p.loops[k]) v[at] = x[0], v[n + at] = x[1], ++at;
              hole.push_back(p.hole[k]);
              region.push_back(p.region[k] + 1);
            }
            return {Array::make(ClassId::Double, {Eigen::Index(n), 2}, std::move(v)),
                    Array::make(ClassId::Logical, {m, 1}, std::move(hole)),
                    Array::make(ClassId::Double, {m, 1}, std::move(region))};
          };
          const std::string op = text(a.at(0), "Operation");
          Polygons p;
          p.loops = loops(a.at(1));
          const double tol = Polygons::tolerance({&p.loops});
          const bool keep = O::isTrue(a.at(3));
          if (op == "simplify") return result(simplified(p.loops, keep));
          if (op == "buffer") return result(buffered(p.loops, num(a[2])));
          if (op == "nest" || op == "triangles") p.nest(tol);
          if (op == "nest") return result(p);
          if (op == "triangles") {
            const auto t = triangulated(p);
            std::vector<double> v(3 * t.size());
            for (size_t k = 0; k < t.size(); ++k)
              for (size_t j = 0; j < 3; ++j) v[j * t.size() + k] = t[k][j] + 1;
            return {Array::make(ClassId::Double, {Eigen::Index(t.size()), 3}, std::move(v))};
          }
          if (op == "inside") {
            const std::vector<double> x = a[2].full().template convertedTo<double>();
            const size_t n = x.size() / 2;
            std::vector<uint8_t> in(n);
            for (size_t k = 0; k < n; ++k) {
              pollInterrupt();
              in[k] = Polygons::contains(p.loops, {x[k], x[n + k]}, tol);
            }
            return {Array::make(ClassId::Logical, {Eigen::Index(n), 1}, std::move(in))};
          }
          const std::vector<Polygons::Loop> q = loops(a[2]);
          if (op == "overlap") return {boolean(!combined(p.loops, q, '&', false).loops.empty())};
          return result(combined(p.loops, q, op[0], keep));
        },
        true);
    in.addScriptFunctions(polygonClass);
    in.addScriptFunctions(polygonFunctions);
  }
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryPolygon_H
