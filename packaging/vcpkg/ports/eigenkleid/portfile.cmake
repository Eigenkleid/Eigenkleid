vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO Eigenkleid/Eigenkleid
    REF "v${VERSION}"
    SHA512 d22537394e72b33ab22e51034b5946dbc174ffd00595c32b7efc11bba01b9b7cdc546227bc4b234b1062c01c50bc9628b145e078d451bbc2e2cd78b078f17348
    HEAD_REF main
)

vcpkg_check_features(OUT_FEATURE_OPTIONS FEATURE_OPTIONS
    FEATURES
        archives EIGENKLEID_WITH_ARCHIVES
        audio    EIGENKLEID_WITH_AUDIO
        hdf5     EIGENKLEID_WITH_HDF5
        images   EIGENKLEID_WITH_IMAGES
        mex      EIGENKLEID_WITH_MEX
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        ${FEATURE_OPTIONS}
        -DEIGENKLEID_BUILD_BENCH=OFF
        -DEIGENKLEID_BUILD_CLI=OFF
        -DEIGENKLEID_BUILD_TESTS=OFF
        -DEIGENKLEID_USE_SYSTEM_EIGEN=ON
        -DEIGENKLEID_USE_SYSTEM_MINIAUDIO=ON
        -DEIGENKLEID_USE_SYSTEM_MINIZ=ON
        -DEIGENKLEID_USE_SYSTEM_PCRE2=ON
        -DEIGENKLEID_USE_SYSTEM_STB=ON
)
vcpkg_cmake_install()

# The fixup keeps only the CMake files of the config folder, so the object library goes to the folder of the libraries.
foreach(CONFIG IN ITEMS debug release)
    set(LIB_FOLDER "${CURRENT_PACKAGES_DIR}/lib")
    if(CONFIG STREQUAL "debug")
        set(LIB_FOLDER "${CURRENT_PACKAGES_DIR}/debug/lib")
    endif()
    file(GLOB OBJECTS "${LIB_FOLDER}/cmake/Eigenkleid/objects-*")
    if(OBJECTS)
        get_filename_component(NAME "${OBJECTS}" NAME)
        file(RENAME "${OBJECTS}" "${LIB_FOLDER}/${NAME}")
        vcpkg_replace_string("${LIB_FOLDER}/cmake/Eigenkleid/EigenkleidTargets-${CONFIG}.cmake"
            "/lib/cmake/Eigenkleid/objects-" "/lib/objects-")
    endif()
endforeach()
vcpkg_cmake_config_fixup(CONFIG_PATH lib/cmake/Eigenkleid)
vcpkg_fixup_pkgconfig()

file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
    "${CURRENT_PACKAGES_DIR}/share/doc"
)
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE" "${SOURCE_PATH}/NOTICE")
