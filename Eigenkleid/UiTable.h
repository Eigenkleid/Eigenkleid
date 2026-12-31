// Eigenkleid: what a uitable shows, for the program that draws it.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_UiTable_H
#define Eigenkleid_UiTable_H

#include "UiModel.h"

namespace Eigenkleid {
namespace ui {

struct TableColumn {
  enum class Kind { Text, Number, Check, Choice };
  Kind kind = Kind::Text;
  std::string name;
  bool editable = false;
  std::vector<std::string> choices;  // of Choice
  // The width is in pixels when it is not negative, else a weight ("2x"), else the size of the contents.
  double width = -1, weight = 0;
};

// Rows and columns count from 1. The cells are read on demand, so a large table costs nothing.
class TableView {
 public:
  int rows = 0;
  std::vector<TableColumn> columns;
  std::vector<std::string> rowNames;  // empty: no names are shown
  bool namedColumns = true, multiple = true, striped = true;
  std::string selectionType = "cell";       // or "row" or "column"
  std::vector<std::pair<int, int>> chosen;  // (row, column); 0 stands for the whole row or column
  double stripes[2][3] = {{1, 1, 1}, {0.94, 0.94, 0.94}};

  Array value(int row, int column) const { return cell(row, column); }
  bool on(int row, int column) const {
    const std::vector<double> v = internal::uiNumbers(cell(row, column));
    return !v.empty() && v[0] != 0;
  }
  std::string text(int row, int column) const {
    const Array a = cell(row, column);
    if (a.is(ClassId::Char) || a.is(ClassId::String) || a.numel() != 1 || !isArithmeticClass(a.classId()))
      return internal::uiPlain(a);
    if (a.is(ClassId::Logical)) return a.elementAs<double>(0) != 0 ? "true" : "false";
    const double x = a.elementAs<double>(0);
    const std::string f = m_formats[size_t(column - 1)];
    char s[64];
    if (f == "bank")
      std::snprintf(s, sizeof s, "%.2f", x);
    else if (x == std::floor(x) && std::abs(x) < 1e15)
      std::snprintf(s, sizeof s, "%.0f", x);
    else if (f == "long" || f == "long g")
      std::snprintf(s, sizeof s, "%.15g", x);
    else
      std::snprintf(s, sizeof s, std::abs(x) >= 1e-3 && std::abs(x) < 1e5 ? "%.4f" : "%.4e", x);
    return s;
  }

  explicit TableView(const Object& o) {
    using internal::graphicsKey;
    using internal::uiNumbers;
    using internal::uiPlain;
    m_data = o.props.at("data").value;
    const bool table = isTable();
    const Dims d = table ? m_data.object()->size() : m_data.dims();
    rows = int(d[0]);
    int n = m_data.isEmpty() && !table ? 0 : int(d[1]);
    std::vector<std::string> names, rowTexts;
    if (table) {
      names = m_data.object()->properties();
      Array all;
      if (m_data.object()->property("Properties", all) && all.is(ClassId::Struct))
        for (size_t k = 0; k < all.structData().fields.size(); ++k)
          if (all.structData().fields[k] == "RowNames") rowTexts = internal::uiLines(all.structData().values[k]);
      for (const std::string& s : names) {
        m_columns.emplace_back();
        m_data.object()->property(s, m_columns.back());
      }
    }
    const Array &columnName = o.props.at("columnname").value, &rowName = o.props.at("rowname").value;
    const bool numbered = columnName.is(ClassId::Char) && graphicsKey(uiPlain(columnName)) == "numbered";
    namedColumns = !columnName.isEmpty();
    if (!numbered) names = labels(columnName);
    if (!numbered) n = std::max(n, int(names.size()));
    const std::vector<double> editable = uiNumbers(o, "columneditable");
    const Array &format = o.props.at("columnformat").value, &width = o.props.at("columnwidth").value;
    for (int c = 0; c < n; ++c) {
      TableColumn x;
      x.name = size_t(c) < names.size() ? names[size_t(c)] : numbered ? std::to_string(c + 1) : "";
      x.editable = !editable.empty() &&
                   (editable.size() == 1 ? editable[0] : size_t(c) < editable.size() && editable[size_t(c)]) != 0;
      m_formats.emplace_back();
      setKind(x, c, format);
      setWidth(x, width.is(ClassId::Cell) ? (c < width.numel() ? width.data<Array>()[size_t(c)] : Array()) : width);
      columns.push_back(std::move(x));
    }
    if (rowName.is(ClassId::Char) && graphicsKey(uiPlain(rowName)) == "numbered") {
      rowNames = rowTexts;
      for (int r = int(rowNames.size()); r < rows; ++r) rowNames.push_back(std::to_string(r + 1));
    } else {
      rowNames = labels(rowName);
    }
    multiple = o.textOf("multiselect") != "off";
    striped = o.textOf("rowstriping") != "off";
    selectionType = o.textOf("selectiontype");
    const std::vector<double> s = uiNumbers(o, "selection");
    if (selectionType == "cell")
      for (size_t k = 0; 2 * k < s.size(); ++k) chosen.emplace_back(int(s[k]), int(s[k + s.size() / 2]));
    else
      for (const double k : s)
        chosen.emplace_back(selectionType == "row" ? int(k) : 0, selectionType == "row" ? 0 : int(k));
    const Array& color = o.props.at("backgroundcolor").value;
    const std::vector<double> rgb = uiNumbers(color);
    if (rgb.size() >= 3 && color.cols() == 3)
      for (Eigen::Index r = 0; r < 2; ++r)
        for (Eigen::Index c = 0; c < 3; ++c)
          stripes[r][c] = rgb[size_t(std::min(r, color.rows() - 1) + c * color.rows())];
  }

 private:
  bool isTable() const { return m_data.is(ClassId::Object) && m_data.object(); }
  static std::vector<std::string> labels(const Array& a) {
    if (!a.is(ClassId::Cell)) return internal::uiLines(a);
    std::vector<std::string> v;
    for (const Array& x : a.data<Array>()) v.push_back(internal::uiPlain(x));
    return v;
  }
  static Array element(const Array& a, Eigen::Index k) {
    if (k >= a.numel()) return Array();
    if (a.is(ClassId::Cell)) return a.data<Array>()[size_t(k)];
    if (a.is(ClassId::String)) return Array::chars(a.data<std::string>()[size_t(k)]);
    if (a.is(ClassId::Logical)) return Array::logical(a.elementAs<double>(k) != 0);
    return isArithmeticClass(a.classId()) ? Array::scalar(a.elementAs<double>(k)) : Array();
  }
  Array cell(int row, int column) const {
    if (row < 1 || column < 1 || row > rows) return Array();
    if (!isTable()) return column > m_data.cols() ? Array() : element(m_data, row - 1 + (column - 1) * m_data.rows());
    if (size_t(column) > m_columns.size()) return Array();
    const Array& a = m_columns[size_t(column - 1)];
    if (a.is(ClassId::Char)) {
      std::string s;
      for (Eigen::Index k = 0; k < a.cols(); ++k) s += char(a.elementAs<double>(row - 1 + k * a.rows()));
      return Array::chars(s);
    }
    return element(a, row - 1);
  }
  void setKind(TableColumn& x, int c, const Array& formats) {
    using Kind = TableColumn::Kind;
    const Array f = formats.is(ClassId::Cell) && c < formats.numel() ? formats.data<Array>()[size_t(c)] : Array();
    if (f.is(ClassId::Cell)) {
      x.kind = Kind::Choice;
      x.choices = internal::uiLines(f);
      return;
    }
    const std::string s = f.is(ClassId::Char) ? internal::graphicsKey(internal::uiPlain(f)) : "";
    m_formats.back() = s;
    if (!s.empty()) {
      x.kind = s == "logical" ? Kind::Check : s == "char" ? Kind::Text : Kind::Number;
      return;
    }
    const Array a = cell(1, c + 1);
    x.kind = a.is(ClassId::Logical)                                                   ? Kind::Check
             : isArithmeticClass(a.classId()) && !a.is(ClassId::Char) && !a.isEmpty() ? Kind::Number
                                                                                      : Kind::Text;
  }
  static void setWidth(TableColumn& x, const Array& a) {
    if (!a.is(ClassId::Char) && !a.is(ClassId::String)) {
      x.width = a.numel() == 1 && isArithmeticClass(a.classId()) ? a.elementAs<double>(0) : -1;
      return;
    }
    const std::string s = internal::graphicsKey(a.text());
    if (!s.empty() && s.back() == 'x') x.weight = std::strtod(s.c_str(), nullptr);
  }

  Array m_data;
  std::vector<Array> m_columns;
  std::vector<std::string> m_formats;
};

}  // namespace ui

namespace internal {
inline void uiTableSize(const GraphicsObject& o, double& width, double& height) {
  const ui::TableView t(o);
  double line = 0;
  const auto widest = [&](double& w, const std::string& s) {
    double x = 0, y = 0;
    uiTextSize(o, s, x, y);
    w = std::max(w, x + 10);
    line = std::max(line, y + 4);
  };
  width = 0;
  for (const std::string& s : t.rowNames) widest(width, s);
  for (size_t c = 0; c < t.columns.size(); ++c) {
    double w = 0;
    widest(w, t.columns[c].name);
    if (t.columns[c].width >= 0)
      w = t.columns[c].width;
    else
      for (int r = 1; r <= std::min(t.rows, 100); ++r) widest(w, t.text(r, int(c) + 1));  // the first rows are enough
    width += w;
  }
  height = line * (t.rows + (t.namedColumns ? 1 : 0));
}
}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_UiTable_H
