// Tests of controls, callbacks, listeners and dialogs with a user interface in memory.
// SPDX-License-Identifier: MPL-2.0
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "Eigenkleid.h"
#include "Eigenkleid/LibraryGraphics.h"
#include "Eigenkleid/UiMemory.h"
#include "EvalValue.h"

namespace {

using Eigenkleid::Array;
using Eigenkleid::ui::Event;
using Eigenkleid::ui::MemoryBackend;
using Eigenkleid::ui::Request;
using Interp = Eigenkleid::Interpreter<>;
using Kind = Event::Kind;

class Ui : public ::testing::Test {
 protected:
  std::shared_ptr<MemoryBackend> backend = std::make_shared<MemoryBackend>();
  std::string shown;
  Interp in;

  void SetUp() override {
    in.setOutput([this](const std::string& s, bool) { shown += s; });
    in.setUiBackend(backend);
  }
  bool holds(const std::string& code) { return truthOf(in.eval(code + ";"), code); }
  double number(const std::string& code) { return numberOf(in.eval(code + ";"), code); }
  std::string text(const std::string& code) { return in.eval(code + ";").text(); }
  std::string errorOf(const std::string& code) {
    try {
      in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return "";
  }
  Eigenkleid::internal::GraphicsPtr object(const std::string& code) {
    // A name is read without a program, so that it can also be used while one runs.
    return Eigenkleid::internal::graphicsOf(in.hasVar(code) ? in.var(code) : in.eval(code + ";"));
  }
  uint64_t id(const std::string& code) { return object(code)->id; }
  void post(Event e) { in.uiQueue()->post(std::move(e)); }
  // Posts and runs an event as at the prompt.
  void act(Event e) {
    post(std::move(e));
    in.runEvents();
  }
  // Each function runs once, at the first refresh after the events of the one before are done.
  void steps(std::vector<std::function<void()>> list) {
    auto next = std::make_shared<size_t>(0);
    auto all = std::make_shared<std::vector<std::function<void()>>>(std::move(list));
    backend->onRefresh = [this, next, all] {
      if (*next < all->size() && !in.uiQueue()->size()) (*all)[(*next)++]();
    };
  }
  void rectIs(const std::string& code, double x, double y, double w, double h) {
    const Eigenkleid::ui::Rect r = Eigenkleid::ui::rect(*object(code));
    EXPECT_NEAR(r.x, x, 1e-9) << code;
    EXPECT_NEAR(r.y, y, 1e-9) << code;
    EXPECT_NEAR(r.width, w, 1e-9) << code;
    EXPECT_NEAR(r.height, h, 1e-9) << code;
  }
};

TEST_F(Ui, CallbackForms) {
  in.eval("f = figure; n = 0; b = uicontrol(f, 'Callback', @(s, e) assignin('base', 'n', {s, e}));");
  act(Event::action(id("b")));
  EXPECT_TRUE(holds("isequal(n{1}, b) && isequal(n{2}.Source, b) && strcmp(n{2}.EventName, 'Action')"));
  in.eval("set(b, 'Callback', {@(s, e, k, m) assignin('base', 'n', k + m), 3, 4});");
  act(Event::action(id("b")));
  EXPECT_EQ(number("n"), 7);
  in.eval("set(b, 'Callback', 'n = 11; o = gcbo; g = gcbf;');");
  act(Event::action(id("b")));
  EXPECT_TRUE(holds("n == 11 && isequal(o, b) && isequal(g, f) && isempty(gcbo) && isempty(gcbf)"));
  EXPECT_TRUE(shown.empty()) << shown;
}

TEST_F(Ui, ErrorsInCallbacksAreReported) {
  in.eval("f = figure; k = 0; b = uicontrol(f, 'Callback', @(s, e) error('my:id', 'no luck'));");
  steps({[&] { post(Event::action(id("b"))); }, [&] { post(Event::close(id("f"))); }});
  in.eval("x = 1:4; y = x(end); uiwait(f); k = x(end);");
  EXPECT_NE(shown.find("Callback of uicontrol: no luck"), std::string::npos) << shown;
  EXPECT_EQ(number("k"), 4);
}

TEST_F(Ui, EventsRunBetweenStatementsButNotInsideCallbacks) {
  in.eval(
      "f = figure; log = ''; a = uicontrol(f, 'Callback', 'log = [log ''a'']; el_uipost(b, ''Action''); log = [log "
      "''A''];'); "
      "b = uicontrol(f, 'Callback', 'log = [log ''b''];');");
  post(Event::action(id("a")));
  in.eval("x = 1; y = 2;");
  EXPECT_EQ(text("log"), "aAb");
  in.eval("log = ''; set(a, 'Callback', 'log = [log ''a'']; el_uipost(b, ''Action''); drawnow; log = [log ''A''];');");
  act(Event::action(id("a")));
  EXPECT_EQ(text("log"), "abA");
  in.eval("log = ''; set(a, 'Interruptible', 'off');");
  act(Event::action(id("a")));
  in.runEvents();
  EXPECT_EQ(text("log"), "aAb");
  in.eval("log = ''; set(b, 'BusyAction', 'cancel');");
  act(Event::action(id("a")));
  in.runEvents();
  EXPECT_EQ(text("log"), "aA");
  in.eval("log = ''; el_uipost(b, 'Action'); drawnow nocallbacks");
  in.eval("drawnow");
  EXPECT_EQ(text("log"), "b");
}

TEST_F(Ui, OldControls) {
  in.eval(
      "f = figure; n = 0; c = 'n = n + 1;'; s = uicontrol(f, 'Style', 'slider', 'Min', -5, 'Max', 5, 'Callback', c); "
      "e = uicontrol('Parent', f, 'Style', 'edit', 'Callback', c); t = uicontrol(f, 'Style', 'togglebutton', "
      "'Callback', c); "
      "k = uicontrol(f, 'Style', 'checkbox', 'Min', 2, 'Max', 7, 'Value', 2, 'Callback', c); "
      "p = uicontrol(f, 'Style', 'popupmenu', 'String', 'one|two|three', 'Value', 1, 'Callback', c); "
      "l = uicontrol(f, 'Style', 'listbox', 'String', {'a', 'b', 'c'}, 'Max', 3, 'Callback', c);");
  act(Event::changed(id("s"), Array::scalar(99)));
  act(Event::changed(id("e"), Array::chars("12.5")));
  act(Event::changed(id("t"), Array::scalar(1)));
  act(Event::action(id("k")));
  act(Event::changed(id("p"), Array::scalar(3)));
  act(Event::changed(id("l"), in.eval("[1 3];")));
  EXPECT_TRUE(
      holds("n == 6 && s.Value == 5 && strcmp(e.String, '12.5') && t.Value == 1 && k.Value == 7 && p.Value == 3 "
            "&& isequal(l.Value, [1 3])"));
  act(Event::changed(id("p"), Array::scalar(4)));
  in.eval("set(e, 'Enable', 'off');");
  act(Event::changed(id("e"), Array::chars("x")));
  EXPECT_TRUE(holds("n == 6 && p.Value == 3 && strcmp(e.String, '12.5')"));
  in.eval("set(e, 'Enable', 'on', 'Max', 3);");
  act(Event::changed(id("e"), Array::chars("ab\ncde")));
  EXPECT_TRUE(holds("isequal(e.String, ['ab '; 'cde'])"));
  act(Event::action(99999999));
  EXPECT_EQ(errorOf("uicontrol(f, 'Style', 'nothing')"), "Eigenkleid:uicontrol:badStyle");
  EXPECT_TRUE(holds("numel(findobj(f, 'Type', 'uicontrol')) == 6 && isequal(findobj(f, 'Style', 'edit'), e)"));
  const Eigenkleid::ui::View v = Eigenkleid::ui::view(*object("p"));
  EXPECT_EQ(v.kind, Eigenkleid::ui::View::Kind::Popup);
  EXPECT_EQ(v.items, (std::vector<std::string>{"one", "two", "three"}));
  EXPECT_EQ(v.selected, std::vector<int>{3});
}

TEST_F(Ui, ContinuousSlider) {
  in.eval(
      "f = figure; v = []; s = uicontrol(f, 'Style', 'slider'); "
      "addlistener(s, 'ContinuousValueChange', @(h, e) assignin('base', 'v', get(h, 'Value')));");
  post(Event::changing(id("s"), Array::scalar(0.25)));
  post(Event::changing(id("s"), Array::scalar(0.5)));
  EXPECT_EQ(in.uiQueue()->size(), 1u);
  in.runEvents();
  EXPECT_EQ(number("v"), 0.5);
}

TEST_F(Ui, ButtonGroups) {
  in.eval(
      "f = figure; ev = []; n = 0; g = uibuttongroup(f, 'SelectionChangedFcn', @(s, e) assignin('base', 'ev', e)); "
      "a = uicontrol(g, 'Style', 'radiobutton'); b = uicontrol(g, 'Style', 'radiobutton');");
  EXPECT_TRUE(holds("a.Value == 1 && b.Value == 0 && isequal(g.SelectedObject, a)"));
  act(Event::changed(id("b"), Array::scalar(1)));
  EXPECT_TRUE(holds("a.Value == 0 && b.Value == 1 && isequal(ev.OldValue, a) && isequal(ev.NewValue, b)"));
  act(Event::changed(id("b"), Array::scalar(0)));
  EXPECT_TRUE(holds("b.Value == 1"));
  in.eval("ev = []; set(a, 'Value', 1);");
  EXPECT_TRUE(holds("b.Value == 0 && isequal(g.SelectedObject, a) && isempty(ev)"));
  in.eval("g.SelectedObject = b;");
  EXPECT_TRUE(holds("a.Value == 0 && b.Value == 1"));
}

TEST_F(Ui, Menus) {
  in.eval(
      "f = figure; n = 0; m = uimenu(f, 'Text', '&File'); q = uimenu(m, 'Label', 'Quit', 'Callback', 'n = 1;'); "
      "r = uimenu(m, 'Text', 'Run', 'MenuSelectedFcn', @(s, e) assignin('base', 'n', 2), 'Separator', 'on'); "
      "c = uicontextmenu(f); x = uimenu(c, 'Text', 'Copy'); set(f, 'UIContextMenu', c);");
  act(Event::action(id("q")));
  EXPECT_EQ(number("n"), 1);
  act(Event::action(id("r")));
  EXPECT_TRUE(holds("n == 2 && q.Position == 1 && r.Position == 2 && isequal(f.ContextMenu, c)"));
  in.eval("r.Position = 1;");
  EXPECT_TRUE(holds("q.Position == 2 && r.Position == 1 && strcmp(q.Text, 'Quit')"));
  EXPECT_EQ(errorOf("uicontrol(m)"), "Eigenkleid:hg:badParent");
}

TEST_F(Ui, FigureCallbacks) {
  in.eval(
      "f = figure('Position', [10 20 200 100]); log = {}; p = @(n) @(s, e) assignin('base', 'log', [evalin('base', "
      "'log') {n}]); "
      "set(f, 'WindowButtonDownFcn', p('down'), 'WindowButtonMotionFcn', p('move'), 'WindowButtonUpFcn', p('up'), "
      "'KeyPressFcn', @(s, e) assignin('base', 'k', e), 'SizeChangedFcn', p('size')); "
      "ax = axes('Parent', f, 'Units', 'normalized', 'Position', [0 0 1 1], 'XLim', [0 10], 'YLim', [0 1], "
      "'ButtonDownFcn', p('axes'));");
  act(Event::mouse(Kind::ButtonDown, id("f"), 100, 25, 3));
  EXPECT_TRUE(
      holds("isequal(log, {'down', 'axes'}) && strcmp(f.SelectionType, 'alt') && isequal(f.CurrentPoint, [101 26]) "
            "&& isequal(ax.CurrentPoint(1, 1:2), [5 0.25]) && isequal(f.CurrentObject, ax)"));
  post(Event::mouse(Kind::Motion, id("f"), 1, 1));
  post(Event::mouse(Kind::Motion, id("f"), 2, 1));
  act(Event::mouse(Kind::ButtonUp, id("f"), 2, 1));
  EXPECT_TRUE(holds("isequal(log(3:end), {'move', 'up'})"));
  Event k = Event::keyDown(id("f"), "a", "a");
  k.modifiers = {"shift"};
  act(k);
  EXPECT_TRUE(holds("strcmp(k.Key, 'a') && isequal(k.Modifier, {'shift'}) && strcmp(f.CurrentCharacter, 'a')"));
  in.eval("log = {};");
  act(Event::resize(id("f"), 300, 150));
  EXPECT_TRUE(holds("isequal(log, {'size'}) && isequal(f.Position, [10 20 300 150])"));
  in.eval("f.Position = [0 0 300 150]; f.Position(3) = 310; x = 1;");
  EXPECT_TRUE(holds("numel(log) == 2"));
}

TEST_F(Ui, SizeOfPanels) {
  in.eval(
      "f = figure('Position', [1 1 200 100]); n = 0; p = uipanel(f, 'Position', [0 0 0.5 1], 'SizeChangedFcn', 'n = n "
      "+ 1;'); "
      "q = uipanel(f, 'Units', 'pixels', 'Position', [1 1 9 9], 'ResizeFcn', 'n = n + 100;');");
  act(Event::resize(id("f"), 400, 100));
  EXPECT_EQ(number("n"), 1);
}

TEST_F(Ui, CreateDeleteAndClose) {
  in.eval(
      "log = {}; add = @(n) @(s, e) assignin('base', 'log', [evalin('base', 'log') {[n ' ' s.Tag]}]); "
      "f = figure('Tag', 'F', 'CreateFcn', add('make'), 'DeleteFcn', add('drop')); "
      "a = axes('Parent', f, 'Tag', 'A', 'CreateFcn', add('make'), 'DeleteFcn', add('drop')); "
      "c = uicontrol(f, 'Tag', 'C', 'DeleteFcn', add('drop')); delete(c); close(f);");
  EXPECT_TRUE(holds("isequal(log, {'make F', 'make A', 'drop C', 'drop A', 'drop F'})"));
  in.eval("f = figure('CloseRequestFcn', 'k = 1;'); close(f);");
  EXPECT_TRUE(holds("k == 1 && ishandle(f)"));
  act(Event::close(id("f")));
  EXPECT_TRUE(holds("ishandle(f)"));
  in.eval("set(f, 'CloseRequestFcn', @(s, e) delete(s));");
  act(Event::close(id("f")));
  EXPECT_FALSE(holds("ishandle(f)"));
  in.eval("f = figure('CloseRequestFcn', ''); close(f, 'force');");
  EXPECT_FALSE(holds("ishandle(f)"));
  in.eval("f = figure('DeleteFcn', @(s, e) delete(s)); delete(f);");
  EXPECT_FALSE(holds("ishandle(f)"));
}

TEST_F(Ui, ListenersOfProperties) {
  in.eval(
      "ax = axes; n = 0; e = []; l = addlistener(ax, 'XLim', 'PostSet', @(s, q) assignin('base', 'e', q)); "
      "m = addlistener(ax, {'YLim', 'LineWidth'}, 'PostSet', @(s, q) evalin('base', 'n = n + 1;')); "
      "ax.XLim = [2 3];");
  EXPECT_TRUE(holds(
      "isequal(e.AffectedObject, ax) && isequal(e.AffectedObject.XLim, [2 3]) && strcmp(e.PropertyName, 'XLim')"));
  in.eval("ylim(ax, [0 4]); set(ax, 'LineWidth', 2); set(ax, 'LineWidth', 2);");
  EXPECT_EQ(number("n"), 2);
  in.eval("ax.XAxis.Limits = [7 8];");
  EXPECT_TRUE(holds("isequal(e.AffectedObject.XLim, [7 8])"));
  in.eval("e = []; l.Enabled = false; ax.XLim = [0 1]; m.delete; ax.YLim = [0 1];");
  EXPECT_TRUE(holds("isempty(e) && n == 2 && ~isvalid(m)"));
  // A listener that changes its own property, and two that change each other, come to an end.
  in.eval(
      "q = addlistener(ax, 'FontSize', 'PostSet', @(s, e) set(ax, 'FontSize', get(ax, 'FontSize') + 1)); ax.FontSize = "
      "20;");
  EXPECT_EQ(number("ax.FontSize"), 21);
  EXPECT_EQ(errorOf("addlistener(ax, 'XLim', 'PreSet', @(s, e) 1);"), "Eigenkleid:addlistener:badEvent");
  EXPECT_EQ(errorOf("addlistener(ax, 'Nothing', 'PostSet', @(s, e) 1);"), "Eigenkleid:class:InvalidProperty");
}

TEST_F(Ui, MarkedClean) {
  in.eval(
      "ax = axes; n = 0; l = addlistener(ax, 'MarkedClean', @(s, e) evalin('base', 'n = n + 1;')); drawnow; drawnow;");
  EXPECT_EQ(number("n"), 0);
  in.eval("line(ax, [1 2], [3 4]); drawnow; drawnow;");
  EXPECT_EQ(number("n"), 1);
}

TEST_F(Ui, ChangeMarks) {
  in.eval("f = figure; ax = axes; h = plot(1:3); g = figure;");
  const auto f = object("f"), g = object("g"), h = object("h");
  const uint64_t before = f->treeRevision, other = g->treeRevision;
  const size_t n = backend->refreshes();
  in.eval("drawnow;");
  EXPECT_EQ(backend->refreshes(), n + 1);
  in.eval("h.YData = [4 5 6];");
  EXPECT_GT(f->treeRevision, before);
  EXPECT_EQ(h->revision, f->treeRevision);
  EXPECT_LT(f->revision, f->treeRevision);
  EXPECT_EQ(g->treeRevision, other);
  in.eval("title(ax, 'x');");
  EXPECT_GT(f->treeRevision, h->revision);
}

// A dialog with a plot, buttons for a factor, a toggle button, an entry field and a slider.
const char dialogSource[] = R"(
function [y, f] = scaleDialog(x)
  k = 1; flip = false; y = x; f = figure('Name', 'Scale'); ax = axes('Parent', f, 'Position', [0.1 0.4 0.7 0.5]); h = plot(ax, x);
  place = @(r) {'Parent', f, 'Units', 'normalized', 'Position', r};
  for q = {{'x1', 1}, {'x10', 10}}
    p = place([0.1 * q{1}{2}^0.5 0.2 0.1 0.05]); uicontrol(p{:}, 'Style', 'pushbutton', 'String', q{1}{1}, 'Callback', {@factor, q{1}{2}});
  end
  p = place([0.85 0.8 0.1 0.05]); uicontrol(p{:}, 'Style', 'togglebutton', 'String', 'flip', 'Tag', 'flip', 'Callback', @turn);
  p = place([0.1 0.1 0.1 0.05]); field = uicontrol(p{:}, 'Style', 'edit', 'Tag', 'field', 'String', '1', 'Callback', @typed);
  p = place([0.3 0.1 0.5 0.05]); bar = uicontrol(p{:}, 'Style', 'slider', 'Tag', 'bar', 'Min', 0, 'Max', 20, 'Value', 1, 'Callback', @moved);
  p = place([0.85 0.1 0.1 0.05]); uicontrol(p{:}, 'Style', 'pushbutton', 'String', 'done', 'Callback', @(s, e) uiresume(f));
  uiwait(f);
  if ishandle(f), delete(f); end
  function factor(~, ~, v), k = v; update(); end
  function turn(s, ~), flip = get(s, 'Value') > 0; update(); end
  function typed(s, ~), v = str2double(get(s, 'String')); if isfinite(v), k = v; end, update(); end
  function moved(s, ~), k = get(s, 'Value'); update(); end
  function update()
    y = k * x; if flip, y = -y; end, set(h, 'YData', y); set(field, 'String', num2str(k)); set(bar, 'Value', k); drawnow nocallbacks;
  end
end)";

TEST_F(Ui, DialogWithButtonsAndSlider) {
  in.eval(dialogSource);
  auto call = [&](const char* name, std::vector<Array> a) { return in.call(name, std::move(a)).at(0); };
  auto found = [&](const char* key, const char* value) {
    return call("findobj", {call("gcf", {}), Array::chars(key), Array::chars(value)});
  };
  auto control = [&](const char* key, const char* value) {
    return Eigenkleid::internal::graphicsOf(found(key, value))->id;
  };
  std::vector<std::string> values;
  auto note = [&] {
    values.push_back(
        call("sprintf", {Array::chars("%g "), call("get", {found("Type", "line"), Array::chars("YData")})}).text());
  };
  steps({[&] { post(Event::action(control("String", "x10"))); },
         [&] {
           note();
           post(Event::changed(control("Tag", "bar"), Array::scalar(3)));
         },
         [&] {
           note();
           post(Event::changed(control("Tag", "flip"), Array::scalar(1)));
           post(Event::changed(control("Tag", "field"), Array::chars("2.5")));
           post(Event::action(control("String", "done")));
         }});
  in.eval("[y, f] = scaleDialog([1 2]);");
  EXPECT_TRUE(holds("isequal(y, [-2.5 -5]) && ~ishandle(f)"));
  ASSERT_GE(values.size(), 2u);
  EXPECT_EQ(values[0], "10 20 ");
  EXPECT_EQ(values[1], "3 6 ");
  EXPECT_TRUE(shown.empty()) << shown;
}

TEST_F(Ui, EventsFromAnotherThread) {
  in.eval("f = figure; n = 0; b = uicontrol(f, 'Callback', 'n = n + 1; if n == 200, uiresume(f); end');");
  const uint64_t b = id("b");
  std::thread user([queue = in.uiQueue(), b] {
    for (int k = 0; k < 200; ++k) queue->post(Event::action(b));
  });
  in.eval("uiwait(f);");
  user.join();
  EXPECT_EQ(number("n"), 200);
}

// Asks for an interrupt again and again while it exists.
struct Interrupter {
  std::atomic<bool> stop{false};
  std::thread thread;
  template <typename In>
  explicit Interrupter(In& in)
      : thread([this, &in] {
          while (!stop) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            in.requestInterrupt();
          }
        }) {}
  ~Interrupter() {
    stop = true;
    thread.join();
  }
};

TEST_F(Ui, InterruptEndsAWait) {
  in.eval("f = figure; n = 0;");
  backend->onRequest = [&](const Request&) { in.requestInterrupt(); };
  EXPECT_EQ(errorOf("inputdlg('x')"), "Eigenkleid:interrupted");
  EXPECT_EQ(backend->cancelled(), std::vector<uint64_t>{backend->requests().at(0).id});
  Interrupter user(in);
  for (const char* code : {"uiwait(f)", "waitfor(f)", "ginput(1)", "pause(1000)"})
    EXPECT_EQ(errorOf(code), "Eigenkleid:interrupted") << code;
}

TEST_F(Ui, InterruptEndsAProgram) {
  Interrupter user(in);
  for (const char* code : {"while true, end", "while true, try, while true, n = 1; end, catch, end, end",
                           "cellfun(@(x) x, cell(1, 1e7), 'ErrorHandler', @(varargin) 0, 'UniformOutput', false);",
                           "try, eval('while true, end', 'k = 2;'); catch, while true, end, end"})
    EXPECT_EQ(errorOf(code), "Eigenkleid:interrupted") << code;
}

TEST_F(Ui, ExitInACallback) {
  in.eval("f = figure; b = uicontrol(f, 'Callback', @(s, e) exit(3));");
  post(Event::action(id("b")));
  try {
    in.eval("uiwait(f);");
    ADD_FAILURE() << "exit did not end the program";
  } catch (const Eigenkleid::ExitRequest& e) {
    EXPECT_EQ(e.code(), 3);
  }
  EXPECT_EQ(number("1 + 1"), 2);
}

TEST_F(Ui, InterruptWithoutAProgram) {
  EXPECT_FALSE(in.requestInterrupt());
  in.eval("n = 0; for k = 1:10, n = n + 1; end");
  EXPECT_EQ(number("n"), 10);
}

TEST_F(Ui, NumbersOfEvents) {
  in.eval("f = figure; s = uicontrol(f, 'Style', 'slider', 'Max', 10);");
  auto& q = *in.uiQueue();
  std::vector<uint64_t> seen;
  backend->onRefresh = [&] { seen.push_back(q.done()); };
  const uint64_t start = q.done(), slider = id("s");
  EXPECT_EQ(q.post(Event::changed(slider, Array::scalar(3))), start + 1);
  EXPECT_EQ(q.post(Event::changed(slider, Array::scalar(4))), start + 2);
  EXPECT_EQ(q.done(), start);
  in.runEvents();
  EXPECT_EQ(q.done(), start + 2);
  EXPECT_EQ(seen.front(), start + 1);
  EXPECT_EQ(seen.back(), start + 2);
  // An event that changes nothing is reported too.
  seen.clear();
  q.post(Event::action(1u << 30));
  in.runEvents();
  ASSERT_EQ(seen.size(), 1u);
  EXPECT_EQ(seen[0], start + 3);
}

TEST_F(Ui, WaitFor) {
  in.eval(
      "f = figure; b = uicontrol(f, 'Callback', 'set(b, ''UserData'', get(b, ''UserData'') + 1);', 'UserData', 0);");
  auto press = [&] { post(Event::action(id("b"))); };
  steps({press});
  in.eval("waitfor(b, 'UserData'); x = b.UserData; b.Tag = 'q';");
  steps({press, press, press});
  in.eval("waitfor(b, 'UserData', 4); y = b.UserData;");
  EXPECT_TRUE(holds("x == 1 && y == 4"));
  steps({[&] { post(Event::close(id("f"))); }});
  in.eval("f.Name = 'x'; waitfor(f);");
  EXPECT_TRUE(holds("~ishandle(f)"));
  in.eval("f = figure; waitfor(f, 'Name', 'z', 'Timeout', 0.01);");
}

TEST_F(Ui, Ginput) {
  in.eval(
      "f = figure('Position', [1 1 100 100], 'WindowButtonDownFcn', 'error(''not now'')'); "
      "a = axes('Position', [0 0 0.5 1], 'XLim', [0 5], 'YLim', [1 1000], 'YScale', 'log'); "
      "b = axes('Position', [0.5 0 0.5 1], 'XLim', [0 5], 'YLim', [0 10], 'XDir', 'reverse');");
  steps({[&] {
    post(Event::mouse(Kind::ButtonDown, id("f"), 25, 50));
    post(Event::mouse(Kind::ButtonUp, id("f"), 25, 50));
    post(Event::mouse(Kind::ButtonDown, id("f"), 60, 50, 3));
    post(Event::keyDown(id("f"), "q", "q"));
    post(Event::keyDown(id("f"), "\r", "return"));
  }});
  in.eval("[x, y, k] = ginput;");
  EXPECT_TRUE(
      holds("max(abs(x - [2.5; 4; 4])) < 1e-9 && max(abs(y - [sqrt(1000); 5; 5])) < 1e-9 && isequal(k, [1; 3; "
            "double('q')])"));
  steps({[&] { post(Event::mouse(Kind::ButtonDown, id("f"), 25, 50)); }});
  in.eval("figure(f); f.Name = 'again'; p = ginput(1);");
  EXPECT_TRUE(holds("isequal(size(p), [1 2]) && isequal(gca, a)"));
  EXPECT_TRUE(shown.empty()) << shown;
  steps({[&] { post(Event::close(id("f"))); }});
  EXPECT_EQ(errorOf("f.Name = 'end'; ginput(1);"), "Eigenkleid:ginput:figureClosed");
}

TEST_F(Ui, WaitForButtonPress) {
  in.eval("f = figure;");
  steps({[&] { post(Event::keyDown(id("f"), "a", "a")); }});
  EXPECT_EQ(number("k = waitforbuttonpress"), 1);
  steps({[&] { post(Event::mouse(Kind::ButtonDown, id("f"), 5, 5)); }});
  in.eval("f.Name = 'x';");
  EXPECT_EQ(number("k = waitforbuttonpress"), 0);
}

TEST_F(Ui, PauseWaitsForAKey) {
  in.eval("f = figure; n = 0; b = uicontrol(f, 'Interruptible', 'off', 'Callback', 'pause; n = n + 1;');");
  steps({[&] { post(Event::mouse(Kind::ButtonDown, id("f"), 5, 5)); }, [&] { post(Event::keyDown(0, "a", "a")); }});
  in.eval("pause; f.Name = 'x';");
  steps({[&] { post(Event::keyDown(id("f"), "a", "a")); }});
  act(Event::action(id("b")));
  EXPECT_EQ(number("n"), 1);
  in.eval("pause off; pause; pause on;");
  backend->onRefresh = [&] { in.requestInterrupt(); };
  EXPECT_EQ(errorOf("f.Name = 'y'; pause"), "Eigenkleid:interrupted");
  Interp bare;
  bare.eval("pause;");
}

TEST_F(Ui, FileDialogs) {
  backend->onRequest = [&](const Request& r) {
    if (r.kind == Request::Kind::Folder)
      post(Event::cancel(r.id));
    else
      post(Event::reply(
          r.id, r.multiple ? std::vector<std::string>{"/d/a.m", "/d/b.m"} : std::vector<std::string>{"/d/e/c.txt"},
          {2}));
  };
  in.eval(
      "[f, d, i] = uigetfile({'*.m', 'Programs'; '*.txt', 'Texts'}, 'Open it', '/start/x.m'); "
      "[g, h] = uigetfile('*.m', 'MultiSelect', 'on'); q = uigetdir('/tmp', 'Where'); [s, t] = uiputfile('*.csv');");
  EXPECT_TRUE(
      holds("strcmp(f, 'c.txt') && strcmp(d, '/d/e/') && i == 2 && isequal(g, {'a.m', 'b.m'}) && strcmp(h, '/d/') && "
            "isequal(q, 0) && strcmp([t s], '/d/e/c.txt')"));
  const Request& r = backend->requests().at(0);
  EXPECT_EQ(r.kind, Request::Kind::OpenFile);
  EXPECT_EQ(r.title, "Open it");
  EXPECT_EQ(r.path, "/start/x.m");
  ASSERT_EQ(r.filters.size(), 3u);
  EXPECT_EQ(r.filters[0].pattern, "*.m");
  EXPECT_EQ(r.filters[0].name, "Programs");
  EXPECT_EQ(r.filters[2].pattern, "*");
  EXPECT_EQ(backend->requests().at(3).kind, Request::Kind::SaveFile);
}

TEST_F(Ui, Questions) {
  backend->onRequest = [&](const Request& r) {
    if (r.kind == Request::Kind::Input) post(Event::reply(r.id, {"5", "six"}));
    if (r.kind == Request::Kind::Question) post(Event::reply(r.id, {r.items.at(1)}));
    if (r.kind == Request::Kind::List) post(Event::reply(r.id, {}, {1, 3}));
  };
  in.eval(
      "c = inputdlg({'a', 'b'}, 'Title', [1 40; 3 40], {'1', '2'}); q = questdlg('Go?', 'T', 'Left', 'Right', 'Left'); "
      "r = questdlg('Go?'); [s, ok] = listdlg('ListString', {'x', 'y', 'z'}, 'PromptString', 'Choose');");
  EXPECT_TRUE(
      holds("isequal(c, {'5'; 'six'}) && strcmp(q, 'Right') && strcmp(r, 'No') && isequal(s, [1 3]) && ok == 1"));
  EXPECT_EQ(backend->requests().at(0).lines, (std::vector<int>{1, 3}));
  EXPECT_EQ(backend->requests().at(0).defaults, (std::vector<std::string>{"1", "2"}));
  EXPECT_EQ(backend->requests().at(1).items, (std::vector<std::string>{"Left", "Right"}));
  EXPECT_EQ(backend->requests().at(2).defaults, std::vector<std::string>{"Yes"});
  backend->onRequest = [&](const Request& r) { post(Event::cancel(r.id)); };
  in.eval("c = inputdlg('a'); q = questdlg('Go?'); [s, ok] = listdlg('ListString', {'x'});");
  EXPECT_TRUE(holds("isempty(c) && iscell(c) && isempty(q) && ischar(q) && isempty(s) && ok == 0"));
}

TEST_F(Ui, MessageBoxes) {
  in.eval("h = msgbox({'one', 'two'}, 'Note', 'help', 'modal'); e = errordlg('bad');");
  const Request& r = backend->requests().at(0);
  EXPECT_EQ(r.text, "one\ntwo");
  EXPECT_EQ(r.icon, "help");
  EXPECT_TRUE(r.modal);
  EXPECT_EQ(r.figure, id("h"));
  EXPECT_FALSE(backend->requests().at(1).modal);
  EXPECT_EQ(backend->requests().at(1).title, "Error Dialog");
  post(Event::reply(r.id, {}));
  in.eval("uiwait(h); k = ishandle(h); delete(e);");
  EXPECT_FALSE(holds("k"));
  EXPECT_EQ(backend->cancelled(), std::vector<uint64_t>{backend->requests().at(1).id});
}

TEST_F(Ui, WrongInputOfMessages) {
  for (const char* code : {"msgbox(1)", "msgbox('a', 1)", "msgbox('a', 'b', {1})", "msgbox('a', 'b', 'bird')",
                           "msgbox('a', 'b', 'custom')", "waitbar(0.5, struct())"})
    EXPECT_NE(errorOf(code), "") << code;
  EXPECT_TRUE(backend->requests().empty());
  EXPECT_TRUE(holds("isempty(findall(groot, 'Type', 'figure')) && isequal(getpixelposition(groot), [0 0 0 0])"));
}

TEST_F(Ui, Waitbar) {
  in.eval(
      "h = waitbar(0.25, 'Wait', 'Name', 'Bar'); p = findall(h, 'Type', 'patch'); a = max(p.XData); waitbar(0.75, h, "
      "'More'); "
      "b = max(p.XData); waitbar(1); c = max(p.XData); t = get(get(findall(h, 'Type', 'axes'), 'Title'), 'String'); "
      "close(h);");
  EXPECT_TRUE(holds("isequal([a b c], [0.25 0.75 1]) && strcmp(t, 'More') && ~ishandle(h)"));
}

TEST_F(Ui, GuiData) {
  in.eval(
      "f = figure; p = uipanel(f, 'Tag', 'p'); b = uicontrol(p, 'Tag', 'b'); c = uicontrol(p, 'Tag', 'b'); "
      "guidata(b, struct('x', 5)); d = guidata(f); h = guihandles(b);");
  EXPECT_TRUE(holds("d.x == 5 && isequal(h.p, p) && numel(h.b) == 2 && isempty(guidata(figure))"));
}

TEST_F(Ui, UnitsAndPlaces) {
  in.eval(
      "f = figure('Position', [1 1 500 400]); u = uicontrol(f, 'Units', 'normalized', 'Position', [0.1 0.2 0.3 0.4]); "
      "u.Units = 'pixels'; a = u.Position; u.Units = 'inches'; b = u.Position; u.Units = 'normalized'; c = "
      "u.Position;");
  EXPECT_TRUE(
      holds("max(abs(a - [51 81 150 160])) < 1e-9 && max(abs(b - [50 80 150 160] / 96)) < 1e-9 && "
            "max(abs(c - [0.1 0.2 0.3 0.4])) < 1e-9"));
  in.eval(
      "p = uipanel(f, 'Units', 'pixels', 'Position', [101 51 202 102]); w = uicontrol(p, 'Units', 'normalized', "
      "'Position', [0 0.5 0.5 0.5]);");
  rectIs("w", 0, 50, 100, 50);
  const Eigenkleid::ui::Rect r = Eigenkleid::ui::rectInFigure(*object("w"));
  EXPECT_EQ(r.x, 101);
  EXPECT_EQ(r.y, 101);
  EXPECT_TRUE(holds("isequal(getpixelposition(w, true), [102 102 100 50])"));
  EXPECT_EQ(errorOf("u.Units = 'miles';"), "Eigenkleid:hg:badUnits");
  EXPECT_EQ(errorOf("u.Position = [1 2 3];"), "Eigenkleid:hg:badPosition");
}

TEST_F(Ui, GridLayout) {
  in.eval(
      "f = uifigure('Position', [100 100 420 320]); g = uigridlayout(f, [3 2]); g.RowHeight = {40, 'fit', '1x'}; "
      "g.ColumnWidth = {'1x', '3x'}; g.Padding = [10 20 10 30]; g.RowSpacing = 5; g.ColumnSpacing = 20; "
      "a = uibutton(g); b = uilabel(g); c = uilabel(g, 'Text', 'x', 'FontSize', 12); d = uislider(g); "
      "e = uiaxes(g); e.Layout.Row = 3; e.Layout.Column = [1 2];");
  // Width: 420 - 20 - 20 = 380, in parts of 95 and 285. Height: 320 - 50 - 10 = 260 = 40 + 44 (the slider) + 176.
  rectIs("a", 10, 250, 95, 40);
  rectIs("b", 125, 250, 285, 40);
  rectIs("c", 10, 201, 95, 44);
  rectIs("d", 125, 201, 285, 44);
  rectIs("e", 10, 20, 400, 176);
  EXPECT_TRUE(
      holds("isequal(b.Position, [126 251 285 40]) && b.Layout.Row == 1 && b.Layout.Column == 2 && c.Layout.Row == 2"));
  in.eval("n = uigridlayout(g, [1 1]); n.Layout.Row = 1; n.Layout.Column = 1; q = uicheckbox(n);");
  rectIs("q", 10, 10, 75, 20);
  in.eval("g.ColumnWidth{1} = 100;");
  rectIs("b", 130, 250, 280, 40);
  // A component after the last cell makes a new row.
  in.eval("g = uigridlayout(uifigure, [1 1]); uilabel(g); z = uilabel(g);");
  EXPECT_TRUE(holds("z.Layout.Row == 2 && isequal(g.RowHeight, {'1x', '1x'})"));
  EXPECT_EQ(errorOf("g.RowHeight = {'wide'};"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("z.Layout.Row = 0;"), "Eigenkleid:ui:badValue");
}

TEST_F(Ui, NewControls) {
  in.eval(
      "f = uifigure; ev = []; note = @(s, e) assignin('base', 'ev', e); "
      "b = uibutton(f, 'Text', 'Go', 'ButtonPushedFcn', note); s = uibutton(f, 'state', 'ValueChangedFcn', note); "
      "t = uieditfield(f, 'Value', 'abc', 'ValueChangedFcn', note, 'ValueChangingFcn', note); "
      "n = uieditfield(f, 'numeric', 'Value', 150, 'Limits', [0 200], 'ValueChangedFcn', note); "
      "c = uicheckbox(f, 'ValueChangedFcn', note); w = uislider(f, 'Limits', [-1 1], 'ValueChangingFcn', note); "
      "d = uidropdown(f, 'Items', {'r', 'g'}, 'ItemsData', [10 20], 'ValueChangedFcn', note); x = uitextarea(f);");
  act(Event::action(id("b")));
  EXPECT_TRUE(holds("strcmp(ev.EventName, 'ButtonPushed') && isequal(ev.Source, b)"));
  act(Event::action(id("s")));
  EXPECT_TRUE(holds("s.Value && islogical(s.Value) && ev.Value && ~ev.PreviousValue"));
  act(Event::changing(id("t"), Array::chars("abcd")));
  EXPECT_TRUE(holds("strcmp(ev.Value, 'abcd') && strcmp(t.Value, 'abc')"));
  act(Event::changed(id("t"), Array::chars("abcde")));
  EXPECT_TRUE(holds("strcmp(ev.PreviousValue, 'abc') && strcmp(t.Value, 'abcde')"));
  act(Event::changed(id("n"), Array::chars(" 12.5 ")));
  EXPECT_TRUE(holds("n.Value == 12.5 && ev.PreviousValue == 150"));
  const uint64_t before = object("n")->revision;
  act(Event::changed(id("n"), Array::chars("999")));
  act(Event::changed(id("n"), Array::chars("12x")));
  EXPECT_TRUE(holds("n.Value == 12.5"));
  EXPECT_GT(object("n")->revision, before);
  act(Event::changed(id("c"), Array::scalar(1)));
  EXPECT_TRUE(holds("c.Value && ev.Value"));
  act(Event::changing(id("w"), Array::scalar(0.5)));
  EXPECT_TRUE(holds("ev.Value == 0.5 && w.Value == 0"));
  act(Event::changed(id("w"), Array::scalar(4)));
  EXPECT_TRUE(holds("w.Value == 1"));
  act(Event::changed(id("d"), Array::scalar(2)));
  EXPECT_TRUE(holds("d.Value == 20 && ev.Value == 20 && ev.PreviousValue == 10 && d.ValueIndex == 2"));
  act(Event::changed(id("x"), Array::chars("one|1\ntwo")));
  EXPECT_TRUE(holds("isequal(x.Value, {'one|1'; 'two'})"));
  in.eval("d.ItemsData = []; d.Items = {'u', 'v'};");
  EXPECT_TRUE(holds("strcmp(d.Value, 'u')"));
  EXPECT_EQ(errorOf("n.Value = 500;"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("d.Value = 'none';"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("w.Limits = [3 1];"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(Eigenkleid::ui::view(*object("n")).text, "12.5");
  EXPECT_TRUE(holds("isempty(findobj('Type', 'uibutton')) && numel(findall(f, 'Type', 'uibutton')) == 1"));
}

TEST_F(Ui, AlertAndConfirm) {
  in.eval(
      "f = uifigure; ev = []; uialert(f, 'Text', 'Title', 'Icon', 'success', 'CloseFcn', @(s, e) assignin('base', "
      "'ev', e));");
  EXPECT_EQ(backend->requests().at(0).figure, id("f"));
  act(Event::reply(backend->requests().at(0).id, {}));
  EXPECT_TRUE(holds("strcmp(ev.DialogTitle, 'Title') && ishandle(f)"));
  backend->onRequest = [&](const Request& r) { post(Event::cancel(r.id)); };
  EXPECT_EQ(text("x = uiconfirm(f, 'Sure?', 'T', 'Options', {'Yes', 'No', 'Stop'}, 'DefaultOption', 1)"), "Stop");
}

TEST_F(Ui, WithoutADisplay) {
  Interp bare;
  std::string out;
  bare.setOutput([&](const std::string& s, bool) { out += s; });
  auto error = [&](const std::string& code) {
    try {
      bare.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return std::string();
  };
  bare.eval("f = figure('Visible', 'off'); b = uicontrol(f, 'Callback', @(s, e) uiresume(f));");
  for (const char* code :
       {"uiwait(f)", "waitfor(f)", "ginput(1)", "waitforbuttonpress", "uigetfile", "uiputfile", "inputdlg('a')",
        "questdlg('a')", "listdlg('ListString', {'a'})", "uiwait(msgbox('a'))", "x = uiconfirm(f, 'a', 'b');"})
    EXPECT_EQ(error(code), "Eigenkleid:ui:noDisplay") << code;
  EXPECT_EQ(error("assert(isequal(uigetdir, 0))"), "");
  Eigenkleid::setErrorPrefix("Other");
  EXPECT_EQ(error("assert(isequal(uigetdir, 0))"), "");
  Eigenkleid::setErrorPrefix("Eigenkleid");
  EXPECT_NE(out.find("a\n"), std::string::npos);
  // Events that are already there, and a function that plays the user.
  EXPECT_EQ(error("el_uipost(b, 'Action'); uiwait(f, 1);"), "");
  EXPECT_EQ(error("el_uiuser(@(r) el_uipost(b, 'Action')); uiwait(f);"), "");
  EXPECT_EQ(error("el_uiuser(@(r) el_uipost(r.Id, 'Reply', r.Defaults)); q = questdlg('a', 'b', 'No');"), "");
  EXPECT_EQ(bare.eval("q;").text(), "No");
  EXPECT_EQ(error("el_uiuser(@(r) el_uipost(f, 'KeyDown', 'a')); el_uiuser(); uiwait(f);"), "Eigenkleid:ui:noDisplay");
}

TEST_F(Ui, WorkersHaveNoUser) {
  in.eval(
      "p = parpool(1); q = parfeval(@() uigetfile(), 1); m = ''; try, fetchOutputs(q); catch e, m = e.message; end");
  in.eval("delete(p);");
  EXPECT_NE(text("m").find("a worker of a parallel pool"), std::string::npos);
}

TEST_F(Ui, CopyKeepsLabelsApart) {
  in.eval("f = figure; a = axes; title(a, 'one'); b = copyobj(a, f); title(b, 'two'); b.XAxis.Limits = [3 4];");
  EXPECT_TRUE(
      holds("strcmp(a.Title.String, 'one') && strcmp(b.Title.String, 'two') && isequal(b.XLim, [3 4]) && "
            "~isequal(a.XLim, [3 4])"));
}

TEST_F(Ui, PositionsOfTextsHaveNoSize) {
  in.eval("a = axes; t = text(1, 2, 'b'); l = line; addlistener(t, 'Position', 'PostSet', @(varargin) 0);");
  EXPECT_EQ(errorOf("t.Position = [3 4 0]; set(a.Title, 'Position', [0.5 1]);"), "");
  EXPECT_TRUE(holds("isequal(t.Position, [3 4 0])"));
  EXPECT_EQ(errorOf("a.Position = [1 2 3];"), "Eigenkleid:hg:badPosition");
}

TEST_F(Ui, CloseRules) {
  // The figures: normal, of a callback, hidden, uifigure. n counts the calls of CloseRequestFcn.
  const std::string make =
      "delete(findall(groot, 'Type', 'figure')); n = 0; "
      "c = 'n = n + 1; delete(gcbf);'; d = figure('HandleVisibility', 'callback', 'CloseRequestFcn', c); "
      "h = figure('HandleVisibility', 'off', 'CloseRequestFcn', c); u = uifigure('CloseRequestFcn', c); "
      "f = figure('Name', 'one', 'CloseRequestFcn', c); ";
  const auto left = [&](const std::string& code) {
    in.eval(make + code);
    return text("char([isvalid(f), isvalid(d), isvalid(h), isvalid(u), n] + '0')");
  };
  EXPECT_EQ(left("close"), "01111");
  EXPECT_EQ(left("close all"), "01111");
  EXPECT_EQ(left("close all hidden"), "00004");
  EXPECT_EQ(left("close all force"), "00000");
  EXPECT_EQ(left("close('all', 'force')"), "00000");
  EXPECT_EQ(left("close(u)"), "11101");
  EXPECT_EQ(left("close([f h], 'force')"), "01010");
  EXPECT_EQ(left("close one"), "01111");
  EXPECT_EQ(left("close force"), "01110");
  EXPECT_EQ(left("delete(findall(groot, 'Type', 'figure'))"), "00000");
  EXPECT_EQ(left("b = uicontrol(f, 'Callback', 'close all'); el_uipost(b, 'Action'); drawnow"), "00112");
  // A function that does not delete the figure keeps it, but not against force.
  EXPECT_EQ(left("set([f d h u], 'CloseRequestFcn', 'n = n + 1;'); close all hidden"), "11114");
  EXPECT_EQ(left("set([f d h u], 'CloseRequestFcn', 'n = n + 1;'); close all force"), "00000");
  EXPECT_EQ(errorOf("close all other"), "Eigenkleid:close:badInput");
}

TEST_F(Ui, ClicksOnPlots) {
  in.eval(
      "f = figure('Position', [1 1 200 200]); a = axes('Units', 'pixels', 'Position', [1 1 200 200], 'XLim', [0 10], "
      "'YLim', [0 10]); hold on; log = ''; add = @(s) ['log = [log ''' s '''];']; "
      "set(f, 'WindowButtonDownFcn', add('F')); set(a, 'ButtonDownFcn', add('A'));");
  // Draws one object, and clicks at the point in data units.
  const auto click = [&](const std::string& code, double x, double y) {
    in.eval("log = ''; delete(findobj(a, '-depth', 1, '-not', 'Type', 'axes')); " + code +
            "set(allchild(a), 'ButtonDownFcn', add('o')); axis(a, [0 10 0 10]);");
    act(Event::mouse(Kind::ButtonDown, id("f"), 20 * x, 20 * y));
    return text("log");
  };
  EXPECT_EQ(click("h = plot([1 9], [1 9]);", 5, 5.1), "Fo");
  EXPECT_TRUE(holds("isequal(f.CurrentObject, h) && isequal(gco, h)"));
  EXPECT_EQ(click("plot([1 9], [1 9]);", 5, 6), "FA");
  EXPECT_EQ(click("plot([1 9], [1 9], 'o');", 5, 5), "FA");
  EXPECT_EQ(click("plot([1 9], [1 9], 'o');", 9, 9.1), "Fo");
  EXPECT_EQ(click("plot([1 NaN 9], [1 NaN 9]);", 5, 5), "FA");
  EXPECT_EQ(click("stairs([1 5 9], [1 5 9]);", 3, 1), "Fo");
  EXPECT_EQ(click("stairs([1 5 9], [1 5 9]);", 3, 3), "FA");
  EXPECT_EQ(click("stem(5, 8);", 5, 3), "Fo");
  EXPECT_EQ(click("bar([2 4 6], [3 6 9]);", 4.5, 2), "Fo");
  EXPECT_EQ(click("bar([2 4 6], [3 6 9]);", 3, 2), "FA");
  EXPECT_EQ(click("area([1 9], [4 4]);", 5, 2), "Fo");
  EXPECT_EQ(click("scatter(5, 5, 400);", 5.5, 5), "Fo");
  EXPECT_EQ(click("errorbar(5, 5, 3);", 5, 7), "Fo");
  EXPECT_EQ(click("quiver(1, 1, 5, 0, 0);", 3, 1), "Fo");
  EXPECT_EQ(click("yline(4);", 9, 4), "Fo");
  EXPECT_EQ(click("rectangle('Position', [2 2 5 5]);", 4, 4), "FA");
  EXPECT_EQ(click("rectangle('Position', [2 2 5 5], 'FaceColor', 'r');", 4, 4), "Fo");
  EXPECT_EQ(click("fill([1 9 9], [1 1 9], 'r');", 8, 3), "Fo");
  EXPECT_EQ(click("fill([1 9 9], [1 1 9], 'r');", 3, 8), "FA");
  EXPECT_EQ(click("imagesc([2 6], [2 6], rand(3));", 1.5, 6.5), "Fo");
  EXPECT_EQ(click("text(5, 5, 'word');", 5.3, 5), "Fo");
  EXPECT_EQ(click("histogram([1 1 1 2], [0.5 1.5 2.5]);", 1, 2), "Fo");
  // The newest object is in front; one without a click gives it to the axes or to the object behind it.
  const std::string two = "h = plot([1 9], [5 5]); g = plot([5 5], [1 9]); ";
  EXPECT_EQ(click(two, 5, 5), "Fo");
  EXPECT_TRUE(holds("isequal(gco, g)"));
  click(two + "g.PickableParts = 'none'; ", 5, 5);
  EXPECT_TRUE(holds("isequal(gco, h)"));
  click(two + "g.Visible = 'off'; ", 5, 5);
  EXPECT_TRUE(holds("isequal(gco, h)"));
  EXPECT_EQ(click(two + "g.HitTest = 'off'; ", 5, 5), "FA");
  EXPECT_EQ(click("plot([1 9], [1 9]); view(a, 3); ", 5, 5), "FA");
}

TEST_F(Ui, MenuShortcuts) {
  in.eval(
      "f = figure('KeyPressFcn', 'log = [log ''K''];'); log = ''; m = uimenu(f, 'Text', 'File'); "
      "s = uimenu(m, 'Text', 'Save', 'Accelerator', 'S', 'Callback', 'log = [log ''S''];');");
  const auto press = [&](const char* key, std::vector<std::string> with) {
    Event e = Event::keyDown(id("f"), key, key);
    e.modifiers = std::move(with);
    in.eval("log = '';");
    act(e);
    return text("log");
  };
  EXPECT_EQ(press("s", {"control"}), "S");
  EXPECT_EQ(press("s", {"command"}), "S");
  EXPECT_EQ(press("s", {}), "K");
  EXPECT_EQ(press("s", {"control", "alt"}), "K");
  EXPECT_EQ(press("x", {"control"}), "K");
  in.eval("m.Enable = 'off';");
  EXPECT_EQ(press("s", {"control"}), "K");
}

TEST_F(Ui, Scrolling) {
  in.eval(
      "f = uifigure('Position', [1 1 300 200]); g = uigridlayout(f, [4 1], 'RowHeight', {100, 100, 100, 100}, "
      "'Scrollable', 'on'); for k = 1:4, b(k) = uibutton(g); end");
  Eigenkleid::ui::Scrolling s = Eigenkleid::ui::scrolling(*object("g"));
  EXPECT_TRUE(s.on);
  EXPECT_EQ(s.area.height, 450);
  EXPECT_EQ(s.area.y, -250);
  EXPECT_EQ(s.area.width, 300);
  EXPECT_EQ(s.x, 0);
  EXPECT_EQ(s.y, 0);
  EXPECT_EQ(Eigenkleid::ui::rectInFigure(*object("b(4)")).y, -240);
  act(Event::scrolled(id("g"), 0, -1000));
  EXPECT_EQ(Eigenkleid::ui::scrolling(*object("g")).y, -250);
  EXPECT_EQ(Eigenkleid::ui::rectInFigure(*object("b(4)")).y, 10);
  in.eval("scroll(g, 'top');");
  EXPECT_EQ(Eigenkleid::ui::rectInFigure(*object("b(1)")).y, 90);
  in.eval("scroll(g, 'bottom'); g.RowHeight = {20, 20, 20, 20};");
  EXPECT_EQ(Eigenkleid::ui::scrolling(*object("g")).y, 0);
  in.eval(
      "p = uipanel(uifigure, 'Position', [1 1 102 102], 'Scrollable', 'on'); "
      "q = uibutton(p, 'Position', [51 151 100 50]); scroll(p, 'top'); scroll(p, 'right')");
  s = Eigenkleid::ui::scrolling(*object("p"));
  EXPECT_EQ(s.area.width, 150);
  EXPECT_EQ(s.area.height, 200);
  EXPECT_EQ(s.x, 50);
  EXPECT_EQ(s.y, 100);
  EXPECT_EQ(Eigenkleid::ui::rectInFigure(*object("q")).y, 51);
  EXPECT_EQ(errorOf("scroll(q, 'top')"), "Eigenkleid:scroll:badInput");
  EXPECT_EQ(errorOf("scroll(p, 'middle')"), "Eigenkleid:scroll:badInput");
}

TEST_F(Ui, TablesShowData) {
  in.eval(
      "f = figure; t = uitable(f, 'Data', {1.5, 'ab', true; int8(-7), '', false; [], 'c', true}, 'ColumnName', {'x', "
      "'y', "
      "'z'}, 'ColumnEditable', [true false true], 'ColumnWidth', {50, 'auto', '2x'}, 'RowName', {'p', 'q'});");
  using Column = Eigenkleid::ui::TableColumn;
  EXPECT_EQ(Eigenkleid::ui::view(*object("t")).kind, Eigenkleid::ui::View::Kind::Table);
  {
    const Eigenkleid::ui::TableView v(*object("t"));
    ASSERT_EQ(v.columns.size(), 3u);
    EXPECT_EQ(v.rows, 3);
    EXPECT_EQ(v.columns[1].name, "y");
    EXPECT_TRUE(v.columns[0].editable && !v.columns[1].editable && v.columns[2].editable);
    EXPECT_TRUE(v.columns[0].kind == Column::Kind::Number && v.columns[1].kind == Column::Kind::Text &&
                v.columns[2].kind == Column::Kind::Check);
    EXPECT_EQ(v.columns[0].width, 50);
    EXPECT_EQ(v.columns[1].width, -1);
    EXPECT_EQ(v.columns[2].weight, 2);
    EXPECT_EQ(v.rowNames, (std::vector<std::string>{"p", "q"}));
    EXPECT_EQ(v.text(1, 1), "1.5000");
    EXPECT_EQ(v.text(2, 1), "-7");
    EXPECT_EQ(v.text(3, 1), "");
    EXPECT_EQ(v.text(1, 2), "ab");
    EXPECT_TRUE(v.on(1, 3) && !v.on(2, 3));
    EXPECT_EQ(v.text(9, 9), "");
  }
  in.eval(
      "t.Data = table([1; 2], {'a'; 'b'}, 'VariableNames', {'N', 'S'}); t.ColumnName = 'numbered'; t.RowName = "
      "'numbered';");
  const Eigenkleid::ui::TableView v(*object("t"));
  ASSERT_EQ(v.columns.size(), 2u);
  EXPECT_EQ(v.columns[1].name, "S");
  EXPECT_EQ(v.text(2, 2), "b");
  EXPECT_EQ(v.rowNames, (std::vector<std::string>{"1", "2"}));
  EXPECT_TRUE(holds("isa(t, 'matlab.ui.control.Table') && isequal(t.Units, 'pixels') && isempty(t.Selection)"));
  EXPECT_EQ(errorOf("t.Data = {1, struct()};"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("t.Data = 'abc';"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("t.ColumnEditable = 5;"), "Eigenkleid:ui:badValue");
}

TEST_F(Ui, TablesAreEdited) {
  in.eval(
      "f = uifigure; ev = []; t = uitable(f, 'Data', [1 2; 3 4], 'ColumnEditable', [true false], "
      "'CellEditCallback', @(s, e) assignin('base', 'ev', e));");
  act(Event::edited(id("t"), 2, 1, Array::chars("7.5")));
  EXPECT_TRUE(
      holds("isequal(t.Data, [1 2; 7.5 4]) && isequal(ev.Indices, [2 1]) && ev.PreviousData == 3 && "
            "strcmp(ev.EditData, '7.5') && ev.NewData == 7.5 && strcmp(ev.EventName, 'CellEdit')"));
  in.eval("ev = [];");
  act(Event::edited(id("t"), 1, 2, Array::chars("9")));  // not editable
  act(Event::edited(id("t"), 3, 1, Array::chars("9")));  // no such row
  EXPECT_TRUE(holds("isempty(ev) && isequal(t.Data, [1 2; 7.5 4])"));
  act(Event::edited(id("t"), 1, 1, Array::chars("word")));
  EXPECT_TRUE(holds("isnan(t.Data(1)) && isnan(ev.NewData)"));
  in.eval(
      "t.Data = {int8(1), 'a', false, 'red', []}; t.ColumnEditable = true; t.ColumnFormat = {[], [], [], {'red', "
      "'blue'}, "
      "'numeric'};");
  act(Event::edited(id("t"), 1, 1, Array::chars("300")));
  act(Event::edited(id("t"), 1, 2, Array::chars("12")));
  act(Event::edited(id("t"), 1, 3, Array::scalar(1)));
  act(Event::edited(id("t"), 1, 4, Array::chars("green")));
  act(Event::edited(id("t"), 1, 5, Array::chars("2")));
  EXPECT_TRUE(
      holds("isequal(t.Data, {int8(127), '12', true, 'red', 2}) && isa(t.Data{1}, 'int8') && islogical(t.Data{3})"));
  act(Event::edited(id("t"), 1, 4, Array::chars("blue")));
  EXPECT_TRUE(holds("strcmp(t.Data{4}, 'blue')"));
  in.eval("t.Data = table([1; 2], {'a'; 'b'}, 'VariableNames', {'N', 'S'}); t.ColumnFormat = {};");
  act(Event::edited(id("t"), 2, 1, Array::chars("5")));
  act(Event::edited(id("t"), 1, 2, Array::chars("z")));
  EXPECT_TRUE(holds("istable(t.Data) && isequal(t.Data.N, [1; 5]) && isequal(t.Data.S, {'z'; 'b'})"));
  in.eval("t.Enable = 'off';");
  act(Event::edited(id("t"), 2, 1, Array::chars("6")));
  EXPECT_TRUE(holds("t.Data.N(2) == 5"));
}

TEST_F(Ui, TablesAreSelected) {
  in.eval(
      "f = figure; a = []; b = []; t = uitable(f, 'Data', magic(3), 'CellSelectionCallback', "
      "@(s, e) assignin('base', 'a', e), 'SelectionChangedFcn', @(s, e) assignin('base', 'b', e));");
  act(Event::changed(id("t"), in.eval("[1 2; 3 1];")));
  EXPECT_TRUE(
      holds("isequal(t.Selection, [1 2; 3 1]) && isequal(a.Indices, [1 2; 3 1]) && isequal(b.Selection, "
            "[1 2; 3 1]) && isempty(b.PreviousSelection)"));
  in.eval("a = [];");
  act(Event::changed(id("t"), in.eval("[1 4];")));
  EXPECT_TRUE(holds("isempty(a) && isequal(t.Selection, [1 2; 3 1])"));
  in.eval("t.SelectionType = 'row';");
  act(Event::changed(id("t"), in.eval("[2 1; 2 3];")));
  EXPECT_TRUE(holds("isequal(t.Selection, 2) && isequal(a.Indices, [2 1; 2 2; 2 3])"));
  in.eval("t.SelectionType = 'cell'; t.Multiselect = 'off';");
  act(Event::changed(id("t"), in.eval("[1 1; 2 2];")));
  EXPECT_TRUE(holds("isequal(t.Selection, [2 2])"));
  in.eval("t.Data = 1;");
  EXPECT_TRUE(holds("isempty(t.Selection)"));
}

TEST_F(Ui, Tabs) {
  in.eval(
      "f = figure('Position', [1 1 300 224]); g = uitabgroup(f); a = uitab(g, 'Title', 'A'); b = uitab(g, 'Title', "
      "'B'); "
      "c = uitab('Parent', g, 'Title', 'C'); ev = []; g.SelectionChangedFcn = @(s, e) assignin('base', 'ev', e); "
      "x = axes(b, 'Position', [0 0 1 1]); y = axes(a, 'Position', [0 0 1 1]);");
  EXPECT_TRUE(holds("isequal(g.SelectedTab, a) && isequal(g.Children, [a; b; c]) && isequal(b.Parent, g)"));
  rectIs("a", 0, 0, 300, 200);
  Eigenkleid::ui::View v = Eigenkleid::ui::view(*object("g"));
  EXPECT_EQ(v.items, (std::vector<std::string>{"A", "B", "C"}));
  EXPECT_EQ(v.selected, std::vector<int>{1});
  EXPECT_TRUE(Eigenkleid::ui::view(*object("a")).visible && !Eigenkleid::ui::view(*object("b")).visible);
  act(Event::mouse(Kind::ButtonDown, id("f"), 50, 50));
  EXPECT_TRUE(holds("isequal(gco, y)"));
  act(Event::changed(id("g"), Array::scalar(2)));
  EXPECT_TRUE(holds("isequal(g.SelectedTab, b) && isequal(ev.OldValue, a) && isequal(ev.NewValue, b)"));
  act(Event::mouse(Kind::ButtonDown, id("f"), 50, 50));
  EXPECT_TRUE(holds("isequal(gco, x)"));
  in.eval("ev = []; g.SelectedTab = c; delete(c);");
  EXPECT_TRUE(holds("isequal(g.SelectedTab, b) && isempty(ev)"));
  in.eval("g.TabLocation = 'bottom';");
  EXPECT_EQ(Eigenkleid::ui::rectInFigure(*object("a")).y, 24);
  in.eval("g.Children = [b; a];");
  EXPECT_EQ(Eigenkleid::ui::view(*object("g")).items, (std::vector<std::string>{"B", "A"}));
  EXPECT_EQ(errorOf("g.SelectedTab = f;"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("uitab(f)"), "Eigenkleid:hg:badParent");
  EXPECT_EQ(errorOf("uicontrol(g)"), "Eigenkleid:hg:badParent");
}

TEST_F(Ui, ListBoxAndSpinner) {
  in.eval(
      "f = uifigure; ev = []; k = @(s, e) assignin('base', 'ev', e); l = uilistbox(f, 'Items', {'a', 'b', 'c'}, "
      "'ValueChangedFcn', k); s = uispinner(f, 'Limits', [0 10], 'Step', 2, 'Value', 4, 'ValueChangedFcn', k);");
  EXPECT_TRUE(holds("strcmp(l.Value, 'a') && l.ValueIndex == 1"));
  act(Event::changed(id("l"), Array::scalar(3)));
  EXPECT_TRUE(holds("strcmp(l.Value, 'c') && strcmp(ev.Value, 'c') && strcmp(ev.PreviousValue, 'a')"));
  act(Event::changed(id("l"), in.eval("[1 2];")));
  EXPECT_TRUE(holds("strcmp(l.Value, 'c')"));
  in.eval("l.Multiselect = 'on';");
  EXPECT_TRUE(holds("isequal(l.Value, {'c'})"));
  act(Event::changed(id("l"), in.eval("[1 2];")));
  EXPECT_TRUE(holds("isequal(l.Value, {'a', 'b'}) && isequal(l.ValueIndex, [1 2])"));
  EXPECT_EQ(Eigenkleid::ui::view(*object("l")).selected, (std::vector<int>{1, 2}));
  act(Event::changed(id("l"), in.eval("[];")));
  EXPECT_TRUE(holds("isequal(l.Value, {})"));
  in.eval("l.ItemsData = [10 20 30]; l.Value = [30 10];");
  EXPECT_TRUE(holds("isequal(l.Value, [30 10])"));
  EXPECT_EQ(errorOf("l.Value = 5;"), "Eigenkleid:ui:badValue");
  EXPECT_EQ(errorOf("l.Multiselect = 'off'; l.Value = [10 20];"), "Eigenkleid:ui:badValue");
  const Eigenkleid::ui::View v = Eigenkleid::ui::view(*object("s"));
  EXPECT_EQ(v.kind, Eigenkleid::ui::View::Kind::Spinner);
  EXPECT_EQ(v.smallStep, 2);
  EXPECT_EQ(v.text, "4");
  act(Event::changed(id("s"), Array::scalar(6)));
  EXPECT_TRUE(holds("s.Value == 6 && ev.PreviousValue == 4"));
  act(Event::changed(id("s"), Array::chars("12")));
  EXPECT_TRUE(holds("s.Value == 6"));
  EXPECT_EQ(errorOf("s.Step = 0;"), "Eigenkleid:ui:badValue");
}

TEST_F(Ui, RadioButtons) {
  in.eval(
      "f = uifigure; ev = []; g = uibuttongroup(f, 'SelectionChangedFcn', @(s, e) assignin('base', 'ev', e)); "
      "a = uiradiobutton(g, 'Text', 'A'); b = uiradiobutton(g, 'Text', 'B'); t = uibuttongroup(f); "
      "c = uitogglebutton(t); d = uitogglebutton(t, 'Value', true);");
  EXPECT_TRUE(holds(
      "a.Value && ~b.Value && isequal(g.SelectedObject, a) && d.Value && ~c.Value && isequal(g.Buttons, [a; b])"));
  act(Event::action(id("b")));
  EXPECT_TRUE(holds("b.Value && ~a.Value && isequal(ev.OldValue, a) && isequal(ev.NewValue, b)"));
  in.eval("ev = [];");
  act(Event::action(id("b")));
  EXPECT_TRUE(holds("isempty(ev) && b.Value"));
  in.eval("b.Value = false;");
  EXPECT_TRUE(holds("a.Value && isequal(g.SelectedObject, a)"));
  EXPECT_EQ(Eigenkleid::ui::view(*object("a")).kind, Eigenkleid::ui::View::Kind::Radio);
  EXPECT_EQ(errorOf("uiradiobutton(f)"), "Eigenkleid:hg:badParent");
}

TEST_F(Ui, Trees) {
  in.eval(
      "f = uifigure; s = []; o = []; t = uitree(f, 'SelectionChangedFcn', @(h, e) assignin('base', 's', e), "
      "'NodeExpandedFcn', @(h, e) assignin('base', 'o', e)); a = uitreenode(t, 'Text', 'A', 'NodeData', 5); "
      "b = uitreenode(t, 'Text', 'B'); c = uitreenode(a, 'Text', 'C');");
  EXPECT_TRUE(holds("isequal(t.Children, [a; b]) && isequal(a.Children, c) && a.NodeData == 5"));
  act(Event::changed(id("t"), Array::scalar(double(id("c")))));
  EXPECT_TRUE(holds("isequal(t.SelectedNodes, c) && isequal(s.SelectedNodes, c) && isempty(s.PreviousSelectedNodes)"));
  EXPECT_TRUE(Eigenkleid::ui::view(*object("c")).on);
  act(Event::changed(id("a"), Array::scalar(1)));
  EXPECT_TRUE(holds("isequal(o.Node, a)"));
  EXPECT_TRUE(Eigenkleid::ui::view(*object("a")).open);
  in.eval("collapse(t); expand(t, 'all');");
  EXPECT_TRUE(Eigenkleid::ui::view(*object("c")).open);
  in.eval("delete(a);");
  EXPECT_TRUE(holds("isempty(t.SelectedNodes)"));
  EXPECT_EQ(errorOf("t.SelectedNodes = f;"), "Eigenkleid:ui:badValue");
}

TEST_F(Ui, NewControlsInGrids) {
  in.eval(
      "f = uifigure('Position', [1 1 320 220]); g = uigridlayout(f, [1 2]); t = uitable(g); h = uitabgroup(g); "
      "p = uitab(h); q = uigridlayout(p, [1 1]); l = uilistbox(q);");
  rectIs("t", 10, 10, 145, 200);
  rectIs("h", 165, 10, 145, 200);
  rectIs("l", 10, 10, 125, 156);
}

// The end of the interpreter frees objects that refer to each other.
TEST_F(Ui, CyclesAreFreed) {
  for (const std::string& code : std::vector<std::string>{
           "a = axes; addlistener(a, 'XLim', 'PostSet', @(varargin) 0);",
           "a = axes; l = addlistener(a, 'MarkedClean', @(varargin) disp(a)); drawnow",
           "a = listener(figure, 'ObjectBeingDestroyed', @(varargin) 0); a.UserData = a;",
           "f = figure; a = addlistener(f, 'Name', 'PostSet', @(varargin) 0); clear f",
           "f = figure; a = uicontrol(f, 'Style', 'slider'); addlistener(a, 'ContinuousValueChange', @(s, e) a.Value);",
           "f = figure; a = uicontrol(f); a.Callback = @(s, e) disp(a); f.UserData = a; a.UserData = f;",
           "f = figure; a = uipanel(f); setappdata(a, 'me', {a, @() a}); guidata(f, struct('a', a));",
           "a = axes; a.Title.UserData = a; a.XAxis.UserData = {a}; a.UserData = a.Title;",
           "f = figure; a = text(1, 2, 'b'); a.UserData = a; b = copyobj(a, gca); b.UserData = {b, a}; delete(f)",
           "g = uigridlayout(uifigure); a = uibutton(g); a.Layout.UserData = a; a.ButtonPushedFcn = {@(s, e, b) 0, a};",
           "a = uifigure; uialert(a, 'x', 'y', 'CloseFcn', @(s, e) disp(a));",
           "a = msgbox('x'); a.UserData = a;",
           "f = uifigure; g = uitabgroup(f); a = uitab(g); g.UserData = {a}; a.UserData = g; t = uitree(a); "
           "n = uitreenode(t); t.SelectedNodes = n; n.NodeData = a;",
           "f = uifigure; a = uitable(f, 'Data', {1}); a.CellEditCallback = @(s, e) disp(a);",
           "a = figure; el_uiuser(@(r) disp(a));",
           "a = figure; b = uicontrol(a, 'Style', 'edit'); el_uipost(b, 'Value', {a});",
           "a = makeDialog(); function f = makeDialog(), f = figure; n = 0; b = uicontrol(f, 'Callback', @press); "
           "addlistener(f, 'Name', 'PostSet', @press); function press(varargin), n = n + 1; set(b, 'UserData', f); "
           "end, end",
       }) {
    std::weak_ptr<Eigenkleid::HandleObject> object;
    {
      Interp other;
      other.setUiBackend(std::make_shared<MemoryBackend>());
      ASSERT_NO_THROW(other.eval(code)) << code;
      object = handleIn(other.var("a"), code);
      EXPECT_FALSE(object.expired()) << code;
    }
    EXPECT_TRUE(object.expired()) << code;
  }
}

// Callbacks and listeners do not change the value of eval, also when they change the variable that has it.
TEST_F(Ui, ValueOfEvalWithCallbacks) {
  in.eval("f = figure; b = uicontrol(f); n = 0;");
  for (const std::string& callback :
       std::vector<std::string>{"@(varargin) assignin('base', 'n', n + 1)", "'x = -1; n = n + 1;'",
                                "'clear x; n = n + 1;'", "'x(1) = -1; n = n + 1; 13'"}) {
    in.eval("n = 0; b.Callback = " + callback + ";");
    for (const std::string& code :
         std::vector<std::string>{"x = 42;", "[~, x] = deal(1, 42);", "42;", "if true, x = 42; end"}) {
      post(Event::action(id("b")));
      EXPECT_EQ(numberOf(in.eval(code), code), 42) << callback;
      EXPECT_EQ(number("n"), 1) << callback << code;
      in.eval("n = 0;");
    }
    // The event comes while the statement waits.
    post(Event::action(id("b")));
    EXPECT_EQ(numberOf(in.eval("x = 42; drawnow;"), "drawnow"), 42) << callback;
    EXPECT_EQ(number("n"), 1) << callback;
  }
  // The event comes while a function evaluates code in the workspace of eval.
  for (const std::string& callback : std::vector<std::string>{"'x = -1; n = n + 1;'", "'clear x; n = n + 1;'"})
    for (const std::string& wait : std::vector<std::string>{"drawnow", "pause(0)"})
      for (const std::string& workspace : std::vector<std::string>{"base", "caller"}) {
        in.eval("n = 0; b.Callback = " + callback + ";");
        const std::string code = "x = 42; wait();\nfunction wait(), evalin('" + workspace +
                                 "', 'el_uipost(b, ''Action''); " + wait + "'); end";
        EXPECT_EQ(numberOf(in.eval(code), code), 42) << callback;
        EXPECT_EQ(number("n"), 1) << callback << code;
      }
  in.eval("addlistener(f, 'Name', 'PostSet', @(varargin) evalin('base', 'y = 7;'));");
  EXPECT_EQ(text("x = 'a'; f.Name = 'new'; x"), "a");
  EXPECT_EQ(numberOf(in.eval("x = 42; set(f, 'Name', 'b');"), "set"), 42);
  EXPECT_EQ(number("y"), 7);
}

TEST_F(Ui, QueueAfterTheInterpreter) {
  std::weak_ptr<Eigenkleid::HandleObject> object;
  std::shared_ptr<Eigenkleid::ui::Queue> queue;
  {
    Interp other;
    other.eval("a = figure('Visible', 'off');");
    object = handleIn(other.var("a"), "a");
    queue = other.uiQueue();
    queue->post(Event::changed(1, other.var("a")));
  }
  EXPECT_TRUE(object.expired());
  queue->post(Event::changed(1, Array::scalar(2)));
  EXPECT_EQ(queue->size(), 0u);
}

}  // namespace
