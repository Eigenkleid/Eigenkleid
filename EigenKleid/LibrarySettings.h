// EigenKleid: preferences and memmapfile in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibrarySettings_H
#define EigenKleid_LibrarySettings_H

namespace EigenKleid {
namespace internal {

// The preferences are a structure of groups in the variable Preferences of preferences.mat. A change writes a new file
// and gives it the name of the old one, so that another program never reads half of a file. The read, the change and
// the write are one step for all workers and programs.
static constexpr const char settingsPreferences[] = R"EL(
function d = el_prefdir()
  d = getenv('EIGENKLEID_PREFDIR'); if ~isempty(d), return; end
  h = getenv('HOME'); if isempty(h) && ispc, h = getenv('USERPROFILE'); end, el_check(~isempty(h), 'prefdir', 'the environment variable HOME or EIGENKLEID_PREFDIR is needed'); d = fullfile(h, '.eigenkleid');
end
% Programs write their own files there at once, so the folder must exist.
function d = prefdir(varargin)
  narginchk(0, 1); d = el_prefdir(); if ~isfolder(d), mkdir(d); end
end
function s = el_prefs()
  f = fullfile(el_prefdir(), 'preferences.mat'); s = struct(); if ~isfile(f), return; end
  t = load(f, '-mat'); el_check(isfield(t, 'Preferences') && isstruct(t.Preferences), 'getpref', ['the file ' f ' does not hold preferences']); s = t.Preferences;
end
function el_storeprefs(Preferences)
  d = prefdir(); [~, n] = fileparts(tempname()); f = fullfile(d, [n '.mat']); save(f, 'Preferences'); movefile(f, fullfile(d, 'preferences.mat'), 'f');
end
% Stores s of [s, v] = change(s) for the current preferences s.
function v = el_changeprefs(change), v = el_locked(prefdir(), @() el_changeprefs1(change)); end
function v = el_changeprefs1(change), [s, v] = change(el_prefs()); el_storeprefs(s); end
function g = el_prefgroup(g, name), el_check(ischar(g) && (isrow(g) || isempty(g)) || isstring(g) && isscalar(g), name, 'the group must be text'); g = char(g); end
function [p, list] = el_prefnames(p, name)
  list = iscell(p) || isstring(p) && ~isscalar(p); el_check(list && (isstring(p) || iscellstr(p)) || ischar(p) || isstring(p), name, 'the preference must be text or a cell array of text');
  if list, p = cellstr(p); else, p = {char(p)}; end
end
function v = el_prefvalues(v, p, list, name)
  if ~list, v = {v}; return; end, el_check(iscell(v) && isequal(size(v), size(p)), name, 'the names and the values must be cell arrays of the same size');
end
function varargout = getpref(group, pref, default)
  s = el_prefs(); if nargin == 0, if isempty(fieldnames(s)), s = []; end, varargout = {s}; return; end
  group = el_prefgroup(group, 'getpref'); if nargin == 1, if isfield(s, group), varargout = {s.(group)}; else, varargout = {[]}; end, return; end
  [p, list] = el_prefnames(pref, 'getpref'); if nargin > 2, default = el_prefvalues(default, p, list, 'getpref'); else, default = []; end
  [~, v, new] = el_defaultprefs(s, group, p, default); if new, v = el_changeprefs(@(s) el_defaultprefs(s, group, p, default)); end
  if ~list, v = v{1}; end, varargout = {v};
end
function [s, v, new] = el_defaultprefs(s, group, p, default)
  v = cell(size(p)); new = false;
  for k = 1:numel(p)
    if isfield(s, group) && isfield(s.(group), p{k}), v{k} = s.(group).(p{k});
    elseif iscell(default), v{k} = default{k}; s.(group).(p{k}) = v{k}; new = true;
    else, error('EigenKleid:getpref:notFound', 'getpref: there is no preference ''%s'' in the group ''%s''', p{k}, group); end
  end
end
function setpref(group, pref, value), narginchk(3, 3); el_addprefs('setpref', group, pref, value, true); end
function addpref(group, pref, value), narginchk(3, 3); el_addprefs('addpref', group, pref, value, false); end
function el_addprefs(name, group, pref, value, replace)
  group = el_prefgroup(group, name); [p, list] = el_prefnames(pref, name); value = el_prefvalues(value, p, list, name); getByteStreamFromArray(value);  % an error for a value that a file cannot hold
  el_changeprefs(@(s) el_addprefs1(s, group, p, value, replace));
end
function [s, v] = el_addprefs1(s, group, p, value, replace)
  v = []; if ~isfield(s, group), s.(group) = struct(); end
  for k = 1:numel(p)
    if ~replace && isfield(s.(group), p{k}), error('EigenKleid:addpref:exists', 'addpref: the group ''%s'' already has the preference ''%s''', group, p{k}); end
    s.(group).(p{k}) = value{k};
  end
end
function tf = ispref(group, pref)
  narginchk(1, 2); group = el_prefgroup(group, 'ispref'); s = el_prefs(); tf = isfield(s, group); if nargin < 2, return; end
  p = el_prefnames(pref, 'ispref'); if tf, tf = reshape(isfield(s.(group), p), size(p)); else, tf = false(size(p)); end
end
function rmpref(group, pref)
  narginchk(1, 2); group = el_prefgroup(group, 'rmpref'); p = {}; if nargin > 1, p = el_prefnames(pref, 'rmpref'); end, whole = nargin < 2;
  el_rmprefs(el_prefs(), group, p, whole); el_changeprefs(@(s) el_rmprefs(s, group, p, whole));   % the first call: an error makes no folder
end
function [s, v] = el_rmprefs(s, group, p, whole)
  v = []; if ~isfield(s, group), error('EigenKleid:rmpref:notFound', 'rmpref: there is no group ''%s''', group); end, if whole, s = rmfield(s, group); return; end
  for k = 1:numel(p)
    if ~isfield(s.(group), p{k}), error('EigenKleid:rmpref:notFound', 'rmpref: there is no preference ''%s'' in the group ''%s''', p{k}, group); end
    s.(group) = rmfield(s.(group), p{k});
  end
end
)EL";

// The file is read and written at each use of Data and not mapped. An index on the elements of a vector or of a field
// moves only the part of the file from the first to the last value of its last subscript.
static constexpr const char settingsMemmap[] = R"EL(
classdef memmapfile < handle
  properties (SetAccess = private), Filename = ''; end
  properties, Writable = false; Offset = 0; Format = 'uint8'; Repeat = Inf; end
  properties (Dependent), Data; end
  methods
    function m = memmapfile(file, varargin)
      narginchk(1, Inf); el_check(ischar(file) || isstring(file) && isscalar(file), 'memmapfile', 'the name of the file must be text'); el_check(mod(numel(varargin), 2) == 0, 'memmapfile', 'options must be given as name and value pairs');
      id = fopen(char(file), 'r'); if id < 0, error('EigenKleid:memmapfile:cannotOpen', 'memmapfile: cannot open the file ''%s''', char(file)); end
      f = fopen(id); fclose(id); [ok, a] = fileattrib(f); if ok, f = a.Name; end, m.Filename = f; known = {'Writable', 'Offset', 'Format', 'Repeat'};
      for k = 1:2:numel(varargin)
        j = find(strcmpi(char(varargin{k}), known)); if isempty(j), error('EigenKleid:memmapfile:badOption', 'memmapfile: the option ''%s'' is not known', char(varargin{k})); end, m.(known{j}) = varargin{k+1};
      end
    end
    function set.Writable(m, v), el_check((islogical(v) || isnumeric(v)) && isscalar(v), 'memmapfile', 'Writable must be true or false'); m.Writable = logical(v); end
    function set.Offset(m, v), el_check(isnumeric(v) && isscalar(v) && isreal(v) && v >= 0 && v == fix(v), 'memmapfile', 'Offset must be a nonnegative integer'); m.Offset = double(v); end
    function set.Repeat(m, v), el_check(isnumeric(v) && isscalar(v) && isreal(v) && v >= 1 && v == fix(v), 'memmapfile', 'Repeat must be a positive integer or Inf'); m.Repeat = double(v); end
    function set.Format(m, v)
      if isstring(v) && isscalar(v), v = char(v); end
      if iscell(v)
        el_check(ismatrix(v) && size(v, 2) == 3 && ~isempty(v), 'memmapfile', 'a cell array for Format must have the columns type, size and name'); v(:, [1 3]) = cellfun(@char, v(:, [1 3]), 'UniformOutput', false);
        for k = 1:size(v, 1)
          memmapfile.bytes(v{k, 1}); d = v{k, 2}; el_check(isnumeric(d) && isrow(d) && all(d >= 1 & d == fix(d)), 'memmapfile', 'the size of a field must be a row of positive integers');
          d = double(d); if isscalar(d), d = [d 1]; end, v{k, 2} = d; el_check(isvarname(v{k, 3}), 'memmapfile', 'the name of a field must be a valid variable name');
        end
        el_check(numel(unique(v(:, 3))) == size(v, 1), 'memmapfile', 'the names of the fields must differ');
      else, memmapfile.bytes(v); end
      m.Format = v;
    end
    function v = get.Data(m)
      n = count(m); if ischar(m.Format), v = load(m, 0, m.Format, [n 1]); return; end
      [at, len] = layout(m); f = m.Format; b = reshape(load(m, 0, 'uint8', [n * len 1]), len, n); c = cell(size(f, 1), n);
      for k = 1:size(f, 1), w = memmapfile.bytes(f{k, 1}) * prod(f{k, 2}); for j = 1:n, c{k, j} = reshape(typecast(b(at(k)+1:at(k)+w, j), f{k, 1}), f{k, 2}); end, end
      v = cell2struct(c, f(:, 3)', 1);
    end
    function set.Data(m, v)
      n = count(m); if ischar(m.Format), store(m, 0, m.Format, [n 1], v); return; end
      f = m.Format; el_check(isstruct(v) && numel(v) == n && isequal(sort(fieldnames(v)), sort(f(:, 3))), 'memmapfile', 'the new Data must have the size and the fields of Format'); [at, len] = layout(m);
      for j = 1:n, for k = 1:size(f, 1), store(m, (j - 1) * len + at(k), f{k, 1}, f{k, 2}, v(j).(f{k, 3})); end, end
    end
    function varargout = subsref(m, s)
      if isscalar(s) || ~strcmp(s(1).type, '.') || ~strcmp(s(1).subs, 'Data'), [varargout{1:nargout}] = builtin('subsref', m, s); return; end
      [at, type, d, r] = locate(m, s(2:end)); if isempty(type), v = m.Data; [varargout{1:max(nargout, 1)}] = subsref(v, r); return; end
      if ~isempty(r) && strcmp(r(1).type, '()'), [skip, d, r(1).subs] = memmapfile.part(d, r(1).subs); at = at + skip * memmapfile.bytes(type); end
      v = load(m, at, type, d); if isempty(r), varargout = {v}; else, [varargout{1:max(nargout, 1)}] = subsref(v, r); end
    end
    function m = subsasgn(m, s, v)
      if isscalar(s) || ~strcmp(s(1).type, '.') || ~strcmp(s(1).subs, 'Data'), m = builtin('subsasgn', m, s, v); return; end
      [at, type, d, r] = locate(m, s(2:end)); if isempty(type), x = m.Data; m.Data = subsasgn(x, r, v); return; end
      if ~isempty(r), if strcmp(r(1).type, '()'), [skip, d, r(1).subs] = memmapfile.part(d, r(1).subs); at = at + skip * memmapfile.bytes(type); end, v = subsasgn(load(m, at, type, d), r, v); end, store(m, at, type, d, v);
    end
  end
  methods (Access = private)
    % The position and the class of the elements that the first subscripts select, and the other subscripts; the class is empty when they need all of Data.
    function [at, type, d, r] = locate(m, r)
      at = 0; type = ''; d = []; n = count(m); if ischar(m.Format), type = m.Format; d = [n 1]; return; end, j = 1; q = r;
      if strcmp(q(1).type, '()'), c = q(1).subs; if ~isscalar(c) || ~isnumeric(c{1}) || ~isscalar(c{1}), return; end, j = double(c{1}); q(1) = []; elseif n ~= 1, return; end
      if isempty(q) || ~strcmp(q(1).type, '.') || ~any(j == 1:n), return; end, k = find(strcmp(q(1).subs, m.Format(:, 3))); if isempty(k), return; end
      [f, len] = layout(m); at = (j - 1) * len + f(k); type = m.Format{k, 1}; d = m.Format{k, 2}; r = q(2:end);
    end
    function [at, len] = layout(m), f = m.Format; w = cellfun(@(t, d) memmapfile.bytes(t) * prod(d), f(:, 1), f(:, 2)); at = cumsum([0; w]); len = at(end); at(end) = []; end
    function n = count(m)
      a = dir(m.Filename); el_check(isscalar(a), 'memmapfile', 'the file does not exist any more'); if ischar(m.Format), len = memmapfile.bytes(m.Format); else, [~, len] = layout(m); end
      n = floor((a.bytes - m.Offset) / len); if n < 1 || m.Repeat < Inf && m.Repeat > n, error('EigenKleid:memmapfile:tooSmall', 'memmapfile: the file ''%s'' is too small for Offset, Format and Repeat', m.Filename); end, n = min(n, m.Repeat);
    end
    function v = load(m, at, type, d)
      id = fopen(m.Filename, 'r'); el_check(id >= 0, 'memmapfile', 'cannot open the file'); done = onCleanup(@() fclose(id)); fseek(id, m.Offset + at, 'bof');
      v = fread(id, prod(d), ['*' type]); el_check(numel(v) == prod(d), 'memmapfile', 'cannot read the file'); v = reshape(v, d);
    end
    function store(m, at, type, d, v)
      if ~m.Writable, error('EigenKleid:memmapfile:notWritable', 'memmapfile: Data can only change when Writable is true'); end
      el_check(isa(v, type) && isreal(v) && isequal(size(v), d(1:max([2 find(d ~= 1, 1, 'last')]))), 'memmapfile', 'a new value must have the class and the size of the old one');
      id = fopen(m.Filename, 'r+'); el_check(id >= 0, 'memmapfile', 'cannot open the file to write'); done = onCleanup(@() fclose(id)); fseek(id, m.Offset + at, 'bof'); el_check(fwrite(id, v, type) == numel(v), 'memmapfile', 'cannot write to the file');
    end
  end
  methods (Static, Access = private)
    function n = bytes(type)
      k = find(strcmp(type, {'int8', 'uint8', 'int16', 'uint16', 'int32', 'uint32', 'single', 'int64', 'uint64', 'double'})); el_check(~isempty(k), 'memmapfile', 'the type must be an integer class, single or double'); w = [1 1 2 2 4 4 4 8 8 8]; n = w(k);
    end
    % Only the range of the last subscript c{end} in an array of the size d: the elements before it, its size and the new subscripts.
    function [skip, d, c] = part(d, c)
      skip = 0; n = numel(c); if n == 0 || n == 1 && sum(d ~= 1) > 1, return; end, k = c{end}; if ~isnumeric(k) || isempty(k) || ~isreal(k), return; end
      if n == 1, step = 1; len = prod(d); elseif n > numel(d), return; else, step = prod(d(1:n-1)); len = prod(d(n:end)); end
      k = double(k); lo = min(k(:)); hi = max(k(:)); if ~(lo >= 1 && hi <= len && all(k(:) == fix(k(:)))), return; end
      skip = step * (lo - 1); c{end} = k - lo + 1; len = hi - lo + 1; if n > 1, d = [d(1:n-1) len]; elseif d(1) ~= 1, d = [len 1]; else, d = [1 len]; end
    end
  end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibrarySettings_H
