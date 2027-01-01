# Targets for installed libraries. The build and the installed package both read this file.

# Eigenkleid::pcre2 with the 8-bit library, and the version in VERSION; no target when there is none of version 10.43,
# which has lookbehinds of variable length.
function(eigenkleid_find_pcre2 VERSION)
  set(${VERSION} "" PARENT_SCOPE)
  find_path(EIGENKLEID_PCRE2_INCLUDE_DIR pcre2.h)
  # First next to the header: the macOS SDK has a library of Apple without a header.
  find_library(EIGENKLEID_PCRE2_LIBRARY pcre2-8 HINTS "${EIGENKLEID_PCRE2_INCLUDE_DIR}/../lib")
  mark_as_advanced(EIGENKLEID_PCRE2_INCLUDE_DIR EIGENKLEID_PCRE2_LIBRARY)
  if(NOT EIGENKLEID_PCRE2_INCLUDE_DIR OR NOT EIGENKLEID_PCRE2_LIBRARY)
    return()
  endif()
  file(STRINGS "${EIGENKLEID_PCRE2_INCLUDE_DIR}/pcre2.h" LINES REGEX "^#define PCRE2_(MAJOR|MINOR) +[0-9]+")
  string(REGEX REPLACE "[^0-9;]*PCRE2_[A-Z]+ +([0-9]+)[^;]*" "\\1" LINES "${LINES}")
  string(REPLACE ";" "." FOUND "${LINES}")
  if(FOUND VERSION_LESS 10.43)
    return()
  endif()
  set(${VERSION} "${FOUND}" PARENT_SCOPE)
  if(NOT TARGET Eigenkleid::pcre2)
    # Only this header, so that the other headers of its folder do not come before those of other packages.
    set(FOLDER "${CMAKE_CURRENT_BINARY_DIR}/eigenkleid-pcre2")
    configure_file("${EIGENKLEID_PCRE2_INCLUDE_DIR}/pcre2.h" "${FOLDER}/pcre2.h" COPYONLY)
    add_library(Eigenkleid::pcre2 INTERFACE IMPORTED)
    target_include_directories(Eigenkleid::pcre2 INTERFACE "${FOLDER}")
    target_link_libraries(Eigenkleid::pcre2 INTERFACE "${EIGENKLEID_PCRE2_LIBRARY}")
  endif()
endfunction()

# Eigenkleid::hdf5, from the results of find_package(HDF5 COMPONENTS C).
function(eigenkleid_add_hdf5)
  if(TARGET Eigenkleid::hdf5)
    return()
  endif()
  add_library(Eigenkleid::hdf5 INTERFACE IMPORTED)
  # Its folder comes last, so that the other headers there do not come before those of other packages.
  foreach(DIR ${HDF5_C_INCLUDE_DIRS})
    if(MSVC)
      target_include_directories(Eigenkleid::hdf5 INTERFACE "${DIR}")
    else()
      target_compile_options(Eigenkleid::hdf5 INTERFACE "SHELL:-idirafter \"${DIR}\"")
    endif()
  endforeach()
  target_link_libraries(Eigenkleid::hdf5 INTERFACE ${HDF5_C_LIBRARIES})
  target_compile_definitions(Eigenkleid::hdf5 INTERFACE ${HDF5_C_DEFINITIONS})
endfunction()

# Eigenkleid::miniz, an installed miniz, when there is one.
function(eigenkleid_find_miniz)
  find_path(EIGENKLEID_MINIZ_INCLUDE_DIR miniz.h PATH_SUFFIXES miniz)
  find_library(EIGENKLEID_MINIZ_LIBRARY miniz)
  mark_as_advanced(EIGENKLEID_MINIZ_INCLUDE_DIR EIGENKLEID_MINIZ_LIBRARY)
  if(EIGENKLEID_MINIZ_INCLUDE_DIR AND EIGENKLEID_MINIZ_LIBRARY AND NOT TARGET Eigenkleid::miniz)
    add_library(Eigenkleid::miniz INTERFACE IMPORTED)
    target_include_directories(Eigenkleid::miniz INTERFACE "${EIGENKLEID_MINIZ_INCLUDE_DIR}")
    target_link_libraries(Eigenkleid::miniz INTERFACE "${EIGENKLEID_MINIZ_LIBRARY}")
  endif()
endfunction()

# Eigenkleid::nvrtc_builtins, after find_package(CUDAToolkit). NVRTC opens this library by its name, which fails when the
# toolkit is not in a folder of the system.
function(eigenkleid_add_nvrtc_builtins)
  find_library(EIGENKLEID_NVRTC_BUILTINS nvrtc-builtins HINTS ${CUDAToolkit_LIBRARY_DIR})
  mark_as_advanced(EIGENKLEID_NVRTC_BUILTINS)
  if(NOT TARGET Eigenkleid::nvrtc_builtins)
    add_library(Eigenkleid::nvrtc_builtins INTERFACE IMPORTED)
    if(EIGENKLEID_NVRTC_BUILTINS AND UNIX)
      target_link_libraries(Eigenkleid::nvrtc_builtins INTERFACE -Wl,--no-as-needed "${EIGENKLEID_NVRTC_BUILTINS}"
        -Wl,--as-needed)
    endif()
  endif()
endfunction()
