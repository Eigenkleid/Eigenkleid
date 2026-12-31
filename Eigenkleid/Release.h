// Eigenkleid: the release of the language and the products that programs can ask for.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Release_H
#define Eigenkleid_Release_H

#include <array>
#include <stdexcept>
#include <string>

namespace Eigenkleid {

struct Release {
  int year = 2026;
  char half = 'b';

  std::string name() const { return "R" + std::to_string(year) + half; }  // R2026b
  // The date is the first day of the usual month.
  std::string date() const { return (half == 'a' ? "01-Mar-" : "01-Sep-") + std::to_string(year); }
  // The version number, from the table "Release history" of the article MATLAB in Wikipedia (December 2026).
  std::string number() const {
    const int k = 2 * (year - 2006) + (half == 'b');  // R2006a is 0
    if (k < 13) return "7." + std::to_string(k + 2);  // 7.2 to 7.14
    if (k < 20) return "8." + std::to_string(k - 13);
    if (k < 35) return "9." + std::to_string(k - 20);  // R2016a to R2023a
    return std::to_string(year - 2000) + (half == 'a' ? ".1" : ".2");
  }
  bool operator<(const Release& o) const { return year != o.year ? year < o.year : half < o.half; }

  // From "R2026b", in lower case or without the R too. Other texts throw std::invalid_argument.
  static Release parse(const std::string& text) {
    std::string s = text;
    if (!s.empty() && (s[0] == 'R' || s[0] == 'r')) s.erase(0, 1);
    Release r;
    bool ok = s.size() == 5;
    for (size_t k = 0; ok && k < 4; ++k) ok = s[k] >= '0' && s[k] <= '9';
    if (ok) {
      r.year = std::stoi(s.substr(0, 4));
      r.half = char(s[4] | 0x20);
      ok = r.year >= 2006 && r.year < 2100 && (r.half == 'a' || r.half == 'b');
    }
    if (!ok) throw std::invalid_argument("'" + text + "' is not a release such as R2026b");
    return r;
  }
};

namespace internal {
inline Release& releaseValue() {
  static Release r;
  return r;
}
}  // namespace internal

// The release that version, ver, matlabRelease and the comparisons with it report, for all interpreters of the program;
// set it before they run. It changes no other function.
inline const Release& release() { return internal::releaseValue(); }
inline void setRelease(const std::string& name) { internal::releaseValue() = Release::parse(name); }

// A product: the name of its folder in toolbox/, its own name, and the name of its license.
struct Product {
  const char *folder, *name, *license;
};

// The subjects of which Eigenkleid has the functions that the test packages call. Each has its
// folder in the virtual toolbox folder (Files.h); "matlab" stands for the language itself.
inline constexpr std::array<Product, 8> products = {
    // clang-format off
    Product{"matlab", "MATLAB", "MATLAB"},
    Product{"map", "Mapping Toolbox", "MAP_Toolbox"},
    Product{"nnet", "Deep Learning Toolbox", "Neural_Network_Toolbox"},
    Product{"optim", "Optimization Toolbox", "Optimization_Toolbox"},
    Product{"parallel", "Parallel Computing Toolbox", "Distrib_Computing_Toolbox"},
    Product{"signal", "Signal Processing Toolbox", "Signal_Toolbox"},
    Product{"stats", "Statistics and Machine Learning Toolbox", "Statistics_Toolbox"},
    Product{"symbolic", "Symbolic Math Toolbox", "Symbolic_Toolbox"},
    // clang-format on
};

}  // namespace Eigenkleid

#endif  // Eigenkleid_Release_H
