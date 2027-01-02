// Eigenkleid: builtin object classes: table, dictionary, containers.Map and parallel.pool.Constant.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryObject_H
#define Eigenkleid_LibraryObject_H

#include "ArrayObject.h"

namespace Eigenkleid {
namespace internal {

// Named columns with the same number of rows; a value class. A timetable has a time for each row too.
template <typename Config>
struct TableObject : HandleObject {
  std::vector<std::string> names;
  std::vector<Array> columns;
  Eigen::Index nrows = 0;
  std::vector<std::string> rowNames;
  Array description = Array::chars(""), userData;
  std::vector<Array> units, descriptions;  // one for each variable, or none
  bool timed = false;
  Array times;
  std::string timeName = "Time";

  std::string className() const override { return timed ? "timetable" : "table"; }
  bool isA(const std::string& n) const override { return n == className() || n == "tabular"; }
  bool holdsArray() const override { return true; }
  Dims size() const override { return {nrows, Eigen::Index(columns.size())}; }
  std::vector<std::string> properties() const override { return names; }
  bool property(const std::string& name, Array& out) const override {
    for (size_t k = 0; k < names.size(); ++k)
      if (names[k] == name) {
        out = columns[k];
        return true;
      }
    if (timed && name == timeName) return out = times, true;
    if (name != "Properties") return false;
    auto texts = [](const std::vector<std::string>& v, bool column) {
      std::vector<Array> n;
      for (const std::string& s : v) n.push_back(Array::chars(s));
      if (n.empty()) return Array::make(ClassId::Cell, {0, 0}, std::move(n));
      const Eigen::Index k = Eigen::Index(n.size());
      return Array::make(ClassId::Cell, column ? Dims{k, 1} : Dims{1, k}, std::move(n));
    };
    auto cells = [](const std::vector<Array>& v) {
      return v.empty() ? Array::make(ClassId::Cell, {0, 0}, std::vector<Array>()) : Array::cellRow(v);
    };
    out = Array::structArray({1, 1}, {"Description", "UserData", "DimensionNames", "VariableNames",
                                      "VariableDescriptions", "VariableUnits", "VariableTypes", "RowNames"});
    out.mutableStruct().values = {description,
                                  userData,
                                  texts({timed ? timeName : "Row", "Variables"}, false),
                                  texts(names, false),
                                  cells(descriptions),
                                  cells(units),
                                  variableTypes(),
                                  texts(rowNames, true)};
    if (timed) {
      out.mutableStruct().fields.push_back("RowTimes");
      out.mutableStruct().values.push_back(times);
    }
    return true;
  }
  // The class of each variable, as a row of strings.
  Array variableTypes() const {
    std::vector<std::string> v;
    for (const Array& c : columns) v.push_back(c.className());
    return Array::make(ClassId::String, {1, Eigen::Index(v.size())}, std::move(v));
  }
  void setTimes(Array t) {
    if (t.numel() != nrows)
      raise("The timetable needs one time for each row", "Eigenkleid:timetable:IncorrectNumberOfRowTimes");
    t.reshape({nrows, 1});
    times = std::move(t);
    timed = true;
  }
  static std::vector<std::string> textList(const Array& a, const char* what) {
    return a.isEmpty() ? std::vector<std::string>() : Lib<Config>::cellStrings(a, what);
  }
  void setRowNames(std::vector<std::string> n) {
    if (!n.empty() && Eigen::Index(n.size()) != nrows)
      raise("The number of row names must match the number of rows", "Eigenkleid:table:IncorrectNumberOfRowNames");
    auto sorted = n;
    std::sort(sorted.begin(), sorted.end());
    if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end())
      raise("The row names must be unique", "Eigenkleid:table:DuplicateRowNames");
    rowNames = std::move(n);
  }
  // Takes the changed fields of T.Properties.
  void setProperties(const Array& v) {
    if (!v.is(ClassId::Struct) || v.numel() != 1)
      raise("The table properties must be a scalar structure", "Eigenkleid:table:InvalidPropertiesAssignment");
    const StructData& d = v.structData();
    for (size_t k = 0; k < d.fields.size(); ++k) {
      const std::string& f = d.fields[k];
      const Array& x = d.values[k];
      if (f == "VariableNames") {
        std::vector<std::string> n = textList(x, "Variable name");
        auto sorted = n;
        std::sort(sorted.begin(), sorted.end());
        if (n.size() != names.size() || std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end())
          raise("The table needs one unique name for each variable", "Eigenkleid:table:IncorrectNumberOfVarNames");
        names = std::move(n);
      } else if (f == "RowNames") {
        setRowNames(textList(x, "Row name"));
      } else if (f == "VariableUnits" || f == "VariableDescriptions") {
        std::vector<Array> n;
        for (const std::string& s : textList(x, "Variable property")) n.push_back(Array::chars(s));
        if (!n.empty() && n.size() != names.size())
          raise("The table needs one value for each variable", "Eigenkleid:table:IncorrectNumberOfVarProperties");
        (f == "VariableUnits" ? units : descriptions) = std::move(n);
      } else if (f == "VariableTypes") {
        if (textList(x, "Variable type") != textList(variableTypes(), "Variable type"))
          raise("VariableTypes cannot be set; convert the variables instead", "Eigenkleid:table:VariableTypes");
      } else if (f == "Description") {
        description = x;
      } else if (f == "UserData") {
        userData = x;
      } else if (f == "RowTimes" && timed) {
        setTimes(x);
      } else if (f == "DimensionNames") {
        if (const std::vector<std::string> n = textList(x, "Dimension name"); timed && !n.empty()) timeName = n[0];
      } else {
        raise("Unknown table property '" + f + "'", "Eigenkleid:table:UnknownProperty");
      }
    }
  }
  // A timetable in a MAT-file, with the layout of the test files of matio (foreverallama, BSD-3); restoredTimetable
  // reads it. Tables have another layout, which ObjectWriter makes.
  bool saved(HandleObject::Parts& out) const override {
    if (!timed) return false;
    const auto structure = [](const std::vector<std::pair<std::string, Array>>& parts) {
      std::vector<std::string> fields;
      std::vector<Array> v;
      for (const auto& p : parts) fields.push_back(p.first), v.push_back(p.second);
      Array s = Array::structArray({1, 1}, fields);
      s.mutableStruct().values = std::move(v);
      return s;
    };
    const auto cells = [](std::vector<Array> v) {
      return v.empty() ? Array::make(ClassId::Cell, {0, 0}, std::move(v)) : Array::cellRow(std::move(v));
    };
    std::vector<Array> n;
    for (const std::string& s : names) n.push_back(Array::chars(s));
    const Array none = structure({}), no = Array::logical(false), nothing = cells({});
    out = {{"any",
            structure(
                {{"CustomProps", none},
                 {"VariableCustomProps", none},
                 {"versionSavedFrom", Array::scalar(5.0)},
                 {"minCompatibleVersion", Array::scalar(2.0)},
                 {"incompatibilityMsg", Array::chars("")},
                 {"arrayProps",
                  structure({{"Description", description}, {"UserData", userData}, {"TableCustomProperties", none}})},
                 {"data", cells(columns)},
                 {"numDims", Array::scalar(2.0)},
                 {"useVarNamesOrig", no},
                 {"useDimNamesOrig", no},
                 {"dimNames", cells({Array::chars(timeName), Array::chars("Variables")})},
                 {"dimNamesOrig", nothing},
                 {"varNames", cells(std::move(n))},
                 {"varNamesOrig", nothing},
                 {"numRows", Array::scalar(double(nrows))},
                 {"numVars", Array::scalar(double(columns.size()))},
                 {"varDescriptions", cells(descriptions)},
                 {"varUnits", cells(units)},
                 {"rowTimes", times},
                 {"varContinuity", nothing}})}};
    return true;
  }
  bool nameAt(size_t k, std::string& name) const override { return k < names.size() && (name = names[k], true); }
  bool named(size_t dim, const Array& key, Array& positions) const override {
    if (timed && dim == 0 && key.is(ClassId::Object) && times.is(ClassId::Object) &&
        key.className() == times.className()) {  // the rows with one of these times
      const auto element = [](const Array& a, Eigen::Index k) {
        Subscript s;
        s.idx = {k};
        s.shape = {1, 1};
        return Indexing<Config>::index(a, {s});
      };
      std::vector<double> at;
      for (Eigen::Index k = 0; k < key.numel(); ++k)
        for (Eigen::Index j = 0; j < nrows; ++j)
          if (Lib<Config>::equalValues(element(key, k), element(times, j), false))
            at.push_back(double(j) + double(Config::indexBase));
      const Eigen::Index n = Eigen::Index(at.size());
      positions = Array::make(ClassId::Double, {n, 1}, std::move(at));
      return true;
    }
    if (dim > 1 || !(key.is(ClassId::Char) || key.is(ClassId::String) || key.is(ClassId::Cell))) return false;
    if (Lib<Config>::isText(key) && key.text() == ":") return false;
    const std::vector<std::string>& all = dim == 0 ? rowNames : names;
    std::vector<double> at;
    for (const std::string& s : Lib<Config>::cellStrings(key, "Name")) {
      auto it = std::find(all.begin(), all.end(), s);
      if (it == all.end())
        raise("Unrecognized " + std::string(dim == 0 ? "row" : "variable") + " name '" + s + "'",
              dim == 0 ? "Eigenkleid:table:UnrecognizedRowName" : "Eigenkleid:table:UnrecognizedVarName");
      at.push_back(double(it - all.begin()) + double(Config::indexBase));
    }
    const Eigen::Index n = Eigen::Index(at.size());
    positions = Array::make(ClassId::Double, {1, n}, std::move(at));
    return true;
  }
  bool compared(Array& out) const override {
    Array p;
    property("Properties", p);
    std::vector<Array> v = columns;
    v.push_back(p);
    out = Array::cellRow(std::move(v));
    return true;
  }
  bool contents(Array& out) const override {
    out = columns.empty() ? Array::zeros(ClassId::Double, {nrows, 0}) : Ops<Config>::cat(2, columns);
    return true;
  }
  void add(const std::string& name, const Array& v) {
    if (!columns.empty() && v.rows() != nrows)
      raise("All table variables must have the same number of rows", "Eigenkleid:table:UnequalVarLengths");
    if (std::find(names.begin(), names.end(), name) != names.end())
      raise("Duplicate table variable name '" + name + "'", "Eigenkleid:table:DuplicateVarNames");
    nrows = v.rows();
    names.push_back(name);
    columns.push_back(v);
  }
  Ptr ported(const std::function<Array(const Array&)>& f) const override {
    auto t = std::make_shared<TableObject>(*this);
    for (Array& c : t->columns) c = f(c);
    t->userData = f(userData);
    if (timed) t->times = f(times);
    return t;
  }
  // A new variable is a column with one value for each row; those that are not set are 0, [] or "".
  Array startedProperty(const Array& given, bool list) const override {
    Array v = given;
    if (list && v.ndims() == 2 && v.rows() == 1 && v.cols() > 1) v.reshape({v.cols(), 1});
    if (v.ndims() != 2 || v.rows() == 0 || v.rows() >= nrows) return v;
    const Dims d{nrows, v.cols()};
    const size_t n = size_t(nrows * v.cols());
    Array all;
    if (isArithmeticClass(v.classId()))
      all = Array::zeros(v.classId(), d);
    else if (v.is(ClassId::Cell))
      all = Array::make(ClassId::Cell, d, std::vector<Array>(n));
    else if (v.is(ClassId::String))
      all = Array::make(ClassId::String, d, std::vector<std::string>(n));
    else
      return v;
    using X = Indexing<Config>;
    Subscript rows;
    for (Eigen::Index k = 0; k < v.rows(); ++k) rows.idx.push_back(k);
    rows.shape = {v.rows(), 1};
    X::assign(all, {rows, X::colon()}, v);
    return all;
  }
  ObjectPtr withProperty(const std::string& name, const Array& v) const override {
    auto t = std::make_shared<TableObject>(*this);
    if (name == "Properties") {
      t->setProperties(v);
      return t;
    }
    if (timed && name == timeName) {
      t->setTimes(v);
      return t;
    }
    if (v.is(ClassId::Double) && v.rows() == 0 && v.cols() == 0 && nrows > 0) {  // T.x = [] takes the variable away
      const auto at = std::find(names.begin(), names.end(), name);
      if (at == names.end()) raise("Unrecognized variable name '" + name + "'", "Eigenkleid:table:UnrecognizedVarName");
      t->removeColumns({size_t(at - names.begin())});
      return t;
    }
    for (size_t k = 0; k < names.size(); ++k)
      if (names[k] == name) {
        if (v.rows() != nrows)
          raise("The assigned variable must have the same number of rows as the table",
                "Eigenkleid:table:RowDimensionMismatch");
        t->columns[k] = v;
        return t;
      }
    t->add(name, v);
    if (!t->units.empty()) t->units.push_back(Array::chars(""));
    if (!t->descriptions.empty()) t->descriptions.push_back(Array::chars(""));
    return t;
  }
  ObjectPtr select(const std::vector<Subscript>& s) const override {
    if (s.size() != 2) raise("A table needs a row and a column subscript", "Eigenkleid:table:NDSubscript");
    auto t = std::make_shared<TableObject>();
    for (Eigen::Index k = 0; k < s[1].count(Eigen::Index(columns.size())); ++k) {
      Eigen::Index c = s[1].at(k);
      if (c < 0 || c >= Eigen::Index(columns.size()))
        raise("Table column index out of range", "Eigenkleid:table:VarIndexOutOfRange");
      const Array& x = columns[size_t(c)];
      std::vector<Subscript> sub{s[0]};
      for (int d = 1; d < std::max(x.ndims(), 2); ++d) sub.push_back(Indexing<Config>::colon());
      Array v = Indexing<Config>::index(x, sub);
      t->nrows = v.rows();
      t->add(names[size_t(c)], v);
      if (!units.empty()) t->units.push_back(units[size_t(c)]);
      if (!descriptions.empty()) t->descriptions.push_back(descriptions[size_t(c)]);
    }
    if (columns.empty()) t->nrows = s[0].count(nrows);
    if (timed) {
      t->setTimes(Indexing<Config>::index(times, rowsOf(s[0], times)));
      t->timeName = timeName;
    }
    for (Eigen::Index k = 0; !rowNames.empty() && k < s[0].count(nrows); ++k)
      t->rowNames.push_back(rowNames[size_t(s[0].at(k))]);
    t->description = description;
    t->userData = userData;
    return t;
  }
  void removeColumns(const std::set<size_t>& gone) {
    const auto keep = [&](auto& v) {
      if (v.empty()) return;
      auto old = std::move(v);
      v.clear();
      for (size_t k = 0; k < old.size(); ++k)
        if (!gone.count(k)) v.push_back(old[k]);
    };
    keep(names), keep(columns), keep(units), keep(descriptions);
  }
  static std::vector<Subscript> rowsOf(const Subscript& rows, const Array& column) {
    std::vector<Subscript> s{rows};
    for (int d = 1; d < std::max(column.ndims(), 2); ++d) s.push_back(Indexing<Config>::colon());
    return s;
  }
  std::vector<size_t> columnsOf(const std::vector<Subscript>& s) const {
    if (s.size() != 2) raise("A table needs a row and a column subscript", "Eigenkleid:table:NDSubscript");
    std::vector<size_t> v;
    for (Eigen::Index k = 0; k < s[1].count(Eigen::Index(columns.size())); ++k) {
      const Eigen::Index c = s[1].at(k);
      if (c < 0 || c >= Eigen::Index(columns.size()))
        raise("Table column index out of range", "Eigenkleid:table:VarIndexOutOfRange");
      v.push_back(size_t(c));
    }
    return v;
  }
  // Sets the rows of some variables to the parts that part(k) gives. New rows of the other variables have no values:
  // zeros, empty cells and texts, or missing elements.
  template <typename Part>
  std::shared_ptr<TableObject> withRows(const Subscript& rows, const std::vector<size_t>& which, Part part) const {
    using X = Indexing<Config>;
    auto t = std::make_shared<TableObject>(*this);
    const Eigen::Index n = std::max(nrows, rows.extent(nrows));
    for (size_t k = 0; k < which.size(); ++k) {
      Array& c = t->columns[which[k]];
      X::assign(c, rowsOf(rows, c), part(k, c));
    }
    const auto grow = [n](Array& c) {
      if (c.rows() == n) return;
      Dims d = c.dims();
      if (const auto* o = dynamic_cast<const ArrayObject<Config>*>(arrayObject(c))) {
        d[0] = n - c.rows();
        c = Ops<Config>::cat(1, {c, Array::object(o->like(d))});
      } else {
        d[0] = n;
        X::resize(c, d);
      }
    };
    for (Array& c : t->columns) grow(c);
    if (timed && n > nrows)
      raise("New rows of a timetable need times: concatenate it with another timetable",
            "Eigenkleid:timetable:NoRowTimes");
    t->nrows = n;
    for (Eigen::Index k = Eigen::Index(rowNames.size()); !rowNames.empty() && k < n; ++k)
      t->rowNames.push_back("Row" + std::to_string(k + 1));
    return t;
  }
  // T(rows, variables) = a table or a cell array with one cell for each element.
  Ptr assigned(const std::vector<Subscript>& s, const Array& rhs) const override {
    using X = Indexing<Config>;
    const std::vector<size_t> which = columnsOf(s);
    if (const auto* from = dynamic_cast<const TableObject*>(arrayObject(rhs))) {
      if (from->columns.size() != which.size())
        raise("The numbers of variables on both sides must match", "Eigenkleid:table:NumVarsMismatch");
      return withRows(s[0], which, [&](size_t k, const Array&) { return from->columns[k]; });
    }
    if (!rhs.is(ClassId::Cell) || rhs.ndims() > 2 || rhs.cols() != Eigen::Index(which.size()))
      raise("Rows of a table can be assigned from a table or from a cell array with one column for each variable",
            "Eigenkleid:table:InvalidRHS");
    return withRows(s[0], which, [&](size_t k, const Array& c) {
      Subscript one;
      one.idx = {Eigen::Index(k)};
      one.shape = {1, 1};
      const Array cells = X::index(rhs, {X::colon(), one});
      return c.is(ClassId::Cell) ? cells : Ops<Config>::cat(1, cells.template data<Array>());
    });
  }
  // T{rows, variables} = the values, with as many columns as the variables have together, or one value for all.
  Ptr assignedContents(const std::vector<Subscript>& s, const Array& rhs) const override {
    using X = Indexing<Config>;
    const std::vector<size_t> which = columnsOf(s);
    Eigen::Index width = 0, at = 0;
    for (size_t c : which) width += columns[c].cols();
    if (rhs.numel() != 1 && rhs.cols() != width)
      raise("The number of columns on the right side must match that of the variables", "Eigenkleid:table:InvalidRHS");
    return withRows(s[0], which, [&](size_t, const Array& c) {
      if (rhs.numel() == 1 || which.size() == 1) return rhs;
      Subscript some;
      for (Eigen::Index k = 0; k < c.cols(); ++k) some.idx.push_back(at++);
      some.shape = {1, c.cols()};
      return X::index(rhs, {X::colon(), some});
    });
  }
  Ptr erased(const std::vector<Subscript>& s) const override {
    const std::vector<size_t> which = columnsOf(s);
    auto t = std::make_shared<TableObject>(*this);
    if (s[0].all) {
      t->removeColumns(std::set<size_t>(which.begin(), which.end()));
      return t;
    }
    if (!s[1].all) raise("Only whole rows or whole variables can be deleted", "Eigenkleid:table:InvalidDeletion");
    std::set<Eigen::Index> gone;
    for (Eigen::Index k = 0; k < s[0].count(nrows); ++k) {
      if (s[0].at(k) >= nrows)
        raise("Row index is out of range for deletion", "Eigenkleid:index:outOfRangeForDeletion");
      gone.insert(s[0].at(k));
    }
    Subscript keep;
    for (Eigen::Index k = 0; k < nrows; ++k)
      if (!gone.count(k)) keep.idx.push_back(k);
    keep.shape = {Eigen::Index(keep.idx.size()), 1};
    return select({keep, s[1]});
  }
  bool unary(syntax::Op op, const Array&, Array& out) const override {
    if (op != syntax::Op::Minus && op != syntax::Op::Plus) return false;
    auto t = std::make_shared<TableObject>(*this);
    for (Array& c : t->columns) c = Ops<Config>::unary(op, c);
    out = Array::object(t);
    return true;
  }
  bool call(const std::string& name, std::vector<Array>& args, int nargout, const Caller& library,
            std::vector<Array>& out) const override {
    static const std::map<std::string, std::string> own = {
        {"unique", "el_tb_unique"}, {"sortrows", "el_tb_sortrows"}, {"ismissing", "el_tb_missing"}};
    if (args.empty() || arrayObject(args[0]) != this) return false;
    if (name == "uminus" || name == "uplus") {
      out = {Ops<Config>::unary(name == "uminus" ? syntax::Op::Minus : syntax::Op::Plus, args[0])};
      return true;
    }
    const auto it = own.find(name);
    if (it == own.end()) return false;
    if (timed && name != "sortrows") return false;
    out = library(timed ? "el_tt_sortrows" : it->second, args, nargout);
    return true;
  }
  // The names of the variables, a line below each one, and the rows.
  bool printed(const DisplayFormat& fmt, std::string& out) const override {
    out.clear();
    if (columns.empty()) return true;
    std::vector<std::vector<std::string>> text;
    std::vector<std::string> heads;
    if (!rowNames.empty()) text.push_back(rowNames), heads.push_back("");
    if (timed) text.push_back(rowTexts(times, fmt)), heads.push_back(timeName);
    for (size_t k = 0; k < columns.size(); ++k) text.push_back(rowTexts(columns[k], fmt)), heads.push_back(names[k]);
    std::vector<std::string> lines(size_t(nrows) + 2);
    for (size_t k = 0; k < text.size(); ++k) {
      size_t w = displayWidth(heads[k]);
      for (const std::string& s : text[k]) w = std::max(w, displayWidth(s));
      const auto add = [&](std::string& line, const std::string& s) {
        line += "    " + s + std::string(k + 1 < text.size() ? w - displayWidth(s) : 0, ' ');
      };
      add(lines[0], heads[k]);
      add(lines[1], std::string(heads[k].empty() ? 0 : w, '_'));
      for (size_t r = 0; r < text[k].size(); ++r) add(lines[r + 2], text[k][r]);
    }
    for (const std::string& s : lines) out += s + "\n";
    return true;
  }
  static size_t displayWidth(const std::string& s) { return utf8To16(s).size(); }
  // One text for each row of a variable.
  static std::vector<std::string> rowTexts(const Array& c, const DisplayFormat& fmt) {
    const size_t m = size_t(c.rows()), n = size_t(c.cols());
    std::vector<std::string> cells, out(m);
    if (m == 0) return out;
    if (c.is(ClassId::Char) && c.ndims() == 2) return Lib<Config>::textRows(c);
    if (c.isSparse()) return rowTexts(c.full(), fmt);
    if (arrayObject(c) && c.object()->texts(cells)) {
    } else if (c.is(ClassId::String)) {
      for (const std::string& s : c.template data<std::string>()) cells.push_back(quote(s, '"'));
    } else if (c.is(ClassId::Cell)) {
      for (const Array& x : c.template data<Array>()) cells.push_back(cellElementText(x, fmt));
    } else if (isArithmeticClass(c.classId())) {
      size_t w = 0;
      cells = numberTexts(c, fmt, w);
      // The numbers of one column end at the same place.
      for (size_t j = 0; j < n; ++j) {
        size_t most = 0;
        for (size_t i = 0; i < m; ++i) most = std::max(most, cells[i + j * m].size());
        for (size_t i = 0; i < m; ++i) cells[i + j * m] = padLeft(cells[i + j * m], most);
      }
    } else {
      cells.assign(m * n, "[1x1 " + c.className() + "]");
      if (cells.size() != m * n) return out;
    }
    for (size_t i = 0; i < m; ++i)
      for (size_t j = 0; j < n; ++j) out[i] += (j ? "    " : "") + cells[i + j * m];
    return out;
  }
  ObjectPtr concat(const std::vector<Array>& in, int dim) const override {
    auto t = std::make_shared<TableObject>();
    std::vector<const TableObject*> all;
    for (const Array& a : in) {
      if (!a.is(ClassId::Object) && a.isEmpty()) continue;
      const auto* none = dynamic_cast<const TableObject*>(arrayObject(a));
      if (none && none->columns.empty() && none->nrows == 0) continue;  // table()
      auto p = a.is(ClassId::Object) ? dynamic_cast<const TableObject*>(a.object().get()) : nullptr;
      if (!p) raise("Tables can only be concatenated with tables", "Eigenkleid:table:concat");
      all.push_back(p);
    }
    if (all.empty()) return t;
    if (dim != 1 && dim != 2) raise("Tables have two dimensions", "Eigenkleid:table:concat");
    if (std::any_of(all.begin(), all.end(), [&](const TableObject* p) { return p->timed != all[0]->timed; }))
      raise("Tables and timetables cannot be concatenated", "Eigenkleid:table:concat");
    if (dim == 2) {
      if (all[0]->timed) {
        t->nrows = all[0]->nrows;
        t->setTimes(all[0]->times);
        t->timeName = all[0]->timeName;
      }
      for (const TableObject* p : all) {
        if (p->timed && !Lib<Config>::equalValues(p->times, all[0]->times, true))
          raise("Timetables next to each other must have the same times",
                "Eigenkleid:timetable:horzcat:UnequalRowTimes");
        for (size_t k = 0; k < p->names.size(); ++k) t->add(p->names[k], p->columns[k]);
        if (t->rowNames.empty()) t->rowNames = p->rowNames;
      }
      return t;
    }
    for (const std::string& n : all[0]->names) {
      std::vector<Array> parts;
      for (const TableObject* p : all) {
        Array v;
        if (p->names.size() != all[0]->names.size() || !p->property(n, v))
          raise("Tables to be stacked must have the same variable names", "Eigenkleid:table:vertcat:UnequalVarNames");
        parts.push_back(v);
      }
      t->add(n, Ops<Config>::cat(1, parts));
    }
    if (all[0]->timed) {
      std::vector<Array> parts;
      for (const TableObject* p : all) parts.push_back(p->times);
      if (t->columns.empty())
        for (const TableObject* p : all) t->nrows += p->nrows;
      t->setTimes(Ops<Config>::cat(1, parts));
      t->timeName = all[0]->timeName;
    }
    if (std::any_of(all.begin(), all.end(), [](const TableObject* p) { return !p->rowNames.empty(); })) {
      std::vector<std::string> rows;
      for (const TableObject* p : all)
        for (Eigen::Index k = 0; k < p->nrows; ++k)
          rows.push_back(p->rowNames.empty() ? "Row" + std::to_string(rows.size() + 1) : p->rowNames[size_t(k)]);
      t->setRowNames(rows);
    }
    return t;
  }
  void bytes(std::string& s) const override {
    for (size_t k = 0; k < names.size(); ++k) {
      s += names[k] + "\n";
      serialize(columns[k], s);
    }
    Array p;
    property("Properties", p);
    serialize(p, s);
  }
};

// dictionary, a value class, and containers.Map, a handle class with keys in sorted order.
template <typename Config>
struct DictionaryObject : HandleObject {
  using L = Lib<Config>;
  using O = Ops<Config>;
  bool map = false, charKeys = false;
  bool cellKeys = false;              // the keys of a dictionary came in a cell array, and keys() gives one
  std::string numberType = "double";  // the class of the keys of a map that are numbers
  std::string valueType = "any";
  std::map<std::string, size_t> index;  // key bytes to the position in keys and values
  std::vector<Array> keys, values;

  std::string className() const override { return map ? "containers.Map" : "dictionary"; }
  bool isA(const std::string& n) const override { return n == className() || (map && n == "handle"); }
  bool keyed() const override { return true; }
  // A map is one object, but its size is that of a column with its values.
  bool changingSize(Dims& d) const override {
    if (map) d = {Eigen::Index(keys.size()), 1};
    return map;
  }
  // One map with the keys of all; for a key that occurs again, the last value counts.
  ObjectPtr concat(const std::vector<Array>& in, int) const override {
    // With a cell array, the map is one of its elements.
    if (!map || std::any_of(in.begin(), in.end(), [](const Array& a) { return a.is(ClassId::Cell); })) return nullptr;
    const auto d = std::make_shared<DictionaryObject>();
    d->map = true;
    d->charKeys = charKeys;
    d->numberType = numberType;
    for (const Array& a : in) {
      const auto p =
          a.is(ClassId::Object) && !a.isEmpty() ? std::dynamic_pointer_cast<DictionaryObject>(a.object()) : nullptr;
      if (!p || !p->map)
        raise("containers.Map objects can only be concatenated with each other", "Eigenkleid:Containers:Map:concat");
      if (p->charKeys != charKeys)
        raise("containers.Map objects with keys of text and of numbers cannot be concatenated",
              "Eigenkleid:Containers:Map:concat");
      for (size_t k = 0; k < p->keys.size(); ++k) d->put(p->keys[k], p->values[k]);
    }
    d->charKeys = charKeys;
    d->valueType = d->typeOfValues();
    return d;
  }
  // The value type that the values have together: "char" for texts, or the class of scalar numbers.
  std::string typeOfValues() const {
    const auto all = [&](auto f) { return !values.empty() && std::all_of(values.begin(), values.end(), f); };
    if (all([](const Array& v) { return v.is(ClassId::Char) && v.rows() <= 1; })) return "char";
    if (all([&](const Array& v) {
          return v.classId() == values[0].classId() && isArithmeticClass(v.classId()) && !v.is(ClassId::Char) &&
                 v.numel() == 1;
        }))
      return values[0].className();
    return "any";
  }
  static bool isNumberType(const std::string& t) {
    static const std::set<std::string> types = {"double", "single", "int32", "uint32", "int64", "uint64"};
    return types.count(t) > 0;
  }
  std::vector<std::string> properties() const override {
    return map ? std::vector<std::string>{"Count", "KeyType", "ValueType"} : std::vector<std::string>{};
  }
  bool property(const std::string& name, Array& out) const override {
    if (!map) return false;
    if (name == "Count") {
      out = Array::scalar(double(keys.size()));
      if constexpr (Config::integers) out = O::convert(out, ClassId::UInt64);
      return true;
    }
    if (name == "KeyType") {
      out = Array::chars(charKeys ? "char" : numberType);
      return true;
    }
    if (name == "ValueType") {
      out = Array::chars(valueType);
      return true;
    }
    return false;
  }
  Ptr ported(const std::function<Array(const Array&)>& f) const override {
    auto d = std::make_shared<DictionaryObject>(*this);
    d->remap(f);
    return d;
  }
  Ptr portedShell() const override { return map ? std::make_shared<DictionaryObject>(*this) : nullptr; }
  void remap(const std::function<Array(const Array&)>& f) override {
    for (Array& v : values) v = f(v);
  }
  void unlink() override {
    for (Array& v : values)
      if (refersToObjects(v)) v = Array();
  }
  static Array normalKey(const Array& k) {
    if (k.is(ClassId::Char)) return Array::string(k.text());
    if (!isArithmeticClass(k.classId()) || k.is(ClassId::Double)) return k;
    const Array d = O::convert(k, ClassId::Double);
    return is64BitClass(k.classId()) && !L::equalValues(k, d, false) ? k : d;  // keeps what double cannot hold
  }
  // The single keys in an argument: elements of an array, or of a cell array of text.
  static std::vector<Array> split(const Array& k) {
    if (k.is(ClassId::Char)) return {normalKey(k)};
    std::vector<Array> out;
    for (Eigen::Index i = 0; i < k.numel(); ++i) {
      Subscript s;
      s.idx = {i};
      s.shape = {1, 1};
      Array e = Indexing<Config>::index(k, {s});
      if (e.is(ClassId::Cell)) e = e.data<Array>()[0];
      out.push_back(normalKey(e));
    }
    return out;
  }
  static std::string name(const Array& k) {
    std::string s;
    serialize(k, s);
    return s;
  }
  // A map with integer keys rounds a key.
  Array rounded(const Array& k) const {
    if (!map || !k.is(ClassId::Double) || (numberType != "int32" && numberType != "uint32")) return k;
    return O::convert(numbered(k), ClassId::Double);
  }
  const Array* find(const Array& key) const {
    auto it = index.find(name(rounded(key)));
    return it == index.end() ? nullptr : &values[it->second];
  }
  void put(const Array& key, const Array& v) {
    pollInterrupt();
    if (keys.empty()) charKeys = key.is(ClassId::String);
    const Array k = rounded(key);
    auto it = index.emplace(name(k), keys.size());
    if (it.second) {
      keys.push_back(k);
      values.push_back(v);
    } else {
      values[it.first->second] = v;
    }
  }
  void erase(const Array& key) {
    auto it = index.find(name(rounded(key)));
    if (it == index.end()) raise("Key not found", "Eigenkleid:dictionary:ScalarKeyNotFound");
    size_t at = it->second;
    index.erase(it);
    keys.erase(keys.begin() + std::ptrdiff_t(at));
    values.erase(values.begin() + std::ptrdiff_t(at));
    for (auto& p : index)
      if (p.second > at) --p.second;
  }
  // Values for the keys in k, in the shape of k.
  Array lookup(const Array& k, const Array* fallback) const {
    std::vector<Array> found;
    for (const Array& e : split(k)) {
      const Array* v = find(e);
      if (!v) v = fallback;
      if (!v) raise("Key not found", "Eigenkleid:dictionary:ScalarKeyNotFound");
      found.push_back(*v);
    }
    if (map || found.size() == 1) return found.empty() ? Array() : found[0];
    Array r = O::cat(1, found);
    if (r.numel() == k.numel()) r.reshape(k.dims());
    return r;
  }
  Array lookup(const Array& k) const override { return lookup(k, nullptr); }
  ObjectPtr withElement(const Array& k, const Array& v, const ObjectPtr& self) const override {
    auto d = map ? std::static_pointer_cast<DictionaryObject>(self) : std::make_shared<DictionaryObject>(*this);
    d->putAll(k, map ? d->valued(v) : v);
    return d;
  }
  void putAll(const Array& k, const Array& v) {
    std::vector<Array> ks = split(k);
    if (!map && keys.empty()) cellKeys = k.is(ClassId::Cell);
    if (ks.size() == 1) return put(ks[0], v.is(ClassId::Char) && !map ? Array::string(v.text()) : v);
    if (v.numel() != 1 && v.numel() != Eigen::Index(ks.size()))
      raise("The number of keys and values must match", "Eigenkleid:dictionary:KeyValueCount");
    for (size_t i = 0; i < ks.size(); ++i) {
      Subscript s;
      s.idx = {v.numel() == 1 ? 0 : Eigen::Index(i)};
      s.shape = {1, 1};
      Array e = Indexing<Config>::index(v, {s});
      put(ks[i], map && e.is(ClassId::Cell) ? e.data<Array>()[0] : e);
    }
  }
  // A key of a map with the class of its keys.
  Array numbered(const Array& k) const {
    ClassId c;
    return !k.is(ClassId::Double) || numberType == "double" || !L::classFromName(numberType, c) ? k : O::convert(k, c);
  }
  // A value for a map: a number gets the class of the value type, and a value of another kind is an error.
  Array valued(const Array& v) const {
    ClassId c;
    if (valueType == "any" || !L::classFromName(valueType, c)) return v;
    const bool fits = valueType == "char" ? v.is(ClassId::Char) && v.rows() <= 1
                                          : isArithmeticClass(v.classId()) && !v.is(ClassId::Char) && v.numel() == 1;
    if (!fits)
      raise("containers.Map: the value must have the type '" + valueType + "' of the map",
            "Eigenkleid:Containers:Map:invalidValue");
    return v.classId() == c ? v : O::convert(v, c);
  }
  // Positions in the order of keys(): sorted for a map, else the order of insertion.
  std::vector<size_t> order() const {
    std::vector<size_t> o(keys.size());
    std::iota(o.begin(), o.end(), size_t(0));
    if (map)
      std::sort(o.begin(), o.end(), [&](size_t a, size_t b) {
        if (keys[a].is(ClassId::String)) return keys[a].text() < keys[b].text();
        return O::isTrue(O::compare(syntax::Op::Lt, keys[a], keys[b]));
      });
    return o;
  }
  Array list(bool wantKeys) const {
    std::vector<Array> v;
    for (size_t k : order()) v.push_back(wantKeys ? keys[k] : values[k]);
    if (map) {
      if (wantKeys)
        for (Array& k : v) k = k.is(ClassId::String) ? Array::chars(k.text()) : numbered(k);
      return Array::cellRow(std::move(v));
    }
    if (wantKeys && cellKeys) {
      for (Array& k : v)
        if (k.is(ClassId::String)) k = Array::chars(k.text());
      const Eigen::Index n = Eigen::Index(v.size());
      return Array::make(ClassId::Cell, {n, 1}, std::move(v));
    }
    if (v.empty()) return Array::zeros(ClassId::Double, {0, 1});
    return O::cat(1, v);
  }
  void bytes(std::string& s) const override {
    // A map can refer to itself.
    static thread_local std::set<const DictionaryObject*> active;
    if (!active.insert(this).second) return;
    if (cellKeys) s += "cell";
    for (const auto& p : index) {
      s += p.first;
      serialize(values[p.second], s);
    }
    active.erase(this);
  }
};

struct StreamObject : HandleObject {
  std::string type;
  double seed = 0, substream = 1;
  rnd::Twister own;
  rnd::Twister* shared = nullptr;  // of the global stream: the generator of rand
  rnd::Twister& generator() { return shared ? *shared : own; }
  const rnd::Twister& generator() const { return shared ? *shared : own; }
  void restart() {
    if (substream == 1 && seed >= 0 && seed < 4294967296.0) return generator().seed(uint32_t(seed));
    std::seed_seq s{uint32_t(seed), uint32_t(seed / 4294967296.0), uint32_t(substream)};
    generator().seed(s);
  }
  std::string className() const override { return "RandStream"; }
  Ptr ported(const std::function<Array(const Array&)>&) const override { return std::make_shared<StreamObject>(*this); }
  std::vector<std::string> properties() const override { return {"Type", "Seed", "Substream", "State"}; }
  bool property(const std::string& name, Array& out) const override {
    if (name == "Type") {
      out = Array::chars(type);
    } else if (name == "Seed" || name == "Substream") {
      out = Array::scalar(name == "Seed" ? seed : substream);
    } else if (name == "State") {
      std::vector<uint32_t> s = generator().state();
      out = Array::make(ClassId::UInt32, {Eigen::Index(s.size()), 1}, std::move(s));
    } else {
      return false;
    }
    return true;
  }
  // The state is 624 words and the position in them.
  Ptr withProperty(const std::string& name, const Array& v) const override {
    if (name != "Substream" && name != "State") return nullptr;
    auto r = std::const_pointer_cast<HandleObject>(shared_from_this());
    auto& self = static_cast<StreamObject&>(*r);
    if (name == "Substream") {
      const double x = v.numel() == 1 ? v.scalarDouble() : 0;
      if (!(x >= 1 && x == std::floor(x) && x < 4294967296.0))
        raise("The substream must be a positive integer", "Eigenkleid:RandStream:badSubstream");
      self.substream = x;
      self.restart();
      return r;
    }
    if (!isArithmeticClass(v.classId()) || v.isComplex() || !self.generator().restore(v.convertedTo<double>()))
      raise("The state must have 624 integers from 0 to 2^32 - 1 and a position from 0 to 624",
            "Eigenkleid:RandStream:badState");
    return r;
  }
};

struct ConstantObject : HandleObject {
  Array value;
  std::string className() const override { return "parallel.pool.Constant"; }
  Ptr ported(const std::function<Array(const Array&)>& f) const override {
    auto c = std::make_shared<ConstantObject>();
    c->value = f(value);
    return c;
  }
  std::vector<std::string> properties() const override { return {"Value"}; }
  bool property(const std::string& name, Array& out) const override {
    if (name != "Value") return false;
    out = value;
    return true;
  }
};

template <typename Config>
void Lib<Config>::registerObject(In& in) {
  using Table = TableObject<Config>;
  using Dict = DictionaryObject<Config>;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f), true); };
  static const auto dict = [](const Array& a) {
    auto d = a.is(ClassId::Object) ? std::dynamic_pointer_cast<Dict>(a.object()) : nullptr;
    if (!d) raise("The first argument must be a dictionary or a containers.Map", "Eigenkleid:dictionary:invalidType");
    return d;
  };
  def("table", [](In& in, Values& a, int) {
    size_t n = a.size();
    std::vector<std::string> names, rows;
    bool named = false;
    const auto option = [&] { return n >= 2 && isText(a[n - 2]) ? lower(a[n - 2].text()) : std::string(); };
    for (std::string o; (o = option()) == "variablenames" || o == "rownames";) {
      if (o == "rownames") {
        rows = Table::textList(a[n - 1], "Row name");
      } else {
        names = cellStrings(a[n - 1], "Variable name");
        named = true;
      }
      n -= 2;
    }
    if (named && names.size() != n)
      raise("The number of variable names must match the number of variables",
            "Eigenkleid:table:IncorrectNumberOfVarNames");
    auto t = std::make_shared<Table>();
    // Without names, an argument that is a variable gives its name.
    for (size_t k = 0; k < n && !named; ++k) {
      const std::string name = in.builtinArgumentName(k);
      names.push_back(name.empty() ? "Var" + std::to_string(k + 1) : name);
    }
    for (size_t k = 0; k < n; ++k) t->add(names[k], a[k]);
    if (!rows.empty()) t->setRowNames(rows);
    return one(Array::object(t));
  });
  def("istable", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(a[0].className() == "table"));
  });
  def("istimetable", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(a[0].className() == "timetable"));
  });
  def("istabular", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(a[0].className() == "table" || a[0].className() == "timetable"));
  });
  // The table with times for its rows, or without them when there is only one input.
  def("el_settimes", [](In&, Values& a, int) {
    nargs(a, 1, 3);
    const auto* from = dynamic_cast<const Table*>(arrayObject(a[0]));
    if (!from) raise("timetable: a table is needed", "Eigenkleid:timetable:badInput");
    auto t = std::make_shared<Table>(*from);
    t->timed = false;
    t->times = Array();
    if (a.size() > 1) {
      if (t->columns.empty()) t->nrows = a[1].numel();
      t->setTimes(a[1]);
      if (a.size() > 2) t->timeName = text(a[2], "Name");
      if (std::find(t->names.begin(), t->names.end(), t->timeName) != t->names.end())
        raise("The times and a variable have the same name", "Eigenkleid:timetable:DuplicateVarNames");
    }
    return one(Array::object(t));
  });
  def("dictionary", [](In&, Values& a, int) {
    if (a.size() % 2) raise("dictionary: keys and values must come in pairs", "Eigenkleid:dictionary:MustBePairs");
    auto d = std::make_shared<Dict>();
    for (size_t k = 0; k < a.size(); k += 2) d->putAll(a[k], a[k + 1]);
    return one(Array::object(d));
  });
  def("containers.Map", [](In& in, Values& a, int) {
    auto d = std::make_shared<Dict>();
    in.watch(d);
    d->map = d->charKeys = true;
    size_t k = 0;
    auto bad = [](const char* why) {
      raise(std::string("containers.Map: ") + why, "Eigenkleid:Containers:Map:invalidInput");
    };
    static const std::set<std::string> options = {"KeyType", "ValueType", "UniformValues"};
    if (a.size() >= 2 && !(isText(a[0]) && options.count(a[0].text()))) {
      if (a[0].is(ClassId::String) && a[0].numel() > 1)  // one key in each element
        a[0] = cellOfStrings(a[0].data<std::string>(), a[0].dims());
      // Keys of one class keep it; keys of several classes, and of small integers, are doubles.
      std::set<std::string> classes;
      if (a[0].is(ClassId::Cell))
        for (const Array& x : a[0].data<Array>()) classes.insert(x.className());
      else
        classes.insert(a[0].className());
      if (classes.size() == 1 && Dict::isNumberType(*classes.begin())) d->numberType = *classes.begin();
      if (a[0].isEmpty() && !isText(a[0])) bad("the keys must not be empty");
      // An array of numbers has one key in each element, and an array of values one value.
      if (isArithmeticClass(a[0].classId()) && !a[0].is(ClassId::Char) && a[0].numel() > 1) {
        const auto cells = [](const Array& x) {
          std::vector<Array> v;
          for (Eigen::Index j = 0; j < x.numel(); ++j) v.push_back(X::gather(x, std::vector<Eigen::Index>{j}, {1, 1}));
          return Array::cellRow(std::move(v));
        };
        a[0] = cells(a[0].full());
        if (!a[1].is(ClassId::Cell) && a[1].numel() == a[0].numel()) a[1] = cells(a[1]);
      }
      if (a[0].is(ClassId::Cell))
        for (const Array& x : a[0].data<Array>())
          if (!isText(x) && !(isArithmeticClass(x.classId()) && x.numel() == 1 && !x.isComplex()))
            bad("each key must be text or a real number");
      if (a[0].is(ClassId::Cell)) {
        if (a[0].numel() == 1 && !a[1].is(ClassId::Cell))
          d->put(Dict::split(a[0])[0], a[1]);
        else
          d->putAll(a[0], a[1]);
        if (a[0].numel() == 1 && a[1].is(ClassId::Cell) && a[1].numel() == 1)
          d->put(Dict::split(a[0])[0], a[1].data<Array>()[0]);
      } else if (!isText(a[0]) && a[1].is(ClassId::Cell) && a[1].numel() > 1) {
        bad("the number of keys and values must match");
      } else {  // for one text as the key, a cell array is the value
        d->put(Dict::normalKey(a[0]), a[1]);
      }
      k = 2;
    }
    if ((a.size() - k) % 2) bad("options must be given as name and value pairs");
    d->valueType = d->typeOfValues();  // the values given with the keys decide
    for (; k + 1 < a.size(); k += 2) {
      if (!isText(a[k]) || !options.count(a[k].text()))
        raise("containers.Map: invalid option", "Eigenkleid:Containers:Map:IncorrectOption");
      const Array& v = a[k + 1];
      ClassId c;
      if (a[k].text() == "UniformValues") {
        if (v.numel() != 1 || !isArithmeticClass(v.classId())) bad("UniformValues must be a logical scalar");
        if (O::isTrue(v)) {
          for (const Array& x : d->values)
            if (x.classId() != d->values[0].classId()) bad("the values must have one class");
        } else {
          d->valueType = "any";
        }
      } else {
        std::string t = text(v, "Type");
        if (!(t == "any" && a[k].text() == "ValueType") &&
            (!classFromName(t, c) || !(isArithmeticClass(c)) || (c == ClassId::Logical && a[k].text() == "KeyType")))
          bad("unknown key or value type");
        if (a[k].text() == "ValueType") d->valueType = t;
      }
      if (a[k].text() == "KeyType" && d->keys.empty()) {
        d->charKeys = text(v) == "char";
        if (Dict::isNumberType(text(v))) d->numberType = text(v);
      }
    }
    return one(Array::object(d));
  });
  def("isKey", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    auto d = dict(a[0]);
    std::vector<uint8_t> r;
    for (const Array& k : Dict::split(a[1])) r.push_back(d->find(k) != nullptr);
    return one(Array::make(ClassId::Logical, a[1].is(ClassId::Char) ? Dims{1, 1} : a[1].dims(), std::move(r)));
  });
  // A new map without entries; its size is always 0-by-1.
  def("containers.Map.empty", [](In& in, Values& a, int) {
    std::vector<double> d;
    for (const Array& x : a)
      for (double v : x.convertedTo<double>()) d.push_back(std::max(v, 0.0));
    if (d.size() == 1) d.push_back(d[0]);
    while (d.size() > 2 && d.back() == 1) d.pop_back();
    if (!d.empty() && std::find(d.begin(), d.end(), 0.0) == d.end())
      raise("containers.Map.empty: one of the sizes must be 0", "Eigenkleid:class:emptyMustBeZero");
    if (!d.empty() && d != std::vector<double>{0, 1})
      raise("containers.Map.empty: a map without entries has the size 0-by-1", "Eigenkleid:Containers:Map:emptySize");
    return in.callLibrary("containers.Map", {}, 1);
  });
  for (bool wantKeys : {true, false})
    def(wantKeys ? "keys" : "values", [wantKeys](In&, Values& a, int) {
      nargs(a, 1, 2);
      auto d = dict(a[0]);
      if (a.size() < 2) return one(d->list(wantKeys));
      std::vector<Array> v;
      for (const Array& k : Dict::split(a[1])) v.push_back(d->lookup(k));
      if (d->map && a[1].is(ClassId::Cell)) return one(Array::make(ClassId::Cell, a[1].dims(), std::move(v)));
      return one(d->map ? Array::cellRow(std::move(v)) : O::cat(1, v));
    });
  def("numEntries", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(number(double(dict(a[0])->keys.size())));
  });
  // [keyType, valueType] = types(d) for a dictionary, as strings.
  def("types", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    const auto d = dict(a[0]);
    if (d->map || d->keys.empty())
      raise("types: the argument must be a dictionary with entries", "Eigenkleid:dictionary:noTypes");
    return {Array::string(d->cellKeys ? "cell" : d->keys[0].className()), Array::string(d->values[0].className())};
  });
  def("lookup", [](In&, Values& a, int) {
    nargs(a, 2, 4);
    if (a.size() > 2 && (a.size() != 4 || lower(text(a[2], "Option")) != "fallbackvalue"))
      raise("lookup: the option must be FallbackValue", "Eigenkleid:dictionary:badOption");
    return one(dict(a[0])->lookup(a[1], a.size() == 4 ? &a[3] : nullptr));
  });
  def("insert", [](In&, Values& a, int) {
    nargs(a, 3, 3);
    return one(Array::object(dict(a[0])->withElement(a[1], a[2], a[0].object())));
  });
  def("remove", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    auto d = dict(a[0]);
    if (!d->map) d = std::make_shared<Dict>(*d);
    for (const Array& k : Dict::split(a[1])) d->erase(k);
    return one(Array::object(d));
  });
  // RandStream(type, 'Seed', s): an independent generator for rand(stream, ...); every type uses the same algorithm.
  def("RandStream", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    auto r = std::make_shared<StreamObject>();
    r->type = text(a[0], "Type");
    for (size_t k = 1; k + 1 < a.size(); k += 2)
      if (lower(text(a[k], "Option")) == "seed") r->seed = num(a[k + 1]);
    r->restart();
    return one(Array::object(r));
  });
  def("RandStream.create", *in.findBuiltin("RandStream"));
  // The global stream is an object that uses the generator of rand.
  auto global = std::make_shared<std::shared_ptr<StreamObject>>();
  const auto current = [global] {
    if (!*global) {
      *global = std::make_shared<StreamObject>();
      (*global)->type = "mt19937ar";
      (*global)->shared = &MathHelpers<Config>::rng();
    }
    return *global;
  };
  const auto stream = [](const Array& a) {
    auto s = a.is(ClassId::Object) && a.numel() == 1 ? std::dynamic_pointer_cast<StreamObject>(a.object()) : nullptr;
    if (!s) raise("The argument must be a RandStream", "Eigenkleid:RandStream:badInput");
    return s;
  };
  def("RandStream.getGlobalStream", [current](In&, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::object(current()));
  });
  def("RandStream.setGlobalStream", [current, global, stream](In&, Values& a, int) {
    nargs(a, 1, 1);
    const std::shared_ptr<StreamObject> old = current(), next = stream(a[0]);
    if (next != old) {
      old->own = *old->shared;
      old->shared = nullptr;
      next->shared = &MathHelpers<Config>::rng();
      *next->shared = next->own;
      *global = next;
    }
    return one(Array::object(old));
  });
  // reset(stream, seed) starts the stream again.
  def("reset", [stream](In&, Values& a, int) -> Values {
    nargs(a, 1, 2);
    const auto s = stream(a[0]);
    if (a.size() > 1) {
      const double seed = num(a[1], "Seed");
      if (!(seed >= 0 && seed == std::floor(seed) && seed < 4294967296.0))
        raise("The seed must be an integer from 0 to 2^32 - 1", "Eigenkleid:RandStream:badSeed");
      s->seed = seed;
    }
    s->substream = 1;
    s->restart();
    return {};
  });
  // With a stream as the first input, the function uses the generator of the stream.
  for (const char* name : {"rand", "randn", "randi", "randperm"}) {
    const typename In::Builtin plain = *in.findBuiltin(name);
    def(name, [plain](In& in, Values& a, int nargout) {
      auto r =
          !a.empty() && a[0].is(ClassId::Object) ? std::dynamic_pointer_cast<StreamObject>(a[0].object()) : nullptr;
      if (!r) return plain(in, a, nargout);
      a.erase(a.begin());
      struct Swap {
        rnd::Twister& stream;
        explicit Swap(rnd::Twister& g) : stream(g) { std::swap(stream, MathHelpers<Config>::rng()); }
        ~Swap() { std::swap(stream, MathHelpers<Config>::rng()); }
      } s(r->generator());
      return plain(in, a, nargout);
    });
  }
  // The value itself: there is one process.
  def("parallel.pool.Constant", [](In& in, Values& a, int) {
    nargs(a, 1, 2);
    auto c = std::make_shared<ConstantObject>();
    c->value = a[0].is(ClassId::FunctionHandle) ? in.callValue(a[0], {}, 1).at(0) : a[0];
    return one(Array::object(c));
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryObject_H
