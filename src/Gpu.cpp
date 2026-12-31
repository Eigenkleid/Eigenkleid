// Eigenkleid: compiles gpuArray operations and builtins.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

template struct Eigenkleid::internal::GpuDispatch<EIGENKLEID_CONFIG>;
EIGENKLEID_COMPILE_LIBRARY(Gpu)
