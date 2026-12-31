#!/usr/bin/env python3
# Derives the coefficients of ode78 and ode89 in EigenKleid/LibraryOde.h: explicit Runge-Kutta pairs of orders 8 and 7 with 13
# stages and of orders 9 and 8 with 16 stages, and interpolants of the orders 7 and 8 with 4 and 5 more stages.
# SPDX-License-Identifier: MPL-2.0
"""Usage: python3 ode_coefficients.py [78 | 89]  (needs mpmath). Prints the residuals of all order conditions and the code.

Method. The order conditions are those of the rooted trees. Simplifying assumptions reduce them, here for ode89:
  - stage orders: sum_j a_ij c_j^(k-1) = c_i^k / k for k <= 2 (stage 3), 3 (stages 4, 5), 4 (stages 6, 7), 5 (from stage 8);
  - the stages 2 to 7 have no weight, the stages 2 and 3 are used by no stage after 3 and 5, the stages 4 and 5 by none after 7;
  - sum_i b_i a_ij = b_j (1 - c_j) for both sets of weights.
The stage orders 5 of the stages 8 and 9 give c6, c7 = c8 (6 -+ sqrt(6)) / 10 and c9 = 3/4 c8, those of the stages 4 and 6
give c3 = 2/3 c4 and c5. What remains are the 13 equations of reduced(), which have rank 10. Free are c2, c4, five of the nodes
c8 and c10 to c14, one coefficient and the weight of stage 16.
For ode78 the same holds with one level less: stage order 4 from stage 6, no weight for the stages 2 to 5, which gives c3 and c5.
Free are c2, c4, four of the nodes c6 to c11, two coefficients and the weight of stage 13.
A numerical search in these families for a small error of the first neglected order, small coefficients and a good stability
region gave the numbers below, which were then rounded.

Ref: Butcher, J. Austral. Math. Soc. 3 (1963) 185. https://doi.org/10.1017/S1446788700027932
Ref: Hairer, Norsett & Wanner, Solving Ordinary Differential Equations I (1993), Ch. II.
https://doi.org/10.1007/978-3-540-78862-1
"""
import sys
from collections import Counter
from itertools import combinations_with_replacement
from math import factorial

from mpmath import mp, mpf, matrix, lu_solve, qr_solve, eigsy, sqrt, norm

mp.dps = 70


class Ode89:
    name, order, S = "ode89", 9, 16
    weighted, low, level = 8, (6, 7), 5  # first stage with a weight after stage 1; the level below it; its stage order
    used = {2: [1], 3: [1, 2], 4: [1, 3], 5: [1, 3, 4], 6: [1, 4, 5], 7: [1, 4, 5, 6], 8: [1, 6, 7], 9: [1, 6, 7, 8]}
    used.update({i: [1] + list(range(6, i)) for i in range(10, 15)})
    free = {11: 1, 12: 2, 13: 3, 14: 4}  # stages with entries that the stage order does not fix
    fixed = {(12, 10): "-0.2"}
    c2, c4_c6 = mpf("0.04"), mpf("0.35")
    delta = mpf("0.002")  # weight of the last stage minus the weight of the stage before it
    theta = [mpf(x) for x in ("0.22", "0.39", "0.82", "0.57", "0.19")]  # nodes of the stages of the interpolant
    start = [0.341048, 0.147059, 0.235075, -0.0633171, 0.47027, 0.51393, 0.0367009, 0.0856246, 0.09808, 0.190012]  # c12 and the entries that are not fixed

    @classmethod
    def nodes(cls, u):
        c8 = mpf("0.825")
        c6, c7 = c8 * (6 + sqrt(6)) / 10, c8 * (6 - sqrt(6)) / 10
        return [c6, c7, c8, c8 * 3 / 4, mpf("0.775"), mpf("0.1"), u[0], mpf("0.3"), mpf("0.675")], list(u[1:])


class Ode78:
    name, order, S = "ode78", 8, 13
    weighted, low, level = 6, (4, 5), 4
    used = {2: [1], 3: [1, 2], 4: [1, 3], 5: [1, 3, 4], 6: [1, 4, 5]}
    used.update({i: [1] + list(range(4, i)) for i in range(7, 12)})
    free = {8: 1, 9: 2, 10: 3, 11: 4}
    fixed = {(9, 8): "-0.375", (10, 7): "-0.1"}
    c2, c4_c6 = mpf("0.25"), mpf("0.85")
    delta = mpf("0.03")
    theta = [mpf(x) for x in ("0.66", "0.74", "0.41", "0.22")]
    start = [0.528533, 0.90147, 0.00011947, -0.0358855, 1.56061, 0.0813983, 0.147938, -0.0345694, -0.100665, 0.169187]  # c6, c7 and the entries that are not fixed

    @classmethod
    def nodes(cls, u):
        return [u[0], u[1]] + [mpf(x) for x in ("0.175", "0.925", "0.475", "0.875")], list(u[2:])


P = Ode89
S = P.S


def solve(nodes, moments):
    """Weights w with sum w_j nodes_j^k = moments_k for k = 0, 1, ..."""
    n = len(nodes)
    return lu_solve(matrix([[x**k if k else mpf(1) for x in nodes] for k in range(n)]), matrix(moments[:n]))


def stages(u):
    tail, free = P.nodes(u)
    c6 = tail[0]
    c4 = P.c4_c6 * c6
    c5 = (c6**4 / 4 - c4 * c6**3 / 3) / (c6**3 / 3 - c4 * c6**2 / 2)
    c = [mpf(0), P.c2, c4 * 2 / 3, c4, c5] + tail + [mpf(1), mpf(1)]
    A = [[mpf(0)] * S for _ in range(S)]
    for i in range(2, S - 1):
        cols, row = [j - 1 for j in P.used[i]], A[i - 1]
        for j in cols[len(cols) - P.free.get(i, 0):]:
            row[j] = mpf(P.fixed[i, j + 1]) if (i, j + 1) in P.fixed else free.pop(0)
        cols = cols[:len(cols) - P.free.get(i, 0)]
        m = [c[i-1]**(k+1) / (k+1) - sum(row[j] * c[j]**k for j in range(1, S) if row[j]) for k in range(len(cols))]
        for j, w in zip(cols, solve([c[j] for j in cols], m)):
            row[j] = w
    I = [0] + list(range(P.weighted - 1, S - 2))
    b = [mpf(0)] * S
    e = [mpf(0)] * S  # e: direction in which the weights can change without loss of the lower order
    for j, w in zip(I + [S - 2], solve([c[j] for j in I + [S - 2]], [mpf(1) / (k + 1) for k in range(P.order)])):
        b[j] = w
    for j, w in zip(I, solve([c[j] for j in I], [mpf(-1)] * len(I))):
        e[j] = w
    e[S - 1] = mpf(1)
    return A, b, e, c


def dot(x, y):
    return sum(p * q for p, q in zip(x, y))


def left(w, A):
    return [sum(w[i] * A[i][j] for i in range(j + 1, S) if w[i]) for j in range(S)]


def reduced(u):
    A, b, e, c = stages(u)
    m, (k, l) = P.level + 1, (P.low[0] - 1, P.low[1] - 1)
    X = lambda n: [x**n for x in c]
    q = [mpf(0) if i < P.weighted - 1 else dot(A[i], X(m - 1)) - c[i]**m / m for i in range(S)]
    d = [x * (1 - y) for x, y in zip(b, c)]
    g = [x * (1 - y) for x, y in zip(e, c)]
    w = [x - y for x, y in zip(d, left(d, A))]  # (b c) A with the column condition
    w2 = [x - y for x, y in zip(w, left([x * y for x, y in zip(d, c)], A))]  # (b c^2) A
    v = [x - y for x, y in zip(g, left(g, A))]
    z = [mpf(0) if j in (k, l) else x for j, x in enumerate(w)]
    zA = left(z, A)
    return [w[k], w[l], w2[k], w2[l], zA[k], zA[l], dot(w, X(m - 1)) - dot(b, X(m + 1)) / m,
            dot(w2, X(m - 1)) - dot(b, X(m + 2)) / m, dot(w, X(m)) - dot(b, X(m + 2)) / (m + 1), dot(z, q), v[k], v[l],
            dot(v, X(m - 1)) - dot(e, X(m + 1)) / m]


def newton(u):
    for _ in range(12):
        F, h = reduced(u), mpf(10)**-35
        J = matrix(len(F), len(u))
        for j in range(len(u)):
            G = reduced([x + h * (i == j) for i, x in enumerate(u)])
            for i in range(len(F)):
                J[i, j] = (G[i] - F[i]) / h
        d, _ = qr_solve(J, matrix(F))
        u = [x - y for x, y in zip(u, d)]
        if norm(d) < mpf(10)**-50:
            break
    return u


def rooted_trees(top):
    """(children, order, density, symmetry) of the rooted trees with at most top vertices"""
    T, by = [((), 1, 1, 1)], {1: [0]}

    def parts(n, largest):
        if not n:
            yield ()
        for k in range(min(n, largest), 0, -1):
            for r in parts(n - k, k):
                yield (k,) + r
    for n in range(2, top + 1):
        by[n] = []
        for p in parts(n - 1, n - 1):
            combos = [()]
            for k in sorted(set(p)):
                combos = [x + y for x in combos for y in combinations_with_replacement(by[k], p.count(k))]
            for ch in combos:
                density, symmetry = n, 1
                for j, m in Counter(ch).items():
                    density *= T[j][2]**m
                    symmetry *= T[j][3]**m * factorial(m)
                by[n].append(len(T))
                T.append((ch, n, density, symmetry))
    return T


TREES = rooted_trees(10)


def elementary(A, top):
    """the vectors Phi with b' Phi = 1 / density for the trees of order <= top"""
    s, V, AV = len(A), [], []
    for ch, n, _, _ in TREES:
        if n > top:
            break
        v = [mpf(1)] * s
        for j in ch:
            v = [x * y for x, y in zip(v, AV[j])]
        V.append(v)
        AV.append([dot(A[i][:i], v) for i in range(s)] if n < top else None)
    return V


def interpolant(A, order):
    """The rows beta_k of the weights sum_k beta_k theta^k of least norm that satisfy the conditions of the order."""
    V, s = elementary(A, order), len(A)
    N = matrix(s, s)
    for i in range(s):
        for j in range(i + 1):
            N[i, j] = N[j, i] = sum(v[i] * v[j] for v in V)
    E, Q = eigsy(N)
    keep = [i for i in range(s) if E[i] > mpf(10)**-25]
    beta = []
    for k in range(1, order + 1):
        r = [sum(v[i] / t[2] for v, t in zip(V, TREES) if t[1] == k) for i in range(s)]
        y = [sum(Q[i, m] * r[i] for i in range(s)) / E[m] for m in keep]
        beta.append([sum(Q[i, m] * z for m, z in zip(keep, y)) for i in range(s)])
    worst = max(abs(dot(v, beta[k-1]) - (mpf(1) / t[2] if t[1] == k else 0)) for v, t in zip(V, TREES) for k in range(1, order + 1))
    return beta, worst, len(keep)


def extend(A, beta, theta):
    w = [sum(beta[k][j] * theta**(k + 1) for k in range(len(beta))) if j < len(beta[0]) else mpf(0) for j in range(len(A))]
    return [r + [mpf(0)] for r in A] + [w + [mpf(0)]]


def derive(pair):
    global P, S
    P, S = pair, pair.S
    u = newton([mpf(x) for x in P.start])
    A, b, e, c = stages(u)
    h = [x + P.delta * y for x, y in zip(b, e)]
    h[S-2], h[S-1] = mpf(0), b[S-2] + P.delta  # the last stage takes the place of the one before it
    for i, w in ((S - 2, b), (S - 1, h)):
        row = [w[j] * (1 - c[j]) - x for j, x in enumerate(left(w, A))]
        A[i] = [row[j] / w[i] if j < S - 2 else mpf(0) for j in range(S)]
    B = [r + [mpf(0)] for r in A] + [b + [mpf(0)]]
    I = [interpolant(B, P.order - 3)]
    B = extend(B, I[0][0], P.theta[0])
    I.append(interpolant(B, P.order - 2))
    for t in P.theta[1:]:
        B = extend(B, I[1][0], t)
    I.append(interpolant(B, P.order - 1))
    return A, b, h, c, B, I


def main():
    A, b, h, c, B, I = derive(Ode78 if "78" in sys.argv[1:] else Ode89)
    V = elementary(A, P.order + 1)
    for w, order in ((b, P.order), (h, P.order - 1)):
        r = [(t[1], dot(w, v) - mpf(1) / t[2], t[3]) for v, t in zip(V, TREES)]
        n = sum(1 for x in r if x[0] <= order)
        print("order %d: %d conditions, largest residual %s" % (order, n, mp.nstr(max(abs(x[1]) for x in r if x[0] <= order), 3)))
        print("   norm of the error coefficients of order %d: %s" % (order + 1, mp.nstr(sqrt(sum((x[1] / x[2])**2 for x in r if x[0] == order + 1)), 4)))
    for (beta, worst, rank) in I:
        print("interpolant of order %d: %d stages, rank %d, largest residual %s" % (len(beta), len(beta[0]), rank, mp.nstr(worst, 3)))
    print("\n" + code(b, h, c, B, I[2][0]))


def code(b, h, c, B, beta):
    """the function el_ode78 or el_ode89 of EigenKleid/LibraryOde.h"""
    def f(x):
        return "0" if abs(x) < mpf(10)**-40 else repr(float(x)).replace("0.", ".", 1) if abs(x) < 1 else repr(float(x))

    def row(name, r, width=118):
        j = [k for k, x in enumerate(r) if abs(x) > mpf(10)**-40]
        out = ["  %s([%s]) = [" % (name.replace("(", "(", 1), " ".join(str(k + 1) for k in j))]
        for k, x in enumerate(j):
            t = f(r[x]) + ("];" if k == len(j) - 1 else "")
            if len(out[-1]) + len(t) + 5 > width:
                out[-1] += " ..."
                out.append("    ")
            out[-1] += ("" if out[-1].endswith("[") or out[-1] == "    " else " ") + t
        return out
    n, q = len(B), len(beta)
    lines = ["function [A, c, E, D] = el_%s()" % P.name, "  persistent a w e d", "  if isempty(a)",
             "    a = zeros(%d, %d); w = zeros(1, %d); e = zeros(%d, 1); d = zeros(%d, %d);" % (n, n - 1, n, S + 1, n, q)]
    body = row("w", c + [mpf(1)] + P.theta) + row("e", [x - y for x, y in zip(b, h)] + [mpf(0)])
    for i in range(1, n):
        body += [x.replace("a%d(" % (i + 1), "a(%d, " % (i + 1)) for x in row("a%d" % (i + 1), B[i])]
    # The weights are theta sum_k d_k (2 theta - 1)^k, which loses fewer digits than powers of theta.
    d = [[mpf(0)] * len(B) for _ in range(q)]
    for j in range(n):
        for k in range(q):
            for m in range(k + 1):
                d[m][j] += beta[k][j] * mpf(factorial(k)) / (factorial(m) * factorial(k - m)) / mpf(2)**k
    for k in range(q):
        body += [x.replace("d%d(" % (k + 1), "d(").replace("]) = [", "], %d) = [" % (k + 1)) for x in row("d%d" % (k + 1), d[k])]
    return "\n".join(lines + ["  " + x for x in body] + ["  end", "  A = a; c = w; E = e; D = d;", "end"])


if __name__ == "__main__":
    main()
