// Eigenkleid: context-aware lexer.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Lexer_H
#define Eigenkleid_Lexer_H

#include "Token.h"
#include <cctype>
#include <cstdlib>
#include <deque>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace Eigenkleid {
namespace syntax {

enum class CommandSyntax {
  None,   // never
  Words,  // only for the identifiers in commandWords
  Auto,   // MATLAB rule: any identifier that is not a known variable
};

struct LexOptions {
  CommandSyntax commandSyntax = CommandSyntax::Words;
  // Identifiers that take command syntax ("format long") at the start of a statement.
  std::set<std::string> commandWords;
};

class Lexer {
 public:
  explicit Lexer(const std::string& src, const LexOptions& options = LexOptions()) : m_src(src), m_opt(options) {
    if (m_src.compare(0, 3, "\xEF\xBB\xBF") == 0) m_pos = 3;  // UTF-8 byte order mark
  }

  // Token i, lexed on demand. References stay valid while the lexer lives.
  const Token& at(size_t i) {
    while (m_out.size() <= i && !m_done) step();
    return i < m_out.size() ? m_out[i] : m_out.back();
  }

  std::vector<Token> tokenize() {
    while (!m_done) step();
    return std::vector<Token>(m_out.begin(), m_out.end());
  }

  // No command syntax while set (declaration blocks such as properties and arguments).
  void setDeclarationMode(bool b) { m_declMode = b; }
  // While set, a statement that starts with "arguments" is not a command.
  void setArgumentsBlock(bool b) { m_argumentsBlock = b; }
  void setVariableTest(std::function<bool(const std::string&)> f) { m_isVariable = std::move(f); }

 private:
  const std::string& m_src;
  LexOptions m_opt;
  size_t m_pos = 0;
  int m_line = 1, m_col = 1;
  std::vector<char> m_stack;  // '(' paren, 'a' anonymous function parameters, '[' matrix, '{' cell, 'b' brace index
  std::deque<Token> m_out;
  bool m_stmtStart = true;
  bool m_sawSpace = false;
  bool m_afterAnonParams = false;   // the last token closed the parameter list of an anonymous function
  bool m_closedAnonParams = false;  // set by close() for the token being lexed
  // The numbers of open brackets at which the body of an anonymous function is an element of a matrix.
  std::vector<size_t> m_anonBodies;
  bool m_done = false;
  bool m_declMode = false;
  bool m_argumentsBlock = false;
  std::function<bool(const std::string&)> m_isVariable;

  void step() {
    skipSpaceAndComments();
    if (m_pos >= m_src.size()) {
      push(Tok::Eof, "", here());
      m_done = true;
      return;
    }
    char c = m_src[m_pos];
    if (c == '\n' || c == '\r') {
      SourceLoc loc = here();
      adv(c == '\r' && peek(1) == '\n' ? 2 : 1);
      if (m_stack.empty()) {
        push(Tok::Newline, "\n", loc);
        m_stmtStart = true;
      } else if (inMatrix()) {
        push(Tok::Semi, "\n", loc);
      }
      m_sawSpace = true;
      return;
    }
    if (inMatrix() && m_sawSpace && prevEndsValue() && startsElement() && !m_afterAnonParams && !continuesBody())
      push(Tok::Comma, ",", here());
    lexToken();
  }

  char peek(size_t k = 0) const { return m_pos + k < m_src.size() ? m_src[m_pos + k] : '\0'; }
  SourceLoc here() const {
    SourceLoc l;
    l.line = m_line;
    l.col = m_col;
    return l;
  }
  void adv(size_t n = 1) {
    for (size_t i = 0; i < n && m_pos < m_src.size(); ++i, ++m_pos) {
      if (m_src[m_pos] == '\n') {
        ++m_line;
        m_col = 1;
      } else
        ++m_col;
    }
  }
  static bool isIdentStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
  static bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
  static bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
  static bool isBlank(char c) { return c == ' ' || c == '\t' || c == '\f' || c == '\v'; }
  bool inMatrix() const { return !m_stack.empty() && (m_stack.back() == '[' || m_stack.back() == '{'); }

  // In the body of an anonymous function, {@(x) x (1)} and {@(x) x -1} have one element, as in GNU Octave and RunMat.
  bool continuesBody() const {
    return !m_anonBodies.empty() && m_anonBodies.back() == m_stack.size() &&
           (peek() == '(' || peek() == '+' || peek() == '-');
  }

  bool prevEndsValue() const {
    if (m_out.empty()) return false;
    switch (m_out.back().kind) {
      case Tok::Number:
      case Tok::ImagNumber:
      case Tok::Char:
      case Tok::String:
      case Tok::Ident:
      case Tok::RParen:
      case Tok::RBracket:
      case Tok::RBrace:
      case Tok::CTranspose:
      case Tok::Transpose:
        return true;
      case Tok::KwEnd:
        return !m_stack.empty();
      default:
        return false;
    }
  }

  bool startsElement() const {
    char c = peek(), n = peek(1);
    if (isIdentStart(c) || isDigit(c) || (c == '.' && isDigit(n))) return true;
    if (c == '(' || c == '[' || c == '{' || c == '"' || c == '\'' || c == '@') return true;
    if ((c == '+' || c == '-') && !isBlank(n) && n != '=' && n != '\n' && n != '\r') return true;
    if ((c == '~' || c == '!') && n != '=') return true;
    return false;
  }

  void push(Tok k, const std::string& text, SourceLoc loc, double num = 0) {
    Token t;
    t.kind = k;
    t.text = text;
    t.number = num;
    t.loc = loc;
    t.spaceBefore = m_sawSpace;
    m_out.push_back(std::move(t));
    m_sawSpace = false;
    m_afterAnonParams = k == Tok::RParen && m_closedAnonParams;
    const bool body = !m_anonBodies.empty() && m_anonBodies.back() == m_stack.size();
    if (body && (k == Tok::Comma || k == Tok::Semi))
      m_anonBodies.pop_back();
    else if (!body && m_afterAnonParams && inMatrix())
      m_anonBodies.push_back(m_stack.size());
    m_closedAnonParams = false;
  }

  [[noreturn]] void fail(const std::string& msg, SourceLoc loc) const { throw SyntaxError(msg, loc); }

  bool onlyBlanksBeforeOnLine() const {
    for (size_t q = m_pos; q > 0; --q) {
      char c = m_src[q - 1];
      if (c == '\n') return true;
      if (!isBlank(c) && c != '\r') return false;
    }
    return true;
  }

  // True if the line from position q holds only the marker and blanks.
  bool lineIs(size_t q, const char* marker) const {
    while (q < m_src.size() && isBlank(m_src[q])) ++q;
    for (const char* m = marker; *m; ++m, ++q)
      if (q >= m_src.size() || m_src[q] != *m) return false;
    while (q < m_src.size() && isBlank(m_src[q])) ++q;
    return q >= m_src.size() || m_src[q] == '\n' || m_src[q] == '\r';
  }

  void skipToEol() {
    while (m_pos < m_src.size() && m_src[m_pos] != '\n' && m_src[m_pos] != '\r') adv();
  }

  void skipSpaceAndComments() {
    while (m_pos < m_src.size()) {
      char c = m_src[m_pos];
      if (isBlank(c)) {
        adv();
        m_sawSpace = true;
        continue;
      }
      if (c == '.' && peek(1) == '.' && peek(2) == '.') {
        skipToEol();
        if (peek() == '\r') adv();
        if (peek() == '\n') adv();
        m_sawSpace = true;
        continue;
      }
      if (c == '%') {
        if (peek(1) == '{' && onlyBlanksBeforeOnLine() && lineIs(m_pos, "%{")) {
          SourceLoc loc = here();
          int depth = 0;
          while (m_pos < m_src.size()) {
            if (lineIs(m_pos, "%{"))
              ++depth;
            else if (lineIs(m_pos, "%}"))
              --depth;
            skipToEol();
            if (depth == 0) break;
            if (peek() == '\r') adv();
            if (peek() == '\n') adv();
          }
          if (depth != 0) fail("Unterminated block comment", loc);
        } else {
          skipToEol();
        }
        m_sawSpace = true;
        continue;
      }
      break;
    }
  }

  // Reads the optional type suffix of a hex or binary literal and returns its value as a double.
  double intLiteral(size_t st, SourceLoc loc) {
    char s = char(peek() | 0x20);
    if (s == 'u' || s == 's') {
      size_t n = 1;
      while (isDigit(peek(n))) ++n;
      std::string w = m_src.substr(m_pos + 1, n - 1);
      if ((w == "8" || w == "16" || w == "32" || w == "64") && !isIdentChar(peek(n))) adv(n);
    }
    IntLiteral lit;
    std::string error;
    if (!parseIntLiteral(m_src.substr(st, m_pos - st), lit, error)) throw SyntaxError(error, loc);
    return lit.isSigned ? double(int64_t(lit.bits)) : double(lit.bits);
  }

  void lexNumber() {
    SourceLoc loc = here();
    size_t st = m_pos;
    double value = 0;
    if (peek() == '0' && (peek(1) == 'x' || peek(1) == 'X') && std::isxdigit(static_cast<unsigned char>(peek(2)))) {
      adv(2);
      size_t ds = m_pos;
      while (std::isxdigit(static_cast<unsigned char>(peek()))) adv();
      (void)ds;
      value = intLiteral(st, loc);
    } else if (peek() == '0' && (peek(1) == 'b' || peek(1) == 'B') && (peek(2) == '0' || peek(2) == '1')) {
      adv(2);
      while (peek() == '0' || peek() == '1') adv();
      value = intLiteral(st, loc);
    } else {
      while (isDigit(peek())) adv();
      if (peek() == '.') {
        char n = peek(1);
        bool op = n == '*' || n == '/' || n == '\\' || n == '^' || n == '\'' || (n == '.' && peek(2) == '.');
        if (!op) {
          adv();
          while (isDigit(peek())) adv();
        }
      }
      char e = peek();
      if ((e == 'e' || e == 'E' || e == 'd' || e == 'D') &&
          (isDigit(peek(1)) || ((peek(1) == '+' || peek(1) == '-') && isDigit(peek(2))))) {
        adv(2);
        while (isDigit(peek())) adv();
      }
      std::string text = m_src.substr(st, m_pos - st);
      for (char& ch : text)
        if (ch == 'd' || ch == 'D') ch = 'e';
      value = std::strtod(text.c_str(), nullptr);
    }
    Tok kind = Tok::Number;
    char c = peek();
    if ((c == 'i' || c == 'j' || c == 'I' || c == 'J') && !isIdentChar(peek(1))) {
      adv();
      kind = Tok::ImagNumber;
    }
    push(kind, m_src.substr(st, m_pos - st), loc, value);
  }

  void lexQuoted(char q, Tok kind) {
    SourceLoc loc = here();
    adv();
    std::string v;
    while (true) {
      char c = peek();
      if (m_pos >= m_src.size() || c == '\n' || c == '\r')
        fail(kind == Tok::Char ? "Unterminated character vector" : "Unterminated string", loc);
      if (c == q) {
        if (peek(1) == q) {
          v += q;
          adv(2);
          continue;
        }
        adv();
        break;
      }
      v += c;
      adv();
    }
    push(kind, v, loc);
  }

  static Tok keyword(const std::string& w) {
    static const struct {
      const char* name;
      Tok kind;
    } kws[] = {
        {"if", Tok::KwIf},
        {"elseif", Tok::KwElseif},
        {"else", Tok::KwElse},
        {"end", Tok::KwEnd},
        {"for", Tok::KwFor},
        {"parfor", Tok::KwParfor},
        {"while", Tok::KwWhile},
        {"switch", Tok::KwSwitch},
        {"case", Tok::KwCase},
        {"otherwise", Tok::KwOtherwise},
        {"try", Tok::KwTry},
        {"catch", Tok::KwCatch},
        {"function", Tok::KwFunction},
        {"return", Tok::KwReturn},
        {"break", Tok::KwBreak},
        {"continue", Tok::KwContinue},
        {"global", Tok::KwGlobal},
        {"persistent", Tok::KwPersistent},
        {"classdef", Tok::KwClassdef},
        {"spmd", Tok::KwSpmd},
    };
    for (const auto& k : kws)
      if (w == k.name) return k.kind;
    return Tok::Ident;
  }

  bool atContinuation(size_t q) const { return m_src.compare(q, 3, "...") == 0; }
  size_t nextLine(size_t q) const {
    while (q < m_src.size() && m_src[q] != '\n' && m_src[q] != '\r') ++q;
    if (q < m_src.size() && m_src[q] == '\r') ++q;
    if (q < m_src.size() && m_src[q] == '\n') ++q;
    return q;
  }

  // MATLAB rule: "name arg" is a command unless arg starts with '=', '(' or an operator followed by a blank.
  bool tryCommand(const std::string& name, SourceLoc loc) {
    if (!m_stmtStart || !m_stack.empty() || m_declMode || (m_argumentsBlock && name == "arguments")) return false;
    if (m_opt.commandSyntax == CommandSyntax::None) return false;
    if (m_opt.commandSyntax == CommandSyntax::Words && !m_opt.commandWords.count(name)) return false;
    if (m_opt.commandSyntax == CommandSyntax::Auto && m_isVariable && m_isVariable(name)) return false;
    size_t q = m_pos;
    while (q < m_src.size() && (isBlank(m_src[q]) || (q > m_pos && atContinuation(q))))
      q = isBlank(m_src[q]) ? q + 1 : nextLine(q);
    if (q == m_pos || q >= m_src.size()) return false;
    char c = m_src[q];
    char n = q + 1 < m_src.size() ? m_src[q + 1] : '\0';
    if (c == '\n' || c == '\r' || c == ';' || c == ',' || c == '%' || c == '(') return false;
    const bool sign = c == '=' && n == '=';  // "name ==word" is a command, "name = value" and "name == value" are not
    if (c == '=' && !sign) return false;
    static const char* ops2[] = {"==", "~=", "!=", "<=", ">=", "&&", "||", ".*", "./", ".\\", ".^", ".'"};
    size_t oplen = 0;
    for (const char* op : ops2)
      if (c == op[0] && n == op[1]) {
        oplen = 2;
        break;
      }
    if (!oplen && std::string("+-*/\\^<>&|~!:.@").find(c) != std::string::npos && !(c == '.' && isDigit(n))) oplen = 1;
    if (oplen) {
      char after = q + oplen < m_src.size() ? m_src[q + oplen] : '\n';
      if (isBlank(after) || ((after == '\n' || after == '\r') && !(oplen == 1 && c == '-'))) return false;
    }
    adv(q - m_pos);
    std::vector<std::string> args;
    std::string word;
    bool inWord = false;
    int depth = 0;  // blanks and commas in brackets belong to the word
    auto endWord = [&] {
      if (inWord) args.push_back(word);
      word.clear();
      inWord = false;
      depth = 0;
    };
    while (m_pos < m_src.size()) {
      c = m_src[m_pos];
      if (c == '\n' || c == '\r' || c == ';' || c == '%' || (c == ',' && depth == 0)) break;
      if (atContinuation(m_pos)) {
        endWord();
        adv(nextLine(m_pos) - m_pos);
        continue;
      }
      if (isBlank(c) && depth == 0) {
        endWord();
        adv();
        continue;
      }
      if (c == '\'') {
        const SourceLoc open = here();
        bool closed = false;
        adv();
        while (m_pos < m_src.size() && m_src[m_pos] != '\n') {
          if (m_src[m_pos] == '\'') {
            if (peek(1) == '\'') {
              word += '\'';
              adv(2);
              continue;
            }
            adv();
            closed = true;
            break;
          }
          word += m_src[m_pos];
          adv();
        }
        if (!closed) throw SyntaxError("Unterminated character vector", open);
        inWord = true;
        continue;
      }
      if (c == '(' || c == '[' || c == '{') ++depth;
      if ((c == ')' || c == ']' || c == '}') && depth > 0) --depth;
      word += c;
      inWord = true;
      adv();
    }
    if (inWord) args.push_back(word);
    push(Tok::Command, name, loc);
    m_out.back().args = std::move(args);
    m_stmtStart = false;
    return true;
  }

  void open(char kind) { m_stack.push_back(kind); }
  void close(char c, SourceLoc loc) {
    if (m_stack.empty()) fail(std::string("Unexpected '") + c + "'", loc);
    char top = m_stack.back();
    bool ok = (c == ')' && (top == '(' || top == 'a')) || (c == ']' && top == '[') ||
              (c == '}' && (top == '{' || top == 'b'));
    if (!ok) fail(std::string("Unbalanced '") + c + "'", loc);
    m_stack.pop_back();
    m_closedAnonParams = top == 'a';
    while (!m_anonBodies.empty() && m_anonBodies.back() > m_stack.size()) m_anonBodies.pop_back();
  }

  void lexToken() {
    SourceLoc loc = here();
    char c = peek(), n = peek(1);
    bool wasStmtStart = m_stmtStart;
    m_stmtStart = false;

    if (isDigit(c) || (c == '.' && isDigit(n))) {
      lexNumber();
      return;
    }

    if (isIdentStart(c)) {
      size_t st = m_pos;
      while (isIdentChar(peek())) adv();
      std::string w = m_src.substr(st, m_pos - st);
      bool afterDot = !m_out.empty() && m_out.back().kind == Tok::Dot;
      Tok k = afterDot ? Tok::Ident : keyword(w);
      if (k == Tok::Ident && !afterDot) {
        m_stmtStart = wasStmtStart;
        if (tryCommand(w, loc)) return;
        m_stmtStart = false;
      }
      push(k, w, loc);
      return;
    }

    if (c == '\'') {
      if (prevEndsValue() && !m_afterAnonParams && !(inMatrix() && m_sawSpace)) {
        adv();
        push(Tok::CTranspose, "'", loc);
      } else
        lexQuoted('\'', Tok::Char);
      return;
    }
    if (c == '"') {
      lexQuoted('"', Tok::String);
      return;
    }

    static const struct {
      const char* text;
      Tok kind;
    } ops2[] = {
        {".*", Tok::EMul},  {"./", Tok::EDiv},   {".\\", Tok::ELDiv}, {".^", Tok::EPow}, {".'", Tok::Transpose},
        {".+", Tok::EPlus}, {".-", Tok::EMinus}, {"==", Tok::Eq},     {"~=", Tok::Ne},   {"!=", Tok::Ne},
        {"<=", Tok::Le},    {">=", Tok::Ge},     {"&&", Tok::AndAnd}, {"||", Tok::OrOr},
    };
    for (const auto& op : ops2) {
      if (c == op.text[0] && n == op.text[1]) {
        adv(2);
        push(op.kind, op.text, loc);
        return;
      }
    }

    Tok k;
    switch (c) {
      case '+':
        k = Tok::Plus;
        break;
      case '-':
        k = Tok::Minus;
        break;
      case '*':
        k = Tok::Mul;
        break;
      case '/':
        k = Tok::Div;
        break;
      case '\\':
        k = Tok::LDiv;
        break;
      case '^':
        k = Tok::Pow;
        break;
      case '<':
        k = Tok::Lt;
        break;
      case '>':
        k = Tok::Gt;
        break;
      case '&':
        k = Tok::And;
        break;
      case '|':
        k = Tok::Or;
        break;
      case '~':
      case '!':
        k = Tok::Not;
        break;
      case '=':
        k = Tok::Assign;
        break;
      case ':':
        k = Tok::Colon;
        break;
      case '.':
        k = Tok::Dot;
        break;
      case '@':
        k = Tok::At;
        break;
      case '?':
        k = Tok::Question;
        break;
      case ',':
        k = Tok::Comma;
        m_stmtStart = m_stack.empty();
        break;
      case ';':
        k = Tok::Semi;
        m_stmtStart = m_stack.empty();
        break;
      case '(':
        k = Tok::LParen;
        open(!m_out.empty() && m_out.back().kind == Tok::At ? 'a' : '(');
        break;
      case '[':
        k = Tok::LBracket;
        open('[');
        break;
      case '{':
        k = Tok::LBrace;
        open(prevEndsValue() && !m_afterAnonParams && !(inMatrix() && m_sawSpace) ? 'b' : '{');
        break;
      case ')':
        k = Tok::RParen;
        close(c, loc);
        break;
      case ']':
        k = Tok::RBracket;
        close(c, loc);
        break;
      case '}':
        k = Tok::RBrace;
        close(c, loc);
        break;
      default:
        fail(std::string("Invalid character '") +
                 (std::isprint(static_cast<unsigned char>(c)) ? std::string(1, c) : "\\x" + hex(c)) + "'",
             loc);
    }
    adv();
    push(k, std::string(1, c), loc);
  }

  static std::string hex(char c) {
    static const char* d = "0123456789abcdef";
    unsigned char u = static_cast<unsigned char>(c);
    return std::string(1, d[u >> 4]) + d[u & 15];
  }
};

}  // namespace syntax
}  // namespace Eigenkleid

#endif
