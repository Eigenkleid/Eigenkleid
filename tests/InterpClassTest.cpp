// Interpreter<Config>: classes, where the corpus cannot check them.
// SPDX-License-Identifier: MPL-2.0
#include <filesystem>
#include <fstream>

#include "InterpTest.h"

namespace {

// An array of objects grows in place, but not in the other arrays that share its data; new elements between are made by
// the class.
TEST(Interp, ObjectArraysGrow) {
  Interp in;
  in.eval(
      "classdef Val\n  properties, x = 4; end\n  methods, function o = Val(x), if nargin, o.x = x; end, end, end\nend\n"
      "classdef Han < handle\n  properties, x = 4; end\n  methods, function o = Han(x), if nargin, o.x = x; end, end, "
      "end\nend\n");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(in.eval(code)), "logical 1x1 1") << code; };
  for (const std::string c : {"Val", "Han"}) {
    yes("a = " + c + "(1); a(4) = " + c + "(2); isequal([a.x], [1 4 4 2]) && isequal(size(a), [1 4])");
    yes("b = a; a(end + 1) = " + c +
        "(7); a(7).x = 8; isequal([a.x], [1 4 4 2 7 4 8]) && numel(b) == 4 && "
        "isequal([b.x], [1 4 4 2])");
    yes("a(3, 2) = " + c +
        "(9); isequal(size(a), [3 7]) && isequal([a(1, :).x], [1 4 4 2 7 4 8]) && a(3, 2).x == 9 && "
        "a(2, 5).x == 4");
    yes("e = " + c + ".empty; f = e; for k = 1:5, e(end + 1) = " + c + "(k); end, isequal([e.x], 1:5) && isempty(f)");
    yes("v = e(1:2)'; v(3) = e(5); v(4) = v(1); isequal(size(v), [4 1]) && isequal([v.x], [1 2 5 1])");
    yes("s.f = e; t = s; s.f(8).x = 3; isequal([s.f.x], [1:5 4 4 3]) && numel(t.f) == 5");
  }
  // New elements of a handle class are different objects.
  yes("h = Han(1); h(4) = Han(2); h(2).x = 5; isequal([h.x], [1 5 4 2])");
}

// A handle to a method of a variable finds the object when it is called. Only handles do that, as in GNU Octave.
TEST(Interp, HandleOfLaterObject) {
  Interp in;
  in.eval(
      "classdef Late\n  properties, v = 3; end\n  methods, function r = add(o, x), r = o.v + x; end, end\n"
      "  methods (Static), function r = twice(x), r = 2 * x; end, end\nend\n");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(in.eval(code)), "logical 1x1 1") << code; };
  yes("f = @o.add; g = @o.twice; h = str2func('o.add'); o = Late(); f(4) == 7 && g(4) == 8 && h(1) == 4");
  yes("o.v = 10; f(4) == 14");
  yes("try, feval('o.add', 4); r = false; catch e, r = strcmp(e.identifier, 'Eigenkleid:UndefinedFunction'); end; r");
  yes("o = 5; try, f(4); r = false; catch e, r = strcmp(e.identifier, 'Eigenkleid:UndefinedFunction'); end; r");
}

// numArgumentsFromSubscript gives the number of values of x{...} and x.f, but not of x(...), and not of [a, b] = x.f.
TEST(Interp, NumArgumentsFromSubscript) {
  Interp in;
  in.eval(
      "classdef Two\n  methods\n    function varargout = subsref(o, s), varargout = cell(1, max(nargout, 1)); "
      "varargout(:) = {nargout}; end\n    function n = numArgumentsFromSubscript(o, s, c), n = 2; end\n  end\nend\n");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(in.eval(code)), "logical 1x1 1") << code; };
  yes("o = Two(); isequal([o{1:10}], [2 2]) && isequal([o.a], [2 2]) && isequal([o(1).a], [2 2])");
  yes("isequal(o(1:3), 1) && isequal([o{1}.a(1:3)], 1)");
  yes("[a, b, c] = o(1); [d, e, f] = o.a; isequal([a b c d e f], 3 * ones(1, 6))");
}

// Arrays whose elements have different classes with a common superclass that allows it.
TEST(Interp, MixedObjectArrays) {
  Interp in;
  in.eval(R"(
classdef (Abstract) Part < matlab.mixin.Heterogeneous
  properties, Name = 'none'; end
  methods
    function s = label(o), s = ['part ' o.Name]; end
    function n = count(o), n = numel(o); end
  end
end
classdef Bolt < Part
  properties, Size = 3; end
  methods
    function o = Bolt(n), if nargin, o.Name = n; end, end
    function s = label(o), s = ['bolt ' o.Name]; end
  end
end
classdef LongBolt < Bolt
end
classdef Extra
  properties, first = 0; end
end
classdef Nut < Extra & Part
  properties, Width = 5; end
  methods, function o = Nut(n), if nargin, o.Name = n; end, end, end
end
classdef Alone < matlab.mixin.Heterogeneous
  properties, x = 1; end
end
classdef AloneToo < Alone
end
classdef Common < matlab.mixin.Heterogeneous
  properties, x = 1; end
end
classdef CommonToo < Common
end
classdef Plain
  properties, x = 1; end
end
classdef Other
  properties, x = 1; end
end
classdef HPart < handle & matlab.mixin.Heterogeneous
  properties, x = 1; end
end
classdef HOne < HPart
end
classdef HTwo < HPart
  properties, y = 2; end
end
)");
  const auto r = [&](const std::string& code) {
    try {
      return interp::repr(in.eval(code));
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  };
  const auto yes = [&](const std::string& code) { EXPECT_EQ(r(code), "logical 1x1 1") << code; };
  yes("p = [Bolt('a'); Nut('b'); LongBolt('c')]; strcmp(class(p), 'Part') && isequal(size(p), [3 1])");
  yes("strcmp(class(p(1)), 'Bolt') && strcmp(class(p(2)), 'Nut') && strcmp(class(p([2 2])), 'Nut')");
  yes("strcmp(class(p([1 3])), 'Bolt') && strcmp(class([Bolt, LongBolt]), 'Bolt')");
  yes("isa(p, 'Part') && ~isa(p, 'Bolt') && isa(p([1 3]), 'Bolt') && isa(p, 'matlab.mixin.Heterogeneous')");
  yes("isobject(p) && numel(p) == 3 && isequal({p.Name}, {'a', 'b', 'c'}) && p(2).Width == 5 && p(3).Size == 3");
  // The method of the common class gets the array; the class of one element gives its own.
  yes("p.count() == 3 && strcmp(p(1).label(), 'bolt a') && strcmp(label(p(2)), 'part b')");
  EXPECT_EQ(r("p.Width"), "error Eigenkleid:noSuchMethodOrField");
  // Assignment, growth and erasing change the class with the elements.
  yes("q = p; q(2) = Bolt('d'); strcmp(class(q), 'Bolt') && strcmp(class(p), 'Part') && strcmp(q(2).Name, 'd')");
  yes("q = Bolt('a'); q(2) = Nut('b'); q(end + 1) = Bolt('c'); q(2).Width = 7; "
      "strcmp(class(q), 'Part') && q(2).Width == 7 && numel(q) == 3");
  yes("q(2) = []; strcmp(class(q), 'Bolt') && isequal({q.Name}, {'a', 'c'})");
  yes("q = [q, p.']; isequal(size(q), [1 5]) && isequal(size([p, p]), [3 2]) && strcmp(class(cat(1, q, q)), 'Part')");
  // Loops, copies by functions, and comparison keep the class of each element.
  yes("s = ''; for k = p.', s = [s class(k) ' ']; end, strcmp(s, 'Bolt Nut LongBolt ') && isequal(p, p([1 2 3])) && "
      "~isequal(p, p([2 1 3])) && strcmp(class(repmat(p, 1, 2)), 'Part') && strcmp(class(p.'), 'Part')");
  yes("contains(evalc('p'), 'Part array with properties')");
  // A gap gets objects of the common class, which cannot be abstract. The variable keeps its value then.
  yes("q = AloneToo; q(3) = Alone; isequal(size(q), [1 3]) && strcmp(class(q(2)), 'Alone') && "
      "strcmp(class(q(1)), 'AloneToo')");
  EXPECT_EQ(r("q = Bolt; q(3) = Nut;"), "error Eigenkleid:class:abstract");
  yes("strcmp(class(q), 'Bolt') && isscalar(q)");
  yes("q = Part.empty(0, 1); strcmp(class(q), 'Part') && isempty(q); q(1) = Nut; strcmp(class(q), 'Nut')");
  // Classes without a common superclass of this kind.
  for (const char* code : {"[Alone, Common]", "[AloneToo; CommonToo]", "[Bolt, Plain]", "[Plain, Bolt]", "[p; Alone]",
                           "[Bolt, datetime(2020, 1, 1)]", "q = Bolt; q(2) = Alone;", "q = p; q(2) = Plain;"})
    EXPECT_EQ(r(code), "error Eigenkleid:class:heterogeneousArray") << code;
  EXPECT_EQ(r("[Plain, Other]").substr(0, 5), "error");
  // Handle objects stay the same objects.
  yes("h = [HOne, HTwo]; g = h(2); g.y = 9; h(1).x = 4; h(2).y == 9 && isequal([h.x], [4 1]) && strcmp(class(h), "
      "'HPart') && isequal(h == g, [false true]) && isa(h, 'handle')");
  // Each element is saved with its own class.
  yes("f = [tempname '.mat']; save(f, 'p'); l = load(f); delete(f); isequal(l.p, p) && strcmp(class(l.p(2)), 'Nut')");
}

// Display calls the get methods, and it does not change the object or delete it.
TEST(Interp, DisplayOfGetMethods) {
  Interp in;
  in.eval(R"(
classdef Twice < handle
  properties, x = 4; end
  properties (Dependent), y, bad, end
  properties (Hidden), n = 0; end
  methods
    function v = get.x(o), v = o.x + 1; end
    function v = get.y(o), v = 2 * o.x; end
    function v = get.bad(o), error('T:bad', 'no value'); end
    function delete(o), global twiceGone, twiceGone = twiceGone + 1; end
  end
end
)");
  in.eval("global twiceGone, twiceGone = 0; t = Twice;");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(in.eval(code)), "logical 1x1 1") << code; };
  yes("s = evalc('t'); contains(s, 'x: 5') && contains(s, 'y: 10') && contains(s, 'bad: ') && twiceGone == 0");
  yes("s = evalc('disp(t)'); contains(s, 'y: 10') && twiceGone == 0 && t.x == 5");
  yes("s = evalc('d = dlarray([1 2; 3 4], ''CB'')'); contains(s, 'Data: [1 2; 3 4]') || contains(s, 'Data: [2')");
  yes("delete(t); s = evalc('t'); twiceGone == 1");
}

// Properties that objects get at run time.
TEST(Interp, DynamicProperties) {
  Interp in;
  in.eval(
      "classdef Dyn < handle & dynamicprops & matlab.mixin.Copyable\n  properties, a = 1; end\n"
      "  properties (Access = private), hidden = 5; end\n  methods\n"
      "    function o = Dyn(n), if nargin, addprop(o, n); o.(n) = 7; end, end\n"
      "    function r = total(o), r = o.a + o.hidden; end\n"
      "    function grow(o), o.addprop('late'); o.late = o.hidden; end\n  end\nend\n"
      "classdef DynChild < Dyn\n  methods, function o = DynChild(varargin), o@Dyn(varargin{:}); end, end\nend\n"
      "classdef Rows < handle\n  properties, v = 0; end\n  methods\n"
      "    function o = Rows(x), if nargin, for k = 1:numel(x), if k == 1, o.v = x(1); else, o(k) = o.new(x(k)); end, "
      "end, "
      "end, end\n    function r = new(o, x), r = Row(x); end\n  end\nend\n"
      "classdef Row < Rows\n  methods, function o = Row(varargin), o@Rows(varargin{:}); end, end\nend\n");
  const auto r = [&](const std::string& code) {
    try {
      return interp::repr(in.eval(code));
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  };
  in.eval("p = Dyn('x'); q = Dyn();");
  EXPECT_EQ(r("[p.x, isprop(p, 'x'), isprop(q, 'x'), p.total(), strcmp(class(p), 'Dyn'), isa(p, 'dynamicprops')]"),
            "double 1x6 7 1 0 6 1 1");
  in.eval("m = addprop(q, 'y'); q.y = 3; q.grow(); same = q; same.y = 4;");
  EXPECT_EQ(r("[q.y, q.late, q.total()]"), "double 1x3 4 5 6");
  EXPECT_EQ(
      r("isequal(properties(q), {'a'; 'y'; 'late'}) && strcmp(m.Name, 'y') && isequal(Dyn('x'), p) && ~isequal(p, q)"),
      "logical 1x1 1");
  EXPECT_EQ(r("addprop(q, 'a')"), "error Eigenkleid:class:propertyInUse");
  EXPECT_EQ(r("addprop(containers.Map, 'a')"), "error Eigenkleid:class:noDynamicProperties");
  EXPECT_EQ(r("m.SetAccess = 'private'; q.y = 1;"), "error Eigenkleid:class:accessDenied");
  // An array of objects with different properties, and copies.
  in.eval("v = [Dyn('b'), Dyn('c')];");
  EXPECT_EQ(r("[v.a]"), "double 1x2 1 1");
  EXPECT_EQ(r("[v.b]"), "error Eigenkleid:noSuchMethodOrField");
  EXPECT_EQ(r("w = copy(v); w(2).c = 9; [numel(w), w(1).b, v(2).c, w(2).c]"), "double 1x4 2 7 7 9");
  EXPECT_EQ(r("d = DynChild('z'); s = superclasses(d); d.z == 7 && isequal(s(1:2), {'Dyn'; 'handle'}) && any(strcmp(s, "
              "'dynamicprops'))"),
            "logical 1x1 1");
  // The constructor of a superclass can make an array; lists of an older kind; an empty list keeps its class.
  EXPECT_EQ(r("t = Row([4 5 6]); [numel(t), t(3).v, strcmp(class(t), 'Row')]"), "double 1x3 3 6 1");
  EXPECT_EQ(r("c = metaclass(Dyn()); iscell(c.Properties) && strcmp(c.Properties{1}.Name, 'a')"), "logical 1x1 1");
  EXPECT_EQ(r("e = meta.class.fromName('handle').SuperclassList; f = [e', e']; strcmp(class(f), class(e)) && "
              "isequal(size(f), "
              "[1 0])"),
            "logical 1x1 1");
}

// Classes that derive from a builtin class: one object holds an array of that class.
TEST(Interp, ClassesFromBuiltinClasses) {
  Interp in;
  in.eval(
      "classdef Meters < double\n  methods\n    function o = Meters(v), if nargin == 0, v = []; end, o = o@double(v); "
      "end\n"
      "    function r = plus(a, b), r = Meters(double(a) + double(b)); end\n"
      "    function r = mysize(o), r = size@double(o); end\n  end\nend\n"
      "classdef Small < int8\nend\n"
      "classdef Tagged < double\n  properties\n    tag = 'none'\n  end\n  methods\n"
      "    function o = Tagged(v, t), o@double(v); o.tag = t; end\n  end\nend\n"
      "classdef Kilo < Meters\n  methods\n    function o = Kilo(v), o = o@Meters(1000 * v); end\n  end\nend\n"
      "classdef Word < char\n  methods\n    function o = Word(s), o = o@char(s); end\n  end\nend\n");
  const auto r = [&](const std::string& code) {
    try {
      return interp::repr(in.eval(code));
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  };
  in.eval("m = Meters([3 1 2]);");
  // An overridden operator, inherited operators, and functions that keep the class.
  EXPECT_EQ(r("isa(m + 1, 'Meters') && isequal(double(m + 1), [4 2 3])"), "logical 1x1 1");
  EXPECT_EQ(r("m * 2"), "double 1x3 6 2 4");
  EXPECT_EQ(r("-m"), "double 1x3 -3 -1 -2");
  EXPECT_EQ(r("m > 1"), "logical 1x3 1 0 1");
  EXPECT_EQ(
      r("strjoin({class(m(2)), class([m 4]), class([4; m']), class(m'), class(sort(m)), class(reshape(m, 3, 1))})"),
      r("'Meters Meters Meters Meters Meters Meters'"));
  EXPECT_EQ(r("[size(m) numel(m) length(m) isempty(m) isnumeric(m) isobject(m) isa(m, 'double') isa(m, 'float')]"),
            "double 1x9 1 3 3 3 0 1 1 1 1");
  EXPECT_EQ(r("m(2) = 7; m(5) = 1; m(1) = []; double(m)"), "double 1x4 7 2 0 1");
  EXPECT_EQ(r("double(m(end))"), "double 1x1 1");
  EXPECT_EQ(r("mysize(m)"), "double 1x2 1 4");
  EXPECT_EQ(r("x = 10:10:50; x(Meters(2)) = Meters(8); x(Meters([1 2]))"), "double 1x2 10 8");
  EXPECT_EQ(r("s = 0; for k = Meters([4 5]), s = s + double(k); end, if Meters(1), s = s + 1; end, s"),
            "double 1x1 10");
  EXPECT_EQ(r("switch Meters(3), case 3, s = 1; otherwise, s = 0; end, s"), "double 1x1 1");
  EXPECT_EQ(r("[sum(m) max(m) isequal(m, [7 2 0 1])]"), "double 1x3 10 7 1");
  EXPECT_EQ(r("size(Meters())"), "double 1x2 0 0");
  EXPECT_EQ(r("a = Meters([1 2]); b = a; b(1) = 9; double(a)"), "double 1x2 1 2");
  EXPECT_EQ(r("q.a = Meters(1); class(q.a)"), r("'Meters'"));
  // A class without a constructor, a class of the second level, and text.
  EXPECT_EQ(r("p = Small([1 200]); int8(p)"), "int8 1x2 1 127");
  EXPECT_EQ(r("class(p + 1)"), r("'int8'"));
  EXPECT_EQ(r("k = Kilo(2); [double(k) isa(k, 'Meters') isa(k, 'double')]"), "double 1x3 2000 1 1");
  EXPECT_EQ(r("w = Word('hello'); v = [upper(w) w(1)]; [class(v) ' ' char(v)]"), r("'Word HELLOh'"));
  EXPECT_EQ(r("upper(w)"), r("'HELLO'"));
  EXPECT_EQ(r("strcmp(w, 'hello') && length(w) == 5"), "logical 1x1 1");
  // A class with properties must define indexing and concatenation itself.
  EXPECT_EQ(r("t = Tagged([1 2], 'abc'); t.tag"), r("'abc'"));
  EXPECT_EQ(r("t + 1"), "double 1x2 2 3");
  EXPECT_EQ(r("t(1)"), "error Eigenkleid:class:notSupported");
  EXPECT_EQ(r("[t t]"), "error Eigenkleid:class:notSupported");
}

TEST(Interp, Enumerations) {
  Interp in;
  in.eval(
      "classdef Shade\n  enumeration\n    Red, Green, Blue\n  end\n  enumeration (Hidden)\n    Secret\n  end\nend\n"
      "classdef Level < int32\n  enumeration\n    Low (1)\n    High (10)\n    Top (10)\n  end\nend\n");
  const auto r = [&](const std::string& code) {
    try {
      return interp::repr(in.eval(code));
    } catch (const Eigenkleid::Error&) {
      return std::string("error");
    }
  };
  in.eval("c = [Shade.Blue Shade.Red Shade.Green Shade.Red];");
  EXPECT_EQ(r("[isenum(c) isenum(Level.Low) isenum(1)]"), "logical 1x3 1 1 0");
  EXPECT_EQ(r("[m, s] = enumeration('Shade'); s'"), r("{'Red' 'Green' 'Blue'}"));
  EXPECT_EQ(r("[s, i] = sort(c); [cellstr(s) num2cell(i)]"), r("{'Red' 'Red' 'Green' 'Blue' 2 4 3 1}"));
  EXPECT_EQ(r("cellstr(unique(c))"), r("{'Red' 'Green' 'Blue'}"));
  EXPECT_EQ(r("[tf, k] = ismember(Shade.Green, c); [tf k]"), "double 1x2 1 3");
  EXPECT_EQ(r("ismember('Red', c)"), "logical 1x1 1");
  EXPECT_EQ(r("cellstr(intersect(c, [Shade.Blue Shade.Green]))"), r("{'Green' 'Blue'}"));
  EXPECT_EQ(r("[c == 'Red'; c == Shade.Red]"), "logical 2x4 0 0 1 1 0 0 1 1");
  EXPECT_EQ(r("strcmp(c, 'Red')"), "logical 1x4 0 1 0 1");
  EXPECT_EQ(r("sprintf('%s,', c)"), r("'Blue,Red,Green,Red,'"));
  EXPECT_EQ(r("sprintf('%d', Shade.Red)"), "error");
  EXPECT_EQ(r("cellstr(Shade({'Blue' 'Red'}))"), r("{'Blue' 'Red'}"));
  EXPECT_EQ(r("Shade('Black')"), "error");
  // Members with numbers.
  EXPECT_EQ(r("char(Level.Top)"), r("'High'"));
  EXPECT_EQ(r("char(Level(10))"), r("'High'"));
  EXPECT_EQ(r("Level(3)"), "error");
  EXPECT_EQ(r("-Level.High + 1"), "int32 1x1 -9");
  EXPECT_EQ(r("x = 1:20; x(Level.High)"), "double 1x1 10");
  EXPECT_EQ(r("x(2) = Level.High; x(1:3)"), "double 1x3 1 10 3");
  EXPECT_EQ(r("sprintf('%d %s;', Level.Low, Level.High)"), r("'1 High;'"));
  EXPECT_EQ(r("[isequal(Level.High, 10) isequal(Level.High, 'High') isequal(Level.High, 'Top')]"), "logical 1x3 1 1 0");
  EXPECT_EQ(r("switch 10, case Level.High, y = 1; otherwise, y = 0; end, y"), "double 1x1 1");
  EXPECT_EQ(r("class([Level.Low 10])"), r("'Level'"));
}

// Values of properties become objects of the declared class; subscripts on the left use the values before the call.
TEST(Interp, ClassConversionsAndOrder) {
  Interp in;
  in.eval(
      "classdef Holder\n  properties\n    c cell\n    s struct\n    t char\n    r (1, :) double\n    f (1, 3) double\n"
      "    e Tint\n  end\nend\n"
      "classdef Tint\n  enumeration\n    Red, Blue\n  end\nend\n"
      "classdef Count < handle\n  properties\n    n = 0\n  end\nend\n"
      "classdef Shared\n  properties (Constant)\n    d = struct('h', Count())\n  end\nend\n"
      "classdef Many\n  properties\n    v = 0\n  end\n  methods\n    function o = Many(n)\n      if nargin > 0\n"
      "        for k = n:-1:1, o(k).v = k; end\n      end\n    end\n    function varargout = mtimes(a, b)\n"
      "      varargout = {a.v * b, 7};\n    end\n  end\nend\n");
  const auto r = [&](const std::string& code) { return interp::repr(in.eval(code)); };
  EXPECT_EQ(r("h = Holder(); h.c = zeros(0, 3); size(h.c)"), "double 1x2 0 3");
  EXPECT_EQ(r("h.s = []; isstruct(h.s) && isempty(h.s)"), "logical 1x1 1");
  EXPECT_EQ(r("h.t = 65; h.t"), "char 1x1 65");
  EXPECT_EQ(r("h.r = [1; 2]; h.r"), "double 1x2 1 2");
  EXPECT_EQ(r("h.r = []; size(h.r)"), "double 1x2 1 0");
  EXPECT_EQ(r("h.f = 4; h.f"), "double 1x3 4 4 4");
  EXPECT_EQ(r("h.e = 'blue'; char(h.e)"), r("'Blue'"));
  EXPECT_EQ(r("a = Count(); b = Count(); [a < b, b < a, a == a, a == 1]"), "logical 1x4 1 0 1 0");
  EXPECT_EQ(r("q = Shared(); q.d.h.n = 5; Shared.d.h.n"), "double 1x1 5");
  EXPECT_EQ(r("z = Many(3); [z.v]"), "double 1x3 1 2 3");
  EXPECT_EQ(r("[u, w] = z(2) * 10; [u w]"), "double 1x2 20 7");
  EXPECT_EQ(r("size(Many.empty(0, 4))"), "double 1x2 0 4");
  in.eval("function r = moveGlobal(), global gk, gk = 1; r = 3; end");
  EXPECT_EQ(r("global gk, gk = 2; a = [5 6]; a(gk) = moveGlobal(); [a gk]"), "double 1x3 5 3 1");
}

// Classes made with class(struct, name, parents...); the expected values come from GNU Octave.
TEST(Interp, ClassFromStruct) {
  Classes c;
  const auto isTrue = [&](const std::string& code) { return c.q.in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("a = StructNode('x'); b = StructCase('y', 3); strcmp(class(a), 'StructNode')"));
  EXPECT_TRUE(isTrue("isequal([isobject(a), isstruct(a), isa(b, 'StructNode'), isa(a, 'StructCase')], [1 0 1 0])"));
  EXPECT_TRUE(isTrue("strcmp([getName(a) getName(b) kind(a) kind(b)], 'xynodecase of node')"));
  EXPECT_TRUE(isTrue("isequal(both(b), {'own', 'y', 3})"));
  EXPECT_TRUE(isTrue("d = setName(b, 'zz'); isequal({getName(d), getName(b), class(d)}, {'zz', 'y', 'StructCase'})"));
  EXPECT_TRUE(isTrue("isequal(both(rename(b, 'r')), {'own', 'r', [3 7]}) && isequal(both(b), {'own', 'y', 3})"));
  EXPECT_TRUE(isTrue("strcmp(getName(a + b), 'xy')"));
  EXPECT_TRUE(isTrue("isequal(a, StructNode('x')) && ~isequal(a, StructNode('y'))"));
  EXPECT_TRUE(isTrue("isequal(fieldnames(struct(a)), {'name'; 'count'})"));
  EXPECT_TRUE(isTrue("s = struct(b); isequal(s.StructNode, StructNode('y')) && s.where == 3"));
  EXPECT_TRUE(isTrue("v = [a a]; v(3) = StructNode('k'); isequal(size(v), [1 3]) && strcmp(getName(v(3)), 'k')"));
  EXPECT_TRUE(isTrue("rehash(); strcmp(class(StructBad(1)), 'StructBad')"));
  for (const char* code : {"peek(b)", "a.name", "a.name = 1;", "class(struct('x', 1), 'StructNode')",
                           "class(struct(), 'Nope')", "class(1, 'StructNode')", "StructBad(0)"})
    EXPECT_EQ(c(code).substr(0, 5), "error") << code;
}

// A constructor that is loaded again, and private functions, still belong to the class.
TEST(Interp, ClassFromStructAfterPathRefresh) {
  Classes c;
  c("a = StructCopy(3); b = StructCase('y', 1); b = setName(b, 'z');");
  for (const char* refresh : {"rehash()", "cd('.')", "addpath(pwd)", "clear functions"}) {
    c(refresh);
    EXPECT_EQ(c("count(StructCopy(a))"), "double 1x1 4") << refresh;
    EXPECT_EQ(c("count(StructCopy(5))"), "double 1x1 5") << refresh;
    EXPECT_EQ(c("d = StructCase('w', 2); isequal([getName(d) getName(b)], 'wz') && isequal(class(d), class(b))"),
              "logical 1x1 1")
        << refresh;
  }
}

// x(1:n).field and x{1:n}.field ask an own subsref for n values.
TEST(Interp, OutputsOfOwnSubsref) {
  Classes c;
  const auto isTrue = [&](const std::string& code) { return c.q.in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(
      isTrue("x = StructList(); isequal({x(1:3).a}, {3, '()', 'more'}) && isequal({x{1:3}.a}, {3, '{}', 'more'})"));
  EXPECT_TRUE(isTrue("isequal({x(1:3)}, {1}) && isequal({x{1:2}}, {2, '{}'}) && 1 + x.a == 2 && 1 + x(1).a == 2"));
  EXPECT_TRUE(isTrue("y = x(1:9).a; n = 0; for z = x(1:9).a, n = z; end, isequal([y n], [9 9])"));
  for (const char* code : {"1 + x(1:3).a", "-x(1:3).a", "x(1:3).a'", "1 + x{1:3}"})
    EXPECT_EQ(c(code), "error Eigenkleid:index:expected_one_output_from_expression") << code;
}

TEST(Interp, EqualObjectsInCycles) {
  Classes c;
  const auto isTrue = [&](const std::string& code) { return c.q.in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("a = SelfRef(); b = SelfRef(); a.other = b; b.other = a; isequal(a, b)"));
  EXPECT_TRUE(isTrue("b.value = 2; ~isequal(a, b)"));
  EXPECT_TRUE(isTrue("p = SelfRef(); p.other = @() p; q = SelfRef(); q.other = p.other; isequal(p, q)"));
  EXPECT_TRUE(isTrue("p = SelfRef(); q = SelfRef(); p.value = NaN; q.value = NaN; ~isequal(p, q) && isequaln(p, q)"));
  EXPECT_TRUE(isTrue("isequal(SelfRef(), SelfRef()) && ~isequal(SelfRef(), SelfRefChild())"));
}

// The end of the interpreter frees handle objects that refer to each other. Each code leaves an object or a map in a;
// the sanitizer build also reports what is not freed on the way to the workers.
TEST(Interp, CyclesAreFreed) {
  const std::string pool = "p = parpool('Threads', 2); ", self = "a = SelfRef(); a.other = a; ";
  for (const std::string& code : std::vector<std::string>{
           "a = SelfRef(); a.other = a;",
           "a = SelfRef(); b = SelfRef(); a.other = b; b.other = a; clear b",
           "a = SelfRef(); a.other = {1, {a}};",
           "a = SelfRef(); s.x.y = a; a.other = s;",
           "a = SelfRef(); a.other = @() a;",
           "a = SelfRefChild(); a.other = [a a];",
           "a = SelfRef(); a.other = onCleanup(@() disp(a.value));",
           "a = SelfRef(); addlistener(a, 'ObjectBeingDestroyed', @(varargin) disp(a.value));",
           "a = SelfRef(); f = figure(); set(f, 'UserData', a); a.other = f;",
           "global g; g = SelfRef(); g.other = g; a = g;",
           "a = containers.Map(); a('a') = {a}; assert(isequal(a, a));",
           "a = containers.Map(); b = SelfRef(); b.other = a; a('b') = b;",
           "a = parallel.pool.PollableDataQueue(); send(a, {a, 1});",
           pool + "a = parallel.pool.DataQueue(); afterEach(a, @(x) [x a.QueueLength]); send(a, 1);",
           pool + self + "f = parfeval(p, @(x) x, 1, a); wait(f);",
           pool + self + "a = fetchOutputs(parfeval(p, @(x) x, 1, a)); a.value = 6; assert(a.other.other.value == 6);",
           pool + "a = containers.Map(); a('a') = a; a = fetchOutputs(parfeval(p, @(x) x, 1, a)); c = a('a'); "
                  "c('z') = 1; assert(a.Count == 2);",
           pool + self +
               "q = parallel.pool.DataQueue(); afterEach(q, @(x) assert(isequal(x.other, x))); "
               "wait(parfeval(p, @() send(q, a), 0));",
           pool + self + "r = cell(1, 4); parfor k = 1:4, b = SelfRef(); b.other = {b, a}; r{k} = b; end",
           pool + self + "spmd, b = SelfRef(); b.other = b; c = spmdCat({b}); end",
           pool + self + "s = p.ValueStore; s('s') = {s, a};",
       }) {
    std::weak_ptr<Eigenkleid::HandleObject> object;
    {
      Classes c;
      ASSERT_NO_THROW(c.q.in.eval(code)) << code;
      object = c.q.in.var("a").object();
      EXPECT_FALSE(object.expired()) << code;
    }
    EXPECT_TRUE(object.expired()) << code;
  }
  // An object that the host program still has keeps its plain data.
  Eigenkleid::Array kept, value;
  {
    Classes c;
    kept = c.q.in.eval("a = SelfRef(); a.other = a; a.value = 7; a");
  }
  EXPECT_TRUE(kept.object()->property("value", value) && value.scalarDouble() == 7);
  EXPECT_TRUE(kept.object()->property("other", value) && value.isEmpty());
}

TEST(Interp, InputNamesThroughHandles) {
  Classes c;
  const auto isTrue = [&](const std::string& code) { return c.q.in.eval(code).scalarDouble() == 1; };
  EXPECT_TRUE(isTrue("x = 1; y = 2; o = InputNames(x, 3, y); isequal(o.names, {'x', '', 'y'})"));
  EXPECT_TRUE(isTrue("o = feval('InputNames', x, 3, y); isequal(o.names, {'x', '', 'y'})"));
  EXPECT_TRUE(isTrue("f = @InputNames; o = f(x, 3, y); isequal(o.names, {'x', '', 'y'})"));
  EXPECT_TRUE(isTrue("o = feval(f, x, y); isequal(o.names, {'x', 'y'})"));
  EXPECT_TRUE(isTrue("z = {x, y}; o = feval(f, z{:}); isequal(o.names, {'', ''})"));
}

TEST(Interp, SuperclassesOfSuperclasses) {
  Classes c;
  EXPECT_EQ(c.q.in.eval("m = ?SelfRefGrandchild; m.SuperclassList(1).SuperclassList(1).Name").text(), "SelfRef");
}

TEST(Interp, SubsasgnOfTheValueIsNotUsed) {
  Classes c;
  EXPECT_EQ(c.q.in.eval("s = subsasgn(struct(), struct('type', '.', 'subs', 'a'), AssignLog()); class(s.a)").text(),
            "AssignLog");
}

// Changes of the folder and of the search path keep persistent variables.
TEST(Interp, PersistentAfterPathChange) {
  const auto dir = freshPath("eigenkleid_persistent");
  std::filesystem::create_directories(dir / "sub");
  std::ofstream(dir / "keepsValue.m") << "function r = keepsValue(x), persistent v, if nargin, v = x; end, r = v; end";
  Interp in;
  in.addPath(dir.string());
  in.eval("keepsValue(5);");
  in.addPath((dir / "sub").string());
  EXPECT_EQ(in.eval("keepsValue()").scalarDouble(), 5);
  in.setFolder((dir / "sub").string());
  EXPECT_EQ(in.eval("keepsValue()").scalarDouble(), 5);
  in.removePath((dir / "sub").string());
  in.clearFunctions("keepsValue");
  EXPECT_TRUE(in.eval("keepsValue()").isEmpty());
  std::filesystem::remove_all(dir);
}

TEST(Interp, HandleClass) {
  Classes c;
  EXPECT_EQ(c("a = Acc(5); b = a; b.add(3); a.twice = 30; [a.total, b.total, b.twice, Acc.K, numel(a.log)]"),
            "double 1x5 15 15 30 4 1");
  EXPECT_EQ(c("x = Acc.make(2); [x.total, x.peek(), a == b, a == x, a ~= x]"), "double 1x5 8 42 1 0 1");
  for (const char* code : {"a.secret", "a.log = 1;", "x.K = 1;", "a.nope", "a.nope = 1;", "a.data = -1;", "Acc(1, 2)"})
    EXPECT_EQ(c(code).substr(0, 5), "error") << code;
  EXPECT_EQ(c("a.data = [4; 5]; a.data"), "double 1x2 4 5");
  EXPECT_EQ(c("n = 0; addlistener(a, 'Changed', @(s, e) assignin('base', 'n', s.total)); a.add(1); n"),
            "double 1x1 16");
  c.q.out.clear();
  c("clear a; clear b x");
  EXPECT_EQ(c.q.out, "bye 16\nbye 8\n");
  EXPECT_EQ(c("a = Acc(1); delete(a); isvalid(a)"), "logical 1x1 0");
  EXPECT_EQ(c("a.total"), "error Eigenkleid:class:invalidHandle");
}

TEST(Interp, ValueClass) {
  Classes c;
  EXPECT_EQ(
      c("d = Der(2, 3); e = d + 4; f = d; f.a = 9; g = -d; [d.a, d.b, e.a, f.a, g.a, isa(e, 'Der'), isa(d, 'Base')]"),
      "double 1x7 2 3 6 9 -2 1 1");
  EXPECT_EQ(c("strcmp(d.both(), 'der+base2') && strcmp(both(d), d.both)"), "logical 1x1 1");
  EXPECT_EQ(c("q = [Base(1) Base(2)]; q(2).a = 7; q(4) = Base(8); q(1) = []; [q.a, numel(q)]"), "double 1x4 7 1 8 3");
  EXPECT_EQ(c("[q.a] = deal(1, 2, 3); r = q(end:-1:1); [r.a]"), "double 1x3 3 2 1");
  EXPECT_EQ(c("s.o = d; s.o.a = 5; z = {d}; z{1}.b = 6; [s.o.a, z{1}.b, d.a]"), "double 1x3 5 6 2");
  EXPECT_EQ(c("e = q([]); [size(e), numel([e.a]), isempty(Base.empty)]"), "double 1x4 0 0 0 1");
  EXPECT_EQ(c("p = PrivB(); p = p.setSuperA(7); [p.a, p.superA()]"), "double 1x3 3 1 7");
  EXPECT_EQ(c("t = Priv(); t.viaPrivate()"), "double 1x1 42");
  EXPECT_EQ(c("t.v"), "error Eigenkleid:class:accessDenied");
  EXPECT_EQ(c("isequal(Der(1, 2), Der(1, 2)) && ~isequal(Der(1, 2), Der(1, 3))"), "logical 1x1 1");
}

TEST(Interp, ClassIndexing) {
  Classes c;
  EXPECT_EQ(c("p = Poly2([1 0 2]); p{2} = 5; [p(3), p(end), degree(p), p.degree, size(p), p.c(end)]"),
            "double 1x7 26 10708 2 2 7 9 2");
  EXPECT_EQ(c("[isscalar(p), length(p), isscalar(Base(1))]"), "double 1x3 0 1 1");
}

// isempty, length and numel ignore the size method of the class, and the other questions about the shape use it.
TEST(Interp, ClassWithOwnSize) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_size_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir / "@OldSize");
  std::ofstream(dir / "@OldSize" / "OldSize.m")
      << "function o = OldSize(), o = class(struct('a', 1), 'OldSize'); end\n";
  std::ofstream(dir / "@OldSize" / "size.m") << "function n = size(o), n = [0 5]; end\n";
  std::ofstream(dir / "NewSize.m")
      << "classdef NewSize\n  methods\n    function n = size(o), n = [0 5]; end\n  end\nend\n";
  Classes c;
  c.q.in.addPath(dir.string());
  for (const char* name : {"OldSize", "NewSize"}) {
    EXPECT_EQ(c(std::string("o = ") + name + "; [isempty(o), length(o), numel(o), ndims(o), isscalar(o), isrow(o)]"),
              "double 1x6 0 1 1 2 0 0")
        << name;
    EXPECT_EQ(c("cellfun(@isempty, {o}) || cellfun('isempty', {o})"), "logical 1x1 0") << name;
  }
  fs::remove_all(dir);
}

// numel gives the number of values of o{...}, and the subsasgn method makes a value from an undefined variable.
TEST(Interp, FolderClassInExpressions) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("eigenkleid_folder_" + std::to_string(std::random_device{}()));
  fs::create_directories(dir / "@ElModel");
  const auto method = [&](const char* name, const char* code) { std::ofstream(dir / "@ElModel" / name) << code; };
  method("ElModel.m", "function o = ElModel(v), o = class(struct('v', v), 'ElModel'); superiorto('double'); end\n");
  method("numel.m", "function n = numel(varargin), n = 1; end\n");
  method("size.m",
         "function varargout = size(o, varargin), [varargout{1:max(nargout, 1)}] = size(o.v, varargin{:}); end\n");
  method("sum.m", "function r = sum(o, d), r = ElModel(sum(o.v, d)); end\n");
  method("mrdivide.m", "function r = mrdivide(o, d), r = o.v / d; end\n");
  method("subsref.m", "function varargout = subsref(o, s), varargout = {sum(s.subs{1}), nargout}; end\n");
  method("subsasgn.m", "function r = subsasgn(x, s, v), r = {class(x), size(x), numel(s.subs)}; end\n");
  method("not.m", "function r = not(o), superiorto('double'); r = 'not'; end\n");
  Classes c;
  c.q.in.addPath(dir.string());
  EXPECT_EQ(c("o = ElModel([1 2 6]); 1 + o{[3 4]}"), "double 1x1 8");
  EXPECT_EQ(c("abs(o{[3 4 5]})"), "double 1x1 12");
  expectTrue(c, {"clear p; p(2:3, 2:3) = o; isequal(p, {'double', [0 0], 2})", "strcmp(~o, 'not')",
                 "mean(o) == 3 && mean(ElModel([2; 4])) == 3 && isequal(mean(ElModel([1 2; 3 6]), 1), [2 4])"});
  EXPECT_EQ(c("mean(struct())").substr(0, 5), "error");
  fs::remove_all(dir);
}

TEST(Interp, ClassPackagesAndEnumerations) {
  Classes c;
  EXPECT_EQ(c("k = pk.Color.Red; [pk.fn(2), k.v, k == pk.Color.Red, k == pk.Color.Blue]"), "double 1x4 21 1 1 0");
  EXPECT_EQ(c("switch k, case pk.Color.Blue, r = 1; case pk.Color.Red, r = 2; end; r"), "double 1x1 2");
  EXPECT_EQ(c("strcmp(char(k), 'Red')"), "logical 1x1 1");
  EXPECT_EQ(c("Level.High + 10"), "uint8 1x1 255");
  EXPECT_EQ(c("double([Level.Low, Level.High])"), "double 1x2 1 250");
  EXPECT_EQ(c("pk.Color.Green").substr(0, 5), "error");
}

// Each element of an array, and each object of a derived class, goes through copyElement.
TEST(Interp, CopiesThatAClassMakes) {
  Classes c;
  EXPECT_EQ(c("a = CopyTree(1, [CopyTree(2), CopyTree(3)]); b = copy(a); b.Value = 7; b.Kids(1).Value = 8; "
              "[a.Value, a.Kids.Value, b.Value, b.Kids.Value, a.Copies, b.Copies, b.Kids(2).Copies]"),
            "double 1x9 1 2 3 7 8 3 0 1 1");
  EXPECT_EQ(c("k = copy(a.Kids); k(2).Value = 9; [a.Kids.Value, k.Value, k.Copies]"), "double 1x6 2 3 2 9 1 1");
  EXPECT_EQ(c("copyElement(a)").substr(0, 5), "error");
}

TEST(Interp, AbstractClass) {
  Classes c;
  EXPECT_EQ(c("Shape()"), "error Eigenkleid:class:abstract");
  EXPECT_EQ(c("[s, n] = Square(3); t = copy(s); t.w = 5; u = s; u.w = 4; [n, s.area(), t.area()]"),
            "double 1x3 1 16 25");
  EXPECT_EQ(c("strcmp(s.describe(), '4 sides, area 16')"), "logical 1x1 1");
  EXPECT_EQ(c("m = s.names(n); strcmp([m{:}], 'sn')"), "logical 1x1 1");
  EXPECT_EQ(c("mc = ?Square; f = @Acc.make; h = f(1); [mc.Abstract, numel(mc.PropertyList), h.total]"),
            "double 1x3 0 3 4");
}

TEST(Interp, SubsrefOfNestedObjects) {
  Classes c;
  c("a = struct('type', '.', 'subs', 'tab'); b = struct('type', '.', 'subs', 'status'); "
    "e = struct('type', '()', 'subs', {{2}}); w = struct('type', '{}', 'subs', {{1}}); "
    "p.tab = ElCols(struct('status', [1; 2])); h = {p.tab}; o = ElCols(struct('tab', p.tab));");
  expectTrue(c, {
                    "isequal(subsref(p, [a b]), [1; 2]) && subsref(p, [a b e]) == 2",
                    "isequal(subsref(h, [w b]), [1; 2]) && isequal(subsref(o, [a b]), [1; 2])",
                    "p = subsasgn(p, [a b], [5; 6]); p = subsasgn(p, [a b e], 9); isequal(p.tab.status, [5; 9])",
                    "h = subsasgn(h, [w b], [3; 4]); isequal(h{1}.status, [3; 4])",
                    "o = subsasgn(o, [a b e], 7); isequal(o.tab.status, [1; 7])",
                    "isstruct(builtin('subsref', p.tab, struct('type', '.', 'subs', 'vals')))",
                });
}

// Objects that describe classes. GNU Octave 11.3 gives cell arrays where the language has arrays of objects.
TEST(Interp, ClassMetadata) {
  Interp in;
  in.eval(
      "classdef (Hidden, Description = 'Some text') MetaLow\n  properties, v = 1; end\nend\n"
      "classdef (InferiorClasses = {?MetaLow}) MetaBase < handle\n"
      "  properties\n    p1 = 3\n    p2\n  end\n"
      "  properties (SetAccess = private, Transient), q = 'x'; end\n"
      "  properties (Constant), K = 7; end\n"
      "  properties (Dependent, Hidden), d; end\n"
      "  properties (Access = private), secret = 1; end\n"
      "  events, Changed; end\n  events (ListenAccess = protected), Gone; end\n"
      "  methods\n    function v = get.d(o), v = o.p1 + 1; end\n    function [a, b] = two(o, x), a = x; b = x; end\n  "
      "end\n"
      "  methods (Access = protected), function inner(o), end, end\n"
      "  methods (Hidden), function unseen(o), end, end\n"
      "  methods (Static), function r = st(x), r = x; end, end\nend\n"
      "classdef (Sealed) MetaTop < MetaBase\n  properties, z = 0; end\n  methods, function two(o), end, end\nend\n");
  const auto r = [&](const std::string& code) {
    try {
      return interp::repr(in.eval(code));
    } catch (const Eigenkleid::Error& e) {
      return "error " + e.identifier();
    }
  };
  const auto yes = [&](const std::string& code) { EXPECT_EQ(r(code), "logical 1x1 1") << code; };
  yes("m = ?MetaBase; t = ?MetaTop; isa(m, 'meta.class') && strcmp(class(m.PropertyList), 'meta.property') && "
      "strcmp(class(m.MethodList), 'meta.method') && strcmp(class(m.EventList), 'meta.event')");
  yes("isequal({m.PropertyList.Name}, {'p1', 'p2', 'q', 'K', 'd', 'secret'})");
  // The properties of the class come before those of the superclass, whose private ones are not members.
  yes("isequal({t.PropertyList.Name}, {'z', 'p1', 'p2', 'q', 'K', 'd'})");
  yes("isequal([m.PropertyList.HasDefault], logical([1 0 1 1 0 1])) && m.PropertyList(1).DefaultValue == 3");
  EXPECT_EQ(r("m.PropertyList(2).DefaultValue"), "error Eigenkleid:class:noDefaultDefined");
  yes("p = m.PropertyList(3); strcmp(p.SetAccess, 'private') && strcmp(p.GetAccess, 'public') && p.Transient && "
      "~p.Constant && m.PropertyList(4).Constant && m.PropertyList(5).Dependent && m.PropertyList(5).Hidden");
  yes("g = m.PropertyList(5).GetMethod; g(MetaBase()) == 4 && isempty(m.PropertyList(1).SetMethod)");
  yes("strcmp(t.PropertyList(2).DefiningClass.Name, 'MetaBase') && t.PropertyList(2).DefiningClass == m");
  yes("n = m.MethodList(strcmp({m.MethodList.Name}, 'two')); isequal(n.InputNames, {'o'; 'x'}) && "
      "isequal(n.OutputNames, {'a'; 'b'}) && strcmp(n.Access, 'public') && ~n.Static");
  yes("n = t.MethodList(strcmp({t.MethodList.Name}, 'two')); numel(n) == 1 && strcmp(n.DefiningClass.Name, 'MetaTop')");
  yes("n = m.MethodList(strcmp({m.MethodList.Name}, 'empty')); n.Static && n.Hidden");
  yes("n = m.MethodList(strcmp({m.MethodList.Name}, 'eq')); strcmp(n.DefiningClass.Name, 'handle')");
  yes("isequal({m.EventList.Name}, {'Changed', 'Gone', 'ObjectBeingDestroyed'}) && "
      "strcmp(m.EventList(2).ListenAccess, 'protected')");
  yes("isequal({m.InferiorClasses.Name}, {'MetaLow'}) && isequal({t.SuperclassList.Name}, {'MetaBase'}) && t.Sealed");
  yes("l = ?MetaLow; l.Hidden && strcmp(l.Description, 'Some text') && ~l.HandleCompatible && m.HandleCompatible");
  yes("m == ?MetaBase && t ~= m && t < m && t <= m && m > t && ~(t > m) && t < ?handle");
  yes("isempty(?NoSuchClass) && isempty(meta.class.fromName('NoSuchClass')) && isempty(l.SuperclassList) && "
      "strcmp(class(l.SuperclassList), 'meta.class')");
  yes("c = metaclass(m); strcmp(c.Name, 'meta.class') && c.Sealed && any(strcmp({c.PropertyList.Name}, 'MethodList'))");
  // A class that keeps its own description is freed; the sanitizer build checks this.
  in.eval("classdef Selfish\n  properties (Constant), me = ?Selfish; end\n  properties, p = 1; end\nend\n");
  yes("x = Selfish.me; strcmp(x.PropertyList(2).Name, 'p') && x.PropertyList(1).DefaultValue == x");
  // An object of the metadata cannot be used after its interpreter.
  Eigenkleid::Array kept, out;
  {
    Interp ends;
    kept = ends.eval("?handle");
  }
  EXPECT_THROW(kept.object()->property("SuperclassList", out), Eigenkleid::Error);
  EXPECT_TRUE(kept.object()->property("Name", out));
}

TEST(Interp, MetadataOfPackages) {
  Classes c;
  expectTrue(c, {
                    "m = ?pk.Color; strcmp(m.ContainingPackage.Name, 'pk') && m.Enumeration",
                    "e = m.EnumerationMemberList; strcmp(class(e), 'meta.EnumeratedValue') && ischar(e(1).Name)",
                    "p = meta.package.fromName('pk'); any(strcmp({p.ClassList.Name}, 'pk.Color'))",
                    "any(strcmp({p.FunctionList.Name}, 'fn')) && isempty(p.ContainingPackage)",
                    "isempty(meta.package.fromName('no_such_package'))",
                });
}

// The methods of handle are in the output of methods, and are not shown.
TEST(Interp, MethodsOfHandle) {
  Interp in;
  std::string text;
  in.setOutput([&](const std::string& s, bool) { text += s; });
  in.eval("classdef HandleOnly < handle\n  methods, function run(o), end, end\nend\n");
  EXPECT_EQ(interp::repr(in.eval("strjoin(methods('HandleOnly')')")),
            interp::repr(in.eval("'HandleOnly delete eq ge gt le lt ne run'")));
  EXPECT_EQ(interp::repr(in.eval("strjoin(methods('handle')')")), interp::repr(in.eval("'delete eq ge gt le lt ne'")));
  text.clear();
  in.eval("methods HandleOnly");
  EXPECT_EQ(text, "    HandleOnly\n    run\n");
}

// Of two superclasses the one that overrides the method of the common superclass gives the method.
TEST(Interp, OverrideInOneSuperclass) {
  Interp in;
  in.eval(
      "classdef Top1\n  methods, function r = f(o), r = 1; end, end\nend\nclassdef Left1 < Top1\nend\n"
      "classdef Right1 < Top1\n  methods, function r = f(o), r = 2; end, end\nend\n"
      "classdef Both1 < Left1 & Right1\nend\nclassdef Both2 < Right1 & Left1\nend\n");
  EXPECT_EQ(in.eval("a = Both1(); b = Both2(); 10 * a.f() + b.f()").scalarDouble(), 22);
}

TEST(Interp, EnumerationDisplay) {
  Interp in;
  std::string text;
  in.setOutput([&](const std::string& s, bool) { text += s; });
  in.eval("classdef Hue\n  enumeration, Red, Green, end\nend\nx = [Hue.Red, Hue.Green; Hue.Green, Hue.Red]\n");
  EXPECT_EQ(text, "x =\n\n  2×2 Hue enumeration array\n\n    Red      Green\n    Green    Red\n\n");
  text.clear();
  in.eval("disp(Hue.Green), y = Hue.empty(0, 2)");
  EXPECT_EQ(text, "    Green\ny =\n\n  0×2 empty Hue enumeration.\n\n");
}

TEST(Interp, InputNamesAndEmptyObjects) {
  Quiet q;
  q.in.eval(
      "classdef Names\n  properties, f function_handle; end\n"
      "  methods\n    function n = names(o, x), n = {inputname(1), inputname(2)}; end\n"
      "    function display(o), assignin('base', 'shown', inputname(1)); end\n  end\nend\n"
      "classdef Hidden1\n  properties (Access = private), v = 42; end\nend\n"
      "classdef Method1 < Hidden1\n  methods, function r = v(o), r = 1; end, end\nend\n");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("o = Names(); y = 1; s.o = o; c = {o}; isequal(o.names(y), {'o', 'y'}) && isequal(s.o.names(y), {'', 'y'}) && "
      "isequal(c{1}.names(y), {'', 'y'})");
  q.in.eval("two = Names()");
  yes("strcmp(shown, 'two')");
  yes("isempty(o.f)");
  yes("e = o([]); f = @Names.empty; g = f(0, 3); isa([e, e], 'Names') && isa(cat(3, e, e), 'Names') && "
      "isequal(size(g), [0 3]) && isequal(size([g; g]), [0 3])");
  // A private property of a superclass does not hide a method.
  yes("m = Method1(); m.v == 1");
}

// The import list belongs to the function that has the import statement. The results are known from the definition
// of the functions in tests/classes; GNU Octave has no import.
TEST(InterpClass, Import) {
  Classes c;
  c.q.in.eval(
      "function r = el_without(x), r = fn(x); end\n"
      "function r = el_within(x), import pk.fn\n r = fn(x); end\n"
      "function r = el_nested(x), import pk.*\n r = inner(x); function y = inner(z), y = sub(z); end, end\n"
      "function r = el_local(x), import pk.*\n r = el_without2(x); end\n"
      "function r = el_without2(x), r = x; end");
  expectTrue(c, {"import pk.fn; fn(2) == 21", "isequal(import, {'pk.fn'})",
                 "f = @fn; g = @(x) fn(x); f(1) == 11 && g(3) == 31", "isequal(cellfun(@fn, {1, 2}), [11 21])",
                 "el_within(2) == 21 && el_nested(5) == 50 && el_local(5) == 5"});
  EXPECT_EQ(c("el_without(2)"), "error Eigenkleid:UndefinedFunction");
  c.q.in.eval("clear import");
  EXPECT_EQ(c("fn(2)"), "error Eigenkleid:UndefinedFunction");
  expectTrue(c, {"isempty(import) && iscell(import)", "f(1) == 11 && g(3) == 31",
                 "import pk.*; sub(2) == 20 && Color.Red.v == 1 && strcmp(class(Color.Blue), 'pk.Color')",
                 "sub = [7 8]; sub(2) == 8",  // a variable comes first
                 "clear import; import Acc.make; strcmp(class(make(3)), 'Acc')",
                 "clear import; import Acc.*; strcmp(class(make(3)), 'Acc')"});
  EXPECT_EQ(c("K"), "error Eigenkleid:UndefinedFunction");
  EXPECT_EQ(c("import pk.missing"), "error Eigenkleid:import:notFound");
  EXPECT_EQ(c("import pk"), "error Eigenkleid:import:badName");
  EXPECT_EQ(c("import pk.fn; import Acc.fn"), "error Eigenkleid:import:notFound");
}

// The same name from two packages is an error where it is used.
TEST(InterpClass, ImportOfTheSameName) {
  const auto dir = freshPath("el_import");
  std::filesystem::create_directories(dir / "+one");
  std::filesystem::create_directories(dir / "+two");
  std::ofstream(dir / "+one" / "f.m") << "function r = f(), r = 1; end\n";
  std::ofstream(dir / "+two" / "f.m") << "function r = f(), r = 2; end\n";
  Classes c;
  c.q.in.addPath(dir.string());
  EXPECT_EQ(c("import one.* two.*; f()"), "error Eigenkleid:import:ambiguous");
  expectTrue(c, {"import two.f; f() == 2"});
  EXPECT_EQ(c("import one.f; f()"), "error Eigenkleid:import:ambiguous");
  std::filesystem::remove_all(dir);
}

// In obj.name(:, end), end is the size of obj.name, also when the class has subsref and size methods.
TEST(Interp, EndAfterAColonInAPropertyOfAnObject) {
  Quiet q;
  q.in.eval(
      "classdef ElGrid\n  properties, v = reshape(1:12, 3, 4); end\n  methods\n"
      "    function r = subsref(o, s)\n      r = builtin('subsref', o, s);\n    end\n"
      "    function n = size(o, varargin), n = 1; end\n  end\nend\n");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("o = ElGrid(); isequal(o.v(:, 1:end - 1), reshape(1:9, 3, 3))");
  yes("isequal(o.v(:, end), [10; 11; 12]) && isequal(o.v(end, :), [3 6 9 12]) && o.v(end) == 12 && o.v(end, end) == "
      "12");
}

// Anonymous functions that the same code made with the same values are equal; GNU Octave compares only copies.
TEST(Interp, EqualAnonymousFunctions) {
  Quiet q;
  q.in.eval("function f = el_adder(a), f = @(x) x + a; end");
  const auto yes = [&](const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; };
  yes("isequal(el_adder([1 2]), el_adder([1 2])) && ~isequal(el_adder(1), el_adder(2))");
  yes("isequal(struct('f', el_adder(1)), struct('f', el_adder(1)))");
  yes("~isequal(@(x) x + 1, @(x) x + 1)");
  yes("~isequal(el_adder(NaN), el_adder(NaN)) && isequaln(el_adder(NaN), el_adder(NaN))");
}

// A property without set access keeps its value, but a handle object in it can change, as the models of the Robotics
// toolbox need it (p.links(1).d = x). GNU Octave gives an error there.
TEST(Interp, HandleBehindPrivateSetAccess) {
  const auto dir = freshPath("el_behind");
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "ElPart.m") << "classdef ElPart < handle\n  properties, d = 1; end\nend\n";
  std::ofstream(dir / "ElPlain.m") << "classdef ElPlain\n  properties, d = 1; end\nend\n";
  std::ofstream(dir / "ElHolder.m")
      << "classdef ElHolder < handle\n  properties (SetAccess = private), parts; c; v = [1 2 3]; plain; end\n"
         "  properties (Access = private), secret; end\n  methods\n"
         "    function o = ElHolder()\n      o.parts = [ElPart ElPart]; o.c = {ElPart}; o.plain = ElPlain; o.secret = "
         "ElPart;\n    end\n  end\nend\n";
  // This class says itself what is equal.
  std::ofstream(dir / "ElNear.m")
      << "classdef ElNear\n  properties, x = 0; end\n  methods\n    function o = ElNear(x), o.x = x; end\n"
         "    function t = isequal(a, b), t = abs(a.x - b.x) < 0.1; end\n  end\nend\n";
  Classes c;
  c.q.in.addPath(dir.string());
  c("h = ElHolder; k = 2;");
  EXPECT_EQ(c("h.parts(k).d = 5; [h.parts.d]"), "double 1x2 1 5");
  EXPECT_EQ(c("h.parts(1).d(3) = 7; h.parts(1).d"), "double 1x3 1 0 7");
  EXPECT_EQ(c("h.c{1}.d = 8; h.c{1}.d"), "double 1x1 8");
  for (const char* code :
       {"h.v(2) = 9", "h.v = 9", "h.parts(1) = ElPart", "h.parts = ElPart", "h.plain.d = 2", "h.secret.d = 2"})
    EXPECT_EQ(c(code), "error Eigenkleid:class:accessDenied") << code;
  // The tests of the Spatial Math toolbox compare objects with a tolerance in isequal.
  std::ofstream(dir / "nearTest.m") << "function tests = nearTest, tests = functiontests(localfunctions); end\n"
                                       "function a_test(t), verifyEqual(t, ElNear(1), ElNear(1.01)); end\n"
                                       "function b_test(t), verifyEqual(t, ElNear(1), ElNear(2)); end\n";
  EXPECT_EQ(c("[~, r] = evalc('runtests(''nearTest'')'); [r.Passed]"), "logical 1x2 1 0");
  std::filesystem::remove_all(dir);
}

}  // namespace
