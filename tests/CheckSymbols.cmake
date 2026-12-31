# Fails when the library LIBRARY, which uses the shim fuzz/FuzzHost.h, refers to a function that writes files, starts a
# process, loads code or uses the network:
# cmake -DNM=<nm> -DOBJDUMP=<objdump> -DLIBRARY=<file> -P CheckSymbols.cmake
cmake_minimum_required(VERSION 3.18)
execute_process(COMMAND ${NM} -C -u ${LIBRARY} OUTPUT_VARIABLE SYMBOLS RESULT_VARIABLE RESULT ERROR_QUIET)
if(NOT RESULT EQUAL 0 OR NOT SYMBOLS MATCHES "Eigenkleid::")
  message(FATAL_ERROR "The symbols of ${LIBRARY} cannot be read")
endif()
set(C_NAMES popen system v?fork exec[lv]p?e? posix_spawnp? kill fdopen freopen open openat creat unlink unlinkat remove
    rename renameat mkdir rmdir ch?mod chown chdir symlink link truncate ftruncate mkstemps? mkdtemp tmpfile setenv
    unsetenv putenv dlopen socket connect)
string(REPLACE ";" "|" C_NAMES "${C_NAMES}")
set(FOUND)
string(REPLACE ";" "," SYMBOLS "${SYMBOLS}")
string(REPLACE "\n" ";" SYMBOLS "${SYMBOLS}")
foreach(SYMBOL ${SYMBOLS})
  string(STRIP "${SYMBOL}" SYMBOL)  # CMake before 4.1 takes no pattern that matches an empty text
  string(REGEX REPLACE "^U +" "" SYMBOL "${SYMBOL}")
  if(SYMBOL MATCHES "^_?_?(${C_NAMES})(\\$.*|@.*)?$"
     OR SYMBOL MATCHES "filesystem::(__)?(remove|rename|create_|copy|permissions|resize_file|last_write_time\\(.*,.*,)"
     OR SYMBOL MATCHES "filesystem::(__)?current_path\\([^)]*path const"
     OR SYMBOL MATCHES "basic_o?fstream<"
     OR SYMBOL MATCHES "Eigenkleid::(mex::call|audio::deviceBackend|net::curlBackend)\\(")
    list(APPEND FOUND "${SYMBOL}")
  endif()
endforeach()
if("open" IN_LIST FOUND AND OBJDUMP)
  # On Linux, Eigen opens files of /sys/devices/system/cpu read-only for the cache sizes, and has no option against it.
  set(OTHER [[/^RELOCATION RECORDS/ { section = $NF }
    $NF ~ /^open([-+@].*)?$/ { if (section ~ /[.]_ZN5Eigen8internal13readSysfsLineI/) ++eigen; else { ++other; print "open in " section } }
    END { if (!eigen && !other) print "open, in no section that objdump shows" }]])
  execute_process(COMMAND ${OBJDUMP} -r ${LIBRARY} COMMAND awk "${OTHER}" OUTPUT_VARIABLE OTHER RESULTS_VARIABLE RESULTS)
  if(RESULTS STREQUAL "0;0")
    list(REMOVE_ITEM FOUND open)
    string(REGEX REPLACE "[][]:?" "" OTHER "${OTHER}")
    string(REGEX REPLACE "\n$" "" OTHER "${OTHER}")
    string(REPLACE "\n" ";" OTHER "${OTHER}")
    list(APPEND FOUND ${OTHER})
  endif()
endif()
if(FOUND)
  list(REMOVE_DUPLICATES FOUND)
  string(REPLACE ";" "\n  " FOUND "${FOUND}")
  message(FATAL_ERROR "The fuzz configuration refers to functions that reach outside:\n  ${FOUND}\n"
                      "The library must call them through Eigenkleid/Host.h, and fuzz/FuzzHost.h must refuse them.")
endif()
