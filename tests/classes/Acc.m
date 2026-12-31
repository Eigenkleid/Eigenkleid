classdef Acc < handle
  properties
    total = 0
    data (1,:) double {mustBeNonnegative} = [1 2 3]
  end
  properties (SetAccess = private), log = {}; end
  properties (Access = private), secret = 42; end
  properties (Dependent), twice, end
  properties (Constant), K = helper(3); end
  events, Changed, end
  methods
    function obj = Acc(t)
      if nargin > 0, obj.total = t; end
    end
    function add(obj, x)
      obj.total = obj.total + x; obj.log{end+1} = x; notify(obj, 'Changed');
    end
    function r = get.twice(obj), r = 2 * obj.total; end
    function set.twice(obj, v), obj.total = v / 2; end
    function r = peek(obj), r = obj.secret; end
    function delete(obj), fprintf('bye %g\n', obj.total); end
  end
  methods (Static)
    function r = make(n), r = Acc(n * Acc.K); end
  end
end
function y = helper(x), y = x + 1; end
