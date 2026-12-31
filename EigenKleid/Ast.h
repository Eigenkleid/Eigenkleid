// EigenKleid: abstract syntax tree of programs.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Ast_H
#define EigenKleid_Ast_H

#include "Token.h"
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace syntax {

enum class Op {
  Plus,
  Minus,
  Not,
  Add,
  Sub,
  Mul,
  Div,
  LDiv,
  Pow,
  EMul,
  EDiv,
  ELDiv,
  EPow,
  Eq,
  Ne,
  Lt,
  Le,
  Gt,
  Ge,
  And,
  Or,
  AndAnd,
  OrOr,
  CTranspose,
  Transpose,
};

inline const char* opName(Op op) {
  static const char* names[] = {
      "+",  "-",  "~", "+",  "-", "*",  "/", "\\", "^",  ".*", "./", ".\\", ".^",
      "==", "~=", "<", "<=", ">", ">=", "&", "|",  "&&", "||", "'",  ".'",
  };
  return names[static_cast<int>(op)];
}

enum class ExprKind {
  Number,
  Char,
  String,
  Ident,
  Colon,
  End,
  Unary,
  Postfix,
  Binary,
  Range,
  Matrix,
  Cell,
  Index,
  AnonFn,
  FuncHandle,
  SuperRef,
  MetaClass,
};

struct Expr {
  ExprKind kind;
  SourceLoc loc;
  bool paren = false;  // written inside parentheses
  Expr(ExprKind k, SourceLoc l) : kind(k), loc(l) {}
  virtual ~Expr() = default;
};
using ExprPtr = std::unique_ptr<Expr>;

struct NumberExpr : Expr {
  double value;
  bool imag;
  IntLiteral integer;  // width 0 for a decimal literal
  uint64_t whole = 0;  // the exact value of a decimal literal above 2^53 that is written as digits alone
  NumberExpr(SourceLoc l, double v, bool im) : Expr(ExprKind::Number, l), value(v), imag(im) {}
};

struct StringExpr : Expr {
  std::string value;
  StringExpr(ExprKind k, SourceLoc l, std::string v) : Expr(k, l), value(std::move(v)) {}
};

struct IdentExpr : Expr {
  std::string name;
  IdentExpr(SourceLoc l, std::string n) : Expr(ExprKind::Ident, l), name(std::move(n)) {}
};

struct UnaryExpr : Expr {
  Op op;
  ExprPtr operand;
  UnaryExpr(ExprKind k, SourceLoc l, Op o, ExprPtr e) : Expr(k, l), op(o), operand(std::move(e)) {}
  ~UnaryExpr() override;
};

struct BinaryExpr : Expr {
  Op op;
  ExprPtr lhs, rhs;
  BinaryExpr(SourceLoc l, Op o, ExprPtr a, ExprPtr b)
      : Expr(ExprKind::Binary, l), op(o), lhs(std::move(a)), rhs(std::move(b)) {}
  ~BinaryExpr() override;
};

struct RangeExpr : Expr {
  ExprPtr start, step, stop;  // step may be null
  RangeExpr(SourceLoc l, ExprPtr a, ExprPtr s, ExprPtr b)
      : Expr(ExprKind::Range, l), start(std::move(a)), step(std::move(s)), stop(std::move(b)) {}
};

struct MatrixExpr : Expr {
  std::vector<std::vector<ExprPtr>> rows;
  MatrixExpr(ExprKind k, SourceLoc l) : Expr(k, l) {}
};

enum class IndexType { Paren, Brace, Field, DynField };

struct IndexExpr : Expr {
  ExprPtr base;
  IndexType type;
  std::vector<ExprPtr> args;  // Paren, Brace; DynField holds the name expression in args[0]
  std::string field;          // Field
  IndexExpr(SourceLoc l, ExprPtr b, IndexType t) : Expr(ExprKind::Index, l), base(std::move(b)), type(t) {}
  ~IndexExpr() override;
};

namespace internal {

// The child that the parser chains without recursion: a + b + c, a.b.c, a''.
inline ExprPtr* spineChild(Expr* e) {
  switch (e->kind) {
    case ExprKind::Binary:
      return &static_cast<BinaryExpr*>(e)->lhs;
    case ExprKind::Index:
      return &static_cast<IndexExpr*>(e)->base;
    case ExprKind::Unary:
    case ExprKind::Postfix:
      return &static_cast<UnaryExpr*>(e)->operand;
    default:
      return nullptr;
  }
}

// Destroys a chain of nodes iteratively, so very long expressions cannot overflow the stack.
inline void destroyChain(ExprPtr p) {
  while (p) {
    ExprPtr* child = spineChild(p.get());
    if (!child) break;
    ExprPtr next = std::move(*child);
    p = std::move(next);
  }
}

}  // namespace internal

inline UnaryExpr::~UnaryExpr() { internal::destroyChain(std::move(operand)); }
inline BinaryExpr::~BinaryExpr() { internal::destroyChain(std::move(lhs)); }
inline IndexExpr::~IndexExpr() { internal::destroyChain(std::move(base)); }

struct AnonFnExpr : Expr {
  std::vector<std::string> params;
  ExprPtr body;
  AnonFnExpr(SourceLoc l) : Expr(ExprKind::AnonFn, l) {}
};

struct FuncHandleExpr : Expr {
  std::string name;
  FuncHandleExpr(SourceLoc l, std::string n) : Expr(ExprKind::FuncHandle, l), name(std::move(n)) {}
};

// "name@Class": superclass method or constructor reference.
struct SuperRefExpr : Expr {
  std::string name, className;
  SuperRefExpr(SourceLoc l, std::string n, std::string c)
      : Expr(ExprKind::SuperRef, l), name(std::move(n)), className(std::move(c)) {}
};

// "?Class": meta-class query.
struct MetaClassExpr : Expr {
  std::string className;
  MetaClassExpr(SourceLoc l, std::string c) : Expr(ExprKind::MetaClass, l), className(std::move(c)) {}
};

enum class StmtKind {
  Expr,
  Assign,
  If,
  For,
  While,
  Switch,
  Try,
  Break,
  Continue,
  Return,
  Global,
  Persistent,
  Command,
  Spmd,
};

struct Stmt {
  StmtKind kind;
  SourceLoc loc;
  bool print = false;  // not terminated by ';'
  Stmt(StmtKind k, SourceLoc l) : kind(k), loc(l) {}
  virtual ~Stmt() = default;
};
using StmtPtr = std::unique_ptr<Stmt>;
using Block = std::vector<StmtPtr>;

struct ExprStmt : Stmt {
  ExprPtr expr;
  ExprStmt(SourceLoc l, ExprPtr e) : Stmt(StmtKind::Expr, l), expr(std::move(e)) {}
};

struct AssignStmt : Stmt {
  std::vector<ExprPtr> lhs;  // null entries stand for '~'
  ExprPtr rhs;
  bool multi = false;  // written as [a, b] = ...
  AssignStmt(SourceLoc l) : Stmt(StmtKind::Assign, l) {}
};

struct IfStmt : Stmt {
  std::vector<std::pair<ExprPtr, Block>> clauses;
  Block elseBody;
  IfStmt(SourceLoc l) : Stmt(StmtKind::If, l) {}
};

struct ForStmt : Stmt {
  ExprPtr var;
  ExprPtr range;
  Block body;
  bool parfor = false;
  ExprPtr limit;  // the most workers of a parfor loop, or null
  ForStmt(SourceLoc l) : Stmt(StmtKind::For, l) {}
};

struct WhileStmt : Stmt {
  ExprPtr cond;
  Block body;
  WhileStmt(SourceLoc l) : Stmt(StmtKind::While, l) {}
};

struct SwitchStmt : Stmt {
  ExprPtr subject;
  std::vector<std::pair<ExprPtr, Block>> cases;
  Block otherwise;
  bool hasOtherwise = false;
  SwitchStmt(SourceLoc l) : Stmt(StmtKind::Switch, l) {}
};

struct TryStmt : Stmt {
  Block body;
  std::string ident;
  Block catchBody;
  TryStmt(SourceLoc l) : Stmt(StmtKind::Try, l) {}
};

struct SpmdStmt : Stmt {
  std::vector<ExprPtr> args;
  Block body;
  SpmdStmt(SourceLoc l) : Stmt(StmtKind::Spmd, l) {}
};

struct DeclStmt : Stmt {
  std::vector<std::string> names;
  DeclStmt(StmtKind k, SourceLoc l) : Stmt(k, l) {}
};

struct CommandStmt : Stmt {
  std::string name;
  std::vector<std::string> args;
  CommandStmt(SourceLoc l) : Stmt(StmtKind::Command, l) {}
};

// "name (dims) Class {validators} = default", in properties and arguments blocks.
struct Declaration {
  SourceLoc loc;
  std::string name;  // may be dotted, as in opts.Name or opts.?Class
  std::vector<ExprPtr> dims;
  bool hasDims = false;
  std::string className;
  std::vector<ExprPtr> validators;
  ExprPtr defaultValue;
};

// "Name" or "~Name" or "Name = value" in a block attribute list.
struct Attribute {
  std::string name;
  ExprPtr value;
  bool negated = false;
};

struct ArgumentsBlock {
  std::vector<Attribute> attrs;
  std::vector<Declaration> decls;
};

struct FunctionDef {
  SourceLoc loc;
  std::string name;
  std::vector<std::string> params, outputs;  // "~" marks an ignored input
  std::vector<ArgumentsBlock> arguments;
  Block body;
  std::vector<std::unique_ptr<FunctionDef>> nested;
  bool endTerminated = false;
};
using FunctionPtr = std::unique_ptr<FunctionDef>;

// A method declared without a body: "[a, b] = name(x, y)".
struct MethodSignature {
  SourceLoc loc;
  std::string name;
  std::vector<std::string> params, outputs;
};

struct ClassDef {
  SourceLoc loc;
  std::string name;
  std::vector<Attribute> attrs;
  std::vector<std::string> superclasses;
  struct Properties {
    std::vector<Attribute> attrs;
    std::vector<Declaration> decls;
  };
  struct Methods {
    std::vector<Attribute> attrs;
    std::vector<FunctionPtr> functions;
    std::vector<MethodSignature> signatures;
  };
  struct Events {
    std::vector<Attribute> attrs;
    std::vector<std::string> names;
  };
  struct Enumeration {
    std::string name;
    std::vector<ExprPtr> args;
    bool hidden = false;
  };
  std::vector<Properties> properties;
  std::vector<Methods> methods;
  std::vector<Events> events;
  std::vector<Enumeration> enumeration;
};
using ClassPtr = std::unique_ptr<ClassDef>;

struct Program {
  Block body;
  std::vector<FunctionPtr> functions;
  std::vector<ClassPtr> classes;
  ExprPtr expr;  // the only content of a program that is one expression
};

// S-expression dump, for parser tests and debugging.
inline void dump(std::ostream& os, const Expr* e);

inline void dumpList(std::ostream& os, const std::vector<ExprPtr>& v) {
  for (const auto& x : v) {
    os << ' ';
    dump(os, x.get());
  }
}

inline void dump(std::ostream& os, const Expr* e) {
  if (!e) {
    os << "~";
    return;
  }
  switch (e->kind) {
    case ExprKind::Number: {
      auto n = static_cast<const NumberExpr*>(e);
      os << n->value << (n->imag ? "i" : "");
      break;
    }
    case ExprKind::Char:
      os << '\'' << static_cast<const StringExpr*>(e)->value << '\'';
      break;
    case ExprKind::String:
      os << '"' << static_cast<const StringExpr*>(e)->value << '"';
      break;
    case ExprKind::Ident:
      os << static_cast<const IdentExpr*>(e)->name;
      break;
    case ExprKind::Colon:
      os << ':';
      break;
    case ExprKind::End:
      os << "end";
      break;
    case ExprKind::Unary:
    case ExprKind::Postfix: {
      auto u = static_cast<const UnaryExpr*>(e);
      os << '(' << (e->kind == ExprKind::Postfix ? "postfix" : "unary") << opName(u->op) << ' ';
      dump(os, u->operand.get());
      os << ')';
      break;
    }
    case ExprKind::Binary: {
      auto b = static_cast<const BinaryExpr*>(e);
      os << '(' << opName(b->op) << ' ';
      dump(os, b->lhs.get());
      os << ' ';
      dump(os, b->rhs.get());
      os << ')';
      break;
    }
    case ExprKind::Range: {
      auto r = static_cast<const RangeExpr*>(e);
      os << "(range ";
      dump(os, r->start.get());
      if (r->step) {
        os << ' ';
        dump(os, r->step.get());
      }
      os << ' ';
      dump(os, r->stop.get());
      os << ')';
      break;
    }
    case ExprKind::Matrix:
    case ExprKind::Cell: {
      auto m = static_cast<const MatrixExpr*>(e);
      os << (e->kind == ExprKind::Matrix ? "[" : "{");
      for (size_t i = 0; i < m->rows.size(); ++i) {
        if (i) os << ';';
        os << "(row";
        dumpList(os, m->rows[i]);
        os << ')';
      }
      os << (e->kind == ExprKind::Matrix ? "]" : "}");
      break;
    }
    case ExprKind::Index: {
      auto x = static_cast<const IndexExpr*>(e);
      static const char* names[] = {"call", "brace", "field", "dynfield"};
      os << '(' << names[static_cast<int>(x->type)] << ' ';
      dump(os, x->base.get());
      if (x->type == IndexType::Field) os << ' ' << x->field;
      dumpList(os, x->args);
      os << ')';
      break;
    }
    case ExprKind::AnonFn: {
      auto a = static_cast<const AnonFnExpr*>(e);
      os << "(@ (";
      for (size_t i = 0; i < a->params.size(); ++i) os << (i ? " " : "") << a->params[i];
      os << ") ";
      dump(os, a->body.get());
      os << ')';
      break;
    }
    case ExprKind::FuncHandle:
      os << '@' << static_cast<const FuncHandleExpr*>(e)->name;
      break;
    case ExprKind::SuperRef: {
      auto x = static_cast<const SuperRefExpr*>(e);
      os << x->name << '@' << x->className;
      break;
    }
    case ExprKind::MetaClass:
      os << '?' << static_cast<const MetaClassExpr*>(e)->className;
      break;
  }
}

inline std::string toString(const Expr* e) {
  std::ostringstream os;
  os.precision(17);
  dump(os, e);
  return os.str();
}

inline void dump(std::ostream& os, const Block& b);

inline void dump(std::ostream& os, const Stmt* s) {
  switch (s->kind) {
    case StmtKind::Expr:
      dump(os, static_cast<const ExprStmt*>(s)->expr.get());
      break;
    case StmtKind::Assign: {
      auto a = static_cast<const AssignStmt*>(s);
      os << "(= ";
      if (a->multi) {
        os << '[';
        for (size_t i = 0; i < a->lhs.size(); ++i) {
          if (i) os << ' ';
          dump(os, a->lhs[i].get());
        }
        os << ']';
      } else
        dump(os, a->lhs[0].get());
      os << ' ';
      dump(os, a->rhs.get());
      os << ')';
      break;
    }
    case StmtKind::If: {
      auto x = static_cast<const IfStmt*>(s);
      os << "(if";
      for (const auto& c : x->clauses) {
        os << ' ';
        dump(os, c.first.get());
        os << ' ';
        dump(os, c.second);
      }
      if (!x->elseBody.empty()) {
        os << " else ";
        dump(os, x->elseBody);
      }
      os << ')';
      break;
    }
    case StmtKind::For: {
      auto x = static_cast<const ForStmt*>(s);
      os << (x->parfor ? "(parfor " : "(for ");
      dump(os, x->var.get());
      os << ' ';
      dump(os, x->range.get());
      os << ' ';
      dump(os, x->body);
      os << ')';
      break;
    }
    case StmtKind::While: {
      auto x = static_cast<const WhileStmt*>(s);
      os << "(while ";
      dump(os, x->cond.get());
      os << ' ';
      dump(os, x->body);
      os << ')';
      break;
    }
    case StmtKind::Switch: {
      auto x = static_cast<const SwitchStmt*>(s);
      os << "(switch ";
      dump(os, x->subject.get());
      for (const auto& c : x->cases) {
        os << " (case ";
        dump(os, c.first.get());
        os << ' ';
        dump(os, c.second);
        os << ')';
      }
      if (x->hasOtherwise) {
        os << " (otherwise ";
        dump(os, x->otherwise);
        os << ')';
      }
      os << ')';
      break;
    }
    case StmtKind::Try: {
      auto x = static_cast<const TryStmt*>(s);
      os << "(try ";
      dump(os, x->body);
      os << " (catch" << (x->ident.empty() ? "" : " " + x->ident) << ' ';
      dump(os, x->catchBody);
      os << "))";
      break;
    }
    case StmtKind::Break:
      os << "(break)";
      break;
    case StmtKind::Continue:
      os << "(continue)";
      break;
    case StmtKind::Return:
      os << "(return)";
      break;
    case StmtKind::Global:
    case StmtKind::Persistent: {
      auto x = static_cast<const DeclStmt*>(s);
      os << (s->kind == StmtKind::Global ? "(global" : "(persistent");
      for (const auto& n : x->names) os << ' ' << n;
      os << ')';
      break;
    }
    case StmtKind::Spmd: {
      auto x = static_cast<const SpmdStmt*>(s);
      os << "(spmd";
      dumpList(os, x->args);
      os << ' ';
      dump(os, x->body);
      os << ')';
      break;
    }
    case StmtKind::Command: {
      auto x = static_cast<const CommandStmt*>(s);
      os << "(command " << x->name;
      for (const auto& a : x->args) os << " '" << a << '\'';
      os << ')';
      break;
    }
  }
  if (s->print) os << '!';
}

inline void dump(std::ostream& os, const Block& b) {
  os << '{';
  for (size_t i = 0; i < b.size(); ++i) {
    if (i) os << ' ';
    dump(os, b[i].get());
  }
  os << '}';
}

inline void dump(std::ostream& os, const std::vector<Attribute>& attrs) {
  if (attrs.empty()) return;
  os << " (attrs";
  for (const auto& a : attrs) {
    os << ' ' << (a.negated ? "~" : "") << a.name;
    if (a.value) {
      os << '=';
      dump(os, a.value.get());
    }
  }
  os << ')';
}

inline void dump(std::ostream& os, const Declaration& d) {
  os << '(' << d.name;
  if (d.hasDims) {
    os << " (dims";
    dumpList(os, d.dims);
    os << ')';
  }
  if (!d.className.empty()) os << ' ' << d.className;
  if (!d.validators.empty()) {
    os << " {";
    dumpList(os, d.validators);
    os << " }";
  }
  if (d.defaultValue) {
    os << " = ";
    dump(os, d.defaultValue.get());
  }
  os << ')';
}

inline void dump(std::ostream& os, const FunctionDef& f) {
  os << "(function [";
  for (size_t i = 0; i < f.outputs.size(); ++i) os << (i ? " " : "") << f.outputs[i];
  os << "] " << f.name << " (";
  for (size_t i = 0; i < f.params.size(); ++i) os << (i ? " " : "") << f.params[i];
  os << ") ";
  for (const auto& b : f.arguments) {
    os << "(arguments";
    dump(os, b.attrs);
    for (const auto& d : b.decls) {
      os << ' ';
      dump(os, d);
    }
    os << ") ";
  }
  dump(os, f.body);
  for (const auto& n : f.nested) {
    os << ' ';
    dump(os, *n);
  }
  os << ')';
}

inline void dump(std::ostream& os, const ClassDef& c) {
  os << "(classdef";
  dump(os, c.attrs);
  os << ' ' << c.name;
  for (const auto& s : c.superclasses) os << " <" << s;
  for (const auto& p : c.properties) {
    os << " (properties";
    dump(os, p.attrs);
    for (const auto& d : p.decls) {
      os << ' ';
      dump(os, d);
    }
    os << ')';
  }
  for (const auto& m : c.methods) {
    os << " (methods";
    dump(os, m.attrs);
    for (const auto& f : m.functions) {
      os << ' ';
      dump(os, *f);
    }
    for (const auto& g : m.signatures) {
      os << " (signature [";
      for (size_t i = 0; i < g.outputs.size(); ++i) os << (i ? " " : "") << g.outputs[i];
      os << "] " << g.name << " (";
      for (size_t i = 0; i < g.params.size(); ++i) os << (i ? " " : "") << g.params[i];
      os << "))";
    }
    os << ')';
  }
  for (const auto& e : c.events) {
    os << " (events";
    dump(os, e.attrs);
    for (const auto& n : e.names) os << ' ' << n;
    os << ')';
  }
  if (!c.enumeration.empty()) {
    os << " (enumeration";
    for (const auto& e : c.enumeration) {
      os << ' ' << e.name;
      if (!e.args.empty()) {
        os << '(';
        dumpList(os, e.args);
        os << " )";
      }
    }
    os << ')';
  }
  os << ')';
}

inline std::string toString(const Program& p) {
  std::ostringstream os;
  os.precision(17);
  dump(os, p.body);
  for (const auto& c : p.classes) {
    os << ' ';
    dump(os, *c);
  }
  for (const auto& f : p.functions) {
    os << ' ';
    dump(os, *f);
  }
  return os.str();
}

}  // namespace syntax
}  // namespace EigenKleid

#endif
