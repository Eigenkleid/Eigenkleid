// Eigenkleid: functions for neural networks (Config::deepLearning), in the math language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryDeepLearning_H
#define Eigenkleid_LibraryDeepLearning_H

namespace Eigenkleid {
namespace internal {

static constexpr const char deepLearningLosses[] = R"EL(
function r = softmax(x, varargin)
  if ischar(x) || isstring(x)
    switch char(x)
      case 'output', r = [0 1];
      case 'fullderiv', r = 1;
      case 'fpnames', r = {};
      otherwise, error('Eigenkleid:softmax:badOption', 'Unknown request %s', char(x));
    end, return;
  end
  el_check(isnumeric(x), 'softmax', 'the data must be numeric'); if isempty(varargin), varargin = {'DataFormat', 'CB'}; end, r = extractdata(softmax(dlarray(x), varargin{:}));
end

function r = relu(x)
  v = el_dlparts(x); el_check(isfloat(v) && isreal(v), 'relu', 'the data must be real floating-point numbers'); g = v > 0; w = v; w(v < 0) = 0; if isa(x, 'dlarray'), r = el_dlmap(x, w, g); else, r = w; end
end

% The options in s, a structure with the defaults, from pairs of names and values.
function s = el_dloptions(name, s, args)
  f = fieldnames(s); el_check(mod(numel(args), 2) == 0, name, 'options must be pairs of names and values');
  for k = 1:2:numel(args)
    el_check(ischar(args{k}) || isstring(args{k}), name, 'an option name must be text'); j = find(strcmpi(f, char(args{k})));
    if isempty(j), error(['Eigenkleid:' name ':badOption'], 'Unknown option %s', char(args{k})); end, v = args{k+1}; if isstring(v), v = char(v); end, s.(f{j}) = v;
  end
end
% Predictions and targets with labels; f is the format of the result without a reduction, p the order of its dimensions.
function [y, t, f, p] = el_dlpredictions(name, y, t, f)
  el_check(isa(y, 'dlarray') || isa(t, 'dlarray'), name, 'the predictions or the targets must be a dlarray');
  if ~isa(y, 'dlarray'), y = dlarray(y); end, if ~isa(t, 'dlarray'), t = dlarray(t); end, g = y.F; if isempty(g), g = t.F; end, p = [];
  if isempty(g), el_check(~isempty(f), name, 'data without labels needs the option DataFormat'); g = char(f); [~, p] = ismember(g, 'SCBTU'); [~, p] = sort(p); f = ''; else, f = g; end
  if isempty(y.F), y = dlarray(y, g); end, if isempty(t.F), t = dlarray(t, g); end
end
% Weights or a mask in the order of the labels f. Without labels of its own, a vector with one value for each channel is one of channels.
function w = el_dlweights(name, w, g, f, s)
  c = find(f == 'C'); if ~isa(w, 'dlarray'), w = dlarray(w); end
  if isempty(w.F) && ~isempty(g), w = dlarray(w, g); end
  if isempty(w.F), if isvector(w.V) && isscalar(c) && numel(w.V) == s(c) && ~isequal(size(w.V), s), w = reshape(w, [ones(1, c - 1) numel(w.V) 1]); end, return; end
  u = w.F == 'U'; if any(u), el_check(all(size(w.V, find(u)) == 1), name, 'a dimension U of the weights must have the size 1'); w.F = w.F(~u); end
  el_check(all(ismember(w.F, f)), name, 'the weights have a label that the data do not have'); w = el_dlexpand(w, f);
end
% Weights, mask, sum and normalization of the values d of a loss.
function r = el_dlreduce(name, d, w, o, f, p)
  s = size(d); F = d.F; if ~isempty(w), d = d .* el_dlweights(name, w, o.WeightsFormat, F, s); end
  m = 1; if ~isempty(o.Mask), m = el_dlweights(name, o.Mask, '', F, s); m = double(m.V) + zeros(s); d = d .* m; end
  switch lower(o.Reduction)
    case 'none', r = d; r.F = f; if ~isempty(p) && ~issorted(p), r = ipermute(r, p); r.F = f; end, return;
    case 'sum'
    otherwise, error(['Eigenkleid:' name ':badOption'], 'Reduction must be sum or none');
  end
  switch lower(o.NormalizationFactor)
    case 'batch-size', n = prod(size(d, find(F == 'B')));
    case 'all-elements', n = prod(s);
    case 'mask-included', el_check(~isempty(o.Mask), name, 'the normalization mask-included needs a mask'); n = sum(m(:));
    case 'none', n = 1;
    otherwise, error(['Eigenkleid:' name ':badOption'], 'Unknown normalization %s', o.NormalizationFactor);
  end
  r = sum(d, 'all') / n;
end
function [y, t, w, o, f, p] = el_dllossinput(name, y, t, args, extra)
  w = []; if ~isempty(args) && ~(ischar(args{1}) || isstring(args{1})), w = args{1}; args(1) = []; end
  o = struct('DataFormat', '', 'WeightsFormat', '', 'Mask', [], 'Reduction', 'sum', 'NormalizationFactor', 'batch-size'); if nargin > 4, o.(extra) = 1; end
  o = el_dloptions(name, o, args); [y, t, f, p] = el_dlpredictions(name, y, t, o.DataFormat);
end
function r = crossentropy(y, t, varargin)
  % Targets of 0 give 0, also where a prediction is 0.
  [y, t, w, o, f, p] = el_dllossinput('crossentropy', y, t, varargin); r = el_dlreduce('crossentropy', -(t .* log(y + (t.V == 0))), w, o, f, p);
end
function r = l1loss(y, t, varargin), [y, t, w, o, f, p] = el_dllossinput('l1loss', y, t, varargin); r = el_dlreduce('l1loss', abs(y - t), w, o, f, p); end
function r = l2loss(y, t, varargin), [y, t, w, o, f, p] = el_dllossinput('l2loss', y, t, varargin); r = el_dlreduce('l2loss', (y - t).^2, w, o, f, p); end
function r = huber(y, t, varargin)
  % Ref: Huber, Ann. Math. Stat. 35 (1964) 73. https://doi.org/10.1214/aoms/1177703732
  [y, t, w, o, f, p] = el_dllossinput('huber', y, t, varargin, 'TransitionPoint'); c = o.TransitionPoint; el_check(isnumeric(c) && isscalar(c) && c > 0, 'huber', 'the transition point must be a positive number');
  d = y - t; a = abs(d); in = a.V <= c; r = el_dlreduce('huber', 0.5 * in .* d.^2 + ~in .* (c * a - 0.5 * c^2), w, o, f, p);
end
function r = mse(y, t, varargin)
  o = el_dloptions('mse', struct('DataFormat', ''), varargin); [y, t] = el_dlpredictions('mse', y, t, o.DataFormat); r = sum((y - t).^2, 'all') / (2 * prod(size(y, find(y.F == 'B'))));
end
function r = ctc(y, t, ym, tm, varargin)
  % Connectionist temporal classification: scaled forward and backward variables.
  % Ref: Graves et al., Proc. 23rd Int. Conf. Mach. Learn. (2006) 369, Sec. 4.1. https://doi.org/10.1145/1143844.1143891
  o = el_dloptions('ctc', struct('DataFormat', '', 'BlankIndex', 1), varargin); el_check(isa(y, 'dlarray'), 'ctc', 'the predictions must be a dlarray');
  if isempty(y.F), el_check(~isempty(o.DataFormat), 'ctc', 'data without labels needs the option DataFormat'); y = dlarray(y, o.DataFormat); end, el_check(any(strcmp(y.F, {'CBT', 'CT'})), 'ctc', 'the predictions must have the labels C, B and T');
  x = y.V; if strcmp(y.F, 'CT'), x = permute(x, [1 3 2]); end, [nc, nb, nt] = size(x); t = el_dlseq(t); tm = logical(el_dlseq(tm)); ym = el_dlparts(ym); if ~isempty(ym), ym = reshape(any(reshape(ym, [], nb, nt), 1), nb, nt); else, ym = true(nb, nt); end, if isempty(tm), tm = true(size(t)); end
  blank = o.BlankIndex; if ischar(blank), el_check(strcmpi(blank, 'last'), 'ctc', 'BlankIndex must be a number or last'); blank = nc; end
  el_check(size(t, 1) == nb && isequal(size(t), size(tm)), 'ctc', 'the targets and their mask need one row for each sequence'); v = 0; G = zeros(nc, nb, nt);
  for b = 1:nb
    l = double(t(b, tm(b, :))); el_check(all(l >= 1 & l <= nc & l == fix(l)), 'ctc', 'the targets must be channel numbers'); el_check(all(l ~= blank), 'ctc', 'the targets must not contain the blank');
    q = [repmat(blank, 1, numel(l)); l]; q = [q(:); blank]; n = numel(q); f = find(ym(b, :)); m = numel(f); Y = reshape(double(x(q, b, f)), n, m);
    M = eye(n) + diag(ones(n - 1, 1), -1); for s = 3:n, if q(s) ~= blank && q(s) ~= q(s - 2), M(s, s - 2) = 1; end, end
    e = double((1:n)' >= n - 1); a = double((1:n)' <= 2); A = zeros(n, m); c = ones(1, m);
    for k = 1:m, A(:, k) = a; a = a .* Y(:, k); c(k) = sum(a); a = a / c(k); if k < m, a = M * a; end, end
    if m == 0, a = double((1:n)' == 1); end, z = e' * a; v = v - sum(log(c)) - log(z); h = e / z;
    for k = m:-1:1, h = h / c(k); G(:, b, f(k)) = accumarray(q, A(:, k) .* h, [nc 1]); h = M' * (h .* Y(:, k)); end
  end
  r = el_dlop(cast(v / nb, class(x)), '', {y.N, 'dot', size(y.V), reshape(cast(-G / nb, class(x)), size(y.V))});
end
% Targets of ctc as sequences in rows.
function t = el_dlseq(t), if isa(t, 'dlarray'), f = t.F; t = t.V; if any(strcmp(f, {'CBT', 'CT'})), t = reshape(t, [], size(t, ndims(t))); end, end, end
)EL";

// Batches of observations. No open package uses these functions; the behavior is that of RunMat's tests.
static constexpr const char deepLearningQueue[] = R"EL(
classdef minibatchqueue < handle
  properties, MiniBatchSize = 128; PartialMiniBatch = 'return'; MiniBatchFcn = 'collate'; MiniBatchFormat = ''; OutputCast = 'single'; OutputAsDlarray = true; OutputEnvironment = 'auto'; PreprocessingEnvironment = 'serial'; DispatchInBackground = false; end
  properties (SetAccess = private), NumOutputs = 1; end
  properties (Access = private), Source = []; Order = []; At = 0; end
  methods
    function q = minibatchqueue(ds, varargin)
      if nargin == 0, return; end, el_check(isa(ds, 'arrayDatastore'), 'minibatchqueue', 'the source must be an arrayDatastore');
      if mod(numel(varargin), 2) == 1, n = varargin{1}; el_check(isnumeric(n) && isscalar(n) && n >= 1 && n == fix(n), 'minibatchqueue', 'the number of outputs must be a positive integer'); q.NumOutputs = double(n); varargin(1) = []; end
      f = {'MiniBatchSize', 'PartialMiniBatch', 'MiniBatchFcn', 'MiniBatchFormat', 'OutputCast', 'OutputAsDlarray', 'OutputEnvironment', 'PreprocessingEnvironment', 'DispatchInBackground'}; set = false;
      for k = 1:2:numel(varargin)
        j = find(strcmpi(f, char(varargin{k}))); if isempty(j), error('Eigenkleid:minibatchqueue:badOption', 'Unknown option %s', char(varargin{k})); end, q.(f{j}) = varargin{k+1}; set = set || j == 8;
      end
      if q.DispatchInBackground && ~set, q.PreprocessingEnvironment = 'parallel'; end, q.Source = ds; q.Order = 1:numobservations(ds);
    end
    function set.MiniBatchSize(q, n), el_check(isnumeric(n) && isscalar(n) && n >= 1 && n == fix(n), 'minibatchqueue', 'MiniBatchSize must be a positive integer'); q.MiniBatchSize = double(n); end
    function set.PartialMiniBatch(q, v), q.PartialMiniBatch = el_dlchoice('PartialMiniBatch', v, {'return', 'discard'}); end
    function set.PreprocessingEnvironment(q, v), q.PreprocessingEnvironment = el_dlchoice('PreprocessingEnvironment', v, {'serial', 'background', 'parallel'}); end
    function set.OutputEnvironment(q, v), q.OutputEnvironment = el_dlchoice('OutputEnvironment', v, {'auto', 'cpu', 'gpu'}); el_check(~strcmp(q.OutputEnvironment, 'gpu'), 'minibatchqueue', 'batches on the GPU are not supported'); end
    function tf = hasdata(q), n = numel(q.Order) - q.At; tf = n >= q.MiniBatchSize || n > 0 && strcmp(q.PartialMiniBatch, 'return'); end
    function reset(q), q.At = 0; end
    function shuffle(q), q.Order = q.Order(randperm(numel(q.Order))); q.At = 0; end
    function p = partition(q, n, k)
      el_check(all([n k] == fix([n k])) && k >= 1 && k <= n, 'minibatchqueue', 'the partition must be a number from 1 to the number of partitions'); p = minibatchqueue();
      f = {'MiniBatchSize', 'PartialMiniBatch', 'MiniBatchFcn', 'MiniBatchFormat', 'OutputCast', 'OutputAsDlarray', 'OutputEnvironment', 'PreprocessingEnvironment', 'DispatchInBackground', 'NumOutputs', 'Source'};
      for j = 1:numel(f), p.(f{j}) = q.(f{j}); end, p.Order = q.Order(el_dspart(numel(q.Order), n, k));
    end
    function varargout = next(q)
      el_check(hasdata(q), 'minibatchqueue', 'there are no more batches; use reset or shuffle'); n = min(q.MiniBatchSize, numel(q.Order) - q.At); m = q.NumOutputs; el_check(nargout <= m, 'minibatchqueue', 'the queue has fewer outputs');
      x = {el_dsobservations(q.Source, q.Order(q.At + (1:n)))}; f = q.MiniBatchFcn; v = cell(1, m);
      if (ischar(f) || isstring(f)) && strcmp(f, 'collate'), f = @el_dlcollate; end
      if strcmp(q.PreprocessingEnvironment, 'parallel')
        if isempty(gcp('nocreate')), error('Eigenkleid:minibatchqueue:noPool', 'Preprocessing in parallel needs an open pool of workers'); end, [v{:}] = fetchOutputs(parfeval(f, m, x{:}));
      else, [v{:}] = f(x{:}); end
      c = el_dlforeach(q.OutputCast, m); a = el_dlforeach(q.OutputAsDlarray, m); g = el_dlforeach(q.MiniBatchFormat, m);
      for j = 1:m
        if ~isempty(c{j}) && (isnumeric(v{j}) || islogical(v{j}) || isa(v{j}, 'dlarray')), if isa(v{j}, 'dlarray'), v{j} = extractdata(v{j}); end, v{j} = cast(v{j}, char(c{j})); end
        if a{j}, v{j} = dlarray(v{j}, char(g{j})); end
      end
      q.At = q.At + n; varargout = v(1:max(nargout, 1));
    end
  end
end
)EL";

static constexpr const char deepLearningData[] = R"EL(
function v = el_dlchoice(name, v, all), j = find(strcmpi(all, char(v))); if isempty(j), error('Eigenkleid:nnet:badOption', '%s must be one of: %s', name, strjoin(all, ', ')); end, v = all{j}; end
% One value of an option for each output.
function c = el_dlforeach(v, m)
  if ischar(v) || isempty(v), c = {v}; elseif iscell(v), c = v; else, c = num2cell(v); end, if isscalar(c), c = repmat(c, 1, m); end
  el_check(numel(c) == m, 'minibatchqueue', 'an option needs one value, or one for each output');
end
% Scalars and rows as rows, columns as columns, and other observations along a new last dimension.
function x = el_dlcollate(c), v = c{1}; if isrow(v), d = 1; elseif iscolumn(v), d = 2; else, d = ndims(v) + 1; end, x = cat(d, c{:}); end

function r = onehotencode(a, d, varargin)
  type = 'single'; if mod(numel(varargin), 2) == 1, type = char(varargin{1}); varargin(1) = []; end, o = el_dloptions('onehotencode', struct('ClassNames', []), varargin); c = o.ClassNames;
  el_check(isnumeric(d) && isscalar(d) && d >= 1 && d == fix(d) && size(a, d) == 1, 'onehotencode', 'the labels must have the size 1 in the dimension of the classes'); if ischar(a) || iscellstr(a), a = string(a); end
  if isempty(c), if iscategorical(a), c = categories(a); else, c = unique(a(:)); end, end
  if iscategorical(a) || isstring(a), a = string(a); c = string(c); end, [ok, k] = ismember(a, c); el_check(all(ok(:)), 'onehotencode', 'a label is not one of the classes');
  s = size(a); s(end+1:d) = 1; n = numel(c); s(d) = n; r = zeros(s, type); m = prod(s(1:d-1)); k = double(k(:)) - 1; j = (0:numel(k)-1)'; r(1 + mod(j, m) + m * (k + n * floor(j / m))) = 1;
end
function r = onehotdecode(b, c, d, type)
  if isa(b, 'dlarray'), b = extractdata(b); end, el_check(size(b, d) == numel(c), 'onehotdecode', 'the dimension must have one element for each class'); if nargin < 4, type = 'categorical'; end, type = char(type);
  [~, k] = max(b, [], d); if strcmp(type, 'categorical'), if iscategorical(c), c = string(c); end, r = categorical(k, 1:numel(c), cellstr(string(c(:)))); return; end
  if strcmp(type, 'string') || iscategorical(c) || iscell(c), c = string(c); end, r = reshape(c(k), size(k)); if ~strcmp(type, 'string'), if isstring(r), r = double(r); end, r = cast(r, type); end
end
% The combinations of the columns of all matrices. The first matrix changes fastest.
function r = combvec(varargin)
  r = zeros(0, 1); if nargin > 0, r = varargin{1}; end
  for k = 1:nargin, a = varargin{k}; el_check((isnumeric(a) || islogical(a)) && ismatrix(a), 'combvec', 'numeric matrices are needed'); el_check(strcmp(class(a), class(r)), 'combvec', 'the matrices must have the same class'); end
  for k = 2:nargin, a = varargin{k}; n = size(r, 2); m = size(a, 2); r = [repmat(r, 1, m); a(:, repelem(1:m, 1, n))]; end
end
% Sequences of the same length along the dimension d, joined along a new last dimension, and the elements that are not padding.
function [r, mask] = padsequences(c, d, varargin)
  el_check(nargin > 1 && iscell(c) && ~isempty(c), 'padsequences', 'a cell array of sequences and a dimension are needed'); el_check(isnumeric(d) && isscalar(d) && d >= 1 && d == fix(d), 'padsequences', 'the dimension must be a positive integer');
  o = el_dloptions('padsequences', struct('Length', 'longest', 'PaddingValue', 0, 'PaddingDirection', 'right', 'UniformOutput', true), varargin); n = cellfun(@(x) size(x, d), c); m = o.Length; side = lower(char(o.PaddingDirection));
  if ischar(m) || isstring(m), el_check(any(strcmpi(m, {'longest', 'shortest'})), 'padsequences', 'the length must be ''longest'', ''shortest'' or a positive integer'); if strcmpi(m, 'longest'), m = max(n(:)); else, m = min(n(:)); end, end
  el_check(isnumeric(m) && isscalar(m) && m >= 0 && m == fix(m), 'padsequences', 'the length must be ''longest'', ''shortest'' or a positive integer'); el_check(any(strcmp(side, {'left', 'right', 'both'})), 'padsequences', 'the direction must be ''left'', ''right'' or ''both''');
  el_check((isnumeric(o.PaddingValue) || islogical(o.PaddingValue)) && isscalar(o.PaddingValue), 'padsequences', 'the padding value must be a number'); r = cell(size(c)); mask = r; w = d;
  for k = 1:numel(c)
    x = c{k}; el_check(isnumeric(x) || islogical(x), 'padsequences', 'the sequences must be numeric'); s = size(x); s(end+1:d) = 1; w = max(w, numel(s)); i = repmat({':'}, 1, numel(s)); e = m - n(k); a = 0; if strcmp(side, 'left'), a = e; elseif strcmp(side, 'both'), a = fix(e / 2); end
    s(d) = m; y = repmat(cast(o.PaddingValue, 'like', x), s); t = false(s); from = max(a, 0) + 1:min(a + n(k), m); i{d} = from; j = i; j{d} = from - a; y(i{:}) = x(j{:}); t(i{:}) = true; r{k} = y; mask{k} = t;
  end
  if o.UniformOutput, r = cat(w + 1, r{:}); mask = cat(w + 1, mask{:}); end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryDeepLearning_H
