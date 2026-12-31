// Eigenkleid: iterative solvers for linear systems (pcg, gmres) on dense, sparse or function-handle operators.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryIterative_H
#define Eigenkleid_LibraryIterative_H

#include <Eigen/LU>
#include <Eigen/SparseLU>
#include <functional>
#include <limits>

namespace Eigenkleid {
namespace internal {

// Thrown when a function handle returns complex values in a real solve; the solve restarts in complex arithmetic.
struct ComplexResult {};

// A linear operator x -> A*x or x -> M\x, and the setup of the solver arguments.
template <typename Config, typename T>
struct IterativeSystem {
  using In = Interpreter<Config>;
  using Vec = Eigen::Matrix<T, Eigen::Dynamic, 1>;
  using Op = std::function<bool(const Vec&, Vec&)>;
  using Sp = SparseOps<Config>;

  static Array toArray(const Vec& v) {
    Array out = Array::make(ClassId::Double, {v.size(), 1}, std::vector<T>(v.data(), v.data() + v.size()),
                            is_complex<T>::value);
    out.narrowComplex();
    return out;
  }
  static Vec toVec(const Array& a) {
    Array f = a.isSparse() ? a.full() : a;
    std::vector<T> tmp;
    const std::vector<T>& v = asVector<T>(f, tmp);
    return Eigen::Map<const Vec>(v.data(), Eigen::Index(v.size()));
  }
  // The result of a function handle: a numeric vector of n elements.
  static bool fromCall(const Array& r, Eigen::Index n, const char* fn, Vec& out) {
    if (!isArithmeticClass(r.classId()) || r.numel() != n)
      raise(std::string(fn) + ": the function must return a numeric vector with one element for each row of b",
            std::string("Eigenkleid:") + fn + ":badFunctionResult");
    if constexpr (!is_complex<T>::value)
      if (r.isComplex()) {
        if constexpr (Config::complex) throw ComplexResult();
        raise(std::string(fn) + ": the function returned complex values",
              std::string("Eigenkleid:") + fn + ":complexResult");
      }
    out = toVec(r);
    return out.allFinite();
  }
  static bool isOperatorArg(const Array& a) {
    return a.is(ClassId::FunctionHandle) || ((a.is(ClassId::Char) || a.is(ClassId::String)) && !a.isEmpty());
  }

  // A*x from a matrix or a function handle.
  static Op multiplier(In& in, const Array& a, Eigen::Index n, const char* fn) {
    if (isOperatorArg(a))
      return
          [&in, a, n, fn](const Vec& x, Vec& y) { return fromCall(in.callValue(a, {toArray(x)}, 1).at(0), n, fn, y); };
    if (a.rows() != n || a.cols() != n || a.ndims() != 2)
      raise(std::string(fn) + ": A must be a square matrix with as many rows as b",
            std::string("Eigenkleid:") + fn + ":nonSquareMatrix");
    if constexpr (Config::sparse) {
      if (a.isSparse()) {
        auto s = std::make_shared<SparseStorage<T>>(Sp::template storageAs<T>(a));
        return [s](const Vec& x, Vec& y) {
          y = (*s) * x;
          return true;
        };
      }
    }
    auto m = std::make_shared<Mat<T>>(Eigen::Map<const Mat<T>>(toVec(a).data(), n, n));
    return [m](const Vec& x, Vec& y) {
      y.noalias() = (*m) * x;
      return true;
    };
  }

  // M\x from a matrix or a function handle; an empty argument gives no operator. False marks a singular matrix.
  static bool preconditioner(In& in, const Array& a, Eigen::Index n, const char* fn, Op& op) {
    op = nullptr;
    if (a.isEmpty() && !isOperatorArg(a)) return true;
    if (isOperatorArg(a)) {
      op = [&in, a, n, fn](const Vec& x, Vec& y) { return fromCall(in.callValue(a, {toArray(x)}, 1).at(0), n, fn, y); };
      return true;
    }
    if (!isArithmeticClass(a.classId()) || a.rows() != n || a.cols() != n || a.ndims() != 2)
      raise(std::string(fn) + ": the preconditioner must be a square matrix of the size of A or a function handle",
            std::string("Eigenkleid:") + fn + ":wrongPrecSize");
    if constexpr (Config::sparse) {
      if (a.isSparse()) {
        auto lu = std::make_shared<Eigen::SparseLU<SparseStorage<T>, Eigen::COLAMDOrdering<Eigen::Index>>>();
        SparseStorage<T> s = Sp::template storageAs<T>(a);
        s.makeCompressed();
        lu->compute(s);
        if (lu->info() != Eigen::Success) return false;
        op = [lu](const Vec& x, Vec& y) {
          y = lu->solve(x);
          return y.allFinite();
        };
        return true;
      }
    }
    Mat<T> m = Eigen::Map<const Mat<T>>(toVec(a).data(), n, n);
    auto lu = std::make_shared<Eigen::PartialPivLU<Mat<T>>>(m);
    if (n > 0 && lu->matrixLU().diagonal().cwiseAbs().minCoeff() == 0) return false;
    op = [lu](const Vec& x, Vec& y) {
      y = lu->solve(x);
      return y.allFinite();
    };
    return true;
  }

  // The tolerance argument, or def when it is missing or empty.
  static double tolerance(In& in, const std::vector<Array>& a, size_t k, double def, const char* fn) {
    if (a.size() <= k || a[k].isEmpty()) return def;
    if (!isNumericClass(a[k].classId()) || a[k].numel() != 1 || a[k].isComplex())
      raise(std::string(fn) + ": tol must be a real scalar", std::string("Eigenkleid:") + fn + ":badTol");
    double tol = a[k].elementAs<double>(0);
    const double eps = std::numeric_limits<double>::epsilon();
    if (!(tol > eps)) {
      if (!std::isnan(tol) && tol != eps)
        in.printError("Warning: Input tol is smaller than eps and may not be achieved by " + std::string(fn) +
                      ". Using eps instead.\n");
      tol = eps;
    } else if (tol >= 1) {
      in.printError("Warning: Input tol is 1 or larger. Using 1 - eps instead.\n");
      tol = 1 - eps;
    }
    return tol;
  }
  // A count argument (maxit, restart), or def when it is missing or empty.
  static Eigen::Index iterations(const std::vector<Array>& a, size_t k, Eigen::Index def, const char* what,
                                 const char* fn) {
    if (a.size() <= k || a[k].isEmpty()) return def;
    const Array& v = a[k];
    double d = (isNumericClass(v.classId()) && v.numel() == 1 && !v.isComplex()) ? v.elementAs<double>(0) : -1;
    if (std::isinf(d) && d > 0) return std::numeric_limits<Eigen::Index>::max() / 4;
    if (!(d >= 0) || d != std::floor(d))
      raise(std::string(fn) + ": " + what + " must be a nonnegative integer",
            std::string("Eigenkleid:") + fn + ":badInt");
    return Eigen::Index(std::min(d, 9e15));
  }
  static Vec start(const std::vector<Array>& a, size_t k, Eigen::Index n, const char* fn) {
    if (a.size() <= k || a[k].isEmpty()) return Vec::Zero(n);
    if (!isArithmeticClass(a[k].classId()) || a[k].numel() != n)
      raise(std::string(fn) + ": x0 must be a vector with one element for each row of b",
            std::string("Eigenkleid:") + fn + ":wrongInitGuessSize");
    return toVec(a[k]);
  }
};

template <typename Config>
struct IterativeSolvers {
  using In = Interpreter<Config>;
  using Values = std::vector<Array>;
  using O = Ops<Config>;

  static constexpr int converged = 0, maxIterations = 1, badPreconditioner = 2, stagnated = 3, breakdown = 4;

  static bool complexInput(const Values& a) {
    if constexpr (!Config::complex) return false;
    for (const Array& x : a)
      if (isArithmeticClass(x.classId()) && x.isComplex()) return true;
    return false;
  }
  static Eigen::Index rightSide(const Values& a, const char* fn) {
    const Array& b = a[1];
    if (!isArithmeticClass(b.classId()) || b.is(ClassId::Char) || b.ndims() != 2 || b.cols() != 1)
      raise(std::string(fn) + ": b must be a numeric column vector", std::string("Eigenkleid:") + fn + ":badRhs");
    if (!isOperatorArg(a[0]) && (!isArithmeticClass(a[0].classId()) || a[0].is(ClassId::Char)))
      raise(std::string(fn) + ": A must be a numeric matrix or a function handle",
            std::string("Eigenkleid:") + fn + ":badMatrix");
    return b.rows();
  }
  static bool isOperatorArg(const Array& a) {
    return a.is(ClassId::FunctionHandle) || ((a.is(ClassId::Char) || a.is(ClassId::String)) && !a.isEmpty());
  }
  template <typename T>
  static T conjOf(const T& v) {
    if constexpr (is_complex<T>::value)
      return std::conj(v);
    else
      return v;
  }

  static std::string reason(int flag) {
    switch (flag) {
      case maxIterations:
        return "because the maximum number of iterations was reached";
      case badPreconditioner:
        return "because the system involving the preconditioner was ill conditioned";
      case stagnated:
        return "because the method stagnated";
      default:
        return "because a scalar quantity became too small or too large to continue computing";
    }
  }
  static void warn(In& in, const char* fn, int flag, const std::string& at, double tol, const std::string& got,
                   double relres) {
    std::string msg = std::string(fn) + " stopped at iteration " + at +
                      " without converging to the desired tolerance " + O::numberText(tol) + "\n" + reason(flag) +
                      ".\nThe iterate returned (number " + got + ") has relative residual " + O::numberText(relres) +
                      ".";
    in.printError("Warning: " + msg + "\n");
  }

  // pcg(A, b, tol, maxit, M1, M2, x0): preconditioned conjugate gradients for Hermitian positive definite A.
  // Ref: Hestenes & Stiefel, J. Res. NBS 49 (1952); preconditioned: Barrett et al., Templates (1994) Fig. 2.5.
  // https://doi.org/10.6028/jres.049.044 https://doi.org/10.1137/1.9781611971538
  template <typename T>
  static Values pcg(In& in, Values& a, int nargout) {
    using S = IterativeSystem<Config, T>;
    using Vec = typename S::Vec;
    const char* fn = "pcg";
    Eigen::Index n = rightSide(a, fn);
    auto A = S::multiplier(in, a[0], n, fn);
    double tol = S::tolerance(in, a, 2, 1e-6, fn);
    Eigen::Index maxit = S::iterations(a, 3, std::min<Eigen::Index>(n, 20), "maxit", fn);
    typename S::Op M1, M2;
    bool precOk = S::preconditioner(in, a.size() > 4 ? a[4] : Array(), n, fn, M1) &&
                  S::preconditioner(in, a.size() > 5 ? a[5] : Array(), n, fn, M2);
    Vec b = S::toVec(a[1]), x = S::start(a, 6, n, fn);
    const double eps = std::numeric_limits<double>::epsilon();

    double n2b = b.norm();
    std::vector<double> resvec;
    int flag = maxIterations;
    Eigen::Index iter = 0;
    double relres = 0;
    auto finish = [&](const Vec& xr) {
      Values out{S::toArray(xr), Array::scalar(double(flag)), Array::scalar(relres), Array::scalar(double(iter))};
      out.push_back(Array::make(ClassId::Double, {Eigen::Index(resvec.size()), 1}, std::move(resvec)));
      if (nargout < 2 && flag != converged) warn(in, fn, flag, std::to_string(iter), tol, std::to_string(iter), relres);
      out.resize(size_t(std::max(nargout, 1)));
      return out;
    };
    if (n2b == 0) {
      flag = converged;
      resvec.push_back(0);
      return finish(Vec::Zero(n));
    }
    Vec r(n), q(n), y(n), z(n), p(n);
    if (!A(x, q)) {
      flag = breakdown;
      relres = std::numeric_limits<double>::quiet_NaN();
      resvec.push_back(relres);
      return finish(x);
    }
    r = b - q;
    double normr = r.norm(), tolb = tol * n2b;
    resvec.push_back(normr);
    if (normr <= tolb) {
      flag = converged;
      relres = normr / n2b;
      return finish(x);
    }
    if (!precOk) {
      flag = badPreconditioner;
      relres = normr / n2b;
      return finish(x);
    }
    Vec xmin = x;
    double normrmin = normr;
    Eigen::Index imin = 0, stag = 0, moresteps = 0;
    T rho(1), rho1;
    for (Eigen::Index ii = 1; ii <= maxit; ++ii) {
      bool ok = true;
      if (M1)
        ok = M1(r, y);
      else
        y = r;
      if (ok && M2)
        ok = M2(y, z);
      else if (ok)
        z = y;
      if (!ok) {
        flag = badPreconditioner;
        iter = ii;
        break;
      }
      rho1 = rho;
      rho = r.dot(z);
      if (rho == T(0) || !std::isfinite(std::abs(rho))) {
        flag = breakdown;
        iter = ii;
        break;
      }
      if (ii == 1) {
        p = z;
      } else {
        T beta = rho / rho1;
        if (beta == T(0) || !std::isfinite(std::abs(beta))) {
          flag = breakdown;
          iter = ii;
          break;
        }
        p = z + beta * p;
      }
      if (!A(p, q)) {
        flag = breakdown;
        iter = ii;
        break;
      }
      T pq = p.dot(q);
      if (!(std::real(pq) > 0) || !std::isfinite(std::abs(pq))) {
        flag = breakdown;
        iter = ii;
        break;
      }
      T alpha = rho / pq;
      if (!std::isfinite(std::abs(alpha))) {
        flag = breakdown;
        iter = ii;
        break;
      }
      stag = (std::abs(alpha) * p.norm() < eps * x.norm()) ? stag + 1 : 0;
      x += alpha * p;
      r -= alpha * q;
      normr = r.norm();
      resvec.push_back(normr);
      iter = ii;
      if (normr <= tolb || stag >= 3 || moresteps > 0) {
        if (!A(x, q)) {
          flag = breakdown;
          break;
        }
        r = b - q;
        normr = r.norm();
        resvec.back() = normr;
        if (normr <= tolb) {
          flag = converged;
          break;
        }
        if (stag >= 3 && moresteps == 0) stag = 0;
        if (++moresteps >= 5) {
          flag = stagnated;
          break;
        }
      }
      if (normr < normrmin) {
        normrmin = normr;
        xmin = x;
        imin = ii;
      }
      if (stag >= 3) {
        flag = stagnated;
        break;
      }
    }
    if (flag == converged) {
      relres = normr / n2b;
      return finish(x);
    }
    // Not converged: return the iterate with the smallest residual.
    if (!A(xmin, q)) q.setConstant(T(std::numeric_limits<double>::quiet_NaN()));
    double normrxmin = (b - q).norm();
    if (normrxmin <= normr || !std::isfinite(normr)) {
      x = xmin;
      iter = imin;
      normr = normrxmin;
    }
    relres = normr / n2b;
    return finish(x);
  }

  // bicgstab(A, b, tol, maxit, M1, M2, x0): biconjugate gradients stabilized, right preconditioned; iter counts
  // half iterations. Ref: van der Vorst, SIAM J. Sci. Stat. Comput. 13 (1992); Barrett et al., Templates (1994)
  // Fig. 2.10.
  // https://doi.org/10.1137/0913035 https://doi.org/10.1137/1.9781611971538
  template <typename T>
  static Values bicgstab(In& in, Values& a, int nargout) {
    using S = IterativeSystem<Config, T>;
    using Vec = typename S::Vec;
    const char* fn = "bicgstab";
    Eigen::Index n = rightSide(a, fn);
    auto A = S::multiplier(in, a[0], n, fn);
    double tol = S::tolerance(in, a, 2, 1e-6, fn);
    Eigen::Index maxit = S::iterations(a, 3, std::min<Eigen::Index>(n, 20), "maxit", fn);
    typename S::Op M1, M2;
    bool precOk = S::preconditioner(in, a.size() > 4 ? a[4] : Array(), n, fn, M1) &&
                  S::preconditioner(in, a.size() > 5 ? a[5] : Array(), n, fn, M2);
    Vec b = S::toVec(a[1]), x = S::start(a, 6, n, fn);
    const double eps = std::numeric_limits<double>::epsilon();

    double n2b = b.norm();
    std::vector<double> resvec;
    int flag = maxIterations;
    double iter = 0, relres = 0;
    auto finish = [&](const Vec& xr) {
      Values out{S::toArray(xr), Array::scalar(double(flag)), Array::scalar(relres), Array::scalar(iter)};
      out.push_back(Array::make(ClassId::Double, {Eigen::Index(resvec.size()), 1}, std::move(resvec)));
      if (nargout < 2 && flag != converged) warn(in, fn, flag, O::numberText(iter), tol, O::numberText(iter), relres);
      out.resize(size_t(std::max(nargout, 1)));
      return out;
    };
    auto precondition = [&](const Vec& v, Vec& z) {
      Vec y;
      if (M1) {
        if (!M1(v, y)) return false;
      } else {
        y = v;
      }
      if (M2) return M2(y, z);
      z = y;
      return true;
    };
    if (n2b == 0) {
      flag = converged;
      resvec.push_back(0);
      return finish(Vec::Zero(n));
    }
    Vec r(n), q(n);
    if (!A(x, q)) {
      flag = breakdown;
      relres = std::numeric_limits<double>::quiet_NaN();
      resvec.push_back(relres);
      return finish(x);
    }
    r = b - q;
    double normr = r.norm(), tolb = tol * n2b;
    resvec.push_back(normr);
    if (normr <= tolb) {
      flag = converged;
      relres = normr / n2b;
      return finish(x);
    }
    if (!precOk) {
      flag = badPreconditioner;
      relres = normr / n2b;
      return finish(x);
    }
    Vec rt = r, p(n), v = Vec::Zero(n), ph(n), sh(n), s(n), t(n), xhalf(n), xmin = x;
    double normrmin = normr, imin = 0;
    T rho(1), rho1, alpha(1), omega(1);
    Eigen::Index stag = 0;
    // True residual of a candidate; converged when it meets the tolerance.
    auto check = [&](const Vec& xc, double& nr) {
      if (!A(xc, q)) return false;
      nr = (b - q).norm();
      return nr <= tolb;
    };
    auto track = [&](const Vec& xc, double nr, double at) {
      if (nr < normrmin) {
        normrmin = nr;
        xmin = xc;
        imin = at;
      }
    };
    for (Eigen::Index ii = 1; ii <= maxit; ++ii) {
      rho1 = rho;
      rho = rt.dot(r);
      if (rho == T(0) || !std::isfinite(std::abs(rho))) {
        flag = breakdown;
        break;
      }
      if (ii == 1) {
        p = r;
      } else {
        T beta = (rho / rho1) * (alpha / omega);
        if (beta == T(0) || !std::isfinite(std::abs(beta))) {
          flag = breakdown;
          break;
        }
        p = r + beta * (p - omega * v);
      }
      if (!precondition(p, ph)) {
        flag = badPreconditioner;
        break;
      }
      if (!A(ph, v)) {
        flag = breakdown;
        break;
      }
      T rtv = rt.dot(v);
      if (rtv == T(0) || !std::isfinite(std::abs(rtv))) {
        flag = breakdown;
        break;
      }
      alpha = rho / rtv;
      if (!std::isfinite(std::abs(alpha))) {
        flag = breakdown;
        break;
      }
      s = r - alpha * v;
      xhalf = x + alpha * ph;
      normr = s.norm();
      resvec.push_back(normr);
      bool smallStep = std::abs(alpha) * ph.norm() < eps * x.norm();
      if (normr <= tolb) {
        double nt;
        if (check(xhalf, nt)) {
          x = xhalf;
          normr = nt;
          iter = double(ii) - 0.5;
          flag = converged;
          break;
        }
      }
      track(xhalf, normr, double(ii) - 0.5);
      if (!precondition(s, sh)) {
        flag = badPreconditioner;
        break;
      }
      if (!A(sh, t)) {
        flag = breakdown;
        break;
      }
      double tt = t.squaredNorm();
      if (tt == 0 || !std::isfinite(tt)) {
        flag = breakdown;
        break;
      }
      omega = t.dot(s) / T(tt);
      if (omega == T(0) || !std::isfinite(std::abs(omega))) {
        flag = breakdown;
        break;
      }
      smallStep = smallStep && std::abs(omega) * sh.norm() < eps * xhalf.norm();
      x = xhalf + omega * sh;
      r = s - omega * t;
      normr = r.norm();
      resvec.push_back(normr);
      if (normr <= tolb) {
        double nt;
        if (check(x, nt)) {
          normr = nt;
          iter = double(ii);
          flag = converged;
          break;
        }
      }
      track(x, normr, double(ii));
      stag = smallStep ? stag + 1 : 0;
      if (stag >= 3) {
        flag = stagnated;
        break;
      }
    }
    if (flag == converged) {
      relres = normr / n2b;
      return finish(x);
    }
    // Not converged: the iterate with the smallest residual.
    double nr;
    check(xmin, nr);
    iter = imin;
    relres = nr / n2b;
    return finish(xmin);
  }

  // gmres(A, b, restart, tol, maxit, M1, M2, x0): restarted GMRES with left preconditioning M = M1*M2.
  // Ref: Saad & Schultz, SIAM J. Sci. Stat. Comput. 7 (1986); Givens form: Saad, Iterative Methods (2003) Alg. 6.9.
  // https://doi.org/10.1137/0907058 https://doi.org/10.1137/1.9780898718003
  template <typename T>
  static Values gmres(In& in, Values& a, int nargout) {
    using S = IterativeSystem<Config, T>;
    using Vec = typename S::Vec;
    const char* fn = "gmres";
    Eigen::Index n = rightSide(a, fn);
    auto A = S::multiplier(in, a[0], n, fn);
    Eigen::Index restart = S::iterations(a, 2, n, "restart", fn);
    if (restart == 0) raise("gmres: restart must be a positive integer", "Eigenkleid:gmres:badInt");
    bool restarted = restart < n;
    double tol = S::tolerance(in, a, 3, 1e-6, fn);
    Eigen::Index maxit = S::iterations(
        a, 4, restarted ? std::min<Eigen::Index>((n + restart - 1) / restart, 10) : std::min<Eigen::Index>(n, 10),
        "maxit", fn);
    Eigen::Index outerMax = restarted ? maxit : std::min<Eigen::Index>(maxit, 1);
    Eigen::Index innerMax = restarted ? restart : std::min(maxit, n);
    typename S::Op M1, M2;
    bool precOk = S::preconditioner(in, a.size() > 5 ? a[5] : Array(), n, fn, M1) &&
                  S::preconditioner(in, a.size() > 6 ? a[6] : Array(), n, fn, M2);
    Vec b = S::toVec(a[1]), x = S::start(a, 7, n, fn);
    const double eps = std::numeric_limits<double>::epsilon();

    std::vector<double> resvec;
    int flag = maxIterations;
    Eigen::Index outer = 0, inner = 0;
    double relres = 0;
    auto finish = [&](const Vec& xr) {
      Values out{S::toArray(xr), Array::scalar(double(flag)), Array::scalar(relres),
                 Array::make(ClassId::Double, {1, 2}, std::vector<double>{double(outer), double(inner)})};
      out.push_back(Array::make(ClassId::Double, {Eigen::Index(resvec.size()), 1}, std::move(resvec)));
      if (nargout < 2 && flag != converged) {
        std::string at = "(" + std::to_string(outer) + ", " + std::to_string(inner) + ")";
        warn(in, fn, flag, at, tol, at, relres);
      }
      out.resize(size_t(std::max(nargout, 1)));
      return out;
    };
    // z = M\v with M = M1*M2; false when a preconditioner solve fails.
    auto precondition = [&](const Vec& v, Vec& z) {
      Vec y;
      if (M1) {
        if (!M1(v, y)) return false;
      } else {
        y = v;
      }
      if (M2) return M2(y, z);
      z = y;
      return true;
    };
    if (b.norm() == 0) {
      flag = converged;
      resvec.push_back(0);
      return finish(Vec::Zero(n));
    }
    Vec w(n), q(n), r(n), Mb(n);
    if (!precOk || !precondition(b, Mb)) {
      flag = badPreconditioner;
      relres = std::numeric_limits<double>::quiet_NaN();
      resvec.push_back(relres);
      return finish(x);
    }
    double n2Mb = Mb.norm(), tolb = tol * n2Mb;
    // The preconditioned residual of x; false when an operator fails.
    auto residual = [&](const Vec& xv, Vec& rv) {
      if (!A(xv, q)) return false;
      return precondition(b - q, rv);
    };
    if (!residual(x, r)) {
      flag = breakdown;
      relres = std::numeric_limits<double>::quiet_NaN();
      resvec.push_back(relres);
      return finish(x);
    }
    double normr = r.norm();
    resvec.push_back(normr);
    if (normr <= tolb) {
      flag = converged;
      relres = normr / n2Mb;
      return finish(x);
    }
    Mat<T> V(n, innerMax + 1), H = Mat<T>::Zero(innerMax + 1, innerMax);
    std::vector<double> c(static_cast<size_t>(innerMax));
    std::vector<T> s(static_cast<size_t>(innerMax));
    Vec g(innerMax + 1);
    Eigen::Index stag = 0;
    for (outer = 1; outer <= outerMax; ++outer) {
      V.col(0) = r / normr;
      g.setZero();
      g(0) = T(normr);
      H.setZero();
      Eigen::Index k = 0;
      bool done = false;
      for (Eigen::Index j = 0; j < innerMax; ++j) {
        if (!A(V.col(j), q) || !precondition(q, w)) {
          flag = j == 0 ? badPreconditioner : breakdown;
          done = true;
          break;
        }
        // Modified Gram-Schmidt twice. Ref: Giraud et al., Numer. Math. 101 (2005).
        // https://doi.org/10.1007/s00211-005-0615-4
        for (int pass = 0; pass < 2; ++pass)
          for (Eigen::Index i = 0; i <= j; ++i) {
            T h = V.col(i).dot(w);
            H(i, j) += h;
            w -= h * V.col(i);
          }
        double hnext = w.norm();
        H(j + 1, j) = T(hnext);
        if (hnext != 0) V.col(j + 1) = w / hnext;
        for (Eigen::Index i = 0; i < j; ++i) {
          T h0 = H(i, j), h1 = H(i + 1, j);
          H(i, j) = c[size_t(i)] * h0 + s[size_t(i)] * h1;
          H(i + 1, j) = -conjOf(s[size_t(i)]) * h0 + c[size_t(i)] * h1;
        }
        T hj = H(j, j);
        double ah = std::abs(hj), nrm = std::hypot(ah, hnext);
        if (nrm == 0) {
          flag = breakdown;
          done = true;
          break;
        }
        c[size_t(j)] = ah == 0 ? 0.0 : ah / nrm;
        s[size_t(j)] = ah == 0 ? T(1) : (hj / ah) * T(hnext) / nrm;
        H(j, j) = c[size_t(j)] * hj + s[size_t(j)] * T(hnext);
        H(j + 1, j) = T(0);
        g(j + 1) = -conjOf(s[size_t(j)]) * g(j);
        g(j) = c[size_t(j)] * g(j);
        k = j + 1;
        inner = k;
        double est = std::abs(g(j + 1));
        resvec.push_back(est);
        if (est <= tolb || hnext == 0) break;
      }
      if (k > 0) {
        Vec yk = H.topLeftCorner(k, k).template triangularView<Eigen::Upper>().solve(g.head(k));
        Vec dx = V.leftCols(k) * yk;
        if (!dx.allFinite()) {
          flag = breakdown;
          break;
        }
        stag = dx.norm() < eps * x.norm() ? stag + 1 : 0;
        x += dx;
      }
      if (!residual(x, r)) {
        flag = breakdown;
        break;
      }
      normr = r.norm();
      if (normr <= tolb) {
        flag = converged;
        break;
      }
      if (done) break;
      if (stag >= 3) {
        flag = stagnated;
        break;
      }
    }
    outer = std::min(outer, outerMax);
    relres = normr / n2Mb;
    return finish(x);
  }

  static constexpr int methodPcg = 0, methodGmres = 1, methodBicgstab = 2;

  template <typename T>
  static Values dispatch(In& in, Values& a, int nargout, int method) {
    if (method == methodGmres) return gmres<T>(in, a, nargout);
    if (method == methodBicgstab) return bicgstab<T>(in, a, nargout);
    return pcg<T>(in, a, nargout);
  }

  static Values solve(In& in, Values& a, int nargout, int method) {
    if constexpr (Config::complex) {
      if (!complexInput(a)) {
        try {
          return dispatch<double>(in, a, nargout, method);
        } catch (const ComplexResult&) {
        }
      }
      return dispatch<std::complex<double>>(in, a, nargout, method);
    } else {
      return dispatch<double>(in, a, nargout, method);
    }
  }

  static Values run(In& in, Values& a, int nargout, int method, size_t maxArgs) {
    if (a.size() < 2) raise("Not enough input arguments", "Eigenkleid:minrhs");
    if (a.size() > maxArgs) raise("Too many input arguments", "Eigenkleid:maxrhs");
    if (nargout > 5) raise("Too many output arguments", "Eigenkleid:maxlhs");
    Values out = solve(in, a, nargout, method);
    if constexpr (Config::integers)
      if (a[0].is(ClassId::Single) || a[1].is(ClassId::Single)) out[0] = O::convert(out[0], ClassId::Single);
    return out;
  }
};

template <typename Config>
void Lib<Config>::registerIterative(In& in) {
  using Is = IterativeSolvers<Config>;
  in.addFunction("pcg", [](In& in, Values& a, int nargout) { return Is::run(in, a, nargout, Is::methodPcg, 7); }, true);
  in.addFunction(
      "gmres", [](In& in, Values& a, int nargout) { return Is::run(in, a, nargout, Is::methodGmres, 8); }, true);
  in.addFunction(
      "bicgstab", [](In& in, Values& a, int nargout) { return Is::run(in, a, nargout, Is::methodBicgstab, 7); }, true);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryIterative_H
