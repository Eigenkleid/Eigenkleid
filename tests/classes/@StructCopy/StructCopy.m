function o = StructCopy(x)
  if isa(x, 'StructCopy'), o = x; o.n = o.n + 1; return; end
  o = class(struct('n', value(x)), 'StructCopy'); o.n = value(o);
end
