# A program of a user that finds an installed Eigenkleid. It has only C++, because a user does not know of other languages.
cmake_minimum_required(VERSION 3.18)
project(UsesEigenkleid LANGUAGES CXX)
find_package(Eigenkleid 0.2 CONFIG REQUIRED)

add_executable(compiled ../parts.cpp)
target_link_libraries(compiled PRIVATE Eigenkleid::eigenkleid Eigenkleid::small_blocks)
target_compile_definitions(compiled PRIVATE WITH_SMALL_BLOCKS)
add_executable(beside ../beside.cpp)
target_link_libraries(beside PRIVATE Eigenkleid::eigenkleid)
add_executable(headers ../small.cpp)
target_link_libraries(headers PRIVATE Eigenkleid::Eigenkleid)
