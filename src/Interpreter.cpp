// EigenKleid: compiles the interpreter itself.
// SPDX-License-Identifier: MPL-2.0
#include "Instantiate.h"

template class EigenKleid::Interpreter<EIGENKLEID_CONFIG>;
EIGENKLEID_COMPILE_LIBRARY(All)
