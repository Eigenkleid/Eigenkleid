classdef Square < Shape
  properties, sides = 4; w = 1; end
  methods
    function [obj, n] = Square(w), if nargin, obj.w = w; end, n = nargin; end
    function r = area(obj), r = obj.w ^ 2; end
    function n = names(obj, x), n = {inputname(1), inputname(2)}; end
  end
end
