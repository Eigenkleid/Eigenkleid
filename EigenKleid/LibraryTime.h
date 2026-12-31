// EigenKleid: builtins and library functions for dates: datenum, datevec, datestr, weekday, eomday, addtodate,
// calendar.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_LibraryTime_H
#define EigenKleid_LibraryTime_H

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <limits>
#include <string>
#include <vector>

namespace EigenKleid {
namespace internal {

// ---- the calendar: day 1 is the first of January of year 0 ----

inline bool isLeapYear(double y) { return (std::fmod(y, 4) == 0 && std::fmod(y, 100) != 0) || std::fmod(y, 400) == 0; }
inline int daysInMonth(double y, int m) {
  static constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && isLeapYear(y) ? 29 : days[m - 1];
}

// The day number of the first of a month (1 to 12); the years are counted from March.
inline double dayNumber(double y, int m) {
  y -= m <= 2;
  const int k = (m + 9) % 12;
  return 365 * y + std::floor(y / 4) - std::floor(y / 100) + std::floor(y / 400) + (153 * k + 2) / 5 + 61;
}

// Year, month, day, hour, minute and second.
using DateVector = std::array<double, 6>;

// Parts of a year or a month count with the days until the same date one year later, or with the length of that month;
// months above 12 continue in the next years, and months below 1 count as 1.
inline double dateNumber(const DateVector& v) {
  double y = std::floor(v[0]), m = std::max(std::floor(v[1]), 1.0);
  double days = v[2] + (v[3] * 3600 + v[4] * 60 + v[5]) / 86400;
  if (!std::isfinite(y) || !std::isfinite(m) || !std::isfinite(days)) return v[0] + v[1] + days;
  if (v[0] != y) days += (v[0] - y) * (isLeapYear(m <= 2 ? y : y + 1) ? 366 : 365);
  const double part = std::max(v[1], 1.0) - m;
  y += std::floor((m - 1) / 12);
  const int month = int(std::fmod(m - 1, 12)) + 1;
  if (part != 0) days += part * daysInMonth(y, month);
  return dayNumber(y, month) - 1 + days;
}

// The seconds keep only the digits that the day number can have.
inline DateVector dateVector(double n) {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  if (!std::isfinite(n)) return {nan, nan, nan, nan, nan, nan};
  const double a = std::max(std::abs(n), 1.0);
  const double unit = std::exp2(std::ceil(std::log2(86400 * (std::nextafter(a, 2 * a) - a))));
  double day = std::floor(n), s = std::round(86400 * (n - day) / unit) * unit;
  if (s >= 86400) {
    s -= 86400;
    ++day;
  }
  const double z = day - 61, era = std::floor(z / 146097), e = z - era * 146097;
  double y = std::floor((e - std::floor(e / 1460) + std::floor(e / 36524) - std::floor(e / 146096)) / 365);
  const double d = e - (365 * y + std::floor(y / 4) - std::floor(y / 100)), k = std::floor((5 * d + 2) / 153);
  const double m = std::fmod(k + 2, 12) + 1, h = std::floor(s / 3600), mi = std::floor((s - 3600 * h) / 60);
  y += 400 * era + (m <= 2);
  return {y, m, d - std::floor((153 * k + 2) / 5) + 1, h, mi, s - 3600 * h - 60 * mi};
}

// ---- texts ----

// Reads one text with date formats such as 'dd-mmm-yyyy HH:MM:SS'.
class DateReader {
 public:
  DateReader(const std::string& text, double year, double pivot) : m_text(text), m_now(year), m_pivot(pivot) {
    const size_t e = m_text.find_last_not_of(" \t\n\r");
    m_text.erase(e == std::string::npos ? 0 : e + 1);
  }

  // The start of the text must have the format; the remainder is ignored.
  bool read(const std::string& format, DateVector& v) {
    reset();
    if (!match(format, false)) return false;
    v = result();
    return true;
  }

  // One of the known forms: a date, a time, or both.
  bool readAny(DateVector& v) {
    static const char* const dates[] = {"dd-mmm-yyyy", "mm/dd/yyyy",  "mm/dd/yy",    "yyyy/mm/dd",  "yyyy-mm-dd",
                                        "yyyymmdd",    "mmm-dd-yyyy", "dd mmm yyyy", "mmm dd yyyy", "mmm dd, yyyy",
                                        "mmm.dd,yyyy", "mmm.dd.yyyy", "dd-mmm-yy",   "mmm-dd,yyyy", "mmmyyyy",
                                        "mmmyy",       "mm/dd",       "yyyy-mm",     "yyyy"};
    reset();
    if (time() && atEnd()) {
      v = result();
      return true;
    }
    for (const char* f : dates) {
      reset();
      if (!match(f, true)) continue;
      if (!atEnd()) {
        const char c = m_text[m_pos];
        if (c != ' ' && c != 'T') continue;
        ++m_pos;
        const size_t start = m_pos;
        if (!(time() && atEnd())) {
          m_pos = start;
          if (!(c == 'T' && match("HHMMSS", true) && atEnd())) continue;
        }
      }
      v = result();
      return true;
    }
    return false;
  }

 private:
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
  char at(size_t k) const { return k < m_text.size() ? m_text[k] : '\0'; }
  bool atEnd() const { return m_pos == m_text.size(); }
  void skip() {
    while (at(m_pos) == ' ' || at(m_pos) == '\t') ++m_pos;
  }
  void reset() {
    m_pos = 0;
    m_date = {m_now, 1, 1, 0, 0, 0};
    m_half = -1;
    skip();
  }

  // The number of the name that the text continues with, from its first n letters (0: the full name), or -1.
  template <size_t Count>
  int name(const char* const (&names)[Count], size_t n, bool full) {
    for (size_t k = 0; k < Count; ++k) {
      const std::string s = names[k];
      const auto starts = [&](size_t m) {
        for (size_t i = 0; i < m; ++i)
          if (lower(at(m_pos + i)) != lower(s[i])) return false;
        m_pos += m;
        return true;
      };
      if (((full || n == 0) && starts(s.size())) || starts(3)) return int(k);
    }
    return -1;
  }
  int month(size_t n, bool full) {
    static const char* const names[] = {"January", "February", "March",     "April",   "May",      "June",
                                        "July",    "August",   "September", "October", "November", "December"};
    return name(names, n, full);
  }
  int weekday(size_t n) {
    static const char* const names[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    return name(names, n, false);
  }

  bool number(size_t least, size_t most, double& x) {
    size_t n = 0;
    x = 0;
    for (; n < most && digit(at(m_pos)); ++n) x = 10 * x + (m_text[m_pos++] - '0');
    return n >= least;
  }
  void fraction() {
    while (digit(at(m_pos))) ++m_pos;
  }
  // The seconds with their decimals, read as one number to be exact.
  void seconds(size_t start) {
    while (digit(at(m_pos))) ++m_pos;
    m_date[5] = std::strtod(m_text.substr(start, m_pos - start).c_str(), nullptr);
  }
  bool half() {
    const char c = lower(at(m_pos));
    if ((c != 'a' && c != 'p') || lower(at(m_pos + 1)) != 'm') return false;
    m_half = c == 'p';
    m_pos += 2;
    return true;
  }

  // H:MM, H:MM:SS or H:MM:SS.FFF, then AM, PM or Z.
  bool time() {
    if (!number(1, 2, m_date[3]) || at(m_pos) != ':') return false;
    ++m_pos;
    if (!number(2, 2, m_date[4])) return false;
    if (at(m_pos) == ':') {
      const size_t start = ++m_pos;
      if (!number(2, 2, m_date[5])) return false;
      if (at(m_pos) == '.') {
        ++m_pos;
        seconds(start);
      }
    }
    if (at(m_pos) == 'Z') {
      ++m_pos;
    } else {
      const size_t start = m_pos;
      skip();
      if (!half()) m_pos = start;
    }
    return inRange();
  }

  void year(size_t digits, double y) { m_date[0] = digits > 2 ? y : m_pivot + pmod(y - m_pivot, 100); }
  static double pmod(double a, double b) { return a - b * std::floor(a / b); }

  // With exact, a year must have all its digits and a month can have its full name.
  bool match(const std::string& f, bool exact) {
    size_t secondsAt = std::string::npos;
    for (size_t k = 0; k < f.size();) {
      const char c = f[k];
      size_t n = 1;
      while (k + n < f.size() && f[k + n] == c) ++n;
      const bool blank = c == ' ' || c == '\t';
      if (blank) {
        if (exact && at(m_pos) != ' ') return false;
        skip();
        k += n;
        continue;
      }
      const size_t least = exact && k > 0 && std::isalpha(static_cast<unsigned char>(f[k - 1])) ? 2 : 1;
      double x = 0;
      if ((c == 'y' || c == 'Y') && n >= 2) {
        n = n >= 4 ? 4 : 2;
        if (!number(exact ? n : 1, n, x) || (exact && f.size() == k + n && digit(at(m_pos)))) return false;
        year(n, x);
      } else if (c == 'm' && n >= 2) {
        n = std::min<size_t>(n, 4);
        if (n == 2) {
          skip();
          if (!number(least, 2, m_date[1])) return false;
        } else {
          const int m = month(n == 4 ? 0 : 3, exact);
          if (m < 0) return false;
          m_date[1] = m + 1;
        }
      } else if ((c == 'd' || c == 'D') && n >= 2) {
        n = std::min<size_t>(n, 4);
        if (n == 2) {
          skip();
          if (!number(least, 2, m_date[2])) return false;
        } else if (weekday(n == 4 ? 0 : 3) < 0) {
          return false;
        }
      } else if ((c == 'H' || c == 'M' || c == 'S' || c == 's') && n >= 2) {
        n = 2;
        skip();
        if (c == 'S' || c == 's') secondsAt = m_pos;
        if (!number(exact ? 2 : 1, 2, m_date[c == 'H' ? 3 : c == 'M' ? 4 : 5])) return false;
      } else if (c == 'F' && n >= 3) {
        n = 3;
        if (!digit(at(m_pos))) return false;
        if (secondsAt != std::string::npos && at(m_pos - 1) == '.') {
          seconds(secondsAt);
        } else {
          const size_t start = m_pos;
          fraction();
          m_date[5] += std::strtod(("0." + m_text.substr(start, m_pos - start)).c_str(), nullptr);
        }
      } else if ((c == 'A' || c == 'P') && k + 1 < f.size() && f[k + 1] == 'M') {
        n = 2;
        skip();
        if (!half()) return false;
      } else if (c == 'Q' && n >= 2) {
        n = 2;
        if (lower(at(m_pos)) != 'q') return false;
        ++m_pos;
        if (!number(1, 1, x) || x < 1 || x > 4) return false;
        m_date[1] = 3 * x - 2;
      } else {
        n = 1;
        if (at(m_pos) != c) return false;
        ++m_pos;
      }
      k += n;
    }
    return inRange();
  }

  bool inRange() const {
    return m_date[1] >= 1 && m_date[1] <= 12 && m_date[2] >= 1 && m_date[2] <= 31 && m_date[3] < 24 && m_date[4] < 60 &&
           m_date[5] < 60;
  }
  DateVector result() const {
    DateVector v = m_date;
    if (m_half >= 0) v[3] = std::fmod(v[3], 12) + 12 * m_half;
    return v;
  }

  std::string m_text;
  double m_now, m_pivot;
  size_t m_pos = 0;
  int m_half = -1;  // 0 for AM, 1 for PM
  DateVector m_date{};
};

static constexpr const char scriptTime[] = R"EL(
function s = date(), s = datestr(now, 1); end
% Text for date numbers, date vectors (rows of six values) or texts with a date; f is a format number or a format.
function s = datestr(d, f, pivot)
  el_check(nargin > 0, 'datestr', 'a date is needed'); if nargin < 2, f = []; end, if nargin < 3, pivot = []; end
  if isempty(d), s = ''; return; end
  if ischar(d) || isstring(d) || iscell(d), v = datevec(d, [], pivot);
  else
    el_check(isnumeric(d) && isreal(d) && all(isfinite(d(:))), 'datestr', 'the dates must be finite real numbers or texts'); v = double(d);
  end
  isvec = ismatrix(v) && size(v, 2) == 6 && all(all(v(:, 1:5) == fix(v(:, 1:5)) & v(:, 1:5) >= [-Inf 1 1 0 0] & v(:, 1:5) <= [Inf 12 31 23 59])) && all(v(:, 6) >= 0 & v(:, 6) < 60);
  if isvec, t = datenum(v(:, 1:3)) * 86400000 + round(v(:, 4:6) * [3600000; 60000; 1000]); else, t = round(v(:) * 86400000); end
  n = floor(t / 86400000); t = t - n * 86400000;
  if isempty(f), if all(t == 0), f = 1; elseif all(n == 0), f = 16; else, f = 0; end, end
  if isnumeric(f)
    el_check(isscalar(f) && any(f == 0:31), 'datestr', 'the format number must be an integer from 0 to 31');
    f = el_dateformat(f);
  end
  el_check(ischar(f) || isstring(f) && isscalar(f), 'datestr', 'the format must be a number or a text');
  [p, r] = regexp(char(f), '[yY]{4}|[yY]{2}|m{1,4}|[dD]{1,4}|HH|MM|SS|ss|FFF|AM|PM|QQ', 'match', 'split'); half = any(strcmp(p, 'AM') | strcmp(p, 'PM')); s = cell(numel(n), 1);
  months = {'January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'};
  days = {'Saturday', 'Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday'}; c = datevec(n);
  for k = 1:numel(n)
    y = c(k, 1); m = c(k, 2); d = c(k, 3); x = t(k); h = floor(x / 3600000); w = days{mod(n(k) - 1, 7) + 1}; o = r{1};
    for j = 1:numel(p)
      switch p{j}
        case {'yyyy', 'YYYY'}, q = sprintf('%04d', y);
        case {'yy', 'YY'}, q = sprintf('%02d', mod(y, 100));
        case 'mmmm', q = months{m};
        case 'mmm', q = months{m}(1:3);
        case 'mm', q = sprintf('%02d', m);
        case 'm', q = months{m}(1);
        case 'HH', if half, q = sprintf('%2d', mod(h - 1, 12) + 1); else, q = sprintf('%02d', h); end
        case 'MM', q = sprintf('%02d', mod(floor(x / 60000), 60));
        case {'SS', 'ss'}, q = sprintf('%02d', mod(floor(x / 1000), 60));
        case 'FFF', q = sprintf('%03d', mod(x, 1000));
        case {'AM', 'PM'}, if h < 12, q = 'AM'; else, q = 'PM'; end
        case 'QQ', q = sprintf('Q%d', ceil(m / 3));
        otherwise
          switch numel(p{j}), case 4, q = w; case 3, q = w(1:3); case 2, q = sprintf('%02d', d); otherwise, q = w(1); end
      end
      o = [o q r{j+1}];
    end
    s{k} = o;
  end
  s = char(s);
end
function f = el_dateformat(k)
  c = {'dd-mmm-yyyy HH:MM:SS', 'dd-mmm-yyyy', 'mm/dd/yy', 'mmm', 'm', 'mm', 'mm/dd', 'dd', 'ddd', 'd', 'yyyy', 'yy', 'mmmyy', 'HH:MM:SS', 'HH:MM:SS PM', 'HH:MM', 'HH:MM PM', 'QQ-YY', 'QQ', 'dd/mm', 'dd/mm/yy', 'mmm.dd,yyyy HH:MM:SS', 'mmm.dd,yyyy', 'mm/dd/yyyy', 'dd/mm/yyyy', 'yy/mm/dd', 'yyyy/mm/dd', 'QQ-YYYY', 'mmmyyyy', 'yyyy-mm-dd', 'yyyymmddTHHMMSS', 'yyyy-mm-dd HH:MM:SS'};
  f = c{k + 1};
end
% Seconds from t0 to t1, both in the form of clock.
function s = etime(t1, t0)
  el_check(nargin == 2 && isnumeric(t1) && isnumeric(t0) && size(t1, 2) == 6 && size(t0, 2) == 6, 'etime', 'two times with six columns are needed');
  s = 86400 * (datenum(double(t1(:, 1:3))) - datenum(double(t0(:, 1:3)))) + (t1(:, 4:6) - t0(:, 4:6)) * [3600; 60; 1];
end
% Numbers of the days in the week, with Sunday as 1, and their names.
function [n, s] = weekday(d, varargin)
  narginchk(1, 3); long = false;
  for k = 1:numel(varargin)
    el_check(any(strcmp(varargin{k}, {'long', 'short', 'en_US', 'local'})), 'weekday', 'the form must be long or short'); long = long || strcmp(varargin{k}, 'long');
  end
  if iscell(d) || isstring(d), d = reshape(datenum(d), size(d)); elseif ischar(d), d = datenum(d); end
  el_check(isnumeric(d) && isreal(d), 'weekday', 'the dates must be real numbers or texts'); n = mod(floor(double(d)) - 2, 7) + 1;
  if nargout > 1
    names = {'Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'}; s = names(n(:));
    if ~long, s = cellfun(@(t) t(1:3), s, 'UniformOutput', false); end, s = char(s);
  end
end
% Last day of the month.
function d = eomday(y, m)
  narginchk(2, 2); el_check(isnumeric(y) && isnumeric(m) && all(m(:) >= 1 & m(:) <= 12 & m(:) == fix(m(:))), 'eomday', 'the months must be integers from 1 to 12');
  y = y + zeros(size(m)); m = m + zeros(size(y)); n = [31 28 31 30 31 30 31 31 30 31 30 31]; d = reshape(n(m), size(m));
  d = d + (m == 2 & (mod(y, 4) == 0 & mod(y, 100) ~= 0 | mod(y, 400) == 0));
end
% Adds q units of time to dates; after a change of the month, a day that the new month does not have becomes its last day.
function d = addtodate(d, q, f)
  narginchk(3, 3); el_check(ischar(f) && isrow(f) || isstring(f) && isscalar(f), 'addtodate', 'the unit must be a text');
  if ischar(d) || iscell(d) || isstring(d), d = datenum(d); end
  el_check(isnumeric(d) && isnumeric(q) && (isscalar(d) || isscalar(q) || numel(d) == numel(q)), 'addtodate', 'the numbers of dates and quantities must match');
  if ~isscalar(d) && ~isscalar(q), q = reshape(q, size(d)); end
  k = find(strcmpi(regexprep(char(f), 's$', ''), {'year', 'month', 'day', 'hour', 'minute', 'second', 'millisecond'}));
  if isempty(k), error('EigenKleid:addtodate:badUnit', 'addtodate: Invalid time unit: %s', char(f)); end
  u = [1 24 1440 86400 86400000]; if k > 2, d = d + q / u(k-2); return; end
  el_check(all(q(:) == fix(q(:))), 'addtodate', 'the numbers of years and months must be integers');
  s = size(d + q); d = d + zeros(s); v = datevec(d(:)); if k == 1, d = reshape(datenum(v(:, 1) + q(:), v(:, 2), v(:, 3)), s) + (d - floor(d)); return; end
  m = 12 * v(:, 1) + v(:, 2) - 1 + q(:); y = floor(m / 12); m = m - 12 * y + 1;
  d = reshape(datenum(y, m, min(v(:, 3), eomday(y, m))), s) + (d - floor(d));
end
% The weeks of a month, one per row from Sunday; without an output they are shown.
function c = calendar(d, m)
  if nargin == 0, d = now(); elseif nargin == 2, d = datenum(d, m, 1); elseif isnumeric(d) && any(numel(d) == [3 6]), d = datenum(d); end
  el_check(~isnumeric(d) || isscalar(d) && isfinite(d), 'calendar', 'one month is needed'); v = datevec(d); el_check(isrow(v), 'calendar', 'one month is needed'); n = eomday(v(1), v(2)); k = weekday(datenum(v(1), v(2), 1));
  t = zeros(7, 6); t(k:k+n-1) = 1:n; t = t.';
  if nargout > 0, c = t; return; end
  fprintf('%s\n     S     M    Tu     W    Th     F     S\n', [blanks(18) datestr([v(1) v(2) 1 0 0 0], 'mmm yyyy')]);
  for r = 1:6
    for j = 1:7, if t(r, j) == v(3) && nargin == 0, fprintf(' %5s', sprintf('*%d', t(r, j))); else, fprintf(' %5d', t(r, j)); end, end
    fprintf('\n');
  end
end
)EL";

template <typename Config>
void Lib<Config>::registerTime(In& in) {
  using B = typename In::Builtin;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f)); };

  static const auto currentYear = [] {
    const std::time_t s = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    return localTime(s).tm_year + 1900.0;
  };
  static const auto isTexts = [](const Array& a) {
    return a.is(ClassId::Char) || a.is(ClassId::String) || a.is(ClassId::Cell);
  };
  // The dates of texts; options are the format and the pivot year, in this order, and each can be left out or empty.
  static const auto datesOf = [](const Values& a, const std::string& who) {
    const double year = currentYear();
    double pivot = year - 50;
    std::string format;
    for (size_t k = 1; k < a.size(); ++k) {
      if (a[k].numel() == 0) continue;
      if (k == 1 && isText(a[k])) {
        format = a[k].text();
      } else if (isNumericClass(a[k].classId()) && a[k].numel() == 1 && !a[k].isComplex()) {
        pivot = num(a[k]);
      } else {
        raise(who + ": the format must be text and the pivot year a number", "EigenKleid:" + who + ":badOption");
      }
    }
    std::vector<DateVector> v;
    for (const std::string& s : textRows(a[0])) {
      DateReader r(s, year, pivot);
      v.emplace_back();
      if (!(format.empty() ? r.readAny(v.back()) : r.read(format, v.back())))
        raise(who + ": the text '" + s + "' is not a date in " + (format.empty() ? "a known form" : "this format"),
              "EigenKleid:" + who + ":badDate");
    }
    return v;
  };

  // [year, month, day, hour, minute, second] = datevec(date, format, pivot), or one matrix with six columns.
  def("datevec", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 3);
    std::vector<DateVector> v;
    Dims d;
    ClassId c = ClassId::Double;
    if (isTexts(a[0])) {
      v = datesOf(a, "datevec");
      d = {Eigen::Index(v.size()), 1};
    } else {
      if (!isArithmeticClass(a[0].classId()) || a[0].isComplex() || a.size() > 1)
        raise("datevec: the dates must be real numbers or texts", "EigenKleid:datevec:badInput");
      for (double x : a[0].convertedTo<double>()) v.push_back(dateVector(x));
      d = a[0].dims();
      if (isNumericClass(a[0].classId())) c = a[0].classId();
    }
    const size_t n = v.size();
    Values out;
    std::vector<double> all;
    for (size_t j = 0; j < 6; ++j) {
      std::vector<double> x(n);
      for (size_t k = 0; k < n; ++k) x[k] = v[k][j];
      if (nargout > 1)
        out.push_back(O::convert(Array::make(ClassId::Double, d, std::move(x)), c));
      else
        all.insert(all.end(), x.begin(), x.end());
    }
    if (nargout > 1) return out;
    return one(O::convert(Array::make(ClassId::Double, {Eigen::Index(n), 6}, std::move(all)), c));
  });
  // Days from year 0: of texts, of date vectors in rows, or of the years, months, days, hours, minutes and seconds.
  def("datenum", [](In&, Values& a, int) -> Values {
    nargs(a, 1, 6);
    std::vector<double> r;
    if (isTexts(a[0])) {
      nargs(a, 1, 3);
      for (const DateVector& v : datesOf(a, "datenum")) r.push_back(dateNumber(v));
      const Eigen::Index n = Eigen::Index(r.size());
      return one(Array::make(ClassId::Double, {n, 1}, std::move(r)));
    }
    if (a.size() == 1 && a[0].is(ClassId::Double) && a[0].numel() == 0) return one(Array());
    for (const Array& x : a)
      if (!x.is(ClassId::Double) || x.isComplex())
        raise("datenum: all inputs must be real numbers of class double", "EigenKleid:datenum:badInput");
    if (a.size() == 1) {
      const Eigen::Index n = a[0].rows(), c = a[0].cols();
      if (a[0].ndims() > 2 || c < 3 || c > 6)
        raise("datenum: a date vector must have 3 to 6 columns", "EigenKleid:datenum:badInput");
      const std::vector<double> x = a[0].convertedTo<double>();
      for (Eigen::Index i = 0; i < n; ++i) {
        DateVector v{};
        for (Eigen::Index j = 0; j < c; ++j) v[size_t(j)] = x[size_t(i + j * n)];
        r.push_back(dateNumber(v));
      }
      return one(Array::make(ClassId::Double, {n, 1}, std::move(r)));
    }
    nargs(a, 3, 6);
    Dims d{1, 1};
    std::vector<std::vector<double>> x;
    for (const Array& e : a) {
      if (e.numel() != 1) {
        if (numelOf(d) != 1 && d != e.dims())
          raise("datenum: all inputs must have the same size or be scalars", "EigenKleid:datenum:sizeMismatch");
        d = e.dims();
      }
      x.push_back(e.convertedTo<double>());
    }
    for (size_t k = 0; k < size_t(numelOf(d)); ++k) {
      DateVector v{};
      for (size_t j = 0; j < x.size(); ++j) v[j] = x[j].size() == 1 ? x[j][0] : x[j][k];
      r.push_back(dateNumber(v));
    }
    return one(Array::make(ClassId::Double, d, std::move(r)));
  });
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_LibraryTime_H
