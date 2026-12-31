// Eigenkleid: tests of graphs with directed and undirected edges.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

// The orders of nodes, the shapes and the distances are those of RunMat. A path is a row: the code of the package
// classix in MTEX runs over its nodes with "for".
TEST(Graph, SearchesPathsAndNeighbors) {
  Classes c;
  expectTrue(
      c,
      {
          "g = graph([1 2 4], [2 3 5]); isequal(bfsearch(g, 1), [1; 2; 3]) && isequal(dfsearch(g, 1), [1; 2; 3])",
          "isequal(findedge(g, 2, 3), 2) && findedge(g, 3, 2) == 2 && findedge(g, 1, 5) == 0",
          "t = graph([1 1 2 3], [3 2 4 5]); isequal(bfsearch(t, 1)', 1:5) && isequal(dfsearch(t, 1)', [1 2 4 3 5])",
          "g = digraph([1 1 2], [2 3 3], [2 10 1]); isequal(indegree(g), [0; 1; 2]) && isequal(outdegree(g), [2; 1; "
          "0]) && isequal(degree(g), [2; 2; 2])",
          "isequal(successors(g, 1), [2; 3]) && isequal(predecessors(g, 3), [1; 2]) && isequal(toposort(g), [1; 2; "
          "3])",
          "[p, d, e] = shortestpath(g, 1, 3); isequal(p, [1 2 3]) && d == 3 && isequal(g.Edges.Weight(e), [2; 1])",
          "isequal(shortestpath(g, 3, 1), zeros(1, 0)) && isequal(distances(g, [1 2], 3), [3; 1])",
          "[p, d] = shortestpath(g, 1, 3, 'Method', 'unweighted'); isequal(p, [1 3]) && d == 1",
          "[t, d] = shortestpathtree(g, 1, 'OutputForm', 'vector'); isequal(t, [0 1 2]) && isequal(d, [0 2 3])",
          "t = shortestpathtree(g, 1); isa(t, 'digraph') && isequal(t.Edges.EndNodes, [1 2; 2 3])",
          "isequal(full(adjacency(g)), [0 1 1; 0 0 1; 0 0 0]) && isequal(full(adjacency(g, 'weighted')), [0 2 10; 0 0 "
          "1; 0 0 0])",
          "isdag(g) && ~isdag(digraph([1 2], [2 1])) && ~isa(g, 'graph')",
          "m = digraph([1 1 2], [2 3 3], [4 1 -2]); [k, d] = nearest(m, 1, Inf); isequal(k, [3; 2]) && isequal(d, "
          "[1; 4])",
          "h = digraph([1 2 4], [2 3 3], [1 1 1], {'a', 'b', 'c', 'x'}); [k, d] = nearest(h, \"c\", Inf, 'Direction', "
          "'incoming'); isequal(k, {'b'; 'x'; 'a'}) && isequal(d, [1; 1; 2])",
          "isequal(nearest(h, 1, Inf), [2; 3]) && isequal(size(nearest(h, 1, 0)), [0 1])",
      });
  EXPECT_EQ(c("toposort(digraph([1 2], [2 1]))"), "error Eigenkleid:graph:InvalidArgument");
  EXPECT_EQ(c("distances(digraph([1 2], [2 1], [-1 -1]))"), "error Eigenkleid:graph:InvalidArgument");
  EXPECT_EQ(c("distances(graph(1, 2, -1))"), "error Eigenkleid:graph:InvalidArgument");
  EXPECT_EQ(c("bfsearch(graph(1, 2), 3)"), "error Eigenkleid:graph:InvalidArgument");
}

// JSONLab and MTEX make graphs from tables, and use the names of nodes and other variables of the edges.
TEST(Graph, TablesNamesAndMatrices) {
  Classes c;
  expectTrue(
      c,
      {
          "g = digraph({'a', 'b'}, {'b', 'c'}); isequal(g.Edges.EndNodes, {'a' 'b'; 'b' 'c'}) && isequal(g.Nodes.Name, "
          "{'a'; 'b'; 'c'})",
          "isequal(successors(g, 'a'), {'b'}) && isequal(shortestpath(g, 'a', 'c'), {'a' 'b' 'c'}) && "
          "isequal(shortestpath(g, 1, 3), [1 2 3])",
          "e = table([5; 1; 2], [9; 7; 8], 'VariableNames', {'Weight', 'Bond'}); g = digraph([1 1 2], [3 2 3], e, 5); "
          "numnodes(g) == 5 && isequal(g.Edges.Bond(findedge(g, [1 2], [2 3])), [7; 8])",
          "e = table([1 2; 2 3], 'VariableNames', {'EndNodes'}); n = table({'x'; 'y'; 'z'}, [4; 5; 6], "
          "'VariableNames', {'Name', 'Data'}); g = digraph(e, n); isequal(g.Edges.EndNodes(:, 1), {'x'; 'y'}) && "
          "isequal(g.Nodes.Data, [4; 5; 6])",
          "s = subgraph(g, {'y', 'z'}); numedges(s) == 1 && isequal(s.Nodes.Data, [5; 6])",
          "numedges(graph([1 2 2], [2 2 3], 'omitselfloops')) == 2 && numnodes(digraph(zeros(3))) == 3",
          "a = [0 2; 9 0]; isequal(full(adjacency(graph(a, 'upper'), 'weighted')), [0 2; 2 0]) && "
          "isequal(full(adjacency(graph(a, 'lower'), 'weighted')), [0 9; 9 0])",
          "g = digraph([1 2], [2 3]); isequal(size(g.Nodes), [3 0])",
          "g = graph(); numnodes(g) == 0 && isequal(size(adjacency(g)), [0 0])",
      });
}

// The value of the flow is the capacity of the cut, and no flow is lost between the two nodes.
TEST(Graph, LargestFlows) {
  Classes c;
  expectTrue(
      c, {"[v, f, a, b] = maxflow(digraph([1 1 2], [2 3 3], [2 10 1]), 1, 3); v == 11 && isequal(a, [1; 2]) && b == "
          "3 && isequal(f.Edges.Weight, [1; 10; 1])"});
  for (const char* type : {"digraph", "graph"}) {
    const std::string code =
        std::string("n = 30; rng(3); i = randi(n, 200, 1); j = randi(n, 200, 1); w = randi(20, 200, 1); u = ") +
        (std::string(type) == "graph" ? "1" : "0") + "; g = " + type +
        "(i, j, w, n); [v, f, a, b] = maxflow(g, 1, n); e = f.Edges.EndNodes; x = f.Edges.Weight; "
        "k = ismember(i, a) & ismember(j, b) | u & ismember(j, a) & ismember(i, b); "
        "q = accumarray(e(:, 1), x, [n 1]) - accumarray(e(:, 2), x, [n 1]); "
        "v > 0 && v == sum(w(k)) && q(1) == v && q(n) == -v && ~any(q(2:n-1))";
    EXPECT_EQ(c(code), "logical 1x1 1") << type;
  }
}

// Strong components against their definition: two nodes are in one component when each reaches the other.
TEST(Graph, ComponentsOfDirectedGraphs) {
  Classes c;
  expectTrue(
      c,
      {
          "g = digraph([1 2 3 4], [2 3 1 5]); [b, s] = conncomp(g); isequal(b, [1 1 1 2 3]) && isequal(s, [3 1 1])",
          "isequal(conncomp(g, 'Type', 'weak'), [1 1 1 2 2]) && isequal(conncomp(g, 'OutputForm', 'cell'), {[1 2 3], "
          "4, 5})",
          "g = digraph({'a' 'b' 'c'}, {'b' 'a' 'a'}); isequal(conncomp(g, 'OutputForm', 'cell'), {{'a' 'b'}, {'c'}})",
          "[b, s] = conncomp(digraph()); isempty(b) && isempty(s)",
          "rng(4); ok = true; for t = 1:60, n = randi(12); m = randi(3 * n); g = digraph(randi(n, m, 1), randi(n, m, "
          "1), "
          "[], n); D = isfinite(distances(g)); E = D & D'; b = conncomp(g); ok = ok && isequal(E, b' == b) && "
          "issorted(b(sort("
          "arrayfun(@(k) find(b == k, 1), 1:max(b))))); end; ok",
          "n = 50000; g = digraph([1:n-1 n], [2:n 1]); all(conncomp(g) == 1) && numel(unique(conncomp(digraph(1:n-1, "
          "2:n)))) == n",
      });
  EXPECT_EQ(c("conncomp(digraph(1, 2), 'Type', 'other')"), "error Eigenkleid:graph:InvalidArgument");
}

// The forms come from calls in CORA, the COBRA Toolbox and SBFSEM-tools; testMoieties of COBRA reads the signs.
TEST(Graph, ChangesOfEdgesAndNodes) {
  Classes c;
  expectTrue(
      c,
      {
          "g = graph([1 2], [2 3]); h = addedge(g, 3, 1); isequal(h.Edges.EndNodes, [1 2; 1 3; 2 3]) && "
          "numedges(g) == 2",
          "h = g.addedge(2, 2); numedges(h) == 3 && numnodes(h) == 3",
          "h = addedge(g, [1 5], 4); numnodes(h) == 5 && isequal(h.Edges.EndNodes, [1 2; 1 4; 2 3; 4 5])",
          "w = graph([1 2], [2 3], [5 6]); h = addedge(w, 1, 3, 9); isequal(h.Edges.Weight, [5; 9; 6])",
          "E = table([3 4; 1 4], [8; 7], {'p'; 'q'}, 'VariableNames', {'EndNodes', 'Weight', 'tag'}); d = "
          "addedge(digraph(), E); isequal(d.Edges.tag, {'q'; 'p'}) && isequal(d.Edges.Weight, [7; 8]) && numnodes(d) "
          "== 4",
          "d = addedge(d, E(1, :)); numedges(d) == 3 && isequal(d.Edges.tag, {'q'; 'p'; 'p'})",
          "n = addedge(graph({'a'}, {'b'}), 'b', 'c', []); isequal(n.Nodes.Name, {'a'; 'b'; 'c'}) && numedges(n) == 2",
          "h = rmedge(g, 1); isequal(h.Edges.EndNodes, [2 3]) && numnodes(h) == 3",
          "h = rmedge(graph([1 1 2], [2 2 3]), 2, 1); isequal(h.Edges.EndNodes, [2 3])",
          "h = addnode(g, 2); numnodes(h) == 5 && numedges(h) == 2",
          "h = addnode(graph(), table({'x'; 'y'}, [1; 2], 'VariableNames', {'Name', 'v'})); h = addnode(h, "
          "table({'z'}, 3, 'VariableNames', {'Name', 'v'})); isequal(h.Nodes.v, [1; 2; 3]) && isequal(h.Nodes.Name, "
          "{'x'; 'y'; 'z'})",
          "h = rmnode(graph([1 2 3], [2 3 4]), 2); numnodes(h) == 3 && isequal(h.Edges.EndNodes, [2 3])",
          "h = rmnode(n, 'b'); isequal(h.Nodes.Name, {'a'; 'c'}) && numedges(h) == 0",
          "h = reordernodes(digraph([1 2], [2 3]), [3 1 2]); isequal(h.Edges.EndNodes, [2 3; 3 1])",
          "isequal(full(incidence(digraph([1 2], [2 3]))), [-1 0; 1 -1; 0 1])",
          "d = digraph([1 1 2], [2 3 3]); [e, k] = outedges(d, 1); isequal(e, [1; 2]) && isequal(k, [2; 3])",
          "[e, k] = inedges(d, 3); isequal(e, [2; 3]) && isequal(k, [1; 2])",
          "isequal(flipedge(d).Edges.EndNodes, [2 1; 3 1; 3 2]) && isequal(flipedge(d, 1).Edges.EndNodes, [1 3; 2 1; "
          "2 3])",
      });
  for (const char* bad : {"rmedge(g, 3)", "rmnode(g, 4)", "addnode(n, 1)", "addedge(g, 0, 1)", "addedge(g, 1, 3, 5)",
                          "reordernodes(g, [1 2])"})
    EXPECT_EQ(c(bad), "error Eigenkleid:graph:InvalidArgument") << bad;
}

}  // namespace
