// Eigenkleid: tokens, source locations and error types.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Token_H
#define Eigenkleid_Token_H

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace Eigenkleid {

struct SourceLoc {
  int line = 0;
  int col = 0;
  bool valid() const { return line > 0; }
};

namespace internal {
inline std::string& errorPrefixValue() {
  static std::string prefix = "Eigenkleid";
  return prefix;
}
// An error name as the user sees it: the first part Eigenkleid is replaced with the chosen prefix.
inline std::string visibleId(const std::string& id) {
  return id.compare(0, 11, "Eigenkleid:") == 0 ? errorPrefixValue() + id.substr(10) : id;
}
}  // namespace internal

// The first part of the names of errors and warnings, for all interpreters of the program; set it before they run.
inline const std::string& errorPrefix() { return internal::errorPrefixValue(); }
inline void setErrorPrefix(const std::string& prefix) {
  bool ok = !prefix.empty() && std::isalpha(static_cast<unsigned char>(prefix[0]));
  for (unsigned char c : prefix) ok = ok && (std::isalnum(c) || c == '_' || c == '-');
  if (!ok) throw std::invalid_argument("'" + prefix + "' is not a valid error name prefix");
  internal::errorPrefixValue() = prefix;
}

// Base class of all Eigenkleid errors; derives from std::runtime_error for compatibility.
class Error : public std::runtime_error {
 public:
  Error(const std::string& msg, SourceLoc loc = SourceLoc(), const std::string& id = "")
      : std::runtime_error(format(msg, loc)), m_message(msg), m_id(internal::visibleId(id)), m_loc(loc) {}
  const std::string& message() const { return m_message; }
  const std::string& identifier() const { return m_id; }
  SourceLoc loc() const { return m_loc; }

 private:
  static std::string format(const std::string& msg, SourceLoc loc) {
    if (!loc.valid()) return msg;
    return msg + " (line " + std::to_string(loc.line) + ", column " + std::to_string(loc.col) + ")";
  }
  std::string m_message, m_id;
  SourceLoc m_loc;
};

class SyntaxError : public Error {
 public:
  SyntaxError(const std::string& msg, SourceLoc loc) : Error(msg, loc, "Eigenkleid:syntax") {}
};

// Thrown by exit and quit after the cleanup of the session. It is no Error and no std::exception, so that nothing
// between the call and the host program takes it for an error; the host program decides what to do.
class ExitRequest {
 public:
  explicit ExitRequest(int code = 0) : m_code(code) {}
  int code() const { return m_code; }

 private:
  int m_code;
};

namespace syntax {

enum class Tok : unsigned char {
  Eof,
  Newline,
  Semi,
  Comma,
  Number,
  ImagNumber,
  Char,
  String,
  Ident,
  Command,
  LParen,
  RParen,
  LBracket,
  RBracket,
  LBrace,
  RBrace,
  Dot,
  At,
  Question,
  Colon,
  Assign,
  Plus,
  Minus,
  Mul,
  Div,
  LDiv,
  Pow,
  EPlus,
  EMinus,
  EMul,
  EDiv,
  ELDiv,
  EPow,
  CTranspose,
  Transpose,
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
  Not,
  KwIf,
  KwElseif,
  KwElse,
  KwEnd,
  KwFor,
  KwParfor,
  KwWhile,
  KwSwitch,
  KwCase,
  KwOtherwise,
  KwTry,
  KwCatch,
  KwFunction,
  KwReturn,
  KwBreak,
  KwContinue,
  KwGlobal,
  KwPersistent,
  KwClassdef,
  KwSpmd,
};

// A hexadecimal or binary literal (0x2A, 0b101) with an optional type suffix (u8 ... u64, s8 ... s64).
struct IntLiteral {
  uint64_t bits = 0;
  int width = 0;  // 8, 16, 32 or 64; 0 when the text is not such a literal
  bool isSigned = false;
};
// Parses a literal; returns false with a message when it does not fit its type.
inline bool parseIntLiteral(const std::string& text, IntLiteral& out, std::string& error) {
  out = IntLiteral();
  if (text.size() < 3 || text[0] != '0') return true;
  char kind = char(text[1] | 0x20);
  if (kind != 'x' && kind != 'b') return true;
  int base = kind == 'x' ? 16 : 2, digitBits = kind == 'x' ? 4 : 1;
  size_t p = 2;
  bool started = false;
  for (; p < text.size(); ++p) {
    char c = text[p];
    int d = base == 16 ? (std::isdigit(static_cast<unsigned char>(c))    ? c - '0'
                          : std::isxdigit(static_cast<unsigned char>(c)) ? (c | 0x20) - 'a' + 10
                                                                         : -1)
                       : (c == '0' || c == '1' ? c - '0' : -1);
    if (d < 0) break;
    if (d || started) {
      started = true;
      if ((out.bits >> (64 - digitBits)) != 0) {
        error = "Too many digits in the literal " + text + "; the value does not fit in 64 bits";
        return false;
      }
      out.bits = (out.bits << digitBits) | uint64_t(d);
    }
  }
  std::string suffix = text.substr(p);
  for (char& c : suffix) c = char(c | 0x20);
  int bitsNeeded = 0;
  for (uint64_t v = out.bits; v; v >>= 1) ++bitsNeeded;
  if (suffix.empty()) {
    out.width = bitsNeeded <= 8 ? 8 : bitsNeeded <= 16 ? 16 : bitsNeeded <= 32 ? 32 : 64;
  } else {
    out.isSigned = suffix[0] == 's';
    out.width = std::atoi(suffix.c_str() + 1);
    if (bitsNeeded > out.width) {
      error = "The literal " + text + " does not fit in its type";
      return false;
    }
    if (out.isSigned && out.width < 64 && ((out.bits >> (out.width - 1)) & 1))
      out.bits |= ~uint64_t(0) << out.width;  // sign extension of the two's complement value
  }
  return true;
}

// The value of a literal that has only decimal digits, or 0 when it has other characters or exceeds 64 bits.
inline uint64_t parseWhole(const std::string& text) {
  uint64_t v = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return 0;
    const uint64_t d = uint64_t(c - '0');
    if (v > (~uint64_t(0) - d) / 10) return 0;
    v = 10 * v + d;
  }
  return v;
}

struct Token {
  Tok kind = Tok::Eof;
  std::string text;
  double number = 0;
  SourceLoc loc;
  bool spaceBefore = false;
  std::vector<std::string> args;  // command-syntax arguments
};

inline const char* tokName(Tok t) {
  static const char* names[] = {
      "end of input",
      "newline",
      "';'",
      "','",
      "number",
      "imaginary number",
      "character vector",
      "string",
      "identifier",
      "command",
      "'('",
      "')'",
      "'['",
      "']'",
      "'{'",
      "'}'",
      "'.'",
      "'@'",
      "'?'",
      "':'",
      "'='",
      "'+'",
      "'-'",
      "'*'",
      "'/'",
      "'\\'",
      "'^'",
      "'.+'",
      "'.-'",
      "'.*'",
      "'./'",
      "'.\\'",
      "'.^'",
      "'''",
      "'.''",
      "'=='",
      "'~='",
      "'<'",
      "'<='",
      "'>'",
      "'>='",
      "'&'",
      "'|'",
      "'&&'",
      "'||'",
      "'~'",
      "'if'",
      "'elseif'",
      "'else'",
      "'end'",
      "'for'",
      "'parfor'",
      "'while'",
      "'switch'",
      "'case'",
      "'otherwise'",
      "'try'",
      "'catch'",
      "'function'",
      "'return'",
      "'break'",
      "'continue'",
      "'global'",
      "'persistent'",
      "'classdef'",
      "'spmd'",
  };
  return names[static_cast<int>(t)];
}

}  // namespace syntax
}  // namespace Eigenkleid

#endif
