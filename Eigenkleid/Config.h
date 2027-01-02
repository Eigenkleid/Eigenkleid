// Eigenkleid: compile-time feature configuration of Interpreter<Config>.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Config_H
#define Eigenkleid_Config_H

#include "Features.h"

// The code of a class with virtual functions belongs to its destructor, when that is not inline: other files then only
// refer to it. A compiled library has these destructors in src/Objects.cpp; without one they are inline.
#ifndef EIGENKLEID_EXTERN_TEMPLATES
#define EIGENKLEID_HOME_OF_OBJECTS
#define EIGENKLEID_HOME inline
#elif defined(EIGENKLEID_COMPILE_OBJECTS)
#define EIGENKLEID_HOME_OF_OBJECTS
#define EIGENKLEID_HOME
#endif

namespace Eigenkleid {

// All language features. A custom Config derives from this and turns features off.
struct DefaultConfig {
  static constexpr bool complex = true;     // complex values and imaginary literals
  static constexpr bool integers = true;    // int8 ... uint64 and single
  static constexpr bool containers = true;  // cell arrays and struct arrays
  static constexpr bool strings = true;     // char arrays and string arrays
  static constexpr bool handles = true;     // function handles and anonymous functions
  static constexpr bool classdef = true;    // classdef files
  static constexpr bool sparse = true;      // sparse double and logical matrices
  static constexpr bool files = true;       // file, folder and search path functions
  static constexpr bool mex = true;         // compiled C and C++ functions; only in builds with EIGENKLEID_WITH_MEX
  static constexpr bool parallel = true;    // worker threads: parpool, parfeval, parfor, spmd
  static constexpr bool gpu = true;         // gpuArray; without a GPU backend its values stay on the CPU
  static constexpr bool graphics = true;    // figures, axes and plots that exist only in memory; nothing is drawn
  static constexpr bool audio = true;       // sound, audioplayer, audiorecorder; the device needs EIGENKLEID_WITH_AUDIO
  static constexpr bool network = true;     // urlread, webread, ...; a request needs EIGENKLEID_WITH_NETWORK
  static constexpr bool symbolic = true;    // the class sym: expressions with symbols and exact numbers
  static constexpr bool deepLearning = true;  // neural networks: losses, batches, layers, networks
  // Functions inside of each other at the start; set(0, 'RecursionLimit', n) changes it for one interpreter.
  static constexpr int maxRecursion = 500;
  static constexpr int maxWorkers = 4096;              // worker threads of all pools of the process
  static constexpr size_t maxTasks = size_t(1) << 30;  // tasks of parfeval that wait in one pool
  // Whether the parsed library functions stay for the next interpreter of the process: for programs that make many.
  // The sources of addScriptFunctions must then exist until the end of the process.
  static constexpr bool keepLibrary = false;
  // 1 as in octave, or 0: subscripts, 'end' and index outputs of builtins. With 0 there are only builtins: the library
  // functions in the math language need subscripts from 1.
  static constexpr int indexBase = 1;
};

// The smallest interpreter: real double and logical matrices only.
struct MinimalConfig : DefaultConfig {
  static constexpr bool complex = false;
  static constexpr bool integers = false;
  static constexpr bool containers = false;
  static constexpr bool strings = false;
  static constexpr bool handles = false;
  static constexpr bool classdef = false;
  static constexpr bool sparse = false;
  static constexpr bool files = false;
  static constexpr bool mex = false;
  static constexpr bool parallel = false;
  static constexpr bool gpu = false;
  static constexpr bool graphics = false;
  static constexpr bool audio = false;
  static constexpr bool network = false;
  static constexpr bool symbolic = false;
  static constexpr bool deepLearning = false;
};

template <typename Config>
Features featuresOf() {
  Features f;
  f.complex = Config::complex;
  f.classdef = Config::classdef;
  f.containers = Config::containers;
  f.strings = Config::strings;
  f.handles = Config::handles;
  return f;
}

}  // namespace Eigenkleid

#endif
