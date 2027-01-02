// Eigenkleid: builtins for classes, construction, shape, cells, structs, errors and the workspace.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryCore_H
#define Eigenkleid_LibraryCore_H

namespace Eigenkleid {
namespace internal {

template <typename Config>
void Lib<Config>::registerCore(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  // ---- classes ----
  def("class", [](In& in, Values& a, int) {
    if constexpr (Config::classdef && Config::containers)
      if (a.size() > 1) return one(in.objectFromStruct(a[0], text(a[1], "Class name"), Values(a.begin() + 2, a.end())));
    (void)in;
    nargs(a, 1, 1);
    return one(Array::chars(a[0].className()));
  });
  def("isa", [](In& in, Values& a, int) {
    nargs(a, 2, 2);
    if (a[1].is(ClassId::Cell)) {  // one answer for each name
      std::vector<uint8_t> all;
      for (const Array& n : a[1].data<Array>()) all.push_back(O::isTrue(in.callLibrary("isa", {a[0], n}, 1).at(0)));
      return one(Array::make(ClassId::Logical, a[1].dims(), std::move(all)));
    }
    std::string n = text(a[1], "Class name");
    ClassId c = a[0].classId();
    bool r =
        n == a[0].className() || (n == "numeric" && isNumericClass(c)) || (n == "float" && isFloatClass(c)) ||
        (n == "integer" && isIntegerClass(c)) ||
        (c == ClassId::Object && !a[0].data<ObjectPtr>().empty() && a[0].object()->allAre(a[0].data<ObjectPtr>(), n));
    return one(boolean(r));
  });
  // exit and quit, with a code and 'force'. quit('cancel') does nothing: it is for scripts that run at the end
  // of a session, and there are none.
  for (const char* name : {"exit", "quit"})
    def(name, [name](In& in, Values& a, int) -> Values {
      nargs(a, 0, 2);
      const std::string who = name;
      double code = 0;
      size_t k = 0;
      if (!a.empty() && !isText(a[0])) {
        code = a[k].numel() == 1 && isNumericClass(a[k].classId()) && !a[k].isComplex() ? num(a[k]) : 0.5;
        if (code != std::floor(code) || !(std::abs(code) <= 2147483647))
          raise(who + ": the exit code must be an integer", "Eigenkleid:" + who + ":badCode");
        ++k;
      }
      if (k < a.size()) {
        const std::string option = isText(a[k]) ? lower(a[k].text()) : "";
        if (a.size() > k + 1 || (option != "force" && (option != "cancel" || k > 0)))
          raise(who + ": the inputs are an exit code and 'force', or 'cancel'", "Eigenkleid:" + who + ":badOption");
        if (option == "cancel") return {};
      }
      if constexpr (Config::parallel)
        if (in.worker())
          raise(who + ": a worker of a pool cannot end the program; this ends its task only",
                "Eigenkleid:" + who + ":onWorker");
      throw ExitRequest(int(code));
    });
  if constexpr (Config::handles) {
    def("onCleanup", [](In& in, Values& a, int) {
      nargs(a, 1, 1);
      if (!a[0].is(ClassId::FunctionHandle))
        raise("onCleanup: the argument must be a function handle", "Eigenkleid:onCleanup:notHandle");
      return one(in.makeCleanup(a[0]));
    });
    def("cancel", [](In&, Values& a, int) -> Values {
      nargs(a, 1, 1);
      auto* c = a[0].is(ClassId::Object) ? dynamic_cast<CleanupObject*>(a[0].object().get()) : nullptr;
      if (!c) raise("cancel: the argument must be an onCleanup object", "Eigenkleid:cancel:badType");
      c->cancelled = true;
      return {};
    });
  }
  def("isobject", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(a[0].is(ClassId::Object) || a[0].is(ClassId::String)));
  });
  auto converter = [&](const char* name, ClassId c) {
    def(name, [c](In&, Values& a, int) {
      nargs(a, c != ClassId::Char, c == ClassId::Char ? 1 << 20 : 1);
      requireClassEnabled(c);
      if (c == ClassId::Char && a.size() == 1 && a[0].isInline()) return one(Array::chars(a[0].handle()->text));
      if (c == ClassId::Char && (a.size() != 1 || a[0].is(ClassId::Cell))) {
        std::vector<std::u16string> rows;
        for (const Array& x : a) appendCharRows(x, a.size() > 1, rows);
        return one(charRows(rows));
      }
      if (c == ClassId::Char && a[0].is(ClassId::String)) return one(charRows(a[0].data<std::string>()));
      if (a[0].is(ClassId::String) && c == ClassId::Double) {
        std::vector<double> v;
        for (const auto& s : a[0].data<std::string>()) {
          char* end = nullptr;
          double d = std::strtod(s.c_str(), &end);
          v.push_back(end && *end == 0 && !s.empty() ? d : std::numeric_limits<double>::quiet_NaN());
        }
        return one(Array::make(ClassId::Double, a[0].dims(), std::move(v)));
      }
      return one(O::convert(a[0], c));
    });
  };
  converter("double", ClassId::Double);
  converter("logical", ClassId::Logical);
  converter("char", ClassId::Char);
  if constexpr (Config::integers) {
    converter("single", ClassId::Single);
    converter("int8", ClassId::Int8);
    converter("uint8", ClassId::UInt8);
    converter("int16", ClassId::Int16);
    converter("uint16", ClassId::UInt16);
    converter("int32", ClassId::Int32);
    converter("uint32", ClassId::UInt32);
    converter("int64", ClassId::Int64);
    converter("uint64", ClassId::UInt64);
  }
  def("cast", [](In&, Values& a, int) {
    nargs(a, 2, 3);
    if (a.size() == 3) {
      if (text(a[1], "Option") != "like") raise("cast: the option must be 'like'", "Eigenkleid:cast:badOption");
      Array r = O::convert(a[0], a[2].classId());
      if constexpr (Config::complex)
        if (a[2].isComplex() && !r.isComplex())
          r = O::convert(Array::make(ClassId::Double, r.dims(), r.convertedTo<std::complex<double>>(), true),
                         r.classId());
      return one(r);
    }
    ClassId c;
    if (!classFromName(text(a[1], "Class name"), c)) raise("Invalid class name");
    requireClassEnabled(c);
    return one(O::convert(a[0], c));
  });
  auto is = [&](const char* name, std::function<bool(const Array&)> f) {
    def(name, [f](In&, Values& a, int) {
      nargs(a, 1, 1);
      return one(boolean(f(a[0])));
    });
  };
  is("isnumeric", [](const Array& x) { return isNumericClass(x.classId()); });
  is("isfloat", [](const Array& x) { return isFloatClass(x.classId()); });
  is("isinteger", [](const Array& x) { return isIntegerClass(x.classId()); });
  is("islogical", [](const Array& x) { return x.is(ClassId::Logical); });
  is("ischar", [](const Array& x) { return x.is(ClassId::Char); });
  is("iscell", [](const Array& x) { return x.is(ClassId::Cell); });
  is("isstruct", [](const Array& x) { return x.is(ClassId::Struct); });
  is("isstring", [](const Array& x) { return x.is(ClassId::String); });
  is("isreal", [](const Array& x) { return isArithmeticClass(x.classId()) && !x.isComplex(); });
  // The size of an object such as containers.Map can change while an array refers to it.
  static const auto shownDims = [](const Array& x) {
    Dims d = x.dims();
    if (x.is(ClassId::Object) && x.data<ObjectPtr>().size() == 1 && x.data<ObjectPtr>()[0]) x.object()->changingSize(d);
    return d;
  };
  is("isempty",
     [](const Array& x) { return x.isEmpty() || (x.is(ClassId::Object) && productOf(shownDims(x), 0) == 0); });
  is("isscalar", [](const Array& x) { return x.numel() == 1; });
  is("isvector", [](const Array& x) { return x.ndims() == 2 && (x.rows() == 1 || x.cols() == 1); });
  is("isrow", [](const Array& x) { return x.ndims() == 2 && x.rows() == 1; });
  is("iscolumn", [](const Array& x) { return x.ndims() == 2 && x.cols() == 1; });
  is("ismatrix", [](const Array& x) { return x.ndims() == 2; });
  is("issquare", [](const Array& x) { return x.ndims() == 2 && x.rows() == x.cols(); });
  is("is_function_handle", [](const Array& x) { return x.className() == "function_handle"; });
  is("iscellstr", [](const Array& x) {
    if (!x.is(ClassId::Cell)) return false;
    for (const Array& e : x.data<Array>())
      if (!(e.is(ClassId::Char) && (e.rows() <= 1 || e.isEmpty()))) return false;
    return true;
  });

  // ---- constants ----
  auto constant = [&](const char* name, double v) {
    def(name, [v](In&, Values& a, int) {
      ClassId c = ClassId::Double;
      bool cplx;
      Dims d = sizeArgs(a, 0, c, cplx);
      if (!isFloatClass(c)) raise("Class must be 'double' or 'single'");
      return one(filled(c, d, v));
    });
  };
  constant("pi", 3.141592653589793238462643383279502884);
  constant("Inf", std::numeric_limits<double>::infinity());
  constant("inf", std::numeric_limits<double>::infinity());
  constant("NaN", std::numeric_limits<double>::quiet_NaN());
  constant("nan", std::numeric_limits<double>::quiet_NaN());
  def("eps", [](In&, Values& a, int) {
    if (a.size() == 1 && isText(a[0])) {
      std::string n = a[0].text();
      return one(n == "single" ? O::convert(number(double(std::numeric_limits<float>::epsilon())), ClassId::Single)
                               : number(std::numeric_limits<double>::epsilon()));
    }
    if (a.size() == 1 && isArithmeticClass(a[0].classId()) && !isFloatClass(a[0].classId()))
      raise("Class must be 'single' or 'double'", "Eigenkleid:eps:invalidClass");
    if (a.size() == 1 && isFloatClass(a[0].classId())) {
      bool single = a[0].is(ClassId::Single);
      std::vector<double> v;
      for (double x : a[0].convertedTo<double>()) {
        x = std::abs(x);
        if (!std::isfinite(x)) {
          v.push_back(std::numeric_limits<double>::quiet_NaN());
          continue;
        }
        int e;
        std::frexp(x == 0
                       ? (single ? std::numeric_limits<float>::denorm_min() : std::numeric_limits<double>::denorm_min())
                       : x,
                   &e);
        double r = single ? std::ldexp(1.0, std::max(e - 24, -149)) : std::ldexp(1.0, std::max(e - 53, -1074));
        if (x == 0)
          r = single ? double(std::numeric_limits<float>::denorm_min()) : std::numeric_limits<double>::denorm_min();
        v.push_back(r);
      }
      Array r = Array::make(ClassId::Double, a[0].dims(), std::move(v));
      return one(single ? O::convert(r, ClassId::Single) : r);
    }
    ClassId c = ClassId::Double;
    bool cplx;
    Dims d = sizeArgs(a, 0, c, cplx);
    return one(filled(
        c, d,
        c == ClassId::Single ? double(std::numeric_limits<float>::epsilon()) : std::numeric_limits<double>::epsilon()));
  });
  auto limit = [&](const char* name, bool isMax, bool real) {
    def(name, [isMax, real](In&, Values& a, int) {
      bool like = a.size() == 2 && isText(a[0]) && a[0].text() == "like";
      if (!like) nargs(a, 0, 1);
      std::string n = a.empty() ? (real ? "double" : "int32")
                                : (like ? a[1].className() : (isText(a[0]) ? a[0].text() : a[0].className()));
      ClassId c;
      if (!classFromName(n, c)) raise("Invalid class name '" + n + "'");
      if (real) {
        if (c == ClassId::Single)
          return one(O::convert(
              number(isMax ? double(std::numeric_limits<float>::max()) : double(std::numeric_limits<float>::min())),
              c));
        if (c != ClassId::Double) raise("Class must be 'double' or 'single'");
        return one(number(isMax ? std::numeric_limits<double>::max() : std::numeric_limits<double>::min()));
      }
      if (!isIntegerClass(c)) raise("Class must be an integer class");
      Array r = Array::zeros(c, {1, 1});
      r.visitArithmetic([&](auto tag) {
        using T = decltype(tag);
        r.mutableData<T>()[0] = isMax ? std::numeric_limits<T>::max() : std::numeric_limits<T>::min();
        return 0;
      });
      return one(r);
    });
  };
  limit("intmax", true, false);
  limit("intmin", false, false);
  limit("realmax", true, true);
  limit("realmin", false, true);
  def("flintmax", [](In&, Values& a, int) {
    bool like = a.size() == 2 && isText(a[0]) && a[0].text() == "like";
    if (!like) nargs(a, 0, 1);
    std::string n = a.empty()                      ? "double"
                    : like                         ? a[1].className()
                    : isFloatClass(a[0].classId()) ? a[0].className()
                                                   : text(a[0], "Class name");
    if (n != "double" && n != "single")
      raise("Class must be 'double' or 'single'", "Eigenkleid:flintmax:invalidClassName");
    bool single = n == "single";
    return one(single ? O::convert(number(16777216.0), ClassId::Single) : number(9007199254740992.0));
  });
  if constexpr (Config::complex) {
    for (const char* n : {"i", "j", "1i", "1j"})
      def(n, [](In&, Values& a, int) {
        nargs(a, 0, 0);
        return one(Array::complexScalar({0, 1}));
      });
  }
  for (int value = 0; value < 2; ++value)
    def(value ? "true" : "false", [value](In&, Values& a, int) {
      ClassId c = ClassId::Logical;
      bool cplx;
      Dims d = sizeArgs(a, 0, c, cplx);
      if (c != ClassId::Logical) raise("The class of the result must be logical", "Eigenkleid:invalidClassName");
      return one(filled(ClassId::Logical, d, value));
    });

  // ---- construction ----
  auto fill = [&](const char* name, double v) {
    def(name, [v](In&, Values& a, int) {
      ClassId c = ClassId::Double;
      bool cplx;
      Dims d = sizeArgs(a, 0, c, cplx);
      if (!isArithmeticClass(c)) raise(std::string("Class '") + className(c) + "' is not supported");
      return one(filled(c, d, v, cplx));
    });
  };
  fill("zeros", 0);
  fill("ones", 1);
  // double.empty(0, 3) and others: an array of a built-in class without elements. double.zeros(2, 3) is zeros(2, 3,
  // 'double') in RunMat.
  for (const char* n : {"double", "single", "logical", "int8", "uint8", "int16", "uint16", "int32", "uint32", "int64",
                        "uint64", "char", "cell", "struct", "string", "datetime", "duration", "categorical", "table"}) {
    const std::string cls = n;
    def((cls + ".empty").c_str(), [cls](In& in, Values& a, int) {
      ClassId c = ClassId::Double;
      bool cplx;
      const Dims d = a.empty() ? Dims{0, 0} : sizeArgs(a, 0, c, cplx);
      if (numelOf(d) != 0) raise("One of the sizes of an empty array must be 0", "Eigenkleid:class:emptyMustBeZero");
      if (cls == "struct") return one(Array::structArray(d, {}));
      if (cls == "cell") return one(Array::make(ClassId::Cell, d, std::vector<Array>()));
      if (cls == "string") return one(Array::make(ClassId::String, d, std::vector<std::string>()));
      if (cls == "char") return one(Array::zeros(ClassId::Char, d));
      const Array zero = Array::zeros(ClassId::Double, d);
      if (cls == "datetime") return in.callLibrary("NaT", {in.callLibrary("size", {zero}, 1).at(0)}, 1);
      if (cls == "table") {
        if (d != Dims{0, 0}) raise("table.empty: only the size 0-by-0 is supported", "Eigenkleid:table:emptySize");
        return in.callLibrary("table", {}, 1);
      }
      if (cls == "duration") return in.callLibrary("seconds", {zero}, 1);
      if (cls == "categorical") return in.callLibrary("categorical", {zero}, 1);
      return in.callLibrary(cls, {zero}, 1);
    });
  }
  for (const char* n :
       {"double", "single", "logical", "int8", "uint8", "int16", "uint16", "int32", "uint32", "int64", "uint64"}) {
    const std::string cls = n;
    def((cls + ".zeros").c_str(), [cls](In& in, Values& a, int) {
      Values b = a;
      b.push_back(Array::chars(cls));
      return in.callLibrary("zeros", b, 1);
    });
  }
  def("eye", [](In&, Values& a, int) {
    ClassId c = ClassId::Double;
    bool cplx;
    Dims d = sizeArgs(a, 0, c, cplx);
    if (d.size() > 2) raise("N-dimensional arrays are not supported by eye");
    Array r = Array::zeros(c, d, cplx);
    r.visitArithmetic([&](auto tag) {
      using T = decltype(tag);
      auto& v = r.mutableData<T>();
      for (Eigen::Index k = 0; k < std::min(d[0], d[1]); ++k) v[size_t(k + k * d[0])] = T(1);
      return 0;
    });
    return one(r);
  });
  def("cell", [](In&, Values& a, int) {
    if constexpr (!Config::containers) raise("Cell arrays are disabled in this build");
    ClassId c = ClassId::Cell;
    bool cplx;
    if (a.empty()) return one(Array::cell({0, 0}));
    return one(Array::cell(sizeArgs(a, 0, c, cplx)));
  });
  def("linspace", [](In&, Values& a, int) {
    nargs(a, 2, 3);
    if (a[0].numel() != 1 || a[1].numel() != 1) raise("Inputs must be scalars", "Eigenkleid:linspace:scalarInputs");
    Eigen::Index n =
        a.size() > 2 && a[2].isEmpty() ? 1
        : a.size() > 2
            ? count(a[2].numel() == 1 ? number(std::floor(num(a[2], "Number of points"))) : a[2], "Number of points")
            : 100;
    checkSize({n});
    auto grid = [n](double lo, double hi, bool symmetric) {
      std::vector<double> v(static_cast<size_t>(n));
      const double step = (hi - lo) / double(std::max<Eigen::Index>(n - 1, 1));
      const bool mirror = symmetric && std::isfinite(hi);
      const bool whole = lo == hi || (std::isfinite(lo) && std::isfinite(hi));
      if (lo == hi) {
        std::fill(v.begin(), v.end(), lo);
      } else if (!whole) {
        std::fill(v.begin(), v.end(), std::numeric_limits<double>::quiet_NaN());
      } else if (mirror) {
        for (Eigen::Index k = 0; k < n; ++k) v[size_t(k)] = double(2 * k - (n - 1)) * (hi / double(n - 1));
      } else {
        const Eigen::Index half = (n + 1) / 2;
        addSteps(lo, step, 0, half, v.data());
        addSteps(hi, step, half - (n - 1), n - half, v.data() + half);
      }
      if (n % 2 == 1)
        v[size_t(n / 2)] = symmetric  ? 0
                           : lo == hi ? lo
                           : whole    ? (lo + hi) / 2
                                      : std::numeric_limits<double>::quiet_NaN();
      if (n > 0) v.front() = lo;
      if (n > 0) v.back() = hi;
      return v;
    };
    const bool single = a[0].is(ClassId::Single) || a[1].is(ClassId::Single);
    auto finish = [&](Array r) { return one(single ? O::convert(r, ClassId::Single) : r); };
    if constexpr (Config::complex)
      if (a[0].isComplex() || a[1].isComplex()) {
        const auto lo = a[0].elementAs<std::complex<double>>(0), hi = a[1].elementAs<std::complex<double>>(0);
        const std::vector<double> re = grid(lo.real(), hi.real(), lo == -hi),
                                  im = grid(lo.imag(), hi.imag(), lo == -hi);
        std::vector<std::complex<double>> z;
        for (size_t k = 0; k < re.size(); ++k) z.emplace_back(re[k], im[k]);
        return finish(Array::make(ClassId::Double, {1, n}, std::move(z), true));
      }
    return finish(Array::make(ClassId::Double, {1, n}, grid(num(a[0]), num(a[1]), num(a[0]) == -num(a[1]))));
  });
  def("colon", [](In& in, Values& a, int) {
    nargs(a, 2, 3);
    for (const Array& x : a)  // the objects that have ranges did not accept these values
      if (arrayObject(x))
        raise("Colon operands must be numeric, char or logical, not " + x.className(), "Eigenkleid:colon:badType");
    std::string code = a.size() == 2 ? "__a:__c" : "__a:__b:__c";
    in.setVar("__a", a[0]);
    if (a.size() == 3) in.setVar("__b", a[1]);
    in.setVar("__c", a.back());
    Values r = in.evalString(code, 1);
    in.clearVar("__a");
    in.clearVar("__b");
    in.clearVar("__c");
    return r;
  });
  if constexpr (Config::complex) {
    def("complex", [](In&, Values& a, int) {
      nargs(a, 1, 2);
      if (a.size() == 1 && a[0].isComplex()) return one(a[0]);
      Array re = a[0], im = a.size() > 1 ? a[1] : Array::scalar(0);
      for (const Array* p : {&re, &im})
        if (!isArithmeticClass(p->classId()) || p->isComplex())
          raise("Inputs to complex must be real numeric arrays", "Eigenkleid:complex:invalidInput");
      if constexpr (Config::integers)
        if (isIntegerClass(re.classId()) || isIntegerClass(im.classId())) {
          const ClassId c = isIntegerClass(re.classId()) ? re.classId() : im.classId();
          for (Array* p : {&re, &im}) {
            if (p->classId() != c && !(p->is(ClassId::Double) && p->numel() == 1))
              raise("The parts of complex integers must have the same class, or one of them is a scalar double",
                    "Eigenkleid:complex:mixedClasses");
            *p = O::convert(*p, c);
          }
          if (re.dims() != im.dims() && re.numel() != 1 && im.numel() != 1)
            raise("The parts of complex numbers must have the same size, or one of them is a scalar",
                  "Eigenkleid:dimagree");
          const Dims d = re.numel() == 1 ? im.dims() : re.dims();
          for (Array* p : {&re, &im})
            if (p->dims() != d) *p = X::gather(*p, std::vector<Eigen::Index>(size_t(numelOf(d)), 0), d);
          return one(Array::complexInteger(re, im));
        }
      Dims d;
      std::vector<std::complex<double>> v =
          broadcast<std::complex<double>>(re.convertedTo<double>(), re.dims(), im.convertedTo<double>(), im.dims(), d,
                                          "complex", [](double x, double y) { return std::complex<double>(x, y); });
      Array z = Array::make(ClassId::Double, d, std::move(v), true);
      if (re.is(ClassId::Single) || im.is(ClassId::Single)) {
        Array s = Array::make(ClassId::Single, z.dims(), z.convertedTo<std::complex<float>>(), true);
        return one(s);
      }
      return one(z);
    });
  }

  // ---- shape ----
  def("size", [](In&, Values& a, int nargout) {
    nargs(a, 1, 1 + 16);
    if (a[0].is(ClassId::Object)) {
      const Dims d = shownDims(a[0]);
      if (d != a[0].dims()) a[0] = Array::zeros(ClassId::Logical, d);
    }
    const Array& x = a[0];
    if (a.size() >= 2) {
      Values out;
      std::vector<double> v;
      for (size_t k = 1; k < a.size(); ++k)
        for (double d : a[k].convertedTo<double>()) v.push_back(double(x.dim(size_t(dimArg(Array::scalar(d))))));
      if (nargout <= 1) return one(Array::make(ClassId::Double, {1, Eigen::Index(v.size())}, std::move(v)));
      if (size_t(nargout) != v.size())
        raise("The number of outputs must match the number of requested dimensions", "Eigenkleid:size:nargoutMismatch");
      for (double d : v) out.push_back(number(d));
      return out;
    }
    if (nargout <= 1) {
      std::vector<double> v;
      for (Eigen::Index d : x.dims()) v.push_back(double(d));
      Eigen::Index n = Eigen::Index(v.size());
      return one(Array::make(ClassId::Double, {1, n}, std::move(v)));
    }
    Values out;
    for (int k = 0; k < nargout; ++k) {
      Eigen::Index d = x.dim(size_t(k));
      if (k == nargout - 1)
        for (size_t j = size_t(k) + 1; j < x.dims().size(); ++j) d *= x.dims()[j];
      out.push_back(number(double(d)));
    }
    return out;
  });
  def("numel", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    if (a.size() == 1) return one(number(double(a[0].numel())));
    // The number of elements that the subscripts after the array select.
    double n = 1;
    for (size_t k = 1; k < a.size(); ++k) {
      if (isText(a[k]) && a[k].text() == ":") {
        const Dims d = Indexing<Config>::effectiveDims(a[0].dims(), a.size() - 1);
        n *= double(d[k - 1]);
      } else {
        n *= double(a[k].numel());
      }
    }
    return one(number(n));
  });
  def("length", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    Eigen::Index m = 0;
    const Dims dims = shownDims(a[0]);
    for (Eigen::Index d : dims) m = std::max(m, d);
    return one(number(a[0].isEmpty() || productOf(dims, 0) == 0 ? 0.0 : double(m)));
  });
  def("ndims", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(number(a[0].ndims()));
  });
  def("reshape", [](In&, Values& a, int) {
    nargs(a, 2, 64);
    Array x = a[0];
    Dims d;
    int unknown = -1;
    if (a.size() == 2) {
      if (a[1].numel() < 2)
        raise("Size vector must have at least two elements", "Eigenkleid:getReshapeDims:sizeVector");
      for (double v : a[1].convertedTo<double>()) d.push_back(count(number(v)));
    } else {
      for (size_t k = 1; k < a.size(); ++k) {
        if (a[k].isEmpty()) {
          if (unknown >= 0) raise("Size can only have one unknown dimension", "Eigenkleid:getReshapeDims:unknownDim");
          unknown = int(k - 1);
          d.push_back(1);
        } else {
          d.push_back(count(a[k]));
        }
      }
    }
    if (unknown >= 0) {
      Eigen::Index p = numelOf(d);
      if (p == 0 || x.numel() % p)
        raise("Product of known dimensions, " + std::to_string(p) + ", not divisible into total number of elements, " +
                  std::to_string(x.numel()),
              "Eigenkleid:getReshapeDims:notDivisible");
      d[size_t(unknown)] = x.numel() / p;
    }
    if (numelOf(d) != x.numel())
      raise(
          "Number of elements must not change. Use [] as one of the size inputs to automatically calculate the "
          "appropriate size for that dimension",
          "Eigenkleid:getReshapeDims:notSameNumel");
    x.reshape(d);
    return one(x);
  });
  // Raises the size error for a result with this number of elements, before the work.
  def("el_checkcount", [](In&, Values& a, int) -> Values {
    checkCount(num(a.at(0), "Count"));
    return {};
  });
  def("repmat", [](In& in, Values& a, int nargout) {
    nargs(a, 2, 64);
    if (In::objectOf(a[0]) && in.hasMethod(a[0], "subsref") && in.hasMethod(a[0], "size"))
      return in.callLibrary("el_repmatobject", a, nargout);
    const Array& x = a[0];
    Dims rep;
    if (a.size() == 2) {
      if (a[1].numel() == 1) {
        Eigen::Index n = count(a[1]);
        rep = {n, n};
      } else {
        for (double v : a[1].convertedTo<double>()) rep.push_back(count(number(v)));
      }
    } else {
      for (size_t k = 1; k < a.size(); ++k) rep.push_back(count(a[k]));
    }
    size_t nd = std::max(rep.size(), x.dims().size());
    Dims out(nd);
    for (size_t k = 0; k < nd; ++k) out[k] = numelOf({x.dim(k), k < rep.size() ? rep[k] : 1});
    checkSize(out);
    std::vector<Eigen::Index> src(static_cast<size_t>(numelOf(out)));
    std::vector<Eigen::Index> sub(nd, 0);
    for (size_t t = 0; t < src.size(); ++t) {
      Eigen::Index lin = 0, stride = 1;
      for (size_t k = 0; k < nd; ++k) {
        lin += (sub[k] % x.dim(k)) * stride;
        stride *= x.dim(k);
      }
      src[t] = lin;
      for (size_t k = 0; k < nd; ++k) {
        if (++sub[k] < out[k]) break;
        sub[k] = 0;
      }
    }
    if (out.size() < 2) out.push_back(1);
    return one(X::gather(x, src, out));
  });
  auto catFn = [&](const char* name, int fixed) {
    def(name, [fixed](In& in, Values& a, int) {
      if (fixed) return one(in.join(fixed, a));
      nargs(a, 1, size_t(-1));
      const int d = int(dimArg(a[0])) + 1;
      if (d == int(mostDims)) raise("cat: the dimension is too large", "Eigenkleid:cat:badDimension");
      return one(in.join(d, Values(a.begin() + 1, a.end())));
    });
  };
  catFn("horzcat", 2);
  catFn("vertcat", 1);
  catFn("cat", 0);
  def("permute", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    const Array& x = a[0];
    std::vector<size_t> perm;
    for (double v : a[1].convertedTo<double>()) {
      if (!(v >= 1 && v <= 1e9)) raise("ORDER contains an invalid permutation index", "Eigenkleid:permute:badIndex");
      perm.push_back(size_t(v) - 1);
    }
    size_t nd = std::max(perm.size(), x.dims().size());
    if (perm.size() < x.dims().size())
      raise("ORDER must have at least N elements for an N-D array", "Eigenkleid:permute:tooFewIndices");
    std::vector<bool> seen(nd, false);
    for (size_t p : perm) {
      if (p >= nd || seen[p]) raise("ORDER contains an invalid permutation index", "Eigenkleid:permute:badIndex");
      seen[p] = true;
    }
    Dims out(nd);
    for (size_t k = 0; k < nd; ++k) out[k] = x.dim(perm[k]);
    std::vector<Eigen::Index> stride(nd, 1);
    for (size_t k = 1; k < nd; ++k) stride[k] = stride[k - 1] * x.dim(k - 1);
    std::vector<Eigen::Index> src(static_cast<size_t>(numelOf(out))), sub(nd, 0);
    for (size_t t = 0; t < src.size(); ++t) {
      Eigen::Index lin = 0;
      for (size_t k = 0; k < nd; ++k) lin += sub[k] * stride[perm[k]];
      src[t] = lin;
      for (size_t k = 0; k < nd; ++k) {
        if (++sub[k] < out[k]) break;
        sub[k] = 0;
      }
    }
    return one(X::gather(x, src, out));
  });
  def("squeeze", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    Array x = a[0];
    if (x.ndims() <= 2) return one(x);
    Dims d;
    for (Eigen::Index v : x.dims())
      if (v != 1) d.push_back(v);
    if (d.size() == 1) d.push_back(1);
    x.reshape(d);
    return one(x);
  });
  def("fliplr", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(flip(a[0], 1));
  });
  def("flipud", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(flip(a[0], 0));
  });
  def("flip", [](In&, Values& a, int) {
    nargs(a, 1, 2);
    return one(flip(a[0], a.size() > 1 ? dimArg(a[1]) : defaultDim(a[0])));
  });
  // [n, k] = histc(x, edges, dim): the count of values in each bin [edges(i), edges(i+1)); the last bin has the values
  // that are equal to the last edge.
  def("histc", [](In&, Values& a, int) -> Values {
    nargs(a, 2, 3);
    for (size_t k = 0; k < 2; ++k)
      if (!(isArithmeticClass(a[k].classId()) || a[k].is(ClassId::Logical) || a[k].is(ClassId::Char)) ||
          a[k].isComplex())
        raise("histc: the values and the edges must be real", "Eigenkleid:histc:badInput");
    const Array x = a[0].isSparse() ? a[0].full() : a[0];
    const std::vector<double> v = x.template convertedTo<double>(),
                              edges = (a[1].isSparse() ? a[1].full() : a[1]).template convertedTo<double>();
    if (std::any_of(edges.begin(), edges.end(), [](double e) { return std::isnan(e); }) ||
        !std::is_sorted(edges.begin(), edges.end()))
      raise("histc: the edges must not decrease", "Eigenkleid:histc:badEdges");
    size_t dim = size_t(defaultDim(x));
    if (a.size() > 2) {
      const double d = num(a[2], "Dimension");
      if (!(d >= 1 && d == std::floor(d) && d <= x.ndims()))
        raise("histc: the dimension must be one of the dimensions of the values", "Eigenkleid:histc:badDimension");
      dim = size_t(d) - 1;
    }
    Dims dx = x.dims(), dn = dx;
    const Eigen::Index length = dn[dim], bins = Eigen::Index(edges.size());
    dn[dim] = bins;
    Eigen::Index pre = 1;
    for (size_t k = 0; k < dim; ++k) pre *= dn[k];
    Array n = Array::zeros(ClassId::Double, dn);
    std::vector<double>& counts = n.template mutableData<double>();
    std::vector<double> bin(v.size(), 0);
    const auto countBlock = [&, pre, length, bins](size_t from, size_t to) {
      const double *const e0 = edges.data(), *const e1 = e0 + edges.size();
      for (size_t k = from; k < to; ++k) {
        const double x = v[k];
        if (bins == 0 || !(x >= *e0 && x <= e1[-1])) continue;
        const Eigen::Index b = std::upper_bound(e0, e1, x) - e0 - 1;
        const Eigen::Index i = Eigen::Index(k) % pre, slab = Eigen::Index(k) / (pre * length);
        bin[k] = double(b + 1);
        ++counts[size_t(i + pre * (b + bins * slab))];
      }
    };
    for (size_t k = 0; k < v.size(); k += 65536, pollInterrupt()) countBlock(k, std::min(v.size(), k + 65536));
    return {n, Array::make(ClassId::Double, dx, std::move(bin))};
  });
  def("circshift", [](In&, Values& a, int) {
    nargs(a, 2, 3);
    const Array& x = a[0];
    if (!isArithmeticClass(a[1].classId()) || a[1].isComplex() || !a[1].isVector() || a[1].isEmpty())
      raise("Shift must be a scalar or a vector of integers", "Eigenkleid:circshift:invalidShift");
    std::vector<double> shifts = a[1].convertedTo<double>();
    for (double s : shifts)
      if (s != std::floor(s) || !std::isfinite(s))
        raise("Shift must be a scalar or a vector of integers", "Eigenkleid:circshift:invalidShift");
    if (a.size() > 2 && shifts.size() != 1)
      raise("Shift must be a scalar when a dimension is given", "Eigenkleid:circshift:invalidShift");
    if (a.size() == 2 && shifts.size() > std::max<size_t>(x.dims().size(), 2))
      raise("Shift vector must not be longer than the number of dimensions", "Eigenkleid:circshift:invalidShift");
    size_t dim0 = a.size() > 2 ? dimArg(a[2]) : (shifts.size() == 1 ? defaultDim(x) : 0);
    size_t nd = std::max(x.dims().size(), dim0 + shifts.size());
    std::vector<Eigen::Index> sh(nd, 0);
    for (size_t k = 0; k < shifts.size(); ++k) {
      const double n = double(std::max<Eigen::Index>(x.dim(dim0 + k), 1));
      sh[dim0 + k] = Eigen::Index(std::fmod(shifts[k], n));
    }
    std::vector<Eigen::Index> stride(nd, 1), sub(nd, 0);
    for (size_t k = 1; k < nd; ++k) stride[k] = stride[k - 1] * x.dim(k - 1);
    std::vector<Eigen::Index> src(static_cast<size_t>(x.numel()));
    for (size_t t = 0; t < src.size(); ++t) {
      Eigen::Index lin = 0;
      for (size_t k = 0; k < nd; ++k) {
        Eigen::Index n = x.dim(k);
        Eigen::Index s = n ? (((sub[k] - sh[k]) % n) + n) % n : 0;
        lin += s * stride[k];
      }
      src[t] = lin;
      for (size_t k = 0; k < nd; ++k) {
        if (++sub[k] < x.dim(k)) break;
        sub[k] = 0;
      }
    }
    return one(X::gather(x, src, x.dims()));
  });
  def("transpose", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(O::transpose(a[0], false));
  });
  def("ctranspose", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    return one(O::transpose(a[0], true));
  });

  // ---- cells ----
  if constexpr (Config::containers) {
    def("num2cell", [](In& in, Values& a, int) {
      nargs(a, 1, 2);
      if (a.size() == 2) return in.callLibrary("el_num2cell", a, 1);
      const Array& x = a[0];
      std::vector<Array> v;
      for (Eigen::Index k = 0; k < x.numel(); ++k) {
        internal::Subscript s;
        s.idx = {k};
        s.shape = {1, 1};
        v.push_back(X::index(x, {s}));
        v.back().narrowComplex();
      }
      return one(Array::make(ClassId::Cell, x.dims(), std::move(v)));
    });
    def("cell2mat", [](In& in, Values& a, int) {
      nargs(a, 1, 1);
      const Array& c = a[0];
      if (c.is(ClassId::Double) && c.isEmpty()) return one(Array());
      if (!c.is(ClassId::Cell)) raise("cell2mat: input must be a cell array");
      if (c.isEmpty()) return one(Array::make(ClassId::Double, c.dims(), std::vector<double>()));
      {
        const auto& e = c.data<Array>();
        bool anyCell = false, anyStruct = false, anyOther = false;
        for (const Array& v : e) {
          anyCell = anyCell || v.is(ClassId::Cell);
          anyStruct = anyStruct || v.is(ClassId::Struct);
          anyOther = anyOther || !(v.is(ClassId::Cell) || v.is(ClassId::Struct));
        }
        if (int(anyCell) + int(anyStruct) + int(anyOther) > 1)
          raise("cell2mat: wrong type elements or mixed cells, structs, and matrices",
                "Eigenkleid:cell2mat:MixedDataTypes");
      }
      if (c.ndims() > 2) return in.callLibrary("el_cell2mat", a, 1);
      std::vector<Array> rows;
      for (Eigen::Index r = 0; r < c.rows(); ++r) {
        std::vector<Array> items;
        for (Eigen::Index k = 0; k < c.cols(); ++k) items.push_back(c.data<Array>()[size_t(r + k * c.rows())]);
        rows.push_back(O::cat(2, items));
      }
      return one(O::cat(1, rows));
    });
    def("cellfun", [](In& in, Values& a, int nargout) {
      nargs(a, 2, size_t(-1));
      Array fn = a[0];
      std::vector<Array> inputs;
      size_t k = 1;
      for (; k < a.size(); ++k) {
        if (isText(a[k]) && k > 1) break;
        inputs.push_back(a[k]);
      }
      // The functions given by name take a string array too; its elements are string scalars.
      if (isText(fn))
        for (size_t j = 1; j < k; ++j)
          if (a[j].is(ClassId::String)) {
            std::vector<Array> c;
            for (const std::string& t : a[j].data<std::string>()) c.push_back(Array::string(t));
            a[j] = inputs[j - 1] = Array::make(ClassId::Cell, a[j].dims(), std::move(c));
          }
      // The forms cellfun('size', c, k) and cellfun('isclass', c, name).
      if (isText(fn) && a[1].is(ClassId::Cell) && (fn.text() == "size" || fn.text() == "isclass")) {
        if (a.size() != 3)
          raise("cellfun: '" + fn.text() + "' needs a cell array and one more argument", "Eigenkleid:cellfun:badInput");
        const bool size = fn.text() == "size";
        const size_t dim = size ? dimArg(a[2]) : 0;
        const std::string name = size ? "" : text(a[2], "Class name");
        std::vector<double> v;
        for (const Array& e : a[1].data<Array>())
          v.push_back(size ? double(dim < e.dims().size() ? e.dims()[dim] : 1) : double(e.className() == name));
        const Array r = Array::make(ClassId::Double, a[1].dims(), std::move(v));
        return one(size ? r : O::convert(r, ClassId::Logical));
      }
      Values opts(a.begin() + std::ptrdiff_t(k), a.end());
      if (isText(fn)) {
        std::string n = fn.text();
        if (n == "prodofsize" && opts.empty()) n = "numel";
        // The tests give a logical array also for an empty cell array.
        const bool test = n == "isempty" || n == "islogical" || n == "isreal";
        if (test && opts.empty() && inputs.size() == 1 && inputs[0].is(ClassId::Cell) && inputs[0].isEmpty())
          return one(Array::zeros(ClassId::Logical, inputs[0].dims()));
        fn = in.namedHandle(n);
      }
      return applyEach(in, fn, inputs, true, nargout, opts);
    });
    def("iscellstr", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (!a[0].is(ClassId::Cell)) return one(boolean(false));
      for (const Array& e : a[0].data<Array>())
        if (!e.is(ClassId::Char) || (e.rows() > 1)) return one(boolean(false));
      return one(boolean(true));
    });
    def("cellstr", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      const Array& x = a[0];
      if (x.is(ClassId::Cell)) return one(x);
      if (x.is(ClassId::String)) return one(cellOfStrings(x.data<std::string>(), x.dims()));
      if (!x.is(ClassId::Char))
        raise("cellstr: input must be a char array, string array or cell array of character vectors");
      std::vector<std::string> rows;
      const auto& d = x.data<char16_t>();
      for (Eigen::Index r = 0; r < x.rows(); ++r) {
        std::u16string s;
        for (Eigen::Index c = 0; c < x.cols(); ++c) s.push_back(d[size_t(r + c * x.rows())]);
        while (!s.empty() && (s.back() == u' ' || s.back() == 0)) s.pop_back();
        rows.push_back(utf16To8(s.data(), s.size()));
      }
      if (x.isEmpty() && x.rows() == 0) rows.push_back("");
      return one(cellOfStrings(rows, {Eigen::Index(rows.size()), 1}));
    });
  }
  def("arrayfun", [](In& in, Values& a, int nargout) {
    nargs(a, 2, size_t(-1));
    std::vector<Array> inputs;
    size_t k = 1;
    for (; k < a.size(); ++k) {
      if (k > 1 && (isEachOption(a[k]) || (isText(a[k]) && a[k].numel() != a[1].numel()))) break;
      inputs.push_back(a[k]);
    }
    Array fn = isText(a[0]) ? in.namedHandle(a[0].text()) : a[0];
    return applyEach(in, fn, inputs, false, nargout, Values(a.begin() + std::ptrdiff_t(k), a.end()));
  });

  // ---- structs ----
  if constexpr (Config::containers) {
    def("struct", [](In&, Values& a, int) {
      if (a.empty()) return one(Array::structArray({1, 1}, {}));
      if (a.size() == 1 && a[0].is(ClassId::Struct)) return one(a[0]);
      if (a.size() == 1 && a[0].is(ClassId::Double) && a[0].isEmpty()) return one(Array::structArray({0, 0}, {}));
      if (a.size() % 2)
        raise("Field and value input arguments must come in pairs", "Eigenkleid:struct:FieldValuePairs");
      Dims d{1, 1};
      bool haveCell = false;
      for (size_t k = 1; k < a.size(); k += 2)
        if (a[k].is(ClassId::Cell) && a[k].numel() != 1) {
          if (haveCell && a[k].dims() != d)
            raise("Dimensions of cell arrays must match", "Eigenkleid:struct:CellArrayDimensionMismatch");
          d = a[k].dims();
          haveCell = true;
        }
      std::vector<std::string> fields;
      for (size_t k = 0; k < a.size(); k += 2) {
        std::string f = text(a[k], "Field name");
        if (std::find(fields.begin(), fields.end(), f) != fields.end())
          raise("Duplicate field name \"" + f + "\"", "Eigenkleid:DuplicateFieldName");
        fields.push_back(f);
      }
      Array s = Array::structArray(d, fields);
      StructData& sd = s.mutableStruct();
      size_t nf = fields.size();
      for (Eigen::Index e = 0; e < numelOf(d); ++e)
        for (size_t f = 0; f < nf; ++f) {
          const Array& v = a[2 * f + 1];
          sd.values[size_t(e) * nf + f] =
              v.is(ClassId::Cell) ? (v.numel() == 1 ? v.data<Array>()[0] : v.data<Array>()[size_t(e)]) : v;
        }
      return one(s);
    });
    def("fieldnames", [](In&, Values& a, int) {
      nargs(a, 1, 2);
      if (a[0].is(ClassId::Object) && (a[0].numel() == 1 || a[0].className() == "table")) {
        std::vector<std::string> p = a[0].object()->properties();
        if (a[0].className() == "table") p.push_back("Properties");
        return one(cellOfStrings(p, {Eigen::Index(p.size()), 1}));
      }
      if (!a[0].is(ClassId::Struct))
        raise("Invalid input argument of type '" + std::string(a[0].className()) +
                  "'. Input must be a structure or a Java or COM object",
              "Eigenkleid:fieldnames:InvalidInput");
      const auto& f = a[0].structData().fields;
      return one(cellOfStrings(f, {Eigen::Index(f.size()), 1}));
    });
    def("numfields", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      return one(number(a[0].is(ClassId::Struct) ? double(a[0].structData().fields.size()) : 0.0));
    });
    def("isfield", [](In&, Values& a, int) {
      nargs(a, 2, 2);
      if (!a[0].is(ClassId::Struct)) {
        if (a[1].is(ClassId::Cell)) return one(Array::zeros(ClassId::Logical, a[1].dims()));
        return one(boolean(false));
      }
      const StructData& s = a[0].structData();
      if (a[1].is(ClassId::Cell)) {
        std::vector<uint8_t> r;
        for (const Array& n : a[1].data<Array>()) r.push_back(isText(n) && s.find(n.text()) >= 0);
        return one(Array::make(ClassId::Logical, a[1].dims(), std::move(r)));
      }
      return one(boolean(isText(a[1]) && s.find(a[1].text()) >= 0));
    });
    def("rmfield", [](In&, Values& a, int) {
      nargs(a, 2, 2);
      if (!a[0].is(ClassId::Struct)) raise("First argument must be a structure");
      std::vector<std::string> drop = cellStrings(a[1], "Field name");
      const StructData& s = a[0].structData();
      for (const auto& n : drop)
        if (s.find(n) < 0) raise("A field named '" + n + "' doesn't exist", "Eigenkleid:rmfield:InvalidFieldname");
      std::vector<std::string> keep;
      for (const auto& f : s.fields)
        if (std::find(drop.begin(), drop.end(), f) == drop.end()) keep.push_back(f);
      Array r = Array::structArray(a[0].dims(), keep);
      StructData& o = r.mutableStruct();
      for (Eigen::Index e = 0; e < a[0].numel(); ++e)
        for (size_t f = 0; f < keep.size(); ++f)
          o.values[size_t(e) * keep.size() + f] = s.values[size_t(e) * s.fields.size() + size_t(s.find(keep[f]))];
      return one(r);
    });
    def("getfield", [](In& in, Values& a, int) {
      nargs(a, 2, size_t(-1));
      if (a.size() > 2 || a[1].is(ClassId::Cell)) return in.callLibrary("el_getfield", a, 1);
      if (!a[0].is(ClassId::Struct) || a[0].numel() < 1) raise("getfield: first argument must be a struct");
      int f = a[0].structData().find(text(a[1], "Field name"));
      if (f < 0) raise("Reference to non-existent field '" + a[1].text() + "'", "Eigenkleid:nonExistentField");
      return one(a[0].structData().values[size_t(f)]);
    });
    def("setfield", [](In& in, Values& a, int) {
      nargs(a, 3, size_t(-1));
      if (a.size() > 3 || a[1].is(ClassId::Cell)) return in.callLibrary("el_setfield", a, 1);
      Array s = a[0];
      if (s.is(ClassId::Double) && s.isEmpty()) s = Array::structArray({1, 1}, {});
      if (!s.is(ClassId::Struct) || s.numel() != 1) raise("setfield: first argument must be a scalar struct");
      std::string n = text(a[1], "Field name");
      int f = s.structData().find(n);
      if (f < 0) {
        X::addField(s, n);
        f = int(s.structData().fields.size()) - 1;
      }
      s.mutableStruct().values[size_t(f)] = a[2];
      return one(s);
    });
    def("orderfields", [](In&, Values& a, int nargout) {
      nargs(a, 1, 2);
      const Array& x = a[0];
      if (!x.is(ClassId::Struct)) raise("orderfields: argument must be a struct");
      std::vector<std::string> f = x.structData().fields, own = f;
      std::sort(own.begin(), own.end());
      if (a.size() == 1) {
        f = own;
      } else if (a[1].is(ClassId::Struct) || a[1].is(ClassId::Cell) || a[1].is(ClassId::String)) {
        f = a[1].is(ClassId::Struct) ? a[1].structData().fields : FieldNames(cellStrings(a[1], "Field name"));
        std::vector<std::string> given = f;
        std::sort(given.begin(), given.end());
        if (given != own)
          raise("orderfields: the names must be the fields of the struct", "Eigenkleid:orderfields:badNames");
      } else {
        std::vector<char> seen(f.size(), 0);
        const std::vector<std::string> from = f;
        if (size_t(a[1].numel()) != f.size())
          raise("orderfields: the order must have one position for each field", "Eigenkleid:orderfields:badOrder");
        for (size_t k = 0; k < f.size(); ++k) {
          const double at = num(Array::scalar(a[1].elementAs<double>(Eigen::Index(k)))) - Config::indexBase;
          if (!(at >= 0 && at < double(f.size())) || at != std::floor(at) || seen[size_t(at)]++)
            raise("orderfields: the order must be a permutation", "Eigenkleid:orderfields:badOrder");
          f[k] = from[size_t(at)];
        }
      }
      Array r = Array::structArray(x.dims(), f);
      StructData& o = r.mutableStruct();
      const StructData& s = x.structData();
      for (Eigen::Index e = 0; e < x.numel(); ++e)
        for (size_t k = 0; k < f.size(); ++k)
          o.values[size_t(e) * f.size() + k] = s.values[size_t(e) * f.size() + size_t(s.find(f[k]))];
      if (nargout < 2) return one(r);
      std::vector<double> order;
      for (const std::string& n : f) order.push_back(pos(s.find(n)));
      const Eigen::Index m = Eigen::Index(f.size());
      return Values{r, Array::make(ClassId::Double, {m, 1}, std::move(order))};
    });
    def("struct2cell", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      const Array& x = a[0];
      if (!x.is(ClassId::Struct)) raise("struct2cell: argument must be a struct");
      const StructData& s = x.structData();
      Dims d{Eigen::Index(s.fields.size())};
      for (Eigen::Index v : x.dims()) d.push_back(v);
      return one(Array::make(ClassId::Cell, d, s.values));
    });
    def("cell2struct", [](In&, Values& a, int) {
      nargs(a, 2, 3);
      const Array& c = a[0];
      if (!c.is(ClassId::Cell)) raise("cell2struct: first argument must be a cell array");
      const std::vector<std::string> given = cellStrings(a[1], "Field name");
      // Of fields with the same name, the last one counts.
      std::vector<std::string> f;
      std::vector<size_t> place;
      std::unordered_map<std::string, size_t> known;
      for (const std::string& n : given) {
        place.push_back(known.emplace(n, f.size()).first->second);
        if (place.back() == f.size()) f.push_back(n);
      }
      const size_t dim = a.size() > 2 ? dimArg(a[2]) : 0;
      if (c.dim(dim) != Eigen::Index(given.size()))
        raise("Number of field names must match number of fields in new structure",
              "Eigenkleid:cell2struct:ArgDimensionMismatch");
      // The struct array has the other dimensions; those of a matrix give a column.
      Dims d = c.dims();
      if (dim < d.size()) d.erase(d.begin() + std::ptrdiff_t(dim));
      if (d.size() < 2) d.push_back(1);
      Array r = Array::structArray(d, f);
      StructData& o = r.mutableStruct();
      Eigen::Index inner = 1;  // elements before the next one in the dimension of the fields
      for (size_t k = 0; k < dim && k < c.dims().size(); ++k) inner *= c.dim(k);
      const Eigen::Index nf = c.dim(dim);
      for (Eigen::Index k = 0; k < c.numel(); ++k) {
        const Eigen::Index field = k / inner % nf, element = k % inner + k / (inner * nf) * inner;
        o.values[size_t(element) * f.size() + place[size_t(field)]] = c.data<Array>()[size_t(k)];
      }
      return one(r);
    });
    def("structfun", [](In& in, Values& a, int nargout) {
      nargs(a, 2, size_t(-1));
      if (!a[1].is(ClassId::Struct) || a[1].numel() != 1) raise("structfun: second argument must be a scalar struct");
      const StructData& s = a[1].structData();
      Array c = Array::make(ClassId::Cell, {Eigen::Index(s.fields.size()), 1}, s.values);
      Values r = applyEach(in, a[0], {c}, true, nargout, Values(a.begin() + 2, a.end()));
      for (Array& x : r)
        if (x.is(ClassId::Cell)) {  // without uniform output, a struct with the same fields
          Array t = Array::structArray({1, 1}, s.fields);
          t.mutableStruct().values = x.data<Array>();
          x = t;
        }
      return r;
    });
  }

  // ---- function handles ----
  if constexpr (Config::handles) {
    // The variables of an expression in alphabetical order, without the names of constants and functions.
    static const auto variablesOf = [](const std::string& s) {
      static const std::set<std::string> constants = {"i", "j", "pi", "e", "eps", "Inf", "inf", "NaN", "nan", "NA"};
      auto letter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; };
      auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
      std::set<std::string> names;
      for (size_t k = 0; k < s.size();) {
        const size_t start = k;
        if (letter(s[k])) {
          while (k < s.size() && (letter(s[k]) || digit(s[k]))) ++k;
          const std::string n = s.substr(start, k - start);
          const size_t after = s.find_first_not_of(" \t", k);
          if (!constants.count(n) && !(after != std::string::npos && s[after] == '(')) names.insert(n);
        } else if (digit(s[k])) {
          while (k < s.size() && (digit(s[k]) || (s[k] == '.' && k + 1 < s.size() && digit(s[k + 1])))) ++k;
          if (k < s.size() && std::strchr("eEdD", s[k])) {
            size_t q = k + 1;
            if (q < s.size() && (s[q] == '+' || s[q] == '-')) ++q;
            if (q < s.size() && digit(s[q])) k = q;
            while (k < s.size() && digit(s[k])) ++k;
          }
        } else if (s[k] == '\'' &&
                   (k == 0 || !(letter(s[k - 1]) || digit(s[k - 1]) || std::strchr(")]}'.", s[k - 1])))) {
          k = s.find('\'', k + 1);
          if (k == std::string::npos) break;
          ++k;
        } else {
          ++k;
        }
      }
      return std::vector<std::string>(names.begin(), names.end());
    };
    static const auto makeInline = [](In& in, const std::string& expr, const std::vector<std::string>& params) {
      std::string list;
      for (const std::string& p : params) list += (list.empty() ? "" : ",") + p;
      auto h = std::make_shared<FunctionHandle>(*in.makeHandle("@(" + list + ") " + expr).handle());
      h->isInline = true;
      h->text = expr;
      return Array::handle(h);
    };
    static const auto inlineOf = [](const Array& x, const char* name) {
      if (!x.isInline())
        raise(std::string(name) + ": the argument must be an inline function", "Eigenkleid:inline:badType");
      return x.handle();
    };
    def("inline", [](In& in, Values& a, int) {
      nargs(a, 1, size_t(-1));
      if (!isText(a[0])) raise("inline: the expression must be text", "Eigenkleid:inline:badExpression");
      const std::string expr = a[0].text();
      std::vector<std::string> params;
      if (a.size() == 1) {
        params = variablesOf(expr);
        if (params.empty()) params = {"x"};
      } else if (a.size() == 2 && isNumericClass(a[1].classId())) {
        const double n = a[1].numel() == 1 ? num(a[1]) : -1;
        if (!(n >= 0 && n <= 65535 && n == std::floor(n)))
          raise("inline: the number of parameters must be an integer from 0 to 65535", "Eigenkleid:inline:badCount");
        params = {"x"};
        for (int k = 1; k <= int(n); ++k) params.push_back("P" + std::to_string(k));
      } else {
        for (size_t k = 1; k < a.size(); ++k) {
          if (!isText(a[k])) raise("inline: the argument names must be text", "Eigenkleid:inline:badName");
          params.push_back(a[k].text());
        }
      }
      return one(makeInline(in, expr, params));
    });
    def("formula", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      return one(Array::chars(inlineOf(a[0], "formula")->text));
    });
    def("argnames", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      std::vector<Array> names;
      for (const std::string& p : inlineOf(a[0], "argnames")->anon->params) names.push_back(Array::chars(p));
      const Eigen::Index n = Eigen::Index(names.size());
      return one(Array::make(ClassId::Cell, {n, 1}, std::move(names)));
    });
    def("func2str", [](In&, Values& a, int) {
      nargs(a, 1, 1);
      if (!a[0].is(ClassId::FunctionHandle) || a[0].isInline())
        raise(std::string("Function 'func2str' is not defined for inputs of type '") + a[0].className() + "'",
              "Eigenkleid:UndefinedFunction");
      return one(Array::chars(a[0].handle()->text));
    });
    def("str2func", [](In& in, Values& a, int) {
      nargs(a, 1, 2);
      if (a[0].isInline()) return one(a[0]);
      std::string n = text(a[0], "Function name");
      if (n.empty() || std::isspace(static_cast<unsigned char>(n[0])))
        raise("Invalid function name '" + n + "'", "Eigenkleid:str2func:invalidFunctionName");
      return one(in.makeHandle(n));
    });
  }
  def("feval", [](In& in, Values& a, int nargout) {
    nargs(a, 1, size_t(-1));
    return in.callValue(a[0], Values(a.begin() + 1, a.end()), nargout);
  });
  def("deal", [](In&, Values& a, int nargout) {
    nargs(a, 1, size_t(-1));
    int n = std::max(nargout, 1);
    if (a.size() == 1) return Values(size_t(n), a[0]);
    if (int(a.size()) != n)
      raise("The number of outputs should match the number of inputs", "Eigenkleid:deal:narginNargoutMismatch");
    return a;
  });

  // ---- errors ----
  def("error", [](In&, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    if (a.size() == 1 && a[0].is(ClassId::Double) && a[0].isEmpty()) return {};  // error([]) does nothing
    if (a.size() == 1 && a[0].is(ClassId::Struct)) {
      if (a[0].isEmpty()) return {};
      throwStruct(a[0]);
    }
    std::string id, msg;
    messageArgs(a, id, msg);
    if (msg.empty() && id.empty()) return {};
    throw Error(msg, SourceLoc(), id);
  });
  // Warning states: identifiers switched off, or "all"; and the last warning.
  struct Warnings {
    bool all = true;                     // the state of the identifiers that are not in the list
    std::map<std::string, bool> states;  // those with the other state; true: on
    bool on(const std::string& id) const {
      const auto s = states.find(id);
      return s == states.end() ? all : s->second;
    }
    void set(const std::string& id, bool state) {
      if (id != "all") {
        if (state == all)
          states.erase(id);
        else
          states[id] = state;
        return;
      }
      all = state;
      states.clear();
    }
    std::string message, identifier;
  };
  auto warnings = std::make_shared<Warnings>();
  def("warning", [warnings](In& in, Values& a, int nargout) -> Values {
    auto state = [&](const std::string& id) {
      Array s = Array::structArray({1, 1}, {"identifier", "state"});
      s.mutableStruct().values = {Array::chars(id), Array::chars(warnings->on(id) ? "on" : "off")};
      return s;
    };
    if constexpr (Config::containers) {
      if (a.empty()) {
        std::vector<Array> all{state("all")};
        for (const auto& s : warnings->states) all.push_back(state(s.first));
        return one(O::cat(1, all));
      }
      if (a[0].is(ClassId::Struct)) {
        const StructData& sd = a[0].structData();
        int fi = sd.find("identifier"), fs = sd.find("state");
        if (fi < 0 || fs < 0) return {};
        for (size_t k = 0; k < sd.values.size(); k += sd.fields.size()) {
          std::string id = sd.values[k + size_t(fi)].text();
          warnings->set(id, sd.values[k + size_t(fs)].text() != "off");
        }
        return {};
      }
    }
    if (a.empty()) return {};
    if (isText(a[0])) {
      std::string first = a[0].text(), id = a.size() > 1 && isText(a[1]) ? a[1].text() : "all";
      if (const std::string word = lower(first); word == "on" || word == "off" || word == "query") first = word;
      if (first == "error" && a.size() == 1)
        raise("The warning state 'error' needs a message identifier", "Eigenkleid:warning:allNotAllowed");
      if (first == "on" || first == "off" || first == "query" || first == "error") {
        Values old;
        if constexpr (Config::containers) old.push_back(state(id));
        if (first == "off" || first == "on") warnings->set(id, first == "on");
        return nargout > 0 || first == "query" ? old : Values{};
      }
      if (first == "backtrace" || first == "verbose") return {};
    }
    std::string id, msg;
    messageArgs(a, id, msg);
    if (msg.empty()) return {};
    id = visibleId(id);
    warnings->message = msg;
    warnings->identifier = id;
    if (!warnings->on(id)) return {};
    in.printError("Warning: " + msg + "\n");
    return {};
  });
  def("lastwarn", [warnings](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    Values old{Array::chars(warnings->message), Array::chars(warnings->identifier)};
    if (!a.empty()) {
      warnings->message = text(a[0], "Message");
      warnings->identifier = a.size() > 1 ? text(a[1], "Identifier") : "";
      if (nargout == 0) return {};
    }
    return old;
  });
  // [message, identifier] = lasterr(newMessage, newIdentifier)
  def("lasterr", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 2);
    Values old{Array::chars(in.lastError().first), Array::chars(in.lastError().second)};
    if (!a.empty()) {
      in.setLastError(text(a[0], "Message"), a.size() > 1 ? text(a[1], "Identifier") : "");
      if (nargout == 0) return {};
    }
    return old;
  });
  // s = lasterror returns the last error as a struct; lasterror('reset') and lasterror(s) change it.
  def("lasterror", [](In& in, Values& a, int) -> Values {
    nargs(a, 0, 1);
    Array old = errorStruct(in.lastError().first, in.lastError().second);
    old.mutableStruct().values[2] = in.lastErrorStack();
    if (a.empty()) return one(old);
    if (isText(a[0])) {
      if (lower(a[0].text()) != "reset")
        raise("lasterror: the option must be 'reset'", "Eigenkleid:lasterror:badOption");
      in.clearLastError();
      return one(old);
    }
    if (!a[0].is(ClassId::Struct) || a[0].numel() != 1)
      raise("lasterror: the argument must be a struct or 'reset'", "Eigenkleid:lasterror:badInput");
    const StructData& d = a[0].structData();
    const auto field = [&](const char* name) {
      const int k = d.find(name);
      return k < 0 ? std::string() : text(d.values[size_t(k)], name);
    };
    const std::string message = field("message"), id = field("identifier");
    in.clearLastError();
    in.setLastError(message, id);
    return one(old);
  });
  def("MException", [](In&, Values& a, int) {
    nargs(a, 2, size_t(-1));
    std::string id = text(a[0], "Identifier");
    std::string msg = format(text(a[1], "Message"), a, 2);
    return one(errorStruct(msg, id));
  });
  for (const char* n : {"throw", "throwAsCaller"})
    def(n, [](In&, Values& a, int) -> Values {
      nargs(a, 1, 1);
      throwStruct(a[0]);
    });
  def("rethrow", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    if (a[0].is(ClassId::Struct) && a[0].numel() == 1)
      if (const int k = a[0].structData().find("stack"); k >= 0) in.setErrorStack(a[0].structData().values[size_t(k)]);
    throwStruct(a[0]);
  });
  def("getReport", [](In&, Values& a, int) {
    nargs(a, 1, size_t(-1));
    if (!a[0].is(ClassId::Struct)) raise("getReport: argument must be an MException");
    int m = a[0].structData().find("message");
    return one(m >= 0 ? a[0].structData().values[size_t(m)] : Array::chars(""));
  });
  def("assert", [](In&, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    const Array& c = a[0];
    bool ok;
    if (isArithmeticClass(c.classId())) {
      ok = true;
      std::vector<double> t;
      if (c.isComplex()) {
        for (const auto& z : c.convertedTo<std::complex<double>>()) ok = ok && z != 0.0;
      } else {
        for (double x : asVector<double>(c, t)) ok = ok && x != 0 && !std::isnan(x);
      }
    } else {
      raise("The condition input argument must be a scalar logical", "Eigenkleid:assertion:LogicalScalar");
    }
    if (ok) return {};
    if (a.size() == 1) throw Error("Assertion failed.", SourceLoc(), "Eigenkleid:assertion:failed");
    Values rest(a.begin() + 1, a.end());
    std::string id, msg;
    messageArgs(rest, id, msg);
    if (rest.size() == 1) msg = format(msg, rest, 1);
    throw Error(msg, SourceLoc(), id);
  });

  // ---- workspace and control ----
  def("nargin", [](In& in, Values& a, int) {
    nargs(a, 0, 1);
    if (!a.empty()) {
      int n = 0;
      if (!in.declaredArguments(a[0], false, n)) n = builtinArguments(in, a[0], false);
      return one(number(n));
    }
    return one(number(in.nargin()));
  });
  def("nargout", [](In& in, Values& a, int) {
    nargs(a, 0, 1);
    if (!a.empty()) {
      int n = 0;
      if (!in.declaredArguments(a[0], true, n)) n = builtinArguments(in, a[0], true);
      return one(number(n));
    }
    return one(number(in.nargout()));
  });
  def("narginchk", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    int n = in.nargin();
    if (n < num(a[0])) raise("Not enough input arguments", "Eigenkleid:narginchk:notEnoughInputs");
    if (n > num(a[1])) raise("Too many input arguments", "Eigenkleid:narginchk:tooManyInputs");
    return {};
  });
  def("nargoutchk", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 3);
    if (a.size() == 3)  // the old form gives a message for the number in the third input
      return one(Array::chars(num(a[2]) < num(a[0])   ? "not enough output arguments"
                              : num(a[2]) > num(a[1]) ? "too many output arguments"
                                                      : ""));
    int n = in.nargout();
    if (n < num(a[0])) raise("Not enough output arguments", "Eigenkleid:nargoutchk:notEnoughOutputs");
    if (n > num(a[1])) raise("Too many output arguments", "Eigenkleid:nargoutchk:tooManyOutputs");
    return {};
  });
  def("inputname", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(Array::chars(in.inputName(int(count(a[0])))));
  });
  def("exist", [](In& in, Values& a, int) {
    nargs(a, 1, 2);
    // An empty name or type gives 0, before the check of the other input.
    for (const Array& x : a)
      if (!x.is(ClassId::Object) && x.isEmpty()) return one(number(0));
    std::string n = text(a[0], "Name");
    std::string kind = a.size() > 1 ? text(a[1], "Type") : "";
    if ((kind.empty() || kind == "var") && in.hasVar(n)) return one(number(1));
    if (kind == "var") return one(number(0));
    if (kind == "class") return one(number(in.hasClass(n) || in.hasObjectClass(n) ? 8 : 0));
    if constexpr (Config::files) {
      std::error_code ec;
      if ((kind.empty() || kind == "dir") && files::fs::is_directory(n, ec)) return one(number(7));
      if ((kind.empty() || kind == "file") && files::fs::exists(n, ec))
        return one(number(kind == "file" && files::fs::is_directory(n, ec) ? 7 : 2));
    }
    // A builtin function stays one when a file on the search path hides it, as in Octave.
    if (kind == "builtin") return one(number(in.findBuiltin(n) ? 5 : 0));
    if ((kind.empty() || kind == "file") && in.hasFunction(n))
      return one(number(in.isBuiltin(n) ? 5 : in.isMex(n) ? 3 : 2));
    // A library function in the math language counts as a file, as in Octave.
    if ((kind.empty() || kind == "file") && n.size() > 2 && n.compare(n.size() - 2, 2, ".m") == 0 &&
        in.isLibrary(n.substr(0, n.size() - 2)))
      return one(number(2));
    if constexpr (Config::files)
      if ((kind.empty() || kind == "file") && !in.findFile(n).empty()) return one(number(2));
    return one(number(0));
  });
  def("isvarname", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    if (!isText(a[0])) return one(boolean(false));
    return one(boolean(isName(a[0].text())));
  });
  def("iskeyword", [](In&, Values& a, int) {
    nargs(a, 0, 1);
    if (a.empty()) {
      std::vector<Array> list;
      for (const std::string& k : keywords()) list.push_back(Array::chars(k));
      const Eigen::Index n = Eigen::Index(list.size());
      return one(Array::make(ClassId::Cell, {n, 1}, std::move(list)));
    }
    return one(boolean(isText(a[0]) && keywords().count(a[0].text())));
  });
  def("eval", [](In& in, Values& a, int nargout) {
    nargs(a, 1, 2);
    std::string code = text(a[0], "Code");
    if (a.size() == 1) return in.evalString(code, nargout);
    try {
      return in.evalString(code, nargout);
    } catch (const Error& e) {
      in.setLastError(e.message(), e.identifier());
      return in.evalString(text(a[1], "Code"), nargout);
    }
  });
  // import package.name package.* adds to the import list of the function; import without a name returns the list.
  def("import", [](In& in, Values& a, int nargout) -> Values {
    for (const Array& n : a) in.import(text(n, "Name"));
    if (!a.empty() && nargout == 0) return {};
    std::vector<Array> list;
    for (const std::string& n : in.imports()) list.push_back(Array::chars(n));
    const Eigen::Index n = Eigen::Index(list.size());
    return one(Array::make(ClassId::Cell, {n, n ? 1 : 0}, std::move(list)));
  });
  def("clear", [](In& in, Values& a, int) -> Values {
    if (a.empty()) {
      in.clearVars();
      return {};
    }
    const std::string first = text(a[0], "Name");
    if (first == "global" || first == "-global") {
      for (const std::string& n : in.globalNames()) {
        bool wanted = a.size() == 1;
        for (size_t k = 1; k < a.size(); ++k) wanted = wanted || globMatch(text(a[k], "Name"), n);
        if (wanted) in.clearGlobal(n);
      }
      return {};
    }
    for (const Array& n : a) {
      std::string s = text(n, "Name");
      if constexpr (mexEnabled<Config>) {
        if (s == "all" || s == "-all" || s == "functions" || s == "-functions" || s == "mex")
          for (const std::string& f : mex::loadedFiles()) mex::unload(f);
        else if (!in.hasVar(s) && in.isMex(s))
          mex::unload(in.functionFile(s));
        if (s == "mex") continue;
      }
      const bool classes = s == "classes" || s == "-classes";
      if (s == "import" || s == "-import" || s == "all" || s == "-all") in.clearImports();
      if (s == "import" || s == "-import") continue;
      if (classes || s == "all" || s == "-all" || s == "functions" || s == "-functions") in.clearFunctions();
      if (classes) in.clearClasses();
      if (classes || s == "all" || s == "-all" || s == "variables" || s == "-variables" || s == "-v")
        in.clearVars();
      else if (s == "functions" || s == "-functions")
        continue;
      else if (in.hasVar(s))
        in.clearVar(s);
      else
        in.clearFunctions(s);
    }
    return {};
  });
  // Patterns of variable names: with wildcards, or regular expressions.
  struct NamePatterns {
    std::vector<std::string> globs;
    std::vector<TextSearch> regexes;
    bool empty() const { return globs.empty() && regexes.empty(); }
    bool operator()(const std::string& n) const {
      for (const auto& p : globs)
        if (globMatch(p, n)) return true;
      for (const auto& r : regexes)
        if (r.found(n)) return true;
      return false;
    }
  };
  def("isglobal", [](In& in, Values& a, int) {
    nargs(a, 1, 1);
    return one(boolean(in.isGlobal(text(a[0], "Name"))));
  });
  def("clearvars", [](In& in, Values& a, int) -> Values {
    size_t k = 0;
    const bool global = !a.empty() && text(a[0], "Name") == "-global";
    if (global) ++k;
    NamePatterns clear, keep;
    bool except = false, regexp = false;
    for (; k < a.size(); ++k) {
      std::string t = text(a[k], "Name");
      if (t == "-global") raise("'-global' must be the first argument", "Eigenkleid:clearvars:globalNotFirst");
      if (t == "-regexp") {
        if (regexp) raise("'-regexp' can be given only once", "Eigenkleid:clearvars:multipleRegexp");
        regexp = true;
      } else if (t == "-except") {
        if (except) raise("'-except' can be given only once", "Eigenkleid:clearvars:multipleExcept");
        except = true;
        regexp = false;
      } else if (regexp) {
        (except ? keep : clear).regexes.push_back(TextSearch(t, RegexMode()));
      } else {
        (except ? keep : clear).globs.push_back(t);
      }
    }
    if (except && keep.empty()) raise("'-except' must be followed by variable names", "Eigenkleid:clearvars:noExcept");
    for (const std::string& n : global ? in.globalNames() : in.varNames()) {
      if ((!clear.empty() && !clear(n)) || keep(n)) continue;
      if (global)
        in.clearGlobal(n);
      else
        in.clearVar(n);
    }
    return {};
  });
  def("who", [](In& in, Values& a, int nargout) -> Values {
    const bool global = !a.empty() && text(a[0], "Name") == "global";
    NamePatterns wanted;
    bool regexp = false;
    for (size_t k = global; k < a.size(); ++k) {
      const std::string t = text(a[k], "Name");
      if (t == "-regexp")
        regexp = true;
      else if (regexp)
        wanted.regexes.push_back(TextSearch(t, RegexMode()));
      else
        wanted.globs.push_back(t);
    }
    std::vector<std::string> n;
    for (const std::string& s : global ? in.globalNames() : in.varNames())
      if (wanted.empty() || wanted(s)) n.push_back(s);
    if (nargout > 0) return one(cellOfStrings(n, {Eigen::Index(n.size()), 1}));
    std::string s;
    for (const auto& x : n) s += x + "  ";
    in.print("Your variables are:\n\n" + s + "\n\n");
    return {};
  });
  def("format", [](In& in, Values& a, int) -> Values {
    std::string f = a.empty() ? "short" : text(a[0], "Format");
    std::transform(f.begin(), f.end(), f.begin(), ::tolower);
    if (f == "long" || f == "longg" || f == "longe")
      in.setFormatLong(true);
    else if (f == "short" || f == "shortg" || f == "shorte" || f == "compact" || f == "loose")
      in.setFormatLong(f == "compact" || f == "loose" ? in.formatLong() : false);
    else
      raise("Unknown format '" + f + "'");
    return {};
  });
  for (const char* n : {"clc", "drawnow"}) def(n, [](In&, Values&, int) -> Values { return {}; });
  auto onOff = [&](const char* name) {
    def(name, [name](In&, Values& a, int) -> Values {
      nargs(a, 0, 1);
      if (a.empty()) return {};
      if (isText(a[0])) {
        std::string s = lower(a[0].text());
        if (s != "on" && s != "off" && s != "query")
          raise("Invalid option '" + a[0].text() + "'", "Eigenkleid:" + std::string(name) + ":invalidInput");
      } else {
        raise(std::string("Invalid input to ") + name, "Eigenkleid:" + std::string(name) + ":invalidInput");
      }
      return {};
    });
  };
  onOff("beep");
  onOff("more");
  // echo on, echo off, echo file on, echo on all: accepted for scripts that use it, but no commands are printed.
  def("echo", [](In&, Values& a, int) -> Values {
    nargs(a, 0, 2);
    for (const Array& x : a)
      if (!isText(x)) raise("The arguments must be texts", "Eigenkleid:echo:invalidInput");
    return {};
  });
  // pause waits for a key, and pause(seconds) for a time.
  def("pause", [state = std::make_shared<bool>(true)](In& in, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    const Values old = nargout > 0 ? one(Array::chars(*state ? "on" : "off")) : Values{};
    if (a.empty()) {
      if (*state) in.waitForKey();
      return old;
    }
    if (isText(a[0])) {
      const std::string s = lower(a[0].text());
      if (s != "on" && s != "off" && s != "query")
        raise("Invalid option '" + a[0].text() + "'", "Eigenkleid:pause:invalidInput");
      if (s != "query") *state = s == "on";
      return s == "query" ? one(Array::chars(*state ? "on" : "off")) : old;
    }
    if (a[0].numel() != 1 || !isArithmeticClass(a[0].classId()) || !(num(a[0]) >= 0))
      raise("Invalid input to pause", "Eigenkleid:pause:invalidInput");
    if (*state) in.waitUntil([] { return false; }, num(a[0]));
    return old;
  });
  def("tic", [](In&, Values&, int nargout) -> Values {
    ticTime() = std::chrono::steady_clock::now();
    if (nargout > 0)
      return one(
          Array::make(ClassId::UInt64, {1, 1}, std::vector<uint64_t>{uint64_t(ticTime().time_since_epoch().count())}));
    return {};
  });
  def("toc", [](In& in, Values& a, int nargout) -> Values {
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    auto start = ticTime().time_since_epoch().count();
    if (!a.empty()) {
      if (!isArithmeticClass(a[0].classId()) || a[0].numel() != 1)
        raise("toc: the timer ID is not valid", "Eigenkleid:toc:badId");
      start = decltype(start)(a[0].elementAs<uint64_t>(0));
    }
    const double s =
        std::chrono::duration<double>(std::chrono::steady_clock::duration(1)).count() * (double(now) - double(start));
    if (nargout > 0) return one(number(s));
    in.print("Elapsed time is " + std::to_string(s) + " seconds.\n");
    return {};
  });
  def("isdeployed", [](In&, Values&, int) { return one(boolean(false)); });
  def("ispc", [](In&, Values&, int) {
#ifdef _WIN32
    return one(boolean(true));
#else
    return one(boolean(false));
#endif
  });
  def("isunix", [](In&, Values&, int) {
#ifdef _WIN32
    return one(boolean(false));
#else
    return one(boolean(true));
#endif
  });
  def("ismac", [](In&, Values&, int) {
#ifdef __APPLE__
    return one(boolean(true));
#else
    return one(boolean(false));
#endif
  });
  def("isequal", [](In&, Values& a, int) {
    nargs(a, 2, size_t(-1));
    for (size_t k = 1; k < a.size(); ++k)
      if (!equalValues(a[0], a[k], false)) return one(boolean(false));
    return one(boolean(true));
  });
  def("isequaln", [](In&, Values& a, int) {
    nargs(a, 2, size_t(-1));
    for (size_t k = 1; k < a.size(); ++k)
      if (!equalValues(a[0], a[k], true)) return one(boolean(false));
    return one(boolean(true));
  });

  // ---- argument validators (mustBe*) ----
  auto must = [&](const char* name, std::function<bool(const Array&)> ok, const char* what, bool numericOnly) {
    def(name, [=](In&, Values& a, int) -> Values {
      nargs(a, 1, 1);
      if (numericOnly && !(isNumericClass(a[0].classId()) || a[0].is(ClassId::Logical)))
        raise(std::string("Value must be numeric or logical"), std::string("Eigenkleid:validators:") + name);
      if (!ok(a[0])) raise(std::string("Value must be ") + what + ".", std::string("Eigenkleid:validators:") + name);
      return {};
    });
  };
  auto allOf = [](const Array& x, std::function<bool(double)> f) {
    if (x.isComplex()) {
      for (const auto& z : x.convertedTo<std::complex<double>>())
        if (z.imag() != 0 || !f(z.real())) return false;
      return true;
    }
    for (double v : x.convertedTo<double>())
      if (!f(v)) return false;
    return true;
  };
  must("mustBePositive", [=](const Array& x) { return allOf(x, [](double v) { return v > 0; }); }, "positive", true);
  must(
      "mustBeNonnegative", [=](const Array& x) { return allOf(x, [](double v) { return v >= 0; }); }, "nonnegative",
      true);
  must("mustBeNegative", [=](const Array& x) { return allOf(x, [](double v) { return v < 0; }); }, "negative", true);
  must(
      "mustBeNonpositive", [=](const Array& x) { return allOf(x, [](double v) { return v <= 0; }); }, "nonpositive",
      true);
  must("mustBeNonzero", [=](const Array& x) { return allOf(x, [](double v) { return v != 0; }); }, "nonzero", true);
  must(
      "mustBeFinite", [=](const Array& x) { return allOf(x, [](double v) { return std::isfinite(v); }); }, "finite",
      true);
  must(
      "mustBeNonNan",
      [=](const Array& x) {
        if (!isArithmeticClass(x.classId()))
          raise("Value must be an array of numbers or text", "Eigenkleid:validators:mustBeNonNan");
        return allOf(x, [](double v) { return !std::isnan(v); });
      },
      "non-NaN", false);
  must(
      "mustBeInteger",
      [=](const Array& x) { return allOf(x, [](double v) { return std::isfinite(v) && v == std::floor(v); }); },
      "integer", true);
  must("mustBeReal", [](const Array& x) { return !x.isComplex(); }, "real", true);
  must("mustBeNumeric", [](const Array& x) { return isNumericClass(x.classId()); }, "numeric", false);
  must(
      "mustBeNumericOrLogical", [](const Array& x) { return isNumericClass(x.classId()) || x.is(ClassId::Logical); },
      "numeric or logical", false);
  must("mustBeFloat", [](const Array& x) { return isFloatClass(x.classId()); }, "floating point", false);
  must("mustBeNonempty", [](const Array& x) { return !x.isEmpty(); }, "nonempty", false);
  must("mustBeNonsparse", [](const Array&) { return true; }, "nonsparse", false);
  must("mustBeRow", [](const Array& x) { return x.ndims() == 2 && x.rows() == 1; }, "a row vector", false);
  must("mustBeColumn", [](const Array& x) { return x.ndims() == 2 && x.cols() == 1; }, "a column vector", false);
  must("mustBeScalarOrEmpty", [](const Array& x) { return x.numel() <= 1; }, "a scalar or empty", false);
  must(
      "mustBeText", [](const Array& x) { return x.is(ClassId::Char) || x.is(ClassId::String) || isCellText(x); },
      "text", false);
  must("mustBeTextScalar", [](const Array& x) { return isText(x); }, "a text scalar", false);
  must(
      "mustBeNonzeroLengthText", [](const Array& x) { return isText(x) && !x.text().empty(); },
      "text with one or more characters", false);
  must(
      "mustBeNonmissing",
      [](const Array& x) {
        if (x.is(ClassId::Cell)) {
          if (!isCellText(x)) raise("ismissing: a cell array input must be a cell array of character vectors");
          for (const Array& e : x.data<Array>())
            if (e.isEmpty()) return false;
          return true;
        }
        if (!isArithmeticClass(x.classId())) return true;
        if (x.isComplex()) {
          for (const auto& z : x.convertedTo<std::complex<double>>())
            if (std::isnan(z.real()) || std::isnan(z.imag())) return false;
          return true;
        }
        for (double v : x.convertedTo<double>())
          if (std::isnan(v)) return false;
        return true;
      },
      "nonmissing", false);
  def("mustBeVector", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 2);
    bool allowEmpty = false;
    if (a.size() == 2) {
      if (!isText(a[1]) || a[1].text() != "allow-all-empties")
        raise("The option must be 'allow-all-empties'", "Eigenkleid:validators:mustBeVectorOption");
      allowEmpty = true;
    }
    const Array& x = a[0];
    if (!(x.isVector() || (allowEmpty && x.isEmpty())))
      raise("Value must be a 1-by-n or n-by-1 vector.", "Eigenkleid:validators:mustBeVector");
    return {};
  });
  auto compareTo = [&](const char* name, const char* what, std::function<bool(double, double)> f) {
    def(name, [=](In&, Values& a, int) -> Values {
      nargs(a, 2, 2);
      if (a[1].numel() != 1 || !isArithmeticClass(a[1].classId()))
        raise("The bound must be a numeric scalar", std::string("Eigenkleid:validators:") + name);
      double c = a[1].elementAs<double>(0);
      if (!isArithmeticClass(a[0].classId()) || !allOf(a[0], [&](double v) { return f(v, c); }))
        raise(std::string("Value must be ") + what + " " + numberText(c) + ".",
              std::string("Eigenkleid:validators:") + name);
      return {};
    });
  };
  compareTo("mustBeGreaterThan", "greater than", [](double v, double c) { return v > c; });
  compareTo("mustBeGreaterThanOrEqual", "greater than or equal to", [](double v, double c) { return v >= c; });
  compareTo("mustBeLessThan", "less than", [](double v, double c) { return v < c; });
  compareTo("mustBeLessThanOrEqual", "less than or equal to", [](double v, double c) { return v <= c; });
  def("mustBeInRange", [=](In&, Values& a, int) -> Values {
    nargs(a, 3, 4);
    for (size_t k = 1; k < 3; ++k)
      if (a[k].numel() != 1 || !isArithmeticClass(a[k].classId()) || a[k].isComplex())
        raise("The bounds must be real numeric scalars", "Eigenkleid:validators:mustBeInRange");
    if (isIntegerClass(a[0].classId()) && (a[1].classId() != a[0].classId() || a[2].classId() != a[0].classId()))
      raise("The bounds must have the class of the value", "Eigenkleid:validators:mustBeInRangeClass");
    std::string flag = a.size() > 3 ? lower(text(a[3], "Boundary option")) : "inclusive";
    bool loIn = flag == "inclusive" || flag == "exclude-upper", hiIn = flag == "inclusive" || flag == "exclude-lower";
    if (flag != "inclusive" && flag != "exclusive" && flag != "exclude-lower" && flag != "exclude-upper")
      raise("Invalid boundary option '" + a[3].text() + "'", "Eigenkleid:validators:mustBeInRangeFlag");
    double lo = a[1].elementAs<double>(0), hi = a[2].elementAs<double>(0);
    if (!isArithmeticClass(a[0].classId()) ||
        !allOf(a[0], [&](double v) { return (loIn ? v >= lo : v > lo) && (hiIn ? v <= hi : v < hi); }))
      raise("Value must be in the range " + numberText(lo) + " to " + numberText(hi) + ".",
            "Eigenkleid:validators:mustBeInRange");
    return {};
  });
  def("mustBeMember", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    Array tf = in.callLibrary("ismember", Values{a[0], a[1]}, 1)[0];
    for (uint8_t b : tf.data<uint8_t>())
      if (!b) raise("Value must be a member of the given set.", "Eigenkleid:validators:mustBeMember");
    return {};
  });
  def("mustBeA", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    const std::vector<std::string> names = cellStrings(a[1], "Class name");
    if (std::none_of(names.begin(), names.end(), [&](const std::string& n) {
          return O::isTrue(in.callLibrary("isa", {a[0], Array::chars(n)}, 1).at(0));
        }))
      raise("Value must be one of the given classes.", "Eigenkleid:validators:mustBeA");
    return {};
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
