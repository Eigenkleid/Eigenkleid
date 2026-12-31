// EigenKleid: input of the user, reports of scripts and other functions for the system in the interpreted language.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibrarySystemScript_H
#define EigenKleid_LibrarySystemScript_H

namespace EigenKleid {
namespace internal {

static constexpr const char systemFunctions[] = R"EL(
% ---- questions ----
% The value of the expression that the user types, in the workspace of the caller, or the text with 's'.
function x = input(prompt, kind)
  narginchk(1, 2); el_check(el_istext(prompt), 'input', 'the prompt must be a text'); el_check(nargin < 2 || el_istext(kind) && strcmp(kind, 's'), 'input', 'the second argument must be ''s'''); s = el_askline(char(prompt), 'input'); if nargin > 1, x = s; return; end, t = strtrim(s); if ~isempty(t) && t(end) == ';', t = strtrim(t(1:end-1)); end, if isempty(t), x = []; return; end
  n = regexp(t, '^([A-Za-z]\w*)\s*=(?!=)', 'tokens', 'once'); if isempty(n), x = evalin('caller', t); else, evalin('caller', [t ';']); x = evalin('caller', n{1}); end
end
function s = el_askline(prompt, name), [s, ok] = el_readline(prompt, name); if ~ok, error(['EigenKleid:' name ':end'], '%s: the input has ended', name); end, if isempty(s), s = ''; end, end
% Runs the commands of the user in the workspace of the caller until return or dbcont, or until the input ends.
function keyboard(prompt)
  if nargin < 1, prompt = 'K>> '; end, el_check(el_istext(prompt), 'keyboard', 'the prompt must be a text');
  while true
    [s, ok] = el_readline(char(prompt), 'keyboard'); s = strtrim(s); if ~ok || any(strcmp(regexprep(s, '\s*;$', ''), {'return', 'dbcont', 'dbquit'})), break; end, if isempty(s), continue; end, try, evalin('caller', s); catch e, fprintf(2, 'error: %s\n', e.message); end
  end
end
% The number of the choice, or 0 for an answer that is none.
function k = menu(title, varargin)
  narginchk(2, Inf); el_check(el_istext(title), 'menu', 'the title must be a text'); c = varargin; if isscalar(c) && (iscell(c{1}) || isstring(c{1})), c = cellstr(c{1}); end, el_check(~isempty(c) && all(cellfun(@el_istext, c)), 'menu', 'the choices must be texts');
  fprintf('%s\n', title); for k = 1:numel(c), fprintf('  [%2d] %s\n', k, c{k}); end, k = str2double(el_askline(sprintf('\nSelect a number: '), 'menu')); if ~(isreal(k) && k >= 1 && k <= numel(c) && k == fix(k)), warning('EigenKleid:menu:badChoice', 'menu: the answer is not one of the numbers'); k = 0; end
end
% ---- clipboard, commands and plans ----
function varargout = clipboard(action, x)
  narginchk(1, 2); el_check(el_istext(action) && any(strcmpi(action, {'copy', 'paste'})), 'clipboard', 'the action must be copy or paste'); if strcmpi(action, 'paste'), s = el_clipboard(false, ''); if isempty(s), s = ''; end, varargout = {s}; return; end
  el_check(nargin == 2, 'clipboard', 'the data is missing'); if ischar(x) && size(x, 1) < 2, s = x; elseif el_istext(x), s = strjoin(cellstr(x), newline); else, s = mat2str(x); end, el_clipboard(true, s); varargout = {};
end
% Runs a command only on Windows.
function [s, r] = dos(cmd, varargin), narginchk(1, 2); el_check(el_istext(cmd), 'dos', 'the command must be a text'); if ispc, [s, r] = system(char(cmd), varargin{:}); else, s = 1; r = ''; end, if nargout < 1, clear('s'); end, end
% The transforms here have no plans: the settings are kept, but change nothing.
function varargout = fftw(name, v)
  persistent plan n; if isempty(plan), plan = 'estimate'; n = 1; end, narginchk(1, 2); el_check(el_istext(name) && any(strcmpi(name, {'planner', 'dwisdom', 'swisdom', 'threads'})), 'fftw', 'the first argument must be planner, dwisdom, swisdom or threads');
  switch lower(char(name))
    case 'planner', old = plan; if nargin > 1, el_check(el_istext(v) && any(strcmpi(v, {'estimate', 'measure', 'patient', 'exhaustive', 'hybrid'})), 'fftw', 'the method must be estimate, measure, patient, exhaustive or hybrid'); plan = lower(char(v)); end
    case 'threads', old = n; if nargin > 1, el_check(isnumeric(v) && isscalar(v) && isreal(v) && v >= 1 && v == fix(v), 'fftw', 'the number of threads must be a positive integer'); n = double(v); end
    otherwise, old = ''; if nargin > 1, el_check(isempty(v), 'fftw', 'wisdom of FFTW cannot be used'); end
  end, if nargin < 2 || nargout > 0, varargout = {old}; else, varargout = {}; end
end
% ---- profiles and reports ----
% The n functions that need the most time.
function profshow(p, n)
  if nargin < 1, p = profile('info'); elseif isnumeric(p), n = p; p = profile('info'); if nargin > 1, error('EigenKleid:profshow:badInput', 'profshow: a profile and a number are the arguments'); end, end, if ~exist('n', 'var'), n = 20; end, el_check(isnumeric(n) && isscalar(n) && isreal(n) && n > 0 && n == fix(n), 'profshow', 'the number must be a positive integer'); el_check(isstruct(p) && all(isfield(p, {'FunctionTable', 'Hierarchical'})), 'profshow', 'a profile is needed');
  t = p.FunctionTable; if isempty(t), fprintf('The profile is empty.\n'); return; end, s = zeros(1, numel(t)); s = el_profself(p.Hierarchical, s); [s, o] = sort(s, 'descend'); n = min(n, numel(o)); w = max([8, cellfun(@numel, {t(o(1:n)).FunctionName})]);
  h = sprintf('%4s %*s %4s %12s %10s %12s', '#', w, 'Function', 'Attr', 'Time (s)', 'Time (%)', 'Calls'); fprintf('%s\n%s\n', h, repmat('-', 1, numel(h))); a = {'', 'R'}; for k = 1:n, q = t(o(k)); fprintf('%4d %*s %4s %12.3f %10.2f %12d\n', o(k), w, q.FunctionName, a{q.IsRecursive + 1}, s(k), 100 * s(k) / max(sum(s), realmin), q.NumCalls); end
end
function s = el_profself(h, s), for k = 1:numel(h), s(h(k).Index) = s(h(k).Index) + h(k).SelfTime; s = el_profself(h(k).Children, s); end, end
% Runs a script and writes a page with its text, code and output. Text comes from the comments after %%.
function page = publish(file, varargin)
  narginchk(1, Inf); a = varargin; if isscalar(a) && el_istext(a{1}), a = [{'format'} a]; end, o = struct('format', 'html', 'outputDir', '', 'evalCode', true, 'showCode', true, 'catchError', true, 'codeToEvaluate', '', 'maxOutputLines', Inf); if isscalar(a) && isstruct(a{1}), q = a{1}; a = [fieldnames(q) struct2cell(q)].'; a = a(:).'; end, el_check(mod(numel(a), 2) == 0, 'publish', 'options must be given as name and value pairs');
  unused = {'stylesheet', 'createThumbnail', 'figureSnapMethod', 'imageFormat', 'maxHeight', 'maxWidth', 'useNewFigure'}; n = fieldnames(o); for k = 1:2:numel(a), el_check(el_istext(a{k}), 'publish', 'the name of an option must be a text'); j = strcmpi(n, a{k}); if any(j), o.(n{j}) = a{k+1}; else, el_check(any(strcmpi(unused, a{k})), 'publish', ['the option ' char(a{k}) ' is not known']); end, end, el_check(strcmpi(o.format, 'html'), 'publish', 'only the format html is supported');
  el_check(el_istext(file) && strlength(file) > 0, 'publish', 'the name of a script is needed'); file = char(file); [d, name, x] = fileparts(file); el_check(isempty(x) || strcmp(x, '.m'), 'publish', 'the file must be a script'); if ~isfile(file), f = fullfile(d, [name '.m']); if ~isfile(f), f = which(name); end, el_check(isfile(f), 'publish', ['the file ' file ' does not exist']); file = f; end, code = strrep(fileread(file), char(13), ''); if isempty(d), d = fileparts(file); end, if isempty(d), d = pwd; end, if isempty(o.outputDir), o.outputDir = fullfile(d, 'html'); end, if ~isfolder(o.outputDir), mkdir(o.outputDir); end
  line = strsplit(code, newline, 'CollapseDelimiters', false); f = find(~cellfun(@isempty, regexp(line, '^\s*function\>', 'once')), 1); el_check(isempty(f) || f > 1 && ~all(cellfun(@(s) isempty(strtrim(s)) || s(find(s ~= ' ', 1)) == '%', line(1:f-1))), 'publish', 'the file must be a script, not a function'); if ~isempty(f), if o.evalCode, evalin('base', strjoin(line(f:end), newline)); end, own = line(f:end); line = line(1:f-1); else, own = {}; end
  at = find(~cellfun(@isempty, regexp(line, '^\s*%%(\s|$)', 'once'))); at = unique([1 at numel(line)+1]); part = struct('title', {}, 'text', {}, 'code', {}, 'out', {});
  if o.evalCode && ~isempty(o.codeToEvaluate), evalin('base', char(o.codeToEvaluate)); end
  for k = 1:numel(at) - 1
    c = line(at(k):at(k+1)-1); p = struct('title', '', 'text', {{}}, 'code', '', 'out', ''); if ~isempty(c) && ~isempty(regexp(c{1}, '^\s*%%(\s|$)', 'once')), p.title = strtrim(regexprep(c{1}, '^\s*%%', '')); c(1) = []; m = 0; while m < numel(c) && ~isempty(regexp(c{m+1}, '^\s*%', 'once')), m = m + 1; end, p.text = regexprep(c(1:m), '^\s*%', ''); c(1:m) = []; end
    while ~isempty(c) && isempty(strtrim(c{1})), c(1) = []; end, while ~isempty(c) && isempty(strtrim(c{end})), c(end) = []; end, p.code = strjoin(c, newline); if o.evalCode && ~isempty(p.code), [p.out, e] = el_publishrun(p.code); if ~isempty(e), if ~o.catchError, rethrow(e); end, p.out = [p.out 'error: ' e.message newline]; end, q = strsplit(p.out, newline, 'CollapseDelimiters', false); if numel(q) > o.maxOutputLines + 1, p.out = [strjoin(q(1:o.maxOutputLines), newline) newline '...' newline]; end, if ~isempty(e), part(end+1) = p; break; end, end, part(end+1) = p;
  end
  if ~isempty(own), part(end+1) = struct('title', '', 'text', {{}}, 'code', strjoin(own, newline), 'out', ''); end
  title = name; if ~isempty(part) && ~isempty(part(1).title), title = part(1).title; end, h = {'<!DOCTYPE html>', '<html><head><meta charset="utf-8">', ['<title>' el_html(title) '</title>'], '<style>body{font-family:sans-serif;max-width:60em;margin:2em auto;padding:0 1em}pre{padding:.6em;overflow:auto}pre.code{background:#f3f3f3}pre.output{color:#555}</style></head><body>'};
  if sum(~cellfun(@isempty, {part.title})) > 2, h{end+1} = '<ul>'; for k = 2:numel(part), if ~isempty(part(k).title), h{end+1} = sprintf('<li><a href="#s%d">%s</a></li>', k, el_html(part(k).title)); end, end, h{end+1} = '</ul>'; end
  for k = 1:numel(part), p = part(k); if ~isempty(p.title), h{end+1} = sprintf('<h%d id="s%d">%s</h%d>', 1 + (k > 1), k, el_markup(p.title), 1 + (k > 1)); end, h = [h el_paragraphs(p.text)]; if o.showCode && ~isempty(p.code), h{end+1} = ['<pre class="code">' el_html(p.code) '</pre>']; end, if ~isempty(strtrim(p.out)), h{end+1} = ['<pre class="output">' el_html(regexprep(p.out, '\s+$', '')) '</pre>']; end, end
  h = [h {['<!--' newline '##### SOURCE BEGIN #####'], strrep(regexprep(code, '\n$', ''), '--', '-&#45;'), '##### SOURCE END #####', '-->', '</body></html>', ''}]; page = fullfile(o.outputDir, [name '.html']); f = fopen(page, 'w'); el_check(f >= 0, 'publish', ['the file ' page ' cannot be written']); fwrite(f, unicode2native(strjoin(h, newline), 'UTF-8')); fclose(f);
end
function [el_out, el_e] = el_publishrun(code), el_e = []; el_out = ''; try, el_out = evalin('base', ['evalc(''' strrep(code, '''', '''''') ''')']); catch el_e, end, end
function s = el_html(s), s = strrep(strrep(strrep(s, '&', '&amp;'), '<', '&lt;'), '>', '&gt;'); end
% *bold*, _slanted_, |code| and <address text>.
function s = el_markup(s)
  s = regexprep(el_html(s), '&lt;(https?://[^\s&]+)\s+([^&]+)&gt;', '<a href="$1">$2</a>'); s = regexprep(s, '&lt;(https?://[^\s&]+)&gt;', '<a href="$1">$1</a>'); s = regexprep(s, '(^|\W)\*(\S|\S[^*]*\S)\*(?=\W|$)', '$1<b>$2</b>'); s = regexprep(s, '(^|\W)_(\S|\S[^_]*\S)_(?=\W|$)', '$1<i>$2</i>'); s = regexprep(s, '(^|\W)\|(\S|\S[^|]*\S)\|(?=\W|$)', '$1<code>$2</code>');
end
% Paragraphs between empty lines; lists start with * or #, and lines with two more spaces stay as they are.
function h = el_paragraphs(t)
  h = {}; k = 1; n = numel(t);
  while k <= n
    if isempty(strtrim(t{k})), k = k + 1; continue; end, j = k; while j < n && ~isempty(strtrim(t{j+1})), j = j + 1; end, b = t(k:j); k = j + 1; s = strtrim(b{1});
    if strcmpi(s, '<html>'), e = find(strcmpi(strtrim(b), '</html>'), 1); if isempty(e), e = numel(b) + 1; end, h = [h b(2:e-1)];
    elseif all(strncmp(b, '   ', 3)), h{end+1} = ['<pre>' el_html(strjoin(cellfun(@(q) q(4:end), b, 'UniformOutput', false), newline)) '</pre>'];
    elseif numel(s) > 1 && any(s(1) == '*#') && s(2) == ' ', g = {'ul', 'ol'}; g = g{1 + (s(1) == '#')}; h{end+1} = ['<' g '>']; i = {}; for q = b, w = strtrim(q{1}); if numel(w) > 1 && w(1) == s(1) && w(2) == ' ', i{end+1} = strtrim(w(2:end)); else, i{end} = [i{end} ' ' w]; end, end, for q = i, h{end+1} = ['<li>' el_markup(q{1}) '</li>']; end, h{end+1} = ['</' g '>'];
    else, h{end+1} = ['<p>' el_markup(strjoin(strtrim(b), ' ')) '</p>']; end
  end
end
% The code of a page that publish made.
function varargout = grabcode(file)
  narginchk(1, 1); el_check(el_istext(file), 'grabcode', 'the name of a page is needed'); file = char(file); if isempty(regexp(file, '^\w+://', 'once')), s = fileread(file); else, s = urlread(file); end, c = regexp(s, '##### SOURCE BEGIN #####\r?\n(.*?)\r?\n?##### SOURCE END #####', 'tokens', 'once'); el_check(~isempty(c), 'grabcode', 'the page has no code'); c = [strrep(c{1}, '-&#45;', '--') newline]; if nargout > 0, varargout = {c}; else, fprintf('%s', c); end
end
)EL";

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibrarySystemScript_H
