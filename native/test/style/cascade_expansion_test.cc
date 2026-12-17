// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of the properties that a rule's declarations set, but for
// those of visited links.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_expansion_test.cc

#include "mitto/style/cascade_expansion.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/style/cascade_priority.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/match_result.h"
#include "mitto/style/rule_set.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

struct Expanded {
  std::u16string name;
  CascadePriority priority;
};

std::vector<Expanded> Expand(const MatchedProperties& matched,
                             size_t rule_index = 0) {
  std::vector<Expanded> expanded;
  ExpandCascade(
      matched, rule_index, bindings::RuntimeFeatureSet::Stable(),
      [&expanded](const CssPropertyRef& property, CascadePriority priority) {
        expanded.push_back(
            {property.IsCustomProperty()
                 ? std::u16string(property.custom_property_name())
                 : CssPropertyName(property.id()).ToString(),
             priority});
      });
  return expanded;
}

// The names of what a rule sets, such as "cursor top".
std::u16string Names(
    std::u16string_view declarations,
    ValidPropertyFilter filter = ValidPropertyFilter::kNoFilter) {
  const auto properties = ParseTestDeclarations(declarations);
  std::u16string names;
  for (const Expanded& each : Expand({.properties = properties,
                                      .origin = CascadeOrigin::kAuthor,
                                      .property_filter = filter})) {
    names += (names.empty() ? u"" : u" ") + each.name;
  }
  return names;
}

TEST(CascadeExpansionTest, Names) {
  EXPECT_EQ(Names(u"cursor: help; top: 1px"), u"cursor top");
  EXPECT_EQ(Names(u"--x: 1px; --y: 2px; float: left"), u"--x --y float");
  EXPECT_EQ(Names(u"margin: 1px"),
            u"margin-top margin-right margin-bottom margin-left");
  // No link is visited.
  EXPECT_EQ(Names(u"color: red; left: 1px"), u"color left");
  EXPECT_EQ(Names(u"inset-inline-start: 1px"), u"inset-inline-start");
}

TEST(CascadeExpansionTest, OriginOrderAndPosition) {
  const auto properties =
      ParseTestDeclarations(u"cursor: help; --x: a; display: block !important");
  const std::vector<Expanded> expanded =
      Expand({.properties = properties,
              .origin = CascadeOrigin::kAuthor,
              .tree_order = 3,
              .layer_order = 5,
              .is_inline_style = true},
             /*rule_index=*/7);
  ASSERT_EQ(expanded.size(), 3u);
  for (size_t i = 0; i < expanded.size(); ++i) {
    const CascadePriority priority = expanded[i].priority;
    EXPECT_TRUE(priority.Origin() == CascadeOrigin::kAuthor);
    EXPECT_EQ(priority.IsImportant(), i == 2);
    EXPECT_TRUE(priority.IsInlineStyle());
    EXPECT_EQ(priority.RuleIndex(), 7u);
    EXPECT_EQ(priority.DeclarationIndex(), i);
  }
  EXPECT_TRUE(expanded[0].priority ==
              CascadePriority({.origin = CascadeOrigin::kAuthor,
                               .tree_order = 3,
                               .is_inline_style = true,
                               .layer_order = 5,
                               .rule_index = 7}));
}

TEST(CascadeExpansionTest, All) {
  const auto is_in = [](CssPropertyId id) {
    return IsInAllExpansion(id, bindings::RuntimeFeatureSet::Stable());
  };
  EXPECT_TRUE(is_in(CssPropertyId::kColor));
  EXPECT_TRUE(is_in(CssPropertyId::kLeft));
  EXPECT_TRUE(is_in(CssPropertyId::kWebkitFontSmoothing));
  // What says how the text runs, shorthands, and what stands for others.
  EXPECT_FALSE(is_in(CssPropertyId::kDirection));
  EXPECT_FALSE(is_in(CssPropertyId::kUnicodeBidi));
  EXPECT_FALSE(is_in(CssPropertyId::kMargin));
  EXPECT_FALSE(is_in(CssPropertyId::kInsetInlineStart));
  EXPECT_FALSE(is_in(CssPropertyId::kVariable));
  EXPECT_FALSE(is_in(CssPropertyId::kAll));

  std::u16string all;
  for (int number = kFirstCssPropertyId; number <= kLastCssPropertyId;
       ++number) {
    const CssPropertyId id = static_cast<CssPropertyId>(number);
    if (is_in(id) && !CssProperty::Get(id).Has(CssProperty::kVisited)) {
      all += (all.empty() ? u"" : u" ") + CssPropertyName(id).ToString();
    }
  }
  EXPECT_EQ(Names(u"all: unset"), all);
  EXPECT_EQ(Names(u"--x: 1; all: unset; right: 1px"),
            u"--x " + all + u" right");

  const auto properties = ParseTestDeclarations(u"all: unset !important");
  for (const Expanded& each :
       Expand({.properties = properties, .origin = CascadeOrigin::kAuthor})) {
    EXPECT_TRUE(each.priority.IsImportant());
    EXPECT_EQ(each.priority.DeclarationIndex(), 0u);
  }
}

TEST(CascadeExpansionTest, Filters) {
  using Filter = ValidPropertyFilter;
  EXPECT_EQ(Names(u"object-fit: unset; font-size: 1px", Filter::kFirstLetter),
            u"font-size");
  EXPECT_EQ(Names(u"display: none; font-size: 1px", Filter::kFirstLine),
            u"font-size");
  EXPECT_EQ(Names(u"object-fit: unset; font-size: 1px", Filter::kCue),
            u"font-size");
  EXPECT_EQ(Names(u"object-fit: unset; font-size: 1px", Filter::kMarker),
            u"font-size");
  EXPECT_EQ(Names(u"display: block; background-color: lime; "
                  u"forced-color-adjust: none",
                  Filter::kHighlight),
            u"background-color");
  EXPECT_EQ(Names(u"display: inline; position: static; left: auto",
                  Filter::kPositionTry),
            u"left");
  EXPECT_EQ(Names(u"display: none; --x: 1", Filter::kFirstLine), u"--x");
}

// A priority tells no more rules apart, and no more declarations of one.
TEST(CascadeExpansionTest, Limits) {
  const auto properties = ParseTestDeclarations(u"left: 1px");
  const MatchedProperties matched = {.properties = properties,
                                     .origin = CascadeOrigin::kAuthor};
  EXPECT_EQ(Expand(matched, kMaxCascadeIndex).size(), 1u);
  EXPECT_TRUE(Expand(matched, kMaxCascadeIndex + 1).empty());

  std::u16string text;
  for (size_t i = 0; i <= kMaxCascadeIndex; ++i) {
    text += u"--a" + base::NumberToString16(i) + u":1;";
  }
  EXPECT_EQ(Expand({.properties = ParseTestDeclarations(text),
                    .origin = CascadeOrigin::kAuthor})
                .size(),
            kMaxCascadeIndex + 1);
  EXPECT_TRUE(Expand({.properties = ParseTestDeclarations(text + u"left: 0"),
                      .origin = CascadeOrigin::kAuthor})
                  .empty());
}

}  // namespace

}  // namespace mitto
