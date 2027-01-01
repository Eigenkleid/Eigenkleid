#include <Eigenkleid.h>

#include <iostream>

// The smallest interpreter, compiled from the headers.
int main() {
  Eigenkleid::Interpreter<Eigenkleid::MinimalConfig> in;
  const double x = in.eval("sum([1 2; 3 4] * [1; 1]);").elementAs<double>(0);
  std::cout << "Eigenkleid in headers: " << x << "\n";
  return x == 10 ? 0 : 1;
}
