// EigenKleid: requests to HTTP servers. The interface of a backend, which sends one request, and the rules that hold
// for every backend: the protocols, redirects, and which server gets a password.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_Network_H
#define EigenKleid_Network_H

#include "Host.h"
#include "Token.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace EigenKleid {
namespace net {

using Headers = std::vector<std::pair<std::string, std::string>>;

struct Request {
  std::string method = "GET", url;  // the address has no user name and no password in it
  Headers headers;                  // for the first server only; send() removes them before a redirect to another one
  std::string body;
  std::string user, password;  // for basic authentication, also for the first server only
  std::string agent = "EigenKleid";
  double connectTimeout = 5;  // seconds
  double idleTimeout = 30;    // seconds without data
  double timeout = 0;         // seconds for the whole request; 0 for no limit
  double maxBytes = 0;        // of the answer in memory; 0 for no limit
  std::string file;           // the answer goes to this file instead of Response::body
  // The backend calls it several times in a second; it raises an error to stop the request.
  std::function<void()> check = [] {};
};

struct Response {
  int status = 0;
  std::string reason;
  Headers headers;  // of the last answer
  std::string body;
  std::string header(const std::string& name) const;
};

[[noreturn]] inline void fail(const std::string& what, const char* id) {
  throw Error(what, SourceLoc(), std::string("EigenKleid:network:") + id);
}

// send makes one request and returns the answer with any status, also a redirect, which it does not follow. It raises
// an error when there is no answer. It must check the certificate and the name of an https server.
struct Backend {
  virtual ~Backend() = default;
  virtual Response send(const Request& request) = 0;
};
using BackendPtr = std::shared_ptr<Backend>;

struct NullBackend : Backend {
  std::string why;
  explicit NullBackend(std::string w) : why(std::move(w)) {}
  Response send(const Request&) override { fail("The network is off: " + why, "disabled"); }
};

#ifdef EIGENKLEID_WITH_NETWORK
BackendPtr curlBackend();  // src/Network.cpp
#endif

// The environment variable EIGENKLEID_NETWORK=none turns the network off.
inline BackendPtr defaultBackend() {
  if (!host::network) return std::make_shared<NullBackend>("the host does not allow it");
  const char* choice = host::getenv("EIGENKLEID_NETWORK");
  if (choice && std::string(choice) == "none") return std::make_shared<NullBackend>("EIGENKLEID_NETWORK is 'none'");
#ifdef EIGENKLEID_WITH_NETWORK
  return curlBackend();
#else
  return std::make_shared<NullBackend>("this build does not have EIGENKLEID_WITH_NETWORK");
#endif
}

inline std::string lowerCase(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c + 32);
  return s;
}

inline std::string Response::header(const std::string& name) const {
  for (const auto& h : headers)
    if (lowerCase(h.first) == lowerCase(name)) return h.second;
  return "";
}

// scheme://user:password@host:port/path?query
struct Address {
  std::string scheme, user, password, host, port, path;  // path has the query, and starts with / or ?, or is empty
  bool hasUser = false;

  std::string text() const { return scheme + "://" + host + (port.empty() ? "" : ":" + port) + path; }
  // The server that the address belongs to: a password for one of them is not for another one.
  std::string server() const {
    return scheme + "://" + host + ":" + (!port.empty() ? port : scheme == "https" ? "443" : "80");
  }
};

inline int hexDigit(char c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                : -1;
}
inline std::string percentDecoded(const std::string& s) {
  std::string out;
  for (size_t k = 0; k < s.size(); ++k) {
    if (s[k] == '%' && k + 2 < s.size() && hexDigit(s[k + 1]) >= 0 && hexDigit(s[k + 2]) >= 0) {
      out += char(hexDigit(s[k + 1]) * 16 + hexDigit(s[k + 2]));
      k += 2;
    } else {
      out += s[k];
    }
  }
  return out;
}
// All bytes but letters, digits and - . _ ~ as %XX (RFC 3986, section 2.3).
inline std::string percentEncoded(const std::string& s) {
  static const char digits[] = "0123456789ABCDEF";
  std::string out;
  for (const char c : s) {
    const unsigned char b = static_cast<unsigned char>(c);
    if ((b >= '0' && b <= '9') || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || c == '-' || c == '.' ||
        c == '_' || c == '~')
      out += c;
    else
      out += {'%', digits[b >> 4], digits[b & 15]};
  }
  return out;
}

// Only http and https. The messages do not show the address, which can have a password in it.
inline Address parseAddress(const std::string& s) {
  const size_t colon = s.find("://");
  if (colon == std::string::npos || colon == 0) fail("The address has no protocol or a wrong format", "badAddress");
  Address a;
  a.scheme = lowerCase(s.substr(0, colon));
  if (a.scheme != "http" && a.scheme != "https") fail("Only the protocols http and https are supported", "badProtocol");
  for (const char c : s)
    if (static_cast<unsigned char>(c) <= ' ' || c == 127 || c == '\\')
      fail("The address has a space or another character that is not allowed", "badAddress");
  const size_t start = colon + 3, end = std::min(s.find_first_of("/?#", start), s.size());
  std::string server = s.substr(start, end - start);
  a.path = s.substr(end, s.find('#', end) - end);
  const size_t at = server.rfind('@');
  if (at != std::string::npos) {
    const std::string user = server.substr(0, at);
    const size_t split = user.find(':');
    a.hasUser = true;
    a.user = percentDecoded(user.substr(0, split));
    if (split != std::string::npos) a.password = percentDecoded(user.substr(split + 1));
    server.erase(0, at + 1);
  }
  const size_t bracket = server.find(']'), port = server.find(':', bracket == std::string::npos ? 0 : bracket);
  a.host = lowerCase(server.substr(0, port));
  if (port != std::string::npos) a.port = server.substr(port + 1);
  if (a.host.empty() || a.port.size() > 5 || a.port.find_first_not_of("0123456789") != std::string::npos)
    fail("The address has no server or a wrong port", "badAddress");
  return a;
}

// The address of a redirect, which can be relative to the present one (RFC 3986, section 5.2). The backend removes the
// segments . and .. from the path.
inline Address redirected(const Address& from, const std::string& to) {
  const size_t colon = to.find(':');
  if (colon != std::string::npos && colon < to.find_first_of("/?#")) return parseAddress(to);
  if (to.compare(0, 2, "//") == 0) return parseAddress(from.scheme + ":" + to);
  std::string path = from.path.substr(0, from.path.find('?'));
  if (to.empty() || to[0] == '#')
    path = from.path;
  else if (to[0] == '/')
    path = to;
  else if (to[0] == '?')
    path += to;
  else
    path = (path.empty() ? "/" : path.substr(0, path.rfind('/') + 1)) + to;
  return parseAddress(from.scheme + "://" + from.host + (from.port.empty() ? "" : ":" + from.port) + path);
}

// Sends the request, and follows at most 5 redirects. Another server than the first one gets no password and none of
// the headers of the program, because a header can have a key in it.
inline Response send(Backend& backend, Request r) {
  Address at = parseAddress(r.url);
  if (at.hasUser && r.user.empty()) r.user = at.user, r.password = at.password;
  const auto plain = [](const std::string& s) {
    return std::none_of(s.begin(), s.end(), [](char c) { return c == '\r' || c == '\n' || c == '\0'; });
  };
  for (const auto& h : r.headers)
    if (h.first.empty() || h.first.find_first_of(" :\t") != std::string::npos || !plain(h.first) || !plain(h.second))
      fail("A header has a name or a value that is not allowed", "badHeader");
  if (!plain(r.agent) || !plain(r.method)) fail("The user agent has a line break", "badHeader");
  const std::string first = at.server();
  for (int k = 0;; ++k) {
    r.url = at.text();
    r.check();
    Response answer = backend.send(r);
    const int s = answer.status;
    const std::string to = answer.header("Location");
    if ((s != 301 && s != 302 && s != 303 && s != 307 && s != 308) || to.empty()) return answer;
    if (k == 5) fail("The server sent too many redirects", "tooManyRedirects");
    at = redirected(at, to);
    if (at.server() != first) {
      r.headers.clear();
      r.user.clear(), r.password.clear();
    }
    // As browsers do: the new request only reads, but 307 and 308 repeat the same one.
    if (s < 304 && r.method != "GET" && r.method != "HEAD") {
      r.method = "GET";
      r.body.clear();
      r.headers.erase(std::remove_if(r.headers.begin(), r.headers.end(),
                                     [](const auto& h) { return lowerCase(h.first).compare(0, 8, "content-") == 0; }),
                      r.headers.end());
    }
  }
}

}  // namespace net
}  // namespace EigenKleid

#endif  // EigenKleid_Network_H
