# !!! DO NOT PLACE HEADER GUARDS HERE !!!

include(hunter_add_version)
include(hunter_cacheable)
include(hunter_cmake_args)
include(hunter_download)
include(hunter_pick_scheme)

hunter_add_version(
    PACKAGE_NAME
    Eigenkleid
    VERSION
    0.2.1
    URL
    "https://github.com/Eigenkleid/Eigenkleid/archive/refs/tags/v0.2.1.tar.gz"
    SHA1
    3adc2beb10e2244001be16bada0c4d57398c04e4
)

hunter_add_version(
    PACKAGE_NAME
    Eigenkleid
    VERSION
    0.2.0
    URL
    "https://github.com/Eigenkleid/Eigenkleid/archive/refs/tags/v0.2.0.tar.gz"
    SHA1
    ce4321d99e2a010d9c815989623e72907cb23e46
)

# Hunter has no Eigen 5 and no PCRE2 of version 10.43 or later, so the build gets the pinned versions.
hunter_cmake_args(
    Eigenkleid
    CMAKE_ARGS
    EIGENKLEID_BUILD_BENCH=OFF
    EIGENKLEID_BUILD_CLI=OFF
    EIGENKLEID_BUILD_TESTS=OFF
    EIGENKLEID_USE_SYSTEM_EIGEN=OFF
    EIGENKLEID_USE_SYSTEM_PCRE2=OFF
    EIGENKLEID_WITH_HDF5=OFF
    HUNTER_INSTALL_LICENSE_FILES=LICENSE
)

hunter_pick_scheme(DEFAULT url_sha1_cmake)
hunter_cacheable(Eigenkleid)
hunter_download(PACKAGE_NAME Eigenkleid)
