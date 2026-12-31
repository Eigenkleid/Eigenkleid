// EigenKleid: points in time, time zones and the texts of dates and durations, for datetime and duration.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_DateTime_H
#define EigenKleid_DateTime_H

#include "Host.h"
#include <chrono>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>

#include "ThreadSafe.h"

namespace EigenKleid {
namespace internal {
namespace dt {

constexpr double nan = std::numeric_limits<double>::quiet_NaN();
constexpr double daySeconds = 86400, dayMs = 86400000;
constexpr double epochDay = 719529;  // the day number of 1 January 1970

// Whole seconds since 1970 and the rest of a second in [0, 1); one double would lose the microseconds. The seconds of a
// time that does not exist (NaT) are NaN.
struct Instant {
  double s = nan, f = 0;
  bool missing() const { return std::isnan(s); }
};

// Up to this limit (285 million years) the whole seconds are exact; a later or earlier time does not exist.
constexpr double limit = 9e15;
inline Instant instant(double whole, double rest) {
  const double k = std::floor(rest);
  Instant t{whole + k, rest - k};
  if (!(std::abs(t.s) <= limit) || !std::isfinite(t.f)) return Instant();
  return t;
}
inline Instant shifted(const Instant& t, double ms) {
  const double k = std::floor(ms / 1000);
  return instant(t.s + k, t.f + (ms - 1000 * k) / 1000);
}
inline double msBetween(const Instant& a, const Instant& b) { return (a.s - b.s) * 1000 + (a.f - b.f) * 1000; }

struct Parts {
  double year = nan;
  int month = 1, day = 1, hour = 0, minute = 0, second = 0;
  double fraction = 0;
};

// Months and other parts outside of their usual range continue in the next or the previous unit.
inline Instant fromParts(double y, double mo, double d, double h, double mi, double s) {
  for (double x : {y, mo, d, h, mi, s})
    if (!(std::abs(x) <= limit)) return Instant();
  y += std::floor((mo - 1) / 12);
  const int month = int(mo - 1 - 12 * std::floor((mo - 1) / 12)) + 1;
  const double days = dayNumber(y, month) - 1 + d - epochDay;
  return instant(days * daySeconds + h * 3600 + mi * 60, s);
}

// The time of a day number, with only the digits of the seconds that the number can have.
inline Instant ofDayNumber(double n) {
  const DateVector v = dateVector(n);
  return fromParts(v[0], v[1], v[2], v[3], v[4], v[5]);
}

inline Parts partsOf(const Instant& t) {
  Parts p;
  if (t.missing()) return p;
  const double days = std::floor(t.s / daySeconds);
  const int rest = int(t.s - days * daySeconds);
  const DateVector v = dateVector(days + epochDay);
  p.year = v[0], p.month = int(v[1]), p.day = int(v[2]);
  p.hour = rest / 3600, p.minute = rest / 60 % 60, p.second = rest % 60, p.fraction = t.f;
  return p;
}
inline double dayOfYear(const Parts& p) { return dayNumber(p.year, p.month) + p.day - dayNumber(p.year, 1); }
// 0 for Sunday.
inline int dayOfWeek(const Instant& t) {
  const double d = std::floor(t.s / daySeconds) + 4;
  return int(d - 7 * std::floor(d / 7));
}

// The same day some months later; a day that the new month does not have becomes its last day.
inline Instant addMonths(const Instant& t, double months) {
  if (t.missing() || months == 0) return t;
  if (!(std::abs(months) <= limit)) return Instant();
  const Parts p = partsOf(t);
  const double m = p.month - 1 + months, y = p.year + std::floor(m / 12);
  const int month = int(m - 12 * std::floor(m / 12)) + 1;
  return fromParts(y, month, std::min(p.day, daysInMonth(y, month)), p.hour, p.minute, p.second + p.fraction);
}

// ---- time zones ----

struct ZoneType {
  double offset = 0;  // seconds to add to UTC
  std::string name;
};

// The rule for the times after the last change in a zone file, such as EST5EDT,M3.2.0,M11.1.0.
struct ZoneRule {
  struct Change {
    char kind = 'M';  // M: day of the week in a week of a month; J: day 1 to 365 without 29 February; 0: day 0 to 365
    int month = 1, week = 1, day = 0;
    double time = 7200;
    // Seconds since 1970 in local time.
    double in(double y) const {
      const double first = dayNumber(y, 1) - epochDay;
      if (kind == 'J') return (first + day - 1 + (day > 59 && isLeapYear(y))) * daySeconds + time;
      if (kind == '0') return (first + day) * daySeconds + time;
      const double start = dayNumber(y, month) - epochDay;
      int d = (day - dayOfWeek({start * daySeconds, 0}) + 7) % 7 + 7 * (week - 1);
      while (d >= daysInMonth(y, month)) d -= 7;
      return (start + d) * daySeconds + time;
    }
  };
  bool valid = false, twoTimes = false;
  ZoneType standard, summer;
  Change toSummer, toStandard;

  const ZoneType& at(double utc) const {
    if (!twoTimes) return standard;
    const double y = partsOf({utc + standard.offset, 0}).year;
    const double a = toSummer.in(y) - standard.offset, b = toStandard.in(y) - summer.offset;
    return (a < b ? utc >= a && utc < b : utc >= a || utc < b) ? summer : standard;
  }
};

class ZoneRuleReader {
 public:
  explicit ZoneRuleReader(const std::string& s) : m_text(s) {}
  ZoneRule read() {
    ZoneRule r;
    double x = 0;
    if (!name(r.standard.name) || !time(x)) return r;
    r.standard.offset = -x;  // the text counts the hours west of Greenwich
    if (m_pos < m_text.size()) {
      if (!name(r.summer.name)) return r;
      r.summer.offset = r.standard.offset + 3600;
      if (peek() != ',' && peek()) {
        if (!time(x)) return r;
        r.summer.offset = -x;
      }
      if (!change(r.toSummer) || !change(r.toStandard)) return r;
      r.twoTimes = true;
    }
    r.valid = m_pos == m_text.size();
    return r;
  }

 private:
  char peek() const { return m_pos < m_text.size() ? m_text[m_pos] : '\0'; }
  bool take(char c) { return peek() == c && ++m_pos; }
  bool name(std::string& out) {
    if (take('<')) {
      const size_t e = m_text.find('>', m_pos);
      if (e == std::string::npos) return false;
      out = m_text.substr(m_pos, e - m_pos);
      m_pos = e + 1;
      return true;
    }
    const size_t from = m_pos;
    while (std::isalpha(static_cast<unsigned char>(peek()))) ++m_pos;
    out = m_text.substr(from, m_pos - from);
    return out.size() >= 3;
  }
  bool integer(int& x) {
    const size_t from = m_pos;
    x = 0;
    while (peek() >= '0' && peek() <= '9' && m_pos - from < 4) x = 10 * x + (m_text[m_pos++] - '0');
    return m_pos > from;
  }
  // [+-]hh[:mm[:ss]]
  bool time(double& s) {
    const bool minus = take('-');
    if (!minus) take('+');
    int x = 0;
    if (!integer(x)) return false;
    s = x * 3600.0;
    for (double unit : {60.0, 1.0}) {
      if (!take(':')) break;
      if (!integer(x)) return false;
      s += unit * x;
    }
    if (minus) s = -s;
    return true;
  }
  bool change(ZoneRule::Change& c) {
    if (!take(',')) return false;
    if (take('M')) {
      if (!integer(c.month) || !take('.') || !integer(c.week) || !take('.') || !integer(c.day)) return false;
      if (c.month < 1 || c.month > 12 || c.week < 1 || c.week > 5 || c.day > 6) return false;
    } else {
      c.kind = take('J') ? 'J' : '0';
      if (!integer(c.day) || c.day > 365 || (c.kind == 'J' && c.day < 1)) return false;
    }
    return !take('/') || time(c.time);
  }

  std::string m_text;
  size_t m_pos = 0;
};

// The bytes of the zone file with this name from the folders of the system; empty without one.
inline std::string readZoneFile(const std::string& name) {
  // The name is a relative path inside of the folder of the zones.
  if (name.empty() || name.size() > 100 || name[0] == '/' || name.find("..") != std::string::npos) return "";
  for (char c : name)
    if (!std::isalnum(static_cast<unsigned char>(c)) && !std::strchr("_+-/", c)) return "";
  std::vector<std::string> folders{"/usr/share/zoneinfo", "/usr/lib/zoneinfo", "/usr/share/lib/zoneinfo"};
  if (const auto own = Environment::get("TZDIR")) folders.insert(folders.begin(), *own);
  for (const std::string& folder : folders) {
    host::ifstream in(folder + "/" + name, std::ios::binary);
    char start[4];
    if (in && in.read(start, 4) && std::string(start, 4) == "TZif")
      return "TZif" + std::string(std::istreambuf_iterator<char>(in), {});
  }
  return "";
}

// A time zone: UTC, a fixed offset such as +05:30, or a named zone from the files of the system.
class Zone {
 public:
  using Ptr = std::shared_ptr<const Zone>;
  const std::string& name() const { return m_name; }

  const ZoneType& at(double utc) const {
    const size_t k = size_t(std::upper_bound(m_changes.begin(), m_changes.end(), utc) - m_changes.begin());
    if (k == m_changes.size() && m_rule.valid) return m_rule.at(utc);
    return m_types[k ? m_typeOf[k - 1] : 0];
  }
  Instant toLocal(const Instant& t) const { return t.missing() ? t : Instant{t.s + at(t.s).offset, t.f}; }
  // A clock reading that occurs twice means the first one, and one that is left out is moved by the length of the gap.
  Instant toUtc(const Instant& t) const {
    if (t.missing()) return t;
    const double before = at(t.s - daySeconds).offset, after = at(t.s + daySeconds).offset;
    for (double x : {before, after})
      if (at(t.s - x).offset == x) return {t.s - x, t.f};
    return {t.s - before, t.f};
  }

  // Null when there is no such zone. Named zones need a function that gives the bytes of their files, readZoneFile; a
  // configuration without files has none.
  using Files = std::string (*)(const std::string&);
  static Ptr find(const std::string& name, Files files) {
    auto z = std::make_shared<Zone>();
    z->m_name = name;
    if (name == "UTC") z->m_types = {{0, "UTC"}};
    if (name == "UTC" || z->readOffset(name)) return z;
    if (!files) return nullptr;
    static std::mutex mutex;
    static std::map<std::string, Ptr> known;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto it = known.find(name);
    if (it != known.end()) return it->second;
    if (!z->parse(files(name))) return nullptr;
    return known[name] = z;
  }

 private:
  bool readOffset(const std::string& s) {
    const auto digit = [&](size_t k) { return s[k] >= '0' && s[k] <= '9'; };
    if (s.size() != 6 || (s[0] != '+' && s[0] != '-') || s[3] != ':') return false;
    for (size_t k : {1, 2, 4, 5})
      if (!digit(k)) return false;
    const int h = 10 * (s[1] - '0') + s[2] - '0', m = 10 * (s[4] - '0') + s[5] - '0';
    if (h > 23 || m > 59) return false;
    m_types = {{(s[0] == '-' ? -1 : 1) * (h * 3600.0 + m * 60.0), s}};
    return true;
  }
  // Ref: Olson et al., RFC 8536 (2019), section 3. https://doi.org/10.17487/RFC8536
  bool parse(const std::string& d) {
    size_t at = 0;
    if (!block(d, at, 4)) return false;
    if (d[4] == '\0') return true;
    if (!block(d, at, 8)) return false;
    if (at < d.size() && d[at] == '\n') {
      const size_t e = d.find('\n', at + 1);
      if (e != std::string::npos && e > at + 1) m_rule = ZoneRuleReader(d.substr(at + 1, e - at - 1)).read();
    }
    return true;
  }
  static int64_t integer(const std::string& d, size_t at, size_t size) {
    uint64_t x = static_cast<unsigned char>(d[at]) & 0x80 ? ~uint64_t(0) : 0;
    for (size_t k = 0; k < size; ++k) x = x << 8 | static_cast<unsigned char>(d[at + k]);
    return int64_t(x);
  }
  // One header with its data, whose times have the given number of bytes.
  bool block(const std::string& d, size_t& at, size_t size) {
    if (d.size() < at + 44 || d.compare(at, 4, "TZif") != 0) return false;
    size_t n[6];  // UT indicators, standard indicators, leap seconds, changes, types, characters
    for (size_t k = 0; k < 6; ++k) {
      const int64_t x = integer(d, at + 20 + 4 * k, 4);
      if (x < 0 || x > 1000000) return false;
      n[k] = size_t(x);
    }
    const size_t changes = at + 44, index = changes + n[3] * size, types = index + n[3], names = types + 6 * n[4];
    const size_t end = names + n[5] + n[2] * (size + 4) + n[1] + n[0];
    if (end > d.size() || n[4] == 0) return false;
    m_changes.clear(), m_typeOf.clear(), m_types.clear();
    for (size_t k = 0; k < n[3]; ++k) {
      m_changes.push_back(double(integer(d, changes + k * size, size)));
      m_typeOf.push_back(static_cast<unsigned char>(d[index + k]));
      if (m_typeOf.back() >= n[4] || (k && m_changes[k] <= m_changes[k - 1])) return false;
    }
    for (size_t k = 0; k < n[4]; ++k) {
      const size_t t = types + 6 * k, name = static_cast<unsigned char>(d[t + 5]);
      if (name >= n[5]) return false;
      const size_t stop = d.find('\0', names + name);
      if (stop >= names + n[5]) return false;
      m_types.push_back({double(integer(d, t, 4)), d.substr(names + name, stop - names - name)});
    }
    at = end;
    return true;
  }

  std::string m_name;
  std::vector<double> m_changes;
  std::vector<size_t> m_typeOf;
  std::vector<ZoneType> m_types;
  ZoneRule m_rule;
};

// The time now: UTC, or the reading of the local clock.
inline Instant now(bool local) {
  const auto t = std::chrono::system_clock::now();
  std::time_t s = std::chrono::system_clock::to_time_t(t);
  if (std::chrono::system_clock::from_time_t(s) > t) --s;
  const double rest = std::chrono::duration<double>(t - std::chrono::system_clock::from_time_t(s)).count();
  if (!local) return instant(double(s), rest);
  const std::tm l = localTime(s);
  return fromParts(l.tm_year + 1900.0, l.tm_mon + 1.0, l.tm_mday, l.tm_hour, l.tm_min, l.tm_sec + rest);
}

// ---- texts of dates ----

inline const char* const* monthNames() {
  static const char* const names[] = {"January", "February", "March",     "April",   "May",      "June",
                                      "July",    "August",   "September", "October", "November", "December"};
  return names;
}
inline const char* const* dayNames() {
  static const char* const names[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  return names;
}

inline std::string padded(double x, int width) {
  char buf[340];
  std::snprintf(buf, sizeof buf, "%0*.0f", width + (x < 0), x);
  return buf;
}

// A format such as "dd-MMM-yyyy HH:mm:ss": fields of equal letters, and other characters or 'text' as they are.
class DateFormat {
 public:
  struct Field {
    char letter = 0;  // 0 for text
    int count = 0;
    std::string text;
  };

  // False when the format has an unknown field.
  bool set(const std::string& format) {
    m_fields.clear();
    for (size_t k = 0; k < format.size();) {
      const char c = format[k];
      if (c == '\'') {
        const size_t from = ++k;
        std::string s;
        for (; k < format.size() && (format[k] != '\'' || format.compare(k, 2, "''") == 0); ++k) {
          s += format[k];
          k += format[k] == '\'';
        }
        text(k == from ? "'" : s);
        ++k;
      } else if (std::isalpha(static_cast<unsigned char>(c))) {
        const size_t from = k;
        while (k < format.size() && format[k] == c) ++k;
        const int n = int(k - from);
        if (!std::strchr("yuMdDeEHhmsSaZzXx", c) || n > (c == 'S' ? 9 : 5) || (c == 'e' && n < 3)) return false;
        m_fields.push_back({c, n, ""});
      } else {
        text(std::string(1, c));
        ++k;
      }
    }
    return true;
  }
  bool has(const char* letters) const {
    return std::any_of(m_fields.begin(), m_fields.end(),
                       [&](const Field& f) { return f.letter && std::strchr(letters, f.letter); });
  }

  // The text of a clock reading in a zone with this offset; without a zone, its fields are empty.
  std::string write(const Instant& local, const ZoneType* zone) const {
    if (local.missing()) return "NaT";
    const Parts p = partsOf(local);
    // Digits are cut, but not because of the last bits of the fraction.
    const double billionths = std::min(std::round(p.fraction * 1e9), 999999999.0);
    std::string out;
    for (const Field& f : m_fields) {
      const int n = f.count;
      switch (f.letter) {
        case 0:
          out += f.text;
          break;
        case 'y':
        case 'u':
          out += n == 2 ? padded(p.year - 100 * std::floor(p.year / 100), 2) : padded(p.year, n);
          break;
        case 'M':
          out += n <= 2 ? padded(p.month, n) : std::string(monthNames()[p.month - 1]).substr(0, cut(n));
          break;
        case 'd':
          out += padded(p.day, n);
          break;
        case 'D':
          out += padded(dayOfYear(p), n);
          break;
        case 'e':
        case 'E':
          out += std::string(dayNames()[dayOfWeek(local)]).substr(0, cut(std::max(n, 3)));
          break;
        case 'H':
          out += padded(p.hour, n);
          break;
        case 'h':
          out += padded((p.hour + 11) % 12 + 1, n);
          break;
        case 'm':
          out += padded(p.minute, n);
          break;
        case 's':
          out += padded(p.second, n);
          break;
        case 'S':
          out += padded(std::floor(billionths / std::pow(10.0, 9 - n)), n);
          break;
        case 'a':
          out += p.hour < 12 ? "AM" : "PM";
          break;
        default:
          if (zone) out += zoneText(f, *zone);
      }
    }
    return out;
  }

  struct Reading {
    Instant local;
    bool hasOffset = false;
    double offset = 0;
  };
  bool read(const std::string& s, Reading& r) const {
    double part[6] = {nan, nan, nan, 0, 0, 0};
    int half = -1;
    size_t at = 0;
    r = Reading();
    for (size_t k = 0; k < m_fields.size(); ++k) {
      const Field& f = m_fields[k];
      // Numbers without a character between them have the width that the format gives.
      const bool fixed = k + 1 < m_fields.size() && isNumber(m_fields[k + 1]);
      double x = 0;
      size_t digits = 0;
      switch (f.letter) {
        case 0:
          if (!skip(s, at, f.text)) return false;
          break;
        case 'y':
        case 'u':
          digits = f.count == 2 || fixed ? size_t(f.count) : f.count == 4 ? 4 : 9;
          if (!number(s, at, digits, fixed || f.count == 2, x)) return false;
          if (f.count == 2) {
            const double y = partsOf(now(true)).year;  // the year of these two digits that is not 50 years or more ago
            x += 100 * std::ceil((y - 49 - x) / 100);
          }
          part[0] = x;
          break;
        case 'M':
          if (f.count > 2) {
            const int m = nameAt(s, at, monthNames(), 12);
            if (m < 0) return false;
            part[1] = m + 1;
          } else if (!number(s, at, fixed ? size_t(f.count) : 2, fixed, part[1])) {
            return false;
          }
          break;
        case 'e':
        case 'E':
          if (nameAt(s, at, dayNames(), 7) < 0) return false;
          break;
        case 'd':
        case 'H':
        case 'h':
        case 'm':
        case 's':
          if (!number(s, at, fixed ? size_t(f.count) : 2, fixed, x)) return false;
          if (f.letter == 'h' && (x < 1 || x > 12)) return false;
          if (f.letter == 'h') half = std::max(half, 0);
          part[f.letter == 'd' ? 2 : f.letter == 'm' ? 4 : f.letter == 's' ? 5 : 3] = x;
          break;
        case 'S': {
          const size_t from = at;
          if (!number(s, at, fixed ? size_t(f.count) : 9, fixed, x)) return false;
          r.local.f = x / std::pow(10.0, double(at - from));
          break;
        }
        case 'a': {
          if (at + 2 > s.size() || std::tolower(static_cast<unsigned char>(s[at + 1])) != 'm') return false;
          const int c = std::tolower(static_cast<unsigned char>(s[at]));
          if (c != 'a' && c != 'p') return false;
          half = c == 'p' ? 12 : 0;
          at += 2;
          break;
        }
        case 'Z':
        case 'X':
        case 'x':
          if (!readOffset(s, at, r.offset)) return false;
          r.hasOffset = true;
          break;
        default:  // the short name of a zone is not unique, and the day of the year is only for output
          return false;
      }
    }
    if (s.find_first_not_of(" \t", at) != std::string::npos) return false;
    if (half >= 0 && has("h")) part[3] = std::fmod(part[3], 12) + half;
    // Without a date, a time is of today; other parts that are missing are the first ones.
    if (std::isnan(part[0])) {
      const Parts today = partsOf(now(true));
      if (std::isnan(part[1]) && std::isnan(part[2])) part[1] = today.month, part[2] = today.day;
      part[0] = today.year;
    }
    for (int k : {1, 2})
      if (std::isnan(part[k])) part[k] = 1;
    if (part[1] < 1 || part[1] > 12 || part[2] < 1 || part[2] > daysInMonth(part[0], int(part[1]))) return false;
    if (part[3] > 23 || part[4] > 59 || part[5] > 59) return false;
    r.local = fromParts(part[0], part[1], part[2], part[3], part[4], part[5] + r.local.f);
    return true;
  }

 private:
  static size_t cut(int n) { return n == 3 ? 3 : n == 5 ? 1 : std::string::npos; }
  static bool isNumber(const Field& f) {
    return f.letter && (std::strchr("yudHhmsSD", f.letter) || (f.letter == 'M' && f.count <= 2));
  }
  void text(const std::string& s) {
    if (m_fields.empty() || m_fields.back().letter) m_fields.push_back({0, 0, ""});
    m_fields.back().text += s;
  }
  static bool skip(const std::string& s, size_t& at, const std::string& t) {
    if (s.compare(at, t.size(), t) != 0) return false;
    at += t.size();
    return true;
  }
  static bool number(const std::string& s, size_t& at, size_t digits, bool all, double& x) {
    const size_t from = at;
    x = 0;
    while (at < s.size() && at - from < digits && s[at] >= '0' && s[at] <= '9') x = 10 * x + (s[at++] - '0');
    return at > from && (!all || at - from == digits);
  }
  // The position of the long or short name at this place, in any case; -1 without one.
  static int nameAt(const std::string& s, size_t& at, const char* const* names, int n) {
    for (const bool whole : {true, false})
      for (int k = 0; k < n; ++k) {
        const std::string name = std::string(names[k]).substr(0, whole ? std::string::npos : 3);
        if (at + name.size() > s.size()) continue;
        bool same = true;
        for (size_t j = 0; j < name.size(); ++j)
          same = same && std::tolower(static_cast<unsigned char>(s[at + j])) ==
                             std::tolower(static_cast<unsigned char>(name[j]));
        if (!same) continue;
        at += name.size();
        return k;
      }
    return -1;
  }
  static bool readOffset(const std::string& s, size_t& at, double& offset) {
    if (at < s.size() && s[at] == 'Z') {
      offset = 0;
      return ++at, true;
    }
    if (at >= s.size() || (s[at] != '+' && s[at] != '-')) return false;
    const double sign = s[at++] == '-' ? -1 : 1;
    double h = 0, m = 0;
    if (!number(s, at, 2, true, h)) return false;
    if (at < s.size() && s[at] == ':') {
      ++at;
      if (!number(s, at, 2, true, m)) return false;
    } else if (at < s.size() && s[at] >= '0' && s[at] <= '9' && !number(s, at, 2, true, m)) {
      return false;
    }
    offset = sign * (3600 * h + 60 * m);
    return h <= 23 && m <= 59;
  }
  static std::string zoneText(const Field& f, const ZoneType& z) {
    if (f.letter == 'z') return z.name;
    const bool iso = f.letter == 'X' || (f.letter == 'Z' && f.count == 5);
    if (iso && z.offset == 0) return "Z";
    const double a = std::abs(z.offset), h = std::floor(a / 3600), m = std::floor(a / 60) - 60 * h;
    const std::string hours = (z.offset < 0 ? "-" : "+") + padded(h, 2);
    if (f.letter != 'Z' && f.count == 1 && m == 0) return hours;
    const bool colon = f.letter == 'Z' ? f.count == 5 : f.count == 3 || f.count == 5;
    return hours + (colon ? ":" : "") + padded(m, 2);
  }

  std::vector<Field> m_fields;
};

// ---- texts of durations ----

// The digits after the point in "hh:mm:ss.SSS", 0 for the other formats, or -1 for a format that is not known.
// The milliseconds of a format with one unit, or 0. RunMat shows "s" as a number; the others are known from files only.
inline double durationUnit(const std::string& format) {
  if (format.size() != 1) return 0;
  switch (format[0]) {
    case 's':
      return 1000;
    case 'm':
      return 60000;
    case 'h':
      return 3600000;
    case 'd':
      return 86400000;
    case 'y':
      return 31556952000;
    default:
      return 0;
  }
}

inline int durationDigits(const std::string& format) {
  if (format == "hh:mm:ss" || format == "hh:mm" || format == "mm:ss" || durationUnit(format) > 0) return 0;
  const size_t n = format.size();
  if (n < 10 || n > 18 || format.compare(0, 9, "hh:mm:ss.") != 0) return -1;
  return format.find_first_not_of('S', 9) == std::string::npos ? int(n - 9) : -1;
}

inline std::string durationText(double ms, const std::string& format) {
  if (std::isnan(ms)) return "NaN";
  if (std::isinf(ms)) return ms < 0 ? "-Inf" : "Inf";
  if (const double unit = durationUnit(format); unit > 0) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.15g", ms / unit);
    return buf;
  }
  // Without digits in the format, the milliseconds that are not zero are shown.
  const int digits = durationDigits(format);
  const double unit = digits > 0 ? std::pow(10.0, digits) : 1000;  // the smallest part of a second
  double x = std::abs(ms) * (unit / 1000);
  if (x < 9007199254740992.0) x = std::round(x);
  const double whole = std::floor(x / unit), rest = x - unit * whole;
  const std::string sign = ms < 0 && x > 0 ? "-" : "";
  const double minutes = std::floor(whole / 60), hours = std::floor(minutes / 60);
  if (format == "hh:mm") return sign + padded(hours, 2) + ":" + padded(minutes - 60 * hours, 2);
  std::string s = padded(whole - 60 * minutes, 2);
  if (digits > 0) {
    s += "." + padded(rest, digits);
  } else if (rest > 0) {
    s += "." + padded(rest, 3);
    s.erase(s.find_last_not_of('0') + 1);
  }
  if (format == "mm:ss") return sign + padded(minutes, 2) + ":" + s;
  return sign + padded(hours, 2) + ":" + padded(minutes - 60 * hours, 2) + ":" + s;
}

// Such as "1y 2mo 3d 4h 5m 6s", without the parts that are zero.
inline std::string calendarText(double months, double days, double ms) {
  if (std::isnan(months + days + ms)) return "NaN";
  std::string s;
  const auto add = [&](double x, const char* unit) {
    if (x == 0) return;
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.15g", x);
    s += (s.empty() ? "" : " ") + std::string(buf) + unit;
  };
  const double years = std::trunc(months / 12), hours = std::trunc(ms / 3600000);
  const double minutes = std::trunc((ms - 3600000 * hours) / 60000);
  add(years, "y"), add(months - 12 * years, "mo"), add(days, "d");
  add(hours, "h"), add(minutes, "m"), add((ms - 3600000 * hours - 60000 * minutes) / 1000, "s");
  return s.empty() ? "0d" : s;
}

}  // namespace dt
}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_DateTime_H
