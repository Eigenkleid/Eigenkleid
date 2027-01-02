// Eigenkleid: the generalized Schur decompositions for releases of Eigen whose RealQZ does not always converge.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Qz_H
#define Eigenkleid_Qz_H

#include <Eigen/Eigenvalues>
#include <Eigen/QR>
#include <Eigen/SVD>
#include <algorithm>
#include <cmath>
#include <limits>

#if __has_include(<Eigen/src/Eigenvalues/ComplexQZ.h>)
#define EIGENKLEID_EIGEN_COMPLEX_QZ
#endif

namespace Eigenkleid {
namespace internal {

// A = Q * S * Z and B = Q * T * Z with triangular T, and the members of Eigen::ComplexQZ and RealQZ that qz uses. The
// reduction of S to Hessenberg form and the steps that the iterations with one and two shifts share.
// Ref: Moler & Stewart, SIAM J. Numer. Anal. 10 (1973) 241. https://doi.org/10.1137/0710024
template <typename MatrixType>
class QzBase {
 public:
  Eigen::ComputationInfo info() const { return m_info; }
  const MatrixType& matrixS() const { return m_S; }
  const MatrixType& matrixT() const { return m_T; }
  const MatrixType& matrixQ() const { return m_Q; }
  const MatrixType& matrixZ() const { return m_Z; }

 protected:
  using Scalar = typename MatrixType::Scalar;
  using Real = typename Eigen::NumTraits<Scalar>::Real;
  using Rotation = Eigen::JacobiRotation<Scalar>;
  using Index = Eigen::Index;

  QzBase(const MatrixType& A, const MatrixType& B, bool computeQZ) : m_S(A), m_T(B), m_vectors(computeQZ) {
    const Index n = A.rows();
    m_scaleS = scale(m_S);
    m_scaleT = scale(m_T);
    if (!finite()) return;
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
  }
  bool finite() const { return std::isfinite(m_scaleS) && std::isfinite(m_scaleT); }
  void finish() {
    m_S *= m_scaleS;
    m_T *= m_scaleT;
    if (m_vectors) m_Z.adjointInPlace();
  }

  static Real scale(MatrixType& m) {
    const Real s = m.size() ? m.cwiseAbs().template maxCoeff<Eigen::PropagateNaN>() : Real(0);
    if (!std::isfinite(s) || s == Real(0)) return s == Real(0) ? Real(1) : s;
    const Real power = std::ldexp(Real(1), std::ilogb(s));
    m /= power;
    return power;
  }
  // Rotates the rows i and i + 1 so that (a, b) becomes (r, 0), and returns r. The columns before from are zero.
  Scalar rows(Index i, const Scalar& a, const Scalar& b, Index from) {
    Rotation g;
    Scalar r;
    g.makeGivens(a, b, &r);
    const Index n = m_S.cols();
    m_S.rightCols(n - from).applyOnTheLeft(i, i + 1, g.adjoint());
    m_T.rightCols(n - from).applyOnTheLeft(i, i + 1, g.adjoint());
    if (m_vectors) m_Q.applyOnTheRight(i, i + 1, g);
    return r;
  }
  // Rotates the columns i - 1 and i so that the row (b, a) in them becomes (0, r). The rows after last are zero.
  void columns(Index i, const Scalar& a, const Scalar& b, Index last) {
    Rotation g;
    g.makeGivens(Eigen::numext::conj(a), Eigen::numext::conj(b));
    m_S.topRows(last + 1).applyOnTheRight(i, i - 1, g);
    m_T.topRows(last + 1).applyOnTheRight(i, i - 1, g);
    if (m_vectors) m_Z.applyOnTheRight(i, i - 1, g);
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
  Real m_scaleS, m_scaleT;
  Eigen::ComputationInfo m_info = Eigen::NoConvergence;
  bool m_vectors;
};

// The iteration with single shifts for complex matrices, which gives a triangular S.
template <typename MatrixType>
class SingleShiftQz : public QzBase<MatrixType> {
  using Base = QzBase<MatrixType>;
  using Base::columns;
  using Base::infinite;
  using Base::m_S;
  using Base::m_T;
  using Base::rows;
  using typename Base::Index;
  using typename Base::Real;
  using typename Base::Scalar;

 public:
  SingleShiftQz(const MatrixType& A, const MatrixType& B, bool computeQZ) : Base(A, B, computeQZ) {
    if (!this->finite()) return;
    iterate();
    this->finish();
  }

 private:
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
    this->m_info = Eigen::Success;
  }
};

// The iteration with double shifts for real matrices. S keeps blocks of size 2, where T is diagonal and not negative.
template <typename MatrixType>
class DoubleShiftQz : public QzBase<MatrixType> {
  using Base = QzBase<MatrixType>;
  using typename Base::Index;
  using typename Base::Real;
  using Block = Eigen::Matrix<Real, 2, 2>;
  using Base::columns;
  using Base::infinite;
  using Base::m_S;
  using Base::m_T;
  using Base::rows;

 public:
  DoubleShiftQz(const MatrixType& A, const MatrixType& B, bool computeQZ) : Base(A, B, computeQZ) {
    if (!this->finite()) return;
    iterate();
    for (Index k = 0; k + 1 < m_S.rows(); ++k)
      if (m_S(k + 1, k) != Real(0) && m_T(k, k) != Real(0) && m_T(k + 1, k + 1) != Real(0)) diagonal(k++);
    this->finish();
  }

 private:
  // The element (i, j) of S * inv(T) in the block from l on, for i - 1 <= j <= i + 1.
  Real quotient(Index i, Index j, Index l) const {
    // The row i of S starts at the column i - 1, so three columns are sufficient for j <= i + 1.
    const Index first = std::max(i - 1, l);
    Real x[3] = {};
    for (Index k = first; k <= j; ++k) {
      Real r = m_S(i, k);
      for (Index m = first; m < k; ++m) r -= x[m - first] * m_T(m, k);
      x[k - first] = r / m_T(k, k);
    }
    return x[j - first];
  }
  void iterate() {
    const Real eps = std::numeric_limits<Real>::epsilon(), smallS = eps * m_S.norm(), smallT = eps * m_T.norm();
    Index u = m_S.rows() - 1;
    int count = 0;
    while (u > 0) {
      Index l = u;
      for (; l > 0; --l) {
        const Real near = std::abs(m_S(l, l)) + std::abs(m_S(l - 1, l - 1));
        if (std::abs(m_S(l, l - 1)) <= (near > Real(0) && count < 20 ? eps * near : smallS)) {
          m_S(l, l - 1) = Real(0);
          break;
        }
      }
      Index zero = l;
      while (zero <= u && std::abs(m_T(zero, zero)) > smallT) ++zero;
      if (l < u && zero <= u) {
        infinite(zero, l, u);
        continue;
      }
      if (l + 1 >= u) {
        u = l - 1;
        count = 0;
        continue;
      }
      if (++count > 30 * 10) return;
      step(l, u, count % 10 == 0);
    }
    this->m_info = Eigen::Success;
  }
  // One step with the eigenvalues of the last block of S * inv(T) as shifts. An unusual shift now and then ends a
  // cycle.
  void step(Index l, Index u, bool unusual) {
    Real a = quotient(u - 1, u - 1, l), b = quotient(u - 1, u, l), c = quotient(u, u - 1, l), d = quotient(u, u, l);
    if (unusual) {
      const Real s = std::abs(c) + std::abs(quotient(u - 1, u - 2, l));
      a = d = Real(0.75) * s;
      b = Real(-0.4375) * s;
      c = s;
    }
    const Real first = quotient(l, l, l);
    Real x = ((first - d) * (first - a) - b * c) / quotient(l + 1, l, l) + quotient(l, l + 1, l);
    Real y = (first - a) + (quotient(l + 1, l + 1, l) - d), z = quotient(l + 2, l + 1, l);
    for (Index k = l; k < u; ++k) {
      const Index from = std::max(k - 1, l);
      const bool three = k + 2 <= u;
      if (three) y = rows(k + 1, y, z, from);
      rows(k, x, y, from);
      if (k > l) {
        m_S(k + 1, k - 1) = Real(0);
        if (three) m_S(k + 2, k - 1) = Real(0);
      }
      const Index last = std::min(k + 3, u);
      if (three) {
        columns(k + 2, m_T(k + 2, k + 2), m_T(k + 2, k + 1), last);
        m_T(k + 2, k + 1) = Real(0);
      }
      columns(k + 1, m_T(k + 1, k + 1), m_T(k + 1, k), last);
      m_T(k + 1, k) = Real(0);
      x = m_S(k + 1, k);
      if (k + 2 <= u) y = m_S(k + 2, k);
      if (k + 3 <= u) z = m_S(k + 3, k);
    }
  }
  // Makes T diagonal in a block of size 2.
  void diagonal(Index k) {
    const Eigen::JacobiSVD<Block, Eigen::ComputeFullU | Eigen::ComputeFullV> svd(m_T.template block<2, 2>(k, k));
    const Block U = svd.matrixU(), V = svd.matrixV();
    for (MatrixType* m : {&m_S, &m_T}) {
      m->template middleRows<2>(k) = (U.transpose() * m->template middleRows<2>(k)).eval();
      m->template middleCols<2>(k) = (m->template middleCols<2>(k) * V).eval();
    }
    m_T.template block<2, 2>(k, k) = svd.singularValues().asDiagonal();
    if (!this->m_vectors) return;
    this->m_Q.template middleCols<2>(k) = (this->m_Q.template middleCols<2>(k) * U).eval();
    this->m_Z.template middleCols<2>(k) = (this->m_Z.template middleCols<2>(k) * V).eval();
  }
};

#ifdef EIGENKLEID_EIGEN_COMPLEX_QZ
template <typename MatrixType>
using ComplexQz = Eigen::ComplexQZ<MatrixType>;
template <typename MatrixType>
using RealQz = Eigen::RealQZ<MatrixType>;
#else
template <typename MatrixType>
using ComplexQz = SingleShiftQz<MatrixType>;
template <typename MatrixType>
using RealQz = DoubleShiftQz<MatrixType>;
#endif

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_Qz_H
