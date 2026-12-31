// EigenKleid: sparse Cholesky factorization R'*R = C of a Hermitian matrix given by its upper triangle, for chol.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_SparseChol_H
#define EigenKleid_SparseChol_H

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace EigenKleid {
namespace internal {

// Up-looking Cholesky with the elimination tree: column k of R solves R(1:k-1,1:k-1)'*r = C(1:k-1,k).
// Ref: Davis, Direct Methods for Sparse Linear Systems, SIAM (2006), Sec. 4.1-4.3 (cs_etree, cs_ereach, cs_chol).
// https://doi.org/10.1137/1.9780898718881
template <typename T>
struct SparseChol {
  using Index = Eigen::Index;
  using Storage = Eigen::SparseMatrix<T, Eigen::ColMajor, Index>;
  static double realPart(const T& x) {
    if constexpr (std::is_same<T, double>::value)
      return x;
    else
      return x.real();
  }
  static T conjOf(const T& x) {
    if constexpr (std::is_same<T, double>::value)
      return x;
    else
      return std::conj(x);
  }

  std::vector<Index> colPtr{0}, rowIdx;
  std::vector<T> vals;
  Index failed = 0;  // 1-based column where the matrix is not positive definite, or 0
  Index rows = 0;    // rows of R: n, or failed-1

  // C is upper triangular (entries below the diagonal are ignored).
  void factor(const Storage& C) {
    const Index n = C.cols();
    std::vector<Index> parent(size_t(n), -1), ancestor(size_t(n), -1);
    // Elimination tree of C (Davis Alg. 4.1, with path compression).
    for (Index k = 0; k < n; ++k)
      for (typename Storage::InnerIterator it(C, k); it; ++it)
        for (Index i = it.row(); i != -1 && i < k;) {
          Index next = ancestor[size_t(i)];
          ancestor[size_t(i)] = k;
          if (next == -1) parent[size_t(i)] = k;
          i = next;
        }
    std::vector<T> x(size_t(n), T(0));
    std::vector<Index> mark(size_t(n), -1), pattern;
    std::vector<T> diag(static_cast<size_t>(n));
    // Nonzero pattern of row k of R' below limit: the etree paths from the entries of C(:,k) (Davis Alg. 4.2).
    auto reach = [&](Index k, Index limit) {
      pattern.clear();
      mark[size_t(k)] = k;
      for (typename Storage::InnerIterator it(C, k); it; ++it) {
        if (it.row() >= limit && it.row() != k) continue;
        x[size_t(it.row())] += it.value();
        for (Index i = it.row(); i != -1 && i < limit && mark[size_t(i)] != k; i = parent[size_t(i)]) {
          mark[size_t(i)] = k;
          pattern.push_back(i);
        }
      }
      std::sort(pattern.begin(), pattern.end());
    };
    // x(pattern) = R(pattern,pattern)'^-1 * x(pattern), by columns of R in increasing order.
    auto solve = [&]() {
      for (Index i : pattern) {
        T s = x[size_t(i)];
        for (Index p = colPtr[size_t(i)]; p < colPtr[size_t(i) + 1] - 1; ++p)
          s -= conjOf(vals[size_t(p)]) * x[size_t(rowIdx[size_t(p)])];
        x[size_t(i)] = s / diag[size_t(i)];
      }
    };
    rows = n;
    for (Index k = 0; k < n; ++k) {
      pollInterrupt();
      reach(k, k);
      solve();
      double d = realPart(x[size_t(k)]);
      for (Index i : pattern) d -= std::norm(x[size_t(i)]);
      if (!(d > 0)) {
        // Not positive definite: R(1:k,:) gives the leading block and R11'^-1 * C(1:k, k+1:n) (MATLAB's q-by-n R).
        failed = k + 1;
        rows = k;
        for (Index j = k; j < n; ++j) {
          if (j > k) {
            reach(j, k);
            solve();
          }
          for (Index i : pattern) {
            rowIdx.push_back(i);
            vals.push_back(x[size_t(i)]);
          }
          for (Index i : pattern) x[size_t(i)] = T(0);
          x[size_t(j)] = T(0);
          colPtr.push_back(Index(rowIdx.size()));
        }
        return;
      }
      diag[size_t(k)] = T(std::sqrt(d));
      for (Index i : pattern) {
        rowIdx.push_back(i);
        vals.push_back(x[size_t(i)]);
        x[size_t(i)] = T(0);
      }
      rowIdx.push_back(k);
      vals.push_back(diag[size_t(k)]);
      x[size_t(k)] = T(0);
      colPtr.push_back(Index(rowIdx.size()));
    }
  }

  Storage result(Index cols) const {
    Storage R(rows, cols);
    R.resizeNonZeros(Index(vals.size()));
    std::copy(colPtr.begin(), colPtr.end(), R.outerIndexPtr());
    std::copy(rowIdx.begin(), rowIdx.end(), R.innerIndexPtr());
    std::copy(vals.begin(), vals.end(), R.valuePtr());
    return R;
  }
};

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_SparseChol_H
