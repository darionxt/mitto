#include "mitto/dom/windows_time_zone.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "third_party/icu/source/common/unicode/unistr.h"
#include "third_party/icu/source/i18n/unicode/timezone.h"

namespace mitto {
namespace {

// A change of the clocks that comes each year.
struct Change {
  // From 1 for January. 0 for none.
  int month = 0;
  // From 0 for Sunday.
  int weekday = 0;
  // Which of the month's days of that name, 5 for the last one.
  int week = 0;
  // Of the day, by the clock before the change. 1439 stands for the day's end,
  // as Windows writes a change at midnight.
  int minute = 0;
};

struct Changes {
  Change first;
  Change second;
};

// A time zone of Windows. Its registry has the rules of each year from
// `first_year` on, and those are the rules that ICU has for the zone. Before
// that year, and for every year of a zone that has none, 0, Windows takes one
// pair of changes, whatever the clocks showed then.
struct WindowsTimeZone {
  std::string_view id;
  int first_year = 0;
  // In minutes: from the year's start to its first change, and again from the
  // second one on.
  int offset = 0;
  int offset_between = 0;
  Changes changes;
};

constexpr Changes kOfNorthAmerica = {{4, 0, 1, 120}, {10, 0, 5, 120}};
constexpr Changes kOfCentralEurope = {{3, 0, 5, 120}, {10, 0, 5, 180}};
constexpr Changes kOfEasternEurope = {{3, 0, 5, 180}, {10, 0, 5, 240}};

// The time zones that ICU has names for, in the order of their names, each as
// Windows Server 2025 computed its changes from 1970 to 2037. The few years of
// some zones where ICU's rules are not those of Windows are a Known Gap.
constexpr WindowsTimeZone kWindowsTimeZones[] = {
    {"AUS Central Standard Time", 0, 570},
    {"AUS Eastern Standard Time",
     2007,
     660,
     600,
     {{3, 0, 5, 180}, {10, 0, 5, 120}}},
    {"Afghanistan Standard Time", 0, 270},
    {"Alaskan Standard Time", 2006, -540, -480, kOfNorthAmerica},
    {"Alberta Standard Time", 2006, -420, -360, kOfNorthAmerica},
    {"Aleutian Standard Time", 2006, -600, -540, kOfNorthAmerica},
    {"Altai Standard Time", 2010, 360, 420, kOfCentralEurope},
    {"Arab Standard Time", 0, 180},
    {"Arabian Standard Time", 0, 240},
    {"Arabic Standard Time", 2004, 180, 240, {{4, 4, 1, 180}, {10, 5, 1, 240}}},
    {"Argentina Standard Time", 2006, -180},
    {"Astrakhan Standard Time", 2010, 180, 240, kOfCentralEurope},
    {"Atlantic Standard Time", 2006, -240, -180, kOfNorthAmerica},
    {"Aus Central W. Standard Time", 0, 525},
    {"Azerbaijan Standard Time",
     2015,
     240,
     300,
     {{3, 0, 5, 240}, {10, 0, 5, 300}}},
    {"Azores Standard Time", 0, -60, 0, {{3, 0, 5, 0}, {10, 0, 5, 60}}},
    {"Bahia Standard Time", 2010, -180},
    {"Bangladesh Standard Time", 2008, 360},
    {"Belarus Standard Time", 2010, 120, 180, kOfCentralEurope},
    {"Bougainville Standard Time", 2013, 600},
    {"British Columbia Standard Time", 2006, -480, -420, kOfNorthAmerica},
    {"Canada Central Standard Time", 0, -360},
    {"Cape Verde Standard Time", 0, -60},
    {"Caucasus Standard Time", 2011, 240, 300, kOfCentralEurope},
    {"Cen. Australia Standard Time",
     2007,
     630,
     570,
     {{3, 0, 5, 180}, {10, 0, 5, 120}}},
    {"Central America Standard Time", 0, -360},
    {"Central Asia Standard Time", 0, 360},
    {"Central Brazilian Standard Time",
     2004,
     -180,
     -240,
     {{1, 4, 1, 0}, {11, 2, 1, 0}}},
    {"Central Europe Standard Time", 0, 60, 120, kOfCentralEurope},
    {"Central European Standard Time", 0, 60, 120, kOfCentralEurope},
    {"Central Pacific Standard Time", 0, 660},
    {"Central Standard Time", 2006, -360, -300, kOfNorthAmerica},
    {"Central Standard Time (Mexico)", 2022, -360, -300, kOfNorthAmerica},
    {"Chatham Islands Standard Time",
     2006,
     825,
     765,
     {{3, 0, 3, 225}, {10, 0, 1, 165}}},
    {"China Standard Time", 0, 480},
    {"Cuba Standard Time", 2003, -300, -240, {{4, 0, 1, 0}, {10, 0, 5, 60}}},
    {"Dateline Standard Time", 0, -720},
    {"E. Africa Standard Time", 0, 180},
    {"E. Australia Standard Time", 0, 600},
    {"E. Europe Standard Time", 0, 120, 180, kOfCentralEurope},
    {"E. South America Standard Time",
     2004,
     -120,
     -180,
     {{2, 6, 2, 1439}, {11, 2, 1, 0}}},
    {"Easter Island Standard Time",
     2007,
     -300,
     -360,
     {{3, 6, 2, 1320}, {10, 6, 2, 1320}}},
    {"Eastern Standard Time", 2006, -300, -240, kOfNorthAmerica},
    {"Eastern Standard Time (Mexico)", 2014, -360, -300, kOfNorthAmerica},
    {"Egypt Standard Time", 2005, 120, 180, {{4, 5, 5, 0}, {9, 4, 5, 1439}}},
    {"Ekaterinburg Standard Time", 2010, 300, 360, kOfCentralEurope},
    {"FLE Standard Time", 0, 120, 180, kOfEasternEurope},
    {"Fiji Standard Time", 2008, 720},
    {"GMT Standard Time", 0, 0, 60, {{3, 0, 5, 60}, {10, 0, 5, 120}}},
    {"GTB Standard Time", 0, 120, 180, kOfEasternEurope},
    {"Georgian Standard Time", 0, 240},
    {"Greenland Standard Time",
     2004,
     -180,
     -120,
     {{3, 6, 5, 1320}, {10, 6, 5, 1380}}},
    {"Greenwich Standard Time", 0, 0},
    {"Haiti Standard Time",
     2006,
     -300,
     -240,
     {{4, 6, 1, 1439}, {10, 6, 5, 1439}}},
    {"Hawaiian Standard Time", 0, -600},
    {"India Standard Time", 0, 330},
    {"Iran Standard Time", 2004, 210, 270, {{3, 0, 3, 0}, {9, 1, 3, 1439}}},
    {"Israel Standard Time", 2004, 120, 180, {{4, 3, 1, 60}, {9, 3, 4, 60}}},
    {"Jordan Standard Time", 2011, 120, 180, {{3, 4, 5, 1439}, {10, 5, 5, 60}}},
    {"Kaliningrad Standard Time", 2010, 120, 180, kOfCentralEurope},
    {"Korea Standard Time", 0, 540},
    {"Libya Standard Time", 2011, 120},
    {"Line Islands Standard Time", 0, 840},
    {"Lord Howe Standard Time",
     2005,
     660,
     630,
     {{3, 0, 5, 120}, {10, 0, 5, 120}}},
    {"Magadan Standard Time", 2010, 660, 720, kOfCentralEurope},
    {"Magallanes Standard Time",
     2007,
     -180,
     -240,
     {{3, 6, 2, 1439}, {10, 6, 2, 1439}}},
    {"Manitoba Standard Time", 2006, -360, -300, kOfNorthAmerica},
    {"Marquesas Standard Time", 0, -570},
    {"Mauritius Standard Time", 2007, 240},
    {"Middle East Standard Time",
     2009,
     120,
     180,
     {{3, 0, 5, 0}, {10, 0, 5, 0}}},
    {"Montevideo Standard Time",
     2014,
     -120,
     -180,
     {{3, 0, 2, 120}, {10, 0, 1, 120}}},
    {"Morocco Standard Time", 2007, 0},
    {"Mountain Standard Time", 2006, -420, -360, kOfNorthAmerica},
    {"Mountain Standard Time (Mexico)", 2022, -420, -360, kOfNorthAmerica},
    {"Myanmar Standard Time", 0, 390},
    {"N. Central Asia Standard Time", 2010, 360, 420, kOfCentralEurope},
    {"Namibia Standard Time", 2017, 120, 60, {{4, 0, 1, 120}, {9, 0, 1, 120}}},
    {"Nepal Standard Time", 0, 345},
    {"New Zealand Standard Time",
     2006,
     780,
     720,
     {{3, 0, 3, 180}, {10, 0, 1, 120}}},
    {"Newfoundland Standard Time",
     2006,
     -210,
     -150,
     {{4, 0, 1, 1}, {10, 0, 5, 1}}},
    {"Norfolk Standard Time", 2014, 690},
    {"North Asia East Standard Time", 2010, 480, 540, kOfCentralEurope},
    {"North Asia Standard Time", 2010, 420, 480, kOfCentralEurope},
    {"North Korea Standard Time", 2014, 540},
    {"Omsk Standard Time", 2010, 360, 420, kOfCentralEurope},
    {"Pacific SA Standard Time",
     2007,
     -180,
     -240,
     {{3, 6, 2, 1439}, {10, 6, 2, 1439}}},
    {"Pacific Standard Time", 2006, -480, -420, kOfNorthAmerica},
    {"Pacific Standard Time (Mexico)", 2009, -480, -420, kOfNorthAmerica},
    {"Pakistan Standard Time", 2007, 300},
    {"Paraguay Standard Time",
     2008,
     -180,
     -240,
     {{3, 6, 2, 1439}, {10, 6, 3, 1439}}},
    {"Qyzylorda Standard Time", 2017, 360},
    {"Romance Standard Time", 0, 60, 120, kOfCentralEurope},
    {"Russia Time Zone 10", 2010, 660, 720, kOfCentralEurope},
    {"Russia Time Zone 11", 2009, 720, 780, kOfCentralEurope},
    {"Russia Time Zone 3", 2009, 240, 300, kOfCentralEurope},
    {"Russian Standard Time", 2010, 180, 240, kOfCentralEurope},
    {"SA Eastern Standard Time", 0, -180},
    {"SA Pacific Standard Time", 0, -300},
    {"SA Western Standard Time", 0, -240},
    {"SE Asia Standard Time", 0, 420},
    {"Saint Pierre Standard Time", 2006, -180, -120, kOfNorthAmerica},
    {"Sakhalin Standard Time", 2010, 600, 660, kOfCentralEurope},
    {"Samoa Standard Time", 2009, -660},
    {"Sao Tome Standard Time", 2017, 0},
    {"Saratov Standard Time", 2010, 180, 240, kOfCentralEurope},
    {"Singapore Standard Time", 0, 480},
    {"South Africa Standard Time", 0, 120},
    {"South Sudan Standard Time", 2020, 180},
    {"Sri Lanka Standard Time", 0, 330},
    {"Sudan Standard Time", 2016, 180},
    {"Syria Standard Time", 2004, 120, 180, {{4, 4, 1, 0}, {9, 4, 5, 1439}}},
    {"Taipei Standard Time", 0, 480},
    {"Tasmania Standard Time",
     2007,
     660,
     600,
     {{3, 0, 5, 180}, {10, 0, 1, 120}}},
    {"Tocantins Standard Time", 2011, -180},
    {"Tokyo Standard Time", 0, 540},
    {"Tomsk Standard Time", 2010, 360, 420, kOfCentralEurope},
    {"Tonga Standard Time", 2015, 780},
    {"Transbaikal Standard Time", 2010, 540, 600, kOfCentralEurope},
    {"Turkey Standard Time", 2010, 120, 180, kOfEasternEurope},
    {"Turks And Caicos Standard Time",
     2014,
     -300,
     -240,
     {{3, 0, 2, 120}, {11, 0, 1, 120}}},
    {"US Eastern Standard Time", 2005, -300},
    {"US Mountain Standard Time", 0, -420},
    {"UTC", 0, 0},
    {"UTC+12", 0, 720},
    {"UTC+13", 0, 780},
    {"UTC-02", 0, -120},
    {"UTC-08", 0, -480},
    {"UTC-09", 0, -540},
    {"UTC-11", 0, -660},
    {"Ulaanbaatar Standard Time", 2014, 480},
    {"Venezuela Standard Time", 2006, -240},
    {"Vladivostok Standard Time", 2010, 600, 660, kOfCentralEurope},
    {"Volgograd Standard Time", 2010, 180, 240, kOfCentralEurope},
    {"W. Australia Standard Time", 2005, 480},
    {"W. Central Africa Standard Time", 0, 60},
    {"W. Europe Standard Time", 0, 60, 120, kOfCentralEurope},
    {"W. Mongolia Standard Time",
     2006,
     420,
     480,
     {{3, 6, 5, 120}, {9, 6, 5, 120}}},
    {"West Asia Standard Time", 0, 300},
    {"West Bank Standard Time",
     2012,
     120,
     180,
     {{3, 4, 5, 1439}, {9, 5, 3, 60}}},
    {"West Pacific Standard Time", 0, 600},
    {"Yakutsk Standard Time", 2010, 540, 600, kOfCentralEurope},
    {"Yukon Standard Time", 2006, -480, -420, kOfNorthAmerica},
};
static_assert(std::ranges::is_sorted(kWindowsTimeZones,
                                     {},
                                     &WindowsTimeZone::id));

int GetYear(base::Time time) {
  base::Time::Exploded exploded;
  time.UTCExplode(&exploded);
  return exploded.year;
}

// When a month from 1 to 13 of `year` begins, in days since 1601 did. Not
// through base::Time::FromUTCExploded(), which on macOS has no year before
// 1902.
int GetFirstDayOfMonth(int year, int month) {
  constexpr auto kDaysBefore = std::to_array<int>(
      {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365});
  const bool is_leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  const int years = year - 1601;
  return years * 365 + years / 4 - years / 100 + years / 400 +
         kDaysBefore[month - 1] + (is_leap && month > 2 ? 1 : 0);
}

// When `change` comes in `year`, by the clock before it, as if that were UTC.
base::Time GetTimeOfChange(const Change& change, int year) {
  const int month = GetFirstDayOfMonth(year, change.month);
  // 1601 began on a Monday.
  const int weekday = (month + 1) % 7;
  int day = month + (change.weekday - weekday + 7) % 7 + 7 * (change.week - 1);
  if (day >= GetFirstDayOfMonth(year, change.month + 1)) {
    day -= 7;
  }
  return base::Time::FromDeltaSinceWindowsEpoch(
      base::Days(day) +
      base::Minutes(change.minute == 1439 ? 1440 : change.minute));
}

base::TimeDelta GetIcuOffset(const icu::TimeZone& zone, base::Time time) {
  int32_t raw = 0;
  int32_t dst = 0;
  UErrorCode status = U_ZERO_ERROR;
  zone.getOffset(time.InMillisecondsFSinceUnixEpoch(), /*local=*/false, raw,
                 dst, status);
  return U_SUCCESS(status) ? base::Milliseconds(raw + dst) : base::TimeDelta();
}

// Whether the year is one of a SYSTEMTIME, 1601 to 30827.
bool IsInYearsOfWindows(base::Time time) {
  const base::TimeDelta since_1601 = time.ToDeltaSinceWindowsEpoch();
  return !since_1601.is_negative() && since_1601 < base::Days(10674942);
}

base::TimeDelta GetUtcOffset(base::Time time) {
  const std::unique_ptr<icu::TimeZone> zone(icu::TimeZone::createDefault());
  icu::UnicodeString id;
  icu::UnicodeString windows_id;
  UErrorCode status = U_ZERO_ERROR;
  icu::TimeZone::getWindowsID(zone->getID(id), windows_id, status);
  std::string name;
  windows_id.toUTF8String(name);
  const auto* const windows_zone = std::ranges::lower_bound(
      kWindowsTimeZones, std::string_view(name), {}, &WindowsTimeZone::id);
  if (U_FAILURE(status) || windows_zone == std::end(kWindowsTimeZones) ||
      windows_zone->id != name) {
    return GetIcuOffset(*zone, time);
  }

  const int year = GetYear(time);
  if (windows_zone->first_year && year >= windows_zone->first_year) {
    // Windows knows no region: all zones of one of its own have its rules.
    icu::UnicodeString world_id;
    icu::TimeZone::getIDForWindowsID(windows_id, /*region=*/nullptr, world_id,
                                     status);
    CHECK(U_SUCCESS(status));
    return GetIcuOffset(*std::unique_ptr<icu::TimeZone>(
                            icu::TimeZone::createTimeZone(world_id)),
                        time);
  }
  const base::TimeDelta offset = base::Minutes(windows_zone->offset);
  const base::TimeDelta offset_between =
      base::Minutes(windows_zone->offset_between);
  const Changes& changes = windows_zone->changes;
  const bool is_between =
      changes.first.month &&
      time >= GetTimeOfChange(changes.first, year) - offset &&
      time < GetTimeOfChange(changes.second, year) - offset_between;
  return is_between ? offset_between : offset;
}

}  // namespace

std::optional<base::Time> ToWindowsLocalTime(base::Time time) {
  if (!IsInYearsOfWindows(time)) {
    return std::nullopt;
  }
  const base::Time local_time = time + GetUtcOffset(time);
  return IsInYearsOfWindows(local_time) ? std::optional(local_time)
                                        : std::nullopt;
}

}  // namespace mitto
