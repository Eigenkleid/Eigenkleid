// EigenKleid: compiles gpuArray operations and builtins.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

template struct EigenKleid::internal::GpuDispatch<EIGENKLEID_CONFIG>;
EIGENKLEID_COMPILE_LIBRARY(Gpu)
