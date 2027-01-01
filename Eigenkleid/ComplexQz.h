// Eigenkleid: the generalized Schur decomposition of complex matrices, for releases of Eigen without ComplexQZ.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_ComplexQz_H
#define Eigenkleid_ComplexQz_H

#include <Eigen/Eigenvalues>
#include <Eigen/QR>
#include <algorithm>
#include <cmath>
#include <limits>

#if __has_include(<Eigen/src/Eigenvalues/ComplexQZ.h>)
#define EIGENKLEID_EIGEN_COMPLEX_QZ
#endif

namespace Eigenkleid {
namespace internal {

// A = Q * S * Z and B = Q * T * Z with triangular S and T, and the members of Eigen::ComplexQZ that qz uses.
// The QZ algorithm with single shifts. Ref: Moler & Stewart, SIAM J. Numer. Anal. 10 (1973) 241.
// https://doi.org/10.1137/0710024
template <typename MatrixType>
class SingleShiftQz {
  using Scalar = typename MatrixType::Scalar;
  using Real = typename Eigen::NumTraits<Scalar>::Real;
  using Rotation = Eigen::JacobiRotation<Scalar>;
  using Index = Eigen::Index;

 public:
  SingleShiftQz(const MatrixType& A, const MatrixType& B, bool computeQZ) : m_S(A), m_T(B), m_vectors(computeQZ) {
    const Index n = A.rows();
    const Real scaleS = scale(m_S), scaleT = scale(m_T);
    if (!std::isfinite(scaleS) || !std::isfinite(scaleT)) return;
    const Eigen::HouseholderQR<MatrixType> qr(m_T);
    m_T = MatrixType(qr.matrixQR().template triangularView<Eigen::Upper>());
    m_S.applyOnTheLeft(qr.householderQ().adjoint());
    if (m_vectors) {
      m_Q = qr.householderQ();
      m_Z = MatrixType::Identity(n, n);
    }
    for (Index j = 0; j + 2 < n; ++j)
      for (Index i = n - 1; i > j + 1; --i) {
        rows(i - 1, m_S(i - 1, j), m_S(i, j), j);
        m_S(i, j) = Scalar(0);
        columns(i, m_T(i, i), m_T(i, i - 1), n - 1);
        m_T(i, i - 1) = Scalar(0);
      }
    iterate();
    m_S *= scaleS;
    m_T *= scaleT;
    if (m_vectors) m_Z.adjointInPlace();
  }
  Eigen::ComputationInfo info() const { return m_info; }
  const MatrixType& matrixS() const { return m_S; }
  const MatrixType& matrixT() const { return m_T; }
  const MatrixType& matrixQ() const { return m_Q; }
  const MatrixType& matrixZ() const { return m_Z; }

 private:
  static Real scale(MatrixType& m) {
    const Real s = m.size() ? m.cwiseAbs().template maxCoeff<Eigen::PropagateNaN>() : Real(0);
    if (!std::isfinite(s) || s == Real(0)) return s == Real(0) ? Real(1) : s;
    const Real power = std::ldexp(Real(1), std::ilogb(s));
    m /= power;
    return power;
  }
  // Rotates the rows i and i + 1 so that (a, b) becomes (r, 0). The columns before from are zero.
  void rows(Index i, const Scalar& a, const Scalar& b, Index from) {
    Rotation g;
    g.makeGivens(a, b);
    const Index n = m_S.cols();
    m_S.rightCols(n - from).applyOnTheLeft(i, i + 1, g.adjoint());
    m_T.rightCols(n - from).applyOnTheLeft(i, i + 1, g.adjoint());
    if (m_vectors) m_Q.applyOnTheRight(i, i + 1, g);
  }
  // Rotates the columns i - 1 and i so that the row (b, a) in them becomes (0, r). The rows after last are zero.
  void columns(Index i, const Scalar& a, const Scalar& b, Index last) {
    Rotation g;
    g.makeGivens(Eigen::numext::conj(a), Eigen::numext::conj(b));
    m_S.topRows(last + 1).applyOnTheRight(i, i - 1, g);
    m_T.topRows(last + 1).applyOnTheRight(i, i - 1, g);
    if (m_vectors) m_Z.applyOnTheRight(i, i - 1, g);
  }
  // The eigenvalue of the last block of S * inv(T) that is nearest to its last element.
  Scalar shift(Index u) const {
    const Scalar t11 = m_T(u - 1, u - 1), t12 = m_T(u - 1, u), t22 = m_T(u, u);
    const Scalar a = m_S(u - 1, u - 1) / t11, c = m_S(u, u - 1) / t11;
    const Scalar b = (m_S(u - 1, u) - a * t12) / t22, d = (m_S(u, u) - c * t12) / t22;
    const Scalar half = (a - d) / Real(2), root = std::sqrt(half * half + b * c);
    const Scalar sum = std::abs(half + root) > std::abs(half - root) ? half + root : half - root;
    return sum == Scalar(0) ? d : d - b * c / sum;
  }
  void iterate() {
    const Index n = m_S.rows();
    const Real eps = std::numeric_limits<Real>::epsilon(), smallS = eps * m_S.norm(), smallT = eps * m_T.norm();
    Index u = n - 1;
    int count = 0;
    while (u > 0) {
      Index l = u;
      for (; l > 0; --l) {
        const Real near = std::abs(m_S(l, l)) + std::abs(m_S(l - 1, l - 1));
        if (std::abs(m_S(l, l - 1)) <= (near > Real(0) && count < 20 ? eps * near : smallS)) {
          m_S(l, l - 1) = Scalar(0);
          break;
        }
      }
      if (l == u) {
        --u;
        count = 0;
        continue;
      }
      Index zero = l;
      while (zero <= u && std::abs(m_T(zero, zero)) > smallT) ++zero;
      if (zero <= u) {
        infinite(zero, l, u);
        continue;
      }
      if (++count > 30 * 10) return;
      // An unusual shift now and then ends a cycle.
      const Scalar s = count % 10 ? shift(u) : m_S(u, u - 1) / m_T(u - 1, u - 1) + m_S(u, u) / m_T(u, u);
      Scalar x = m_S(l, l) - s * m_T(l, l), y = m_S(l + 1, l);
      for (Index k = l; k < u; ++k) {
        rows(k, x, y, std::max(k - 1, l));
        if (k > l) m_S(k + 1, k - 1) = Scalar(0);
        columns(k + 1, m_T(k + 1, k + 1), m_T(k + 1, k), std::min(k + 2, u));
        m_T(k + 1, k) = Scalar(0);
        x = m_S(k + 1, k);
        if (k + 2 <= u) y = m_S(k + 2, k);
      }
    }
    m_info = Eigen::Success;
  }
  // Moves a zero on the diagonal of T to the end of the block, where it gives an infinite eigenvalue.
  void infinite(Index k, Index l, Index u) {
    m_T(k, k) = Scalar(0);
    for (; k < u; ++k) {
      rows(k, m_T(k, k + 1), m_T(k + 1, k + 1), std::max(k - 1, l));
      m_T(k + 1, k + 1) = Scalar(0);
      if (k > l) {
        columns(k, m_S(k + 1, k), m_S(k + 1, k - 1), k + 1);
        m_S(k + 1, k - 1) = Scalar(0);
      }
    }
    columns(u, m_S(u, u), m_S(u, u - 1), u);
    m_S(u, u - 1) = Scalar(0);
  }

  MatrixType m_S, m_T, m_Q, m_Z;
  Eigen::ComputationInfo m_info = Eigen::NoConvergence;
  bool m_vectors;
};

#ifdef EIGENKLEID_EIGEN_COMPLEX_QZ
template <typename MatrixType>
using ComplexQz = Eigen::ComplexQZ<MatrixType>;
#else
template <typename MatrixType>
using ComplexQz = SingleShiftQz<MatrixType>;
#endif

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_ComplexQz_H
