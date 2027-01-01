// Eigenkleid: a program of a user with an interpreter of its own configuration beside the one of the library.
// SPDX-License-Identifier: MPL-2.0
#include <iostream>

#include "Eigenkleid.h"

// The smallest configuration with texts and the cells that regexp returns.
struct Own : Eigenkleid::MinimalConfig {
  static constexpr bool containers = true;
  static constexpr bool strings = true;
};

// Patterns of both are compiled, used on a long text, which needs the compiler of PCRE2, and freed in turns.
int main() {
  const std::string code =
      "s = repmat('ab12 ', 1, 200); n = 0; for k = 1:40, n = n + numel(regexp(s, sprintf('[a-c]+(\\d{1,%d})', k))); "
      "end, n;";
  for (int k = 0; k < 20; ++k) {
    Eigenkleid::Interpreter<> compiled;
    Eigenkleid::Interpreter<Own> own;
    for (int again = 0; again < 2; ++again)
      if (compiled.eval(code).elementAs<double>(0) != 8000 || own.eval(code).elementAs<double>(0) != 8000) return 1;
  }
  std::cout << "beside\n";
}
