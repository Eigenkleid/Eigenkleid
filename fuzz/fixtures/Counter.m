classdef Counter < handle
  properties
    Count = 0
  end
  properties (Dependent)
    Double
  end
  events
    Changed
  end
  methods
    function c = Counter(n)
      if nargin, c.Count = n; end
    end
    function add(c, n)
      c.Count = c.Count + n;
      notify(c, 'Changed');
    end
    function d = get.Double(c)
      d = 2 * c.Count;
    end
    function delete(c)
      c.Count = -1;
    end
  end
  methods (Static)
    function c = ten()
      c = Counter(10);
    end
  end
end
