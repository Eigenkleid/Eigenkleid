cmake_minimum_required(VERSION 3.18)
project(EigenKleid VERSION 2.0.0 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(EIGENKLEID_TOP_LEVEL ON)
else()
  set(EIGENKLEID_TOP_LEVEL OFF)
endif()

option(EIGENKLEID_BUILD_LIBRARY "Compile the default interpreter once, as a library that the programs link" ${EIGENKLEID_TOP_LEVEL})
option(EIGENKLEID_BUILD_CLI "Build the eigenkleid command-line program" ${EIGENKLEID_TOP_LEVEL})
option(EIGENKLEID_CLI_ISOCLINE "Line editing, history and completion in the command-line program (isocline)" ON)
option(EIGENKLEID_BUILD_TESTS "Build the tests" ${EIGENKLEID_TOP_LEVEL})
option(EIGENKLEID_BUILD_BENCH "Build the scaling benchmarks (Google Benchmark)" ${EIGENKLEID_TOP_LEVEL})
set(EIGENKLEID_FUZZ_SANITIZERS address,undefined CACHE STRING "Sanitizers of the fuzz target, or thread")
option(EIGENKLEID_BUILD_FUZZ "Build the libFuzzer target (clang only)" OFF)
set(EIGENKLEID_WITH_HDF5 AUTO CACHE STRING "Read MAT-files of version 7.3 with the installed HDF5 library (AUTO, ON or OFF)")
set_property(CACHE EIGENKLEID_WITH_HDF5 PROPERTY STRINGS AUTO ON OFF)
option(EIGENKLEID_WITH_METAL "Run single precision gpuArray operations on an Apple GPU with Metal" ${APPLE})
option(EIGENKLEID_WITH_CUDA "Run single and double precision gpuArray operations on an NVIDIA GPU with CUDA 11 or later" OFF)
option(EIGENKLEID_WITH_MEX "Load MEX files, functions compiled from C and C++ (not on Windows)" ${UNIX})
option(EIGENKLEID_WITH_AUDIO "Play and record sound with miniaudio (Core Audio, PulseAudio, ALSA)" ${UNIX})
option(EIGENKLEID_WITH_IMAGES "Read and write image files with stb_image and stb_image_write" ON)
option(EIGENKLEID_WITH_ARCHIVES "Read and write ZIP and gzip files and compressed MAT-files with miniz" ON)
option(EIGENKLEID_USE_SYSTEM_PCRE2 "Use an installed PCRE2 when it is new enough, instead of the pinned download" ON)
option(EIGENKLEID_SANITIZE "Build with address and undefined-behavior sanitizers" OFF)
# Eigen master, pinned by commit (2026-12-20).
set(EIGENKLEID_EIGEN_COMMIT "b2b91f1b3aa9d6ae474388065b607bc7b961ecef" CACHE STRING "Eigen commit or tag to download")
option(EIGENKLEID_USE_SYSTEM_EIGEN "Use an installed Eigen 5 instead of the pinned download" OFF)
set(EIGENKLEID_GTEST_VERSION "1.18.0" CACHE STRING "GoogleTest release to download")
set(EIGENKLEID_BENCHMARK_VERSION "1.10.0" CACHE STRING "Google Benchmark release to download")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# Eigen: the pinned download of the headers, or an installed Eigen 5 with EIGENKLEID_USE_SYSTEM_EIGEN.
if(EIGENKLEID_USE_SYSTEM_EIGEN)
  find_package(Eigen3 5 REQUIRED NO_MODULE)
endif()
if(NOT TARGET Eigen3::Eigen)
  include(FetchContent)
  # SOURCE_SUBDIR names a folder without CMakeLists.txt, so only the headers are fetched.
  FetchContent_Declare(eigen
    URL https://gitlab.com/libeigen/eigen/-/archive/${EIGENKLEID_EIGEN_COMMIT}/eigen-${EIGENKLEID_EIGEN_COMMIT}.tar.bz2
    SOURCE_SUBDIR headers-only
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(eigen)
  add_library(Eigen3::Eigen INTERFACE IMPORTED)
  set_target_properties(Eigen3::Eigen PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${eigen_SOURCE_DIR}")
  message(STATUS "EigenKleid: using downloaded Eigen ${EIGENKLEID_EIGEN_COMMIT}")
else()
  message(STATUS "EigenKleid: using installed Eigen ${Eigen3_VERSION}")
endif()

# Header-only interface.
add_library(EigenKleid INTERFACE)
add_library(EigenKleid::EigenKleid ALIAS EigenKleid)
target_include_directories(EigenKleid INTERFACE
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:include>)
find_package(Threads REQUIRED)
target_link_libraries(EigenKleid INTERFACE Eigen3::Eigen Threads::Threads)
target_compile_features(EigenKleid INTERFACE cxx_std_17)
# HDF5: AUTO uses the library when a program with it can be built, ON needs it, and OFF does not search for it.
set(EIGENKLEID_HDF5_FOUND OFF)
if(EIGENKLEID_WITH_HDF5 STREQUAL "AUTO")
  include(CheckLanguage)
  check_language(C)
  if(CMAKE_C_COMPILER)
    enable_language(C)
    find_package(HDF5 QUIET COMPONENTS C)
  endif()
  if(HDF5_FOUND)
    include(CheckCXXSourceCompiles)
    include(CMakePushCheckState)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_INCLUDES ${HDF5_C_INCLUDE_DIRS})
    set(CMAKE_REQUIRED_DEFINITIONS ${HDF5_C_DEFINITIONS})
    set(CMAKE_REQUIRED_LIBRARIES ${HDF5_C_LIBRARIES})
    check_cxx_source_compiles("#include <hdf5.h>\nint main() { return H5open() < 0; }" EIGENKLEID_HDF5_WORKS)
    cmake_pop_check_state()
    set(EIGENKLEID_HDF5_FOUND ${EIGENKLEID_HDF5_WORKS})
  endif()
elseif(EIGENKLEID_WITH_HDF5)
  enable_language(C)
  find_package(HDF5 REQUIRED COMPONENTS C)
  set(EIGENKLEID_HDF5_FOUND ON)
endif()
if(EIGENKLEID_HDF5_FOUND)
  message(STATUS "EigenKleid: using installed HDF5 ${HDF5_VERSION}")
  # Its folder comes last, so that the other headers there do not come before those of the downloads.
  foreach(DIR ${HDF5_C_INCLUDE_DIRS})
    if(MSVC)
      target_include_directories(EigenKleid SYSTEM INTERFACE $<BUILD_INTERFACE:${DIR}>)
    else()
      target_compile_options(EigenKleid INTERFACE "$<BUILD_INTERFACE:$<$<BOOL:${DIR}>:SHELL:-idirafter \"${DIR}\">>")
    endif()
  endforeach()
  foreach(LIB ${HDF5_C_LIBRARIES})
    target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:$<LINK_ONLY:${LIB}>>)
  endforeach()
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_HDF5>)
  foreach(DEFINITION ${HDF5_C_DEFINITIONS})
    target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:${DEFINITION}>)
  endforeach()
elseif(EIGENKLEID_WITH_HDF5 STREQUAL "AUTO")
  message(STATUS "EigenKleid: no usable HDF5 library, so load cannot read MAT-files of version 7.3. "
    "Its package is hdf5 (Homebrew), hdf5-devel (Fedora) or libhdf5-dev (Debian)")
endif()

set(EIGENKLEID_WARNINGS)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  set(EIGENKLEID_WARNINGS -Wall -Wextra)
endif()
set(EIGENKLEID_SANITIZERS)
if(EIGENKLEID_SANITIZE)
  # A report of the undefined behavior sanitizer ends the program too, so that the test fails.
  set(EIGENKLEID_SANITIZERS -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -O1)
  # Fetched dependencies (GoogleTest) need the same flags: mixed instrumentation of libc++ containers breaks them.
  add_compile_options(${EIGENKLEID_SANITIZERS})
  add_link_options(${EIGENKLEID_SANITIZERS})
endif()

# PCRE2 for the regular expressions: the installed 8-bit library, or the pinned release as a static library.
set(EIGENKLEID_PCRE2_FOUND "")
if(EIGENKLEID_USE_SYSTEM_PCRE2)
  find_path(EIGENKLEID_PCRE2_INCLUDE_DIR pcre2.h)
  # First next to the header: the macOS SDK has a library of Apple without a header.
  find_library(EIGENKLEID_PCRE2_LIBRARY pcre2-8 HINTS "${EIGENKLEID_PCRE2_INCLUDE_DIR}/../lib")
  mark_as_advanced(EIGENKLEID_PCRE2_INCLUDE_DIR EIGENKLEID_PCRE2_LIBRARY)
  if(EIGENKLEID_PCRE2_INCLUDE_DIR AND EIGENKLEID_PCRE2_LIBRARY)
    file(STRINGS "${EIGENKLEID_PCRE2_INCLUDE_DIR}/pcre2.h" LINES REGEX "^#define PCRE2_(MAJOR|MINOR) +[0-9]+")
    string(REGEX REPLACE "[^0-9;]*PCRE2_[A-Z]+ +([0-9]+)[^;]*" "\\1" LINES "${LINES}")
    string(REPLACE ";" "." EIGENKLEID_PCRE2_FOUND "${LINES}")
  endif()
endif()
# Version 10.43 has lookbehinds of variable length.
if(EIGENKLEID_PCRE2_FOUND VERSION_GREATER_EQUAL 10.43)
  message(STATUS "EigenKleid: using installed PCRE2 ${EIGENKLEID_PCRE2_FOUND} (${EIGENKLEID_PCRE2_LIBRARY})")
  # Only this header, so that the other headers of its folder do not come before those of the downloads.
  configure_file("${EIGENKLEID_PCRE2_INCLUDE_DIR}/pcre2.h" "${PROJECT_BINARY_DIR}/pcre2-include/pcre2.h" COPYONLY)
  target_include_directories(EigenKleid SYSTEM INTERFACE $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/pcre2-include>)
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:${EIGENKLEID_PCRE2_LIBRARY}>)
else()
  enable_language(C)
  include(FetchContent)
  set(EIGENKLEID_PCRE2_VERSION 10.50)
  FetchContent_Declare(pcre2
    URL https://github.com/PCRE2Project/pcre2/releases/download/pcre2-${EIGENKLEID_PCRE2_VERSION}/pcre2-${EIGENKLEID_PCRE2_VERSION}.tar.bz2
    URL_HASH SHA256=7fab184d17d8f24f52deb4eb3782af7484541913cbc75295c5d292b1cf9e1a1d
    SOURCE_SUBDIR sources-only
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(pcre2)
  # In a function, so that these settings do not change the other projects.
  function(eigenkleid_add_pcre2)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_STATIC_LIBS ON)
    set(PCRE2_STATIC_PIC ON)
    set(PCRE2_BUILD_PCRE2GREP OFF)
    set(PCRE2_BUILD_TESTS OFF)
    set(PCRE2_SHOW_REPORT OFF)
    set(PCRE2_SUPPORT_JIT AUTO CACHE STRING "Just-in-time compiler of PCRE2 (OFF, ON, or AUTO)")
    add_subdirectory("${pcre2_SOURCE_DIR}" "${pcre2_BINARY_DIR}" EXCLUDE_FROM_ALL)
  endfunction()
  eigenkleid_add_pcre2()
  message(STATUS "EigenKleid: using downloaded PCRE2 ${EIGENKLEID_PCRE2_VERSION}")
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:pcre2-8-static>)
endif()

# The Metal backend is a compiled library, because the frameworks need Objective-C++.
if(EIGENKLEID_WITH_METAL)
  enable_language(OBJCXX)
  add_library(eigenkleid-metal STATIC src/Metal.mm)
  target_include_directories(eigenkleid-metal PRIVATE ${PROJECT_SOURCE_DIR})
  target_compile_features(eigenkleid-metal PRIVATE cxx_std_17)
  target_compile_options(eigenkleid-metal PRIVATE -fobjc-arc ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_libraries(eigenkleid-metal PRIVATE Eigen3::Eigen)
  foreach(F Foundation Metal MetalPerformanceShaders MetalPerformanceShadersGraph)
    target_link_libraries(eigenkleid-metal INTERFACE "-framework ${F}")
  endforeach()
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:eigenkleid-metal>)
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_METAL>)
endif()

# The CUDA backend compiles its kernels at run time, so it needs the libraries of the toolkit but not nvcc.
# It loads the driver at run time.
if(EIGENKLEID_WITH_CUDA)
  find_package(CUDAToolkit 11.0 REQUIRED)
  message(STATUS "EigenKleid: using CUDA ${CUDAToolkit_VERSION} (${CUDAToolkit_LIBRARY_DIR})")
  add_library(eigenkleid-cuda STATIC src/Cuda.cpp)
  target_include_directories(eigenkleid-cuda PRIVATE ${PROJECT_SOURCE_DIR})
  target_include_directories(eigenkleid-cuda SYSTEM PRIVATE ${CUDAToolkit_INCLUDE_DIRS})
  target_compile_features(eigenkleid-cuda PRIVATE cxx_std_17)
  target_compile_options(eigenkleid-cuda PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_libraries(eigenkleid-cuda PRIVATE Eigen3::Eigen CUDA::nvrtc CUDA::cublas CUDA::cufft CUDA::cusparse
    CUDA::cusolver ${CMAKE_DL_LIBS})
  # NVRTC opens this library by its name, which fails when the toolkit is not in a folder of the system.
  find_library(EIGENKLEID_NVRTC_BUILTINS nvrtc-builtins HINTS ${CUDAToolkit_LIBRARY_DIR})
  mark_as_advanced(EIGENKLEID_NVRTC_BUILTINS)
  if(EIGENKLEID_NVRTC_BUILTINS AND UNIX)
    target_link_libraries(eigenkleid-cuda INTERFACE -Wl,--no-as-needed "${EIGENKLEID_NVRTC_BUILTINS}" -Wl,--as-needed)
  endif()
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:eigenkleid-cuda>)
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_CUDA>)
endif()

# The audio backend. miniaudio loads the libraries of the system at run time, so none are needed for the build.
if(EIGENKLEID_WITH_AUDIO)
  # miniaudio v0.11.26 (public domain or MIT-0).
  include(FetchContent)
  set(EIGENKLEID_MINIAUDIO_COMMIT 877ea4a7c2601c7b0f2a44e83dfac42e6470fea6)
  FetchContent_Declare(miniaudio
    URL https://github.com/mackron/miniaudio/archive/${EIGENKLEID_MINIAUDIO_COMMIT}.tar.gz
    URL_HASH SHA256=b142cefa199ec27cfe77c5da7514d4a82fdc208444dd0abef947efeada14b60d
    SOURCE_SUBDIR sources-only
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(miniaudio)
  add_library(eigenkleid-audio STATIC src/Audio.cpp)
  target_include_directories(eigenkleid-audio PRIVATE ${PROJECT_SOURCE_DIR})
  target_include_directories(eigenkleid-audio SYSTEM PRIVATE "${miniaudio_SOURCE_DIR}")
  target_compile_features(eigenkleid-audio PRIVATE cxx_std_17)
  target_compile_definitions(eigenkleid-audio PRIVATE EIGENKLEID_WITH_AUDIO)
  target_compile_options(eigenkleid-audio PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_libraries(eigenkleid-audio PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:eigenkleid-audio>)
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_AUDIO>)
endif()

# The image files, with stb_image v2.34 and stb_image_write v1.19 (public domain).
if(EIGENKLEID_WITH_IMAGES)
  include(FetchContent)
  set(EIGENKLEID_STB_COMMIT 21866938dc8288aec83f31bb02e655a0d3847cd7)
  FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/${EIGENKLEID_STB_COMMIT}.tar.gz
    URL_HASH SHA256=53acae7521c3456309e5ca44a738819040e2c458b1a8e808d2950abbea5e146c
    SOURCE_SUBDIR sources-only
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(stb)
  add_library(eigenkleid-images STATIC src/Images.cpp)
  target_include_directories(eigenkleid-images PRIVATE ${PROJECT_SOURCE_DIR})
  target_include_directories(eigenkleid-images SYSTEM PRIVATE "${stb_SOURCE_DIR}")
  target_compile_features(eigenkleid-images PRIVATE cxx_std_17)
  target_compile_definitions(eigenkleid-images PRIVATE EIGENKLEID_WITH_IMAGES)
  target_compile_options(eigenkleid-images PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_libraries(eigenkleid-images PRIVATE Eigen3::Eigen)
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:eigenkleid-images>)
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_IMAGES>)
endif()

# The compressed files, with miniz (MIT license).
if(EIGENKLEID_WITH_ARCHIVES)
  include(FetchContent)
  set(EIGENKLEID_MINIZ_VERSION 3.1.2)
  FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/releases/download/${EIGENKLEID_MINIZ_VERSION}/miniz-${EIGENKLEID_MINIZ_VERSION}.zip
    URL_HASH SHA256=f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a
    SOURCE_SUBDIR sources-only
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(miniz)
  add_library(eigenkleid-archive STATIC src/Archive.cpp)
  target_include_directories(eigenkleid-archive PRIVATE ${PROJECT_SOURCE_DIR})
  target_include_directories(eigenkleid-archive SYSTEM PRIVATE "${miniz_SOURCE_DIR}")
  target_compile_features(eigenkleid-archive PRIVATE cxx_std_17)
  target_compile_definitions(eigenkleid-archive PRIVATE EIGENKLEID_WITH_ARCHIVES)
  target_compile_options(eigenkleid-archive PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_libraries(eigenkleid-archive PRIVATE Eigen3::Eigen)
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:eigenkleid-archive>)
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_ARCHIVES>)
endif()

# The C interface is one compiled file; the programs export its functions to the MEX files that they load.
if(EIGENKLEID_WITH_MEX)
  add_library(eigenkleid-mex STATIC src/Mex.cpp)
  target_include_directories(eigenkleid-mex PRIVATE ${PROJECT_SOURCE_DIR})
  target_compile_features(eigenkleid-mex PRIVATE cxx_std_17)
  target_compile_definitions(eigenkleid-mex PRIVATE EIGENKLEID_WITH_MEX)
  target_compile_options(eigenkleid-mex PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_libraries(eigenkleid-mex PRIVATE Eigen3::Eigen PUBLIC ${CMAKE_DL_LIBS})
  target_link_libraries(EigenKleid INTERFACE $<BUILD_INTERFACE:eigenkleid-mex>)
  target_link_options(EigenKleid INTERFACE $<BUILD_INTERFACE:-rdynamic>)
  target_compile_definitions(EigenKleid INTERFACE $<BUILD_INTERFACE:EIGENKLEID_WITH_MEX>
    $<BUILD_INTERFACE:EIGENKLEID_MEX_INCLUDE="${PROJECT_SOURCE_DIR}/EigenKleid/mex">)
endif()

# Compiled interpreter: the parts in src/ are built once, and client code declares them extern. These are the parts of one
# configuration; the parts in EIGENKLEID_SHARED_PARTS do not depend on it, and every configuration uses them.
set(EIGENKLEID_PARTS Interpreter Indexing Ops OpsMatrix SparseOps Gpu LibraryCore LibraryText LibraryMath LibraryLinalg
    LibrarySvd LibraryFactor LibraryQr LibraryEig LibraryDecomposition LibraryDecompositionReal
    LibraryDecompositionComplex LibraryDecompositionSparse LibrarySparse LibraryIterative LibraryEigs LibraryMatrix
    LibraryGallery LibraryPencil LibraryPolygon LibraryProgramming LibraryFile LibraryObject LibraryDatetime LibrarySymbolic LibraryParallel LibraryMex LibraryGraphics LibrarySpecial
    LibraryAudio LibraryNetwork LibraryUi)
set(EIGENKLEID_SHARED_PARTS Objects DenseFactorReal DenseFactorComplex DenseSvdReal DenseSvdRealSingle DenseSvdComplex
    DenseSvdComplexSingle DenseQz DenseEigenReal DenseEigenComplex)
# Operators new and delete for a whole program. An object library, because the linker leaves out a file of a static library
# that only replaces them.
add_library(eigenkleid_small_blocks OBJECT EXCLUDE_FROM_ALL src/SmallBlocks.cpp)
add_library(EigenKleid::small_blocks ALIAS eigenkleid_small_blocks)
target_include_directories(eigenkleid_small_blocks PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>)
target_compile_features(eigenkleid_small_blocks PUBLIC cxx_std_17)
target_compile_options(eigenkleid_small_blocks PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
# Without the size of a block from the compiler, operator delete cannot use the lists, or needs more time.
set(EIGENKLEID_SIZED_DELETE $<$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang>:-fsized-deallocation>)
target_compile_options(eigenkleid_small_blocks PUBLIC ${EIGENKLEID_SIZED_DELETE})
function(eigenkleid_add_library NAME)
  list(TRANSFORM ARGN PREPEND "${PROJECT_SOURCE_DIR}/src/")
  list(TRANSFORM ARGN APPEND ".cpp")
  add_library(${NAME} ${ARGN})
  target_link_libraries(${NAME} PUBLIC EigenKleid)
  target_compile_definitions(${NAME} PUBLIC EIGENKLEID_EXTERN_TEMPLATES)
  target_compile_options(${NAME} PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS} ${EIGENKLEID_SIZED_DELETE})
  target_link_options(${NAME} PUBLIC ${EIGENKLEID_SANITIZERS})
endfunction()
if(EIGENKLEID_BUILD_LIBRARY)
  eigenkleid_add_library(eigenkleid ${EIGENKLEID_PARTS} ${EIGENKLEID_SHARED_PARTS})
  add_library(EigenKleid::eigenkleid ALIAS eigenkleid)
  # The downloaded PCRE2 is a part of the library, so that a program that is not built by CMake needs no other file.
  if(TARGET pcre2-8-static)
    target_sources(eigenkleid PRIVATE $<TARGET_OBJECTS:pcre2-8-static>)
  endif()
  set(EIGENKLEID_LINK eigenkleid)
else()
  set(EIGENKLEID_LINK EigenKleid)
endif()

if(EIGENKLEID_BUILD_CLI)
  add_executable(eigenkleid-cli cli/eigenkleid.cpp)
  set_target_properties(eigenkleid-cli PROPERTIES OUTPUT_NAME eigenkleid)
  target_link_libraries(eigenkleid-cli PRIVATE ${EIGENKLEID_LINK} eigenkleid_small_blocks)
  target_compile_options(eigenkleid-cli PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
  target_link_options(eigenkleid-cli PRIVATE ${EIGENKLEID_SANITIZERS})
  if(EIGENKLEID_CLI_ISOCLINE)
    # isocline v1.1.0 (MIT); only its single-file C source is built, for the command-line program alone.
    enable_language(C)
    include(FetchContent)
    set(EIGENKLEID_ISOCLINE_COMMIT d55a58139badbe83d61c5d89954fa5bddcabe6d7)
    FetchContent_Declare(isocline
      URL https://github.com/daanx/isocline/archive/${EIGENKLEID_ISOCLINE_COMMIT}.tar.gz
      URL_HASH SHA256=5af3ce0381ee0278f42c6d3cce837a6106adde4ef9f2375adbbf75431791813a
      SOURCE_SUBDIR sources-only
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(isocline)
    add_library(eigenkleid-isocline STATIC "${isocline_SOURCE_DIR}/src/isocline.c")
    target_include_directories(eigenkleid-isocline PUBLIC "${isocline_SOURCE_DIR}/include")
    set_target_properties(eigenkleid-isocline PROPERTIES C_STANDARD 99)
    target_link_libraries(eigenkleid-cli PRIVATE eigenkleid-isocline)
    target_compile_definitions(eigenkleid-cli PRIVATE EIGENKLEID_ISOCLINE)
  endif()
endif()

# What selects the shim fuzz/FuzzHost.h. All parts of one program must agree on it.
set(EIGENKLEID_FUZZ_DEFINITIONS EIGENKLEID_HOST_HEADER="${PROJECT_SOURCE_DIR}/fuzz/FuzzHost.h"
    EIGENKLEID_FUZZ_FIXTURES="${PROJECT_SOURCE_DIR}/fuzz/fixtures")
if(EIGENKLEID_BUILD_FUZZ)
  add_executable(eigenkleid-fuzz fuzz/FuzzEval.cpp)
  eigenkleid_add_library(eigenkleid-fuzz-library ${EIGENKLEID_PARTS} ${EIGENKLEID_SHARED_PARTS})
  target_compile_definitions(eigenkleid-fuzz-library PUBLIC ${EIGENKLEID_FUZZ_DEFINITIONS} PRIVATE
                             EIGENKLEID_CONFIG=FuzzConfig
                             EIGENKLEID_CONFIG_HEADER="${PROJECT_SOURCE_DIR}/fuzz/FuzzConfig.h")
  target_compile_options(eigenkleid-fuzz-library PRIVATE -O1 -UNDEBUG -fsanitize=fuzzer-no-link,${EIGENKLEID_FUZZ_SANITIZERS})
  target_link_libraries(eigenkleid-fuzz PRIVATE eigenkleid-fuzz-library)
  target_compile_options(eigenkleid-fuzz PRIVATE -O1 -UNDEBUG -fsanitize=fuzzer,${EIGENKLEID_FUZZ_SANITIZERS})
  target_link_options(eigenkleid-fuzz PRIVATE -fsanitize=fuzzer,${EIGENKLEID_FUZZ_SANITIZERS})
endif()

if(EIGENKLEID_BUILD_TESTS)
  include(FetchContent)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v${EIGENKLEID_GTEST_VERSION}.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(googletest)
  enable_testing()
  add_subdirectory(tests)
endif()

if(EIGENKLEID_BUILD_BENCH)
  include(FetchContent)
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(benchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v${EIGENKLEID_BENCHMARK_VERSION}.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(benchmark)
  add_subdirectory(bench)
endif()

include(GNUInstallDirs)
install(FILES EigenKleid.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY EigenKleid DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS EigenKleid EXPORT EigenKleidTargets)
if(EIGENKLEID_BUILD_LIBRARY)
  install(TARGETS eigenkleid EXPORT EigenKleidTargets)
endif()
if(EIGENKLEID_BUILD_CLI)
  install(TARGETS eigenkleid-cli)
  # The folder that matlabroot gives, with a file, because some package managers remove empty folders.
  install(FILES cli/matlabroot.txt DESTINATION lib/eigenkleid)
endif()
