// EigenKleid: the interface between the interpreter and a program that shows figures and controls.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Ui_H
#define EigenKleid_Ui_H

#include "Array.h"
#include "EventSignal.h"
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace ui {

constexpr double unknown = std::numeric_limits<double>::quiet_NaN();

// Something that the user did. Any thread can make one and post it. object is the id of a graphics object; an event of
// an object that no longer exists is dropped. Points are pixels from the lower left corner of the figure.
struct Event {
  enum class Kind {
    Action,      // a button or a menu item was used, or a context menu opens
    Value,       // a control has the new value: see value
    Changing,    // the same while the user still drags or types
    Selected,    // the object got the keyboard focus
    ButtonDown,  // object is what is under the pointer, or 0 (the interpreter then looks for the axes)
    ButtonUp,
    Motion,
    Scroll,   // amount is the number of steps, positive downward
    KeyDown,  // object is the figure, or the control with the focus, or 0 for the window with the commands
    KeyUp,
    Resize,    // position is the new place of the figure on the screen; NaN keeps a number
    Close,     // the user wants to close the figure
    Reply,     // the answer to a request
    Scrolled,  // the user moved the contents of a container: x and y are those of ui::scrolling
    Edited     // the user changed a cell of a table: indices are the row and the column, and value is the new text
  };
  Kind kind = Kind::Action;
  uint64_t object = 0;
  // Text for an edit field; a number for a slider or a numeric field; 0 or 1 for a check box, toggle or radio button;
  // the position from 1 for a popup menu; the positions of all selected lines for a list box; the position of a tab for
  // a group of tabs; rows of [row column] for the selected cells of a table; the ids of the selected nodes for a tree.
  Array value;
  double x = unknown, y = unknown;
  int button = 1;  // 1 left, 2 middle, 3 right
  bool doubleClick = false;
  std::vector<double> data;  // the point in the axes under the pointer, x y z, when the program knows it
  double amount = 0;
  std::string character, key;          // "a" and "a"; "" and "leftarrow"; "\r" and "return"
  std::vector<std::string> modifiers;  // "shift", "control", "alt", "command"
  double position[4] = {unknown, unknown, unknown, unknown};
  uint64_t request = 0;
  uint64_t number = 0;  // set by Queue::post
  bool cancelled = false;
  std::vector<std::string> texts;  // full paths, the text of each input field, or the label of the button
  std::vector<int> indices;        // the selected lines, or the used file filter, from 1

  static Event action(uint64_t object) { return make(Kind::Action, object); }
  static Event changed(uint64_t object, Array value) { return make(Kind::Value, object, std::move(value)); }
  static Event changing(uint64_t object, Array value) { return make(Kind::Changing, object, std::move(value)); }
  static Event close(uint64_t figure) { return make(Kind::Close, figure); }
  static Event mouse(Kind kind, uint64_t figureOrObject, double x, double y, int button = 1) {
    Event e = make(kind, figureOrObject);
    e.x = x;
    e.y = y;
    e.button = button;
    return e;
  }
  static Event keyDown(uint64_t object, std::string character, std::string key) {
    Event e = make(Kind::KeyDown, object);
    e.character = std::move(character);
    e.key = std::move(key);
    return e;
  }
  // For a check box in the cell, the value is 0 or 1.
  static Event edited(uint64_t table, int row, int column, Array value) {
    Event e = make(Kind::Edited, table, std::move(value));
    e.indices = {row, column};
    return e;
  }
  static Event scrolled(uint64_t container, double x, double y) { return mouse(Kind::Scrolled, container, x, y); }
  static Event resize(uint64_t figure, double width, double height) {
    Event e = make(Kind::Resize, figure);
    e.position[2] = width;
    e.position[3] = height;
    return e;
  }
  static Event reply(uint64_t request, std::vector<std::string> texts, std::vector<int> indices = {}) {
    Event e = make(Kind::Reply, 0);
    e.request = request;
    e.texts = std::move(texts);
    e.indices = std::move(indices);
    return e;
  }
  static Event cancel(uint64_t request) {
    Event e = make(Kind::Reply, 0);
    e.request = request;
    e.cancelled = true;
    return e;
  }

 private:
  static Event make(Kind k, uint64_t o, Array v = Array()) {
    Event e;
    e.kind = k;
    e.object = o;
    e.value = std::move(v);
    return e;
  }
};

// A dialog that the program shows. The answer is an event of the kind Reply with the same id.
struct Request {
  enum class Kind {
    OpenFile,  // texts: the paths; indices: the filter
    SaveFile,  // the same with one path
    Folder,    // texts: the path
    Input,     // texts: one for each prompt
    Question,  // texts: the label of the button
    List,      // indices: the selected lines
    Message    // only the end of the dialog is of interest
  };
  struct Filter {
    std::string pattern, name;  // "*.png;*.jpg", "Pictures"
  };
  uint64_t id = 0;
  Kind kind = Kind::Message;
  // Message: the figure that stands for the dialog; it has nothing to draw, and closes with the answer. uialert and
  // uiconfirm: the figure in which the dialog appears. Otherwise 0.
  uint64_t figure = 0;
  std::string title, text;
  std::string icon;  // "", "none", "error", "help", "warn", "info", "question", "success" or a file name
  std::string path;  // the folder or file at the start
  bool multiple = false, modal = true;
  std::vector<Filter> filters;
  std::vector<std::string> items;     // the prompts, the labels of the buttons, or the lines of the list
  std::vector<std::string> defaults;  // the text of each input field, or the label of the default button
  std::vector<int> lines;             // the height of each input field in lines
  std::vector<int> selected;          // the lines that are selected at the start, from 1
  std::string okLabel, cancelLabel;   // for a list; for a question, cancelLabel is what Escape gives
  double width = 0, height = 0;       // of a list in pixels, or 0
};

// What a program with a display implements. The interpreter calls all functions on its own thread, and there the
// program can also read and change the graphics objects. In refresh and request it can use Interpreter::call and var,
// but not eval. No events are handled before they return.
struct Backend {
  virtual ~Backend() = default;
  // Whether there is a user. When not, functions that wait for one give the error EigenKleid:ui:noDisplay.
  virtual bool interactive() const { return true; }
  virtual std::string reason() const { return "there is no display"; }  // why there is none
  // The figures can be read and drawn again: at drawnow, and before a wait and after each event when an
  // object changed or an event was done.
  virtual void refresh() {}
  // Shows a dialog and returns at once.
  virtual void request(const Request& r) = 0;
  // The answer is no longer needed.
  virtual void cancel(uint64_t id) { (void)id; }
  // The size in pixels that a text needs; false gives an estimate from the number of characters.
  virtual bool textSize(const std::string& text, const std::string& font, double fontPixels, bool bold, double& width,
                        double& height) {
    (void)text, (void)font, (void)fontPixels, (void)bold, (void)width, (void)height;
    return false;
  }
};
using BackendPtr = std::shared_ptr<Backend>;

struct NullBackend : Backend {
  std::string why;
  explicit NullBackend(std::string w = "there is no display") : why(std::move(w)) {}
  bool interactive() const override { return false; }
  std::string reason() const override { return why; }
  void request(const Request&) override {}
};

// The events of one interpreter. Any thread can call post, also after the end of the interpreter.
class Queue {
 public:
  explicit Queue(std::shared_ptr<internal::EventSignal> signal) : m_signal(std::move(signal)) {}

  // Returns the number of the event, from 1.
  uint64_t post(Event e) {
    uint64_t n;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      n = e.number = ++m_posted;
      if (m_closed) return n;
      Event* last = m_events.empty() ? nullptr : &m_events.back();
      if (last && last->kind == e.kind && last->object == e.object && merges(e.kind))
        *last = merged(*last, std::move(e));
      else
        m_events.push_back(std::move(e));
    }
    m_signal->raise(internal::EventSignal::ui);
    return n;
  }
  // The number up to which all events are done: their new values are stored, or they were dropped. A program that reads
  // it in refresh(), with the objects, knows which of its own values are out of date.
  uint64_t done() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_events.empty() ? m_posted : m_events.front().number - 1;
  }
  // The interpreter ends: drops all events, also later ones.
  void close() {
    std::deque<Event> dropped;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_closed = true;
    dropped.swap(m_events);
  }
  size_t size() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_events.size();
  }
  // Takes the first event that the function accepts.
  template <typename F>
  bool take(F accepts, Event& out) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto e = m_events.begin(); e != m_events.end(); ++e)
      if (accepts(*e)) {
        out = std::move(*e);
        m_events.erase(e);
        return true;
      }
    return false;
  }

 private:
  // Of events that come faster than the callbacks end, only the last one counts.
  static bool merges(Event::Kind k) {
    return k == Event::Kind::Motion || k == Event::Kind::Changing || k == Event::Kind::Resize ||
           k == Event::Kind::Scrolled;
  }
  static Event merged(const Event& old, Event e) {
    if (e.kind == Event::Kind::Resize)
      for (int k = 0; k < 4; ++k)
        if (std::isnan(e.position[k])) e.position[k] = old.position[k];
    return e;
  }

  std::shared_ptr<internal::EventSignal> m_signal;
  mutable std::mutex m_mutex;
  std::deque<Event> m_events;
  uint64_t m_posted = 0;
  bool m_closed = false;
};

}  // namespace ui
}  // namespace EigenKleid

#endif  // EigenKleid_Ui_H
