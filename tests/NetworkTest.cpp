// The network functions with a backend in memory. No test sends a request to a computer.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace net = Eigenkleid::net;

namespace {

// Remembers the requests, and answers by the path of the address.
struct FakeServer : net::Backend {
  std::map<std::string, net::Response> answers;
  std::vector<net::Request> requests;
  std::mutex mutex;

  net::Response send(const net::Request& r) override {
    std::lock_guard<std::mutex> lock(mutex);
    requests.push_back(r);
    const std::string path = r.url.substr(0, r.url.find('?'));
    const auto a = answers.find(path);
    net::Response s = a == answers.end() ? net::Response{200, "OK", {{"Content-Type", "text/plain"}}, "ok"} : a->second;
    if (!r.file.empty()) {
      std::ofstream(r.file, std::ios::binary) << s.body;
      s.body.clear();
    }
    return s;
  }
  void answer(const std::string& url, const std::string& type, const std::string& body, int status = 200,
              const std::string& location = "") {
    answers[url] = {status, "Reason", {{"content-type", type}, {"location", location}}, body};
  }
  std::string text(size_t k) const {  // the request in one line
    const net::Request& r = requests.at(k);
    std::string s = r.method + " " + r.url;
    for (const auto& h : r.headers) s += " [" + h.first + ": " + h.second + "]";
    if (!r.user.empty() || !r.password.empty()) s += " (" + r.user + ":" + r.password + ")";
    return s + (r.body.empty() ? "" : " " + r.body);
  }
  std::string last() const { return text(requests.size() - 1); }
};

// The printed form of a row of characters.
std::string chars(const std::string& s) {
  std::string out = "char 1x" + std::to_string(s.size());
  for (const char c : s) out += " " + std::to_string(int(c));
  return out;
}

struct TempFolder {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() / ("eigenkleid_net_" + std::to_string(std::random_device{}()));
  TempFolder() { std::filesystem::create_directories(path); }
  ~TempFolder() { std::filesystem::remove_all(path); }
};

struct Online : Classes {
  std::shared_ptr<FakeServer> server = std::make_shared<FakeServer>();
  Online() { q.in.setNetworkBackend(server); }
};

const char form[] = " [Content-Type: application/x-www-form-urlencoded]";

TEST(Network, Requests) {
  Online c;
  EXPECT_EQ(c("urlread('http://a.b/x')"), chars("ok"));
  EXPECT_EQ(c.server->last(), "GET http://a.b/x");
  c("urlread('http://a.b/x?z=1', 'get', {'a', 'b c&=', 'd', char([233 47 126])})");
  EXPECT_EQ(c.server->last(), "GET http://a.b/x?z=1&a=b%20c%26%3D&d=%C3%A9%2F~");
  c("urlread('http://a.b/x', 'Post', {'a', '1', 'b', '2'}, 'Username', 'me', 'Password', 'pw', 'Timeout', 7)");
  EXPECT_EQ(c.server->last(), "POST http://a.b/x" + std::string(form) + " (me:pw) a=1&b=2");
  EXPECT_EQ(c.server->requests.back().timeout, 7);
  c("webread('http://a.b/x', 'n', 0.1, 'v', [1 2 3], 't', true)");
  EXPECT_EQ(c.server->last(), "GET http://a.b/x?n=0.1&v=1%2C2%2C3&t=true");
  c("webread('http://a.b/x', 'v', [1 2], weboptions('ArrayFormat', 'json'))");
  EXPECT_EQ(c.server->last(), "GET http://a.b/x?v=%5B1%2C2%5D");
  c("webread('http://a.b/x', 'v', {'p', 'q'}, weboptions('ArrayFormat', 'repeating'))");
  EXPECT_EQ(c.server->last(), "GET http://a.b/x?v=p&v=q");
  c("webread('http://a.b/x', 'v', [1 2], weboptions('ArrayFormat', 'php'))");
  EXPECT_EQ(c.server->last(), "GET http://a.b/x?v[]=1&v[]=2");
  c("webread('http://a.b/x', 'v', 1, weboptions('RequestMethod', 'post', 'KeyName', 'K', 'KeyValue', 5))");
  EXPECT_EQ(c.server->last(), "POST http://a.b/x [K: 5]" + std::string(form) + " v=1");
  EXPECT_EQ(c.server->requests.back().timeout, 0);
  EXPECT_EQ(c.server->requests.back().connectTimeout, 5);
  c("webread('http://a.b/x', weboptions('HeaderFields', {'A', '1'; 'B', '2'}, 'UserAgent', 'me', 'Timeout', 9))");
  EXPECT_EQ(c.server->last(), "GET http://a.b/x [A: 1] [B: 2]");
  EXPECT_EQ(c.server->requests.back().agent, "me");
  EXPECT_EQ(c.server->requests.back().timeout, 9);
  c("webwrite('http://a.b/x', 'a=b')");
  EXPECT_EQ(c.server->last(), "POST http://a.b/x" + std::string(form) + " a=b");
  c("webwrite('http://a.b/x', 'a', 'b', 'c', 2)");
  EXPECT_EQ(c.server->last(), "POST http://a.b/x" + std::string(form) + " a=b&c=2");
  c("webwrite('http://a.b/x', struct('a', [1 2]))");
  EXPECT_EQ(c.server->last(), "POST http://a.b/x [Content-Type: application/json] {\"a\":[1,2]}");
  c("webwrite('http://a.b/x', '{\"a\":1}', weboptions('MediaType', 'application/json', 'RequestMethod', 'put'))");
  EXPECT_EQ(c.server->last(), "PUT http://a.b/x [Content-Type: application/json] {\"a\":1}");
  c("webwrite('http://a.b/x', [], weboptions('RequestMethod', 'delete'))");
  EXPECT_EQ(c.server->last(), "DELETE http://a.b/x" + std::string(form));
}

TEST(Network, Answers) {
  Online c;
  c.server->answer("http://s/json", "application/json; charset=utf-8", "{\"a\": [1, 2]}");
  c.server->answer("http://s/problem", "application/problem+json", "[3]");
  c.server->answer("http://s/latin", "text/plain; charset=ISO-8859-1", "\xe9");
  c.server->answer("http://s/utf", "text/plain", "\xc3\xa9");
  c.server->answer("http://s/bytes", "text/plain", "\xe9");
  c.server->answer("http://s/bin", "application/octet-stream", std::string("\0\1\xc8\xff", 4));
  c.server->answer("http://s/none", "text/plain", "gone", 404);
  c.server->answer("http://s/empty", "text/plain", "");
  EXPECT_EQ(c("webread('http://s/json').a"), "double 2x1 1 2");
  EXPECT_EQ(c("webread('http://s/problem')"), "double 1x1 3");
  EXPECT_EQ(c("webread('http://s/json', weboptions('ContentType', 'text'))"), chars("{\"a\": [1, 2]}"));
  EXPECT_EQ(c("webread('http://s/latin')"), c("char(233)"));
  EXPECT_EQ(c("webread('http://s/utf')"), c("char(233)"));
  EXPECT_EQ(c("urlread('http://s/bytes')"), c("char(233)"));
  EXPECT_EQ(c("urlread('http://s/utf', 'Charset', 'ISO-8859-1')"), c("char([195 169])"));
  EXPECT_EQ(c("webread('http://s/bin')"), "uint8 4x1 0 1 200 255");
  EXPECT_EQ(c("webread('http://s/utf', weboptions('ContentType', 'binary'))"), "uint8 2x1 195 169");
  EXPECT_EQ(c("webread('http://s/json', weboptions('ContentReader', @(f) numel(fileread(f))))"), "double 1x1 13");
  EXPECT_EQ(c("urlread('http://s/empty')"), "char 0x0");
  EXPECT_EQ(c("webread('http://s/none')"), "error Eigenkleid:webread:status");
  EXPECT_EQ(c("urlread('http://s/none')"), "error Eigenkleid:urlread:status");
  EXPECT_EQ(c("[s, ok, m] = urlread('http://s/none'); isempty(s) && ok == 0 && contains(m, '404')"), "logical 1x1 1");
}

TEST(Network, Files) {
  Online c;
  const TempFolder dir;
  c("d = '" + dir.path.generic_string() + "'; f = fullfile(d, 'new.txt')");
  c.server->answer("http://s/none", "text/plain", "gone", 404);
  c.server->answer("http://s/data", "text/plain", "data");
  EXPECT_EQ(c("g = websave(f, 'http://s/data'); isequal(f, g) && isequal(fileread(f), 'data')"), "logical 1x1 1");
  // A failed request leaves the old file and no part of a new one.
  EXPECT_EQ(c("websave(f, 'http://s/none')"), "error Eigenkleid:websave:status");
  EXPECT_EQ(c("[g, ok] = urlwrite('http://s/none', f); isempty(g) && ok == 0 && isequal(fileread(f), 'data') && "
              "numel(dir(d)) == 3"),
            "logical 1x1 1");
  EXPECT_EQ(c("[g, ok] = urlwrite('http://s/data', fullfile(d, 'b')); ok == 1 && isequal(fileread(g), 'data')"),
            "logical 1x1 1");
  EXPECT_EQ(c("urlwrite('http://s/data', fullfile(d, 'no', 'b'))"), "error Eigenkleid:urlwrite:badInput");
  // Local files need no network.
  c.q.in.setNetworkAllowed(false);
  EXPECT_EQ(c("urlread(['file://' f])"), chars("data"));
  EXPECT_EQ(c("[g, ok] = urlwrite(['file://' f], fullfile(d, 'a b%c')); ok && isequal(webread(['file://' g]), 'data')"),
            "logical 1x1 1");
  EXPECT_EQ(c("urlread(['file://' d '/a%20b%25c'])"), chars("data"));
  EXPECT_EQ(c("[s, ok] = urlread(['file://' d '/none']); ok"), "double 1x1 0");
  EXPECT_EQ(c("urlread('http://s/data')"), "error Eigenkleid:network:disabled");
}

TEST(Network, Redirects) {
  Online c;
  const std::string options = ", weboptions('Username', 'me', 'Password', 'pw', 'HeaderFields', {'Key', 'secret'}))";
  c.server->answer("http://s/a/b", "", "", 302, "c?d=1");
  EXPECT_EQ(c("webread('http://s/a/b'" + options), chars("ok"));
  EXPECT_EQ(c.server->last(), "GET http://s/a/c?d=1 [Key: secret] (me:pw)");
  // Another server, port or protocol gets neither the password nor the headers, also when it leads back.
  for (const std::string to : {"http://other/x", "//other/x", "http://s:81/x", "https://s/x"}) {
    c.server->answer("http://s/a/b", "", "", 302, to);
    c("webread('http://s/a/b'" + options);
    EXPECT_EQ(c.server->last(), "GET " + (to[0] == '/' ? "http:" + to : to));
  }
  c.server->answer("http://s/a/b", "", "", 302, "http://other/y");
  c.server->answer("http://other/y", "", "", 302, "http://s/z");
  c("webread('http://s/a/b'" + options);
  EXPECT_EQ(c.server->last(), "GET http://s/z");
  // A password in the address.
  c("urlread('http://u:p%40q@s/a/b')");
  EXPECT_EQ(c.server->text(c.server->requests.size() - 3), "GET http://s/a/b (u:p@q)");
  EXPECT_EQ(c.server->last(), "GET http://s/z");
  // Only http and https, so that no server can name a local file.
  for (const char* to : {"file:///etc/passwd", "ftp://s/x", "gopher://s"}) {
    c.server->answer("http://s/f", "", "", 301, to);
    EXPECT_EQ(c("urlread('http://s/f')"), "error Eigenkleid:network:badProtocol") << to;
  }
  c.server->answer("http://s/loop", "", "", 302, "/loop");
  c.server->requests.clear();
  EXPECT_EQ(c("urlread('http://s/loop')"), "error Eigenkleid:network:tooManyRedirects");
  EXPECT_EQ(c.server->requests.size(), 6u);
  c.server->answer("http://s/p", "", "", 303, "/q");
  c("webwrite('http://s/p', 'a=1')");
  EXPECT_EQ(c.server->last(), "GET http://s/q");
  c.server->answer("http://s/p", "", "", 307, "/q");
  c("webwrite('http://s/p', 'a=1')");
  EXPECT_EQ(c.server->last(), "POST http://s/q" + std::string(form) + " a=1");
}

TEST(Network, WrongInput) {
  Online c;
  for (const char* s : {"urlread(3)", "urlread('http://s', 'get', {'a'})", "urlread('http://s', 'get', {'a', 1})",
                        "urlread('http://s', 'get')"})
    EXPECT_EQ(c(s), "error Eigenkleid:urlread:badInput") << s;
  EXPECT_EQ(c("[s, ok] = urlread('http://s', 'foo', 1)"), "error Eigenkleid:urlread:badOption");
  for (const char* s : {"webread('/etc/passwd')", "webread('http://')", "webread('http://a b/')",
                        "webread(['http://a/' char(10) 'x'])", "webread('http://a:x/')"})
    EXPECT_EQ(c(s), "error Eigenkleid:network:badAddress") << s;
  EXPECT_EQ(c("webread('foo://x')"), "error Eigenkleid:network:badProtocol");
  EXPECT_EQ(c("webread('http://s', weboptions('HeaderFields', {'A', ['1' char([13 10]) 'B: 2']}))"),
            "error Eigenkleid:network:badHeader");
  EXPECT_EQ(c("webread('http://s', 'a')"), "error Eigenkleid:webread:badInput");
  EXPECT_EQ(c("webwrite('http://s', struct(), weboptions('MediaType', 'text/plain'))"),
            "error Eigenkleid:webwrite:badInput");
  for (const char* s : {"'Timeout', 0", "'Timeout', 'a'", "'UserAgent', 3", "'RequestMethod', 'bad'", "'KeyValue', 3",
                        "'ContentReader', 3", "'HeaderFields', {'a'}", "'CertificateFilename', 'x'", "'Timeout'", "''"})
    EXPECT_EQ(c("weboptions(" + std::string(s) + ")"), "error Eigenkleid:weboptions:badInput") << s;
  EXPECT_EQ(c("weboptions('Foo', 1)"), "error Eigenkleid:weboptions:badOption");
  EXPECT_TRUE(c.server->requests.empty());
}

TEST(Network, OptionsHideThePassword) {
  Online c;
  c.q.in.eval("o = weboptions('timeout', 3, 'Password', 'secret')\ndisp(o)\no.Password = ''");
  EXPECT_EQ(c.q.out.find("secret"), std::string::npos) << c.q.out;
  EXPECT_NE(c.q.out.find("Password: '******'"), std::string::npos) << c.q.out;
  EXPECT_EQ(c("o.Timeout = 9; numel(properties(o)) == 14 && o.Timeout == 9"), "logical 1x1 1");
}

TEST(Network, WebStartsNoBrowser) {
  Quiet q;
  q.in.eval("web('-browser', 'http://a/b'); web('file.html', '-new');");
  EXPECT_EQ(q.out, "http://a/b\nfile.html\n");
  std::string opened;
  q.in.setBrowser([&](const std::string& s) { opened = s; });
  q.in.eval("web('http://a/c');");
  EXPECT_EQ(opened, "http://a/c");
  EXPECT_EQ(q.out, "http://a/b\nfile.html\n");
}

TEST(Network, WorkersUseTheNetworkOfTheClient) {
  Online c;
  EXPECT_EQ(c("p = parpool(2); f = parfeval(@() webread('http://s/w'), 1); fetchOutputs(f)"), chars("ok"));
  c.q.in.setNetworkAllowed(false);
  EXPECT_EQ(c("f = parfeval(@() urlread('http://s/w'), 1); try, fetchOutputs(f); catch, end, f.Error.identifier"),
            c("'Eigenkleid:network:disabled'"));
  EXPECT_EQ(c.server->requests.size(), 1u);
}

}  // namespace
