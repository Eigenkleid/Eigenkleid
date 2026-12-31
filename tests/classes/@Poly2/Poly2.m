classdef Poly2
  properties, c = 0; end
  methods
    function p = Poly2(c), p.c = c; end
    function n = numel(p), n = 1; end
    function varargout = subsref(p, s)
      if strcmp(s(1).type, '()'), varargout{1} = polyval(p.c, s(1).subs{1}); if numel(s) > 1, varargout{1} = subsref(varargout{1}, s(2:end)); end
      else, [varargout{1:max(nargout,1)}] = builtin('subsref', p, s); end
    end
    function p = subsasgn(p, s, v)
      if strcmp(s(1).type, '{}'), p.c(s(1).subs{1}) = v; else, p = builtin('subsasgn', p, s, v); end
    end
    function n = size(p, varargin), n = [7 9]; end
    function r = end(p, k, n), r = 100 * k + n; end
  end
end
