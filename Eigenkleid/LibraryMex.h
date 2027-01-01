// Eigenkleid: MEX files: calls from the interpreter, and the command that compiles them.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryMex_H
#define Eigenkleid_LibraryMex_H

#include "Library.h"
#include "Mex.h"
#include <cstdlib>

namespace Eigenkleid {
namespace internal {

template <typename Config>
struct MexHost : mex::Host {
  using In = Interpreter<Config>;
  In& in;
  explicit MexHost(In& i) : in(i) {}

  std::vector<Array> call(const std::string& name, std::vector<Array> args, int nargout) override {
    return in.call(name, std::move(args), nargout);
  }
  void eval(const std::string& code) override { in.evalString(code, 0); }
  // Runs f in the named workspace; the frame of the caller is the current one.
  template <typename F>
  void inWorkspace(const std::string& workspace, F&& f) {
    if (workspace == "base")
      in.inWorkspace(true, f);
    else if (workspace == "caller")
      f();
    else
      raise("The workspace must be 'base', 'caller' or 'global'", "Eigenkleid:mex:badWorkspace");
  }
  bool getVariable(const std::string& workspace, const std::string& name, Array& v) override {
    if (workspace == "global") {
      const Array* g = in.globalVar(name, false);
      if (g) v = *g;
      return g != nullptr;
    }
    bool found = false;
    inWorkspace(workspace, [&] {
      found = in.hasVar(name);
      if (found) v = in.var(name);
    });
    return found;
  }
  void setVariable(const std::string& workspace, const std::string& name, const Array& v) override {
    if (workspace == "global")
      *in.globalVar(name, true) = v;
    else
      inWorkspace(workspace, [&] { in.setVar(name, v); });
  }
  void print(const std::string& text) override { in.print(text); }
};

// The compiler and linker commands of one 'mex' command.
struct MexBuild {
  std::vector<std::string> sources, objects, flags, libs;
  std::string output, folder;
  std::map<std::string, std::string> vars;
  bool verbose = false, dryRun = false, debug = false, optimize = true, compileOnly = false;

  static std::string quoted(const std::string& s) {
    std::string r = "'";
    for (char c : s) r += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return r + "'";
  }
  static std::string env(const char* name, const std::string& otherwise) {
    const std::string v = Environment::get(name).value_or("");
    return v.empty() ? otherwise : v;
  }
  // The folder with mex.h: $EIGENKLEID_MEX_INCLUDE, the one of the program, or the one next to an installed program.
  static std::string includeFolder() {
    if (const std::string own = env("EIGENKLEID_MEX_INCLUDE", mexFolder()); !own.empty()) return own;
    namespace fs = host::fs;
    std::error_code ec;
    for (fs::path dir = programFolder(); dir.has_relative_path(); dir = dir.parent_path())
      if (const fs::path f = dir / "include" / "Eigenkleid" / "mex"; fs::exists(f / "mex.h", ec)) return f.string();
    return "";
  }
  static bool isC(const std::string& ext) { return ext == ".c"; }
  static bool isCxx(const std::string& ext) { return ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".C"; }

  MexBuild() {
    vars = {{"CC", env("CC", "cc")},
            {"CXX", env("CXX", "c++")},
            // New compilers refuse old C by default, and GCC 14 also pointers of another type.
            {"CFLAGS", "-std=gnu11 -Wno-error=incompatible-pointer-types"},
            {"CXXFLAGS", "-std=c++17"},
            {"COPTIMFLAGS", "-O2 -DNDEBUG"},
            {"CXXOPTIMFLAGS", "-O2 -DNDEBUG"},
            {"CDEBUGFLAGS", "-g"},
            {"CXXDEBUGFLAGS", "-g"},
#ifdef __APPLE__
            {"LDFLAGS", "-bundle -undefined dynamic_lookup"},
#else
            {"LDFLAGS", "-shared"},
#endif
            {"LINKLIBS", ""}};
  }

  // NAME=value, where $NAME in the value is the value before.
  void setVariable(const std::string& name, std::string value) {
    if (value.size() > 1 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0])
      value = value.substr(1, value.size() - 2);
    std::string& v = vars[name];
    for (const std::string& ref : {"${" + name + "}", "$" + name})
      for (size_t k = 0; (k = value.find(ref, k)) != std::string::npos; k += v.size()) value.replace(k, ref.size(), v);
    v = value;
  }
  void addLibrary(const std::string& name) {
    if (name == "mx" || name == "mex" || name == "ut") return;  // the interpreter has these functions
    if (name == "mwblas" || name == "mwlapack")
#ifdef __APPLE__
      libs.push_back("-framework Accelerate");
#else
      libs.push_back(name == "mwblas" ? "-lblas" : "-llapack");
#endif
    else
      libs.push_back(quoted("-l" + name));
  }

  void parse(const std::vector<std::string>& args) {
    namespace fs = files::fs;
    for (size_t k = 0; k < args.size(); ++k) {
      const std::string& a = args[k];
      const auto next = [&]() -> std::string {
        if (++k >= args.size()) raise("mex: a value must follow " + a, "Eigenkleid:mex:missingValue");
        return args[k];
      };
      const size_t eq = a.find('=');
      const std::string name = a.substr(0, eq);
      if (a.empty()) continue;
      if (a[0] != '-') {
        if (eq != std::string::npos && eq > 0 && a.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ_") == eq) {
          std::string value = a.substr(eq + 1);
          // Command syntax splits NAME="a b" at the space.
          if (!value.empty() && value[0] == '"')
            while ((value.size() < 2 || value.back() != '"') && k + 1 < args.size()) value += " " + args[++k];
          setVariable(name, value);
          continue;
        }
        const std::string ext = fs::path(a).extension().string();
        (isC(ext) || isCxx(ext) ? sources : objects).push_back(a);
      } else if (a == "-output") {
        output = next();
      } else if (a == "-outdir") {
        folder = next();
      } else if (a == "-g") {
        debug = true;
      } else if (a == "-O") {
        optimize = true;
      } else if (a == "-v") {
        verbose = true;
      } else if (a == "-n") {
        dryRun = true;
      } else if (a == "-c") {
        compileOnly = true;
      } else if (a == "-R2018a") {
        flags.push_back("-DMX_HAS_INTERLEAVED_COMPLEX=1");
      } else if (a == "-largeArrayDims" || a == "-R2017b" || a == "-silent") {
        continue;
      } else if (a == "-compatibleArrayDims") {
        raise("mex: 32-bit array dimensions are not supported", "Eigenkleid:mex:notSupported");
      } else if (a.compare(0, 2, "-l") == 0) {
        addLibrary(a.size() > 2 ? a.substr(2) : next());
      } else if (a.compare(0, 2, "-L") == 0) {
        libs.push_back(quoted("-L" + (a.size() > 2 ? a.substr(2) : next())));
      } else if (a.compare(0, 2, "-I") == 0 || a.compare(0, 2, "-D") == 0 || a.compare(0, 2, "-U") == 0) {
        flags.push_back(quoted(a.substr(0, 2) + (a.size() > 2 ? a.substr(2) : next())));
      } else {
        raise("mex: unknown option " + a, "Eigenkleid:mex:unknownOption");
      }
    }
    if (sources.empty() && objects.empty()) raise("mex: no source files are given", "Eigenkleid:mex:noFiles");
  }

  std::string target() const {
    namespace fs = files::fs;
    fs::path p = output.empty() ? fs::path(sources.empty() ? objects[0] : sources[0]).stem() : fs::path(output);
    if (p.extension() == mex::extension) p.replace_extension();
    // A name with a folder decides alone, as the build script of ZMat needs.
    if (!folder.empty() && !p.has_parent_path()) p = fs::path(folder) / p;
    return mex::filePath(p.parent_path(), p.filename().string() + mex::extension);
  }
};

template <typename Config>
void Lib<Config>::registerMex(In& in) {
  namespace fs = files::fs;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };
  static const auto run = [](In& in, const MexBuild& b, const std::string& command) {
    if (b.verbose || b.dryRun) in.print(command + "\n");
    if (b.dryRun) return;
    const Values r = in.callLibrary("el_system", {Array::chars(command + " 2>&1"), number(0)}, 2);
    const std::string text = r[1].text();
    if (num(r[0]) != 0) raise("mex: the compiler reported an error\n" + text, "Eigenkleid:mex:compileFailed");
    if (!text.empty()) in.printError(text);
  };
  def("mexext", [](In&, Values& a, int) -> Values {
    nargs(a, 0, 0);
    return one(Array::chars(mex::extension + 1));
  });
  // For a MEX file in the folder of a class: el_mexmethod(file, nargout, inputs...) gives the outputs in a cell array.
  def("el_mexmethod", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, size_t(-1));
    const std::filesystem::path p(text(a[0], "File"));
    const int wanted = int(num(a[1]));
    if constexpr (host::mexFiles) {
      MexHost<Config> caller(in);
      Values out = mex::call(mex::filePath(p.parent_path(), p.filename().string()), caller,
                             Values(a.begin() + 2, a.end()), wanted);
      if (out.size() > size_t(std::max(wanted, 1))) out.resize(size_t(std::max(wanted, 1)));
      return one(Array::cellRow(std::move(out)));
    } else {
      raise("The host does not let a program load a MEX file", "Eigenkleid:host:refused");
    }
  });
  def("mex", [](In& in, Values& a, int nargout) -> Values {
    std::vector<std::string> args;
    for (const Array& x : a) args.push_back(text(x, "Argument"));
    MexBuild b;
    if (!args.empty() && args[0] == "-setup") {
      in.print("MEX files are compiled with " + b.vars["CC"] + " and " + b.vars["CXX"] + "\n");
      return {};
    }
    b.parse(args);
    const std::string include = MexBuild::includeFolder();
    std::error_code ec;
    if (!fs::exists(fs::path(include) / "mex.h", ec))
      raise("mex: there is no mex.h in '" + include + "'; set EIGENKLEID_MEX_INCLUDE to its folder",
            "Eigenkleid:mex:noHeader");
    const std::string target = files::writable(b.target()).string();
    struct Work {
      fs::path dir;
      ~Work() {
        std::error_code e;
        fs::remove_all(dir, e);
      }
    } work;
    const std::string pattern = (fs::temp_directory_path() / "eigenkleid-mex-XXXXXX").string();
    std::vector<char> name(pattern.begin(), pattern.end());
    name.push_back('\0');
    if (!host::mkdtemp(name.data())) raise("mex: a temporary folder cannot be made", "Eigenkleid:mex:noFolder");
    work.dir = name.data();

    bool cxx = false;
    std::string objects;
    for (size_t k = 0; k < b.sources.size(); ++k) {
      const fs::path source = files::readable(b.sources[k]);
      const bool isCxx = MexBuild::isCxx(source.extension().string());
      cxx = cxx || isCxx;
      const std::string pre = isCxx ? "CXX" : "C";
      const fs::path object = b.compileOnly ? fs::path(target).parent_path() / (source.stem().string() + ".o")
                                            : work.dir / (std::to_string(k) + ".o");
      // Without the first two options there is no shared object, and no error can go through C code. They stay when
      // CFLAGS gets a new value, as in the code generator of the Robotics Toolbox.
      std::string command = b.vars[isCxx ? "CXX" : "CC"] + " -c -fPIC -fexceptions " + b.vars[pre + "FLAGS"] + " " +
                            b.vars[pre + (b.debug ? "DEBUGFLAGS" : "OPTIMFLAGS")] + " -DMATLAB_MEX_FILE";
      for (const std::string& f : b.flags) command += " " + f;
      command += " -I" + MexBuild::quoted(include) + " -o " + MexBuild::quoted(object.string()) + " " +
                 MexBuild::quoted(source.string());
      run(in, b, command);
      objects += " " + MexBuild::quoted(object.string());
    }
    if (!b.compileOnly) {
      for (const std::string& o : b.objects) objects += " " + MexBuild::quoted(o);
      // The new file replaces the old one in one step, because a loaded file must not change.
      const std::string made = target + ".new";
      std::string command =
          b.vars[cxx ? "CXX" : "CC"] + " " + b.vars["LDFLAGS"] + " -o " + MexBuild::quoted(made) + objects;
      for (const std::string& l : b.libs) command += " " + l;
      run(in, b, command + " " + b.vars["LINKLIBS"] + " -lm");
      if (!b.dryRun) {
        if (!mex::unload(target)) {
          fs::remove(made, ec);
          raise("mex: '" + target + "' is locked or running", "Eigenkleid:mex:inUse");
        }
        fs::rename(made, target, ec);
        if (ec) raise("mex: cannot write '" + target + "': " + ec.message(), "Eigenkleid:mex:cannotWrite");
      }
    }
    in.rehash();
    if (nargout > 0) return one(number(0));
    return {};
  });
  def("inmem", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 0, 1);
    std::vector<std::string> names;
    for (const std::string& f : mex::loadedFiles()) names.push_back(fs::path(f).stem().string());
    Values r{cellOfStrings({}, {0, 1}), cellOfStrings(names, {Eigen::Index(names.size()), 1})};
    r.resize(size_t(std::max(1, std::min(nargout, 2))));
    return r;
  });
  def("mislocked", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    return one(boolean(mex::isLocked(in.functionFile(text(a[0], "Function name")))));
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif
