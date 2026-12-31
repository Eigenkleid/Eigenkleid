// Eigenkleid: display of Array values and source text of anonymous functions.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Display_H
#define Eigenkleid_Display_H

#include "Array.h"
#include <cstdio>
#include <set>
#include <sstream>

namespace Eigenkleid {
namespace internal {

struct DisplayFormat {
  bool longFormat = false;
  int indexBase = 1;  // of the positions shown for sparse arrays
};

[[noreturn]] inline int raiseInt(const std::string& msg) { throw Error(msg); }

// Shortest text that reads back as the same double.
inline std::string shortestText(double x) {
  if (std::isnan(x)) return "NaN";
  if (std::isinf(x)) return x > 0 ? "Inf" : "-Inf";
  char buf[64];
  for (int p = 1; p <= 17; ++p) {
    std::snprintf(buf, sizeof buf, "%.*g", p, x);
    if (std::strtod(buf, nullptr) == x) break;
  }
  return buf;
}

inline std::string quote(const std::string& s, char q) {
  std::string out(1, q);
  for (char c : s) {
    out += c;
    if (c == q) out += c;
  }
  return out + q;
}

// ---- source text of expressions, as func2str prints it ----

inline void exprText(std::ostream& os, const syntax::Expr* e);

inline void argsText(std::ostream& os, const std::vector<syntax::ExprPtr>& args) {
  for (size_t k = 0; k < args.size(); ++k) {
    if (k) os << ',';
    exprText(os, args[k].get());
  }
}

inline void exprText(std::ostream& os, const syntax::Expr* e) {
  using syntax::ExprKind;
  if (e->paren) os << '(';
  switch (e->kind) {
    case ExprKind::Number: {
      auto n = static_cast<const syntax::NumberExpr*>(e);
      os << shortestText(n->value) << (n->imag ? "i" : "");
      break;
    }
    case ExprKind::Char:
      os << quote(static_cast<const syntax::StringExpr*>(e)->value, '\'');
      break;
    case ExprKind::String:
      os << quote(static_cast<const syntax::StringExpr*>(e)->value, '"');
      break;
    case ExprKind::Ident:
      os << static_cast<const syntax::IdentExpr*>(e)->name;
      break;
    case ExprKind::Colon:
      os << ':';
      break;
    case ExprKind::End:
      os << "end";
      break;
    case ExprKind::Unary: {
      auto u = static_cast<const syntax::UnaryExpr*>(e);
      os << syntax::opName(u->op);
      exprText(os, u->operand.get());
      break;
    }
    case ExprKind::Postfix: {
      auto u = static_cast<const syntax::UnaryExpr*>(e);
      exprText(os, u->operand.get());
      os << syntax::opName(u->op);
      break;
    }
    case ExprKind::Binary: {
      std::vector<const syntax::BinaryExpr*> chain{static_cast<const syntax::BinaryExpr*>(e)};
      const syntax::Expr* first = chain[0]->lhs.get();
      while (first->kind == ExprKind::Binary && !first->paren) {
        chain.push_back(static_cast<const syntax::BinaryExpr*>(first));
        first = chain.back()->lhs.get();
      }
      exprText(os, first);
      for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        os << syntax::opName((*it)->op);
        exprText(os, (*it)->rhs.get());
      }
      break;
    }
    case ExprKind::Range: {
      auto r = static_cast<const syntax::RangeExpr*>(e);
      exprText(os, r->start.get());
      if (r->step) {
        os << ':';
        exprText(os, r->step.get());
      }
      os << ':';
      exprText(os, r->stop.get());
      break;
    }
    case ExprKind::Matrix:
    case ExprKind::Cell: {
      auto m = static_cast<const syntax::MatrixExpr*>(e);
      bool cell = e->kind == ExprKind::Cell;
      os << (cell ? '{' : '[');
      for (size_t r = 0; r < m->rows.size(); ++r) {
        if (r) os << ';';
        argsText(os, m->rows[r]);
      }
      os << (cell ? '}' : ']');
      break;
    }
    case ExprKind::Index: {
      auto x = static_cast<const syntax::IndexExpr*>(e);
      exprText(os, x->base.get());
      switch (x->type) {
        case syntax::IndexType::Paren:
          os << '(';
          argsText(os, x->args);
          os << ')';
          break;
        case syntax::IndexType::Brace:
          os << '{';
          argsText(os, x->args);
          os << '}';
          break;
        case syntax::IndexType::Field:
          os << '.' << x->field;
          break;
        case syntax::IndexType::DynField:
          os << ".(";
          exprText(os, x->args[0].get());
          os << ')';
          break;
      }
      break;
    }
    case ExprKind::AnonFn: {
      auto a = static_cast<const syntax::AnonFnExpr*>(e);
      os << "@(";
      for (size_t k = 0; k < a->params.size(); ++k) os << (k ? "," : "") << a->params[k];
      os << ')';
      exprText(os, a->body.get());
      break;
    }
    case ExprKind::FuncHandle:
      os << '@' << static_cast<const syntax::FuncHandleExpr*>(e)->name;
      break;
    case ExprKind::SuperRef: {
      auto s = static_cast<const syntax::SuperRefExpr*>(e);
      os << s->name << '@' << s->className;
      break;
    }
    case ExprKind::MetaClass:
      os << '?' << static_cast<const syntax::MetaClassExpr*>(e)->className;
      break;
  }
  if (e->paren) os << ')';
}

inline std::string anonText(const syntax::AnonFnExpr* a) {
  std::ostringstream os;
  exprText(os, a);
  return os.str();
}

// Names of all identifiers in an expression, for the variables an anonymous function captures.
inline void collectNames(const syntax::Expr* root, std::set<std::string>& names);

// The names that statements mention.
inline void collectNames(const syntax::Block& block, std::set<std::string>& names) {
  using syntax::StmtKind;
  for (const auto& p : block) {
    switch (p->kind) {
      case StmtKind::Expr:
        collectNames(static_cast<const syntax::ExprStmt&>(*p).expr.get(), names);
        break;
      case StmtKind::Assign: {
        auto& s = static_cast<const syntax::AssignStmt&>(*p);
        for (const auto& l : s.lhs) collectNames(l.get(), names);
        collectNames(s.rhs.get(), names);
        break;
      }
      case StmtKind::If: {
        auto& s = static_cast<const syntax::IfStmt&>(*p);
        for (const auto& c : s.clauses) {
          collectNames(c.first.get(), names);
          collectNames(c.second, names);
        }
        collectNames(s.elseBody, names);
        break;
      }
      case StmtKind::For: {
        auto& s = static_cast<const syntax::ForStmt&>(*p);
        collectNames(s.var.get(), names);
        collectNames(s.range.get(), names);
        collectNames(s.body, names);
        break;
      }
      case StmtKind::While: {
        auto& s = static_cast<const syntax::WhileStmt&>(*p);
        collectNames(s.cond.get(), names);
        collectNames(s.body, names);
        break;
      }
      case StmtKind::Switch: {
        auto& s = static_cast<const syntax::SwitchStmt&>(*p);
        collectNames(s.subject.get(), names);
        for (const auto& c : s.cases) {
          collectNames(c.first.get(), names);
          collectNames(c.second, names);
        }
        collectNames(s.otherwise, names);
        break;
      }
      case StmtKind::Try: {
        auto& s = static_cast<const syntax::TryStmt&>(*p);
        collectNames(s.body, names);
        if (!s.ident.empty()) names.insert(s.ident);
        collectNames(s.catchBody, names);
        break;
      }
      case StmtKind::Spmd:
        collectNames(static_cast<const syntax::SpmdStmt&>(*p).body, names);
        break;
      default:
        break;
    }
  }
}

inline void collectNames(const syntax::Expr* root, std::set<std::string>& names) {
  using syntax::ExprKind;
  std::vector<const syntax::Expr*> todo{root};
  while (!todo.empty()) {
    const syntax::Expr* e = todo.back();
    todo.pop_back();
    if (!e) continue;
    switch (e->kind) {
      case ExprKind::Ident:
        names.insert(static_cast<const syntax::IdentExpr*>(e)->name);
        break;
      case ExprKind::Unary:
      case ExprKind::Postfix:
        todo.push_back(static_cast<const syntax::UnaryExpr*>(e)->operand.get());
        break;
      case ExprKind::Binary:
        todo.push_back(static_cast<const syntax::BinaryExpr*>(e)->lhs.get());
        todo.push_back(static_cast<const syntax::BinaryExpr*>(e)->rhs.get());
        break;
      case ExprKind::Range: {
        auto r = static_cast<const syntax::RangeExpr*>(e);
        todo.push_back(r->start.get());
        todo.push_back(r->step.get());
        todo.push_back(r->stop.get());
        break;
      }
      case ExprKind::Matrix:
      case ExprKind::Cell:
        for (const auto& row : static_cast<const syntax::MatrixExpr*>(e)->rows)
          for (const auto& x : row) todo.push_back(x.get());
        break;
      case ExprKind::Index: {
        auto x = static_cast<const syntax::IndexExpr*>(e);
        todo.push_back(x->base.get());
        for (const auto& a : x->args) todo.push_back(a.get());
        break;
      }
      case ExprKind::AnonFn:
        todo.push_back(static_cast<const syntax::AnonFnExpr*>(e)->body.get());
        break;
      case ExprKind::SuperRef:
        names.insert(static_cast<const syntax::SuperRefExpr*>(e)->name);
        names.insert("@" + static_cast<const syntax::SuperRefExpr*>(e)->className);
        break;
      default:
        break;
    }
  }
}

// ---- display of values ----

inline std::string sizeText(const Dims& d) {
  std::string s;
  for (size_t k = 0; k < d.size(); ++k) s += (k ? "\xc3\x97" : "") + std::to_string(d[k]);
  return s;
}

inline std::string padLeft(const std::string& s, size_t w) {
  return s.size() >= w ? s : std::string(w - s.size(), ' ') + s;
}

// Text of each element of a numeric, logical or char array and the column width.
inline std::vector<std::string> numberTexts(const Array& a, const DisplayFormat& fmt, size_t& width) {
  std::vector<std::string> out;
  width = 0;
  ClassId c = a.classId();
  char buf[128];
  if (isIntegerClass(c) || c == ClassId::Logical || c == ClassId::Char) {
    const auto whole = [](auto x) {
      if constexpr (std::is_unsigned<decltype(x)>::value)
        return std::to_string((unsigned long long)x);
      else
        return std::to_string((long long)x);
    };
    a.visitAllArithmetic([&](auto tag) {
      using T = decltype(tag);
      for (const T& x : a.data<T>()) {
        if constexpr (std::is_same<T, std::complex<double>>::value || std::is_same<T, std::complex<float>>::value)
          out.push_back(shortestText(double(x.real())));
        else if constexpr (is_complex<T>::value) {
          const std::string im = whole(x.im);
          out.push_back(whole(x.re) + (im[0] == '-' ? " - " + im.substr(1) : " + " + im) + "i");
        } else if constexpr (std::is_unsigned<T>::value)
          out.push_back(std::to_string((unsigned long long)x));
        else
          out.push_back(std::to_string((long long)x));
      }
      return 0;
    });
    for (auto& s : out) width = std::max(width, s.size());
    width += (c == ClassId::Logical || isIntegerClass(c)) ? 3 : 2;
    return out;
  }
  const bool single = c == ClassId::Single;
  const int prec = fmt.longFormat ? (single ? 7 : 15) : 4;
  auto realParts = [&](std::vector<double>& re, std::vector<double>& im) {
    if (a.isComplex()) {
      for (const auto& z : a.convertedTo<std::complex<double>>()) {
        re.push_back(z.real());
        im.push_back(z.imag());
      }
    } else {
      re = a.convertedTo<double>();
    }
  };
  std::vector<double> re, im;
  realParts(re, im);
  bool allInt = !a.isComplex();
  double maxAbs = 0, minAbs = std::numeric_limits<double>::infinity();
  for (const auto* v : {&re, &im})
    for (double x : *v) {
      if (!std::isfinite(x)) continue;
      if (x != std::floor(x)) allInt = false;
      maxAbs = std::max(maxAbs, std::abs(x));
      if (x != 0) minAbs = std::min(minAbs, std::abs(x));
    }
  bool useExp = !allInt && (maxAbs >= 1e5 || minAbs < 1e-3);
  if (allInt && maxAbs >= 1e10) useExp = true;
  auto one = [&](double x, bool signedImag) -> std::string {
    if (std::isnan(x)) return "NaN";
    if (x == 0 && !signedImag) return "0";
    if (std::isinf(x)) return x > 0 ? "Inf" : "-Inf";
    if (allInt && !useExp)
      std::snprintf(buf, sizeof buf, signedImag ? "%+.0f" : "%.0f", x);
    else if (useExp)
      std::snprintf(buf, sizeof buf, signedImag ? "%+.*e" : "%.*e", prec, x);
    else
      std::snprintf(buf, sizeof buf, signedImag ? "%+.*f" : "%.*f", prec, x);
    return buf;
  };
  for (size_t k = 0; k < re.size(); ++k) {
    std::string s = one(re[k], false);
    if (a.isComplex()) {
      std::string t = one(im[k], true);
      if (t[0] != '-' && t[0] != '+') t = "+" + t;
      s += " " + std::string(1, t[0]) + " " + t.substr(1) + "i";
    }
    out.push_back(s);
  }
  for (auto& s : out) width = std::max(width, s.size());
  width += allInt && !a.isComplex() ? 3 : (useExp ? 3 : 4);
  if (allInt && !a.isComplex()) width = std::max<size_t>(width, 6);
  return out;
}

inline std::string shortValue(const Array& v, const DisplayFormat& fmt, bool inCell);
inline std::string describe(const Array& v);
inline bool elementText(const Array& v, std::string& out);

// One element of a displayed cell array: {[1]}, {'text'}, {1x2 double}.
inline std::string cellElementText(const Array& x, const DisplayFormat& fmt) {
  ClassId c = x.classId();
  if (c == ClassId::Char && x.ndims() == 2 && x.rows() == 1) return "{'" + x.text() + "'}";
  if (c == ClassId::String && x.numel() == 1) return "{[" + quote(x.text(), '"') + "]}";
  if (c == ClassId::FunctionHandle && !x.isEmpty()) return "{" + x.handle()->text + "}";
  if (std::string t; elementText(x, t)) return "{[" + t + "]}";
  if (x.numel() == 1 && isArithmeticClass(c)) return "{[" + shortValue(x, fmt, false) + "]}";
  return "{" + describe(x) + "}";
}

inline std::string matrixBody(const Array& a, const DisplayFormat& fmt) {
  std::ostringstream os;
  if (a.is(ClassId::Char)) {
    Eigen::Index R = a.rows(), C = a.cols();
    const auto& d = a.data<char16_t>();
    for (Eigen::Index r = 0; r < R; ++r) {
      std::u16string row;
      for (Eigen::Index c = 0; c < C; ++c) row.push_back(d[size_t(r + c * R)]);
      os << "    '" << utf16To8(row.data(), row.size()) << "'\n";
    }
    return os.str();
  }
  if (a.is(ClassId::String)) {
    Eigen::Index R = a.rows(), C = a.cols();
    const auto& d = a.data<std::string>();
    for (Eigen::Index r = 0; r < R; ++r) {
      os << "   ";
      for (Eigen::Index c = 0; c < C; ++c) os << ' ' << quote(d[size_t(r + c * R)], '"');
      os << '\n';
    }
    return os.str();
  }
  if (a.is(ClassId::Cell)) {
    Eigen::Index R = a.rows(), C = a.cols();
    const auto& d = a.data<Array>();
    std::vector<std::string> t;
    size_t w = 0;
    for (const Array& x : d) {
      t.push_back(cellElementText(x, fmt));
      w = std::max(w, t.back().size());
    }
    for (Eigen::Index r = 0; r < R; ++r) {
      for (Eigen::Index c = 0; c < C; ++c) {
        const std::string& s = t[size_t(r + c * R)];
        os << "    " << s << (c + 1 < C ? std::string(w - s.size(), ' ') : std::string());
      }
      os << '\n';
    }
    return os.str();
  }
  size_t w;
  std::vector<std::string> t = numberTexts(a, fmt, w);
  Eigen::Index R = a.rows(), C = a.cols();
  for (Eigen::Index r = 0; r < R; ++r) {
    for (Eigen::Index c = 0; c < C; ++c) os << padLeft(t[size_t(r + c * R)], w);
    os << '\n';
  }
  return os.str();
}

inline std::string describe(const Array& v) { return sizeText(v.dims()) + " " + v.className(); }

// The stored elements of a sparse array, one "(row,col)  value" line each.
inline std::string sparseBody(const Array& v, const DisplayFormat& fmt) {
  if (v.nnz() == 0) return "   All zero sparse: " + sizeText(v.dims()) + "\n";
  std::vector<std::string> where;
  Array vals = v.visitSparse([&](auto tag) -> Array {
    using T = decltype(tag);
    std::vector<T> x;
    const SparseStorage<T>& m = v.sparseData<T>();
    for (Eigen::Index c = 0; c < m.outerSize(); ++c)
      for (typename SparseStorage<T>::InnerIterator it(m, c); it; ++it) {
        where.push_back("(" + std::to_string(it.row() + fmt.indexBase) + "," +
                        std::to_string(it.col() + fmt.indexBase) + ")");
        x.push_back(it.value());
      }
    Eigen::Index n = Eigen::Index(x.size());
    return Array::make(v.classId(), {n, 1}, std::move(x), v.isComplex());
  });
  size_t vw, iw = 0;
  std::vector<std::string> t = numberTexts(vals, fmt, vw);
  for (const std::string& w : where) iw = std::max(iw, w.size());
  std::string s;
  for (size_t k = 0; k < t.size(); ++k) s += "   " + padLeft(where[k], iw) + "    " + padLeft(t[k], vw) + "\n";
  return s;
}

// The text of the element, when one object holds an array with one element that has a text.
inline bool elementText(const Array& v, std::string& out) {
  const HandleObject* o = arrayObject(v);
  std::vector<std::string> t;
  if (!o || v.numel() != 1 || !o->texts(t)) return false;
  out = t[0];
  return true;
}

inline std::string shortValue(const Array& v, const DisplayFormat& fmt, bool inCell) {
  if (std::string t; elementText(v, t)) return t;
  if (v.is(ClassId::Object)) return "[" + describe(v) + "]";
  ClassId c = v.classId();
  std::string open = inCell ? "[" : "", close = inCell ? "]" : "";
  if (c == ClassId::Char && v.rows() <= 1 && v.ndims() == 2) return inCell || true ? "'" + v.text() + "'" : v.text();
  if (c == ClassId::String && v.numel() == 1) return (inCell ? "[" : "") + quote(v.text(), '"') + (inCell ? "]" : "");
  if (c == ClassId::FunctionHandle && !v.isEmpty()) return (inCell ? "{" : "") + v.handle()->text + (inCell ? "}" : "");
  if (c == ClassId::Cell) return "{" + describe(v) + "}";
  if (c == ClassId::Struct) return "[" + describe(v) + "]";
  if (v.isSparse()) return (inCell ? "{" : "[") + describe(v) + " sparse" + (inCell ? "}" : "]");
  if (v.isEmpty()) return (inCell ? "{" : "[") + describe(v) + (inCell ? "}" : "]");
  if (v.numel() == 1 || (!inCell && v.rows() == 1 && v.ndims() == 2 && v.numel() <= 10 && !v.isComplex())) {
    size_t w;
    std::vector<std::string> t = numberTexts(v, fmt, w);
    std::string s;
    bool allInt = true;
    for (const auto& x : t) allInt = allInt && x.find('.') == std::string::npos && x.find('e') == std::string::npos;
    for (size_t k = 0; k < t.size(); ++k) {
      std::string x = t[k];
      if (!allInt && !fmt.longFormat && !isIntegerClass(c) && c != ClassId::Logical && !v.isComplex()) {
        double d = v.elementAs<double>(Eigen::Index(k));
        x = shortestText(std::round(d * 1e4) / 1e4);
        if (d != 0 && std::abs(d) < 1e-3) {
          char small[32];
          std::snprintf(small, sizeof small, "%.4e", d);
          x = small;
        }
      }
      s += (k ? " " : "") + x;
    }
    return v.numel() == 1 ? open + s + close : "[" + s + "]";
  }
  return "[" + describe(v) + "]";
}

inline std::string header(const Array& v) {
  ClassId c = v.classId();
  std::string dims = sizeText(v.dims());
  std::string kind = v.ndims() > 2   ? "array"
                     : v.rows() == 1 ? "row vector"
                     : v.cols() == 1 ? "column vector"
                                     : "matrix";
  if (c == ClassId::Cell) return "  " + dims + " cell array\n\n";
  if (c == ClassId::String && v.numel() != 1) return "  " + dims + " string array\n\n";
  if (c == ClassId::Logical) return v.numel() == 1 ? "  logical\n\n" : "  " + dims + " logical array\n\n";
  if (isIntegerClass(c) || c == ClassId::Single)
    return v.numel() == 1 ? std::string("  ") + v.className() + "\n\n"
                          : "  " + dims + " " + v.className() + " " + kind + "\n\n";
  return "";
}

// The subscripts of page p of an array with more than two dimensions, such as (:,:,2).
inline std::string pageName(const Dims& d, Eigen::Index p) {
  std::string s = "(:,:";
  for (size_t k = 2; k < d.size(); ++k) {
    s += "," + std::to_string(p % d[k] + 1);
    p /= d[k];
  }
  return s + ")";
}

// Whether v is an array of members of an enumeration.
inline bool isMembers(const Array& v) {
  if (v.data<ObjectPtr>().empty()) return false;
  const auto* o = dynamic_cast<const ClassObject*>(v.object().get());
  return o && o->cls && o->cls->enumeration;
}
// The names of the members in rows and columns, page by page.
inline std::string membersText(const Array& v) {
  if (v.isEmpty()) return "";
  const auto& all = v.data<ObjectPtr>();
  const auto label = [&](Eigen::Index k) { return static_cast<const ClassObject&>(*all[size_t(k)]).label; };
  const Eigen::Index m = v.rows(), n = v.dims()[1], page = m * n;
  std::string out;
  for (Eigen::Index p = 0; p * page < v.numel(); ++p) {
    if (v.ndims() > 2) {
      out += std::string(p ? "\n" : "") + "ans" + pageName(v.dims(), p) + " =\n\n";
    }
    std::vector<size_t> width(size_t(n), 0);
    for (Eigen::Index k = 0; k < page; ++k)
      width[size_t(k / m)] = std::max(width[size_t(k / m)], label(p * page + k).size());
    for (Eigen::Index i = 0; i < m; ++i) {
      std::string line;
      for (Eigen::Index j = 0; j < n; ++j) {
        const std::string t = label(p * page + i + j * m);
        line += "    " + t + (j + 1 < n ? std::string(width[size_t(j)] - t.size(), ' ') : "");
      }
      out += line + "\n";
    }
  }
  return out;
}

// The texts of the elements in columns, one page after the other.
inline std::string textColumns(const std::vector<std::string>& t, const Dims& d) {
  if (t.empty()) return "";
  const size_t m = size_t(d[0]), n = size_t(d[1]), page = m * n;
  std::string out;
  for (size_t p = 0; p * page < t.size(); ++p) {
    if (d.size() > 2) out += std::string(p ? "\n" : "") + pageName(d, Eigen::Index(p)) + " =\n\n";
    std::vector<size_t> width(n, 0);
    for (size_t k = 0; k < page; ++k) width[k / m] = std::max(width[k / m], t[p * page + k].size());
    for (size_t i = 0; i < m; ++i) {
      for (size_t j = 0; j < n; ++j) {
        const std::string& s = t[p * page + i + j * m];
        out += "   " + s + (j + 1 < n ? std::string(width[j] - s.size(), ' ') : std::string());
      }
      out += "\n";
    }
  }
  return out;
}

// The text disp(v) prints.
inline std::string dispText(const Array& v, const DisplayFormat& fmt) {
  const Nested nested;
  ClassId c = v.classId();
  if (v.isSparse()) return sparseBody(v, fmt);
  if (c == ClassId::Char) {
    std::string out;
    Eigen::Index R = v.rows(), C = v.cols();
    const auto& d = v.data<char16_t>();
    const bool pages = v.ndims() > 2;
    if (pages) C = v.dims()[1];
    for (Eigen::Index p = 0; p == 0 || p * R * C < v.numel(); ++p) {
      if (pages) out += pageName(v.dims(), p) + " =\n\n";
      for (Eigen::Index r = 0; r < R; ++r) {
        std::u16string row;
        for (Eigen::Index k = 0; k < C; ++k) row.push_back(d[size_t(r + k * R + p * R * C)]);
        out += utf16To8(row.data(), row.size()) + "\n";
      }
      if (pages) out += "\n";
    }
    return out;
  }
  if (c == ClassId::String && v.numel() == 1) return v.text() + "\n";
  if (c == ClassId::FunctionHandle && !v.isEmpty()) return "    " + v.handle()->text + "\n";
  if (c == ClassId::Object && isMembers(v)) return membersText(v);
  if (std::vector<std::string> t; arrayObject(v) && v.object()->texts(t)) return textColumns(t, v.dims());
  if (std::string t; arrayObject(v) && v.object()->printed(fmt, t)) return t;
  if (c == ClassId::Object) {
    std::string out;
    if (v.data<ObjectPtr>().empty() || (v.isEmpty() && v.object()->size() == Dims{1, 1})) return out;
    if (v.object()->size() != Dims{1, 1}) out += "  " + describe(v) + "\n";
    for (const std::string& p : v.object()->properties()) {
      Array pv;
      v.object()->property(p, pv);
      out += "    " + p + ": " + shortValue(pv, fmt, false) + "\n";
    }
    return out;
  }
  if (c == ClassId::Struct) {
    if (v.numel() != 1) {
      std::string s = "  " + sizeText(v.dims()) + " struct array with fields:\n\n";
      for (const auto& f : v.structData().fields) s += "    " + f + "\n";
      return s;
    }
    const StructData& d = v.structData();
    size_t w = 0;
    for (const auto& f : d.fields) w = std::max(w, f.size());
    std::string s;
    for (size_t f = 0; f < d.fields.size(); ++f)
      s += "    " + padLeft(d.fields[f], w) + ": " + shortValue(d.values[f], fmt, false) + "\n";
    return s;
  }
  if (v.isEmpty()) return "";
  if (v.ndims() > 2) {
    std::string s;
    Eigen::Index R = v.rows(), C = v.dim(1), pages = v.numel() / std::max<Eigen::Index>(R * C, 1);
    for (Eigen::Index p = 0; p < pages; ++p) {
      std::vector<Eigen::Index> src;
      for (Eigen::Index k = 0; k < R * C; ++k) src.push_back(p * R * C + k);
      Array page;
      if (v.is(ClassId::Cell)) {
        std::vector<Array> e;
        for (Eigen::Index k : src) e.push_back(v.data<Array>()[size_t(k)]);
        page = Array::make(ClassId::Cell, {R, C}, std::move(e));
      } else {
        v.visitAllStorage([&](auto tag) {
          using T = decltype(tag);
          std::vector<T> e;
          for (Eigen::Index k : src) e.push_back(v.data<T>()[size_t(k)]);
          page = Array::make(v.classId(), {R, C}, std::move(e), v.isComplex());
          return 0;
        });
      }
      s += pageName(v.dims(), p) + " =\n\n" + matrixBody(page, fmt) + "\n";
    }
    return s;
  }
  return matrixBody(v, fmt);
}

// The text that "name = value" without a semicolon prints.
inline std::string displayText(const std::string& name, const Array& v, const DisplayFormat& fmt) {
  ClassId c = v.classId();
  Array inner;
  if (c == ClassId::Object && !v.data<ObjectPtr>().empty() && v.object() && v.object()->shown(inner))
    return displayText(name, inner, fmt);
  std::string s = name + " =\n\n";
  if (v.isSparse()) return s + sparseBody(v, fmt) + "\n";
  if (c == ClassId::Struct) {
    if (v.numel() == 1) return s + "  struct with fields:\n\n" + dispText(v, fmt) + "\n";
    return s + dispText(v, fmt) + "\n";
  }
  if (v.isInline()) {
    const auto& params = v.handle()->anon->params;
    s += "     Inline function:\n     " + name + "(";
    for (size_t k = 0; k < params.size(); ++k) s += (k ? "," : "") + params[k];
    return s + ") = " + v.handle()->text + "\n\n";
  }
  if (c == ClassId::FunctionHandle && !v.isEmpty())
    return s + "  function_handle with value:\n\n" + dispText(v, fmt) + "\n";
  if (c == ClassId::Object && isMembers(v)) {
    if (v.isEmpty()) return s + "  " + sizeText(v.dims()) + " empty " + v.className() + " enumeration.\n\n";
    return s + "  " + (v.numel() == 1 ? "" : sizeText(v.dims()) + " ") + v.className() + " enumeration" +
           (v.numel() == 1 ? "" : " array") + "\n\n" + membersText(v) + "\n";
  }
  if (std::string t; arrayObject(v) && v.object()->printed(fmt, t))
    return s + "  " + sizeText(v.dims()) + (v.isEmpty() ? " empty " : " ") + v.className() + "\n\n" + t +
           (t.empty() ? "" : "\n");
  if (std::vector<std::string> t; arrayObject(v) && v.object()->texts(t)) {
    if (v.isEmpty()) return s + "  " + sizeText(v.dims()) + " empty " + v.className() + " array\n\n";
    const std::string kind = v.numel() == 1 ? v.className() : describe(v) + " array";
    return s + "  " + kind + "\n\n" + textColumns(t, v.dims()) + "\n";
  }
  if (c == ClassId::Object) {
    if (v.data<ObjectPtr>().empty()) return s + "  " + sizeText(v.dims()) + " empty " + v.className() + " array\n\n";
    if (v.object()->size() == Dims{1, 1} && v.numel() != 1) {
      std::string names;
      const auto* first = dynamic_cast<const ClassObject*>(v.object().get());
      for (const std::string& p : first ? first->classOf(v.data<ObjectPtr>())->shown : v.object()->properties())
        names += "    " + p + "\n";
      return s + "  " + sizeText(v.dims()) + " " + v.className() + " array with " +
             (names.empty() ? "no properties.\n\n" : "properties:\n\n" + names + "\n");
    }
    if (auto o = dynamic_cast<const ClassObject*>(v.object().get())) {
      if (o->cls->wraps)
        return s + "  " + sizeText(v.dims()) + " " + v.className() + ":\n\n" + dispText(o->base, fmt) + "\n";
    }
    if (v.object()->properties().empty()) return s + "  " + v.className() + " with no properties.\n\n";
    return s + "  " + v.className() + " with properties:\n\n" + dispText(v, fmt) + "\n";
  }
  if (v.isEmpty()) {
    if (c == ClassId::Double && v.ndims() == 2 && v.rows() == 0 && v.cols() == 0) return s + "     []\n\n";
    if (c == ClassId::Char && v.ndims() == 2 && v.rows() == 0 && v.cols() == 0)
      return s +
             "  0\xc3\x97"
             "0 empty char array\n\n";
    std::string kind = v.ndims() == 2 && v.rows() == 1   ? " row vector"
                       : v.ndims() == 2 && v.cols() == 1 ? " column vector"
                                                         : " array";
    if (c == ClassId::Cell) return s + "  " + sizeText(v.dims()) + " empty cell array\n\n";
    return s + "  " + sizeText(v.dims()) + " empty " + v.className() + kind + "\n\n";
  }
  if ((c == ClassId::Char && v.ndims() == 2) || c == ClassId::String) return s + header(v) + matrixBody(v, fmt) + "\n";
  return s + header(v) + dispText(v, fmt) + "\n";
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
