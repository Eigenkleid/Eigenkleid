function obj = StructCase(name, where)
  s = struct('where', where, 'name', 'own'); obj = class(s, 'StructCase', StructNode(name));
end
