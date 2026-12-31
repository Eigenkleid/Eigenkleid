// EigenKleid: controls, dialogs, callbacks of figures, listeners, and the functions that wait for the user.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryUi_H
#define EigenKleid_LibraryUi_H

#include "LibraryGraphics.h"
#include "UiPick.h"
#include "UiTable.h"
#include "LibraryUiScript.h"

namespace EigenKleid {
namespace internal {

template <typename Config>
struct UiLib {
  using L = Lib<Config>;
  using In = Interpreter<Config>;
  using Values = std::vector<Array>;
  using Ptr = GraphicsPtr;
  using Kind = ui::Event::Kind;
  using Fields = std::vector<std::pair<std::string, Array>>;

  // Work that follows a changed property: a PostSet or MarkedClean listener, or a SizeChangedFcn.
  struct Notice {
    std::weak_ptr<GraphicsObject> source, listener;  // without a listener: SizeChangedFcn
    std::string key;
  };
  struct Running {
    Ptr object;
    bool interruptible;
  };
  // A dialog without an answer. callback is for uialert and uiconfirm.
  struct Pending {
    bool done = false, waits = false;
    ui::Event reply;
    std::weak_ptr<GraphicsObject> figure;  // of a message box
    Ptr source;
    Array callback;
    ui::Request request;
  };
  // A mouse button or a key that a waiting function gets.
  struct Input {
    Ptr figure, axes;
    double x = 0, y = 0;
    int button = 0;  // the mouse button, or the character of a key
    bool key = false;
  };

  In& in;
  Graphics<Config> g;
  std::deque<Notice> notices;
  std::vector<Running> running;
  std::set<uint64_t> active;  // the listeners that run; their own changes do not call them again
  std::map<uint64_t, Pending> pending;
  std::map<uint64_t, bool> waiting;  // the figures of uiwait, and whether uiresume was called
  std::map<uint64_t, std::pair<std::weak_ptr<GraphicsObject>, uint64_t>> cleaned;  // objects with MarkedClean listeners
  std::vector<Input>* capture = nullptr;                                           // of ginput
  Input lastInput;
  uint64_t keys = 0, inputs = 0, requests = 0, shown = 0, shownEvent = 0, refreshes = 0;
  bool inHost = false;
  int blocking = 0;  // the functions that wait for an event
  Array user;        // plays the user in tests
  bool inUser = false;

  UiLib(In& i, std::shared_ptr<GraphicsState> s) : in(i), g(std::move(s)) {
    g.state->changed = [this](const Ptr& p, const std::string& key, const Array& before) { changed(p, key, before); };
    g.state->call = [this](const Ptr& p, const char* property) { callNow(p, property); };
    g.state->inCallback = [this] { return !running.empty(); };
    g.state->textSize = [this](const std::string& t, const std::string& f, double px, bool bold, double& w, double& h) {
      return in.uiBackend().textSize(t, f, px, bold, w, h);
    };
  }
  bool interactive() const { return in.uiBackend().interactive(); }
  ui::Queue& queue() const { return *in.uiQueue(); }

  // ---- callbacks ----
  static Array eventData(const Ptr& source, const std::string& name, const Fields& extra) {
    std::vector<std::string> names{"Source", "EventName"};
    std::vector<Array> values{source ? Array::object(source) : GraphicsObject::empty(), Array::chars(name)};
    for (const auto& f : extra) {
      names.push_back(f.first);
      values.push_back(f.second);
    }
    Array s = Array::structArray({1, 1}, names);
    s.mutableStruct().values = std::move(values);
    return s;
  }
  // Calls a function handle, a cell array of a function and more arguments, or evaluates a text.
  void invoke(const Ptr& source, const Array f, const std::string& property, const Array& data) {
    if (f.isEmpty()) return;
    struct Pop {
      std::vector<Running>& r;
      ~Pop() { r.pop_back(); }
    } pop{running};
    running.push_back({source, source->textOf("interruptible") != "off"});
    in.runCallback(
        [&] {
          if (f.is(ClassId::FunctionHandle)) {
            in.callValue(f, {Array::object(source), data}, 0);
          } else if (f.is(ClassId::Cell)) {
            const auto& c = f.data<Array>();
            Values a{Array::object(source), data};
            a.insert(a.end(), c.begin() + 1, c.end());
            in.callValue(c[0], std::move(a), 0);
          } else if (L::isText(f)) {
            in.inWorkspace(true, [&] { return in.evalString(f.text(), 0); });
          } else {
            raise("A callback must be a function handle, a cell array or text", "EigenKleid:ui:badCallback");
          }
        },
        [&](const std::string& why) {
          in.printError("Error in " + property + " of " + source->type + ": " + why + "\n");
        });
    // The events that waited for the end of this callback.
    if (queue().size() || !notices.empty()) in.signal().raise(EventSignal::ui);
  }
  // Runs the callback in a property, and then the listeners of the event.
  void emit(const Ptr& p, const std::string& property, const std::string& event, const Fields& extra = {}) {
    if (p->deleted) return;
    const Array data = eventData(p, event, extra);
    const auto f = p->props.find(graphicsKey(property));
    if (f != p->props.end()) invoke(p, f->second.value, f->second.name, data);
    fire(p, event, data);
  }
  void fire(const Ptr& p, const std::string& event, const Array& data) {
    const std::string name = graphicsKey(event);
    const std::vector<GraphicsObject::Listener> list = p->listeners;
    for (const auto& l : list)
      if (l.event == name && l.key.empty())
        if (const Ptr q = l.object.lock()) runListener(p, q, data);
  }
  void runListener(const Ptr& source, const Ptr& l, const Array& data) {
    if (l->deleted || active.count(l->id)) return;
    const Array on = l->props.at("enabled").value;
    if (on.is(ClassId::Char) ? on.text() == "off" : on.isEmpty() || on.elementAs<double>(0) == 0) return;
    struct Active {
      std::set<uint64_t>& s;
      uint64_t id;
      ~Active() { s.erase(id); }
    } mark{active, l->id};
    active.insert(l->id);
    invoke(source, l->props.at("callback").value, "a listener", data);
  }
  // CreateFcn and DeleteFcn, and CloseRequestFcn for the function close.
  void callNow(const Ptr& p, const std::string& property) {
    if (property == "CreateFcn") {
      if (const Ptr group = groupOf(*p))
        if (!graphicsOf(group->props.at("selectedobject").value)) selectInGroup(*group, p);
      const Ptr up = p->parent.lock();
      if (p->type == "uitab" && !graphicsOf(up->props.at("selectedtab").value))
        up->put("SelectedTab", Array::object(p));
      noteSize(p);
    }
    if (property == "DeleteFcn") {
      dropPage(p);
      for (auto& q : pending)
        if (q.second.figure.lock() == p && !q.second.done) {
          q.second.done = true;
          in.uiBackend().cancel(q.first);
        }
      if (!p->listeners.empty()) fire(p, "ObjectBeingDestroyed", eventData(p, "ObjectBeingDestroyed", {}));
    }
    const auto f = p->props.find(graphicsKey(property));
    if (f == p->props.end() || f->second.value.isEmpty()) return;
    const std::string event = property == "CreateFcn" ? "Create" : property == "DeleteFcn" ? "Delete" : "Close";
    invoke(p, f->second.value, property, eventData(p, event, {}));
  }

  // Another tab is shown in place of a deleted one, and a deleted node is not selected.
  void dropPage(const Ptr& p) {
    const Ptr up = p->type == "uitab" ? p->parent.lock() : p->type == "uitreenode" ? p->above("uitree") : nullptr;
    if (!up || up->deleting) return;
    if (p->type == "uitreenode") {
      std::vector<Ptr> left;
      const Array& old = up->props.at("selectednodes").value;
      for (Eigen::Index i = 0; i < old.numel(); ++i)
        if (const Ptr q = graphicsOf(old, size_t(i)))
          if (q != p) left.push_back(q);
      if (Eigen::Index(left.size()) != old.numel()) up->put("SelectedNodes", GraphicsObject::column(left));
    } else if (tabIsShown(*p)) {
      const std::vector<Ptr> tabs = uiPages(*up, "uitab");
      const size_t at = size_t(std::find(tabs.begin(), tabs.end(), p) - tabs.begin());
      up->put("SelectedTab",
              tabs.size() < 2 ? GraphicsObject::empty() : Array::object(tabs[at + 1 < tabs.size() ? at + 1 : at - 1]));
    }
    up->touch();
  }

  // ---- changed properties ----
  void notify(Notice n) {
    const Ptr source = n.source.lock(), l = n.listener.lock();
    for (const Notice& o : notices)
      if (o.key == n.key && o.source.lock() == source && o.listener.lock() == l) return;
    notices.push_back(std::move(n));
    in.signal().raise(EventSignal::ui);
  }
  void changed(const Ptr& p, const std::string& key, const Array& before) {
    for (const auto& l : p->listeners) {
      if (l.event != "postset" || l.key != key) continue;
      const Ptr q = l.object.lock();
      if (!q || q->deleted || active.count(q->id)) continue;
      Array now;
      p->property(key, now);
      if (!sameValue(before, now)) notify({p, q, key});
    }
    if (p->shownWidth >= 0 && (key == "position" || key == "units" || key == "innerposition" || key == "outerposition"))
      noteSize(p);
  }
  // Finds the figures and panels whose size is different from the last time.
  void noteSize(const Ptr& p) {
    if (!isContainer(p->type) && p->type != "uigridlayout") return;
    const ui::Rect r = uiRect(*p);
    const bool known = p->shownWidth >= 0;
    if (known && std::abs(r.width - p->shownWidth) < 1e-6 && std::abs(r.height - p->shownHeight) < 1e-6) return;
    p->shownWidth = r.width;
    p->shownHeight = r.height;
    const auto f = p->props.find("sizechangedfcn");
    if (known && ((f != p->props.end() && !f->second.value.isEmpty()) || !p->listeners.empty()))
      notify({p, std::weak_ptr<GraphicsObject>(), "size"});
    for (const Ptr& k : p->kids) noteSize(k);
  }
  void runNotices() {
    // Listeners that always change each other must not stop the program.
    for (int k = 0; !notices.empty() && k < 1000; ++k) {
      const Notice n = std::move(notices.front());
      notices.pop_front();
      const Ptr p = n.source.lock(), l = n.listener.lock();
      if (!p || p->deleted) continue;
      if (n.key == "size") {
        emit(p, "SizeChangedFcn", "SizeChanged");
      } else if (l) {
        Array name = Array::chars(n.key);
        const auto q = p->props.find(n.key);
        if (q != p->props.end()) name = Array::chars(q->second.name);
        const bool clean = n.key == "markedclean";
        runListener(p, l,
                    eventData(p, clean ? "MarkedClean" : "PostSet",
                              clean ? Fields{} : Fields{{"AffectedObject", Array::object(p)}, {"PropertyName", name}}));
      }
    }
  }
  // Runs f, which calls the host program; no events are handled before it returns.
  template <typename F>
  void host(F&& f) {
    struct InHost {
      bool& b;
      bool old;
      ~InHost() { b = old; }
    } mark{inHost, inHost};
    inHost = true;
    f();
  }
  // Brings the picture up to date when an object changed.
  void refresh(bool always) {
    if (inHost) return;
    if (g.state->revision == shown && queue().done() == shownEvent && !always) return;
    for (auto c = cleaned.begin(); c != cleaned.end();) {
      const Ptr p = c->second.first.lock();
      if (!p || p->deleted) {
        c = cleaned.erase(c);
        continue;
      }
      if (p->treeRevision != c->second.second) {
        c->second.second = p->treeRevision;
        for (const auto& l : p->listeners)
          if (l.event == "markedclean") notify({p, l.object, l.event});
      }
      ++c;
    }
    runNotices();
    shownEvent = queue().done();
    shown = g.state->revision;
    ++refreshes;
    host([&] { in.uiBackend().refresh(); });
  }

  // ---- events ----
  void run(bool wait) {
    if (inHost) return;
    if (in.signal().take(EventSignal::ui) || (wait && (queue().size() || !notices.empty()))) {
      runNotices();
      if (wait || running.empty()) handleEvents();
    }
    if (wait) refresh(false);
  }
  void handleEvents() {
    // A callback that posts an event each time must not hold the program here.
    for (size_t n = queue().size(); n > 0; --n) {
      const bool all = running.empty() || running.back().interruptible || blocking > 0;
      ui::Event e;
      if (!queue().take(
              [&](const ui::Event& x) {
                return all || x.kind == Kind::Close || x.kind == Kind::Resize || x.kind == Kind::Reply || cancels(x);
              },
              e))
        break;
      if (!all && e.kind != Kind::Close && e.kind != Kind::Resize && e.kind != Kind::Reply) continue;
      handle(e);
      runNotices();
      refresh(false);
    }
    if (queue().size() && (running.empty() || blocking > 0)) in.signal().raise(EventSignal::ui);
  }
  bool cancels(const ui::Event& e) const {
    const Ptr p = find(e.object);
    return p && p->textOf("busyaction") == "cancel";
  }
  Ptr find(uint64_t id) const {
    std::vector<Ptr> all{g.state->root};
    for (size_t k = 0; id && k < all.size(); ++k) {
      if (all[k]->id == id) return all[k];
      all.insert(all.end(), all[k]->kids.begin(), all[k]->kids.end());
    }
    return nullptr;
  }
  void handle(const ui::Event& e) {
    if (e.kind == Kind::Reply) return replied(e);
    if (e.kind == Kind::KeyDown) ++keys;
    const Ptr p = find(e.object);
    if (!p || p == g.state->root) return;
    const Ptr f = p->above("figure");
    const std::string enable = p->textOf("enable");
    const bool enabled = enable.empty() || enable == "on";
    switch (e.kind) {
      case Kind::Action:
        if (enabled) acted(p);
        break;
      case Kind::Value:
        if (enabled) valueChanged(p, e.value);
        break;
      case Kind::Changing:
        if (enabled) valueChanging(p, e.value);
        break;
      case Kind::Selected:
        if (f) f->put("CurrentObject", Array::object(p));
        break;
      case Kind::ButtonDown:
      case Kind::ButtonUp:
      case Kind::Motion:
      case Kind::Scroll:
        if (f) mouse(e, p, f);
        break;
      case Kind::KeyDown:
      case Kind::KeyUp:
        if (f && (e.kind == Kind::KeyUp || capture || !shortcut(e, f))) key(e, p, f);
        break;
      case Kind::Resize:
        if (p->type == "figure") {
          ui::Rect r = uiRect(*p);
          double* to[] = {&r.x, &r.y, &r.width, &r.height};
          for (int k = 0; k < 4; ++k)
            if (std::isfinite(e.position[k])) *to[k] = e.position[k];
          r.width = std::max(r.width, 0.0);
          r.height = std::max(r.height, 0.0);
          p->assign("Position", fromPixels(*p, r, p->textOf("units")));
        }
        break;
      case Kind::Edited:
        if (enabled && p->type == "uitable" && e.indices.size() == 2) edited(p, e.indices[0], e.indices[1], e.value);
        break;
      case Kind::Scrolled:
        scrollTo(p, e.x, e.y);
        break;
      case Kind::Close:
        if (p->type != "figure") break;
        if (p->textOf("closerequestfcn") == "closereq")
          p->remove();
        else
          emit(p, "CloseRequestFcn", "Close");
        break;
      default:
        break;
    }
  }
  void acted(const Ptr& p) {
    const std::string s = p->type == "uicontrol" ? p->textOf("style") : p->type;
    if (s == "togglebutton" || s == "checkbox" || s == "radiobutton" || s == "uicheckbox" || s == "uistatebutton" ||
        isRadio(s))
      return valueChanged(p, Array::scalar(uiView(*p).on && s != "radiobutton" && !isRadio(s) ? 0 : 1));
    if (p->type == "uicontrol") emit(p, "Callback", "Action");
    if (s == "uibutton") emit(p, "ButtonPushedFcn", "ButtonPushed");
    if (s == "uimenu") emit(p, "MenuSelectedFcn", "Action");
    if (s == "uicontextmenu") emit(p, "ContextMenuOpeningFcn", "ContextMenuOpening");
  }
  // The new value of a control in the form of its property Value; false when the user's value is not possible.
  bool convert(const Ptr& p, const Array& given, Array& v) {
    const std::vector<double> n = uiNumbers(given);
    const bool text = given.is(ClassId::Char) || given.is(ClassId::String);
    const std::string& t = p->type;
    if (t == "uieditfield" || t == "uitextarea") {
      v = Array::chars(uiPlain(given));
      if (t == "uitextarea") {
        std::vector<Array> c;
        for (const std::string& x : uiLines(given, "\n")) c.push_back(Array::chars(x));
        const Eigen::Index n = Eigen::Index(c.size());
        v = Array::make(ClassId::Cell, {n, 1}, std::move(c));
      } else {
        const std::vector<double> lim = uiNumbers(*p, "characterlimits");
        if (lim.size() == 2 && (double(v.numel()) < lim[0] || double(v.numel()) > lim[1])) return false;
      }
    } else if ((t == "uinumericeditfield" || t == "uispinner") && text) {
      const std::string s = given.text();
      char* end = nullptr;
      const double x = std::strtod(s.c_str(), &end);
      if (end == s.c_str() || s.find_first_not_of(" \t", size_t(end - s.c_str())) != std::string::npos) return false;
      v = Array::scalar(x);
    } else if (t == "uilistbox") {
      std::vector<int> at;
      for (const double x : n) {
        if (text || !(x >= 1 && x <= double(dropDownValues(*p).size())) || x != std::floor(x)) return false;
        at.push_back(int(x));
      }
      if (at.size() > 1 && p->textOf("multiselect") != "on") return false;
      v = listValue(*p, at);
    } else if (t == "uidropdown") {
      const std::vector<Array> c = dropDownValues(*p);
      if (n.empty() || text || !(n[0] >= 1 && n[0] <= double(c.size()))) return false;
      v = c[size_t(n[0]) - 1];
    } else if (n.empty() || text) {
      return false;
    } else if (t == "uislider") {
      const std::vector<double> lim = uiNumbers(*p, "limits");
      v = Array::scalar(std::min(std::max(n[0], lim[0]), lim[1]));
    } else {
      v = Array::scalar(n[0]);
    }
    try {
      uiCheck(*p, "value", v);
    } catch (const Error&) {
      return false;
    }
    return true;
  }
  void valueChanged(const Ptr& p, const Array& given) {
    if (p->type == "uicontrol") return oldValueChanged(p, given);
    if (p->type == "uitable") return cellsSelected(p, given);
    if (p->type == "uitabgroup") return tabSelected(p, given);
    if (p->type == "uitree") return nodesSelected(p, given);
    if (p->type == "uitreenode") return nodeOpened(p, !uiNumbers(given).empty() && uiNumbers(given)[0] != 0);
    if (isRadio(p->type)) return radioChanged(p, given);
    if (!isComponent(p->type) || !p->has("value")) return;
    Array v;
    const Array before = p->props.at("value").value;
    if (!convert(p, given, v)) {
      p->touch();  // the control must show its value again
      return;
    }
    if (sameValue(before, v)) {
      p->touch();
      return;
    }
    p->assign("Value", v);
    emit(p, "ValueChangedFcn", "ValueChanged", {{"Value", v}, {"PreviousValue", before}});
  }
  void radioChanged(const Ptr& p, const Array& given) {
    const Ptr group = groupOf(*p);
    const std::vector<double> n = uiNumbers(given);
    if (!group || n.empty() || n[0] == 0) return p->touch();
    const Array before = group->props.at("selectedobject").value;
    p->assign("Value", Array::logical(true));
    const Array after = group->props.at("selectedobject").value;
    if (!sameValue(before, after))
      emit(group, "SelectionChangedFcn", "SelectionChanged", {{"OldValue", before}, {"NewValue", after}});
  }
  void tabSelected(const Ptr& p, const Array& given) {
    const std::vector<Ptr> tabs = uiPages(*p, "uitab");
    const std::vector<double> n = uiNumbers(given);
    if (n.empty() || !(n[0] >= 1 && n[0] <= double(tabs.size()))) return p->touch();
    const Array before = p->props.at("selectedtab").value, after = Array::object(tabs[size_t(n[0]) - 1]);
    if (sameValue(before, after)) return p->touch();
    p->assign("SelectedTab", after);
    emit(p, "SelectionChangedFcn", "SelectionChanged", {{"OldValue", before}, {"NewValue", after}});
  }
  void nodesSelected(const Ptr& p, const Array& given) {
    std::vector<Ptr> nodes;
    for (const double x : uiNumbers(given)) {
      const Ptr q = find(uint64_t(x));
      if (q && q->type == "uitreenode" && q->above("uitree") == p) nodes.push_back(q);
    }
    if (p->textOf("multiselect") != "on" && nodes.size() > 1) nodes.resize(1);
    const Array before = p->props.at("selectednodes").value, after = GraphicsObject::column(nodes);
    if (sameValue(before, after)) return p->touch();
    p->assign("SelectedNodes", after);
    emit(p, "SelectionChangedFcn", "SelectionChanged", {{"SelectedNodes", after}, {"PreviousSelectedNodes", before}});
  }
  void nodeOpened(const Ptr& p, bool open) {
    if ((p->textOf("expanded") == "on") == open) return;
    p->assign("Expanded", Array::chars(open ? "on" : "off"));
    if (const Ptr tree = p->above("uitree"))
      emit(tree, open ? "NodeExpandedFcn" : "NodeCollapsedFcn", open ? "NodeExpanded" : "NodeCollapsed",
           {{"Node", Array::object(p)}});
  }
  // given has a row [row column] for each cell; with other selection types, the whole rows or columns are selected.
  void cellsSelected(const Ptr& p, const Array& given) {
    const std::vector<double> n = uiNumbers(given);
    const size_t count = n.size() / 2;
    if (!n.empty() && given.cols() != 2) return;
    const ui::TableView t(*p);
    const int rows = t.rows, columns = int(t.columns.size());
    for (size_t k = 0; k < n.size(); ++k)
      if (!(n[k] >= 1 && n[k] <= (k < count ? rows : columns)) || n[k] != std::floor(n[k])) return;
    const size_t first = t.multiple || !count ? 0 : count - 1;
    std::vector<double> r, c, all;
    for (size_t k = first; k < count; ++k) {
      if (t.selectionType == "cell") {
        r.push_back(n[k]);
        c.push_back(n[k + count]);
        continue;
      }
      const bool row = t.selectionType == "row";
      const double x = n[row ? k : k + count];
      if (std::find(all.begin(), all.end(), x) != all.end()) continue;
      all.push_back(x);
      for (int j = 1; j <= (row ? columns : rows); ++j) {
        r.push_back(row ? x : j);
        c.push_back(row ? j : x);
      }
    }
    const Eigen::Index cells = Eigen::Index(r.size());
    r.insert(r.end(), c.begin(), c.end());
    const Array indices = Array::make(ClassId::Double, {cells, cells ? 2 : 0}, std::move(r));
    const Eigen::Index wide = Eigen::Index(all.size());
    const Array before = p->props.at("selection").value,
                after = t.selectionType == "cell" ? indices
                                                  : Array::make(ClassId::Double, {wide ? 1 : 0, wide}, std::move(all));
    if (sameValue(before, after)) return;
    p->assign("Selection", after);
    emit(p, "CellSelectionCallback", "CellSelection", {{"Indices", indices}, {"DisplayIndices", indices}});
    emit(p, "SelectionChangedFcn", "SelectionChanged",
         {{"Selection", after},
          {"PreviousSelection", before},
          {"SelectionType", Array::chars(t.selectionType)},
          {"DisplaySelection", after},
          {"PreviousDisplaySelection", before}});
  }
  void edited(const Ptr& p, int row, int column, const Array& given) {
    const ui::TableView t(*p);
    if (row < 1 || row > t.rows || column < 1 || column > int(t.columns.size())) return;
    const ui::TableColumn& c = t.columns[size_t(column) - 1];
    const bool choice = c.kind == ui::TableColumn::Kind::Choice;
    if (!c.editable || (choice && std::find(c.choices.begin(), c.choices.end(), uiPlain(given)) == c.choices.end()))
      return p->touch();
    const char* kind = c.kind == ui::TableColumn::Kind::Number  ? "number"
                       : c.kind == ui::TableColumn::Kind::Check ? "logical"
                                                                : "text";
    const Array selection = p->props.at("selection").value;
    const Values r = in.callLibrary(
        "el_uiedit", {p->props.at("data").value, Array::scalar(row), Array::scalar(column), given, Array::chars(kind)},
        3);
    p->assign("Data", r.at(0));
    p->put("Selection", selection);
    const Array at = graphicsRow({double(row), double(column)});
    emit(p, "CellEditCallback", "CellEdit",
         {{"Indices", at},
          {"DisplayIndices", at},
          {"PreviousData", r.at(1)},
          {"EditData", given},
          {"NewData", r.at(2)},
          {"Error", Array::chars("")}});
    emit(p, "DisplayDataChangedFcn", "DisplayDataChanged", {{"Interaction", Array::chars("edit")}});
  }
  void valueChanging(const Ptr& p, const Array& given) {
    Array v;
    if (p->type == "uicontrol") {
      if (p->textOf("style") != "slider" || uiNumbers(given).empty()) return;
      setSlider(p, given);
      if (!p->listeners.empty()) fire(p, "ContinuousValueChange", eventData(p, "ContinuousValueChange", {}));
    } else if (isComponent(p->type) && convert(p, given, v)) {
      emit(p, "ValueChangingFcn", "ValueChanging", {{"Value", v}});
    }
  }
  static void setSlider(const Ptr& p, const Array& given) {
    const double lo = uiNumber(*p, "min", 0), hi = std::max(lo, uiNumber(*p, "max", 1));
    p->assign("Value", Array::scalar(std::min(std::max(given.elementAs<double>(0), lo), hi)));
  }
  void oldValueChanged(const Ptr& p, const Array& given) {
    const std::string s = p->textOf("style");
    const std::vector<double> n = uiNumbers(given);
    if (s == "edit") {
      const std::vector<std::string> lines = uiLines(given, "\n");
      if (lines.size() < 2) {
        p->assign("String", Array::chars(lines.empty() ? "" : lines[0]));
      } else {
        std::vector<Array> c;
        for (const std::string& x : lines) c.push_back(Array::chars(x));
        p->assign("String", in.callLibrary("char", {Array::cellRow(std::move(c))}, 1).at(0));
      }
    } else if (given.is(ClassId::Char) || (n.empty() && s != "listbox")) {
      return;
    } else if (s == "slider") {
      setSlider(p, given);
    } else if (s == "popupmenu" || s == "listbox") {
      const double count = double(uiView(*p).items.size());
      for (const double x : n)
        if (!(x >= 1 && x <= count) || x != std::floor(x)) return;
      p->assign("Value", Array::make(ClassId::Double, {n.empty() ? 0 : 1, Eigen::Index(n.size())}, n));
    } else {
      const Ptr group = groupOf(*p);
      const Array before = group ? group->props.at("selectedobject").value : Array();
      const bool on = n[0] != 0;
      if (group && s == "radiobutton" && !on) return p->touch();
      p->assign("Value", Array::scalar(uiNumber(*p, on ? "max" : "min", on)));
      const Array after = group ? group->props.at("selectedobject").value : Array();
      emit(p, "Callback", "Action");
      if (group && !sameValue(before, after))
        emit(group, "SelectionChangedFcn", "SelectionChanged", {{"OldValue", before}, {"NewValue", after}});
      return;
    }
    emit(p, "Callback", "Action");
  }

  // ---- mouse and keyboard ----
  // The axes that contain a point of the figure; the newest one is on top.
  static Ptr axesAt(const Ptr& p, double x, double y) {
    for (const Ptr& k : p->kids) {
      if ((k->textOf("visible") == "off" && k->type != "axes") || (k->type == "uitab" && !tabIsShown(*k))) continue;
      if (k->type == "axes") {
        const ui::Rect r = ui::rectInFigure(*k);
        if (x >= r.x && x <= r.x + r.width && y >= r.y && y <= r.y + r.height) return k;
      } else if (const Ptr a = axesAt(k, x, y)) {
        return a;
      }
    }
    return nullptr;
  }
  // The data at a point of the figure, for axes seen from above.
  static std::pair<double, double> dataAt(const GraphicsObject& ax, double x, double y) {
    const PlotPicker p(ax, x, y);
    return {p.x.data(x), p.y.data(y)};
  }
  // The menu item in the menu bar with this shortcut.
  static Ptr menuItem(const Ptr& p, const std::string& key) {
    for (const Ptr& k : p->kids) {
      if (k->type != "uimenu" || k->textOf("enable") == "off" || k->textOf("visible") == "off") continue;
      if (const Ptr q = menuItem(k, key)) return q;
      if (k->kids.empty() && graphicsKey(k->textOf("accelerator")) == key) return k;
    }
    return nullptr;
  }
  bool shortcut(const ui::Event& e, const Ptr& f) {
    const auto has = [&](const char* m) {
      return std::find(e.modifiers.begin(), e.modifiers.end(), m) != e.modifiers.end();
    };
    if (e.key.empty() || has("alt") || !(has("control") || has("command"))) return false;
    const Ptr item = menuItem(f, graphicsKey(e.key));
    if (item) acted(item);
    return item != nullptr;
  }
  void scrollTo(const Ptr& p, double x, double y) {
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    p->scrollX = x;
    p->scrollY = y;
    const ui::Scrolling s = ui::scrolling(*p);
    p->scrollX = s.x;
    p->scrollY = s.y;
    p->touch();
  }
  void mouse(const ui::Event& e, Ptr hit, const Ptr& f) {
    if (e.kind == Kind::Scroll) {
      emit(f, "WindowScrollWheelFcn", "WindowScrollWheel",
           {{"VerticalScrollCount", Array::scalar(e.amount)}, {"VerticalScrollAmount", Array::scalar(3)}});
      return;
    }
    if (!std::isfinite(e.x) || !std::isfinite(e.y)) return;
    Ptr ax = hit->above("axes");
    if (!ax) ax = axesAt(f, e.x, e.y);
    if (ax && (hit == f || hit == ax)) hit = ui::objectAt(ax, e.x, e.y);
    // Objects that take no clicks give them to their parent.
    while (hit != f && (hit->textOf("hittest") == "off" || hit->textOf("pickableparts") == "none"))
      hit = hit->parent.lock() ? hit->parent.lock() : f;
    const auto s = unitPixels(*f, f->textOf("units"));
    const double first = f->textOf("units") == "pixels" ? 1 : 0;
    f->put("CurrentPoint", graphicsRow({e.x / s.first + first, e.y / s.second + first}));
    Input i;
    i.figure = f;
    i.axes = ax;
    i.button = e.button;
    std::vector<double> at{e.x, e.y, 0};
    if (ax) {
      const auto d = dataAt(*ax, e.x, e.y);
      at = {d.first, d.second, 0};
      for (size_t k = 0; k < std::min<size_t>(3, e.data.size()); ++k) at[k] = e.data[k];
      Array lim;
      ax->property("ZLim", lim);
      const double lo = lim.elementAs<double>(0), hi = lim.elementAs<double>(1);
      const bool known = e.data.size() > 2;
      ax->put("CurrentPoint",
              Array::make(ClassId::Double, {2, 3},
                          std::vector<double>{at[0], at[0], at[1], at[1], known ? at[2] : hi, known ? at[2] : lo}));
    }
    i.x = at[0];
    i.y = at[1];
    if (e.kind == Kind::ButtonDown) {
      const auto has = [&](const char* m) {
        return std::find(e.modifiers.begin(), e.modifiers.end(), m) != e.modifiers.end();
      };
      const char* type = e.doubleClick                     ? "open"
                         : e.button == 3 || has("control") ? "alt"
                         : e.button == 2 || has("shift")   ? "extend"
                                                           : "normal";
      f->put("SelectionType", Array::chars(type));
      f->put("CurrentObject", Array::object(hit));
      if (!f->hidden()) g.state->currentFigure = f;
      if (ax && !ax->hidden()) f->currentAxes = ax;
    }
    if (capture) {
      if (e.kind == Kind::ButtonDown) capture->push_back(i);
      return;
    }
    if (e.kind == Kind::Motion) return emit(f, "WindowButtonMotionFcn", "WindowMouseMotion");
    if (e.kind == Kind::ButtonUp) return emit(f, "WindowButtonUpFcn", "WindowMouseRelease");
    emit(f, "WindowButtonDownFcn", "WindowMousePress");
    if (!hit->deleted)
      emit(hit, "ButtonDownFcn", "Hit",
           {{"Button", Array::scalar(e.button)}, {"IntersectionPoint", graphicsRow({at[0], at[1], at[2]})}});
    lastInput = i;
    ++inputs;
  }
  void key(const ui::Event& e, const Ptr& p, const Ptr& f) {
    const bool down = e.kind == Kind::KeyDown;
    std::vector<Array> m;
    for (const std::string& s : e.modifiers) m.push_back(Array::chars(s));
    const Array character = Array::chars(e.character);
    const Fields data = {{"Character", character}, {"Modifier", Array::cellRow(m)}, {"Key", Array::chars(e.key)}};
    Input i;
    i.key = true;
    i.figure = f;
    i.button = character.isEmpty() ? 0 : int(character.elementAs<double>(0));
    if (down) f->put("CurrentCharacter", character);
    if (capture) {
      if (!down || character.isEmpty()) return;
      // The key marks the last place of the pointer.
      const std::vector<double> at = uiNumbers(*f, "currentpoint");
      const auto s = unitPixels(*f, f->textOf("units"));
      const double first = f->textOf("units") == "pixels" ? 1 : 0, x = (at[0] - first) * s.first,
                   y = (at[1] - first) * s.second;
      i.axes = axesAt(f, x, y);
      if (!i.axes) i.axes = f->currentAxes.lock();
      if (i.axes) std::tie(i.x, i.y) = dataAt(*i.axes, x, y);
      capture->push_back(i);
      return;
    }
    emit(f, down ? "WindowKeyPressFcn" : "WindowKeyReleaseFcn", down ? "WindowKeyPress" : "WindowKeyRelease", data);
    emit(p, down ? "KeyPressFcn" : "KeyReleaseFcn", down ? "KeyPress" : "KeyRelease", data);
    if (!down) return;
    lastInput = i;
    ++inputs;
  }

  // ---- waits ----
  template <typename Pred>
  bool wait(Pred ready, double seconds, const std::string& fn, const ui::Request* request = nullptr) {
    struct Blocking {
      int& n;
      explicit Blocking(int& k) : n(k) { ++n; }
      ~Blocking() { --n; }
    } mark(blocking);
    // Events that an uninterruptible callback held back.
    if (queue().size()) in.signal().raise(EventSignal::ui);
    return in.waitUntil(
        [&] {
          if (ready()) return true;
          if (interactive() || std::isfinite(seconds) || queue().size() || in.audioRuns()) return false;
          if (!user.isEmpty() && !inUser) {
            struct InUser {
              bool& b;
              ~InUser() { b = false; }
            } u{inUser};
            inUser = true;
            const uint64_t done = queue().done();
            in.callValue(user, {request ? describe(*request) : Array::zeros(ClassId::Double, {0, 0})}, 0);
            if (queue().size() || queue().done() != done || ready()) return false;
          }
          raise(fn + ": there is no user to wait for, because " + in.uiBackend().reason(), "EigenKleid:ui:noDisplay");
        },
        seconds);
  }
  void waitForFigure(const Ptr& f, double seconds) {
    if (f->textOf("visible") == "off") f->assign("Visible", Array::chars("on"));
    const uint64_t id = f->id;
    const bool outer = !waiting.count(id);
    waiting[id] = false;
    struct End {
      std::map<uint64_t, bool>& w;
      uint64_t id;
      bool outer;
      ~End() {
        if (outer) w.erase(id);
      }
    } end{waiting, id, outer};
    wait([&] { return f->deleted || waiting[id]; }, seconds, "uiwait");
  }

  // ---- dialogs ----
  static const char* kindName(ui::Request::Kind k) {
    static const char* names[] = {"OpenFile", "SaveFile", "Folder", "Input", "Question", "List", "Message"};
    return names[int(k)];
  }
  static Array cells(const std::vector<std::string>& v) {
    std::vector<Array> c;
    for (const std::string& s : v) c.push_back(Array::chars(s));
    return Array::cellRow(std::move(c));
  }
  static Array describe(const ui::Request& r) {
    Array s = Array::structArray({1, 1}, {"Id", "Kind", "Title", "Text", "Icon", "Path", "Items", "Defaults"});
    s.mutableStruct().values = {
        Array::scalar(double(r.id)), Array::chars(kindName(r.kind)), Array::chars(r.title), Array::chars(r.text),
        Array::chars(r.icon),        Array::chars(r.path),           cells(r.items),        cells(r.defaults)};
    return s;
  }
  uint64_t open(ui::Request r, Pending p) {
    r.id = ++requests;
    p.request = r;
    pending[r.id] = std::move(p);
    host([&] { in.uiBackend().request(r); });
    return r.id;
  }
  // Shows a dialog and waits for its answer.
  ui::Event ask(ui::Request r, const std::string& fn) {
    if (!interactive() && user.isEmpty() && !queue().size())
      raise(fn + ": there is no user to ask, because " + in.uiBackend().reason(), "EigenKleid:ui:noDisplay");
    Pending p;
    p.waits = true;
    const uint64_t id = open(std::move(r), p);
    struct Close {
      UiLib& u;
      uint64_t id;
      ~Close() {
        if (!u.pending[id].done) u.in.uiBackend().cancel(id);
        u.pending.erase(id);
      }
    } close{*this, id};
    const ui::Request shownRequest = pending[id].request;
    wait([&] { return pending[id].done; }, std::numeric_limits<double>::infinity(), fn, &shownRequest);
    return pending[id].reply;
  }
  void replied(const ui::Event& e) {
    const auto at = pending.find(e.request);
    if (at == pending.end() || at->second.done) return;
    at->second.done = true;
    at->second.reply = e;
    if (at->second.waits) return;
    const Pending p = at->second;
    pending.erase(at);
    if (const Ptr f = p.figure.lock()) f->remove();
    if (!p.source || p.source->deleted) return;
    const std::string label = answer(p.request, e);
    Fields data = {{"DialogTitle", Array::chars(p.request.title)}};
    if (p.request.kind == ui::Request::Kind::Question) {
      const auto& i = p.request.items;
      const auto k = std::find(i.begin(), i.end(), label);
      data.push_back({"SelectedOption", Array::chars(label)});
      data.push_back({"SelectedOptionIndex", Array::scalar(k == i.end() ? 0 : double(k - i.begin()) + 1)});
    }
    invoke(p.source, p.callback, "CloseFcn", eventData(p.source, "Close", data));
  }
  // The label of the button that answers a question.
  static std::string answer(const ui::Request& r, const ui::Event& e) {
    if (e.cancelled || e.texts.empty()) return r.cancelLabel;
    return e.texts[0];
  }
  void show(const ui::Request& r) { in.print((r.title.empty() ? "" : r.title + ": ") + r.text + "\n"); }
  // msgbox, errordlg, warndlg and helpdlg: a figure without contents stands for the dialog.
  Ptr message(ui::Request r) {
    const std::string tag = "Msgbox_" + r.title;
    const Ptr f = g.create("figure", g.state->root);
    f->put("IntegerHandle", Array::chars("off"));
    f->put("HandleVisibility", Array::chars("callback"));
    f->put("Name", Array::chars(r.title));
    f->put("NumberTitle", Array::chars("off"));
    f->put("Tag", Array::chars(tag));
    f->put("WindowStyle", Array::chars(r.modal ? "modal" : "normal"));
    f->put("Dialog", Array::chars("on"));
    g.created(f);
    if (!interactive()) show(r);
    r.figure = f->id;
    Pending p;
    p.figure = f;
    open(std::move(r), std::move(p));
    return f;
  }

  // ---- new controls ----
  Ptr newWindow(const Values& a) {
    const Ptr f = g.create("figure", g.state->root);
    const std::pair<const char*, const char*> texts[] = {
        {"IntegerHandle", "off"}, {"HandleVisibility", "off"},  {"NumberTitle", "off"}, {"MenuBar", "none"},
        {"ToolBar", "none"},      {"AutoResizeChildren", "on"}, {"Scrollable", "off"},  {"Icon", ""}};
    for (const auto& t : texts) f->put(t.first, Array::chars(t.second));
    f->put("Position", graphicsRow({100, 100, 560, 420}));
    g.setPairs(f, a, 0);
    g.created(f);
    if (f->textOf("visible") == "on" && !g.state->warned && !interactive()) {
      g.state->warned = true;
      in.printError("Warning: Figures are not displayed; their data stays in memory.\n");
    }
    return f;
  }
  // Properties that others depend on come first; else the order is the one of the program.
  static Values ordered(const Values& a) {
    if (a.size() % 2) return a;
    Values first, rest;
    for (size_t k = 0; k < a.size(); k += 2) {
      if (!L::isText(a[k])) return a;
      const std::string n = graphicsKey(a[k].text());
      Values& to = n == "style" || n == "limits" || n == "items" || n == "itemsdata" || n == "multiselect" ||
                           n == "data" || n == "selectiontype" || n == "min" || n == "max" ||
                           n == "roundfractionalvalues" || n == "lowerlimitinclusive" || n == "upperlimitinclusive"
                       ? first
                       : rest;
      to.push_back(a[k]);
      to.push_back(a[k + 1]);
    }
    first.insert(first.end(), rest.begin(), rest.end());
    return first;
  }
  // name(parent, option, 'Property', value, ...)
  Ptr newControl(const std::string& name, Values a) {
    static const std::set<std::string> old = {"uicontrol",     "uipanel", "uibuttongroup", "uimenu",
                                              "uicontextmenu", "uitable", "uitabgroup"};
    Ptr parent;
    if (!a.empty() && (isGraphicsArray(a[0]) || (old.count(name) && isArithmeticClass(a[0].classId()) &&
                                                 !a[0].is(ClassId::Char) && a[0].numel() == 1))) {
      parent = g.handles(a[0], name.c_str()).at(0);
      a.erase(a.begin());
      if (name == "uicontrol" && parent->type == "uicontrol" && a.empty()) return parent;  // gives it the focus
    }
    std::string type = name;
    auto option = [&](std::initializer_list<const char*> known) {
      if (a.empty() || a.size() % 2 == 0 || !L::isText(a[0])) return std::string();
      const std::string s = graphicsKey(a[0].text());
      if (std::find(known.begin(), known.end(), s) == known.end())
        raise(name + ": unknown style '" + s + "'", "EigenKleid:" + name + ":badStyle");
      a.erase(a.begin());
      return s;
    };
    Array grid;
    if (name == "uibutton" && option({"push", "state"}) == "state") type = "uistatebutton";
    if (name == "uieditfield" && option({"text", "numeric"}) == "numeric") type = "uinumericeditfield";
    if (name == "uitree" && option({"tree", "checkbox"}) == "checkbox")
      raise("uitree: check boxes are not supported", "EigenKleid:uitree:notSupported");
    if (name == "uigridlayout" && !a.empty() && !L::isText(a[0])) {
      grid = a[0];
      a.erase(a.begin());
    }
    for (size_t k = 0; k + 1 < a.size(); k += 2)
      if (L::isText(a[k]) && graphicsKey(a[k].text()) == "parent") {
        parent = g.handles(a[k + 1], name.c_str()).at(0);
        a.erase(a.begin() + std::ptrdiff_t(k), a.begin() + std::ptrdiff_t(k) + 2);
        break;
      }
    if (!parent) parent = old.count(name) ? g.currentFigure(in) : newWindow({});
    static const std::set<std::string> containers = {"figure",        "uipanel", "uibuttongroup", "uigridlayout",
                                                     "uicontextmenu", "uimenu",  "tiledlayout",   "uitab"};
    const bool menu = parent->type == "uimenu" || parent->type == "uicontextmenu";
    const std::string& up = parent->type;
    const bool inside = name == "uitab"        ? up == "uitabgroup"
                        : name == "uitreenode" ? up == "uitree" || up == "uitreenode"
                        : isRadio(name)        ? up == "uibuttongroup"
                                               : containers.count(up) > 0;
    if (!inside || menu != (name == "uimenu" && parent->type != "figure") ||
        (name == "uimenu" && !menu && parent->type != "figure"))
      raise(name + ": a " + parent->type + " cannot be the parent", "EigenKleid:hg:badParent");
    Ptr p;
    if (name == "uiaxes") {
      p = g.newAxes(parent);
      p->put("Units", Array::chars("pixels"));
      p->put("Position", graphicsRow({10, 10, 400, 300}));
    } else {
      p = g.create(type, parent);
      const Ptr f = p->above("figure");
      if ((type == "uipanel" || type == "uibuttongroup") && f && f->has("scrollable")) {
        p->put("Units", Array::chars("pixels"));
        p->put("Position", graphicsRow({20, 20, 260, 221}));
        p->put("AutoResizeChildren", Array::chars("on"));
      }
      if (type == "uitabgroup" && f && f->has("scrollable")) {
        p->put("Units", Array::chars("pixels"));
        p->put("Position", graphicsRow({20, 20, 250, 210}));
      }
      if (type == "uitable" && f && f->has("scrollable")) {
        p->put("FontUnits", Array::chars("pixels"));
        p->put("FontSize", Array::scalar(12));
      }
    }
    try {
      if (!grid.isEmpty()) {
        const std::vector<double> n = uiNumbers(grid);
        if (n.size() != 2 || !(n[0] >= 0 && n[1] >= 0 && n[0] <= 10000 && n[1] <= 10000))
          raise("uigridlayout: the size must be [rows columns]", "EigenKleid:uigridlayout:badInput");
        for (const bool rows : {true, false})
          p->assign(rows ? "RowHeight" : "ColumnWidth",
                    Array::cellRow(std::vector<Array>(size_t(n[rows ? 0 : 1]), Array::chars("1x"))));
      }
      g.setPairs(p, ordered(a), 0);
    } catch (...) {
      p->remove();
      throw;
    }
    g.created(p);
    return p;
  }

  Values listen(const Values& a, bool keep) {
    L::nargs(a, 3, 4);
    std::vector<Ptr> made;
    const std::string event = graphicsKey(L::text(a[a.size() - 2], "The event"));
    const Array& f = a.back();
    if (!f.is(ClassId::FunctionHandle) && !f.is(ClassId::Cell))
      raise("addlistener: a function handle is needed", "EigenKleid:addlistener:badInput");
    std::vector<std::string> keys;
    if (a.size() == 4) {
      if (event != "postset")
        raise("addlistener: the event of a property must be PostSet", "EigenKleid:addlistener:badEvent");
      if (a[1].is(ClassId::Cell)) {
        for (const Array& n : a[1].data<Array>()) keys.push_back(L::text(n, "Property name"));
      } else if (const Ptr q = graphicsOf(a[1])) {
        keys.push_back(q->textOf("name"));
      } else {
        keys.push_back(L::text(a[1], "Property name"));
      }
    } else {
      keys.push_back("");
    }
    for (const Ptr& p : g.handles(a[0], "addlistener")) {
      const Ptr l = g.create("listener", nullptr);
      l->put("Callback", f);
      l->put("Enabled", Array::logical(true));
      l->put("EventName", a[a.size() - 2]);
      l->put("Source", Array::object(p));
      for (const std::string& name : keys) {
        std::string key = uiAlias(p->type, graphicsKey(name));
        Array v;
        Ptr on = p;
        if (!name.empty()) {
          if (!p->property(key, v))
            raise("There is no property '" + name + "' in the " + p->type + " object",
                  "EigenKleid:class:InvalidProperty");
          if (!p->shared(key).empty() && p->parent.lock()) {
            key = graphicsKey(p->shared(key));
            on = p->parent.lock();
          }
        }
        auto& list = on->listeners;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [](const auto& x) {
                                    const Ptr q = x.object.lock();
                                    return !q || q->deleted;
                                  }),
                   list.end());
        list.push_back({event, key, l, keep ? l : nullptr});
        if (event == "markedclean") cleaned.emplace(on->id, std::make_pair(on, on->treeRevision));
      }
      made.push_back(l);
    }
    return L::one(GraphicsObject::column(made));
  }
  Ptr figureOf(const Values& a, const char* fn) {
    const Ptr p = g.handles(a.at(0), fn).at(0), f = p->above("figure");
    if (!f) raise(std::string(fn) + ": the object is not in a figure", "EigenKleid:" + std::string(fn) + ":badInput");
    return f;
  }

  Values ginput(const Values& a, int nargout) {
    L::nargs(a, 0, 1);
    const double most = a.empty() || a[0].isEmpty() ? std::numeric_limits<double>::infinity() : L::num(a[0]);
    if (!(most >= 0)) raise("ginput: the number of points must be positive", "EigenKleid:ginput:badInput");
    const Ptr f = g.currentFigure(in);
    if (!f->currentAxes.lock()) g.newAxes(f);
    std::vector<Input> got;
    std::vector<double> x, y, b;
    struct Capture {
      std::vector<Input>*& to;
      std::vector<Input>* old;
      ~Capture() { to = old; }
    } restore{capture, capture};
    capture = &got;
    struct Cross {
      Ptr f;
      Array old;
      explicit Cross(const Ptr& p) : f(p) {
        p->property("pointer", old);
        p->assign("Pointer", Array::chars("crosshair"));
      }
      ~Cross() {
        if (!f->deleted) f->assign("Pointer", old);
      }
    } cross(f);
    bool ended = false;
    while (double(x.size()) < most && !ended) {
      wait([&] { return f->deleted || !got.empty(); }, std::numeric_limits<double>::infinity(), "ginput");
      for (const Input& i : got) {
        if (double(x.size()) >= most || ended) break;
        ended = i.key && i.button == 13;
        if (ended || !i.figure) break;
        Input at = i;
        if (!i.axes) {
          // Outside of all axes, the scales of the current axes continue.
          const Ptr ax = i.figure->currentAxes.lock();
          const std::vector<double> p = uiNumbers(*i.figure, "currentpoint");
          const auto s = unitPixels(*i.figure, i.figure->textOf("units"));
          const double first = i.figure->textOf("units") == "pixels" ? 1 : 0;
          if (ax) std::tie(at.x, at.y) = dataAt(*ax, (p[0] - first) * s.first, (p[1] - first) * s.second);
        }
        x.push_back(at.x);
        y.push_back(at.y);
        b.push_back(at.button);
      }
      got.clear();
      if (f->deleted) raise("ginput: the figure was closed", "EigenKleid:ginput:figureClosed");
    }
    const Eigen::Index n = Eigen::Index(x.size());
    if (nargout < 2) {
      x.insert(x.end(), y.begin(), y.end());
      return L::one(Array::make(ClassId::Double, {n, 2}, std::move(x)));
    }
    return {Array::make(ClassId::Double, {n, 1}, std::move(x)), Array::make(ClassId::Double, {n, 1}, std::move(y)),
            Array::make(ClassId::Double, {n, 1}, std::move(b))};
  }

  // waitfor(h), waitfor(h, property), waitfor(h, property, value), each also with 'Timeout', seconds
  Values waitFor(Values a) {
    double seconds = std::numeric_limits<double>::infinity();
    if (a.size() > 2 && L::isText(a[a.size() - 2]) && graphicsKey(a[a.size() - 2].text()) == "timeout") {
      seconds = L::num(a.back());
      a.resize(a.size() - 2);
    }
    L::nargs(a, 1, 3);
    if (a[0].isEmpty()) return {};
    if (a.size() == 1 && a[0].className() == "timer") return in.callLibrary("wait", {a[0]}, 0);
    const Ptr p = g.handles(a[0], "waitfor").at(0);
    if (a.size() == 1) {
      wait([&] { return p->deleted; }, seconds, "waitfor");
      return {};
    }
    const std::string name = L::text(a[1], "Property name");
    const Array before = g.getOne(p, a[1]);
    wait(
        [&] {
          Array now;
          if (p->deleted || !p->property(name, now)) return true;
          return a.size() > 2 ? sameValue(now, a[2]) : !sameValue(now, before);
        },
        seconds, "waitfor");
    return {};
  }

  // el_uipost(handle or id, kind, value, option) posts an event as a program with a display does it.
  void post(const Values& a) {
    L::nargs(a, 2, 4);
    static const char* names[] = {"action",   "value",  "changing", "selected", "buttondown",
                                  "buttonup", "motion", "scroll",   "keydown",  "keyup",
                                  "resize",   "close",  "reply",    "scrolled", "edit"};
    const std::string s = graphicsKey(L::text(a[1], "The kind"));
    const auto k = std::find(std::begin(names), std::end(names), s);
    if (k == std::end(names)) raise("el_uipost: unknown event '" + s + "'", "EigenKleid:ui:badEvent");
    ui::Event e;
    e.kind = Kind(k - std::begin(names));
    const Array v = a.size() > 2 ? a[2] : Array();
    const std::vector<double> n = uiNumbers(v);
    if (e.kind == Kind::Reply) {
      e.request = uint64_t(L::num(a[0]));
      e.cancelled = v.isEmpty();
      if (v.is(ClassId::Char) || v.is(ClassId::Cell) || v.is(ClassId::String))
        e.texts = uiLines(v);
      else
        for (double x : n) e.indices.push_back(int(x));
      if (a.size() > 3) e.indices.push_back(L::toInt(a[3]));
    } else {
      e.object = g.handles(a[0], "el_uipost").at(0)->id;
      e.value = v;
    }
    if (e.kind == Kind::ButtonDown || e.kind == Kind::ButtonUp || e.kind == Kind::Motion || e.kind == Kind::Scrolled) {
      if (n.size() != 2) raise("el_uipost: the point must be [x y]", "EigenKleid:ui:badEvent");
      e.x = n[0];
      e.y = n[1];
      if (a.size() > 3) e.button = L::toInt(a[3]);
    }
    if (e.kind == Kind::Scroll && !n.empty()) e.amount = n[0];
    if (e.kind == Kind::Edited) {
      if (n.size() != 2 || a.size() < 4)
        raise("el_uipost: a cell needs [row column] and a value", "EigenKleid:ui:badEvent");
      e.indices = {int(n[0]), int(n[1])};
      e.value = a[3];
    }
    if (e.kind == Kind::KeyDown || e.kind == Kind::KeyUp) {
      e.character = uiPlain(v);
      e.key = a.size() > 3 ? L::text(a[3]) : e.character;
    }
    if (e.kind == Kind::Resize)
      for (size_t i = 0; i < std::min<size_t>(4, n.size()); ++i) e.position[(n.size() == 2 ? 2 : 0) + i] = n[i];
    queue().post(std::move(e));
  }
};

template <typename Config>
void Lib<Config>::registerUi(In& in) {
  using U = UiLib<Config>;
  using B = typename In::Builtin;
  using R = ui::Request;
  auto u = std::make_shared<U>(in, graphicsOf(in.callLibrary("groot", {}, 1).at(0))->state.lock());
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  in.setUiEvents([u](In&, bool waiting) { u->run(waiting); });
  in.setKeyWait([u]() -> std::function<bool()> {
    if (!u->interactive()) return nullptr;
    // The key also comes when the callback that waits cannot be interrupted.
    ++u->blocking;
    const std::shared_ptr<void> mark(nullptr, [u](void*) { --u->blocking; });
    return [u, mark, before = u->keys] { return u->keys != before; };
  });
  const auto infinity = std::numeric_limits<double>::infinity();
  const auto none = [] { return Array::zeros(ClassId::Double, {0, 0}); };
  const auto handle = [](const GraphicsPtr& p, int nargout) { return nargout > 0 ? one(Array::object(p)) : Values{}; };

  for (const std::string name :
       {"uicontrol",  "uipanel",    "uibuttongroup", "uimenu",     "uicontextmenu", "uigridlayout",
        "uilabel",    "uibutton",   "uieditfield",   "uicheckbox", "uidropdown",    "uislider",
        "uitextarea", "uiaxes",     "uilistbox",     "uispinner",  "uiradiobutton", "uitogglebutton",
        "uitable",    "uitabgroup", "uitab",         "uitree",     "uitreenode"})
    def(name.c_str(),
        [u, name, handle](In&, Values& a, int nargout) { return handle(u->newControl(name, a), nargout); });
  def("uifigure", [u, handle](In&, Values& a, int nargout) { return handle(u->newWindow(a), nargout); });

  // expand(node), and with 'all' also the nodes below it. The root of the tree opens all its nodes.
  // Values that are not handles go to expand for symbolic expressions.
  for (const bool open : {true, false}) {
    typename In::Builtin symbolic;
    if (const typename In::Builtin* before = in.findBuiltin("expand"); open && before) symbolic = *before;
    def(open ? "expand" : "collapse", [u, open, symbolic](In& in, Values& a, int nargout) -> Values {
      const char* fn = open ? "expand" : "collapse";
      nargs(a, 1, 2);
      if (symbolic && a.size() == 1 && !a[0].is(ClassId::Object)) return symbolic(in, a, nargout);
      const bool deep = a.size() > 1 && lower(text(a[1], "The option")) == "all";
      if (a.size() > 1 && !deep) raise(std::string(fn) + ": the option must be 'all'", "EigenKleid:uitree:badInput");
      const std::function<void(const GraphicsPtr&, bool)> set = [&](const GraphicsPtr& p, bool below) {
        if (p->type == "uitreenode") p->assign("Expanded", Array::chars(open ? "on" : "off"));
        if (below)
          for (const GraphicsPtr& k : p->kids) set(k, deep);
      };
      for (const GraphicsPtr& p : u->g.handles(a[0], fn)) {
        if (p->type != "uitree" && p->type != "uitreenode")
          raise(std::string(fn) + ": the argument must be a tree or a node", "EigenKleid:uitree:badInput");
        set(p, deep || p->type == "uitree");
      }
      return {};
    });
  }
  def("scroll", [u](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    const GraphicsPtr p = u->g.handles(a[0], "scroll").at(0);
    if (!p->has("scrollable")) raise("scroll: the object must be a container", "EigenKleid:scroll:badInput");
    const ui::Scrolling s = ui::scrolling(*p);
    double x = s.x, y = s.y;
    if (isText(a[1])) {
      const std::string to = lower(a[1].text());
      if (to == "left" || to == "right")
        x = to == "left" ? 0 : s.area.width;
      else if (to == "top" || to == "bottom")
        y = to == "bottom" ? s.area.y : s.area.y + s.area.height;
      else
        raise("scroll: the place must be 'top', 'bottom', 'left', 'right' or [x y]", "EigenKleid:scroll:badInput");
    } else {
      const std::vector<double> v = uiNumbers(a[1]);
      if (v.size() != 2) raise("scroll: the place must have two numbers", "EigenKleid:scroll:badInput");
      x = v[0] - 1;
      y = v[1] - 1;
    }
    u->scrollTo(p, x, y);
    return {};
  });

  // ---- waits ----
  def("drawnow",
      [u, last = std::make_shared<std::chrono::steady_clock::time_point>()](In& in, Values& a, int) -> Values {
        nargs(a, 0, 2);
        bool callbacks = true, limited = false;
        for (const Array& x : a) {
          const std::string s = lower(text(x, "The option"));
          if (s == "nocallbacks" || s == "expose")
            callbacks = false;
          else if (s == "limitrate")
            limited = true;
          else if (s != "update")
            raise("drawnow: unknown option '" + s + "'", "EigenKleid:drawnow:badOption");
        }
        const auto now = std::chrono::steady_clock::now();
        const uint64_t before = u->refreshes;
        if (callbacks) in.runEvents();
        if (u->refreshes != before) return {};
        if (limited && now - *last < std::chrono::milliseconds(50)) return {};
        *last = now;
        u->refresh(true);
        return {};
      });
  def("uiwait", [u, infinity](In& in, Values& a, int) -> Values {
    nargs(a, 0, 2);
    double seconds = infinity;
    if (a.size() > 1) {
      seconds = num(a[1], "The time");
      if (!(seconds >= 1)) {
        in.printError("Warning: uiwait: the time is at least 1 second\n");
        seconds = 1;
      }
    }
    if (a.empty()) {
      const GraphicsPtr f = u->g.state->currentFigure.lock();
      if (f) u->waitForFigure(f, seconds);
      return {};
    }
    if (a[0].is(ClassId::Object) && graphicsOf(a[0]) && graphicsOf(a[0])->deleted) return {};
    const GraphicsPtr f = u->g.handles(a[0], "uiwait").at(0);
    if (f->type != "figure") raise("uiwait: the argument must be a figure", "EigenKleid:uiwait:badInput");
    u->waitForFigure(f, seconds);
    return {};
  });
  def("uiresume", [u](In&, Values& a, int) -> Values {
    nargs(a, 0, 1);
    const GraphicsPtr f = a.empty() ? u->g.state->currentFigure.lock() : u->g.handles(a[0], "uiresume").at(0);
    if (!f) return {};
    if (f->type != "figure") raise("uiresume: the argument must be a figure", "EigenKleid:uiresume:badInput");
    const auto w = u->waiting.find(f->id);
    if (w != u->waiting.end()) w->second = true;
    return {};
  });
  def("waitfor", [u](In&, Values& a, int) { return u->waitFor(a); });
  // 0 for a mouse button, 1 for a key.
  def("waitforbuttonpress", [u, infinity](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 0);
    const GraphicsPtr f = u->g.currentFigure(in);
    uint64_t seen = u->inputs;
    bool key = false;
    u->wait(
        [&] {
          if (f->deleted) return true;
          if (u->inputs == seen) return false;
          seen = u->inputs;
          key = u->lastInput.key;
          return u->lastInput.figure == f;
        },
        infinity, "waitforbuttonpress");
    if (f->deleted) raise("waitforbuttonpress: the figure was closed", "EigenKleid:waitforbuttonpress:figureClosed");
    return nargout > 0 ? one(number(key)) : Values{};
  });
  def("ginput", [u](In&, Values& a, int nargout) { return u->ginput(a, nargout); });

  // ---- the running callback ----
  def("gcbo", [u, none](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 0);
    const GraphicsPtr p = u->running.empty() ? nullptr : u->running.back().object;
    const GraphicsPtr f = p && !p->deleted ? p->above("figure") : nullptr;
    Values v = one(p ? Array::object(p) : none());
    if (nargout > 1) v.push_back(f ? Array::object(f) : none());
    return v;
  });
  def("gco", [u, none](In&, Values& a, int) {
    nargs(a, 0, 1);
    const GraphicsPtr f = a.empty() ? u->g.state->currentFigure.lock() : u->g.handles(a[0], "gco").at(0);
    Array v;
    const GraphicsPtr o = f && f->property("CurrentObject", v) ? graphicsOf(v) : nullptr;
    return one(o && !o->deleted ? Array::object(o) : none());
  });
  def("gcbf", [u, none](In&, Values& a, int) {
    nargs(a, 0, 0);
    const GraphicsPtr p = u->running.empty() ? nullptr : u->running.back().object;
    const GraphicsPtr f = p && !p->deleted ? p->above("figure") : nullptr;
    return one(f ? Array::object(f) : none());
  });
  def("closereq", [u](In&, Values& a, int) -> Values {
    nargs(a, 0, 0);
    GraphicsPtr f = u->running.empty() ? nullptr : u->running.back().object;
    f = f && !f->deleted ? f->above("figure") : nullptr;
    if (!f) f = u->g.state->currentFigure.lock();
    if (f) f->remove();
    return {};
  });
  const B* listenOld = in.findBuiltin("addlistener");
  for (const bool keep : {true, false})
    def(keep ? "addlistener" : "listener",
        [u, keep, old = listenOld ? *listenOld : B()](In& in, Values& a, int nargout) {
          if (!a.empty() && isGraphicsArray(a[0])) return u->listen(a, keep);
          if (!keep || !old) raise("listener: a graphics object is needed", "EigenKleid:addlistener:badInput");
          return old(in, a, nargout);
        });

  // ---- data of a figure ----
  def("guidata", [u, none](In&, Values& a, int) -> Values {
    nargs(a, 1, 2);
    const GraphicsPtr f = u->figureOf(a, "guidata");
    if (a.size() > 1) {
      f->data["UsedByGUIData_m"] = a[1];
      return {};
    }
    const auto d = f->data.find("UsedByGUIData_m");
    return one(d == f->data.end() ? none() : d->second);
  });
  def("guihandles", [u](In& in, Values& a, int) {
    nargs(a, 0, 1);
    const GraphicsPtr f = a.empty() ? u->g.currentFigure(in) : u->figureOf(a, "guihandles");
    std::vector<GraphicsPtr> all{f};
    std::vector<std::string> names;
    std::map<std::string, std::vector<GraphicsPtr>> found;
    for (size_t k = 0; k < all.size(); ++k) {
      const std::string tag = all[k]->textOf("tag");
      if (isName(tag)) {
        if (!found.count(tag)) names.push_back(tag);
        found[tag].push_back(all[k]);
      }
      all.insert(all.end(), all[k]->kids.begin(), all[k]->kids.end());
    }
    Array s = Array::structArray({1, 1}, names);
    std::vector<Array> values;
    for (const std::string& n : names) {
      const std::vector<GraphicsPtr>& v = found[n];
      values.push_back(
          Array::make(ClassId::Object, {1, Eigen::Index(v.size())}, std::vector<ObjectPtr>(v.begin(), v.end())));
    }
    s.mutableStruct().values = std::move(values);
    return one(s);
  });
  def("getpixelposition", [u](In&, Values& a, int) {
    nargs(a, 1, 2);
    const GraphicsPtr p = u->g.handles(a[0], "getpixelposition").at(0);
    if (p == u->g.state->root) return one(Array::zeros(ClassId::Double, {1, 4}));
    const bool inFigure = a.size() > 1 && !a[1].isEmpty() && num(a[1]) != 0 && p->type != "figure";
    return one(fromPixels(*p, inFigure ? ui::rectInFigure(*p) : ui::rect(*p), "pixels"));
  });
  def("setpixelposition", [u](In&, Values& a, int) -> Values {
    nargs(a, 2, 3);
    const GraphicsPtr p = u->g.handles(a[0], "setpixelposition").at(0);
    const std::vector<double> v = uiNumbers(a[1]);
    if (v.size() != 4) raise("setpixelposition: four numbers are needed", "EigenKleid:hg:badPosition");
    ui::Rect r = toPixels(*p, v, "pixels");
    if (a.size() > 2 && !a[2].isEmpty() && num(a[2]) != 0) {
      const ui::Rect inside = ui::rect(*p), whole = ui::rectInFigure(*p);
      r.x -= whole.x - inside.x;
      r.y -= whole.y - inside.y;
    }
    p->assign("Position", fromPixels(*p, r, p->textOf("units").empty() ? "pixels" : p->textOf("units")));
    return {};
  });

  // ---- dialogs ----
  const auto lines = [](const Array& a) { return uiJoined(uiLines(a)); };
  // el_uifile(kind, title, start, multiple, patterns, names) gives {paths, filter}, or {} after Cancel.
  def("el_uifile", [u](In&, Values& a, int) -> Values {
    nargs(a, 6, 6);
    R r;
    const std::string kind = text(a[0]);
    r.kind = kind == "uigetfile" ? R::Kind::OpenFile : kind == "uiputfile" ? R::Kind::SaveFile : R::Kind::Folder;
    r.title = text(a[1], "The title");
    r.path = text(a[2], "The start");
    r.multiple = num(a[3]) != 0;
    const std::vector<std::string> p = uiLines(a[4]), n = uiLines(a[5]);
    for (size_t k = 0; k < p.size(); ++k) r.filters.push_back({p[k], k < n.size() ? n[k] : p[k]});
    const ui::Event e = u->ask(r, kind);
    if (e.cancelled || e.texts.empty()) return {Array::cellRow({}), number(0)};
    return {U::cells(e.texts), number(e.indices.empty() ? 1 : e.indices[0])};
  });
  // el_uiinput(prompts, title, lines, defaults) gives a column of texts, or {} after Cancel.
  def("el_uiinput", [u](In&, Values& a, int) -> Values {
    nargs(a, 4, 4);
    R r;
    r.kind = R::Kind::Input;
    r.items = uiLines(a[0]);
    r.title = text(a[1], "The title");
    for (double x : uiNumbers(a[2])) r.lines.push_back(std::max(1, int(x)));
    r.defaults = uiLines(a[3]);
    r.defaults.resize(r.items.size());
    ui::Event e = u->ask(r, "inputdlg");
    if (e.cancelled) return one(Array::cell({0, 0}));
    e.texts.resize(r.items.size());
    return one(cellOfStrings(e.texts, {Eigen::Index(e.texts.size()), 1}));
  });
  def("questdlg", [u, lines](In&, Values& a, int) {
    nargs(a, 1, 6);
    R r;
    r.kind = R::Kind::Question;
    r.icon = "question";
    if (!a[0].is(ClassId::Char) && !a[0].is(ClassId::String) && !a[0].is(ClassId::Cell))
      raise("questdlg: the question must be a text", "EigenKleid:questdlg:badInput");
    r.text = lines(a[0]);
    if (a.size() > 1) r.title = lines(a[1]);
    std::string standard = "Yes";
    if (a.size() > 2) {
      Array last = a.back();
      if (last.is(ClassId::Struct)) {
        const StructData& s = last.structData();
        const auto k = std::find(s.fields.begin(), s.fields.end(), "Default");
        if (k == s.fields.end()) raise("questdlg: the options need the field Default", "EigenKleid:questdlg:badInput");
        last = s.values.at(size_t(k - s.fields.begin()));
      }
      standard = text(last, "The default button");
      for (size_t k = 2; k + 1 < a.size(); ++k)
        if (!a[k].isEmpty()) r.items.push_back(text(a[k], "The button"));
    }
    if (r.items.empty()) r.items = {"Yes", "No", "Cancel"};
    if (std::find(r.items.begin(), r.items.end(), standard) == r.items.end())
      raise("questdlg: the default must be one of the buttons", "EigenKleid:questdlg:badInput");
    r.defaults = {standard};
    return one(Array::chars(U::answer(r, u->ask(r, "questdlg"))));
  });
  // el_uilist(items, title, prompt, multiple, selected, size, ok, cancel) gives the selection and whether OK was used.
  def("el_uilist", [u, lines, none](In&, Values& a, int) -> Values {
    nargs(a, 8, 8);
    R r;
    r.kind = R::Kind::List;
    r.items = uiLines(a[0]);
    r.title = lines(a[1]);
    r.text = lines(a[2]);
    r.multiple = num(a[3]) != 0;
    for (double x : uiNumbers(a[4])) r.selected.push_back(int(x));
    const std::vector<double> size = uiNumbers(a[5]);
    if (size.size() == 2) {
      r.width = size[0];
      r.height = size[1];
    }
    r.okLabel = lines(a[6]);
    r.cancelLabel = lines(a[7]);
    const ui::Event e = u->ask(r, "listdlg");
    if (e.cancelled) return {none(), number(0)};
    std::vector<double> v;
    for (const int k : e.indices)
      if (k >= 1 && k <= int(r.items.size())) v.push_back(k);
    const Eigen::Index n = Eigen::Index(v.size());
    return {Array::make(ClassId::Double, {1, n}, std::move(v)), number(1)};
  });
  // el_uimessage(text, title, icon, mode) gives the figure that stands for the dialog.
  def("el_uimessage", [u, lines](In&, Values& a, int) {
    nargs(a, 4, 4);
    R r;
    r.text = lines(a[0]);
    r.title = lines(a[1]);
    r.icon = lower(lines(a[2]));
    const std::string mode = lower(lines(a[3]));
    if (mode != "modal" && mode != "nonmodal" && mode != "non-modal" && mode != "replace" && mode != "on")
      raise("The mode of the dialog must be modal, nonmodal or replace", "EigenKleid:msgbox:badInput");
    r.modal = mode == "modal";
    if (mode == "replace" || mode == "on")
      for (const GraphicsPtr& f : std::vector<GraphicsPtr>(u->g.state->root->kids))
        if (f->textOf("dialog") == "on" && f->textOf("name") == r.title) f->remove();
    return one(Array::object(u->message(r)));
  });
  // el_uiask(figure, text, title, icon, modal, options, default, cancel, callback, wait) for uialert and uiconfirm.
  def("el_uiask", [u, lines](In&, Values& a, int) -> Values {
    nargs(a, 10, 10);
    const std::string fn = a[5].isEmpty() ? "uialert" : "uiconfirm";
    const GraphicsPtr f = u->figureOf(a, fn.c_str());
    R r;
    r.kind = a[5].isEmpty() ? R::Kind::Message : R::Kind::Question;
    r.figure = f->id;
    r.text = lines(a[1]);
    r.title = lines(a[2]);
    r.icon = lines(a[3]);
    r.modal = num(a[4]) != 0;
    r.items = uiLines(a[5]);
    if (!r.items.empty()) r.defaults = {lines(a[6])};
    r.cancelLabel = lines(a[7]);
    if (num(a[9]) != 0) return one(Array::chars(U::answer(r, u->ask(r, fn))));
    if (!u->interactive()) u->show(r);
    typename U::Pending p;
    p.source = f;
    p.callback = a[8];
    u->open(std::move(r), std::move(p));
    return {};
  });

  // ---- a program that plays the user ----
  def("el_uipost", [u](In&, Values& a, int) -> Values {
    u->post(a);
    return {};
  });
  // el_uiuser(f): without a display, f(request) runs when a function waits and there is no event.
  def("el_uiuser", [u](In&, Values& a, int) -> Values {
    nargs(a, 0, 1);
    u->user = a.empty() ? Array() : a[0];
    return {};
  });
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::sparse)
    in.addScriptFunctions(uiFunctions);
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryUi_H
