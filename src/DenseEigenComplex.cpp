// EigenKleid: compiles the eigenvalue solvers for complex matrices.
// SPDX-License-Identifier: MPL-2.0
#define EIGENKLEID_COMPILE_DENSE
#include "Dense.h"

EIGENKLEID_DENSE_COMPLEX(, std::complex<float>)
EIGENKLEID_DENSE_COMPLEX(, std::complex<double>)
