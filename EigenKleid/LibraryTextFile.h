// EigenKleid: reading and writing text files: textscan, dlmread, dlmwrite, csvread, csvwrite, type and ferror.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryTextFile_H
#define EigenKleid_LibraryTextFile_H

#include <bitset>

#include "LibraryStrings.h"

namespace EigenKleid {
namespace internal {

// Reads numbers with an optional imaginary part from text.
struct NumberReader {
  static constexpr size_t kAll = std::string::npos;

  const std::string& s;
  std::string exponents = "eEdD";

  // Reads a number at p that ends before end, with at most decimals digits after the point. The imaginary unit counts
  // only directly after a number or a sign. Leaves p unchanged and gives false when there is no number.
  bool read(size_t& p, size_t end, std::complex<double>& z, size_t decimals = kAll) const {
    end = std::min(end, s.size());
    double x;
    bool imaginary;
    size_t q = p;
    if (!part(q, end, x, imaginary, decimals)) return false;
    z = imaginary ? std::complex<double>(0, x) : std::complex<double>(x, 0);
    p = q;
    if (imaginary || p >= end || (s[p] != '+' && s[p] != '-')) return true;
    if (part(q, end, x, imaginary, decimals) && imaginary) {
      z.imag(x);
      p = q;
    }
    return true;
  }

 private:
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  bool word(size_t p, size_t end, const char* w) const {
    for (; *w; ++w, ++p)
      if (p >= end || (s[p] | 32) != *w) return false;
    return true;
  }

  bool part(size_t& p, size_t end, double& x, bool& imaginary, size_t decimals) const {
    size_t q = p;
    const bool negative = q < end && s[q] == '-', hasSign = q < end && (s[q] == '-' || s[q] == '+');
    q += hasSign;
    std::string t;
    imaginary = false;
    if (word(q, end, "inf") || word(q, end, "nan")) {
      x = word(q, end, "inf") ? std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
      q += 3;
    } else {
      size_t digits = 0;
      for (; q < end && digit(s[q]); ++digits) t += s[q++];
      if (q < end && s[q] == '.') {
        t += s[q++];
        for (size_t k = 0; q < end && digit(s[q]) && k < decimals; ++digits, ++k) t += s[q++];
      }
      if (!digits) {
        // A sign and the imaginary unit alone.
        if (!t.empty() || q >= end || (s[q] != 'i' && s[q] != 'j')) return false;
        x = negative ? -1 : 1;
        imaginary = true;
        p = q + 1;
        return true;
      }
      if (q < end && exponents.find(s[q]) != std::string::npos) {
        size_t e = q + 1;
        const bool signedExponent = e < end && (s[e] == '-' || s[e] == '+');
        e += signedExponent;
        if (e < end && digit(s[e])) {
          t += 'e';
          if (signedExponent) t += s[e - 1];
          for (; e < end && digit(s[e]); ++e) t += s[e];
          q = e;
        }
      }
      x = std::strtod(t.c_str(), nullptr);
    }
    if (negative) x = -x;
    // Not for the i of 'infinity'.
    if (q < end && (s[q] == 'i' || s[q] == 'j') &&
        (std::isfinite(x) || q + 1 >= end || !std::isalpha(static_cast<unsigned char>(s[q + 1])))) {
      imaginary = true;
      ++q;
    }
    p = q;
    return true;
  }
};

// The fields of a text for textscan: a format of conversions and literal texts is applied again and again.
class FieldScanner {
 public:
  struct Column {
    char type = 'f';  // 'f' for floating point, 'd', 'u', 's' for text, 'q', 'c', '[', or 'l' for literal text
    int bits = 0;
    bool drop = false;
    size_t width = NumberReader::kAll, decimals = NumberReader::kAll;
    std::bitset<256> set{};
    std::string literal;

    std::vector<std::complex<double>> numbers;
    std::vector<uint64_t> integers;  // the exact bits of 64-bit integers
    std::vector<std::string> texts;

    bool isText() const { return type == 's' || type == 'q' || type == 'c' || type == '['; }
    size_t size() const { return isText() ? texts.size() : numbers.size(); }
  };

  std::string white = " \b\t", endOfLine, exponents = "eEdD", commentOpen, commentClose;
  std::vector<std::string> delimiters, empties;
  double emptyValue = std::numeric_limits<double>::quiet_NaN();
  bool multiple = false, collect = false, stopQuietly = true;
  size_t headerLines = 0;
  double limit = std::numeric_limits<double>::infinity();
  std::vector<Column> columns;

  // False when the format has a conversion that is not known.
  bool parse(const std::string& f) {
    columns.clear();
    for (size_t k = 0; k < f.size();) {
      Column c;
      if (f[k] != '%' || f.compare(k, 2, "%%") == 0) {
        c.type = 'l';
        c.drop = true;
        for (; k < f.size() && (f[k] != '%' || f.compare(k, 2, "%%") == 0); ++k) {
          c.literal += f[k];
          k += f[k] == '%';
        }
        const size_t first = c.literal.find_first_not_of(" \t"), last = c.literal.find_last_not_of(" \t");
        if (first == std::string::npos) continue;
        c.literal = c.literal.substr(first, last - first + 1);
        columns.push_back(std::move(c));
        continue;
      }
      ++k;
      if (k < f.size() && f[k] == '*') {
        c.drop = true;
        ++k;
      }
      const auto number = [&](size_t& n) {
        if (k >= f.size() || !std::isdigit(static_cast<unsigned char>(f[k]))) return;
        for (n = 0; k < f.size() && std::isdigit(static_cast<unsigned char>(f[k])); ++k)
          n = std::min<size_t>(n * 10 + size_t(f[k] - '0'), 1000000000);
      };
      number(c.width);
      if (k < f.size() && f[k] == '.') number((++k, c.decimals));
      if (k >= f.size() || !std::strchr("fnduqsc[", f[k])) return false;
      c.type = f[k] == 'n' ? 'f' : f[k];
      if (c.type == '[' && !TextScanner::parseSet(f, k, c.set)) return false;
      ++k;
      if (c.type == 'f' || c.type == 'd' || c.type == 'u') {
        for (const char* b : {"8", "16", "32", "64"})
          if (f.compare(k, std::strlen(b), b) == 0 && (c.type != 'f' || b[0] == '3' || b[0] == '6')) {
            c.bits = std::atoi(b);
            k += std::strlen(b);
            break;
          }
        if (!c.bits) c.bits = c.type == 'f' ? 64 : 32;
      }
      columns.push_back(std::move(c));
    }
    return true;
  }

  // Reads the text and returns the position after the last field. No columns: their number comes from the first line.
  size_t scan(const std::string& text) {
    m_text = &text;
    m_pos = 0;
    m_after = After::Line;
    m_last.clear();
    for (Column& c : columns) {
      c.numbers.clear();
      c.integers.clear();
      c.texts.clear();
    }
    for (size_t k = 0; k < headerLines && m_pos < text.size(); ++k) {
      while (m_pos < text.size() && !lineEnd()) ++m_pos;
      m_pos += lineEnd();
    }
    if (columns.empty()) countColumns();
    if (std::all_of(columns.begin(), columns.end(), [](const Column& c) { return c.type == 'l'; })) return m_pos;
    for (double row = 0; row < limit; ++row) {
      pollInterrupt();
      blank();
      // Blank lines before a row are skipped, unless the end of a line is a delimiter.
      while (m_after == After::Line && lineEnd() && !delimiter()) {
        m_pos += lineEnd();
        blank();
      }
      if (multiple) separators();
      if (m_pos >= text.size()) break;
      const size_t start = m_pos;
      size_t k = 0, rowEnd = std::string::npos;
      bool ok = true;
      for (; k < columns.size(); ++k) {
        // A row can end with its line when only fields without a result are left, and the next line does not fit them.
        // An example is the PSF files that EasySpin reads.
        if (k > 0 && m_after == After::Line && rowEnd == std::string::npos &&
            std::all_of(columns.begin() + std::ptrdiff_t(k), columns.end(),
                        [](const Column& c) { return c.drop && c.type != 'l'; }))
          rowEnd = m_pos;
        blank();
        // The end of the text inside of a row: the rest is empty only after a delimiter or the end of a line.
        if (m_pos >= text.size() && m_after == After::Field) break;
        const size_t before = m_pos;
        ok = columns[k].type == 'l' ? literal(columns[k].literal) : field(columns[k]);
        if (!ok) {
          ok = rowEnd != std::string::npos;
          m_pos = ok ? rowEnd : before;
          if (ok) m_after = After::Line;
          break;
        }
        if (columns[k].type != 'l') separator();
      }
      if (!ok && !stopQuietly)
        raise("textscan: Read error in field " + std::to_string(k + 1) + " of row " + std::to_string(size_t(row) + 1),
              "EigenKleid:textscan:readError");
      if (!ok || m_pos == start) break;
    }
    if (collect) {
      size_t rows = 0;
      for (const Column& c : columns) rows = std::max(rows, c.size());
      for (Column& c : columns)
        while (c.type != 'l' && !c.drop && c.size() < rows) addEmpty(c);
    }
    return m_pos;
  }

 private:
  enum class After { Field, Delimiter, Line };

  // The length of the end of a line at the current position, or 0.
  size_t lineEnd() const {
    const std::string& s = *m_text;
    if (m_pos >= s.size()) return 0;
    if (!endOfLine.empty()) return s.compare(m_pos, endOfLine.size(), endOfLine) == 0 ? endOfLine.size() : 0;
    if (s[m_pos] == '\r') return m_pos + 1 < s.size() && s[m_pos + 1] == '\n' ? 2 : 1;
    return s[m_pos] == '\n';
  }
  // The length of the longest delimiter at the current position, or 0.
  size_t delimiter() const {
    size_t n = 0;
    for (const std::string& d : delimiters)
      if (d.size() > n && m_pos < m_text->size() && m_text->compare(m_pos, d.size(), d) == 0) n = d.size();
    return n;
  }
  bool isWhite() const { return m_pos < m_text->size() && white.find((*m_text)[m_pos]) != std::string::npos; }
  // Skips blanks and comments. A space that is a delimiter as well only ends a field.
  void blank() {
    const std::string& s = *m_text;
    while (true) {
      while (isWhite() && ((*m_text)[m_pos] == ' ' || !delimiter())) ++m_pos;
      if (commentOpen.empty() || m_pos >= s.size() || s.compare(m_pos, commentOpen.size(), commentOpen) != 0) return;
      if (commentClose.empty()) {
        while (m_pos < s.size() && !lineEnd()) ++m_pos;
      } else {
        const size_t e = s.find(commentClose, m_pos + commentOpen.size());
        m_pos = e == std::string::npos ? s.size() : e + commentClose.size();
      }
    }
  }
  // Skips all delimiters, blanks and ends of lines.
  void separators() {
    while (true) {
      blank();
      const size_t n = std::max(delimiter(), lineEnd());
      if (!n) return;
      m_pos += n;
    }
  }
  // Skips one delimiter or one end of a line after a field.
  void separator() {
    m_after = After::Field;
    m_last.clear();
    blank();
    if (const size_t e = lineEnd()) {
      m_after = After::Line;
      m_pos += e;
    } else if (const size_t d = delimiter()) {
      m_after = After::Delimiter;
      m_last = m_text->substr(m_pos, d);
      m_pos += d;
    }
    if (multiple && m_after != After::Field) separators();
  }

  bool literal(const std::string& t) {
    size_t k = 0;
    // The delimiter after the field before can be part of the literal text.
    if (m_after == After::Delimiter && !m_last.empty() && t.compare(0, m_last.size(), m_last) == 0) k = m_last.size();
    for (; k < t.size(); ++k) {
      if (t[k] == ' ') {
        while (isWhite()) ++m_pos;
        continue;
      }
      while (isWhite() && (*m_text)[m_pos] != t[k]) ++m_pos;
      if (m_pos >= m_text->size() || (*m_text)[m_pos] != t[k]) return false;
      ++m_pos;
    }
    m_after = After::Line;  // a missing field after the text is empty
    m_last.clear();
    return true;
  }

  bool atFieldEnd() const { return m_pos >= m_text->size() || lineEnd() || delimiter(); }
  void addEmpty(Column& c) const {
    if (c.isText()) {
      c.texts.emplace_back();
    } else {
      c.numbers.push_back(emptyValue);
      c.integers.push_back(0);
    }
  }

  bool field(Column& c) {
    const std::string& s = *m_text;
    const size_t end = c.width > s.size() - m_pos ? s.size() : m_pos + c.width;
    if (c.isText()) {
      std::string t;
      if (c.type == 'c') {
        const size_t e = c.width == NumberReader::kAll ? std::min(m_pos + 1, s.size()) : end;
        t = s.substr(m_pos, e - m_pos);
        m_pos = e;
      } else if (c.type == '[') {
        while (m_pos < end && c.set[static_cast<unsigned char>(s[m_pos])]) t += s[m_pos++];
      } else if (c.type == 'q' && m_pos < end && s[m_pos] == '"') {
        for (++m_pos; m_pos < end; ++m_pos) {
          if (s[m_pos] == '"' && (++m_pos >= end || s[m_pos] != '"')) break;
          t += s[m_pos];
        }
      } else {
        while (m_pos < end && !atFieldEnd() && !(delimiters.empty() && isWhite())) t += s[m_pos++];
      }
      if (!c.drop) c.texts.push_back(std::move(t));
      return true;
    }
    if (atFieldEnd()) {
      if (!c.drop) addEmpty(c);
      return true;
    }
    for (const std::string& e : empties)
      if (!e.empty() && s.compare(m_pos, e.size(), e) == 0) {
        const size_t before = m_pos;
        m_pos += e.size();
        blank();
        if (atFieldEnd() || (delimiters.empty() && m_pos > before + e.size())) {
          if (!c.drop) addEmpty(c);
          return true;
        }
        m_pos = before;
      }
    const size_t start = m_pos;
    std::complex<double> z;
    if (!NumberReader{s, exponents}.read(m_pos, end, z, c.decimals)) return false;
    if (c.drop) return true;
    c.numbers.push_back(z);
    if (c.bits == 64 && c.type != 'f') c.integers.push_back(integer(start, m_pos, z.real(), c.type == 'd'));
    return true;
  }

  // The bits of a 64-bit integer: exact for digits only, or the nearest one to x, within the limits of the class.
  uint64_t integer(size_t p, size_t end, double x, bool isSigned) const {
    const std::string& s = *m_text;
    const bool negative = s[p] == '-';
    p += s[p] == '-' || s[p] == '+';
    uint64_t v = 0;
    bool full = false;
    for (; p < end && s[p] >= '0' && s[p] <= '9'; ++p) {
      const uint64_t d = uint64_t(s[p] - '0');
      full = full || v > (~uint64_t(0) - d) / 10;
      v = v * 10 + d;
    }
    if (p < end) {
      const double a = std::round(std::abs(x));
      full = a >= 0x1p64;
      v = full || std::isnan(a) ? 0 : uint64_t(a);
    }
    const uint64_t top = isSigned ? (~uint64_t(0) >> 1) + negative : negative ? 0 : ~uint64_t(0);
    if (full || v > top) v = top;
    return negative ? 0 - v : v;
  }

  // An empty format: one number for each field of the first line.
  void countColumns() {
    const size_t start = m_pos;
    blank();
    while (lineEnd() && !delimiter()) {
      m_pos += lineEnd();
      blank();
    }
    size_t n = 0;
    if (multiple) separators();
    do {
      Column c;
      c.drop = true;
      blank();
      if ((m_pos >= m_text->size() && n > 0) || !field(c)) break;
      ++n;
      separator();
    } while (m_after != After::Line);
    Column c;
    c.bits = 64;
    columns.assign(std::max<size_t>(n, 1), c);
    m_pos = start;
    m_after = After::Line;
  }

  const std::string* m_text = nullptr;
  size_t m_pos = 0;
  After m_after = After::Line;
  std::string m_last;  // the delimiter after the last field
};

template <typename Config>
void Lib<Config>::registerTextFile(In& in) {
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };

  static const auto complexArray = [](std::vector<std::complex<double>>&& z, const Dims& d) {
    if constexpr (Config::complex)
      if (std::any_of(z.begin(), z.end(), [](const std::complex<double>& x) { return x.imag() != 0; }))
        return Array::make(ClassId::Double, d, std::move(z), true);
    std::vector<double> x;
    x.reserve(z.size());
    for (const auto& e : z) x.push_back(e.real());
    return Array::make(ClassId::Double, d, std::move(x));
  };
  // The delimiters of an option: each character of a text, or each text of a cell array.
  static const auto delimitersOf = [](const Array& v) {
    std::vector<std::string> out;
    if (!v.is(ClassId::Cell) && !v.is(ClassId::String)) {
      const std::string all = escapes(text(v, "Delimiter"));
      for (char16_t c : utf8To16(all)) out.push_back(utf16To8(&c, 1));
      return out;
    }
    for (const std::string& d : cellStrings(v, "Delimiter")) out.push_back(escapes(d));
    return out;
  };

  // [c, position] = textscan(fid or text, format, n, options)
  def("textscan", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    FieldScanner scan;
    size_t k = 1;
    bool strings = false;
    std::string format = "%f";
    static const std::set<std::string> known = {
        "delimiter",  "multipledelimsasone", "headerlines", "whitespace", "commentstyle", "endofline", "returnonerror",
        "emptyvalue", "collectoutput",       "expchars",    "texttype",   "treatasempty", "bufsize"};
    if (a.size() > k && isText(a[k]) && !known.count(lower(a[k].text()))) format = escapes(a[k++].text());
    if (!scan.parse(format)) raise("textscan: unsupported conversion", "EigenKleid:textscan:badFormat");
    if ((k == 1 && a.size() > 1 && !isText(a[1])) ||
        (!format.empty() && std::all_of(scan.columns.begin(), scan.columns.end(),
                                        [](const FieldScanner::Column& c) { return c.type == 'l'; })))
      raise("textscan: the format must be text with conversions", "EigenKleid:textscan:badFormat");
    if (a.size() > k && !isText(a[k])) {
      const double n = a[k].isEmpty() ? -1 : num(a[k]);
      if (n >= 0) scan.limit = n;
      ++k;
    }
    if ((a.size() - k) % 2)
      raise("textscan: options must be given as name and value pairs", "EigenKleid:textscan:badOption");
    for (; k < a.size(); k += 2) {
      const std::string o = lower(text(a[k], "Option"));
      const Array& v = a[k + 1];
      if (o == "delimiter") {
        scan.delimiters = delimitersOf(v);
      } else if (o == "multipledelimsasone") {
        scan.multiple = O::isTrue(v);
      } else if (o == "headerlines") {
        if (!isNumericClass(v.classId()))
          raise("textscan: HeaderLines must be numeric", "EigenKleid:textscan:badOption");
        scan.headerLines = size_t(count(v));
      } else if (o == "whitespace") {
        scan.white = escapes(text(v));
      } else if (o == "commentstyle") {
        const std::vector<std::string> c = cellStrings(v, "CommentStyle");
        if (c.empty() || c.size() > 2)
          raise("textscan: CommentStyle must be one or two texts", "EigenKleid:textscan:badOption");
        scan.commentOpen = c[0];
        if (c.size() > 1) scan.commentClose = c[1];
      } else if (o == "endofline") {
        scan.endOfLine = isText(v) ? escapes(v.text()) : "?";
        if (scan.endOfLine != "\r" && scan.endOfLine != "\n" && scan.endOfLine != "\r\n" && !scan.endOfLine.empty())
          raise("textscan: EndOfLine must be at most one character or '\\r\\n'", "EigenKleid:textscan:badOption");
        if (scan.endOfLine == "\n") scan.endOfLine.clear();
      } else if (o == "returnonerror") {
        scan.stopQuietly = O::isTrue(v);
      } else if (o == "emptyvalue") {
        scan.emptyValue = num(v, "EmptyValue");
      } else if (o == "collectoutput") {
        scan.collect = O::isTrue(v);
      } else if (o == "expchars") {
        scan.exponents = text(v);
      } else if (o == "treatasempty") {
        scan.empties = cellStrings(v, "TreatAsEmpty");
      } else if (o == "texttype") {
        const std::string t = lower(text(v));
        if (t != "char" && t != "string")
          raise("textscan: TextType must be 'char' or 'string'", "EigenKleid:textscan:badOption");
        strings = t == "string";
      } else if (o != "bufsize") {
        raise("textscan: unsupported option '" + o + "'", "EigenKleid:textscan:badOption");
      }
    }
    double position = 0;
    if (a[0].is(ClassId::Char)) {
      const auto& c = a[0].template data<char16_t>();
      position = double(scan.scan(utf16To8(c.data(), c.size())));
    } else if (isText(a[0])) {
      position = double(scan.scan(a[0].text()));
    } else {
      auto it = in.files().open.find(toInt(a[0]));
      if (it == in.files().open.end()) raise("Invalid file identifier", "EigenKleid:FileIO:InvalidFid");
      const bool automatic = scan.columns.empty();
      scanStream(it->second.f, std::isinf(scan.limit), [&](const std::string& s) {
        if (automatic) scan.columns.clear();
        return scan.scan(s);
      });
      position = double(std::ftell(it->second.f));
    }

    // Neighbours of the same class are one output with CollectOutput.
    using Column = FieldScanner::Column;
    std::vector<std::vector<Column*>> groups;
    const auto kind = [](const Column& c) {
      return c.type == 'c' ? std::string("c") : c.isText() ? "s" : c.type + std::to_string(c.bits);
    };
    for (Column& c : scan.columns) {
      if (c.drop) continue;
      if (scan.collect && !groups.empty() && kind(*groups.back()[0]) == kind(c))
        groups.back().push_back(&c);
      else
        groups.push_back({&c});
    }
    std::vector<Array> out;
    for (const auto& g : groups) {
      const Column& c = *g[0];
      const Eigen::Index m = Eigen::Index(c.size());
      const Dims d{m, Eigen::Index(g.size())};
      if (c.type == 'c') {  // a char array with one row for each field
        std::vector<std::u16string> rows(static_cast<size_t>(m));
        size_t w = 0;
        for (const Column* x : g) {
          for (size_t i = 0; i < rows.size(); ++i) {
            rows[i].resize(w, u' ');
            rows[i] += utf8To16(x->texts[i]);
          }
          for (const auto& r : rows) w = std::max(w, r.size());
        }
        std::vector<char16_t> v(size_t(m) * w, u' ');
        for (size_t i = 0; i < rows.size(); ++i)
          for (size_t j = 0; j < rows[i].size(); ++j) v[i + j * size_t(m)] = rows[i][j];
        out.push_back(Array::make(ClassId::Char, {m, Eigen::Index(w)}, std::move(v)));
      } else if (c.isText()) {
        std::vector<std::string> v;
        for (const Column* x : g) v.insert(v.end(), x->texts.begin(), x->texts.end());
        out.push_back(strings ? Array::make(ClassId::String, d, std::move(v)) : cellOfStrings(v, d));
      } else if (c.type != 'f' && c.bits == 64) {
        std::vector<int64_t> v;
        std::vector<uint64_t> u;
        for (const Column* x : g)
          for (uint64_t b : x->integers) c.type == 'd' ? v.push_back(int64_t(b)) : u.push_back(b);
        out.push_back(c.type == 'd' ? Array::make(ClassId::Int64, d, std::move(v))
                                    : Array::make(ClassId::UInt64, d, std::move(u)));
      } else {
        std::vector<std::complex<double>> v;
        for (const Column* x : g) v.insert(v.end(), x->numbers.begin(), x->numbers.end());
        if (c.type != 'f')
          for (auto& x : v) x.imag(0);
        const Array r = complexArray(std::move(v), d);
        const ClassId to = c.type == 'f'   ? (c.bits == 32 ? ClassId::Single : ClassId::Double)
                           : c.type == 'd' ? (c.bits == 8    ? ClassId::Int8
                                              : c.bits == 16 ? ClassId::Int16
                                                             : ClassId::Int32)
                                           : (c.bits == 8    ? ClassId::UInt8
                                              : c.bits == 16 ? ClassId::UInt16
                                                             : ClassId::UInt32);
        out.push_back(to == ClassId::Double ? r : O::convert(r, to));
      }
    }
    const Eigen::Index n = Eigen::Index(out.size());
    return {Array::make(ClassId::Cell, {1, n}, std::move(out)), number(position)};
  });

  // el_dlmread(text, delimiters, first row, first column, last row, last column, empty value); no delimiters: ',',
  // ';', ':' or a tab when the first line has one, or blanks.
  def("el_dlmread", [](In&, Values& a, int) -> Values {
    nargs(a, 7, 7);
    const std::string s = a[0].text();
    std::string delims = escapes(a[1].text());
    double range[4];
    for (size_t k = 0; k < 4; ++k) range[k] = num(a[k + 2]);
    const double empty = num(a[6], "The empty value");
    const NumberReader reader{s};
    std::vector<std::vector<std::complex<double>>> rows;
    size_t width = 0;
    double line = 0;
    for (size_t p = 0; p < s.size();) {
      pollInterrupt();
      size_t e = std::min(s.find('\n', p), s.size());
      const size_t next = e + 1;
      if (e > p && s[e - 1] == '\r') --e;
      const auto skip = [&] {
        while (p < e && (s[p] == ' ' || s[p] == '\t') && delims.find(s[p]) == std::string::npos) ++p;
      };
      if (s.find_first_not_of(" \t", p) >= e) {  // blank lines do not count
        p = next;
        continue;
      }
      if (line++ < range[0]) {
        p = next;
        continue;
      }
      if (line > range[2] + 1) break;
      if (delims.empty()) {
        const std::string l = s.substr(p, e - p);
        delims = " ";
        for (const char* d : {"\t", ":", ";", ","})
          if (l.find(d) != std::string::npos) delims = d;
      }
      const bool blanks = delims == " ";
      const auto skipAll = [&] {
        while (p < e && (s[p] == ' ' || s[p] == '\t')) ++p;
      };
      rows.emplace_back();
      if (blanks) skipAll();
      for (double column = 0; p < e; ++column) {
        skip();
        std::complex<double> z = empty;
        if (p < e && delims.find(s[p]) == std::string::npos) {
          const size_t start = p;
          const bool ok = reader.read(p, e, z);
          skip();
          if (!ok || (p < e && delims.find(s[p]) == std::string::npos)) {
            const size_t to = std::min(s.find_first_of(delims, start), e);
            if (column >= range[1] && column <= range[3])
              raise("dlmread: '" + s.substr(start, std::min<size_t>(to - start, 40)) + "' in row " +
                        std::to_string(size_t(line)) + ", field " + std::to_string(size_t(column) + 1) +
                        " is not a number",
                    "EigenKleid:dlmread:badNumber");
            p = to;
          }
        }
        if (p < e) ++p;
        if (blanks) skipAll();
        if (column >= range[1] && column <= range[3]) rows.back().push_back(z);
      }
      width = std::max(width, rows.back().size());
      p = next;
    }
    if (width == 0) return one(Array());
    std::vector<std::complex<double>> v(rows.size() * width, empty);
    for (size_t i = 0; i < rows.size(); ++i)
      for (size_t j = 0; j < rows[i].size(); ++j) v[i + j * rows.size()] = rows[i][j];
    return one(complexArray(std::move(v), {Eigen::Index(rows.size()), Eigen::Index(width)}));
  });

  // [message, number] = ferror(fid, 'clear')
  def("ferror", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 2);
    auto it = isText(a[0]) ? in.files().open.end() : in.files().open.find(toInt(a[0], "File identifier"));
    if (it == in.files().open.end())
      raise("Invalid file identifier. Use fopen to generate a valid file identifier", "EigenKleid:FileIO:InvalidFid");
    if (a.size() > 1 && lower(text(a[1], "Option")) != "clear")
      raise("ferror: the option must be 'clear'", "EigenKleid:ferror:badOption");
    const bool failed = std::ferror(it->second.f) != 0;
    if (a.size() > 1) std::clearerr(it->second.f);
    return {Array::chars(failed ? "The last input or output operation failed" : ""), number(failed ? -1 : 0)};
  });

  static constexpr const char functions[] = R"EL(
function d = dlmread(file, varargin)
  el_check(nargin <= 7, 'dlmread', 'too many input arguments');
  empty = 0; k = find(cellfun(@(x) (ischar(x) || isstring(x)) && strcmpi(x, 'emptyvalue'), varargin), 1);
  if ~isempty(k)
    el_check(k < numel(varargin), 'dlmread', 'the empty value is missing'); empty = varargin{k+1}; varargin(k:k+1) = [];
  end
  delim = ''; r = [0 0 Inf Inf];
  if ~isempty(varargin) && (ischar(varargin{1}) || isstring(varargin{1})), delim = char(varargin{1}); varargin(1) = []; end
  if isscalar(varargin)
    r = el_cellrange(varargin{1});
  elseif numel(varargin) > 1
    el_check(isscalar(varargin{1}) && isscalar(varargin{2}), 'dlmread', 'the row and column offsets must be scalars');
    r(1:2) = [varargin{1:2}]; if numel(varargin) > 2, r = el_cellrange(varargin{3}); end
  end
  el_check(all(r >= 0 & (r == floor(r))), 'dlmread', 'the offsets must be nonnegative integers');
  if ischar(file) || isstring(file), t = fileread(char(file)); else, t = fread(file, Inf, '*char').'; end
  d = el_dlmread(t, delim, r(1), r(2), r(3), r(4), empty);
end
% [r1 c1 r2 c2] from such a vector or from a spreadsheet range such as 'B2:C7' or 'B2..C7'.
function r = el_cellrange(x)
  if ischar(x) || isstring(x)
    t = regexp(upper(char(x)), '^([A-Z]+)(\d+)(:|\.\.)([A-Z]+)(\d+)$', 'tokens', 'once');
    el_check(~isempty(t), 'dlmread', 'the range is not valid'); c = @(s) polyval(s - 'A' + 1, 26) - 1;
    r = [str2double(t{2}) - 1, c(t{1}), str2double(t{5}) - 1, c(t{4})];
  else
    el_check(isnumeric(x) && numel(x) == 4, 'dlmread', 'the range must be [r1 c1 r2 c2]'); r = double(x(:).');
  end
end
function d = csvread(file, varargin)
  el_check(nargin < 5, 'csvread', 'too many input arguments'); d = dlmread(file, ',', varargin{:});
end
function csvwrite(file, x, varargin)
  el_check(nargin > 1 && nargin < 5, 'csvwrite', 'a file name, a matrix and two offsets are the inputs');
  dlmwrite(file, x, ',', varargin{:});
end
function dlmwrite(file, x, varargin)
  el_check(nargin > 1 && (isnumeric(x) || ischar(x) || islogical(x)) && ismatrix(x), 'dlmwrite', ...
           'a file name and a matrix are needed');
  o = varargin; delim = ','; first = [0 0]; precision = 5; nl = sprintf('\n'); mode = 'w';
  isname = @(c, n) (ischar(c) || isstring(c)) && strcmpi(c, n);
  k = cellfun(@(c) isname(c, '-append'), o); if any(k), mode = 'a'; o(k) = []; end
  names = {'delimiter', 'newline', 'roffset', 'coffset', 'precision'};
  if ~isempty(o) && ~any(cellfun(@(n) isname(o{1}, n), names))
    delim = char(o{1}); o(1) = []; k = 1;
    while k < 3 && ~isempty(o) && isnumeric(o{1}), first(k) = o{1}; o(1) = []; k = k + 1; end
  end
  el_check(mod(numel(o), 2) == 0, 'dlmwrite', 'options must be given as name and value pairs');
  for k = 1:2:numel(o)
    v = o{k+1};
    switch lower(char(o{k}))
      case 'delimiter', delim = char(v);
      case 'newline'
        j = find(strcmpi(char(v), {'unix', 'pc', 'mac'})); if isempty(j), nl = sprintf(char(v)); else, e = {'\n', '\r\n', '\r'}; nl = sprintf(e{j}); end
      case 'roffset', first(1) = v;
      case 'coffset', first(2) = v;
      case 'precision', precision = v;
      otherwise, error('EigenKleid:dlmwrite:badOption', 'dlmwrite: the option ''%s'' is not supported', char(o{k}));
    end
  end
  if isnumeric(precision), p = sprintf('%%.%dg', precision); else, p = char(precision); end
  delim = strrep(sprintf(delim), '%', '%%'); x = full(x); y = double(x); if isa(x, 'int64') || isa(x, 'uint64'), y = x; p = '%d'; end
  if ischar(x) && isnumeric(precision), p = '%c'; end
  [m, n] = size(y); pad = repmat(delim, 1, first(2));
  if ~isreal(y), z = reshape([real(y(:)).'; imag(y(:)).'], [2 m n]); y = reshape(permute(z, [1 3 2]), 2 * n, m); p = [p, strrep(p, '%', '%+'), 'i']; else, y = y.'; end
  row = [pad, strjoin(repmat({p}, 1, n), delim), nl]; t = '';
  if first(1) > 0, t = repmat(sprintf([repmat(delim, 1, first(2) + max(n, 1) - 1), nl]), 1, first(1)); end
  if isempty(y), t = [t, sprintf(nl)]; else, t = [t, sprintf(row, y)]; end
  if isnumeric(file), id = file; else, id = fopen(char(file), mode); el_check(id >= 0, 'dlmwrite', 'the file cannot be opened'); done = onCleanup(@() fclose(id)); end
  fwrite(id, t, 'uint8');
end
% Shows the text of files; a name without a dot can be a function file.
function type(varargin)
  el_check(nargin > 0, 'type', 'a file name is needed');
  for k = 1:nargin
    f = char(varargin{k}); e = exist(f);
    if e == 5
      fprintf('''%s'' is a built-in function.\n', f);
    else
      w = which(f); if el_intoolbox(w), f = w; end
      if exist([f '.m'], 'file') == 2, f = [f '.m']; elseif exist(f, 'file') ~= 2, error('EigenKleid:type:notFound', 'type: file ''%s'' not found', f); end
      fprintf('\n%s\n', fileread(f));
    end
  end
end
)EL";
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers && Config::files)
    in.addScriptFunctions(functions);
}

}  // namespace internal
}  // namespace EigenKleid

#endif
