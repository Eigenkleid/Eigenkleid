classdef (Abstract) Shape < matlab.mixin.Copyable
  properties (Abstract), sides, end
  properties, tag = 'none'; end
  methods (Abstract)
    r = area(obj)
  end
  methods
    function r = describe(obj), r = sprintf('%d sides, area %g', obj.sides, obj.area()); end
  end
end
