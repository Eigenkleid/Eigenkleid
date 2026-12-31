classdef Priv
  properties (Access = private), v = 42; end
  methods
    function r = viaPrivate(o), r = helper(o); end
  end
end
