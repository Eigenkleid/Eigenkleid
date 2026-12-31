// Tests of the operators new and delete of EigenKleid::small_blocks.
// SPDX-License-Identifier: MPL-2.0
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "EigenKleid/SmallBlocks.h"

namespace {

struct Piece {
  unsigned char* data;
  size_t size;
  unsigned char mark;
  bool sized;
};
Piece make(std::mt19937& g) {
  Piece p{nullptr, g() % 5 ? 1 + g() % 300 : g() % 5000, static_cast<unsigned char>(g()), g() % 8 != 0};
  p.data = static_cast<unsigned char*>(::operator new(p.size));
  EXPECT_EQ(reinterpret_cast<uintptr_t>(p.data) % alignof(std::max_align_t), 0u);
  std::memset(p.data, p.mark, p.size);
  return p;
}
bool intact(const Piece& p) {
  for (size_t k = 0; k < p.size; ++k)
    if (p.data[k] != p.mark) return false;
  return true;
}
void drop(const Piece& p) {
  if (!p.sized) return ::operator delete(p.data);
#ifdef __cpp_sized_deallocation
  ::operator delete(p.data, p.size);
#else
  std::allocator<unsigned char>().deallocate(p.data, p.size);
#endif
}

TEST(SmallBlocks, ReportWhetherTheyWork) {
#ifdef EIGENKLEID_SMALL_BLOCKS
  EXPECT_TRUE(EigenKleid::smallBlocksActive());
  EXPECT_TRUE(EigenKleid::smallBlocksActive());
#else
  EXPECT_FALSE(EigenKleid::smallBlocksActive());
#endif
}

// No two living blocks share memory, whatever the order of new and delete is.
TEST(SmallBlocks, KeepTheirContents) {
  std::mt19937 g(1);
  std::vector<Piece> living;
  for (int k = 0; k < 200000; ++k)
    if (living.empty() || g() % 1000 < (living.size() < 2000 ? 550u : 450u)) {
      living.push_back(make(g));
    } else {
      std::swap(living[g() % living.size()], living.back());
      ASSERT_TRUE(intact(living.back())) << living.back().size;
      drop(living.back());
      living.pop_back();
    }
  for (const Piece& p : living) {
    ASSERT_TRUE(intact(p));
    drop(p);
  }
}

// Workers free the values that the client made, and the other way round; some threads end before.
TEST(SmallBlocks, FreedOnOtherThreads) {
  std::mutex mutex;
  std::vector<Piece> shared;
  std::vector<std::string> failures;
  for (int round = 0; round < 6; ++round) {
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < 6; ++t)
      threads.emplace_back([&, t] {
        std::mt19937 g(unsigned(round) * 10 + t);
        for (int k = 0; k < 20000; ++k) {
          const Piece mine = make(g);
          Piece other{nullptr, 0, 0, true};
          {
            const std::lock_guard<std::mutex> lock(mutex);
            shared.push_back(mine);
            if (shared.size() > 500) {
              std::swap(shared[g() % shared.size()], shared.back());
              other = shared.back();
              shared.pop_back();
            }
          }
          if (!other.data) continue;
          if (!intact(other)) {
            const std::lock_guard<std::mutex> lock(mutex);
            failures.push_back(std::to_string(other.size));
          }
          drop(other);
        }
      });
    for (std::thread& t : threads) t.join();
  }
  for (const Piece& p : shared) {
    EXPECT_TRUE(intact(p));
    drop(p);
  }
  EXPECT_EQ(failures, std::vector<std::string>());
}

// A thread keeps at most 128 blocks of each of the 16 sizes.
TEST(SmallBlocks, LimitForEachThread) {
  size_t kept = 0;
  std::thread([&] {
    std::vector<std::string*> many(5000);
    for (std::string*& s : many) s = new std::string(100, 'x');
    for (std::string* s : many) delete s;
    for (size_t n = 1; n < 400; ++n) {
      std::vector<std::vector<char>> v(300, std::vector<char>(n));
    }
    kept = EigenKleid::smallBlocksKept();
  }).join();
  EXPECT_LE(kept, 128u * 16u);
#if defined(EIGENKLEID_SMALL_BLOCKS) && defined(__cpp_sized_deallocation)
  EXPECT_GT(kept, 1000u);
#endif
}

// Objects that are destroyed at the end of a thread, after its lists.
TEST(SmallBlocks, EndOfAThread) {
  struct Late {
    std::vector<std::unique_ptr<std::string>> v;
    ~Late() {
      for (int k = 0; k < 300; ++k) v.push_back(std::make_unique<std::string>(50, 'y'));
      for (const auto& s : v)
        if (s->size() != 50) std::abort();
    }
  };
  for (int k = 0; k < 20; ++k)
    std::thread([] {
      thread_local Late late;
      late.v.push_back(std::make_unique<std::string>(50, 'x'));
    }).join();
}

#ifdef EIGENKLEID_SMALL_BLOCKS  // a sanitizer ends the program for such a size
TEST(SmallBlocks, TooLarge) {
  volatile size_t huge = SIZE_MAX / 2;
  EXPECT_THROW(::operator delete(::operator new(huge)), std::bad_alloc);
  EXPECT_EQ(::operator new(huge, std::nothrow), nullptr);
  ::operator delete(nullptr);
}
#endif

}  // namespace
