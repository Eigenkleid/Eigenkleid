classdef Base
  properties, a = 1; end
  methods
    function o = Base(x), if nargin, o.a = x; end, end
    function r = name(o), r = 'base'; end
    function r = both(o), r = [o.name() num2str(o.a)]; end
    function o = plus(p, q), o = p; if isa(q, 'Base'), q = q.a; end, o.a = p.a + q; end
    function r = eq(p, q), r = p.a == q.a; end
    function o = uminus(o), o.a = -o.a; end
  end
end
