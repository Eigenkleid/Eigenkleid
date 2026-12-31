// Eigenkleid: reusable matrix factorizations (decomposition).
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryDecomposition_H
#define Eigenkleid_LibraryDecomposition_H

#include <Eigen/Cholesky>
#include <Eigen/LU>
#include <Eigen/QR>
#include <Eigen/SparseCholesky>
#include <Eigen/SparseLU>
#include <mutex>

namespace Eigenkleid {
namespace internal {

// A factorization of one matrix that solves many systems.
template <typename Config>
struct Factorization {
  using O = Ops<Config>;
  Array matrix;
  std::string type;  // as given, or the one that was chosen
  bool lower = false, upper = false;
  double rcond = std::numeric_limits<double>::quiet_NaN();
  Eigen::Index rank = -1;
  std::function<Array(const Array&)> solve;

  Factorization(const Array& a, const std::string& t, bool useLower, bool useUpper)
      : matrix(a), type(t), lower(useLower), upper(useUpper) {
    if (Config::sparse && a.isSparse()) {
      if constexpr (Config::sparse) {
        if constexpr (Config::complex)
          if (a.isComplex()) {
            factorSparse<std::complex<double>>();
            return;
          }
        factorSparse<double>();
      }
      return;
    }
    O::withFloatType(a.classId(), a.isComplex(), [&](auto tag) -> Array {
      factorDense<decltype(tag)>();
      return Array();
    });
  }

 private:
  [[noreturn]] static void notDefinite() {
    raise("decomposition: the matrix must be Hermitian positive definite for the type 'chol'",
          "Eigenkleid:decomposition:notPositiveDefinite");
  }
  // Only the chosen triangle of A counts when a flag is given.
  template <typename T>
  Mat<T> triangleOnly(const Mat<T>& A, bool hermitian) const {
    if (!lower && !upper) return A;
    Mat<T> r = Mat<T>::Zero(A.rows(), A.cols());
    if (hermitian && lower)
      r = A.template selfadjointView<Eigen::Lower>();
    else if (hermitian)
      r = A.template selfadjointView<Eigen::Upper>();
    else if (lower)
      r.template triangularView<Eigen::Lower>() = A;
    else
      r.template triangularView<Eigen::Upper>() = A;
    return r;
  }
  template <typename T, typename F>
  void solveWith(F f, ClassId c) {
    solve = [f, c](const Array& b) {
      std::vector<T> tmp;
      const auto& B = asVector<T>(b, tmp);
      Mat<T> X = f(Mat<T>(Eigen::Map<const Mat<T>>(B.data(), b.rows(), b.cols())));
      Array r =
          Array::make(c, {X.rows(), X.cols()}, std::vector<T>(X.data(), X.data() + X.size()), is_complex<T>::value);
      r.narrowComplex();
      return r;
    };
  }
  // Defined outside the class: a compiler expands functions inside it in every file, even when they are extern.
  template <typename T>
  void factorDense();
  template <typename T>
  void factorSparse();
};

template <typename Config>
template <typename T>
void Factorization<Config>::factorDense() {
  using R = typename Eigen::NumTraits<T>::Real;
  const ClassId c = matrix.classId();
  std::vector<T> tmp;
  const auto& data = asVector<T>(matrix, tmp);
  Mat<T> A = Eigen::Map<const Mat<T>>(data.data(), matrix.rows(), matrix.cols());
  const bool square = A.rows() == A.cols();
  if (type == "auto") {
    const bool low = square && A.isLowerTriangular(R(0)), up = square && A.isUpperTriangular(R(0));
    if (!square)
      type = "qr";
    else if (low && up)
      type = "diagonal";
    else if (low || up)
      type = "triangular", lower = low, upper = up;
    else if (A == A.adjoint())
      type =
          (A.diagonal().real().array() > R(0)).all() && Eigen::LLT<Mat<T>>(A).info() == Eigen::Success ? "chol" : "ldl";
    else
      type = "lu";
  }
  if (type != "qr" && type != "cod" && !square)
    raise("decomposition: the matrix must be square for the type '" + type + "'", "Eigenkleid:decomposition:notSquare");
  auto ratio = [&](const auto& d) {
    const R most = d.size() ? d.cwiseAbs().maxCoeff() : R(1);
    return most > R(0) ? double((d.size() ? d.cwiseAbs().minCoeff() : R(1)) / most) : 0.0;
  };
  if (type == "diagonal") {
    auto d = std::make_shared<Mat<T>>(A.diagonal());
    rcond = ratio(*d);
    solveWith<T>([d](const Mat<T>& b) -> Mat<T> { return (b.array().colwise() / d->col(0).array()).matrix(); }, c);
  } else if (type == "triangular") {
    if (!lower && !upper) lower = A.isLowerTriangular(R(0)), upper = !lower;
    auto t = std::make_shared<Mat<T>>(triangleOnly<T>(A, false));
    rcond = ratio(t->diagonal().eval());
    const bool low = lower;
    solveWith<T>(
        [t, low](const Mat<T>& b) -> Mat<T> {
          if (low) return t->template triangularView<Eigen::Lower>().solve(b);
          return t->template triangularView<Eigen::Upper>().solve(b);
        },
        c);
  } else if (type == "chol") {
    A = triangleOnly<T>(A, true);
    auto f = std::make_shared<Eigen::LLT<Mat<T>>>(A);
    if (A != A.adjoint() || f->info() != Eigen::Success) notDefinite();
    rcond = A.size() ? double(f->rcond()) : 1;
    solveWith<T>([f](const Mat<T>& b) -> Mat<T> { return f->solve(b); }, c);
  } else if (type == "qr") {
    auto f = std::make_shared<Eigen::ColPivHouseholderQR<Mat<T>>>(A);
    rcond = ratio(f->matrixQR().diagonal().eval());
    rank = f->rank();
    solveWith<T>([f](const Mat<T>& b) -> Mat<T> { return f->solve(b); }, c);
  } else if (type == "cod") {
    auto f = std::make_shared<Eigen::CompleteOrthogonalDecomposition<Mat<T>>>(A);
    rcond = ratio(f->matrixQTZ().diagonal().head(f->rank()).eval());
    rank = f->rank();
    solveWith<T>([f](const Mat<T>& b) -> Mat<T> { return f->solve(b); }, c);
  } else {
    if (type == "ldl") A = triangleOnly<T>(A, true);
    auto f = std::make_shared<Eigen::PartialPivLU<Mat<T>>>(A);
    rcond = A.size() ? double(f->rcond()) : 1;
    solveWith<T>([f](const Mat<T>& b) -> Mat<T> { return f->solve(b); }, c);
  }
}

template <typename Config>
template <typename T>
void Factorization<Config>::factorSparse() {
  using Sp = SparseOps<Config>;
  SparseStorage<T> A = Sp::template storageAs<T>(matrix);
  A.makeCompressed();
  const bool hermitian = A.rows() == A.cols() && SparseStorage<T>(A - SparseStorage<T>(A.adjoint())).norm() == 0;
  if (type == "chol" || (type == "auto" && hermitian)) {
    if (lower || upper)
      A = triangleOnly<T>(Mat<T>(A), true).sparseView();
    else if (!hermitian)
      notDefinite();
    auto f =
        std::make_shared<Eigen::SimplicialLLT<SparseStorage<T>, Eigen::Lower, Eigen::AMDOrdering<Eigen::Index>>>(A);
    if (f->info() == Eigen::Success) {
      type = "chol";
      return solveWith<T>([f](const Mat<T>& b) -> Mat<T> { return f->solve(b); }, ClassId::Double);
    }
    if (type == "chol") notDefinite();
  }
  if (A.rows() != A.cols() || (type != "auto" && type != "lu" && type != "ldl" && type != "banded")) {
    matrix = matrix.full();
    return factorDense<T>();
  }
  if (type == "auto") type = "lu";
  auto f = std::make_shared<Eigen::SparseLU<SparseStorage<T>, Eigen::COLAMDOrdering<Eigen::Index>>>();
  f->compute(A);
  if (f->info() != Eigen::Success) {
    if (double(matrix.numel()) > maxElements())
      raise("Matrix is singular to working precision", "Eigenkleid:singularMatrix");
    matrix = matrix.full();
    return factorDense<T>();
  }
  solveWith<T>([f](const Mat<T>& b) -> Mat<T> { return f->solve(b); }, ClassId::Double);
}

template <typename Config>
struct DecompositionObject : HandleObject {
  using O = Ops<Config>;
  using F = Factorization<Config>;
  // The factorizations of A and of A'; the second one is made when b/A needs it.
  struct Shared {
    std::mutex mutex;
    std::shared_ptr<const F> of[2];
  };
  std::shared_ptr<Shared> shared = std::make_shared<Shared>();
  bool transposed = false, checkCondition = true;
  Array scale = Array::scalar(1);

  std::shared_ptr<const F> factor(bool adjoint) const {
    std::lock_guard<std::mutex> lock(shared->mutex);
    auto& f = shared->of[adjoint ? 1 : 0];
    if (!f) {
      const F& a = *shared->of[0];
      f = a.type == "chol" || a.type == "ldl"
              ? shared->of[0]
              : std::make_shared<const F>(O::transpose(a.matrix, true), a.type, a.upper, a.lower);
    }
    return f;
  }
  // The real or the imaginary part of a complex matrix.
  static Array part(const Array& b, bool imaginary) {
    std::vector<std::complex<double>> tmp;
    std::vector<double> r;
    for (const auto& z : asVector<std::complex<double>>(b, tmp)) r.push_back(imaginary ? z.imag() : z.real());
    Array out = Array::make(ClassId::Double, b.dims(), std::move(r));
    return b.is(ClassId::Single) ? O::convert(out, ClassId::Single) : out;
  }
  // x with M*x = b, for M = A or M = A'.
  Array solve(const Array& b, bool adjoint) const {
    const F& f = *factor(adjoint);
    if (!(b.is(ClassId::Double) || b.is(ClassId::Single) || b.is(ClassId::Logical)))
      raise("decomposition: the right-hand side must be a floating-point array", "Eigenkleid:decomposition:badInput");
    O::require2D(b, b);
    if (b.rows() != f.matrix.rows())
      raise("Matrix dimensions must agree: " + dimsText(f.matrix.dims()) + " and " + dimsText(b.dims()),
            "Eigenkleid:dimagree");
    const Array B = b.isSparse() ? b.full() : b;
    Array x;
    if constexpr (Config::complex) {
      if (B.isComplex() && !f.matrix.isComplex()) {
        const Array i = Array::make(ClassId::Double, {1, 1}, std::vector<std::complex<double>>{{0, 1}}, true);
        x = O::elementwise(syntax::Op::Add, f.solve(part(B, false)),
                           O::elementwise(syntax::Op::EMul, i, f.solve(part(B, true))));
      } else {
        x = f.solve(B);
      }
    } else {
      x = f.solve(B);
    }
    if (b.is(ClassId::Single) && !x.is(ClassId::Single)) x = O::convert(x, ClassId::Single);
    if constexpr (Config::sparse)
      if (b.isSparse() && shared->of[0]->matrix.isSparse()) x = SparseOps<Config>::fromDense(x);
    return x;
  }

  Dims size() const override {
    Dims d = shared->of[0]->matrix.dims();
    if (transposed) std::swap(d[0], d[1]);
    return d;
  }
  std::string className() const override { return "decomposition"; }
  bool isA(const std::string& n) const override { return n == className(); }
  Ptr ported(const std::function<Array(const Array&)>&) const override {
    return std::const_pointer_cast<HandleObject>(shared_from_this());
  }
  std::vector<std::string> properties() const override {
    return {"MatrixSize", "Type",     "CheckCondition", "Datatype", "IsConjugateTransposed",
            "IsReal",     "IsSparse", "ScaleFactor"};
  }
  bool property(const std::string& name, Array& out) const override {
    const F& f = *shared->of[0];
    if (name == "MatrixSize") {
      const Dims d = size();
      out = Array::make(ClassId::Double, {1, 2}, std::vector<double>{double(d[0]), double(d[1])});
    } else if (name == "Type") {
      out = Array::chars(f.type);
    } else if (name == "CheckCondition") {
      out = Array::logical(checkCondition);
    } else if (name == "Datatype") {
      out = Array::chars(className(f.matrix.classId()));
    } else if (name == "IsConjugateTransposed") {
      out = Array::logical(transposed);
    } else if (name == "IsReal") {
      out = Array::logical(!f.matrix.isComplex());
    } else if (name == "IsSparse") {
      out = Array::logical(f.matrix.isSparse());
    } else if (name == "ScaleFactor") {
      out = scale;
    } else if (name == "Rank" && f.rank >= 0) {
      out = Array::scalar(double(f.rank));
    } else {
      return false;
    }
    return true;
  }
  static std::string className(ClassId c) { return Eigenkleid::className(c); }

  std::shared_ptr<DecompositionObject> scaled(syntax::Op op, const Array& by) const {
    if (!isArithmeticClass(by.classId()) || !by.isScalar())
      raise("A decomposition can be multiplied or divided by a scalar only", "Eigenkleid:decomposition:badOperand");
    auto r = std::make_shared<DecompositionObject>(*this);
    r->scale = O::elementwise(op, scale, by);
    return r;
  }
  bool unary(syntax::Op op, const Array&, Array& out) const override {
    using syntax::Op;
    if (op == Op::Minus) {
      out = Array::object(scaled(Op::EMul, Array::scalar(-1)));
    } else if (op == Op::CTranspose) {
      auto r = std::make_shared<DecompositionObject>(*this);
      r->transposed = !transposed;
      r->scale = O::transpose(scale, true);
      out = Array::object(r);
    } else {
      return false;
    }
    return true;
  }
  bool binary(syntax::Op op, const Array& a, const Array& b, Array& out) const override {
    using syntax::Op;
    const bool first = a.is(ClassId::Object);
    if (first && b.is(ClassId::Object)) return false;
    if (first && op == Op::LDiv)
      out = O::elementwise(Op::EDiv, solve(b, transposed), scale);
    else if (!first && op == Op::Div)
      out = O::elementwise(Op::EDiv, O::transpose(solve(O::transpose(a, true), !transposed), true), scale);
    else if (op == Op::Mul)
      out = Array::object(scaled(Op::EMul, first ? b : a));
    else if (first && op == Op::Div)
      out = Array::object(scaled(Op::EDiv, b));
    else
      return false;
    return true;
  }
};

template <typename Config>
void Lib<Config>::registerDecomposition(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  def("decomposition", [](In&, Values& a, int) {
    nargs(a, 1, 13);
    const Array& A = a[0];
    if (!(A.is(ClassId::Double) || A.is(ClassId::Single)) || A.ndims() > 2)
      raise("decomposition: the first argument must be a floating-point matrix", "Eigenkleid:decomposition:badInput");
    std::vector<std::complex<double>> values;
    Array full = A;
    if constexpr (Config::sparse)
      if (A.isSparse()) full = SparseOps<Config>::values(A);
    for (const auto& z : asVector<std::complex<double>>(full, values))
      if (!std::isfinite(z.real()) || !std::isfinite(z.imag()))
        raise("decomposition: the matrix must be finite", "Eigenkleid:decomposition:badInput");
    static const std::set<std::string> types = {"auto", "qr",         "cod",        "lu",     "ldl",
                                                "chol", "triangular", "hessenberg", "banded", "diagonal"};
    auto o = std::make_shared<DecompositionObject<Config>>();
    std::string type = "auto";
    bool low = false, up = false;
    size_t k = 1;
    if (k < a.size() && isText(a[k]) && types.count(lower(text(a[k])))) type = lower(text(a[k++]));
    if (k < a.size() && isText(a[k]) && (lower(text(a[k])) == "upper" || lower(text(a[k])) == "lower")) {
      if (type != "chol" && type != "ldl" && type != "triangular")
        raise("decomposition: 'upper' and 'lower' need the type 'chol', 'ldl' or 'triangular'",
              "Eigenkleid:decomposition:badOption");
      low = lower(text(a[k++])) == "lower";
      up = !low;
    }
    for (; k < a.size(); k += 2) {
      const std::string name = lower(text(a[k], "Option"));
      if (k + 1 >= a.size()) raise("decomposition: '" + name + "' needs a value", "Eigenkleid:decomposition:badOption");
      if (name == "checkcondition")
        o->checkCondition = O::isTrue(a[k + 1]);
      else if (name != "ranktolerance" && name != "banddensity" && name != "ldlpivottolerance" &&
               name != "lupivottolerance")
        raise("decomposition: unknown type or option '" + name + "'", "Eigenkleid:decomposition:badOption");
      else
        raise("decomposition: the option '" + name + "' is not supported", "Eigenkleid:decomposition:notSupported");
    }
    o->shared->of[0] = std::make_shared<const Factorization<Config>>(A, type, low, up);
    return one(Array::object(o));
  });
  def("isIllConditioned", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    auto d = a[0].is(ClassId::Object) ? std::dynamic_pointer_cast<DecompositionObject<Config>>(a[0].object()) : nullptr;
    if (!d) raise("isIllConditioned: the argument must be a decomposition", "Eigenkleid:decomposition:badInput");
    const auto& f = *d->shared->of[0];
    if (std::isnan(f.rcond) && f.matrix.isSparse())
      raise("isIllConditioned is not supported for sparse factorizations", "Eigenkleid:decomposition:notSupported");
    return one(boolean(!(f.rcond >= (f.matrix.is(ClassId::Single) ? double(std::numeric_limits<float>::epsilon())
                                                                  : std::numeric_limits<double>::epsilon()))));
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryDecomposition_H
