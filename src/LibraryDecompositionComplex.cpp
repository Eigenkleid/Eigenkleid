// EigenKleid: compiles reusable factorizations of complex matrices.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<std::complex<float>>();
template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<std::complex<double>>();
