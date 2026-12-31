// Eigenkleid: urlread, urlwrite, webread, webwrite, websave, weboptions and web.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryNetwork_H
#define Eigenkleid_LibraryNetwork_H

namespace Eigenkleid {
namespace internal {

static constexpr const char networkFunctions[] = R"EL(
% [text, ok, message] = urlread(address, name, value, ...). With two outputs or more a failed request is no error. The
% names are Get and Post with a cell array of names and values, Timeout, UserAgent, Username, Password and Charset.
function [s, ok, message] = urlread(address, varargin)
  narginchk(1, Inf); [r, o] = el_urlrequest('urlread', address, varargin); s = ''; ok = 1; message = '';
  try, a = el_webget('urlread', r, ''); s = el_webtext(a, o.charset); catch e, if nargout < 2, rethrow(e); end, ok = 0; message = e.message; end
end
function [file, ok, message] = urlwrite(address, target, varargin)
  narginchk(2, Inf); el_check(el_istext(target) && strlength(target) > 0, 'urlwrite', 'the name of the file must be a text'); r = el_urlrequest('urlwrite', address, varargin); file = ''; ok = 1; message = ''; part = el_webpart('urlwrite', target); done = onCleanup(@() el_webdiscard(part));
  try, el_webget('urlwrite', r, part); el_webfinish('urlwrite', part, target); file = el_webfullname(target); catch e, if nargout < 2, rethrow(e); end, ok = 0; message = e.message; end
end
function [r, o] = el_urlrequest(name, address, a)
  el_check(el_istext(address) && strlength(address) > 0, name, 'the address must be a text'); o = struct('charset', ''); r = el_webrequest(char(address)); el_check(mod(numel(a), 2) == 0, name, 'options must be given as name and value pairs');
  for k = 1:2:numel(a)
    el_check(el_istext(a{k}), name, 'options must be given as name and value pairs'); v = a{k+1}; p = lower(char(a{k}));
    switch p
      case {'get', 'post'}, el_check(iscellstr(v) || isstring(v) || isempty(v), name, 'the names and values must be a cell array of texts'); v = cellstr(v); if numel(v) == 1 && isempty(v{1}), v = {}; end, el_check(mod(numel(v), 2) == 0, name, 'the names and values must come in pairs'); q = el_webquery(name, v, 'csv'); if strcmp(p, 'get'), r.address = el_webaddquery(r.address, q); else, r.method = 'POST'; r.body = q; r.headers(end+1, :) = {'Content-Type', 'application/x-www-form-urlencoded'}; end
      case 'timeout', el_check(isnumeric(v) && isscalar(v) && isreal(v) && v > 0, name, 'the timeout must be a positive number'); r.timeout = double(v);
      case 'useragent', r.agent = el_webchar(name, v); case 'username', r.user = el_webchar(name, v); case 'password', r.password = el_webchar(name, v); case 'charset', o.charset = el_webchar(name, v);
      case 'authentication', el_check(strcmpi(v, 'Basic'), name, 'only basic authentication is supported');
      otherwise, error(['Eigenkleid:' name ':badOption'], '%s: the option ''%s'' is not known', name, a{k});
    end
  end
end
function r = el_webrequest(address), r = struct('address', address, 'method', 'GET', 'headers', {cell(0, 2)}, 'body', '', 'user', '', 'password', '', 'agent', 'Eigenkleid', 'timeout', 0, 'connect', 5); end
function s = el_webchar(name, s), el_check(ischar(s) || isstring(s) && isscalar(s), name, 'the value of an option must be a text'); s = char(s); end
% One request. a has the type and the bytes; with a file the bytes go there. A file: address is a local file.
function a = el_webget(name, r, file)
  if strncmpi(r.address, 'file:', 5), a = struct('type', '', 'data', el_webfile(r.address)); if ~isempty(file), f = fopen(file, 'w'); el_check(f >= 0, name, 'the file cannot be opened'); fwrite(f, a.data); fclose(f); a.data = []; end, return; end
  [status, reason, type, data] = el_websend(r.method, r.address, r.headers, r.body, r.user, r.password, r.agent, [r.timeout r.connect], file); a = struct('type', type, 'data', data); if status >= 400 || status < 200, error(['Eigenkleid:' name ':status'], '%s', strtrim(sprintf('%s: the server answered with the status %d %s', name, status, reason))); end
end
% The bytes as text: with the given character set, that of the answer, UTF-8 when they are correct UTF-8, or Latin-1.
function s = el_webtext(a, charset)
  b = reshape(uint8(a.data), 1, []); if isempty(charset) || strcmpi(charset, 'auto'), t = regexpi(a.type, 'charset\s*=\s*"?([\w.:-]+)', 'tokens', 'once'); if isempty(t), charset = ''; else, charset = t{1}; end, end
  if numel(b) > 2 && isequal(b(1:3), [239 187 191]), b = b(4:end); charset = 'UTF-8'; end
  if isempty(charset), s = native2unicode(b, 'UTF-8'); if ~isequal(unicode2native(s, 'UTF-8'), b), s = char(b); end, else, s = native2unicode(b, charset); end, if isempty(s), s = ''; end
end
% name=value pairs with &. The values are texts, numbers or logicals; the form of an array is csv, json, repeating or php.
function q = el_webquery(name, v, form)
  p = {};
  for k = 1:2:numel(v)
    el_check(el_istext(v{k}), name, 'the names must be texts'); n = el_webencode(char(v{k})); x = v{k+1}; if ischar(x), x = {x}; elseif isstring(x), x = cellstr(x); elseif iscellstr(x), x = x(:)'; else, el_check((isnumeric(x) || islogical(x)) && isreal(x), name, 'the values must be texts, numbers or logicals'); x = arrayfun(@(y) jsonencode(y), x(:)', 'UniformOutput', false); end
    if isscalar(x), p{end+1} = [n '=' el_webencode(x{1})]; continue; end
    switch form, case 'csv', p{end+1} = [n '=' el_webencode(strjoin(x, ','))]; case 'json', p{end+1} = [n '=' el_webencode(jsonencode(v{k+1}))]; case 'php', p = [p strcat(n, '[]=', cellfun(@el_webencode, x, 'UniformOutput', false))]; otherwise, p = [p strcat(n, '=', cellfun(@el_webencode, x, 'UniformOutput', false))]; end
  end, q = strjoin(p, '&'); if isempty(q), q = ''; end
end
function s = el_webaddquery(s, q)
  if isempty(q), return; end, k = find(s == '#', 1); if ~isempty(k), s = s(1:k-1); end, if ~any(s == '?'), s = [s '?']; elseif ~any(s(end) == '?&'), s = [s '&']; end, s = [s q];
end
function p = el_webpart(name, file), d = fileparts(char(file)); el_check(isempty(d) || isfolder(d), name, 'the folder of the file does not exist'); if isempty(d), d = pwd; end, p = tempname(d); end
function el_webdiscard(part), if isfile(part), delete(part); end, end
function el_webfinish(name, part, file), [ok, m] = movefile(part, char(file), 'f'); el_check(ok, name, ['the file cannot be written: ' m]); end
function f = el_webfullname(f), f = char(f); d = fileparts(f); if isempty(d), d = pwd; f = fullfile(d, f); end, end
% response = webread(address, name, value, ..., options). The type of the answer or the option ContentType decides the
% form of the result: JSON gives a value, other text a text, and the rest bytes in a column.
function r = webread(address, varargin)
  narginchk(1, Inf); [q, o] = el_weboptionsof('webread', address, varargin, 'GET'); if any(strcmp(q.method, {'POST', 'PUT', 'PATCH'})), q = el_webform(q, varargin, o, 'webread'); else, q.address = el_webaddquery(q.address, el_webpairs('webread', varargin, o)); end, r = el_webresult('webread', q, o);
end
% response = webwrite(address, data, options) or webwrite(address, name, value, ..., options). A text is sent as it is;
% other data goes as JSON when MediaType is JSON, or when it is not given.
function r = webwrite(address, varargin)
  narginchk(2, Inf); [q, o, a] = el_weboptionsof('webwrite', address, varargin, 'POST'); el_check(~isempty(a), 'webwrite', 'the data is missing'); if isscalar(a), q = el_webdata(q, a{1}, o); else, q = el_webform(q, varargin, o, 'webwrite'); end, r = el_webresult('webwrite', q, o);
end
function file = websave(file, address, varargin)
  narginchk(2, Inf); el_check(el_istext(file) && strlength(file) > 0, 'websave', 'the name of the file must be a text'); [q, o] = el_weboptionsof('websave', address, varargin, 'GET'); if any(strcmp(q.method, {'POST', 'PUT', 'PATCH'})), q = el_webform(q, varargin, o, 'websave'); else, q.address = el_webaddquery(q.address, el_webpairs('websave', varargin, o)); end
  part = el_webpart('websave', file); done = onCleanup(@() el_webdiscard(part)); el_webget('websave', q, part); el_webfinish('websave', part, file); file = el_webfullname(file);
end
function [q, o, a] = el_weboptionsof(name, address, a, method)
  el_check(el_istext(address) && strlength(address) > 0, name, 'the address must be a text'); o = weboptions(); if ~isempty(a) && isa(a{end}, 'weboptions'), o = a{end}; a(end) = []; end
  q = el_webrequest(char(address)); q.method = method; if ~strcmpi(o.RequestMethod, 'auto'), q.method = upper(o.RequestMethod); end, q.agent = o.UserAgent; q.user = o.Username; q.password = o.Password; q.connect = o.Timeout; if o.limited, q.timeout = o.Timeout; end, q.headers = reshape(cellstr(o.HeaderFields), [], 2); if ~isempty(o.KeyName), q.headers(end+1, :) = {o.KeyName, el_webvalue(o.KeyValue)}; end
end
function s = el_webvalue(v), if isnumeric(v) || islogical(v), s = jsonencode(v); else, s = char(v); end, end
function s = el_webpairs(name, a, o), if ~isempty(a) && isa(a{end}, 'weboptions'), a(end) = []; end, el_check(mod(numel(a), 2) == 0, name, 'the names and values must come in pairs'); s = el_webquery(name, a, o.ArrayFormat); end
function q = el_webform(q, a, o, name), q.body = el_webpairs(name, a, o); q = el_webtype(q, o, 'application/x-www-form-urlencoded'); end
function q = el_webdata(q, d, o)
  if ischar(d) || isstring(d) && isscalar(d) || isempty(d), q.body = char(d); q = el_webtype(q, o, 'application/x-www-form-urlencoded'); return; end, if isa(d, 'uint8') && isvector(d), q.body = d; q = el_webtype(q, o, 'application/octet-stream'); return; end
  el_check(strcmpi(o.MediaType, 'auto') || contains(lower(o.MediaType), 'json'), 'webwrite', 'data that is not a text needs the media type application/json'); q.body = jsonencode(d); q = el_webtype(q, o, 'application/json');
end
function q = el_webtype(q, o, type), if ~strcmpi(o.MediaType, 'auto'), type = o.MediaType; end, if ~any(strcmpi(q.headers(:, 1), 'Content-Type')), q.headers(end+1, :) = {'Content-Type', type}; end, end
function r = el_webresult(name, q, o)
  if ~isempty(o.ContentReader), part = el_webpart(name, fullfile(tempdir, 'x')); done = onCleanup(@() el_webdiscard(part)); el_webget(name, q, part); f = o.ContentReader; r = f(part); return; end
  a = el_webget(name, q, ''); t = lower(strtrim(regexprep(a.type, ';.*', ''))); how = lower(o.ContentType); if strcmp(how, 'auto'), if ~isempty(regexp(t, '^application/(.*\+)?json$', 'once')), how = 'json'; elseif isempty(t) || strncmp(t, 'text/', 5) || ~isempty(regexp(t, '^application/((.*\+)?xml|(x-)?javascript|x-www-form-urlencoded)$', 'once')), how = 'text'; else, how = 'binary'; end, end
  switch how, case 'json', r = jsondecode(el_webtext(a, o.CharacterEncoding)); case 'text', r = el_webtext(a, o.CharacterEncoding); otherwise, r = reshape(uint8(a.data), [], 1); end
end
% The options of webread, webwrite and websave. The password is not shown.
classdef weboptions
  properties
    CharacterEncoding = 'auto'; UserAgent = 'Eigenkleid'; Timeout = 5; Username = ''; Password = ''; KeyName = ''; KeyValue = ''; ContentType = 'auto'; ContentReader = []; MediaType = 'auto'; RequestMethod = 'auto'; ArrayFormat = 'csv'; HeaderFields = {}; CertificateFilename = '';
  end
  properties (Hidden, SetAccess = private), limited = false; end
  methods
    function o = weboptions(varargin)
      el_check(mod(nargin, 2) == 0, 'weboptions', 'options must be given as name and value pairs'); p = properties('weboptions');
      for k = 1:2:nargin, el_check(el_istext(varargin{k}), 'weboptions', 'options must be given as name and value pairs'); n = p(strcmpi(p, varargin{k})); if isempty(n), error('Eigenkleid:weboptions:badOption', 'weboptions: the option ''%s'' is not known', varargin{k}); end, o.(n{1}) = varargin{k+1}; end
      el_check(isempty(o.KeyValue) || ~isempty(o.KeyName), 'weboptions', 'KeyValue needs KeyName');
    end
    function o = set.CharacterEncoding(o, v), o.CharacterEncoding = el_webchar('weboptions', v); end
    function o = set.UserAgent(o, v), o.UserAgent = el_webchar('weboptions', v); end
    function o = set.Timeout(o, v), el_check(isnumeric(v) && isscalar(v) && isreal(v) && v > 0, 'weboptions', 'the timeout must be a positive number'); o.Timeout = double(v); o.limited = isfinite(v); end
    function o = set.Username(o, v), o.Username = el_webchar('weboptions', v); end
    function o = set.Password(o, v), o.Password = el_webchar('weboptions', v); end
    function o = set.KeyName(o, v), o.KeyName = el_webchar('weboptions', v); end
    function o = set.KeyValue(o, v), el_check(el_istext(v) || (isnumeric(v) || islogical(v)) && isscalar(v), 'weboptions', 'KeyValue must be a text or a number'); o.KeyValue = v; end
    function o = set.ContentType(o, v), o.ContentType = el_webchoice('ContentType', v, {'auto', 'text', 'json', 'binary'}); end
    function o = set.ContentReader(o, v), el_check(isempty(v) || isa(v, 'function_handle'), 'weboptions', 'ContentReader must be a function handle'); o.ContentReader = v; end
    function o = set.MediaType(o, v), o.MediaType = el_webchar('weboptions', v); end
    function o = set.RequestMethod(o, v), o.RequestMethod = el_webchoice('RequestMethod', v, {'auto', 'get', 'post', 'put', 'delete', 'patch'}); end
    function o = set.ArrayFormat(o, v), o.ArrayFormat = el_webchoice('ArrayFormat', v, {'csv', 'json', 'repeating', 'php'}); end
    function o = set.HeaderFields(o, v), if isstring(v), v = cellstr(v); end, if isempty(v), v = {}; end, el_check(iscellstr(v), 'weboptions', 'HeaderFields must be a cell array of texts'); if ~isempty(v) && isvector(v) && numel(v) == 2, v = reshape(v, 1, 2); end, el_check(isempty(v) || ismatrix(v) && size(v, 2) == 2, 'weboptions', 'HeaderFields must have two columns'); o.HeaderFields = v; end
    function o = set.CertificateFilename(o, v), el_check(isempty(v), 'weboptions', 'own certificates are not supported; those of the system are used'); o.CertificateFilename = ''; end
    function disp(o)
      p = properties(o); fprintf('  weboptions with properties:\n\n');
      for k = 1:numel(p), v = o.(p{k}); if strcmp(p{k}, 'Password') && ~isempty(v), v = '******'; end, if iscell(v), v = sprintf('{%dx%d cell}', size(v)); elseif isa(v, 'function_handle'), v = func2str(v); elseif ischar(v), v = ['''' v '''']; elseif isempty(v), v = '[]'; else, v = char(string(v)); end, fprintf('%21s: %s\n', p{k}, v); end, fprintf('\n');
    end
  end
end
function v = el_webchoice(name, v, all), v = el_webchar('weboptions', v); k = strcmpi(all, v); el_check(any(k), 'weboptions', [name ' must be one of: ' strjoin(all, ', ')]); v = all{k}; end
% Prints the address, or gives it to the program that runs Eigenkleid. No browser starts.
function varargout = web(varargin)
  el_check(all(cellfun(@el_istext, varargin)), 'web', 'the arguments must be texts'); a = cellfun(@char, varargin, 'UniformOutput', false); a = a(~strncmp(a, '-', 1)); ok = isempty(a) || el_webopen(a{1}); if ~ok, fprintf('%s\n', a{1}); end, if nargout > 0, varargout = {0, [], ''}; end
end
)EL";

template <typename Config>
void Lib<Config>::registerNetwork(In& in) {
  const auto bytesOf = [](const Array& a) {
    if (a.is(ClassId::UInt8)) {
      const auto& d = a.template data<uint8_t>();
      return std::string(d.begin(), d.end());
    }
    return a.isEmpty() ? std::string() : a.text();
  };
  const auto columnOf = [](const std::string& s) {
    return Array::make(ClassId::UInt8, {Eigen::Index(s.size()), 1}, std::vector<uint8_t>(s.begin(), s.end()));
  };
  // [status, reason, type, data] = el_websend(method, address, headers, body, user, password, agent, [limit for the
  // request, limit for the connection], file)
  in.addFunction("el_websend", [bytesOf, columnOf](In& in, Values& a, int) -> Values {
    nargs(a, 9, 9);
    net::Request r;
    r.method = a[0].text();
    r.url = a[1].text();
    const auto& h = a[2].template data<Array>();
    const size_t n = h.size() / 2;
    for (size_t k = 0; k < n; ++k) r.headers.emplace_back(h[k].text(), h[k + n].isEmpty() ? "" : h[k + n].text());
    r.body = bytesOf(a[3]);
    r.user = bytesOf(a[4]);
    r.password = bytesOf(a[5]);
    r.agent = bytesOf(a[6]);
    const double limit = a[7].template elementAs<double>(0), connect = a[7].template elementAs<double>(1);
    r.timeout = std::isfinite(limit) ? limit : 0;
    r.connectTimeout = std::isfinite(connect) ? connect : 0;
    r.file = bytesOf(a[8]);
    r.maxBytes = r.file.empty() ? maxElements() : 0;
    r.check = [&in] { in.checkInterrupt(); };
    const net::Response s = net::send(*in.network(), std::move(r));
    if (!s.body.empty() && double(s.body.size()) > maxElements())
      net::fail("The answer is larger than the largest array", "tooLarge");
    return {number(s.status), Array::chars(s.reason), Array::chars(s.header("Content-Type")), columnOf(s.body)};
  });
  in.addFunction("el_webencode", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    return one(Array::chars(net::percentEncoded(a[0].isEmpty() ? std::string() : a[0].text())));
  });
  // The bytes of the file of a file: address. Programs often put a name into it without %XX, so the name as it is
  // comes first.
  in.addFunction("el_webfile", [columnOf](In&, Values& a, int) -> Values {
    nargs(a, 1, 1);
    std::string name = a[0].text().substr(5);
    if (name.compare(0, 2, "//") == 0) name.erase(0, 2);
    if (name.compare(0, 10, "localhost/") == 0) name.erase(0, 9);
#ifdef _WIN32
    if (name.size() > 2 && name[0] == '/' && name[2] == ':') name.erase(0, 1);
#endif
    std::error_code ec;
    if (!files::fs::is_regular_file(name, ec)) name = net::percentDecoded(name);
    files::ifstream f(name, std::ios::binary);
    if (!files::fs::is_regular_file(name, ec) || !f) net::fail("The local file cannot be read", "noFile");
    std::stringstream s;
    s << f.rdbuf();
    return one(columnOf(s.str()));
  });
  in.addFunction("el_webopen", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    return one(boolean(in.openAddress(a[0].text())));
  });
  in.addScriptFunctions(networkFunctions);
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryNetwork_H
