// Eigenkleid: help for the functions of the user, and functions with older names, in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryHelp_H
#define Eigenkleid_LibraryHelp_H

namespace Eigenkleid {
namespace internal {

// ---- help ----
static constexpr const char helpText[] = R"EL(
% The first comment of a file, function, class, method or property; h = help(name) returns the text.
function varargout = help(name)
  narginchk(0, 1);
  if nargin == 0, t = ['help name shows the first comment of a function, script or class of a file. Other forms of the' newline 'name are class.method, class.property, @class/method, package.function, file>localfunction and' newline 'the name of a folder with a file Contents.m.' newline]; if nargout > 0, varargout = {t}; else, fprintf('%s', t); end, return; end
  el_check(el_istext(name), 'help', 'the name must be text'); name = strtrim(char(name)); [t, kind, file] = el_helpfor(name); if isempty(kind), error('Eigenkleid:help:notFound', 'help: ''%s'' not found', name); end
  if isempty(t), if strcmp(kind, 'script') || strcmp(kind, 'folder'), error('Eigenkleid:help:notDocumented', 'help: ''%s'' is not documented', name); end, t = ['undocumented ' kind ': ' name newline]; end
  if nargout > 0, varargout = {t}; elseif isempty(file), fprintf('%s', t); else, s = 'from'; if strcmp(kind, 'folder'), s = 'with'; end, fprintf('''%s'' is a %s %s the file %s\n\n%s\n', name, kind, s, file, t); end
end
function varargout = doc(varargin), if nargout > 0, varargout = {help(varargin{:})}; else, help(varargin{:}); end, end
% The text, what the name stands for ('' when it is not found), and the file.
function [t, kind, file] = el_helpfor(name)
  t = ''; kind = ''; file = ''; member = ''; k = find(name == '>', 1); only = false; if isempty(name), return; end
  if ~isempty(k), member = name(k+1:end); name = name(1:k-1); only = true;
  elseif name(1) == '@' && any(name == '/'), for d = el_helpfolders(), f = fullfile(d{1}, [name '.m']); if isfile(f), file = f; break; end, end, if isempty(file), return; end, [t, kind] = el_helpin(file, ''); return; end
  % class.member or class/member goes first, so that c.m can be the method m of the class c.
  if ~only, k = find(name == '.' | name == '/', 1, 'last'); if ~isempty(k) && k > 1, f = el_helpfile(name(1:k-1)); if ~isempty(f) && el_isclassfile(f), [t, kind, g] = el_helpmember(f, name(k+1:end)); if ~isempty(kind), file = g; return; end, end, end, end
  file = el_helpfile(name);
  if isempty(file)
    if isfolder(name), d = {name}; else, d = {}; for p = el_helpfolders(), if isfolder(fullfile(p{1}, name)), d = {fullfile(p{1}, name)}; break; end, end, end, if ~isempty(d) && ~only && isfile(fullfile(d{1}, 'Contents.m')), file = fullfile(d{1}, 'Contents.m'); t = el_helpin(file, ''); kind = 'folder'; return; end
    if ~only && isvarname(name) && any(exist(name) == [2 5]), t = ['''' name ''' is a library function of Eigenkleid' newline]; kind = 'function'; end, return;
  end
  if isempty(member), [t, kind] = el_helpin(file, ''); else, [t, kind, file] = el_helpmember(file, member); end
end
% A method can have its own file in the folder of its class.
function [t, kind, file] = el_helpmember(file, member)
  p = fileparts(file); [~, q] = fileparts(p); f = fullfile(p, [member '.m']); if ~isempty(q) && q(1) == '@' && isfile(f), file = f; t = el_helpin(f, ''); kind = 'function'; else, [t, kind] = el_helpin(file, member); end
end
% The file for which(name), for the names of methods, properties and local functions.
function f = el_helpwhich(name), [~, kind, f] = el_helpfor(name); if isempty(kind) || strcmp(kind, 'folder'), f = ''; end, end
function d = el_helpfolders(), d = [{pwd} strsplit(path, pathsep)]; d = d(~cellfun(@isempty, d)); end
% The file of a function, script or class; a.b.c can be c in the package a.b.
function f = el_helpfile(name)
  f = ''; if numel(name) > 2 && strcmp(name(end-1:end), '.m'), if isfile(name), f = which(name); if isempty(f), f = name; end, return; end, f = el_helpfile(name(1:end-2)); return; end
  p = strsplit(name, '.'); if ~all(cellfun(@isvarname, p)), return; end, q = [strcat('+', p(1:end-1)) {''}]; q = fullfile(q{:});
  for d = el_helpfolders(), for c = {fullfile(d{1}, q, ['@' p{end}], [p{end} '.m']), fullfile(d{1}, q, [p{end} '.m'])}, if isfile(c{1}), f = c{1}; return; end, end, end
  if isscalar(p), w = which(name); if numel(w) > 2 && strcmp(w(end-1:end), '.m') && isfile(w) && ~el_intoolbox(w), f = w; end, end
end
function l = el_helplines(file), l = regexp(regexprep(fileread(file), '\r\n?', '\n'), '\n', 'split'); end
% The number of the first line with code; 0 without one.
function k = el_helpcode(l)
  k = 0; n = 0; for j = 1:numel(l), s = strtrim(l{j}); if any(strcmp(s, {'%{', '#{'})), n = n + 1; elseif n > 0, n = n - any(strcmp(s, {'%}', '#}'})); elseif ~isempty(s) && ~any(s(1) == '%#'), k = j; return; end, end
end
function tf = el_isclassfile(file)
  l = el_helplines(file); k = el_helpcode(l); [p, n] = fileparts(file); [~, d] = fileparts(p); tf = k > 0 && ~isempty(regexp(l{k}, '^\s*classdef\b', 'once')) || strcmp(d, ['@' n]);
end
% The comment that starts at the line k or after empty lines, without its signs, and the line after it.
function [t, k] = el_helpblock(l, k)
  t = ''; while k <= numel(l) && isempty(strtrim(l{k})), k = k + 1; end, if k > numel(l), return; end, s = strtrim(l{k});
  if any(strcmp(s, {'%{', '#{'})), k = k + 1; while k <= numel(l) && ~any(strcmp(strtrim(l{k}), {'%}', '#}'})), t = [t l{k} newline]; k = k + 1; end, k = k + 1; return; end
  while k <= numel(l), s = regexp(l{k}, '^\s*[%#]+(.*)$', 'tokens', 'once'); if isempty(s), return; end, t = [t s{1} newline]; k = k + 1; end
end
% A note on the copyright is not help.
function [t, k] = el_helpfirst(l, k), [t, k] = el_helpblock(l, k); if ~isempty(regexp(t, '^\s*(Copyright|Author)\b', 'once')), [t, k] = el_helpblock(l, k); end, end
% The line after a statement that starts at the line k.
function k = el_helpafter(l, k), while k < numel(l) && ~isempty(regexp(regexprep(l{k}, '%.*$', ''), '\.\.\.\s*$', 'once')), k = k + 1; end, k = k + 1; end
function [t, kind] = el_helpin(file, member)
  l = el_helplines(file); c = el_helpcode(l); word = ''; if c > 0, word = regexp(l{c}, '^\s*(function|classdef)\b', 'tokens', 'once'); if ~isempty(word), word = word{1}; end, end
  if isempty(member)
    if c == 0, t = el_helpfirst(l, 1); else, t = el_helpfirst(l(1:c-1), 1); end, if isempty(t) && ~isempty(word), t = el_helpfirst(l, el_helpafter(l, c)); end, kind = 'script'; if strcmp(word, 'function'), kind = 'function'; elseif strcmp(word, 'classdef'), kind = 'class'; end, return;
  end
  t = ''; kind = ''; e = regexptranslate('escape', member);
  for k = find(~cellfun(@isempty, regexp(l, ['^\s*function\s+([^=(%#]*=\s*)?' e '\s*(\(|$|[;,%#])'], 'once'))), kind = 'function'; t = el_helpblock(l, el_helpafter(l, k)); if isempty(t), t = el_helpabove(l, k); end, if ~isempty(t), return; end, end
  if ~isempty(kind) || ~strcmp(word, 'classdef'), return; end, inside = false;
  for k = 1:numel(l)
    if ~isempty(regexp(l{k}, '^\s*properties\b', 'once')), inside = true; elseif inside && ~isempty(regexp(l{k}, '^\s*end(properties)?\b', 'once')), inside = false;
    elseif inside && ~isempty(regexp(l{k}, ['^\s*' e '(\s|=|;|%|#|$)'], 'once')), kind = 'property'; t = el_helpabove(l, k); if isempty(t), s = regexp(l{k}, '[%#]+(.*)$', 'tokens', 'once'); if ~isempty(s), t = [s{1} newline]; end, end, return; end
  end
end
% The comment lines directly above the line k.
function t = el_helpabove(l, k), j = k; while j > 1 && ~isempty(regexp(l{j-1}, '^\s*[%#]', 'once')), j = j - 1; end, t = el_helpblock([l(j:k-1) {'x'}], 1); end
)EL";

// ---- older names ----
static constexpr const char helpOldNames[] = R"EL(
% The message of narginchk as a value, empty for a good number of arguments.
function m = nargchk(least, most, n, form)
  narginchk(3, 4); if nargin < 4, form = 'string'; end, el_check(el_istext(form) && any(strcmpi(form, {'string', 'struct'})), 'nargchk', 'the form must be string or struct'); el_check(isnumeric(least) && isnumeric(most) && isnumeric(n) && isscalar(least) && isscalar(most) && isscalar(n), 'nargchk', 'the numbers must be scalars'); el_check(least <= most, 'nargchk', 'the least number must not be above the largest one');
  m = ''; id = ''; if n < least, m = 'not enough input arguments'; id = 'Eigenkleid:nargchk:notEnoughInputs'; elseif n > most, m = 'too many input arguments'; id = 'Eigenkleid:nargchk:tooManyInputs'; end
  if strcmpi(form, 'struct'), if isempty(m), m = repmat(struct('message', '', 'identifier', ''), 0, 1); else, m = struct('message', m, 'identifier', id); end, end
end
function s = str2mat(varargin), narginchk(1, Inf); s = char(varargin{:}); end
function s = setstr(x), narginchk(1, 1); s = char(x); end
function tf = isequalwithequalnans(varargin), narginchk(2, Inf); tf = isequaln(varargin{:}); end
function y = flipdim(x, varargin), narginchk(1, 2); y = flip(x, varargin{:}); end
% Valid names that differ from each other and from the names in used.
function v = genvarname(names, used)
  narginchk(1, 2); el_check(el_istext(names) || iscellstr(names) || isstring(names), 'genvarname', 'the names must be text'); if nargin < 2, used = {}; end, el_check(el_istext(used) || iscellstr(used) || isstring(used) || isempty(used), 'genvarname', 'the used names must be text'); if isempty(used), used = {}; end
  c = cellstr(names); used = reshape(cellstr(used), 1, []); v = cell(size(c));
  for k = 1:numel(c)
    n = regexprep(c{k}, '\W', '_'); if isempty(n), n = 'x'; elseif iskeyword(n), n = ['x' upper(n(1)) n(2:end)]; elseif ~isletter(n(1)), n = ['x' n]; end, b = n; j = 0; if any(b(end) == '0':'9'), b = [b '_']; end, while any(strcmp(n, used)), j = j + 1; n = sprintf('%s%d', b, j); end, v{k} = n; used{end+1} = n;
  end
  if ~iscell(names), if ischar(names), v = v{1}; else, v = string(v); end, end
end
% As textscan, with one output for each field.
function varargout = strread(s, varargin), narginchk(1, Inf); el_check(ischar(s) || isstring(s) && isscalar(s), 'strread', 'the first argument must be text'); a = varargin; if isempty(a) || isempty(a{1}), a{1} = '%f'; end, c = textscan(char(s), a{:}); el_check(max(nargout, 1) <= numel(c), 'strread', 'there are more outputs than fields'); varargout = c(1:max(nargout, 1)); end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryHelp_H
