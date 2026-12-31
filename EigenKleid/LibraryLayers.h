// EigenKleid: layers and networks (Config::deepLearning), in the math language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryLayers_H
#define EigenKleid_LibraryLayers_H

namespace EigenKleid {
namespace internal {

// The classes of the package nnet.cnn.layer. The behavior of layers and networks is that of RunMat's tests.
//
// A network calls these methods of a layer: el_nnnames gives the names of its learnable parameters and of its state;
// el_nninit sets the parameters that are still empty, for inputs x; el_nnrun gives the outputs y and the new state s
// for the inputs x, the parameters p and the state s. x, y, p and s are cells; x, y and p have dlarrays in them.
static constexpr const char layerClasses[] = R"EL(
classdef (Abstract) Layer < matlab.mixin.Heterogeneous
  properties
    Name = ''; Description = ''; Type = '';
  end
  properties (SetAccess = protected)
    NumInputs = 1; NumOutputs = 1; InputNames = {'in'}; OutputNames = {'out'};
  end
  methods
    function o = set.Name(o, v), o.Name = el_nntext('Name', v); end
    function o = set.Description(o, v), o.Description = el_nntext('Description', v); end
    function o = set.Type(o, v), o.Type = el_nntext('Type', v); end
    function disp(o)
      if isscalar(o), builtin('disp', o); return; end
      fprintf('  %dx%d array of layers:\n\n', size(o, 1), size(o, 2)); n = cell(1, numel(o)); t = n; d = n;
      for k = 1:numel(o)
        l = o(k); n{k} = ['''' l.Name '''']; c = class(l); t{k} = l.Type; d{k} = l.Description;
        if isempty(t{k}), t{k} = regexprep(c, '.*\.', ''); end, if isempty(d{k}), d{k} = c; end
      end
      w = max(cellfun(@numel, n)); u = max(cellfun(@numel, t)); for k = 1:numel(o), fprintf('  %4d   %-*s   %-*s   %s\n', k, w, n{k}, u, t{k}, d{k}); end
    end
  end
  methods (Hidden)
    function o = el_nnoptions(o, names, args)
      names = [names {'Name', 'Description'}]; c = regexprep(class(o), '.*\.', ''); el_check(mod(numel(args), 2) == 0, c, 'options must be pairs of names and values');
      for k = 1:2:numel(args)
        el_check(ischar(args{k}) || isstring(args{k}), c, 'an option name must be text'); j = find(strcmpi(names, char(args{k})));
        if isempty(j), error(['EigenKleid:' c ':badOption'], 'Unknown option %s', char(args{k})); end, v = args{k+1}; if isstring(v), v = char(v); end, o.(names{j}) = v;
      end
    end
    function [p, s] = el_nnnames(o), p = {}; s = {}; end
    function o = el_nninit(o, x), end
  end
end
classdef InputLayer < nnet.cnn.layer.Layer
  properties, InputSize = []; InputFormat = ''; end
  methods
    function o = InputLayer(n, varargin)
      el_check(isnumeric(n) && ~isempty(n) && isrow(n) && all(isnan(n) | n >= 0 & n == fix(n)), 'inputLayer', 'the input size must be a row of sizes or NaN'); o.InputSize = double(n); o.Type = 'Input'; o.NumInputs = 0; o.InputNames = {};
      if mod(numel(varargin), 2) == 1, o.InputFormat = varargin{1}; varargin(1) = []; end, o = el_nnoptions(o, {}, varargin);
      el_check(isempty(o.InputFormat) || numel(o.InputFormat) == numel(n), 'inputLayer', 'the format needs one label for each dimension');
    end
    function o = set.InputFormat(o, f), f = el_nntext('InputFormat', f); el_check(all(ismember(f, 'SCBTU')), 'inputLayer', 'the labels are S, C, B, T and U'); o.InputFormat = f; end
  end
  methods (Hidden)
    function [n, f] = el_nnsize(o), n = o.InputSize; f = o.InputFormat; end
    function [y, s] = el_nnrun(o, x, p, s, training), y = x; end
  end
end
classdef FeatureInputLayer < nnet.cnn.layer.InputLayer
  properties, Normalization = 'none'; end
  methods
    function o = FeatureInputLayer(n, varargin), o@nnet.cnn.layer.InputLayer(el_nncount(n, 'InputSize')); o.Type = 'Feature Input'; o = el_nnoptions(o, {'Normalization'}, varargin); end
    function o = set.Normalization(o, v), o.Normalization = el_nnnone(v); end
  end
  methods (Hidden)
    function [n, f] = el_nnsize(o), n = [NaN o.InputSize]; f = 'BC'; end
  end
end
classdef SequenceInputLayer < nnet.cnn.layer.InputLayer
  properties, Normalization = 'none'; end
  methods
    function o = SequenceInputLayer(n, varargin), el_check(all(n >= 1), 'sequenceInputLayer', 'the sizes must be positive'); o@nnet.cnn.layer.InputLayer(n); o.Type = 'Sequence Input'; o = el_nnoptions(o, {'Normalization'}, varargin); end
    function o = set.Normalization(o, v), o.Normalization = el_nnnone(v); end
  end
  methods (Hidden)
    function [n, f] = el_nnsize(o), n = [o.InputSize NaN NaN]; f = [repmat('S', 1, numel(o.InputSize) - 1) 'CBT']; end
  end
end
classdef ImageInputLayer < nnet.cnn.layer.InputLayer
  properties, Normalization = 'none'; end
  methods
    function o = ImageInputLayer(n, varargin), if numel(n) == 2, n = [n 1]; end, el_check(numel(n) == 3 && all(n >= 1), 'imageInputLayer', 'the size must be [height width channels]'); o@nnet.cnn.layer.InputLayer(n); o.Type = 'Image Input'; o = el_nnoptions(o, {'Normalization'}, varargin); end
    function o = set.Normalization(o, v), o.Normalization = el_nnnone(v); end
  end
  methods (Hidden)
    function [n, f] = el_nnsize(o), n = [o.InputSize NaN]; f = 'SSCB'; end
  end
end
classdef FullyConnectedLayer < nnet.cnn.layer.Layer
  properties
    OutputSize = 1; Weights = []; Bias = []; WeightsInitializer = 'glorot'; BiasInitializer = 'zeros';
  end
  methods
    function o = FullyConnectedLayer(n, varargin), o.OutputSize = el_nncount(n, 'OutputSize'); o.Type = 'Fully Connected'; o = el_nnoptions(o, {'Weights', 'Bias', 'WeightsInitializer', 'BiasInitializer'}, varargin); end
  end
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = {'Weights', 'Bias'}; s = {}; end
    function o = el_nninit(o, x)
      n = el_nnfeatures(x{1}); m = o.OutputSize; if isempty(o.Weights), o.Weights = el_nnfill(o.WeightsInitializer, [m n], n, m); end, if isempty(o.Bias), o.Bias = el_nnfill(o.BiasInitializer, [m 1], n, m); end
    end
    function [y, s] = el_nnrun(o, x, p, s, training)
      % The dimensions S and C are one vector of features.
      x = x{1}; [n, k, f] = el_nnfeatures(x); el_check(size(p{1}, 2) == n, 'fullyConnectedLayer', sprintf('the weights of ''%s'' need %d features and get %d', o.Name, size(p{1}, 2), n));
      y = {dlarray(reshape(p{1} * reshape(stripdims(x), n, []) + reshape(p{2}, [], 1), [o.OutputSize k 1]), ['C' f])};
    end
  end
end
classdef Convolution2DLayer < nnet.cnn.layer.Layer
  properties
    FilterSize = [1 1]; NumFilters = 1; Stride = [1 1]; DilationFactor = [1 1]; Weights = []; Bias = []; WeightsInitializer = 'glorot'; BiasInitializer = 'zeros';
  end
  properties (SetAccess = private), PaddingMode = 'manual'; PaddingSize = [0 0 0 0]; end
  methods
    function o = Convolution2DLayer(k, n, varargin)
      o.FilterSize = k; o.NumFilters = el_nncount(n, 'NumFilters'); o.Type = '2-D Convolution'; [v, varargin] = el_nntake('Padding', 0, varargin); [o.PaddingMode, o.PaddingSize] = el_nnpadding(v);
      o = el_nnoptions(o, {'Stride', 'DilationFactor', 'Weights', 'Bias', 'WeightsInitializer', 'BiasInitializer'}, varargin);
    end
    function o = set.FilterSize(o, v), o.FilterSize = el_nnpair(v, 'FilterSize'); end
    function o = set.Stride(o, v), o.Stride = el_nnpair(v, 'Stride'); end
    function o = set.DilationFactor(o, v), o.DilationFactor = el_nnpair(v, 'DilationFactor'); end
  end
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = {'Weights', 'Bias'}; s = {}; end
    function o = el_nninit(o, x), c = size(x{1}, finddim(x{1}, 'C')); [o.Weights, o.Bias] = el_nnfilters(o, [o.FilterSize c o.NumFilters], [1 1 o.NumFilters]); end
    function [y, s] = el_nnrun(o, x, p, s, training)
      x = x{1}; f = dims(x); el_check(strncmp(f, 'SSC', 3) && sum(f == 'S') == 2, 'convolution2dLayer', 'the data need two dimensions S and one dimension C'); z = size(x, 1:numel(f));
      [g, m] = el_nnwindows(stripdims(x), z(1:2), o.FilterSize, o.Stride, o.DilationFactor, el_nnsame(o.PaddingMode, o.PaddingSize, z(1:2), o.FilterSize, o.Stride, o.DilationFactor), 0);
      y = {dlarray(reshape(el_nnconvolve(g, z(3), p{1}, o), [m size(p{1}, 4) z(4:end) 1]) + reshape(p{2}, 1, 1, []), f)};
    end
  end
end
classdef Convolution1DLayer < nnet.cnn.layer.Layer
  properties
    FilterSize = 1; NumFilters = 1; Stride = 1; DilationFactor = 1; Padding = 0; Weights = []; Bias = []; WeightsInitializer = 'glorot'; BiasInitializer = 'zeros';
  end
  methods
    function o = Convolution1DLayer(k, n, varargin)
      o.FilterSize = k; o.NumFilters = el_nncount(n, 'NumFilters'); o.Type = '1-D Convolution'; o = el_nnoptions(o, {'Stride', 'DilationFactor', 'Padding', 'Weights', 'Bias', 'WeightsInitializer', 'BiasInitializer'}, varargin);
    end
    function o = set.FilterSize(o, v), o.FilterSize = el_nncount(v, 'FilterSize'); end
    function o = set.Stride(o, v), o.Stride = el_nncount(v, 'Stride'); end
    function o = set.DilationFactor(o, v), o.DilationFactor = el_nncount(v, 'DilationFactor'); end
    function o = set.Padding(o, v)
      if ischar(v) || isstring(v), v = el_dlchoice('Padding', v, {'same', 'causal'}); else, el_check(isnumeric(v) && any(numel(v) == [1 2]) && all(v >= 0 & v == fix(v)), 'convolution1dLayer', 'Padding must be same, causal, or one or two sizes'); v = double(v(:)'); end, o.Padding = v;
    end
  end
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = {'Weights', 'Bias'}; s = {}; end
    function o = el_nninit(o, x), c = size(x{1}, finddim(x{1}, 'C')); [o.Weights, o.Bias] = el_nnfilters(o, [o.FilterSize c o.NumFilters], [1 o.NumFilters]); end
    function [y, s] = el_nnrun(o, x, p, s, training)
      % The filter goes over the dimension S, or else over T.
      x = x{1}; f = dims(x); if any(f == 'S'), d = find(f == 'S'); else, d = find(f == 'T'); end, c = find(f == 'C'); el_check(isscalar(d) && isscalar(c), 'convolution1dLayer', 'the data need the dimension C and one dimension S or T');
      z = size(x, 1:numel(f)); r = [d c setdiff(1:numel(f), [d c])]; k = o.FilterSize; q = o.Padding; e = (k - 1) * o.DilationFactor;
      if strcmp(q, 'causal'), q = [e 0]; elseif ischar(q), q = el_nnsame('same', [], [z(d) 1], [k 1], [o.Stride 1], [o.DilationFactor 1]); else, q = q([1 end]); end
      [g, m] = el_nnwindows(permute(stripdims(x), [r numel(f)+1]), [z(d) 1], [k 1], [o.Stride 1], [o.DilationFactor 1], [q(1:2) 0 0], 0);
      y = reshape(el_nnconvolve(g, z(c), p{1}, o), [m(1) size(p{1}, 3) z(r(3:end)) 1]) + reshape(p{2}, 1, []); y = {dlarray(ipermute(y, [r numel(f)+1]), f)};
    end
  end
end
classdef BatchNormalizationLayer < nnet.cnn.layer.Layer
  properties
    Epsilon = 1e-5; MeanDecay = 0.1; VarianceDecay = 0.1; Offset = []; Scale = []; TrainedMean = []; TrainedVariance = []; OffsetInitializer = 'zeros'; ScaleInitializer = 'ones';
  end
  methods
    function o = BatchNormalizationLayer(varargin), o.Type = 'Batch Normalization'; o = el_nnoptions(o, {'Epsilon', 'MeanDecay', 'VarianceDecay', 'Offset', 'Scale', 'TrainedMean', 'TrainedVariance', 'OffsetInitializer', 'ScaleInitializer'}, varargin); end
  end
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = {'Offset', 'Scale'}; s = {'TrainedMean', 'TrainedVariance'}; end
    function o = el_nninit(o, x), [o, n] = el_nnscales(o, x{1}); if isempty(o.TrainedMean), o.TrainedMean = zeros(n, 'single'); end, if isempty(o.TrainedVariance), o.TrainedVariance = ones(n, 'single'); end, end
    function [y, s] = el_nnrun(o, x, p, s, training)
      % Ref: Ioffe & Szegedy, Proc. 32nd Int. Conf. Mach. Learn. (2015) 448, Alg. 1 and 2.
      x = x{1}; f = dims(x); if training
        d = find(f ~= 'C'); n = prod(size(x, d)); u = sum(x, d) / n; v = sum((x - u).^2, d) / n; m = extractdata(u); w = extractdata(v) * (n / max(n - 1, 1));
        z = size(s{1}); s{1} = (1 - o.MeanDecay) * s{1} + o.MeanDecay * reshape(m, z); s{2} = (1 - o.VarianceDecay) * s{2} + o.VarianceDecay * reshape(w, z);
      else, c = class(extractdata(x)); u = cast(el_nnchannel(s{1}, f), c); v = cast(el_nnchannel(s{2}, f), c); end
      y = {dlarray((stripdims(x) - u) ./ sqrt(v + o.Epsilon) .* el_nnchannel(p{2}, f) + el_nnchannel(p{1}, f), f)};
    end
  end
end
classdef LayerNormalizationLayer < nnet.cnn.layer.Layer
  properties
    Epsilon = 1e-5; Offset = []; Scale = []; OffsetInitializer = 'zeros'; ScaleInitializer = 'ones';
  end
  methods
    function o = LayerNormalizationLayer(varargin), o.Type = 'Layer Normalization'; o = el_nnoptions(o, {'Epsilon', 'Offset', 'Scale', 'OffsetInitializer', 'ScaleInitializer'}, varargin); end
  end
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = {'Offset', 'Scale'}; s = {}; end
    function o = el_nninit(o, x), o = el_nnscales(o, x{1}); end
    function [y, s] = el_nnrun(o, x, p, s, training)
      % Each observation and time step by itself. Ref: Ba et al., arXiv 1607.06450 (2016), Sec. 3. https://doi.org/10.48550/arXiv.1607.06450
      x = x{1}; f = dims(x); d = find(f == 'S' | f == 'C'); n = prod(size(x, d)); u = sum(x, d) / n; v = sum((x - u).^2, d) / n; y = {dlarray(stripdims(x - u) ./ stripdims(sqrt(v + o.Epsilon)) .* el_nnchannel(p{2}, f) + el_nnchannel(p{1}, f), f)};
    end
  end
end
classdef ReLULayer < nnet.cnn.layer.Layer
  methods, function o = ReLULayer(varargin), o.Type = 'ReLU'; o = el_nnoptions(o, {}, varargin); end, end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), y = {relu(x{1})}; end, end
end
classdef ELULayer < nnet.cnn.layer.Layer
  properties, Alpha = 1; end
  methods
    function o = ELULayer(varargin), if mod(numel(varargin), 2) == 1, o.Alpha = varargin{1}; varargin(1) = []; end, o.Type = 'ELU'; o = el_nnoptions(o, {}, varargin); end
  end
  methods (Hidden)
    function [y, s] = el_nnrun(o, x, p, s, training)
      % Ref: Clevert et al., arXiv 1511.07289 (2015), Eq. 15. https://doi.org/10.48550/arXiv.1511.07289
      v = extractdata(x{1}); g = v; g(v > 0) = 1; e = v <= 0; g(e) = o.Alpha * exp(v(e)); v(e) = o.Alpha * expm1(v(e)); y = {el_dlmap(x{1}, v, g)};
    end
  end
end
classdef SoftmaxLayer < nnet.cnn.layer.Layer
  methods, function o = SoftmaxLayer(varargin), o.Type = 'Softmax'; o = el_nnoptions(o, {}, varargin); end, end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), y = {softmax(x{1})}; end, end
end
classdef DropoutLayer < nnet.cnn.layer.Layer
  properties, Probability = 0.5; end
  methods
    function o = DropoutLayer(varargin), if mod(numel(varargin), 2) == 1, o.Probability = varargin{1}; varargin(1) = []; end, o.Type = 'Dropout'; o = el_nnoptions(o, {}, varargin); end
    function o = set.Probability(o, v), el_check(isnumeric(v) && isscalar(v) && v >= 0 && v < 1, 'dropoutLayer', 'the probability must be a number from 0 to below 1'); o.Probability = double(v); end
  end
  methods (Hidden)
    function [y, s] = el_nnrun(o, x, p, s, training)
      % Ref: Srivastava et al., J. Mach. Learn. Res. 15 (2014) 1929, Sec. 10. One number for each element, in the order of storage.
      y = x; q = o.Probability; if training && q > 0 && ~isempty(x{1}), v = extractdata(x{1}); y = {x{1} .* cast((rand(size(v)) >= q) / (1 - q), class(v))}; end
    end
  end
end
classdef MaxPooling2DLayer < nnet.cnn.layer.Layer
  properties, PoolSize = [1 1]; Stride = [1 1]; end
  properties (SetAccess = private), PaddingMode = 'manual'; PaddingSize = [0 0 0 0]; end
  methods
    function o = MaxPooling2DLayer(k, varargin), o.PoolSize = k; o.Type = '2-D Max Pooling'; [v, varargin] = el_nntake('Padding', 0, varargin); [o.PaddingMode, o.PaddingSize] = el_nnpadding(v); o = el_nnoptions(o, {'Stride'}, varargin); end
    function o = set.PoolSize(o, v), o.PoolSize = el_nnpair(v, 'PoolSize'); end
    function o = set.Stride(o, v), o.Stride = el_nnpair(v, 'Stride'); end
  end
  methods (Hidden)
    function [y, s] = el_nnrun(o, x, p, s, training)
      x = x{1}; f = dims(x); el_check(strncmp(f, 'SS', 2) && sum(f == 'S') == 2, 'maxPooling2dLayer', 'the data need two dimensions S'); z = size(x, 1:numel(f));
      [g, m] = el_nnwindows(stripdims(x), z(1:2), o.PoolSize, o.Stride, [1 1], el_nnsame(o.PaddingMode, o.PaddingSize, z(1:2), o.PoolSize, o.Stride, [1 1]), -Inf); y = {dlarray(reshape(max(g, [], 1), [m z(3:end) 1]), f)};
    end
  end
end
classdef GlobalAveragePooling1DLayer < nnet.cnn.layer.Layer
  methods, function o = GlobalAveragePooling1DLayer(varargin), o.Type = '1-D Global Average Pooling'; o = el_nnoptions(o, {}, varargin); end, end
  methods (Hidden)
    function [y, s] = el_nnrun(o, x, p, s, training)
      x = x{1}; f = dims(x); if any(f == 'S'), d = find(f == 'S'); else, d = find(f == 'T'); end, el_check(isscalar(d), 'globalAveragePooling1dLayer', 'the data need one dimension S or T'); z = size(x, 1:numel(f)); f(d) = ''; n = z(d); z(d) = [];
      y = {dlarray(reshape(sum(stripdims(x), d) / n, [z 1 1]), f)};
    end
  end
end
classdef FlattenLayer < nnet.cnn.layer.Layer
  methods, function o = FlattenLayer(varargin), o.Type = 'Flatten'; o = el_nnoptions(o, {}, varargin); end, end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), [n, k, f] = el_nnfeatures(x{1}); y = {dlarray(reshape(stripdims(x{1}), [n k 1]), ['C' f])}; end, end
end
classdef AdditionLayer < nnet.cnn.layer.Layer
  methods, function o = AdditionLayer(n, varargin), n = el_nncount(n, 'NumInputs'); o.NumInputs = n; o.InputNames = arrayfun(@(k) sprintf('in%d', k), 1:n, 'UniformOutput', false); o.Type = 'Addition'; o = el_nnoptions(o, {}, varargin); end, end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), y = x(1); for k = 2:numel(x), y{1} = y{1} + x{k}; end, end, end
end
classdef GRULayer < nnet.cnn.layer.Layer
  properties
    NumHiddenUnits = 1; OutputMode = 'sequence'; ResetGateMode = 'after-multiplication'; StateActivationFunction = 'tanh'; GateActivationFunction = 'sigmoid';
    InputWeights = []; RecurrentWeights = []; Bias = []; HiddenState = []; InputWeightsInitializer = 'glorot'; RecurrentWeightsInitializer = 'orthogonal'; BiasInitializer = 'zeros';
  end
  properties (SetAccess = private), HasStateInputs = false; HasStateOutputs = false; end
  methods
    function o = GRULayer(n, varargin)
      o.NumHiddenUnits = el_nncount(n, 'NumHiddenUnits'); o.Type = 'GRU'; [i, varargin] = el_nntake('HasStateInputs', false, varargin); [j, varargin] = el_nntake('HasStateOutputs', false, varargin);
      o.HasStateInputs = logical(i); o.HasStateOutputs = logical(j); if i, o.NumInputs = 2; o.InputNames = {'in', 'hidden'}; end, if j, o.NumOutputs = 2; o.OutputNames = {'out', 'hidden'}; end
      o = el_nnoptions(o, {'OutputMode', 'ResetGateMode', 'StateActivationFunction', 'GateActivationFunction', 'InputWeights', 'RecurrentWeights', 'Bias', 'HiddenState', 'InputWeightsInitializer', 'RecurrentWeightsInitializer', 'BiasInitializer'}, varargin);
    end
    function o = set.OutputMode(o, v), o.OutputMode = el_dlchoice('OutputMode', v, {'sequence', 'last'}); end
    function o = set.ResetGateMode(o, v), o.ResetGateMode = el_dlchoice('ResetGateMode', v, {'after-multiplication', 'before-multiplication'}); end
    function o = set.StateActivationFunction(o, v), o.StateActivationFunction = el_dlchoice('StateActivationFunction', v, {'tanh', 'relu', 'softsign'}); end
    function o = set.GateActivationFunction(o, v), o.GateActivationFunction = el_dlchoice('GateActivationFunction', v, {'sigmoid', 'hard-sigmoid'}); end
  end
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = {'InputWeights', 'RecurrentWeights', 'Bias'}; s = {}; if ~o.HasStateInputs && ~o.HasStateOutputs, s = {'HiddenState'}; end, end
    function o = el_nninit(o, x)
      c = size(x{1}, finddim(x{1}, 'C')); if isempty(c), c = 1; end, h = o.NumHiddenUnits; if isempty(o.InputWeights), o.InputWeights = el_nnfill(o.InputWeightsInitializer, [3*h c], c, h); end
      if isempty(o.RecurrentWeights), r = cell(3, 1); for k = 1:3, r{k} = el_nnfill(o.RecurrentWeightsInitializer, [h h], h, h); end, o.RecurrentWeights = cat(1, r{:}); end
      if isempty(o.Bias), o.Bias = el_nnfill(o.BiasInitializer, [3*h 1], c, h); end, if isempty(o.HiddenState), o.HiddenState = zeros(h, 1, 'single'); end
    end
    function [y, s] = el_nnrun(o, x, p, s, training)
      % The rows of the weights are the reset gate, the update gate and the candidate.
      % The paper has the reset gate before the multiplication; the tests of RunMat give the other form.
      % Ref: Cho et al., Proc. 2014 Conf. Empir. Methods Nat. Lang. Process. (2014) 1724, Sec. 2.3. https://doi.org/10.3115/v1/D14-1179
      u = x{1}; f = dims(u); el_check(~any(f == 'S') && any(f == 'B' | f == 'T'), 'gruLayer', 'the data need the dimensions C, B and T'); z = [1 1 1]; for k = 1:3, d = find(f == subsref('CBT', substruct('()', {k}))); if ~isempty(d), z(k) = size(u, d); end, end
      n = o.NumHiddenUnits; r = 1:n; [W, R, b] = deal(p{:}); b = reshape(b, [], 1); el_check(size(W, 2) == z(1), 'gruLayer', sprintf('the weights of ''%s'' need %d channels and get %d', o.Name, size(W, 2), z(1)));
      % The state gets the class of the other values.
      a = reshape(W * reshape(stripdims(u), z(1), []) + b, [3*n z(2:3)]); if o.HasStateInputs, h = stripdims(x{2}); else, if ~isempty(s), h = s{1}; else, h = o.HiddenState; end, h = dlarray(cast(h, class(extractdata(a)))); end
      el_check(size(h, 1) == n && any(size(h, 2) == [1 z(2)]), 'gruLayer', 'the hidden state needs one row for each unit and one column for each observation'); if size(h, 2) ~= z(2), h = repmat(h, 1, z(2)); end
      seq = cell(1, z(3)); A = R(r, :); B = R(n + r, :); C = R(2*n + r, :);
      for t = 1:z(3)
        g = el_nngate(a(r, :, t) + A * h, o.GateActivationFunction); q = el_nngate(a(n + r, :, t) + B * h, o.GateActivationFunction);
        if strcmp(o.ResetGateMode, 'after-multiplication'), c = g .* (C * h); else, c = C * (g .* h); end, c = a(2*n + r, :, t) + c;
        switch o.StateActivationFunction, case 'tanh', c = tanh(c); case 'relu', c = relu(c); case 'softsign', c = c ./ (1 + abs(c)); end
        h = q .* h + (1 - q) .* c; seq{t} = h;
      end
      if strcmp(o.OutputMode, 'last') || ~any(f == 'T'), y = dlarray(h, 'CB'); else, if isempty(seq), y = dlarray(zeros([n z(2) 0])); else, y = cat(3, seq{:}); end, y = dlarray(y, 'CBT'); end
      y = {y}; if o.HasStateOutputs, y{2} = dlarray(h, 'CB'); end, if ~isempty(s), s = {extractdata(h)}; end
    end
  end
end
classdef LSTMLayer < nnet.cnn.layer.Layer
  properties, NumHiddenUnits = 1; OutputMode = 'sequence'; end
  methods
    function o = LSTMLayer(n, varargin), o.NumHiddenUnits = el_nncount(n, 'NumHiddenUnits'); o.Type = 'LSTM'; o = el_nnoptions(o, {'OutputMode'}, varargin); end
    function o = set.OutputMode(o, v), o.OutputMode = el_dlchoice('OutputMode', v, {'sequence', 'last'}); end
  end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), error('EigenKleid:dlnetwork:notSupported', 'Networks with a layer of type %s are not supported', o.Type); end, end
end
classdef BiLSTMLayer < nnet.cnn.layer.LSTMLayer
  methods, function o = BiLSTMLayer(varargin), o@nnet.cnn.layer.LSTMLayer(varargin{:}); o.Type = 'BiLSTM'; end, end
end
classdef ClassificationOutputLayer < nnet.cnn.layer.Layer
  properties, Classes = 'auto'; end
  methods, function o = ClassificationOutputLayer(varargin), o.Type = 'Classification Output'; o = el_nnoptions(o, {'Classes'}, varargin); end, end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), y = x; end, end
end
classdef RegressionOutputLayer < nnet.cnn.layer.Layer
  methods, function o = RegressionOutputLayer(varargin), o.Type = 'Regression Output'; o = el_nnoptions(o, {}, varargin); end, end
  methods (Hidden), function [y, s] = el_nnrun(o, x, p, s, training), y = x; end, end
end
)EL";

// The superclass of own layers (package nnet.layer): their methods predict and forward calculate the outputs.
static constexpr const char layerOwnClass[] = R"EL(
classdef (Abstract) Layer < nnet.cnn.layer.Layer
  methods (Hidden)
    function [p, s] = el_nnnames(o), p = el_propertieswith(o, 'Learnable'); s = el_propertieswith(o, 'State'); end
    function [y, s] = el_nnrun(o, x, p, s, training)
      [a, b] = el_nnnames(o); for k = 1:numel(a), o.(a{k}) = p{k}; end, for k = 1:numel(b), o.(b{k}) = s{k}; end
      y = cell(1, o.NumOutputs); s = cell(1, numel(b)); if training && ismethod(o, 'forward'), f = @forward; else, f = @predict; end, [y{:}, s{:}] = f(o, x{:}); s = cellfun(@el_dlparts, s, 'UniformOutput', false);
    end
  end
end
)EL";

// Graphs of layers. g.L is a cell of layers; a row of g.C is a connection: layer and output, then layer and input.
static constexpr const char layerGraphClass[] = R"EL(
classdef LayerGraph
  properties (Hidden), G = struct('L', {{}}, 'C', zeros(0, 4)); end
  properties (Dependent, SetAccess = private), Layers, LayerNames, Connections, end
  methods
    function o = LayerGraph(layers), if nargin > 0, o.G = el_nngraph(layers); end, end
    function l = get.Layers(o), l = el_nnlayers(o.G.L); end
    function n = get.LayerNames(o), n = el_nnlayernames(o.G); end
    function t = get.Connections(o), t = el_nnconnections(o.G); end
    function o = addLayers(o, layers), o.G = el_nnadd(o.G, layers); end
    function o = connectLayers(o, s, d), o.G = el_nnconnect(o.G, s, d); end
    function disp(o), fprintf('  LayerGraph with %d layers and %d connections\n\n', numel(o.G.L), size(o.G.C, 1)); end
  end
end
)EL";

// Options of the training. The defaults of the decay rates and of Epsilon are those of the papers of the methods.
static constexpr const char layerOptions[] = R"EL(
classdef (Abstract) TrainingOptions
  properties
    MaxEpochs = 30; MiniBatchSize = 128; InitialLearnRate = 0.001; LearnRateSchedule = 'none'; LearnRateDropPeriod = 10; LearnRateDropFactor = 0.1; L2Regularization = 0; GradientThreshold = Inf; GradientThresholdMethod = 'l2norm';
    Shuffle = 'once'; ValidationData = []; ValidationFrequency = 50; ValidationPatience = Inf; Verbose = true; VerboseFrequency = 50; Plots = 'none'; ExecutionEnvironment = 'auto';
  end
  properties (Abstract, SetAccess = protected), SolverName, end
  methods
    function o = set.MaxEpochs(o, v), o.MaxEpochs = el_nnpositive('MaxEpochs', v); end
    function o = set.MiniBatchSize(o, v), o.MiniBatchSize = el_nnpositive('MiniBatchSize', v); end
    function o = set.LearnRateDropPeriod(o, v), o.LearnRateDropPeriod = el_nnpositive('LearnRateDropPeriod', v); end
    function o = set.ValidationFrequency(o, v), o.ValidationFrequency = el_nnpositive('ValidationFrequency', v); end
    function o = set.VerboseFrequency(o, v), o.VerboseFrequency = el_nnpositive('VerboseFrequency', v); end
    function o = set.InitialLearnRate(o, v), o.InitialLearnRate = el_nnbetween('InitialLearnRate', v, 0, Inf); end
    function o = set.LearnRateDropFactor(o, v), o.LearnRateDropFactor = el_nnbetween('LearnRateDropFactor', v, 0, 1); end
    function o = set.L2Regularization(o, v), o.L2Regularization = el_nnbetween('L2Regularization', v, 0, Inf); end
    function o = set.GradientThreshold(o, v), o.GradientThreshold = el_nnbetween('GradientThreshold', v, 0, Inf); end
    function o = set.ValidationPatience(o, v), o.ValidationPatience = el_nnbetween('ValidationPatience', v, 1, Inf); end
    function o = set.LearnRateSchedule(o, v), o.LearnRateSchedule = el_dlchoice('LearnRateSchedule', v, {'none', 'piecewise'}); end
    function o = set.GradientThresholdMethod(o, v), o.GradientThresholdMethod = el_dlchoice('GradientThresholdMethod', v, {'l2norm', 'global-l2norm', 'absolute-value'}); end
    function o = set.Shuffle(o, v), o.Shuffle = el_dlchoice('Shuffle', v, {'once', 'never', 'every-epoch'}); end
    function o = set.Plots(o, v), o.Plots = el_dlchoice('Plots', v, {'none', 'training-progress'}); end
    function o = set.ExecutionEnvironment(o, v), o.ExecutionEnvironment = el_dlchoice('ExecutionEnvironment', v, {'auto', 'cpu'}); end
    function o = set.Verbose(o, v), el_check(isscalar(v) && (islogical(v) || isnumeric(v)), 'trainingOptions', 'Verbose must be true or false'); o.Verbose = logical(v); end
  end
  methods (Hidden)
    function o = el_nnset(o, args)
      f = setdiff(properties(o), {'SolverName'}); el_check(mod(numel(args), 2) == 0, 'trainingOptions', 'options must be pairs of names and values');
      for k = 1:2:numel(args)
        el_check(ischar(args{k}) || isstring(args{k}), 'trainingOptions', 'an option name must be text'); j = find(strcmpi(f, char(args{k}))); if isempty(j), error('EigenKleid:trainingOptions:badOption', 'Unknown option %s for %s', char(args{k}), o.SolverName); end, o.(f{j}) = args{k+1};
      end
    end
  end
end
classdef TrainingOptionsSGDM < nnet.cnn.TrainingOptions
  properties, Momentum = 0.9; end
  properties (SetAccess = protected), SolverName = 'sgdm'; end
  methods
    function o = TrainingOptionsSGDM(varargin), o.InitialLearnRate = 0.01; o = el_nnset(o, varargin); end
    function o = set.Momentum(o, v), o.Momentum = el_nnbetween('Momentum', v, 0, 1); end
  end
end
classdef TrainingOptionsADAM < nnet.cnn.TrainingOptions
  properties, GradientDecayFactor = 0.9; SquaredGradientDecayFactor = 0.999; Epsilon = 1e-8; end
  properties (SetAccess = protected), SolverName = 'adam'; end
  methods
    function o = TrainingOptionsADAM(varargin), o = el_nnset(o, varargin); end
    function o = set.GradientDecayFactor(o, v), o.GradientDecayFactor = el_nnbetween('GradientDecayFactor', v, 0, 1); end
    function o = set.SquaredGradientDecayFactor(o, v), o.SquaredGradientDecayFactor = el_nnbetween('SquaredGradientDecayFactor', v, 0, 1); end
    function o = set.Epsilon(o, v), o.Epsilon = el_nnbetween('Epsilon', v, 0, Inf); end
  end
end
classdef TrainingOptionsRMSProp < nnet.cnn.TrainingOptions
  properties, SquaredGradientDecayFactor = 0.9; Epsilon = 1e-8; end
  properties (SetAccess = protected), SolverName = 'rmsprop'; end
  methods
    function o = TrainingOptionsRMSProp(varargin), o = el_nnset(o, varargin); end
    function o = set.SquaredGradientDecayFactor(o, v), o.SquaredGradientDecayFactor = el_nnbetween('SquaredGradientDecayFactor', v, 0, 1); end
    function o = set.Epsilon(o, v), o.Epsilon = el_nnbetween('Epsilon', v, 0, Inf); end
  end
end
)EL";

static constexpr const char layerNetwork[] = R"EL(
classdef dlnetwork
  % P and S hold the learnable parameters and the state: rows of {number of the layer, name, value}. They are empty while
  % the network is not initialized, and the layers in G have the values then.
  properties (Hidden), G = struct('L', {{}}, 'C', zeros(0, 4)); P = cell(0, 3); S = cell(0, 3); In = zeros(0, 2); Out = zeros(0, 2); end
  properties (SetAccess = private), Initialized = false; end
  properties (Dependent, SetAccess = private), Layers, LayerNames, Connections, InputNames, end
  properties (Dependent), Learnables, State, OutputNames, end
  methods
    function net = dlnetwork(layers, varargin)
      if nargin == 0, return; end, k = find(cellfun(@(v) ischar(v) || isstring(v), varargin), 1); if isempty(k), k = numel(varargin) + 1; end
      o = el_dloptions('dlnetwork', struct('Initialize', true, 'OutputNames', ''), el_nnlist(varargin(k:end))); net.G = el_nngraph(layers); net = el_nnports(net);
      for j = 1:numel(net.G.L), el_check(~isa(net.G.L{j}, 'nnet.cnn.layer.ClassificationOutputLayer') || ~isempty(net.G.C), 'dlnetwork', 'an output layer needs other layers'); end
      if ~isempty(o.OutputNames), net.OutputNames = o.OutputNames; end, if o.Initialize, net = initialize(net, varargin{1:k-1}); end
    end
    function l = get.Layers(net), l = el_nnlayers(el_nnstored(net)); end
    function n = get.LayerNames(net), n = el_nnlayernames(net.G); end
    function t = get.Connections(net), t = el_nnconnections(net.G); end
    function n = get.InputNames(net), n = el_nnportnames(net.G, net.In, 'In'); end
    function n = get.OutputNames(net), n = el_nnportnames(net.G, net.Out, 'Out'); end
    function net = set.OutputNames(net, n), net.Out = el_nnfindports(net.G, n, 'Out'); end
    function t = get.Learnables(net), t = el_nntable(net, net.P, 1); end
    function net = set.Learnables(net, t), el_check(net.Initialized, 'dlnetwork', 'the network is not initialized'); net.P = el_nnfromtable(net.G, net.P, t, 'Learnables'); end
    function t = get.State(net), t = el_nntable(net, net.S, 2); end
    function net = set.State(net, t), el_check(net.Initialized, 'dlnetwork', 'the network is not initialized'); net.S = el_nnfromtable(net.G, net.S, t, 'State'); end
    function net = addLayers(net, layers), net = el_nnopen(net); net.G = el_nnadd(net.G, layers); net = el_nnports(net); end
    function net = connectLayers(net, s, d), net = el_nnopen(net); net.G = el_nnconnect(net.G, s, d); net = el_nnports(net); end
    function net = initialize(net, varargin)
      % The empty parameters get their sizes from a run with zeros or with the example data.
      if net.Initialized, return; end, x = varargin; g = net.G;
      if isempty(x)
        t = 1; for k = 1:numel(g.L), l = g.L{k}; if isa(l, 'nnet.cnn.layer.Convolution1DLayer'), t = (t + (l.FilterSize - 1) * l.DilationFactor) * l.Stride; end, end
        for j = 1:size(net.In, 1)
          l = g.L{net.In(j, 1)}; if ~isa(l, 'nnet.cnn.layer.InputLayer'), n = el_nnportnames(g, net.In(j, :), 'In'); error('EigenKleid:dlnetwork:notConnected', 'The input ''%s'' is not connected, and it needs example data', n{1}); end
          [n, f] = el_nnsize(l); free = isnan(n); n(free) = 1; if ~isempty(f), n(free & f == 'T') = t; end, x{j} = dlarray(zeros([n 1 1], 'single'), f);
        end
      end
      [~, ~, net.G.L] = el_nnexecute(net, x, false, true, net.Out); net.P = cell(0, 3); net.S = net.P;
      for k = 1:numel(net.G.L)
        l = net.G.L{k}; [p, s] = el_nnnames(l); for j = 1:numel(p), v = l.(p{j}); if ~isa(v, 'dlarray'), v = dlarray(v); end, net.P(end+1, :) = {k, p{j}, v}; end, for j = 1:numel(s), net.S(end+1, :) = {k, s{j}, el_dlparts(l.(s{j}))}; end
      end
      net.Initialized = true;
    end
    function varargout = forward(net, varargin), [varargout{1:max(nargout, 1)}] = el_nnevaluate(net, varargin, true, max(nargout, 1)); end
    function varargout = predict(net, varargin), [varargout{1:max(nargout, 1)}] = el_nnevaluate(net, varargin, false, max(nargout, 1)); end
    function disp(net)
      fprintf('  dlnetwork with %d layers\n\n    Initialized: %d\n     InputNames: {%s}\n    OutputNames: {%s}\n\n', numel(net.G.L), net.Initialized, strjoin(strcat('''', net.InputNames, ''''), ' '), strjoin(strcat('''', net.OutputNames, ''''), ' '));
    end
  end
  methods (Hidden)
    function l = el_dlleaves(net), l = net.P(:, 3)'; end
    function [net, l] = el_dlfill(net, l), n = size(net.P, 1); net.P(:, 3) = reshape(l(1:n), [], 1); l(1:n) = []; end
    function l = el_nnstored(net)
      l = net.G.L; for t = {net.P, net.S}, for j = 1:size(t{1}, 1), [k, n, v] = t{1}{j, :}; l{k}.(n) = el_dlparts(v); end, end
    end
    function net = el_nnopen(net), net.G.L = el_nnstored(net); net.P = cell(0, 3); net.S = net.P; net.Initialized = false; end
    function net = el_nnports(net), [net.In, net.Out] = el_nnfree(net.G); end
    function varargout = el_nnevaluate(net, args, training, n)
      el_check(net.Initialized, 'dlnetwork', 'the network is not initialized; call initialize'); q = net.Out; k = find(cellfun(@(v) ischar(v) || isstring(v), args), 1);
      if ~isempty(k), o = el_dloptions('dlnetwork', struct('Outputs', ''), el_nnlist(args(k:end))); if ~isempty(o.Outputs), q = el_nnfindports(net.G, o.Outputs, 'Out'); end, args = args(1:k-1); end
      [y, s] = el_nnexecute(net, args, training, false, q); m = numel(y); el_check(n <= m + 1, 'dlnetwork', sprintf('there are %d outputs and the state', m)); if n > m, t = net; t.S = s; y{m+1} = t.State; end, varargout = y(1:n);
    end
    function [y, s, L] = el_nnexecute(net, x, training, init, q)
      g = net.G; L = g.L; s = net.S; el_check(numel(x) == size(net.In, 1), 'dlnetwork', sprintf('the network has %d inputs', size(net.In, 1))); el_check(~isempty(L), 'dlnetwork', 'the network has no layers');
      v = cell(numel(L), 1); u = cell(numel(L), 1); numeric = ~any(cellfun(@(a) isa(a, 'dlarray'), x)); bare = ~init && all(cellfun(@(a) ~isa(a, 'dlarray') || isempty(dims(a)), x));
      for k = 1:numel(L), u{k} = cell(1, L{k}.NumInputs); end
      for j = 1:numel(x)
        l = L{net.In(j, 1)}; if isa(l, 'nnet.cnn.layer.InputLayer'), u{net.In(j, 1)} = {el_nnlabelled(l, x{j})}; else, el_check(isa(x{j}, 'dlarray') && ~isempty(dims(x{j})), 'dlnetwork', 'data for an input without an input layer need labels'); u{net.In(j, 1)}{net.In(j, 2)} = x{j}; end
      end
      P = [net.P{:, 1}]; S = [s{:, 1}];
      for k = el_nnorder(g)
        for c = g.C(g.C(:, 3) == k, :)', u{k}{c(4)} = v{c(1)}{c(2)}; end, l = L{k};
        if init, l = el_nninit(l, u{k}); L{k} = l; [a, b] = el_nnnames(l); p = cellfun(@(n) el_nnasdl(l.(n)), a, 'UniformOutput', false); r = cellfun(@(n) el_dlparts(l.(n)), b, 'UniformOutput', false); else, p = net.P(P == k, 3)'; r = s(S == k, 3)'; end
        [v{k}, w] = el_nnrun(l, u{k}, p, r, training); if ~init && any(S == k), s(S == k, 3) = reshape(w, [], 1); end
      end
      y = cell(1, size(q, 1));
      for j = 1:numel(y)
        y{j} = v{q(j, 1)}{q(j, 2)}; if bare, if strcmp(dims(y{j}), 'CB'), y{j} = stripdims(y{j}).'; else, y{j} = stripdims(y{j}); end, end, if numeric, y{j} = extractdata(y{j}); end
      end
    end
  end
end
)EL";

static constexpr const char layerFunctions[] = R"EL(
% Values of options.
function v = el_nntext(name, v), el_check(ischar(v) && (isrow(v) || isempty(v)) || isstring(v) && isscalar(v), 'dlnetwork', [name ' must be text']); v = char(v); if isempty(v), v = ''; end, end
function n = el_nncount(v, name)
  el_check(isnumeric(v) && isreal(v) && isscalar(v) && isfinite(v) && v >= 1 && v == fix(v), 'dlnetwork', [name ' must be a positive integer']); n = double(v);
  el_check(n < 2^64 && cast(n, class(v)) == v, 'dlnetwork', [name ' is not exact as a double']);
end
function v = el_nnpositive(name, v), el_check(isnumeric(v) && isreal(v) && isscalar(v) && v >= 1 && v == fix(v) && v < Inf, 'trainingOptions', [name ' must be a positive integer']); end
function v = el_nnbetween(name, v, a, b), el_check(isnumeric(v) && isreal(v) && isscalar(v) && v >= a && v <= b, 'trainingOptions', [name ' is out of its range']); v = double(v); end
function v = el_nnpair(v, name), el_check(isnumeric(v) && any(numel(v) == [1 2]), 'dlnetwork', [name ' must have one or two elements']); v = [el_nncount(v(1), name) el_nncount(v(end), name)]; end
function v = el_nnnone(v), el_check((ischar(v) || isstring(v)) && strcmpi(v, 'none'), 'dlnetwork', 'only the Normalization none is supported'); v = 'none'; end
function o = el_nnlist(o), for k = 2:2:numel(o), if isstring(o{k}), o{k} = cellstr(o{k}); end, end, end
% The value of the option name, and the other options.
function [v, args] = el_nntake(name, v, args), for k = numel(args) - 1:-2:1, if strcmpi(args{k}, name), v = args{k+1}; args(k:k+1) = []; return; end, end, end
% Padding of images: top, bottom, left and right.
function [mode, n] = el_nnpadding(v)
  mode = 'manual'; n = [0 0 0 0]; if ischar(v) || isstring(v), mode = el_dlchoice('Padding', v, {'same'}); return; end
  el_check(isnumeric(v) && all(v(:) >= 0 & v(:) == fix(v(:))) && any(numel(v) == [1 2 4]), 'dlnetwork', 'Padding must be same, or 1, 2 or 4 sizes'); v = double(v);
  switch numel(v), case 1, n(:) = v; case 2, n = v([1 1 2 2]); otherwise, n = reshape(v, 1, 4); end, n = reshape(n, 1, 4);
end
% With the mode same, the output has ceil(n / stride) elements, and an odd one of the added cells goes after the data.
function p = el_nnsame(mode, p, n, k, stride, dilation), if strcmp(mode, 'same'), t = max((ceil(n ./ stride) - 1) .* stride + (k - 1) .* dilation + 1 - n, 0); a = floor(t / 2); b = t - a; p = [a(1) b(1) a(2) b(2)]; end, end
% The windows of k cells over the first two dimensions, which have the sizes n: an array [prod(k) prod(m) rest], with v outside the data.
function [g, m] = el_nnwindows(x, n, k, stride, dilation, p, v)
  m = floor((n + p([1 3]) + p([2 4]) - (k - 1) .* dilation - 1) ./ stride) + 1; el_check(all(m >= 1), 'dlnetwork', 'the filter is larger than the data'); N = prod(n); r = numel(x) / max(N, 1);
  i = reshape((0:k(1)-1)' * dilation(1) + (0:m(1)-1) * stride(1) + 1 - p(1), [k(1) 1 m(1)]); j = reshape((0:k(2)-1)' * dilation(2) + (0:m(2)-1) * stride(2) + 1 - p(3), [1 k(2) 1 m(2)]);
  q = i + (j - 1) * n(1); out = (i < 1 | i > n(1)) | (j < 1 | j > n(2)); x = reshape(x, N, r); if any(out(:)), q(out) = N + 1; x = [x; repmat(cast(v, class(extractdata(x))), 1, r)]; end
  g = reshape(x(q(:), :), [prod(k) prod(m) r]);
end
% The sum of the windows g of c channels with each filter: an array [places filters rest], from filters in the last dimension of W.
function y = el_nnconvolve(g, c, W, o)
  k = size(g, 1); m = size(g, 2); r = size(g, 3) / c; w = size(W, ndims(W)); if numel(o.FilterSize) == 2, z = [o.FilterSize size(W, 3)]; w = size(W, 4); else, z = [o.FilterSize size(W, 2)]; w = size(W, 3); end
  el_check(z(end) == c && size(W, 1) == z(1), 'dlnetwork', sprintf('the weights of ''%s'' need %d channels and get %d', o.Name, z(end), c)); g = reshape(permute(reshape(g, [k m c r]), [1 3 2 4]), k * c, m * r);
  y = reshape(permute(reshape(reshape(W, k * c, w).' * g, [w m r]), [2 1 3]), [m w r]);
end
% The number of features n, the sizes k of the other dimensions and their labels f.
function [n, k, f] = el_nnfeatures(x), f = dims(x); z = size(x, 1:numel(f)); c = f == 'S' | f == 'C'; el_check(any(c), 'dlnetwork', 'the data need the dimension C'); n = prod(z(c)); k = z(~c); f = f(~c); end
% One value for each channel, in the dimension C of data with the labels f.
function v = el_nnchannel(v, f), z = ones(1, max(numel(f), 2)); z(f == 'C') = numel(v); if isa(v, 'dlarray'), v = stripdims(v); end, v = reshape(v, z); end
function [o, z] = el_nnscales(o, x), f = dims(x); el_check(any(f == 'C'), 'dlnetwork', 'the data need the dimension C'); c = size(x, find(f == 'C')); z = [c 1]; if any(f == 'S'), z = ones(1, find(f == 'C')); z(end) = c; if isscalar(z), z = [z 1]; end, end, if isempty(o.Offset), o.Offset = el_nnfill(o.OffsetInitializer, z, c, c); end, if isempty(o.Scale), o.Scale = el_nnfill(o.ScaleInitializer, z, c, c); end, end
function [W, b] = el_nnfilters(o, w, z), W = o.Weights; b = o.Bias; if isempty(W), k = prod(w(1:end-2)); W = el_nnfill(o.WeightsInitializer, w, k * w(end-1), k * w(end)); end, if isempty(b), b = el_nnfill(o.BiasInitializer, z, 1, 1); end, end
% New parameters of the size z for layers with nin inputs and nout outputs.
function w = el_nnfill(kind, z, nin, nout)
  if isa(kind, 'function_handle'), w = single(kind(z)); el_check(isequal(size(zeros(z)), size(w)), 'dlnetwork', 'the function for the parameters gives a wrong size'); return; end
  switch lower(kind)
    % Ref: Glorot & Bengio, Proc. 13th Int. Conf. Artif. Intell. Stat. 9 (2010) 249, Eq. 16.
    case 'glorot', w = single((2 * rand(z) - 1) * sqrt(6 / (nin + nout)));
    % Ref: He et al., Proc. IEEE Int. Conf. Comput. Vis. (2015) 1026, Eq. 10. https://doi.org/10.1109/ICCV.2015.123
    case 'he', w = single(randn(z) * sqrt(2 / nin));
    % Ref: Saxe et al., arXiv 1312.6120 (2013), Sec. 3. https://doi.org/10.48550/arXiv.1312.6120
    case 'orthogonal', [q, r] = qr(randn(z), 0); d = sign(diag(r)); d(d == 0) = 1; w = single(q .* d.');
    case 'zeros', w = zeros(z, 'single');
    case 'ones', w = ones(z, 'single');
    otherwise, error('EigenKleid:dlnetwork:badOption', 'Unknown initializer %s', kind);
  end
end
function r = el_nngate(x, kind), if strcmp(kind, 'sigmoid'), r = 1 ./ (1 + exp(-x)); else, r = min(max(0.2 * x + 0.5, 0), 1); end, end
function v = el_nnasdl(v), if ~isa(v, 'dlarray'), v = dlarray(v); end, end

% Data with the labels of the input layer l, which must fit to its size.
function x = el_nnlabelled(l, x)
  [n, f] = el_nnsize(l); if ~isa(x, 'dlarray'), el_check(isnumeric(x) || islogical(x), 'dlnetwork', 'the data must be numeric'); if ~isfloat(x), x = double(x); end, x = dlarray(x); end
  d = dims(x); if isempty(d) && ~isempty(f), x = dlarray(x, f); d = dims(x); end
  if isempty(f), ok = isequal(size(x, 1:max(ndims(x), numel(n))), [n ones(1, ndims(x) - numel(n))]) || any(isnan(n)) && ndims(x) <= max(numel(n), 2);
  else
    % Dimensions of any size can be missing in the data.
    [~, p] = ismember(f, 'SCBTU'); [~, p] = sort(p); n = n(p); f = f(p); z = size(x, 1:numel(d)); ok = all(ismember(d, f)); need = ~isnan(n); ok = ok && isequal(d(ismember(d, unique(f(need)))), f(need & ismember(f, d))) && all(ismember(f(need), d)); if ok, ok = sum(d == 'S') == sum(f == 'S') && all(z(ismember(d, unique(f(need)))) == n(need)); end
  end
  if ~ok, error('EigenKleid:dlnetwork:inputSize', 'The data of the size %s do not fit to the input layer ''%s''', mat2str(size(x)), l.Name); end
end

% ---- graphs ----
function c = el_nncells(l), if iscell(l), c = reshape(l, 1, []); el_check(all(cellfun(@(a) isa(a, 'nnet.cnn.layer.Layer') && isscalar(a), c)), 'layerGraph', 'the layers must be layer objects'); else, el_check(isa(l, 'nnet.cnn.layer.Layer') || isempty(l), 'layerGraph', 'the layers must be layer objects'); c = cell(1, numel(l)); for k = 1:numel(l), c{k} = l(k); end, end, end
function g = el_nngraph(l), if isa(l, 'nnet.cnn.LayerGraph'), g = l.G; elseif isa(l, 'dlnetwork'), g = l.G; g.L = el_nnstored(l); else, g = el_nnadd(struct('L', {{}}, 'C', zeros(0, 4)), l); end, end
function l = el_nnlayers(c), if isempty(c), l = nnet.cnn.layer.Layer.empty(0, 1); else, l = reshape([c{:}], [], 1); end, end
function n = el_nnlayernames(g), n = strings(numel(g.L), 1); for k = 1:numel(n), n(k) = g.L{k}.Name; end, end
% New layers, each one connected to the one before it. A layer without a name gets one from its class.
function g = el_nnadd(g, l)
  l = el_nncells(l); n = numel(g.L); m = numel(l); used = cellfun(@(a) a.Name, [g.L l], 'UniformOutput', false); s = used(~cellfun(@isempty, used)); el_check(numel(unique(s)) == numel(s), 'layerGraph', 'the names of the layers must be unique');
  for k = 1:m
    if isempty(l{k}.Name), b = lower(regexprep(class(l{k}), '.*\.|(Output)?Layer$', '')); if isempty(b), b = 'layer'; end, t = b; j = 1; while any(strcmp(used, t)), t = sprintf('%s_%d', b, j); j = j + 1; end, l{k}.Name = t; used{n + k} = t; end
    if k > 1, el_check(l{k-1}.NumOutputs > 0 && l{k}.NumInputs > 0, 'layerGraph', sprintf('''%s'' cannot follow ''%s''', l{k}.Name, l{k-1}.Name)); g.C(end+1, :) = [n + k - 1, 1, n + k, 1]; end
  end
  g.L = [g.L l];
end
function g = el_nnconnect(g, s, d)
  s = el_nnfindports(g, s, 'Out'); d = el_nnfindports(g, d, 'In'); c = g.C;
  if any(c(:, 3) == d(1) & c(:, 4) == d(2)), n = el_nnportnames(g, d, 'In'); error('EigenKleid:layerGraph:connected', 'The input ''%s'' is already connected', n{1}); end, g.C(end+1, :) = [s d]; el_nnorder(g);
end
% Ports as text, layer or layer/port, and as rows [layer port].
function n = el_nnportnames(g, p, way)
  n = cell(1, size(p, 1)); for j = 1:numel(n), l = g.L{p(j, 1)}; t = l.([way 'putNames']); n{j} = l.Name; if numel(t) > 1, n{j} = [n{j} '/' t{p(j, 2)}]; end, end
end
function p = el_nnfindports(g, n, way)
  n = cellstr(n); p = zeros(numel(n), 2); names = cellstr(el_nnlayernames(g));
  for j = 1:numel(n)
    k = find(strcmp(names, n{j})); i = 1; if isempty(k), at = find(n{j} == '/', 1, 'last'); if ~isempty(at), k = find(strcmp(names, n{j}(1:at-1))); if ~isempty(k), i = find(strcmp(g.L{k}.([way 'putNames']), n{j}(at+1:end))); end, end, end
    if isempty(k) || isempty(i) || isempty(g.L{k}.([way 'putNames'])), error('EigenKleid:layerGraph:noSuchLayer', 'There is no %sput ''%s''', lower(way), n{j}); end, p(j, :) = [k i];
  end
end
function t = el_nnconnections(g), n = size(g.C, 1); Source = strings(n, 1); Destination = Source; if n > 0, Source(:) = string(el_nnportnames(g, g.C(:, 1:2), 'Out')); Destination(:) = string(el_nnportnames(g, g.C(:, 3:4), 'In')); end, t = table(Source, Destination); end
% The inputs and outputs that have no connection. Input layers have one input, for the data.
function [a, b] = el_nnfree(g)
  a = zeros(0, 2); b = a; for k = 1:numel(g.L)
    l = g.L{k}; if isa(l, 'nnet.cnn.layer.InputLayer'), a(end+1, :) = [k 1]; else, for j = 1:l.NumInputs, if ~any(g.C(:, 3) == k & g.C(:, 4) == j), a(end+1, :) = [k j]; end, end, end
    for j = 1:l.NumOutputs, if ~any(g.C(:, 1) == k & g.C(:, 2) == j), b(end+1, :) = [k j]; end, end
  end
end
% An order in which each layer comes after the layers that it needs.
function r = el_nnorder(g)
  n = numel(g.L); r = zeros(1, 0); done = false(1, n);
  while numel(r) < n
    k = 1; while k <= n && (done(k) || ~all(done(g.C(g.C(:, 3) == k, 1)))), k = k + 1; end, if k > n, error('EigenKleid:layerGraph:cycle', 'The connections of the layers have a cycle'); end, r(end+1) = k; done(k) = true;
  end
end
% Parameters or state as a table. The columns of a network that is not initialized come from its layers.
function t = el_nntable(net, p, which)
  g = net.G; if ~net.Initialized, for k = 1:numel(g.L), [a, b] = el_nnnames(g.L{k}); if which == 2, a = b; end, for j = 1:numel(a), p(end+1, :) = {k, a{j}, g.L{k}.(a{j})}; end, end, end
  n = size(p, 1); Layer = strings(n, 1); Parameter = Layer; Value = cell(n, 1); for j = 1:n, Layer(j) = g.L{p{j, 1}}.Name; Parameter(j) = p{j, 2}; Value{j} = el_nnasdl(p{j, 3}); end, t = table(Layer, Parameter, Value);
end
function p = el_nnfromtable(g, p, t, what)
  el_check(istable(t) && height(t) == size(p, 1), 'dlnetwork', [what ' must be a table with a row for each parameter']);
  for j = 1:size(p, 1)
    k = find(string(t.Layer) == g.L{p{j, 1}}.Name & string(t.Parameter) == p{j, 2}); el_check(isscalar(k), 'dlnetwork', sprintf('%s must have one row for %s of ''%s''', what, p{j, 2}, g.L{p{j, 1}}.Name)); v = t.Value{k}; w = p{j, 3};
    el_check(isequal(size(v), size(w)) || strcmp(what, 'State') && size(v, 1) == size(w, 1), 'dlnetwork', sprintf('%s of ''%s'' has another size', p{j, 2}, g.L{p{j, 1}}.Name)); if strcmp(what, 'State'), v = el_dlparts(v); else, v = el_nnasdl(v); end, p{j, 3} = v;
  end
end

% ---- functions that make layers, graphs and options ----
function l = inputLayer(varargin), l = nnet.cnn.layer.InputLayer(varargin{:}); end
function l = featureInputLayer(varargin), l = nnet.cnn.layer.FeatureInputLayer(varargin{:}); end
function l = sequenceInputLayer(varargin), l = nnet.cnn.layer.SequenceInputLayer(varargin{:}); end
function l = imageInputLayer(varargin), l = nnet.cnn.layer.ImageInputLayer(varargin{:}); end
function l = fullyConnectedLayer(varargin), l = nnet.cnn.layer.FullyConnectedLayer(varargin{:}); end
function l = convolution2dLayer(varargin), l = nnet.cnn.layer.Convolution2DLayer(varargin{:}); end
function l = convolution1dLayer(varargin), l = nnet.cnn.layer.Convolution1DLayer(varargin{:}); end
function l = batchNormalizationLayer(varargin), l = nnet.cnn.layer.BatchNormalizationLayer(varargin{:}); end
function l = layerNormalizationLayer(varargin), l = nnet.cnn.layer.LayerNormalizationLayer(varargin{:}); end
function l = reluLayer(varargin), l = nnet.cnn.layer.ReLULayer(varargin{:}); end
function l = eluLayer(varargin), l = nnet.cnn.layer.ELULayer(varargin{:}); end
function l = softmaxLayer(varargin), l = nnet.cnn.layer.SoftmaxLayer(varargin{:}); end
function l = dropoutLayer(varargin), l = nnet.cnn.layer.DropoutLayer(varargin{:}); end
function l = maxPooling2dLayer(varargin), l = nnet.cnn.layer.MaxPooling2DLayer(varargin{:}); end
function l = globalAveragePooling1dLayer(varargin), l = nnet.cnn.layer.GlobalAveragePooling1DLayer(varargin{:}); end
function l = flattenLayer(varargin), l = nnet.cnn.layer.FlattenLayer(varargin{:}); end
function l = additionLayer(varargin), l = nnet.cnn.layer.AdditionLayer(varargin{:}); end
function l = gruLayer(varargin), l = nnet.cnn.layer.GRULayer(varargin{:}); end
function l = lstmLayer(varargin), l = nnet.cnn.layer.LSTMLayer(varargin{:}); end
function l = bilstmLayer(varargin), l = nnet.cnn.layer.BiLSTMLayer(varargin{:}); end
function l = classificationLayer(varargin), l = nnet.cnn.layer.ClassificationOutputLayer(varargin{:}); end
function l = regressionLayer(varargin), l = nnet.cnn.layer.RegressionOutputLayer(varargin{:}); end
function g = layerGraph(varargin), g = nnet.cnn.LayerGraph(varargin{:}); end
function o = trainingOptions(solver, varargin)
  switch el_dlchoice('solver', solver, {'sgdm', 'adam', 'rmsprop'}), case 'sgdm', o = nnet.cnn.TrainingOptionsSGDM(varargin{:}); case 'adam', o = nnet.cnn.TrainingOptionsADAM(varargin{:}); otherwise, o = nnet.cnn.TrainingOptionsRMSProp(varargin{:}); end
end
function r = analyzeNetwork(net), g = el_nngraph(net); r = struct('NumLayers', numel(g.L), 'LayerNames', el_nnlayernames(g), 'Connections', el_nnconnections(g), 'Diagnostics', 'Description of the layers without a check of their sizes'); end
)EL";

// Training: the steps of the optimizers, trainNetwork and trainnet.
static constexpr const char layerTraining[] = R"EL(
classdef DAGNetwork
  properties (Hidden), Net = []; end
  properties (Dependent, SetAccess = private), Layers, Connections, InputNames, OutputNames, end
  methods
    function o = DAGNetwork(net), if nargin > 0, o.Net = net; end, end
    function l = get.Layers(o), l = o.Net.Layers; end
    function t = get.Connections(o), t = o.Net.Connections; end
    function n = get.InputNames(o), n = o.Net.InputNames; end
    function n = get.OutputNames(o), n = o.Net.OutputNames; end
    function y = predict(o, x, varargin)
      a = el_dloptions('predict', struct('MiniBatchSize', 128, 'ExecutionEnvironment', 'auto'), varargin); el_dlchoice('ExecutionEnvironment', a.ExecutionEnvironment, {'auto', 'cpu'});
      [d, n] = el_nnobservations(o.Net, x); m = el_nncount(a.MiniBatchSize, 'MiniBatchSize'); y = {}; f = '';
      for k = 1:m:max(n, 1), v = predict(o.Net, el_nninputs(o.Net, el_nnbatch(x, d, k:min(k + m - 1, n)))); f = dims(v); y{end+1} = v; end, b = find(f == 'B'); y = extractdata(cat(b, y{:})); if strcmp(f, 'CB'), y = y.'; end
    end
    function [c, y] = classify(o, x, varargin), l = o.Net.G.L{o.Net.Out(1, 1)}; el_check(isa(l, 'nnet.cnn.layer.ClassificationOutputLayer'), 'classify', 'the network needs a classification layer at its end'); y = predict(o, x, varargin{:}); [~, k] = max(y, [], 2); n = categories(l.Classes); c = categorical(k, 1:numel(n), n); end
    function disp(o), fprintf('  %s with %d layers\n\n', regexprep(class(o), '.*\.', ''), numel(o.Net.G.L)); end
  end
end
classdef SeriesNetwork < nnet.cnn.DAGNetwork
  methods, function o = SeriesNetwork(varargin), o@nnet.cnn.DAGNetwork(varargin{:}); end, end
end
)EL";

static constexpr const char layerTrainingFunctions[] = R"EL(
function [p, m, v] = adamupdate(p, g, m, v, t, rate, b1, b2, e)
  % Ref: Kingma & Ba, arXiv 1412.6980 (2014), Alg. 1. https://doi.org/10.48550/arXiv.1412.6980
  if nargin < 6 || isempty(rate), rate = 0.001; end, if nargin < 7 || isempty(b1), b1 = 0.9; end, if nargin < 8 || isempty(b2), b2 = 0.999; end, if nargin < 9 || isempty(e), e = 1e-8; end
  el_check(isnumeric(t) && isscalar(t) && t >= 1 && t == fix(t), 'adamupdate', 'the iteration must be a positive integer'); [p, m, v] = el_nnupdate('adamupdate', @(p, g, m, v) el_nnadam(p, g, m, v, t, rate, b1, b2, e), p, g, m, v);
end
function [p, m, v] = el_nnadam(p, g, m, v, t, rate, b1, b2, e), m = b1 * m + (1 - b1) * g; v = b2 * v + (1 - b2) * g.^2; p = p - rate * (m / (1 - b1^t)) ./ (sqrt(v / (1 - b2^t)) + e); end
function [p, v] = sgdmupdate(p, g, v, rate, momentum)
  % Ref: Polyak, USSR Comput. Math. Math. Phys. 4 (1964) 1. https://doi.org/10.1016/0041-5553(64)90137-5
  if nargin < 4 || isempty(rate), rate = 0.01; end, if nargin < 5 || isempty(momentum), momentum = 0.9; end, [p, v] = el_nnupdate('sgdmupdate', @(p, g, v) el_nnsgdm(p, g, v, rate, momentum), p, g, v);
end
function [p, v] = el_nnsgdm(p, g, v, rate, momentum), v = momentum * v - rate * g; p = p + v; end
function [p, v] = rmspropupdate(p, g, v, rate, b, e)
  % Ref: Tieleman & Hinton, Neural Networks for Machine Learning (lecture notes, 2012), Lecture 6.5.
  if nargin < 4 || isempty(rate), rate = 0.001; end, if nargin < 5 || isempty(b), b = 0.9; end, if nargin < 6 || isempty(e), e = 1e-8; end, [p, v] = el_nnupdate('rmspropupdate', @(p, g, v) el_nnrmsprop(p, g, v, rate, b, e), p, g, v);
end
function [p, v] = el_nnrmsprop(p, g, v, rate, b, e), v = b * v + (1 - b) * g.^2; p = p - rate * g ./ (sqrt(v) + e); end
function varargout = dlupdate(f, p, varargin), if ischar(f) || isstring(f), f = str2func(char(f)); end, varargout = cell(1, max(nargout, 1)); [varargout{:}] = el_nnupdate('dlupdate', f, p, varargin{:}); end
% Applies f to the arrays of p and those at the same places of the other arguments; an argument [] stands for zeros.
function varargout = el_nnupdate(name, f, p, varargin)
  n = max(nargout, 1); varargout = cell(1, n); a = varargin; same = 'the parameters and the other arguments must have the same structure';
  if isa(p, 'dlnetwork'), for k = 1:numel(a), if isa(a{k}, 'dlnetwork'), a{k} = a{k}.Learnables; end, end, [varargout{:}] = el_nnupdate(name, f, p.Learnables, a{:}); p.Learnables = varargout{1}; varargout{1} = p; return; end
  none = cellfun(@(x) isnumeric(x) && ~isa(x, 'dlarray') && isequal(size(x), [0 0]), a);
  if istable(p)
    for k = find(~none), el_check(istable(a{k}) && isequal(a{k}.Layer, p.Layer) && isequal(a{k}.Parameter, p.Parameter), name, same); a{k} = a{k}.Value; end, [varargout{:}] = el_nnupdate(name, f, p.Value, a{:}); for k = 1:n, q = p; q.Value = varargout{k}; varargout{k} = q; end
  elseif isstruct(p)
    c = fieldnames(p); for k = find(~none), el_check(isstruct(a{k}) && isequal(sort(fieldnames(a{k})), sort(c)) && isequal(size(a{k}), size(p)), name, same); a{k} = struct2cell(orderfields(a{k}, p)); end, [varargout{:}] = el_nnupdate(name, f, struct2cell(p), a{:}); for k = 1:n, varargout{k} = cell2struct(varargout{k}, c, 1); end
  elseif iscell(p)
    for k = 1:n, varargout{k} = p; end, for k = find(~none), el_check(iscell(a{k}) && isequal(size(a{k}), size(p)), name, same); end
    for j = 1:numel(p), b = cell(size(a)); for k = find(~none), b{k} = a{k}{j}; end, r = cell(1, n); [r{:}] = el_nnupdate(name, f, p{j}, b{:}); for k = 1:n, varargout{k}{j} = r{k}; end, end
  else
    el_check(isnumeric(p), name, 'the parameters must be numeric'); x = el_dlparts(p); for k = 1:numel(a), if none(k) && ~isempty(x), a{k} = zeros(size(x), 'like', x); else, el_check(isnumeric(a{k}) && isequal(size(a{k}), size(x)), name, same); a{k} = el_dlparts(a{k}); end, end
    [varargout{:}] = f(x, a{:}); if isa(p, 'dlarray'), t = dims(p); for k = 1:n, varargout{k} = dlarray(varargout{k}, t); end, end
  end
end

% The dimension d of the observations of numeric data x for the network, their number n, and observations k as a labelled batch.
function [d, n] = el_nnobservations(net, x)
  el_check(size(net.In, 1) == 1 && isa(net.G.L{net.In(1, 1)}, 'nnet.cnn.layer.InputLayer'), 'trainnet', 'the network needs one input layer'); el_check((isnumeric(x) || islogical(x)) && ~isa(x, 'dlarray'), 'trainnet', 'the data must be a numeric array'); [~, f] = el_nnsize(net.G.L{net.In(1, 1)}); d = find(f == 'B'); el_check(isscalar(d), 'trainnet', 'the input format needs the dimension B'); n = size(x, d);
end
function x = el_nnbatch(x, d, k), i = repmat({':'}, 1, max(ndims(x), d)); i{d} = k; x = x(i{:}); end
function x = el_nninputs(net, x), x = el_nnlabelled(net.G.L{net.In(1, 1)}, x); end
function [l, g, s, y] = el_nnstep(net, x, t, loss), [y, s] = forward(net, x); l = loss(y, t); g = dlgradient(l, net.Learnables); end

function [net, info] = trainNetwork(x, y, layers, varargin)
  el_check(nargin >= 3, 'trainNetwork', 'the data, the targets, the layers and the options are needed'); if isempty(varargin), o = trainingOptions('sgdm'); else, o = varargin{1}; end, el_check(isa(o, 'nnet.cnn.TrainingOptions'), 'trainNetwork', 'the options must come from trainingOptions');
  net = dlnetwork(layers); l = net.G.L; k = net.Out(1, 1); final = l{k}; el_check(size(net.Out, 1) == 1, 'trainNetwork', 'the network must have one output');
  if isa(final, 'nnet.cnn.layer.ClassificationOutputLayer')
    el_check(iscategorical(y), 'trainNetwork', 'the targets must be categorical'); n = categories(y); if ischar(final.Classes), final.Classes = categorical(n, n); else, n = categories(final.Classes); y = categorical(cellstr(y), n); end, net.G.L{k} = final; loss = @crossentropy; kind = 'Accuracy';
  else, el_check(isa(final, 'nnet.cnn.layer.RegressionOutputLayer'), 'trainNetwork', 'the last layer must be a classification or a regression layer'); el_check(isnumeric(y), 'trainNetwork', 'the targets must be numeric'); loss = @mse; kind = 'RMSE';
  end
  [net, info] = el_nntrain('trainNetwork', net, x, y, loss, o, kind); chain = isequal(net.G.C, [(1:numel(l)-1)' ones(numel(l) - 1, 1) (2:numel(l))' ones(numel(l) - 1, 1)]); if chain, net = nnet.cnn.SeriesNetwork(net); else, net = nnet.cnn.DAGNetwork(net); end
end
function [net, info] = trainnet(x, t, net, loss, o)
  el_check(nargin == 5, 'trainnet', 'the data, the targets, the network, the loss and the options are needed'); el_check(isa(o, 'nnet.cnn.TrainingOptions'), 'trainnet', 'the options must come from trainingOptions'); if ~isa(net, 'dlnetwork'), net = dlnetwork(net); end, net = initialize(net);
  if ~isa(loss, 'function_handle')
    switch el_dlchoice('the loss', loss, {'crossentropy', 'mse', 'mean-squared-error', 'l1loss', 'mae', 'mean-absolute-error', 'l2loss', 'huber'})
      case 'crossentropy', loss = @crossentropy;
      case {'mse', 'mean-squared-error', 'l2loss'}, loss = @(y, t) l2loss(y, t, 'NormalizationFactor', 'all-elements');
      case {'l1loss', 'mae', 'mean-absolute-error'}, loss = @(y, t) l1loss(y, t, 'NormalizationFactor', 'all-elements');
      case 'huber', loss = @(y, t) huber(y, t, 'NormalizationFactor', 'all-elements');
    end
  end
  kind = ''; if iscategorical(t), kind = 'Accuracy'; end, [net, info] = el_nntrain('trainnet', net, x, t, loss, o, kind);
end

% Targets with the labels f of the output, and one of two outputs for the measure: the accuracy in percent or the error.
function t = el_nntargets(t, f)
  if iscategorical(t), el_check(strcmp(f, 'CB') && isvector(t), 'trainnet', 'categorical targets need an output with the dimensions C and B'); el_check(~any(isundefined(t(:))), 'trainnet', 'a target is undefined'); n = numel(categories(t)); m = numel(t); v = zeros(n, m, 'single'); v(double(t(:))' + (0:m-1) * n) = 1; t = dlarray(v, 'CB'); return; end
  el_check(isnumeric(t), 'trainnet', 'the targets must be numeric or categorical'); if strcmp(f, 'CB'), t = dlarray(t, 'BC'); else, t = dlarray(t, f); end
end
function r = el_nnmeasure(kind, y, t)
  y = extractdata(y); t = extractdata(t); switch kind, case 'Accuracy', [~, a] = max(y, [], 1); [~, b] = max(t, [], 1); r = 100 * mean(a(:) == b(:)); case 'RMSE', r = sqrt(sum((y(:) - t(:)).^2) / size(y, 2)); otherwise, r = NaN; end, r = double(r);
end
function g = el_nnclip(g, p, o)
  % Ref: Pascanu et al., Proc. 30th Int. Conf. Mach. Learn. 28 (2013) 1310, Alg. 1.
  v = cellfun(@extractdata, g.Value, 'UniformOutput', false);
  if o.L2Regularization > 0, for k = find(endsWith(g.Parameter, 'Weights'))', v{k} = v{k} + o.L2Regularization * extractdata(p.Value{k}); end, end
  if isfinite(o.GradientThreshold)
    c = o.GradientThreshold; n = cellfun(@(x) norm(double(x(:))), v); if strcmp(o.GradientThresholdMethod, 'global-l2norm'), n(:) = norm(n); end
    for k = 1:numel(v), if strcmp(o.GradientThresholdMethod, 'absolute-value'), v{k} = min(max(v{k}, -c), c); elseif n(k) > c, v{k} = v{k} * (c / n(k)); end, end
  end
  g.Value = cellfun(@(x) dlarray(x), v, 'UniformOutput', false);
end
function [net, info] = el_nntrain(name, net, x, t, loss, o, kind)
  [d, n] = el_nnobservations(net, x); el_check(n > 0, name, 'there are no observations'); f = dims(predict(net, el_nninputs(net, el_nnbatch(x, d, 1)))); if iscategorical(t), t = t(:); c = numel(categories(t)); z = size(predict(net, el_nninputs(net, el_nnbatch(x, d, 1))), 1); el_check(z == c, name, sprintf('the network gives %d channels for %d classes', z, c)); end
  e = 1; if ~strcmp(f, 'CB'), e = find(f == 'B'); end, el_check(size(t, e) == n, name, sprintf('there are %d observations and %d targets', n, size(t, e)));
  b = min(double(o.MiniBatchSize), n); per = floor(n / b); total = per * double(o.MaxEpochs); L = nan(1, total); M = L; VL = L; VM = L; R = L; val = o.ValidationData; if ~isempty(val), el_check(iscell(val) && numel(val) == 2, name, 'ValidationData must be a cell with data and targets'); end
  order = 1:n; if ~strcmp(o.Shuffle, 'never'), order = randperm(n); end, m = []; v = []; i = 0; best = Inf; worse = 0; stop = false; if o.Verbose, fprintf('  Epoch  Iteration  LearnRate       Loss  %8s  ValidationLoss\n', kind); end
  for epoch = 1:double(o.MaxEpochs)
    if epoch > 1 && strcmp(o.Shuffle, 'every-epoch'), order = randperm(n); end, rate = o.InitialLearnRate; if strcmp(o.LearnRateSchedule, 'piecewise'), rate = rate * o.LearnRateDropFactor ^ floor((epoch - 1) / double(o.LearnRateDropPeriod)); end
    for j = 1:per
      i = i + 1; k = order((j - 1) * b + (1:b)); tb = el_nntargets(el_nnbatch(t, e, k), f); [l, g, s, y] = dlfeval(@el_nnstep, net, el_nninputs(net, el_nnbatch(x, d, k)), tb, loss); L(i) = double(extractdata(l)); M(i) = el_nnmeasure(kind, y, tb); R(i) = rate; net.State = s; p = net.Learnables;
      if ~isempty(p.Value)
        g = el_nnclip(g, p, o);
        switch o.SolverName, case 'sgdm', [p, m] = sgdmupdate(p, g, m, rate, o.Momentum); case 'adam', [p, m, v] = adamupdate(p, g, m, v, i, rate, o.GradientDecayFactor, o.SquaredGradientDecayFactor, o.Epsilon); otherwise, [p, v] = rmspropupdate(p, g, v, rate, o.SquaredGradientDecayFactor, o.Epsilon); end, net.Learnables = p;
      end
      if ~isempty(val) && (i == 1 || mod(i, double(o.ValidationFrequency)) == 0 || i == total)
        y = predict(net, el_nninputs(net, val{1})); u = val{2}; if iscategorical(t), el_check(iscategorical(u), name, 'the targets for the validation must be categorical'); u = categorical(cellstr(u), categories(t)); end, u = el_nntargets(u, f); VL(i) = double(extractdata(loss(y, u))); VM(i) = el_nnmeasure(kind, y, u); if VL(i) < best, best = VL(i); worse = 0; else, worse = worse + 1; end, stop = worse >= o.ValidationPatience;
      end
      if o.Verbose && (i == 1 || mod(i, double(o.VerboseFrequency)) == 0 || i == total || stop), fprintf('  %5d  %9d  %9.2g  %9.4g  %8.4g  %14.4g\n', epoch, i, rate, L(i), M(i), VL(i)); end, if stop, break; end
    end, if stop, break; end
  end
  info = struct('TrainingLoss', L(1:i), 'BaseLearnRate', R(1:i)); if ~isempty(kind), info.(['Training' kind]) = M(1:i); end
  if ~isempty(val), info.ValidationLoss = VL(1:i); q = find(~isnan(VL(1:i)), 1, 'last'); if isempty(q), q = i; end, info.FinalValidationLoss = VL(q); if ~isempty(kind), info.(['Validation' kind]) = VM(1:i); info.(['FinalValidation' kind]) = VM(q); end, end
  if strcmp(o.Plots, 'training-progress'), try, el_nnplot(info, kind); catch q, warning('EigenKleid:trainNetwork:noPlot', 'The progress of the training cannot be shown: %s', q.message); end, end
end
function el_nnplot(info, kind)
  figure('Name', 'Training progress'); n = {'Loss', kind}; if isempty(kind), n = n(1); end
  for k = 1:numel(n), subplot(numel(n), 1, k); y = info.(['Training' n{k}]); plot(1:numel(y), y); v = ['Validation' n{k}]; if isfield(info, v), hold('on'); q = find(~isnan(info.(v))); plot(q, info.(v)(q), 'ko--'); legend('Training', 'Validation'); hold('off'); end, xlabel('Iteration'); ylabel(n{k}); end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryLayers_H
