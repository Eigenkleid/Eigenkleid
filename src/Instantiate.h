// EigenKleid: shared start of the files in src/, which together compile Interpreter<EIGENKLEID_CONFIG>.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Instantiate_H
#define EigenKleid_Instantiate_H

#include "Dense.h"
#include "EigenKleid.h"

// Another configuration: define EIGENKLEID_CONFIG as its name and EIGENKLEID_CONFIG_HEADER as the header that has it.
#ifdef EIGENKLEID_CONFIG_HEADER
#include EIGENKLEID_CONFIG_HEADER
#endif
#ifndef EIGENKLEID_CONFIG
#define EIGENKLEID_CONFIG EigenKleid::DefaultConfig
#endif

EIGENKLEID_EXTERN_INTERPRETER(EIGENKLEID_CONFIG)

#define EIGENKLEID_COMPILE_LIBRARY(Part)                                      \
  template void EigenKleid::internal::Lib<EIGENKLEID_CONFIG>::register##Part( \
      EigenKleid::Interpreter<EIGENKLEID_CONFIG>&);

#endif  // EigenKleid_Instantiate_H
