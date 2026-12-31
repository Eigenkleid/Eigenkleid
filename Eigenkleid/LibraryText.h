// Eigenkleid: builtins for text: printing, formatting, conversion, comparison, search and regular expressions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryText_H
#define Eigenkleid_LibraryText_H

namespace Eigenkleid {
namespace internal {

template <typename Config>
void Lib<Config>::registerText(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  def("disp", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    in.print(in.displayBody(a[0]));
    return {};
  });
  def("display", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 2);
    in.print(in.display(a.size() > 1 ? text(a[1]) : std::string("ans"), a[0]));
    return {};
  });
  def("fprintf", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, size_t(-1));
    size_t k = 0;
    bool err = false;
    std::FILE* file = nullptr;
    if (!isText(a[0]) && a[0].numel() == 1 && isNumericClass(a[0].classId())) {
      double fid = num(a[0]);
      if (fid != 1 && fid != 2) {
        auto it = in.files().open.find(toInt(a[0]));
        if (it == in.files().open.end()) raise("Invalid file identifier", "Eigenkleid:FileIO:InvalidFid");
        file = it->second.f;
      }
      err = fid == 2;
      k = 1;
    }
    if (k >= a.size()) raise("A format must follow the file identifier", "Eigenkleid:fprintf:invalidInput");
    std::string s = format(text(a[k], "Format"), a, k + 1);
    if (file)
      std::fwrite(s.data(), 1, s.size(), file);
    else if (err)
      in.printError(s);
    else
      in.print(s);
    if (nargout > 0) return one(number(double(s.size())));
    return {};
  });
  // text = jsonencode(x, 'ConvertInfAndNaN', tf, 'PrettyPrint', tf). Vectors give one array and matrices nested ones;
  // the elements of cell and structure arrays come by columns. Dates are texts in the form of ISO 8601, durations and
  // categories are texts too, and missing ones are null.
  if constexpr (Config::containers) {
    def("jsonencode", [](In& in, Values& a, int) {
      nargs(a, 1, size_t(-1));
      if (a.size() % 2 == 0)
        raise("jsonencode: options must be given as name and value pairs", "Eigenkleid:jsonencode:badOption");
      bool convert = true, pretty = false;
      for (size_t k = 1; k < a.size(); k += 2) {
        const std::string name = lower(text(a[k], "The name of an option"));
        if (name != "convertinfandnan" && name != "prettyprint")
          raise("jsonencode: the option '" + name + "' is not known", "Eigenkleid:jsonencode:badOption");
        if (!a[k + 1].is(ClassId::Logical) || a[k + 1].numel() != 1)
          raise("jsonencode: the value of an option must be true or false", "Eigenkleid:jsonencode:badOption");
        (name == "prettyprint" ? pretty : convert) = O::isTrue(a[k + 1]);
      }
      std::string out;
      const auto unsupported = [](const std::string& what) {
        raise("jsonencode: " + what + " cannot be written as JSON", "Eigenkleid:jsonencode:unsupported");
      };
      // The fewest digits that give the same number again, without an exponent from 1e-6 to below 1e21.
      const auto real = [&](double x) {
        if (!std::isfinite(x)) {
          out += convert ? "null" : std::isnan(x) ? "NaN" : x > 0 ? "Infinity" : "-Infinity";
          return;
        }
        char buffer[40];
        if (x == std::floor(x) && std::abs(x) < 9223372036854775808.0) {
          std::snprintf(buffer, sizeof buffer, "%lld", static_cast<long long>(x));
          out += buffer;
          return;
        }
        int digits = 0;
        do std::snprintf(buffer, sizeof buffer, "%.*e", digits, x);
        while (std::strtod(buffer, nullptr) != x && ++digits < 17);
        std::string s = buffer;
        const size_t e = s.find('e');
        const int exponent = std::atoi(s.c_str() + e + 1);
        s.resize(e);
        if (s[0] == '-') {
          out += '-';
          s.erase(0, 1);
        }
        if (exponent < -6 || exponent > 20) {
          out += s + "e" + std::to_string(exponent);
          return;
        }
        s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return c < '0' || c > '9'; }), s.end());
        if (exponent < 0)
          s = "0." + std::string(size_t(-exponent - 1), '0') + s;
        else if (int(s.size()) <= exponent + 1)
          s.append(size_t(exponent + 1) - s.size(), '0');
        else
          s.insert(size_t(exponent + 1), 1, '.');
        out += s;
      };
      const auto quoted = [&](const std::string& s) {
        out += '"';
        for (const char c : s) {
          const char* const special = "\"\\\n\t\r\b\f";
          const char* const at = c ? std::strchr(special, c) : nullptr;
          if (at) {
            out += '\\';
            out += "\"\\ntrbf"[at - special];
          } else if (static_cast<unsigned char>(c) < 0x20) {
            char code[8];
            std::snprintf(code, sizeof code, "\\u%04X", unsigned(static_cast<unsigned char>(c)));
            out += code;
          } else {
            out += c;
          }
        }
        out += '"';
        checkText(out.size());
      };
      // n parts between two brackets; with 'PrettyPrint' each one has its own line.
      const auto list = [&](char open, Eigen::Index n, int depth, const std::function<void(Eigen::Index)>& part) {
        const auto line = [&](int d) {
          if (pretty) out += "\n" + std::string(size_t(2 * d), ' ');
        };
        out += open;
        for (Eigen::Index k = 0; k < n; ++k) {
          if (k > 0) out += ',';
          line(depth + 1);
          part(k);
        }
        if (n > 0) line(depth);
        out += open == '[' ? ']' : '}';
      };
      const auto member = [&](const std::string& name) {
        quoted(name);
        out += pretty ? ": " : ":";
      };
      // An array with the dimensions d: element(k) writes the element k.
      const auto nested = [&](const Dims& d, int depth, const std::function<void(Eigen::Index)>& element) {
        Eigen::Index n = 1, longest = 0;
        for (const Eigen::Index s : d) {
          n *= s;
          longest = std::max(longest, s);
        }
        if (n == longest || n == 0) return list('[', n, depth, element);
        const std::function<void(size_t, Eigen::Index, Eigen::Index, int)> level = [&](size_t k, Eigen::Index first,
                                                                                       Eigen::Index step, int depth) {
          if (k == d.size()) return element(first);
          list('[', d[k], depth, [&](Eigen::Index i) { level(k + 1, first + i * step, step * d[k], depth + 1); });
        };
        level(0, 0, 1, depth);
      };
      const std::function<void(const Array&, int)> value = [&](const Array& given, int depth) {
        if (depth > 200) unsupported("a value with more than 200 levels");
        if (given.is(ClassId::Object)) {
          const std::string cls = given.className();
          if (cls == "datetime" || cls == "duration" || cls == "calendarDuration" || cls == "categorical") {
            const Array texts = in.callLibrary("el_jsontexts", {given}, 1).at(0);
            const auto element = [&](Eigen::Index k) {
              const Array& t = texts.data<Array>()[size_t(k)];
              if (t.isEmpty())
                out += "null";
              else
                quoted(t.text());
            };
            return texts.numel() == 1 ? element(0) : nested(texts.dims(), depth, element);
          }
          if (cls != "containers.Map") unsupported("an object of the class " + cls);
          const Array names = in.callLibrary("keys", {given}, 1).at(0),
                      all = in.callLibrary("values", {given}, 1).at(0);
          return list('{', names.numel(), depth, [&](Eigen::Index k) {
            const Array& name = names.data<Array>()[size_t(k)];
            if (isText(name)) {
              member(name.text());
            } else {
              const size_t at = out.size();
              real(num(name));
              const std::string digits = out.substr(at);
              out.resize(at);
              member(digits);
            }
            value(all.data<Array>()[size_t(k)], depth + 1);
          });
        }
        const Array x = given.isSparse() ? given.full() : given;
        const Eigen::Index n = x.numel();
        if (x.is(ClassId::Cell))
          return list('[', n, depth, [&](Eigen::Index k) { value(x.data<Array>()[size_t(k)], depth + 1); });
        if (x.is(ClassId::Struct)) {
          const StructData& s = x.structData();
          const Eigen::Index fields = Eigen::Index(s.fields.size());
          const auto object = [&](Eigen::Index k, int level) {
            list('{', fields, level, [&](Eigen::Index f) {
              member(s.fields[size_t(f)]);
              value(s.values[size_t(k * fields + f)], level + 1);
            });
          };
          if (n == 1) return object(0, depth);
          return list('[', n, depth, [&](Eigen::Index k) { object(k, depth + 1); });
        }
        if (x.is(ClassId::Char)) {
          if (n == 0) return quoted("");
          if (x.dims().size() > 2) unsupported("text with more than two dimensions");
          if (x.rows() == 1) return quoted(x.text());
          return list('[', x.rows(), depth, [&](Eigen::Index r) {
            std::vector<char16_t> row;
            for (Eigen::Index c = 0; c < x.cols(); ++c) row.push_back(x.data<char16_t>()[size_t(r + c * x.rows())]);
            quoted(Array::make(ClassId::Char, {1, x.cols()}, std::move(row)).text());
          });
        }
        std::function<void(Eigen::Index)> element;
        if (x.is(ClassId::String)) {
          element = [&](Eigen::Index k) { quoted(x.data<std::string>()[size_t(k)]); };
        } else if (x.is(ClassId::Logical)) {
          element = [&](Eigen::Index k) { out += x.elementAs<double>(k) != 0 ? "true" : "false"; };
        } else if (!isArithmeticClass(x.classId())) {
          unsupported("a value of the class " + x.className());
        } else if (x.isComplex()) {
          unsupported("a complex number");
        } else if (x.is(ClassId::UInt64)) {
          element = [&](Eigen::Index k) { out += std::to_string(x.elementAs<uint64_t>(k)); };
        } else if (x.is(ClassId::Int64)) {
          element = [&](Eigen::Index k) { out += std::to_string(x.elementAs<int64_t>(k)); };
        } else {
          element = [&](Eigen::Index k) { real(x.elementAs<double>(k)); };
        }
        if (n == 1) return element(0);
        nested(x.dims(), depth, element);
      };
      value(a[0], 0);
      return one(Array::charRow(out));
    });
  }
  // jsondecode: objects give structs; arrays of numbers, of equal arrays or of equal objects give arrays.
  if constexpr (Config::containers) {
    def("jsondecode", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      std::string s = text(a[0], "Text");
      size_t p = 0;
      auto bad = [&]() {
        raise("jsondecode: syntax error at character " + std::to_string(p + 1), "Eigenkleid:json:syntax");
      };
      auto space = [&]() {
        while (p < s.size() && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
      };
      auto str = [&]() {
        std::string t;
        for (++p; p < s.size() && s[p] != '"'; ++p) {
          if (s[p] != '\\') {
            t += s[p];
            continue;
          }
          if (++p >= s.size()) break;
          switch (s[p]) {
            case 'n':
              t += '\n';
              break;
            case 't':
              t += '\t';
              break;
            case 'r':
              t += '\r';
              break;
            case 'b':
              t += '\b';
              break;
            case 'f':
              t += '\f';
              break;
            case 'u': {
              auto hex = [&](size_t at) { return char32_t(std::strtoul(s.substr(at, 4).c_str(), nullptr, 16)); };
              char32_t c = hex(p + 1);
              p += 4;
              if (c >= 0xD800 && c < 0xDC00 && s.compare(p + 1, 2, "\\u") == 0) {
                c = 0x10000 + ((c - 0xD800) << 10) + (hex(p + 3) - 0xDC00);
                p += 6;
              }
              appendUtf8(t, c);
              break;
            }
            default:
              t += s[p];
          }
        }
        if (p >= s.size()) bad();
        ++p;
        return t;
      };
      std::function<Array(int)> value = [&](int depth) -> Array {
        pollInterrupt();
        if (depth > 200) bad();
        space();
        if (p >= s.size()) bad();
        Array out;
        if (s[p] == '"') {
          out = Array::chars(str());
        } else if (s[p] == '{') {
          std::vector<std::string> fields;
          std::vector<Array> values;
          ++p;
          space();
          while (p < s.size() && s[p] != '}') {
            space();
            if (p >= s.size() || s[p] != '"') bad();
            std::string f = str();
            for (char& c : f)
              if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
            if (f.empty() || !std::isalpha(static_cast<unsigned char>(f[0]))) f = "x" + f;
            space();
            if (p >= s.size() || s[p] != ':') bad();
            ++p;
            Array v = value(depth + 1);
            fields.push_back(f);
            values.push_back(v);
            space();
            if (p < s.size() && s[p] == ',')
              ++p;
            else if (p >= s.size() || s[p] != '}')
              bad();
          }
          if (p >= s.size()) bad();
          ++p;
          out = Array::structArray({1, 1}, fields);
          out.mutableStruct().values = values;
        } else if (s[p] == '[') {
          std::vector<Array> v;
          std::vector<bool> null;
          ++p;
          space();
          while (p < s.size() && s[p] != ']') {
            space();
            null.push_back(s.compare(p, 4, "null") == 0);
            v.push_back(value(depth + 1));
            space();
            if (p < s.size() && s[p] == ',')
              ++p;
            else if (p >= s.size() || s[p] != ']')
              bad();
          }
          if (p >= s.size()) bad();
          ++p;
          bool same = !v.empty(), numeric = same, scalars = same;
          for (size_t k = 0; k < v.size(); ++k)
            if (null[k]) v[k] = number(std::numeric_limits<double>::quiet_NaN());
          for (const Array& x : v) {
            scalars = scalars && x.numel() == 1;
            same = same && x.classId() == v[0].classId() && x.dims() == v[0].dims();
            numeric = numeric && (x.is(ClassId::Double) || x.is(ClassId::Logical));
          }
          Eigen::Index n = Eigen::Index(v.size());
          if (same && numeric) {
            // Arrays of n equal arrays get n as the first dimension; a column counts as a vector.
            Dims d = v[0].dims();
            if (scalars)
              d = {1};
            else if (d.size() == 2 && d[1] == 1)
              d = {d[0]};
            size_t m = size_t(numelOf(d));
            std::vector<double> x(size_t(n) * m);
            for (size_t k = 0; k < v.size(); ++k) {
              std::vector<double> y = v[k].template convertedTo<double>();
              for (size_t j = 0; j < m; ++j) x[k + j * v.size()] = y[j];
            }
            Dims e{n};
            if (scalars)
              e.push_back(1);
            else
              e.insert(e.end(), d.begin(), d.end());
            bool logical = v[0].is(ClassId::Logical);
            out = Array::make(ClassId::Double, e, std::move(x));
            if (logical) out = O::convert(out, ClassId::Logical);
          } else if (same && v[0].is(ClassId::Struct) && scalars &&
                     std::all_of(v.begin(), v.end(),
                                 [&](const Array& x) { return x.structData().fields == v[0].structData().fields; })) {
            out = Array::structArray({n, 1}, v[0].structData().fields);
            std::vector<Array> all;
            for (const Array& x : v) all.insert(all.end(), x.structData().values.begin(), x.structData().values.end());
            out.mutableStruct().values = all;
          } else if (!v.empty()) {
            for (size_t k = 0; k < v.size(); ++k)
              if (null[k]) v[k] = Array();
            out = Array::make(ClassId::Cell, {n, 1}, std::move(v));
          }
        } else if (s.compare(p, 4, "true") == 0) {
          p += 4;
          out = boolean(true);
        } else if (s.compare(p, 5, "false") == 0) {
          p += 5;
          out = boolean(false);
        } else if (s.compare(p, 4, "null") == 0) {
          p += 4;
        } else {
          char* e = nullptr;
          double x = std::strtod(s.c_str() + p, &e);
          if (e == s.c_str() + p) bad();
          p = size_t(e - s.c_str());
          out = number(x);
        }
        return out;
      };
      Array r = value(0);
      space();
      if (p != s.size()) bad();
      return one(r);
    });
  }
  def("sprintf", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    bool str = a[0].is(ClassId::String);
    std::string s = format(text(a[0], "Format"), a, 1);
    return one(str ? Array::string(s) : Array::charRow(s));
  });
  // One text for each element of the format or of the data; a scalar goes with each element of the others.
  def("compose", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    const bool strings = a[0].is(ClassId::String);
    std::vector<std::string> formats = cellStrings(a[0], "Format");
    Dims d = a[0].is(ClassId::Char) ? Dims{1, 1} : a[0].dims();
    const auto result = [&](std::vector<std::string> v) {
      return one(strings ? Array::make(ClassId::String, d, std::move(v)) : cellOfStrings(v, d));
    };
    if (a.size() == 1) {  // only the escape sequences; a conversion stays
      for (std::string& s : formats) s = escapes(s);
      return result(std::move(formats));
    }
    bool sized = formats.size() != 1;
    for (size_t k = 1; k < a.size(); ++k) {
      if (a[k].is(ClassId::Char)) a[k] = Array::string(text(a[k], "Data"));
      if (!a[k].is(ClassId::String) && !isArithmeticClass(a[k].classId()) && !arrayObject(a[k]))
        raise("compose: the data must be numbers, strings or dates", "Eigenkleid:compose:badInput");
      const Dims size = arrayObject(a[k]) ? a[k].object()->size() : a[k].dims();
      if (numelOf(size) == 1) continue;
      if (sized && size != d)
        raise("compose: the inputs must be scalars or have the same size", "Eigenkleid:compose:badInput");
      d = size;
      sized = true;
    }
    for (const std::string& f : formats) {
      size_t conversions = 0;
      for (size_t k = 0; k < f.size(); ++k)
        if (f[k] == '%') k + 1 < f.size() && f[k + 1] == '%' ? void(++k) : void(++conversions);
      if (conversions > a.size() - 1)
        raise("compose: the format has more conversions than there are data arguments", "Eigenkleid:compose:badInput");
    }
    std::vector<Values> elements(a.size());
    for (size_t k = 1; k < a.size(); ++k) {
      std::vector<std::string> s;
      if (arrayObject(a[k]) && a[k].object()->texts(s)) {
        for (std::string& x : s) elements[k].push_back(Array::string(std::move(x)));
        continue;
      }
      const Array x = a[k].full();
      for (Eigen::Index j = 0; j < x.numel(); ++j) elements[k].push_back(X::gather(x, {j}, {1, 1}));
    }
    std::vector<std::string> out(size_t(numelOf(d)));
    Values row(a.size() - 1);
    for (size_t j = 0; j < out.size(); ++j) {
      for (size_t k = 1; k < a.size(); ++k) row[k - 1] = elements[k][elements[k].size() == 1 ? 0 : j];
      out[j] = format(formats[formats.size() == 1 ? 0 : j], row, 0);
    }
    return result(std::move(out));
  });
  // The text that disp shows, as a string.
  def("formattedDisplayText", [](In& in, Values& a, int) {
    nargs(a, 1, size_t(-1));
    if (a.size() % 2 == 0)
      raise("formattedDisplayText: options must be given as name and value pairs",
            "Eigenkleid:formattedDisplayText:badOption");
    struct Restore {
      In& in;
      bool old;
      ~Restore() { in.setFormatLong(old); }
    } restore{in, in.formatLong()};
    for (size_t k = 1; k < a.size(); k += 2) {
      const std::string name = lower(text(a[k], "Option"));
      if (name == "numericformat")
        in.callLibrary("format", {a[k + 1]}, 0);
      else if (name != "linespacing" && name != "suppressmarkup")
        raise("formattedDisplayText: unknown option '" + a[k].text() + "'",
              "Eigenkleid:formattedDisplayText:badOption");
    }
    Values out = in.callLibrary("el_displaytext", {a[0]}, 1);
    if (In::objectOf(a[0])) {  // CORA compares the text of an object without the end of the last line
      std::string s = out.at(0).text();
      if (!s.empty() && s.back() == '\n') s.pop_back();
      out[0] = Array::string(std::move(s));
    }
    return out;
  });
  // One row of characters for each line of the text.
  auto lineRows = [](const std::string& s) {
    if (s.find('\n') == std::string::npos) return Array::chars(s);
    std::vector<std::string> rows;
    std::istringstream is(s);
    for (std::string line; std::getline(is, line);) rows.push_back(line);
    return charRows(rows);
  };
  def("num2str", [lineRows](In& in, Values& a, int) {
    nargs(a, 1, 2);
    if (a.size() == 1) return one(lineRows(num2str(a[0])));
    if (isText(a[1])) {
      std::string f = a[1].text();
      if (isText(a[0]) || a[0].ndims() > 2 || a[0].isEmpty()) return one(Array::chars(format(f, Values{a[0]}, 0)));
      // One conversion is used for each column. Spaces at the ends and spaces that all rows start with are removed.
      int conversions = 0;
      for (size_t k = 0; k + 1 < f.size(); ++k)
        if (f[k] == '%') f[k + 1] == '%' ? void(++k) : void(++conversions);
      if (conversions == 1) {
        const std::string once = f;
        for (Eigen::Index c = 1; c < a[0].cols(); ++c) f += once;
        f += "\\n";
      }
      std::istringstream lines(format(f, in.callLibrary("transpose", {a[0]}, 1), 0));
      std::vector<std::string> rows;
      size_t blank = std::string::npos;
      for (std::string line; std::getline(lines, line);) {
        line.erase(line.find_last_not_of(' ') + 1);
        blank = std::min(blank, line.find_first_not_of(' '));
        rows.push_back(line);
      }
      if (rows.empty()) return one(Array::chars(""));
      for (std::string& line : rows) line.erase(0, std::min(blank, line.size()));
      return one(rows.size() == 1 ? Array::chars(rows[0]) : charRows(rows));
    }
    if (!isArithmeticClass(a[1].classId()) || a[1].numel() != 1 || a[1].isComplex() || !(num(a[1]) > 0) ||
        num(a[1]) != std::floor(num(a[1])))
      raise("Precision must be a positive integer scalar or a format", "Eigenkleid:num2str:invalidPrecision");
    return one(lineRows(num2str(a[0], int(std::min(num(a[1]), 100.0)))));
  });
  def("int2str", [lineRows](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!isArithmeticClass(a[0].classId())) raise("Input must be numeric", "Eigenkleid:int2str:invalidInput");
    if (isIntegerClass(a[0].classId())) return one(lineRows(num2str(a[0])));  // all digits of 64-bit integers
    std::vector<double> v = a[0].convertedTo<double>();
    for (double& x : v) x = std::round(x);
    return one(lineRows(num2str(Array::make(ClassId::Double, a[0].dims(), v))));
  });
  // mat2str(x, precision, 'class'); the precision can have a second element for the imaginary parts.
  def("mat2str", [](In&, Values& a, int) {
    nargs(a, 1, 3);
    int prec = 15, imagPrec = -1;
    bool withClass = false;
    for (size_t k = 1; k < a.size(); ++k) {
      if (isText(a[k])) {
        if (a[k].text() != "class") raise("Invalid option '" + a[k].text() + "'", "Eigenkleid:mat2str:invalidOption");
        withClass = true;
        continue;
      }
      if (!isArithmeticClass(a[k].classId()) || a[k].numel() < 1 || a[k].numel() > 2 || !(num(a[k]) > 0))
        raise("Precision must have one or two positive elements", "Eigenkleid:mat2str:invalidPrecision");
      prec = int(std::min(num(a[k]), 100.0));
      if (a[k].numel() == 2) imagPrec = int(std::min(std::max(a[k].template elementAs<double>(1), 0.0), 100.0));
    }
    std::string s = mat2str(a[0], prec, imagPrec);
    if (withClass && !a[0].is(ClassId::Char)) s = std::string(a[0].className()) + "(" + s + ")";
    return one(Array::chars(s));
  });
  def("str2double", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    // A real or complex number such as "1.5", "-2i" or "1 + i*3"; NaN when the text is anything else.
    auto parse = [](const std::string& text) -> std::pair<double, double> {
      const std::pair<double, double> bad{std::numeric_limits<double>::quiet_NaN(), 0};
      std::string t;
      for (char c : text)
        if (c != ',') t += char(std::tolower(static_cast<unsigned char>(c)));
      size_t p = 0;
      auto skip = [&] { p = std::min(t.find_first_not_of(" \t\n", p), t.size()); };
      auto number = [&](double& v) {
        const char* b = t.c_str() + p;
        const bool word = std::strncmp(b, "inf", 3) == 0 || std::strncmp(b, "nan", 3) == 0;
        if (word) {
          v = *b == 'i' ? std::numeric_limits<double>::infinity() : bad.first;
          p += 3;
          return true;
        }
        if (!(std::isdigit(static_cast<unsigned char>(*b)) || *b == '.') || (*b == '0' && b[1] == 'x')) return false;
        char* e = nullptr;
        v = std::strtod(b, &e);
        p += size_t(e - b);
        return e != b;
      };
      auto unit = [&] {
        const bool is = p < t.size() && (t[p] == 'i' || t[p] == 'j') && t.compare(p, 3, "inf") != 0;
        p += is;
        return is;
      };
      double part[2] = {0, 0};
      bool have[2] = {false, false};
      for (int term = 0; term < 2; ++term) {
        skip();
        if (p == t.size() && term == 1) break;
        double sign = 1, v = 1;
        if (p < t.size() && (t[p] == '+' || t[p] == '-'))
          sign = t[p++] == '-' ? -1 : 1;
        else if (term == 1)
          return bad;
        skip();
        bool imaginary = unit();
        if (imaginary) {
          skip();
          if (p < t.size() && t[p] == '*') {
            ++p;
            skip();
            if (!number(v)) return bad;
          }
        } else {
          if (!number(v)) return bad;
          skip();
          const bool times = p < t.size() && t[p] == '*';
          p += times;
          skip();
          imaginary = unit();
          if (times && !imaginary) return bad;
        }
        if (have[imaginary] || (imaginary && !Config::complex)) return bad;
        have[imaginary] = true;
        part[imaginary] = sign * v;
      }
      skip();
      if (p != t.size()) return bad;
      return {part[0], part[1]};
    };
    auto result = [](const Dims& d, const std::vector<std::pair<double, double>>& v) {
      const bool cplx = std::any_of(v.begin(), v.end(), [](const auto& z) { return z.second != 0; });
      if constexpr (Config::complex)
        if (cplx) {
          std::vector<std::complex<double>> z;
          for (const auto& w : v) z.emplace_back(w.first, w.second);
          return one(Array::make(ClassId::Double, d, std::move(z), true));
        }
      std::vector<double> r;
      for (const auto& w : v) r.push_back(w.first);
      return one(Array::make(ClassId::Double, d, std::move(r)));
    };
    const std::pair<double, double> nan{std::numeric_limits<double>::quiet_NaN(), 0};
    const Array& x = a[0];
    std::vector<std::pair<double, double>> v;
    if (x.is(ClassId::String)) {
      for (const auto& s : x.data<std::string>()) v.push_back(parse(s));
      return result(x.dims(), v);
    }
    if (x.is(ClassId::Cell)) {
      for (const Array& e : x.data<Array>()) v.push_back(isText(e) ? parse(e.text()) : nan);
      return result(x.dims(), v);
    }
    if (x.is(ClassId::Char) && x.ndims() == 2 && x.rows() > 1 && x.cols() > 0) {
      for (const auto& s : textRows(x)) v.push_back(parse(s));
      return result({x.rows(), 1}, v);
    }
    return result({1, 1}, {isText(x) ? parse(x.text()) : nan});
  });
  def("str2num", [](In& in, Values& a, int nargout) {
    nargs(a, 1, 1);
    std::string s;
    if (a[0].is(ClassId::Char) && a[0].rows() > 1 && a[0].ndims() == 2)  // each row of a char matrix is a row
      for (const std::u16string& row : charMatrixRows(a[0])) s += utf16To8(row.data(), row.size()) + "\n";
    else
      s = text(a[0], "Text");
    Values out;
    try {
      out = in.evalString("[" + s + "]", 1);
    } catch (const Error&) {
      out = {Array()};
      if (nargout > 1) out.push_back(boolean(false));
      return out;
    }
    if (nargout > 1) out.push_back(boolean(true));
    return out;
  });
  def("newline", [](In&, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::chars("\n"));
  });
  def("blanks", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    checkSize({count(a[0])});
    return one(Array::chars(std::string(size_t(count(a[0])), ' ')));
  });
  def("string", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array& x = a[0];
    if (x.is(ClassId::String)) return one(x);
    if (x.is(ClassId::Char) && x.ndims() == 2 && x.rows() > 1)  // one text for each row
      return one(Array::make(ClassId::String, {x.rows(), 1}, textRows(x)));
    if (x.is(ClassId::Char)) return one(Array::string(x.text()));
    if (x.is(ClassId::Cell)) return one(Array::make(ClassId::String, x.dims(), cellStrings(x, "Element")));
    if (isArithmeticClass(x.classId())) {
      std::vector<std::string> v;
      for (Eigen::Index k = 0; k < x.numel(); ++k) {
        internal::Subscript s;
        s.idx = {k};
        s.shape = {1, 1};
        v.push_back(x.is(ClassId::Logical) ? (x.data<uint8_t>()[size_t(k)] ? "true" : "false")
                                           : num2str(X::index(x, {s})));
      }
      return one(Array::make(ClassId::String, x.dims(), std::move(v)));
    }
    raise(std::string("Conversion to string from ") + x.className() + " is not possible");
  });
  def("strlength", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (a[0].is(ClassId::Char)) return one(number(double(utf8To16(a[0].text()).size())));
    std::vector<std::string> s = cellStrings(a[0], "Text");
    std::vector<double> v;
    for (const auto& x : s) v.push_back(double(utf8To16(x).size()));
    return one(Array::make(ClassId::Double, a[0].dims(), std::move(v)));
  });

  auto contains = [&](const char* name, int mode) {
    def(name, [mode, name](In&, Values& a, int) {
      nargs(a, 2, 4);
      bool ci = false;
      if (a.size() == 3)
        raise("Options must be name-value pairs", "Eigenkleid:" + std::string(name) + ":invalidOption");
      if (a.size() == 4) {
        std::string o = lower(text(a[2], "Option name"));
        if (o.empty() || std::string("ignorecase").compare(0, o.size(), o) != 0)
          raise("Invalid option '" + a[2].text() + "'", "Eigenkleid:" + std::string(name) + ":invalidOption");
        const Array& v = a[3];
        if (v.numel() != 1 || !(v.is(ClassId::Logical) || isNumericClass(v.classId())))
          raise("IgnoreCase must be a logical scalar", "Eigenkleid:" + std::string(name) + ":invalidOption");
        ci = O::isTrue(v);
      }
      std::vector<std::string> pats = cellStrings(a[1], "Pattern");
      auto low = [&](std::string s) {
        if (ci) std::transform(s.begin(), s.end(), s.begin(), ::tolower);
        return s;
      };
      auto test = [&](const std::string& s0) {
        std::string s = low(s0);
        for (auto p : pats) {
          p = low(p);
          if (mode == 0 && s.find(p) != std::string::npos) return true;
          if (mode == 1 && s.compare(0, p.size(), p) == 0) return true;
          if (mode == 2 && s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0) return true;
        }
        return false;
      };
      if (a[0].is(ClassId::Cell) || (a[0].is(ClassId::String) && a[0].numel() != 1)) {
        std::vector<std::string> s = cellStrings(a[0], "Text");
        std::vector<uint8_t> r;
        for (const auto& x : s) r.push_back(test(x));
        return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
      }
      return one(boolean(test(text(a[0], "Text"))));
    });
  };
  contains("contains", 0);
  contains("startsWith", 1);
  contains("endsWith", 2);
  auto charClass = [&](const char* name, std::function<bool(char16_t)> f) {
    def(name, [f](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (!a[0].is(ClassId::Char)) return one(Array::zeros(ClassId::Logical, a[0].dims()));
      std::vector<uint8_t> r;
      for (char16_t c : a[0].data<char16_t>()) r.push_back(f(c));
      return one(Array::make(ClassId::Logical, a[0].dims(), std::move(r)));
    });
  };
  charClass("isspace", [](char16_t c) { return c < 128 && std::isspace(int(c)); });
  charClass("isletter", [](char16_t c) { return c < 128 ? std::isalpha(int(c)) != 0 : true; });
  // The names of the variables in an expression, without functions and constants.
  def("symvar", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!isText(a[0])) raise("symvar: the expression must be text", "Eigenkleid:symvar:badInput");
    const std::string s = a[0].text();
    static const std::set<std::string> constants = {"i", "j", "e", "pi", "eps", "inf", "Inf", "nan", "NaN", "NA"};
    const auto letter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    std::set<std::string> names;
    for (size_t k = 0; k < s.size();) {
      const size_t start = k;
      if (letter(s[k])) {
        while (k < s.size() && (letter(s[k]) || digit(s[k]))) ++k;
        const std::string name = s.substr(start, k - start);
        const size_t next = s.find_first_not_of(" \t", k);
        if (!constants.count(name) && (next == std::string::npos || s[next] != '(')) names.insert(name);
      } else if (digit(s[k])) {
        // A number with its exponent and imaginary unit.
        while (k < s.size() && (digit(s[k]) || letter(s[k]) || s[k] == '.' ||
                                ((s[k] == '+' || s[k] == '-') && std::strchr("eEdD", s[k - 1])))) {
          if (s[k] == '.' && k + 1 < s.size() && !digit(s[k + 1]) && !std::strchr("eEdD", s[k + 1])) break;
          ++k;
        }
      } else if (s[k] == '"' || (s[k] == '\'' && (k == 0 || !(letter(s[k - 1]) || digit(s[k - 1]) ||
                                                              std::strchr(")]}'.", s[k - 1]))))) {
        const size_t end = s.find(s[k], k + 1);
        k = end == std::string::npos ? s.size() : end + 1;
      } else {
        ++k;
      }
    }
    const std::vector<std::string> v(names.begin(), names.end());
    return one(cellOfStrings(v, {Eigen::Index(v.size()), v.empty() ? 0 : 1}));
  });
  // Text as a regular expression that matches it (escape), or a file name pattern as one (wildcard).
  def("regexptranslate", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    const std::string op = lower(text(a[0], "Operation"));
    if (op != "escape" && op != "wildcard")
      raise("regexptranslate: the operation must be 'escape' or 'wildcard'", "Eigenkleid:regexptranslate:badOperation");
    const auto translate = [&](const Array& v) {
      if (!v.is(ClassId::Char) && !v.is(ClassId::String))
        raise("regexptranslate: the input must be text", "Eigenkleid:regexptranslate:badInput");
      const auto change = [&](const std::string& s) {
        std::string r;
        for (char c : s) {
          if (op == "escape" ? std::strchr("\\^$.|?*+()[]{}", c) != nullptr : c == '.') r += '\\';
          if (op == "wildcard" && c == '*') r += '.';
          r += op == "wildcard" && c == '?' ? '.' : c;
        }
        return r;
      };
      if (!v.is(ClassId::String)) return v.isEmpty() ? v : Array::chars(change(v.text()));
      std::vector<std::string> d = v.data<std::string>();
      for (std::string& s : d) s = change(s);
      return Array::make(ClassId::String, v.dims(), std::move(d));
    };
    if (!a[1].is(ClassId::Cell)) return one(translate(a[1]));
    std::vector<Array> d = a[1].data<Array>();
    for (Array& v : d) v = translate(v);
    return one(Array::make(ClassId::Cell, a[1].dims(), std::move(d)));
  });

  // The end of the expression ${...} at i, or 0; braces in quotes do not count.
  static const auto expressionEnd = [](const std::string& s, size_t i) {
    if (s.compare(i, 2, "${") != 0) return size_t(0);
    int depth = 0;
    bool quoted = false;
    for (size_t k = i + 1; k < s.size(); ++k) {
      if (s[k] == '\'') quoted = !quoted;
      if (quoted) continue;
      if (s[k] == '{') ++depth;
      if (s[k] == '}' && --depth == 0) return k;
    }
    return size_t(0);
  };
  // The value of a ${...} expression in the caller, with the text of the group k in place of $k outside quotes.
  static const auto dynamicText = [](In& in, const std::string& code, const std::vector<std::string>& groups) {
    std::string filled;
    bool quoted = false;
    for (size_t i = 0; i < code.size(); ++i) {
      const char c = code[i], before = i ? code[i - 1] : ' ';
      const bool value = std::isalnum(static_cast<unsigned char>(before)) || std::strchr("_)]}'.", before);
      if (c == '\'' && (quoted || !value)) quoted = !quoted;
      if (quoted || c != '$' || i + 1 == code.size() || !std::isdigit(static_cast<unsigned char>(code[i + 1]))) {
        filled += c;
        continue;
      }
      const size_t k = size_t(code[++i] - '0');
      const std::string s = k < groups.size() ? groups[k] : std::string();
      if (s.find_first_of("\n\r") == std::string::npos) {
        filled += '\'';
        for (char x : s) filled += x == '\'' ? std::string("''") : std::string(1, x);
        filled += '\'';
      } else {
        filled += "char([";
        for (char16_t x : utf8To16(s)) filled += std::to_string(unsigned(x)) + ' ';
        filled += "])";
      }
    }
    const Values r = in.evalString(filled, 1);
    if (r.empty() || !isText(r[0]))
      raise("regexprep: the expression ${" + code + "} must give text", "Eigenkleid:regexprep:badExpression");
    return r[0].text();
  };
  def("regexprep", [](In& in, Values& a, int) {
    nargs(a, 3, size_t(-1));
    bool once = false, empties = false;
    RegexMode mode;
    for (size_t k = 3; k < a.size(); ++k) {
      std::string o = text(a[k], "Option");
      if (o == "once")
        once = true;
      else if (o == "emptymatch" || o == "noemptymatch")
        empties = o == "emptymatch";
      else if (!mode.set(o) && o != "warnings" && o != "all" && o != "tokenize")
        raise("Invalid option '" + o + "'", "Eigenkleid:regexprep:invalidOption");
    }
    std::vector<std::string> pats = cellStrings(a[1], "Pattern"), reps = cellStrings(a[2], "Replacement");
    auto run = [&](std::string s) {
      for (size_t k = 0; k < pats.size(); ++k) {
        std::string r = reps[reps.size() == 1 ? 0 : k];
        // Text and group numbers in turn: a number is one digit after a dollar sign. An expression has the number -2.
        std::vector<std::pair<std::string, int>> parts(1, {"", -1});
        for (size_t i = 0; i < r.size(); ++i) {
          const bool more = i + 1 < r.size();
          if (r[i] == '\\' && more) {
            const char c = r[++i];
            parts.back().first += c == 'n' ? '\n' : c == 't' ? '\t' : c;
          } else if (r[i] == '$' && more && std::isdigit(static_cast<unsigned char>(r[i + 1]))) {
            parts.back().second = r[++i] - '0';
            parts.push_back({"", -1});
          } else if (const size_t end = expressionEnd(r, i)) {
            parts.push_back({r.substr(i + 2, end - i - 2), -2});
            parts.push_back({"", -1});
            i = end;
          } else {
            parts.back().first += r[i];
          }
        }
        std::string t;
        size_t from = 0;
        const TextSearch search(pats[k], mode);
        const std::vector<size_t> outer = search.outerGroups();
        for (const RegexMatch& m : search.matches(s, once, empties)) {
          t.append(s, from, m[0].from - from);
          for (const auto& part : parts) {
            if (part.second == -2) {
              std::vector<std::string> groups(1, m[0].in(s));
              for (size_t g : outer) groups.push_back(m[g].in(s));
              t += dynamicText(in, part.first, groups);
              continue;
            }
            t += part.first;
            if (part.second == 0) t += m[0].in(s);
            if (part.second > 0 && size_t(part.second) <= outer.size()) t += m[outer[size_t(part.second) - 1]].in(s);
          }
          checkText(t.size());
          from = m[0].to;
        }
        s = t.append(s, from, std::string::npos);
      }
      return s;
    };
    if (a[0].is(ClassId::Cell)) {
      std::vector<Array> v;
      for (const Array& e : a[0].data<Array>()) v.push_back(Array::chars(run(text(e, "Element"))));
      return one(Array::make(ClassId::Cell, a[0].dims(), std::move(v)));
    }
    if (a[0].is(ClassId::String)) {
      std::vector<std::string> v;
      for (const std::string& e : a[0].data<std::string>()) v.push_back(run(e));
      return one(Array::make(ClassId::String, a[0].dims(), std::move(v)));
    }
    return one(Array::chars(run(text(a[0], "Text"))));
  });
  auto regexpFn = [&](const char* name, bool ci0) {
    std::string fn = name;
    def(name, [ci0, fn](In& in, Values& a, int nargout) {
      nargs(a, 2, size_t(-1));
      // Two cell arrays: each text with the pattern at the same place; one of them can have a single element.
      if (a[0].is(ClassId::Cell) && a[1].is(ClassId::Cell)) {
        const std::vector<Array> x = a[0].data<Array>(), p = a[1].data<Array>();
        if (x.size() == 1 || p.size() == 1) {
          Values v = a;
          const size_t c = p.size() == 1 ? 1 : 0;
          v[c] = a[c].data<Array>()[0];
          return in.callLibrary(fn, v, nargout);
        }
        if (a[0].dims() != a[1].dims())
          raise(fn + ": the cell arrays of texts and patterns must have the same size",
                "Eigenkleid:" + fn + ":badSize");
        std::vector<std::vector<Array>> parts(size_t(std::max(nargout, 1)));
        for (size_t k = 0; k < x.size(); ++k) {
          Values v = a;
          v[0] = x[k];
          v[1] = p[k];
          const Values r = in.callLibrary(fn, v, nargout);
          for (size_t o = 0; o < parts.size() && o < r.size(); ++o) parts[o].push_back(r[o]);
        }
        Values out;
        for (auto& v : parts)
          if (v.size() == x.size()) out.push_back(Array::make(ClassId::Cell, a[0].dims(), std::move(v)));
        return out;
      }
      // A cell array of texts or patterns gives cell arrays of results.
      for (size_t c = 0; c < 2; ++c)
        if (a[c].is(ClassId::Cell)) {
          const std::vector<Array> items = a[c].data<Array>();
          size_t no = size_t(std::max(nargout, 1));
          std::vector<std::vector<Array>> parts(no);
          for (const Array& x : items) {
            Values one1 = a;
            one1[c] = x;
            Values r = in.callLibrary(fn, one1, nargout);
            for (size_t k = 0; k < no && k < r.size(); ++k) parts[k].push_back(r[k]);
          }
          Values out;
          for (auto& v : parts)
            if (v.size() == items.size()) out.push_back(Array::make(ClassId::Cell, a[c].dims(), std::move(v)));
          return out;
        }
      std::string s = text(a[0], "Text"), p = text(a[1], "Pattern");
      RegexMode mode;
      mode.ignoreCase = ci0;
      bool once = false, empties = false;
      std::vector<std::string> order;
      for (size_t k = 2; k < a.size(); ++k) {
        std::string o = text(a[k], "Option");
        if (o == "once")
          once = true;
        else if (o == "match" || o == "tokens" || o == "start" || o == "end" || o == "names" || o == "split" ||
                 o == "tokenExtents")
          order.push_back(o);
        else if (o == "emptymatch" || o == "noemptymatch")
          empties = o == "emptymatch";
        else if (!mode.set(o) && o != "warnings" && o != "forceCellOutput")
          raise("Invalid option '" + o + "'", "Eigenkleid:regexp:invalidOption");
      }
      if (order.empty()) order = {"start", "end", "tokenExtents", "match", "tokens", "names", "split"};
      const TextSearch search(p, mode);
      const std::vector<std::string>& groupNames = search.groupNames();
      const std::vector<RegexMatch> ms = search.matches(s, once, empties);
      // Without groups the whole match is the token.
      std::vector<size_t> outer = search.outerGroups();
      if (outer.empty()) outer.push_back(0);
      Values out;
      for (const auto& o : order) {
        if (int(out.size()) >= std::max(nargout, 1)) break;
        if (o == "match") {
          std::vector<std::string> v;
          for (const auto& m : ms) v.push_back(m[0].in(s));
          out.push_back(once ? (v.empty() ? Array::chars("") : Array::chars(v[0]))
                             : cellOfStrings(v, {1, Eigen::Index(v.size())}));
        } else if (o == "tokens") {
          std::vector<Array> v;
          for (const auto& m : ms) {
            std::vector<std::string> t;
            for (size_t g : outer) t.push_back(m[g].in(s));
            v.push_back(cellOfStrings(t, {1, Eigen::Index(t.size())}));
          }
          if (once)
            out.push_back(v.empty() ? Array::cell({0, 0}) : v[0]);
          else
            out.push_back(Array::make(ClassId::Cell, {1, Eigen::Index(v.size())}, std::move(v)));
        } else if (o == "start" || o == "end") {
          std::vector<double> v;
          for (const auto& m : ms)
            v.push_back(pos(double(m[0].firstChar) + (o == "start" ? 0 : double(m[0].chars) - 1)));
          if (once)
            out.push_back(v.empty() ? Array() : number(v[0]));
          else
            out.push_back(Array::make(ClassId::Double, {1, Eigen::Index(v.size())}, std::move(v)));
        } else if (o == "split") {
          std::vector<std::string> v;
          size_t p0 = 0;
          for (const auto& m : ms) {
            v.push_back(s.substr(p0, m[0].from - p0));
            p0 = m[0].to;
          }
          v.push_back(s.substr(p0));
          out.push_back(cellOfStrings(v, {1, Eigen::Index(v.size())}));
        } else if (o == "names") {
          // One element for each match; groups with the same name share a field.
          std::vector<std::string> fields;
          for (const std::string& g : groupNames)
            if (!g.empty() && std::find(fields.begin(), fields.end(), g) == fields.end()) fields.push_back(g);
          const Eigen::Index count = Eigen::Index(ms.size());
          Array st = Array::structArray({count ? 1 : 0, count}, fields);
          StructData& sd = st.mutableStruct();
          for (size_t k = 0; k < ms.size(); ++k)
            for (size_t f = 0; f < fields.size(); ++f) {
              std::string v;
              for (size_t g = 0; g < groupNames.size() && v.empty(); ++g)
                if (groupNames[g] == fields[f]) v = ms[k][g + 1].in(s);
              sd.values[k * fields.size() + f] = Array::chars(v);
            }
          out.push_back(st);
        } else {  // the first and last positions of the tokens
          std::vector<Array> v;
          for (const auto& m : ms) {
            const size_t n = outer.size();
            std::vector<double> e(2 * n);
            for (size_t g = 0; g < n; ++g) {
              const auto& t = m[outer[g]];
              const double at = double(t.matched ? t.firstChar : m[0].firstChar);
              e[g] = pos(at);
              e[g + n] = pos(at + double(t.chars) - 1);
            }
            v.push_back(Array::make(ClassId::Double, {Eigen::Index(n), 2}, std::move(e)));
          }
          if (once)
            out.push_back(v.empty() ? Array() : v[0]);
          else
            out.push_back(Array::make(ClassId::Cell, {1, Eigen::Index(v.size())}, std::move(v)));
        }
      }
      return out;
    });
  };
  regexpFn("regexp", false);
  regexpFn("regexpi", true);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
