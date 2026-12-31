// EigenKleid: compiles reusable factorizations of sparse matrices.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<double>();
extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<std::complex<double>>();
template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorSparse<double>();
template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorSparse<std::complex<double>>();
