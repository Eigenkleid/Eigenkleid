classdef PrivA
  properties (Access = private), a = 1; end
  methods
    function r = superA(o), r = o.a; end
    function o = setSuperA(o, v), o.a(2) = v; end
  end
end
