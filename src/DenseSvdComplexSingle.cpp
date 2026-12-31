// Eigenkleid: compiles the singular value decompositions of complex matrices in single precision.
// SPDX-License-Identifier: MPL-2.0
#define EIGENKLEID_COMPILE_DENSE
#include "Dense.h"

EIGENKLEID_DENSE_BIDIAGONAL(extern, float)
EIGENKLEID_DENSE_SVD(, std::complex<float>)
