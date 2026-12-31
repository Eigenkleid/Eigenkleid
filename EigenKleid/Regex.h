// EigenKleid: regular expressions of the text functions: options, matches, and the search with PCRE2.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Regex_H
#define EigenKleid_Regex_H

#include "Ops.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace internal {

struct RegexMode {
  bool ignoreCase = false, lineAnchors = false, dotNewline = true, freeSpacing = false;

  // Sets the option with this name; false when there is no such option.
  bool set(const std::string& o) {
    if (o == "ignorecase" || o == "matchcase")
      ignoreCase = o == "ignorecase";
    else if (o == "lineanchors" || o == "stringanchors")
      lineAnchors = o == "lineanchors";
    else if (o == "dotall" || o == "dotexceptnewline")
      dotNewline = o == "dotall";
    else if (o == "freespacing" || o == "literalspacing")
      freeSpacing = o == "freespacing";
    else
      return false;
    return true;
  }
};
// One match of a regular expression in a UTF-8 text: the whole match, then the groups.
struct RegexMatch {
  struct Group {
    bool matched = false;
    size_t from = 0, to = 0;          // bytes of the text
    size_t firstChar = 0, chars = 0;  // position and length in chars, which are UTF-16 units

    std::string in(const std::string& s) const { return s.substr(from, to - from); }
  };
  std::vector<Group> groups;

  const Group& operator[](size_t k) const { return groups[k]; }
  size_t size() const { return groups.size(); }
};
inline bool isAscii(const std::string& s) {
  return std::none_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}

}  // namespace internal
}  // namespace EigenKleid

#include "RegexPcre2.h"

#endif  // EigenKleid_Regex_H
