// Eigenkleid: builtin functions of Interpreter<Config>: classes, construction, shape, cells, structs, text, errors.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Library_H
#define Eigenkleid_Library_H

#include "Interpreter.h"
#include "Regex.h"
#include <cctype>
#include <chrono>
#include <cstring>
#include <numeric>
#include <thread>

namespace Eigenkleid {
namespace internal {

void serialize(const Array& a, std::string& s);

template <typename Config>
struct Lib {
  using In = Interpreter<Config>;
  using Values = std::vector<Array>;
  using O = Ops<Config>;
  using X = Indexing<Config>;

  // ---- argument helpers ----

  static void nargs(const Values& a, size_t lo, size_t hi) {
    if (a.size() < lo) raise("Not enough input arguments", "Eigenkleid:minrhs");
    if (a.size() > hi) raise("Too many input arguments", "Eigenkleid:maxrhs");
  }
  static bool isCellText(const Array& a) {
    if (!a.is(ClassId::Cell)) return false;
    for (const Array& e : a.data<Array>())
      if (!(e.is(ClassId::Char) && e.rows() <= 1) && !(e.is(ClassId::String) && e.numel() == 1)) return false;
    return true;
  }
  static std::string numberText(double x) { return O::numberText(x); }
  static const std::set<std::string>& keywords() {
    static const std::set<std::string> words = {
        "break",  "case", "catch",     "classdef", "continue",   "else",   "elseif", "end",    "for", "function",
        "global", "if",   "otherwise", "parfor",   "persistent", "return", "spmd",   "switch", "try", "while"};
    return words;
  }
  static constexpr size_t maxNameLength = 2048;
  // Whether s can be the name of a variable.
  static bool isName(const std::string& s) {
    if (s.empty() || s.size() > maxNameLength || !std::isalpha(static_cast<unsigned char>(s[0]))) return false;
    for (char c : s)
      if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    return !keywords().count(s);
  }
  static bool isText(const Array& a) {
    return (a.is(ClassId::Char) && a.rows() <= 1 && a.ndims() == 2) || (a.is(ClassId::String) && a.numel() == 1);
  }
  static std::string text(const Array& a, const char* what = "Argument") {
    if (!isText(a))
      raise(std::string(what) + " must be a character vector or a string scalar", "Eigenkleid:invalidType");
    return a.text();
  }
  static double num(const Array& a, const char* what = "Argument") {
    if (!isArithmeticClass(a.classId()) || a.numel() < 1)
      raise(std::string(what) + " must be a numeric scalar", "Eigenkleid:invalidType");
    return a.elementAs<double>(0);
  }
  // The nearest int, and the smallest one for NaN.
  static int toInt(const Array& a, const char* what = "Argument") {
    const double d = num(a, what), least = std::numeric_limits<int>::min(), most = std::numeric_limits<int>::max();
    return d > least ? int(std::min(d, most)) : int(least);
  }
  // The offset of a diagonal; a very large one is past each matrix.
  static Eigen::Index diagonal(const Array& a) {
    const double k = num(a, "Diagonal offset");
    if (k != std::floor(k))
      raise("K-th diagonal input must be an integer scalar", "Eigenkleid:diag:kthDiagInputNotInteger");
    return Eigen::Index(std::min(std::max(k, -9e15), 9e15));
  }
  // diag, triu and tril put zeros next to the elements, and no object is a zero.
  static void requireZero(const Array& a, const char* name) {
    if (a.is(ClassId::Object))
      raise(std::string("Undefined function '") + name + "' for input arguments of type '" + a.className() + "'",
            "Eigenkleid:UndefinedFunction");
  }
  static Eigen::Index count(const Array& a, const char* what = "Size") {
    if (a.isEmpty() && a.is(ClassId::Double)) return 0;
    if (a.numel() != 1 || a.isComplex() || !isArithmeticClass(a.classId()))
      raise(std::string(what) + " inputs must be real scalars", "Eigenkleid:NonScalarInput");
    double d = num(a, what);
    if (std::isnan(d)) raise(std::string(what) + " inputs must be integers", "Eigenkleid:NonIntegerInput");
    if (d != std::floor(d)) raise(std::string(what) + " inputs must be integers", "Eigenkleid:NonIntegerInput");
    return d < 0 ? 0 : Eigen::Index(std::min(d, 9e15));
  }
  static std::chrono::steady_clock::time_point& ticTime() {
    static thread_local std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
    return t;
  }
  // An index output of a builtin, from a 0-based position.
  static double pos(double zeroBased) { return zeroBased + Config::indexBase; }
  static Array boolean(bool b) { return Array::logical(b); }
  static Array number(double d) { return Array::scalar(d); }
  static Values one(Array a) { return Values{std::move(a)}; }

  static bool classFromName(const std::string& n, ClassId& c) {
    static const std::pair<const char*, ClassId> names[] = {
        {"double", ClassId::Double}, {"single", ClassId::Single}, {"logical", ClassId::Logical},
        {"char", ClassId::Char},     {"int8", ClassId::Int8},     {"uint8", ClassId::UInt8},
        {"int16", ClassId::Int16},   {"uint16", ClassId::UInt16}, {"int32", ClassId::Int32},
        {"uint32", ClassId::UInt32}, {"int64", ClassId::Int64},   {"uint64", ClassId::UInt64},
        {"cell", ClassId::Cell},     {"struct", ClassId::Struct}, {"function_handle", ClassId::FunctionHandle},
        {"string", ClassId::String}};
    for (const auto& p : names)
      if (n == p.first) {
        c = p.second;
        return true;
      }
    return false;
  }

  static void requireClassEnabled(ClassId c) {
    if (c == ClassId::Single || isIntegerClass(c)) {
      if constexpr (!Config::integers) raise(std::string("Class ") + className(c) + " is disabled in this build");
    }
  }

  // Dimensions from size arguments: (), (n), ([m n ...]), (m, n, ...), optionally followed by a class name or 'like',
  // x.
  static Dims sizeArgs(const Values& a, size_t start, ClassId& cls, bool& cplx) {
    size_t end = a.size();
    cplx = false;
    if (end > start && isText(a[end - 1]) && !(end >= start + 2 && isText(a[end - 2]) && a[end - 2].text() == "like")) {
      std::string n = a[end - 1].text();
      if (!classFromName(n, cls)) raise("Invalid class name '" + n + "'", "Eigenkleid:invalidClassName");
      requireClassEnabled(cls);
      --end;
    } else if (end >= start + 2 && isText(a[end - 2]) && a[end - 2].text() == "like") {
      cls = a[end - 1].classId();
      cplx = a[end - 1].isComplex();
      end -= 2;
    }
    if (end == start) return {1, 1};
    if (end == start + 1) {
      const Array& s = a[start];
      if (!isArithmeticClass(s.classId()) || s.isComplex())
        raise("Size inputs must be real numeric values", "Eigenkleid:invalidSizeInput");
      if (s.numel() == 1) {
        Eigen::Index n = count(s);
        return {n, n};
      }
      if (s.numel() > mostDims) raise("Size vector has too many elements", "Eigenkleid:getReshapeDims:sizeVector");
      Dims d;
      for (Eigen::Index k = 0; k < s.numel(); ++k) d.push_back(count(Array::scalar(s.elementAs<double>(k))));
      if (d.size() < 2) raise("Size vector must have at least two elements", "Eigenkleid:getReshapeDims:sizeVector");
      return d;
    }
    Dims d;
    for (size_t k = start; k < end; ++k) d.push_back(count(a[k]));
    return d;
  }

  static Array filled(ClassId c, const Dims& d, double v, bool cplx = false) {
    Array a = Array::zeros(c, d, cplx);
    if (v == 0) return a;
    a.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      auto& data = a.mutableData<T>();
      T x = castScalar<T>(v);
      for (T& e : data) e = x;
      return 0;
    });
    return a;
  }

  // First dimension (0-based) whose length is not 1.
  static size_t defaultDim(const Array& a) {
    for (size_t k = 0; k < a.dims().size(); ++k)
      if (a.dims()[k] != 1) return k;
    return 0;
  }
  // Each dimension of an array beyond its last one has the length 1, so a very large number gives this one.
  static constexpr double mostDims = 65536;
  static size_t dimArg(const Array& a) {
    if (!isArithmeticClass(a.classId()) || a.isComplex() || a.numel() != 1)
      raise("Dimension argument must be a positive integer scalar",
            "Eigenkleid:getdimarg:dimensionMustBePositiveInteger");
    double d = a.elementAs<double>(0);
    if (!(d >= 1) || d != std::floor(d) || d > 1e9)
      raise("Dimension argument must be a positive integer scalar",
            "Eigenkleid:getdimarg:dimensionMustBePositiveInteger");
    return size_t(std::min(d, mostDims)) - 1;
  }
  // A dimension scalar, a vector of distinct dimensions (vecdim), or 'all' (every dimension of x); 0-based.
  static std::vector<size_t> dimsArg(const Array& a, const Array& x) {
    if (isText(a)) {
      if (lower(a.text()) != "all") raise("Invalid option '" + a.text() + "'", "Eigenkleid:invalidOption");
      std::vector<size_t> all(x.dims().size());
      std::iota(all.begin(), all.end(), size_t(0));
      return all;
    }
    if (!isArithmeticClass(a.classId()) || a.isComplex() || a.isEmpty() || !a.isVector())
      raise("Dimension argument must be a positive integer scalar or a vector of unique positive integers",
            "Eigenkleid:getdimarg:invalidDim");
    std::vector<size_t> dims;
    for (double d : a.convertedTo<double>()) {
      if (!(d >= 1) || d != std::floor(d) || d > 1e9)
        raise("Dimension argument must be a positive integer scalar or a vector of unique positive integers",
              "Eigenkleid:getdimarg:invalidDim");
      if (std::find(dims.begin(), dims.end(), size_t(d) - 1) != dims.end())
        raise("Vector of dimensions must not contain repeated elements", "Eigenkleid:getdimarg:vecDimsMustBeUnique");
      dims.push_back(size_t(d) - 1);
    }
    for (size_t k = 0; k < dims.size(); ++k) dims[k] = std::min(dims[k], size_t(mostDims) + k);  // they stay distinct
    return dims;
  }
  static std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
  }
  // x with its dimensions in the order perm (0-based); perm holds each dimension of x at least once.
  static Array permuted(const Array& x, const std::vector<size_t>& perm) {
    size_t nd = perm.size();
    Dims out(nd);
    for (size_t k = 0; k < nd; ++k) out[k] = x.dim(perm[k]);
    std::vector<Eigen::Index> stride(nd, 1);
    for (size_t k = 1; k < nd; ++k) stride[k] = stride[k - 1] * x.dim(k - 1);
    std::vector<Eigen::Index> src(static_cast<size_t>(numelOf(out))), sub(nd, 0);
    for (size_t t = 0; t < src.size(); ++t) {
      Eigen::Index lin = 0;
      for (size_t k = 0; k < nd; ++k) lin += sub[k] * stride[perm[k]];
      src[t] = lin;
      for (size_t k = 0; k < nd; ++k) {
        if (++sub[k] < out[k]) break;
        sub[k] = 0;
      }
    }
    return X::gather(x, src, out);
  }
  // x with the order along dimension dim reversed.
  static Array flip(const Array& x, size_t dim) {
    size_t nd = std::max(x.dims().size(), dim + 1);
    std::vector<Eigen::Index> src(static_cast<size_t>(x.numel())), sub(nd, 0);
    std::vector<Eigen::Index> stride(nd, 1);
    for (size_t k = 1; k < nd; ++k) stride[k] = stride[k - 1] * x.dim(k - 1);
    for (size_t t = 0; t < src.size(); ++t) {
      Eigen::Index lin = 0;
      for (size_t k = 0; k < nd; ++k) lin += (k == dim ? x.dim(k) - 1 - sub[k] : sub[k]) * stride[k];
      src[t] = lin;
      for (size_t k = 0; k < nd; ++k) {
        if (++sub[k] < x.dim(k)) break;
        sub[k] = 0;
      }
    }
    return X::gather(x, src, x.dims());
  }
  // Prepares a reduction over several dimensions: returns x with those dimensions merged into dimension 0, so that a
  // reduction along dimension 0 gives the values of the result; 'shape' receives the dimensions of the result.
  static Array mergedForReduction(const Array& x, const std::vector<size_t>& dims, Dims& shape) {
    size_t nd = x.dims().size();
    for (size_t d : dims) nd = std::max(nd, d + 1);
    std::vector<size_t> perm(dims.begin(), dims.end());
    Dims rest{1};
    shape.assign(nd, 1);
    for (size_t k = 0; k < nd; ++k)
      if (std::find(dims.begin(), dims.end(), k) == dims.end()) {
        perm.push_back(k);
        rest.push_back(x.dim(k));
        shape[k] = x.dim(k);
      }
    Eigen::Index merged = 1;
    for (size_t d : dims) merged *= x.dim(d);
    rest[0] = merged;
    bool inOrder = true;
    for (size_t k = 0; k < perm.size(); ++k) inOrder = inOrder && perm[k] == k;
    Array y = inOrder ? x : permuted(x, perm);
    if (rest.size() < 2) rest.push_back(1);
    y.reshape(rest);
    return y;
  }
  // Merges the dimensions dims of x into the first of them, for a function that keeps the size of x. The result is that
  // dimension; position, when given, receives the 0-based positions of the elements in x.
  static size_t mergeInPlace(Array& x, std::vector<size_t> dims, std::vector<double>* position = nullptr) {
    if (position) {
      position->resize(size_t(x.numel()));
      std::iota(position->begin(), position->end(), 0.0);
    }
    if (dims.size() == 1) return dims[0];
    std::sort(dims.begin(), dims.end());
    const size_t first = dims[0], nd = x.dims().size();
    if (first >= nd) return first;
    Dims shape = x.dims();
    std::vector<size_t> perm;
    for (size_t k = 0; k < first; ++k) perm.push_back(k);
    shape[first] = 1;
    for (size_t k : dims) {
      if (k >= nd) continue;
      perm.push_back(k);
      shape[k] = 1;
      shape[first] *= x.dim(k);
    }
    for (size_t k = first + 1; k < nd; ++k)
      if (std::find(dims.begin(), dims.end(), k) == dims.end()) perm.push_back(k);
    if (position) {
      const Array at = Array::make(ClassId::Double, x.dims(), std::move(*position));
      *position = permuted(at, perm).template convertedTo<double>();
    }
    x = permuted(x, perm);
    x.reshape(shape);
    return first;
  }
  // A reduction f(x, dim) over a dimension list; f reduces along one 0-based dimension.
  template <typename F>
  static Values reduceOver(const Array& x, const std::vector<size_t>& dims, F f) {
    if (dims.size() == 1) return f(x, dims[0]);
    Dims shape;
    Array y = mergedForReduction(x, dims, shape);
    Values r = f(y, 0);
    for (Array& v : r)
      if (v.numel() == numelOf(shape)) v.reshape(shape);
    return r;
  }
  // Options of sum, prod and mean: a dimension (scalar, vecdim or 'all'), then output type, NaN flag and weights.
  struct ReduceOptions {
    std::vector<size_t> dims;
    bool haveDim = false, omitNan = false, haveWeights = false;
    std::string outType = "default";
    Array weights;
  };
  static ReduceOptions reduceOptions(const Values& a, const Array& x, bool allowWeights) {
    ReduceOptions o;
    size_t i = 1;
    if (a.size() > 1 && (!isText(a[1]) || lower(a[1].text()) == "all")) {
      o.dims = dimsArg(a[1], x);
      o.haveDim = true;
      i = 2;
    }
    bool haveType = false, haveNan = false;
    for (; i < a.size(); ++i) {
      if (!isText(a[i])) raise("Options must be character vectors or string scalars", "Eigenkleid:invalidOption");
      std::string s = lower(a[i].text());
      if (s == "default" || s == "double" || s == "native") {
        if (haveType) raise("The output type can be given only once", "Eigenkleid:invalidOption");
        haveType = true;
        o.outType = s;
      } else if (s == "includenan" || s == "omitnan" || s == "includemissing" || s == "omitmissing") {
        if (haveNan) raise("The missing value flag can be given only once", "Eigenkleid:invalidOption");
        haveNan = true;
        o.omitNan = s == "omitnan" || s == "omitmissing";
      } else if (allowWeights && s == "weights") {
        if (o.haveWeights || i + 1 >= a.size()) raise("Weights must be given once, followed by a value");
        o.weights = a[++i];
        o.haveWeights = true;
      } else {
        raise("Invalid option '" + a[i].text() + "'", "Eigenkleid:invalidOption");
      }
    }
    if (!o.haveDim) o.dims = {defaultDim(x)};
    return o;
  }
  // Matches a name against a pattern with '*' wildcards.
  static bool globMatch(const std::string& p, const std::string& s) {
    size_t i = 0, j = 0, star = std::string::npos, mark = 0;
    while (j < s.size()) {
      if (i < p.size() && p[i] == s[j]) {
        ++i;
        ++j;
      } else if (i < p.size() && p[i] == '*') {
        star = i++;
        mark = j;
      } else if (star != std::string::npos) {
        i = star + 1;
        j = ++mark;
      } else {
        return false;
      }
    }
    while (i < p.size() && p[i] == '*') ++i;
    return i == p.size();
  }
  static void requireFloat(const Array& a, const char* name) {
    if (!isFloatClass(a.classId()))
      raise(std::string("Invalid data type. Input to ") + name + " must be single or double",
            "Eigenkleid:" + std::string(name) + ":inputType");
  }

  static std::vector<std::string> cellStrings(const Array& a, const char* what) {
    std::vector<std::string> out;
    if (a.is(ClassId::Cell)) {
      // The texts can share their storage, and the copies do not.
      size_t total = 0;
      for (const Array& x : a.data<Array>()) checkText(total += x.textSize());
      for (const Array& x : a.data<Array>()) out.push_back(text(x, what));
    } else if (a.is(ClassId::String)) {
      out = a.data<std::string>();
    } else {
      out.push_back(text(a, what));
    }
    return out;
  }

  static Array cellOfStrings(const std::vector<std::string>& v, Dims d) {
    std::vector<Array> c;
    for (const auto& s : v) c.push_back(Array::chars(s));
    return Array::make(ClassId::Cell, std::move(d), std::move(c));
  }

  static Array charRows(const std::vector<std::string>& rows) {
    std::vector<std::u16string> r;
    for (const auto& s : rows) r.push_back(utf8To16(s));
    return charRows(r);
  }

  static Array charRows(const std::vector<std::u16string>& r) {
    size_t w = 0;
    for (const auto& s : r) w = std::max(w, s.size());
    Eigen::Index R = Eigen::Index(r.size()), C = Eigen::Index(w);
    checkSize({R, C});
    std::vector<char16_t> d(static_cast<size_t>(R * C), u' ');
    for (Eigen::Index i = 0; i < R; ++i)
      for (size_t j = 0; j < r[size_t(i)].size(); ++j) d[size_t(i + Eigen::Index(j) * R)] = r[size_t(i)][j];
    return Array::make(ClassId::Char, {R, C}, std::move(d));
  }

  // The texts of a cell array, a string array or the rows of a char matrix.
  static std::vector<std::string> textRows(const Array& a, const char* what = "Text") {
    if (!a.is(ClassId::Char) || a.rows() <= 1) return cellStrings(a, what);
    if (a.ndims() > 2) raise(std::string(what) + " must have two dimensions", "Eigenkleid:invalidType");
    std::vector<std::string> out;
    for (const std::u16string& s : charMatrixRows(a)) out.push_back(utf16To8(s.data(), s.size()));
    return out;
  }
  static std::vector<std::u16string> charMatrixRows(const Array& a) {
    const auto& d = a.data<char16_t>();
    const size_t m = size_t(a.rows());
    checkText(m);
    std::vector<std::u16string> rows(m);
    for (size_t k = 0; k < d.size(); ++k) rows[k % m] += d[k];
    return rows;
  }

  // Rows of char for an input: the rows of a matrix, or the elements of a cell array; an empty input gives an empty
  // row.
  static void appendCharRows(const Array& x, bool emptyRow, std::vector<std::u16string>& rows) {
    if (x.is(ClassId::Cell) && x.numel() > 0) {
      size_t total = 0;
      for (const Array& e : x.data<Array>()) checkText(total += e.textSize());
      for (const Array& e : x.data<Array>()) appendCharRows(e, true, rows);
    } else if (x.is(ClassId::String) && x.numel() > 0) {
      for (const std::string& s : x.data<std::string>()) rows.push_back(utf8To16(s));
    } else if (x.numel() == 0) {
      if (emptyRow) rows.emplace_back();
    } else {
      if (x.ndims() > 2) raise("char: the inputs must have two dimensions", "Eigenkleid:char:badInput");
      for (std::u16string& s : charMatrixRows(O::convert(x, ClassId::Char))) rows.push_back(std::move(s));
    }
  }

  // ---- printf-style formatting ----

  static std::string escapes(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
      if (s[i] != '\\' || i + 1 == s.size()) {
        out += s[i];
        continue;
      }
      char c = s[++i];
      switch (c) {
        case 'n':
          out += '\n';
          break;
        case 't':
          out += '\t';
          break;
        case 'r':
          out += '\r';
          break;
        case 'a':
          out += '\a';
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'v':
          out += '\v';
          break;
        case '\\':
        case '"':
          out += c;
          break;
        case 'x': {
          unsigned v = 0;
          size_t k = 0;
          while (k < 4 && i + 1 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1]))) {
            v = v * 16 + unsigned(std::isdigit(static_cast<unsigned char>(s[i + 1]))
                                      ? s[i + 1] - '0'
                                      : (std::tolower(s[i + 1]) - 'a' + 10));
            ++i;
            ++k;
          }
          appendUtf8(out, char32_t(v));
          break;
        }
        default:
          if (c >= '0' && c <= '7') {
            unsigned v = unsigned(c - '0');
            for (int k = 0; k < 2 && i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '7'; ++k)
              v = v * 8 + unsigned(s[++i] - '0');
            appendUtf8(out, char32_t(v));
          } else {
            out += '\\';
            out += c;
          }
      }
    }
    return out;
  }

  struct Item {
    bool isText;
    double value;
    std::string text;
    int64_t whole = 0;   // the exact value of a 64-bit integer; wide tells its kind
    int wide = 0;        // 1 for int64, 2 for uint64
    size_t at = 0;       // the bytes of the text that conversions of single characters have used
    bool first = true;   // whether the item starts an argument
    bool named = false;  // a member of an enumeration

    // The next character of the text.
    char32_t next() {
      const size_t start = at++;
      while (at < text.size() && (text[at] & 0xC0) == 0x80) ++at;
      const std::u16string u = utf8To16(text.substr(start, at - start));
      return u.size() == 2 ? 0x10000 + ((char32_t(u[0]) - 0xD800) << 10) + (char32_t(u[1]) - 0xDC00)
                           : char32_t(u.at(0));
    }
  };

  static std::vector<const ClassObject*> labels(const Array& a) {
    std::vector<const ClassObject*> out;
    if (a.is(ClassId::Object) && !a.isEmpty())
      for (const ObjectPtr& p : a.data<ObjectPtr>())
        if (auto* o = dynamic_cast<const ClassObject*>(p.get()); o && !o->label.empty()) out.push_back(o);
    return out;
  }
  static void items(const Array& a, std::vector<Item>& out) {
    if (a.isComplexInteger()) return items(a.integerPart(false), out);  // the real parts, as for floats
    if (a.is(ClassId::Object) && a.isEmpty()) return;
    if (a.is(ClassId::Char)) {  // a matrix gives its characters in column order
      const auto& c = a.data<char16_t>();
      out.push_back({true, 0, utf16To8(c.data(), c.size())});
    } else if (a.is(ClassId::String)) {
      for (const auto& s : a.data<std::string>()) out.push_back({true, 0, s});
    } else if (const auto names = labels(a); !names.empty()) {  // members of an enumeration: a name, or the number
      for (const ClassObject* o : names) {
        out.push_back({o->base.isEmpty(), o->base.isEmpty() ? 0.0 : o->base.scalarDouble(), o->label});
        out.back().named = true;
      }
    } else if (std::vector<std::string> texts; arrayObject(a) && a.object()->texts(texts)) {  // dates, categories
      for (std::string& s : texts) out.push_back({true, 0, std::move(s)});
    } else if (a.is(ClassId::Cell) || a.is(ClassId::Struct) || a.is(ClassId::FunctionHandle)) {
      raise(std::string("Function is not defined for '") + a.className() + "' inputs",
            "Eigenkleid:printf:invalidInputType");
    } else if (a.is(ClassId::Int64)) {
      for (int64_t v : a.data<int64_t>()) out.push_back({false, double(v), std::string(), v, 1});
    } else if (a.is(ClassId::UInt64)) {
      for (uint64_t v : a.data<uint64_t>()) out.push_back({false, double(v), std::string(), int64_t(v), 2});
    } else {
      for (double v : a.convertedTo<double>()) out.push_back({false, v, std::string()});
    }
  }

  // Whether a number is the code of a char.
  static bool isCharCode(double v) { return v == std::floor(v) && v >= 0 && v <= 0xFFFF; }
  // A text with the width, the precision and the '-' flag of a conversion, which count characters.
  static std::string padded(const std::string& spec, std::string t) {
    const size_t digits = std::min(spec.find_first_not_of("%-+ #0"), spec.size()), dot = spec.find('.', digits);
    const auto count = [](const std::string& s) {
      return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; }));
    };
    if (dot != std::string::npos) {
      const long most = std::atol(spec.c_str() + dot + 1);
      size_t k = 0;
      for (long n = 0; k < t.size(); ++k)
        if ((t[k] & 0xC0) != 0x80 && n++ == most) break;
      t.resize(k);
    }
    const size_t width = size_t(std::max(0L, std::atol(spec.substr(digits, dot - digits).c_str()))), n = count(t);
    if (n >= width) return t;
    return spec.substr(0, digits).find('-') == std::string::npos ? std::string(width - n, ' ') + t
                                                                 : t + std::string(width - n, ' ');
  }

  // %s takes the longest run of character codes from the next number of an array as one text; the other conversions
  // take one element, or one character of a text.
  static std::string format(const std::string& fmtIn, const Values& args, size_t start) {
    std::string fmt = escapes(fmtIn);
    std::vector<Item> list;
    for (size_t k = start; k < args.size(); ++k) {
      const size_t from = list.size();
      items(args[k], list);
      for (size_t i = from + 1; i < list.size(); ++i) list[i].first = false;
    }
    std::string out;
    size_t next = 0;
    bool any = !list.empty();
    std::string piece;
    while (true) {
      pollInterrupt();
      bool consumed = false;
      for (size_t i = 0; i < fmt.size(); ++i) {
        if (fmt[i] != '%') {
          out += fmt[i];
          continue;
        }
        if (i + 1 < fmt.size() && fmt[i + 1] == '%') {
          out += '%';
          ++i;
          continue;
        }
        size_t j = i + 1;
        std::string spec = "%";
        while (j < fmt.size() && std::strchr("-+ #0", fmt[j])) spec += fmt[j++];
        checkText(out.size());
        const auto checkWidth = [](double w) {
          if (!(std::abs(w) <= std::min(maxElements(), 2147483647.0)))
            raise("The width or precision of a conversion is not valid", "Eigenkleid:printf:invalidWidth");
        };
        auto numberPart = [&]() {
          if (j < fmt.size() && fmt[j] == '*') {
            ++j;
            if (next < list.size() && list[next].named && list[next].isText)
              raise("An object cannot give the width of a conversion", "Eigenkleid:printf:invalidInputType");
            const double w = next < list.size() && !list[next].isText ? list[next++].value : 0;
            checkWidth(w);
            spec += std::to_string(int(w));
            consumed = true;
          } else {
            const size_t from = j;
            while (j < fmt.size() && std::isdigit(static_cast<unsigned char>(fmt[j]))) spec += fmt[j++];
            checkWidth(std::strtod(fmt.substr(from, j - from).c_str(), nullptr));
          }
        };
        numberPart();
        if (j < fmt.size() && fmt[j] == '.') {
          spec += fmt[j++];
          numberPart();
        }
        while (j < fmt.size() && std::strchr("lhLqjzt", fmt[j])) ++j;
        if (j >= fmt.size()) {
          out += spec;
          break;
        }
        char conv = fmt[j];
        i = j;
        if (next >= list.size()) {
          if (any) return out;
          continue;
        }
        if (!std::strchr("dicsfeEgGxXou", conv)) {
          out += spec + conv;
          continue;
        }
        Item& it = list[next];
        consumed = true;
        if ((it.isText || it.named) && (conv == 's' || it.text.empty())) {
          if (conv == 's' || conv == 'c') out += padded(spec, it.text.substr(it.at));
          ++next;
          continue;
        }
        if (it.named && (it.isText || conv == 'c'))
          raise("An object of an enumeration or class can be converted to text only with %s",
                "Eigenkleid:printf:invalidInputType");
        // The other conversions take one character of a text, and leave the rest for the next conversion.
        double v = it.isText ? double(it.next()) : it.value;
        if (!it.isText || it.at >= it.text.size()) ++next;
        if ((conv == 'c' || conv == 's') && isCharCode(v)) {
          std::u16string c(1, char16_t(v));
          if (conv == 's')
            for (; next < list.size() && !list[next].isText && !list[next].first && isCharCode(list[next].value);
                 ++next)
              c += char16_t(list[next].value);
          piece = padded(spec, utf16To8(c.data(), c.size()));
        } else if ((conv == 'c' || conv == 's') && it.isText) {
          std::string c;
          appendUtf8(c, char32_t(v));
          piece = padded(spec, c);
        } else if (conv == 's' || conv == 'c') {
          piece = padded(spec, shortestText(v));
        } else if (!std::isfinite(v)) {
          std::string t = std::isnan(v) ? "NaN" : v > 0 ? "Inf" : "-Inf";
          // Of the flags, '+' gives the sign and '-' the side; the others are for digits.
          size_t digits = spec.find_first_not_of("%-+ #0");
          const std::string flags = spec.substr(0, digits);
          if (flags.find('+') != std::string::npos && t[0] != '-') t.insert(0, "+");
          std::string sp = flags.find('-') == std::string::npos ? "%" : "%-";
          for (; digits < spec.size() && spec[digits] != '.'; ++digits) sp += spec[digits];
          piece = cformat((sp + "s").c_str(), t.c_str());
        } else if (it.wide && std::strchr("diuxXo", conv)) {
          const bool minus = it.wide == 1 && it.whole < 0;
          const char c = conv == 'x' || conv == 'X' || conv == 'o' ? conv : minus ? 'd' : 'u';
          piece = c == 'd' ? cformat(spec + "lld", static_cast<long long>(it.whole))
                           : cformat(spec + "ll" + c, static_cast<unsigned long long>(it.whole));
        } else if (std::strchr("dicuxXo", conv)) {
          if (v != std::floor(v) || std::abs(v) > 9.2e18) {
            std::string sp = spec;
            if (sp.find('.') == std::string::npos) sp += "";
            piece = cformat((sp + (std::strchr("xXo", conv) ? "e" : "e")).c_str(), v);
          } else if (conv == 'x' || conv == 'X' || conv == 'o' || conv == 'u') {
            piece = cformat((spec + "ll" + conv).c_str(), (unsigned long long)(long long)v);
          } else {
            piece = cformat((spec + "lld").c_str(), (long long)v);
          }
        } else {
          piece = cformat((spec + conv).c_str(), v);
        }
        out += piece;
      }
      if (!any || next >= list.size() || !consumed) break;
    }
    return out;
  }

  // printf-style formatting of one value into a string of any length.
  template <typename... A>
  static std::string cformat(const std::string& f, A... a) {
    int n = std::snprintf(nullptr, 0, f.c_str(), a...);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n) + 1, '\0');
    std::snprintf(&s[0], s.size(), f.c_str(), a...);
    s.resize(static_cast<size_t>(n));
    return s;
  }

  // The digits of an element of an integer class.
  static std::string wideInteger(const Array& a, Eigen::Index k) {
    if (a.is(ClassId::UInt64)) return std::to_string(a.data<uint64_t>()[size_t(k)]);
    if (a.is(ClassId::Int64)) return std::to_string(a.data<int64_t>()[size_t(k)]);
    return cformat("%.0f", a.elementAs<double>(k));
  }

  // precision: the number of significant digits, or 0 for a choice from the values.
  static std::string num2str(const Array& a, int precision = 0) {
    if (a.is(ClassId::Char) || (a.is(ClassId::String) && a.numel() == 1)) return a.text();
    if (!isArithmeticClass(a.classId())) raise("Input to num2str must be numeric, char or logical");
    if (a.isEmpty()) return "";
    auto fmtReal = [precision](double x, int digits) {
      if (std::isnan(x)) return std::string("NaN");
      if (std::isinf(x)) return std::string(x > 0 ? "Inf" : "-Inf");
      if (precision == 0 && x == std::floor(x) && std::abs(x) < 1e15) return cformat("%.0f", x);
      return cformat("%.*g", digits, x);
    };
    std::vector<double> re, im;
    if (a.isComplex()) {
      for (const auto& z : a.convertedTo<std::complex<double>>()) {
        re.push_back(z.real());
        im.push_back(z.imag());
      }
    } else {
      re = a.convertedTo<double>();
    }
    double maxAbs = 0;
    bool whole = true, finite = true;
    for (const auto* part : {&re, &im})
      for (double x : *part) {
        if (std::isfinite(x))
          maxAbs = std::max(maxAbs, std::abs(x));
        else
          finite = false;
        whole = whole && (!std::isfinite(x) || x == std::floor(x));
      }
    whole = whole && (maxAbs < 1e15 || (precision == 0 && isIntegerClass(a.classId())));
    const int decade = maxAbs > 0 ? int(std::floor(std::log10(maxAbs))) : 0;
    int digits = std::max(5, std::min(decade + 5, 16));
    // The columns have a fixed width: two spaces before a whole number, seven more than the digits for others.
    int w = whole ? std::max(decade + 3, finite ? 0 : 5) : digits + 7;
    if (precision > 0) {
      digits = precision;
      w = precision + 7;
      whole = false;
    } else if (a.is(ClassId::Single)) {
      digits = std::min(digits, 8);
    }
    std::vector<std::string> t;
    for (size_t k = 0; k < re.size(); ++k) {
      std::string s = fmtReal(re[k], digits);
      if (a.isComplex()) {
        std::string i = fmtReal(std::abs(im[k]), digits);
        s += (im[k] < 0 || (im[k] == 0 && std::signbit(im[k])) ? "-" : "+") + i + "i";
      } else if (isIntegerClass(a.classId()) && std::abs(re[k]) >= 9007199254740992.0) {
        s = wideInteger(a, Eigen::Index(k));
      }
      t.push_back(s);
    }
    if (t.size() == 1) return t[0];
    if (a.isComplex()) {
      w = 2 * w + 1;
      if (whole) {
        w = 0;
        for (auto& s : t) w = std::max(w, int(s.size()) - (s[0] == '-') + 3);
      }
    }
    for (auto& s : t) w = std::max(w, int(s.size()) + 1);
    const Eigen::Index R = a.rows(), C = a.numel() / R;
    std::vector<std::string> rows;
    size_t blank = std::string::npos;
    for (Eigen::Index r = 0; r < R; ++r) {
      std::string line;
      for (Eigen::Index c = 0; c < C; ++c) line += padLeft(t[size_t(r + c * R)], size_t(w));
      blank = std::min(blank, line.find_first_not_of(' '));
      rows.push_back(line);
    }
    for (std::string& line : rows) line.erase(0, blank);
    if (rows.size() == 1) return rows[0];
    std::string all;
    for (size_t k = 0; k < rows.size(); ++k) all += rows[k] + (k + 1 < rows.size() ? "\n" : "");
    return all;
  }

  static std::string mat2str(const Array& a, int prec, int imagPrec = -1) {
    auto one = [&](Eigen::Index k) -> std::string {
      if (a.is(ClassId::Logical)) return a.data<uint8_t>()[size_t(k)] ? "true" : "false";
      auto f = [](double x, int p) {
        if (std::isnan(x)) return std::string("NaN");
        if (std::isinf(x)) return std::string(x > 0 ? "Inf" : "-Inf");
        return cformat("%.*g", p, x);
      };
      if (a.isComplex()) {
        auto z = a.elementAs<std::complex<double>>(k);
        std::string im = f(z.imag(), imagPrec < 0 ? prec : imagPrec);
        if (!std::isfinite(z.imag())) return "complex(" + f(z.real(), prec) + "," + im + ")";
        return f(z.real(), prec) + (im[0] == '-' ? "" : "+") + im + "i";
      }
      return f(a.elementAs<double>(k), prec);
    };
    if (a.is(ClassId::Char) && a.ndims() == 2) {
      if (a.rows() <= 1) return quote(a.text(), '\'');
      std::string s;
      for (const std::string& r : textRows(a)) s += (s.empty() ? "[" : ";") + quote(r, '\'');
      return s + "]";
    }
    if (!isArithmeticClass(a.classId())) raise("Input matrix must be numeric, char or logical");
    if (a.ndims() > 2) raise("Input matrix must be 2-D");
    std::string s;
    Eigen::Index R = a.rows(), C = a.cols();
    if (a.isEmpty()) return "zeros(" + std::to_string(R) + "," + std::to_string(C) + ")";
    if (a.numel() != 1) s += "[";
    for (Eigen::Index r = 0; r < R; ++r) {
      if (r) s += ";";
      for (Eigen::Index c = 0; c < C; ++c) s += (c ? " " : "") + one(r + c * R);
    }
    if (a.numel() != 1) s += "]";
    return s;
  }

  // ---- equality ----

  // Objects can refer to themselves, so a pair that is being compared counts as equal.
  static bool equalObjects(const ClassObject* a, const ClassObject* b, bool nanEqual) {
    static thread_local std::set<std::pair<const ClassObject*, const ClassObject*>> seen;
    static thread_local int depth = 0;
    if (!a || !b) return a == b;
    if ((a->cls != b->cls && !a->cls->same(*b->cls)) || a->label != b->label || a->values.size() != b->values.size())
      return false;
    struct Level {
      Level() { ++depth; }
      ~Level() {
        if (--depth == 0) seen.clear();
      }
    } level;
    if (!seen.insert({a, b}).second) return true;
    for (size_t k = 0; k < a->values.size(); ++k)
      if (!equalValues(a->values[k], b->values[k], nanEqual)) return false;
    return true;
  }

  // Compares the stored elements only, so that the size of the matrices has no limit.
  static bool equalSparse(const Array& a, const Array& b, bool nanEqual) {
    return a.visitSparse([&](auto ta) {
      return b.visitSparse([&](auto tb) {
        using S = decltype(ta);
        using T = decltype(tb);
        using C = std::complex<double>;
        const auto& x = a.template sparseData<S>();
        const auto& y = b.template sparseData<T>();
        const auto differ = [&](const C& u, const C& v) {
          if (u == v) return false;
          const bool nu = std::isnan(u.real()) || std::isnan(u.imag()),
                     nv = std::isnan(v.real()) || std::isnan(v.imag());
          return !(nanEqual && nu && nv);
        };
        if (x.nonZeros() == 0 && y.nonZeros() == 0) return true;
        for (Eigen::Index c = 0; c < x.outerSize(); ++c) {
          typename SparseStorage<S>::InnerIterator p(x, c);
          typename SparseStorage<T>::InnerIterator q(y, c);
          while (p || q) {
            const bool first = p && (!q || p.row() <= q.row()), second = q && (!p || q.row() <= p.row());
            if (differ(first ? C(p.value()) : C(0), second ? C(q.value()) : C(0))) return false;
            if (first) ++p;
            if (second) ++q;
          }
        }
        return true;
      });
    });
  }

  // Two anonymous functions made by the same code with the same values are equal.
  static bool sameAnonymous(const FunctionHandle& a, const FunctionHandle& b, bool nanEqual) {
    if (!a.anon || a.anon != b.anon || a.outer != b.outer || a.captured.size() != b.captured.size()) return false;
    for (size_t k = 0; k < a.captured.size(); ++k)
      if (a.captured[k].first != b.captured[k].first ||
          !equalValues(a.captured[k].second, b.captured[k].second, nanEqual))
        return false;
    return true;
  }

  static bool equalValues(const Array& a, const Array& b, bool nanEqual) {
    const Nested nested;
    if (a.is(ClassId::Object) != b.is(ClassId::Object)) {  // only categories are equal to something else: their names
      const Array &x = a.is(ClassId::Object) ? a : b, &y = a.is(ClassId::Object) ? b : a;
      std::vector<std::string> names;
      if (!(isText(y) || isCellText(y) || y.is(ClassId::String)) || x.className() != "categorical") return false;
      return x.object()->size() == (y.is(ClassId::Char) ? Dims{1, 1} : y.dims()) && x.object()->texts(names) &&
             names == cellStrings(y, "Element");
    }
    bool ta = a.is(ClassId::String), tb = b.is(ClassId::String);
    if (ta || tb) {
      if (!(ta || a.is(ClassId::Char)) || !(tb || b.is(ClassId::Char))) return false;
      if (ta && tb) return a.dims() == b.dims() && a.data<std::string>() == b.data<std::string>();
      return a.text() == b.text() && (ta ? b.rows() <= 1 : a.rows() <= 1);
    }
    if (a.dims() != b.dims()) return false;
    if (a.is(ClassId::Cell) || b.is(ClassId::Cell)) {
      if (!a.is(ClassId::Cell) || !b.is(ClassId::Cell)) return false;
      for (Eigen::Index k = 0; k < a.numel(); ++k)
        if (!equalValues(a.data<Array>()[size_t(k)], b.data<Array>()[size_t(k)], nanEqual)) return false;
      return true;
    }
    if (a.is(ClassId::Struct) || b.is(ClassId::Struct)) {
      if (!a.is(ClassId::Struct) || !b.is(ClassId::Struct)) return false;
      const StructData &sa = a.structData(), &sb = b.structData();
      if (sa.fields.size() != sb.fields.size()) return false;
      for (size_t f = 0; f < sa.fields.size(); ++f) {
        int g = sb.find(sa.fields[f]);
        if (g < 0) return false;
        for (Eigen::Index k = 0; k < a.numel(); ++k)
          if (!equalValues(sa.values[size_t(k) * sa.fields.size() + f],
                           sb.values[size_t(k) * sb.fields.size() + size_t(g)], nanEqual))
            return false;
      }
      return true;
    }
    if (a.is(ClassId::FunctionHandle) || b.is(ClassId::FunctionHandle))
      return a.is(ClassId::FunctionHandle) && b.is(ClassId::FunctionHandle) &&
             (a.isEmpty() || a.handle() == b.handle() || sameAnonymous(*a.handle(), *b.handle(), nanEqual) ||
              (!a.handle()->anon && !b.handle()->anon && a.handle()->name == b.handle()->name));
    if (a.is(ClassId::Object) || b.is(ClassId::Object)) {
      if (!a.is(ClassId::Object) || !b.is(ClassId::Object) || a.className() != b.className()) return false;
      Array p, q;
      if (a.data<ObjectPtr>().size() == 1 && b.data<ObjectPtr>().size() == 1 && a.object()->compared(p) &&
          b.object()->compared(q))
        return equalValues(p, q, nanEqual);
      const auto &x = a.data<ObjectPtr>(), &y = b.data<ObjectPtr>();
      if (x.size() == y.size() && !x.empty() && dynamic_cast<const ClassObject*>(x[0].get())) {
        for (size_t k = 0; k < x.size(); ++k)
          if (!equalObjects(dynamic_cast<const ClassObject*>(x[k].get()), dynamic_cast<const ClassObject*>(y[k].get()),
                            nanEqual))
            return false;
        return true;
      }
      std::string s, t;
      serialize(a, s);
      serialize(b, t);
      return s == t;
    }
    if (a.isSparse() && b.isSparse()) return equalSparse(a, b, nanEqual);
    if (a.isSparse() || b.isSparse()) return equalValues(a.full(), b.full(), nanEqual);
    if (a.isComplexInteger() && b.isComplexInteger())
      return equalValues(a.integerPart(false), b.integerPart(false), nanEqual) &&
             equalValues(a.integerPart(true), b.integerPart(true), nanEqual);
    if (a.isComplex() || b.isComplex()) {
      auto x = a.convertedTo<std::complex<double>>(), y = b.convertedTo<std::complex<double>>();
      for (size_t k = 0; k < x.size(); ++k) {
        if (x[k] == y[k]) continue;
        bool nan = std::isnan(x[k].real()) || std::isnan(x[k].imag());
        if (nanEqual && nan && (std::isnan(y[k].real()) || std::isnan(y[k].imag()))) continue;
        return false;
      }
      return true;
    }
    if (is64BitClass(a.classId()) || is64BitClass(b.classId()))
      return withExactVector(a, [&](const auto& x) {
        return withExactVector(b, [&](const auto& y) {
          for (size_t k = 0; k < x.size(); ++k)
            if (order(x[k], y[k]) != 0) return false;
          return true;
        });
      });
    std::vector<double> tx, ty;
    const auto& x = asVector<double>(a, tx);
    const auto& y = asVector<double>(b, ty);
    for (size_t k = 0; k < x.size(); ++k)
      if (!(x[k] == y[k] || (nanEqual && std::isnan(x[k]) && std::isnan(y[k])))) return false;
    return true;
  }

  // ---- errors ----

  static bool looksLikeId(const std::string& s) {
    // A letter, then parts of letters, digits, '_' and '-' with single colons between them.
    if (s.empty() || !std::isalpha(static_cast<unsigned char>(s[0])) || s.back() == ':') return false;
    for (size_t k = 0; k < s.size(); ++k) {
      const char c = s[k];
      if (c == ':' ? s[k - 1] == ':' : !std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-')
        return false;
    }
    return s.find(':') != std::string::npos;
  }

  // Message and identifier of error(...), warning(...) and MException(...).
  static void messageArgs(const Values& a, std::string& id, std::string& msg) {
    id.clear();
    if (a.empty()) {
      msg.clear();
      return;
    }
    size_t k = 0;
    if (a.size() >= 2 && isText(a[0]) && looksLikeId(a[0].text())) {
      id = a[0].text();
      k = 1;
    }
    std::string fmt = text(a[k], "Message");
    msg = (id.empty() && a.size() == 1) ? fmt : format(fmt, a, k + 1);
  }

  static Array errorStruct(const std::string& msg, const std::string& id) {
    Array e = Array::structArray({1, 1}, {"message", "identifier", "stack"});
    StructData& d = e.mutableStruct();
    d.values[0] = Array::chars(msg);
    d.values[1] = Array::chars(id);
    d.values[2] = Array::structArray({0, 1}, {"file", "name", "line"});
    return e;
  }

  [[noreturn]] static void throwStruct(const Array& e) {
    if (!e.is(ClassId::Struct) || e.numel() != 1) raise("Argument must be an MException object or an error struct");
    const StructData& d = e.structData();
    int m = d.find("message"), i = d.find("identifier");
    std::string msg = m >= 0 ? d.values[size_t(m)].text() : std::string();
    std::string id = i >= 0 ? d.values[size_t(i)].text() : std::string();
    throw Error(msg, SourceLoc(), id);
  }

  // ---- cellfun and arrayfun ----

  // The full name of an option of cellfun and arrayfun, whose names can be shortened, or "".
  static std::string eachOption(const std::string& name) {
    const std::string n = lower(name);
    for (const char* full : {"uniformoutput", "errorhandler"})
      if (!n.empty() && std::string(full).compare(0, n.size(), n) == 0) return full;
    return "";
  }
  // Whether an argument is an option instead of a text to work on.
  static bool isEachOption(const Array& a) { return isText(a) && a.numel() > 2 && !eachOption(a.text()).empty(); }

  static Values applyEach(In& in, const Array& fn, const std::vector<Array>& inputs, bool cells, int nargout,
                          const Values& opts) {
    bool uniform = true;
    Array handler;
    for (size_t k = 0; k + 1 < opts.size(); k += 2) {
      const std::string given = text(opts[k], "Option name"), n = eachOption(given);
      if (n == "uniformoutput")
        uniform = O::isTrue(opts[k + 1]);
      else if (n == "errorhandler")
        handler = opts[k + 1];
      else
        raise("Invalid option '" + given + "'");
    }
    if (opts.size() % 2) raise("Options must be name-value pairs");
    Dims d = inputs[0].dims();
    // arrayfun uses a single element with each element of the others.
    const auto single = [&](const Array& x) { return !cells && x.numel() == 1; };
    for (const Array& x : inputs)
      if (!single(x)) {
        d = x.dims();
        break;
      }
    for (const Array& x : inputs)
      if (x.dims() != d && !single(x))
        raise("All of the input arguments must be of the same size and shape", "Eigenkleid:cellfun:argSizeMismatch");
    if (cells)
      for (const Array& x : inputs)
        if (!x.is(ClassId::Cell)) raise("cellfun only accepts cell arrays as inputs", "Eigenkleid:cellfun:NotACell");
    Eigen::Index n = internal::numelOf(d), silent = 0;  // silent counts the calls without a result
    const int nout = std::max(nargout, 1);
    std::vector<std::vector<Array>> results(static_cast<size_t>(nout));
    for (Eigen::Index k = 0; k < n; ++k) {
      Values args;
      for (const Array& x : inputs) {
        if (cells) {
          args.push_back(x.data<Array>()[size_t(k)]);
        } else {
          internal::Subscript s;
          s.idx = {single(x) ? 0 : k};
          s.shape = {1, 1};
          args.push_back(X::index(x, {s}));
          args.back().narrowComplex();
        }
      }
      Values r;
      try {
        r = in.callValue(fn, args, nargout);
      } catch (const Error& e) {
        if (handler.isEmpty()) throw;
        Array info = Array::structArray({1, 1}, {"identifier", "message", "index"});
        StructData& fields = info.mutableStruct();
        fields.values = {Array::chars(e.identifier()), Array::chars(e.message()), number(double(k + 1))};
        Values hargs{info};
        hargs.insert(hargs.end(), args.begin(), args.end());
        r = in.callValue(handler, hargs, nargout);
      }
      if (int(r.size()) < nargout)
        raise("Not enough output arguments from the function", "Eigenkleid:cellfun:NotEnoughOutputs");
      for (int o = 0; o < nout && o < int(r.size()); ++o) results[size_t(o)].push_back(r[size_t(o)]);
      if (nargout == 0 && r.empty()) {
        ++silent;
        if (!uniform) results[0].push_back(Array());
      }
    }
    if (silent > 0 && silent == n) return {};
    if (silent > 0 && uniform)
      raise("The function returned a value for some of the elements only", "Eigenkleid:cellfun:NotEnoughOutputs");
    Values out;
    for (int o = 0; o < nout; ++o) {
      auto& v = results[size_t(o)];
      if (!uniform) {
        out.push_back(Array::make(ClassId::Cell, d, std::move(v)));
        continue;
      }
      if (v.empty()) {
        out.push_back(Array::zeros(ClassId::Double, d));
        continue;
      }
      for (const Array& x : v)
        if (x.numel() != 1 || x.is(ClassId::FunctionHandle))
          raise("Non-scalar in Uniform output, at index " + std::to_string(&x - v.data() + 1) + ", output " +
                    std::to_string(o + 1) + ". Set 'UniformOutput' to false",
                "Eigenkleid:cellfun:NotAScalarOutput");
      ClassId c = v[0].classId();
      for (const Array& x : v)
        if (x.classId() != c)
          raise("Mismatch in type of outputs, at index " + std::to_string(&x - v.data() + 1) +
                    ". Set 'UniformOutput' to false",
                "Eigenkleid:cellfun:MismatchInOutputTypes");
      Array r = c == ClassId::Object ? in.callLibrary("horzcat", v, 1).at(0) : O::cat(2, v);
      r.reshape(d);
      out.push_back(r);
    }
    return out;
  }

  static void registerAll(In& in);
  static void registerCore(In& in);
  static void registerText(In& in);
  static void registerStrings(In& in);
  static void registerTextFile(In& in);
  static void registerTime(In& in);
  static void registerDatetime(In& in);
  static void registerCategorical(In& in);
  static void registerMath(In& in);
  static void registerReduce(In& in);
  static void registerBits(In& in);
  static void registerLinalg(In& in);
  static void registerSvd(In& in);
  static void registerFactor(In& in);
  static void registerQr(In& in);
  static void registerEig(In& in);
  static void registerSparse(In& in);
  static void registerIchol(In& in);
  static void registerIterative(In& in);
  static void registerEigs(In& in);
  static void registerGallery(In& in);
  static void registerMatrix(In& in);
  static void registerSpecial(In& in);
  static void registerFile(In& in);
  static void registerData(In& in);
  static void registerObject(In& in);
  static void registerScript(In& in);
  static void registerClass(In& in);
  static void registerParallel(In& in);
  static void registerGeometry(In& in);
  static void registerTimer(In& in);
  static void registerTape(In& in);
  static void registerSymbolic(In& in);
  static void defineSymbolic(In& in);
  static void registerSpatial(In& in);
  static void registerDecomposition(In& in);
  static void registerAssignment(In& in);
  static void registerNumeric(In& in);
  static void registerStats(In& in);
  static void registerPencil(In& in);
  static void registerProgramming(In& in);
  static void registerPolygon(In& in);
  static void registerImage(In& in);
  static void registerImageFile(In& in);
  static void registerArchive(In& in);
  static void registerValidation(In& in);
  static void registerUnitTest(In& in);
  // The inputs (or outputs) of a builtin function, negative when their number is not fixed.
  static int builtinArguments(In& in, const Array& f, bool outputs);
  static void registerGpu(In& in);
  static void registerMex(In& in);
  static void registerGraphics(In& in);
  static void registerAudio(In& in);
  static void registerNetwork(In& in);
  static void registerUi(In& in);
};

}  // namespace internal

template <typename Config>
void registerLibrary(Interpreter<Config>& in) {
  internal::Lib<Config>::registerAll(in);
}

}  // namespace Eigenkleid

#include "LibraryCore.h"
#include "LibraryMath.h"
#include "LibraryReduce.h"
#include "LibraryBits.h"
#include "LibraryLinalg.h"
#include "LibrarySvd.h"
#include "LibraryFactor.h"
#include "LibraryQr.h"
#include "LibraryEig.h"
#include "LibraryText.h"
#include "LibraryStrings.h"
#include "LibraryTextFile.h"
#include "LibraryTime.h"
#include "LibrarySparse.h"
#include "LibraryIchol.h"
#include "LibraryIterative.h"
#include "LibraryEigs.h"
#include "LibraryGallery.h"
#include "LibraryMatrix.h"
#include "LibrarySpecial.h"
#include "LibraryFile.h"
#include "LibraryData.h"
#include "LibraryObject.h"
#include "LibraryDatetime.h"
#include "LibraryCategorical.h"
#include "LibrarySymbolic.h"
#include "LibraryToolbox.h"
#include "LibraryAutodiff.h"
#include "LibraryDeepLearning.h"
#include "LibraryLayers.h"
#include "LibraryDataAnalysis.h"
#include "LibraryDistributions.h"
#include "LibraryGroups.h"
#include "LibraryLikelihood.h"
#include "LibraryGraph.h"
#include "LibraryPattern.h"
#include "LibraryModels.h"
#include "LibrarySettings.h"
#include "LibraryTimer.h"
#include "LibrarySystemScript.h"
#include "LibraryControl.h"
#include "LibraryHelp.h"
#include "LibraryQuadrature.h"
#include "LibraryOde.h"
#include "LibraryBvp.h"
#include "LibraryMatrixScript.h"
#include "LibraryPolynomial.h"
#include "LibrarySets.h"
#include "LibraryOptimization.h"
#include "LibraryShapes.h"
#include "LibraryRemainder.h"
#include "LibraryTable.h"
#include "LibraryScript.h"
#include "LibraryClass.h"
#include "LibraryDistributed.h"
#include "Parallel.h"
#include "LibraryGeometry.h"
#include "LibrarySpatial.h"
#include "LibraryDecomposition.h"
#include "LibraryAssignment.h"
#include "LibraryNumeric.h"
#include "LibraryStats.h"
#include "LibraryPencil.h"
#include "LibraryPolygon.h"
#include "LibraryProgramming.h"
#include "LibrarySignal.h"
#include "LibraryImageScript.h"
#include "LibraryImage.h"
#include "LibraryImageFile.h"
#include "LibraryArchive.h"
#include "LibraryValidation.h"
#include "LibraryUnitTest.h"
#include "LibraryGpu.h"
#include "LibraryMex.h"
#include "LibraryGraphics.h"
#include "LibraryAudio.h"
#include "LibraryNetwork.h"
#include "LibraryUi.h"

namespace Eigenkleid {
namespace internal {

template <typename Config>
void Lib<Config>::registerAll(In& in) {
  // The first name is the folder of the functions in the virtual toolbox folder (Files.h): a product of Release.h, or
  // a group of functions of the language.
  const auto block = [&](const char* folder, void (*add)(In&)) {
    in.setSubject(folder);
    add(in);
  };
  block("matlab/lang", registerCore);
  block("matlab/strings", registerText);
  block("matlab/strings", registerStrings);
  block("matlab/files", registerTextFile);
  block("matlab/time", registerTime);
  block("matlab/math", registerMath);
  block("matlab/math", registerReduce);
  block("matlab/math", registerBits);
  block("matlab/linalg", registerLinalg);
  block("matlab/linalg", registerSvd);
  block("matlab/linalg", registerFactor);
  block("matlab/linalg", registerQr);
  block("matlab/linalg", registerEig);
  if constexpr (Config::sparse) block("matlab/sparse", registerSparse);
  if constexpr (Config::sparse && Config::containers && Config::strings) block("matlab/sparse", registerIchol);
  block("matlab/sparse", registerIterative);
  block("matlab/sparse", registerEigs);
  block("matlab/linalg", registerGallery);
  block("matlab/linalg", registerMatrix);
  block("matlab/special", registerSpecial);
  if constexpr (Config::files && Config::strings && Config::containers && Config::integers && Config::complex) {
    block("matlab/files", registerFile);
    block("matlab/files", registerArchive);
    block("matlab/files", registerData);
  }
  if constexpr (Config::strings && Config::containers && Config::handles) block("matlab/containers", registerObject);
  if constexpr (Config::strings && Config::containers) {
    block("matlab/time", registerDatetime);
    block("matlab/containers", registerCategorical);
  }
  if constexpr (Config::symbolic && Config::strings && Config::containers && Config::integers)
    block("symbolic", registerSymbolic);
  block("matlab/geometry", registerGeometry);
  block("matlab/geometry", registerSpatial);
  block("matlab/linalg", registerDecomposition);
  block("matlab/graphs", registerAssignment);
  block("matlab/math", registerNumeric);
  block("matlab/math", registerScript);
  block("matlab/statistics", registerStats);
  block("matlab/linalg", registerPencil);
  block("optim", registerProgramming);
  block("matlab/geometry", registerPolygon);
  block("matlab/images", registerImage);
  if constexpr (Config::files && Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles)
    block("matlab/images", registerImageFile);
  block("matlab/lang", registerValidation);
  block("matlab/unittest", registerUnitTest);
  if constexpr (Config::classdef && Config::strings && Config::containers) block("matlab/classes", registerClass);
  if constexpr (Config::parallel && Config::files && Config::strings && Config::containers && Config::handles &&
                Config::complex && Config::integers)
    block("parallel", registerParallel);
  if constexpr (Config::gpu && Config::strings && Config::containers && Config::handles) block("parallel", registerGpu);
  if constexpr (mexEnabled<Config>) block("matlab/files", registerMex);
  if constexpr (Config::graphics && Config::strings && Config::containers && Config::handles) {
    block("matlab/graphics", registerGraphics);
    block("matlab/ui", registerUi);
  }
  if constexpr (Config::audio && Config::strings && Config::containers && Config::handles && Config::integers)
    block("matlab/audio", registerAudio);
  if constexpr (Config::network && Config::files && Config::indexBase == 1 && Config::classdef && Config::strings &&
                Config::containers && Config::handles && Config::integers && Config::complex)
    block("matlab/network", registerNetwork);
  in.setSubject("matlab");
}

}  // namespace internal
}  // namespace Eigenkleid

// Declares that Interpreter<Config> is compiled elsewhere, by the files in src/. Use it at global scope.
#define EIGENKLEID_EXTERN_LIBRARY(Config, Part) \
  extern template void Eigenkleid::internal::Lib<Config>::register##Part(Eigenkleid::Interpreter<Config>&);
#define EIGENKLEID_EXTERN_INTERPRETER(Config)                       \
  extern template struct Eigenkleid::internal::Ops<Config>;         \
  extern template struct Eigenkleid::internal::MatrixOps<Config>;   \
  extern template struct Eigenkleid::internal::SparseOps<Config>;   \
  extern template struct Eigenkleid::internal::Indexing<Config>;    \
  extern template struct Eigenkleid::internal::GpuDispatch<Config>; \
  extern template class Eigenkleid::Interpreter<Config>;            \
  EIGENKLEID_EXTERN_LIBRARY(Config, All)                            \
  EIGENKLEID_EXTERN_LIBRARY(Config, Core)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Text)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Strings)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, TextFile)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Time)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Math)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Reduce)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Bits)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Linalg)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Svd)                            \
  EIGENKLEID_EXTERN_LIBRARY(Config, Factor)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Qr)                             \
  EIGENKLEID_EXTERN_LIBRARY(Config, Eig)                            \
  EIGENKLEID_EXTERN_LIBRARY(Config, Sparse)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Ichol)                          \
  EIGENKLEID_EXTERN_LIBRARY(Config, Iterative)                      \
  EIGENKLEID_EXTERN_LIBRARY(Config, Eigs)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Gallery)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, Matrix)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Special)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, File)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Data)                           \
  EIGENKLEID_EXTERN_LIBRARY(Config, Object)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Datetime)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Symbolic)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Categorical)                    \
  EIGENKLEID_EXTERN_LIBRARY(Config, Script)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Class)                          \
  EIGENKLEID_EXTERN_LIBRARY(Config, Parallel)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Geometry)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Spatial)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, Decomposition)                  \
  EIGENKLEID_EXTERN_LIBRARY(Config, Numeric)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, Stats)                          \
  EIGENKLEID_EXTERN_LIBRARY(Config, Pencil)                         \
  EIGENKLEID_EXTERN_LIBRARY(Config, Programming)                    \
  EIGENKLEID_EXTERN_LIBRARY(Config, Image)                          \
  EIGENKLEID_EXTERN_LIBRARY(Config, ImageFile)                      \
  EIGENKLEID_EXTERN_LIBRARY(Config, Archive)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, Validation)                     \
  EIGENKLEID_EXTERN_LIBRARY(Config, UnitTest)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Gpu)                            \
  EIGENKLEID_EXTERN_LIBRARY(Config, Mex)                            \
  EIGENKLEID_EXTERN_LIBRARY(Config, Graphics)                       \
  EIGENKLEID_EXTERN_LIBRARY(Config, Audio)                          \
  EIGENKLEID_EXTERN_LIBRARY(Config, Network)                        \
  EIGENKLEID_EXTERN_LIBRARY(Config, Ui)

#ifdef EIGENKLEID_EXTERN_TEMPLATES
EIGENKLEID_EXTERN_INTERPRETER(Eigenkleid::DefaultConfig)
#endif

#endif
