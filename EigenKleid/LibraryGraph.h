// EigenKleid: graphs with directed and undirected edges, in the math language.
// SPDX-License-Identifier: MPL-2.0
//
// The order and the shape of the results are those of RunMat where its tests show them; a path is a row, because
// packages loop over its nodes.
#ifndef EigenKleid_LibraryGraph_H
#define EigenKleid_LibraryGraph_H

namespace EigenKleid {
namespace internal {

static constexpr const char graphClasses[] = R"EL(
% What graph and digraph have in common. An undirected edge has its smaller node in From.
classdef (Abstract, Hidden) el_anygraph
  properties (SetAccess = protected, Hidden)
    From = zeros(0, 1); To = zeros(0, 1);
    Weight = [];     % one for each edge, or empty
    Count = 0; Names = {};
    EdgeData = [];   % a table with the other variables of the edges, or empty
    NodeData = [];   % the same for the nodes
  end
  properties (Dependent, SetAccess = private), Edges, Nodes, end
  methods
    function e = get.Edges(g)
      ends = [g.From g.To]; if ~isempty(g.Names), ends = reshape(g.Names(ends), size(ends)); end
      e = table(ends, 'VariableNames', {'EndNodes'});
      if ~isempty(g.Weight) || isa(g.Weight, 'double') && isequal(size(g.Weight), [0 1]), e.Weight = g.Weight; end
      if istable(g.EdgeData), e = [e g.EdgeData]; end
    end
    function n = get.Nodes(g)
      if isempty(g.Names), n = table(zeros(g.Count, 1)); n.Var1 = []; else, n = table(g.Names(:), 'VariableNames', {'Name'}); end  % one row for each node
      if istable(g.NodeData), if isempty(g.Names), n = g.NodeData; else, n = [n g.NodeData]; end, end
    end
    function n = numnodes(g), n = g.Count; end
    function n = numedges(g), n = numel(g.From); end
    function k = findnode(g, n)
      if isnumeric(n) || islogical(n), k = double(n(:)); k(k > g.Count | k < 1) = 0; else, [~, k] = ismember(cellstr(n), g.Names); k = k(:); end
    end
    % The first edge from each node of s to the node of t, 0 for none.
    function k = findedge(g, s, t)
      s = findnode(g, s); t = findnode(g, t); if isscalar(s), s = repmat(s, size(t)); end, if isscalar(t), t = repmat(t, size(s)); end
      el_graphcheck(numel(s) == numel(t), 'findedge', 'the end nodes must have the same size');
      if ~el_directed(g), [s, t] = deal(min(s, t), max(s, t)); end, [~, k] = ismember([s t], [g.From g.To], 'rows');
    end
    % The weights are used with 'weighted' or with one value for each edge.
    function A = adjacency(g, w)
      v = ones(size(g.From));
      if nargin > 1
        if ischar(w) || isstring(w), el_check(~isempty(g.Weight), 'adjacency', 'the graph has no weights'); v = g.Weight; else, v = w(:); end
      end
      i = g.From; j = g.To; if ~el_directed(g), o = i ~= j; [i, j, v] = deal([i; j(o)], [j; i(o)], [v; v(o)]); end
      A = sparse(i, j, v, g.Count, g.Count);
    end
    % Edges and nodes are added and removed as packages call it. The numbers of the nodes move up when nodes are removed.
    function g = addedge(g, s, t, w)
      data = []; if nargin < 4, w = []; end
      if istable(s)
        el_graphcheck(nargin == 2, 'addedge', 'too many inputs'); E = s.EndNodes; v = s.Properties.VariableNames; if any(strcmp(v, 'Weight')), w = s.Weight; end
        data = s(:, setdiff(v, {'EndNodes', 'Weight'}, 'stable')); s = E(:, 1); t = E(:, 2);
      end
      if ischar(s) || isstring(s), s = cellstr(s); end, if ischar(t) || isstring(t), t = cellstr(t); end
      if iscell(s), new = setdiff([s(:); t(:)], g.Names, 'stable'); if ~isempty(new), g = addnode(g, new); end, s = findnode(g, s); t = findnode(g, t); end
      s = double(s(:)); t = double(t(:)); if isscalar(s), s = repmat(s, size(t)); end, if isscalar(t), t = repmat(t, size(s)); end
      el_graphcheck(numel(s) == numel(t) && all([s; t] >= 1 & [s; t] == floor([s; t])), 'addedge', 'the end nodes must be positive integers and have the same size');
      m = numel(g.From); n = numel(s); if n == 0, return; end, high = max([s; t]); if high > g.Count, g = addnode(g, high - g.Count); end
      if ~isempty(w), w = double(w(:)); if isscalar(w), w = repmat(w, n, 1); end, el_graphcheck(numel(w) == n, 'addedge', 'one weight for each edge is needed'); end
      if isempty(g.Weight) && ~isempty(w), el_graphcheck(m == 0, 'addedge', 'the graph has edges without weights'); g.Weight = w; elseif ~isempty(g.Weight), if isempty(w), w = ones(n, 1); end, g.Weight = [g.Weight; w]; end
      g.EdgeData = el_morerows('addedge', g.EdgeData, m, data, n); if ~el_directed(g), [s, t] = deal(min(s, t), max(s, t)); end
      g.From = [g.From; s]; g.To = [g.To; t]; g = el_sorted(g);
    end
    % rmedge(g, numbers of edges) or rmedge(g, s, t), which removes each edge between the nodes.
    function g = rmedge(g, s, t)
      m = numel(g.From); keep = true(m, 1);
      if nargin < 3, el_graphcheck(islogical(s) || all(s(:) >= 1 & s(:) <= m & s(:) == floor(s(:))), 'rmedge', 'an edge is not in the graph'); keep(s) = false;
      else
        s = el_nodes(g, s, 'rmedge'); t = el_nodes(g, t, 'rmedge'); if isscalar(s), s = repmat(s, size(t)); end, if isscalar(t), t = repmat(t, size(s)); end
        if ~el_directed(g), [s, t] = deal(min(s, t), max(s, t)); end, if m, keep = ~ismember([g.From g.To], [s(:) t(:)], 'rows'); end
      end
      g = el_edges(g, keep);
    end
    % addnode(g, number of nodes), or their names, or a table of them.
    function g = addnode(g, n)
      data = []; names = {};
      if istable(n)
        v = n.Properties.VariableNames; k = strcmp(v, 'Name'); if any(k), names = cellstr(n.Name); end, data = n(:, v(~k)); n = height(n);
      elseif isnumeric(n), el_graphcheck(isscalar(n) && n >= 0 && n == floor(n), 'addnode', 'the number of nodes must be a nonnegative integer'); n = double(n);
      else, names = cellstr(n); n = numel(names); end
      el_graphcheck(n == 0 || g.Count == 0 || isempty(names) == isempty(g.Names), 'addnode', 'all nodes need names, or none');
      names = [g.Names, reshape(names, 1, [])]; el_graphcheck(numel(unique(names)) == numel(names), 'addnode', 'the names of the nodes must differ');
      g.NodeData = el_morerows('addnode', g.NodeData, g.Count, data, n); g.Names = names; g.Count = g.Count + n;
    end
    function g = rmnode(g, k), if islogical(k), k = find(k); end, keep = true(g.Count, 1); keep(el_nodes(g, k, 'rmnode')) = false; g = el_part(g, find(keep)); end
    function g = reordernodes(g, p), p = el_nodes(g, p, 'reordernodes'); el_graphcheck(isequal(sort(p(:)), (1:g.Count).'), 'reordernodes', 'each node is needed once'); g = el_part(g, p); end
    % One column for each edge, with -1 for its first node and 1 for its second. A loop gives zeros.
    function A = incidence(g), m = numel(g.From); A = sparse([g.From; g.To], [1:m, 1:m].', [-ones(m, 1); ones(m, 1)], g.Count, m); end
    function k = bfsearch(g, s), k = el_named(g, s, el_search(g.From, g.To, g.Count, el_node(g, s, 'bfsearch'), el_directed(g), false)); end
    function k = dfsearch(g, s), k = el_named(g, s, el_search(g.From, g.To, g.Count, el_node(g, s, 'dfsearch'), el_directed(g), true)); end
    function D = distances(g, s, t, varargin)
      if nargin < 2, s = 1:g.Count; end
      if nargin > 2 && (ischar(t) || isstring(t)) && strcmpi(t, 'Method'), varargin = [{t} varargin]; k = 1:g.Count; elseif nargin > 2, k = el_nodes(g, t, 'distances'); else, k = 1:g.Count; end
      s = el_nodes(g, s, 'distances'); w = el_weights(g, el_method('distances', varargin)); D = zeros(numel(s), g.Count);
      for j = 1:numel(s), D(j, :) = el_paths(g.From, g.To, w, g.Count, s(j), el_directed(g)); end, D = D(:, k);
    end
    function [path, d, edges] = shortestpath(g, from, to, varargin)
      s = el_node(g, from, 'shortestpath'); t = el_node(g, to, 'shortestpath');
      [D, e] = el_paths(g.From, g.To, el_weights(g, el_method('shortestpath', varargin)), g.Count, s, el_directed(g));
      d = D(t); path = zeros(1, 0); edges = path; if isinf(d), return; end, path = t;
      while path(1) ~= s, k = e(path(1)); edges = [k edges]; path = [g.From(k) + g.To(k) - path(1), path]; end, path = el_named(g, from, path);
    end
    % The tree of the shortest paths from one node, as a digraph or as the vector of the previous nodes.
    function [tree, d] = shortestpathtree(g, from, varargin)
      form = 'tree'; k = 1; while k < numel(varargin), if strcmpi(varargin{k}, 'OutputForm'), form = lower(char(varargin{k+1})); varargin(k:k+1) = []; else, k = k + 2; end, end
      el_graphcheck(any(strcmp(form, {'tree', 'vector'})), 'shortestpathtree', 'the output form must be tree or vector');
      s = el_node(g, from, 'shortestpathtree'); w = el_weights(g, el_method('shortestpathtree', varargin)); [d, e] = el_paths(g.From, g.To, w, g.Count, s, el_directed(g));
      tree = NaN(1, g.Count); tree(s) = 0; k = find(e); tree(k) = g.From(e(k)).' + g.To(e(k)).' - k;
      if strcmp(form, 'tree'), v = []; if ~isempty(g.Weight), v = g.Weight(e(k)); end, up = tree(k); if isempty(g.Names), n = g.Count; else, n = g.Names; end, tree = digraph(up(:), k(:), v, n); end
    end
    % The other nodes up to a distance, the nearest first; nodes with the same distance in the order of their numbers.
    function [k, d] = nearest(g, from, r, varargin)
      s = el_node(g, from, 'nearest'); el_graphcheck(isnumeric(r) && isscalar(r) && isreal(r) && ~isnan(r), 'nearest', 'the distance must be a real number');
      a = g.From; b = g.To; m = 1; two = ~el_directed(g);
      while m < numel(varargin)
        if ~strcmpi(varargin{m}, 'Direction'), m = m + 2; continue; end
        el_graphcheck(~two && any(strcmpi(varargin{m+1}, {'incoming', 'outgoing'})), 'nearest', 'the direction must be incoming or outgoing, for a digraph'); if strcmpi(varargin{m+1}, 'incoming'), [a, b] = deal(b, a); end, varargin(m:m+1) = [];
      end
      D = el_paths(a, b, el_weights(g, el_method('nearest', varargin)), g.Count, s, ~two); D(s) = NaN; k = find(D <= r & D < Inf); [d, p] = sort(D(k)); d = d(:); k = el_named(g, from, reshape(k(p), [], 1));
    end
    % The largest flow, the graph of the flows, and the nodes on the two sides of the smallest cut.
    function [v, flow, cs, ct] = maxflow(g, s, t, method)
      from = s; s = el_node(g, s, 'maxflow'); t = el_node(g, t, 'maxflow'); el_graphcheck(s ~= t, 'maxflow', 'the two nodes must differ');
      if nargin > 3, el_graphcheck(any(strcmpi(method, {'searchtrees', 'augmentpath', 'pushrelabel'})), 'maxflow', 'unknown method'); end
      [v, f, side] = el_maxflow(g.From, g.To, el_weights(g, 'auto'), g.Count, s, t, el_directed(g));
      k = f ~= 0; flip = f < 0; a = g.From; b = g.To; [a(flip), b(flip)] = deal(g.To(flip), g.From(flip)); if isempty(g.Names), n = g.Count; else, n = g.Names; end
      flow = digraph(a(k), b(k), abs(f(k)), n); cs = el_named(g, from, find(side)); ct = el_named(g, from, find(~side));
    end
  end
  methods (Hidden)
    % The number of one node, and the numbers of nodes; other values are an error.
    function k = el_node(g, n, name), k = el_nodes(g, n, name); el_graphcheck(isscalar(k), name, 'one node is needed'); end
    function k = el_nodes(g, n, name)
      k = findnode(g, n); el_graphcheck(all(k >= 1 & k == floor(k)), name, 'a node is not in the graph');
    end
    % Names instead of numbers when the caller gave a name.
    function k = el_named(g, given, k), if ~isnumeric(given), k = reshape(g.Names(k), size(k)); end, end
    function w = el_weights(g, method)
      w = g.Weight; if isempty(w) || strcmp(method, 'unweighted'), w = ones(size(g.From)); return; end, low = any(w < 0);
      el_graphcheck(~low || el_directed(g) && ~strcmp(method, 'positive'), method, 'negative weights need a digraph and another method'); el_graphcheck(~strcmp(method, 'mixed') || el_directed(g), method, 'this method needs a digraph');
    end
    function g = el_edges(g, keep), g.From = g.From(keep); g.To = g.To(keep); if ~isempty(g.Weight), g.Weight = g.Weight(keep); end, if istable(g.EdgeData), g.EdgeData = g.EdgeData(keep, :); end, end
    function g = el_sorted(g), [E, p] = sortrows([g.From g.To]); g = el_edges(g, p); g.From = E(:, 1); g.To = E(:, 2); end
    function h = el_part(g, k)
      if islogical(k), k = find(k); end, k = findnode(g, k); el_check(all(k >= 1 & k <= g.Count) && numel(unique(k)) == numel(k), 'subgraph', 'invalid nodes');
      q = zeros(g.Count, 1); q(k) = 1:numel(k); h = el_edges(g, q(g.From) > 0 & q(g.To) > 0); a = q(h.From); b = q(h.To); if ~el_directed(g), [a, b] = deal(min(a, b), max(a, b)); end
      [E, p] = sortrows([a(:) b(:)]); h = el_edges(h, p); h.From = E(:, 1); h.To = E(:, 2); h.Count = numel(k); if ~isempty(g.Names), h.Names = g.Names(k); end, if istable(g.NodeData), h.NodeData = g.NodeData(k, :); end
    end
    function g = el_fill(g, name, a)
      % With a matrix: (A), (A, names or a table of the nodes); with edges: (s, t), then weights or a table of the
      % edges, then names, a table of the nodes or their number; or a table of the edges and one of the nodes.
      directed = el_directed(g); part = ''; loops = true; text = @(q) ischar(q) || isstring(q) && isscalar(q);
      while numel(a) > 1 && text(a{end}) && any(strcmpi(a{end}, {'upper', 'lower', 'omitselfloops'})) && ~(numel(a) == 2 && text(a{1}))
        if strcmpi(a{end}, 'omitselfloops'), loops = false; else, el_graphcheck(~directed, name, 'the triangle is an option of graph'); part = lower(char(a{end})); end, a(end) = [];
      end
      if isempty(a), return; end, el_graphcheck(numel(a) < 5, name, 'too many inputs'); w = []; more = []; nodes = {};
      if istable(a{1})
        el_graphcheck(numel(a) < 3, name, 'too many inputs'); nodes = a(2:end); more = a{1}; E = more.EndNodes; s = E(:, 1); t = E(:, 2);
      elseif numel(a) == 1 || numel(a) == 2 && ~iscell(a{1}) && ~text(a{1}) && (iscell(a{2}) || isstring(a{2}) || istable(a{2}))
        A = a{1}; el_check((isnumeric(A) || islogical(A)) && ismatrix(A) && size(A, 1) == size(A, 2), name, 'the adjacency matrix must be square and numeric');
        if ~directed, if strcmp(part, 'lower'), A = A.'; end, if isempty(part), el_check(issymmetric(double(A)), name, 'the adjacency matrix must be symmetric'); end, A = triu(A); end
        if directed, [t, s, v] = find(A.'); else, [s, t, v] = find(A); end, if ~islogical(A), w = double(v(:)); end, nodes = a(2:end); g.Count = size(A, 1); if isempty(nodes), nodes = {g.Count}; end
      else
        s = a{1}; t = a{2}; if numel(a) > 2, if istable(a{3}), more = a{3}; else, w = a{3}; end, end, nodes = a(4:end);
      end
      if istable(more)
        v = setdiff(more.Properties.VariableNames, {'EndNodes', 'Weight'}, 'stable'); if any(strcmp(more.Properties.VariableNames, 'Weight')), w = more.Weight; end, if isempty(v), more = []; else, more = more(:, v); end
      end
      count = 0;
      if ~isempty(nodes)
        n = nodes{1};
        if istable(n)
          count = height(n); v = n.Properties.VariableNames; k = strcmp(v, 'Name'); if any(k), g.Names = reshape(cellstr(n.Name), 1, []); end, if any(~k), g.NodeData = n(:, v(~k)); end
        elseif isnumeric(n), el_check(isscalar(n), name, 'the number of nodes must be a scalar'); count = double(n);
        else, g.Names = reshape(cellstr(n), 1, []); count = numel(g.Names); end
        el_graphcheck(numel(unique(g.Names)) == numel(g.Names), name, 'the names of the nodes must differ');
      end
      if ischar(s), s = cellstr(s); end, if ischar(t), t = cellstr(t); end
      if iscell(s) || isstring(s)
        s = cellstr(s); t = cellstr(t); if isempty(g.Names), g.Names = unique([s(:); t(:)]).'; count = numel(g.Names); end
        [~, s] = ismember(s, g.Names); [~, t] = ismember(t, g.Names); el_check(all([s(:); t(:)]), name, 'an edge has a node that is not in the names');
      end
      s = double(s(:)); t = double(t(:)); if isscalar(s), s = repmat(s, size(t)); end, if isscalar(t), t = repmat(t, size(s)); end
      el_check(numel(s) == numel(t), name, 'the end nodes must have the same size'); el_check(all([s; t] >= 1 & [s; t] == floor([s; t])), name, 'the node numbers must be positive integers');
      high = max([0; s; t]); el_check(isempty(nodes) || istable(nodes{1}) && isempty(nodes{1}) || count >= high, name, 'the number of nodes is too small'); g.Count = max([count, high, g.Count]); el_check(~istable(g.NodeData) || height(g.NodeData) == g.Count, name, 'the table of the nodes must have one row for each node');
      if ~isempty(w), w = double(w(:)); if isscalar(w), w = repmat(w, size(s)); end, el_check(numel(w) == numel(s), name, 'one weight for each edge is needed'); end
      if ~loops, k = s ~= t; s = s(k); t = t(k); if ~isempty(w), w = w(k); end, if istable(more), more = more(k, :); end, end
      if directed, E = [s t]; else, E = [min(s, t), max(s, t)]; end, [E, p] = sortrows(E); g.From = E(:, 1); g.To = E(:, 2); if ~isempty(w), g.Weight = w(p); end, if istable(more), g.EdgeData = more(p, :); end
    end
  end
end
classdef graph < el_anygraph
  methods
    function g = graph(varargin), g = el_fill(g, 'graph', varargin); end
    function [b, s] = conncomp(g, varargin)
      [~, b, s] = el_forest(g.From, g.To, g.Count);
      if numel(varargin) == 2 && strcmpi(varargin{1}, 'OutputForm') && strcmpi(varargin{2}, 'cell'), b = el_components(b, numel(s), g.Names); end
    end
    function d = degree(g, n), d = accumarray([g.From; g.To], 1, [g.Count 1]); if nargin > 1, d = d(el_nodes(g, n, 'degree')); end, end
    function k = neighbors(g, n), m = el_node(g, n, 'neighbors'); k = el_named(g, n, unique([g.To(g.From == m); g.From(g.To == m)])); end
    function L = laplacian(g), el_check(all(g.From ~= g.To), 'laplacian', 'self-loops are not supported'); A = adjacency(g); L = diag(sum(A, 2)) - A; end
    function h = subgraph(g, k), h = el_part(g, k); end
    function [t, up] = minspantree(g, varargin)
      type = 'tree'; root = 1;
      for k = 1:2:numel(varargin), switch lower(char(varargin{k})), case 'type', type = lower(char(varargin{k+1})); case 'root', root = el_node(g, varargin{k+1}, 'minspantree'); case 'method', otherwise, error('EigenKleid:minspantree:badOption', 'minspantree: unknown option'); end, end
      w = g.Weight; if isempty(w), w = ones(size(g.From)); end, [~, p] = sort(w); [in, b] = el_forest(g.From(p), g.To(p), g.Count); keep = false(size(w)); keep(p) = in; b = b(:); if strcmp(type, 'tree') && g.Count, keep = keep & b(g.From) == b(root); end, t = el_edges(g, keep);
      if nargout > 1, [~, e] = el_paths(t.From, t.To, ones(size(t.From)), g.Count, root); up = NaN(1, g.Count); up(root) = 0; k = find(e); up(k) = t.From(e(k))' + t.To(e(k))' - k; end
    end
  end
  methods (Hidden), function tf = el_directed(g), tf = false; end, end
end
classdef digraph < el_anygraph
  methods
    function g = digraph(varargin), g = el_fill(g, 'digraph', varargin); end
    function d = indegree(g, n), d = accumarray(g.To, 1, [g.Count 1]); if nargin > 1, d = d(el_nodes(g, n, 'indegree')); end, end
    function d = outdegree(g, n), d = accumarray(g.From, 1, [g.Count 1]); if nargin > 1, d = d(el_nodes(g, n, 'outdegree')); end, end
    function d = degree(g, varargin), d = indegree(g, varargin{:}) + outdegree(g, varargin{:}); end
    % The edges that leave or reach a node, and the nodes at their other ends.
    function [e, k] = outedges(g, n), e = find(g.From == el_node(g, n, 'outedges')); k = el_named(g, n, g.To(e)); end
    function [e, k] = inedges(g, n), e = find(g.To == el_node(g, n, 'inedges')); k = el_named(g, n, g.From(e)); end
    function g = flipedge(g, k), if nargin < 2, k = 1:numel(g.From); end, [g.From(k), g.To(k)] = deal(g.To(k), g.From(k)); g = el_sorted(g); end
    function k = successors(g, n), k = el_named(g, n, unique(g.To(g.From == el_node(g, n, 'successors')))); end
    function k = predecessors(g, n), k = el_named(g, n, unique(g.From(g.To == el_node(g, n, 'predecessors')))); end
    function h = subgraph(g, k), h = el_part(g, k); end
    % An order in which every edge goes forward; the smallest free node is next.
    function k = toposort(g)
      [k, ok] = el_toposort(g.From, g.To, g.Count); el_graphcheck(ok, 'toposort', 'the graph has a cycle');
    end
    % The nodes of a strong component reach each other; a weak component does not regard the directions.
    function [b, s] = conncomp(g, varargin)
      o = el_optstruct(varargin, 'conncomp', {'Type', 'OutputForm'}, struct('Type', 'strong', 'OutputForm', 'vector')); el_graphcheck(any(strcmpi(o.Type, {'strong', 'weak'})) && any(strcmpi(o.OutputForm, {'vector', 'cell'})), 'conncomp', 'the type must be strong or weak, and the output form vector or cell');
      if strcmpi(o.Type, 'weak'), [~, b] = el_forest(g.From, g.To, g.Count); else, b = el_strong(g.From, g.To, g.Count); end, s = accumarray(b(:), 1, [max([b 0]) 1]).'; if strcmpi(o.OutputForm, 'cell'), b = el_components(b, numel(s), g.Names); end
    end
    function tf = isdag(g), [~, tf] = el_toposort(g.From, g.To, g.Count); end
  end
  methods (Hidden), function tf = el_directed(g), tf = true; end, end
end
function el_graphcheck(ok, name, text), if ~ok, error('EigenKleid:graph:InvalidArgument', '%s: %s', name, text); end, end
% The rows of two tables with the data of nodes or edges, which need the same variables; m and n are their numbers of rows.
function d = el_morerows(name, a, m, b, n)
  if istable(b) && width(b) == 0, b = []; end, d = a; if n == 0 || ~istable(a) && ~istable(b), return; end, if m == 0 && (istable(b) || width(a) == 0), d = b; return; end
  el_graphcheck(istable(a) && istable(b) && isempty(setxor(a.Properties.VariableNames, b.Properties.VariableNames)), name, 'the new rows need the same variables as the present ones');
  d = [a; b(:, a.Properties.VariableNames)];
end
function m = el_method(name, a)
  m = 'auto'; el_graphcheck(mod(numel(a), 2) == 0, name, 'an option needs a value');
  for k = 1:2:numel(a), el_graphcheck(strcmpi(a{k}, 'Method'), name, 'unknown option'); m = lower(char(a{k+1})); el_graphcheck(any(strcmp(m, {'auto', 'unweighted', 'positive', 'mixed', 'acyclic'})), name, 'unknown method'); end
end
function c = el_components(b, n, names)
  c = arrayfun(@(k) find(b == k), 1:n, 'UniformOutput', false); if ~isempty(names), c = cellfun(@(k) names(k), c, 'UniformOutput', false); end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryGraph_H
