// Eigenkleid: compiles the generalized Schur decompositions.
// SPDX-License-Identifier: MPL-2.0
#define EIGENKLEID_COMPILE_DENSE
#include "Dense.h"

template class Eigen::RealQZ<Eigen::MatrixXf>;
template class Eigen::RealQZ<Eigen::MatrixXd>;
EIGENKLEID_DENSE_COMPLEX_QZ()
