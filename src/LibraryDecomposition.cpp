// EigenKleid: compiles the decomposition builtins; the factorizations are in the other three files.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<float>();
extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<double>();
extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<std::complex<float>>();
extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorDense<std::complex<double>>();
extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorSparse<double>();
extern template void EigenKleid::internal::Factorization<EIGENKLEID_CONFIG>::factorSparse<std::complex<double>>();

EIGENKLEID_COMPILE_LIBRARY(Decomposition)
