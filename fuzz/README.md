# Fuzzing

`eigenkleid-fuzz` evaluates arbitrary programs with nearly the whole library: files, archives, images, sound, graphics,
classes and the parallel pool. Fuzzing is a local task and does not run in CI.

```sh
cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang \
  -DEIGENKLEID_BUILD_FUZZ=ON -DEIGENKLEID_SANITIZE=ON -DEIGENKLEID_BUILD_TESTS=OFF -DEIGENKLEID_WITH_METAL=OFF
cmake --build build-fuzz --target eigenkleid-fuzz
mkdir found && cd found && mkdir corpus
../tests/external/limited.py --memory 4 --timeout 330 \
  ../build-fuzz/eigenkleid-fuzz -timeout=20 -rss_limit_mb=3000 -malloc_limit_mb=500 -max_len=800 -len_control=0 -print_funcs=0 -dict=../fuzz/eigenkleid.dict \
  -max_total_time=300 corpus ../fuzz/corpus
```

The clang of Xcode has no libFuzzer; that of Homebrew (`llvm`) has it. `-DEIGENKLEID_FUZZ_SANITIZERS=thread` looks for data
races instead of memory errors. The sanitizers keep more memory with each program, so a run of more than about 10 minutes
needs a new start.

Always start the target, and each reproduction of a fault, with limits on memory and time. `-rss_limit_mb` alone does not
see compressed and swapped memory; `tests/external/limited.py` counts it.

## The host

The library uses files, the environment and processes only through `Eigenkleid::host` (`Eigenkleid/Host.h`). A normal build
has only other names for the functions of the C++ library there. The fuzz build selects `FuzzHost.h` with the macro
`EIGENKLEID_HOST_HEADER`:

- Reads work inside one folder, a copy of `fixtures/` that the target makes at its start. Paths that leave it, also
  through `..` and links, are refused, so an input cannot read the files of the user, and results do not depend on them.
- The environment has only a few fixed variables. `cd` changes a folder of the programs, not that of the process.
- Everything that writes, deletes, renames, changes the environment, starts a process, loads a MEX file or opens a sound
  device ends with the error `Eigenkleid:host:refused`.

A function of `std::filesystem` that `FuzzHost.h` does not have cannot be used by the library in the fuzz build. The tests
`FuzzConfig*` check the shim, the source code and the symbols of the compiled library.

## Limits

- Four workers in the process, and 64 waiting tasks (`FuzzConfig.h`); a pool without a size has two workers.
- 1000 loop iterations for each interpreter, except for one input of 16, and arrays of 65536 elements.
- After half a second the target interrupts the program as a user does. What does not end then is a fault, and `-timeout`
  reports it.

An empty array can have a huge size, such as `zeros(0, 2^53)`, as in Octave. A function that goes through each column of
one does not end in useful time. That is a fault: see `Interp.HugeEmptyArrays`.

The internal functions `el_...` do not check all arguments, because the library functions that call them do. A fault that
needs a direct call of one is not a fault of the library.
