#include "mitto/dom/windows_time_zone.h"

#include <memory>

#include "base/time/time.h"
#include "mitto/test/unit_test.h"
#include "third_party/icu/source/i18n/unicode/timezone.h"

namespace mitto {

namespace {

// ICU's default time zone while it lives.
class ScopedTimeZone {
 public:
  explicit ScopedTimeZone(const char* id)
      : before_(icu::TimeZone::createDefault()) {
    icu::TimeZone::adoptDefault(icu::TimeZone::createTimeZone(id));
  }
  ~ScopedTimeZone() { icu::TimeZone::adoptDefault(before_.release()); }
  ScopedTimeZone(const ScopedTimeZone&) = delete;
  ScopedTimeZone& operator=(const ScopedTimeZone&) = delete;

 private:
  std::unique_ptr<icu::TimeZone> before_;
};

// In minutes, at `utc`, such as "1980-04-06T07:00Z".
int OffsetAt(const char* time_zone, const char* utc) {
  const ScopedTimeZone scoped(time_zone);
  base::Time time;
  EXPECT_TRUE(base::Time::FromUTCString(utc, &time));
  return GetWindowsUtcOffset(time).InMinutes();
}

// Each as Windows Server 2025 gave it.
TEST(WindowsTimeZoneTest, ChangesToTheMinute) {
  struct {
    const char* time_zone;
    const char* minute_before;
    const char* change;
    int offset_before;
    int offset;
  } const kCases[] = {
      // By one pair of changes before the first year that Windows knows, and
      // by the year's own from it on.
      {"America/New_York", "1980-04-06T06:59Z", "1980-04-06T07:00Z", -300,
       -240},
      {"America/New_York", "1980-10-26T05:59Z", "1980-10-26T06:00Z", -240,
       -300},
      {"America/New_York", "2026-03-08T06:59Z", "2026-03-08T07:00Z", -300,
       -240},
      {"America/New_York", "2026-11-01T05:59Z", "2026-11-01T06:00Z", -240,
       -300},
      // By one pair in every year, those before Germany had summer time too.
      {"Europe/Berlin", "1972-03-26T00:59Z", "1972-03-26T01:00Z", 60, 120},
      {"Europe/Berlin", "1972-10-29T00:59Z", "1972-10-29T01:00Z", 120, 60},
      // At a day's end.
      {"Africa/Cairo", "1980-04-24T21:59Z", "1980-04-24T22:00Z", 120, 180},
      {"Africa/Cairo", "1980-09-25T20:59Z", "1980-09-25T21:00Z", 180, 120},
      {"Asia/Tehran", "1980-09-15T19:29Z", "1980-09-15T19:30Z", 270, 210},
      // Where a year starts in summer.
      {"America/Sao_Paulo", "1980-02-10T01:59Z", "1980-02-10T02:00Z", -120,
       -180},
      {"America/Sao_Paulo", "1980-11-04T02:59Z", "1980-11-04T03:00Z", -180,
       -120},
      {"Pacific/Auckland", "1975-03-15T13:59Z", "1975-03-15T14:00Z", 780, 720},
      {"Pacific/Auckland", "1975-10-04T13:59Z", "1975-10-04T14:00Z", 720, 780},
  };
  for (const auto& test : kCases) {
    EXPECT_EQ(test.offset_before, OffsetAt(test.time_zone, test.minute_before));
    EXPECT_EQ(test.offset, OffsetAt(test.time_zone, test.change));
  }
}

// Each as Windows Server 2025 gave it, where the clocks showed another time.
TEST(WindowsTimeZoneTest, NotTheTimeThatWas) {
  // The winter when New York kept summer time, and Toronto did not.
  EXPECT_EQ(-300, OffsetAt("America/New_York", "1974-01-20T12:00Z"));
  EXPECT_EQ(-300, OffsetAt("America/Toronto", "1974-01-20T12:00Z"));
  // The years when London kept it all winter.
  EXPECT_EQ(0, OffsetAt("Europe/London", "1970-01-15T12:00Z"));
  EXPECT_EQ(660, OffsetAt("Australia/Lord_Howe", "1980-01-10T12:00Z"));
  EXPECT_EQ(345, OffsetAt("Asia/Katmandu", "1980-01-01T12:00Z"));
  // Before the date line moved.
  EXPECT_EQ(840, OffsetAt("Pacific/Kiritimati", "1990-01-01T12:00Z"));
}

// Windows has one time zone for both, whose rules are those of the first.
TEST(WindowsTimeZoneTest, TwoZonesOfOneTimeZone) {
  // Ciudad Juarez changed its clocks some weeks after Denver.
  EXPECT_EQ(-360, OffsetAt("America/Denver", "2008-03-20T12:00Z"));
  EXPECT_EQ(-360, OffsetAt("America/Ciudad_Juarez", "2008-03-20T12:00Z"));
  // Singapore was half an hour behind Manila.
  EXPECT_EQ(480, OffsetAt("Asia/Singapore", "1975-06-01T12:00Z"));
  EXPECT_EQ(480, OffsetAt("Asia/Manila", "1975-06-01T12:00Z"));
  // Honduras had a summer time once.
  EXPECT_EQ(-360, OffsetAt("America/Tegucigalpa", "2006-06-15T12:00Z"));
}

TEST(WindowsTimeZoneTest, RulesOfTheirOwnYear) {
  EXPECT_EQ(180, OffsetAt("Europe/Moscow", "2009-12-01T12:00Z"));
  EXPECT_EQ(240, OffsetAt("Europe/Moscow", "2012-01-01T12:00Z"));
  EXPECT_EQ(180, OffsetAt("Europe/Moscow", "2015-01-01T12:00Z"));
  EXPECT_EQ(270, OffsetAt("Asia/Tehran", "2004-07-01T12:00Z"));
  EXPECT_EQ(210, OffsetAt("Asia/Tehran", "2023-07-01T12:00Z"));
  EXPECT_EQ(-120, OffsetAt("America/Sao_Paulo", "2018-12-01T12:00Z"));
  EXPECT_EQ(-180, OffsetAt("America/Sao_Paulo", "2020-01-10T12:00Z"));
  EXPECT_EQ(-660, OffsetAt("Pacific/Apia", "2005-01-01T12:00Z"));
  EXPECT_EQ(780, OffsetAt("Pacific/Apia", "2012-07-01T12:00Z"));
}

// A zone that no time zone of Windows stands for keeps ICU's offset.
TEST(WindowsTimeZoneTest, NoTimeZoneOfWindows) {
  EXPECT_EQ(-210, OffsetAt("GMT-03:30", "1980-07-01T12:00Z"));
}

}  // namespace

}  // namespace mitto
