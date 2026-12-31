// Eigenkleid: groups of observations, partitions, samples, outliers, classification and distributions by name.
// SPDX-License-Identifier: MPL-2.0
//
// Octave does not have these functions; the values are from the definitions and agree with RunMat.
#include "InterpTest.h"

namespace {

TEST(Groups, NumbersNamesAndCounts) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < 1e-4);");
  expectTrue(
      c,
      {
          "[g, n, l] = grp2idx([3; 1; 3; NaN]); isequaln(g, [2; 1; 2; NaN]) && isequal(n, {'1'; '3'}) && isequal(l, "
          "[1; 3])",
          "[g, n, l] = grp2idx({'b'; 'a'; 'b'}); isequal(g, [1; 2; 1]) && isequal(n, {'b'; 'a'}) && isequal(l, n)",
          "[g, n, l] = grp2idx([true; false]); isequal(g, [2; 1]) && isequal(n, {'false'; 'true'}) && islogical(l)",
          "[g, n] = grp2idx(categorical({'x', 'y', 'x'})); isequal(g, [1; 2; 1]) && isequal(n, {'x'; 'y'})",
          "[g, n, l] = grp2idx(['ab'; 'aa']); isequal(g, [1; 2]) && isequal(l, ['ab'; 'aa'])",
          "[m, s, n] = grpstats([1 10; 3 30; 2 20; 4 40], [2; 1; 2; 1], [\"mean\", \"std\", \"gname\"]); near(m, [3.5 "
          "35; "
          "1.5 15]) && near(s, sqrt(0.5) * [1 10; 1 10]) && isequal(n, {'1'; '2'})",
          "[a, b, d] = grpstats([1; 3; 2; NaN], {'p'; 'q'; 'p'; 'q'}, {'numel', @(x) max(x), 'sem'}); isequal(a, [2; "
          "1]) && "
          "isequal(b, [2; 3]) && near(d, [0.5; 0])",
          "[m, n] = grpstats([1; 2; 3; 4], {[1; 1; 2; 2], {'a'; 'b'; 'a'; 'a'}}, {'mean', 'gname'}); isequal(m, [1; 2; "
          "3.5]) && isequal(n, {'1', 'a'; '1', 'b'; '2', 'a'})",
          "[C, o] = confusionmat([1; 1; 2; 2; NaN], [1; 2; 2; 1; 1]); isequal(C, ones(2)) && isequal(o, [1; 2])",
          "[C, o] = confusionmat({'b', 'a', 'b'}, {'a', 'a', 'b'}); isequal(C, [1 1; 0 1]) && isequal(o, {'b'; 'a'})",
          "[C, o] = confusionmat([1 2 3], [1 2 5], 'Order', [5 3 2 1]); isequal(C, [0 0 0 0; 1 0 0 0; 0 0 1 0; 0 0 0 "
          "1]) && "
          "isequal(o, [5; 3; 2; 1])",
          "o = statset('nbinfit'); p = statset(o, 'TolX', 1e-3); o.MaxIter == 200 && p.TolX == 1e-3 && p.MaxIter == "
          "200 && "
          "statget(p, 'tolx') == 1e-3 && statget(p, 'Tune', 7) == 7",
      });
  EXPECT_EQ(c("statset('nofunction')"), "error Eigenkleid:statset:unknownFunction");
  EXPECT_EQ(c("confusionmat([1 2 3], [1 2 3], 'Order', [1 2])"), "error Eigenkleid:confusionmat:badInput");
}

TEST(Groups, EstimatesFromMatrices) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < 1e-4);");
  expectTrue(
      c,
      {
          "[m, v] = tstat([1 2 3 4]); isequaln(m, [NaN 0 0 0]) && isequaln(v, [NaN NaN 3 2])",
          "[s, R] = cov2corr([4 2; 2 9]); near(s, [2 3]) && near(R, [1 1/3; 1/3 1])",
          "near(ridge([1; 3; 5; 7], [0; 1; 2; 4], [0 1 2]), [2.5373 1.9030 1.5224])",
          "near(ridge([1; 3; 5; 7], [0 1; 1 1; 2 5; 4 2], [0 1], 0), [1.0359 1.6065; 1.4012 1.0442; 0.2275 0.2516])",
          "J = [1 -1; 1 -1; 1 1; 1 1]; r = [1; -1; 1; -1]; near(nlparci([1; 2], r, 'Jacobian', J), [-2.0424 4.0424; "
          "-1.0424 5.0424]) && near(nlparci([1; 2], r, 'Covar', eye(2) / 2), nlparci([1; 2], r, 'Jacobian', J))",
          "[k, e, p, l, q] = classify([0.2; 2.2], [0; 0.5; 2; 2.5], [1; 1; 2; 2], 'linear', 'empirical'); isequal(k, "
          "[1; "
          "2]) && e == 0 && near(l, [-0.5824; -0.5824]) && near([q(1, 2).const q(1, 2).linear], [20 -16])",
          "[k, e, p, l, q] = classify([0.2; 1.5], [0; 0.5; 2; 3.5], {'a'; 'a'; 'b'; 'b'}, 'quadratic'); isequal(k, "
          "{'a'; "
          "'b'}) && near(p, [0.9816 0.0184; 0.0115 0.9885]) && near([q(1, 2).const q(1, 2).linear q(1, 2).quadratic], "
          "[4.2097 -0.4444 -3.5556])",
          "[X, Y, T, A, o] = perfcurve([1; 0; 1; 0], [0.9; 0.8; 0.4; 0.1], 1); isequal(X, [0; 0; 0.5; 0.5; 1]) && "
          "isequal(Y, [0; 0.5; 0.5; 1; 1]) && isequal(T, [0.9; 0.9; 0.8; 0.4; 0.1]) && A == 0.75 && isequal(o, [0 "
          "0.5])",
          "[R, P] = perfcurve({'p', 'n', 'p', 'n'}, [0.9 0.8 0.4 0.1], 'p', 'XCrit', 'reca', 'YCrit', 'prec', 'TVals', "
          "[0.8 0.4]); near([R P], [0.5 0.5; 1 2/3])",
      });
}

TEST(Groups, ValuesFarFromTheOthers) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < 1e-4); A = [1; 2; 100; 4; 5];");
  expectTrue(
      c, {
             "[t, l, u, m] = isoutlier(A); isequal(t', logical([0 0 1 0 0])) && near([l u m], [-4.8956 12.8956 4])",
             "[t, l, u, m] = isoutlier(A, 'mean'); ~any(t) && near([l u m], [-107.8256 152.6256 22.4])",
             "[t, l, u] = isoutlier(A, 'quartiles'); t(3) && near([l u], [-2.5 9.5])",
             "[t, l, u] = isoutlier(A, 'percentiles', [10 80]); near([l u], [1.4 24])",
             "[t, l] = isoutlier([1 2 100 4 5 6 7], 'movmedian', 3); isequal(find(t), 3) && near(l(1:3), [-0.7239 "
             "-2.4478 -4.8956])",
             "isequal(isoutlier([A, (1:5)']), logical([0 0; 0 0; 1 0; 0 0; 0 0])) && ~any(isoutlier(A, "
             "'ThresholdFactor', 100))",
             "near(filloutliers(A, 'linear'), (1:5)') && isequal(filloutliers(A, -1), [1; 2; -1; 4; 5])",
             "B = cellfun(@(m) filloutliers(A', m)', {'center', 'clip', 'previous', 'next'}, 'UniformOutput', false); "
             "near([B{:}], [1 1 1 1; 2 2 2 2; 4 12.8956 2 4; 4 4 4 4; 5 5 5 5])",
         });
}

TEST(Groups, PartitionsAndSamples) {
  Classes c;
  expectTrue(
      c,
      {
          "c = cvpartition(6, 'KFold', 3); T = test(c, 'all'); isequal(c.TestSize, [2 2 2]) && isequal(sum(T, 2), "
          "ones(6, "
          "1)) && isequal(training(c, 2), ~test(c, 2)) && c.NumTestSets == 3",
          "c = cvpartition([1; 1; 2; 2], 'Holdout', 0.5); t = test(c); c.TestSize == 2 && sum(t(1:2)) == 1 && "
          "sum(t(3:4)) "
          "== 1 && c.TrainSize == 2",
          "c = cvpartition(4, 'LeaveOut'); isequal(c.TestSize, ones(1, 4)) && strcmp(c.Type, 'leaveout')",
          "c = cvpartition({'a', 'a', 'a', 'b', 'b', 'b'}, 'KFold', 3); T = test(c, 'all'); isequal(sum(T(1:3, :)), [1 "
          "1 "
          "1]) && isequal(sum(T(4:6, :)), [1 1 1])",
          "f = crossvalind('Kfold', 9, 3); isequal(accumarray(f, 1)', [3 3 3])",
          "[a, b] = crossvalind('HoldOut', 10, 0.3); sum(b) == 3 && isequal(a, ~b)",
          "[a, b] = crossvalind('LeaveMOut', 6, 2); sum(b) == 2 && sum(a) == 4",
          "[a, b, d] = dividerand(10, 0.6, 0.2, 0.2); isequal(sort([a b d]), 1:10) && numel(a) == 6 && numel(b) == 2",
          "x = [1; 2; 3; 4]; [s, i] = bootstrp(5, @mean, x); isequal(size(i), [4 5]) && max(abs(s - mean(x(i))')) < "
          "1e-12",
          "x = (1:4)'; s = bootstrp(3, @(a, b) [mean(a) mean(b)], x, 10 * x); max(abs(10 * s(:, 1) - s(:, 2))) < 1e-12",
          "X = lhsdesign(8, 3, 'Smooth', 'off'); isequal(sort(X), repmat((0.5:7.5)' / 8, 1, 3))",
          "X = lhsdesign(8, 3, 'Criterion', 'correlation'); isequal(sort(ceil(8 * X)), repmat((1:8)', 1, 3))",
          "[i, d] = knnsearch([0 0; 1 0; -1 0; 3 0], [0 0], 'K', 2, 'IncludeTies', true); isequal(i, {[1 2 3]}) && "
          "isequal(d, {[0 1 1]})",
          "isequal(size(mvnrnd([0 0; 10 20], cat(3, eye(2), [4 0; 0 9]))), [2 2])",
          "w = hamming(uint16(4), 'periodic', 'single'); isa(w, 'single') && isequal(size(w), [4 1])",
      });
  EXPECT_EQ(c("cvpartition(4, 'KFold', 5)"), "error Eigenkleid:cvpartition:badInput");
}

TEST(Groups, DistributionsByName) {
  Classes c;
  expectTrue(
      c, {
             "pdf('Normal', 1, 2, 3) == normpdf(1, 2, 3) && cdf('Poisson', 2, 3) == poisscdf(2, 3)",
             "icdf('t', 0.95, 50) == tinv(0.95, 50) && icdf('Chi-square', 0.5, 2) == chi2inv(0.5, 2)",
             "icdf('Weibull', 0.5, 3, 4) == wblinv(0.5, 3, 4) && cdf('exp', 1, 2, 'upper') == expcdf(1, 2, 'upper')",
             "isequal(size(random('Negative Binomial', 3, 0.5, 2, 4)), [2 4])",
         });
  EXPECT_EQ(c("pdf('nothing', 1)"), "error Eigenkleid:pdf:badInput");
}

// The values are from scipy.stats.hypergeom.
TEST(Groups, Hypergeometric) {
  Classes c;
  c("near = @(x, y) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= 1e-13 * abs(y(:)));");
  expectTrue(
      c, {
             "near(hygepdf(0:3, 10, 3, 5), [0.08333333333333333 0.4166666666666667 0.4166666666666667 "
             "0.08333333333333333])",
             "near(hygepdf([0 20 42 90], 5000, 300, 700), [4.859284064673714e-21 1.9083938437154184e-05 "
             "0.06832624834381026 6.456039175622606e-14])",
             "near(hygecdf([20 42 60], 5000, 300, 700), [3.209185269447963e-05 0.541337290350061 0.9988097736643746])",
             "near(hygecdf(60, 5000, 300, 700, 'upper'), 0.0011902263356254668)",
             "near(hygepdf([-1 0.5 4 2], 10, 3, 5), [0 0 0 5 / 12]) && isequal(hygepdf([0 3], 10, 3, 10), [0 1])",
             "p = [0.01:0.01:1 0]; a = hygeinv(p, 50, 10, 20); b = arrayfun(@(q) hygeinv(q, 50, 10, 20), p); "
             "isequal(a, b) && isequaln(hygeinv([p NaN], 50, 10, 20), [a NaN])",
             "isequal(hygeinv(hygecdf(0:3, 10, 3, 5), 10, 3, 5), 0:3) && isequal(hygeinv([0 1], 10, 3, 5), [0 3])",
             "isnan(hygepdf(1, 10, 11, 5)) && isnan(hygecdf(NaN, 10, 3, 5)) && isnan(hygeinv(2, 10, 3, 5))",
             "pdf('Hypergeometric', 2, 10, 3, 5) == hygepdf(2, 10, 3, 5) && cdf('hyge', 2, 10, 3, 5) == "
             "hygecdf(2, 10, 3, 5)",
             "[m, v] = hygestat(50, 10, 20); m == 4 && abs(v - 20 * 0.2 * 0.8 * 30 / 49) < 1e-14",
             "rng(1); r = hygernd(50, 10, 20, 1, 4000); isequal(size(r), [1 4000]) && abs(mean(r) - 4) < 0.1 && "
             "abs(var(r) - 1.96) < 0.15",
         });
}

// All families of mle by name; the values are from scipy.stats.
TEST(Groups, FamiliesByName) {
  Classes c;
  c("near = @(x, y, t) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) <= t * abs(y(:)));");
  struct Case {
    const char *name, *parameters, *x, *density, *lower;
  };
  for (const Case& f : std::vector<Case>{
           {"Logistic", "0.5, 2", "[-3 0.2 9]", "[0.06306461259332759 0.1242995033387715 0.006932920718816984]",
            "[0.14804719803168948 0.46257015465625045 0.9859363729567544]"},
           {"Log-Logistic", "0.5, 0.3", "[0.4 1.7 6]", "[0.07291653869978998 0.4889209388430729 0.007295849524515918]",
            "[0.00882791675826566 0.5255013958447929 0.9866903233637088]"},
           {"Extreme Value", "1, 2", "[-4 0.5 4]", "[0.03780808995871326 0.17871767308609124 0.025353556804990365]",
            "[0.07880634482448418 0.5410439306923363 0.9886857136195404]"},
           {"Generalized Extreme Value", "0.2, 2, 1", "[-3 0.5 20]",
            "[2.7861193746389273e-05 0.18679512534069326 0.000836497522077395]",
            "[2.599783710863074e-06 0.27462316369244805 0.9951364681806938]"},
           {"Generalized Pareto", "0.2, 2", "[0.1 1 30]",
            "[0.47102261762710335 0.2822369650268887 0.00012207031250000008]",
            "[0.04853431239325121 0.37907867694084485 0.9990234375]"},
           {"Burr", "2, 3, 1.5", "[0.3 2 9]", "[0.050200361695064526 0.39774756441743303 0.0005593244361448967]",
            "[0.005041226354857078 0.6464466094067263 0.9988690751455725]"},
           {"Birnbaum-Saunders", "2, 0.5", "[0.5 2 6]", "[0.022159242059690033 0.3989422804014327 0.01066938928113549]",
            "[0.0013498980316300933 0.5 0.989539332331103]"},
           {"Inverse Gaussian", "2, 3", "[0.2 1.5 12]",
            "[0.01776587990962162 0.3533380431253714 0.0007303458538986891]",
            "[0.0004504819520593224 0.49569012484162966 0.998462814630599]"},
           {"tLocationScale", "1, 2, 5", "[-6 1.5 9]", "[0.00462217704626046 0.1828600213279716 0.002561863525958956]",
            "[0.008642215892646679 0.5937329346279383 0.9948382922595843]"},
           {"Nakagami", "1.5, 4", "[0.2 1.9 5]", "[0.020421024702433066 0.4831845104913833 0.001098907651730194]",
            "[0.0013696051811913172 0.5610457477630983 0.9996920556237462]"},
           {"Rician", "1, 2", "[0.3 2 7]", "[0.06553890065368932 0.28462081411459583 0.00650406922147054]",
            "[0.009879383655924029 0.3572857697274562 0.9959170378110584]"},
           {"Half Normal", "2", "[0.1 2 8]", "[0.39844391409476404 0.24197072451914337 0.00013383022576488537]",
            "[0.039877611676744924 0.6826894921370859 0.9999366575163338]"},
           {"Discrete Uniform", "6", "[1 3 6]", "[0.16666666666666666 0.16666666666666666 0.16666666666666666]",
            "[0.16666666666666666 0.5 1.0]"},
           {"Bernoulli", "0.3", "[0 1 1]", "[0.7000000000000002 0.3 0.3]", "[0.7 1.0 1.0]"},
       }) {
    const std::string a = std::string("('") + f.name + "', ", b = std::string(", ") + f.parameters;
    EXPECT_EQ(c("near(pdf" + a + f.x + b + "), " + f.density + ", 1e-11)"), "logical 1x1 1") << f.name;
    EXPECT_EQ(c("near(cdf" + a + f.x + b + "), " + f.lower + ", 1e-11)"), "logical 1x1 1") << f.name;
    EXPECT_EQ(c("all(abs(cdf" + a + f.x + b + ", 'upper') + cdf" + a + f.x + b + ") - 1) < 1e-14)"), "logical 1x1 1")
        << f.name;
    EXPECT_EQ(c("p = [0.01 0.3 0.5 0.95]; x = icdf" + a + "p" + b + "); q = cdf" + a + "x" + b + "); r = cdf" + a +
                "x - 1e-6 * abs(x) - (x == fix(x))" + b + "); all(q >= p - 1e-12 & r <= p)"),
              "logical 1x1 1")
        << f.name;
  }
  expectTrue(
      c,
      {"isequal(size(random('Logistic', 0, 1, 2, 3)), [2 3]) && isscalar(random('ev', 0, 1))",
       "pdf('Half Normal', 3, 1, 2) == pdf('hn', 2, 2) && pdf('gp', 3, 0.2, 2, 1) == pdf('gp', 2, 0.2, 2)",
       "isequal(pdf('Rician', [-1 0], 1, 2), [0 0]) && isnan(cdf('Logistic', NaN, 0, 1)) && isnan(pdf('ev', 1, 0, -1))",
       "x = pdf('Logistic', [1; 2], [0 1], 1); isequal(size(x), [2 2]) && x(2, 2) == x(1, 1)"});
  EXPECT_EQ(c("icdf('nothing', 1)"), "error Eigenkleid:icdf:badInput");
  EXPECT_EQ(c("pdf('Logistic', 1, 0)"), "error Eigenkleid:pdf:badInput");
}

}  // namespace
