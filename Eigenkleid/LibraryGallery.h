// Eigenkleid: gallery, the classical test matrices.
// SPDX-License-Identifier: MPL-2.0
//
// Ref (all families): Higham, The Test Matrix Toolbox for Matlab (Version 3.0), Numer. Anal. Report 276, Manchester
// (1995), and Higham, Accuracy and Stability of Numerical Algorithms, 2nd ed., SIAM (2002), Ch. 28.
#ifndef Eigenkleid_LibraryGallery_H
#define Eigenkleid_LibraryGallery_H

#include <Eigen/QR>
#include <numeric>
#include <random>

#include "Random.h"

namespace Eigenkleid {
namespace internal {

template <typename Config>
struct Gallery {
  using In = Interpreter<Config>;
  using Values = std::vector<Array>;
  using Index = Eigen::Index;
  using Cx = std::complex<double>;
  using MatD = Eigen::MatrixXd;
  using MatC = Eigen::MatrixXcd;
  using L = Lib<Config>;
  using M = MathHelpers<Config>;
  using Trip = Eigen::Triplet<double, Eigen::Index>;

  [[noreturn]] static void fail(const std::string& msg, const char* id = "badArgument") {
    raise("gallery: " + msg, std::string("Eigenkleid:gallery:") + id);
  }

  // ---- arguments ----
  struct Args {
    Values v;
    bool has(size_t k) const { return k < v.size() && !v[k].isEmpty(); }
    double real(size_t k, double def) const {
      if (!has(k)) return def;
      if (!isArithmeticClass(v[k].classId()) || v[k].numel() != 1 || v[k].isComplex())
        fail("argument " + std::to_string(k + 2) + " must be a real scalar");
      return v[k].template elementAs<double>(0);
    }
    Cx complexScalar(size_t k, Cx def) const {
      if (!has(k)) return def;
      if (!isArithmeticClass(v[k].classId()) || v[k].numel() != 1)
        fail("argument " + std::to_string(k + 2) + " must be a scalar");
      return v[k].isComplex() ? v[k].template elementAs<Cx>(0) : Cx(v[k].template elementAs<double>(0));
    }
    Index count(size_t k, Index def) const {
      if (!has(k)) return def;
      double d = real(k, 0);
      if (k == 0 && d < 0 && d == std::floor(d)) return 0;  // a negative size gives an empty matrix
      if (!(d >= 0) || d != std::floor(d) || d > 1e8)
        fail("argument " + std::to_string(k + 2) + " must be a nonnegative integer");
      return Index(d);
    }
    std::vector<double> vec(size_t k) const {
      if (!has(k)) return {};
      if (!isArithmeticClass(v[k].classId()) || v[k].isComplex())
        fail("argument " + std::to_string(k + 2) + " must be real");
      return v[k].template convertedTo<double>();
    }
    // A scalar n gives 1:n; a vector is used as is.
    std::vector<double> nOrVector(size_t k) const {
      std::vector<double> x = vec(k);
      if (x.size() == 1) {
        Index n = count(k, 0);
        x.resize(size_t(n));
        std::iota(x.begin(), x.end(), 1.0);
      }
      return x;
    }
    // n gives n-by-n, [m n] gives m-by-n.
    void dims(size_t k, Index& m, Index& n) const {
      std::vector<double> d = vec(k);
      if (d.size() == 1) {
        m = n = count(k, 0);
      } else if (d.size() == 2 && d[0] >= 0 && d[1] >= 0 && d[0] == std::floor(d[0]) && d[1] == std::floor(d[1])) {
        m = Index(std::min(d[0], 9e15));
        n = Index(std::min(d[1], 9e15));
      } else {
        fail("the size must be a nonnegative integer or a 2-vector");
      }
      checkSize({m, n});
    }
  };

  static Array dense(const MatD& m) {
    return Array::make(ClassId::Double, {m.rows(), m.cols()}, std::vector<double>(m.data(), m.data() + m.size()));
  }
  static Array denseC(const MatC& m) {
    if constexpr (!Config::complex) fail("complex values are disabled in this build", "notSupported");
    return Array::make(ClassId::Double, {m.rows(), m.cols()}, std::vector<Cx>(m.data(), m.data() + m.size()), true);
  }
  static Array column(const std::vector<double>& v) {
    return Array::make(ClassId::Double, {Index(v.size()), 1}, std::vector<double>(v));
  }
  // A sparse result, or a full one when sparse matrices are disabled.
  static Array sparseOut(Index m, Index n, std::vector<Trip> t) {
    if constexpr (Config::sparse) {
      return SparseOps<Config>::template fromTriplets<double>(ClassId::Double, m, n, t);
    } else {
      MatD d = MatD::Zero(m, n);
      for (const auto& e : t) d(e.row(), e.col()) += e.value();
      return dense(d);
    }
  }
  // kron(I_b, T1) + kron(T2, I_a) from the nonzeros of the a-by-a T1 and b-by-b T2.
  static std::vector<Trip> kronSum(Index a, const std::vector<Trip>& T1, Index b, const std::vector<Trip>& T2) {
    std::vector<Trip> t;
    t.reserve(size_t(b) * T1.size() + size_t(a) * T2.size());
    for (Index blk = 0; blk < b; ++blk)
      for (const Trip& e : T1) t.emplace_back(blk * a + e.row(), blk * a + e.col(), e.value());
    for (const Trip& e : T2)
      for (Index i = 0; i < a; ++i) t.emplace_back(e.row() * a + i, e.col() * a + i, e.value());
    return t;
  }
  static std::vector<Trip> tridiagonalTrips(Index n, double c, double d, double e) {
    std::vector<Trip> t;
    for (Index i = 0; i < n; ++i) {
      if (i > 0) t.emplace_back(i, i - 1, c);
      t.emplace_back(i, i, d);
      if (i + 1 < n) t.emplace_back(i, i + 1, e);
    }
    return t;
  }
  static MatD tridiagonal(Index n, double c, double d, double e) {
    MatD T = MatD::Zero(n, n);
    for (Index i = 0; i < n; ++i) {
      T(i, i) = d;
      if (i > 0) T(i, i - 1) = c;
      if (i + 1 < n) T(i, i + 1) = e;
    }
    return T;
  }
  static double factorial(double k) { return std::tgamma(k + 1); }
  static double normal() { return rnd::Normal()(M::rng()); }
  static double uniform() { return rnd::uniform(M::rng()); }
  static MatD randn(Index m, Index n) {
    MatD a(m, n);
    for (Index j = 0; j < n; ++j)
      for (Index i = 0; i < m; ++i) a(i, j) = normal();
    return a;
  }
  // A random orthogonal matrix from the Haar distribution. Ref: Stewart, SIAM J. Numer. Anal. 17 (1980).
  // https://doi.org/10.1137/0717034
  static MatD haar(Index n) {
    Eigen::HouseholderQR<MatD> qr(randn(n, n));
    MatD Q = qr.householderQ();
    MatD R = qr.matrixQR().template triangularView<Eigen::Upper>();
    for (Index j = 0; j < n; ++j)
      if (R(j, j) < 0) Q.col(j) = -Q.col(j);
    return Q;
  }

  static Values make(In& in, const std::string& name, const Args& g, int nargout) {
    const double eps = std::numeric_limits<double>::epsilon();
    const double pi = 3.14159265358979323846;
    auto one = [](Array a) { return Values{std::move(a)}; };

    if (name == "binomial") {
      // Columns are the coefficients of (1+x)^(n-j) (1-x)^(j-1); A^2 = 2^(n-1) I. Ref: Boyd, Micchelli, Strang &
      // Zhou, Adv. Comput. Math. 14 (2001).
      // https://doi.org/10.1023/a:1012207124894
      Index n = g.count(0, 0);
      MatD A = MatD::Zero(n, n);
      for (Index j = 0; j < n; ++j) {
        std::vector<double> p{1.0};
        for (Index k = 0; k < n - 1; ++k) {
          double s = k < n - 1 - j ? 1.0 : -1.0;
          std::vector<double> q(p.size() + 1, 0.0);
          for (size_t t = 0; t < p.size(); ++t) {
            q[t] += p[t];
            q[t + 1] += s * p[t];
          }
          p = q;
        }
        for (Index i = 0; i < n; ++i) A(i, j) = p[size_t(i)];
      }
      return one(dense(A));
    }
    if (name == "cauchy") {
      // C(i,j) = 1/(x(i) + y(j)). Ref: Knuth, The Art of Computer Programming, Vol. 1, 3rd ed. (1997), Ex. 1.2.3-41.
      std::vector<double> x = g.nOrVector(0), y = g.has(1) ? g.nOrVector(1) : x;
      if (x.size() != y.size()) fail("x and y must have the same length");
      Index n = Index(x.size());
      MatD C(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) C(i, j) = 1.0 / (x[size_t(i)] + y[size_t(j)]);
      return one(dense(C));
    }
    if (name == "chebspec") {
      // Chebyshev spectral differentiation matrix. Ref: Canuto, Hussaini, Quarteroni & Zang, Spectral Methods in
      // Fluid Dynamics (1988).
      // https://doi.org/10.1007/978-3-642-84108-8
      Index n = g.count(0, 0), k = g.count(1, 0);
      if (k > 1) fail("k must be 0 or 1");
      Index N = n + k;  // points x(0..N-1)
      MatD C = MatD::Zero(N, N);
      if (N == 1) {
        C(0, 0) = 0;
      } else if (N > 1) {
        std::vector<double> x(static_cast<size_t>(N)), c(static_cast<size_t>(N), 1.0);
        for (Index j = 0; j < N; ++j) x[size_t(j)] = std::cos(pi * double(j) / double(N - 1));
        c[0] = c[size_t(N - 1)] = 2;
        for (Index i = 0; i < N; ++i)
          for (Index j = 0; j < N; ++j)
            if (i != j)
              C(i, j) = (c[size_t(i)] / c[size_t(j)]) * ((i + j) % 2 ? -1.0 : 1.0) / (x[size_t(i)] - x[size_t(j)]);
        for (Index j = 1; j + 1 < N; ++j) C(j, j) = -x[size_t(j)] / (2 * (1 - x[size_t(j)] * x[size_t(j)]));
        C(0, 0) = (2 * double(N - 1) * double(N - 1) + 1) / 6;
        C(N - 1, N - 1) = -C(0, 0);
      }
      if (k == 1) C = MatD(C.bottomRightCorner(n, n));
      return one(dense(C));
    }
    if (name == "chebvand") {
      // C(i,j) = T_{i-1}(p(j)), Chebyshev polynomials. Ref: Higham, IMA J. Numer. Anal. 8 (1988).
      // https://doi.org/10.1093/imanum/8.4.473
      Index m;
      std::vector<double> p;
      if (g.has(1)) {
        m = g.count(0, 0);
        p = g.vec(1);
      } else {
        p = g.vec(0);
        if (p.size() == 1) {
          Index n = g.count(0, 0);
          p.resize(size_t(n));
          for (Index j = 0; j < n; ++j) p[size_t(j)] = n == 1 ? 0 : double(j) / double(n - 1);
        }
        m = Index(p.size());
      }
      if (g.has(1) && p.size() == 1) {
        Index n = Index(p[0]);
        p.resize(size_t(n));
        for (Index j = 0; j < n; ++j) p[size_t(j)] = n == 1 ? 0 : double(j) / double(n - 1);
      }
      Index n = Index(p.size());
      MatD C(m, n);
      for (Index j = 0; j < n; ++j) {
        double t0 = 1, t1 = p[size_t(j)];
        for (Index i = 0; i < m; ++i) {
          C(i, j) = i == 0 ? 1 : i == 1 ? t1 : 0;
          if (i >= 2) {
            double t2 = 2 * p[size_t(j)] * t1 - t0;
            C(i, j) = t2;
            t0 = t1;
            t1 = t2;
          }
        }
      }
      return one(dense(C));
    }
    if (name == "chow") {
      // Lower Hessenberg Toeplitz A(i,j) = alpha^(i-j+1) + delta*I. Ref: Chow, SIAM Review 11 (1969).
      // https://doi.org/10.1137/1011065
      Index n = g.count(0, 0);
      double alpha = g.real(1, 1), delta = g.real(2, 0);
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j <= std::min(n - 1, i + 1); ++j) A(i, j) = std::pow(alpha, double(i - j + 1));
      A.diagonal().array() += delta;
      return one(dense(A));
    }
    if (name == "circul") {
      // Circulant matrix with first row v. Ref: Davis, Circulant Matrices (1979).
      std::vector<double> v = g.nOrVector(0);
      Index n = Index(v.size());
      MatD C(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) C(i, j) = v[size_t(((j - i) % n + n) % n)];
      return one(dense(C));
    }
    if (name == "clement") {
      // Tridiagonal with zero diagonal and eigenvalues +-(n-1), +-(n-3), ... Ref: Clement, SIAM Review 1 (1959).
      // https://doi.org/10.1137/1001006
      Index n = g.count(0, 0), k = g.count(1, 0);
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i + 1 < n; ++i) {
        double sup = double(i + 1), sub = double(n - 1 - i);
        if (k == 1) sup = sub = std::sqrt(sup * sub);
        A(i, i + 1) = sup;
        A(i + 1, i) = sub;
      }
      return one(dense(A));
    }
    if (name == "compar") {
      // Comparison matrix. Ref: Ostrowski, Comment. Math. Helv. 10 (1937).
      // https://doi.org/10.1007/bf01214284
      if (!g.has(0) || !isArithmeticClass(g.v[0].classId()) || g.v[0].ndims() != 2) fail("A must be a matrix");
      const Array& a = g.v[0];
      Index m = a.rows(), n = a.cols(), k = g.count(1, 0);
      std::vector<double> mag;
      if (a.isComplex())
        for (const Cx& z : a.template convertedTo<Cx>()) mag.push_back(std::abs(z));
      else
        for (double x : a.template convertedTo<double>()) mag.push_back(std::abs(x));
      MatD C(m, n);
      for (Index i = 0; i < m; ++i) {
        double rowMax = 0;
        for (Index j = 0; j < n; ++j) rowMax = std::max(rowMax, mag[size_t(i + j * m)]);
        for (Index j = 0; j < n; ++j)
          C(i, j) = i == j ? mag[size_t(i + j * m)] : -(k == 1 ? rowMax : mag[size_t(i + j * m)]);
      }
      return one(dense(C));
    }
    if (name == "condex") {
      Index n = g.count(0, 4), k = g.count(1, 4);
      double theta = g.real(2, 100);
      MatD A;
      if (k == 1) {
        // Ref: Cline & Rew, SIAM J. Sci. Stat. Comput. 4 (1983).
        // https://doi.org/10.1137/0904041
        A.resize(4, 4);
        A << 1, -1, -2 * theta, 0, 0, 1, theta, -theta, 0, 1, 1 + theta, -(theta + 1), 0, 0, 0, theta;
      } else if (k == 2) {
        // Ref: Cline & Rew (1983).
        A.resize(3, 3);
        A << 1, 1 - 2 / (theta * theta), -2, 0, 1 / theta, -1 / theta, 0, 0, 1;
      } else if (k == 3) {
        // Ref: Cline & Rew (1983).
        A = MatD::Identity(n, n);
        for (Index i = 0; i < n; ++i)
          for (Index j = 0; j < i; ++j) A(i, j) = -1;
        if (n > 0) A(n - 1, n - 1) = -1;
      } else if (k == 4) {
        // I + theta*P, P the projector onto the complement of span(e1, e, b). Ref: Higham, ACM Trans. Math.
        // Software 14 (1988).
        // https://doi.org/10.1145/50063.214386
        MatD X = MatD::Ones(n, 3);
        for (Index i = 1; i < n; ++i) X(i, 1) = 0;
        for (Index i = 0; i < n; ++i) X(i, 2) = (i % 2 ? -1.0 : 1.0) * (1 + (n > 1 ? double(i) / double(n - 1) : 0));
        Eigen::ColPivHouseholderQR<MatD> qr(X);
        Index r = qr.rank();
        MatD Q = MatD(qr.householderQ()).leftCols(r);
        A = MatD::Identity(n, n) + theta * (MatD::Identity(n, n) - Q * Q.transpose());
      } else {
        fail("k must be 1, 2, 3 or 4");
      }
      return one(dense(A));
    }
    if (name == "cycol") {
      // Random matrix whose columns repeat with period k.
      Index m, n;
      g.dims(0, m, n);
      Index k = g.count(1, std::max<Index>(1, Index(std::round(double(n) / 4))));
      if (k == 0) fail("k must be positive");
      MatD B = randn(m, k), A(m, n);
      for (Index j = 0; j < n; ++j) A.col(j) = B.col(j % k);
      return one(dense(A));
    }
    if (name == "dorr") {
      // Diagonally dominant ill-conditioned tridiagonal matrix. Ref: Dorr, Math. Comp. 25 (1971).
      // https://doi.org/10.1090/s0025-5718-1971-0297142-0
      Index n = g.count(0, 0);
      double theta = g.real(1, 0.01), h = 1.0 / double(n + 1), term = theta / (h * h);
      Index mid = (n + 1) / 2;
      std::vector<double> c(static_cast<size_t>(n)), d(static_cast<size_t>(n)), e(static_cast<size_t>(n));
      for (Index i = 1; i <= n; ++i) {
        size_t k = size_t(i - 1);
        if (i <= mid) {
          c[k] = -term;
          e[k] = c[k] - (0.5 - double(i) * h) / h;
        } else {
          e[k] = -term;
          c[k] = e[k] + (0.5 - double(i) * h) / h;
        }
        d[k] = -(c[k] + e[k]);
      }
      if (nargout >= 3) {
        std::vector<double> sub(c.begin() + (n > 0 ? 1 : 0), c.end()), sup(e.begin(), e.end() - (n > 0 ? 1 : 0));
        return {column(sub), column(d), column(sup)};
      }
      std::vector<Trip> t;
      for (Index i = 0; i < n; ++i) {
        t.emplace_back(i, i, d[size_t(i)]);
        if (i > 0) t.emplace_back(i, i - 1, c[size_t(i)]);
        if (i + 1 < n) t.emplace_back(i, i + 1, e[size_t(i)]);
      }
      return one(sparseOut(n, n, std::move(t)));
    }
    if (name == "dramadah") {
      // 0-1 matrices with large inverse or large determinant. Ref: Graham & Sloane, Linear Algebra Appl. 62 (1984).
      // https://doi.org/10.1016/0024-3795(84)90090-9
      Index n = g.count(0, 0), k = g.count(1, 1);
      std::vector<double> col(static_cast<size_t>(n), 0.0), row(static_cast<size_t>(n), 0.0);
      if (k == 1 || k == 2) {
        for (Index i = 0; i < n; ++i) {
          col[size_t(i)] = (k == 1 && (i % 4 == 0 || i % 4 == 3)) ? 1 : 0;
          row[size_t(i)] = (i == 0 || i % 2 == 1) ? 1 : 0;
        }
        if (n > 0) col[0] = 1;
      } else if (k == 3) {
        for (Index i = 0; i < n; ++i) col[size_t(i)] = i % 2 == 0 ? 1 : 0;
        if (n > 0) row[0] = 1;
        if (n > 1) row[1] = 1;
      } else {
        fail("k must be 1, 2 or 3");
      }
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = i >= j ? col[size_t(i - j)] : row[size_t(j - i)];
      return one(dense(A));
    }
    if (name == "fiedler") {
      // A(i,j) = |c(i) - c(j)|. Ref: Todd, Basic Numerical Mathematics, Vol. 2 (1977).
      // https://doi.org/10.1007/978-3-0348-7286-7
      std::vector<double> c = g.nOrVector(0);
      Index n = Index(c.size());
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = std::abs(c[size_t(i)] - c[size_t(j)]);
      return one(dense(A));
    }
    if (name == "forsythe") {
      // Perturbed Jordan block: lambda on the diagonal, ones above it and alpha in the corner.
      Index n = g.count(0, 0);
      double alpha = g.real(1, std::sqrt(eps)), lambda = g.real(2, 0);
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i) {
        A(i, i) = lambda;
        if (i + 1 < n) A(i, i + 1) = 1;
      }
      if (n > 0) A(n - 1, 0) += alpha;
      return one(dense(A));
    }
    if (name == "frank") {
      // Upper Hessenberg with ill-conditioned eigenvalues. Ref: Frank, J. SIAM 6 (1958).
      // https://doi.org/10.1137/0106026
      Index n = g.count(0, 0), k = g.count(1, 0);
      MatD F = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = std::max<Index>(0, i - 1); j < n; ++j) F(i, j) = double(n - std::max(i, j));
      if (k == 1) {
        MatD R(n, n);
        for (Index i = 0; i < n; ++i)
          for (Index j = 0; j < n; ++j) R(i, j) = F(n - 1 - j, n - 1 - i);
        F = R;
      }
      return one(dense(F));
    }
    if (name == "gcdmat") {
      // A(i,j) = gcd(i, j).
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = double(std::gcd(i + 1, j + 1));
      return one(dense(A));
    }
    if (name == "gearmat") {
      // Ones on the sub- and superdiagonal, sign(i) at (1, |i|) and sign(j) at (n, n+1-|j|). Ref: Gear, Math. Comp.
      // 23 (1969).
      // https://doi.org/10.1090/s0025-5718-1969-0238477-8
      Index n = g.count(0, 0);
      double i = g.real(1, double(n)), j = g.real(2, -double(n));
      if (std::abs(i) < 1 || std::abs(i) > double(n) || std::abs(j) < 1 || std::abs(j) > double(n))
        fail("i and j must be between -n and n and not zero");
      MatD A = MatD::Zero(n, n);
      for (Index r = 0; r + 1 < n; ++r) A(r, r + 1) = A(r + 1, r) = 1;
      A(0, Index(std::abs(i)) - 1) = i > 0 ? 1 : -1;
      A(n - 1, n - Index(std::abs(j))) = j > 0 ? 1 : -1;
      return one(dense(A));
    }
    if (name == "grcar") {
      // Toeplitz: -1 below the diagonal, 1 on it and on k superdiagonals. Ref: Grcar, Sandia Report SAND89-8691 (1989).
      Index n = g.count(0, 0), k = g.count(1, 3);
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i) {
        if (i > 0) A(i, i - 1) = -1;
        for (Index j = i; j <= std::min(n - 1, i + k); ++j) A(i, j) = 1;
      }
      return one(dense(A));
    }
    if (name == "hanowa") {
      // [d*I, -diag(1:m); diag(1:m), d*I], eigenvalues d +- k*i. Ref: Hairer, Norsett & Wanner, Solving Ordinary
      // Differential Equations I (1987).
      // https://doi.org/10.1007/978-3-662-12607-3
      Index n = g.count(0, 0);
      if (n % 2) fail("n must be even");
      double d = g.real(1, -1);
      Index m = n / 2;
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < m; ++i) {
        A(i, i) = A(m + i, m + i) = d;
        A(i, m + i) = -double(i + 1);
        A(m + i, i) = double(i + 1);
      }
      return one(dense(A));
    }
    if (name == "house") {
      // [v, beta, s]: H = I - beta*v*v' is a Householder matrix with H*x = s*e1. Ref: Golub & Van Loan, Matrix
      // Computations, 4th ed. (2013).
      // https://doi.org/10.56021/9781421407944
      if (!g.has(0) || !isArithmeticClass(g.v[0].classId()) || g.v[0].cols() != 1) fail("x must be a column vector");
      Index k = g.count(1, 0);
      if (k > 1) fail("k must be 0 or 1");
      std::vector<Cx> x = g.v[0].template convertedTo<Cx>();
      double nx = 0;
      for (const Cx& z : x) nx = std::hypot(nx, std::abs(z));
      Cx sg = x.empty() || x[0] == Cx(0) ? Cx(1) : x[0] / std::abs(x[0]);
      Cx s = (k == 0 ? -1.0 : 1.0) * sg * nx;
      std::vector<Cx> v = x;
      if (!v.empty()) v[0] -= s;
      double vv = 0;
      for (const Cx& z : v) vv += std::norm(z);
      double beta = vv == 0 ? 0 : 2 / vv;
      Index n = Index(x.size());
      MatC V(n, 1);
      for (Index i = 0; i < n; ++i) V(i, 0) = v[size_t(i)];
      Array va = denseC(V), sa = Array::make(ClassId::Double, {1, 1}, std::vector<Cx>{s}, true);
      va.narrowComplex();
      sa.narrowComplex();
      return {va, Array::scalar(beta), sa};
    }
    if (name == "invhess") {
      // Inverse of an upper Hessenberg matrix: x(j) on and below the diagonal, y(i) above it. Ref: Ikebe, Linear
      // Algebra Appl. 24 (1979).
      // https://doi.org/10.1016/0024-3795(79)90149-6
      std::vector<double> x = g.nOrVector(0);
      Index n = Index(x.size());
      std::vector<double> y = g.has(1) ? g.vec(1) : std::vector<double>();
      if (!g.has(1))
        for (Index i = 0; i + 1 < n; ++i) y.push_back(-x[size_t(i)]);
      if (Index(y.size()) != std::max<Index>(n - 1, 0)) fail("y must have n-1 elements");
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = i >= j ? x[size_t(j)] : y[size_t(i)];
      return one(dense(A));
    }
    if (name == "invol") {
      // Involutory (A*A = I) and ill conditioned, from the Hilbert matrix. Ref: Householder & Carpenter, Numer. Math.
      // 5 (1963).
      // https://doi.org/10.1007/bf01385894
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = 1.0 / double(i + j + 1);
      double d = -double(n);
      if (n > 0) A.col(0) *= d;
      for (Index i = 1; i < n; ++i) {
        d = -double(n + i) * double(n - i) * d / (double(i) * double(i));
        A.row(i) *= d;
      }
      return one(dense(A));
    }
    if (name == "ipjfact") {
      // Hankel matrix with factorial elements, (i+j)! or 1/(i+j)!, and its determinant.
      Index n = g.count(0, 0), k = g.count(1, 0);
      if (k > 1) fail("k must be 0 or 1");
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) {
          double f = factorial(double(i + j + 2));
          A(i, j) = k == 0 ? f : 1 / f;
        }
      double d = 1;
      if (k == 0) {
        for (Index i = 0; i < n; ++i) d *= factorial(double(i)) * factorial(double(i + 2));
      } else {
        for (Index i = 0; i < n; ++i) d *= factorial(double(i)) / factorial(double(n + i + 1));
        if ((n / 2) % 2) d = -d;
      }
      return {dense(A), Array::scalar(d)};
    }
    if (name == "jordbloc") {
      // Jordan block.
      Index n = g.count(0, 0);
      double lambda = g.real(1, 1);
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i) {
        A(i, i) = lambda;
        if (i + 1 < n) A(i, i + 1) = 1;
      }
      return one(dense(A));
    }
    if (name == "kahan") {
      // Upper trapezoidal, badly behaved for QR with column pivoting. Ref: Kahan, Canad. Math. Bull. 9 (1966).
      // https://doi.org/10.4153/cmb-1966-083-2
      Index m, n;
      g.dims(0, m, n);
      double theta = g.real(1, 1.2), pert = g.real(2, 25), s = std::sin(theta), c = std::cos(theta);
      MatD R = MatD::Zero(m, n);
      for (Index i = 0; i < std::min(m, n); ++i) {
        double si = std::pow(s, double(i));
        R(i, i) = si + pert * eps * double(n - i);
        for (Index j = i + 1; j < n; ++j) R(i, j) = -c * si;
      }
      return one(dense(R));
    }
    if (name == "kms") {
      // A(i,j) = rho^|i-j|, conjugated below the diagonal. Ref: Kac, Murdock & Szego, J. Rational Mech. Anal. 2
      // (1953).
      // https://doi.org/10.1512/iumj.1953.2.52034
      Index n = g.count(0, 0);
      Cx rho = g.complexScalar(1, 0.5);
      MatC A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) {
          Cx p = std::pow(rho, double(std::abs(i - j)));
          A(i, j) = i <= j ? p : std::conj(p);
        }
      Array r = denseC(A);
      r.narrowComplex();
      return one(r);
    }
    if (name == "krylov") {
      // [x, A*x, ..., A^(j-1)*x].
      MatD A;
      if (g.has(0) && g.v[0].numel() == 1) {
        Index n = g.count(0, 0);
        A = randn(n, n);
      } else {
        if (!g.has(0) || !isArithmeticClass(g.v[0].classId()) || g.v[0].rows() != g.v[0].cols() || g.v[0].isComplex())
          fail("A must be a real square matrix");
        std::vector<double> a = g.v[0].template convertedTo<double>();
        A = Eigen::Map<MatD>(a.data(), g.v[0].rows(), g.v[0].cols());
      }
      Index n = A.rows();
      Eigen::VectorXd x = Eigen::VectorXd::Ones(n);
      if (g.has(1)) {
        std::vector<double> xv = g.vec(1);
        if (Index(xv.size()) != n) fail("x must have n elements");
        x = Eigen::Map<Eigen::VectorXd>(xv.data(), n);
      }
      Index j = g.count(2, n);
      MatD K(n, j);
      for (Index c = 0; c < j; ++c) {
        K.col(c) = x;
        x = A * x;
      }
      return one(dense(K));
    }
    if (name == "lauchli") {
      // [ones(1,n); mu*eye(n)]. Ref: Lauchli, Numer. Math. 3 (1961).
      // https://doi.org/10.1007/bf01386022
      Index n = g.count(0, 0);
      double mu = g.real(1, std::sqrt(eps));
      MatD A = MatD::Zero(n + 1, n);
      A.row(0).setOnes();
      for (Index i = 0; i < n; ++i) A(i + 1, i) = mu;
      return one(dense(A));
    }
    if (name == "lehmer") {
      // A(i,j) = min(i,j)/max(i,j). Ref: Newman & Todd, J. SIAM 6 (1958).
      // https://doi.org/10.1137/0106030
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = double(std::min(i, j) + 1) / double(std::max(i, j) + 1);
      return one(dense(A));
    }
    if (name == "leslie") {
      // Birth rates a in the first row, survival rates b on the subdiagonal. Ref: Leslie, Biometrika 33 (1945).
      // https://doi.org/10.1093/biomet/33.3.183
      std::vector<double> a, b;
      if (g.has(1)) {
        a = g.vec(0);
        b = g.vec(1);
      } else {
        Index n = g.count(0, 0);
        a.assign(size_t(n), 1.0);
        b.assign(size_t(std::max<Index>(n - 1, 0)), 1.0);
      }
      Index n = Index(a.size());
      if (Index(b.size()) != std::max<Index>(n - 1, 0)) fail("b must have one element fewer than a");
      MatD L = MatD::Zero(n, n);
      for (Index j = 0; j < n; ++j) L(0, j) = a[size_t(j)];
      for (Index i = 1; i < n; ++i) L(i, i - 1) = b[size_t(i - 1)];
      return one(dense(L));
    }
    if (name == "lesp") {
      // Tridiagonal with real, sensitive eigenvalues. Ref: Lenferink & Spijker, Math. Comp. 57 (1991).
      // https://doi.org/10.1090/s0025-5718-1991-1079026-6
      Index n = g.count(0, 0);
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i) {
        A(i, i) = -(2.0 * double(i + 2) + 1);
        if (i + 1 < n) {
          A(i, i + 1) = double(i + 2);
          A(i + 1, i) = 1.0 / double(i + 2);
        }
      }
      return one(dense(A));
    }
    if (name == "lotkin") {
      // The Hilbert matrix with its first row set to ones. Ref: Lotkin, Math. Tables Aids Comput. 9 (1955).
      // https://doi.org/10.2307/2002051
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = i == 0 ? 1 : 1.0 / double(i + j + 1);
      return one(dense(A));
    }
    if (name == "minij") {
      // A(i,j) = min(i,j).
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = double(std::min(i, j) + 1);
      return one(dense(A));
    }
    if (name == "moler") {
      // U'*U with U unit upper triangular, alpha above the diagonal. Ref: Nash, Compact Numerical Methods for
      // Computers, 2nd ed. (1990).
      // https://doi.org/10.1201/9781315139784
      Index n = g.count(0, 0);
      double alpha = g.real(1, -1);
      MatD U = MatD::Identity(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = i + 1; j < n; ++j) U(i, j) = alpha;
      return one(dense(U.transpose() * U));
    }
    if (name == "neumann") {
      // Singular matrix of the 5-point Neumann problem on a grid. Ref: Plemmons, Numer. Math. 25 (1976).
      // https://doi.org/10.1007/bf01462269
      std::vector<double> d = g.vec(0);
      Index m1, m2;
      if (d.size() == 1) {
        Index n = g.count(0, 0);
        m1 = m2 = Index(std::llround(std::sqrt(double(n))));
        if (m1 * m1 != n) fail("n must be a perfect square");
      } else if (d.size() == 2) {
        m1 = Index(d[0]);
        m2 = Index(d[1]);
      } else {
        fail("n must be a perfect square or a 2-vector");
      }
      auto T = [](Index m) {
        std::vector<Trip> t = tridiagonalTrips(m, -1, 2, -1);
        for (Trip& e : t)
          if ((e.row() == 0 && e.col() == 1) || (e.row() == m - 1 && e.col() == m - 2)) e = Trip(e.row(), e.col(), -2);
        return t;
      };
      return one(sparseOut(m1 * m2, m1 * m2, kronSum(m1, T(m1), m2, T(m2))));
    }
    if (name == "orthog") {
      // Orthogonal and nearly orthogonal matrices; k = 3 is the Fourier matrix, k = 4 Helmert, k = 5 Hartley.
      Index n = g.count(0, 0);
      double k = g.real(1, 1);
      double nn = double(n);
      if (k == 3) {
        MatC Q(n, n);
        for (Index i = 0; i < n; ++i)
          for (Index j = 0; j < n; ++j) Q(i, j) = std::exp(Cx(0, 2 * pi * double(i * j) / nn)) / std::sqrt(nn);
        return one(denseC(Q));
      }
      MatD Q = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) {
          double a = double(i + 1), b = double(j + 1);
          if (k == 1)
            Q(i, j) = std::sqrt(2 / (nn + 1)) * std::sin(a * b * pi / (nn + 1));
          else if (k == 2)
            Q(i, j) = 2 / std::sqrt(2 * nn + 1) * std::sin(2 * a * b * pi / (2 * nn + 1));
          else if (k == 4)
            Q(i, j) = i == 0 ? 1 / std::sqrt(nn) : (j < i ? 1 : j == i ? -double(i) : 0) / std::sqrt(a * (a - 1));
          else if (k == 5)
            Q(i, j) = (std::cos(2 * pi * double(i * j) / nn) + std::sin(2 * pi * double(i * j) / nn)) / std::sqrt(nn);
          else if (k == -1)
            Q(i, j) = n == 1 ? 1 : std::cos(double(i * j) * pi / (nn - 1));
          else if (k == -2)
            Q(i, j) = std::cos(double(i) * (b - 0.5) * pi / nn);
          else
            fail("k must be 1, 2, 3, 4, 5, -1 or -2");
        }
      return one(dense(Q));
    }
    if (name == "parter") {
      // A(i,j) = 1/(i-j+0.5), singular values near pi. Ref: Parter, Linear Algebra Appl. 80 (1986).
      // https://doi.org/10.1016/0024-3795(86)90280-6
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = 1.0 / (double(i - j) + 0.5);
      return one(dense(A));
    }
    if (name == "pei") {
      // alpha*I + ones(n). Ref: Pei, Comm. ACM 5 (1962).
      // https://doi.org/10.1145/368959.368975
      Index n = g.count(0, 0);
      double alpha = g.real(1, 1);
      MatD A = MatD::Ones(n, n);
      A.diagonal().array() += alpha;
      return one(dense(A));
    }
    if (name == "poisson") {
      // Block tridiagonal matrix of the 5-point Laplacian on an n-by-n grid. Ref: Golub & Van Loan (2013).
      Index n = g.count(0, 0);
      std::vector<Trip> T = tridiagonalTrips(n, -1, 2, -1);
      return one(sparseOut(n * n, n * n, kronSum(n, T, n, T)));
    }
    if (name == "prolate") {
      // Symmetric Toeplitz, a(0) = 2w, a(k) = sin(2 pi w k)/(pi k). Ref: Varah, Linear Algebra Appl. 187 (1993).
      // https://doi.org/10.1016/0024-3795(93)90142-b
      Index n = g.count(0, 0);
      double w = g.real(1, 0.25);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) {
          double k = double(std::abs(i - j));
          A(i, j) = k == 0 ? 2 * w : std::sin(2 * pi * w * k) / (pi * k);
        }
      return one(dense(A));
    }
    if (name == "redheff") {
      // Logical, A(i,j) = 1 if j = 1 or i divides j. Ref: Redheffer, Internat. Schriftenreihe Numer. Math. 36 (1977).
      // https://doi.org/10.1007/978-3-0348-5936-3_13
      Index n = g.count(0, 0);
      std::vector<uint8_t> A(static_cast<size_t>(n * n));
      for (Index j = 0; j < n; ++j)
        for (Index i = 0; i < n; ++i) A[size_t(i + j * n)] = (j == 0 || (j + 1) % (i + 1) == 0) ? 1 : 0;
      return one(Array::make(ClassId::Logical, {n, n}, std::move(A)));
    }
    if (name == "riemann") {
      // B(2:n+1, 2:n+1) with B(i,j) = i-1 if i divides j, else -1. Ref: Roesler, Linear Algebra Appl. 81 (1986).
      // https://doi.org/10.1016/0024-3795(86)90255-7
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = (j + 2) % (i + 2) == 0 ? double(i + 1) : -1;
      return one(dense(A));
    }
    if (name == "ris") {
      // A(i,j) = 0.5/(n-i-j+1.5), eigenvalues clustered at +-pi/2. Ref: Nash (1990).
      Index n = g.count(0, 0);
      MatD A(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j) A(i, j) = 0.5 / (double(n - i - j) - 2 + 1.5);
      return one(dense(A));
    }
    if (name == "sampling") {
      // A(i,j) = x(i)/(x(i)-x(j)), A(j,j) the sum of the other elements of column j; eigenvalues 0:n-1.
      // Ref: Bondesson & Traat, Linear Multilinear Algebra 55 (2007).
      // https://doi.org/10.1080/03081080600906455
      std::vector<double> x = g.nOrVector(0);
      Index n = Index(x.size());
      MatD A = MatD::Zero(n, n);
      for (Index j = 0; j < n; ++j) {
        double s = 0;
        for (Index i = 0; i < n; ++i)
          if (i != j) {
            if (x[size_t(i)] == x[size_t(j)]) fail("the elements of x must be distinct");
            A(i, j) = x[size_t(i)] / (x[size_t(i)] - x[size_t(j)]);
            s += A(i, j);
          }
        A(j, j) = s;
      }
      return one(dense(A));
    }
    if (name == "smoke") {
      // diag(w.^(1:n)) + superdiagonal ones (+ corner 1), w = exp(2*pi*i/n). Ref: Reichel & Trefethen, Linear
      // Algebra Appl. 162 (1992).
      // https://doi.org/10.1016/0024-3795(92)90374-j
      Index n = g.count(0, 0), k = g.count(1, 0);
      MatC A = MatC::Zero(n, n);
      for (Index i = 0; i < n; ++i) {
        A(i, i) = std::exp(Cx(0, 2 * pi * double(i + 1) / double(n)));
        if (i + 1 < n) A(i, i + 1) = 1;
      }
      if (k == 0 && n > 0) A(n - 1, 0) = 1;
      return one(denseC(A));
    }
    if (name == "toeppd") {
      // Symmetric positive definite Toeplitz: sum of w(k)*cos(2 pi theta(k) (i-j)). Ref: Cybenko & Van Loan, SIAM J.
      // Sci. Stat. Comput. 7 (1986).
      // https://doi.org/10.1137/0907009
      Index n = g.count(0, 0), m = g.count(1, n);
      std::vector<double> w = g.vec(2), th = g.vec(3);
      if (!g.has(2))
        for (Index k = 0; k < m; ++k) w.push_back(uniform());
      if (!g.has(3))
        for (Index k = 0; k < m; ++k) th.push_back(uniform());
      if (Index(w.size()) != m || Index(th.size()) != m) fail("w and theta must have m elements");
      MatD A = MatD::Zero(n, n);
      for (Index i = 0; i < n; ++i)
        for (Index j = 0; j < n; ++j)
          for (Index k = 0; k < m; ++k) A(i, j) += w[size_t(k)] * std::cos(2 * pi * th[size_t(k)] * double(i - j));
      return one(dense(A));
    }
    if (name == "toeppen") {
      // Pentadiagonal Toeplitz (sparse). Ref: Rutishauser, Programmation en Mathematiques Numeriques (1966).
      Index n = g.count(0, 0);
      double a = g.real(1, 1), b = g.real(2, -10), c = g.real(3, 0), d = g.real(4, 10), e = g.real(5, 1);
      std::vector<Trip> t;
      for (Index i = 0; i < n; ++i) {
        const double vals[] = {a, b, c, d, e};
        for (Index off = -2; off <= 2; ++off)
          if (i + off >= 0 && i + off < n && vals[off + 2] != 0) t.emplace_back(i, i + off, vals[off + 2]);
      }
      return one(sparseOut(n, n, std::move(t)));
    }
    if (name == "tridiag") {
      // Tridiagonal (sparse): tridiag(n), tridiag(n, c, d, e) or tridiag(x, y, z) with the three diagonals.
      std::vector<double> sub, dia, sup;
      if (g.has(1) && g.has(2) && (g.v[0].numel() != 1 || g.v[1].numel() != 1)) {
        sub = g.vec(0);
        dia = g.vec(1);
        sup = g.vec(2);
        if (sub.size() + 1 != dia.size() || sup.size() + 1 != dia.size()) fail("the diagonals must fit");
      } else {
        Index n = g.count(0, 0);
        double c = g.real(1, -1), d = g.real(2, 2), e = g.real(3, -1);
        sub.assign(size_t(std::max<Index>(n - 1, 0)), c);
        dia.assign(size_t(n), d);
        sup.assign(size_t(std::max<Index>(n - 1, 0)), e);
      }
      Index n = Index(dia.size());
      std::vector<Trip> t;
      for (Index i = 0; i < n; ++i) {
        if (i > 0 && sub[size_t(i - 1)] != 0) t.emplace_back(i, i - 1, sub[size_t(i - 1)]);
        if (dia[size_t(i)] != 0) t.emplace_back(i, i, dia[size_t(i)]);
        if (i + 1 < n && sup[size_t(i)] != 0) t.emplace_back(i, i + 1, sup[size_t(i)]);
      }
      return one(sparseOut(n, n, std::move(t)));
    }
    if (name == "triw") {
      // Upper triangular: ones on the diagonal, alpha on the first k superdiagonals. Ref: Kahan (1966); Golub &
      // Wilkinson, SIAM Review 18 (1976).
      // https://doi.org/10.1137/1018113
      Index m, n;
      g.dims(0, m, n);
      double alpha = g.real(1, -1);
      Index k = g.count(2, std::max<Index>(n - 1, 0));
      MatD A = MatD::Zero(m, n);
      for (Index i = 0; i < m; ++i)
        for (Index j = i; j < n; ++j) A(i, j) = j == i ? 1 : (j - i <= k ? alpha : 0);
      return one(dense(A));
    }
    if (name == "wilk") {
      // Wilkinson's matrices: n = 3, 4 give [A, b], n = 5 a scaled Hilbert submatrix, n = 21 W21+. Ref: Wilkinson,
      // Rounding Errors in Algebraic Processes (1963) and The Algebraic Eigenvalue Problem (1965).
      // https://doi.org/10.1137/1.9781611977523
      Index n = g.count(0, 0);
      MatD A;
      std::vector<double> b;
      if (n == 3) {
        A.resize(3, 3);
        A << 1e-10, 0.9, -0.4, 0, 0.9, -0.4, 0, 0, 1e-10;
        b = {0, 0, 1};
      } else if (n == 4) {
        A.resize(4, 4);
        A << 0.9143e-4, 0, 0, 0, 0.8762, 0.7156e-4, 0, 0, 0.7943, 0.8143, 0.9504e-4, 0, 0.8017, 0.6123, 0.7165,
            0.7123e-4;
        b = {0.6524, 0.3127, 0.4186, 0.7853};
      } else if (n == 5) {
        A.resize(5, 5);
        for (Index i = 0; i < 5; ++i)
          for (Index j = 0; j < 5; ++j) A(i, j) = 1.8144 / double(i + j + 2);
      } else if (n == 21) {
        A = tridiagonal(21, 1, 0, 1);
        for (Index i = 0; i < 21; ++i) A(i, i) = std::abs(double(i - 10));
      } else {
        fail("n must be 3, 4, 5 or 21");
      }
      if (b.empty()) return one(dense(A));
      return {dense(A), column(b)};
    }
    // ---- random matrices ----
    if (name == "rando") {
      // Random entries from {0,1} (k = 1), {-1,1} (k = 2) or {-1,0,1} (k = 3).
      Index m, n;
      g.dims(0, m, n);
      Index k = g.count(1, 1);
      if (k < 1 || k > 3) fail("k must be 1, 2 or 3");
      MatD A(m, n);
      for (Index j = 0; j < n; ++j)
        for (Index i = 0; i < m; ++i) {
          double u = uniform();
          A(i, j) = k == 1 ? std::floor(u + 0.5) : k == 2 ? 2 * std::floor(u + 0.5) - 1 : std::round(3 * u - 1.5);
        }
      return one(dense(A));
    }
    if (name == "randhess") {
      // Random orthogonal upper Hessenberg matrix, a product of Givens rotations.
      std::vector<double> x = g.vec(0);
      Index n;
      if (x.size() == 1) {
        n = g.count(0, 0);
        x.clear();
        for (Index i = 0; i + 1 < n; ++i) x.push_back(2 * pi * uniform());
      } else {
        n = Index(x.size());
      }
      MatD H = MatD::Identity(n, n);
      for (Index i = n - 2; i >= 0; --i) {
        double c = std::cos(x[size_t(i)]), s = std::sin(x[size_t(i)]);
        for (Index r = 0; r < n; ++r) {
          double a = H(i, r), b = H(i + 1, r);
          H(i, r) = c * a - s * b;
          H(i + 1, r) = s * a + c * b;
        }
      }
      return one(dense(H));
    }
    if (name == "randsvd") {
      // Random matrix U*diag(sigma)*V' with condition number kappa; kappa < 0 gives a symmetric positive definite
      // matrix. Ref: Higham, Accuracy and Stability (2002).
      // https://doi.org/10.1137/1.9780898718027
      Index m, n;
      g.dims(0, m, n);
      double kappa = g.real(1, std::sqrt(1 / eps));
      Index mode = Index(g.real(2, 3));
      if (g.has(3) || g.has(4)) fail("band reduction (kl, ku) is not supported", "notSupported");
      bool spd = kappa < 0;
      kappa = std::abs(kappa);
      if (kappa < 1) fail("kappa must be at least 1 in magnitude");
      Index p = std::min(m, n);
      std::vector<double> sigma(static_cast<size_t>(p), 1.0);
      Index am = std::abs(mode);
      for (Index i = 0; i < p; ++i) {
        double t = p > 1 ? double(i) / double(p - 1) : 0;
        if (am == 1)
          sigma[size_t(i)] = i == 0 ? 1 : 1 / kappa;
        else if (am == 2)
          sigma[size_t(i)] = i + 1 == p ? 1 / kappa : 1;
        else if (am == 3)
          sigma[size_t(i)] = std::pow(kappa, -t);
        else if (am == 4)
          sigma[size_t(i)] = 1 - (1 - 1 / kappa) * t;
        else if (am == 5)
          sigma[size_t(i)] = std::exp(-uniform() * std::log(kappa));
        else
          fail("mode must be 1, 2, 3, 4 or 5 in magnitude");
      }
      if (mode < 0) std::reverse(sigma.begin(), sigma.end());
      MatD S = MatD::Zero(m, n);
      for (Index i = 0; i < p; ++i) S(i, i) = sigma[size_t(i)];
      if (spd) {
        if (m != n) fail("a symmetric matrix must be square");
        MatD Q = haar(n);
        return one(dense(Q * S * Q.transpose()));
      }
      return one(dense(haar(m) * S * haar(n).transpose()));
    }
    if (name == "qmult") {
      // Q*A with a random orthogonal Q from the Haar distribution.
      MatD A;
      if (g.has(0) && g.v[0].numel() == 1) {
        Index n = g.count(0, 0);
        A = MatD::Identity(n, n);
      } else {
        if (!g.has(0) || !isArithmeticClass(g.v[0].classId()) || g.v[0].isComplex()) fail("A must be a real matrix");
        std::vector<double> a = g.v[0].template convertedTo<double>();
        A = Eigen::Map<MatD>(a.data(), g.v[0].rows(), g.v[0].cols());
      }
      return one(dense(haar(A.rows()) * A));
    }
    if (name == "wathen") {
      // Consistent mass matrix of the 8-node serendipity element on an nx-by-ny grid with random density; k = 1
      // scales it to unit diagonal. Ref: Wathen, IMA J. Numer. Anal. 7 (1987).
      // https://doi.org/10.1093/imanum/7.4.449
      Index nx = g.count(0, 0), ny = g.count(1, 0), k = g.count(2, 0);
      static const double em[8][8] = {{6, -6, 2, -8, 3, -8, 2, -6}, {-6, 32, -6, 20, -8, 16, -8, 20},
                                      {2, -6, 6, -6, 2, -8, 3, -8}, {-8, 20, -6, 32, -6, 20, -8, 16},
                                      {3, -8, 2, -6, 6, -6, 2, -8}, {-8, 16, -8, 20, -6, 32, -6, 20},
                                      {2, -8, 3, -8, 2, -6, 6, -6}, {-6, 20, -8, 16, -8, 20, -6, 32}};
      Index N = 3 * nx * ny + 2 * nx + 2 * ny + 1;
      std::vector<Trip> t;
      Eigen::VectorXd diag = Eigen::VectorXd::Zero(N);
      for (Index j = 1; j <= ny; ++j)
        for (Index i = 1; i <= nx; ++i) {
          Index nn[8];
          nn[0] = 3 * j * nx + 2 * i + 2 * j + 1;
          nn[1] = nn[0] - 1;
          nn[2] = nn[1] - 1;
          nn[3] = (3 * j - 1) * nx + 2 * j + i - 1;
          nn[4] = 3 * (j - 1) * nx + 2 * i + 2 * j - 3;
          nn[5] = nn[4] + 1;
          nn[6] = nn[5] + 1;
          nn[7] = nn[3] + 1;
          double rho = 100 * uniform();
          for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 8; ++c) {
              double v = rho * em[r][c] / 45;
              t.emplace_back(nn[r] - 1, nn[c] - 1, v);
              if (r == c) diag(nn[r] - 1) += v;
            }
        }
      if (k == 1)
        for (auto& e : t) e = Trip(e.row(), e.col(), e.value() / diag(e.row()));
      return one(sparseOut(N, N, std::move(t)));
    }
    if (name == "normaldata" || name == "uniformdata" || name == "integerdata") {
      // Random data from a generator seeded with j, independent of the global generator.
      size_t base = name == "integerdata" ? 1 : 0;
      if (g.v.size() < base + 2) fail("the size and the seed j are required");
      double imin = 1, imax = 1;
      if (base) {
        std::vector<double> r = g.vec(0);
        if (r.size() == 1) {
          imax = r[0];
        } else if (r.size() == 2) {
          imin = r[0];
          imax = r[1];
        } else {
          fail("imax must be a scalar or a 2-vector");
        }
        if (imin != std::floor(imin) || imax != std::floor(imax) || !(-9e15 <= imin && imin <= imax && imax <= 9e15))
          fail("bad integer range");
      }
      Args sz;
      sz.v = Values(g.v.begin() + Index(base), g.v.end() - 1);
      Dims dims;
      if (sz.v.size() == 1) {
        for (double d : sz.vec(0)) {
          if (!(d >= 0) || d != std::floor(d)) fail("the size must be nonnegative integers");
          dims.push_back(Index(std::min(d, 9e15)));
        }
        if (dims.size() == 1) dims.push_back(dims[0]);
      } else if (!sz.v.empty()) {
        for (size_t k = 0; k < sz.v.size(); ++k) dims.push_back(sz.count(k, 0));
      }
      if (dims.size() < 2) fail("the size must be n, a size vector or m, n, ...");
      double seed = g.real(g.v.size() - 1, 0);
      if (!(seed >= 0) || seed != std::floor(seed)) fail("the seed j must be a nonnegative integer");
      checkSize(dims);
      std::mt19937_64 gen(static_cast<unsigned long long>(std::min(seed, 1.8e19)));
      Index total = 1;
      for (Index d : dims) total *= d;
      std::vector<double> A(static_cast<size_t>(total));
      for (double& x : A) {
        if (name == "normaldata")
          x = rnd::Normal()(gen);
        else if (name == "uniformdata")
          x = rnd::uniform(gen);
        else
          x = double(rnd::integer(int64_t(imin), int64_t(imax), gen));
      }
      return one(Array::make(ClassId::Double, dims, std::move(A)));
    }
    if (name == "randcolu" || name == "randcorr" || name == "randjorth")
      fail("'" + name + "' is not supported", "notSupported");
    (void)in;
    fail("unknown matrix '" + name + "'", "unknownMatrix");
  }

  static Values run(In& in, Values& a, int nargout) {
    if (a.empty()) raise("Not enough input arguments", "Eigenkleid:minrhs");
    if (!L::isText(a[0])) {
      // gallery(3) and gallery(5). Ref: Moler, Numerical Computing with MATLAB (2004).
      // https://doi.org/10.1137/1.9780898717952
      if (a.size() != 1 || !isArithmeticClass(a[0].classId()) || a[0].numel() != 1)
        fail("the first argument must be a matrix name, 3 or 5");
      double k = a[0].template elementAs<double>(0);
      MatD A;
      if (k == 3) {
        A.resize(3, 3);
        A << -149, -50, -154, 537, 180, 546, -27, -9, -25;
      } else if (k == 5) {
        A.resize(5, 5);
        A << -9, 11, -21, 63, -252, 70, -69, 141, -421, 1684, -575, 575, -1149, 3451, -13801, 3891, -3891, 7782, -23345,
            93365, 1024, -1024, 2048, -6144, 24572;
      } else {
        fail("the first argument must be a matrix name, 3 or 5");
      }
      return {dense(A)};
    }
    std::string name = a[0].text();
    for (char& ch : name) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    Args g;
    g.v.assign(a.begin() + 1, a.end());
    ClassId cls = ClassId::Double;
    if (!g.v.empty() && L::isText(g.v.back())) {
      std::string c = g.v.back().text();
      if (c == "single" || c == "double") {
        cls = c == "single" ? ClassId::Single : ClassId::Double;
        g.v.pop_back();
      }
    }
    if (g.v.empty())
      raise("gallery: the matrix '" + name + "' is unknown or needs more input arguments", "Eigenkleid:minrhs");
    Values out = make(in, name, g, nargout);
    if (cls == ClassId::Single) {
      if constexpr (Config::integers) {
        for (Array& x : out)
          if (x.isSparse())
            fail("sparse single matrices are not supported");
          else
            x = Ops<Config>::convert(x, ClassId::Single);
      } else {
        fail("single precision is disabled in this build");
      }
    }
    if (size_t(std::max(nargout, 1)) > out.size()) raise("Too many output arguments", "Eigenkleid:maxlhs");
    out.resize(size_t(std::max(nargout, 1)));
    return out;
  }
};

template <typename Config>
void Lib<Config>::registerGallery(In& in) {
  in.addFunction("gallery", [](In& in, Values& a, int nargout) { return Gallery<Config>::run(in, a, nargout); }, true);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryGallery_H
