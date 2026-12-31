// The configuration of the fuzz target. FuzzHost.h, which the build selects, refuses what reaches outside of the
// process.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_FuzzConfig_H
#define EigenKleid_FuzzConfig_H

#ifndef EIGENKLEID_HOST_HEADER
#error "The fuzz configuration needs EIGENKLEID_HOST_HEADER with the path of FuzzHost.h"
#endif
#include "EigenKleid.h"

struct FuzzConfig : EigenKleid::DefaultConfig {
  static constexpr bool gpu = false;
  static constexpr bool keepLibrary = true;
  static constexpr int maxWorkers = 4;
  static constexpr size_t maxTasks = 64;
};

#endif  // EigenKleid_FuzzConfig_H
