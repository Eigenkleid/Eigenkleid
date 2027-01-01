// Eigenkleid: the LU factorization of sparse matrices.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SparseLu_H
#define Eigenkleid_SparseLu_H

#include <Eigen/OrderingMethods>
#include <Eigen/SparseLU>
#include <algorithm>

namespace Eigenkleid {
namespace internal {

// An empty matrix, or one with fewer elements than columns, which is singular, is a failure at once: Eigen 5.0.1 can
// estimate that the factors need no memory, and then does not end.
template <typename Matrix, typename Ordering = Eigen::COLAMDOrdering<typename Matrix::StorageIndex>>
class SparseLu : public Eigen::SparseLU<Matrix, Ordering> {
  using Base = Eigen::SparseLU<Matrix, Ordering>;

 public:
  SparseLu() = default;
  explicit SparseLu(const Matrix& m) { compute(m); }
  void compute(const Matrix& m) {
    if (m.nonZeros() >= std::max<Eigen::Index>(m.cols(), 1)) return Base::compute(m);
    this->m_info = Eigen::NumericalIssue;
    this->m_isInitialized = true;
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_SparseLu_H
