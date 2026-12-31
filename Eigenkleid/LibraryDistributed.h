// Eigenkleid: distributed arrays and codistributor1d; the workers share one copy of the data.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryDistributed_H
#define Eigenkleid_LibraryDistributed_H

namespace Eigenkleid {
namespace internal {

static constexpr const char codistributorClass[] = R"EL(
classdef codistributor1d
  properties (Constant), unsetDimension = 0; unsetPartition = []; end
  properties (SetAccess = private), Dimension = 0; Partition = []; Cached = []; end
  methods
    function c = codistributor1d(dim, part, siz)
      if nargin > 0, el_check(isnumeric(dim) && isscalar(dim) && dim >= 0 && dim == fix(dim), 'codistributor1d', 'the dimension must be a positive integer'); c.Dimension = double(dim); end
      if nargin > 1, el_check(isnumeric(part) && (isempty(part) || isvector(part) && all(part >= 0 & part == fix(part))), 'codistributor1d', 'the partition must be a vector of nonnegative integers'); c.Partition = reshape(double(part), 1, []); end
      if nargin > 2
        el_check(isnumeric(siz) && isrow(siz) && numel(siz) > 1 && all(siz >= 0 & siz == fix(siz)), 'codistributor1d', 'the global size must be a size vector'); siz = double(siz);
        if c.Dimension == 0, c.Dimension = max([1 find(siz ~= 1, 1, 'last')]); end
        n = 1; if c.Dimension <= numel(siz), n = siz(c.Dimension); end
        if isempty(c.Partition), c.Partition = codistributor1d.defaultPartition(n); end
        el_check(sum(c.Partition) == n, 'codistributor1d', 'the partition does not agree with the global size'); c.Cached = siz;
      end
    end
    function tf = isComplete(c), tf = c.Dimension > 0 && ~isempty(c.Partition) && ~isempty(c.Cached); end
    function varargout = globalIndices(c, dim, k)
      if nargin < 3, k = spmdIndex; end
      el_check(isComplete(c), 'globalIndices', 'the codistributor is not complete'); el_check(isscalar(k) && any(k == 1:numel(c.Partition)), 'globalIndices', 'invalid worker number');
      if dim == c.Dimension, b = sum(c.Partition(1:k)); a = b - c.Partition(k) + 1; elseif dim <= numel(c.Cached), a = 1; b = c.Cached(dim); else, a = 1; b = 1; end
      if nargout < 2, varargout = {a:b}; else, varargout = {a, b}; end
    end
  end
  methods (Static)
    function p = defaultPartition(n, k)
      if nargin < 2, k = spmdSize; end
      el_check(isnumeric(n) && isscalar(n) && n >= 0 && n == fix(n), 'codistributor1d', 'the size must be a nonnegative integer');
      n = double(n); p = repmat(floor(n / k), 1, k); r = mod(n, k); p(1:r) = p(1:r) + 1;
    end
  end
end
)EL";

// The %s stands for the functions that work on the whole array.
static constexpr const char distributedClass[] = R"EL(
classdef distributed
  properties (SetAccess = private, Hidden), Data = []; Codist = []; end
  methods
    function d = distributed(x, dim)
      if nargin == 0, x = []; end
      if isa(x, 'distributed'), d = x; return; end
      if isa(x, 'Composite')
        if nargin < 2, dim = 2; end
        p = cell(1, numel(x)); for k = 1:numel(x), p{k} = x{k}; end
        d.Data = cat(dim, p{:}); part = cellfun(@(v) size(v, dim), p);
      else
        el_check(isnumeric(x) || islogical(x) || ischar(x), 'distributed', 'the value must be an array or a Composite');
        if nargin < 2, dim = max([1 find(size(x) ~= 1, 1, 'last')]); end
        d.Data = x; part = codistributor1d.defaultPartition(size(x, dim), numel(Composite()));
      end
      d.Codist = codistributor1d(dim, part, size(d.Data));
    end
    function x = gather(d, varargin), x = d.Data; end
    function c = getCodistributor(d), c = d.Codist; end
    function x = getLocalPart(d)
      c = d.Codist; el_check(spmdSize == numel(c.Partition), 'getLocalPart', 'the array is distributed over a different number of workers');
      s = repmat({':'}, 1, max(ndims(d.Data), c.Dimension)); s{c.Dimension} = globalIndices(c, c.Dimension); x = d.Data(s{:});
    end
    function varargout = globalIndices(d, varargin), [varargout{1:max(1, nargout)}] = globalIndices(d.Codist, varargin{:}); end
    function varargout = size(d, varargin), [varargout{1:max(1, nargout)}] = size(d.Data, varargin{:}); end
    function n = numel(d), n = numel(d.Data); end
    function n = length(d), n = length(d.Data); end
    function n = ndims(d), n = ndims(d.Data); end
    function tf = isempty(d), tf = isempty(d.Data); end
    function tf = isscalar(d), tf = isscalar(d.Data); end
    function tf = isvector(d), tf = isvector(d.Data); end
    function tf = isrow(d), tf = isrow(d.Data); end
    function tf = iscolumn(d), tf = iscolumn(d.Data); end
    function tf = ismatrix(d), tf = ismatrix(d.Data); end
    function tf = isnumeric(d), tf = isnumeric(d.Data); end
    function tf = isreal(d), tf = isreal(d.Data); end
    function tf = islogical(d), tf = islogical(d.Data); end
    function tf = isfloat(d), tf = isfloat(d.Data); end
    function tf = issparse(d), tf = issparse(d.Data); end
    function tf = isdistributed(d), tf = true; end
    function c = classUnderlying(d), c = class(d.Data); end
    function c = underlyingType(d), c = class(d.Data); end
    function k = end(d, i, n), if n == 1, k = numel(d.Data); elseif i < n, k = size(d.Data, i); else, s = size(d.Data); k = prod(s(i:end)); end, end
    function disp(d), disp(d.Data); end
    function varargout = subsref(d, s)
      if strcmp(s(1).type, '()'), varargout = {distributed(subsref(d.Data, s))}; else, [varargout{1:max(1, nargout)}] = builtin('subsref', d, s); end
    end
    function d = subsasgn(d, s, v)
      el_check(strcmp(s(1).type, '()') && isscalar(s), 'distributed', 'only assignment with () is possible'); x = gather(d); if isa(v, 'distributed'), v = gather(v); end
      x = subsasgn(x, s, v); if isa(d, 'distributed') && isequal(size(x), size(d.Data)), d.Data = x; else, d = distributed(x); end
    end
%s  end
  methods (Static)
    function varargout = lift(f, a)
      for k = 1:numel(a), if isa(a{k}, 'distributed'), a{k} = gather(a{k}); end, end
      [varargout{1:max(1, nargout)}] = f(a{:});
      for k = 1:numel(varargout), if isnumeric(varargout{k}) || islogical(varargout{k}), varargout{k} = distributed(varargout{k}); end, end
    end
  end
end
)EL";

inline const std::string& distributedSource() {
  static const std::string source = [] {
    std::string f;
    for (const char* n :
         {"plus",    "minus",   "times",  "rdivide", "ldivide",  "power",   "mtimes",  "mrdivide",  "mldivide",
          "mpower",  "uminus",  "uplus",  "eq",      "ne",       "lt",      "le",      "gt",        "ge",
          "and",     "or",      "not",    "xor",     "horzcat",  "vertcat", "cat",     "transpose", "ctranspose",
          "permute", "reshape", "repmat", "abs",     "real",     "imag",    "conj",    "angle",     "sign",
          "sqrt",    "exp",     "log",    "sin",     "cos",      "tan",     "floor",   "ceil",      "round",
          "fix",     "mod",     "rem",    "sum",     "prod",     "cumsum",  "cumprod", "mean",      "max",
          "min",     "any",     "all",    "sort",    "sortrows", "find",    "nnz",     "norm",      "dot",
          "kron",    "diag",    "trace",  "tril",    "triu",     "inv",     "det",     "lu",        "qr",
          "chol",    "eig",     "svd",    "expm",    "fft",      "ifft",    "full",    "sparse",    "double",
          "single",  "logical", "isnan",  "isinf",   "isfinite", "unique",  "complex"})
      f += std::string("    function varargout = ") + n +
           "(varargin), [varargout{1:max(1, nargout)}] = distributed.lift(@" + n + ", varargin); end\n";
    std::string s = distributedClass;
    return s.replace(s.find("%s"), 2, f);
  }();
  return source;
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryDistributed_H
