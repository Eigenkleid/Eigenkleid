classdef InputNames
  properties, names = {}; end
  methods
    function o = InputNames(varargin), for k = 1:nargin, o.names{k} = inputname(k); end, end
  end
end
