% Columns with their own subsref and subsasgn.
classdef ElCols
  properties
    vals
  end
  methods
    function o = ElCols(v)
      o.vals = v;
    end
    function b = subsref(o, s)
      b = o.vals.(s(1).subs);
      if numel(s) > 1, b = subsref(b, s(2:end)); end
    end
    function o = subsasgn(o, s, v)
      if numel(s) > 1, v = subsasgn(o.vals.(s(1).subs), s(2:end), v); end
      o.vals.(s(1).subs) = v;
    end
  end
end
