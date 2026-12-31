// EigenKleid: regular expressions with PCRE2 (8-bit library, UTF-8).
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_RegexPcre2_H
#define EigenKleid_RegexPcre2_H

#include "Regex.h"
#include <cstring>
#include <memory>

// Width 0 gives only the functions with the suffix _8, so that a program can include pcre2.h with another width.
#ifndef PCRE2_CODE_UNIT_WIDTH
#define PCRE2_CODE_UNIT_WIDTH 0
#endif
#include <pcre2.h>

namespace EigenKleid {
namespace internal {

// The pattern for PCRE2 of a pattern of the language, and its groups.
class RegexPattern {
 public:
  RegexPattern(const std::string& p, bool freeSpacing) : m_p(p), m_free(freeSpacing) {
    split();
    join();
  }

  const std::string& text() const { return m_text; }
  // The name of each group, or "".
  const std::vector<std::string>& names() const { return m_names; }
  // The numbers of the groups that are not inside of another group.
  const std::vector<size_t>& outer() const { return m_outer; }

 private:
  enum class Kind { Text, Open, Capture, Alternatives, Close, Bar };
  struct Part {
    Kind kind;
    std::string text;
    std::string name = {};
    bool single = false;  // a parenthesis without its partner, which is a character
  };
  struct Scope {
    size_t part;
    bool free, behind;
  };
  // The repetitions that stand for "without limit" in a lookbehind, which PCRE2 needs with a bounded length.
  static constexpr const char* behindLimit = "255";

  bool at(size_t k, const char* s) const { return m_p.compare(k, std::strlen(s), s) == 0; }
  char charAt(size_t k) const { return k < m_p.size() ? m_p[k] : '\0'; }
  // The position after the next s, or the end of the pattern.
  size_t after(const char* s, size_t k) const {
    const size_t e = m_p.find(s, k);
    return e == std::string::npos ? m_p.size() : e + std::strlen(s);
  }
  static bool isDigit(char c) { return c >= '0' && c <= '9'; }
  static bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

  // The end of the escape sequence at k.
  size_t escapeEnd(size_t k) const {
    const char c = charAt(k + 1);
    if (c == 'Q') return after("\\E", k + 2);
    if (c != '\0' && std::strchr("xopPgkN", c) && charAt(k + 2) == '{') return after("}", k + 3);
    return std::min(k + (c == 'c' ? 3 : 2), m_p.size());
  }
  // The end of the character class at k.
  size_t classEnd(size_t k) const {
    ++k;
    if (charAt(k) == '^') ++k;
    if (charAt(k) == ']') ++k;
    while (k < m_p.size() && m_p[k] != ']') {
      const char c = charAt(k + 1);
      if (m_p[k] == '\\') {
        k = escapeEnd(k);
      } else if (m_p[k] == '[' && (c == ':' || c == '.' || c == '=')) {
        // A POSIX class such as [:alpha:], when its end comes before the end of the class.
        const char close[] = {c, ']', '\0'};
        const size_t e = m_p.find(close, k + 2);
        k = e != std::string::npos && m_p.find(']', k + 2) == e + 1 ? e + 2 : k + 1;
      } else {
        ++k;
      }
    }
    return std::min(k + 1, m_p.size());
  }

  void split() {
    std::vector<Scope> open;
    bool behind = false, repeated = false;  // in a lookbehind; after a quantifier, where + and ? change its kind
    size_t k = 0;
    const auto add = [&](Kind kind, size_t e) {
      m_parts.push_back({kind, m_p.substr(k, e - k)});
      k = e;
    };
    const auto start = [&](Kind kind, size_t e) {
      open.push_back({m_parts.size(), m_free, behind});
      add(kind, e);
    };
    size_t begin = 0;  // the first place after the options and comments at the start
    while (k < m_p.size()) {
      const char c = m_p[k];
      const bool wasRepeated = repeated;
      repeated = false;
      if (k == begin && (c == '*' || c == '+' || c == '?')) {
        // EasySpin splits text at '*': a quantifier at the start of the pattern is a character.
        m_parts.push_back({Kind::Text, std::string("\\") + c});
        ++k;
      } else if (c == '\\') {
        const char next = charAt(k + 1);
        if (next == '<' || next == '>') {
          // The ends of words; \> as in GNU Octave is before a character that is not in a word.
          m_parts.push_back({Kind::Text, next == '<' ? "\\b(?=\\w)" : "(?=\\W|\\z)"});
          k += 2;
        } else if (next == 'u' && m_p.find_first_not_of("0123456789abcdefABCDEF", k + 2) >= k + 6 &&
                   k + 6 <= m_p.size()) {
          m_parts.push_back({Kind::Text, "\\x{" + m_p.substr(k + 2, 4) + "}"});
          k += 6;
        } else {
          add(Kind::Text, escapeEnd(k));
        }
      } else if (c == '[') {
        add(Kind::Text, classEnd(k));
      } else if (m_free && c == '#') {
        add(Kind::Text, after("\n", k));
      } else if (c == '(') {
        const bool first = k == begin;
        openParenthesis(k, start, add, behind);
        if (first && m_parts.back().kind == Kind::Text) begin = k;
      } else if (c == ')') {
        const bool single = open.empty();
        if (!single) {
          m_free = open.back().free;
          behind = open.back().behind;
          open.pop_back();
        }
        add(Kind::Close, k + 1);
        m_parts.back().single = single;
      } else if (c == '|') {
        add(Kind::Bar, k + 1);
      } else if (behind && !wasRepeated && (c == '*' || c == '+')) {
        m_parts.push_back({Kind::Text, std::string(c == '*' ? "{0," : "{1,") + behindLimit + "}"});
        ++k;
        repeated = true;
      } else if (behind && c == '{') {
        size_t e = k + 1;
        while (isDigit(charAt(e))) ++e;
        if (e > k + 1 && at(e, ",}")) {
          const std::string low = m_p.substr(k + 1, e - k - 1);
          const bool more = low.size() > 3 || std::stoi(low) > std::stoi(behindLimit);
          m_parts.push_back({Kind::Text, "{" + low + "," + (more ? low : behindLimit) + "}"});
          k = e + 2;
        } else {
          add(Kind::Text, k + 1);
        }
      } else {
        repeated = !wasRepeated && (c == '?' || c == '}');
        add(Kind::Text, k + 1);
      }
    }
    for (const Scope& s : open) m_parts[s.part].single = true;
  }

  template <typename Start, typename Add>
  void openParenthesis(size_t k, const Start& start, const Add& add, bool& behind) {
    if (at(k, "(?#")) return add(Kind::Text, after(")", k));
    if (at(k, "(*")) return start(Kind::Open, k + 2);
    if (charAt(k + 1) != '?') return start(Kind::Capture, k + 1);
    if (at(k, "(?|")) return start(Kind::Alternatives, k + 3);
    if (at(k, "(?<=") || at(k, "(?<!")) {
      start(Kind::Open, k + 4);
      behind = true;
      return;
    }
    if (at(k, "(?(")) {
      // A condition is an assertion, or the number or name of a group.
      const char c = charAt(k + 3);
      return start(Kind::Open, c == '?' || c == '*' ? k + 2 : after(")", k));
    }
    const bool quoted = at(k, "(?'");
    if (quoted || at(k, "(?<") || at(k, "(?P<")) {
      const size_t from = k + (at(k, "(?P<") ? 4 : 3), to = m_p.find(quoted ? '\'' : '>', from);
      if (to == std::string::npos) return start(Kind::Open, k + 2);
      start(Kind::Capture, to + 1);
      Part& part = m_parts.back();
      part.name = m_p.substr(from, to - from);
      // PCRE2 has only names of word characters.
      if (part.name.empty() || part.name.size() > 32 || isDigit(part.name[0]) ||
          !std::all_of(part.name.begin(), part.name.end(), isWord))
        part.text = "(";
      return;
    }
    // Options, for the rest of the group, (?i), or for a group of their own, (?i:...).
    const size_t e = m_p.find_first_not_of("^-abcdefghijklmnopqrstuvwxyzADJSTUWX", k + 2);
    const bool own = charAt(e) == ':', rest = charAt(e) == ')' && !at(k, "(?-)");
    if (e == std::string::npos || !(own || rest)) return start(Kind::Open, k + 2);
    bool free = m_free, on = true;
    for (size_t i = k + 2; i < e; ++i) {
      if (m_p[i] == '^') free = false;
      if (m_p[i] == '-') on = false;
      if (m_p[i] == 'x') free = on;
    }
    if (own)
      start(Kind::Open, e + 1);
    else
      add(Kind::Text, e + 1);
    m_free = free;
  }

  // Joins the parts and counts the groups.
  void join() {
    struct Level {
      Kind kind;
      size_t first = 0, most = 0;  // for (?|, where each alternative counts from the same number
    };
    std::vector<Level> levels;
    size_t count = 0, inside = 0;
    for (const Part& part : m_parts) {
      if (part.single) m_text += '\\';
      m_text += part.text;
      if (part.single) continue;
      if (part.kind == Kind::Bar && !levels.empty() && levels.back().kind == Kind::Alternatives) {
        levels.back().most = std::max(levels.back().most, count);
        count = levels.back().first;
      } else if (part.kind == Kind::Close) {
        if (levels.back().kind == Kind::Capture) --inside;
        if (levels.back().kind == Kind::Alternatives) count = std::max(levels.back().most, count);
        levels.pop_back();
      } else if (part.kind != Kind::Text && part.kind != Kind::Bar) {
        levels.push_back({part.kind, count, count});
        if (part.kind != Kind::Capture) continue;
        if (++count > m_names.size()) m_names.emplace_back();
        if (!part.name.empty()) m_names[count - 1] = part.name;
        if (inside++ == 0 && std::find(m_outer.begin(), m_outer.end(), count) == m_outer.end())
          m_outer.push_back(count);
      }
    }
  }

  const std::string m_p;
  bool m_free;
  std::vector<Part> m_parts;
  std::string m_text;
  std::vector<std::string> m_names;
  std::vector<size_t> m_outer;
};

// Finds the matches of a pattern. The text is matched as UTF-8: '.' matches one Unicode character.
class TextSearch {
 public:
  TextSearch(const std::string& pattern, const RegexMode& mode) {
    const RegexPattern p(isAscii(pattern) ? pattern : validUtf8(pattern), mode.freeSpacing);
    m_names = p.names();
    m_outer = p.outer();
    // $ is only the end of the text, and with lineanchors ^ is also after a newline at the end of the text.
    uint32_t options = PCRE2_UTF | PCRE2_NO_UTF_CHECK | PCRE2_DUPNAMES | PCRE2_NEVER_BACKSLASH_C |
                       PCRE2_DOLLAR_ENDONLY | PCRE2_ALT_CIRCUMFLEX;
    if (mode.ignoreCase) options |= PCRE2_CASELESS;
    if (mode.lineAnchors) options |= PCRE2_MULTILINE;
    if (mode.dotNewline) options |= PCRE2_DOTALL;
    if (mode.freeSpacing) options |= PCRE2_EXTENDED;
    const Owned<pcre2_compile_context_8> context(pcre2_compile_context_create_8(nullptr));
    if (!context) throw std::bad_alloc();
    pcre2_set_newline_8(context.get(), PCRE2_NEWLINE_LF);
    pcre2_set_max_varlookbehind_8(context.get(), 65535);
    int error = 0;
    PCRE2_SIZE place = 0;
    m_code.reset(pcre2_compile_8(units(p.text()), p.text().size(), options, &error, &place, context.get()), Release());
    if (!m_code) raise("Invalid regular expression: " + message(error), "EigenKleid:regexp:invalidPattern");
    uint32_t groups = 0;
    pcre2_pattern_info_8(m_code.get(), PCRE2_INFO_CAPTURECOUNT, &groups);
    m_names.resize(groups);
    m_outer.erase(std::remove_if(m_outer.begin(), m_outer.end(), [&](size_t g) { return g > groups; }), m_outer.end());
  }

  std::vector<RegexMatch> matches(const std::string& s, bool once, bool empties = true) const {
    std::vector<RegexMatch> out;
    if (isAscii(s)) {
      search(s, once, empties, out, [](size_t k) { return k; });
    } else {
      std::vector<size_t> chars;  // the chars before each byte
      const std::string text = validUtf8(s, &chars);
      search(text, once, empties, out, [&](size_t k) { return chars[k]; });
    }
    return out;
  }

  bool found(const std::string& s) const { return !matches(s, true).empty(); }

  // The name of each group, or "".
  const std::vector<std::string>& groupNames() const { return m_names; }

  // The numbers of the groups that give tokens: those that are not inside of another group.
  const std::vector<size_t>& outerGroups() const { return m_outer; }

 private:
  struct Release {
    void operator()(pcre2_code_8* p) const { pcre2_code_free_8(p); }
    void operator()(pcre2_compile_context_8* p) const { pcre2_compile_context_free_8(p); }
    void operator()(pcre2_match_context_8* p) const { pcre2_match_context_free_8(p); }
    void operator()(pcre2_match_data_8* p) const { pcre2_match_data_free_8(p); }
    void operator()(pcre2_jit_stack_8* p) const { pcre2_jit_stack_free_8(p); }
  };
  template <typename T>
  using Owned = std::unique_ptr<T, Release>;

  static PCRE2_SPTR8 units(const std::string& s) { return reinterpret_cast<PCRE2_SPTR8>(s.data()); }
  static std::string message(int error) {
    PCRE2_UCHAR8 text[256] = {0};
    pcre2_get_error_message_8(error, text, sizeof(text));
    return reinterpret_cast<const char*>(text);
  }

  // A text of the same length that is valid UTF-8: a surrogate without its partner becomes a private character, and
  // another byte that is not valid becomes a control character.
  static std::string validUtf8(const std::string& s, std::vector<size_t>* chars = nullptr) {
    std::string out = s;
    const auto byte = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    size_t count = 0;
    if (chars) chars->reserve(s.size() + 1);
    for (size_t k = 0; k < s.size();) {
      const unsigned char c = byte(k);
      const size_t length = c < 0x80                ? 1
                            : c >= 0xC2 && c < 0xE0 ? 2
                            : (c & 0xF0) == 0xE0    ? 3
                            : c >= 0xF0 && c < 0xF5 ? 4
                                                    : 0;
      bool ok = length > 0 && k + length <= s.size();
      for (size_t i = 1; ok && i < length; ++i) ok = (byte(k + i) & 0xC0) == 0x80;
      if (ok && length > 2) {
        const unsigned char d = byte(k + 1);
        ok = !(c == 0xE0 && d < 0xA0) && !(c == 0xF0 && d < 0x90) && !(c == 0xF4 && d >= 0x90);
        if (c == 0xED && d >= 0xA0) {
          out[k] = char(0xEE);
          out[k + 1] = char(d - 0x20);
        }
      }
      if (!ok) out[k] = '\x1A';
      const size_t bytes = ok ? length : 1;
      if (chars) chars->insert(chars->end(), bytes, count);
      count += ok && length == 4 ? 2 : 1;
      k += bytes;
    }
    if (chars) chars->push_back(count);
    return out;
  }

  // charsBefore gives the chars before a byte of s.
  template <typename Chars>
  void search(const std::string& s, bool once, bool empties, std::vector<RegexMatch>& out, Chars charsBefore) const {
    const Owned<pcre2_match_data_8> data(pcre2_match_data_create_from_pattern_8(m_code.get(), nullptr));
    const Owned<pcre2_match_context_8> context(pcre2_match_context_create_8(nullptr));
    if (!data || !context) throw std::bad_alloc();
    pcre2_set_heap_limit_8(context.get(), 1024 * 1024);  // in KiB
    Owned<pcre2_jit_stack_8> stack;
    if (s.size() >= jitLength) pcre2_jit_compile_8(m_code.get(), PCRE2_JIT_COMPLETE);
    const PCRE2_SIZE* at = pcre2_get_ovector_pointer_8(data.get());
    uint32_t always = PCRE2_NO_UTF_CHECK | (empties ? 0 : PCRE2_NOTEMPTY), options = always;
    for (size_t from = 0;;) {
      int found = pcre2_match_8(m_code.get(), units(s), s.size(), from, options, data.get(), context.get());
      if (found == PCRE2_ERROR_JIT_STACKLIMIT) {
        // First a larger stack, then the matcher without JIT, which uses the heap.
        if (stack) {
          always |= PCRE2_NO_JIT;
          options |= PCRE2_NO_JIT;
        } else {
          stack.reset(pcre2_jit_stack_create_8(32 * 1024, 16 * 1024 * 1024, nullptr));
          if (!stack) throw std::bad_alloc();
          pcre2_jit_stack_assign_8(context.get(), nullptr, stack.get());
        }
        continue;
      }
      if (found == PCRE2_ERROR_NOMATCH) {
        if (!(options & PCRE2_ANCHORED) || from >= s.size()) return;
        // No longer match at the place of an empty match: continue at the next character.
        for (++from; from < s.size() && (s[from] & 0xC0) == 0x80;) ++from;
        options = always;
        continue;
      }
      if (found < 0) raise("Regular expression: " + message(found), "EigenKleid:regexp:matchFailed");
      if (at[1] < at[0] || at[1] < from) return;
      RegexMatch m;
      m.groups.resize(m_names.size() + 1);
      for (size_t g = 0; g < size_t(found); ++g) {
        if (at[2 * g] == PCRE2_UNSET || at[2 * g + 1] < at[2 * g]) continue;
        RegexMatch::Group& group = m.groups[g];
        group.matched = true;
        group.from = at[2 * g];
        group.to = at[2 * g + 1];
        group.firstChar = charsBefore(group.from);
        group.chars = charsBefore(group.to) - group.firstChar;
      }
      const bool empty = m[0].from == m[0].to;
      from = m[0].to;
      out.push_back(std::move(m));
      // An empty match directly after a match that reached the end of the text does not count.
      if (once || from >= s.size()) return;
      options = empty ? always | PCRE2_NOTEMPTY_ATSTART | PCRE2_ANCHORED : always;
    }
  }

  // The length of a text from which on the just-in-time compiler takes less time than it saves.
  static constexpr size_t jitLength = 500;

  std::shared_ptr<pcre2_code_8> m_code;
  std::vector<std::string> m_names;
  std::vector<size_t> m_outer;
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_RegexPcre2_H
