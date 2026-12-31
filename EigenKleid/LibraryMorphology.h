// EigenKleid: dilation and erosion, distances and connected parts of images, for LibraryImage.h.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryMorphology_H
#define EigenKleid_LibraryMorphology_H

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <numeric>
#include <vector>

namespace EigenKleid {
namespace internal {
namespace morphology {

using Index = Eigen::Index;
using Sizes = std::vector<Index>;

inline Sizes sizesOf(const Dims& d, size_t least) {
  Sizes s(d.begin(), d.end());
  s.resize(std::max(least, s.size()), 1);
  return s;
}
inline Index product(const Sizes& s) { return std::accumulate(s.begin(), s.end(), Index(1), std::multiplies<Index>()); }

// The next place in an array of the size s, with the first subscript fastest; the subscript `first` moves first.
inline void advance(Sizes& at, const Sizes& s, size_t first) {
  for (size_t d = first; d < s.size() && ++at[d] == s[d]; ++d) at[d] = 0;
}

// The largest (or smallest) value of v over the neighbors x + o, for each place x and all offsets o. Neighbors outside
// of the image do not count, and without any neighbor the value is `neutral`. The offsets are split into runs along the
// first dimension. The extreme values of all windows with the length of a run come from running values forward and
// backward in blocks of that length, so the cost for each element and run does not depend on the length.
template <typename T, bool Largest>
std::vector<T> extreme(const std::vector<T>& v, const Sizes& s, const std::vector<Sizes>& offsets, T neutral) {
  const auto pick = [](T a, T b) { return Largest ? (a < b ? b : a) : (b < a ? b : a); };
  struct Run {
    Sizes to;     // the offset in the other dimensions
    Index first;  // the first offset in the first dimension
  };
  std::map<Index, std::vector<Run>> runs;  // by their length; the offsets come in order
  for (size_t k = 0; k < offsets.size();) {
    size_t e = k + 1;
    const auto follows = [&](const Sizes& a, const Sizes& b) {
      return b[0] == a[0] + 1 && std::equal(a.begin() + 1, a.end(), b.begin() + 1);
    };
    while (e < offsets.size() && follows(offsets[e - 1], offsets[e])) ++e;
    runs[Index(e - k)].push_back({offsets[k], offsets[k][0]});
    k = e;
  }
  std::vector<T> out(v.size(), neutral);
  if (v.empty()) return out;
  const Index n = s[0], columns = Index(v.size()) / n;
  std::vector<T> forward, backward, window;
  Sizes at(s.size(), 0);
  for (Index c = 0; c < columns; ++c, advance(at, s, 1)) {
    const T* const x = v.data() + c * n;
    for (const auto& group : runs) {
      // window[i] is the extreme value of x from i - (L - 1) to i.
      const Index L = group.first, m = n + 2 * (L - 1), count = n + L - 1;
      forward.assign(size_t(m), neutral);
      std::copy(x, x + n, forward.begin() + (L - 1));
      backward = forward;
      for (Index i = 1; i < m; ++i)
        if (i % L) forward[size_t(i)] = pick(forward[size_t(i - 1)], forward[size_t(i)]);
      for (Index i = m - 1; i-- > 0;)
        if ((i + 1) % L) backward[size_t(i)] = pick(backward[size_t(i + 1)], backward[size_t(i)]);
      window.resize(size_t(count));
      for (Index i = 0; i < count; ++i) window[size_t(i)] = pick(backward[size_t(i)], forward[size_t(i + L - 1)]);
      for (const Run& r : group.second) {
        // The column c is a neighbor of the column at - to.
        Index target = 0, step = 1;
        bool inside = true;
        for (size_t d = 1; d < s.size(); ++d) {
          const Index q = at[d] - r.to[d];
          inside = inside && q >= 0 && q < s[d];
          target += q * step;
          step *= s[d];
        }
        if (!inside) continue;
        const Index shift = r.first + L - 1, from = std::max<Index>(0, -shift), to = std::min(n, count - shift);
        T* const y = out.data() + target * n;
        const T* const w = window.data() + shift;
        for (Index i = from; i < to; ++i) y[i] = pick(y[i], w[i]);
      }
    }
  }
  return out;
}

// The offsets of the nonzero elements of a neighborhood from its middle, which is element (n + 1) / 2, rounded down,
// counted from 1. A dilation uses the reflected offsets.
inline std::vector<Sizes> offsetsOf(const std::vector<double>& hood, const Sizes& s, bool reflected) {
  std::vector<Sizes> out;
  Sizes at(s.size(), 0);
  for (size_t k = 0; k < hood.size(); ++k, advance(at, s, 0)) {
    if (hood[k] == 0) continue;
    Sizes o(s.size());
    for (size_t d = 0; d < s.size(); ++d) o[d] = (at[d] - (s[d] - 1) / 2) * (reflected ? -1 : 1);
    out.push_back(std::move(o));
  }
  if (reflected) std::reverse(out.begin(), out.end());
  return out;
}

struct Distances {
  std::vector<double> value;   // infinite without a nonzero element
  std::vector<Index> nearest;  // -1 without a nonzero element
};
enum class Metric { Euclidean, CityBlock, Chessboard, QuasiEuclidean };

// The distances to the nearest nonzero element. Euclidean distances are squared.
// Ref: Felzenszwalb & Huttenlocher, Theory Comput. 8 (2012) 415, Sections 2 and 3.
// https://doi.org/10.4086/toc.2012.v008a019
inline Distances distances(const std::vector<double>& bw, const Sizes& s, Metric metric) {
  const double inf = std::numeric_limits<double>::infinity();
  Distances r{std::vector<double>(bw.size()), std::vector<Index>(bw.size())};
  for (size_t k = 0; k < bw.size(); ++k) {
    r.value[k] = bw[k] != 0 ? 0 : inf;
    r.nearest[k] = bw[k] != 0 ? Index(k) : -1;
  }
  const Index total = Index(bw.size());
  if (total == 0) return r;
  if (metric == Metric::Chessboard || metric == Metric::QuasiEuclidean) {
    // Steps to all touching elements, in one pass forward and one backward.
    std::vector<Sizes> before;
    const Sizes three(s.size(), 3);
    Sizes at(s.size(), 0);
    for (Index k = 0; k < product(three) / 2; ++k, advance(at, three, 0)) before.push_back(at);
    for (int pass = 0; pass < 2; ++pass) {
      Sizes x(s.size(), 0);
      if (pass)
        for (size_t d = 0; d < s.size(); ++d) x[d] = s[d] - 1;
      for (Index i = 0; i < total; ++i) {
        const size_t k = size_t(pass ? total - 1 - i : i);
        for (const Sizes& b : before) {
          Index q = 0, step = 1, moved = 0;
          bool inside = true;
          for (size_t d = 0; d < s.size(); ++d) {
            const Index o = pass ? 1 - b[d] : b[d] - 1, y = x[d] + o;
            inside = inside && y >= 0 && y < s[d];
            moved += o != 0;
            q += y * step;
            step *= s[d];
          }
          if (!inside) continue;
          const double t = r.value[size_t(q)] + (metric == Metric::Chessboard ? 1 : std::sqrt(double(moved)));
          if (t < r.value[k]) {
            r.value[k] = t;
            r.nearest[k] = r.nearest[size_t(q)];
          }
        }
        if (!pass) {
          advance(x, s, 0);
        } else {
          for (size_t d = 0; d < s.size() && --x[d] < 0; ++d) x[d] = s[d] - 1;
        }
      }
    }
    return r;
  }
  std::vector<double> f, z;
  std::vector<Index> v, g;
  Index step = 1;
  for (const Index n : s) {
    f.resize(size_t(n));
    g.resize(size_t(n));
    v.resize(size_t(n));
    z.resize(size_t(n) + 1);
    for (Index line = 0; n > 1 && line < total / n; ++line) {
      const Index first = line / step * step * n + line % step;
      const auto place = [&](Index q) { return size_t(first + q * step); };
      if (metric == Metric::CityBlock) {
        const auto relax = [&](Index q, Index p) {
          if (r.value[place(p)] + 1 < r.value[place(q)]) {
            r.value[place(q)] = r.value[place(p)] + 1;
            r.nearest[place(q)] = r.nearest[place(p)];
          }
        };
        for (Index q = 1; q < n; ++q) relax(q, q - 1);
        for (Index q = n - 1; q-- > 0;) relax(q, q + 1);
        continue;
      }
      for (Index q = 0; q < n; ++q) {
        f[size_t(q)] = r.value[place(q)];
        g[size_t(q)] = r.nearest[place(q)];
      }
      // The lower envelope of the parabolas f(q) + (x - q)^2; those with an infinite f are not in it.
      Index k = -1;
      for (Index q = 0; q < n; ++q) {
        if (f[size_t(q)] == inf) continue;
        double left = -inf;
        while (k >= 0) {
          const Index p = v[size_t(k)];
          left = ((f[size_t(q)] + double(q * q)) - (f[size_t(p)] + double(p * p))) / double(2 * (q - p));
          if (left > z[size_t(k)]) break;
          --k;
          left = -inf;
        }
        ++k;
        v[size_t(k)] = q;
        z[size_t(k)] = left;
      }
      if (k < 0) continue;
      z[size_t(k) + 1] = inf;
      k = 0;
      for (Index q = 0; q < n; ++q) {
        while (z[size_t(k) + 1] < double(q)) ++k;
        const Index p = v[size_t(k)];
        r.value[place(q)] = double((q - p) * (q - p)) + f[size_t(p)];
        r.nearest[place(q)] = g[size_t(p)];
      }
    }
    step *= n;
  }
  return r;
}

// Numbers the connected parts of the nonzero elements of a matrix with m rows, in the order of their first elements by
// columns; returns their count. corners tells whether elements that touch at a corner are connected.
inline double label(const std::vector<double>& bw, Index m, bool corners, std::vector<double>& out) {
  out.assign(bw.size(), 0);
  std::vector<Index> stack;
  double count = 0;
  const Index n = m ? Index(bw.size()) / m : 0;
  for (size_t k = 0; k < bw.size(); ++k) {
    if (bw[k] == 0 || out[k] != 0) continue;
    out[k] = ++count;
    stack.push_back(Index(k));
    while (!stack.empty()) {
      const Index i = stack.back() % m, j = stack.back() / m;
      stack.pop_back();
      for (Index c = std::max<Index>(j - 1, 0); c <= std::min(j + 1, n - 1); ++c)
        for (Index r = std::max<Index>(i - 1, 0); r <= std::min(i + 1, m - 1); ++r) {
          const size_t q = size_t(r + c * m);
          if (bw[q] == 0 || out[q] != 0 || (!corners && r != i && c != j)) continue;
          out[q] = count;
          stack.push_back(Index(q));
        }
    }
  }
  return count;
}

}  // namespace morphology
}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryMorphology_H
