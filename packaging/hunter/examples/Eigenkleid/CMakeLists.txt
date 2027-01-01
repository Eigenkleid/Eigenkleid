cmake_minimum_required(VERSION 3.18)

# Emulate HunterGate:
# * https://github.com/hunter-packages/gate
include("../common.cmake")

project(download-Eigenkleid LANGUAGES CXX)

# DOCUMENTATION_START {
hunter_add_package(Eigenkleid)
find_package(Eigenkleid CONFIG REQUIRED)

add_executable(boo boo.cpp)
target_link_libraries(boo PUBLIC Eigenkleid::eigenkleid)
# DOCUMENTATION_END }
