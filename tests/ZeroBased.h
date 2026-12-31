// The default configuration with 0-based indices.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_ZeroBased_H
#define Eigenkleid_ZeroBased_H

#include "Eigenkleid.h"

// Without the parts that do not run in the tests of this configuration.
struct ZeroBased : Eigenkleid::DefaultConfig {
  static constexpr int indexBase = 0;
  static constexpr bool mex = false;
  static constexpr bool gpu = false;
  static constexpr bool graphics = false;
  static constexpr bool audio = false;
};

namespace Eigenkleid {
namespace internal {

// The operators and the linear algebra never use an index of the language, and compiling them again takes long: the
// operators are those of the default configuration, and the builtins are left out.
template <>
struct Ops<ZeroBased> : Ops<DefaultConfig> {};
template <>
struct SparseOps<ZeroBased> : SparseOps<DefaultConfig> {};
#define EIGENKLEID_LEAVE_OUT(Part) \
  template <>                      \
  inline void Lib<ZeroBased>::register##Part(Interpreter<ZeroBased>&) {}
EIGENKLEID_LEAVE_OUT(Linalg)
EIGENKLEID_LEAVE_OUT(Svd)
EIGENKLEID_LEAVE_OUT(Factor)
EIGENKLEID_LEAVE_OUT(Qr)
EIGENKLEID_LEAVE_OUT(Eig)
EIGENKLEID_LEAVE_OUT(Decomposition)
EIGENKLEID_LEAVE_OUT(Ichol)
EIGENKLEID_LEAVE_OUT(Iterative)
EIGENKLEID_LEAVE_OUT(Eigs)
EIGENKLEID_LEAVE_OUT(Matrix)
EIGENKLEID_LEAVE_OUT(Gallery)
EIGENKLEID_LEAVE_OUT(Special)
EIGENKLEID_LEAVE_OUT(Pencil)
EIGENKLEID_LEAVE_OUT(Programming)
#undef EIGENKLEID_LEAVE_OUT

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_ZeroBased_H
