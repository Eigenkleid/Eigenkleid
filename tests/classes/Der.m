classdef Der < Base
  properties, b = 5; end
  methods
    function o = Der(x, y), o@Base(x); o.b = y; end
    function r = name(o), r = ['der+' name@Base(o)]; end
  end
end
