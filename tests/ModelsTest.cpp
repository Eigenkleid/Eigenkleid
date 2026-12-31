// EigenKleid: models of statistics. Octave does not have these functions; the values are from the definitions and agree
// with RunMat, whose results converge less far.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

TEST(Models, RegressionWithPenalties) {
  Classes c;
  c("near = @(x, y, t) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < t); X = [1 2; 2 1; 3 5; 4 3; 5 8]; y = [1; "
    "2; "
    "3.5; 4; 6];");
  expectTrue(
      c,
      {
          "[B, F] = lasso([0 1; 1 1; 2 1; 3 1; 4 1], [1; 3; 5; 7; 9], 'Lambda', 0, 'Standardize', false); near(B, [2; "
          "0], "
          "1e-8) && near(F.Intercept, 1, 1e-8) && F.DF == 1",
          "near(lasso(X, y, 'Lambda', [0.1 0.5 1]), [0.9108 0.7534 0.4929; 0.1561 0.0665 0], 2e-4)",
          "near(lasso(X, y, 'Lambda', [0.1 0.5], 'Alpha', 0.5), [0.8508 0.6106; 0.1938 0.1857], 2e-4)",
          // The conditions for the minimum: the gradient is lambda in size where a coefficient is not 0, and smaller
          // elsewhere.
          "Z = (X - mean(X)) ./ std(X, 1); [B, F] = lasso(X, y, 'Lambda', 1); g = Z' * (y - F.Intercept - X * B) / 5; "
          "abs(g(1) - 1) < 1e-6 && abs(g(2)) < 1 && B(2) == 0",
          "[B, F] = lasso(X, y); size(B, 2) == 100 && ~any(B(:, end)) && issorted(F.Lambda) && abs(F.Lambda(1) / "
          "F.Lambda(end) - 1e-4) < 1e-12",
          "[B, F] = lassoglm([0; 1; 2; 3; 4; 5], [0; 0; 1; 0; 1; 1], 'binomial', 'Lambda', [0 0.1]); near(B, [1.2140 "
          "0.6644], 1e-3) && F.Deviance(1) < F.Deviance(2)",
          "rng(1); x = randn(60, 3); [B, F] = lasso(x, x * [1; 0; -2] + 0.1 * randn(60, 1), 'CV', 5); b = B(:, "
          "F.Index1SE); "
          "abs(b(1) - 1) < 0.2 && abs(b(2)) < 0.05 && F.IndexMinMSE <= F.Index1SE",
      });
}

TEST(Models, LinearAndMultinomial) {
  Classes c;
  c("near = @(x, y, t) isequal(size(x), size(y)) && all(abs(x(:) - y(:)) < t); m = fitlm([0; 1; 2; 3], [1; 3; 5; 8]);");
  expectTrue(
      c, {
             "near(m.Coefficients.Estimate, [0.8; 2.3], 1e-12) && near(m.Coefficients.pValue, [0.1323; 0.0056], 1e-4)",
             "near([m.Rsquared.Ordinary m.Rsquared.Adjusted m.RMSE], [0.9888 0.9832 0.3873], 1e-4) && m.DFE == 2",
             "[y, ci] = predict(m, [4; 5]); near(y, [10; 12.3], 1e-10) && near(ci, [7.9591 12.0409; 9.5618 15.0382], "
             "1e-4)",
             "x = (1:6)'; q = fitlm([x x.^2 + (x == 3)], x.^2 .* x, 'interactions'); isequal(q.CoefficientNames, "
             "{'(Intercept)', "
             "'x1', 'x2', 'x1:x2'}) && q.NumCoefficients == 4",
             "[B, d, s] = mnrfit([0; 1; 2; 3; 4], [1; 2; 1; 2; 2]); near(B, [1.5582; -1.0904], 1e-4) && near(d, "
             "4.8439, 1e-4) && "
             "isequal(s.classNames, [1 2])",
             "[B, d] = mnrfit([0; 1; 2; 3; 4; 5], [1; 2; 3; 2; 3; 1]); near(B, [0.4914 0.8927; -0.1785 -0.3571], 1e-4)",
             "Z = dist([0 0; 3 4], [0 3 0; 0 4 4]); isequal(Z, [0 5 4; 5 0 3])",
         });
}

TEST(Models, DistributionObjects) {
  Classes c;
  expectTrue(c,
             {
                 "p = fitdist([1; 2; 3], 'Normal'); p.mu == 2 && abs(p.sigma - sqrt(2/3)) < 1e-12 && "
                 "isequal(p.ParameterValues, "
                 "[p.mu p.sigma]) && cdf(p, 2) == 0.5",
                 "p = makedist('Weibull', 'A', 2, 'B', 3); pdf(p, 1) == wblpdf(1, 2, 3) && icdf(p, 0.5) == wblinv(0.5, "
                 "2, 3) && "
                 "abs(mean(p) - 2 * gamma(4/3)) < 1e-12 && median(p) == icdf(p, 0.5)",
                 "isequal(size(random(p, 2, 3)), [2 3]) && isequal(size(paramci(fitdist([1; 2; 4], 'Gamma'))), [2 2])",
                 "p = fitdist([3; 5; 4], 'Binomial', 'NTrials', 10); isequal(p.ParameterValues, [10 0.4]) && "
                 "abs(var(p) - 2.4) < "
                 "1e-12",
             });
  EXPECT_EQ(c("fitdist([1 2 3], 'nothing')"), "error EigenKleid:fitdist:badInput");
}

TEST(Models, ClassifiersAndMaps) {
  Classes c;
  expectTrue(
      c,
      {
          "m = fitctree([0; 1; 2; 3], [0; 0; 1; 1], 'MinParentSize', 2); [l, s, n, k] = predict(m, [0.5; 2.5]); "
          "isequal(l, "
          "[0; 1]) && isequal(s, eye(2)) && isequal(n, [2; 3]) && isequal(k, [1; 2]) && m.CutPoint(1) == 1.5",
          "m = fitctree([0; 1; 2; 3], [0; 0; 1; 1]); m.NumNodes == 1 && isequal(predict(m, 3), 0)",
          "X = [0 0; 0 1; 1 0; 1 1]; m = fitctree(repmat(X, 5, 1), repmat({'n'; 'y'; 'n'; 'y'}, 5, 1)); "
          "isequal(m.CutPredictorIndex(1), 2) && isequal(predict(m, X), {'n'; 'y'; 'n'; 'y'})",
          "[m, F] = fitclinear([0; 1; 2; 3], [0; 0; 1; 1], 'Learner', 'logistic', 'Lambda', 0.1); [l, s] = predict(m, "
          "[0.2; 2.8]); isequal(l, [0; 1]) && abs(F.Objective - 0.3560) < 1e-4 && abs(m.Bias + 1.5 * m.Beta) < 1e-6",
          "rng(2); X = [randn(15, 5); randn(15, 5) + 20]; [Y, e] = tsne(X, 'Perplexity', 5, 'LearnRate', 20, "
          "'Options', "
          "statset('MaxIter', "
          "300)); D = squareform(pdist(Y)); [~, k] = sort(D, 2); g = [ones(15, 1); 2 * ones(15, 1)]; isequal(size(Y), "
          "[30 "
          "2]) && all(g(k(:, 2)) == g) && e > 0 && e < 1",
      });
  EXPECT_EQ(c("fitclinear([1; 2], [1; 2])"), "error EigenKleid:fitclinear:badInput");
}

TEST(Models, PlotsOfSamples) {
  Classes c;
  c("near = @(x, y) numel(x) == numel(y) && all(abs(x(:) - y(:)) < 1e-10);");
  expectTrue(c,
             {
                 "scatter([1 2 3], [2 4 6]); h = lsline; x = get(h, 'XData'); near(get(h, 'YData'), 2 * x)",
                 "clf; [h, s] = cdfplot([1; 2; 3]); y = get(h, 'YData'); s.mean == 2 && s.median == 2 && y(1) == 0 && "
                 "y(end) == 1",
                 "clf; h = qqplot([1; 2; 4; 8]); numel(h) == 3 && near(get(h(1), 'YData'), [1 2 4 8]) && "
                 "near(get(h(1), 'XData'), "
                 "norminv([1 3 5 7] / 8))",
                 "clf; h = boxplot([1; 2; 10; 20], {'A'; 'A'; 'B'; 'B'}, 'Labels', {'First', 'Second'}); "
                 "isequal(size(h), [7 2]) "
                 "&& near(get(h(6, 1), 'YData'), [1.5 1.5])",
                 "clf; h = boxplot([1 2 3 4 5 100]'); near(get(h(7), 'YData'), 100) && near(get(h(1), 'YData'), [5 5])",
                 "clf; h = scatterhist([0; 0.2; 0.8; 1], [0; 0.1; 0.9; 1], 'NBins', [2 2]); numel(h) == 3 && "
                 "all(isgraphics(h, "
                 "'axes'))",
                 "close all; true",
             });
}

// At the largest penalty and above it all coefficients are exactly 0, whatever the rounding: on some processors the two
// products that are compared differ in the last bit.
TEST(Models, NoCoefficientsAtTheLargestPenalty) {
  Classes c;
  c("bad = 0; far = 0; rng(5); opts = {{}, {'Alpha', 0.3}, {'Alpha', 0.01}, {'Standardize', false}, {'Alpha', 0.7, "
    "'Standardize', false}};");
  c("for t = 1:40, n = 5 + randi(60); p = randi(6); X = randn(n, p) .* 10.^randi([-3 3], 1, p) + randi([-9 9], 1, p); "
    "y = "
    "X * randn(p, 1) + randn(n, 1) + 100 * (mod(t, 2) == 0); a = opts{mod(t, 5) + 1}; [B, F] = lasso(X, y, a{:}, "
    "'NumLambda', 5); bad = bad + any(B(:, end)) + (F.DF(end) ~= 0); far = far + ~any(B(:, end-1)); H = lasso(X, y, "
    "a{:}, "
    "'Lambda', F.Lambda(end) * [1 2 1e6]); bad = bad + nnz(H); [B, F] = lassoglm(X, y, 'normal', a{:}, 'NumLambda', "
    "3); "
    "bad = bad + any(B(:, end)); z = double(y > median(y)); [B, F] = lassoglm(X, z, 'binomial', a{:}, 'NumLambda', 3); "
    "bad "
    "= bad + any(B(:, end)); [B, F] = lassoglm(X, poissrnd(3, n, 1), 'poisson', a{:}, 'NumLambda', 3); bad = bad + "
    "any(B(:, end)); end");
  EXPECT_EQ(c("bad"), "double 1x1 0");
  EXPECT_EQ(c("far"), "double 1x1 0");
}

}  // namespace
