// Tests of datetime, duration and calendarDuration.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace {

struct Datetimes : ::testing::Test {
  Quiet q;
  void yes(const std::string& code) {
    try {
      EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code;
    } catch (const Eigenkleid::Error& e) {
      ADD_FAILURE() << code << "\n  " << e.message();
    }
  }
  std::string errorOf(const std::string& code) {
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return "";
  }
  std::string shown(const std::string& code) {
    q.out.clear();
    q.in.eval(code);
    return q.out;
  }
};

// The zones of the system; a computer without the files skips these tests.
struct NamedZones : Datetimes {
  void SetUp() override {
    if (Eigenkleid::internal::dt::readZoneFile("America/New_York").empty()) GTEST_SKIP() << "no time zone files";
  }
};

TEST_F(Datetimes, Construction) {
  yes("strcmp(char(datetime(2024, 3, 14)), '14-Mar-2024')");
  yes("strcmp(char(datetime(2024, 3, 14, 15, 9, 26.5)), '14-Mar-2024 15:09:26')");
  yes("strcmp(char(datetime(2024, 1, 1, 0, 0, 0)), '01-Jan-2024')");
  yes("isequal(datetime(2024, 1, 1, 1, 2, 3, 250), datetime(2024, 1, 1, 1, 2, 3.25))");
  yes("isequal(size(datetime([2024 2025], [1 6], 15)), [1 2])");
  yes("isequal(datetime([2024 1 2; 2025 1 2]), datetime([2024; 2025], 1, 2))");
  yes("isequal(datetime([2024 1 2 3 4 5.5]), datetime(2024, 1, 2, 3, 4, 5.5))");
  // Parts outside of their range continue in the next unit.
  yes("isequal(datetime(2024, 13, 1), datetime(2025, 1, 1)) && isequal(datetime(2024, 0, 1), datetime(2023, 12, 1))");
  yes("isequal(datetime(2024, -1, 1), datetime(2023, 11, 1))");
  yes("isequal(datetime(2024, 1, 1, 25, 0, 0), datetime(2024, 1, 2, 1, 0, 0))");
  yes("isnat(datetime(2024, 1, NaN)) && isequal(size(NaT(2, 3)), [2 3]) && isequal(size(NaT(2)), [2 2])");
  yes("isequal(size(datetime([])), [0 0]) && isempty(datetime(''))");
  yes("isdatetime(datetime) && isscalar(datetime('now')) && ~isdatetime(3) && isobject(datetime)");
  yes("d = datetime('today'); isequal([hour(d) minute(d) second(d)], [0 0 0])");
  yes("days(datetime('tomorrow') - datetime('yesterday')) >= 2");
  yes("exist('datetime', 'class') == 8 && exist('duration', 'class') == 8 && exist('datetime') == 5");
  yes("isa(datetime, 'datetime') && ~isa(datetime, 'handle') && strcmp(class(hours(1)), 'duration')");
  EXPECT_EQ(errorOf("datetime(2024, 1, 1.5)"), "Eigenkleid:datetime:notInteger");
  EXPECT_EQ(errorOf("datetime([2024 2025], [1; 2], 1)"), "Eigenkleid:datetime:sizeMismatch");
  EXPECT_EQ(errorOf("datetime(2024, 1)"), "Eigenkleid:datetime:badInput");
  EXPECT_EQ(errorOf("datetime(1, 'ConvertFrom', 'foo')"), "Eigenkleid:datetime:badOption");
}

TEST_F(Datetimes, TextsToTimes) {
  for (const char* s : {"2024-03-14", "14-Mar-2024", "14-mar-2024", "03/14/2024", "2024/03/14"})
    yes("isequal(datetime('" + std::string(s) + "'), datetime(2024, 3, 14))");
  for (const char* s : {"2024-03-14 10:11:12", "14-Mar-2024 10:11:12", "03/14/2024 10:11:12", "2024-03-14T10:11:12",
                        "2024-03-14T10:11:12Z", "2024-03-14T12:11:12+02:00", "2024-03-14T04:41:12-05:30"})
    yes("isequal(datetime('" + std::string(s) + "'), datetime(2024, 3, 14, 10, 11, 12))");
  yes("isequal(datetime('2024-03-14 10:11'), datetime(2024, 3, 14, 10, 11, 0))");
  yes("second(datetime('2024-03-14 10:11:12.345')) == 12.345");
  yes("isequal(datetime({'2024-01-01', '2025-01-01'}), datetime([2024 2025], 1, 1))");
  yes("isequal(datetime([\"2024-01-01\"; \"NaT\"]) == datetime(2024, 1, 1), [true; false])");
  yes("isequal(datetime('8 April 2015', 'InputFormat', 'd MMMM yyyy'), datetime(2015, 4, 8))");
  yes("isequal(datetime('02-01-2024', 'InputFormat', 'dd-MM-yyyy'), datetime(2024, 1, 2))");
  yes("isequal(datetime('3:04 PM, 2 Jan 2024', 'InputFormat', 'h:mm a, d MMM yyyy'), datetime(2024, 1, 2, 15, 4, 0))");
  // Microseconds are kept.
  yes("d = datetime('20240102030405123456', 'InputFormat', 'yyyyMMddHHmmssSSSSSS'); "
      "strcmp(char(d, 'ss.SSSSSS'), '05.123456')");
  for (const char* s : {"foo", "2024-13-01", "2023-02-29", "2024-01-01x", "2024-01-01 25:00"})
    EXPECT_EQ(errorOf("datetime('" + std::string(s) + "')"), "Eigenkleid:datetime:badDate") << s;
  EXPECT_EQ(errorOf("datetime({'2024-01-01', 'foo'})"), "Eigenkleid:datetime:badDate");
  EXPECT_EQ(errorOf("datetime('2024-01-02', 'InputFormat', 'dd-MM-yyyy')"), "Eigenkleid:datetime:badDate");
  EXPECT_EQ(errorOf("datetime('2024', 'InputFormat', 'qqqq')"), "Eigenkleid:datetime:badFormat");
}

TEST_F(Datetimes, Formats) {
  q.in.eval("d = datetime(2024, 1, 2, 15, 4, 5.678);");
  const std::pair<const char*, const char*> cases[] = {{"dd/MM/yy", "02/01/24"},
                                                       {"EEEE d MMM yyyy", "Tuesday 2 Jan 2024"},
                                                       {"eee dd MMMM uuuu", "Tue 02 January 2024"},
                                                       {"h:mm:ss.SSS a", "3:04:05.678 PM"},
                                                       {"yyyy-MM-dd''T''HH:mm:ss.SS", "2024-01-02T15:04:05.67"},
                                                       {"D", "2"},
                                                       {"HHmmss", "150405"}};
  for (const auto& c : cases) yes("strcmp(char(d, '" + std::string(c.first) + "'), '" + c.second + "')");
  yes("d.Format = 'yyyy-MM-dd'; strcmp(char(d), '2024-01-02') && strcmp(d.Format, 'yyyy-MM-dd')");
  yes("strcmp(char(datetime('2024-01-02', 'Format', 'dd/MM/yy')), '02/01/24')");
  yes("strcmp(char(NaT), 'NaT')");
  yes("isequal(char(datetime(2024, 1, 1:2)), ['01-Jan-2024'; '02-Jan-2024'])");
  yes("isequal(string(datetime(2024, 1, 1:2)), [\"01-Jan-2024\" \"02-Jan-2024\"])");
  yes("isequal(cellstr(datetime(2024, 1, 1:2)), {'01-Jan-2024', '02-Jan-2024'})");
  EXPECT_EQ(errorOf("d.Format = 'foo';"), "Eigenkleid:datetime:badFormat");
  EXPECT_EQ(shown("d = datetime(2024, 1, 1:2)"),
            "d =\n\n  1\xc3\x97"
            "2 datetime array\n\n   01-Jan-2024   02-Jan-2024\n\n");
  EXPECT_EQ(shown("h = hours(2.5)"), "h =\n\n  duration\n\n   02:30:00\n\n");
  EXPECT_EQ(shown("s.a = datetime(2024, 1, 1)"), "s =\n\n  struct with fields:\n\n    a: 01-Jan-2024\n\n");
  EXPECT_EQ(shown("c = {hours(1)}"),
            "c =\n\n  1\xc3\x97"
            "1 cell array\n\n    {[01:00:00]}\n\n");
}

TEST_F(Datetimes, Parts) {
  q.in.eval("d = datetime(2024, 2, 1, 5, 6, 7.5);");
  yes("isequal([year(d) month(d) day(d) hour(d) minute(d) second(d)], [2024 2 1 5 6 7.5])");
  yes("isequal([d.Year d.Month d.Day d.Hour d.Minute d.Second], [2024 2 1 5 6 7.5])");
  yes("isequal({day(d, 'name') day(d, 'shortname')}, {{'Thursday'} {'Thu'}}) && day(d, 'dayofweek') == 5");
  yes("isequal({month(d, 'name') month(d, 'shortname')}, {{'February'} {'Feb'}}) && day(d, 'dayofyear') == 32");
  yes("year('2024-01-01') == 2024 && year(738000) == 2020 && isnan(year(NaT))");
  yes("isequal(datevec(d), [2024 2 1 5 6 7.5]) && datenum(d) == datenum(2024, 2, 1, 5, 6, 7.5)");
  yes("weekday(d) == 5 && strcmp(datestr(datetime(2024, 1, 1, 12, 0, 0)), '01-Jan-2024 12:00:00')");
  yes("isequal(calendar(d), calendar(2024, 2))");
  // Before 1970 and before year 0.
  yes("isequal(datevec(datetime(1900, 2, 28, 23, 59, 59.25)), [1900 2 28 23 59 59.25])");
  yes("isequal(datevec(datetime(-5, 3, 1)), [-5 3 1 0 0 0])");
  yes("n = 1:7919:800000; isequal(datenum(datetime(n, 'ConvertFrom', 'datenum')), n)");
}

TEST_F(Datetimes, Arithmetic) {
  q.in.eval("a = datetime(2024, 4, 9); b = datetime(2024, 4, 16);");
  yes("e = b - a; isduration(e) && days(e) == 7 && isequal(a + 7, b) && isequal(7 + a, b) && isequal(b - 7, a)");
  yes("isequal(a + hours(25), datetime(2024, 4, 10, 1, 0, 0)) && isequal(b - days(7), a)");
  yes("a < b && a <= a && b > a && a == a && a ~= b && ~(NaT == NaT) && NaT ~= NaT && ~(NaT < a)");
  yes("isequal([a b] == [a a], [true false]) && isequal(size([a b] - [a; b]), [2 2])");
  yes("isequal(size(NaT(0, 1) + 1), [0 1])");
  yes("isequal(b - [a b], days([7 0])) && isnan(NaT - a)");
  yes("t = a + milliseconds(0.25); milliseconds(t - a) == 0.25");
  yes("hours(1) + minutes(30) == hours(1.5) && hours(1) + 1 == hours(25) && days([1 2]) > 1 == [false true]; all(ans)");
  yes("hours(1) * 3 == hours(3) && 2 * hours(1) == hours(2) && hours(3) / 2 == hours(1.5) && hours(3) / hours(1) == 3");
  yes("-hours(1) == hours(-1) && abs(hours(-1)) == hours(1) && isequal(uminus(hours([1 2])), hours([-1 -2]))");
  yes("e = days([1 -2]); e.Format = 'hh:mm'; n = e.uminus(); strcmp(n.Format, 'hh:mm') && isequal(days(n), [-1 2])");
  for (const char* s : {"a + a", "a * 2", "hours(1) - a", "a == 1", "hours(1) * hours(1)", "hours(1) + 'a'", "a & a"})
    EXPECT_NE(errorOf(s), "") << s;
}

TEST_F(Datetimes, Elements) {
  q.in.eval("d = datetime(2024, 1, 1:3);");
  yes("isequal(d(2), datetime(2024, 1, 2)) && isequal(d(end), datetime(2024, 1, 3)) && isequal(size(d(:)), [3 1])");
  yes("isequal(size(d'), [3 1]) && isequal(d([true false true]), d([1 3])) && isequal(d(1, 2:3), d(2:3))");
  yes("x = d; x(2) = datetime(2030, 1, 1); isequal(year(x), [2024 2030 2024]) && isequal(year(d), [2024 2024 2024])");
  yes("x = d; x(5) = d(1); isequal(isnat(x), [false false false true false])");
  yes("x = d; x(2) = []; isequal(x, d([1 3]))");
  yes("x = d; x(2) = NaT; isequal(isnat(x), [false true false])");
  yes("clear x; x(3) = d(1); isequal(isnat(x), [true true false])");
  yes("clear x; x(2, 1) = hours(1); isequal(hours(x), [0; 1])");
  yes("isequal([d; d](2, :), d) && isequal([d NaT], d) == false && isequal([[] d], d)");
  yes("isequal(vertcat(d, d), [d; d]) && isequal(horzcat(d(1), d(2:3)), d) && isequal(cat(1, d', d'), [d d]')");
  yes("isequal(reshape(d, 3, 1), d') && isequal(size(repmat(d(1), 2, 3)), [2 3]) && isequal(fliplr(d), d([3 2 1]))");
  yes("k = 0; for t = d, k = k + day(t); end, k == 6");
  yes("isequal(arrayfun(@day, d), 1:3) && isequal(cellfun(@day, {d(1), d(2)}), [1 2])");
  yes("switch d(2), case {d(1), 5}, r = 1; case d(2), r = 2; otherwise, r = 3; end, r == 2");
  yes("numel(d) == 3 && length(d) == 3 && isrow(d) && ~isempty(d) && ndims(d) == 2 && isvector(d)");
  yes("s.t = d; s.t(2) = d(1); s.t(3).Format = 'yyyy'; isequal(s.t, d([1 1 3]))");
  yes("e = hours([2 3]); e.Format = 'hh:mm'; f = e(2); f.Format = 's'; strcmp(e.Format, 'hh:mm') && strcmp(char(f), "
      "'10800')");
  yes("c = [{d(1)} {hours(1)}]; iscell(c) && numel(c) == 2");
  yes("t = table([1; 2; 3], d'); isequal(t.Var2(2), d(2)) && isequal(t(2:3, :).Var2, d(2:3)')");
  for (const char* s : {"d(4)", "d(2) = 5;", "[d hours(1)]", "d(2) = 'x';", "[d 'x']", "d(0)"})
    EXPECT_NE(errorOf(s), "") << s;
}

// Functions in the subscripts that change or delete the variable.
TEST_F(Datetimes, SubscriptsThatChangeTheVariable) {
  const std::string start = "global d; d = datetime(2024, 1, 1:3); ";
  EXPECT_EQ(shown(start + "d(g()) = d(3); fprintf('%d ', day(d));\n"
                          "function k = g(), global d; d = datetime(2024, 1, 4:7); k = 2; end"),
            "4 3 6 7 ");
  EXPECT_EQ(shown(start + "d(g()) = d(3); fprintf('%d ', day(d));\nfunction k = g(), global d; d = 5; k = 2; end"),
            "1 3 3 ");
  EXPECT_EQ(shown("global s; s = struct(); s.t = datetime(2024, 1, 1:3); s.t(g()) = s.t(3); fprintf('%d ', day(s.t));\n"
                  "function k = g(), global s; for i = 1:40, s.(sprintf('f%d', i)) = i; end, k = 2; end"),
            "1 3 3 ");
  EXPECT_EQ(shown("global s; s = struct(); s.t = datetime(2024, 1, 1:3); s.t(g()).Format = 'dd'; fprintf('%d ', "
                  "day(s.t));\nfunction k = g(), global s; s = 3; k = 2; end"),
            "1 2 3 ");
}

TEST_F(Datetimes, LibraryFunctions) {
  q.in.eval("d = datetime(2024, 1, [2 3 1]);");
  yes("[s, k] = sort(d); isequal(s, d([3 1 2])) && isequal(k, [3 1 2])");
  yes("s = sort([d(1) NaT d(3)]); isequal(day(s(1:2)), [1 2]) && isnat(s(3))");
  yes("[m, k] = max(d); isequal(m, d(2)) && k == 2 && isequal(min(d), d(3)) && isequal(min([d NaT]), d(3))");
  yes("isequal(max(d, d(1)), d([1 2 1])) && isequal(unique([d d]), d([3 1 2])) && issorted(sort(d))");
  yes("isequal(ismember(d, d(2)), [false true false])");
  yes("isequal(diff(d), days([1 -2])) && isequal(mean(d), d(1)) && isequal(median(d), d(1))");
  yes("isequal(sum(hours([1 2])), hours(3)) && isequal(mean(hours([1 2])), hours(1.5)) && isequal(max(hours([1 2])), "
      "hours(2))");
  yes("isequal(datetime(2024, 1, 1):datetime(2024, 1, 3), sort(d)) && isequal(hours(1):hours(1):hours(3), hours(1:3))");
  yes("isequal(datetime(2024, 1, 1):hours(12):datetime(2024, 1, 2), datetime(2024, 1, 1) + hours([0 12 24]))");
  yes("isequal(isnan(hours([1 NaN])), [false true]) && isequal(ismissing([d(1) NaT]), [false true])");
  // Two times that differ only after the last digit of one double.
  yes("t = datetime(2024, 1, 1, 0, 0, 0.1); u = t + milliseconds(1e-5); u > t && isequal(max([t u]), u)");
  for (const char* s : {"max(d, 5)", "isnat(3)", "posixtime(3)", "hours(datetime)", "hours('a')"})
    EXPECT_NE(errorOf(s), "") << s;
}

TEST_F(Datetimes, Durations) {
  const std::pair<const char*, const char*> cases[] = {{"duration(1, 30, 45)", "01:30:45"},
                                                       {"duration(1, 30, 45.25)", "01:30:45.25"},
                                                       {"duration(1, 2, 3, 500)", "01:02:03.5"},
                                                       {"duration(-1, 0, 0)", "-01:00:00"},
                                                       {"duration(100, 0, 0)", "100:00:00"},
                                                       {"milliseconds(5)", "00:00:00.005"},
                                                       {"seconds(1.23456)", "00:00:01.235"},
                                                       {"seconds(59.9999)", "00:01:00"},
                                                       {"seconds(NaN)", "NaN"},
                                                       {"seconds(-Inf)", "-Inf"},
                                                       {"hours(1) - minutes(5)", "00:55:00"}};
  for (const auto& c : cases) yes("strcmp(char(" + std::string(c.first) + "), '" + c.second + "')");
  yes("isequal(duration([1 2 3; 4 5 6]), duration([1; 4], [2; 5], [3; 6]))");
  yes("isequal(hours(duration(logical([1 0]), 0, 0)), [1 0]) && isequal(size(hours(zeros(0, 3))), [0 3])");
  yes("seconds(seconds(2.5)) == 2.5 && days(years(1)) == 365.2425 && minutes(hours(1)) == 60 && "
      "seconds(seconds(int32(5))) == 5");
  yes("x = seconds(1.23456); x.Format = 'hh:mm:ss.SSS'; strcmp(char(x), '00:00:01.235')");
  yes("x = hours(30.5); strcmp(char(x, 'hh:mm'), '30:30') && strcmp(char(x, 'mm:ss'), '1830:00')");
  EXPECT_EQ(errorOf("duration(1)"), "Eigenkleid:duration:badInput");
  EXPECT_EQ(errorOf("x = hours(1); x.Format = 'foo';"), "Eigenkleid:duration:badFormat");
}

TEST_F(Datetimes, CalendarDurations) {
  yes("isequal(datetime(2024, 1, 31) + calmonths([1 2 3]), datetime(2024, [2 3 4], [29 31 30]))");
  yes("isequal(datetime(2024, 3, 31) - calmonths(1), datetime(2024, 2, 29))");
  yes("isequal(datetime(2024, 1, 31) + calendarDuration(0, 1, 1), datetime(2024, 3, 1))");
  yes("isequal(calyears(1), calmonths(12)) && isequal(calweeks(2), caldays(14)) && isequal(calquarters(1), "
      "calmonths(3))");
  yes("calmonths(calyears(1)) == 12 && caldays(calendarDuration(1, 2, 3)) == 3 && iscalendarduration(caldays(1))");
  yes("isequal(-calendarDuration(0, [1 -2], [3 -4]), calendarDuration(0, [-1 2], [-3 4]))");
  const std::pair<const char*, const char*> cases[] = {{"calendarDuration(1, 2, 3, 4, 5, 6)", "1y 2mo 3d 4h 5m 6s"},
                                                       {"calendarDuration(0, 14, 40)", "1y 2mo 40d"},
                                                       {"calendarDuration(0, 0, 0)", "0d"},
                                                       {"calendarDuration(0, -1, 3)", "-1mo 3d"},
                                                       {"calmonths(1) + caldays(2)", "1mo 2d"}};
  for (const auto& c : cases) yes("strcmp(char(" + std::string(c.first) + "), '" + c.second + "')");
}

TEST_F(Datetimes, FixedZones) {
  yes("d = datetime(0, 'ConvertFrom', 'posixtime', 'TimeZone', '+05:30'); isequal([hour(d) minute(d)], [5 30])");
  yes("posixtime(datetime(2024, 1, 1)) == 1704067200 && posixtime(datetime(2024, 1, 1, 'TimeZone', '-01:00')) == "
      "1704070800");
  yes("posixtime(datetime(1705315800.125, 'ConvertFrom', 'posixtime', 'TimeZone', 'UTC')) == 1705315800.125");
  // From no zone to a zone the clock reading stays; from zone to zone the time stays.
  yes("d = datetime(2024, 1, 1, 12, 0, 0); d.TimeZone = 'UTC'; d.TimeZone = '+02:00'; hour(d) == 14 && "
      "strcmp(d.TimeZone, '+02:00')");
  yes("d.TimeZone = ''; hour(d) == 14 && isempty(d.TimeZone)");
  yes("datetime(2024, 1, 1, 2, 0, 0, 'TimeZone', '+02:00') == datetime(2024, 1, 1, 'TimeZone', 'UTC')");
  yes("strcmp(char(datetime(2024, 1, 1, 'TimeZone', '+02:00'), 'yyyy-MM-dd Z XXX'), '2024-01-01 +0200 +02:00')");
  yes("strcmp(char(datetime(2024, 1, 1, 'TimeZone', 'UTC'), 'XXX z'), 'Z UTC')");
  yes("u = datetime(2024, 1, 1, 'TimeZone', 'UTC'); v = [u NaT]; strcmp(v.TimeZone, 'UTC')");
  EXPECT_EQ(errorOf("datetime(2024, 1, 1, 'TimeZone', 'Foo/Bar')"), "Eigenkleid:datetime:unknownTimeZone");
  EXPECT_EQ(errorOf("datetime(2024, 1, 1, 'TimeZone', '../../../etc/passwd')"), "Eigenkleid:datetime:unknownTimeZone");
  EXPECT_EQ(errorOf("datetime(2024, 1, 1, 'TimeZone', 'UTC') == datetime(2024, 1, 1)"),
            "Eigenkleid:datetime:mixedTimeZones");
  EXPECT_EQ(errorOf("[datetime(2024, 1, 1, 'TimeZone', 'UTC') datetime(2024, 1, 1)]"),
            "Eigenkleid:datetime:mixedTimeZones");
}

TEST_F(NamedZones, SummerTime) {
  q.in.eval("ny = @(varargin) datetime(varargin{:}, 'TimeZone', 'America/New_York', 'Format', 'dd HH:mm Z');");
  yes("d = datetime(1.7e9, 'ConvertFrom', 'posixtime', 'TimeZone', 'America/New_York'); strcmp(char(d), '14-Nov-2023 "
      "17:13:20')");
  yes("strcmp(char(ny(2024, 3, 10, 2, 30, 0)), '10 03:30 -0400')");  // left out by the clock
  yes("strcmp(char(ny(2024, 11, 3, 1, 30, 0)), '03 01:30 -0400')");  // occurs twice
  yes("strcmp(char(ny(2024, 3, 9, 12, 0, 0) + caldays(1)), '10 12:00 -0400')");
  yes("strcmp(char(ny(2024, 3, 9, 12, 0, 0) + days(1)), '10 13:00 -0400')");
  // After the last change in the file, the rule at its end counts.
  yes("isequal(hour(ny([4102444800 4118083200], 'ConvertFrom', 'posixtime')), [19 20])");
  yes("d = datetime(2024, 7, 1, 'TimeZone', 'Europe/Berlin'); d.TimeZone = 'Asia/Tokyo'; hour(d) == 7");
  yes("d = datetime(2024, 1, 1, 'TimeZone', 'Australia/Sydney'); d.TimeZone = 'UTC'; hour(d) == 13");
}

TEST_F(Datetimes, Categorical) {
  q.in.eval(
      "c = categorical({'b', 'a', '', 'b'}); o = categorical({'lo', 'hi'}, {'lo', 'mid', 'hi'}, 'Ordinal', true);");
  yes("isequal(categories(c), {'a'; 'b'}) && isequaln(double(c), [2 1 NaN 2]) && isequal(isundefined(c), [0 0 1 0] == "
      "1)");
  yes("iscategorical(c) && ~isordinal(c) && isordinal(o) && ~iscategorical('a') && exist('categorical', 'class') == 8");
  yes("isa(uint32(c), 'uint32') && isequal(uint32(c), [2 1 0 2]) && isequal(int8(o), [1 3])");
  yes("isequal(cellstr(c), {'b', 'a', '<undefined>', 'b'}) && isequal(char(o), ['lo'; 'hi']) && isequal(string(o), "
      "[\"lo\" \"hi\"])");
  yes("isequal(countcats(c), [1 2]) && isequal(countcats(c'), [1; 2])");
  yes("isequal(countcats([c; c]'), [1 1; 2 2]) && isequal(histcounts(c, {'b', 'q'}), [2 0])");
  // From numbers, with a set of values and names; 64-bit integers keep all digits.
  yes("isequal(categories(categorical([3 1 3])), {'1'; '3'}) && isequal(categories(categorical([1.5 pi 1e10])), "
      "{'1.5'; '3.1416'; '1e+10'})");
  yes("isequal(categories(categorical([true false])), {'false'; 'true'})");
  yes("k = categorical([1 2 9], [1 2], {'one', 'two'}); isequal(isundefined(k), [false false true]) && k(2) == 'two'");
  yes("b = uint64(9007199254740992); k = categorical(b + uint64([1 2]), b + uint64([2 1]), {'two', 'one'}); "
      "isequal(double(k), [2 1])");
  yes("isequal(categories(categorical(uint64(18446744073709551615))), {'18446744073709551615'})");
  yes("isequal(categories(categorical({' a ', 'a'})), {'a'}) && numel(categories(categorical({'a', 'b'}, {'a', 'b'}, "
      "{'x', 'x'}))) == 1");
  yes("isequal(size(categorical({})), [0 0]) && isequal(size(categories(categorical({}))), [0 1])");
  // Comparison.
  yes("isequal(c == 'b', [true false false true]) && isequal(c ~= 'b', [false true true false]) && isequal(c == c, "
      "~isundefined(c))");
  yes("isequal(c(1:2) == {'b', 'q'}, [true false]) && isequal('a' == c, c == 'a') && ~any(c == 'q')");
  yes("o(1) < o(2) && isequal(o > 'lo', [false true]) && isequal(max(o), o(2)) && ~any(o < 'q')");
  yes("isequal(c(1), categorical({'b'}, {'b', 'z'}))");
  yes("isequal(c(1), {'b'}) && ~isequal(c(1), {'a'}) && ~isequal(o, categorical({'lo', 'hi'}))");
  // Elements.
  yes("d = c; d(1) = 'a'; d(2) = 'z'; isequal(categories(d), {'a'; 'b'; 'z'}) && isequal(categories(c), {'a'; 'b'})");
  yes("d = c(1:2); d(4) = 'a'; isequal(isundefined(d), [false false true false])");
  yes("d = c; d(3) = []; numel(d) == 3 && isequal(categories(d), {'a'; 'b'})");
  yes("d = c(1); d(1) = categorical({'k'}); isequal(categories([d categorical({'0'})]), {'a'; 'b'; 'k'; '0'})");
  yes("isequal(cellstr(sort(c)), {'a', 'b', 'b', '<undefined>'}) && isequal(cellstr(sort(o, 'descend')), {'hi', "
      "'lo'})");
  yes("[u, i, j] = unique(categorical({'b', 'a', 'b'})); isequal(cellstr(u), {'a', 'b'}) && isequal(j(:)', [2 1 2])");
  yes("[t, k] = ismember(c(1:2), {'b', 'x'}); isequal(t, [true false]) && isequal(k, [1 0]) && ismember('a', c) && "
      "~ismember('q', o)");
  yes("isequal(size(reshape(c, 2, 2)), [2 2]) && isequal(size(c'), [4 1]) && isequal(cellstr(c([2 1])), {'a', 'b'})");
  yes("t = table([1; 2], categorical({'x'; 'y'})); t.Var2(2) == 'y' && isequal(size(t(2, :)), [1 2])");
  yes("k = ordinal([1 5 9], {'l', 'h'}, [], [0 5 9]); isequal(cellstr(k), {'l', 'h', 'h'}) && isordinal(ordinal([1 2], "
      "{'a', 'b'}))");
  EXPECT_EQ(shown("c = c(1:3)"),
            "c =\n\n  1\xc3\x97"
            "3 categorical array\n\n   b   a   <undefined>\n\n");
  for (const char* s :
       {"c < 'b'", "max(c)", "c + 1", "c(1) = 3;", "categorical(3i)", "[o categorical({'lo'})]", "categories(3)"})
    EXPECT_NE(errorOf(s), "") << s;
  EXPECT_EQ(errorOf("o(1) = 'q';"), "Eigenkleid:categorical:notCategory");
  EXPECT_EQ(errorOf("p = categorical({'a'}, 'Protected', true); p(1) = 'q';"), "Eigenkleid:categorical:notCategory");
  EXPECT_EQ(errorOf("categorical({'a', 'b'}, {'a', 'a'})"), "Eigenkleid:categorical:repeatedValue");
}

// An assignment to one element changes the array itself only when no other value has it.
TEST_F(Datetimes, AssignmentInPlace) {
  yes("a = datetime(2024, 1, 1:3); b = a; a(1) = a(3); isequal(day(a), [3 2 3]) && isequal(day(b), 1:3)");
  yes("s.t = b; u = s; s.t(2) = b(1); isequal(day(s.t), [1 1 3]) && isequal(day(u.t), 1:3)");
  yes("k = {b}; m = k; k{1}(3) = b(1); isequal(day(k{1}), [1 2 1]) && isequal(day(m{1}), 1:3)");
  yes("f = @() b; b(1) = b(3); isequal(day(f()), 1:3) && isequal(day(b), [3 2 3])");
  yes("a = b; try, a(1) = 'x'; catch, end, isequal(a, b)");
  yes("x = datetime(2024, 1, 1); for k = 2:500, x(end + 1) = x(1) + k - 1; end, isequal(x, datetime(2024, 1, 1:500))");
  yes("x = hours(1); x = x'; x(2) = 1; x(3) = hours(5); isequal(x, hours([1 24 5]))");
  yes("x = hours([1; 2]); x(end + 1) = hours(3); isequal(x, hours([1; 2; 3])) && isequal(size(x(2, 1)), [1 1])");
  yes("a = datetime(2024, 1, 1:3); isequal(day(changed(a)), [9 2 3]) && isequal(day(a), 1:3)\n"
      "function x = changed(x), x(1) = datetime(2024, 1, 9); end");
}

// Times that are too far away do not exist.
TEST_F(Datetimes, Limits) {
  yes("isnat(datetime(1e300, 'ConvertFrom', 'posixtime')) && isnat(datetime(-1e17, 'ConvertFrom', 'posixtime'))");
  yes("isnat(datetime(1e300, 'ConvertFrom', 'datenum')) && isnat(datetime(1e300, 1, 1)) && isnat(datetime(2024, 1e300, "
      "1))");
  yes("d = datetime(2024, 1, 1); all(isnat([d + 1e300, d - hours(1e300), d + calmonths(1e300), d + caldays(1e300)]))");
  yes("d.TimeZone = 'UTC'; isnat(d + calmonths(1e15)) && isnat(d + caldays(-1e15)) && isnat(datetime(d + Inf))");
  yes("d = datetime(250000000, 5, 6, 7, 8, 9); isequal(datevec(d), [250000000 5 6 7 8 9]) && ischar(char(d))");
  yes("ischar(char(hours(1e300))) && ischar(char(calmonths(1e300))) && ischar(char(milliseconds(-1e-300)))");
}

// Changed bytes give an error or other values, but no crash.
TEST_F(Datetimes, LoadOfDamagedFiles) {
  const std::filesystem::path file = freshPath("el_damaged", ".mat");
  q.in.setVar("f", Array::chars(file.string()));
  q.in.eval("d = datetime(2024, 1, 1:2); c = categorical({'a', 'b'}); h = {hours(1)}; save(f, 'd', 'c', 'h');");
  std::ifstream in(file, std::ios::binary);
  const std::string whole((std::istreambuf_iterator<char>(in)), {});
  in.close();
  ASSERT_GT(whole.size(), 1000u);
  for (size_t k = 128; k < whole.size(); ++k) {
    std::string s = whole;
    s[k] = char(s[k] ^ (k % 3 == 0 ? 0x01 : k % 3 == 1 ? 0x83 : 0xff));
    std::ofstream(file, std::ios::binary) << s;
    try {
      q.in.eval("w = load(f); evalc('w'); evalc('w.d, w.c, w.h{1}');");
    } catch (const Eigenkleid::Error&) {
    }
  }
  std::filesystem::remove(file);
}

// The time of day is shown in all elements when one has one, also after arithmetic; a given format stays.
TEST_F(Datetimes, TimeOfDayInTexts) {
  q.in.eval("d = datetime(2024, 1, 1:3); h = d; h(2) = h(2) + hours(1);");
  yes("strcmp(char(d(1) + hours(1)), '01-Jan-2024 01:00:00') && strcmp(char(d(1) + hours(24)), '02-Jan-2024')");
  yes("isequal(string(h), [\"01-Jan-2024 00:00:00\" \"02-Jan-2024 01:00:00\" \"03-Jan-2024 00:00:00\"])");
  yes("isequal(cellstr(h), {'01-Jan-2024 00:00:00', '02-Jan-2024 01:00:00', '03-Jan-2024 00:00:00'})");
  yes("isequal(size(char(h)), [3 20]) && strcmp(char(h(1)), '01-Jan-2024') && strcmp(char(h(1:2)(1)), '01-Jan-2024')");
  yes("isequal(string([d(1) NaT]), [\"01-Jan-2024\" \"NaT\"])");
  yes("isequal(cellstr([d(1) h(2) NaT]), {'01-Jan-2024 00:00:00', '02-Jan-2024 01:00:00', 'NaT'})");
  yes("strcmp(d.Format, 'dd-MMM-yyyy') && strcmp(h.Format, 'dd-MMM-yyyy HH:mm:ss')");
  yes("strcmp(char(datetime('2024-01-01') + minutes(1)), '01-Jan-2024 00:01:00')");
  yes("strcmp(char(datetime(2024, 1, 1) + milliseconds(1)), '01-Jan-2024 00:00:00')");
  // Midnight of the zone, not of UTC.
  yes("strcmp(char(datetime(2024, 1, 1, 'TimeZone', '+05:00')), '01-Jan-2024')");
  yes("g = d; g.Format = 'dd-MMM-yyyy'; g = g + hours(1); isequal(cellstr(g(1)), {'01-Jan-2024'})");
  yes("g = datetime(2024, 1, 1, 'Format', 'dd-MMM-yyyy HH:mm:ss'); strcmp(char(g), '01-Jan-2024 00:00:00')");
  EXPECT_EQ(shown("disp(h(1:2))"), "   01-Jan-2024 00:00:00   02-Jan-2024 01:00:00\n");
  const std::string t = shown("disp(table(h', d'))");
  EXPECT_NE(t.find("    01-Jan-2024 00:00:00    01-Jan-2024\n    02-Jan-2024 01:00:00    02-Jan-2024\n"),
            std::string::npos)
      << t;
  const std::string r = shown("disp(timetable(h', [1; 2; 3]))");
  EXPECT_NE(r.find("    01-Jan-2024 00:00:00    1\n    02-Jan-2024 01:00:00    2\n"), std::string::npos) << r;
  EXPECT_EQ(shown("disp(timetable(d', [1; 2; 3]))").find("00:00"), std::string::npos);
  // A file keeps whether a format was given.
  q.in.setVar("f", Array::chars(freshPath("el_timeofday", ".mat").string()));
  yes("g = d; g.Format = 'dd-MMM-yyyy'; save(f, 'd', 'g'); w = load(f); delete(f); "
      "strcmp(char(w.d(1) + hours(1)), '01-Jan-2024 01:00:00') && strcmp(char(w.g(1) + hours(1)), '01-Jan-2024')");
}

// Each class by itself, in a cell, in a field, in a property of an object, and in more than one of them.
TEST_F(Datetimes, SaveAndLoadInContainers) {
  const std::filesystem::path dir = freshPath("el_timeholder");
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "TimeHolder.m") << "classdef TimeHolder\n  properties\n    v\n  end\nend\n";
  q.in.addPath(dir.string());
  q.in.setVar("f", Array::chars((dir / "x.mat").string()));
  for (const char* value :
       {"datetime(2024, 1, [1 2; 3 4], 5, 6, 7.123456)", "datetime(2024, 1, 1, 'TimeZone', 'UTC', 'Format', 'yyyy Z')",
        "hours([1; NaN; 2.5])", "calendarDuration(1, [2 -3], 4, 5, 6, 7.5)", "categorical({'b', '', 'a'})", "NaT(3, 0)",
        "hours(zeros(0, 2))"}) {
    q.in.eval("x = " + std::string(value) + "; o = TimeHolder; o.v = x;");
    for (const char* holder : {"x", "{x, 1}", "struct('a', {{x}}, 'b', x)", "struct('a', {x, 2, x})",
                               "{struct('a', x)}", "{{x}, x}", "table({x})", "containers.Map({'k'}, {x})"}) {
      yes("y = " + std::string(holder) +
          "; z = 3; save(f, 'y', 'z'); w = load(f); if isa(y, 'containers.Map'), "
          "w.y = w.y('k'); y = y('k'); end, isequaln(w.y, y) && w.z == 3 && strcmp(class(w.y), class(y))");
    }
    yes("save(f, 'o'); w = load(f); isequaln(w.o.v, x) && isa(w.o, 'TimeHolder') && strcmp(class(w.o.v), class(x))");
    yes("c = {o}; save(f, 'c'); w = load(f); isequaln(w.c{1}.v, x)");
  }
  // All variables of a workspace, as a program with a workspace saves them.
  yes("clear; f = '" + (dir / "x.mat").string() +
      "'; a = datetime(2024, 1, 1); b = {a, hours(2)}; save(f); "
      "clear a b; load(f); isequal(b, {a, hours(2)})");
  std::filesystem::remove_all(dir);
}

TEST_F(Datetimes, SaveAndLoad) {
  const std::string file = freshPath("el_arrayobjects", ".mat").string();
  q.in.setVar("f", Array::chars(file));
  yes("d = [datetime(2024, 1, 1, 2, 3, 4.123456, 'TimeZone', '+02:00', 'Format', 'yyyy ss.SSSSSS') NaT]; "
      "h = hours([1; 2.5]); h.Format = 'hh:mm'; m = calendarDuration(1, [2 3], 4, 5, 6, 7.5); "
      "c = categorical({'b', '', 'a'}, {'a', 'b', 'q'}, 'Ordinal', true); e = NaT(0, 3); s.x = {d, c}; t = table(h, "
      "c([1 3])'); "
      "v = {d, h, m, c, e, s, t}; save(f, 'd', 'h', 'm', 'c', 'e', 's', 't'); w = load(f); "
      "isequaln(v, {w.d, w.h, w.m, w.c, w.e, w.s, w.t})");
  yes("strcmp(char(w.d(1)), char(d(1))) && strcmp(w.d.TimeZone, '+02:00') && strcmp(w.h.Format, 'hh:mm') && "
      "isordinal(w.c)");
  yes("isequal(categories(w.c), {'a'; 'b'; 'q'}) && isequal(size(w.e), [0 3]) && strcmp(class(w.t.Var2), "
      "'categorical')");
  yes("c = categorical(1:300); save(f, 'c'); w = load(f); isequal(w.c, c)");
  std::filesystem::remove(file);
}

// The rules of the POSIX form, and the extensions of RFC 8536, section 3.3.1.
TEST(ZoneRule, Texts) {
  using Eigenkleid::internal::dt::ZoneRuleReader;
  const auto offset = [](const std::string& rule, double y, double m, double d, double h) {
    const auto r = ZoneRuleReader(rule).read();
    EXPECT_TRUE(r.valid) << rule;
    return r.at(Eigenkleid::internal::dt::fromParts(y, m, d, h, 0, 0).s).offset / 3600;
  };
  EXPECT_EQ(offset("UTC0", 2050, 7, 1, 0), 0);
  EXPECT_EQ(offset("<+0330>-3:30", 2050, 7, 1, 0), 3.5);
  EXPECT_EQ(offset("EST5EDT,M3.2.0,M11.1.0", 2024, 3, 10, 6), -5);
  EXPECT_EQ(offset("EST5EDT,M3.2.0,M11.1.0", 2024, 3, 10, 7), -4);
  EXPECT_EQ(offset("EST5EDT,M3.2.0,M11.1.0", 2024, 11, 3, 5), -4);
  EXPECT_EQ(offset("EST5EDT,M3.2.0,M11.1.0", 2024, 11, 3, 6), -5);
  EXPECT_EQ(offset("AEST-10AEDT,M10.1.0,M4.1.0/3", 2050, 1, 1, 0), 11);
  EXPECT_EQ(offset("AEST-10AEDT,M10.1.0,M4.1.0/3", 2050, 7, 1, 0), 10);
  EXPECT_EQ(offset("<-03>3<-02>,M3.5.0/-2,M10.5.0/-1", 2024, 3, 31, 0), -3);
  EXPECT_EQ(offset("<-03>3<-02>,M3.5.0/-2,M10.5.0/-1", 2024, 3, 31, 1), -2);
  EXPECT_EQ(offset("EST5EDT,0/0,J365/25", 2024, 1, 1, 6), -4);
  EXPECT_EQ(offset("EST5EDT,0/0,J365/25", 2024, 12, 31, 23), -4);
  for (const char* s : {"", "E5", "EST", "EST5EDT,M3.2.0", "EST5EDT,M13.2.0,M11.1.0", "EST5EDT,M3.2.0,M11.1.0x"})
    EXPECT_FALSE(ZoneRuleReader(s).read().valid) << s;
}

// Damaged zone files, and a configuration without files.
TEST(Zones, Bytes) {
  using Eigenkleid::internal::dt::Zone;
  EXPECT_EQ(Zone::find("Test/Empty", [](const std::string&) { return std::string(); }), nullptr);
  EXPECT_EQ(Zone::find("Test/None", nullptr), nullptr);
  EXPECT_NE(Zone::find("-03:30", nullptr), nullptr);
  // Version 1 with one type (+1 h, "XST") and no changes, and every cut and changed form of it.
  static std::string bytes;
  const auto files = [](const std::string&) { return bytes; };
  const std::string whole = std::string("TZif") + std::string(16, '\0') + std::string(12, '\0') +
                            std::string("\0\0\0\0\0\0\0\1\0\0\0\4", 12) + std::string("\0\0\x0e\x10\0\0XST\0", 10);
  bytes = whole;
  const Zone::Ptr z = Zone::find("Test/Whole", files);
  ASSERT_NE(z, nullptr);
  EXPECT_EQ(z->at(0).offset, 3600);
  EXPECT_EQ(z->at(0).name, "XST");
  for (size_t k = 0; k < whole.size(); ++k) {
    bytes = whole.substr(0, k);
    EXPECT_EQ(Zone::find("Test/Cut" + std::to_string(k), files), nullptr) << k;
    for (int x : {0x01, 0x80, 0xff}) {
      bytes = whole;
      bytes[k] = char(bytes[k] ^ x);
      const Zone::Ptr changed = Zone::find("Test/Changed" + std::to_string(1000 * k + size_t(x)), files);
      if (changed) changed->at(1e9);
    }
  }
}

// Each day of 800 years, and each part of a day, gives its parts again.
TEST(Instants, PartsAndBack) {
  namespace dt = Eigenkleid::internal::dt;
  for (double n = -20000; n < 272000; ++n) {
    const dt::Instant t{n * 86400 + 45296, 0.25};
    const dt::Parts p = dt::partsOf(t);
    const dt::Instant u = dt::fromParts(p.year, p.month, p.day, p.hour, p.minute, p.second + p.fraction);
    ASSERT_TRUE(u.s == t.s && u.f == t.f) << n;
  }
}

// RunMat shows the format 's' as a number; the other units are in MAT-files of other programs.
TEST_F(Datetimes, DurationsInOneUnit) {
  yes("d = minutes([5 1.5]); d.Format = 'm'; isequal(cellstr(d), {'5', '1.5'})");
  yes("d.Format = 's'; isequal(cellstr(d), {'300', '90'}) && isequal(d, minutes([5 1.5]))");
  yes("d = [hours(5) days(2)]; d.Format = 'h'; e = d; e.Format = 'd'; isequal(cellstr(d), {'5', '48'}) && "
      "strcmp(char(e(2)), '2')");
  yes("d = years(2); d.Format = 'y'; strcmp(char(d), '2')");
  EXPECT_NE(errorOf("d.Format = 'x';"), "");
}

}  // namespace
