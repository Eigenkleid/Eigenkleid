// EigenKleid: the linear assignment problem.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryAssignment_H
#define EigenKleid_LibraryAssignment_H

namespace EigenKleid {
namespace internal {

// Pairs rows with columns of a cost matrix. The total is the sum of the costs of the pairs and of u for each row and
// each column without a partner, so a pair replaces two times u. Shortest augmenting paths: each row in turn finds the
// cheapest way to a free column, or leaves a row without a partner; dual variables keep all reduced costs nonnegative.
// This needs O(rows^2 * columns) operations and no scaling of the costs. Ref: Jonker & Volgenant, Computing 38 (1987)
// 325. https://doi.org/10.1007/BF02278710 Ref: Crouse, IEEE Trans. Aerosp. Electron. Syst. 52 (2016) 1679.
// https://doi.org/10.1109/TAES.2016.140952
class Assignment {
 public:
  using Index = Eigen::Index;
  // column[i] is the partner of row i, or -1. An infinite cost forbids a pair.
  std::vector<Index> column, row;

  Assignment(const std::vector<double>& cost, Index rows, Index columns, double unmatched)
      : column(size_t(rows), -1), row(size_t(columns), -1), m_pair(2 * unmatched) {
    std::vector<Cost> u(static_cast<size_t>(rows)), v(static_cast<size_t>(columns)), distance(v);
    std::vector<Index> previous(static_cast<size_t>(columns));
    std::vector<uint8_t> reached(static_cast<size_t>(columns)), done(reached);
    std::vector<Index> scanned;
    for (Index start = 0; start < rows; ++start) {
      std::fill(reached.begin(), reached.end(), uint8_t(0));
      std::fill(done.begin(), done.end(), uint8_t(0));
      scanned.clear();
      Cost here, alone;  // lengths of the path to row i, and of the best path that ends without a partner
      Index i = start, single = -1, sink = -1;
      while (true) {
        const Cost end = here + Cost{1, 0} - u[size_t(i)];
        if (single < 0 || less(end, alone)) {
          alone = end;
          single = i;
        }
        Index next = -1;
        for (Index j = 0; j < columns; ++j) {
          if (done[size_t(j)]) continue;
          const double c = cost[size_t(i + j * rows)];
          if (c < std::numeric_limits<double>::infinity()) {
            const Cost d = here + Cost{0, c} - u[size_t(i)] - v[size_t(j)];
            if (!reached[size_t(j)] || less(d, distance[size_t(j)])) {
              distance[size_t(j)] = d;
              previous[size_t(j)] = i;
              reached[size_t(j)] = 1;
            }
          }
          if (reached[size_t(j)] && (next < 0 || less(distance[size_t(j)], distance[size_t(next)]))) next = j;
        }
        // With equal costs a row stays without a partner.
        if (next < 0 || !less(distance[size_t(next)], alone)) break;
        done[size_t(next)] = 1;
        scanned.push_back(next);
        here = distance[size_t(next)];
        if (row[size_t(next)] < 0) {
          sink = next;
          break;
        }
        i = row[size_t(next)];
      }
      const Cost length = sink >= 0 ? here : alone;
      u[size_t(start)] = u[size_t(start)] + length;
      for (Index j : scanned) {
        const Cost change = length - distance[size_t(j)];
        if (row[size_t(j)] >= 0) u[size_t(row[size_t(j)])] = u[size_t(row[size_t(j)])] + change;
        v[size_t(j)] = v[size_t(j)] - change;
      }
      // Exchange the partners along the path.
      Index j = sink;
      if (sink < 0) {
        if (single == start) continue;
        j = column[size_t(single)];
        column[size_t(single)] = -1;
      }
      while (true) {
        const Index k = previous[size_t(j)], next = column[size_t(k)];
        row[size_t(j)] = k;
        column[size_t(k)] = j;
        if (k == start) break;
        j = next;
      }
    }
  }

 private:
  // pairs * m_pair + value. The two parts stay separate, so a very large or infinite cost of rows without a partner
  // does not hide the differences of the other costs.
  struct Cost {
    double pairs = 0, value = 0;
    Cost operator+(const Cost& c) const { return {pairs + c.pairs, value + c.value}; }
    Cost operator-(const Cost& c) const { return {pairs - c.pairs, value - c.value}; }
  };
  bool less(const Cost& a, const Cost& b) const {
    return a.pairs == b.pairs ? a.value < b.value : (a.pairs - b.pairs) * m_pair < b.value - a.value;
  }
  double m_pair;
};

template <typename Config>
void Lib<Config>::registerAssignment(In& in) {
  // [pairs, unmatched rows, unmatched columns] = matchpairs(cost, cost of a row or column without a partner, 'min' or
  // 'max')
  in.addFunction("matchpairs", [](In&, Values& a, int) -> Values {
    nargs(a, 2, 3);
    const auto fail = [](const std::string& s) { raise("matchpairs: " + s, "EigenKleid:matchpairs:badInput"); };
    for (int k = 0; k < 2; ++k)
      if (!(isFloatClass(a[size_t(k)].classId()) || a[size_t(k)].is(ClassId::Logical)) || a[size_t(k)].isComplex())
        fail("the costs must be real numbers");
    if (a[0].ndims() != 2) fail("the costs must be a matrix");
    if (a[1].numel() != 1) fail("the cost of a row or column without a partner must be a scalar");
    bool largest = false;
    if (a.size() > 2) {
      const std::string goal = lower(text(a[2], "Goal"));
      if (goal != "min" && goal != "max") fail("the goal must be 'min' or 'max'");
      largest = goal == "max";
    }
    Array full = a[0];
    if constexpr (Config::sparse)
      if (full.isSparse()) full = full.full();
    std::vector<double> cost = full.template convertedTo<double>();
    double unmatched = a[1].scalarDouble();
    if (largest) {
      for (double& c : cost) c = -c;
      unmatched = -unmatched;
    }
    if (std::isnan(unmatched)) fail("the cost of a row or column without a partner must not be NaN");
    for (double c : cost)
      if (std::isnan(c) || c == -std::numeric_limits<double>::infinity())
        fail(largest ? "the costs must not be NaN or Inf" : "the costs must not be NaN or -Inf");
    const Eigen::Index m = full.rows(), n = full.cols();
    checkSize({std::max(m, n), 1});
    const Assignment best(cost, m, n, unmatched);
    std::vector<double> pairs, rows, columns;
    for (Eigen::Index j = 0; j < n; ++j) (best.row[size_t(j)] < 0 ? columns : pairs).push_back(double(j + 1));
    std::vector<double> both;
    for (double j : pairs) both.push_back(double(best.row[size_t(j) - 1] + 1));
    both.insert(both.end(), pairs.begin(), pairs.end());
    for (Eigen::Index i = 0; i < m; ++i)
      if (best.column[size_t(i)] < 0) rows.push_back(double(i + 1));
    auto list = [](std::vector<double> v, Eigen::Index c) {
      const Eigen::Index r = Eigen::Index(v.size()) / c;
      return Array::make(ClassId::Double, {r, c}, std::move(v));
    };
    return Values{list(std::move(both), 2), list(std::move(rows), 1), list(std::move(columns), 1)};
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryAssignment_H
