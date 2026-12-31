// Eigenkleid: lists of free small blocks for each thread, for a program that links Eigenkleid::small_blocks.
// SPDX-License-Identifier: MPL-2.0
//
// That target replaces operator new and delete in all C++ code of the program. A program with another replacement, or
// with an allocator library that has one, must not link it.
#ifndef Eigenkleid_SmallBlocks_H
#define Eigenkleid_SmallBlocks_H

#include <cstddef>

// Not with sanitizers, which must see each block, and not on Windows, where each module has its own operator new.
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer)
#define EIGENKLEID_SANITIZED
#endif
#endif
#if !defined(_WIN32) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__) && \
    !defined(EIGENKLEID_SANITIZED)
#define EIGENKLEID_SMALL_BLOCKS
#endif

namespace Eigenkleid {
// Whether these operators are the ones of the program: false with sanitizers, on Windows, and when another operator new
// is used. On Linux the lists fill only from code whose compiler gives the size to operator delete; g++ does, and the
// target has the option for clang++.
bool smallBlocksActive();
// The number of free blocks that this thread keeps.
std::size_t smallBlocksKept();
}  // namespace Eigenkleid

#endif  // Eigenkleid_SmallBlocks_H
