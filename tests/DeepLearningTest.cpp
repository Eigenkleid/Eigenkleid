// Derivatives with dlarray, and the functions for neural networks (Config::deepLearning).
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

// Defines near, and check: the gradient and the Jacobian of f at x against central differences, "" when both agree.
constexpr const char kCheck[] = R"(
near = @(p, q) isequal(size(p), size(q)) && all(abs(p(:) - q(:)) < 1e-12 * max(1, norm(q(:))));
function s = check(f, x)
  s = ''; w = (1:numel(value(f, x)))'; [g, J] = dlfeval(@both, f, dlarray(x), w); g = extractdata(g); J = extractdata(J);
  N = zeros(numel(w), numel(x)); for j = 1:numel(x), d = zeros(size(x)); d(j) = 1e-5; N(:, j) = (value(f, x + d) - value(f, x - d)) / 2e-5; end
  if norm(J - N, 'fro') > 1e-7 * max(1, norm(N, 'fro')) || norm(g(:)' - w' * J) > 1e-12 * max(1, norm(g(:))), s = func2str(f); end
end
function y = value(f, x), y = extractdata(f(dlarray(x))); y = y(:); end
function [g, J] = both(f, x, w), y = f(x); y = y(:); g = dlgradient(sum(w .* y), x); J = dljacobian(y, x(:), 1); end
function y = assign(x), y = zeros(2, 3, 'like', x); y(2, :) = x(1, :) .^ 2; y(:, 1) = x(:, 2); y(1, 3) = 7; y(3, 1) = x(4); end
function [a, b] = halves(c), m = cat(1, c{:}); a = m(:, 1); b = m(:, 2); end
function r = catch_(f), r = ''; try, f(); catch e, r = e.identifier; end, end
)";

TEST(DeepLearning, Rules) {
  Classes c;
  c(kCheck);
  c("x = [1.1 1.7 1.3; 1.9 1.2 1.6]; q = [1.5 1.2 1.8; 1.4 1.9 1.1]; r = [2 3 4]; B = [1 2; 3 4; 5 6];");
  c("f = {@(x) x + r, @(x) r - x, @(x) x .* q, @(x) q ./ x, @(x) x ./ r, @(x) x .^ 3, @(x) x .^ q, @(x) q .^ x, "
    "@(x) x * B, @(x) B * x, @(x) x' * x, @(x) x(1) .* q, @(x) x([1 1 2], [2 3]), @(x) x(:, end) .* x(1), "
    "@(x) [x; r; x(1, :)], @(x) cat(3, x, q, x .^ 2), @(x) sum(x), @(x) sum(x, [1 2]), @(x) mean(x, 2), "
    "@(x) repmat(x, 2, 2), @(x) permute(x, [3 1 2]), @(x) abs(x - 1.5), @(x) exp(x), @(x) log(x), @(x) sqrt(x), "
    "@(x) sin(x), @(x) cos(x), @(x) tan(x / 3), @(x) tanh(x), @(x) sinh(x), @(x) cosh(x), @(x) atan2(x, q), "
    "@(x) norm(x(:)), @(x) max(x, 1.5), @(x) min(1.5, x), @(x) max(x, q), "
    "@(x) min(x .^ 2, 2 * x), @(x) max(x, [1.4; 1.5]), @(x) max(x), @(x) min(x, [], 2), @(x) max(x, [], 3), "
    "@(x) max(x .^ 2, [], 'all'), @(x) relu(x - 1.5), @(x) imag(exp(1i * x) .* (q - 2i * x)), @(x) abs(x(1, :) + 1i * "
    "x(2, :)), "
    "@(x) real((B + 1i) * (x * (1 + 2i))), @(x) real(conj(x * 1i + q) .* (x + 1i * q) .^ 3), @assign};");
  expectTrue(c, {"all(cellfun(@(f) isempty(check(f, x)), f))"});
}

TEST(DeepLearning, Tape) {
  Classes c;
  c(kCheck);
  c(R"(
function [y, a, b] = outer(x), [v, b] = dlfeval(@inner, 2 * x); y = sum(v .* x, 'all'); a = dlgradient(y, x); end
function [v, g] = inner(z), v = z .^ 2; g = dlgradient(sum(v), z); end
function g = twice(x), g = dlgradient(sum(x .^ 3), x); g = dlgradient(sum(g), x); end
function g = unused(x), h = dlgradient(sum(x .^ 3), x); g = dlgradient(sum(x .^ 2) + 0 * h.Data(1), x); end
function varargout = targets(x), y = sum(x{1} .^ 2) + 3 * sum(x{2}); s.a = x{1}; s.b = {x{2}}; [varargout{1:nargout}] = dlgradient(y, s, uint8(9), 'RetainData', true); end
)");
  expectTrue(
      c, {
             // The gradient goes through a function that has its own gradient: y = sum(4 x^3).
             "[y, a, b] = dlfeval(@outer, dlarray([1 2 3])); near(y.Data, 144) && near(a.Data, 12 * [1 4 9])",
             "near(b.Data, [4 8 12])",
             "strcmp(catch_(@() dlfeval(@twice, dlarray([1 2]))), 'Eigenkleid:dlgradient:secondDerivative')",
             "g = dlfeval(@unused, dlarray([1 2])); near(g.Data, [2 4])",
             "s = dlfeval(@targets, {dlarray(single([1 2])), dlarray([5; 6], 'CB')}); isequal(s.a.Data, single([2 4]))",
             "isa(s.a.Data, 'single') && isequal(s.b{1}.Data, [3; 3]) && strcmp(s.b{1}.Format, 'CB')",
             "strcmp(catch_(@() dlgradient(sum(dlarray([1 2])), dlarray(1))), 'Eigenkleid:dlgradient:badInput')",
         });
}

TEST(DeepLearning, MaxAndRelu) {
  Classes c;
  c(kCheck);
  c(R"(
function varargout = grads(f, varargin), y = f(varargin{:}); [varargout{1:nargout}] = dlgradient(sum(y, 'all'), varargin{:}); end
)");
  c("x = dlarray([-1 0 2]); y = dlarray([-1 3 1]);");
  expectTrue(c, {
                    // At a tie, a constant gets the derivative, and otherwise the first array.
                    "isequal(extractdata(dlfeval(@grads, @(x) max(x, 0), x)), [0 0 1])",
                    "isequal(extractdata(dlfeval(@grads, @(x) max(0, x), x)), [0 0 1])",
                    "isequal(extractdata(dlfeval(@grads, @relu, x)), [0 0 1])",
                    "[g, h] = dlfeval(@grads, @(x, y) max(x, y), x, y); isequal(g.Data, [1 0 1]) && isequal(h.Data, "
                    "[0 1 0])",
                    "g = dlfeval(@grads, @(x) max(x, 1), dlarray([NaN 2])); isequal(g.Data, [0 1])",
                    "[m, k] = max(dlarray([1 5; 7 2], 'CB'), [], 2); isequal(m.Data, [5; 7]) && isequal(k, [2; 1]) && "
                    "strcmp(m.Format, 'CB')",
                    "m = min(dlarray(single([4 3; 1 2])), [], 'all'); isequal(m.Data, single(1)) && isa(m.Data, "
                    "'single')",
                    "r = relu(dlarray([-Inf NaN 3])); isequaln(r.Data, [0 NaN 3]) && isequal(relu([-1 2]), [0 2])",
                    "strcmp(catch_(@() max(dlarray(1i), 0)), 'Eigenkleid:max:badInput')",
                });
}

TEST(DeepLearning, Formats) {
  Classes c;
  expectTrue(c, {
                    "x = dlarray([1 2; 3 4; 5 6], 'BC'); strcmp(dims(x), 'CB') && isequal(x.Data, [1 3 5; 2 4 6])",
                    "strcmp(dims(2 * x), 'CB') && isempty(dims(x * x')) && isempty(dims(stripdims(x)))",
                    "finddim(x, 'B') == 2 && isa(dlarray(true).Data, 'logical')",
                    "y = x + dlarray([10; 20], 'CB'); isequal(y.Data, [11 13 15; 22 24 26]) && strcmp(dims(y), 'CB')",
                    "y = dlarray([1; 2], 'CB') + dlarray(ones(1, 2, 3), 'SCB'); isequal(size(y), [1 2 3])",
                });
}

TEST(DeepLearning, Losses) {
  Classes c;
  c(kCheck);
  c("P = [0.6 0.3; 0.3 0.5; 0.1 0.2]; T = [1 0; 0 0; 0 1]; y = dlarray(P, 'CB');");
  c("d = dlarray([1 -3; 0.5 2], 'CB'); z = zeros(2);");
  expectTrue(
      c, {
             "near(softmax(single([1000 2; 1000 2])), single(0.5 * ones(2)))",
             "near(extractdata(crossentropy(y, T)), -(log(0.6) + log(0.2)) / 2)",
             "near(extractdata(crossentropy(y, T, [2; 1; 4], 'WeightsFormat', 'CU')), -(2 * log(0.6) + 4 * log(0.2)) "
             "/ 2)",
             "near(extractdata(crossentropy(dlarray(P'), T', 'DataFormat', 'BC', 'Reduction', 'none')), -(T .* "
             "log(P))')",
             "near(extractdata(l1loss(d, z)), 3.25) && near(extractdata(l2loss(d, z)), 14.25 / 2)",
             "near(extractdata(mse(d, z)), 14.25 / 4) && near(extractdata(huber(d, z)), (0.5 + 2.5 + 0.125 + 1.5) / 2)",
             "near(extractdata(l1loss(d, z, 'Mask', logical([1 0; 1 1]), 'NormalizationFactor', 'mask-included')), 3.5 "
             "/ 3)",
             "isempty(check(@(x) crossentropy(softmax(x, 'DataFormat', 'CB'), T, 'DataFormat', 'CB'), P))",
             "isempty(check(@(x) huber(x, 0 * P, [1; 2; 3], 'DataFormat', 'CB', 'TransitionPoint', 0.4), P))",
             "strcmp(catch_(@() l2loss(dlarray(P), T)), 'Eigenkleid:l2loss:badInput')",
             "strcmp(catch_(@() mse(y, T, 'Reduction', 'none')), 'Eigenkleid:mse:badOption')",
         });
  // The label sequence 2 with 2 frames and the blank 1 has the paths 22, 12 and 21; the sequence 2 2 needs 3 frames.
  c("q = @(x) dlarray(reshape(x, [3 1 2]), 'CBT'); f = @(x) ctc(reshape(x, [3 1 2]), 2, [], [], 'DataFormat', 'CBT');");
  expectTrue(c, {
                    "near(extractdata(f(dlarray(P))), -log(0.3 * 0.5 + 0.6 * 0.5 + 0.3 * 0.3))",
                    "isempty(check(f, P)) && isinf(extractdata(ctc(q(P), [2 2], [], [])))",
                    "near(extractdata(ctc(q(P), 1, [], [], 'BlankIndex', 'last')), -log(0.6 * 0.3 + 0.1 * 0.3 + 0.6 * "
                    "0.2))",
                });
}

TEST(DeepLearning, Data) {
  Classes c;
  c(kCheck);
  c("d = arrayDatastore([1 2; 3 4; 5 6], 'ReadSize', 2); s = arrayDatastore([1 2; 3 4; 5 6], 'OutputType', 'same');");
  c("q = minibatchqueue(arrayDatastore(int8((1:5)')), 'MiniBatchSize', 2, 'OutputCast', [], 'OutputAsDlarray', "
    "false);");
  expectTrue(
      c,
      {
          "isequal(read(d), {[1 2]; [3 4]}) && isequal(read(d), {[5 6]}) && ~hasdata(d)",
          "strcmp(catch_(@() read(d)), 'Eigenkleid:arrayDatastore:badInput')",
          "reset(d); hasdata(d) && isequal(readall(s), s.Data) && isequal(read(s), [1 2]) && isequal(read(s), [3 4])",
          "isequal(read(arrayDatastore([1 2; 3 4], 'IterationDimension', 2)), {[1; 3]})",
          "t = table([1; 2], {'a'; 'b'}); r = read(arrayDatastore(t, 'OutputType', 'same')); isequal(r, t(1, :))",
          "p = partition(q, 3, 2); isequal(next(p), int8([3; 4])) && ~hasdata(p)",
          "isequal(next(q), int8([1; 2])) && isequal(q.next(), int8([3; 4])) && isequal(next(q), int8(5))",
          "strcmp(catch_(@() next(q)), 'Eigenkleid:minibatchqueue:badInput')",
          "reset(q); q.PartialMiniBatch = 'discard'; next(q); next(q); ~hasdata(q)",
          "q.PartialMiniBatch = 'return'; shuffle(q); x = {next(q), next(q), next(q)}; isequal(sort(cat(1, x{:})), "
          "int8((1:5)'))",
          "q = minibatchqueue(arrayDatastore([1 11; 2 22]), 2, 'MiniBatchFcn', @halves, 'OutputAsDlarray', [1 0], "
          "'MiniBatchFormat', [\"BC\" \"\"], 'OutputCast', [\"single\" \"uint8\"]); [x, y] = next(q); "
          "isequal(x.Data, single([1 2])) && strcmp(x.Format, 'CB') && isequal(y, uint8([11; 22]))",
          "x = next(minibatchqueue(arrayDatastore(ones(4, 3, 5), 'IterationDimension', 3), 'MiniBatchSize', 5)); "
          "isequal(size(x), [4 3 5]) && isa(x.Data, 'single')",
          "strcmp(catch_(@() minibatchqueue(d, 'Size', 2)), 'Eigenkleid:minibatchqueue:badOption')",
      });
  c("q = minibatchqueue(arrayDatastore((1:3)'), 'MiniBatchFcn', @(x) numel(x), 'PreprocessingEnvironment', "
    "'parallel');");
  expectTrue(c, {"strcmp(catch_(@() next(q)), 'Eigenkleid:minibatchqueue:noPool') && hasdata(q)"});
}

TEST(DeepLearning, OneHot) {
  Classes c;
  c(kCheck);
  c("a = categorical({'x', 'z', 'x'}, {'x', 'y', 'z'});");
  expectTrue(c,
             {
                 "e = onehotencode(a, 1); isa(e, 'single') && isequal(e, [1 0 1; 0 0 0; 0 1 0])",
                 "isequal(onehotencode(a', 2, 'uint8'), uint8(e'))",
                 "r = onehotdecode(e, categories(a), 1); iscategorical(r) && isequal(r, a)",
                 "isequal(onehotdecode(e, [7 8 9], 1, 'double'), [7 9 7])",
                 "isequal(size(onehotencode(ones(2, 3), 3, 'ClassNames', [0 1])), [2 3 2])",
                 "b = [1 2; 2 1]; isequal(onehotdecode(onehotencode(b, 3), [1 2], 3, 'double'), b)",
                 "isequal(onehotencode([\"b\" \"a\"], 1), [0 1; 1 0])",
                 "strcmp(catch_(@() onehotencode([1 5], 1, 'ClassNames', [1 2])), 'Eigenkleid:onehotencode:badInput')",
                 "strcmp(catch_(@() onehotencode([1 2], 2)), 'Eigenkleid:onehotencode:badInput')",
                 "isequal(combvec([1 3; 2 4], [10 20]), [1 3 1 3; 2 4 2 4; 10 10 20 20]) && "
                 "isequal(combvec(1:2, 3:4, 5:6), [1 2 1 2 1 2 1 2; 3 3 4 4 3 3 4 4; 5 5 5 5 6 6 6 6])",
                 "strcmp(catch_(@() combvec(uint8(1), 2)), 'Eigenkleid:combvec:badInput')",
                 "[p, m] = padsequences({uint16([1 2]), uint16(3)}, 2); isa(p, 'uint16') && "
                 "isequal(p, cat(3, [1 2], [3 0])) && islogical(m) && isequal(m, cat(3, [1 1], [1 0]))",
                 "[p, m] = padsequences({1:3, 4}, 2, 'Length', 2, 'PaddingDirection', 'left', 'UniformOutput', false, "
                 "'PaddingValue', -1); isequal(p, {[2 3], [-1 4]}) && isequal(m, {[true true], [false true]})",
                 "p = padsequences({1:5, 4}, 2, 'PaddingDirection', 'both'); isequal(p(:, :, 2), [0 0 4 0 0])",
                 "isequal(padsequences({1:5, [6 7]}, 2, 'Length', 'shortest'), cat(3, [1 2], [6 7]))",
                 "isequal(size(padsequences({ones(2, 1), ones(4, 1)}, 1)), [4 1 2])",
                 "strcmp(catch_(@() padsequences({1}, 0)), 'Eigenkleid:padsequences:badInput')",
             });
}

// Gradients of the parameters and of the input of each kind of layer against central differences.
TEST(Networks, GradientsOfLayers) {
  Classes c;
  c(R"(
function l = value(net, x, w), l = sum(forward(net, x) .* w, 'all'); end
function [g, h] = grads(net, x, w), [g, h] = dlgradient(value(net, x, w), net.Learnables, x); end
function b = worst(layers, x, f)
  rng(5); x = dlarray(x, f); net = dlnetwork(layers); t = net.Learnables;
  for i = 1:height(t), t.Value{i} = dlarray(double(extractdata(t.Value{i})) + 0.01); end, net.Learnables = t;
  w = rand(size(forward(net, x))); [g, h] = dlfeval(@grads, net, x, w); b = 0; e = 1e-6; d = @(p, q) extractdata(p - q) / (2 * e);
  for i = 1:height(t)
    v = extractdata(t.Value{i}); G = extractdata(g.Value{i});
    for k = 1:numel(v), z = v; z(k) = v(k) + e; p = net; p.Learnables.Value{i} = dlarray(z); z(k) = v(k) - e; q = net; q.Learnables.Value{i} = dlarray(z); b = max(b, abs(d(value(p, x, w), value(q, x, w)) - G(k))); end
  end
  v = extractdata(x); H = extractdata(h);
  for k = 1:numel(v), z = v; z(k) = v(k) + e; p = value(net, dlarray(z, dims(x)), w); z(k) = v(k) - e; b = max(b, abs(d(p, value(net, dlarray(z, dims(x)), w)) - H(k))); end
end
)");
  c("rng(1); r = @(varargin) rand(varargin{:}) - 0.4; im = imageInputLayer([6 5 2]); se = sequenceInputLayer(2); X = "
    "r(6, "
    "5, 2, 2); T = r(2, 2, 4);");
  for (const char* code : {
           "[featureInputLayer(3); fullyConnectedLayer(4); eluLayer(0.7); fullyConnectedLayer(2)], r(3, 4), 'CB'",
           "[im; convolution2dLayer([3 2], 3, Stride=[2 1], DilationFactor=[1 2], Padding=[1 0 2 1])], X, 'SSCB'",
           "[im; convolution2dLayer(2, 2, Padding='same'); maxPooling2dLayer([2 3], Stride=2, Padding=1); "
           "flattenLayer], "
           "X, 'SSCB'",
           "[im; batchNormalizationLayer; reluLayer], X, 'SSCB'",
           "[im; layerNormalizationLayer], X, 'SSCB'",
           "[se; convolution1dLayer(3, 2, Padding='causal', DilationFactor=2); fullyConnectedLayer(2)], T, 'CBT'",
           "[se; convolution1dLayer(2, 3, Padding='same', Stride=2); globalAveragePooling1dLayer; softmaxLayer], T, "
           "'CBT'",
           "[sequenceInputLayer(3); layerNormalizationLayer; gruLayer(3)], r(3, 2, 4), 'CBT'",
           "[se; batchNormalizationLayer; gruLayer(2, ResetGateMode='before-multiplication', OutputMode='last', "
           "StateActivationFunction='softsign', GateActivationFunction='hard-sigmoid')], T, 'CBT'",
       })
    EXPECT_EQ(c(std::string("worst(") + code + ") < 1e-7"), "logical 1x1 1") << code;
}

TEST(Networks, LayersAndGraphs) {
  Classes c;
  c(kCheck);
  c("g = layerGraph([imageInputLayer([4 4 1], Name='in'); convolution2dLayer(3, 2, Padding='same', Name='a'); "
    "additionLayer(2, Name='sum'); fullyConnectedLayer(2)]); h = connectLayers(addLayers(g, convolution2dLayer(1, 2, "
    "Name='b')), 'in', 'b'); h = connectLayers(h, 'b', 'sum/in2'); X = rand(4, 4, 1, 3);");
  expectTrue(
      c,
      {
          "strcmp(class(g.Layers), 'nnet.cnn.layer.Layer') && numel(h.Layers) == 5 && height(h.Connections) == 5",
          "isequal(h.LayerNames(4), \"fullyconnected\") && isequal(h.Connections.Destination(end), \"sum/in2\")",
          "strcmp(catch_(@() connectLayers(h, 'a', 'sum/in2')), 'Eigenkleid:layerGraph:connected')",
          "strcmp(catch_(@() connectLayers(h, 'x', 'a')), 'Eigenkleid:layerGraph:noSuchLayer')",
          "strcmp(catch_(@() connectLayers(layerGraph([reluLayer(Name='p'); reluLayer(Name='q')]), 'q', 'p')), "
          "'Eigenkleid:layerGraph:cycle')",
          "strcmp(catch_(@() addLayers(h, reluLayer(Name='a'))), 'Eigenkleid:layerGraph:badInput')",
          "strcmp(catch_(@() dlnetwork(g)), 'Eigenkleid:dlnetwork:notConnected')",
          "rng(1); net = dlnetwork(h); y = predict(net, dlarray(X, 'SSCB')); isequal(size(predict(net, X)), [3 2]) && "
          "isequal(size(y), [2 3]) && isequal(net.InputNames, {'in'}) && isequal(net.OutputNames, {'fullyconnected'})",
          // The sum of both paths by hand, for the first observation.
          "L = net.Layers; x = X(:, :, 1, 1); s = zeros(4, 4, 2); for k = 1:2, s(:, :, k) = conv2(x, "
          "rot90(double(L(2).Weights(:, :, 1, k)), 2), 'same') + double(L(5).Weights(1, 1, 1, k)) * x; end; "
          "max(abs(double(L(4).Weights) * s(:) - double(y.Data(:, 1)))) < 1e-5",
          "contains(evalc('net.Layers'), 'sum') && contains(evalc('net'), 'dlnetwork with 5 layers')",
          "strcmp(catch_(@() fullyConnectedLayer(uint64(2)^53 + 1)), 'Eigenkleid:dlnetwork:badInput')",
          "strcmp(catch_(@() reluLayer('Size', 2)), 'Eigenkleid:ReLULayer:badOption')",
          "r = analyzeNetwork(h); r.NumLayers == 5 && isempty(layerGraph().Layers)",
      });
}

TEST(Networks, PredictAndState) {
  Classes c;
  c(kCheck);
  c("rng(2); W = [1 -2 3; 4 0 1]; net = dlnetwork([featureInputLayer(3, Name='in'); fullyConnectedLayer(2, Name='fc', "
    "Weights=W, Bias=[1; 2])]); X = rand(4, 3);");
  expectTrue(
      c,
      {
          // Numbers have the observations in rows, and the results too.
          "near(predict(net, X), X * W' + [1 2]) && isa(predict(net, X), 'double')",
          "y = predict(net, dlarray(X', 'CB')); strcmp(y.Format, 'CB') && near(y.Data, W * X' + [1; 2])",
          "strcmp(catch_(@() predict(net, ones(4, 2))), 'Eigenkleid:dlnetwork:inputSize')",
          "a = net; a.Learnables.Value{2} = dlarray([0; 0]); near(predict(a, X), X * W') && near(predict(net, X), X * "
          "W' + [1 2])",
          "f = [tempname '.mat']; save(f, 'net'); q = load(f); delete(f); isequal(predict(q.net, X), predict(net, X))",
          "strcmp(catch_(@() dlnetwork([sequenceInputLayer(2); lstmLayer(3)])), 'Eigenkleid:dlnetwork:notSupported')",
          // The state of the GRU goes on where the sequence was cut.
          "s = dlnetwork([sequenceInputLayer(2); gruLayer(3)]); x = rand(2, 1, 6); y = predict(s, dlarray(x, 'CBT')); "
          "[~, z] = predict(s, dlarray(x(:, :, 1:4), 'CBT')); s.State = z; w = predict(s, dlarray(x(:, :, 5:6), "
          "'CBT')); max(abs(w.Data - y.Data(:, :, 5:6)), [], 'all') < 1e-6",
          // Batch normalization: the statistics of the batch in forward, and the stored ones in predict.
          "b = dlnetwork([featureInputLayer(2); batchNormalizationLayer(Epsilon=0)]); x = dlarray([1 3; 2 6], 'CB'); "
          "[y, z] = forward(b, x); near(y.Data, [-1 1; -1 1]) && abs(z.Value{1}.Data(2) - 0.4) < 1e-6 && "
          "abs(z.Value{2}.Data(2) - 1.7) < 1e-6 && isequal(extractdata(predict(b, x)), [1 3; 2 6])",
          "d = dlnetwork([featureInputLayer(5); dropoutLayer(0.2)]); x = dlarray(ones(5, 200), 'CB'); y = forward(d, "
          "x); isequal(unique(y.Data(:)), [0; 1.25]) && isequal(extractdata(predict(d, x)), x.Data)",
      });
}

TEST(Networks, OwnLayers) {
  Classes c;
  c(kCheck);
  c(R"(
classdef GainLayer < nnet.layer.Layer
  properties (Learnable), Gain; end
  properties (State), Count; end
  methods
    function o = GainLayer(g), o.Name = 'gain'; o.Type = 'Gain'; o.Gain = g; o.Count = 0; end
    function [y, n] = predict(o, x), y = o.Gain .* x; n = o.Count; end
    function [y, n] = forward(o, x), y = o.Gain .* x; n = o.Count + 1; end
  end
end
function [l, g] = gainLoss(net, x), y = forward(net, x); l = sum(y .^ 2, 'all'); g = dlgradient(l, net.Learnables); end
)");
  expectTrue(
      c,
      {
          "net = dlnetwork([featureInputLayer(2); GainLayer([2; 3])]); x = dlarray([1 2; 3 4], 'CB'); y = predict(net, "
          "x); isequal(y.Data, [2 4; 9 12]) && strcmp(class(net.Layers(2)), 'GainLayer')",
          "[l, g] = dlfeval(@gainLoss, net, x); isequal(g.Parameter, \"Gain\") && isequal(g.Value{1}.Data, [20; 150])",
          "[~, s] = forward(net, x); isequal(s.Parameter, \"Count\") && isequal(s.Value{1}.Data, 1)",
          "contains(evalc('net.Layers'), 'GainLayer')",
      });
}

TEST(Networks, TrainingOptions) {
  Classes c;
  c(kCheck);
  expectTrue(c,
             {
                 "o = trainingOptions('adam', MaxEpochs=uint16(5), Shuffle=\"never\"); isa(o.MaxEpochs, 'uint16') && "
                 "strcmp(o.Shuffle, 'never') && o.InitialLearnRate == 0.001 && strcmp(o.SolverName, 'adam')",
                 "strcmp(catch_(@() trainingOptions('adam', 'Momentum', 0.5)), 'Eigenkleid:trainingOptions:badOption')",
                 "strcmp(catch_(@() trainingOptions('sgdm', 'Momentum', 2)), 'Eigenkleid:trainingOptions:badInput')",
                 "strcmp(catch_(@() trainingOptions('newton')), 'Eigenkleid:nnet:badOption')",
             });
}

// The steps of the optimizers by hand, for all containers of parameters.
TEST(Networks, Optimizers) {
  Classes c;
  c(kCheck);
  c("p = [1 2]; g = [0.5 -4]; h = [1 1]; [p1, m1, v1] = adamupdate(p, g, [], [], 1, 0.1); [p2, m2, v2] = "
    "adamupdate(p1, "
    "h, m1, v1, 2, 0.1); P = struct('a', dlarray(p, 'CB'), 'b', {{3}});");
  expectTrue(
      c,
      {
          "near(p1, p - 0.1 * g ./ (abs(g) + 1e-8)) && near(m1, 0.1 * g) && near(v1, 0.001 * g .^ 2)",
          "m = 0.9 * m1 + 0.1; v = 0.999 * v1 + 0.001; near(p2, p1 - 0.1 * (m / (1 - 0.9 ^ 2)) ./ (sqrt(v / (1 - 0.999 "
          "^ 2)) + 1e-8))",
          "[q1, u1] = sgdmupdate(p, g, [], 0.1, 0.5); [q2, u2] = sgdmupdate(q1, h, u1, 0.1, 0.5); near(q1, p - 0.1 * "
          "g) "
          "&& near(u2, -0.05 * g - 0.1) && near(q2, q1 + u2)",
          "[r1, w1] = rmspropupdate(p, g, [], 0.1, 0.5); near(w1, 0.5 * g .^ 2) && near(r1, p - 0.1 * g ./ (sqrt(w1) + "
          "1e-8))",
          "t = sgdmupdate(P, struct('b', {{1}}, 'a', g), [], 1); strcmp(t.a.Format, 'CB') && isequal(t.a.Data, p - g) "
          "&& isequal(t.b, {2})",
          "strcmp(catch_(@() sgdmupdate(P, struct('a', g), [])), 'Eigenkleid:sgdmupdate:badInput')",
          "net = dlnetwork([featureInputLayer(2); fullyConnectedLayer(1, Weights=[1 2], Bias=3)]); net = dlupdate(@(x) "
          "2 * x, net); isequal(net.Layers(2).Weights, [2 4]) && net.Layers(2).Bias == 6",
      });
}

TEST(Networks, Training) {
  Classes c;
  c(kCheck);
  c("rng(4); X = rand(60, 2); T = X * [2; -1] + 0.5; layers = [featureInputLayer(2); fullyConnectedLayer(1)];");
  c("Y = categorical(X(:, 1) > X(:, 2), [false true], {'low', 'high'}); deep = [featureInputLayer(2); "
    "fullyConnectedLayer(8); reluLayer; fullyConnectedLayer(2); softmaxLayer; classificationLayer];");
  expectTrue(
      c,
      {
          // A linear model finds the coefficients with each optimizer.
          "ok = true; for m = {'sgdm', 'adam', 'rmsprop'}, o = trainingOptions(m{1}, MaxEpochs=200, MiniBatchSize=20, "
          "InitialLearnRate=0.05, LearnRateSchedule='piecewise', LearnRateDropPeriod=100, Verbose=false); net = "
          "trainnet(X, T, layers, 'mse', o); ok = ok && max(abs(net.Layers(2).Weights - [2 -1])) < 0.05; end; ok",
          "o = trainingOptions('adam', MaxEpochs=60, MiniBatchSize=20, InitialLearnRate=0.05, Verbose=false, "
          "ValidationData={X, Y}, ValidationFrequency=60); [net, info] = trainNetwork(X, Y, deep, o); [p, s] = "
          "classify(net, X); mean(p == Y) > 0.9 && isequal(size(s), [60 2]) && "
          "isequal(find(~isnan(info.ValidationLoss)), "
          "[1 60 120 180]) && info.TrainingLoss(end) < info.TrainingLoss(1)",
          "isequal(categories(p), {'low'; 'high'}) && strcmp(class(net), 'nnet.cnn.SeriesNetwork') && "
          "max(abs(predict(net, X, MiniBatchSize=7) - s), [], 'all') < 1e-6",
          "abs(info.FinalValidationAccuracy - 100 * mean(p == Y)) < 1e-9",
          // One step without momentum by hand: the gradient of the mean of squares.
          "o = trainingOptions('sgdm', Momentum=0, MaxEpochs=1, InitialLearnRate=0.1, Shuffle='never', Verbose=false); "
          "l = "
          "[featureInputLayer(2); fullyConnectedLayer(1, Weights=[1 1], Bias=0)]; e = X * [1; 1] - T; [net, info] = "
          "trainnet(X, T, l, 'mse', o); near(net.Layers(2).Weights, [1 1] - 0.2 * e' * X / 60) && "
          "abs(info.TrainingLoss - mean(e .^ 2)) < 1e-12",
          "o.GradientThreshold = 1e-3; net = trainnet(X, T, l, 'mse', o); abs(norm(net.Layers(2).Weights - [1 1]) - "
          "1e-4) < 1e-10",
          "o.GradientThreshold = Inf; o.L2Regularization = 0.5; net = trainnet(X, T, l, 'mse', o); "
          "near(net.Layers(2).Weights, [1 1] - 0.1 * (2 * e' * X / 60 + 0.5))",
          "r = trainNetwork(X, T, [layers; regressionLayer], trainingOptions('adam', MaxEpochs=1, Verbose=false)); "
          "isequal(size(predict(r, X)), [60 1])",
          "contains(evalc(\"trainnet(X, T, l, 'mse', trainingOptions('sgdm', MaxEpochs=1));\"), 'Iteration')",
          "strcmp(catch_(@() trainNetwork(X, T, deep, o)), 'Eigenkleid:trainNetwork:badInput') && "
          "strcmp(catch_(@() trainnet(X, T(1:9), l, 'mse', o)), 'Eigenkleid:trainnet:badInput')",
      });
}

}  // namespace
