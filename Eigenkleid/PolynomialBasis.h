// Eigenkleid: Groebner bases of polynomials with rational or complex coefficients.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_PolynomialBasis_H
#define Eigenkleid_PolynomialBasis_H

#include "Polynomial.h"

namespace Eigenkleid {
namespace internal {

// The reduced Groebner basis for the lexicographic order, in which the first variable is the highest one. It has the
// same zeros as the given polynomials, and with finitely many zeros one of its polynomials has the last variable alone.
// Ref: Buchberger, Computer Aided Systems Theory - EUROCAST 2001 (2001) 1, sections 5.1, 6.2, 6.3 and 8.1.
// https://doi.org/10.1007/3-540-45654-6_1
class PolynomialBasis {
 public:
  using List = std::vector<Polynomial>;

  static List of(const List& given, PolynomialWork& w) {
    List g;
    for (const Polynomial& p : given)
      if (const Polynomial r = reduced(p, g, g.size(), w); !r.isZero()) g.push_back(r.normal());
    std::vector<std::pair<size_t, size_t>> pairs;
    for (size_t k = 0; k < g.size(); ++k)
      for (size_t j = 0; j < k; ++j) pairs.emplace_back(j, k);
    while (!pairs.empty()) {
      // The pair with the smallest common multiple of the first terms comes first.
      const auto at = std::min_element(pairs.begin(), pairs.end(), [&](const auto& a, const auto& b) {
        return common(g[a.first], g[a.second]) < common(g[b.first], g[b.second]);
      });
      const auto [i, j] = *at;
      pairs.erase(at);
      const Exponents &p = first(g[i]), &q = first(g[j]), m = common(g[i], g[j]);
      bool separate = true;  // first terms without a common variable: the difference below reduces to 0
      for (size_t v = 0; v < p.size(); ++v) separate = separate && (p[v] == 0 || q[v] == 0);
      if (separate) continue;
      const Polynomial s = Polynomial::sum(moved(g[i], m), moved(g[j], m), -1, w), h = reduced(s, g, g.size(), w);
      if (h.isZero()) continue;
      if (h.isNumber()) return {h.normal()};
      for (size_t k = 0; k < g.size(); ++k) pairs.emplace_back(k, g.size());
      g.push_back(h.normal());
    }
    // Without the polynomials whose first term is a multiple of another one, and each reduced by the others.
    for (size_t k = 0; k < g.size();) {
      bool needed = true;
      for (size_t j = 0; j < g.size() && needed; ++j) needed = j == k || !divides(first(g[j]), first(g[k]));
      if (needed)
        ++k;
      else
        g.erase(g.begin() + std::ptrdiff_t(k));
    }
    for (size_t k = 0; k < g.size(); ++k) g[k] = reduced(g[k], g, k, w).normal();
    return g;
  }

 private:
  using Exponents = Polynomial::Exponents;
  static const Exponents& first(const Polynomial& p) { return p.terms().begin()->first; }
  static bool divides(const Exponents& a, const Exponents& b) {
    for (size_t v = 0; v < a.size(); ++v)
      if (a[v] > b[v]) return false;
    return true;
  }
  static Exponents common(const Polynomial& p, const Polynomial& q) {
    Exponents m = first(p);
    for (size_t v = 0; v < m.size(); ++v) m[v] = std::max(m[v], first(q)[v]);
    return m;
  }
  // p times the power product and the number that make its first term the one of m.
  static Polynomial moved(const Polynomial& p, const Exponents& m) {
    const ComplexFraction c = ComplexFraction(1) / p.terms().begin()->second;
    Polynomial r;
    for (const auto& t : p.terms()) {
      Exponents e = t.first;
      for (size_t v = 0; v < e.size(); ++v) e[v] += m[v] - first(p)[v];
      r.add(e, t.second * c);
    }
    return r;
  }
  // The rest of p after all divisions by polynomials of g, except the one with the number skip.
  static Polynomial reduced(Polynomial p, const List& g, size_t skip, PolynomialWork& w) {
    Polynomial rest;
    while (!p.isZero()) {
      const Exponents e = first(p);
      const ComplexFraction c = p.terms().begin()->second;
      size_t k = 0;
      while (k < g.size() && (k == skip || !divides(first(g[k]), e))) ++k;
      if (k < g.size()) {
        w.use(1 + p.bits() / 32);
        p = Polynomial::sum(std::move(p), moved(g[k], e), -c, w);
      } else {
        rest.add(e, c);
        p.add(e, -c);
      }
    }
    return rest;
  }
};

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_PolynomialBasis_H
