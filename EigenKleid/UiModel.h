// EigenKleid: the state of controls and containers: default properties, checked values, places in pixels, grid layout.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_UiModel_H
#define EigenKleid_UiModel_H

#include "LibraryGraphics.h"

namespace EigenKleid {
namespace ui {

using Object = internal::GraphicsObject;
using ObjectPtr = internal::GraphicsPtr;

// Pixels from the lower left corner of the area that holds the object, starting with 0.
struct Rect {
  double x = 0, y = 0, width = 0, height = 0;
};

// What a control shows, the same for uicontrol and for uibutton, uislider and the others.
struct View {
  enum class Kind {
    None,  // not a control
    Button,
    Toggle,
    CheckBox,
    Radio,
    Edit,
    Number,  // an edit field for a number
    Label,
    Slider,
    ListBox,
    Popup,
    Panel,  // also a button group; text is the title
    Grid,
    Spinner,  // a number with two arrows, which change it by smallStep
    Table,    // see ui::TableView
    Tabs,     // items are the titles, and selected is the one that is shown
    Tab,      // the page of one tab; it is visible when it is selected
    Tree,     // its children are the nodes, the newest first
    TreeNode  // on: it is selected; open: its own nodes are shown
  };
  Kind kind = Kind::None;
  std::string text;  // lines are separated by \n
  std::vector<std::string> items;
  bool open = false;                                                              // of TreeNode
  std::vector<int> selected;                                                      // from 1
  bool on = false;                                                                // of Toggle, CheckBox and Radio
  double value = 0, minimum = 0, maximum = 1, smallStep = 0.01, largeStep = 0.1;  // the steps are parts of the range
  bool visible = true, enabled = true, editable = true, multiline = false, multiple = false, vertical = false;
  std::string align = "center", tooltip, fontName;
  double fontPixels = 13;
  bool bold = false, italic = false, border = true;
  double color[3] = {0, 0, 0}, background[3] = {0.94, 0.94, 0.94};
  bool transparent = false;
};

}  // namespace ui

namespace internal {

constexpr double pixelsPerInch = 96, characterWidth = 8, characterHeight = 17;
constexpr double tabHeight = 24, tabWidth = 100;  // the strip with the titles of tabs

inline bool startsWithUi(const std::string& type) { return type.size() > 2 && type[0] == 'u' && type[1] == 'i'; }
inline bool isContainer(const std::string& type) {
  return type == "figure" || type == "uipanel" || type == "uibuttongroup" || type == "uitabgroup" || type == "uitab";
}
// The controls that follow uifigure; their font sizes are pixels.
inline bool isComponent(const std::string& type) {
  return startsWithUi(type) && type != "uicontrol" && type != "uimenu" && type != "uicontextmenu" &&
         !isContainer(type) && type != "uigridlayout" && type != "uitable" && type != "uitreenode";
}
inline bool hasUnits(const std::string& type) {
  return isContainer(type) || type == "uicontrol" || type == "axes" || type == "uitable";
}

inline std::string uiAlias(const std::string& type, const std::string& key) {
  if (key == "uicontextmenu") return "contextmenu";
  if (key == "resizefcn") return "sizechangedfcn";
  if (key == "tooltipstring") return "tooltip";
  if (type == "contour" && key == "linecolor") return "edgecolor";
  if (type == "uimenu" && key == "label") return "text";
  if (type == "uimenu" && key == "callback") return "menuselectedfcn";
  if (type == "uicontextmenu" && key == "callback") return "contextmenuopeningfcn";
  if (type == "uibuttongroup" && key == "selectionchangefcn") return "selectionchangedfcn";
  return key;
}

inline std::string uiClassName(const std::string& type) {
  static const std::map<std::string, std::string> names = {{"uicontrol", "control.UIControl"},
                                                           {"uipanel", "container.Panel"},
                                                           {"uibuttongroup", "container.ButtonGroup"},
                                                           {"uimenu", "container.Menu"},
                                                           {"uicontextmenu", "container.ContextMenu"},
                                                           {"uigridlayout", "container.GridLayout"},
                                                           {"uilabel", "control.Label"},
                                                           {"uibutton", "control.Button"},
                                                           {"uistatebutton", "control.StateButton"},
                                                           {"uieditfield", "control.EditField"},
                                                           {"uinumericeditfield", "control.NumericEditField"},
                                                           {"uicheckbox", "control.CheckBox"},
                                                           {"uidropdown", "control.DropDown"},
                                                           {"uislider", "control.Slider"},
                                                           {"uitextarea", "control.TextArea"},
                                                           {"uilistbox", "control.ListBox"},
                                                           {"uispinner", "control.Spinner"},
                                                           {"uiradiobutton", "control.RadioButton"},
                                                           {"uitogglebutton", "control.ToggleButton"},
                                                           {"uitable", "control.Table"},
                                                           {"uitabgroup", "container.TabGroup"},
                                                           {"uitab", "container.Tab"},
                                                           {"uitree", "container.Tree"},
                                                           {"uitreenode", "container.TreeNode"},
                                                           {"gridlayoutoptions", "layout.GridLayoutOptions"}};
  const auto n = names.find(type);
  return n == names.end() ? "" : "matlab.ui." + n->second;
}

inline void uiDefaults(const std::function<void(const char*, std::vector<GraphicsObject::Property>)>& add) {
  using List = std::vector<GraphicsObject::Property>;
  auto t = [](const char* s) { return Array::chars(s); };
  auto n = [](double v) { return Array::scalar(v); };
  auto row = [](std::initializer_list<const char*> s) {
    std::vector<Array> c;
    for (const char* x : s) c.push_back(Array::chars(x));
    return Array::cellRow(std::move(c));
  };
  const Array none = Array::zeros(ClassId::Double, {0, 0}), on = t("on"), off = t("off");
  const Array black = graphicsRow({0, 0, 0}), white = graphicsRow({1, 1, 1}), gray = graphicsRow({0.94, 0.94, 0.94});
  auto with = [](List a, const List& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
  };
  const List font = {{"FontSize", n(10)},        {"FontName", t("Helvetica")}, {"FontWeight", t("normal")},
                     {"FontAngle", t("normal")}, {"FontUnits", t("points")},   {"ForegroundColor", black},
                     {"BackgroundColor", gray}};
  const List old = with(font, {{"Enable", on}, {"Tooltip", t("")}, {"Layout", none}});
  add("uicontrol", with(old, {{"Style", t("pushbutton")},
                              {"Units", t("pixels")},
                              {"Position", graphicsRow({20, 20, 60, 20})},
                              {"String", t("")},
                              {"Value", n(0)},
                              {"Min", n(0)},
                              {"Max", n(1)},
                              {"SliderStep", graphicsRow({0.01, 0.1})},
                              {"ListboxTop", n(1)},
                              {"HorizontalAlignment", t("center")},
                              {"CData", none},
                              {"Callback", t("")},
                              {"KeyPressFcn", t("")},
                              {"KeyReleaseFcn", t("")}}));
  const List panel = with(old, {{"Title", t("")},
                                {"TitlePosition", t("lefttop")},
                                {"BorderType", t("etchedin")},
                                {"BorderWidth", n(1)},
                                {"HighlightColor", white},
                                {"ShadowColor", graphicsRow({0.7, 0.7, 0.7})},
                                {"Units", t("normalized")},
                                {"Position", graphicsRow({0, 0, 1, 1})},
                                {"AutoResizeChildren", off},
                                {"Scrollable", off},
                                {"SizeChangedFcn", t("")}});
  add("uipanel", panel);
  add("uibuttongroup", with(panel, {{"SelectedObject", GraphicsObject::empty()}, {"SelectionChangedFcn", t("")}}));
  add("uimenu", {{"Text", t("")},
                 {"MenuSelectedFcn", t("")},
                 {"Accelerator", t("")},
                 {"Checked", off},
                 {"Separator", off},
                 {"Enable", on},
                 {"Tooltip", t("")},
                 {"ForegroundColor", black}});
  add("uicontextmenu", {{"ContextMenuOpeningFcn", t("")}, {"Position", graphicsRow({0, 0})}});
  add("uigridlayout", {{"RowHeight", row({"1x", "1x"})},
                       {"ColumnWidth", row({"1x", "1x"})},
                       {"RowSpacing", n(10)},
                       {"ColumnSpacing", n(10)},
                       {"Padding", graphicsRow({10, 10, 10, 10})},
                       {"BackgroundColor", gray},
                       {"Scrollable", off},
                       {"Layout", none}});
  add("gridlayoutoptions", {{"Row", n(1)}, {"Column", n(1)}});
  const List control = {{"Position", graphicsRow({100, 100, 100, 22})},
                        {"Enable", on},
                        {"Tooltip", t("")},
                        {"FontSize", n(12)},
                        {"FontName", t("Helvetica")},
                        {"FontWeight", t("normal")},
                        {"FontAngle", t("normal")},
                        {"FontColor", black},
                        {"BackgroundColor", white},
                        {"Layout", none}};
  const List value = with(control, {{"ValueChangedFcn", t("")}});
  const List button = {{"Text", t("Button")}, {"HorizontalAlignment", t("center")}, {"WordWrap", off}, {"Icon", t("")}};
  add("uilabel", with(control, {{"Text", t("Label")},
                                {"HorizontalAlignment", t("left")},
                                {"VerticalAlignment", t("center")},
                                {"WordWrap", off},
                                {"Interpreter", t("none")}}));
  add("uibutton", with(with(control, button), {{"ButtonPushedFcn", t("")}}));
  add("uistatebutton", with(with(value, button), {{"Value", Array::logical(false)}}));
  const List edit = {
      {"HorizontalAlignment", t("left")}, {"Editable", on}, {"Placeholder", t("")}, {"ValueChangingFcn", t("")}};
  add("uieditfield", with(with(value, edit), {{"Value", t("")}, {"CharacterLimits", graphicsRow({0, INFINITY})}}));
  add("uitextarea", with(with(value, edit), {{"Value", Array::cellRow({t("")})}, {"WordWrap", on}}));
  const List numeric = with(value, {{"Value", n(0)},
                                    {"Limits", graphicsRow({-INFINITY, INFINITY})},
                                    {"LowerLimitInclusive", on},
                                    {"UpperLimitInclusive", on},
                                    {"RoundFractionalValues", off},
                                    {"ValueDisplayFormat", t("%11.4g")},
                                    {"HorizontalAlignment", t("right")},
                                    {"Editable", on}});
  add("uinumericeditfield", numeric);
  add("uispinner", with(numeric, {{"Step", n(1)}, {"ValueChangingFcn", t("")}}));
  add("uilistbox", with(value, {{"Items", row({"Item 1", "Item 2", "Item 3", "Item 4"})},
                                {"ItemsData", none},
                                {"Value", t("Item 1")},
                                {"Multiselect", off}}));
  for (const char* s : {"uiradiobutton", "uitogglebutton"})
    add(s, with(with(control, button), {{"Value", Array::logical(false)}}));
  add("uitree", with(control, {{"Multiselect", off},
                               {"SelectedNodes", GraphicsObject::empty()},
                               {"SelectionChangedFcn", t("")},
                               {"NodeExpandedFcn", t("")},
                               {"NodeCollapsedFcn", t("")}}));
  add("uitreenode", {{"Text", t("Node")}, {"NodeData", none}, {"Icon", t("")}, {"Expanded", off}});
  add("uitabgroup", with(old, {{"Units", t("normalized")},
                               {"Position", graphicsRow({0, 0, 1, 1})},
                               {"TabLocation", t("top")},
                               {"AutoResizeChildren", on},
                               {"SelectedTab", GraphicsObject::empty()},
                               {"SelectionChangedFcn", t("")},
                               {"SizeChangedFcn", t("")}}));
  add("uitab", {{"Title", t("")},
                {"Units", t("normalized")},
                {"Tooltip", t("")},
                {"ForegroundColor", black},
                {"BackgroundColor", gray},
                {"AutoResizeChildren", on},
                {"Scrollable", off},
                {"SizeChangedFcn", t("")}});
  add("uitable", with(old, {{"Units", t("pixels")},
                            {"Position", graphicsRow({20, 20, 300, 300})},
                            {"Data", none},
                            {"ColumnName", t("numbered")},
                            {"RowName", t("numbered")},
                            {"ColumnWidth", t("auto")},
                            {"ColumnEditable", Array::zeros(ClassId::Logical, {1, 0})},
                            {"ColumnFormat", Array::cellRow({})},
                            {"ColumnSortable", Array::zeros(ClassId::Logical, {1, 0})},
                            {"RowStriping", on},
                            {"BackgroundColor",
                             Array::make(ClassId::Double, {2, 3}, std::vector<double>{1, 0.94, 1, 0.94, 1, 0.94})},
                            {"Selection", none},
                            {"SelectionType", t("cell")},
                            {"Multiselect", on},
                            {"CellEditCallback", t("")},
                            {"CellSelectionCallback", t("")},
                            {"SelectionChangedFcn", t("")},
                            {"DisplayDataChangedFcn", t("")},
                            {"KeyPressFcn", t("")},
                            {"KeyReleaseFcn", t("")}}));
  add("uicheckbox", with(value, {{"Text", t("Check Box")}, {"Value", Array::logical(false)}, {"WordWrap", off}}));
  add("uidropdown", with(value, {{"Items", row({"Option 1", "Option 2", "Option 3", "Option 4"})},
                                 {"ItemsData", none},
                                 {"Value", t("Option 1")},
                                 {"Placeholder", t("")}}));
  add("uislider", with(value, {{"Value", n(0)},
                               {"Limits", graphicsRow({0, 100})},
                               {"Orientation", t("horizontal")},
                               {"MajorTicks", none},
                               {"MajorTickLabels", Array::cellRow({})},
                               {"MinorTicks", none},
                               {"ValueChangingFcn", t("")}}));
}

// ---- values ----

inline std::vector<double> uiNumbers(const Array& a) {
  if (!isArithmeticClass(a.classId())) return {};
  std::vector<double> v(static_cast<size_t>(a.numel()));
  for (size_t k = 0; k < v.size(); ++k) v[k] = a.elementAs<double>(Eigen::Index(k));
  return v;
}
inline std::vector<double> uiNumbers(const GraphicsObject& o, const std::string& key) {
  const auto p = o.props.find(key);
  return p == o.props.end() ? std::vector<double>() : uiNumbers(p->second.value);
}
inline double uiNumber(const GraphicsObject& o, const std::string& key, double other) {
  const std::vector<double> v = uiNumbers(o, key);
  return v.empty() ? other : v[0];
}

inline std::string uiPlain(const Array& a) {
  if (a.is(ClassId::Char) || a.is(ClassId::String)) return a.text();
  std::string s;
  for (const double x : uiNumbers(a)) {
    char b[40];
    std::snprintf(b, sizeof b, "%.5g", x);
    s += (s.empty() ? "" : "  ") + std::string(b);
  }
  return s;
}
// The lines of a char matrix, a string array or a cell array of texts. bars also separate the lines of one text.
inline std::vector<std::string> uiLines(const Array& a, const char* separators = "") {
  std::vector<std::string> v;
  auto add = [&](std::string s) {
    for (size_t at; (at = s.find_first_of(separators)) != std::string::npos; s.erase(0, at + 1))
      v.push_back(s.substr(0, at));
    v.push_back(std::move(s));
  };
  if (a.is(ClassId::Cell)) {
    for (const Array& x : a.data<Array>()) add(uiPlain(x));
  } else if (a.is(ClassId::Char) && a.rows() > 1) {
    for (Eigen::Index r = 0; r < a.rows(); ++r) {
      std::u16string row;
      for (Eigen::Index c = 0; c < a.cols(); ++c) row.push_back(a.data<char16_t>()[size_t(r + c * a.rows())]);
      std::string s = utf16To8(row.data(), row.size());
      s.erase(s.find_last_not_of(' ') + 1);
      v.push_back(s);
    }
  } else if (a.is(ClassId::String)) {
    for (Eigen::Index k = 0; k < a.numel(); ++k) add(a.data<std::string>()[size_t(k)]);
  } else if (!a.isEmpty()) {
    add(uiPlain(a));
  }
  return v;
}
inline std::string uiJoined(const std::vector<std::string>& v) {
  std::string s;
  for (size_t k = 0; k < v.size(); ++k) s += (k ? "\n" : "") + v[k];
  return s;
}

inline bool sameValue(const Array& a, const Array& b) {
  if (a.is(ClassId::Object) || b.is(ClassId::Object)) return graphicsOf(a) && graphicsOf(a) == graphicsOf(b);
  if ((a.is(ClassId::Char) || a.is(ClassId::String)) != (b.is(ClassId::Char) || b.is(ClassId::String))) return false;
  if (a.numel() == b.numel() && isArithmeticClass(a.classId()) && isArithmeticClass(b.classId()))
    return uiNumbers(a) == uiNumbers(b);
  std::string x, y;
  serialize(a.is(ClassId::String) ? Array::chars(a.text()) : a, x);
  serialize(b.is(ClassId::String) ? Array::chars(b.text()) : b, y);
  return x == y;
}

[[noreturn]] inline void badUiValue(const GraphicsObject& o, const std::string& what) {
  raise(o.type + ": " + what, "EigenKleid:ui:badValue");
}

// The values of the choices of a drop-down list: ItemsData, or else the texts.
inline std::vector<Array> dropDownValues(const GraphicsObject& o) {
  const Array& data = o.props.at("itemsdata").value;
  std::vector<Array> v;
  if (data.is(ClassId::Cell)) return data.data<Array>();
  for (Eigen::Index k = 0; k < data.numel(); ++k)
    v.push_back(data.is(ClassId::String) ? Array::chars(data.data<std::string>()[size_t(k)])
                                         : Array::scalar(data.elementAs<double>(k)));
  if (v.empty())
    for (const std::string& s : uiLines(o.props.at("items").value)) v.push_back(Array::chars(s));
  return v;
}
// The position of the value of a drop-down list from 1, or 0.
inline int dropDownIndex(const GraphicsObject& o, const Array& value) {
  const std::vector<Array> v = dropDownValues(o);
  for (size_t k = 0; k < v.size(); ++k)
    if (sameValue(v[k], value)) return int(k) + 1;
  return 0;
}

// The single values in the property Value of a list box.
inline std::vector<Array> listParts(const Array& a) {
  if (a.is(ClassId::Cell)) return a.data<Array>();
  std::vector<Array> v;
  if (a.is(ClassId::Char)) {
    if (!a.isEmpty()) v.push_back(a);
  } else if (a.is(ClassId::String)) {
    for (const std::string& s : a.data<std::string>()) v.push_back(Array::chars(s));
  } else {
    for (const double x : uiNumbers(a)) v.push_back(Array::scalar(x));
  }
  return v;
}
// The value of a list box for these positions.
inline Array listValue(const GraphicsObject& o, const std::vector<int>& at) {
  const std::vector<Array> all = dropDownValues(o);
  if (at.empty()) return Array::make(ClassId::Cell, {0, 0}, std::vector<Array>());
  if (o.textOf("multiselect") != "on") return all[size_t(at[0]) - 1];
  std::vector<Array> v;
  for (const int k : at) v.push_back(all[size_t(k) - 1]);
  const Array& data = o.props.at("itemsdata").value;
  if (data.isEmpty() || data.is(ClassId::Cell) || data.is(ClassId::String)) return Array::cellRow(std::move(v));
  std::vector<double> x;
  for (const Array& a : v) x.push_back(a.elementAs<double>(0));
  return Array::make(ClassId::Double, {1, Eigen::Index(x.size())}, std::move(x));
}

inline bool isRadio(const std::string& type) { return type == "uiradiobutton" || type == "uitogglebutton"; }
// The tabs of a group or the nodes of a tree, in the order in which they are shown.
inline std::vector<GraphicsPtr> uiPages(const GraphicsObject& o, const char* type) {
  std::vector<GraphicsPtr> v;
  for (auto p = o.kids.rbegin(); p != o.kids.rend(); ++p)
    if ((*p)->type == type) v.push_back(*p);
  return v;
}
inline bool tabIsShown(const GraphicsObject& tab) {
  const GraphicsPtr up = tab.parent.lock();
  return up && up->has("selectedtab") && graphicsOf(up->props.at("selectedtab").value).get() == &tab;
}

inline void uiTableCheck(const GraphicsObject& o, const std::string& k, Array& v) {
  const bool text = v.is(ClassId::Char) || v.is(ClassId::String);
  auto oneOf = [&](std::initializer_list<const char*> known) {
    const std::string s = text ? graphicsKey(v.text()) : "";
    if (std::none_of(known.begin(), known.end(), [&](const char* x) { return s == x; }))
      badUiValue(o, "unknown value of " + k);
    v = Array::chars(s);
  };
  if (k == "data") {
    if (v.is(ClassId::Cell)) {
      for (const Array& a : v.data<Array>())
        if (!a.isEmpty() && !a.is(ClassId::Char) &&
            !(a.numel() == 1 && (isArithmeticClass(a.classId()) || a.is(ClassId::String))))
          badUiValue(o, "each cell of Data must be a number, a logical value or a text");
    } else if (v.is(ClassId::Object)) {
      if (v.className() != "table") badUiValue(o, "Data must be a matrix, a cell array or a table");
    } else if ((!isArithmeticClass(v.classId()) && !v.is(ClassId::String)) || v.is(ClassId::Char)) {
      badUiValue(o, "Data must be a matrix, a cell array or a table");
    }
    if (v.dims().size() > 2) badUiValue(o, "Data must have two dimensions");
  } else if (k == "columneditable" || k == "columnsortable") {
    if (!v.is(ClassId::Logical) && !v.isEmpty()) badUiValue(o, k + " must be logical");
  } else if (k == "columnformat") {
    if (!v.is(ClassId::Cell) && !v.isEmpty()) badUiValue(o, "ColumnFormat must be a cell array");
  } else if (k == "columnname" || k == "rowname") {
    if (!text && !v.is(ClassId::Cell) && !v.isEmpty()) badUiValue(o, k + " must be 'numbered', texts or empty");
  } else if (k == "multiselect" || k == "rowstriping") {
    oneOf({"on", "off"});
  } else if (k == "selectiontype") {
    oneOf({"cell", "row", "column"});
  } else if (k == "selection" && !v.isEmpty()) {
    const bool cells = o.textOf("selectiontype") == "cell";
    if (uiNumbers(v).empty() || v.is(ClassId::Char) || (cells ? v.cols() != 2 : v.rows() != 1 && v.cols() != 1))
      badUiValue(o, "Selection must have rows of [row column], or a list of rows or columns");
  }
}

// A size of a grid: pixels, a weight ("2x"), or the size of the contents ("fit").
struct GridTrack {
  double pixels = 0, weight = 0;
  bool fit = false;
};
inline GridTrack gridTrack(const GraphicsObject& o, const Array& a) {
  GridTrack t;
  if (isArithmeticClass(a.classId()) && !a.is(ClassId::Char) && a.numel() == 1 && a.elementAs<double>(0) >= 0) {
    t.pixels = a.elementAs<double>(0);
    return t;
  }
  const std::string s = a.is(ClassId::Char) || a.is(ClassId::String) ? graphicsKey(a.text()) : "";
  if (s == "fit") {
    t.fit = true;
    return t;
  }
  char* end = nullptr;
  t.weight = std::strtod(s.c_str(), &end);
  if (s.empty() || end == s.c_str() || std::string(end) != "x" || !(t.weight > 0) || !std::isfinite(t.weight))
    badUiValue(o, "a size must be a number of pixels, 'fit', or a weight such as '1x'");
  return t;
}

// Checks a new value and brings it into the form that is stored.
inline void uiCheck(GraphicsObject& o, const std::string& k, Array& v) {
  auto number = [&](const Array& a) {
    if (!isArithmeticClass(a.classId()) || a.is(ClassId::Char) || a.isComplex() || a.numel() != 1 ||
        std::isnan(a.elementAs<double>(0)))
      badUiValue(o, "the value must be a real number");
    return a.elementAs<double>(0);
  };
  const bool text = v.is(ClassId::Char) || v.is(ClassId::String);
  if (k == "position" && (hasUnits(o.type) || isComponent(o.type))) {
    const std::vector<double> p = uiNumbers(v);
    if (p.size() != 4 || v.is(ClassId::Char) || !(p[2] >= 0 && p[3] >= 0))
      raise(o.type + ": the position must be [left bottom width height]", "EigenKleid:hg:badPosition");
  }
  if (o.type == "uicontrol" && k == "style") {
    static const char* styles[] = {"pushbutton", "togglebutton", "checkbox", "radiobutton", "edit",
                                   "text",       "slider",       "listbox",  "popupmenu",   "frame"};
    const std::string s = text ? graphicsKey(v.text()) : "";
    std::string found;
    for (const char* x : styles)
      if (!s.empty() && std::string(x).compare(0, s.size(), s) == 0 && found.empty()) found = x;
    if (found.empty()) raise("uicontrol: unknown style '" + s + "'", "EigenKleid:uicontrol:badStyle");
    v = Array::chars(found);
  }
  if (k == "enable" && startsWithUi(o.type) && text) {
    const std::string s = graphicsKey(v.text());
    if (s != "on" && s != "off" && s != "inactive") badUiValue(o, "Enable must be 'on', 'off' or 'inactive'");
    v = Array::chars(s);
  }
  if (o.type == "uigridlayout" && (k == "rowheight" || k == "columnwidth")) {
    std::vector<Array> c;
    if (v.is(ClassId::Cell))
      c = v.data<Array>();
    else if (v.is(ClassId::Char))
      c = {v};
    else if (v.is(ClassId::String))
      for (const std::string& s : v.data<std::string>()) c.push_back(Array::chars(s));
    else
      for (double x : uiNumbers(v)) c.push_back(Array::scalar(x));
    for (const Array& x : c) gridTrack(o, x);
    v = Array::cellRow(std::move(c));
  }
  if (o.type == "uigridlayout" && k == "padding") {
    const std::vector<double> p = uiNumbers(v);
    if (p.size() != 4 && p.size() != 1) badUiValue(o, "Padding must be [left bottom right top]");
    if (p.size() == 1) v = graphicsRow({p[0], p[0], p[0], p[0]});
  }
  if (o.type == "gridlayoutoptions" && (k == "row" || k == "column")) {
    const std::vector<double> p = uiNumbers(v);
    if (p.empty() || p.size() > 2 || !(p[0] >= 1) || p.back() < p[0] || p[0] != std::floor(p[0]) ||
        p.back() != std::floor(p.back()) || p.back() > 10000)
      badUiValue(o, "a row or column must be a positive integer or [first last]");
  }
  if (o.type == "uitable") return uiTableCheck(o, k, v);
  if (o.type == "uitabgroup" && k == "selectedtab") {
    const GraphicsPtr tab = graphicsOf(v);
    if (!tab || tab->type != "uitab" || tab->parent.lock() != o.self())
      badUiValue(o, "SelectedTab must be a tab of the group");
  }
  if (o.type == "uitab" && k == "title") v = Array::chars(uiPlain(v));
  if (o.type == "uitree" && k == "selectednodes") {
    if (o.textOf("multiselect") != "on" && v.numel() > 1) badUiValue(o, "only one node can be selected");
    if (v.isEmpty()) v = GraphicsObject::empty();
    for (Eigen::Index i = 0; i < v.numel(); ++i) {
      const GraphicsPtr p = graphicsOf(v, size_t(i));
      if (!p || p->type != "uitreenode" || p->above("uitree") != o.self())
        badUiValue(o, "SelectedNodes must be nodes of the tree");
    }
  }
  if (!isComponent(o.type)) return;
  if (k == "text") v = Array::chars(uiJoined(uiLines(v)));
  if (k == "limits") {
    const std::vector<double> p = uiNumbers(v);
    if (p.size() != 2 || !(p[0] < p[1])) badUiValue(o, "Limits must be two increasing numbers");
  }
  if (k == "items") {
    std::vector<Array> c;
    for (const std::string& s : uiLines(v)) c.push_back(Array::chars(s));
    v = Array::cellRow(std::move(c));
  }
  if (o.type == "uispinner" && k == "step" && !(number(v) > 0)) badUiValue(o, "Step must be positive");
  if (o.type == "uilistbox" && k == "multiselect") {
    const std::string s = text ? graphicsKey(v.text()) : "";
    if (s != "on" && s != "off") badUiValue(o, "Multiselect must be 'on' or 'off'");
    v = Array::chars(s);
  }
  if (k != "value") return;
  if (o.type == "uilistbox") {
    std::vector<int> at;
    for (const Array& x : listParts(v)) at.push_back(dropDownIndex(o, x));
    if (std::count(at.begin(), at.end(), 0)) badUiValue(o, "the value must be an element of Items or ItemsData");
    if (at.size() > 1 && o.textOf("multiselect") != "on") badUiValue(o, "only one element can be selected");
    v = listValue(o, at);
  } else if (isRadio(o.type)) {
    v = Array::logical(number(v) != 0);
  } else if (o.type == "uieditfield") {
    if (!text || (v.is(ClassId::Char) && v.rows() > 1)) badUiValue(o, "the value must be a text");
  } else if (o.type == "uitextarea") {
    std::vector<Array> c;
    for (const std::string& s : uiLines(v)) c.push_back(Array::chars(s));
    if (c.empty()) c.push_back(Array::chars(""));
    const Eigen::Index n = Eigen::Index(c.size());
    v = Array::make(ClassId::Cell, {n, 1}, std::move(c));
  } else if (o.type == "uicheckbox" || o.type == "uistatebutton") {
    v = Array::logical(number(v) != 0);
  } else if (o.type == "uinumericeditfield" || o.type == "uispinner" || o.type == "uislider") {
    double x = number(v);
    const std::vector<double> lim = uiNumbers(o, "limits");
    if (o.textOf("roundfractionalvalues") == "on") x = std::round(x);
    if (x < lim[0] || x > lim[1] || (x == lim[0] && o.textOf("lowerlimitinclusive") == "off") ||
        (x == lim[1] && o.textOf("upperlimitinclusive") == "off"))
      badUiValue(o, "the value must be inside of the limits");
    v = Array::scalar(x);
  } else if (o.type == "uidropdown") {
    if (!v.isEmpty() && !dropDownIndex(o, v)) badUiValue(o, "the value must be an element of Items or ItemsData");
  }
}

// The radio and toggle buttons of a group are on one at a time.
inline void selectInGroup(GraphicsObject& group, const GraphicsPtr& chosen) {
  for (const GraphicsPtr& p : group.kids) {
    const std::string s = p->textOf("style");
    if (isRadio(p->type)) {
      p->put("Value", Array::logical(p == chosen));
      p->touch();
      continue;
    }
    if (p->type != "uicontrol" || (s != "radiobutton" && s != "togglebutton")) continue;
    const double value = uiNumber(*p, p == chosen ? "max" : "min", p == chosen);
    if (uiNumber(*p, "value", 0) == value) continue;
    p->put("Value", Array::scalar(value));
    p->touch();
  }
  group.put("SelectedObject", chosen ? Array::object(chosen) : GraphicsObject::empty());
  group.touch();
}
inline GraphicsPtr groupOf(const GraphicsObject& o) {
  const std::string s = o.textOf("style");
  const GraphicsPtr up = o.parent.lock();
  const bool button = isRadio(o.type) || (o.type == "uicontrol" && (s == "radiobutton" || s == "togglebutton"));
  return button && up && up->type == "uibuttongroup" ? up : nullptr;
}

// Brings other properties into agreement with a changed one.
inline void uiFollow(GraphicsObject& o, const std::string& k) {
  if (o.type == "uibuttongroup" && k == "selectedobject") {
    selectInGroup(o, graphicsOf(o.props.at(k).value));
  } else if (o.type == "uicontrol" && k == "value") {
    if (const GraphicsPtr g = groupOf(o)) {
      const bool on = uiNumber(o, "value", 0) != uiNumber(o, "min", 0);
      if (on || graphicsOf(g->props.at("selectedobject").value) == o.self()) selectInGroup(*g, on ? o.self() : nullptr);
    }
  } else if (isRadio(o.type) && k == "value") {
    // One button is always on: without another choice it is the first one.
    if (const GraphicsPtr g = groupOf(o)) {
      if (uiNumber(o, "value", 0) != 0) return selectInGroup(*g, o.self());
      if (graphicsOf(g->props.at("selectedobject").value) != o.self()) return;
      for (auto p = g->kids.rbegin(); p != g->kids.rend(); ++p)
        if (isRadio((*p)->type)) return selectInGroup(*g, *p);
    }
  } else if (o.type == "uitable" && (k == "data" || k == "selectiontype")) {
    o.put("Selection", Array::zeros(ClassId::Double, {0, 0}));
  } else if (o.type == "uilistbox" && (k == "items" || k == "itemsdata" || k == "multiselect")) {
    std::vector<int> at;
    for (const Array& x : listParts(o.props.at("value").value))
      if (const int i = dropDownIndex(o, x)) at.push_back(i);
    const bool one = o.textOf("multiselect") != "on";
    if (at.empty() && one && !dropDownValues(o).empty()) at = {1};
    if (one && at.size() > 1) at.resize(1);
    o.put("Value", listValue(o, at));
  } else if (k == "limits" && isComponent(o.type)) {
    const std::vector<double> lim = uiNumbers(o, "limits");
    o.put("Value", Array::scalar(std::min(std::max(uiNumber(o, "value", 0), lim[0]), lim[1])));
  } else if (o.type == "uidropdown" && (k == "items" || k == "itemsdata")) {
    if (dropDownIndex(o, o.props.at("value").value)) return;
    const std::vector<Array> v = dropDownValues(o);
    o.put("Value", v.empty() ? Array::zeros(ClassId::Double, {0, 0}) : v[0]);
  }
}

// ---- places ----

inline ui::Rect uiRect(const GraphicsObject& o);

// The font size of an object in pixels.
inline double fontPixels(const GraphicsObject& o) {
  const double size = uiNumber(o, "fontsize", 10);
  const std::string u = o.textOf("fontunits");
  if (u == "pixels" || (u.empty() && isComponent(o.type))) return size;
  if (u == "inches") return size * pixelsPerInch;
  if (u == "centimeters") return size * pixelsPerInch / 2.54;
  if (u == "normalized") {
    const std::vector<double> p = uiNumbers(o, "position");
    return p.size() == 4 && o.textOf("units") == "pixels" ? size * p[3] : size * uiRect(o).height;
  }
  return size * pixelsPerInch / 72;
}

// The area inside of a figure or panel, from its own lower left corner.
inline ui::Rect uiContents(const GraphicsObject& o) {
  ui::Rect r = uiRect(o);
  r.x = r.y = 0;
  if (o.type == "uitabgroup") {
    const std::string at = o.textOf("tablocation");
    const bool side = at == "left" || at == "right";
    const double strip = std::min(side ? tabWidth : tabHeight, side ? r.width : r.height);
    if (at == "left") r.x = strip;
    if (at == "bottom") r.y = strip;
    (side ? r.width : r.height) -= strip;
    return r;
  }
  if (o.type != "uipanel" && o.type != "uibuttongroup") return r;
  const double border = o.textOf("bordertype") == "none" ? 0 : uiNumber(o, "borderwidth", 1);
  const double title = o.textOf("title").empty() ? 0 : std::round(1.5 * fontPixels(o));
  const bool bottom = o.textOf("titleposition").find("bottom") != std::string::npos;
  r.x = border;
  r.y = border + (bottom ? title : 0);
  r.width = std::max(0.0, r.width - 2 * border);
  r.height = std::max(0.0, r.height - 2 * border - title);
  return r;
}

// The size of the area that normalized units refer to.
inline ui::Rect uiReference(const GraphicsObject& o) {
  GraphicsPtr p = o.parent.lock();
  while (p && (p->type == "tiledlayout" || p->type == "axes")) p = p->parent.lock();
  if (p && p->type != "root") return p->type == "uigridlayout" ? uiRect(*p) : uiContents(*p);
  if (o.type != "figure") return {0, 0, 560, 420};
  auto s = o.state.lock();
  const std::vector<double> z = s && s->root ? uiNumbers(*s->root, "screensize") : std::vector<double>();
  return z.size() == 4 ? ui::Rect{0, 0, z[2], z[3]} : ui::Rect{0, 0, 1920, 1080};
}

// Pixels for one unit in each direction. Positions in pixels start with 1, the others with 0.
inline std::pair<double, double> unitPixels(const GraphicsObject& o, const std::string& units) {
  if (units == "normalized") {
    const ui::Rect r = uiReference(o);
    return {r.width, r.height};
  }
  if (units == "characters") return {characterWidth, characterHeight};
  const double s = units == "inches"        ? pixelsPerInch
                   : units == "centimeters" ? pixelsPerInch / 2.54
                   : units == "points"      ? pixelsPerInch / 72
                                            : 1;
  return {s, s};
}
inline ui::Rect toPixels(const GraphicsObject& o, const std::vector<double>& p, const std::string& units) {
  if (p.size() != 4) return {};
  const auto s = unitPixels(o, units);
  const double first = units == "pixels" || units.empty() ? 1 : 0;
  return {(p[0] - first) * s.first, (p[1] - first) * s.second, p[2] * s.first, p[3] * s.second};
}
inline Array fromPixels(const GraphicsObject& o, const ui::Rect& r, const std::string& units) {
  auto s = unitPixels(o, units);
  if (!(s.first > 0)) s.first = 1;
  if (!(s.second > 0)) s.second = 1;
  const double first = units == "pixels" || units.empty() ? 1 : 0;
  return graphicsRow({r.x / s.first + first, r.y / s.second + first, r.width / s.first, r.height / s.second});
}

// The size of all cells and headings of a table, in pixels (UiTable.h).
inline void uiTableSize(const GraphicsObject& o, double& width, double& height);
inline void uiTextSize(const GraphicsObject& o, const std::string& text, double& width, double& height) {
  const double px = fontPixels(o);
  const bool bold = o.textOf("fontweight") == "bold";
  if (auto s = o.state.lock())
    if (s->textSize && s->textSize(text, o.textOf("fontname"), px, bold, width, height)) return;
  size_t longest = 0, now = 0, lines = 1;
  for (const char c : text) {
    if (c == '\n') {
      ++lines;
      now = 0;
    } else if ((static_cast<unsigned char>(c) & 0xc0) != 0x80) {
      longest = std::max(longest, ++now);
    }
  }
  width = double(longest) * px * (bold ? 0.6 : 0.55);
  height = double(lines) * px * 1.25;
}

inline Array uiLayout(const GraphicsObject& o) {
  const auto p = o.props.find("layout");
  return p == o.props.end() ? Array() : p->second.value;
}
// The first and the last row or column of an object in a grid, from 1.
inline std::pair<int, int> gridSpan(const GraphicsObject& o, bool rows) {
  const GraphicsPtr l = graphicsOf(uiLayout(o));
  const std::vector<double> v = l ? uiNumbers(*l, rows ? "row" : "column") : std::vector<double>();
  return v.empty() ? std::make_pair(1, 1) : std::make_pair(int(v[0]), int(v.back()));
}
inline bool inGrid(const GraphicsObject& o) {
  const GraphicsPtr p = o.parent.lock();
  return p && p->type == "uigridlayout" && graphicsOf(uiLayout(o));
}

// The sizes of the rows or columns of a grid; those after the given ones that an object uses have the weight 1.
inline std::vector<GridTrack> gridTracks(const GraphicsObject& grid, bool rows) {
  std::vector<GridTrack> t;
  for (const Array& a : grid.props.at(rows ? "rowheight" : "columnwidth").value.data<Array>())
    t.push_back(gridTrack(grid, a));
  size_t used = t.size();
  for (const GraphicsPtr& p : grid.kids)
    if (inGrid(*p)) used = std::max(used, size_t(gridSpan(*p, rows).second));
  GridTrack one;
  one.weight = 1;
  t.resize(used, one);
  return t;
}

inline void uiNatural(const GraphicsObject& o, double& width, double& height);
inline ui::View uiView(const GraphicsObject& o);

// The size that the contents of one row or column need.
inline double fitTrack(const GraphicsObject& grid, bool rows, int k) {
  double size = 0;
  for (const GraphicsPtr& p : grid.kids) {
    if (!inGrid(*p) || gridSpan(*p, rows) != std::make_pair(k, k)) continue;
    double w = 0, h = 0;
    uiNatural(*p, w, h);
    size = std::max(size, rows ? h : w);
  }
  return size;
}
// The start of each row or column from the left or the top, and its size.
inline std::vector<std::pair<double, double>> gridPlaces(const GraphicsObject& grid, bool rows, double total) {
  std::vector<GridTrack> t = gridTracks(grid, rows);
  const std::vector<double> pad = uiNumbers(grid, "padding");
  const double spacing = uiNumber(grid, rows ? "rowspacing" : "columnspacing", 10);
  double left = total - pad[rows ? 1 : 0] - pad[rows ? 3 : 2] - spacing * double(t.empty() ? 0 : t.size() - 1), sum = 0;
  for (size_t k = 0; k < t.size(); ++k) {
    if (t[k].fit) t[k].pixels = fitTrack(grid, rows, int(k) + 1);
    left -= t[k].pixels;
    sum += t[k].weight;
  }
  std::vector<std::pair<double, double>> v;
  double at = pad[rows ? 3 : 0];
  for (const GridTrack& x : t) {
    const double size = x.weight > 0 ? std::max(0.0, left) * x.weight / sum : x.pixels;
    v.emplace_back(at, size);
    at += size + spacing;
  }
  return v;
}

// The size that an object needs for its contents, for rows and columns with 'fit'.
inline void uiNatural(const GraphicsObject& o, double& width, double& height) {
  if (o.type == "uigridlayout") {
    const std::vector<double> pad = uiNumbers(o, "padding");
    for (const bool rows : {false, true}) {
      const std::vector<GridTrack> t = gridTracks(o, rows);
      double size = pad[rows ? 1 : 0] + pad[rows ? 3 : 2];
      for (size_t k = 0; k < t.size(); ++k)
        size += (k ? uiNumber(o, rows ? "rowspacing" : "columnspacing", 10) : 0) +
                (t[k].weight > 0 || t[k].fit ? fitTrack(o, rows, int(k) + 1) : t[k].pixels);
      (rows ? height : width) = size;
    }
    return;
  }
  if (o.type == "axes" || isContainer(o.type)) {
    width = o.type == "axes" ? 400 : 260;
    height = o.type == "axes" ? 300 : 220;
    for (const GraphicsPtr& p : o.kids)
      if (p->type == "uigridlayout") {
        uiNatural(*p, width, height);
        const double border = o.textOf("bordertype") == "none" ? 0 : 2 * uiNumber(o, "borderwidth", 1);
        width += border;
        height += border + (o.textOf("title").empty() ? 0 : std::round(1.5 * fontPixels(o)));
      }
    return;
  }
  if (o.type == "uitable" || o.type == "uitree") {
    width = o.type == "uitable" ? 300 : 150;
    height = o.type == "uitable" ? 200 : 150;
    return;
  }
  const ui::View v = uiView(o);
  using Kind = ui::View::Kind;
  uiTextSize(o, v.text, width, height);
  if (v.kind == Kind::Button || v.kind == Kind::Toggle) width += 20;
  if (v.kind == Kind::CheckBox || v.kind == Kind::Radio) width += 20;
  if (v.kind == Kind::Label) width += 4;
  if (v.kind == Kind::Edit || v.kind == Kind::Number || v.kind == Kind::Spinner) width = v.multiline ? 150 : 100;
  if (v.kind == Kind::Edit && v.multiline) height = std::max(height, 60.0);
  if (v.kind == Kind::Slider) {
    width = v.vertical ? 40 : 150;
    height = v.vertical ? 150 : 40;
  }
  if (v.kind == Kind::Popup || v.kind == Kind::ListBox) {
    uiTextSize(o, uiJoined(v.items), width, height);
    width += 30;
    if (v.kind == Kind::Popup) height = 0;
  }
  width = std::ceil(width);
  height = std::max(v.kind == Kind::Label && isComponent(o.type) ? 22.0 : 20.0, std::ceil(height + 4));
}

// The place of an object in the contents of its parent.
inline ui::Rect uiRect(const GraphicsObject& o) {
  const GraphicsPtr up = o.parent.lock();
  if (o.type == "uigridlayout" && !inGrid(o)) {
    if (!up) return {};
    ui::Rect r = uiContents(*up);
    r.x = r.y = 0;
    return r;
  }
  if (up && inGrid(o)) {
    const ui::Rect g = uiRect(*up);
    const auto rows = gridPlaces(*up, true, g.height), columns = gridPlaces(*up, false, g.width);
    const auto r = gridSpan(o, true), c = gridSpan(o, false);
    const auto &top = rows[size_t(r.first - 1)], &bottom = rows[size_t(r.second - 1)];
    const auto &left = columns[size_t(c.first - 1)], &right = columns[size_t(c.second - 1)];
    return {left.first, g.height - bottom.first - bottom.second, right.first + right.second - left.first,
            bottom.first + bottom.second - top.first};
  }
  if (o.type == "uitab") {
    ui::Rect r = up ? uiContents(*up) : ui::Rect();
    r.x = r.y = 0;
    return r;
  }
  if (o.type == "tiledlayout") return up ? uiContents(*up) : ui::Rect();
  const std::string units = o.textOf("units");
  return toPixels(o, uiNumbers(o, "position"), units.empty() ? "pixels" : units);
}

// Gives a new object in a grid the first free cell, row by row; a new row follows when all are used.
inline void placeInGrid(const GraphicsPtr& p, const std::function<GraphicsPtr(const char*)>& make) {
  const GraphicsPtr grid = p->parent.lock();
  if (!grid || grid->type != "uigridlayout" || p->type == "uicontextmenu") return;
  const size_t columns = std::max<size_t>(1, gridTracks(*grid, false).size());
  std::set<std::pair<int, int>> used;
  for (const GraphicsPtr& q : grid->kids) {
    if (q == p || !inGrid(*q)) continue;
    const auto r = gridSpan(*q, true), c = gridSpan(*q, false);
    for (int i = r.first; i <= r.second; ++i)
      for (int j = c.first; j <= c.second; ++j) used.insert({i, j});
  }
  int k = 0;
  while (used.count({k / int(columns) + 1, k % int(columns) + 1})) ++k;
  const GraphicsPtr l = make("gridlayoutoptions");
  l->put("Row", Array::scalar(k / int(columns) + 1));
  l->put("Column", Array::scalar(k % int(columns) + 1));
  p->put("Layout", Array::object(l));
}

// The properties that are calculated from others; false when the stored value counts.
inline bool uiProperty(const GraphicsObject& o, const std::string& k, Array& out) {
  if (k == "position" || k == "innerposition" || k == "outerposition") {
    if (o.type == "uimenu") {
      const GraphicsPtr up = o.parent.lock();
      double n = 0;
      if (up)
        for (auto p = up->kids.rbegin(); p != up->kids.rend(); ++p) {
          if ((*p)->type == "uimenu") ++n;
          if (p->get() == &o) break;
        }
      out = Array::scalar(n);
      return true;
    }
    if (inGrid(o) || o.type == "uigridlayout" || o.type == "uitab") {
      const bool units = o.type == "axes" || o.type == "uicontrol" || o.type == "uitab" || o.type == "uitable";
      out = fromPixels(o, uiRect(o), units ? o.textOf("units") : "pixels");
      return true;
    }
    if (k != "position" && startsWithUi(o.type) && o.has("position")) {
      out = o.props.at("position").value;
      return true;
    }
    return false;
  }
  if ((o.type == "uicontrol" || o.type == "uitable") && k == "extent") {
    double w = 0, h = 0;
    if (o.type == "uitable")
      uiTableSize(o, w, h);
    else
      uiTextSize(o, uiJoined(uiLines(o.props.at("string").value)), w, h);
    const auto s = unitPixels(o, o.textOf("units"));
    out = graphicsRow({0, 0, (w + 4) / std::max(s.first, 1e-9), (h + 4) / std::max(s.second, 1e-9)});
    return true;
  }
  if (o.type == "uigridlayout" && (k == "rowheight" || k == "columnwidth")) {
    std::vector<Array> c = o.props.at(k).value.data<Array>();
    c.resize(gridTracks(o, k == "rowheight").size(), Array::chars("1x"));
    out = Array::cellRow(std::move(c));
    return true;
  }
  if (o.type == "uilistbox" && k == "valueindex") {
    std::vector<double> at;
    for (const Array& x : listParts(o.props.at("value").value)) at.push_back(dropDownIndex(o, x));
    out = Array::make(ClassId::Double, {at.empty() ? 0 : 1, Eigen::Index(at.size())}, std::move(at));
    return true;
  }
  if (o.type == "uidropdown" && k == "valueindex") {
    const int n = dropDownIndex(o, o.props.at("value").value);
    out = n ? Array::scalar(n) : Array::zeros(ClassId::Double, {0, 0});
    return true;
  }
  if (o.type == "uibuttongroup" && k == "buttons") {
    std::vector<GraphicsPtr> v;
    for (auto p = o.kids.rbegin(); p != o.kids.rend(); ++p)
      if (groupOf(**p)) v.push_back(*p);
    out = GraphicsObject::column(v);
    return true;
  }
  return false;
}

inline bool uiColor(const Array& a, double (&rgb)[3]) {
  const std::vector<double> v = a.is(ClassId::Char) ? std::vector<double>() : uiNumbers(a);
  if (v.size() == 3) {
    std::copy(v.begin(), v.end(), rgb);
    return true;
  }
  if (!a.is(ClassId::Char)) return false;
  const std::string s = graphicsKey(a.text());
  if (s.size() == 7 && s[0] == '#') {
    for (size_t k = 0; k < 3; ++k) rgb[k] = double(std::strtol(s.substr(1 + 2 * k, 2).c_str(), nullptr, 16)) / 255;
    return true;
  }
  static const struct {
    const char *name, *letter;
    double rgb[3];
  } colors[] = {{"red", "r", {1, 0, 0}},   {"green", "g", {0, 1, 0}},   {"blue", "b", {0, 0, 1}},
                {"cyan", "c", {0, 1, 1}},  {"magenta", "m", {1, 0, 1}}, {"yellow", "y", {1, 1, 0}},
                {"black", "k", {0, 0, 0}}, {"white", "w", {1, 1, 1}}};
  for (const auto& c : colors)
    if (s == c.name || s == c.letter) {
      std::copy(c.rgb, c.rgb + 3, rgb);
      return true;
    }
  return false;
}

inline ui::View uiView(const GraphicsObject& o) {
  using Kind = ui::View::Kind;
  static const std::map<std::string, Kind> kinds = {
      {"pushbutton", Kind::Button},   {"togglebutton", Kind::Toggle},
      {"checkbox", Kind::CheckBox},   {"radiobutton", Kind::Radio},
      {"edit", Kind::Edit},           {"text", Kind::Label},
      {"slider", Kind::Slider},       {"listbox", Kind::ListBox},
      {"popupmenu", Kind::Popup},     {"frame", Kind::Panel},
      {"uipanel", Kind::Panel},       {"uibuttongroup", Kind::Panel},
      {"uigridlayout", Kind::Grid},   {"uilabel", Kind::Label},
      {"uibutton", Kind::Button},     {"uistatebutton", Kind::Toggle},
      {"uieditfield", Kind::Edit},    {"uinumericeditfield", Kind::Number},
      {"uicheckbox", Kind::CheckBox}, {"uidropdown", Kind::Popup},
      {"uislider", Kind::Slider},     {"uitextarea", Kind::Edit},
      {"uilistbox", Kind::ListBox},   {"uispinner", Kind::Spinner},
      {"uiradiobutton", Kind::Radio}, {"uitogglebutton", Kind::Toggle},
      {"uitable", Kind::Table},       {"uitabgroup", Kind::Tabs},
      {"uitab", Kind::Tab},           {"uitree", Kind::Tree},
      {"uitreenode", Kind::TreeNode}};
  ui::View v;
  const bool old = o.type == "uicontrol";
  const auto kind = kinds.find(old ? o.textOf("style") : o.type);
  if (kind == kinds.end() || o.deleted) return v;
  v.kind = kind->second;
  v.visible = o.textOf("visible") != "off";
  v.enabled = o.textOf("enable").empty() || o.textOf("enable") == "on";
  v.editable = o.textOf("editable") != "off";
  v.tooltip = o.textOf("tooltip");
  v.fontName = o.textOf("fontname");
  if (o.has("fontsize")) v.fontPixels = fontPixels(o);
  v.bold = o.textOf("fontweight") == "bold";
  v.italic = o.textOf("fontangle") == "italic";
  v.border = o.textOf("bordertype") != "none" && v.kind != Kind::Grid;
  if (o.has("horizontalalignment")) v.align = o.textOf("horizontalalignment");
  for (const char* key : {"foregroundcolor", "fontcolor"})
    if (o.has(key)) uiColor(o.props.at(key).value, v.color);
  if (o.has("backgroundcolor")) v.transparent = !uiColor(o.props.at("backgroundcolor").value, v.background);
  if (o.type == "uilabel") v.transparent = sameValue(o.props.at("backgroundcolor").value, graphicsRow({1, 1, 1}));
  v.value = uiNumber(o, "value", 0);
  if (old) {
    v.minimum = uiNumber(o, "min", 0);
    v.maximum = uiNumber(o, "max", 1);
    v.multiline = v.kind == Kind::Label || (v.kind == Kind::Edit && v.maximum - v.minimum > 1);
    v.multiple = v.kind == Kind::ListBox && v.maximum - v.minimum > 1;
    v.on = v.value == v.maximum;
    const std::vector<double> step = uiNumbers(o, "sliderstep");
    if (step.size() == 2) {
      v.smallStep = step[0];
      v.largeStep = step[1];
    }
    const Array& text = o.props.at("string").value;
    if (v.kind == Kind::ListBox || v.kind == Kind::Popup) {
      v.items = uiLines(text, "|\n");
      for (double x : uiNumbers(o, "value")) v.selected.push_back(int(x));
    } else {
      v.text = uiJoined(uiLines(text));
    }
    if (v.kind == Kind::Slider) {
      const std::vector<double> p = uiNumbers(o, "position");
      if (p.size() == 4) {
        const auto s = unitPixels(o, o.textOf("units"));
        v.vertical = p[3] * s.second > p[2] * s.first;
      }
    }
    return v;
  }
  v.on = v.value != 0;
  v.text = v.kind == Kind::Panel ? o.textOf("title") : o.textOf("text");
  if (o.type == "uieditfield") v.text = o.textOf("value");
  if (o.type == "uitextarea") {
    v.text = uiJoined(uiLines(o.props.at("value").value));
    v.multiline = true;
  }
  const std::vector<double> lim = uiNumbers(o, "limits");
  if (lim.size() == 2) {
    v.minimum = lim[0];
    v.maximum = lim[1];
  }
  if (v.kind == Kind::Spinner) v.smallStep = uiNumber(o, "step", 1);
  if (v.kind == Kind::Tab) {
    v.text = o.textOf("title");
    v.visible = tabIsShown(o);
  }
  if (v.kind == Kind::Tabs) {
    for (const GraphicsPtr& p : uiPages(o, "uitab")) {
      v.items.push_back(p->textOf("title"));
      if (tabIsShown(*p)) v.selected = {int(v.items.size())};
    }
  }
  if (v.kind == Kind::TreeNode) {
    v.open = o.textOf("expanded") == "on";
    if (const GraphicsPtr tree = o.above("uitree")) {
      const Array& chosen = tree->props.at("selectednodes").value;
      for (Eigen::Index i = 0; i < chosen.numel(); ++i) v.on = v.on || graphicsOf(chosen, size_t(i)).get() == &o;
    }
  }
  if (o.type == "uitree") v.multiple = o.textOf("multiselect") == "on";
  if (o.type == "uilistbox") {
    v.multiple = o.textOf("multiselect") == "on";
    v.items = uiLines(o.props.at("items").value);
    for (const Array& x : listParts(o.props.at("value").value))
      if (const int i = dropDownIndex(o, x)) v.selected.push_back(i);
  }
  if (v.kind == Kind::Number || v.kind == Kind::Spinner) {
    char s[64];
    const std::string f = o.textOf("valuedisplayformat");
    // Only one floating-point conversion can come from the program.
    const size_t at = f.find('%'), last = f.find_first_of("aAeEfFgG", at == std::string::npos ? 0 : at);
    const bool safe = at != std::string::npos && last != std::string::npos &&
                      f.find('%', at + 1) == std::string::npos &&
                      f.find_first_not_of("0123456789.+-# ", at + 1) == last && f.size() < 30 && last - at < 8;
    std::snprintf(s, sizeof s, safe ? f.c_str() : "%11.4g", v.value);
    v.text = s;
    v.text.erase(0, v.text.find_first_not_of(' '));
  }
  if (o.type == "uislider") v.vertical = o.textOf("orientation") == "vertical";
  if (o.type == "uidropdown") {
    v.items = uiLines(o.props.at("items").value);
    if (const int n = dropDownIndex(o, o.props.at("value").value)) v.selected = {n};
  }
  return v;
}

}  // namespace internal

namespace ui {

inline View view(const Object& o) { return internal::uiView(o); }
// The place in the contents of the parent, and the contents of a figure or panel from its own lower left corner.
inline Rect rect(const Object& o) { return internal::uiRect(o); }
inline Rect contents(const Object& o) { return internal::uiContents(o); }
// The scroll bars of a figure, panel or grid.
struct Scrolling {
  bool on = false;      // the property Scrollable
  Rect area;            // the whole contents, in the same coordinates as rect of the children
  double x = 0, y = 0;  // the lower left corner of the part that is shown; it has the size of contents
};
inline Scrolling scrolling(const Object& o) {
  Scrolling s;
  s.on = o.textOf("scrollable") == "on";
  s.area = contents(o);
  s.area.x = s.area.y = 0;
  if (!s.on) return s;
  const Rect shown = s.area;
  const bool grid = o.type == "uigridlayout";
  const std::vector<double> pad = grid ? internal::uiNumbers(o, "padding") : std::vector<double>{0, 0, 0, 0};
  double low = 0, high = shown.height, right = shown.width;
  for (const ObjectPtr& k : o.kids) {
    if (k->deleted || k->type == "uimenu" || k->type == "uicontextmenu" || k->textOf("visible") == "off") continue;
    if (!grid && !internal::hasUnits(k->type) && !internal::isComponent(k->type)) continue;
    const Rect r = rect(*k);
    right = std::max(right, r.x + r.width + pad[2]);
    // Rows go down from the top; other contents go up from the lower left corner.
    if (grid)
      low = std::min(low, r.y - pad[1]);
    else
      high = std::max(high, r.y + r.height);
  }
  s.area = {0, low, right, high - low};
  s.x = std::min(std::max(o.scrollX, 0.0), right - shown.width);
  s.y = std::min(std::max(o.scrollY, low), high - shown.height);
  return s;
}
// The limits of the axis 'x', 'y' or 'z' of an axes, and those of its colors, as xlim and clim give them to a program:
// the set ones, or the automatic ones for all that the axes shows. roundedLimits and axisTicks of AxisLimits.h compute
// limits and ticks for numbers of the host, for example after a zoom.
inline std::pair<double, double> axisLimits(const Object& axes, char axis) {
  Array v;
  axes.property(std::string(1, axis) + "Lim", v);
  return {v.elementAs<double>(0), v.elementAs<double>(1)};
}
inline std::pair<double, double> colorLimits(const Object& axes) {
  Array v;
  axes.property("CLim", v);
  return {v.elementAs<double>(0), v.elementAs<double>(1)};
}
// The place in the figure.
inline Rect rectInFigure(const Object& o) {
  Rect r = rect(o);
  if (o.type == "figure") return {0, 0, r.width, r.height};
  for (ObjectPtr p = o.parent.lock(); p && p->type != "root"; p = p->parent.lock()) {
    if (p->type == "tiledlayout") continue;
    if (p->scrollX != 0 || p->scrollY != 0) {
      const Scrolling s = scrolling(*p);
      r.x -= s.x;
      r.y -= s.y;
    }
    if (p->type == "figure") break;
    const Rect q = rect(*p), c = contents(*p);
    r.x += q.x + c.x;
    r.y += q.y + c.y;
  }
  return r;
}

}  // namespace ui
}  // namespace EigenKleid

#include "UiTable.h"

#endif  // EigenKleid_UiModel_H
