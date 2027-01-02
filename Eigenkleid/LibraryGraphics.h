// Eigenkleid: graphics objects without a display; they keep their properties and data, and nothing is drawn.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryGraphics_H
#define Eigenkleid_LibraryGraphics_H

#include "AxisLimits.h"
#include "Library.h"
#include "LibraryCharts.h"
#include "LibraryGraphicsScript.h"
#include "LibraryGraphicsTools.h"
#include "SurfaceSimplification.h"
#include <atomic>

namespace Eigenkleid {
namespace internal {

struct GraphicsObject;
using GraphicsPtr = std::shared_ptr<GraphicsObject>;
std::string uiClassName(const std::string& type);
std::string uiAlias(const std::string& type, const std::string& key);

struct GraphicsState {
  GraphicsPtr root;
  std::weak_ptr<GraphicsObject> currentFigure;
  bool warned = false;
  uint64_t revision = 0;  // counts the changes of all objects
  // Set by LibraryUi.h. changed: a property has a new value, and before is the old one of an object with listeners.
  // call: runs the function in the property of this name at once.
  std::function<void(const GraphicsPtr&, const std::string& key, const Array& before)> changed;
  std::function<void(const GraphicsPtr&, const char* property)> call;
  std::function<bool()> inCallback;
  std::function<bool(const std::string& text, const std::string& font, double pixels, bool bold, double& width,
                     double& height)>
      textSize;
  // Called for each new object, so that the interpreter can cut its cycles at the end.
  std::function<void(const GraphicsPtr&)> watch;
  std::shared_ptr<int> recursionLimit;  // of the interpreter
  ~GraphicsState();
};

inline std::string graphicsKey(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

struct GraphicsObject : HandleObject {
  GraphicsObject() = default;
  ~GraphicsObject() override;

  struct Property {
    std::string name;
    Array value;
  };
  std::string type;
  std::map<std::string, Property> props;  // the key is the name in lower case
  std::map<std::string, Array> data;      // application data
  std::vector<GraphicsPtr> kids;          // the newest is first
  std::weak_ptr<GraphicsObject> parent, currentAxes;
  std::weak_ptr<GraphicsState> state;
  int number = 0;
  int side = 0;  // of the y-axis: 1 left, 2 right, 0 without yyaxis; for axes the active one
  bool deleted = false, deleting = false;
  const uint64_t id = nextId();  // never used again for another object
  // The count of changes at the last change of this object, and of this object or one below it.
  uint64_t revision = 0, treeRevision = 0;
  std::weak_ptr<GraphicsObject> owner;  // of an object without a parent that is the value of a property
  struct Listener {
    std::string event;  // "postset", or the name of an event in lower case
    std::string key;    // the property in lower case, or ""
    std::weak_ptr<GraphicsObject> object;
    GraphicsPtr keep;  // for addlistener: the listener lives as long as its source
  };
  std::vector<Listener> listeners;
  double shownWidth = -1, shownHeight = -1;  // the size at the last SizeChangedFcn
  double scrollX = 0, scrollY = 0;           // of a container: how far its contents are moved, see ui::scrolling

  static uint64_t nextId() {
    static std::atomic<uint64_t> last{0};
    return ++last;
  }
  // Marks a change for programs that draw the object.
  void touch() {
    auto s = state.lock();
    if (!s) return;
    revision = ++s->revision;
    treeRevision = revision;
    for (GraphicsPtr p = above(); p; p = p->above()) p->treeRevision = revision;
  }
  GraphicsPtr above() const {
    const GraphicsPtr p = parent.lock();
    return p ? p : owner.lock();
  }

  // Whether the property Children lists the oldest child first.
  static bool oldestFirst(const std::string& type) {
    return type == "uitabgroup" || type == "uitree" || type == "uitreenode";
  }
  std::string className() const override {
    const std::string control = uiClassName(type);
    if (!control.empty()) return control;
    if (type == "figure") return "matlab.ui.Figure";
    if (type == "axes") return "matlab.graphics.axis.Axes";
    if (type == "numericruler") return "matlab.graphics.axis.decorator.NumericRuler";
    // The names that programs compare with the class of a line or a patch.
    if (type == "line") return "matlab.graphics.chart.primitive.Line";
    if (type == "patch") return "matlab.graphics.primitive.Patch";
    std::string t = type;
    t[0] = char(std::toupper((unsigned char)t[0]));
    return "matlab.graphics." + t;
  }
  Ptr prototype() const override { return empty().object(); }
  std::string family() const override { return "graphics"; }
  GraphicsPtr self() const {
    return std::static_pointer_cast<GraphicsObject>(std::const_pointer_cast<HandleObject>(shared_from_this()));
  }
  static Array empty() {
    static thread_local const std::shared_ptr<GraphicsObject> none = [] {
      auto p = std::make_shared<GraphicsObject>();
      p->type = "placeholder";
      return p;
    }();
    return Array::objectsLike(none, {0, 0});
  }
  static Array column(const std::vector<GraphicsPtr>& v) {
    if (v.empty()) return empty();
    return Array::make(ClassId::Object, {Eigen::Index(v.size()), 1}, std::vector<ObjectPtr>(v.begin(), v.end()));
  }
  // A new object without properties.
  static GraphicsPtr make(const std::shared_ptr<GraphicsState>& state, const std::string& type) {
    auto p = std::make_shared<GraphicsObject>();
    p->type = type;
    p->state = state;
    if (state && state->watch) state->watch(p);
    return p;
  }
  // Properties, application data and listeners can lead back to the object; listeners are not in the tree of a figure.
  void unlink() override {
    listeners.clear();
    for (auto& p : props)
      if (refersToObjects(p.second.value)) p.second.value = Array();
    for (auto& d : data)
      if (refersToObjects(d.second)) d.second = Array();
  }
  bool has(const std::string& key) const { return props.count(key) > 0; }
  std::string textOf(const std::string& key) const {
    auto p = props.find(key);
    return p != props.end() && p->second.value.is(ClassId::Char) ? p->second.value.text() : std::string();
  }
  // Whether gcf, gca and Children leave the object out.
  bool hidden() const {
    const std::string v = textOf("handlevisibility");
    if (v != "callback") return v == "off";
    const auto s = state.lock();
    return !(s && s->inCallback && s->inCallback());
  }
  void put(const std::string& name, const Array& v) {
    Property& p = props[graphicsKey(name)];
    if (p.name.empty()) p.name = name;
    p.value = v;
    adopt(v);
  }
  // Changes of a text or layout in a property are changes of this object.
  void adopt(const Array& v) {
    if (!v.is(ClassId::Object) || v.data<ObjectPtr>().size() != 1) return;
    auto* q = dynamic_cast<GraphicsObject*>(v.data<ObjectPtr>()[0].get());
    if (q && q != this && (q->type == "text" || q->type == "gridlayoutoptions") && q->parent.expired())
      q->owner = self();
  }

  std::vector<std::string> properties() const override {
    std::vector<std::string> n;
    for (const auto& p : props)
      if (p.first.compare(0, 7, "default") != 0) n.push_back(p.second.name);
    for (const char* s : {"Type", "Parent", "Children", "BeingDeleted"}) n.push_back(s);
    if (type == "figure") n.insert(n.end(), {"Number", "CurrentAxes", "InnerPosition", "OuterPosition"});
    if (type == "axes") n.insert(n.end(), {"InnerPosition", "OuterPosition"});
    if (type == "root") n.push_back("CurrentFigure");
    std::sort(n.begin(), n.end());
    return n;
  }
  bool property(const std::string& name, Array& out) const override;
  // Figures have their number, other objects one that is not whole.
  bool numericHandle(double& out) const override {
    out = type == "root" ? 0 : type == "figure" && number > 0 ? double(number) : double(id) + 0.5;
    return true;
  }
  Ptr withProperty(const std::string& name, const Array& v) const override {
    GraphicsPtr p = self();
    p->assign(name, v);
    return p;
  }
  bool binary(syntax::Op op, const Array& a, const Array& b, Array& out) const override;
  void assign(const std::string& name, const Array& v);
  void remove();
  void attach(const GraphicsPtr& to) {
    if (GraphicsPtr old = parent.lock()) {
      auto& k = old->kids;
      k.erase(std::remove(k.begin(), k.end(), self()), k.end());
      old->touch();
    }
    parent = to;
    if (to) {
      side = to->type == "axes" ? to->side : 0;
      to->kids.insert(to->kids.begin(), self());
      to->touch();
    }
  }
  GraphicsPtr above(const std::string& kind) const {
    for (GraphicsPtr p = self(); p; p = p->parent.lock())
      if (p->type == kind) return p;
    return nullptr;
  }
  // The property of the axes that a ruler shows, or an empty name.
  std::string shared(const std::string& key) const {
    if (type != "numericruler") return "";
    const std::string d = textOf("direction");
    return key == "limits"       ? d + "Lim"
           : key == "tickvalues" ? d + "Tick"
           : key == "ticklabels" ? d + "TickLabel"
           : key == "scale"      ? d + "Scale"
           : key == "color"      ? d + "Color"
                                 : "";
  }
  static std::vector<double> transformed(const GraphicsObject& o, char axis);
  using Point = std::array<double, 3>;
  // The points that an object with a shape of its own needs beside its data points, or in place of them (own), such as
  // the corners of bars. In stacks the sums of the bars or areas below are added.
  std::vector<Point> corners(bool& own) const;
  double halfWidth(std::vector<double> x) const;
  std::vector<double> edges(char axis) const;
  // The numbers of a property, or nothing when it has none.
  std::vector<double> numbers(const std::string& key) const {
    const auto p = props.find(key);
    if (p == props.end() || !isArithmeticClass(p->second.value.classId()) || p->second.value.isComplex()) return {};
    return p->second.value.convertedTo<double>();
  }
  // The space that an object in an axes needs in the direction x, y or z, as one or more values.
  std::vector<double> extent(char axis) const;
  // For an axes: the automatic limits of a direction, those of the colors, and the ticks between the present limits.
  std::pair<double, double> automaticLimits(char axis) const;
  std::pair<double, double> automaticColorLimits() const;
  Array ticks(char axis) const;

 private:
  void store(const std::string& name, const std::string& key, Array v);
};
#ifdef EIGENKLEID_HOME_OF_OBJECTS
EIGENKLEID_HOME GraphicsObject::~GraphicsObject() = default;
#endif

inline GraphicsState::~GraphicsState() {
  std::vector<GraphicsPtr> all{root};
  for (size_t k = 0; k < all.size(); ++k)
    if (all[k]) all.insert(all.end(), all[k]->kids.begin(), all[k]->kids.end());
  for (const GraphicsPtr& p : all)
    if (p) {
      p->kids.clear();
      p->props.clear();
      p->data.clear();
    }
}

inline Array graphicsRow(std::initializer_list<double> v) {
  return Array::make(ClassId::Double, {1, Eigen::Index(v.size())}, std::vector<double>(v));
}

inline GraphicsPtr graphicsOf(const Array& a, size_t k = 0) {
  if (!a.is(ClassId::Object) || a.numel() <= Eigen::Index(k)) return nullptr;
  return std::dynamic_pointer_cast<GraphicsObject>(a.data<ObjectPtr>()[k]);
}

// Controls, menus and grids (UiModel.h).
void uiDefaults(const std::function<void(const char*, std::vector<GraphicsObject::Property>)>& add);
bool startsWithUi(const std::string& type);
bool hasUnits(const std::string& type);
bool uiProperty(const GraphicsObject& o, const std::string& key, Array& out);
void uiCheck(GraphicsObject& o, const std::string& key, Array& v);
void uiFollow(GraphicsObject& o, const std::string& key);
void placeInGrid(const GraphicsPtr& p, const std::function<GraphicsPtr(const char*)>& make);

// The properties of a new object of each type; other types start with the common ones.
const std::vector<GraphicsObject::Property>& graphicsDefaults(const char* type);
inline const std::vector<GraphicsObject::Property>& graphicsDefaults(const char* type) {
  using List = std::vector<GraphicsObject::Property>;
  static const std::map<std::string, List> table = [] {
    auto t = [](const char* s) { return Array::chars(s); };
    auto n = [](double v) { return Array::scalar(v); };
    const Array none = Array::zeros(ClassId::Double, {0, 0}), on = t("on"), off = t("off");
    const List common = {{"Tag", t("")},
                         {"UserData", none},
                         {"Visible", on},
                         {"HandleVisibility", on},
                         {"HitTest", on},
                         {"Selected", off},
                         {"Clipping", on},
                         {"Interruptible", on},
                         {"PickableParts", t("visible")},
                         {"BusyAction", t("queue")},
                         {"ButtonDownFcn", t("")},
                         {"CreateFcn", t("")},
                         {"DeleteFcn", t("")},
                         {"ContextMenu", none}};
    const Array blue = graphicsRow({0, 0.447, 0.741}), black = graphicsRow({0, 0, 0}), white = graphicsRow({1, 1, 1});
    const Array dark = graphicsRow({0.15, 0.15, 0.15});
    const Array order =
        Array::make(ClassId::Double, {7, 3},
                    std::vector<double>{0,     0.85,  0.929, 0.494, 0.466, 0.301, 0.635, 0.447, 0.325, 0.694, 0.184,
                                        0.674, 0.745, 0.078, 0.741, 0.098, 0.125, 0.556, 0.188, 0.933, 0.184});
    std::map<std::string, List> m;
    m[""] = common;
    auto add = [&](const char* type, List extra) {
      List l = common;
      l.insert(l.end(), extra.begin(), extra.end());
      m[type] = l;
    };
    add("root", {{"Units", t("pixels")},
                 {"ScreenSize", graphicsRow({1, 1, 1920, 1080})},
                 {"MonitorPositions", graphicsRow({1, 1, 1920, 1080})},
                 {"ScreenPixelsPerInch", n(96)},
                 {"ScreenDepth", n(24)},
                 {"PointerLocation", graphicsRow({1, 1})},
                 {"RecursionLimit", none},
                 {"FormatSpacing", t("loose")},
                 {"ShowHiddenHandles", off}});
    add("figure", {{"Position", graphicsRow({680, 458, 560, 420})},
                   {"Units", t("pixels")},
                   {"Name", t("")},
                   {"FileName", t("")},
                   {"NumberTitle", on},
                   {"IntegerHandle", on},
                   {"Color", graphicsRow({0.94, 0.94, 0.94})},
                   {"MenuBar", t("figure")},
                   {"ToolBar", t("auto")},
                   {"WindowStyle", t("normal")},
                   {"WindowState", t("normal")},
                   {"NextPlot", t("add")},
                   {"Resize", on},
                   {"Renderer", t("opengl")},
                   {"Colormap", none},
                   {"Alphamap", none},
                   {"Pointer", t("arrow")},
                   {"CloseRequestFcn", t("closereq")},
                   {"KeyPressFcn", t("")},
                   {"KeyReleaseFcn", t("")},
                   {"WindowKeyPressFcn", t("")},
                   {"WindowKeyReleaseFcn", t("")},
                   {"WindowScrollWheelFcn", t("")},
                   {"CurrentObject", none},
                   {"WindowButtonDownFcn", t("")},
                   {"WindowButtonMotionFcn", t("")},
                   {"WindowButtonUpFcn", t("")},
                   {"SizeChangedFcn", t("")},
                   {"CurrentPoint", graphicsRow({0, 0})},
                   {"CurrentCharacter", t("")},
                   {"SelectionType", t("normal")},
                   {"PaperUnits", t("inches")},
                   {"PaperSize", graphicsRow({8.5, 11})},
                   {"PaperPosition", graphicsRow({1.3333, 3.3125, 5.8333, 4.375})},
                   {"PaperPositionMode", t("auto")},
                   {"PaperOrientation", t("portrait")},
                   {"InvertHardcopy", on}});
    List axes = {{"Position", graphicsRow({0.13, 0.11, 0.775, 0.815})},
                 {"Units", t("normalized")},
                 {"NextPlot", t("replace")},
                 {"Box", off},
                 {"Color", white},
                 {"ColorOrder", order},
                 {"ColorOrderIndex", n(1)},
                 {"WarpToFill", off},
                 {"LineStyleOrder", t("-")},
                 {"Colormap", none},
                 {"Alphamap", none},
                 {"ColorScale", t("linear")},
                 {"CLim", graphicsRow({0, 1})},
                 {"CLimMode", t("auto")},
                 {"ALim", graphicsRow({0, 1})},
                 {"ALimMode", t("auto")},
                 {"View", graphicsRow({0, 90})},
                 {"Projection", t("orthographic")},
                 {"DataAspectRatio", graphicsRow({1, 1, 1})},
                 {"DataAspectRatioMode", t("auto")},
                 {"PlotBoxAspectRatio", graphicsRow({1, 1, 1})},
                 {"PlotBoxAspectRatioMode", t("auto")},
                 {"CameraPosition", graphicsRow({0.5, 0.5, 9.16})},
                 {"CameraPositionMode", t("auto")},
                 {"CameraTarget", graphicsRow({0.5, 0.5, 0.5})},
                 {"CameraTargetMode", t("auto")},
                 {"CameraUpVector", graphicsRow({0, 1, 0})},
                 {"CameraUpVectorMode", t("auto")},
                 {"CameraViewAngle", n(6.6086)},
                 {"CameraViewAngleMode", t("auto")},
                 {"FontSize", n(10)},
                 {"FontName", t("Helvetica")},
                 {"FontWeight", t("normal")},
                 {"FontAngle", t("normal")},
                 {"FontUnits", t("points")},
                 {"LineWidth", n(0.5)},
                 {"Layer", t("bottom")},
                 {"TickLabelInterpreter", t("tex")},
                 {"TickDir", t("in")},
                 {"TickLength", graphicsRow({0.01, 0.025})},
                 {"GridAlpha", n(0.15)},
                 {"GridColor", dark},
                 {"GridLineStyle", t("-")},
                 {"MinorGridAlpha", n(0.25)},
                 {"MinorGridLineStyle", t(":")},
                 {"TightInset", graphicsRow({0, 0, 0, 0})},
                 {"CurrentPoint", Array::zeros(ClassId::Double, {2, 3})},
                 {"Toolbar", none},
                 {"Interactions", none},
                 {"SortMethod", t("depth")}};
    for (const std::string a : {"X", "Y", "Z"}) {
      axes.insert(axes.end(), {{a + "Lim", graphicsRow({0, 1})},
                               {a + "LimMode", t("auto")},
                               {a + "LimitMethod", t("tickaligned")},
                               {a + "Tick", none},
                               {a + "TickMode", t("auto")},
                               {a + "TickLabel", Array::cellRow({})},
                               {a + "TickLabelMode", t("auto")},
                               {a + "TickLabelRotation", n(0)},
                               {a + "Scale", t("linear")},
                               {a + "Dir", t("normal")},
                               {a + "Grid", off},
                               {a + "MinorGrid", off},
                               {a + "MinorTick", off},
                               {a + "Color", dark}});
    }
    axes.push_back({"XAxisLocation", t("bottom")});
    axes.push_back({"YAxisLocation", t("left")});
    add("axes", axes);
    const List lineList = {{"XData", none},
                           {"YData", none},
                           {"ZData", none},
                           {"Color", blue},
                           {"LineStyle", t("-")},
                           {"LineWidth", n(0.5)},
                           {"Marker", t("none")},
                           {"MarkerSize", n(6)},
                           {"MarkerEdgeColor", t("auto")},
                           {"MarkerFaceColor", t("none")},
                           {"DisplayName", t("")}};
    for (const char* s : {"line", "stair", "stem", "errorbar", "quiver", "constantline"}) add(s, lineList);
    add("text", {{"String", t("")},
                 {"Position", graphicsRow({0, 0, 0})},
                 {"Units", t("data")},
                 {"Color", black},
                 {"FontSize", n(10)},
                 {"FontName", t("Helvetica")},
                 {"FontWeight", t("normal")},
                 {"FontAngle", t("normal")},
                 {"FontUnits", t("points")},
                 {"HorizontalAlignment", t("left")},
                 {"VerticalAlignment", t("middle")},
                 {"Rotation", n(0)},
                 {"Interpreter", t("tex")},
                 {"Extent", graphicsRow({0, 0, 0, 0})},
                 {"Margin", n(3)},
                 {"BackgroundColor", t("none")},
                 {"EdgeColor", t("none")}});
    const List face = {{"XData", none},
                       {"YData", none},
                       {"ZData", none},
                       {"CData", none},
                       {"FaceColor", t("flat")},
                       {"EdgeColor", black},
                       {"FaceAlpha", n(1)},
                       {"EdgeAlpha", n(1)},
                       {"FaceLighting", t("flat")},
                       {"EdgeLighting", t("none")},
                       {"LineStyle", t("-")},
                       {"LineWidth", n(0.5)},
                       {"Marker", t("none")},
                       {"CDataMapping", t("scaled")},
                       {"AlphaDataMapping", t("scaled")},
                       {"DisplayName", t("")},
                       {"AmbientStrength", n(0.3)},
                       {"DiffuseStrength", n(0.6)},
                       {"SpecularStrength", n(0.9)},
                       {"SpecularExponent", n(10)},
                       {"SpecularColorReflectance", n(1)}};
    List surface = face;
    surface.push_back({"MeshStyle", t("both")});
    add("surface", surface);
    List patch = face;
    patch.insert(patch.end(),
                 {{"Vertices", none}, {"Faces", none}, {"FaceVertexCData", none}, {"VertexNormals", none}});
    add("patch", patch);
    for (const char* s : {"area", "bar", "histogram", "scatter", "contour", "rectangle"})
      add(s, {{"XData", none},
              {"YData", none},
              {"ZData", none},
              {"DisplayName", t("")},
              {"LineWidth", n(0.5)},
              {"LineStyle", t("-")}});
    for (const auto& p : List{{"BarLayout", t("grouped")}, {"BarWidth", n(0.8)}, {"Horizontal", t("off")}})
      m["bar"].push_back(p);
    add("image", {{"XData", none},
                  {"YData", none},
                  {"CData", none},
                  {"CDataMapping", t("direct")},
                  {"AlphaData", n(1)},
                  {"AlphaDataMapping", t("none")}});
    add("numericruler", {{"Direction", t("X")},
                         {"Limits", none},
                         {"TickValues", none},
                         {"TickLabels", none},
                         {"Scale", none},
                         {"Color", none},
                         {"Exponent", n(0)},
                         {"TickLabelFormat", t("%g")},
                         {"LimitsChangedFcn", t("")},
                         {"FontSize", n(10)}});
    add("light", {{"Position", graphicsRow({1, 0, 1})}, {"Color", white}, {"Style", t("infinite")}});
    add("hggroup", {{"DisplayName", t("")}});
    Array unit = Array::zeros(ClassId::Double, {4, 4});
    for (size_t k = 0; k < 4; ++k) unit.template mutableData<double>()[5 * k] = 1;
    add("hgtransform", {{"Matrix", unit}});
    add("legend", {{"String", Array::cellRow({})},
                   {"Location", t("northeast")},
                   {"Orientation", t("vertical")},
                   {"Interpreter", t("tex")},
                   {"Box", on},
                   {"FontSize", n(9)},
                   {"Position", graphicsRow({0.7, 0.8, 0.2, 0.1})},
                   {"Units", t("normalized")},
                   {"AutoUpdate", on}});
    add("colorbar", {{"Location", t("eastoutside")},
                     {"Position", graphicsRow({0.92, 0.11, 0.04, 0.815})},
                     {"Units", t("normalized")},
                     {"Limits", graphicsRow({0, 1})},
                     {"Ticks", none},
                     {"TickLabels", Array::cellRow({})},
                     {"TickLabelInterpreter", t("tex")},
                     {"FontSize", n(9)}});
    add("tiledlayout", {{"Position", graphicsRow({20, 20, 60, 20})}, {"Units", t("pixels")}, {"Enable", on}});
    uiDefaults([&](const char* type, List extra) { add(type, std::move(extra)); });
    return m;
  }();
  auto it = table.find(type);
  return it == table.end() ? table.at("") : it->second;
}

}  // namespace internal
}  // namespace Eigenkleid

#include "UiModel.h"

namespace Eigenkleid {
namespace internal {

// Whether transforms (hgtransform) above an object move it, and their product.
inline bool transformAbove(const GraphicsObject& o, Eigen::Matrix4d& m) {
  m.setIdentity();
  for (GraphicsPtr p = o.parent.lock(); p && p->type != "axes"; p = p->parent.lock())
    if (p->type == "hgtransform") {
      const Array& v = p->props.at("matrix").value;
      m = Eigen::Map<const Eigen::Matrix4d>(v.data<double>().data()) * m;
    }
  return m != Eigen::Matrix4d::Identity();
}

// The coordinates of the points of an object below transforms, or nothing when no transform moves it.
inline std::vector<double> GraphicsObject::transformed(const GraphicsObject& o, char axis) {
  Eigen::Matrix4d m;
  std::vector<double> out;
  if (!transformAbove(o, m)) return out;
  const Eigen::RowVector4d r = m.row(int(std::tolower((unsigned char)axis)) - 'x');
  bool own = false;
  for (const Point& p : o.corners(own)) out.push_back(r(0) * p[0] + r(1) * p[1] + r(2) * p[2] + r(3));
  if (own) return out;
  std::vector<double> d[3];
  size_t n = 0;
  for (int k = 0; k < 3; ++k) {
    const auto p = o.props.find(std::string(1, "xyz"[k]) + "data");
    if (p != o.props.end() && isArithmeticClass(p->second.value.classId()))
      d[k] = p->second.value.convertedTo<double>();
    n = std::max(n, d[k].size());
  }
  const size_t rows = d[1].size(), columns = d[0].size();
  const bool grid = d[2].size() == n && rows * columns == n && columns != n && rows != n;  // x for columns, y for rows
  for (size_t i = 0; i < n; ++i) {
    const double x = grid          ? d[0][i / rows]
                     : i < columns ? d[0][i]
                                   : 0,
                 y = grid       ? d[1][i % rows]
                     : i < rows ? d[1][i]
                                : 0;
    out.push_back(r(0) * x + r(1) * y + r(2) * (i < d[2].size() ? d[2][i] : 0) + r(3));
  }
  return out;
}

inline std::vector<GraphicsObject::Point> GraphicsObject::corners(bool& own) const {
  std::vector<Point> out;
  const std::vector<double> x = numbers("xdata"), y = numbers("ydata"), z = numbers("zdata"), b = numbers("basevalue");
  const double base = b.empty() ? 0 : b[0];
  const auto box = [&out](double x0, double x1, double y0, double y1) {
    for (double u : {x0, x1})
      for (double v : {y0, y1}) out.push_back({u, v, 0});
  };
  const size_t n = std::min(x.size(), y.size());
  const auto high = [&](size_t k) { return k < z.size() ? z[k] : 0; };
  own = type == "bar" || type == "image" || type == "histogram" || type == "rectangle";
  if (type == "bar" || type == "area") {
    // The sums of the bars or areas that are drawn before this one at the same place, above and below the base.
    const bool flat = textOf("horizontal") == "on";
    const auto stacked = [](const GraphicsObject& o) { return o.type == "area" || o.textOf("barlayout") == "stacked"; };
    std::map<double, std::pair<double, double>> sums;
    if (const GraphicsPtr p = stacked(*this) ? parent.lock() : nullptr)
      for (size_t k = p->kids.size(); k-- > 0 && p->kids[k].get() != this;) {  // the newest is the first
        const GraphicsObject& o = *p->kids[k];
        if (o.type != type || !stacked(o)) continue;
        const std::vector<double> at = o.numbers("xdata"), v = o.numbers("ydata");
        for (size_t i = 0; i < std::min(at.size(), v.size()); ++i)
          if (std::isfinite(v[i])) (v[i] < 0 && type == "bar" ? sums[at[i]].second : sums[at[i]].first) += v[i];
      }
    const double half = type == "bar" ? halfWidth(x) : 0;
    for (size_t k = 0; k < n; ++k) {
      const auto s = sums.find(x[k]);
      const double before = s == sums.end() ? 0 : y[k] < 0 && type == "bar" ? s->second.second : s->second.first;
      if (flat)
        box(base, base + before + y[k] - (stacked(*this) ? 0 : base), x[k] - half, x[k] + half);
      else
        box(x[k] - half, x[k] + half, base, base + before + y[k] - (stacked(*this) ? 0 : base));
    }
  } else if (type == "stem") {
    for (size_t k = 0; k < n; ++k) out.push_back(z.empty() ? Point{x[k], base, 0} : Point{x[k], y[k], base});
  } else if (type == "errorbar") {
    const std::vector<double> d[4] = {numbers("xnegativedelta"), numbers("xpositivedelta"), numbers("ynegativedelta"),
                                      numbers("ypositivedelta")};
    for (size_t k = 0; k < n; ++k)
      for (int j = 0; j < 4; ++j)
        if (k < d[j].size() && std::isfinite(d[j][k])) {
          Point p{x[k], y[k], 0};
          p[size_t(j / 2)] += j % 2 ? d[j][k] : -d[j][k];
          out.push_back(p);
        }
  } else if (type == "quiver") {
    const std::vector<double> u = numbers("udata"), v = numbers("vdata"), w = numbers("wdata");
    const auto p = props.find("udata");
    const size_t rows = p == props.end() ? 0 : size_t(p->second.value.rows());
    for (size_t k = 0; k < std::min(u.size(), v.size()); ++k) {
      const size_t i = x.size() == u.size() ? k : k / rows, j = y.size() == u.size() ? k : k % rows;
      if (i < x.size() && j < y.size()) out.push_back({x[i] + u[k], y[j] + v[k], high(k) + (k < w.size() ? w[k] : 0)});
    }
  } else if (type == "histogram") {
    const std::vector<double> e = numbers("binedges"), v = numbers("values");
    const bool flat = textOf("orientation") == "horizontal";
    for (size_t k = 0; k < v.size() && k + 1 < e.size(); ++k)
      flat ? box(0, v[k], e[k], e[k + 1]) : box(e[k], e[k + 1], 0, v[k]);
  } else if (type == "rectangle") {
    const std::vector<double> p = numbers("position");
    if (p.size() == 4) box(p[0], p[0] + p[2], p[1], p[1] + p[3]);
  } else if (type == "image") {
    const std::vector<double> u = edges('x'), v = edges('y');
    if (!u.empty() && !v.empty()) box(u[0], u[1], v[0], v[1]);
  } else if (type == "patch" && x.empty()) {
    const auto w = props.find("vertices");
    const std::vector<double> all = numbers("vertices");
    if (w != props.end() && !all.empty()) {
      const size_t rows = size_t(w->second.value.rows()), cols = size_t(w->second.value.cols());
      for (size_t k = 0; k < rows; ++k)
        out.push_back({all[k], cols > 1 ? all[rows + k] : 0, cols > 2 ? all[2 * rows + k] : 0});
    }
  }
  return out;
}
// Half of the width of the bars at the places x.
inline double GraphicsObject::halfWidth(std::vector<double> x) const {
  std::sort(x.begin(), x.end());
  double gap = std::numeric_limits<double>::infinity();
  for (size_t k = 1; k < x.size(); ++k)
    if (x[k] > x[k - 1]) gap = std::min(gap, x[k] - x[k - 1]);
  const std::vector<double> w = numbers("barwidth");
  return (std::isfinite(gap) ? gap : 1) * (w.empty() ? 0.8 : w[0]) / 2;
}
// The edges of an image, half a cell around the outer centers.
inline std::vector<double> GraphicsObject::edges(char axis) const {
  const std::vector<double> v = numbers(std::string(1, axis) + "data");
  if (v.empty()) return v;
  const auto c = props.find("cdata");
  const double n = c == props.end() ? 1 : double(c->second.value.dim(axis == 'x' ? 1 : 0));
  const auto r = std::minmax_element(v.begin(), v.end());
  const double lo = *r.first, hi = *r.second, half = n > 1 ? (hi - lo) / (n - 1) / 2 : 0.5;
  return {lo - half, hi + half};
}

inline std::vector<double> GraphicsObject::extent(char axis) const {
  const std::string d(1, axis);
  std::vector<double> v = transformed(*this, axis);
  if (!v.empty()) return v;
  v = numbers(d + "data");
  const auto add = [&v](const std::vector<double>& w) { v.insert(v.end(), w.begin(), w.end()); };
  const auto base = [this] {
    const std::vector<double> b = numbers("basevalue");
    return b.empty() ? 0 : b[0];
  };
  if (type == "image" && axis != 'z') return edges(axis);
  if (type == "errorbar" && axis != 'z') {
    const std::vector<double> down = numbers(d + "negativedelta"), up = numbers(d + "positivedelta");
    for (size_t k = 0, n = v.size(); k < n; ++k) {
      if (k < down.size() && std::isfinite(down[k])) v.push_back(v[k] - down[k]);
      if (k < up.size() && std::isfinite(up[k])) v.push_back(v[k] + up[k]);
    }
  } else if (type == "quiver") {  // also the tips of the arrows, which have the length of the vectors
    const char* const key = axis == 'x' ? "udata" : axis == 'y' ? "vdata" : "wdata";
    const std::vector<double> u = numbers(key), at = v;
    const auto p = props.find(key);
    const size_t rows = p == props.end() ? 0 : size_t(p->second.value.rows());
    for (size_t k = 0; k < u.size() && !at.empty(); ++k) {
      // Vectors x and y can stand for the columns and rows of the arrows.
      const size_t i = at.size() == u.size() ? k : axis == 'x' ? k / rows : k % rows;
      if (i < at.size()) v.push_back(at[i] + u[k]);
    }
  } else if (type == "stem") {
    if (!v.empty() && axis == (numbers("zdata").empty() ? 'y' : 'z')) v.push_back(base());
  } else if (type == "area" && axis == 'y') {
    v.push_back(base());
  } else if (type == "bar" && axis != 'z') {
    const bool flat = textOf("horizontal") == "on";
    if ((axis == 'x') != flat) {  // the places of the bars, and half of their width
      const std::vector<double> x = numbers("xdata");
      const double half = halfWidth(x);
      v.clear();
      for (double at : x) v.insert(v.end(), {at - half, at + half});
    } else {
      v = numbers("ydata");
      v.push_back(base());
    }
  } else if (type == "histogram" && axis != 'z') {
    const bool flat = textOf("orientation") == "horizontal";
    v = numbers((axis == 'x') != flat ? "binedges" : "values");
    if ((axis == 'x') == flat) v.push_back(0);
  } else if (type == "rectangle" && axis != 'z') {
    const std::vector<double> p = numbers("position");
    const size_t k = axis == 'x' ? 0 : 1;
    if (p.size() == 4) v = {p[k], p[k] + p[k + 2]};
  } else if (type == "contour" && axis == 'z') {
    v = numbers("levellist");
  } else if (type == "patch" && v.empty()) {  // made from faces and vertices
    const auto w = props.find("vertices");
    const Eigen::Index k = axis - 'x';
    if (w != props.end() && w->second.value.is(ClassId::Double) && w->second.value.cols() > k) {
      const std::vector<double> all = numbers("vertices");
      const auto rows = std::ptrdiff_t(w->second.value.rows());
      if (!all.empty()) add({all.begin() + k * rows, all.begin() + (k + 1) * rows});
    }
  }
  return v;
}

inline std::pair<double, double> GraphicsObject::automaticLimits(char axis) const {
  axis = char(std::tolower((unsigned char)axis));
  const std::string d(1, axis);
  double lo = std::numeric_limits<double>::infinity(), hi = -lo;
  const bool logScale = textOf(d + "scale") == "log";
  std::vector<GraphicsPtr> all = kids;
  if (axis == 'y' && side > 0)
    all.erase(std::remove_if(all.begin(), all.end(), [&](const GraphicsPtr& p) { return p->side != side; }), all.end());
  bool content = false;
  // The sums of stacked bars and areas at each place, above and below their base.
  std::map<std::pair<std::string, double>, std::pair<double, double>> stacks;
  for (size_t k = 0; k < all.size(); ++k) {
    const GraphicsObject& o = *all[k];
    all.insert(all.end(), o.kids.begin(), o.kids.end());
    if (o.textOf(d + "liminclude") == "off") continue;
    const auto take = [&](double x) {
      if (!std::isfinite(x) || (logScale && x <= 0)) return;
      lo = std::min(lo, x);
      hi = std::max(hi, x);
    };
    for (double x : o.extent(axis)) take(x);
    content = content || !o.numbers("xdata").empty() || !o.numbers("vertices").empty();
    const bool flat = o.textOf("horizontal") == "on";
    Eigen::Matrix4d m;  // below a transform, the extent has the sums already
    if (axis == (flat ? 'x' : 'y') && (o.type == "area" || o.textOf("barlayout") == "stacked") &&
        !transformAbove(o, m)) {
      const std::vector<double> x = o.numbers("xdata"), y = o.numbers("ydata"), b = o.numbers("basevalue");
      for (size_t i = 0; i < std::min(x.size(), y.size()); ++i) {
        if (!std::isfinite(y[i])) continue;
        auto& s = stacks[{o.type, x[i]}];
        double& sum = y[i] < 0 && o.type == "bar" ? s.second : s.first;
        sum += y[i];
        take((b.empty() ? 0 : b[0]) + sum);
      }
    }
  }
  if (!(lo <= hi)) {
    if (logScale) return {1, 10};
    return axis == 'z' && content ? std::make_pair(-1.0, 1.0) : std::make_pair(0.0, 1.0);
  }
  const std::string method = textOf(d + "limitmethod");
  if ((method != "tight" && method != "padded") || lo == hi) return ui::roundedLimits(lo, hi, logScale);
  if (method == "tight") return {lo, hi};
  if (logScale) {
    const double pad = 0.07 * std::log10(hi / lo);
    return {lo * std::pow(10, -pad), hi * std::pow(10, pad)};
  }
  const double pad = 0.07 * (hi - lo);
  return {lo - pad, hi + pad};
}

// The smallest and the largest of the numbers that the color map shows.
inline std::pair<double, double> GraphicsObject::automaticColorLimits() const {
  double lo = std::numeric_limits<double>::infinity(), hi = -lo;
  std::vector<GraphicsPtr> all = kids;
  for (size_t k = 0; k < all.size(); ++k) {
    const GraphicsObject& o = *all[k];
    all.insert(all.end(), o.kids.begin(), o.kids.end());
    if (o.textOf("cdatamapping") == "direct") continue;
    std::vector<double> c;
    if (o.type == "contour") {
      c = o.numbers("levellist");
    } else {
      const auto p = o.props.find("cdata");
      if (p != o.props.end() && p->second.value.ndims() == 2) c = o.numbers("cdata");
      const auto unit = [](double x) { return x >= 0 && x <= 1; };
      // Three numbers from 0 to 1 are one color for all points.
      if (o.type == "scatter" && c.size() == 3 && std::all_of(c.begin(), c.end(), unit)) c.clear();
      if (o.type == "scatter" && p != o.props.end() && p->second.value.cols() == 3 && c.size() > 3) c.clear();
      if (o.type == "patch" && c.empty()) {
        const auto f = o.props.find("facevertexcdata");
        if (f != o.props.end() && f->second.value.cols() == 1) c = o.numbers("facevertexcdata");
      }
    }
    for (double x : c)
      if (std::isfinite(x)) lo = std::min(lo, x), hi = std::max(hi, x);
  }
  if (!(lo <= hi)) return {0, 1};
  if (lo == hi) return {lo - 1, hi + 1};
  return {lo, hi};
}

inline Array GraphicsObject::ticks(char axis) const {
  Array lim;
  property(std::string(1, axis) + "Lim", lim);
  std::vector<double> v =
      ui::axisTicks(lim.elementAs<double>(0), lim.elementAs<double>(1),
                    textOf(std::string(1, char(std::tolower((unsigned char)axis))) + "scale") == "log");
  const Eigen::Index n = Eigen::Index(v.size());
  return Array::make(ClassId::Double, {1, n}, std::move(v));
}

inline bool GraphicsObject::property(const std::string& name, Array& out) const {
  const std::string k = uiAlias(type, graphicsKey(name));
  if (deleted && k != "beingdeleted") raise("The graphics object is deleted", "Eigenkleid:class:InvalidHandle");
  if (!shared(k).empty())
    if (GraphicsPtr ax = parent.lock()) return ax->property(shared(k), out);
  auto handle = [](const GraphicsPtr& p) { return p ? Array::object(p) : empty(); };
  if (k == "type") {
    out = Array::chars(type);
  } else if (k == "parent") {
    out = handle(parent.lock());
  } else if (k == "children") {
    std::vector<GraphicsPtr> v;
    for (const GraphicsPtr& p : kids)
      if (!p->hidden()) v.push_back(p);
    if (oldestFirst(type)) std::reverse(v.begin(), v.end());
    out = column(v);
  } else if (k == "beingdeleted") {
    out = Array::chars(deleted || deleting ? "on" : "off");
  } else if ((startsWithUi(type) || type == "axes") && uiProperty(*this, k, out)) {
    return true;
  } else if (type == "root" && k == "currentfigure") {
    auto s = state.lock();
    out = handle(s ? s->currentFigure.lock() : nullptr);
  } else if (type == "root" && k == "recursionlimit") {
    auto s = state.lock();
    out = s && s->recursionLimit ? Array::scalar(double(*s->recursionLimit)) : props.at(k).value;
  } else if (type == "figure" && k == "currentaxes") {
    out = handle(currentAxes.lock());
  } else if (type == "figure" && k == "number") {
    out = number > 0 ? Array::scalar(number) : Array::zeros(ClassId::Double, {0, 0});
  } else if ((type == "figure" || type == "axes") && (k == "innerposition" || k == "outerposition")) {
    out = props.at("position").value;
  } else if (k.compare(0, 7, "default") == 0 && !has(k)) {
    if (k == "default") {
      std::vector<std::string> names;
      std::vector<Array> values;
      for (const auto& p : props)
        if (p.first.compare(0, 7, "default") == 0) {
          names.push_back(p.second.name);
          values.push_back(p.second.value);
        }
      out = Array::structArray({1, 1}, names);
      out.mutableStruct().values = values;
      return true;
    }
    // Without a default of its own, the root gives the value that the type starts with.
    for (const char* t :
         {"figure", "axes", "line", "text", "surface", "patch", "image", "light", "uicontrol", "uipanel"})
      if (k.compare(7, std::strlen(t), t) == 0)
        for (const Property& p : graphicsDefaults(t))
          if (graphicsKey(p.name) == k.substr(7 + std::strlen(t))) {
            out = p.value;
            return true;
          }
    return false;
  } else {
    auto p = props.find(k);
    if (p == props.end()) return false;
    out = p->second.value;
    if (type == "axes" && k == "clim" && textOf("climmode") == "auto") {
      const auto r = automaticColorLimits();
      out = graphicsRow({r.first, r.second});
    }
    if (type == "axes" && k[0] >= 'x' && k[0] <= 'z' && k.size() > 3 && textOf(k + "mode") == "auto") {
      if (k.substr(1) == "lim") {
        const auto r = automaticLimits(k[0]);
        out = graphicsRow({r.first, r.second});
      } else if (k.substr(1) == "tick") {
        out = ticks(char(std::toupper((unsigned char)k[0])));
      } else if (k.substr(1) == "ticklabel") {
        Array t;
        property(k.substr(0, 1) + "tick", t);
        std::vector<Array> c;
        for (Eigen::Index i = 0; i < t.numel(); ++i) {
          char s[40];
          std::snprintf(s, sizeof s, "%.4g", t.elementAs<double>(i));
          c.push_back(Array::chars(s));
        }
        const Eigen::Index n = Eigen::Index(c.size());
        out = Array::make(ClassId::Cell, {n, 1}, std::move(c));
      }
    }
  }
  return true;
}

inline bool isGraphicsArray(const Array& a) {
  return a.is(ClassId::Object) && !a.data<ObjectPtr>().empty() &&
         std::dynamic_pointer_cast<GraphicsObject>(a.data<ObjectPtr>()[0]) != nullptr;
}

// Colors as red, green and blue for a name, its first letters or a hexadecimal code; other words, such as none, stay.
inline Array graphicsColor(const std::string& given) {
  static const std::vector<std::pair<const char*, std::array<double, 3>>> names = {
      {"red", {1, 0, 0}},     {"green", {0, 1, 0}},  {"blue", {0, 0, 1}},  {"cyan", {0, 1, 1}},
      {"magenta", {1, 0, 1}}, {"yellow", {1, 1, 0}}, {"black", {0, 0, 0}}, {"white", {1, 1, 1}}};
  const std::string s = graphicsKey(given);
  const size_t digits = s.size() == 7 ? 2 : 1;
  if ((s.size() == 7 || s.size() == 4) && s[0] == '#' && s.find_first_not_of("0123456789abcdef", 1) == s.npos) {
    double v[3];
    for (size_t k = 0; k < 3; ++k)
      v[k] = std::stoi(s.substr(1 + k * digits, digits), nullptr, 16) / (digits > 1 ? 255.0 : 15.0);
    return graphicsRow({v[0], v[1], v[2]});
  }
  for (const auto& n : names)
    if (s == n.first || (s.size() == 1 && (s == "k"   ? std::string(n.first) == "black"
                                           : s != "b" ? s[0] == n.first[0]
                                                      : std::string(n.first) == "blue")))
      return graphicsRow({n.second[0], n.second[1], n.second[2]});
  return Array::chars(given);
}

inline void GraphicsObject::assign(const std::string& name, const Array& given) {
  const std::string k = uiAlias(type, graphicsKey(name));
  if (deleted) raise("The graphics object is deleted", "Eigenkleid:class:InvalidHandle");
  if (k == "type" || k == "number" || k == "beingdeleted")
    raise("The property '" + name + "' cannot be set", "Eigenkleid:class:SetProhibited");
  Array v = given.is(ClassId::String) && given.numel() == 1 ? Array::chars(given.text()) : given;
  if (v.is(ClassId::Char) && !v.isEmpty()) {
    const auto ends = [&](const std::string& s) {
      return k.size() >= s.size() && k.compare(k.size() - s.size(), s.size(), s) == 0;
    };
    if (ends("color")) v = graphicsColor(v.text());
    if (k == "marker") {
      static const std::map<std::string, const char*> longer = {
          {"s", "square"}, {"d", "diamond"}, {"p", "pentagram"}, {"h", "hexagram"}};
      const auto at = longer.find(v.text());
      if (at != longer.end()) v = Array::chars(at->second);
    }
  }
  // The labels of an axis are a column.
  if (k.size() == 10 && k.compare(1, 9, "ticklabel") == 0 && v.is(ClassId::Cell) && v.rows() == 1)
    v.reshape({v.numel(), 1});
  if (!shared(k).empty())
    if (GraphicsPtr ax = parent.lock()) return ax->assign(shared(k), v);
  Array before;
  if (!listeners.empty()) property(k, before);
  uiCheck(*this, k, v);
  store(name, k, std::move(v));
  if (startsWithUi(type)) uiFollow(*this, k);
  touch();
  if (auto s = state.lock())
    if (s->changed) s->changed(self(), k, before);
}

inline void GraphicsObject::store(const std::string& name, const std::string& k, Array v) {
  if (k == "units" && hasUnits(type) && v.is(ClassId::Char)) {
    // The place on the screen stays the same.
    static const std::set<std::string> units = {"pixels", "normalized",  "points",
                                                "inches", "centimeters", "characters"};
    std::string to = graphicsKey(v.text());
    for (const std::string& u : units)
      if (!to.empty() && u.compare(0, to.size(), to) == 0) to = u;
    if (!units.count(to)) raise("Unknown units '" + to + "'", "Eigenkleid:hg:badUnits");
    if (to != textOf("units")) put("Position", fromPixels(*this, uiRect(*this), to));
    put("Units", Array::chars(to));
  } else if (k == "position" && type == "uimenu") {
    const GraphicsPtr up = parent.lock();
    const std::vector<double> n = uiNumbers(v);
    if (!up || n.size() != 1) return;
    // The position counts from the first menu, which is the last child.
    auto& list = up->kids;
    list.erase(std::remove(list.begin(), list.end(), self()), list.end());
    double at = 1;
    auto p = list.rbegin();
    for (; p != list.rend() && at < n[0]; ++p) at += (*p)->type == "uimenu";
    list.insert(p.base(), self());
  } else if (type == "uidropdown" && k == "valueindex") {
    const std::vector<Array> choices = dropDownValues(*this);
    const std::vector<double> n = uiNumbers(v);
    if (n.size() != 1 || !(n[0] >= 1 && n[0] <= double(choices.size())))
      badUiValue(*this, "ValueIndex is out of range");
    put("Value", choices[size_t(n[0]) - 1]);
  } else if (k == "matrix" && type == "hgtransform") {
    if (!v.is(ClassId::Double) || v.isComplex() || v.dims() != Dims{4, 4})
      raise("Matrix must be a real 4-by-4 matrix", "Eigenkleid:hg:badMatrix");
    put("Matrix", v);
  } else if (k == "parent") {
    GraphicsPtr p = graphicsOf(v);
    if (!p || p->deleted) raise("The parent must be a graphics object", "Eigenkleid:hg:badParent");
    for (GraphicsPtr q = p; q; q = q->parent.lock())
      if (q.get() == this) raise("An object cannot be its own parent", "Eigenkleid:hg:badParent");
    attach(p);
    if (p->type == "uigridlayout")
      placeInGrid(self(), [&](const char* t) {
        const GraphicsPtr l = make(state.lock(), t);
        for (const auto& d : graphicsDefaults(t)) l->put(d.name, d.value);
        return l;
      });
  } else if (k == "children") {
    std::vector<GraphicsPtr> order;
    for (Eigen::Index i = 0; i < v.numel(); ++i)
      if (GraphicsPtr p = graphicsOf(v, size_t(i)))
        if (std::find(kids.begin(), kids.end(), p) != kids.end()) order.push_back(p);
    if (oldestFirst(type)) std::reverse(order.begin(), order.end());
    for (const GraphicsPtr& p : kids)
      if (std::find(order.begin(), order.end(), p) == order.end()) order.push_back(p);
    kids = order;
  } else if (type == "root" && k == "currentfigure") {
    GraphicsPtr f = v.is(ClassId::Object) ? graphicsOf(v) : nullptr;
    if (!v.is(ClassId::Object) && !v.isEmpty())
      for (const auto& c : kids)
        if (c->type == "figure" && double(c->number) == v.scalarDouble()) f = c;
    if (!v.isEmpty() && (!f || f->type != "figure"))
      raise("CurrentFigure must be the handle or the number of a figure", "Eigenkleid:graphics:badHandle");
    if (auto s = state.lock()) s->currentFigure = f;
  } else if (type == "root" && k == "recursionlimit") {
    const double n = isArithmeticClass(v.classId()) && !v.is(ClassId::Char) && v.numel() == 1 && !v.isComplex()
                         ? v.scalarDouble()
                         : 0;
    if (!(n >= 1 && n <= std::numeric_limits<int>::max() && n == std::floor(n)))
      raise("RecursionLimit must be a positive whole number", "Eigenkleid:graphics:badValue");
    if (auto s = state.lock())
      if (s->recursionLimit) *s->recursionLimit = int(n);
    put(name, Array::scalar(n));
  } else if (type == "figure" && k == "currentaxes") {
    currentAxes = graphicsOf(v);
  } else if (k.compare(0, 7, "default") == 0) {
    const std::string how = v.is(ClassId::Char) ? v.text() : "";
    if (how == "remove" || how == "factory")
      props.erase(k);
    else
      put("default" + name.substr(7), v);
  } else {
    auto p = props.find((type == "figure" || type == "axes") && (k == "innerposition" || k == "outerposition")
                            ? std::string("position")
                            : k);
    if (p == props.end()) {
      put(name, v);
      return;
    }
    // The switches on and off also take true and false.
    Array& old = p->second.value;
    if (old.is(ClassId::Char) && (old.text() == "on" || old.text() == "off") && v.numel() == 1 &&
        isArithmeticClass(v.classId()) && !v.is(ClassId::Char))
      v = Array::chars(v.elementAs<double>(0) != 0 ? "on" : "off");
    old = v;
    adopt(v);
    auto mode = props.find(k + "mode");
    if (mode != props.end()) mode->second.value = Array::chars("manual");
    if (type == "figure" && k == "integerhandle" && v.is(ClassId::Char)) {
      if (v.text() == "off") number = 0;
      if (v.text() == "on" && number == 0)
        if (auto s = state.lock()) {
          std::set<int> used;
          for (const GraphicsPtr& f : s->root->kids) used.insert(f->number);
          for (number = 1; used.count(number);) ++number;
        }
    }
  }
}

inline void GraphicsObject::remove() {
  if (deleted || deleting || type == "root") return;
  GraphicsPtr keep = self();
  deleting = true;
  while (!kids.empty()) {
    const GraphicsPtr p = kids.front();
    p->remove();
    // One that is being deleted by a caller of its DeleteFcn.
    if (!kids.empty() && kids.front() == p) kids.erase(kids.begin());
  }
  if (auto s = state.lock())
    if (s->call) s->call(keep, "DeleteFcn");
  GraphicsPtr up = parent.lock();
  GraphicsPtr fig = above("figure");
  attach(nullptr);
  deleted = true;
  props.clear();
  data.clear();
  listeners.clear();
  if (type == "figure") {
    auto s = state.lock();
    if (s && (s->currentFigure.expired() || s->currentFigure.lock() == keep)) {
      s->currentFigure.reset();
      for (const GraphicsPtr& f : s->root->kids)
        if (!f->hidden()) {
          s->currentFigure = f;
          break;
        }
    }
  } else if (type == "axes" && fig && (fig->currentAxes.expired() || fig->currentAxes.lock() == keep)) {
    fig->currentAxes.reset();
    std::vector<GraphicsPtr> all = fig->kids;
    for (size_t k = 0; k < all.size() && fig->currentAxes.expired(); ++k) {
      if (all[k]->type == "axes" && !all[k]->hidden()) fig->currentAxes = all[k];
      all.insert(all.end(), all[k]->kids.begin(), all[k]->kids.end());
    }
  }
}

// Handles are equal when they refer to the same object.
inline bool GraphicsObject::binary(syntax::Op op, const Array& a, const Array& b, Array& out) const {
  if (op != syntax::Op::Eq && op != syntax::Op::Ne) return false;
  const Eigen::Index na = a.numel(), nb = b.numel();
  if (na != 1 && nb != 1 && a.dims() != b.dims()) raise("Array dimensions must match", "Eigenkleid:dimagree");
  std::vector<uint8_t> r;
  const Dims d = na == 1 ? b.dims() : a.dims();
  for (Eigen::Index i = 0; i < numelOf(d); ++i) {
    const GraphicsPtr x = graphicsOf(a, na == 1 ? 0 : size_t(i)), y = graphicsOf(b, nb == 1 ? 0 : size_t(i));
    bool same = x && x == y;
    // A figure is also equal to its number.
    if (!x != !y) {
      const Array& n = x ? b : a;
      const int number = x ? x->number : y->number;
      same =
          isArithmeticClass(n.classId()) && number > 0 && n.elementAs<double>(n.numel() == 1 ? 0 : i) == double(number);
    }
    r.push_back(same == (op == syntax::Op::Eq));
  }
  out = Array::make(ClassId::Logical, d, std::move(r));
  return true;
}

// The functions that need the interpreter; one for each interpreter.
template <typename Config>
struct Graphics {
  using In = Interpreter<Config>;
  using L = Lib<Config>;
  using Values = std::vector<Array>;
  using Ptr = GraphicsPtr;
  using Obj = GraphicsObject;
  using List = std::vector<GraphicsPtr>;
  std::shared_ptr<GraphicsState> state = std::make_shared<GraphicsState>();

  explicit Graphics(std::shared_ptr<GraphicsState> s) : state(std::move(s)) {}
  Graphics() {
    state->root = std::make_shared<GraphicsObject>();
    state->root->type = "root";
    state->root->state = state;
    for (const auto& p : graphicsDefaults("root")) state->root->put(p.name, p.value);
    state->root->put("RecursionLimit", Array::scalar(double(Config::maxRecursion)));
  }
  Ptr figureNumber(double n) const {
    for (const Ptr& f : state->root->kids)
      if (f->number > 0 && double(f->number) == n) return f;
    if (n == std::floor(n)) return nullptr;
    std::function<Ptr(const Ptr&)> find = [&](const Ptr& p) -> Ptr {
      if (double(p->id) + 0.5 == n) return p;
      for (const Ptr& k : p->kids)
        if (Ptr r = find(k)) return r;
      return nullptr;
    };
    return find(state->root);
  }
  // The objects of an array of handles, or of their numbers.
  List handles(const Array& a, const char* fn) const {
    List v;
    for (Eigen::Index i = 0; i < a.numel(); ++i) {
      Ptr p = graphicsOf(a, size_t(i));
      if (!p && isArithmeticClass(a.classId())) {
        const double n = a.elementAs<double>(i);
        p = n == 0 ? state->root : figureNumber(n);
      }
      if (!p || p->deleted)
        raise(std::string(fn) + ": the argument must be a valid graphics handle", "Eigenkleid:hg:invalidHandle");
      v.push_back(p);
    }
    return v;
  }
  bool valid(const Array& a, Eigen::Index i) const {
    if (Ptr p = graphicsOf(a, size_t(i))) return !p->deleted && p->type != "placeholder";
    if (!isArithmeticClass(a.classId()) || a.isComplex()) return false;
    return figureNumber(a.elementAs<double>(i)) != nullptr;
  }
  void setPairs(const Ptr& p, const Values& a, size_t k) const {
    while (k < a.size()) {
      if (a[k].is(ClassId::Struct)) {
        const StructData& s = a[k].structData();
        for (size_t f = 0; f < s.fields.size() && f < s.values.size(); ++f) p->assign(s.fields[f], s.values[f]);
        ++k;
        continue;
      }
      if (k + 1 >= a.size()) raise("Property names and values must come in pairs", "Eigenkleid:hg:pairs");
      if (a[k].is(ClassId::Cell)) {
        const auto& n = a[k].data<Array>();
        const bool cells = a[k + 1].is(ClassId::Cell) && a[k + 1].numel() == a[k].numel();
        for (size_t i = 0; i < n.size(); ++i)
          p->assign(L::text(n[i], "Property name"), cells ? a[k + 1].data<Array>()[i] : a[k + 1]);
      } else {
        p->assign(L::text(a[k], "Property name"), a[k + 1]);
      }
      k += 2;
    }
  }
  Ptr create(const std::string& type, const Ptr& parent) const {
    const Ptr p = GraphicsObject::make(state, type);
    for (const auto& d : graphicsDefaults(type.c_str())) p->put(d.name, d.value);
    // Defaults of the ancestors; the nearest one wins.
    List up;
    for (Ptr q = parent ? parent : state->root; q; q = q->parent.lock()) up.push_back(q);
    const std::string prefix = "default" + type;
    for (auto q = up.rbegin(); q != up.rend(); ++q)
      for (const auto& d : (*q)->props)
        if (d.first.compare(0, prefix.size(), prefix) == 0) p->put(d.second.name.substr(prefix.size()), d.second.value);
    if (parent) p->attach(parent);
    placeInGrid(p, [&](const char* t) { return create(t, nullptr); });
    if (type == "axes")
      for (const char* n : {"Title", "XLabel", "YLabel", "ZLabel"}) {
        Ptr t = create("text", p);
        t->put("HandleVisibility", Array::chars("off"));
        p->put(n, Array::object(t));
      }
    if (type == "axes") {
      for (const char* d : {"X", "Y", "Z"}) {
        Ptr r = create("numericruler", nullptr);
        r->parent = p;
        r->put("Direction", Array::chars(d));
        p->put(std::string(d) + "Axis", Array::object(r));
      }
      p->put("Legend", Obj::empty());
    }
    if (type == "colorbar" || type == "legend")
      for (const char* n : {"Label", "Title", "BoxFace"}) {
        Ptr t = create("text", nullptr);
        t->put("HandleVisibility", Array::chars("off"));
        p->put(n, Array::object(t));
      }
    return p;
  }
  // Runs the CreateFcn of an object that has its properties.
  void created(const Ptr& p) const {
    if (state->call) state->call(p, "CreateFcn");
  }
  Ptr newFigure(In& in, int number, const Values& a, size_t k) const {
    Ptr f = create("figure", state->root);
    if (number > 0) {
      f->number = number;
    } else if (f->textOf("integerhandle") != "off") {
      std::set<int> used;
      for (const Ptr& g : state->root->kids) used.insert(g->number);
      for (f->number = 1; used.count(f->number);) ++f->number;
    }
    setPairs(f, a, k);
    if (!f->hidden()) state->currentFigure = f;
    created(f);
    if (f->textOf("visible") == "on" && !state->warned && !in.uiBackend().interactive()) {
      state->warned = true;
      in.printError("Warning: Figures are not displayed; their data stays in memory.\n");
    }
    return f;
  }
  Ptr currentFigure(In& in) const {
    Ptr f = state->currentFigure.lock();
    return f && !f->deleted ? f : newFigure(in, 0, {}, 0);
  }
  Ptr newAxes(const Ptr& parent) const {
    Ptr x = create("axes", parent);
    if (Ptr f = x->above("figure")) f->currentAxes = x;
    return x;
  }
  Ptr currentAxes(In& in) const {
    Ptr f = currentFigure(in), x = f->currentAxes.lock();
    return x && !x->deleted ? x : newAxes(f);
  }
  static void clear(const Ptr& p, bool hidden) {
    for (const Ptr& k : List(p->kids))
      if ((hidden || !k->hidden()) && (p->side == 0 || p->type != "axes" || k->side == p->side)) {
        if (p->type == "axes" && k->type == "text" && k->hidden()) {
          k->put("String", Array::chars(""));
          k->touch();
          continue;
        }
        k->remove();
      }
  }
  static void resetAxes(const Ptr& x) {
    for (const auto& d : graphicsDefaults("axes"))
      if (d.name != "Position" && d.name != "Units" && d.name != "Tag") x->put(d.name, d.value);
    for (const char* n : {"title", "xlabel", "ylabel", "zlabel"})
      if (Ptr t = graphicsOf(x->props[n].value))
        if (!t->deleted) t->put("String", Array::chars(""));
    x->touch();
  }
  // The tests of findobj from argument k: pairs, -regexp, -property, -function, -not, -and, -or and cells of them.
  bool matches(In& in, const Ptr& p, const Values& a, size_t k) const {
    bool any = false, all = true;
    while (k < a.size()) {
      if (a[k].is(ClassId::Cell)) {
        all = matches(in, p, a[k].data<Array>(), 0) && all;
        ++k;
        continue;
      }
      std::string w = L::text(a[k], "Property name"), o = graphicsKey(w);
      bool negate = false;
      if (o == "-and" || o == "-or") {
        if (o == "-or") {
          any = any || all;
          all = true;
        }
        ++k;
        continue;
      }
      if (o == "-not") {
        negate = true;
        if (++k >= a.size()) break;
        if (a[k].is(ClassId::Cell)) {
          all = !matches(in, p, a[k].data<Array>(), 0) && all;
          ++k;
          continue;
        }
        w = L::text(a[k], "Property name");
        o = graphicsKey(w);
      }
      bool ok;
      Array v;
      const size_t need = o == "-regexp" ? 3 : 2;
      if (k + need > a.size()) raise("Property names and values must come in pairs", "Eigenkleid:hg:pairs");
      if (o == "-property") {
        ok = p->property(L::text(a[k + 1], "Property name"), v);
      } else if (o == "-function") {
        ok = in.callValue(a[k + 1], {Array::object(p)}, 1).at(0).template elementAs<double>(0) != 0;
      } else if (o == "-regexp") {
        ok = p->property(L::text(a[k + 1], "Property name"), v) && L::isText(v) &&
             !in.callLibrary("regexp", {v, a[k + 2], Array::chars("once")}, 1).at(0).isEmpty();
      } else {
        ok = p->property(w, v) && in.callLibrary("isequal", {v, a[k + 1]}, 1).at(0).template elementAs<double>(0) != 0;
      }
      all = (ok != negate) && all;
      k += need;
    }
    return any || all;
  }
  Values find(In& in, Values& a, bool hidden) const {
    List from;
    size_t k = 0;
    if (!a.empty() && !L::isText(a[0]) && !a[0].is(ClassId::Cell)) {
      from = handles(a[0], hidden ? "findall" : "findobj");
      k = 1;
    } else if (!a.empty() && a[0].is(ClassId::Cell)) {
      raise("findobj: invalid handle", "Eigenkleid:findobj:badInput");
    } else {
      from = {state->root};
    }
    double depth = std::numeric_limits<double>::infinity();
    if (k < a.size() && L::isText(a[k]) && a[k].text() == "flat") {
      depth = 0;
      ++k;
    } else if (k + 1 < a.size() && L::isText(a[k]) && a[k].text() == "-depth") {
      depth = L::num(a[k + 1]);
      k += 2;
    }
    const Values tests(a.begin() + std::ptrdiff_t(k), a.end());
    List out;
    std::set<GraphicsObject*> seen;
    std::function<void(const Ptr&, double, bool)> walk = [&](const Ptr& p, double level, bool top) {
      if (p->deleted || (!hidden && !top && p->hidden()) || !seen.insert(p.get()).second) return;
      if (matches(in, p, tests, 0)) out.push_back(p);
      if (level < depth)
        for (const Ptr& c : List(p->kids)) walk(c, level + 1, false);
    };
    for (const Ptr& p : from) walk(p, 0, true);
    return L::one(GraphicsObject::column(out));
  }
  Ptr copy(const Ptr& p, const Ptr& parent) const {
    const Ptr q = GraphicsObject::make(state, p->type);
    q->props = p->props;
    q->data = p->data;
    if (parent) q->attach(parent);
    for (auto c = p->kids.rbegin(); c != p->kids.rend(); ++c) {
      Ptr d = copy(*c, q);
      for (auto& v : q->props)
        if (graphicsOf(v.second.value) == *c) v.second.value = Array::object(d);
    }
    // Rulers, labels and layouts belong to one object.
    for (auto& v : q->props)
      if (const Ptr c = graphicsOf(v.second.value))
        if (c != q && c->above() == p && std::find(p->kids.begin(), p->kids.end(), c) == p->kids.end()) {
          const Ptr d = copy(c, nullptr);
          if (!c->parent.expired()) d->parent = q;
          v.second.value = Array::object(d);
          q->adopt(v.second.value);
        }
    placeInGrid(q, [&](const char* t) { return create(t, nullptr); });
    if (q->type == "axes")
      if (Ptr f = q->above("figure")) f->currentAxes = q;
    return q;
  }
  static Array structure(const std::vector<std::pair<std::string, Array>>& f) {
    std::vector<std::string> names;
    std::vector<Array> values;
    for (const auto& x : f) {
      names.push_back(x.first);
      values.push_back(x.second);
    }
    Array s = Array::structArray({1, 1}, names);
    s.mutableStruct().values = std::move(values);
    return s;
  }
  // An object with all objects below it as a structure that a file can hold. Own has the objects that are values of
  // properties and belong to this one, such as rulers; Links has the numbers of other objects that a property refers
  // to. `ok` tells whether a file can hold a value; the names of properties and data that it cannot hold go to
  // `skipped`.
  Array packed(const Ptr& p, const std::function<bool(const Array&)>& ok, std::set<std::string>& skipped) const {
    std::vector<std::pair<std::string, Array>> plain, own, links;
    const auto check = [&](const std::string& name, const Array& v) {
      const bool good = ok(v);
      if (!good) skipped.insert(name);
      return good;
    };
    for (const auto& v : p->props) {
      const std::string& name = v.second.name;
      const Array& x = v.second.value;
      if (isGraphicsArray(x)) {
        const Ptr c = x.numel() == 1 ? graphicsOf(x) : nullptr;
        if (c && c != p && c->above() == p && std::find(p->kids.begin(), p->kids.end(), c) == p->kids.end()) {
          own.emplace_back(name, packed(c, ok, skipped));
          continue;
        }
        std::vector<double> ids;
        for (Eigen::Index k = 0; k < x.numel(); ++k)
          if (const Ptr q = graphicsOf(x, size_t(k))) ids.push_back(double(q->id));
        const Eigen::Index n = Eigen::Index(ids.size());
        links.emplace_back(name, Array::make(ClassId::Double, {1, n}, std::move(ids)));
      } else if (check(name, x)) {
        plain.emplace_back(name, x);
      }
    }
    if (const Ptr c = p->currentAxes.lock()) links.emplace_back("CurrentAxes", L::number(double(c->id)));
    std::vector<Array> names, values, kids;
    for (const auto& d : p->data)
      if (check(d.first, d.second)) {
        names.push_back(Array::chars(d.first));
        values.push_back(d.second);
      }
    for (auto c = p->kids.rbegin(); c != p->kids.rend(); ++c) kids.push_back(packed(*c, ok, skipped));
    const auto cell = [](std::vector<Array> v) {
      const Eigen::Index n = Eigen::Index(v.size());
      return Array::make(ClassId::Cell, {1, n}, std::move(v));
    };
    return structure({{"Type", Array::chars(p->type)},
                      {"Id", L::number(double(p->id))},
                      {"HasParent", L::boolean(!p->parent.expired())},
                      {"Properties", structure(plain)},
                      {"Own", structure(own)},
                      {"Links", structure(links)},
                      {"DataNames", cell(std::move(names))},
                      {"DataValues", cell(std::move(values))},
                      {"Children", cell(std::move(kids))}});
  }
  // Makes the objects of a structure from packed below the parent.
  struct Unpacked {
    std::map<double, Ptr> objects;
    std::vector<std::tuple<Ptr, std::string, std::vector<double>>> links;
  };
  Ptr unpacked(const Array& s, const Ptr& parent) const {
    Unpacked u;
    const Ptr p = unpacked(s, parent, u, 0);
    for (const auto& [q, name, ids] : u.links) {
      List found;
      for (double id : ids)
        if (const auto it = u.objects.find(id); it != u.objects.end()) found.push_back(it->second);
      if (name != "CurrentAxes")
        q->put(name, Obj::column(found));
      else if (!found.empty())
        q->currentAxes = found[0];
    }
    return p;
  }
  Ptr unpacked(const Array& s, const Ptr& parent, Unpacked& u, int depth) const {
    const auto bad = [] {
      raise("The file does not hold graphics objects of this program", "Eigenkleid:hgload:badFile");
    };
    const auto field = [&](const char* name, ClassId type) -> const Array& {
      const int at = s.is(ClassId::Struct) && s.numel() == 1 ? s.structData().find(name) : -1;
      if (at < 0 || !s.structData().values[size_t(at)].is(type)) bad();
      return s.structData().values[size_t(at)];
    };
    const auto part = [&](const char* name) -> const StructData& {
      const Array& v = field(name, ClassId::Struct);
      if (v.numel() != 1) bad();
      return v.structData();
    };
    const std::string type = field("Type", ClassId::Char).text();
    if (depth > 200 || type.empty() || type == "root") bad();
    const Ptr q = GraphicsObject::make(state, type);
    u.objects[L::num(field("Id", ClassId::Double))] = q;
    for (const auto& d : graphicsDefaults(type.c_str())) q->put(d.name, d.value);
    const StructData &plain = part("Properties"), &own = part("Own"), &links = part("Links");
    for (size_t k = 0; k < plain.fields.size(); ++k) q->put(plain.fields[k], plain.values[k]);
    if (parent) q->attach(parent);
    for (const Array& c : field("Children", ClassId::Cell).template data<Array>()) unpacked(c, q, u, depth + 1);
    for (size_t k = 0; k < links.fields.size(); ++k)
      u.links.emplace_back(q, links.fields[k], links.values[k].template convertedTo<double>());
    for (size_t k = 0; k < own.fields.size(); ++k) {
      const Ptr c = unpacked(own.values[k], nullptr, u, depth + 1);
      const Array& s = own.values[k];
      if (s.structData().values[size_t(s.structData().find("HasParent"))].template elementAs<double>(0) != 0)
        c->parent = q;
      q->put(own.fields[k], Array::object(c));
    }
    const auto& names = field("DataNames", ClassId::Cell).template data<Array>();
    const auto& values = field("DataValues", ClassId::Cell).template data<Array>();
    if (names.size() != values.size()) bad();
    for (size_t k = 0; k < names.size(); ++k) q->data[L::text(names[k], "Name")] = values[k];
    field("HasParent", ClassId::Logical);
    placeInGrid(q, [&](const char* t) { return create(t, nullptr); });
    return q;
  }
  static Array getOne(const Ptr& p, const Array& name) {
    Array v;
    const std::string n = L::text(name, "Property name");
    if (!p->property(n, v))
      raise("There is no property '" + n + "' in the " + p->type + " object", "Eigenkleid:class:InvalidProperty");
    return v;
  }
  Values get(const Values& a) const {
    L::nargs(a, 1, 2);
    const List h = handles(a[0], "get");
    if (a.size() == 1) {
      if (h.size() != 1) raise("get: one handle is needed", "Eigenkleid:hg:invalidHandle");
      const std::vector<std::string> n = h[0]->properties();
      Array s = Array::structArray({1, 1}, n);
      std::vector<Array> v;
      for (const std::string& x : n) v.push_back(getOne(h[0], Array::chars(x)));
      s.mutableStruct().values = v;
      return L::one(s);
    }
    if (!a[1].is(ClassId::Cell)) {
      if (h.size() == 1) return L::one(getOne(h[0], a[1]));
      if (h.empty()) return L::one(Array());
      std::vector<Array> v;
      for (const Ptr& p : h) v.push_back(getOne(p, a[1]));
      return L::one(Array::make(ClassId::Cell, {Eigen::Index(h.size()), 1}, std::move(v)));
    }
    std::vector<Array> v;
    for (const Array& n : a[1].data<Array>())
      for (const Ptr& p : h) v.push_back(getOne(p, n));
    return L::one(Array::make(ClassId::Cell, {Eigen::Index(h.size()), a[1].numel()}, std::move(v)));
  }
};

template <typename Config>
void Lib<Config>::registerGraphics(In& in) {
  using B = typename In::Builtin;
  using G = Graphics<Config>;
  using Obj = GraphicsObject;
  auto g = std::make_shared<G>();
  g->state->recursionLimit = in.sharedRecursionLimit();
  g->state->watch = [&in](const GraphicsPtr& p) { in.watch(p); };
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  // The function for graphics handles; other values go to the function that had the name before.
  auto extend = [&](const char* name, std::function<bool(const Values&)> mine, B f) {
    const B* old = in.findBuiltin(name);
    const B plain = old ? *old : B();
    const std::string n = name;
    def(name, [plain, mine, f, n](In& in, Values& a, int nargout) -> Values {
      if (mine(a)) return f(in, a, nargout);
      if (!plain) raise(n + ": the argument must be a graphics handle", "Eigenkleid:" + n + ":invalidHandle");
      return plain(in, a, nargout);
    });
  };
  const auto first = [](const Values& a) { return !a.empty() && isGraphicsArray(a[0]); };

  // The objects for numbers that stand for them.
  def("handle", [g](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (a[0].is(ClassId::Object) || a[0].isEmpty()) return one(a[0]);
    const typename G::List v = g->handles(a[0], "handle");
    return one(Array::make(ClassId::Object, a[0].dims(), std::vector<ObjectPtr>(v.begin(), v.end())));
  });
  def("groot", [g](In&, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::object(g->state->root));
  });
  def("figure", [g](In& in, Values& a, int nargout) -> Values {
    GraphicsPtr f;
    if (!a.empty() && !isText(a[0]) && !a[0].is(ClassId::Struct)) {
      if (a[0].numel() != 1) raise("figure: one figure handle or number is needed", "Eigenkleid:figure:badInput");
      f = graphicsOf(a[0]);
      if (f && (f->deleted || f->type != "figure"))
        raise("figure: the argument must be a figure", "Eigenkleid:figure:badInput");
      if (!f) {
        const double n = num(a[0], "Figure number");
        if (!(n >= 1 && n == std::floor(n) && n < 2147483647.0))
          raise("figure: the number must be a positive integer", "Eigenkleid:figure:badInput");
        f = g->figureNumber(n);
        if (!f) f = g->newFigure(in, int(n), a, 1);
      }
      g->setPairs(f, a, 1);
      if (!f->hidden()) g->state->currentFigure = f;
    } else {
      f = g->newFigure(in, 0, a, 0);
    }
    return nargout > 0 ? one(Array::object(f)) : Values{};
  });
  def("gcf", [g](In& in, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::object(g->currentFigure(in)));
  });
  def("gca", [g](In& in, Values& a, int) {
    nargs(a, 0, 1);
    if (a.empty()) return one(Array::object(g->currentAxes(in)));
    GraphicsPtr f = g->handles(a[0], "gca").at(0), x = f->currentAxes.lock();
    return one(Array::object(x && !x->deleted ? x : g->newAxes(f)));
  });
  def("axes", [g](In& in, Values& a, int nargout) -> Values {
    GraphicsPtr x, before;
    size_t k = 0;
    bool made = true;
    const auto add = [&](const GraphicsPtr& parent) {
      if (GraphicsPtr f = parent->type == "figure" ? parent : parent->above("figure")) before = f->currentAxes.lock();
      return g->newAxes(parent);
    };
    if (!a.empty() && isGraphicsArray(a[0])) {
      GraphicsPtr p = g->handles(a[0], "axes").at(0);
      k = 1;
      if (p->type == "axes") {
        x = p;
        made = false;
        if (GraphicsPtr f = x->above("figure")) {
          f->currentAxes = x;
          g->state->currentFigure = f;
        }
      } else {
        x = add(p);
      }
    } else {
      GraphicsPtr parent;
      for (size_t i = 0; i + 1 < a.size(); i += 2)
        if (isText(a[i]) && lower(a[i].text()) == "parent") parent = g->handles(a[i + 1], "axes").at(0);
      x = add(parent ? parent : g->currentFigure(in));
    }
    g->setPairs(x, a, k);
    if (made && x->hidden())
      if (GraphicsPtr f = x->above("figure")) f->currentAxes = before;
    if (made) g->created(x);
    return nargout > 0 ? one(Array::object(x)) : Values{};
  });
  // el_gnew(type, parent, name, value, ...) makes an object; an empty parent gives an object without one.
  def("el_gnew", [g](In&, Values& a, int) {
    nargs(a, 2, size_t(-1));
    GraphicsPtr parent = a[1].isEmpty() ? nullptr : g->handles(a[1], "The parent").at(0);
    GraphicsPtr p = g->create(text(a[0]), parent);
    g->setPairs(p, a, 2);
    g->created(p);
    return one(Array::object(p));
  });
  def("newplot", [g](In& in, Values& a, int) {
    nargs(a, 0, 1);
    GraphicsPtr x = a.empty() ? g->currentAxes(in) : g->handles(a[0], "newplot").at(0);
    if (x->type == "hggroup" || x->type == "hgtransform") return one(Array::object(x));  // keeps its axes as they are
    const std::string next = x->textOf("nextplot");
    if (next != "add") G::clear(x, next == "replace");
    if (next == "replace" && x->side == 0) G::resetAxes(x);
    if (next == "replace" && x->side > 0) {
      for (const char* n : {"XLimMode", "YLimMode", "XTickMode", "YTickMode"}) x->put(n, Array::chars("auto"));
      for (const char* n : {"XLimitMethod", "YLimitMethod"}) x->put(n, Array::chars("tickaligned"));
    }
    return one(Array::object(x));
  });
  // Makes a side of the y-axis active and gives the one before; the first call puts the children on the left side.
  def("el_yside", [g](In&, Values& a, int) {
    nargs(a, 1, 2);
    GraphicsPtr x = g->handles(a[0], "yyaxis").at(0);
    const int was = x->side;
    if (a.size() > 1) {
      x->side = int(num(a[1], "Side"));
      if (was == 0)
        for (const GraphicsPtr& k : x->kids) k->side = 1;
      x->touch();
    }
    return one(number(was));
  });
  def("cla", [g, first](In& in, Values& a, int) -> Values {
    nargs(a, 0, 2);
    const bool reset = !a.empty() && isText(a.back());
    GraphicsPtr x = first(a) ? g->handles(a[0], "cla").at(0) : g->currentAxes(in);
    if (reset) {
      x->side = 0;
      x->data.erase("YSides");
    }
    G::clear(x, reset);
    if (reset) G::resetAxes(x);
    return {};
  });
  def("clf", [g, first](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    GraphicsPtr f = first(a) || (!a.empty() && !isText(a[0])) ? g->handles(a[0], "clf").at(0) : g->currentFigure(in);
    G::clear(f, !a.empty() && isText(a.back()));
    return nargout > 0 ? one(Array::object(f)) : Values{};
  });
  def("close", [g](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    std::vector<GraphicsPtr> v;
    const auto option = [&](const char* s) {
      if (a.empty() || !isText(a.back()) || lower(a.back().text()) != s) return false;
      a.pop_back();
      return true;
    };
    const bool force = option("force"), every = option("hidden") || force;
    if (a.size() == 2) raise("close: the second argument must be 'hidden' or 'force'", "Eigenkleid:close:badInput");
    // A figure with the visibility 'callback' is hidden outside of callbacks.
    const auto hidden = [&](const Obj& f) {
      const bool callback = g->state->inCallback && g->state->inCallback();
      return f.hidden() || (f.textOf("handlevisibility") == "callback" && !callback);
    };
    if (a.empty()) {
      if (GraphicsPtr f = g->state->currentFigure.lock()) v.push_back(f);
    } else if (isText(a[0])) {
      const std::string name = a[0].text();
      for (const GraphicsPtr& f : g->state->root->kids)
        if (name == "all" ? every || !hidden(*f) : f->textOf("name") == name) v.push_back(f);
    } else {
      v = g->handles(a[0], "close");
      for (const GraphicsPtr& f : v)
        if (f->type != "figure") raise("close: the argument must be a figure", "Eigenkleid:close:WindowNotFigure");
    }
    for (const GraphicsPtr& f : v) {
      const std::string request = f->deleted ? "" : f->textOf("closerequestfcn");
      if (force || request == "closereq" || !g->state->call)
        f->remove();
      else if (!f->deleted)
        g->state->call(f, "CloseRequestFcn");
    }
    return nargout > 0 ? one(boolean(true)) : Values{};
  });
  extend("delete", first, [](In&, Values& a, int) -> Values {
    for (const Array& x : a)
      for (Eigen::Index i = 0; i < x.numel(); ++i)
        if (GraphicsPtr p = graphicsOf(x, size_t(i))) p->remove();
    return {};
  });
  extend("isvalid", first, [g](In&, Values& a, int) {
    nargs(a, 1, 1);
    std::vector<uint8_t> r;
    for (Eigen::Index i = 0; i < a[0].numel(); ++i) r.push_back(g->valid(a[0], i));
    return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
  });
  for (const char* name : {"ishandle", "ishghandle", "isgraphics"})
    def(name, [g](In&, Values& a, int) {
      nargs(a, 1, 2);
      const std::string type = a.size() > 1 ? lower(text(a[1], "The type")) : "";
      checkSize(a[0].dims());
      std::vector<uint8_t> r;
      for (Eigen::Index i = 0; i < a[0].numel(); ++i) {
        // The number 0 is the root object.
        if (isArithmeticClass(a[0].classId()) && !a[0].is(ClassId::Char) && !a[0].isComplex() &&
            a[0].elementAs<double>(i) == 0) {
          r.push_back(type.empty() || type == "root");
          continue;
        }
        bool ok = g->valid(a[0], i);
        if (ok && !type.empty()) {
          GraphicsPtr p = graphicsOf(a[0], size_t(i));
          ok = (p ? p : g->figureNumber(a[0].elementAs<double>(i)))->type == type;
        }
        r.push_back(ok);
      }
      return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
    });
  const auto handleOrNumber = [](const Values& a) {
    return !a.empty() && (isGraphicsArray(a[0]) || (isArithmeticClass(a[0].classId()) && !a[0].is(ClassId::Char)));
  };
  extend("get", handleOrNumber, [g](In&, Values& a, int) { return g->get(a); });
  extend("set", handleOrNumber, [g](In&, Values& a, int) -> Values {
    nargs(a, 2, size_t(-1));
    const bool lists = a.size() == 3 && a[1].is(ClassId::Cell) && a[2].is(ClassId::Cell);
    const std::vector<GraphicsPtr> h = g->handles(a[0], "set");
    for (size_t i = 0; i < h.size(); ++i) {
      if (lists && a[2].rows() == Eigen::Index(h.size()) && a[2].cols() == a[1].numel()) {
        // One row of values for each object.
        for (Eigen::Index k = 0; k < a[1].numel(); ++k)
          h[i]->assign(text(a[1].data<Array>()[size_t(k)], "Property name"),
                       a[2].data<Array>()[i + h.size() * size_t(k)]);
      } else {
        g->setPairs(h[i], a, 1);
      }
    }
    return {};
  });
  // The names of properties are the same in upper and lower case; the number 0 is the root object.
  extend("isprop", handleOrNumber, [g](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    const std::string name = lower(text(a[1], "Property name"));
    std::vector<uint8_t> r;
    for (Eigen::Index i = 0; i < a[0].numel(); ++i) {
      GraphicsPtr p = graphicsOf(a[0], size_t(i));
      if (!p && !a[0].isComplex()) {
        const double n = a[0].elementAs<double>(i);
        p = n == 0 ? g->state->root : g->figureNumber(n);
      }
      bool found = false;
      if (p && !p->deleted)
        for (const std::string& s : p->properties()) found = found || lower(s) == name;
      r.push_back(found);
    }
    return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
  });
  def("findobj", [g](In& in, Values& a, int) { return g->find(in, a, false); });
  def("findall", [g](In& in, Values& a, int) { return g->find(in, a, true); });
  def("allchild", [g](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(Obj::column(g->handles(a[0], "allchild").at(0)->kids));
  });
  def("ancestor", [g](In&, Values& a, int) {
    nargs(a, 2, 3);
    std::vector<std::string> types;
    if (a[1].is(ClassId::Cell))
      for (const Array& t : a[1].data<Array>()) types.push_back(lower(text(t)));
    else
      types.push_back(lower(text(a[1], "The type")));
    Array found = Array::zeros(ClassId::Double, {0, 0});
    if (a[0].isEmpty()) return one(Array());
    for (GraphicsPtr p = g->handles(a[0], "ancestor").at(0); p; p = p->parent.lock())
      if (std::find(types.begin(), types.end(), p->type) != types.end()) {
        found = Array::object(p);
        if (a.size() < 3) break;
      }
    return one(found);
  });
  def("copyobj", [g](In&, Values& a, int) {
    nargs(a, 2, 3);
    const std::vector<GraphicsPtr> h = g->handles(a[0], "copyobj"), to = g->handles(a[1], "copyobj");
    if (to.empty() || (to.size() != 1 && to.size() != h.size()))
      raise("copyobj: one parent, or one for each object, is needed", "Eigenkleid:copyobj:badInput");
    std::vector<GraphicsPtr> v;
    for (size_t i = 0; i < h.size(); ++i) v.push_back(g->copy(h[i], to[to.size() == 1 ? 0 : i]));
    Array r = Obj::column(v);
    if (!v.empty()) r.reshape(a[0].dims());
    return one(r);
  });
  // [s, skipped] = el_gpack(h), h = el_gunpack(s): the objects as a structure for a file, for hgsave and hgload.
  if constexpr (Config::files && Config::complex && Config::integers) {
    def("el_gpack", [g](In& in, Values& a, int) -> Values {
      nargs(a, 1, 1);
      std::set<std::string> skipped;
      const auto ok = [&](const Array& v) { return MatFile<Config>::writable(in, v); };
      const Array s = g->packed(g->handles(a[0], "hgsave").at(0), ok, skipped);
      const std::vector<std::string> names(skipped.begin(), skipped.end());
      return {s, cellOfStrings(names, {1, Eigen::Index(names.size())})};
    });
    def("el_gunpack", [g](In& in, Values& a, int) {
      nargs(a, 1, 1);
      const int at = a[0].is(ClassId::Struct) && a[0].numel() == 1 ? a[0].structData().find("Type") : -1;
      const std::string type = at < 0 ? "" : text(a[0].structData().values[size_t(at)], "Type");
      if (type != "figure")
        return one(Array::object(
            g->unpacked(a[0], type == "axes" || startsWithUi(type) ? g->currentFigure(in) : g->currentAxes(in))));
      const GraphicsPtr f = g->unpacked(a[0], g->state->root);
      if (f->textOf("integerhandle") != "off") {
        std::set<int> used;
        for (const GraphicsPtr& q : g->state->root->kids) used.insert(q->number);
        for (f->number = 1; used.count(f->number);) ++f->number;
      }
      if (!f->hidden()) g->state->currentFigure = f;
      return one(Array::object(f));
    });
  }
  // ---- application data ----
  def("setappdata", [g](In&, Values& a, int) -> Values {
    nargs(a, 3, 3);
    for (const GraphicsPtr& p : g->handles(a[0], "setappdata")) p->data[text(a[1], "Name")] = a[2];
    return {};
  });
  def("getappdata", [g](In&, Values& a, int) {
    nargs(a, 1, 2);
    GraphicsPtr p = g->handles(a[0], "getappdata").at(0);
    if (a.size() > 1) {
      auto it = p->data.find(text(a[1], "Name"));
      return one(it == p->data.end() ? Array::zeros(ClassId::Double, {0, 0}) : it->second);
    }
    std::vector<std::string> n;
    std::vector<Array> v;
    for (const auto& d : p->data) {
      n.push_back(d.first);
      v.push_back(d.second);
    }
    Array s = Array::structArray({1, 1}, n);
    s.mutableStruct().values = v;
    return one(s);
  });
  def("isappdata", [g](In&, Values& a, int) {
    nargs(a, 2, 2);
    return one(boolean(g->handles(a[0], "isappdata").at(0)->data.count(text(a[1], "Name")) > 0));
  });
  def("rmappdata", [g](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    if (!g->handles(a[0], "rmappdata").at(0)->data.erase(text(a[1], "Name")))
      raise("rmappdata: there is no such data", "Eigenkleid:rmappdata:notFound");
    return {};
  });
  extend("findprop", first, [g](In&, Values& a, int) {
    nargs(a, 2, 2);
    Array v;
    const std::string n = text(a[1], "Property name");
    if (!g->handles(a[0], "findprop").at(0)->property(n, v)) return one(Obj::empty());
    GraphicsPtr p = g->create("property", nullptr);
    p->put("Name", a[1]);
    p->put("SetObservable", boolean(true));
    p->put("GetObservable", boolean(true));
    return one(Array::object(p));
  });
  extend(
      "ismember", [](const Values& a) { return a.size() == 2 && (isGraphicsArray(a[0]) || isGraphicsArray(a[1])); },
      [](In&, Values& a, int) -> Values {
        std::vector<uint8_t> tf;
        std::vector<double> loc;
        for (Eigen::Index i = 0; i < a[0].numel(); ++i) {
          const GraphicsPtr p = graphicsOf(a[0], size_t(i));
          Eigen::Index j = 0;
          while (p && j < a[1].numel() && graphicsOf(a[1], size_t(j)) != p) ++j;
          const bool found = p && j < a[1].numel();
          tf.push_back(found);
          loc.push_back(found ? pos(double(j)) : 0);
        }
        return {Array::make(ClassId::Logical, a[0].dims(), std::move(tf)),
                Array::make(ClassId::Double, a[0].dims(), std::move(loc))};
      });
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::sparse)
    in.addScriptFunctions(graphicsFunctions);
  if constexpr (Config::indexBase == 1) {
    in.addScriptFunctions(scriptCharts);
    in.addScriptFunctions(graphicsTools);
    // [faces, vertices] = el_simplify(faces, vertices, number of triangles)
    in.addFunction("el_simplify", [](In& in, Values& a, int) -> Values {
      nargs(a, 3, 3);
      const std::vector<double> t = a[0].template convertedTo<double>(), x = a[1].template convertedTo<double>();
      SurfaceSimplification s;
      s.triangles.resize(t.size() / 3);
      s.points.resize(x.size() / 3);
      for (size_t k = 0; k < t.size(); ++k) s.triangles[k % s.triangles.size()][k / s.triangles.size()] = int(t[k]) - 1;
      for (size_t k = 0; k < x.size(); ++k) s.points[k % s.points.size()][Eigen::Index(k / s.points.size())] = x[k];
      s.run(size_t(std::max(a[2].template elementAs<double>(0), 0.0)), [&in] { in.checkInterrupt(); });
      s.compact();
      const size_t m = s.triangles.size(), n = s.points.size();
      std::vector<double> f(3 * m), v(3 * n);
      for (size_t k = 0; k < f.size(); ++k) f[k] = double(s.triangles[k % m][k / m]) + 1;
      for (size_t k = 0; k < v.size(); ++k) v[k] = s.points[k % n][Eigen::Index(k / n)];
      return {Array::make(ClassId::Double, {Eigen::Index(m), 3}, std::move(f)),
              Array::make(ClassId::Double, {Eigen::Index(n), 3}, std::move(v))};
    });
    in.addFunction("el_uishown",
                   [](In& in, Values&, int) -> Values { return one(boolean(in.uiBackend().interactive())); });
  }
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryGraphics_H
