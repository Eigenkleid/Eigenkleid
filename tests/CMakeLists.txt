# Fast internal checks, run by CI: ctest --test-dir build
include(GoogleTest)

set(INTERP_TESTS InterpTest.cpp InterpChangedTest.cpp InterpClassTest.cpp InterpConfigTest.cpp InterpDatetimeTest.cpp InterpFileTest.cpp InterpImageTest.cpp
    InterpLanguageTest.cpp InterpNumericTest.cpp InterpParallelTest.cpp InterpProgrammingTest.cpp PolygonTest.cpp
    InterpSafetyTest.cpp InterpTableTest.cpp SymbolicTest.cpp DeepLearningTest.cpp)
add_executable(eigenkleid_tests ParseTest.cpp ApiTest.cpp ${INTERP_TESTS} ArchiveTest.cpp MexTest.cpp AudioTest.cpp NetworkTest.cpp SystemTest.cpp UiTest.cpp
               GrowthTest.cpp LineEditTest.cpp SettingsTest.cpp ToolboxTest.cpp GroupsTest.cpp ModelsTest.cpp GraphTest.cpp PatternTest.cpp FirstStartTest.cpp)
target_link_libraries(eigenkleid_tests PRIVATE ${EIGENKLEID_LINK} GTest::gtest_main)
if(EIGENKLEID_BUILD_LIBRARY)
  # Two other configurations, in few files because each part of them is small. They use the shared parts of eigenkleid.
  eigenkleid_add_library(eigenkleid_minimal Interpreter Indexing Ops OpsMatrix SparseOps Gpu LibraryCore LibraryText
                       LibraryMath LibraryLinalg LibrarySvd LibraryFactor LibraryQr LibraryEig LibraryDecomposition
                       LibraryDecompositionReal LibrarySparse LibraryIterative LibraryEigs LibraryMatrix
                       LibraryGallery LibraryPencil LibraryPolygon LibraryProgramming LibraryObject LibraryDatetime LibrarySymbolic LibraryParallel LibrarySpecial)
  target_compile_definitions(eigenkleid_minimal PRIVATE EIGENKLEID_CONFIG=Eigenkleid::MinimalConfig)
  # The header leaves out the parts that do not depend on the index base.
  eigenkleid_add_library(eigenkleid_zero_based Interpreter Indexing Gpu LibraryCore LibraryText LibraryMath LibrarySparse
                       LibraryFile LibraryObject LibraryDatetime LibrarySymbolic LibraryParallel)
  target_compile_definitions(eigenkleid_zero_based PRIVATE EIGENKLEID_CONFIG=ZeroBased
                             EIGENKLEID_CONFIG_HEADER="${CMAKE_CURRENT_SOURCE_DIR}/ZeroBased.h")
  # The configuration of the fuzz target, to check what it can reach. Its host is the shim, so it has a program of its
  # own and its own Objects; only the dense parts, which do not use the host, come from eigenkleid. The code is only
  # checked, so it needs no optimization.
  if(UNIX)
    # Static also in a shared build, because CheckSymbols.cmake finds the callers of a function in the object files.
    set(SHARED "${BUILD_SHARED_LIBS}")
    set(BUILD_SHARED_LIBS OFF)
    eigenkleid_add_library(eigenkleid_fuzz_config ${EIGENKLEID_PARTS} Objects)
    set(BUILD_SHARED_LIBS "${SHARED}")
    target_compile_definitions(eigenkleid_fuzz_config PUBLIC ${EIGENKLEID_FUZZ_DEFINITIONS} PRIVATE EIGENKLEID_CONFIG=FuzzConfig
                               EIGENKLEID_CONFIG_HEADER="${PROJECT_SOURCE_DIR}/fuzz/FuzzConfig.h")
    target_compile_options(eigenkleid_fuzz_config PRIVATE -O0)
    target_link_libraries(eigenkleid_fuzz_config PUBLIC eigenkleid)
    add_executable(eigenkleid_fuzz_tests FuzzConfigTest.cpp)
    target_compile_definitions(eigenkleid_fuzz_tests PRIVATE EIGENKLEID_SOURCE_DIR="${PROJECT_SOURCE_DIR}/Eigenkleid")
    target_link_libraries(eigenkleid_fuzz_tests PRIVATE eigenkleid_fuzz_config GTest::gtest_main)
    target_compile_options(eigenkleid_fuzz_tests PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
    target_link_options(eigenkleid_fuzz_tests PRIVATE ${EIGENKLEID_SANITIZERS})
    gtest_discover_tests(eigenkleid_fuzz_tests DISCOVERY_TIMEOUT 60 DISCOVERY_MODE PRE_TEST)
    if(CMAKE_NM)
      add_test(NAME FuzzConfigSymbols COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DOBJDUMP=${CMAKE_OBJDUMP}
               -DLIBRARY=$<TARGET_FILE:eigenkleid_fuzz_config> -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckSymbols.cmake)
    endif()
  endif()
  set_target_properties(eigenkleid_minimal eigenkleid_zero_based PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 2)
  foreach(LIBRARY eigenkleid_minimal eigenkleid_zero_based)
    target_link_libraries(${LIBRARY} PUBLIC eigenkleid)
    target_link_libraries(eigenkleid_tests PRIVATE ${LIBRARY})
  endforeach()
endif()
target_compile_definitions(eigenkleid_tests PRIVATE EIGENKLEID_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/corpus"
                           EIGENKLEID_CLASS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/classes"
                           EIGENKLEID_BUILD_FOLDER="${PROJECT_BINARY_DIR}")
target_compile_options(eigenkleid_tests PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
target_link_options(eigenkleid_tests PRIVATE ${EIGENKLEID_SANITIZERS})
file(GLOB EIGENKLEID_CORPUS CONFIGURE_DEPENDS corpus/*.txt)
list(FILTER EIGENKLEID_CORPUS EXCLUDE REGEX "/parse\\.txt$")
file(GLOB EIGENKLEID_GOLDENS CONFIGURE_DEPENDS corpus/golden/*.txt)
# A changed corpus links the tests again, so that ctest finds the new cases.
set_target_properties(eigenkleid_tests PROPERTIES LINK_DEPENDS "${EIGENKLEID_CORPUS};${EIGENKLEID_GOLDENS}")
# The tests never change the preferences of the user, and never reach the internet.
gtest_discover_tests(eigenkleid_tests DISCOVERY_TIMEOUT 60 DISCOVERY_MODE PRE_TEST PROPERTIES
                     ENVIRONMENT "EIGENKLEID_PREFDIR=${CMAKE_CURRENT_BINARY_DIR}/preferences;EIGENKLEID_NETWORK=none")

# Tool for the local external-package regression test (tests/external/run_external.py).
# The operators new and delete of the eigenkleid program are those of a whole program, so their tests are one too.
find_package(Threads REQUIRED)
add_executable(eigenkleid_block_tests SmallBlocksTest.cpp)
target_link_libraries(eigenkleid_block_tests PRIVATE Eigenkleid::small_blocks GTest::gtest_main Threads::Threads)
target_compile_options(eigenkleid_block_tests PRIVATE ${EIGENKLEID_WARNINGS} ${EIGENKLEID_SANITIZERS})
target_link_options(eigenkleid_block_tests PRIVATE ${EIGENKLEID_SANITIZERS})
gtest_discover_tests(eigenkleid_block_tests DISCOVERY_TIMEOUT 60 DISCOVERY_MODE PRE_TEST)

add_executable(ParseFiles ParseFiles.cpp)
target_link_libraries(ParseFiles PRIVATE ${EIGENKLEID_LINK})
target_compile_options(ParseFiles PRIVATE ${EIGENKLEID_WARNINGS})

# Regenerates the goldens of each tests/corpus/<name>.txt with GNU Octave: cmake --build build --target octave-goldens
# (or octave-goldens-<name> for one file). parse.txt has syntax trees and no goldens.
find_program(OCTAVE_EXECUTABLE NAMES octave-cli octave)
if(OCTAVE_EXECUTABLE)
  add_custom_target(octave-goldens)
  set(C ${CMAKE_CURRENT_SOURCE_DIR}/corpus)
  foreach(FILE ${EIGENKLEID_CORPUS})
    get_filename_component(NAME ${FILE} NAME_WE)
    add_custom_target(octave-goldens-${NAME}
      COMMAND ${OCTAVE_EXECUTABLE} --no-gui --quiet --eval
              "interp_golden('${C}/${NAME}.txt', '${C}/golden/${NAME}.txt')"
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/octave VERBATIM)
    add_dependencies(octave-goldens octave-goldens-${NAME})
  endforeach()
endif()

# Tool for the local Octave and RunMat test-suite harness (tests/external/run_suites.py).
add_executable(SuiteRunner SuiteRunner.cpp)
target_link_libraries(SuiteRunner PRIVATE ${EIGENKLEID_LINK})
target_compile_options(SuiteRunner PRIVATE ${EIGENKLEID_WARNINGS})

# Programs of a user that are built with the installed package and with Eigenkleid as a subproject.
if(EIGENKLEID_TEST_PACKAGE AND NOT EIGENKLEID_SANITIZE)
  set(PARTS)
  foreach(PART IMAGES ARCHIVES AUDIO MEX)
    if(EIGENKLEID_WITH_${PART})
      string(TOLOWER ${PART} PART)
      list(APPEND PARTS ${PART})
    endif()
  endforeach()
  if(EIGENKLEID_HDF5_FOUND)
    list(APPEND PARTS hdf5)
  endif()
  if(EIGENKLEID_WITH_METAL OR EIGENKLEID_WITH_CUDA)
    list(APPEND PARTS gpu)
  endif()
  # The subproject has the options and the downloads of this build.
  set(SUBPROJECT_SETTINGS)
  foreach(NAME WITH_HDF5 WITH_METAL WITH_CUDA WITH_MEX WITH_AUDIO WITH_IMAGES WITH_ARCHIVES USE_SYSTEM_EIGEN
      USE_SYSTEM_PCRE2 USE_SYSTEM_MINIAUDIO USE_SYSTEM_STB USE_SYSTEM_MINIZ)
    list(APPEND SUBPROJECT_SETTINGS "-DEIGENKLEID_${NAME}=${EIGENKLEID_${NAME}}")
  endforeach()
  foreach(NAME eigen pcre2 miniaudio stb miniz)
    if(${NAME}_SOURCE_DIR)
      string(TOUPPER ${NAME} UPPER)
      list(APPEND SUBPROJECT_SETTINGS "-DFETCHCONTENT_SOURCE_DIR_${UPPER}=${${NAME}_SOURCE_DIR}")
    endif()
  endforeach()
  foreach(NAME PCRE2 MINIZ STB MINIAUDIO)
    foreach(KIND INCLUDE_DIR LIBRARY)
      if(EIGENKLEID_USE_SYSTEM_${NAME} AND EIGENKLEID_${NAME}_${KIND})
        list(APPEND SUBPROJECT_SETTINGS "-DEIGENKLEID_${NAME}_${KIND}=${EIGENKLEID_${NAME}_${KIND}}")
      endif()
    endforeach()
  endforeach()
  # What the user gave to find a library. The toolkit of CUDA is a part of the package, so only the subproject needs it.
  set(HINTS)
  foreach(NAME Eigen3_DIR Eigen3_ROOT HDF5_ROOT)
    if(${NAME})
      list(APPEND HINTS "-D${NAME}=${${NAME}}")
    endif()
  endforeach()
  if(EIGENKLEID_WITH_CUDA)
    list(APPEND SUBPROJECT_SETTINGS "-DCUDAToolkit_ROOT=${EIGENKLEID_CUDA_ROOT}")
  endif()
  if(BUILD_SHARED_LIBS)
    list(APPEND SUBPROJECT_SETTINGS -DBUILD_SHARED_LIBS=ON)
  endif()
  function(add_package_test NAME KIND)
    string(REPLACE ";" "|" PARTS "${PARTS}")
    string(REPLACE ";" "|" SETTINGS "${ARGN};${HINTS}")
    string(REPLACE ";" "|" PREFIXES "${CMAKE_PREFIX_PATH}")
    add_test(NAME ${NAME} COMMAND ${CMAKE_COMMAND} -DKIND=${KIND} "-DSOURCE=${PROJECT_SOURCE_DIR}"
             "-DBUILD=${PROJECT_BINARY_DIR}" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/package-${KIND}" -DCONFIG=$<CONFIG>
             "-DGENERATOR=${CMAKE_GENERATOR}" "-DCXX=${CMAKE_CXX_COMPILER}" "-DSTRIP=${CMAKE_STRIP}" "-DNM=${CMAKE_NM}" "-DSHARED=${BUILD_SHARED_LIBS}"
             "-DPKG_CONFIG=${PKG_CONFIG_EXECUTABLE}" "-DPARTS=${PARTS}" "-DSETTINGS=${SETTINGS}"
             "-DPREFIXES=${PREFIXES}" "-DLIBDIR=${CMAKE_INSTALL_LIBDIR}"
             -P ${CMAKE_CURRENT_SOURCE_DIR}/PackageTest.cmake)
    set_tests_properties(${NAME} PROPERTIES TIMEOUT 1500 PROCESSORS 2 LABELS package RESOURCE_LOCK package)
  endfunction()
  add_package_test(Package.Subproject subproject ${SUBPROJECT_SETTINGS})
  if(EIGENKLEID_INSTALL AND EIGENKLEID_BUILD_LIBRARY)
    add_package_test(Package.Installed installed)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND AND UNIX)
      add_package_test(Package.PkgConfig pkgconfig)
    endif()
  endif()
endif()

# The command-line program names the version of the project.
if(TARGET eigenkleid-cli)
  add_test(NAME Program.Version COMMAND eigenkleid-cli --version)
  set_tests_properties(Program.Version PROPERTIES PASS_REGULAR_EXPRESSION "^eigenkleid ${PROJECT_VERSION}\n$")
endif()
