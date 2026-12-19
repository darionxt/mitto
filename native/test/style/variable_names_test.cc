// The tests of the order of custom properties' names, with the orders that
// Chrome 157 gave through getComputedStyle().

#include "mitto/style/variable_names.h"

#include <set>
#include <string>
#include <vector>

#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(VariableNamesTest, OrderOfHashes) {
  EXPECT_TRUE(InHashTableOrder({}).empty());

  // No names of a case here meet in Chrome's table, so it gives each case the
  // same order every time.
  const std::vector<std::vector<std::u16string>> cases = {
      {u"--primary-b"},
      {u"--🙂"},
      {u"--color-é-spacing", u"--token-é-token", u"--lg-spacing"},
      {u"--🙂-token-shadow-elevation-medium-dark-mode-bg-🙂",
       u"--shadow-elevation-medium-dark-mode-é", u"--lg-lg"},
      {u"--brand-secondary-hover-brand-secondary-hover",
       u"--spacing-radius-token-shadow-elevation-medium-dark-mode-brand-"
       u"secondary-hover",
       u"--中文"},
      {u"--x",
       u"--a-shadow-elevation-medium-dark-mode-token-brand-secondary-hover-"
       u"brand-secondary-hover",
       u"--shadow-elevation-medium-dark-mode-radius-radius-token-a",
       u"--color-🙂-bg-lg"},
      {u"--color-b-a-b", u"--b-token", u"--lg-primary-radius", u"--color",
       u"--radius"},
      {u"--font", u"--x-sm", u"--radius-x", u"--sm-token-b", u"--font-sm-é-x-b",
       u"--sm-sm-spacing", u"--shadow-elevation-medium-dark-mode",
       u"--brand-secondary-hover-🙂-a-primary-bg"},
  };
  for (const std::vector<std::u16string>& names : cases) {
    EXPECT_EQ(
        InHashTableOrder(std::set<std::u16string>(names.begin(), names.end())),
        names);
  }
}

TEST(VariableNamesTest, NamesThatMeet) {
  // Chrome gives these two in either order.
  const std::vector<std::u16string> ordered =
      InHashTableOrder({u"--fg", u"--bg", u"--accent"});
  EXPECT_EQ(std::set<std::u16string>(ordered.begin(), ordered.end()),
            std::set<std::u16string>({u"--accent", u"--bg", u"--fg"}));
}

}  // namespace

}  // namespace mitto
