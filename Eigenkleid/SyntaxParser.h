// Eigenkleid: recursive descent parser for statements, with Pratt-style expression levels.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SyntaxParser_H
#define Eigenkleid_SyntaxParser_H

#include "Ast.h"
#include "Features.h"
#include "Lexer.h"
#include <initializer_list>

namespace Eigenkleid {
namespace syntax {

struct ParseOptions {
  LexOptions lex;
  Features features;
  int maxDepth = 200;                                  // nesting limit, protects the stack
  std::function<bool(const std::string&)> isVariable;  // workspace variables, for command syntax at script level
};

class Parser {
 public:
  explicit Parser(const ParseOptions& options = ParseOptions()) : m_opt(options) {}

  Program parseProgram(const std::string& src) {
    start(src);
    Program prog;
    while (true) {
      skipSeparators();
      if (at(Tok::Eof)) break;
      if (at(Tok::KwClassdef)) {
        prog.classes.push_back(parseClassdef());
        continue;
      }
      if (at(Tok::KwFunction)) {
        parseFunctions(prog.functions);
        continue;
      }
      prog.body.push_back(parseStatement());
    }
    return prog;
  }

  ExprPtr parseExpression(const std::string& src) {
    start(src);
    ExprPtr e = parseExpr();
    if (!at(Tok::Eof)) unexpected();
    return e;
  }
  // The one expression of a text such as "x + 1;", which can have line ends around it and ends as a statement does.
  ExprPtr parseOnlyStatement(const std::string& src) {
    start(src);
    while (accept(Tok::Newline)) {
    }
    ExprPtr e = parseExpr();
    accept(Tok::Comma);
    while (accept(Tok::Semi) || accept(Tok::Newline)) {
    }
    if (!at(Tok::Eof)) unexpected();
    return e;
  }

 private:
  ParseOptions m_opt;
  std::unique_ptr<Lexer> m_lex;
  std::vector<std::set<std::string>> m_scopes;  // names assigned so far, for command syntax
  size_t m_pos = 0;
  int m_depth = 0;
  int m_indexDepth = 0;

  struct DepthGuard {
    Parser& p;
    DepthGuard(Parser& p) : p(p) {
      if (++p.m_depth > p.m_opt.maxDepth) throw SyntaxError("Expression nested too deeply", p.cur().loc);
    }
    ~DepthGuard() { --p.m_depth; }
  };

  void start(const std::string& src) {
    m_lex.reset(new Lexer(src, m_opt.lex));
    m_lex->setVariableTest([this](const std::string& n) {
      if (m_scopes.empty()) return false;
      return m_scopes.back().count(n) > 0 || (m_scopes.size() == 1 && m_opt.isVariable && m_opt.isVariable(n));
    });
    m_scopes.assign(1, std::set<std::string>());
    m_pos = 0;
    m_depth = 0;
    m_indexDepth = 0;
  }

  const Token& cur() const { return m_lex->at(m_pos); }
  const Token& ahead(size_t k = 1) const { return m_lex->at(m_pos + k); }
  bool at(Tok k) const { return cur().kind == k; }
  bool atAny(std::initializer_list<Tok> ks) const {
    for (Tok k : ks)
      if (at(k)) return true;
    return false;
  }
  const Token& next() {
    const Token& t = m_lex->at(m_pos);
    if (t.kind != Tok::Eof) ++m_pos;
    return t;
  }
  bool atWord(const char* w) const { return at(Tok::Ident) && cur().text == w; }

  void declare(const std::string& name) { m_scopes.back().insert(name); }
  void declareRoot(const Expr* e) {
    while (e && e->kind == ExprKind::Index) e = static_cast<const IndexExpr*>(e)->base.get();
    if (e && e->kind == ExprKind::Ident) declare(static_cast<const IdentExpr*>(e)->name);
  }
  void require(bool enabled, const char* feature, SourceLoc loc) const {
    if (!enabled) throw SyntaxError(std::string(feature) + " support is disabled in this build", loc);
  }
  std::string dottedName() {
    std::string name = expect(Tok::Ident).text;
    while (at(Tok::Dot) && ahead().kind == Tok::Ident) {
      next();
      name += "." + next().text;
    }
    return name;
  }
  bool accept(Tok k) {
    if (at(k)) {
      next();
      return true;
    }
    return false;
  }

  [[noreturn]] void unexpected() const {
    const Token& t = cur();
    std::string what = tokName(t.kind);
    if (t.kind == Tok::Ident || t.kind == Tok::Number) what += " '" + t.text + "'";
    throw SyntaxError("Unexpected " + what, t.loc);
  }
  const Token& expect(Tok k) {
    if (!at(k)) {
      const Token& t = cur();
      throw SyntaxError(std::string("Expected ") + tokName(k) + " but found " + tokName(t.kind), t.loc);
    }
    return next();
  }

  void skipSeparators() {
    while (atAny({Tok::Newline, Tok::Semi, Tok::Comma})) next();
  }
  void skipNewlines() {
    while (at(Tok::Newline)) next();
  }

  // ---- statements ----

  Block parseBlock(std::initializer_list<Tok> terminators) {
    Block b;
    while (true) {
      skipSeparators();
      for (Tok t : terminators)
        if (at(t)) return b;
      if (at(Tok::Eof)) return b;
      if (at(Tok::KwFunction)) throw SyntaxError("Function definitions are not allowed here", cur().loc);
      b.push_back(parseStatement());
    }
  }

  // Ends a statement; sets whether the result is printed.
  void endStatement(Stmt& s) {
    if (at(Tok::Semi)) {
      s.print = false;
      next();
    } else if (at(Tok::Comma) || at(Tok::Newline)) {
      s.print = true;
      next();
    } else if (at(Tok::Eof))
      s.print = true;
    else if (atAny({Tok::KwEnd, Tok::KwElse, Tok::KwElseif, Tok::KwCase, Tok::KwOtherwise, Tok::KwCatch,
                    Tok::KwFunction}))
      s.print = true;
    else
      unexpected();
    if (s.kind != StmtKind::Expr && s.kind != StmtKind::Assign && s.kind != StmtKind::Command) s.print = false;
  }

  void expectEnd(const char* what, SourceLoc loc) {
    if (!at(Tok::KwEnd))
      throw SyntaxError(std::string("Missing 'end' for '") + what + "' started at line " + std::to_string(loc.line),
                        cur().loc);
    next();
  }

  // Optional separator after a block header such as "if x" or "for i = 1:3".
  void endHeader() {
    if (atAny({Tok::Comma, Tok::Semi, Tok::Newline})) next();
  }

  StmtPtr parseStatement() {
    DepthGuard g(*this);
    SourceLoc loc = cur().loc;
    StmtPtr s;
    switch (cur().kind) {
      case Tok::KwIf: {
        next();
        auto x = std::make_unique<IfStmt>(loc);
        ExprPtr cond = parseExpr();
        endHeader();
        Block body = parseBlock({Tok::KwElseif, Tok::KwElse, Tok::KwEnd});
        x->clauses.emplace_back(std::move(cond), std::move(body));
        while (at(Tok::KwElseif)) {
          next();
          ExprPtr c = parseExpr();
          endHeader();
          Block b = parseBlock({Tok::KwElseif, Tok::KwElse, Tok::KwEnd});
          x->clauses.emplace_back(std::move(c), std::move(b));
        }
        if (accept(Tok::KwElse)) x->elseBody = parseBlock({Tok::KwEnd});
        expectEnd("if", loc);
        s = std::move(x);
        break;
      }
      case Tok::KwFor:
      case Tok::KwParfor: {
        bool par = at(Tok::KwParfor);
        next();
        auto x = std::make_unique<ForStmt>(loc);
        x->parfor = par;
        bool paren = accept(Tok::LParen);
        x->var = parsePostfix();
        checkLvalue(x->var.get());
        declareRoot(x->var.get());
        expect(Tok::Assign);
        x->range = parseExpr();
        if (paren) {
          if (par && accept(Tok::Comma)) x->limit = parseExpr();
          expect(Tok::RParen);
        }
        endHeader();
        x->body = parseBlock({Tok::KwEnd});
        expectEnd(par ? "parfor" : "for", loc);
        s = std::move(x);
        break;
      }
      case Tok::KwWhile: {
        next();
        auto x = std::make_unique<WhileStmt>(loc);
        x->cond = parseExpr();
        endHeader();
        x->body = parseBlock({Tok::KwEnd});
        expectEnd("while", loc);
        s = std::move(x);
        break;
      }
      case Tok::KwSwitch: {
        next();
        auto x = std::make_unique<SwitchStmt>(loc);
        x->subject = parseExpr();
        endHeader();
        skipSeparators();
        while (at(Tok::KwCase)) {
          next();
          ExprPtr c = parseExpr();
          endHeader();
          Block b = parseBlock({Tok::KwCase, Tok::KwOtherwise, Tok::KwEnd});
          x->cases.emplace_back(std::move(c), std::move(b));
        }
        if (accept(Tok::KwOtherwise)) {
          x->hasOtherwise = true;
          x->otherwise = parseBlock({Tok::KwEnd});
        }
        expectEnd("switch", loc);
        s = std::move(x);
        break;
      }
      case Tok::KwTry: {
        next();
        auto x = std::make_unique<TryStmt>(loc);
        x->body = parseBlock({Tok::KwCatch, Tok::KwEnd});
        if (accept(Tok::KwCatch)) {
          if (at(Tok::Ident) && ahead().kind != Tok::Assign && ahead().kind != Tok::LParen &&
              ahead().kind != Tok::Dot) {
            x->ident = cur().text;
            declare(x->ident);
            next();
          }
          x->catchBody = parseBlock({Tok::KwEnd});
        }
        expectEnd("try", loc);
        s = std::move(x);
        break;
      }
      case Tok::KwSpmd: {
        next();
        auto x = std::make_unique<SpmdStmt>(loc);
        if (at(Tok::LParen)) {
          next();
          parseArgs(x->args, Tok::RParen, false);
        }
        endHeader();
        x->body = parseBlock({Tok::KwEnd});
        expectEnd("spmd", loc);
        s = std::move(x);
        break;
      }
      case Tok::KwClassdef:
        throw SyntaxError("A classdef block must be at the top level of a file", loc);
      case Tok::KwBreak:
        next();
        s = std::make_unique<Stmt>(StmtKind::Break, loc);
        break;
      case Tok::KwContinue:
        next();
        s = std::make_unique<Stmt>(StmtKind::Continue, loc);
        break;
      case Tok::KwReturn:
        next();
        s = std::make_unique<Stmt>(StmtKind::Return, loc);
        break;
      case Tok::KwGlobal:
      case Tok::KwPersistent: {
        auto x = std::make_unique<DeclStmt>(at(Tok::KwGlobal) ? StmtKind::Global : StmtKind::Persistent, loc);
        next();
        while (at(Tok::Ident)) {
          x->names.push_back(next().text);
          declare(x->names.back());
        }
        if (x->names.empty()) unexpected();
        s = std::move(x);
        break;
      }
      case Tok::Command: {
        auto x = std::make_unique<CommandStmt>(loc);
        x->name = cur().text;
        x->args = cur().args;
        next();
        s = std::move(x);
        break;
      }
      case Tok::LBracket:
        if (isMultiAssign()) {
          s = parseMultiAssign();
          break;
        }
        s = parseExprStatement();
        break;
      default:
        s = parseExprStatement();
        break;
    }
    endStatement(*s);
    return s;
  }

  // Looks past a "[ ... ]" for a following '='.
  bool isMultiAssign() const {
    int d = 0;
    for (size_t i = m_pos;; ++i) {
      Tok k = m_lex->at(i).kind;
      if (k == Tok::LBracket || k == Tok::LParen || k == Tok::LBrace)
        ++d;
      else if (k == Tok::RBracket || k == Tok::RParen || k == Tok::RBrace) {
        if (--d == 0) return m_lex->at(i + 1).kind == Tok::Assign;
      } else if (k == Tok::Eof || (d == 0 && k == Tok::Newline))
        return false;
    }
  }

  StmtPtr parseMultiAssign() {
    auto a = std::make_unique<AssignStmt>(cur().loc);
    a->multi = true;
    expect(Tok::LBracket);
    while (!at(Tok::RBracket)) {
      if (at(Tok::Not) && (ahead().kind == Tok::Comma || ahead().kind == Tok::RBracket)) {
        next();
        a->lhs.push_back(nullptr);
      } else {
        ExprPtr e = parsePostfix();
        checkLvalue(e.get());
        declareRoot(e.get());
        a->lhs.push_back(std::move(e));
      }
      if (!accept(Tok::Comma) && !at(Tok::RBracket)) unexpected();
    }
    next();
    if (a->lhs.empty()) throw SyntaxError("Empty assignment target list", a->loc);
    expect(Tok::Assign);
    a->rhs = parseExpr();
    return a;
  }

  StmtPtr parseExprStatement() {
    SourceLoc loc = cur().loc;
    ExprPtr e = parseExpr();
    if (at(Tok::Assign)) {
      checkLvalue(e.get());
      declareRoot(e.get());
      next();
      auto a = std::make_unique<AssignStmt>(loc);
      a->lhs.push_back(std::move(e));
      a->rhs = parseExpr();
      return a;
    }
    return std::make_unique<ExprStmt>(loc, std::move(e));
  }

  static bool isLvalue(const Expr* e) {
    if (e->paren) return false;
    if (e->kind == ExprKind::Ident) return true;
    if (e->kind == ExprKind::Index) return isLvalue(static_cast<const IndexExpr*>(e)->base.get());
    return false;
  }
  void checkLvalue(const Expr* e) const {
    if (!isLvalue(e)) throw SyntaxError("Invalid assignment target", e->loc);
  }

  // Reads a function, and those that follow it up to its end, or up to the end of the file when it has none. Only an
  // end makes a function nested in the one before it; functions without one stand side by side. So the open functions
  // are in a list, and their number has no limit. The depth of nested functions has the limit maxDepth.
  void parseFunctions(std::vector<FunctionPtr>& list) {
    struct Scopes {
      Parser& p;
      const size_t before = p.m_scopes.size();
      ~Scopes() { p.m_scopes.resize(before); }
    } scopes{*this};
    struct Open {
      FunctionPtr f;
      int height = 1;  // levels of functions, with the nested ones
    };
    std::vector<Open> open;
    while (true) {
      if (at(Tok::KwFunction)) {
        m_scopes.emplace_back();
        open.push_back({parseFunctionStart()});
      }
      Block part = parseBlock({Tok::KwEnd, Tok::KwFunction});
      for (auto& st : part) open.back().f->body.push_back(std::move(st));
      if (at(Tok::KwFunction)) continue;
      const SourceLoc loc = cur().loc;
      if (!accept(Tok::KwEnd)) break;
      Open done = std::move(open.back());
      open.pop_back();
      m_scopes.pop_back();
      done.f->endTerminated = true;
      if (open.empty()) {
        list.push_back(std::move(done.f));
        return;
      }
      open.back().height = std::max(open.back().height, done.height + 1);
      if (done.height >= m_opt.maxDepth) throw SyntaxError("Functions nested too deeply", loc);
      open.back().f->nested.push_back(std::move(done.f));
    }
    for (Open& o : open) {
      std::vector<FunctionPtr> nested = std::move(o.f->nested);
      o.f->nested.clear();
      list.push_back(std::move(o.f));
      for (FunctionPtr& n : nested) list.push_back(std::move(n));
    }
  }

  // The line with the name, the inputs and the outputs, and the blocks of arguments.
  FunctionPtr parseFunctionStart() {
    auto f = std::make_unique<FunctionDef>();
    f->loc = cur().loc;
    expect(Tok::KwFunction);
    // outputs
    if (at(Tok::LBracket)) {
      next();
      while (!at(Tok::RBracket)) {
        f->outputs.push_back(expect(Tok::Ident).text);
        if (!accept(Tok::Comma) && !at(Tok::RBracket)) unexpected();
      }
      next();
      expect(Tok::Assign);
      f->name = parseFunctionName();
    } else {
      std::string first = parseFunctionName();
      if (accept(Tok::Assign)) {
        f->outputs.push_back(first);
        f->name = parseFunctionName();
      } else {
        f->name = first;
      }
    }
    if (accept(Tok::LParen)) {
      while (!at(Tok::RParen)) {
        if (accept(Tok::Not))
          f->params.push_back("~");
        else
          f->params.push_back(expect(Tok::Ident).text);
        if (!accept(Tok::Comma) && !at(Tok::RParen)) unexpected();
      }
      next();
    }
    for (const auto& n : f->params) declare(n);
    for (const auto& n : f->outputs) declare(n);
    m_lex->setArgumentsBlock(true);
    skipSeparators();
    while (atWord("arguments") &&
           (ahead().kind == Tok::Newline || ahead().kind == Tok::LParen || ahead().kind == Tok::Ident ||
            ahead().kind == Tok::Semi || ahead().kind == Tok::Comma)) {
      m_lex->setDeclarationMode(true);
      next();
      ArgumentsBlock b;
      if (at(Tok::LParen)) b.attrs = parseAttributes();
      parseDeclarations(b.decls);
      f->arguments.push_back(std::move(b));
      skipSeparators();
    }
    m_lex->setArgumentsBlock(false);
    return f;
  }

  // ---- classdef ----

  std::vector<Attribute> parseAttributes() {
    std::vector<Attribute> attrs;
    expect(Tok::LParen);
    while (!at(Tok::RParen)) {
      Attribute a;
      a.negated = accept(Tok::Not);
      a.name = expect(Tok::Ident).text;
      if (accept(Tok::Assign)) a.value = parseExpr();
      attrs.push_back(std::move(a));
      if (!accept(Tok::Comma) && !at(Tok::RParen)) unexpected();
    }
    next();
    return attrs;
  }

  // Lines of "name (dims) Class {validators} = default" up to 'end'; the lexer is in declaration mode.
  void parseDeclarations(std::vector<Declaration>& decls) {
    SourceLoc loc = cur().loc;
    while (true) {
      skipSeparators();
      if (at(Tok::KwEnd)) break;
      if (at(Tok::Eof)) throw SyntaxError("Missing 'end' for a declaration block", loc);
      Declaration d;
      d.loc = cur().loc;
      d.name = expect(Tok::Ident).text;
      while (at(Tok::Dot)) {
        next();
        if (accept(Tok::Question)) {
          d.name += ".?" + dottedName();
          break;
        }
        d.name += "." + expect(Tok::Ident).text;
      }
      if (at(Tok::LParen)) {
        next();
        d.hasDims = true;
        parseArgs(d.dims, Tok::RParen, false);
      }
      if (at(Tok::Ident)) d.className = dottedName();
      if (at(Tok::LBrace)) {
        next();
        while (!at(Tok::RBrace)) {
          d.validators.push_back(parseExpr());
          if (!accept(Tok::Comma) && !at(Tok::RBrace)) unexpected();
        }
        next();
      }
      if (accept(Tok::Assign)) d.defaultValue = parseExpr();
      if (!atAny({Tok::Newline, Tok::Semi, Tok::Comma, Tok::KwEnd, Tok::Eof})) unexpected();
      decls.push_back(std::move(d));
    }
    m_lex->setDeclarationMode(false);
    next();
  }

  ClassPtr parseClassdef() {
    auto c = std::make_unique<ClassDef>();
    c->loc = cur().loc;
    require(m_opt.features.classdef, "classdef", c->loc);
    expect(Tok::KwClassdef);
    if (at(Tok::LParen)) c->attrs = parseAttributes();
    c->name = dottedName();
    if (accept(Tok::Lt)) {
      c->superclasses.push_back(dottedName());
      while (accept(Tok::And)) c->superclasses.push_back(dottedName());
    }
    // No command syntax, except in the methods.
    m_lex->setDeclarationMode(true);
    while (true) {
      skipSeparators();
      if (at(Tok::KwEnd)) {
        m_lex->setDeclarationMode(false);
        next();
        break;
      }
      if (at(Tok::Eof)) throw SyntaxError("Missing 'end' for classdef '" + c->name + "'", c->loc);
      if (atWord("properties")) {
        next();
        ClassDef::Properties p;
        if (at(Tok::LParen)) p.attrs = parseAttributes();
        parseDeclarations(p.decls);
        m_lex->setDeclarationMode(true);
        c->properties.push_back(std::move(p));
      } else if (atWord("methods")) {
        next();
        ClassDef::Methods m;
        if (at(Tok::LParen)) m.attrs = parseAttributes();
        m_lex->setDeclarationMode(false);
        parseMethods(m);
        m_lex->setDeclarationMode(true);
        c->methods.push_back(std::move(m));
      } else if (atWord("events")) {
        next();
        ClassDef::Events e;
        if (at(Tok::LParen)) e.attrs = parseAttributes();
        while (true) {
          skipSeparators();
          if (at(Tok::KwEnd)) break;
          e.names.push_back(expect(Tok::Ident).text);
        }
        next();
        c->events.push_back(std::move(e));
      } else if (atWord("enumeration")) {
        next();
        bool hidden = false;
        if (at(Tok::LParen))
          for (const Attribute& a : parseAttributes()) {
            if (a.name != "Hidden" && a.name != "Description")
              throw SyntaxError("Unknown attribute '" + a.name + "' of an enumeration block", cur().loc);
            const auto* word =
                a.value && a.value->kind == ExprKind::Ident ? static_cast<const IdentExpr*>(a.value.get()) : nullptr;
            if (a.name == "Hidden") hidden = !a.negated && !(word && word->name == "false");
          }
        while (true) {
          skipSeparators();
          if (at(Tok::KwEnd)) break;
          ClassDef::Enumeration en;
          en.name = expect(Tok::Ident).text;
          en.hidden = hidden;
          if (accept(Tok::LParen)) parseArgs(en.args, Tok::RParen, false);
          c->enumeration.push_back(std::move(en));
        }
        next();
      } else {
        unexpected();
      }
    }
    return c;
  }

  void parseMethods(ClassDef::Methods& m) {
    SourceLoc loc = cur().loc;
    while (true) {
      skipSeparators();
      if (accept(Tok::KwEnd)) return;
      if (at(Tok::Eof)) throw SyntaxError("Missing 'end' for a methods block", loc);
      if (at(Tok::KwFunction)) {
        parseFunctions(m.functions);
        continue;
      }
      MethodSignature sig;
      sig.loc = cur().loc;
      if (accept(Tok::LBracket)) {
        while (!at(Tok::RBracket)) {
          sig.outputs.push_back(expect(Tok::Ident).text);
          if (!accept(Tok::Comma) && !at(Tok::RBracket)) unexpected();
        }
        next();
        expect(Tok::Assign);
        sig.name = parseFunctionName();
      } else {
        std::string first = parseFunctionName();
        if (accept(Tok::Assign)) {
          sig.outputs.push_back(first);
          sig.name = parseFunctionName();
        } else {
          sig.name = first;
        }
      }
      if (accept(Tok::LParen)) {
        while (!at(Tok::RParen)) {
          if (accept(Tok::Not))
            sig.params.push_back("~");
          else
            sig.params.push_back(expect(Tok::Ident).text);
          if (!accept(Tok::Comma) && !at(Tok::RParen)) unexpected();
        }
        next();
      }
      if (!atAny({Tok::Newline, Tok::Semi, Tok::Comma, Tok::KwEnd, Tok::Eof})) unexpected();
      m.signatures.push_back(std::move(sig));
    }
  }

  std::string parseFunctionName() {
    if (at(Tok::KwEnd) && ahead().kind == Tok::LParen) return next().text;  // a class overloads end
    std::string name = expect(Tok::Ident).text;
    while (at(Tok::Dot) && ahead().kind == Tok::Ident) {  // set.prop / get.prop style names
      next();
      name += "." + next().text;
    }
    return name;
  }

  // ---- expressions, lowest precedence first ----

  ExprPtr parseExpr() {
    DepthGuard g(*this);
    return parseOrOr();
  }

  ExprPtr binary(SourceLoc loc, Op op, ExprPtr a, ExprPtr b) {
    return std::make_unique<BinaryExpr>(loc, op, std::move(a), std::move(b));
  }

  ExprPtr parseOrOr() {
    ExprPtr e = parseAndAnd();
    while (at(Tok::OrOr)) {
      SourceLoc l = next().loc;
      e = binary(l, Op::OrOr, std::move(e), parseAndAnd());
    }
    return e;
  }
  ExprPtr parseAndAnd() {
    ExprPtr e = parseOr();
    while (at(Tok::AndAnd)) {
      SourceLoc l = next().loc;
      e = binary(l, Op::AndAnd, std::move(e), parseOr());
    }
    return e;
  }
  ExprPtr parseOr() {
    ExprPtr e = parseAnd();
    while (at(Tok::Or)) {
      SourceLoc l = next().loc;
      e = binary(l, Op::Or, std::move(e), parseAnd());
    }
    return e;
  }
  ExprPtr parseAnd() {
    ExprPtr e = parseCmp();
    while (at(Tok::And)) {
      SourceLoc l = next().loc;
      e = binary(l, Op::And, std::move(e), parseCmp());
    }
    return e;
  }
  ExprPtr parseCmp() {
    ExprPtr e = parseRange();
    while (true) {
      Op op;
      switch (cur().kind) {
        case Tok::Eq:
          op = Op::Eq;
          break;
        case Tok::Ne:
          op = Op::Ne;
          break;
        case Tok::Lt:
          op = Op::Lt;
          break;
        case Tok::Le:
          op = Op::Le;
          break;
        case Tok::Gt:
          op = Op::Gt;
          break;
        case Tok::Ge:
          op = Op::Ge;
          break;
        default:
          return e;
      }
      SourceLoc l = next().loc;
      e = binary(l, op, std::move(e), parseRange());
    }
  }
  ExprPtr parseRange() {
    ExprPtr e = parseAdd();
    if (!at(Tok::Colon)) return e;
    SourceLoc l = next().loc;
    ExprPtr b = parseAdd();
    if (at(Tok::Colon)) {
      next();
      ExprPtr c = parseAdd();
      return std::make_unique<RangeExpr>(l, std::move(e), std::move(b), std::move(c));
    }
    return std::make_unique<RangeExpr>(l, std::move(e), nullptr, std::move(b));
  }
  ExprPtr parseAdd() {
    ExprPtr e = parseMul();
    while (true) {
      Op op;
      switch (cur().kind) {
        case Tok::Plus:
        case Tok::EPlus:
          op = Op::Add;
          break;
        case Tok::Minus:
        case Tok::EMinus:
          op = Op::Sub;
          break;
        default:
          return e;
      }
      SourceLoc l = next().loc;
      e = binary(l, op, std::move(e), parseMul());
    }
  }
  ExprPtr parseMul() {
    ExprPtr e = parseUnary();
    while (true) {
      Op op;
      switch (cur().kind) {
        case Tok::Mul:
          op = Op::Mul;
          break;
        case Tok::Div:
          op = Op::Div;
          break;
        case Tok::LDiv:
          op = Op::LDiv;
          break;
        case Tok::EMul:
          op = Op::EMul;
          break;
        case Tok::EDiv:
          op = Op::EDiv;
          break;
        case Tok::ELDiv:
          op = Op::ELDiv;
          break;
        default:
          return e;
      }
      SourceLoc l = next().loc;
      e = binary(l, op, std::move(e), parseUnary());
    }
  }
  bool prefixOp(Op& op) const {
    switch (cur().kind) {
      case Tok::Plus:
        op = Op::Plus;
        return true;
      case Tok::Minus:
        op = Op::Minus;
        return true;
      case Tok::Not:
        op = Op::Not;
        return true;
      default:
        return false;
    }
  }
  ExprPtr parseUnary() {
    Op op;
    if (prefixOp(op)) {
      DepthGuard g(*this);
      SourceLoc l = next().loc;
      return std::make_unique<UnaryExpr>(ExprKind::Unary, l, op, parseUnary());
    }
    return parsePower();
  }
  // Power and transpose share one left-associative level; the exponent may carry a prefix sign.
  ExprPtr parsePower() {
    ExprPtr e = parsePostfix();
    while (true) {
      if (at(Tok::CTranspose) || at(Tok::Transpose)) {
        Op op = at(Tok::CTranspose) ? Op::CTranspose : Op::Transpose;
        SourceLoc l = next().loc;
        e = std::make_unique<UnaryExpr>(ExprKind::Postfix, l, op, std::move(e));
      } else if (at(Tok::Pow) || at(Tok::EPow)) {
        Op op = at(Tok::Pow) ? Op::Pow : Op::EPow;
        SourceLoc l = next().loc;
        e = binary(l, op, std::move(e), parsePowerOperand());
      } else {
        return e;
      }
    }
  }
  ExprPtr parsePowerOperand() {
    Op op;
    if (prefixOp(op)) {
      DepthGuard g(*this);
      SourceLoc l = next().loc;
      return std::make_unique<UnaryExpr>(ExprKind::Unary, l, op, parsePowerOperand());
    }
    return parsePostfix();
  }

  ExprPtr parsePostfix() {
    ExprPtr e = parsePrimary();
    if (e->kind == ExprKind::Ident && !e->paren && at(Tok::At) && !cur().spaceBefore && ahead().kind == Tok::Ident) {
      require(m_opt.features.classdef, "classdef", cur().loc);
      next();
      std::string cls = dottedName();
      e = std::make_unique<SuperRefExpr>(e->loc, static_cast<IdentExpr*>(e.get())->name, cls);
    }
    while (true) {
      if (at(Tok::LParen) || at(Tok::LBrace)) {
        bool brace = at(Tok::LBrace);
        if (brace) require(m_opt.features.containers, "Cell array", cur().loc);
        // "a {1}" inside a matrix is two elements; the lexer then emits a comma first.
        SourceLoc l = next().loc;
        auto x = std::make_unique<IndexExpr>(l, std::move(e), brace ? IndexType::Brace : IndexType::Paren);
        parseArgs(x->args, brace ? Tok::RBrace : Tok::RParen);
        e = std::move(x);
      } else if (at(Tok::Dot)) {
        require(m_opt.features.containers || m_opt.features.classdef, "Struct", cur().loc);
        SourceLoc l = next().loc;
        if (at(Tok::Ident)) {
          std::string field = next().text;
          if (at(Tok::At) && !cur().spaceBefore && ahead().kind == Tok::Ident) {  // o.f@Super(x) is f@Super(o, x)
            require(m_opt.features.classdef, "classdef", cur().loc);
            next();
            std::string cls = dottedName();
            auto x = std::make_unique<IndexExpr>(l, std::make_unique<SuperRefExpr>(l, field, cls), IndexType::Paren);
            x->args.push_back(std::move(e));
            if (at(Tok::LParen) && !cur().spaceBefore) {
              next();
              parseArgs(x->args, Tok::RParen);
            }
            e = std::move(x);
            continue;
          }
          auto x = std::make_unique<IndexExpr>(l, std::move(e), IndexType::Field);
          x->field = std::move(field);
          e = std::move(x);
        } else if (at(Tok::LParen)) {
          next();
          auto x = std::make_unique<IndexExpr>(l, std::move(e), IndexType::DynField);
          x->args.push_back(parseExpr());
          expect(Tok::RParen);
          e = std::move(x);
        } else {
          unexpected();
        }
      } else {
        return e;
      }
    }
  }

  void parseArgs(std::vector<ExprPtr>& args, Tok closer, bool allowEnd = true) {
    if (allowEnd) ++m_indexDepth;
    if (!at(closer)) {
      while (true) {
        if (at(Tok::Colon) && (ahead().kind == Tok::Comma || ahead().kind == closer))
          args.push_back(std::make_unique<Expr>(ExprKind::Colon, next().loc));
        else if (closer == Tok::RParen && at(Tok::Ident) && ahead().kind == Tok::Assign) {
          // name=value argument, the same as "name", value
          SourceLoc l = cur().loc;
          std::string name = next().text;
          next();
          args.push_back(std::make_unique<StringExpr>(ExprKind::String, l, name));
          args.push_back(parseExpr());
        } else
          args.push_back(parseExpr());
        if (accept(Tok::Comma)) continue;
        break;
      }
    }
    if (allowEnd) --m_indexDepth;
    expect(closer);
  }

  ExprPtr parsePrimary() {
    DepthGuard g(*this);
    const Token& t = cur();
    SourceLoc loc = t.loc;
    switch (t.kind) {
      case Tok::Number:
      case Tok::ImagNumber: {
        bool imag = t.kind == Tok::ImagNumber;
        if (imag) require(m_opt.features.complex, "Complex number", loc);
        double v = t.number;
        IntLiteral lit;
        std::string error;
        parseIntLiteral(t.text, lit, error);
        const uint64_t whole = v > 9007199254740991.0 ? parseWhole(t.text) : 0;
        next();
        auto n = std::make_unique<NumberExpr>(loc, v, imag);
        n->integer = lit;
        n->whole = whole;
        return n;
      }
      case Tok::Char:
      case Tok::String:
        require(m_opt.features.strings, "String", loc);
        {
          std::string v = t.text;
          ExprKind k = t.kind == Tok::Char ? ExprKind::Char : ExprKind::String;
          next();
          return std::make_unique<StringExpr>(k, loc, v);
        }
      case Tok::Question: {
        require(m_opt.features.classdef, "classdef", loc);
        next();
        return std::make_unique<MetaClassExpr>(loc, dottedName());
      }
      case Tok::Ident: {
        std::string v = t.text;
        next();
        return std::make_unique<IdentExpr>(loc, v);
      }
      case Tok::KwEnd:
        if (m_indexDepth > 0) {
          next();
          return std::make_unique<Expr>(ExprKind::End, loc);
        }
        unexpected();
      case Tok::LParen: {
        next();
        int saved = m_indexDepth;
        ExprPtr e = parseExpr();
        m_indexDepth = saved;
        expect(Tok::RParen);
        e->paren = true;
        return e;
      }
      case Tok::LBracket:
      case Tok::LBrace: {
        bool cell = t.kind == Tok::LBrace;
        if (cell) require(m_opt.features.containers, "Cell array", loc);
        next();
        auto m = std::make_unique<MatrixExpr>(cell ? ExprKind::Cell : ExprKind::Matrix, loc);
        parseMatrixRows(*m, cell ? Tok::RBrace : Tok::RBracket);
        return m;
      }
      case Tok::At: {
        require(m_opt.features.handles, "Function handle", loc);
        next();
        if (accept(Tok::LParen)) {
          auto a = std::make_unique<AnonFnExpr>(loc);
          while (!at(Tok::RParen)) {
            if (accept(Tok::Not))
              a->params.push_back("~");
            else
              a->params.push_back(expect(Tok::Ident).text);
            if (!accept(Tok::Comma) && !at(Tok::RParen)) unexpected();
          }
          next();
          int saved = m_indexDepth;
          m_indexDepth = 0;
          a->body = parseExpr();
          m_indexDepth = saved;
          return a;
        }
        std::string name = expect(Tok::Ident).text;
        while (at(Tok::Dot) && ahead().kind == Tok::Ident) {
          next();
          name += "." + next().text;
        }
        return std::make_unique<FuncHandleExpr>(loc, name);
      }
      default:
        unexpected();
    }
  }

  void parseMatrixRows(MatrixExpr& m, Tok closer) {
    std::vector<ExprPtr> row;
    bool afterComma = false;  // two commas in a row are an error
    while (true) {
      if (at(closer)) {
        next();
        break;
      }
      if (at(Tok::Semi) || at(Tok::Newline)) {
        next();
        afterComma = false;
        if (!row.empty()) {
          m.rows.push_back(std::move(row));
          row.clear();
        }
        continue;
      }
      if (at(Tok::Comma)) {
        if (afterComma) unexpected();
        next();
        afterComma = true;
        continue;
      }
      if (at(Tok::Eof)) expect(closer);
      row.push_back(parseExpr());
      afterComma = false;
      if (!atAny({Tok::Comma, Tok::Semi, Tok::Newline, closer})) unexpected();
    }
    if (!row.empty()) m.rows.push_back(std::move(row));
  }
};

}  // namespace syntax
}  // namespace Eigenkleid

#endif
