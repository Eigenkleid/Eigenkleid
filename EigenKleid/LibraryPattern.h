// EigenKleid: text patterns and the functions that take a part of a text, in the math language.
// SPDX-License-Identifier: MPL-2.0
//
// The functions, the shapes and the classes of the results are those of RunMat.
#ifndef EigenKleid_LibraryPattern_H
#define EigenKleid_LibraryPattern_H

namespace EigenKleid {
namespace internal {

static constexpr const char textPatterns[] = R"EL(
% ---- text patterns ----
% A pattern is a regular expression E that matches a part of a text. Text in a pattern stands for itself.
classdef pattern
  properties (SetAccess = private, Hidden), E = ''; end
  methods
    function p = pattern(x), if nargin == 0, return; end, el_patcheck(isa(x, 'pattern') || ischar(x) || isstring(x) && isscalar(x), 'pattern', 'the input must be one text or a pattern'); p.E = el_patexpr(x); end
    function p = el_patset(p, e), p.E = e; end
    function p = plus(a, b), p = el_patmake(['(?:' el_patexpr(a) ')(?:' el_patexpr(b) ')']); end
    function p = or(a, b), p = el_patmake(['(?:' el_patexpr(a) '|' el_patexpr(b) ')']); end
    function tf = contains(s, p, varargin), tf = el_pathas(s, p, '', '', varargin); end
    function tf = startsWith(s, p, varargin), tf = el_pathas(s, p, '\A', '', varargin); end
    function tf = endsWith(s, p, varargin), tf = el_pathas(s, p, '', '\z', varargin); end
    function tf = matches(s, p, varargin), tf = el_pathas(s, p, '\A', '\z', varargin); end
    function n = count(s, p, varargin), e = el_patcase(el_patexpr(p), varargin, 'count'); t = el_texts(s); n = reshape(cellfun(@(q) numel(regexp(q, e, 'start')), t), size(t)); end
    function r = replace(s, p, new), r = el_patjoin(s, p, @(m) char(new)); end
    function r = erase(s, p), r = el_patjoin(s, p, @(m) ''); end
    function [c, m] = split(s, p, varargin)
      t = el_texts(s); u = 57344; while any(cellfun(@(q) any(q == u), t(:))), u = u + 1; end, c = split(el_patjoin(s, p, @(m) char(u)), char(u), varargin{:});  % a character that is in no text stands for the matches
      if nargout > 1, m = extract(s, p, varargin{:}); end
    end
    function r = extractBefore(s, p), r = el_patside(s, p, false); end
    function r = extractAfter(s, p), r = el_patside(s, p, true); end
  end
end
function tf = matches(s, p, varargin), el_patcheck(nargin > 1 && (ischar(s) || isstring(s) || iscellstr(s)), 'matches', 'the first input must be text'); tf = el_pathas(s, p, '\A', '\z', varargin); end
function p = digitsPattern(varargin), p = el_patmake(['\p{Nd}' el_pattimes('digitsPattern', '+', varargin)]); end
function p = lettersPattern(varargin), p = el_patmake(['\p{L}' el_pattimes('lettersPattern', '+', varargin)]); end
% As few characters as possible.
function p = wildcardPattern(varargin), p = el_patmake(['[\s\S]' el_pattimes('wildcardPattern', '*', varargin) '?']); end
function p = regexpPattern(e, varargin)
  el_patcheck(ischar(e) || isstring(e) && isscalar(e), 'regexpPattern', 'the expression must be one text'); e = char(e); f = ''; o = el_optstruct(varargin, 'regexpPattern', {'IgnoreCase', 'FreeSpacing', 'LineAnchors', 'DotExceptNewline'}, struct('IgnoreCase', false, 'FreeSpacing', false, 'LineAnchors', false, 'DotExceptNewline', false));
  if o.IgnoreCase, f = [f 'i']; end, if o.LineAnchors, f = [f 'm']; end, if ~o.DotExceptNewline, f = [f 's']; end, if o.FreeSpacing, f = [f 'x']; e = [e newline]; end, p = el_patmake(['(?' f ':' e ')']);  % the end of the line ends a comment
end
function p = textBoundary(side)
  if nargin < 1, side = 'either'; end, switch lower(char(side)), case 'start', e = '\A'; case 'end', e = '\z'; case 'either', e = '(?:\A|\z)'; otherwise, el_patcheck(false, 'textBoundary', 'the side must be start, end or either'); end, p = el_patmake(e);
end
function el_patcheck(ok, name, text), if ~ok, error(['EigenKleid:' name ':InvalidArgument'], '%s: %s', name, text); end, end
function p = el_patmake(e), p = el_patset(pattern(), e); end
function q = el_pattimes(name, usual, a)
  q = usual; if isempty(a), return; end, el_patcheck(numel(a) < 3 && all(cellfun(@(n) isnumeric(n) && isscalar(n) && n >= 0 && (n == fix(n) || isinf(n)), a)), name, 'the numbers of characters must be nonnegative integers'); lo = double(a{1}); hi = lo; if numel(a) > 1, hi = double(a{2}); end
  el_patcheck(lo <= hi && isfinite(lo), name, 'the smallest number must come first'); if isinf(hi), q = sprintf('{%d,}', lo); elseif lo == hi, q = sprintf('{%d}', lo); else, q = sprintf('{%d,%d}', lo, hi); end
end
% The regular expression of a pattern or of a text, or of one of several texts, the longest first.
function e = el_patexpr(x)
  if isa(x, 'pattern'), e = x.E; return; end, el_patcheck(ischar(x) || isstring(x) || iscellstr(x), 'pattern', 'text or a pattern is needed'); c = el_texts(x); if isscalar(c), e = regexptranslate('escape', c{1}); return; end
  [~, k] = sort(cellfun(@numel, c(:)), 'descend'); c = cellfun(@(t) regexptranslate('escape', t), c(k), 'UniformOutput', false); e = ['(?:' strjoin(reshape(c, 1, []), '|') ')'];
end
function e = el_patcase(e, a, name), o = el_optstruct(a, name, {'IgnoreCase'}, struct('IgnoreCase', false)); if o.IgnoreCase, e = ['(?i:' e ')']; end, end
function tf = el_pathas(s, p, before, after, a)
  e = el_patcase([before '(?:' el_patexpr(p) ')' after], a, 'contains'); t = el_texts(s); tf = reshape(cellfun(@(q) ~isempty(regexp(q, e, 'start', 'once', 'emptymatch')), t), size(t));
end
function r = el_patback(s, c), if isstring(s), r = string(c); elseif iscell(s), r = c; else, r = c{1}; end, end
% The text with f(match) in place of each match.
function r = el_patjoin(s, p, f)
  e = el_patexpr(p); c = el_texts(s); for k = 1:numel(c), [m, q] = regexp(c{k}, e, 'match', 'split'); m = cellfun(f, m, 'UniformOutput', false); w = [q; [m {''}]]; c{k} = [w{:}]; end, r = el_patback(s, c);
end
function r = el_patside(s, p, after)
  e = el_patexpr(p); c = el_texts(s); for k = 1:numel(c), t = c{k}; [a, b] = regexp(t, e, 'start', 'end', 'once', 'emptymatch'); if isempty(a), c{k} = ''; elseif after, c{k} = t(b+1:end); else, c{k} = t(1:a-1); end, end, r = el_patback(s, c);
end
% The matches in each text, or the characters at positions. The matches of one text are a column; those of more texts, of which
% each needs the same number, go along the dimension after the last one in use.
function r = extract(s, p, dim)
  el_patcheck(ischar(s) && size(s, 1) <= 1 || isstring(s) || iscellstr(s), 'extract', 'the first input must be text'); c = el_texts(s); n = numel(c);
  if isnumeric(p)
    el_patcheck(isscalar(p) || n == 1 || isequal(size(p), size(c)), 'extract', 'the sizes of the inputs must agree'); if n == 1, c = repmat(c, size(p)); else, p = p + zeros(size(c), 'like', p); end
    for k = 1:numel(c), el_patcheck(p(k) >= 1 && p(k) <= numel(c{k}) && p(k) == fix(p(k)), 'extract', 'a position is not in the text'); c{k} = c{k}(p(k)); end, r = c; if isstring(s), r = string(c); end, return;
  end
  e = el_patexpr(p); m = cell(1, n); for k = 1:n, m{k} = reshape(regexp(c{k}, e, 'match'), 1, []); end, el_patcheck(all(cellfun(@numel, m) == numel(m{min(1, n):min(1, n)})), 'extract', 'each text needs the same number of matches');
  z = size(c); if nargin < 3, dim = 1; if n ~= 1, dim = find(z ~= 1, 1, 'last') + 1; end, end, z(end+1:dim) = 1; r = el_splitjoin(m, z, dim, isstring(s));
end
% The part between two texts, patterns or positions: the first one in each text. Positions belong to the part unless the
% boundaries are exclusive, and the texts do when they are inclusive.
function [a, b] = el_patbetween(t, p, q, name, where)
  if isnumeric(p) && isnumeric(q), a = double(p); b = double(q); el_patcheck(a >= 1 && b <= numel(t) && a <= b + 1, name, 'a position is not in the text'); if strcmpi(where, 'exclusive'), a = a + 1; b = b - 1; end, return; end
  a = []; b = []; in = strcmpi(where, 'inclusive'); if isnumeric(p), i = double(p); j = i; else, [i, j] = regexp(t, el_patexpr(p), 'start', 'end', 'once'); end, if isempty(i), return; end
  if isnumeric(q), k = double(q); l = k; else, [k, l] = regexp(t(j+1:end), el_patexpr(q), 'start', 'end', 'once'); k = k + j; l = l + j; end, if isempty(k), return; end, if in, a = i; b = l; else, a = j + 1; b = k - 1; end
end
function r = el_patparts(name, s, p, q, f, a)
  o = el_optstruct(a, name, {'Boundaries'}, struct('Boundaries', '')); el_patcheck(any(strcmpi(o.Boundaries, {'', 'inclusive', 'exclusive'})), name, 'the boundaries must be inclusive or exclusive'); el_patcheck(ischar(s) && size(s, 1) <= 1 || isstring(s) || iscellstr(s), name, 'the first input must be text');
  r = el_texts(s); for k = 1:numel(r), [i, j] = el_patbetween(r{k}, p, q, name, o.Boundaries); r{k} = f(r{k}, i, j); end
end
function r = extractBetween(s, p, q, varargin), r = el_patparts('extractBetween', s, p, q, @(t, i, j) t(i:j), varargin); if isstring(s), r = string(r); end, end
function r = replaceBetween(s, p, q, new, varargin), r = el_patback(s, el_patparts('replaceBetween', s, p, q, @(t, i, j) el_patput(t, i, j, char(new)), varargin)); end
function r = eraseBetween(s, p, q, varargin), r = el_patback(s, el_patparts('eraseBetween', s, p, q, @(t, i, j) el_patput(t, i, j, ''), varargin)); end
function t = el_patput(t, i, j, new), if ~isempty(i), t = [t(1:i-1) new t(j+1:end)]; end, end
function r = insertAfter(s, p, new), if isnumeric(p), r = el_patinsert('insertAfter', s, p, new); else, r = el_patjoin(s, p, @(m) [m char(new)]); end, end
function r = insertBefore(s, p, new), if isnumeric(p), r = el_patinsert('insertBefore', s, p - 1, new); else, r = el_patjoin(s, p, @(m) [char(new) m]); end, end
function r = el_patinsert(name, s, p, new), r = el_texts(s); el_patcheck(isscalar(p) || isequal(size(p), size(r)), name, 'the sizes of the inputs must agree'); p = double(p) + zeros(size(r)); for k = 1:numel(r), el_patcheck(p(k) >= 0 && p(k) <= numel(r{k}) && p(k) == fix(p(k)), name, 'a position is not in the text'); r{k} = [r{k}(1:p(k)) char(new) r{k}(p(k)+1:end)]; end, r = el_patback(s, r); end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryPattern_H
