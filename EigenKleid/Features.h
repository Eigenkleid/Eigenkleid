// EigenKleid: language features that a build can turn off.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Features_H
#define EigenKleid_Features_H

namespace EigenKleid {

struct Features {
  bool complex = true;     // imaginary literals and complex values
  bool classdef = true;    // classdef files, obj@Super(...), ?Class
  bool containers = true;  // cell arrays, brace indexing and field access s.f and s.(name)
  bool strings = true;     // character vectors and strings
  bool handles = true;     // function handles and anonymous functions
};

}  // namespace EigenKleid

#endif
