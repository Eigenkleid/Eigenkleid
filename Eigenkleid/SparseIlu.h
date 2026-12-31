// Eigenkleid: incomplete LU factorizations of sparse matrices (nofill, crout, ilutp) for ilu.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_SparseIlu_H
#define Eigenkleid_SparseIlu_H

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <vector>

namespace Eigenkleid {
namespace internal {

struct IluOptions {
  enum Type { NoFill, Crout, IluTP };
  enum Milu { Off, Row, Col };
  Type type = NoFill;
  Milu milu = Off;
  double droptol = 0;
  double thresh = 1;
  bool udiag = false;
};

// Row-wise incomplete Gaussian elimination M*Q ~ Lr*Ur, with MILU row-sum compensation and column pivoting.
// Ref: Saad, Iterative Methods for Sparse Linear Systems, 2nd ed. (2003), Alg. 10.4 (ILU(0)) and 10.6 (ILUT);
// the row (IKJ) form gives the same factors as the Crout form: Li, Saad & Chow, SIAM J. Sci. Comput. 25 (2003).
// https://doi.org/10.1137/1.9780898718003 https://doi.org/10.1137/s1064827502405094
template <typename T>
struct IluRows {
  using Index = Eigen::Index;
  using RowMat = Eigen::SparseMatrix<T, Eigen::RowMajor, Index>;
  struct Row {
    std::vector<Index> cols;  // original column indices
    std::vector<T> vals;
  };
  std::vector<Row> lower;  // multipliers w(k) before scaling, by pivot row k
  std::vector<Row> upper;  // strictly upper part, unscaled, by original column
  std::vector<T> pivot;
  std::vector<Index> q, qinv;  // position -> column, column -> position

  // tau(i, c): the drop threshold of entry c of row i, before multiplication by droptol.
  // Returns 0 on success, or the 1-based row of a zero pivot.
  Index factor(const RowMat& M, const IluOptions& o, const std::function<double(Index, Index)>& tau) {
    const Index n = M.rows();
    lower.assign(size_t(n), Row());
    upper.assign(size_t(n), Row());
    pivot.assign(size_t(n), T(0));
    q.resize(size_t(n));
    qinv.resize(size_t(n));
    for (Index c = 0; c < n; ++c) q[size_t(c)] = qinv[size_t(c)] = c;
    std::vector<T> w(size_t(n), T(0));
    std::vector<char> used(size_t(n), 0), inPattern(size_t(n), 0);
    std::vector<Index> nz;
    const bool nofill = o.type == IluOptions::NoFill, pivoting = o.type == IluOptions::IluTP && o.thresh > 0;
    const bool compensate = o.milu != IluOptions::Off, delayed = o.type == IluOptions::IluTP;
    for (Index i = 0; i < n; ++i) {
      nz.clear();
      using Pair = std::pair<Index, Index>;  // (position, column)
      std::priority_queue<Pair, std::vector<Pair>, std::greater<Pair>> heap;
      for (typename RowMat::InnerIterator it(M, i); it; ++it) {
        Index c = it.col();
        w[size_t(c)] = it.value();
        used[size_t(c)] = 1;
        inPattern[size_t(c)] = 1;
        nz.push_back(c);
        if (qinv[size_t(c)] < i) heap.push({qinv[size_t(c)], c});
      }
      Index diagCol = q[size_t(i)];
      if (!used[size_t(diagCol)]) {
        used[size_t(diagCol)] = 1;
        nz.push_back(diagCol);
      }
      T dropped(0);
      Row& L = lower[size_t(i)];
      while (!heap.empty()) {
        Index k = heap.top().first, c = heap.top().second;
        heap.pop();
        T wk = w[size_t(c)];
        w[size_t(c)] = T(0);
        if (wk == T(0)) continue;
        // ilutp drops the lower part only after the whole row is computed.
        if ((nofill && !inPattern[size_t(c)]) || (!nofill && !delayed && std::abs(wk) < o.droptol * tau(i, c))) {
          dropped += wk;
          continue;
        }
        L.cols.push_back(c);
        L.vals.push_back(wk);
        T f = wk / pivot[size_t(k)];
        const Row& U = upper[size_t(k)];
        for (size_t e = 0; e < U.cols.size(); ++e) {
          Index cj = U.cols[e];
          if (!used[size_t(cj)]) {
            used[size_t(cj)] = 1;
            nz.push_back(cj);
            w[size_t(cj)] = T(0);
            if (qinv[size_t(cj)] < i) heap.push({qinv[size_t(cj)], cj});
          }
          w[size_t(cj)] -= f * U.vals[e];
        }
      }
      if (delayed) {
        size_t keep = 0;
        for (size_t e = 0; e < L.cols.size(); ++e) {
          if (std::abs(L.vals[e]) < o.droptol * tau(i, L.cols[e])) {
            dropped += L.vals[e];
            continue;
          }
          L.cols[keep] = L.cols[e];
          L.vals[keep++] = L.vals[e];
        }
        L.cols.resize(keep);
        L.vals.resize(keep);
      }
      if (pivoting) {
        Index best = diagCol;
        double bestAbs = std::abs(w[size_t(diagCol)]);
        for (Index c : nz)
          if (qinv[size_t(c)] >= i && std::abs(w[size_t(c)]) > bestAbs) {
            best = c;
            bestAbs = std::abs(w[size_t(c)]);
          }
        if (best != diagCol && std::abs(w[size_t(diagCol)]) < o.thresh * bestAbs) {
          Index pb = qinv[size_t(best)];
          std::swap(q[size_t(i)], q[size_t(pb)]);
          qinv[size_t(best)] = i;
          qinv[size_t(diagCol)] = pb;
          diagCol = best;
        }
      }
      Row& U = upper[size_t(i)];
      for (Index c : nz) {
        if (c == diagCol || qinv[size_t(c)] < i) continue;
        T v = w[size_t(c)];
        if (v == T(0)) continue;
        if ((nofill && !inPattern[size_t(c)]) || (!nofill && std::abs(v) < o.droptol * tau(i, c))) {
          dropped += v;
          continue;
        }
        U.cols.push_back(c);
        U.vals.push_back(v);
      }
      T d = w[size_t(diagCol)] + (compensate ? dropped : T(0));
      if (nofill && !inPattern[size_t(diagCol)]) d = T(0);
      if (d == T(0) && o.udiag) d = T(o.droptol * tau(i, diagCol));
      for (Index c : nz) {
        w[size_t(c)] = T(0);
        used[size_t(c)] = 0;
        inPattern[size_t(c)] = 0;
      }
      if (d == T(0)) return i + 1;
      pivot[size_t(i)] = d;
    }
    return 0;
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_SparseIlu_H
