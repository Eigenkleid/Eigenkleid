// Eigenkleid: a small program with the interpreter of the headers, without the compiled library.
// SPDX-License-Identifier: MPL-2.0
#include <iostream>

#include "Eigenkleid.h"

int main() {
  Eigenkleid::Interpreter<Eigenkleid::MinimalConfig> in;
  const double x = in.eval("A = [4 -2; 1 1]; x = A \\ [2; 3]; x(1) * 3 + x(2) * 6;").elementAs<double>(0);
  std::cout << "small: " << x << "\n";
  return std::abs(x - 14) < 1e-12 ? 0 : 1;
}
