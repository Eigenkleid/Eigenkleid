#include <Eigenkleid.h>

#include <iostream>

// The compiled interpreter with regular expressions of PCRE2.
int main() {
  Eigenkleid::Interpreter<> in;
  const double x = in.eval("A = [4 -2; 1 1]; x = A \\ [2; 3]; x(1) * 3 + x(2) * 6;").elementAs<double>(0);
  const double n = in.eval("numel(regexp('a12 b3', '\\d+'));").elementAs<double>(0);
  std::cout << "Eigenkleid: " << x << " " << n << "\n";
  return std::abs(x - 14) < 1e-12 && n == 2 ? 0 : 1;
}
