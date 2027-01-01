cmake_minimum_required(VERSION 3.15)
project(test_package LANGUAGES CXX)

find_package(Eigenkleid REQUIRED CONFIG)

add_executable(test_package test_package.cpp)
target_link_libraries(test_package PRIVATE Eigenkleid::eigenkleid)
target_compile_features(test_package PRIVATE cxx_std_17)

add_executable(test_headers test_headers.cpp)
target_link_libraries(test_headers PRIVATE Eigenkleid::Eigenkleid)
target_compile_features(test_headers PRIVATE cxx_std_17)
