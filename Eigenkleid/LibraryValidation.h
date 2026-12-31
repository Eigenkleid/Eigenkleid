// Eigenkleid: checks of input arguments, inputParser, memoize, and the packages matlab.lang and matlab.net.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryValidation_H
#define Eigenkleid_LibraryValidation_H

namespace Eigenkleid {
namespace internal {

// ---- validateattributes, validatestring, namedargs2cell, memoize and facts of the computer ----
static constexpr const char validationChecks[] = R"EL(
function [head, id] = el_argname(default, args)
  % Texts for the messages about an argument, from the function name, the variable name and the position in args.
  id = ['Eigenkleid:' default ':']; func = ''; name = 'input'; at = '';
  if ~isempty(args) && isnumeric(args{end})
    n = args{end}; el_check(isscalar(n) && n >= 1 && n == fix(n), default, 'the argument index must be a positive integer');
    at = sprintf(' (argument #%d)', n); args(end) = [];
  end
  el_check(numel(args) <= 2, default, 'the argument index must be a number');
  for k = 1:numel(args), el_check(ischar(args{k}) && (isrow(args{k}) || isempty(args{k})) || isstring(args{k}) && isscalar(args{k}), default, 'the function name and the variable name must be text'); end
  if ~isempty(args), func = char(args{1}); end
  if numel(args) > 1 && ~isempty(char(args{2})), name = char(args{2}); end
  head = [name at]; if ~isempty(func), head = [func ': ' head]; if isvarname(func), id = ['Eigenkleid:' func ':']; end, end
end
function validateattributes(A, classes, attributes, varargin)
  narginchk(3, 6); f = 'validateattributes';
  if isstring(classes), classes = cellstr(classes); end
  if isstring(attributes), attributes = num2cell(attributes); end
  el_check(iscell(classes) && all(cellfun(@(c) ischar(c) || isstring(c), classes(:))), f, 'the classes must be a cell array of text');
  el_check(iscell(attributes), f, 'the attributes must be a cell array');
  [head, id] = el_argname(f, varargin);
  if ~isempty(classes) && ~any(cellfun(@(c) isa(A, char(c)), classes(:)))
    error([id 'invalidType'], '%s must be of class %s, but it is of class %s', head, strjoin(cellfun(@char, reshape(classes, 1, []), 'UniformOutput', false), ' or '), class(A));
  end
  k = 1;
  while k <= numel(attributes)
    a = attributes{k}; el_check(ischar(a) || isstring(a), f, 'each attribute must be text'); a = lower(char(a)); k = k + 1; v = [];
    if any(strcmp(a, {'size', 'numel', 'ncols', 'nrows', 'ndims', '>', '>=', '<', '<='}))
      el_check(k <= numel(attributes), f, ['the attribute ''' a ''' needs a value']); v = attributes{k}; k = k + 1;
      el_check((isnumeric(v) || islogical(v)) && (isscalar(v) || strcmp(a, 'size')), f, ['the value of the attribute ''' a ''' must be numeric']);
    end
    why = a;
    switch a
      case '2d', ok = ndims(A) == 2; tag = 'expected2D';
      case '3d', ok = ndims(A) <= 3; tag = 'expected3D';
      case 'scalar', ok = isscalar(A); tag = 'expectedScalar';
      case 'vector', ok = ndims(A) == 2 && any(size(A) == 1); tag = 'expectedVector';
      case 'row', ok = ndims(A) == 2 && size(A, 1) == 1; tag = 'expectedRow';
      case 'column', ok = ndims(A) == 2 && size(A, 2) == 1; tag = 'expectedColumn';
      case 'square', ok = ndims(A) == 2 && size(A, 1) == size(A, 2); tag = 'expectedSquare';
      case 'diag', ok = ndims(A) == 2; if ok, [i, j] = find(A); ok = all(i(:) == j(:)); end, tag = 'expectedDiag';
      case 'nonempty', ok = ~isempty(A); tag = 'expectedNonempty';
      case 'nonsparse', ok = ~issparse(A); tag = 'expectedNonsparse';
      case 'binary', ok = all(A(:) == 0 | A(:) == 1); tag = 'expectedBinary';
      case 'even', ok = all(mod(double(A(:)), 2) == 0); tag = 'expectedEven';
      case 'odd', ok = all(mod(double(A(:)), 2) == 1); tag = 'expectedOdd';
      case 'integer', ok = all(isfinite(A(:)) & A(:) == fix(A(:))); tag = 'expectedInteger';
      case 'real', ok = isreal(A); tag = 'expectedReal';
      case 'finite', ok = all(isfinite(A(:))); tag = 'expectedFinite';
      case 'nonnan', ok = ~any(isnan(A(:))); tag = 'expectedNonNaN';
      case 'nonnegative', ok = all(A(:) >= 0); tag = 'expectedNonnegative';
      case 'nonzero', ok = all(A(:) ~= 0); tag = 'expectedNonZero';
      case 'positive', ok = all(A(:) > 0); tag = 'expectedPositive';
      case {'increasing', 'decreasing', 'nonincreasing', 'nondecreasing'}
        x = A(:); p = x(1:end-1); q = x(2:end); ok = ~any(isnan(x));
        switch a
          case 'increasing', ok = ok && all(q > p); tag = 'expectedIncreasing';
          case 'decreasing', ok = ok && all(q < p); tag = 'expectedDecreasing';
          case 'nonincreasing', ok = ok && all(q <= p); tag = 'expectedNonincreasing';
          case 'nondecreasing', ok = ok && all(q >= p); tag = 'expectedNondecreasing';
        end
      case 'size'
        s = size(A); v = reshape(double(v), 1, []); n = max(numel(s), numel(v)); s(end+1:n) = 1; w = v; w(end+1:n) = 1;
        ok = all(isnan(w) | w == s); tag = 'incorrectSize'; why = ['of size ' el_sizetext(v) ', but it is of size ' el_sizetext(size(A))];
      case 'numel', ok = numel(A) == v; tag = 'incorrectNumel'; why = sprintf('an array with %g elements', v);
      case 'ncols', ok = size(A, 2) == v; tag = 'incorrectNumcols'; why = sprintf('an array with %g columns', v);
      case 'nrows', ok = size(A, 1) == v; tag = 'incorrectNumrows'; why = sprintf('an array with %g rows', v);
      case 'ndims', ok = ndims(A) == v; tag = 'incorrectNumdims'; why = sprintf('an array with %g dimensions', v);
      case '>', ok = all(A(:) > v); tag = 'notGreater'; why = sprintf('greater than %g', v);
      case '>=', ok = all(A(:) >= v); tag = 'notGreaterEqual'; why = sprintf('greater than or equal to %g', v);
      case '<', ok = all(A(:) < v); tag = 'notLess'; why = sprintf('less than %g', v);
      case '<=', ok = all(A(:) <= v); tag = 'notLessEqual'; why = sprintf('less than or equal to %g', v);
      otherwise, el_check(false, f, ['unknown attribute ''' a '''']);
    end
    if ~ok, error([id tag], '%s must be %s', head, why); end
  end
end
function s = el_sizetext(v)
  s = strrep(sprintf('%dx', v), 'NaN', 'N'); s = s(1:end-1);
end
function s = validatestring(str, choices, varargin)
  narginchk(2, 5); f = 'validatestring';
  el_check(ischar(str) && isrow(str) || isstring(str) && isscalar(str) && strlength(str) > 0, f, 'the first argument must be nonempty text');
  el_check(iscellstr(choices) || isstring(choices) || iscell(choices) && all(cellfun(@(c) ischar(c) || isstring(c) && isscalar(c), choices(:))), f, 'the choices must be a cell array of text or a string array');
  [head, id] = el_argname(f, varargin); str = char(str); all_ = cellstr(choices); all_ = all_(:);
  k = find(strncmpi(str, all_, numel(str)));
  if isempty(k), error([id 'unrecognizedStringChoice'], '%s: ''%s'' does not match any of the choices: %s', head, str, el_choices(all_)); end
  if numel(k) > 1
    e = k(strcmp(str, all_(k))); if isempty(e), e = k(strcmpi(str, all_(k))); end
    if isempty(e)
      % The shortest match is the result when all other matches start with it.
      [n, e] = min(cellfun(@numel, all_(k))); e = k(e);
      if ~all(strncmpi(all_{e}, all_(k), n)), error([id 'ambiguousStringChoice'], '%s: ''%s'' matches more than one choice: %s', head, str, el_choices(all_(k))); end
    end
    k = e(1);
  end
  s = choices(k); if iscell(s), s = s{1}; end
end
function s = el_choices(c), s = strjoin(cellfun(@(x) ['''' x ''''], reshape(c, 1, []), 'UniformOutput', false), ', '); end
function c = namedargs2cell(s)
  narginchk(1, 1); el_check(isstruct(s) && isscalar(s), 'namedargs2cell', 'the argument must be a scalar structure');
  c = reshape([fieldnames(s) struct2cell(s)]', 1, []);
end
function [a, maxsize, endian] = computer(kind)
  e = mexext; e = e(4:end); if strcmp(e, 'w64'), e = 'win64'; elseif strcmp(e, 'a64'), e = 'glnxa64'; end
  if nargin, el_check((ischar(kind) || isstring(kind)) && strcmp(kind, 'arch'), 'computer', 'the argument must be ''arch'''); a = e; return; end
  if strcmp(e, 'win64'), a = 'PCWIN64'; else, a = upper(e); end, maxsize = 2^48 - 1; endian = 'L';
end
function tf = isstudent(), tf = false; end
function n = namelengthmax(), n = 2048; end
function m = memoize(f)
  narginchk(1, 1); el_check(isa(f, 'function_handle'), 'memoize', 'the argument must be a function handle'); m = el_memoized(f);
end
function m = el_memoized(f)
  persistent known; if isempty(known), known = {}; end
  if nargin == 0, cellfun(@(c) clearCache(c), known); return; end
  for k = 1:numel(known), if isequal(known{k}.Function, f), m = known{k}; return; end, end
  m = matlab.lang.MemoizedFunction(f); known{end+1} = m;
end
function clearAllMemoizedCaches(), el_memoized(); end
)EL";

static constexpr const char validationMemoized[] = R"EL(
classdef MemoizedFunction < handle
  properties (SetAccess = private), Function = []; end
  properties, Enabled = true; CacheSize = 10; end
  properties (Access = private, Hidden), Inputs = {}; Nargout = []; Outputs = {}; HitCount = []; TotalHits = 0; TotalMisses = 0; end
  methods
    function m = MemoizedFunction(f), if nargin, m.Function = f; end, end
    function set.Enabled(m, tf), el_check(isscalar(tf) && (islogical(tf) || isnumeric(tf)), 'memoize', 'Enabled must be true or false'); m.Enabled = logical(tf); end
    function set.CacheSize(m, n)
      el_check(isnumeric(n) && isscalar(n) && isreal(n) && n >= 1 && n == fix(n), 'memoize', 'CacheSize must be a positive integer'); m.CacheSize = double(n); shorten(m, n);
    end
    function clearCache(m), m.Inputs = {}; m.Nargout = []; m.Outputs = {}; m.HitCount = []; m.TotalHits = 0; m.TotalMisses = 0; end
    function s = stats(m)
      s.Cache = struct('Inputs', {m.Inputs}, 'Nargout', m.Nargout, 'Outputs', {m.Outputs}, 'HitCount', m.HitCount, 'TotalHits', m.TotalHits, 'TotalMisses', m.TotalMisses);
      s.MostHitCachedInput = []; if any(m.HitCount), [n, k] = max(m.HitCount); s.MostHitCachedInput = struct('Hits', n, 'Input', {m.Inputs{k}}); end
      s.CacheHitRatePercent = 100 * m.TotalHits / max(m.TotalHits + m.TotalMisses, 1); s.CacheOccupancyPercent = 100 * numel(m.Inputs) / m.CacheSize;
    end
    function varargout = subsref(m, s)
      if isequal(s(1).subs, 'clearCache'), clearCache(m); return; end
      if ~strcmp(s(1).type, '()'), [varargout{1:nargout}] = builtin('subsref', m, s); return; end
      n = nargout; if numel(s) > 1, n = 1; end, varargout = evaluate(m, n, s(1).subs);
      if numel(s) > 1, [varargout{1:nargout}] = subsref(varargout{1}, s(2:end)); end
    end
  end
  methods (Access = private)
    function out = evaluate(m, n, in)
      if ~m.Enabled, out = el_outputs(m.Function, n, in{:}); return; end
      for k = 1:numel(m.Inputs)
        if m.Nargout(k) == n && isequaln(m.Inputs{k}, in) && isequal(cellfun(@class, m.Inputs{k}, 'UniformOutput', false), cellfun(@class, in, 'UniformOutput', false))
          out = m.Outputs{k}; m.HitCount(k) = m.HitCount(k) + 1; m.TotalHits = m.TotalHits + 1; return;
        end
      end
      out = el_outputs(m.Function, n, in{:}); m.TotalMisses = m.TotalMisses + 1; shorten(m, m.CacheSize - 1);
      m.Inputs{end+1} = in; m.Nargout(end+1) = n; m.Outputs{end+1} = out; m.HitCount(end+1) = 0;
    end
    function shorten(m, n)
      % The oldest results go first.
      k = max(numel(m.Inputs) - n, 0); if k == 0, return; end, m.Inputs(1:k) = []; m.Nargout(1:k) = []; m.Outputs(1:k) = []; m.HitCount(1:k) = [];
    end
  end
end
)EL";

// The parameters are parallel lists; Kinds has 'r' (required), 'o' (optional), 'p' (parameter) or 's' (switch).
static constexpr const char validationParser[] = R"EL(
classdef inputParser < handle
  properties, CaseSensitive = false; FunctionName = ''; KeepUnmatched = false; PartialMatching = true; StructExpand = true; end
  properties (SetAccess = private), Parameters = {}; Results = struct(); Unmatched = struct(); UsingDefaults = {}; end
  properties (Access = private, Hidden), Names = {}; Kinds = ''; Defaults = {}; Checks = {}; Ranks = []; end
  methods
    function set.FunctionName(p, s), el_check(ischar(s) || isstring(s) && isscalar(s), 'inputParser', 'FunctionName must be text'); p.FunctionName = char(s); end
    function set.CaseSensitive(p, v), p.CaseSensitive = inputParser.flag(v, 'CaseSensitive'); end
    function set.KeepUnmatched(p, v), p.KeepUnmatched = inputParser.flag(v, 'KeepUnmatched'); end
    function set.PartialMatching(p, v), p.PartialMatching = inputParser.flag(v, 'PartialMatching'); end
    function set.StructExpand(p, v), p.StructExpand = inputParser.flag(v, 'StructExpand'); end
    function addRequired(p, name, check)
      narginchk(2, 3); if nargin < 3, check = []; end
      el_check(all(p.Kinds == 'r'), 'inputParser', 'a required argument must come before all others'); declare(p, 'r', name, [], check, 1);
    end
    function addOptional(p, name, default, check), narginchk(3, 4); if nargin < 4, check = []; end, declare(p, 'o', name, default, check, 1); end
    function addParameter(p, name, default, varargin)
      narginchk(3, 6); check = []; rank = 1; if mod(numel(varargin), 2), check = varargin{1}; varargin(1) = []; end
      if ~isempty(varargin)
        el_check(strcmpi(varargin{1}, 'PartialMatchPriority'), 'inputParser', 'unknown option of addParameter'); rank = varargin{2};
        el_check(isnumeric(rank) && isscalar(rank) && rank >= 1 && rank == fix(rank), 'inputParser', 'PartialMatchPriority must be a positive integer');
      end
      declare(p, 'p', name, default, check, rank);
    end
    function addParamValue(p, varargin), addParameter(p, varargin{:}); end
    function addSwitch(p, name), declare(p, 's', name, false, [], 1); end
    function parse(p, varargin)
      in = varargin; m = numel(in); values = p.Defaults; given = false(1, numel(values)); extra = struct();
      p.Results = struct(); p.Unmatched = struct(); p.UsingDefaults = {};
      at = sum(p.Kinds == 'r'); if m < at, fail(p, 'notEnoughInputs', sprintf('not enough input arguments; the argument ''%s'' is necessary', p.Names{m+1})); end
      for k = 1:at, accept(p, k, in{k}); values{k} = in{k}; given(k) = true; end
      for k = find(p.Kinds == 'o')
        if at >= m, break; end, v = in{at+1}; named = inputParser.isname(v);
        % The name of a parameter ends the optional arguments; with a validator, only a full name does.
        if named && ~isempty(match(p, char(v))) && (isempty(p.Checks{k}) || any(strcmpi(char(v), p.Names(p.Kinds == 'p' | p.Kinds == 's')))), break; end
        [ok, why] = passes(p, k, v);
        if ~ok
          if named || p.StructExpand && isstruct(v) && isscalar(v), break; end
          fail(p, 'ArgumentFailedValidation', why);
        end
        at = at + 1; values{k} = v; given(k) = true;
      end
      while at < m
        at = at + 1; v = in{at};
        if p.StructExpand && isstruct(v) && isscalar(v)
          names = fieldnames(v); new = struct2cell(v); pairs = true;
        else
          if ~inputParser.isname(v), fail(p, 'ParamMustBeChar', 'the name of a parameter must be text'); end
          names = {char(v)}; new = {}; pairs = false;
        end
        for j = 1:numel(names)
          k = match(p, names{j}); if isempty(k), k = find(p.Kinds == 'o' & strcmpi(names{j}, p.Names) & (~p.CaseSensitive | strcmp(names{j}, p.Names))); end
          if numel(k) > 1, fail(p, 'AmbiguousParameter', sprintf('''%s'' matches more than one parameter: %s', names{j}, el_choices(p.Names(k)))); end
          if isempty(k) && ~p.KeepUnmatched, fail(p, 'UnmatchedParameter', sprintf('''%s'' is not the name of a parameter', names{j})); end
          if ~pairs
            if ~isempty(k) && p.Kinds(k) == 's', new = {true}; elseif at < m, at = at + 1; new = in(at); else, fail(p, 'ParamMissingValue', sprintf('the parameter ''%s'' has no value', names{j})); end
          end
          if isempty(k), extra.(names{j}) = new{j}; else, accept(p, k, new{j}); values{k} = new{j}; given(k) = true; end
        end
      end
      r = struct(); [~, order] = sort(p.Names); for k = reshape(order, 1, []), r.(p.Names{k}) = values{k}; end
      p.Results = r; p.Unmatched = extra; p.UsingDefaults = p.Names(~given);
    end
  end
  methods (Access = private)
    function declare(p, kind, name, default, check, rank)
      el_check(inputParser.isname(name) && isvarname(char(name)), 'inputParser', 'the name of an argument must be a valid variable name'); name = char(name);
      el_check(isa(check, 'function_handle') || isempty(check), 'inputParser', 'the validator must be a function handle');
      el_check(~any(strcmp(name, p.Names)), 'inputParser', ['the argument ''' name ''' is already declared']);
      p.Names{1, end+1} = name; p.Kinds(1, end+1) = kind; p.Defaults{1, end+1} = default; p.Checks{1, end+1} = check; p.Ranks(1, end+1) = rank; p.Parameters = sort(p.Names);
    end
    function k = match(p, name)
      % The parameters and switches with this name, or else those that start with it.
      k = find(p.Kinds == 'p' | p.Kinds == 's'); c = p.Names(k); e = strcmp(name, c); if ~any(e) && ~p.CaseSensitive, e = strcmpi(name, c); end
      if ~any(e) && p.PartialMatching && ~isempty(name)
        if p.CaseSensitive, e = strncmp(name, c, numel(name)); else, e = strncmpi(name, c, numel(name)); end
        if any(e), e = e & p.Ranks(k) == min(p.Ranks(k(e))); end
      end
      k = k(e);
    end
    function [ok, why] = passes(p, k, v)
      ok = true; why = ''; f = p.Checks{k}; if isempty(f), return; end, c = {};
      try, c = el_outputs(f, 0, v); catch e, ok = false; why = e.message; end
      if ok && ~isempty(c), ok = ~isempty(c{1}) && all(logical(c{1}(:))); why = ['it must satisfy the function ' func2str(f)]; end
      if ~ok, why = sprintf('the value of ''%s'' is not valid: %s', p.Names{k}, why); end
    end
    function accept(p, k, v), [ok, why] = passes(p, k, v); if ~ok, fail(p, 'ArgumentFailedValidation', why); end, end
    function fail(p, tag, why), if ~isempty(p.FunctionName), why = [p.FunctionName ': ' why]; end, error(['Eigenkleid:InputParser:' tag], '%s', why); end
  end
  methods (Static, Access = private)
    function v = flag(v, name), el_check(isscalar(v) && (islogical(v) || isnumeric(v)), 'inputParser', [name ' must be true or false']); v = logical(v); end
    function tf = isname(v), tf = ischar(v) && (isrow(v) || isempty(v)) || isstring(v) && isscalar(v); end
  end
end
)EL";

// Text in base 64. Ref: Josefsson, RFC 4648 (2006), section 4. https://doi.org/10.17487/RFC4648
struct Base64 {
  static constexpr const char* digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  static std::string encode(const std::vector<uint8_t>& in) {
    std::string out;
    for (size_t k = 0; k < in.size(); k += 3) {
      const size_t n = std::min<size_t>(in.size() - k, 3);
      uint32_t w = 0;
      for (size_t j = 0; j < 3; ++j) w = w << 8 | (j < n ? in[k + j] : 0u);
      for (size_t j = 0; j < 4; ++j) out += j <= n ? digits[w >> (18 - 6 * j) & 63] : '=';
    }
    return out;
  }
  static bool decode(const std::string& in, std::vector<uint8_t>& out) {
    if (in.empty() || in.size() % 4) return false;
    const size_t pad = in[in.size() - 1] != '=' ? 0 : in[in.size() - 2] != '=' ? 1 : 2;
    for (size_t k = 0; k < in.size(); k += 4) {
      const size_t n = k + 4 == in.size() ? 4 - pad : 4;
      uint32_t w = 0;
      for (size_t j = 0; j < 4; ++j) {
        const char* p = j < n && in[k + j] ? std::strchr(digits, in[k + j]) : nullptr;
        if (j < n && !p) return false;
        w = w << 6 | (p ? uint32_t(p - digits) : 0u);
      }
      for (size_t j = 0; j + 1 < n; ++j) out.push_back(uint8_t(w >> (16 - 8 * j)));
    }
    return true;
  }
};

template <typename Config>
int Lib<Config>::builtinArguments(In& in, const Array& f, bool outputs) {
  static const std::unordered_set<std::string> unary = {
      "sin",       "cos",        "tan",      "asin",     "acos",      "atan",      "sinh",      "cosh",      "tanh",
      "asinh",     "acosh",      "atanh",    "sec",      "csc",       "cot",       "asec",      "acsc",      "acot",
      "sech",      "csch",       "coth",     "asech",    "acsch",     "acoth",     "sind",      "cosd",      "tand",
      "asind",     "acosd",      "atand",    "secd",     "cscd",      "cotd",      "sinpi",     "cospi",     "exp",
      "expm1",     "log",        "log1p",    "log2",     "log10",     "sqrt",      "realsqrt",  "reallog",   "abs",
      "sign",      "real",       "imag",     "conj",     "angle",     "floor",     "ceil",      "fix",       "gamma",
      "gammaln",   "erf",        "erfc",     "erfcx",    "erfinv",    "erfcinv",   "isnan",     "isinf",     "isfinite",
      "isreal",    "iscell",     "isstruct", "ischar",   "islogical", "isnumeric", "isfloat",   "isinteger", "isempty",
      "isscalar",  "isvector",   "isrow",    "iscolumn", "ismatrix",  "issparse",  "not",       "uminus",    "uplus",
      "transpose", "ctranspose", "length",   "ndims",    "double",    "single",    "logical",   "int8",      "int16",
      "int32",     "int64",      "uint8",    "uint16",   "uint32",    "uint64",    "factorial", "isprime"};
  static const std::unordered_set<std::string> binary = {
      "plus", "minus", "times", "mtimes", "rdivide", "ldivide", "mrdivide", "mldivide", "power", "mpower", "eq",
      "ne",   "lt",    "le",    "gt",     "ge",      "and",     "or",       "atan2",    "rem",   "mod",    "hypot"};
  const std::string name = f.is(ClassId::FunctionHandle) ? f.handle()->name : f.text();
  if (!in.hasFunction(name)) raise("Undefined function '" + name + "'", "Eigenkleid:UndefinedFunction");
  const int n = unary.count(name) ? 1 : binary.count(name) ? 2 : -1;
  return outputs ? std::min(n, 1) : n;
}

template <typename Config>
void Lib<Config>::registerValidation(In& in) {
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f), true); };
  // The names in an argument; what a function returns for them has the class and the shape of the argument.
  static const auto names = [](const Array& a, const char* function) {
    if (!isText(a) && !isCellText(a) && !a.is(ClassId::String))
      raise(std::string(function) + ": the names must be text, a string array or a cell array of text",
            "Eigenkleid:" + std::string(function) + ":badInput");
    return cellStrings(a, "Name");
  };
  static const auto alike = [](std::vector<std::string> s, const Array& a) {
    if (a.is(ClassId::Char)) return s[0].empty() ? Array::zeros(ClassId::Char, a.dims()) : Array::chars(s[0]);
    if (a.is(ClassId::String)) return Array::make(ClassId::String, a.dims(), std::move(s));
    return cellOfStrings(s, a.dims());
  };
  static const auto shape = [](const Array& a) { return a.is(ClassId::Char) ? Dims{1, 1} : a.dims(); };
  static const auto fail = [](const std::string& function, const std::string& why) {
    raise(function + ": " + why, "Eigenkleid:" + function + ":badInput");
  };

  def("matlab.lang.makeValidName", [](In&, Values& a, int nargout) {
    nargs(a, 1, 5);
    const char* self = "makeValidName";
    std::vector<std::string> v = names(a[0], self);
    std::string style = "underscore", prefix = "x";
    if (a.size() % 2 == 0) fail(self, "the options must be name and value pairs");
    for (size_t k = 1; k < a.size(); k += 2) {
      if (!isText(a[k]) || !isText(a[k + 1])) fail(self, "the options and their values must be text");
      const std::string option = lower(a[k].text()), value = a[k + 1].text();
      if (option == "replacementstyle") {
        style = lower(value);
        if (style != "underscore" && style != "delete" && style != "hex")
          fail(self, "invalid ReplacementStyle '" + value + "'");
      } else if (option == "prefix") {
        prefix = value;
        if (!isName(prefix)) fail(self, "the prefix '" + value + "' is not a valid name");
      } else {
        fail(self, "unknown option '" + a[k].text() + "'");
      }
    }
    std::vector<uint8_t> changed;
    for (std::string& s : v) {
      std::u16string t;
      const std::u16string from = utf8To16(s);
      bool gap = false;
      for (char16_t c : from) {
        const bool plain = c < 128;
        if (plain && std::isspace(int(c))) {
          gap = !t.empty();
          continue;
        }
        if (plain && (std::isalnum(int(c)) || c == '_'))
          t += gap ? char16_t(std::toupper(int(c))) : c;
        else if (style == "underscore")
          t += u'_';
        else if (style == "hex")
          t += utf8To16(cformat("0x%02X", unsigned(c)));
        gap = false;
      }
      std::string r = utf16To8(t.data(), t.size());
      if (keywords().count(r)) r[0] = char(std::toupper(static_cast<unsigned char>(r[0]))), r = prefix + r;
      if (r.empty() || !std::isalpha(static_cast<unsigned char>(r[0]))) r = prefix + r;
      r.resize(std::min(r.size(), maxNameLength));
      changed.push_back(r != s);
      s = std::move(r);
    }
    Values out{alike(std::move(v), a[0])};
    if (nargout > 1) out.push_back(Array::make(ClassId::Logical, shape(a[0]), std::move(changed)));
    return out;
  });

  def("matlab.lang.makeUniqueStrings", [](In&, Values& a, int nargout) {
    nargs(a, 1, 3);
    const char* self = "makeUniqueStrings";
    std::vector<std::string> v = names(a[0], self);
    std::vector<uint8_t> chosen(v.size(), 1), changed(v.size(), 0);
    std::unordered_set<std::string> used;
    double longest = std::numeric_limits<double>::infinity();
    if (a.size() > 1) {
      const Array& e = a[1];
      if (e.is(ClassId::Logical) && !e.isEmpty()) {
        if (e.numel() != Eigen::Index(v.size())) fail(self, "the logical array must have one element for each text");
        chosen = e.full().template data<uint8_t>();
      } else if (isNumericClass(e.classId()) && !e.isEmpty()) {
        chosen.assign(v.size(), 0);
        for (double d : e.template convertedTo<double>()) {
          const double k = d - Config::indexBase;
          if (!(k >= 0 && k < double(v.size()) && k == std::floor(k))) fail(self, "an index is out of range");
          chosen[size_t(k)] = 1;
        }
      } else if (!e.isEmpty() || isText(e)) {
        for (std::string& s : names(e, self)) used.insert(std::move(s));
      }
    }
    if (a.size() > 2) {
      longest = a[2].numel() == 1 && isArithmeticClass(a[2].classId()) ? num(a[2]) : 0;
      if (!(longest >= 1 && longest == std::floor(longest)))
        fail(self, "the maximum length must be a positive integer");
    }
    const std::vector<std::string> old = v;
    const size_t limit = longest < 1e9 ? size_t(longest) : size_t(-1);
    for (size_t k = 0; k < v.size(); ++k)
      if (!chosen[k]) used.insert(v[k]);
    // The first of equal texts stays as it is; the others get a number.
    std::vector<size_t> rest;
    for (size_t k = 0; k < v.size(); ++k) {
      if (!chosen[k]) continue;
      v[k] = v[k].substr(0, limit);
      if (!used.insert(v[k]).second) rest.push_back(k);
    }
    std::unordered_map<std::string, size_t> next;
    for (size_t k : rest) {
      for (size_t& n = next[v[k]];;) {
        const std::string tail = "_" + std::to_string(++n);
        if (tail.size() >= limit) fail(self, "the texts cannot be made unique within the maximum length");
        std::string s = v[k].substr(0, limit - tail.size()) + tail;
        if (!used.insert(s).second) continue;
        v[k] = std::move(s);
        break;
      }
    }
    for (size_t k = 0; k < v.size(); ++k) changed[k] = v[k] != old[k];
    Values out{alike(std::move(v), a[0])};
    if (nargout > 1) out.push_back(Array::make(ClassId::Logical, shape(a[0]), std::move(changed)));
    return out;
  });

  def("matlab.net.base64encode", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    const Array x = a[0].is(ClassId::String) && a[0].numel() == 1 ? Array::chars(a[0].text()) : a[0].full();
    if (!(isNumericClass(x.classId()) || x.is(ClassId::Char)) || x.isComplex() || !x.isVector())
      fail("base64encode", "the argument must be a numeric vector or text");
    std::vector<uint8_t> bytes;
    for (double d : x.template convertedTo<double>()) {
      if (d != std::floor(d)) fail("base64encode", "the numbers must be integers");
      bytes.push_back(uint8_t(std::min(std::max(d, 0.0), 255.0)));
    }
    return one(Array::chars(Base64::encode(bytes)));
  });
  def("matlab.net.base64decode", [](In&, Values& a, int) {
    nargs(a, 1, 1);
    std::vector<uint8_t> bytes;
    if (!isText(a[0]) || !Base64::decode(a[0].text(), bytes))
      fail("base64decode", "the argument must be a character vector in base 64");
    const Eigen::Index n = Eigen::Index(bytes.size());
    return one(Array::make(ClassId::UInt8, {1, n}, std::move(bytes)));
  });

  if constexpr (Config::handles && Config::containers) {
    def("functions", [](In& in, Values& a, int) {
      nargs(a, 1, 1);
      if (!a[0].is(ClassId::FunctionHandle)) fail("functions", "the argument must be a function handle");
      return one(in.describeHandle(a[0]));
    });
    // el_outputs(f, n, ...): the outputs of f with nargout = n, as a cell; with n = 0 also the value that ans gets.
    def("el_outputs", [](In& in, Values& a, int) {
      const int n = toInt(a.at(1));
      return one(Array::cellRow(in.callValue(a[0], Values(a.begin() + 2, a.end()), n)));
    });
  }
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse && Config::classdef) {
    in.addScriptFunctions(validationChecks);
    in.addScriptFunctions(validationMemoized, "matlab.lang.");
    in.addScriptFunctions(validationParser);
  }
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryValidation_H
