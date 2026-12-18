// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of which declaration of a property wins, but for what it
// keeps to update a style in part.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_map_test.cc

#include "mitto/style/cascade_map.h"

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/cascade_priority.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/match_result.h"
#include "mitto/style/variable_names.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

CascadePriority Priority(CascadeOrigin origin,
                         uint16_t rule_index,
                         uint16_t declaration_index) {
  return CascadePriority({.origin = origin,
                          .rule_index = rule_index,
                          .declaration_index = declaration_index});
}

CascadePriority AuthorPriority(uint16_t rule_index,
                               uint16_t declaration_index) {
  return Priority(CascadeOrigin::kAuthor, rule_index, declaration_index);
}

bool IsAt(const CascadePriority* found, const CascadePriority& expected) {
  return found && *found == expected;
}

TEST(CascadeMapTest, AddAndFind) {
  const CssPropertyRef properties[] = {
      CssPropertyRef(u"--x"),
      CssPropertyRef(CssPropertyId::kColor),
      CssPropertyRef(CssPropertyId::kWidth),
  };
  const CssPropertyRef others[] = {
      CssPropertyRef(u"--y"),
      CssPropertyRef(CssPropertyId::kFontSize),
      CssPropertyRef(CssPropertyId::kHeight),
  };
  const CascadePriority user(CascadeOrigin::kUser);
  const CascadePriority author(CascadeOrigin::kAuthor);

  CascadeMap map;
  for (const CssPropertyRef& property : properties) {
    EXPECT_FALSE(map.Find(property));
    map.Add(property, user);
    EXPECT_TRUE(IsAt(map.Find(property), user));
    map.Add(property, author);
    EXPECT_TRUE(IsAt(map.Find(property), author));
    map.Add(property, author);
    EXPECT_TRUE(IsAt(map.Find(property), author));
  }
  for (const CssPropertyRef& property : others) {
    EXPECT_FALSE(map.Find(property));
    map.Add(property, user);
    EXPECT_TRUE(IsAt(map.Find(property), user));
  }
  for (const CssPropertyRef& property : properties) {
    EXPECT_TRUE(IsAt(map.Find(property), author));
  }

  map.Reset();
  for (const CssPropertyRef& property : properties) {
    EXPECT_FALSE(map.Find(property));
  }
  int count = 0;
  map.ForEachCustomProperty([&count](const CssPropertyRef&) { ++count; });
  EXPECT_EQ(count, 0);
}

TEST(CascadeMapTest, GivesCustomPropertiesInHashTableOrder) {
  std::vector<std::u16string> names;
  for (int i = 0; i < 100; ++i) {
    names.push_back(u"--" + base::NumberToString16(i * 37 % 100));
  }
  CascadeMap map;
  for (const CascadeOrigin origin :
       {CascadeOrigin::kUser, CascadeOrigin::kAuthor}) {
    for (const std::u16string& name : names) {
      map.Add(CssPropertyRef(name), CascadePriority(origin));
    }
  }
  std::vector<std::u16string> visited;
  map.ForEachCustomProperty([&visited](const CssPropertyRef& property) {
    visited.emplace_back(property.custom_property_name());
  });
  const std::vector<std::u16string_view> views(names.begin(), names.end());
  const std::vector<std::u16string_view> ordered =
      InHashTableOrderAsInserted(views);
  EXPECT_EQ(visited,
            std::vector<std::u16string>(ordered.begin(), ordered.end()));
}

TEST(CascadeMapTest, FindsWhatIsThereToChange) {
  CascadeMap map;
  const CssPropertyRef color(CssPropertyId::kColor);
  map.Add(color, CascadePriority(CascadeOrigin::kUser));
  *map.Find(color) = CascadePriority(CascadeOrigin::kAuthor);
  EXPECT_TRUE(IsAt(map.Find(color), CascadePriority(CascadeOrigin::kAuthor)));

  map.Find(color)->SetIsApplied(true);
  EXPECT_TRUE(map.Find(color)->IsApplied());
  map.ClearApplied();
  EXPECT_FALSE(map.Find(color)->IsApplied());
}

TEST(CascadeMapTest, Longhands) {
  CascadeMap map;
  std::vector<CssPropertyId> found;
  const auto collect = [&found](CssPropertyId id) { found.push_back(id); };
  map.Add(CssPropertyRef(CssPropertyId::kWidth), AuthorPriority(0, 0));
  map.Add(CssPropertyRef(CssPropertyId::kFontSize), AuthorPriority(0, 1));
  map.Add(CssPropertyRef(CssPropertyId::kColor), AuthorPriority(0, 2));
  map.Add(CssPropertyRef(CssPropertyId::kFontSize), AuthorPriority(0, 3));
  map.Add(CssPropertyRef(u"--x"), AuthorPriority(0, 4));
  map.Longhands().ForEachOfHighPriority(collect);
  ASSERT_EQ(found.size(), 2u);
  EXPECT_TRUE(found[0] < found[1]);
  found.clear();
  map.Longhands().ForEachOther(collect);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_TRUE(found[0] == CssPropertyId::kWidth);
}

TEST(CascadeMapTest, FindOrigin) {
  constexpr CascadeOrigin kUserAgent = CascadeOrigin::kUserAgent;
  constexpr CascadeOrigin kUser = CascadeOrigin::kUser;
  const CssPropertyRef color(CssPropertyId::kColor);
  const CssPropertyRef display(CssPropertyId::kDisplay);
  const CssPropertyRef right(CssPropertyId::kRight);
  const CssPropertyRef bottom(CssPropertyId::kBottom);

  CascadeMap map;
  map.Add(color, Priority(kUserAgent, 0, 1));
  map.Add(display, Priority(kUserAgent, 0, 2));
  map.Add(right, Priority(kUserAgent, 0, 3));
  map.Add(display, Priority(kUser, 0, 10));
  map.Add(right, Priority(kUser, 0, 11));
  map.Add(color, AuthorPriority(0, 20));
  map.Add(display, AuthorPriority(0, 21));
  map.Add(bottom, AuthorPriority(2000, 23));

  EXPECT_TRUE(IsAt(map.Find(color), AuthorPriority(0, 20)));
  EXPECT_TRUE(IsAt(map.Find(display), AuthorPriority(0, 21)));
  EXPECT_TRUE(IsAt(map.Find(right), Priority(kUser, 0, 11)));
  EXPECT_TRUE(IsAt(map.Find(bottom), AuthorPriority(2000, 23)));

  EXPECT_TRUE(IsAt(map.FindOrigin(color, kUser), Priority(kUserAgent, 0, 1)));
  EXPECT_TRUE(IsAt(map.FindOrigin(display, kUser), Priority(kUser, 0, 10)));
  EXPECT_TRUE(IsAt(map.FindOrigin(right, kUser), Priority(kUser, 0, 11)));
  EXPECT_FALSE(map.FindOrigin(bottom, kUser));

  EXPECT_TRUE(
      IsAt(map.FindOrigin(display, kUserAgent), Priority(kUserAgent, 0, 2)));
  EXPECT_TRUE(
      IsAt(map.FindOrigin(right, kUserAgent), Priority(kUserAgent, 0, 3)));
  EXPECT_FALSE(map.FindOrigin(bottom, kUserAgent));
}

TEST(CascadeMapTest, FindRevertRule) {
  const CssPropertyRef color(CssPropertyId::kColor);
  CascadeMap map;
  map.Add(color, AuthorPriority(0, 0));
  map.Add(color, AuthorPriority(1, 0));
  // More than one declaration of a rule counts as one.
  map.Add(color, AuthorPriority(1, 0));
  EXPECT_TRUE(IsAt(map.FindRevertRule(color, AuthorPriority(1, 0)),
                   AuthorPriority(0, 0)));
  EXPECT_FALSE(map.FindRevertRule(color, AuthorPriority(0, 0)));
}

TEST(CascadeMapTest, FindRevertLayer) {
  const CssPropertyRef color(CssPropertyId::kColor);
  const auto in_layer = [](uint16_t layer_order, uint16_t rule_index,
                           bool is_important = false) {
    return CascadePriority({.origin = CascadeOrigin::kAuthor,
                            .is_important = is_important,
                            .layer_order = layer_order,
                            .rule_index = rule_index});
  };
  CascadeMap map;
  map.Add(color, in_layer(0, 0));
  map.Add(color, in_layer(1, 1));
  map.Add(color, in_layer(1, 2));
  map.Add(color, in_layer(1, 3, /*is_important=*/true));
  EXPECT_TRUE(IsAt(map.FindRevertLayer(color, in_layer(1, 2)), in_layer(0, 0)));
  EXPECT_TRUE(
      IsAt(map.FindRevertLayer(color, in_layer(1, 3, true)), in_layer(0, 0)));
  EXPECT_FALSE(map.FindRevertLayer(color, in_layer(0, 0)));
}

// The list of a property stays in order, whatever order its declarations of one
// layer come in, as important ones do, and next to other properties' lists.
TEST(CascadeMapTest, KeepsTheDeclarationsInOrder) {
  const CssPropertyRef color(CssPropertyId::kColor);
  const CssPropertyRef width(CssPropertyId::kWidth);
  const std::vector<std::vector<uint16_t>> orders = {
      {0, 1, 2, 3}, {3, 2, 1, 0}, {0, 2, 3, 1}, {2, 0, 3, 1}, {1, 3, 0, 2}};
  for (const std::vector<uint16_t>& order : orders) {
    CascadeMap map;
    for (const uint16_t rule_index : order) {
      map.Add(color, AuthorPriority(rule_index, 0));
      map.Add(width, AuthorPriority(rule_index, 1));
    }
    for (uint16_t index = 3; index > 0; --index) {
      EXPECT_TRUE(IsAt(map.FindRevertRule(color, AuthorPriority(index, 0)),
                       AuthorPriority(index - 1, 0)));
      EXPECT_TRUE(IsAt(map.FindRevertRule(width, AuthorPriority(index, 1)),
                       AuthorPriority(index - 1, 1)));
    }
    EXPECT_TRUE(IsAt(map.Find(color), AuthorPriority(3, 0)));
    EXPECT_TRUE(IsAt(map.Find(width), AuthorPriority(3, 1)));
  }
}

}  // namespace

}  // namespace mitto
