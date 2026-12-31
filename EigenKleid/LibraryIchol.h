// EigenKleid: incomplete Cholesky factorization of sparse matrices, with no fill or with a drop tolerance.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryIchol_H
#define EigenKleid_LibraryIchol_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace EigenKleid {
namespace internal {

struct IcholOptions {
  bool threshold = false, modified = false, upper = false;
  double droptol = 0, diagcomp = 0;
};

// The factor L with L L^H ~ A, column by column from the lower triangle of A. Each finished column waits in the list of
// the row of its next entry. The modified form adds what it drops to the diagonal, so that the row sums stay.
// Ref: Meijerink & van der Vorst, Math. Comput. 31 (1977) 148. https://doi.org/10.1090/S0025-5718-1977-0438681-4
// Gustafsson, BIT 18 (1978) 142. https://doi.org/10.1007/BF01931691
// Lin & More, SIAM J. Sci. Comput. 21 (1999) 24. https://doi.org/10.1137/S1064827597327334
template <typename T>
struct Ichol {
  using Index = typename SparseStorage<T>::StorageIndex;
  enum Status { Ok, ZeroPivot, NegativePivot, ComplexPivot };

  static Status factor(const SparseStorage<T>& A, const IcholOptions& o, SparseStorage<T>& L) {
    const Eigen::Index n = A.cols();
    std::vector<Index> start{0}, rows;
    std::vector<T> values;
    std::vector<Eigen::Index> head(size_t(n), -1), next(size_t(n), -1), at(size_t(n), 0), mark(size_t(n), -1), pattern;
    std::vector<T> w(size_t(n), T(0));
    std::vector<double> extra(size_t(n), 0.0);  // moved to the diagonal by the modified form
    for (Eigen::Index k = 0; k < n; ++k) {
      pattern.clear();
      T pivot = T(0);
      double norm = 0;
      for (typename SparseStorage<T>::InnerIterator it(A, k); it; ++it) {
        const Eigen::Index i = it.row();
        if (i < k) continue;
        norm += std::abs(it.value());
        if (i == k) {
          pivot = it.value() * (1 + o.diagcomp);
        } else {
          w[size_t(i)] = it.value();
          mark[size_t(i)] = k;
          pattern.push_back(i);
        }
      }
      pivot += extra[size_t(k)];
      for (Eigen::Index j = head[size_t(k)], after; j >= 0; j = after) {
        after = next[size_t(j)];
        const Eigen::Index first = at[size_t(j)], end = start[size_t(j + 1)];
        const T c = Eigen::numext::conj(values[size_t(first)]);
        pivot -= values[size_t(first)] * c;
        for (Eigen::Index q = first + 1; q < end; ++q) {
          const size_t i = size_t(rows[size_t(q)]);
          const T u = values[size_t(q)] * c;
          if (mark[i] == k) {
            w[i] -= u;
          } else if (o.threshold) {
            w[i] = -u;
            mark[i] = k;
            pattern.push_back(Eigen::Index(i));
          } else if (o.modified) {
            pivot -= std::real(u);
            extra[i] -= std::real(u);
          }
        }
        if (first + 1 < end) wait(j, first + 1, rows, head, next, at);
      }
      if (o.threshold) {
        size_t kept = 0;
        for (Eigen::Index i : pattern) {
          const T v = w[size_t(i)];
          if (std::abs(v) >= o.droptol * norm && v != T(0)) {
            pattern[kept++] = i;
          } else if (o.modified) {
            pivot += std::real(v);
            extra[size_t(i)] += std::real(v);
          }
        }
        pattern.resize(kept);
      }
      if (std::imag(pivot) != 0) return ComplexPivot;
      const double d = std::real(pivot);
      if (d == 0) return ZeroPivot;
      if (!(d > 0)) return NegativePivot;
      const double root = std::sqrt(d);
      std::sort(pattern.begin(), pattern.end());
      const Eigen::Index begin = Eigen::Index(rows.size());
      rows.push_back(Index(k));
      values.push_back(T(root));
      for (Eigen::Index i : pattern) {
        rows.push_back(Index(i));
        values.push_back(w[size_t(i)] / root);
      }
      start.push_back(Index(rows.size()));
      if (!pattern.empty()) wait(k, begin + 1, rows, head, next, at);
    }
    L = Eigen::Map<const SparseStorage<T>>(n, n, Eigen::Index(rows.size()), start.data(), rows.data(), values.data());
    return Ok;
  }

 private:
  // Column j continues when the row of its entry q becomes the pivot.
  static void wait(Eigen::Index j, Eigen::Index q, const std::vector<Index>& rows, std::vector<Eigen::Index>& head,
                   std::vector<Eigen::Index>& next, std::vector<Eigen::Index>& at) {
    const size_t i = size_t(rows[size_t(q)]);
    at[size_t(j)] = q;
    next[size_t(j)] = head[i];
    head[i] = j;
  }
};

// The sparse array with elements of type F as one of type T. A function of its own, because GCC 11 takes the wrong
// branch for a complex T when this is a generic lambda inside of another one.
template <typename T, typename F>
SparseStorage<T> sparseAs(const Array& A) {
  if constexpr (is_complex<F>::value && !is_complex<T>::value)
    return {};
  else
    return A.sparseData<F>().template cast<T>();
}

template <typename Config>
void Lib<Config>::registerIchol(In& in) {
  in.addFunction(
      "ichol",
      [](In&, Values& a, int) {
        nargs(a, 1, 2);
        const Array& A = a[0];
        if (!A.isSparse() || A.rows() != A.cols() || A.ndims() != 2)
          raise("ichol: A must be a sparse square matrix", "EigenKleid:ichol:notSparseSquare");
        IcholOptions o;
        if (a.size() > 1 && !(a[1].isEmpty() && !a[1].is(ClassId::Struct))) {
          if (!a[1].is(ClassId::Struct) || a[1].numel() != 1)
            raise("ichol: the options must be a scalar struct", "EigenKleid:ichol:badOptions");
          const StructData& sd = a[1].structData();
          for (size_t f = 0; f < sd.fields.size(); ++f) {
            const std::string name = lower(sd.fields[f]);
            const Array& v = sd.values[f];
            auto choice = [&](const char* first, const char* second) {  // whether the second word is given
              const std::string s = isText(v) ? lower(v.text()) : "";
              if (s != first && s != second)
                raise("ichol: " + name + " must be '" + first + "' or '" + second + "'", "EigenKleid:ichol:badOptions");
              return s == second;
            };
            auto number = [&] {
              if (!isNumericClass(v.classId()) || v.numel() != 1 || v.isComplex() || !(v.elementAs<double>(0) >= 0))
                raise("ichol: " + name + " must be a real scalar that is not negative", "EigenKleid:ichol:badOptions");
              return v.elementAs<double>(0);
            };
            if (name == "type")
              o.threshold = choice("nofill", "ict");
            else if (name == "michol")
              o.modified = choice("off", "on");
            else if (name == "shape")
              o.upper = choice("lower", "upper");
            else if (name == "droptol")
              o.droptol = number();
            else if (name == "diagcomp")
              o.diagcomp = number();
          }
        }
        auto run = [&](auto tag) {
          using T = decltype(tag);
          SparseStorage<T> S = A.visitSparse([&](auto from) { return sparseAs<T, decltype(from)>(A); });
          SparseStorage<T> L;
          if (o.upper) S = SparseStorage<T>(S.adjoint());
          const auto status = Ichol<T>::factor(S, o, L);
          if (status == Ichol<T>::ZeroPivot) raise("ichol: a pivot is zero", "EigenKleid:ichol:zeroPivot");
          if (status == Ichol<T>::NegativePivot)
            raise("ichol: a pivot is negative; the option diagcomp can help", "EigenKleid:ichol:negativePivot");
          if (status == Ichol<T>::ComplexPivot) raise("ichol: a pivot is not real", "EigenKleid:ichol:complexPivot");
          if (o.upper) L = SparseStorage<T>(L.adjoint());
          return one(Array::sparse(ClassId::Double, std::move(L)));
        };
        if constexpr (Config::complex)
          if (A.isComplex()) return run(std::complex<double>());
        return run(double());
      },
      true);
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryIchol_H
