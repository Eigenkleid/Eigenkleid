// Eigenkleid: tests of polyshape and boundary.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

// The sum of the areas of the triangles of t.
const char* const triangleArea =
    "function a = el_t(t), P = t.Points; T = t.ConnectivityList; a = 0; for j = 1:size(T, 1), v = P(T(j, :), :); a = a "
    "+ "
    "abs(det([v ones(3, 1)])) / 2; end, end";

TEST(Polygons, Construction) {
  Classes c;
  expectTrue(
      c, {
             "p = polyshape([0 0 2 2], [0 2 2 0]); isequal(p.Vertices, [0 0; 0 2; 2 2; 2 0]) && p.NumRegions == 1",
             // The first point stays, and the boundary goes clockwise.
             "p = polyshape([0 0; 2 0; 2 2; 0 2]); isequal(p.Vertices, [0 0; 0 2; 2 2; 2 0])",
             "p = polyshape([0 0; 0 1; 0 2; 2 2; 2 0]); isequal(p.Vertices, [0 0; 0 2; 2 2; 2 0])",
             "p = polyshape([0 0; 0 1; 0 2; 2 2; 2 0], 'KeepCollinearPoints', true); size(p.Vertices, 1) == 5",
             "p = polyshape([0 0; 2 2; 2 0; 0 2]); p.NumRegions == 2 && area(p) == 2 && isequal(area(p), p.area)",
             "p = polyshape({[0 0 4 4], [1 1 2 2]}, {[0 4 4 0], [1 2 2 1]}); p.NumHoles == 1 && area(p) == 15",
             "p = polyshape([0 0; 0 4; 4 4; 4 0; NaN NaN; 1 1; 1 2; 2 2; 2 1], 'Simplify', false); p.NumHoles == 1 && "
             "area(p) == 15",
             "p = polyshape(); isempty(p.Vertices) && area(p) == 0 && p.NumRegions == 0 && isscalar(p)",
             "isempty(polyshape(1:3, 2:4).Vertices) && isempty(polyshape([1 2], [1 2]).Vertices)",
         });
  EXPECT_EQ(c("polyshape([1 2 3], [1 2])"), "error Eigenkleid:polyshape:badInput");
  EXPECT_EQ(c("polyshape([0 0; 1 Inf; 1 0])"), "error Eigenkleid:polyshape:badInput");
  EXPECT_EQ(c("polyshape([0 0; 1 1; 1 0], 'Other', 1)"), "error Eigenkleid:polyshape:badInput");
}

TEST(Polygons, SetOperations) {
  Classes c;
  expectTrue(
      c,
      {
          "p = polyshape([0 0; 0 2; 2 2; 2 0]); q = polyshape([1 1; 1 3; 3 3; 3 1]); area(union(p, q)) == 7",
          "isequal(sortrows(intersect(p, q).Vertices), [1 1; 1 2; 2 1; 2 2]) && area(subtract(p, q)) == 3",
          "x = xor(p, q); area(x) == 6 && x.NumRegions == 2 && overlaps(p, q)",
          // A common edge goes, with the points on it.
          "u = union(p, polyshape([2 0; 2 2; 4 2; 4 0])); isequal(u.Vertices, [0 0; 0 2; 4 2; 4 0])",
          // Regions that share one point stay two regions, and do not overlap.
          "o = polyshape([2 2; 2 3; 3 3; 3 2]); u = union(p, o); u.NumRegions == 2 && ~overlaps(p, o)",
          "r = regions(u); numel(r) == 2 && isequal(r(2).Vertices, o.Vertices)",
          "h = subtract(polyshape([0 0; 0 9; 9 9; 9 0]), polyshape([1 1; 1 2; 2 2; 2 1])); h = subtract(h, "
          "polyshape([5 5; 5 6; 6 6; 6 5])); h.NumHoles == 2 && area(h) == 79",
          "o = holes(h); isequal(o(1).Vertices, [1 1; 1 2; 2 2; 2 1]) && isequal(o(2).Vertices, [5 5; 5 6; 6 6; 6 5])",
          "f = rmholes(h); f.NumHoles == 0 && area(f) == 81 && isequal(convhull(h), f)",
          "u = union([p polyshape([1 1; 1 3; 3 3; 3 1])]); area(u) == 7 && isequal(area([p h]), [4 79])",
          "isempty(intersect(p, polyshape([5 5; 5 6; 6 6])).Vertices) && area(union(p, polyshape())) == 4",
          "[x, y] = centroid(subtract(polyshape([0 0; 0 4; 4 4; 4 0]), polyshape([1 1; 1 2; 2 2; 2 1]))); "
          "max(abs([x y] - (32 - 1.5) / 15)) < 1e-14",
          "isequal(isinterior(h, [0 1.5 5 9 10], [0 1.5 5 4 1]), logical([1; 0; 1; 1; 0]))",
          "[x, y] = boundary(p); isequal([x y], [0 0; 0 2; 2 2; 2 0; 0 0])",
      });
}

TEST(Polygons, Buffers) {
  Classes c;
  expectTrue(
      c,
      {
          "p = polyshape([0 0; 0 2; 2 2; 2 0]); q = polybuffer(p, 1); abs(area(q) - (12 + pi)) < 0.01 && area(q) < 12 "
          "+ pi",
          "all(isinterior(q, 2 + cos(0:0.1:1.5)' * 0.99, 2 + sin(0:0.1:1.5)' * 0.99))",
          "isequal(sortrows(polybuffer(p, -0.5).Vertices), [0.5 0.5; 0.5 1.5; 1.5 0.5; 1.5 1.5])",
          "isempty(polybuffer(p, -1.5).Vertices) && isequal(polybuffer(p, 0).Vertices, p.Vertices)",
          "q = polybuffer(p, 1e-8); isequal(isinterior(q, [2 + 5e-9, 2 + 5e-8], [1 1]), [true; false])",
          "h = subtract(p, polyshape([0.5 0.5; 0.5 1; 1 1; 1 0.5])); polybuffer(h, 0.3).NumHoles == 0",
      });
  EXPECT_EQ(c("polybuffer(p, NaN)"), "error Eigenkleid:polybuffer:badInput");
}

// The areas and the points of random polygons fit each other. Corners on a grid make common edges and points.
TEST(Polygons, RandomOperations) {
  Classes c;
  c.q.in.eval(triangleArea);
  expectTrue(
      c, {"rng(5); worst = 0; same = true; for k = 1:300, a = polyshape(rand(6, 2)); b = polyshape(round(rand(5, 2) * "
          "4) / "
          "4); u = union(a, b); i = intersect(a, b); s = subtract(a, b); x = xor(a, b); worst = max([worst, "
          "abs([area(u) + "
          "area(i) - area(a) - area(b), area(s) + area(i) - area(a), area(x) - area(u) + area(i), "
          "el_t(triangulation(u)) - "
          "area(u), sum(arrayfun(@area, regions(u))) - area(u)])]); q = rand(20, 2); v = isinterior(a, q); w = "
          "isinterior(b, q); same = same && isequal(isinterior(u, q), v | w) && isequal(isinterior(i, q), v & w); end, "
          "same && worst < 1e-12"});
}

// Unions with holes that touch corners. With a fused multiply-add, the product difference of points on a line is not 0,
// and its sign must not decide on a triangle.
TEST(Polygons, TrianglesBesideTouchingHoles) {
  Classes c;
  c.q.in.eval(triangleArea);
  expectTrue(
      c,
      {
          // The only hole is joined at a corner.
          "u = polyshape([0 0; 4 0; 4 4; 0 4; NaN NaN; 0 0; 2 1; 1 2]); u.NumHoles == 1 && abs(el_t(triangulation(u)) "
          "- "
          "14.5) < 1e-13",
          "u = union(polyshape([0.053972459276773299 0.0079293702482040596; 0.65133694063851466 0.98301960686997547; "
          "0.43115183444643934 0.19420036595248702; 0.75823185775650659 0.076317668609365286; 0.192643684808044 "
          "0.1387724997648826; NaN NaN; 0.36526047972541831 0.30164494549108567; 0.14326536904932241 "
          "0.14422507908134541; 0.192643684808044 0.1387724997648826]), polyshape([0.25 0; 0 0.5; 0.083333333333333329 "
          "0.5; NaN NaN; 1 0.5; 0.083333333333333329 0.5; 0 0.75])); u.NumHoles == 3 && abs(el_t(triangulation(u)) - "
          "area(u)) < 1e-13",
          "u = union(polyshape([0.70287617114755907 0.95181303085520441; 0.79174520129671255 0.52590021625856709; "
          "0.30902835061320777 0.19082538663248028; 0.086878563365710648 0.3648963156189643; 0.41316397962592255 "
          "0.72576353986675257; 0.46680815965032829 0.56156109906077512]), polyshape([0.75 0.5; 0 0.75; 0.5 0.75; 0.75 "
          "1])); u.NumHoles == 1 && abs(el_t(triangulation(u)) - area(u)) < 1e-13",
          // Turned and moved, so that the rounding differs.
          "rng(8); worst = 0; for k = 1:300, t = 7 * rand; Q = [cos(t) sin(t); -sin(t) cos(t)]; o = 5 * rand(1, 2); u "
          "= "
          "union(polyshape(rand(6, 2) * Q + o), polyshape(round(rand(5, 2) * 4) / 4 * Q + o)); worst = max(worst, "
          "abs(el_t(triangulation(u)) - area(u))); end, worst < 1e-12",
      });
}

TEST(Polygons, BoundaryOfPoints) {
  Classes c;
  expectTrue(
      c,
      {
          "rng(1); X = rand(100, 2); [k, a] = boundary(X, 0); [h, b] = convhull(X(:, 1), X(:, 2)); abs(a - b) < 1e-12 "
          "&& isequal(unique(k), unique(h)) && k(1) == k(end) && iscolumn(k)",
          "[k, a] = boundary(X(:, 1), X(:, 2)); [~, t] = boundary(X, 1); t <= a && a <= b && isequal(k, boundary(X, "
          "0.5))",
          "p = polyshape(X(k(1:end-1), :)); abs(area(p) - a) < 1e-12 && all(isinterior(p, X))",
          "[x, y] = meshgrid(0:4); k = (x < 1.5 | y < 1.5); [~, a] = boundary(x(k), y(k), 1); a == 7.5",
          "isempty(boundary((1:4)', (1:4)')) && isempty(boundary([1 2], [1 2]))",
      });
  EXPECT_EQ(c("boundary(X, 2)"), "error Eigenkleid:boundary:badInput");
}

}  // namespace
