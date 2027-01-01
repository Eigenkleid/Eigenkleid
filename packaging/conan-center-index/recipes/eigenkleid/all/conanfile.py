import os

from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.apple import is_apple_os
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, get, rmdir

required_conan_version = ">=2.0.9"


class EigenkleidConan(ConanFile):
    name = "eigenkleid"
    description = "Interpreter for a math language on top of Eigen, to embed in C++ programs"
    license = "MPL-2.0"
    url = "https://github.com/conan-io/conan-center-index"
    homepage = "https://github.com/Eigenkleid/Eigenkleid"
    topics = ("interpreter", "eigen", "linear-algebra", "scripting", "octave")
    package_type = "library"
    settings = "os", "arch", "compiler", "build_type"
    options = {
        "shared": [True, False],
        "fPIC": [True, False],
        "with_hdf5": [True, False],
        "with_metal": [True, False],
        "with_mex": [True, False],
        "with_miniaudio": [True, False],
        "with_miniz": [True, False],
        "with_stb": [True, False],
    }
    default_options = {
        "shared": False,
        "fPIC": True,
        "with_hdf5": False,
        "with_metal": True,
        "with_mex": True,
        "with_miniaudio": True,
        "with_miniz": True,
        "with_stb": True,
    }
    implements = ["auto_shared_fpic"]

    def config_options(self):
        if self.settings.os == "Windows":
            del self.options.fPIC
        if self.settings.os != "Macos":
            del self.options.with_metal

    def configure(self):
        if self.options.shared:
            self.options.rm_safe("fPIC")
            # With a static PCRE2, the library and the program each have a copy, and one frees the patterns of the other.
            self.options["pcre2"].shared = True

    def layout(self):
        cmake_layout(self, src_folder="src")

    def requirements(self):
        # Used in all public headers. The program must use the Eigen of the compiled library.
        self.requires("eigen/5.0.1", transitive_headers=True, package_id_mode="full_version_mode")
        # Used in Eigenkleid/RegexPcre2.h
        self.requires("pcre2/10.50", transitive_headers=True, transitive_libs=True)
        if self.options.with_hdf5:
            # Used in Eigenkleid/Hdf5.h
            self.requires("hdf5/2.3.0", transitive_headers=True, transitive_libs=True)
        if self.options.with_miniz:
            self.requires("miniz/3.1.2")
        if self.options.with_miniaudio:
            self.requires("miniaudio/0.11.26")
        if self.options.with_stb:
            self.requires("stb/cci.20261021")

    def validate(self):
        check_min_cppstd(self, 17)
        if self.settings.os not in ["Linux", "FreeBSD", "Macos"]:
            raise ConanInvalidConfiguration(f"{self.ref} supports only Linux, FreeBSD and macOS")
        if self.options.shared and not self.dependencies["pcre2"].options.shared:
            raise ConanInvalidConfiguration(f"{self.ref} with shared=True needs pcre2/*:shared=True")

    def build_requirements(self):
        self.tool_requires("cmake/[>=3.18 <4]")

    def source(self):
        get(self, **self.conan_data["sources"][self.version], strip_root=True)

    def generate(self):
        tc = CMakeToolchain(self)
        for part in ["CLI", "TESTS", "BENCH"]:
            tc.cache_variables[f"EIGENKLEID_BUILD_{part}"] = False
        for name in ["EIGEN", "PCRE2", "MINIAUDIO", "MINIZ", "STB"]:
            tc.cache_variables[f"EIGENKLEID_USE_SYSTEM_{name}"] = True
        tc.cache_variables["EIGENKLEID_WITH_HDF5"] = "ON" if self.options.with_hdf5 else "OFF"
        if self.options.with_hdf5:
            # The FindHDF5.cmake of CMakeDeps does not set the variables of the C component.
            include_dirs = self.dependencies["hdf5"].cpp_info.aggregated_components().includedirs
            tc.cache_variables["HDF5_C_INCLUDE_DIRS"] = ";".join(d.replace("\\", "/") for d in include_dirs)
            tc.cache_variables["HDF5_C_LIBRARIES"] = "hdf5::hdf5"
        tc.cache_variables["EIGENKLEID_WITH_METAL"] = bool(self.options.get_safe("with_metal"))
        tc.cache_variables["EIGENKLEID_WITH_MEX"] = bool(self.options.with_mex)
        tc.cache_variables["EIGENKLEID_WITH_AUDIO"] = bool(self.options.with_miniaudio)
        tc.cache_variables["EIGENKLEID_WITH_ARCHIVES"] = bool(self.options.with_miniz)
        tc.cache_variables["EIGENKLEID_WITH_IMAGES"] = bool(self.options.with_stb)
        tc.generate()
        CMakeDeps(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        for name in ["LICENSE", "NOTICE"]:
            copy(self, name, self.source_folder, os.path.join(self.package_folder, "licenses"))
        CMake(self).install()
        copy(self, "*SmallBlocks*.o", os.path.join(self.package_folder, "lib", "cmake"),
             os.path.join(self.package_folder, "lib"), keep_path=False)
        rmdir(self, os.path.join(self.package_folder, "lib", "cmake"))
        rmdir(self, os.path.join(self.package_folder, "lib", "pkgconfig"))
        rmdir(self, os.path.join(self.package_folder, "share"))

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "Eigenkleid")
        self.cpp_info.set_property("pkg_config_name", "eigenkleid")

        # The interpreter in headers, with the parts that are always compiled.
        headers = self.cpp_info.components["headers"]
        headers.set_property("cmake_target_name", "Eigenkleid::Eigenkleid")
        headers.set_property("pkg_config_name", "eigenkleid-headers")
        headers.requires = ["eigen::eigen", "pcre2::pcre2-8"]
        if self.options.with_hdf5:
            headers.defines.append("EIGENKLEID_WITH_HDF5")
            headers.requires.append("hdf5::hdf5_c")
        if self.options.get_safe("with_metal"):
            headers.libs.append("eigenkleid-metal")
            headers.defines.append("EIGENKLEID_WITH_METAL")
            headers.frameworks = ["Foundation", "Metal", "MetalPerformanceShaders", "MetalPerformanceShadersGraph"]
        if self.options.with_miniaudio:
            headers.libs.append("eigenkleid-audio")
            headers.defines.append("EIGENKLEID_WITH_AUDIO")
            headers.requires.append("miniaudio::miniaudio")
        if self.options.with_stb:
            headers.libs.append("eigenkleid-images")
            headers.defines.append("EIGENKLEID_WITH_IMAGES")
            headers.requires.append("stb::stb")
        if self.options.with_miniz:
            headers.libs.append("eigenkleid-archive")
            headers.defines.append("EIGENKLEID_WITH_ARCHIVES")
            headers.requires.append("miniz::miniz")
        if self.options.with_mex:
            headers.libs.append("eigenkleid-mex")
            folder = os.path.join(self.package_folder, "include", "Eigenkleid", "mex")
            headers.defines.extend(["EIGENKLEID_WITH_MEX", f'EIGENKLEID_MEX_INCLUDE="{folder}"'])
            # MEX files take the functions of the interface from the program.
            headers.exelinkflags = ["-rdynamic"]
        if not is_apple_os(self):
            headers.system_libs = ["dl", "m", "pthread"]

        library = self.cpp_info.components["library"]
        library.set_property("cmake_target_name", "Eigenkleid::eigenkleid")
        library.set_property("pkg_config_name", "eigenkleid-library")
        library.libs = ["eigenkleid"]
        library.defines = ["EIGENKLEID_EXTERN_TEMPLATES"]
        library.requires = ["headers"]

        blocks = self.cpp_info.components["small_blocks"]
        blocks.set_property("cmake_target_name", "Eigenkleid::small_blocks")
        blocks.objects = [os.path.join("lib", "SmallBlocks.cpp.o")]
        blocks.libdirs = []
