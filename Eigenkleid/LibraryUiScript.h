// Eigenkleid: dialogs written in the interpreted language, on top of LibraryUi.h.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryUiScript_H
#define Eigenkleid_LibraryUiScript_H

namespace Eigenkleid {
namespace internal {

static constexpr const char uiFunctions[] = R"EL(
function tf = el_uitext(s), tf = ischar(s) || isstring(s) || iscellstr(s); end
% Changes one cell of the data of a table. A text becomes a value of the kind of the column.
function [d, old, new] = el_uiedit(d, r, c, v, kind)
  t = istable(d); if t, n = d.Properties.VariableNames{c}; x = d.(n); else, x = d(:, c); end
  if iscell(x), old = x{r}; else, old = x(r); end, text = ischar(v) || isstring(v); if text, v = char(v); end
  if islogical(old) || strcmp(kind, 'logical'), if text, new = any(strcmpi(v, {'1', 'true', 'on'})); else, new = v ~= 0; end
  elseif strcmp(kind, 'number') || isnumeric(old) && ~isempty(old), if text, new = str2double(v); else, new = double(v); end, if isnumeric(old) && ~isempty(old), new = cast(new, class(old)); end
  elseif isstring(old), new = string(v); elseif text, new = v; else, new = num2str(v); end
  if iscell(x), x{r} = new; else, x(r) = new; end, if t, d.(n) = x; else, d(:, c) = x; end
end
% ---- files ----
% Splits the arguments (filter, title, start, 'MultiSelect', value) of the file dialogs.
function [p, n, t, s, m] = el_uifilter(name, a)
  k = find(cellfun(@(q) (ischar(q) || isstring(q)) && strcmpi(q, 'MultiSelect'), a), 1); m = false;
  if ~isempty(k), el_check(k < numel(a) && any(strcmpi(a{k+1}, {'on', 'off'})), name, 'MultiSelect must be on or off'); m = strcmpi(a{k+1}, 'on'); a(k:k+1) = []; end
  el_check(numel(a) < 4, name, 'too many input arguments'); p = {}; n = {}; s = ''; t = 'Select a file'; if strcmp(name, 'uiputfile'), t = 'Save as'; end
  if numel(a) > 1 && ~isempty(a{2}), el_check(ischar(a{2}) || isstring(a{2}), name, 'the title must be text'); t = char(a{2}); end
  if numel(a) > 2 && ~isempty(a{3}), el_check(ischar(a{3}) || isstring(a{3}), name, 'the start must be text'); s = char(a{3}); end
  if ~isempty(a) && ~isempty(a{1})
    f = a{1}; el_check(el_uitext(f), name, 'the filter must be text or a cell array of texts'); if isstring(f), f = cellstr(f); end
    if ischar(f)
      if any(f == '*') || any(f == '?') || strncmp(f, '.', 1) && numel(f) > 1 && ~any(f == '/'), [q, b, e] = fileparts(f); p = {[b e]}; if ~isempty(q) && isempty(s), s = [q '/']; end, if strncmp(p{1}, '.', 1), p{1} = ['*' p{1}]; end
      else, if isempty(s), s = f; end, [~, ~, e] = fileparts(f); if ~isempty(e), p = {['*' e]}; end, end
    else
      el_check(ismatrix(f) && size(f, 2) < 3 || isvector(f), name, 'the filter needs one or two columns'); if size(f, 2) == 2, p = f(:, 1); n = f(:, 2); else, p = f(:); end
    end
    if isempty(n), n = p; end
  end
  if ~isempty(p) && ~any(strcmp(p, '*')) && ~any(strcmp(p, '*.*')), p = [p(:); {'*'}]; n = [n(:); {'All files'}]; end
end
function [f, d, i] = el_uifiles(q, i, m)
  if isempty(q), f = 0; d = 0; i = 0; return; end
  f = cell(1, numel(q)); for k = 1:numel(q), [d, b, e] = fileparts(q{k}); f{k} = [b e]; end, if isempty(d), d = pwd; end, if d(end) ~= '/', d = [d '/']; end, if ~m || isscalar(f), f = f{1}; end
end
function [f, d, i] = uigetfile(varargin), [p, n, t, s, m] = el_uifilter('uigetfile', varargin); [q, i] = el_uifile('uigetfile', t, s, m, p, n); [f, d, i] = el_uifiles(q, i, m); end
function [f, d, i] = uiputfile(varargin), [p, n, t, s] = el_uifilter('uiputfile', varargin); [q, i] = el_uifile('uiputfile', t, s, false, p, n); [f, d, i] = el_uifiles(q, i, false); end
function d = uigetdir(s, t)
  if nargin < 1 || isempty(s), s = pwd; end, if nargin < 2, t = 'Select a folder'; end
  % Without a display nobody can select a folder, which is the same as a cancelled dialog.
  try, q = el_uifile('uigetdir', t, s, false, {}, {}); catch e, if ~strcmp(e.identifier, 'Eigenkleid:ui:noDisplay'), rethrow(e); end, q = {}; end, if isempty(q), d = 0; else, d = q{1}; if numel(d) > 1 && d(end) == '/', d(end) = ''; end, end
end
% ---- questions ----
function c = inputdlg(prompt, name, n, d, varargin)
  if nargin < 1 || isempty(prompt), prompt = {'Input:'}; end, if nargin < 2 || isempty(name), name = ' '; end, if nargin < 3 || isempty(n), n = 1; end, if nargin < 4, d = {}; end
  el_check(el_uitext(prompt), 'inputdlg', 'the prompts must be text'); prompt = cellstr(prompt); el_check(ischar(name) || isstring(name), 'inputdlg', 'the title must be text'); el_check(isnumeric(n), 'inputdlg', 'the numbers of lines must be numbers');
  el_check(isempty(d) || el_uitext(d), 'inputdlg', 'the defaults must be text'); if ~isempty(d), d = cellstr(d); el_check(numel(d) == numel(prompt), 'inputdlg', 'one default for each prompt is needed'); end
  if isrow(n) && ~isscalar(n) && numel(n) == 2 || size(n, 2) == 2, n = n(:, 1); end, if isscalar(n), n = repmat(n, numel(prompt), 1); end, c = el_uiinput(prompt, char(name), double(n(:)), d);
end
function [s, ok] = listdlg(varargin)
  el_check(nargin > 0 && mod(nargin, 2) == 0, 'listdlg', 'names and values must come in pairs'); o = struct('ListString', {{}}, 'SelectionMode', 'multiple', 'ListSize', [160 300], 'InitialValue', 1, 'Name', '', 'PromptString', {{}}, 'OKString', 'OK', 'CancelString', 'Cancel', 'uh', 0, 'fus', 0, 'ffs', 0); f = fieldnames(o);
  for k = 1:2:nargin, el_check(ischar(varargin{k}) || isstring(varargin{k}), 'listdlg', 'a name must be text'); j = find(strcmpi(f, varargin{k})); el_check(~isempty(j), 'listdlg', ['unknown option ' char(varargin{k})]); o.(f{j}) = varargin{k+1}; end
  el_check(~isempty(o.ListString) && el_uitext(o.ListString), 'listdlg', 'ListString is needed'); el_check(any(strcmpi(o.SelectionMode, {'single', 'multiple'})), 'listdlg', 'SelectionMode must be single or multiple');
  [s, ok] = el_uilist(cellstr(o.ListString), o.Name, o.PromptString, strcmpi(o.SelectionMode, 'multiple'), o.InitialValue, o.ListSize, o.OKString, o.CancelString);
end
% ---- messages ----
function varargout = msgbox(m, t, icon, varargin)
  el_check(nargin > 0 && el_uitext(m), 'msgbox', 'the message must be text'); a = varargin; mode = 'nonmodal'; if nargin < 2, t = ''; end, if nargin < 3, icon = 'none'; end
  if isstruct(icon), a = {icon}; icon = 'none'; end, if any(strcmpi(icon, {'modal', 'non-modal', 'nonmodal', 'replace'})), mode = icon; icon = 'none'; end
  el_check(el_uitext(t), 'msgbox', 'the title must be text'); el_check((ischar(icon) || isstring(icon)) && any(strcmpi(icon, {'none', 'help', 'warn', 'error', 'custom', ''})), 'msgbox', 'unknown icon');
  if strcmpi(icon, 'custom'), el_check(~isempty(a) && (isnumeric(a{1}) || islogical(a{1})), 'msgbox', 'the picture of the icon is needed'); a(1:min(2, end)) = []; end, el_check(numel(a) < 2, 'msgbox', 'too many inputs');
  if ~isempty(a), mode = a{end}; end, if isstruct(mode), if isfield(mode, 'WindowStyle'), mode = mode.WindowStyle; else, mode = 'nonmodal'; end, end, h = el_uimessage(m, t, icon, mode); if nargout > 0, varargout = {h}; end
end
function varargout = el_uinote(icon, m, t, a), el_check(el_uitext(m) && el_uitext(t), 'msgbox', 'the message and the title must be text'); mode = 'nonmodal'; if ~isempty(a), mode = a{1}; end, if isstruct(mode), if isfield(mode, 'WindowStyle'), mode = mode.WindowStyle; else, mode = 'nonmodal'; end, end, h = el_uimessage(m, t, icon, mode); if nargout > 0, varargout = {h}; end, end
function varargout = errordlg(m, t, varargin), if nargin < 1, m = 'This is the default error.'; end, if nargin < 2, t = 'Error Dialog'; end, [varargout{1:nargout}] = el_uinote('error', m, t, varargin); end
function varargout = warndlg(m, t, varargin), if nargin < 1, m = 'This is the default warning.'; end, if nargin < 2, t = 'Warning Dialog'; end, [varargout{1:nargout}] = el_uinote('warn', m, t, varargin); end
function varargout = helpdlg(m, t, varargin), if nargin < 1, m = 'This is the default help.'; end, if nargin < 2, t = 'Help Dialog'; end, [varargout{1:nargout}] = el_uinote('help', m, t, varargin); end
% Moves a figure to an edge or a corner of the screen, to the center, by a distance in pixels from the edges, or into the screen.
function movegui(varargin)
  a = varargin; f = []; if ~isempty(a) && isscalar(a{1}) && isgraphics(a{1}), f = ancestor(a{1}, 'figure'); a(1) = []; end, if isempty(f), f = gcf; end, p = 'onscreen'; if ~isempty(a) && (el_istext(a{1}) || isnumeric(a{1}) && numel(a{1}) == 2), p = a{1}; end
  u = get(f, 'Units'); set(f, 'Units', 'pixels'); r = get(f, 'Position'); s = get(groot, 'ScreenSize'); m = max(s(3:4) - r(3:4), 0); x = r(1:2) - 1;
  if isnumeric(p), x = double(reshape(p, 1, [])); x(x < 0) = m(x < 0) + x(x < 0); else, p = lower(char(p)); el_check(any(strcmp(p, {'north', 'south', 'east', 'west', 'northeast', 'northwest', 'southeast', 'southwest', 'center', 'onscreen'})), 'movegui', 'the position is not known'); if strcmp(p, 'onscreen'), x = min(max(x, 0), m); else, x = m / 2; if contains(p, 'north'), x(2) = m(2); elseif contains(p, 'south'), x(2) = 0; end, if contains(p, 'east'), x(1) = m(1); elseif contains(p, 'west'), x(1) = 0; end, end, end
  set(f, 'Position', [x + 1, r(3:4)]); set(f, 'Units', u);
end
function varargout = dialog(varargin), f = figure('WindowStyle', 'modal', 'MenuBar', 'none', 'ToolBar', 'none', 'NumberTitle', 'off', 'IntegerHandle', 'off', 'HandleVisibility', 'callback', 'Resize', 'off', varargin{:}); if nargout > 0, varargout = {f}; end, end
function o = el_uioptions(name, o, a)
  el_check(mod(numel(a), 2) == 0, name, 'names and values must come in pairs'); f = fieldnames(o); for k = 1:2:numel(a), j = find(strcmpi(f, a{k})); el_check(~isempty(j), name, ['unknown option ' char(a{k})]); o.(f{j}) = a{k+1}; end
end
function tf = el_uion(v), if ischar(v) || isstring(v), tf = strcmpi(v, 'on'); else, tf = logical(v); end, end
function uialert(f, m, t, varargin)
  el_check(nargin > 2 && el_ish(f) && el_uitext(m) && el_uitext(t), 'uialert', 'a figure, a message and a title are needed'); o = el_uioptions('uialert', struct('Icon', 'error', 'Modal', true, 'CloseFcn', [], 'Interpreter', 'none'), varargin); el_uiask(f, m, t, o.Icon, el_uion(o.Modal), {}, '', '', o.CloseFcn, false);
end
function varargout = uiconfirm(f, m, t, varargin)
  el_check(nargin > 2 && el_ish(f) && el_uitext(m) && el_uitext(t), 'uiconfirm', 'a figure, a message and a title are needed'); o = el_uioptions('uiconfirm', struct('Options', {{'OK', 'Cancel'}}, 'DefaultOption', [], 'CancelOption', [], 'Icon', 'question', 'CloseFcn', [], 'Interpreter', 'none'), varargin);
  c = cellstr(o.Options); d = o.DefaultOption; if isempty(d), d = 1; end, if isnumeric(d), d = c{d}; end, x = o.CancelOption; if isempty(x), x = numel(c); end, if isnumeric(x), x = c{x}; end
  el_check(any(strcmp(c, char(d))) && any(strcmp(c, char(x))), 'uiconfirm', 'DefaultOption and CancelOption must be in Options'); w = nargout > 0 || isempty(o.CloseFcn); if w, s = el_uiask(f, m, t, o.Icon, true, c, d, x, [], true); else, el_uiask(f, m, t, o.Icon, true, c, d, x, o.CloseFcn, false); end, if nargout > 0, varargout = {s}; end
end
% ---- progress ----
% A small figure with a patch in axes, so that a program needs nothing special to draw it.
function varargout = waitbar(x, varargin)
  el_check(nargin > 0 && isnumeric(x) && isscalar(x) && isreal(x), 'waitbar', 'the length must be a number from 0 to 1'); x = min(max(double(x), 0), 1); a = varargin; h = [];
  if ~isempty(a) && el_ish(a{1}, 'figure'), h = a{1}; a(1) = []; elseif isempty(a), h = findall(groot, '-depth', 1, 'Type', 'figure', 'Tag', 'TMWWaitbar'); if ~isempty(h), h = h(1); end, elseif isobject(a{1}), error('Eigenkleid:waitbar:closed', 'waitbar: the figure was closed'); end
  if isempty(h)
    t = ''; if ~isempty(a), t = a{1}; a(1) = []; end, el_check(el_uitext(t), 'waitbar', 'the message must be text'); c = []; k = find(cellfun(@(q) (ischar(q) || isstring(q)) && strcmpi(q, 'CreateCancelBtn'), a), 1); if ~isempty(k), c = a{k+1}; a(k:k+1) = []; end
    s = get(groot, 'ScreenSize'); g = 75 + 30 * ~isempty(c); h = figure('Units', 'pixels', 'Position', [(s(3) - 360) / 2, (s(4) - g) / 2, 360, g], 'Tag', 'TMWWaitbar', 'MenuBar', 'none', 'ToolBar', 'none', 'NumberTitle', 'off', 'IntegerHandle', 'off', 'HandleVisibility', 'callback', 'Resize', 'off');
    ax = axes('Parent', h, 'Units', 'pixels', 'Position', [30, g - 50, 300, 18], 'XLim', [0 1], 'YLim', [0 1], 'XTick', [], 'YTick', [], 'Box', 'on'); p = el_gnew('patch', ax, 'XData', [0 0 0 0]', 'YData', [0 0 1 1]', 'FaceColor', [0.1 0.45 0.85], 'EdgeColor', 'none'); set(get(ax, 'Title'), 'String', t); setappdata(h, 'el_waitbar', {ax, p});
    if ~isempty(c), uicontrol(h, 'Style', 'pushbutton', 'String', 'Cancel', 'Units', 'pixels', 'Position', [280 7 60 23], 'Callback', c); set(h, 'CloseRequestFcn', c); end, if ~isempty(a), set(h, a{:}); end
  elseif ~isempty(a), q = getappdata(h, 'el_waitbar'); set(get(q{1}, 'Title'), 'String', a{1}); a(1) = []; if ~isempty(a), set(h, a{:}); end
  end
  q = getappdata(h, 'el_waitbar'); el_check(~isempty(q), 'waitbar', 'the figure is not a waitbar'); set(q{2}, 'XData', [0 x x 0]'); drawnow('limitrate', 'nocallbacks'); if nargout > 0, varargout = {h}; end
end
)EL";

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryUiScript_H
