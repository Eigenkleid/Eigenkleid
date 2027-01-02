// Eigenkleid: the dense solvers of Eigen that several files in src/ use.
// SPDX-License-Identifier: MPL-2.0
//
// They are compiled once for each scalar type, in src/Dense*.cpp, because they take most of the compile time of the
// linear algebra.
#ifndef Eigenkleid_Dense_H
#define Eigenkleid_Dense_H

#include <Eigen/Dense>
#include <Eigen/Eigenvalues>
#include <complex>

#include "Eigenkleid/Qz.h"

// Linkage is "extern" for a declaration and empty for the definition.
#define EIGENKLEID_DENSE_FACTOR(Linkage, T)                             \
  Linkage template class Eigen::PartialPivLU<Eigen::MatrixX<T>>;        \
  Linkage template class Eigen::FullPivLU<Eigen::MatrixX<T>>;           \
  Linkage template class Eigen::LLT<Eigen::MatrixX<T>, Eigen::Lower>;   \
  Linkage template class Eigen::LLT<Eigen::MatrixX<T>, Eigen::Upper>;   \
  Linkage template class Eigen::HouseholderQR<Eigen::MatrixX<T>>;       \
  Linkage template class Eigen::ColPivHouseholderQR<Eigen::MatrixX<T>>; \
  Linkage template class Eigen::CompleteOrthogonalDecomposition<Eigen::MatrixX<T>>;
// The part for bidiagonal matrices is real, and the complex decompositions use it too. Eigen 5.0 has no class for it.
#if __has_include(<Eigen/src/SVD/BDCSVDImpl.h>)
#define EIGENKLEID_DENSE_BIDIAGONAL(Linkage, T) Linkage template class Eigen::internal::bdcsvd_impl<T>;
#else
#define EIGENKLEID_DENSE_BIDIAGONAL(Linkage, T)
#endif
#define EIGENKLEID_DENSE_SVD(Linkage, T)                                                             \
  Linkage template Eigen::BDCSVD<Eigen::MatrixX<T>>& Eigen::BDCSVD<Eigen::MatrixX<T>>::compute_impl( \
      const Eigen::MatrixBase<Eigen::MatrixX<T>>&, unsigned int);
#define EIGENKLEID_DENSE_EIGEN(Linkage, T)                                  \
  Linkage template class Eigen::HessenbergDecomposition<Eigen::MatrixX<T>>; \
  Linkage template class Eigen::Tridiagonalization<Eigen::MatrixX<T>>;      \
  Linkage template class Eigen::SelfAdjointEigenSolver<Eigen::MatrixX<T>>;  \
  Linkage template Eigen::SelfAdjointEigenSolver<Eigen::MatrixX<T>>&        \
  Eigen::SelfAdjointEigenSolver<Eigen::MatrixX<T>>::compute(const Eigen::EigenBase<Eigen::MatrixX<T>>&, int);
#define EIGENKLEID_DENSE_REAL(Linkage, T)                                                             \
  EIGENKLEID_DENSE_EIGEN(Linkage, T)                                                                  \
  Linkage template class Eigen::RealSchur<Eigen::MatrixX<T>>;                                         \
  Linkage template class Eigen::EigenSolver<Eigen::MatrixX<T>>;                                       \
  Linkage template Eigen::RealSchur<Eigen::MatrixX<T>>& Eigen::RealSchur<Eigen::MatrixX<T>>::compute( \
      const Eigen::EigenBase<Eigen::MatrixX<T>>&, bool);
#define EIGENKLEID_DENSE_COMPLEX(Linkage, T)                                                                \
  EIGENKLEID_DENSE_EIGEN(Linkage, T)                                                                        \
  Linkage template class Eigen::ComplexSchur<Eigen::MatrixX<T>>;                                            \
  Linkage template class Eigen::ComplexEigenSolver<Eigen::MatrixX<T>>;                                      \
  Linkage template Eigen::ComplexSchur<Eigen::MatrixX<T>>& Eigen::ComplexSchur<Eigen::MatrixX<T>>::compute( \
      const Eigen::EigenBase<Eigen::MatrixX<T>>&, bool);
#ifdef EIGENKLEID_EIGEN_COMPLEX_QZ
#define EIGENKLEID_DENSE_QZ(Linkage)                         \
  Linkage template class Eigen::RealQZ<Eigen::MatrixXf>;     \
  Linkage template class Eigen::RealQZ<Eigen::MatrixXd>;     \
  Linkage template class Eigen::ComplexQZ<Eigen::MatrixXcf>; \
  Linkage template class Eigen::ComplexQZ<Eigen::MatrixXcd>;
#else
#define EIGENKLEID_DENSE_QZ(Linkage)                                            \
  Linkage template class Eigenkleid::internal::DoubleShiftQz<Eigen::MatrixXf>;  \
  Linkage template class Eigenkleid::internal::DoubleShiftQz<Eigen::MatrixXd>;  \
  Linkage template class Eigenkleid::internal::SingleShiftQz<Eigen::MatrixXcf>; \
  Linkage template class Eigenkleid::internal::SingleShiftQz<Eigen::MatrixXcd>;
#endif

#ifndef EIGENKLEID_COMPILE_DENSE
EIGENKLEID_DENSE_FACTOR(extern, float)
EIGENKLEID_DENSE_FACTOR(extern, double)
EIGENKLEID_DENSE_FACTOR(extern, std::complex<float>)
EIGENKLEID_DENSE_FACTOR(extern, std::complex<double>)
EIGENKLEID_DENSE_BIDIAGONAL(extern, float)
EIGENKLEID_DENSE_BIDIAGONAL(extern, double)
EIGENKLEID_DENSE_SVD(extern, float)
EIGENKLEID_DENSE_SVD(extern, double)
EIGENKLEID_DENSE_SVD(extern, std::complex<float>)
EIGENKLEID_DENSE_SVD(extern, std::complex<double>)
EIGENKLEID_DENSE_REAL(extern, float)
EIGENKLEID_DENSE_REAL(extern, double)
EIGENKLEID_DENSE_COMPLEX(extern, std::complex<float>)
EIGENKLEID_DENSE_COMPLEX(extern, std::complex<double>)
EIGENKLEID_DENSE_QZ(extern)
#endif

#endif  // Eigenkleid_Dense_H
