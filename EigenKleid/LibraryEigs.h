// EigenKleid: eigs, a few eigenvalues of a large or sparse matrix or of an operator, by the Krylov-Schur method.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryEigs_H
#define EigenKleid_LibraryEigs_H

#include <Eigen/Cholesky>
#include <Eigen/Eigenvalues>
#include <Eigen/SparseCholesky>
#include <random>

#include "Random.h"

namespace EigenKleid {
namespace internal {

enum class EigsWhich {
  LargestAbs,
  SmallestAbs,
  LargestReal,
  SmallestReal,
  BothEndsReal,
  LargestImag,
  SmallestImag,
  BothEndsImag,
  Sigma
};

// Indices of v, most wanted first. Both-ends criteria alternate between the high and the low end.
inline std::vector<Eigen::Index> eigsWanted(const std::vector<std::complex<double>>& v, EigsWhich w,
                                            std::complex<double> sigma) {
  using Index = Eigen::Index;
  std::vector<Index> idx(v.size());
  for (size_t i = 0; i < v.size(); ++i) idx[i] = Index(i);
  auto key = [&](Index i) -> double {
    const std::complex<double>& x = v[size_t(i)];
    switch (w) {
      case EigsWhich::LargestAbs:
        return -std::abs(x);
      case EigsWhich::SmallestAbs:
        return std::abs(x);
      case EigsWhich::LargestReal:
        return -x.real();
      case EigsWhich::SmallestReal:
      case EigsWhich::BothEndsReal:
        return x.real();
      case EigsWhich::LargestImag:
        return -x.imag();
      case EigsWhich::SmallestImag:
      case EigsWhich::BothEndsImag:
        return x.imag();
      case EigsWhich::Sigma:
        return std::abs(x - sigma);
    }
    return 0;
  };
  std::stable_sort(idx.begin(), idx.end(), [&](Index a, Index b) {
    double ka = key(a), kb = key(b);
    if (std::isnan(ka)) return false;
    if (std::isnan(kb)) return true;
    return ka < kb;
  });
  if (w == EigsWhich::BothEndsReal || w == EigsWhich::BothEndsImag) {
    std::vector<Index> alt;
    size_t lo = 0, hi = idx.size();
    for (bool top = true; lo < hi; top = !top) alt.push_back(top ? idx[--hi] : idx[lo++]);
    idx = alt;
  }
  return idx;
}

// The output order of the selected eigenvalues.
inline void eigsSortOutput(std::vector<Eigen::Index>& sel, const std::vector<std::complex<double>>& v, EigsWhich w,
                           std::complex<double> sigma) {
  EigsWhich o = w == EigsWhich::BothEndsReal   ? EigsWhich::SmallestReal
                : w == EigsWhich::BothEndsImag ? EigsWhich::SmallestImag
                                               : w;
  std::vector<std::complex<double>> sub;
  for (Eigen::Index i : sel) sub.push_back(v[size_t(i)]);
  std::vector<Eigen::Index> ord = eigsWanted(sub, o, sigma), out;
  for (Eigen::Index j : ord) out.push_back(sel[size_t(j)]);
  sel = out;
}

// Krylov-Schur iteration for the k wanted eigenvalues of op; S is complex unless op is Hermitian.
// Ref: Stewart, SIAM J. Matrix Anal. Appl. 23 (2001); Hermitian case: thick-restart Lanczos, Wu & Simon,
// SIAM J. Matrix Anal. Appl. 22 (2000). Schur reordering by Givens swaps: Bai & Demmel, Linear Algebra Appl. 186
// (1993).
// https://doi.org/10.1137/s0895479800371529 https://doi.org/10.1137/s0895479898334605
// https://doi.org/10.1016/0024-3795(93)90286-w
template <typename S>
struct KrylovSchur {
  using Index = Eigen::Index;
  using Vec = Eigen::Matrix<S, Eigen::Dynamic, 1>;
  using Mat = Eigen::Matrix<S, Eigen::Dynamic, Eigen::Dynamic>;
  using Cx = std::complex<double>;
  using Op = std::function<void(const Vec&, Vec&)>;

  Op op;
  Index n = 0, k = 0, m = 0, maxit = 300;
  double tol = 1e-14;
  bool hermitian = true;
  std::function<std::vector<Index>(const std::vector<Cx>&)> wanted;

  std::vector<Cx> values;
  Mat vectors;
  std::vector<bool> converged;

  static Vec randomVector(Index n, unsigned seed) {
    std::mt19937_64 gen(seed);
    Vec v(n);
    for (Index i = 0; i < n; ++i) v(i) = S(2 * rnd::uniform(gen) - 1);
    return v;
  }

  // Swaps the adjacent diagonal entries j, j+1 of the upper triangular T and updates Q (LAPACK ztrexc).
  static void swapSchur(Mat& T, Mat& Q, Index j) {
    if constexpr (is_complex<S>::value) {
      const Index mm = T.rows();
      S t11 = T(j, j), t22 = T(j + 1, j + 1), f = T(j, j + 1), g = t22 - t11;
      double cs;
      S sn;
      if (g == S(0)) {
        cs = 1;
        sn = S(0);
      } else if (f == S(0)) {
        cs = 0;
        sn = std::conj(g) / std::abs(g);
      } else {
        double f1 = std::abs(f), g1 = std::abs(g), d = std::hypot(f1, g1);
        cs = f1 / d;
        sn = (f / f1) * std::conj(g) / d;
      }
      for (Index c = j + 2; c < mm; ++c) {
        S x = T(j, c), y = T(j + 1, c);
        T(j, c) = cs * x + sn * y;
        T(j + 1, c) = cs * y - std::conj(sn) * x;
      }
      S snc = std::conj(sn);
      for (Index r = 0; r < j; ++r) {
        S x = T(r, j), y = T(r, j + 1);
        T(r, j) = cs * x + snc * y;
        T(r, j + 1) = cs * y - sn * x;
      }
      T(j, j) = t22;
      T(j + 1, j + 1) = t11;
      for (Index r = 0; r < Q.rows(); ++r) {
        S x = Q(r, j), y = Q(r, j + 1);
        Q(r, j) = cs * x + snc * y;
        Q(r, j + 1) = cs * y - sn * x;
      }
    }
  }

  // Eigenvectors of the leading k x k block of the upper triangular T, columns of unit norm.
  static Mat triangularEigenvectors(const Mat& T, Index k) {
    Mat Y = Mat::Zero(k, k);
    const double small = std::numeric_limits<double>::epsilon() * std::max(1.0, T.topLeftCorner(k, k).norm());
    for (Index i = 0; i < k; ++i) {
      Y(i, i) = S(1);
      for (Index r = i - 1; r >= 0; --r) {
        S s(0);
        for (Index c = r + 1; c <= i; ++c) s += T(r, c) * Y(c, i);
        S den = T(r, r) - T(i, i);
        if (std::abs(den) < small) den = S(small);
        Y(r, i) = -s / den;
      }
      Y.col(i).normalize();
    }
    return Y;
  }

  // Schur form H = Q T Q' with the wanted Ritz values first.
  void schur(const Mat& Htop, Mat& T, Mat& Q) {
    std::vector<Cx> theta(static_cast<size_t>(m));
    if (hermitian) {
      Eigen::SelfAdjointEigenSolver<Mat> es((Htop + Htop.adjoint()) / 2);
      requireEigen(es, "eigs");
      for (Index i = 0; i < m; ++i) theta[size_t(i)] = Cx(es.eigenvalues()(i));
      std::vector<Index> ord = wanted(theta);
      Q.resize(m, m);
      T = Mat::Zero(m, m);
      for (Index i = 0; i < m; ++i) {
        Q.col(i) = es.eigenvectors().col(ord[size_t(i)]);
        T(i, i) = S(es.eigenvalues()(ord[size_t(i)]));
      }
      return;
    }
    if constexpr (is_complex<S>::value) {
      Eigen::ComplexSchur<Mat> cs(Htop);
      requireEigen(cs, "eigs");
      T = cs.matrixT();
      Q = cs.matrixU();
      for (Index i = 0; i < m; ++i) theta[size_t(i)] = Cx(T(i, i));
      std::vector<Index> ord = wanted(theta);
      // cur[p] is the original index of the value now at position p.
      std::vector<Index> cur(static_cast<size_t>(m));
      for (Index i = 0; i < m; ++i) cur[size_t(i)] = i;
      for (Index p = 0; p < m - 1; ++p) {
        Index j = Index(std::find(cur.begin(), cur.end(), ord[size_t(p)]) - cur.begin());
        for (; j > p; --j) {
          swapSchur(T, Q, j - 1);
          std::swap(cur[size_t(j - 1)], cur[size_t(j)]);
        }
      }
      for (Index r = 1; r < m; ++r) T.row(r).head(r).setZero();
    }
  }

  // Runs the iteration from v0; returns the number of converged wanted values.
  Index run(Vec v0) {
    const double eps = std::numeric_limits<double>::epsilon(), eps23 = std::pow(eps, 2.0 / 3.0);
    Mat V(n, m + 1), H = Mat::Zero(m + 1, m), T, Q;
    V.col(0) = v0 / v0.norm();
    Index j = 0, nconv = 0;
    unsigned seed = 1;
    Vec w(n);
    for (Index iter = 0; iter < maxit; ++iter) {
      for (Index c = j; c < m; ++c) {
        pollInterrupt();
        op(V.col(c), w);
        Vec h = V.leftCols(c + 1).adjoint() * w;
        w -= V.leftCols(c + 1) * h;
        Vec h2 = V.leftCols(c + 1).adjoint() * w;
        w -= V.leftCols(c + 1) * h2;
        h += h2;
        H.col(c).head(c + 1) += h;
        double beta = w.norm();
        if (!(beta > 2 * eps * h.norm()) || !std::isfinite(beta)) {
          // Invariant subspace: continue with a random vector orthogonal to the basis.
          Vec r = randomVector(n, ++seed);
          for (int pass = 0; pass < 2; ++pass) r -= V.leftCols(c + 1) * (V.leftCols(c + 1).adjoint() * r);
          V.col(c + 1) = r / r.norm();
          H(c + 1, c) = S(0);
        } else {
          V.col(c + 1) = w / beta;
          H(c + 1, c) = S(beta);
        }
      }
      schur(H.topRows(m), T, Q);
      Eigen::Matrix<S, 1, Eigen::Dynamic> b = H.row(m) * Q;
      Mat Y = hermitian ? Mat(Mat::Identity(k, k)) : triangularEigenvectors(T, k);
      // Residuals relative to the norm estimate max |theta|: a backward-stable test.
      double normEst = eps23;
      for (Index i = 0; i < m; ++i) normEst = std::max(normEst, std::abs(T(i, i)));
      nconv = 0;
      converged.assign(size_t(k), false);
      for (Index i = 0; i < k; ++i) {
        double res = std::abs((b.head(k) * Y.col(i)).value());
        if (res <= tol * normEst) {
          converged[size_t(i)] = true;
          ++nconv;
        }
      }
      if (nconv == k || iter + 1 == maxit) {
        values.resize(size_t(k));
        for (Index i = 0; i < k; ++i) values[size_t(i)] = Cx(T(i, i));
        vectors = V.leftCols(m) * (Q.leftCols(k) * Y);
        for (Index i = 0; i < k; ++i) vectors.col(i).normalize();
        break;
      }
      // Restart size as in ARPACK (Lehoucq, Sorensen & Yang, ARPACK Users' Guide, SIAM 1998, dsaup2).
      Index keep = k + std::min(nconv, (m - k) / 2);
      if (k == 1) keep = m >= 6 ? m / 2 : std::min<Index>(2, m - 1);
      keep = std::min(keep, m - 1);
      Mat Vk = V.leftCols(m) * Q.leftCols(keep);
      V.col(keep) = V.col(m);
      V.leftCols(keep) = Vk;
      H.setZero();
      H.topLeftCorner(keep, keep) = T.topLeftCorner(keep, keep);
      H.row(keep).head(keep) = b.head(keep);
      j = keep;
    }
    return nconv;
  }
};

template <typename Config>
struct Eigs {
  using In = Interpreter<Config>;
  using Values = std::vector<Array>;
  using O = Ops<Config>;
  using Sp = SparseOps<Config>;
  using Index = Eigen::Index;
  using Cx = std::complex<double>;

  struct Problem {
    Array A, B;
    bool isFun = false, hasB = false, issym = false;
    Index n = 0, k = 6, p = 0, maxit = 300;
    EigsWhich which = EigsWhich::LargestAbs;
    Cx sigma = 0;
    double tol = 1e-14;
    Array v0;
    int failure = 0;  // 0 replacenan, 1 keep, 2 drop
  };

  static std::string lower(std::string t) {
    for (char& ch : t) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return t;
  }
  static bool isText(const Array& a) {
    return (a.is(ClassId::Char) && a.rows() <= 1) || (a.is(ClassId::String) && a.numel() == 1);
  }
  static bool sigmaName(const std::string& s, EigsWhich& w) {
    static const std::pair<const char*, EigsWhich> names[] = {{"largestabs", EigsWhich::LargestAbs},
                                                              {"lm", EigsWhich::LargestAbs},
                                                              {"smallestabs", EigsWhich::SmallestAbs},
                                                              {"sm", EigsWhich::SmallestAbs},
                                                              {"largestreal", EigsWhich::LargestReal},
                                                              {"lr", EigsWhich::LargestReal},
                                                              {"la", EigsWhich::LargestReal},
                                                              {"smallestreal", EigsWhich::SmallestReal},
                                                              {"sr", EigsWhich::SmallestReal},
                                                              {"sa", EigsWhich::SmallestReal},
                                                              {"bothendsreal", EigsWhich::BothEndsReal},
                                                              {"be", EigsWhich::BothEndsReal},
                                                              {"largestimag", EigsWhich::LargestImag},
                                                              {"li", EigsWhich::LargestImag},
                                                              {"smallestimag", EigsWhich::SmallestImag},
                                                              {"si", EigsWhich::SmallestImag},
                                                              {"bothendsimag", EigsWhich::BothEndsImag}};
    for (const auto& p : names)
      if (s == p.first) {
        w = p.second;
        return true;
      }
    return false;
  }
  [[noreturn]] static void fail(const std::string& msg, const char* id) {
    raise("eigs: " + msg, std::string("EigenKleid:eigs:") + id);
  }

  static double realScalar(const Array& v, const char* what) {
    if (!isNumericClass(v.classId()) && !v.is(ClassId::Logical))
      fail(std::string(what) + " must be a real scalar", "badOption");
    if (v.numel() != 1 || v.isComplex()) fail(std::string(what) + " must be a real scalar", "badOption");
    return v.elementAs<double>(0);
  }
  static Index countOption(const Array& v, const char* what, Index lo) {
    double d = realScalar(v, what);
    if (!(d >= double(lo)) || d != std::floor(d))
      fail(std::string(what) + " must be an integer of at least " + std::to_string(lo), "badOption");
    return Index(std::min(d, 9e15));
  }
  // One option; false for an unknown name.
  static bool option(Problem& pr, const std::string& rawName, const Array& v) {
    std::string name = lower(rawName);
    if (name == "tolerance" || name == "tol") {
      pr.tol = realScalar(v, "Tolerance");
      if (!(pr.tol > 0)) fail("Tolerance must be positive", "badOption");
    } else if (name == "maxiterations" || name == "maxit") {
      pr.maxit = countOption(v, "MaxIterations", 1);
    } else if (name == "subspacedimension" || name == "p") {
      pr.p = countOption(v, "SubspaceDimension", 1);
    } else if (name == "startvector" || name == "v0") {
      pr.v0 = v;
    } else if (name == "isfunctionsymmetric" || name == "issym") {
      pr.issym = realScalar(v, "IsFunctionSymmetric") != 0;
    } else if (name == "failuretreatment") {
      if (!isText(v)) fail("FailureTreatment must be 'replacenan', 'keep' or 'drop'", "badOption");
      std::string t = lower(v.text());
      if (t == "replacenan")
        pr.failure = 0;
      else if (t == "keep")
        pr.failure = 1;
      else if (t == "drop")
        pr.failure = 2;
      else
        fail("FailureTreatment must be 'replacenan', 'keep' or 'drop'", "badOption");
    } else if (name == "cholb" || name == "permb") {
      if (!v.isEmpty() && realScalar(v, rawName.c_str()) != 0) fail(rawName + " is not supported", "badOption");
    } else if (name == "display" || name == "disp" || name == "issymmetricdefinite" || name == "spdb" ||
               name == "isreal") {
    } else {
      return false;
    }
    return true;
  }

  static Problem parse(Values& a) {
    Problem pr;
    if (a.empty()) raise("Not enough input arguments", "EigenKleid:minrhs");
    size_t i = 0;
    const Array& A = a[0];
    pr.isFun = A.is(ClassId::FunctionHandle) || (isText(A) && !A.isEmpty());
    if (pr.isFun) {
      if (a.size() < 2) fail("a function handle needs the size n as the second argument", "missingSize");
      pr.n = Lib<Config>::count(a[1], "n");
      pr.A = A;
      i = 2;
    } else {
      if (!isArithmeticClass(A.classId()) || A.is(ClassId::Char) || A.ndims() != 2 || A.rows() != A.cols())
        fail("A must be a square numeric matrix or a function handle", "badMatrix");
      pr.A = A;
      pr.n = A.rows();
      i = 1;
    }
    auto numeric = [](const Array& v) { return isArithmeticClass(v.classId()) && !v.is(ClassId::Char); };
    if (i < a.size() && numeric(a[i]) &&
        (a[i].isSparse() || a[i].numel() > 1 ||
         (pr.n == 1 && a[i].numel() == 1 && i + 1 < a.size() && numeric(a[i + 1])))) {
      pr.B = a[i];
      if (pr.B.ndims() != 2 || pr.B.rows() != pr.n || pr.B.cols() != pr.n)
        fail("B must be a square matrix of the size of A", "badB");
      pr.hasB = true;
      ++i;
    } else if (i + 1 < a.size() && numeric(a[i]) && a[i].isEmpty() && numeric(a[i + 1])) {
      ++i;
    }
    pr.k = std::min<Index>(pr.n, 6);
    if (i < a.size() && numeric(a[i])) {
      if (!a[i].isEmpty()) pr.k = Lib<Config>::count(a[i], "k");
      ++i;
    }
    if (pr.k > pr.n) fail("k must not be larger than the size of A", "kTooLarge");
    if (i < a.size()) {
      const Array& s = a[i];
      if (isText(s)) {
        if (sigmaName(lower(s.text()), pr.which))
          ++i;
        else if (!option(pr, s.text(), i + 1 < a.size() ? a[i + 1] : Array()))
          fail("unknown value '" + s.text() + "' for sigma", "badSigma");
        else if (i + 1 >= a.size())
          fail("an option name needs a value", "badOption");
        else
          i += 2;
      } else if (numeric(s)) {
        if (!s.isEmpty()) {
          if (s.numel() != 1) fail("sigma must be a scalar or a name", "badSigma");
          pr.which = EigsWhich::Sigma;
          pr.sigma = s.isComplex() ? s.elementAs<Cx>(0) : Cx(s.elementAs<double>(0));
          if (!std::isfinite(std::abs(pr.sigma))) fail("sigma must be finite", "badSigma");
        }
        ++i;
      }
    }
    if (i < a.size() && a[i].is(ClassId::Struct)) {
      if (a[i].numel() != 1) fail("options must be a scalar struct", "badOption");
      const StructData& sd = a[i].structData();
      for (size_t f = 0; f < sd.fields.size(); ++f) option(pr, sd.fields[f], sd.values[f]);
      ++i;
    }
    for (; i < a.size(); i += 2) {
      if (!isText(a[i])) fail("options must be given as a struct or as name-value pairs", "badOption");
      if (i + 1 >= a.size()) fail("an option name needs a value", "badOption");
      if (!option(pr, a[i].text(), a[i + 1])) fail("unknown option '" + a[i].text() + "'", "badOption");
    }
    if (pr.which == EigsWhich::SmallestAbs) pr.sigma = 0;
    return pr;
  }

  static bool hermitianMatrix(const Array& a) {
    if constexpr (Config::sparse) {
      if (a.isSparse()) {
        if (a.isComplex()) {
          if constexpr (Config::complex) {
            SparseStorage<Cx> s = Sp::template storageAs<Cx>(a);
            SparseStorage<Cx> d = s - SparseStorage<Cx>(s.adjoint());
            return d.norm() == 0;
          }
          return false;
        }
        SparseStorage<double> s = Sp::template storageAs<double>(a);
        SparseStorage<double> d = s - SparseStorage<double>(s.transpose());
        return d.norm() == 0;
      }
    }
    if constexpr (Config::complex)
      if (a.isComplex()) {
        Mat<Cx> m = IterativeSystem<Config, Cx>::toVec(a).reshaped(a.rows(), a.cols());
        return m == m.adjoint();
      }
    Mat<double> m = IterativeSystem<Config, double>::toVec(a).reshaped(a.rows(), a.cols());
    return m == m.transpose();
  }

  template <typename S>
  static Values solve(In& in, const Problem& pr, int nargout, bool hermitian, bool realProblem) {
    using Vec = Eigen::Matrix<S, Eigen::Dynamic, 1>;
    using M = Mat<S>;
    using Sys = IterativeSystem<Config, S>;
    using Sparse = SparseStorage<S>;
    const Index n = pr.n, k = pr.k;
    const bool shift = pr.which == EigsWhich::SmallestAbs || pr.which == EigsWhich::Sigma;
    const S sigma = [&] {
      if constexpr (is_complex<S>::value)
        return S(pr.sigma);
      else
        return S(pr.sigma.real());
    }();
    auto isSparse = [](const Array& x) {
      if constexpr (Config::sparse) return x.isSparse();
      return false;
    };
    auto sparseOf = [&](const Array& x) -> Sparse {
      if constexpr (Config::sparse)
        if (x.isSparse()) return Sp::template storageAs<S>(x);
      return Sys::toVec(x).reshaped(x.rows(), x.cols()).sparseView();
    };
    auto denseOf = [&](const Array& x) -> M {
      if constexpr (Config::sparse)
        if (x.isSparse()) return M(Sp::template storageAs<S>(x));
      return Sys::toVec(x).reshaped(x.rows(), x.cols());
    };
    // A*x, or the solution of (A - sigma*B) y = x.
    std::function<void(const Vec&, Vec&)> inner;
    const bool sparseA = !pr.isFun && isSparse(pr.A), sparseB = pr.hasB && isSparse(pr.B);
    auto callFun = [&in, &pr, n](const Vec& x, Vec& y) {
      if (!Sys::fromCall(in.callValue(pr.A, {Sys::toArray(x)}, 1).at(0), n, "eigs", y))
        fail("the function returned values that are not finite", "nonFinite");
    };
    if (pr.isFun) {
      inner = callFun;
    } else if (!shift) {
      if (sparseA) {
        auto s = std::make_shared<Sparse>(sparseOf(pr.A));
        inner = [s](const Vec& x, Vec& y) { y = (*s) * x; };
      } else {
        auto d = std::make_shared<M>(denseOf(pr.A));
        inner = [d](const Vec& x, Vec& y) { y.noalias() = (*d) * x; };
      }
    } else if (sparseA && (!pr.hasB || sparseB)) {
      Sparse K = sparseOf(pr.A);
      if (pr.hasB)
        K -= sigma * sparseOf(pr.B);
      else if (sigma != S(0)) {
        Sparse I(n, n);
        I.setIdentity();
        K -= sigma * I;
      }
      K.makeCompressed();
      auto lu = std::make_shared<Eigen::SparseLU<Sparse, Eigen::COLAMDOrdering<Index>>>();
      lu->compute(K);
      if (lu->info() != Eigen::Success) fail("the shifted matrix A - sigma*B is singular", "singularShift");
      inner = [lu](const Vec& x, Vec& y) { y = lu->solve(x); };
    } else {
      M K = denseOf(pr.A);
      if (pr.hasB)
        K -= sigma * denseOf(pr.B);
      else
        K.diagonal().array() -= sigma;
      auto lu = std::make_shared<Eigen::PartialPivLU<M>>(K);
      if (n > 0 && lu->matrixLU().diagonal().cwiseAbs().minCoeff() == 0)
        fail("the shifted matrix A - sigma*B is singular", "singularShift");
      inner = [lu](const Vec& x, Vec& y) { y = lu->solve(x); };
    }
    // The operator of the standard problem, and the map of its eigenvectors back to the original problem.
    typename KrylovSchur<S>::Op op;
    std::function<void(const Vec&, Vec&)> back = [](const Vec& x, Vec& y) { y = x; };
    bool bNormalized = false;
    if (!pr.hasB) {
      op = inner;
    } else {
      // B = P' L L' P (Cholesky) gives the Hermitian standard form C = L^-1 P A P' L^-H.
      bool chol = hermitian;
      std::function<Vec(const Vec&)> toC, fromC, toCadj, fromCadj;
      if (chol && sparseB) {
        Eigen::SimplicialLLT<Sparse, Eigen::Lower, Eigen::AMDOrdering<Index>> llt(sparseOf(pr.B));
        if (llt.info() == Eigen::Success) {
          auto L = std::make_shared<Sparse>(llt.matrixL());
          auto P =
              std::make_shared<Eigen::PermutationMatrix<Eigen::Dynamic, Eigen::Dynamic, Index>>(llt.permutationP());
          toC = [L, P](const Vec& t) -> Vec { return L->template triangularView<Eigen::Lower>().solve(Vec((*P) * t)); };
          fromC = [L, P](const Vec& x) -> Vec {
            return P->transpose() * Vec(L->adjoint().template triangularView<Eigen::Upper>().solve(x));
          };
          toCadj = [L, P](const Vec& t) -> Vec { return L->adjoint() * Vec((*P) * t); };
          fromCadj = [L, P](const Vec& x) -> Vec { return P->transpose() * Vec((*L) * x); };
        } else {
          chol = false;
        }
      } else if (chol) {
        Eigen::LLT<M> llt(denseOf(pr.B));
        if (llt.info() == Eigen::Success) {
          auto L = std::make_shared<M>(llt.matrixL());
          toC = [L](const Vec& t) -> Vec { return L->template triangularView<Eigen::Lower>().solve(t); };
          fromC = [L](const Vec& x) -> Vec { return L->adjoint().template triangularView<Eigen::Upper>().solve(x); };
          toCadj = [L](const Vec& t) -> Vec { return L->adjoint() * t; };
          fromCadj = [L](const Vec& x) -> Vec { return (*L) * x; };
        } else {
          chol = false;
        }
      }
      if (chol) {
        if (shift)
          op = [inner, toCadj, fromCadj](const Vec& x, Vec& y) {
            Vec t;
            inner(fromCadj(x), t);
            y = toCadj(t);
          };
        else
          op = [inner, toC, fromC](const Vec& x, Vec& y) {
            Vec t;
            inner(fromC(x), t);
            y = toC(t);
          };
        back = [fromC](const Vec& x, Vec& y) { y = fromC(x); };
        bNormalized = true;
      } else {
        if (hermitian) return {};  // the caller retries as a non-Hermitian problem
        if (shift) {
          auto Bm = std::make_shared<Sparse>(sparseOf(pr.B));
          op = [inner, Bm](const Vec& x, Vec& y) { inner(Vec((*Bm) * x), y); };
        } else if (sparseB) {
          Sparse Bs = sparseOf(pr.B);
          Bs.makeCompressed();
          auto lu = std::make_shared<Eigen::SparseLU<Sparse, Eigen::COLAMDOrdering<Index>>>();
          lu->compute(Bs);
          if (lu->info() != Eigen::Success) fail("B is singular", "singularB");
          op = [inner, lu](const Vec& x, Vec& y) {
            Vec t;
            inner(x, t);
            y = lu->solve(t);
          };
        } else {
          auto lu = std::make_shared<Eigen::PartialPivLU<M>>(denseOf(pr.B));
          if (n > 0 && lu->matrixLU().diagonal().cwiseAbs().minCoeff() == 0) fail("B is singular", "singularB");
          op = [inner, lu](const Vec& x, Vec& y) {
            Vec t;
            inner(x, t);
            y = lu->solve(t);
          };
        }
      }
    }
    auto lambdaOf = [&](Cx theta) { return shift ? pr.sigma + 1.0 / theta : theta; };
    const Index p = std::min(n, pr.p > 0 ? std::max(pr.p, k + 1) : std::max<Index>(2 * k, 20));

    std::vector<Cx> lambda;
    M vecs;
    std::vector<bool> conv;
    if (k == 0) {
      vecs = M(n, 0);
    } else if (p >= n) {
      // Small problems: all eigenvalues of the operator as a dense matrix.
      M C(n, n);
      Vec e = Vec::Zero(n), y;
      for (Index c = 0; c < n; ++c) {
        e(c) = S(1);
        op(e, y);
        C.col(c) = y;
        e(c) = S(0);
      }
      std::vector<Cx> all(static_cast<size_t>(n));
      M X;
      if (hermitian) {
        Eigen::SelfAdjointEigenSolver<M> es((C + C.adjoint()) / 2);
        requireEigen(es, "eigs");
        for (Index i = 0; i < n; ++i) all[size_t(i)] = lambdaOf(Cx(es.eigenvalues()(i)));
        X = es.eigenvectors();
      } else {
        if constexpr (is_complex<S>::value) {
          Eigen::ComplexEigenSolver<M> es(C);
          requireEigen(es, "eigs");
          for (Index i = 0; i < n; ++i) all[size_t(i)] = lambdaOf(Cx(es.eigenvalues()(i)));
          X = es.eigenvectors();
        }
      }
      std::vector<Index> ord = eigsWanted(all, pr.which, pr.sigma);
      vecs.resize(n, k);
      for (Index i = 0; i < k; ++i) {
        lambda.push_back(all[size_t(ord[size_t(i)])]);
        vecs.col(i) = X.col(ord[size_t(i)]);
      }
      conv.assign(size_t(k), true);
    } else {
      checkSize({n, p});
      KrylovSchur<S> ks;
      ks.op = op;
      ks.n = n;
      ks.k = k;
      ks.m = p;
      ks.maxit = pr.maxit;
      ks.tol = pr.tol;
      ks.hermitian = hermitian;
      EigsWhich w = shift ? EigsWhich::LargestAbs : pr.which;
      ks.wanted = [w](const std::vector<Cx>& t) { return eigsWanted(t, w, Cx(0)); };
      Vec v0 = pr.v0.isEmpty() ? KrylovSchur<S>::randomVector(n, 0) : Sys::toVec(pr.v0);
      if (v0.size() != n) fail("StartVector must have one element for each row of A", "badStartVector");
      if (!(v0.norm() > 0)) fail("StartVector must not be zero", "badStartVector");
      ks.run(v0);
      for (Index i = 0; i < k; ++i) lambda.push_back(lambdaOf(ks.values[size_t(i)]));
      vecs = ks.vectors;
      conv = ks.converged;
    }
    // Back to the original problem.
    for (Index i = 0; i < vecs.cols(); ++i) {
      Vec y;
      back(vecs.col(i), y);
      if (!bNormalized) y.normalize();
      vecs.col(i) = y;
    }
    // A real problem gives real values for eigenvalues without a significant imaginary part.
    if (realProblem && !hermitian)
      for (size_t i = 0; i < lambda.size(); ++i)
        if (std::abs(lambda[i].imag()) <= std::sqrt(std::numeric_limits<double>::epsilon()) * std::abs(lambda[i])) {
          lambda[i] = Cx(lambda[i].real());
          if constexpr (is_complex<S>::value) {
            Index big;
            vecs.col(Index(i)).cwiseAbs().maxCoeff(&big);
            S ph = vecs(big, Index(i)) / std::abs(vecs(big, Index(i)));
            vecs.col(Index(i)) = (vecs.col(Index(i)) * std::conj(ph)).real().template cast<S>();
            vecs.col(Index(i)).normalize();
          }
        }
    // Unconverged values, then the output order.
    Index nconv = Index(std::count(conv.begin(), conv.end(), true));
    std::vector<Index> sel;
    for (Index i = 0; i < Index(lambda.size()); ++i) {
      if (!conv[size_t(i)] && pr.failure == 2) continue;
      if (!conv[size_t(i)] && pr.failure == 0) {
        lambda[size_t(i)] = Cx(std::numeric_limits<double>::quiet_NaN());
        vecs.col(i).setConstant(S(std::numeric_limits<double>::quiet_NaN()));
      }
      sel.push_back(i);
    }
    eigsSortOutput(sel, lambda, pr.which, pr.sigma);
    const Index kk = Index(sel.size());
    bool allReal = true;
    for (Index i : sel)
      if (lambda[size_t(i)].imag() != 0) allReal = false;
    auto column = [&](auto tag, Index rows, Index cols, auto get) {
      using T = decltype(tag);
      std::vector<T> v(static_cast<size_t>(rows * cols));
      for (Index c = 0; c < cols; ++c)
        for (Index r = 0; r < rows; ++r) v[size_t(c * rows + r)] = get(r, c);
      Array out = Array::make(ClassId::Double, {rows, cols}, std::move(v), is_complex<T>::value);
      out.narrowComplex();
      return out;
    };
    Values out;
    auto dValue = [&](Index r) -> Cx { return lambda[size_t(sel[size_t(r)])]; };
    if (nargout <= 1) {
      if (allReal)
        out.push_back(column(double(), kk, 1, [&](Index r, Index) { return dValue(r).real(); }));
      else
        out.push_back(column(Cx(), kk, 1, [&](Index r, Index) { return dValue(r); }));
    } else {
      bool realVecs = allReal;
      if constexpr (is_complex<S>::value)
        for (Index i : sel)
          if (realVecs && vecs.col(i).imag().cwiseAbs().maxCoeff() != 0) realVecs = false;
      if (realVecs)
        out.push_back(column(double(), n, kk, [&](Index r, Index c) { return std::real(vecs(r, sel[size_t(c)])); }));
      else
        out.push_back(column(Cx(), n, kk, [&](Index r, Index c) { return Cx(vecs(r, sel[size_t(c)])); }));
      if (allReal)
        out.push_back(column(double(), kk, kk, [&](Index r, Index c) { return r == c ? dValue(r).real() : 0.0; }));
      else
        out.push_back(column(Cx(), kk, kk, [&](Index r, Index c) { return r == c ? dValue(r) : Cx(0); }));
      if (nargout > 2) out.push_back(Array::scalar(nconv < k ? 1.0 : 0.0));
    }
    if (nargout < 3 && nconv < k) {
      std::string msg =
          "Only " + std::to_string(nconv) + " of the " + std::to_string(k) + " requested eigenvalues converged.";
      if (pr.failure == 0) msg += " Eigenvalues that did not converge are NaN.";
      in.printError("Warning: " + msg + "\n");
    }
    return out;
  }

  static Values run(In& in, Values& a, int nargout) {
    if (nargout > 3) raise("Too many output arguments", "EigenKleid:maxlhs");
    Problem pr = parse(a);
    bool complexData = (!pr.isFun && pr.A.isComplex()) || (pr.hasB && pr.B.isComplex()) || pr.sigma.imag() != 0;
    bool hermitian = pr.isFun ? pr.issym : hermitianMatrix(pr.A) && (!pr.hasB || hermitianMatrix(pr.B));
    if (pr.sigma.imag() != 0) hermitian = false;
    if constexpr (Config::complex) {
      if (hermitian && !complexData) {
        try {
          Values r = solve<double>(in, pr, nargout, true, true);
          if (!r.empty()) return r;
        } catch (const ComplexResult&) {
          complexData = true;
        }
      }
      if (hermitian && complexData) {
        Values r = solve<Cx>(in, pr, nargout, true, false);
        if (!r.empty()) return r;
      }
      try {
        return solve<Cx>(in, pr, nargout, false, !complexData);
      } catch (const ComplexResult&) {
        return solve<Cx>(in, pr, nargout, false, false);
      }
    } else {
      if (!hermitian)
        fail("a nonsymmetric problem needs complex numbers, which are disabled in this build", "complexDisabled");
      Values r = solve<double>(in, pr, nargout, true, true);
      if (r.empty()) fail("B must be symmetric positive definite", "notDefinite");
      return r;
    }
  }
};

template <typename Config>
void Lib<Config>::registerEigs(In& in) {
  in.addFunction("eigs", [](In& in, Values& a, int nargout) { return Eigs<Config>::run(in, a, nargout); }, true);
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryEigs_H
