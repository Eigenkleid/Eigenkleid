classdef CopyTree < matlab.mixin.Copyable
  properties, Value = 0; Kids = []; Copies = 0; end
  methods
    function o = CopyTree(v, kids), if nargin, o.Value = v; end, if nargin > 1, o.Kids = kids; end, end
  end
  methods (Access = protected)
    function c = copyElement(o)
      c = copyElement@matlab.mixin.Copyable(o); c.Copies = o.Copies + 1;
      for k = 1:numel(o.Kids), c.Kids(k) = copy(o.Kids(k)); end
    end
  end
end
