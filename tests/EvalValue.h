// Checks of the values that eval returns: a value of another kind is a failure with a message, not a crash.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_tests_EvalValue_H
#define EigenKleid_tests_EvalValue_H

#include <gtest/gtest.h>

#include <limits>
#include <string>

#include "EigenKleid.h"

// The first element of a number or logical value.
inline double numberOf(const EigenKleid::Array& v, const std::string& code) {
  if (EigenKleid::isArithmeticClass(v.classId()) && v.numel() > 0) return v.elementAs<double>(0);
  ADD_FAILURE() << "expected a number, got " << v.className() << " with " << v.numel() << " elements: " << code;
  return std::numeric_limits<double>::quiet_NaN();
}
inline bool truthOf(const EigenKleid::Array& v, const std::string& code) {
  const double x = numberOf(v, code);
  return x == x && x != 0;
}
// The handle object in a value, or null.
inline EigenKleid::ObjectPtr handleIn(const EigenKleid::Array& v, const std::string& code) {
  if (v.is(EigenKleid::ClassId::Object) && v.numel() > 0) return v.object();
  ADD_FAILURE() << "expected an object, got " << v.className() << " with " << v.numel() << " elements: " << code;
  return nullptr;
}

#endif  // EigenKleid_tests_EvalValue_H
