// Eigenkleid: compiles reusable factorizations of real matrices.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

template void Eigenkleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<float>();
template void Eigenkleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<double>();
