#include "mitto/dom/date_components.h"

#include <optional>
#include <string>

#include "base/time/time.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The last moment that a Date has, which is in the last valid week.
constexpr double kLastDate = 8640000000000000;
constexpr double kDay = base::Time::kMillisecondsPerDay;

std::optional<std::u16string> WeekOf(double ms) {
  DateComponents components;
  if (!components.SetMillisecondsSinceEpochForWeek(ms)) {
    return std::nullopt;
  }
  return components.ToString();
}

// The last valid week goes on for two days after the last Date.
TEST(DateComponentsTest, WeeksAroundTheLastDate) {
  EXPECT_TRUE(WeekOf(kLastDate) == u"275760-W37");
  EXPECT_TRUE(WeekOf(kLastDate + 1) == u"275760-W37");
  EXPECT_TRUE(WeekOf(kLastDate + 2 * kDay - 1) == u"275760-W37");
  EXPECT_FALSE(WeekOf(kLastDate + 2 * kDay));
  EXPECT_FALSE(WeekOf(1e30));
}

// A number just below zero is a whole day after midnight, once rounded.
TEST(DateComponentsTest, TimesBeforeMidnight) {
  const auto time_of = [](double ms) {
    DateComponents components;
    EXPECT_TRUE(components.SetMillisecondsSinceMidnight(ms));
    return components.ToString();
  };
  EXPECT_TRUE(time_of(0) == u"00:00");
  EXPECT_TRUE(time_of(-0.4) == u"23:59:59.999");
  EXPECT_TRUE(time_of(-1e-10) == u"24:00");
}

TEST(DateComponentsTest, WeeksBeforeTheFirstYear) {
  EXPECT_FALSE(WeekOf(-kLastDate));
  EXPECT_FALSE(WeekOf(-kLastDate - 1));
  EXPECT_FALSE(WeekOf(-1e300));
}

}  // namespace

}  // namespace mitto
