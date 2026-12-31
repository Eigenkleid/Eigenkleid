# Second-level tests: speed and big-O scaling. Run locally in a Release build:
#   cmake --build build --target bench
add_executable(eigenkleid-bench Scaling.cpp)
target_link_libraries(eigenkleid-bench PRIVATE ${EIGENKLEID_LINK} benchmark::benchmark)
target_compile_options(eigenkleid-bench PRIVATE ${EIGENKLEID_WARNINGS})
add_custom_target(bench COMMAND eigenkleid-bench DEPENDS eigenkleid-bench USES_TERMINAL)
