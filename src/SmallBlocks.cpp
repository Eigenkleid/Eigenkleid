// Operators new and delete with lists of free small blocks for each thread; see SmallBlocks.h. The interpreter makes
// two small blocks for each small array, and the allocator of the system keeps only a few of each size at hand.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/SmallBlocks.h"

#include <cstdlib>
#include <new>

#ifdef EIGENKLEID_SMALL_BLOCKS

#ifdef __APPLE__
#include <malloc/malloc.h>
#endif

void operator delete(void* p, std::size_t n) noexcept;  // some compilers declare it only with an option

namespace {

struct Block {
  Block* next;
};

constexpr std::size_t classes = 16;  // blocks of up to 264 bytes with glibc, and of up to 256 bytes elsewhere
constexpr unsigned perClass = 128;   // blocks that a thread keeps of each size, together less than 300 KB

// Each block comes from malloc and has the size of its class, which is a size that malloc gives anyway. So it can go
// into the list of any thread, or back to free, also when another module allocated it.
constexpr std::size_t classOf(std::size_t n) {
#ifdef __GLIBC__
  return n <= 24 ? 1 : (n + 7) >> 4;  // 24, 40, 56, ...
#else
  return n <= 16 ? 1 : (n + 15) >> 4;  // 16, 32, 48, ...
#endif
}
constexpr std::size_t sizeOf(std::size_t c) {
#ifdef __GLIBC__
  return (c << 4) + 8;
#else
  return c << 4;
#endif
}
static_assert(sizeOf(classOf(1)) >= sizeof(Block) && sizeOf(classOf(25)) >= 25 && sizeOf(classOf(40)) >= 40 &&
                  sizeOf(classOf(41)) >= 41,
              "a block must hold its class");

// Without a constructor and a destructor, because blocks are freed before and after those of other thread variables.
struct Lists {
  Block* head[classes + 1];
  unsigned count[classes + 1];
  unsigned limit;  // 0 until the first block comes, and after the end of the thread
  bool ended;
};
thread_local Lists lists;

struct AtEnd {
  bool used = false;
  ~AtEnd() {
    Lists& l = lists;
    l.limit = 0;
    l.ended = true;
    for (std::size_t c = 1; c <= classes; ++c)
      while (Block* b = l.head[c]) {
        l.head[c] = b->next;
        --l.count[c];
        std::free(b);
      }
  }
};
thread_local AtEnd atEnd;

// The first block of a thread, or one that comes when its list is full or the thread ends.
void keepOrFree(void* p, std::size_t c) noexcept {
  Lists& l = lists;
  if (l.limit || l.ended) return std::free(p);
  atEnd.used = true;  // makes the object, so that its destructor runs
  l.limit = perClass;
  l.head[c] = new (p) Block{nullptr};
  l.count[c] = 1;
}

}  // namespace

std::size_t Eigenkleid::smallBlocksKept() {
  std::size_t n = 0;
  for (const unsigned k : lists.count) n += k;
  return n;
}

bool Eigenkleid::smallBlocksActive() {
  // Pointers, because compilers assume that the operators change nothing that a program can see.
  void* (*volatile get)(std::size_t) = ::operator new;
  void (*volatile put)(void*, std::size_t) = ::operator delete;
  const std::size_t n = 200;
  void* const a = get(n);
  const std::size_t before = smallBlocksKept();
  put(a, n);
  return smallBlocksKept() == before + 1;
}

void* operator new(std::size_t n) {
  const std::size_t c = classOf(n);
  if (c <= classes) {
    Lists& l = lists;
    if (Block* b = l.head[c]) {
      l.head[c] = b->next;
      --l.count[c];
      return b;
    }
    n = sizeOf(c);
  }
  for (;;) {
    if (void* p = std::malloc(n)) return p;
    const std::new_handler handler = std::get_new_handler();
    if (!handler) throw std::bad_alloc();
    handler();
  }
}

namespace {
inline void give(void* p, std::size_t c) noexcept {
  if (!p || c == 0 || c > classes) return std::free(p);
  Lists& l = lists;
  if (l.count[c] >= l.limit) return keepOrFree(p, c);
  l.head[c] = new (p) Block{l.head[c]};
  ++l.count[c];
}
}  // namespace

void operator delete(void* p, std::size_t n) noexcept { give(p, classOf(n)); }
// From code whose compiler does not give the size. To ask glibc for it takes longer than the lists save.
void operator delete(void* p) noexcept {
#ifdef __APPLE__
  if (p) give(p, malloc_size(p) >> 4);
#else
  std::free(p);
#endif
}

void* operator new[](std::size_t n) { return operator new(n); }
void operator delete[](void* p) noexcept { operator delete(p); }
void operator delete[](void* p, std::size_t n) noexcept { operator delete(p, n); }

#else

std::size_t Eigenkleid::smallBlocksKept() { return 0; }
bool Eigenkleid::smallBlocksActive() { return false; }

#endif  // EIGENKLEID_SMALL_BLOCKS
