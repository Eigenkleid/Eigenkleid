// Checks of the values that eval returns: a value of another kind is a failure with a message, not a crash.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_tests_EvalValue_H
#define Eigenkleid_tests_EvalValue_H

#include <gtest/gtest.h>

#include <limits>
#include <string>

#include "Eigenkleid.h"

// The first element of a number or logical value.
inline double numberOf(const Eigenkleid::Array& v, const std::string& code) {
  if (Eigenkleid::isArithmeticClass(v.classId()) && v.numel() > 0) return v.elementAs<double>(0);
  ADD_FAILURE() << "expected a number, got " << v.className() << " with " << v.numel() << " elements: " << code;
  return std::numeric_limits<double>::quiet_NaN();
}
inline bool truthOf(const Eigenkleid::Array& v, const std::string& code) {
  const double x = numberOf(v, code);
  return x == x && x != 0;
}
// The handle object in a value, or null.
inline Eigenkleid::ObjectPtr handleIn(const Eigenkleid::Array& v, const std::string& code) {
  if (v.is(Eigenkleid::ClassId::Object) && v.numel() > 0) return v.object();
  ADD_FAILURE() << "expected an object, got " << v.className() << " with " << v.numel() << " elements: " << code;
  return nullptr;
}

#endif  // Eigenkleid_tests_EvalValue_H
