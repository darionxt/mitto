// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/css/css_default_style_sheets.cc

#include "mitto/style/default_style_sheets.h"

#include <stdint.h>

#include <string_view>

#include "base/containers/span.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/style/rule_set.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using bindings::RuntimeFeatureSet;

// Every selector of the sheets parses: those that a sheet has outside of what
// blink-feature() turns off, counted by hand. html.css has no count here, as
// some of its rules have only properties that do not parse yet. And as
// CSSDefaultStyleSheets::VerifyUniversalRuleCount() has it, few rules are held
// against every element.
TEST(DefaultStyleSheetsTest, RuleCounts) {
  struct {
    DefaultStyleSheet sheet;
    uint32_t rules;
    size_t universal_rules;
  } constexpr kCases[] = {
      {DefaultStyleSheet::kQuirks, 16, 0},
      {DefaultStyleSheet::kSvg, 17, 1},
      {DefaultStyleSheet::kForcedColors, 93, 0},
      // The sheet's other rules are there once more.
      {DefaultStyleSheet::kForcedColorsSvg, 19, 1},
      {DefaultStyleSheet::kMathMl, 37, 24},
      {DefaultStyleSheet::kCapabilityElement, 37, 0},
      {DefaultStyleSheet::kJsonDocument, 4, 0},
      {DefaultStyleSheet::kMarker, 3, 3},
      {DefaultStyleSheet::kScrollButton, 5, 5},
      {DefaultStyleSheet::kScrollMarker, 6, 6},
      {DefaultStyleSheet::kViewTransition, 11, 11},
  };
  DefaultStyleSheets sheets(RuntimeFeatureSet::Stable());
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::NumberToString(static_cast<int>(test.sheet)));
    const RuleSet& rules = *sheets.Rules(test.sheet);
    EXPECT_EQ(rules.RuleCount(), test.rules);
    EXPECT_EQ(rules.UniversalRules().size(), test.universal_rules);
  }
  // Those about an active view transition and an unbounded element, which have
  // lists of their own in Blink.
  EXPECT_EQ(sheets.Rules(DefaultStyleSheet::kHtml)->UniversalRules().size(),
            3u);
}

TEST(DefaultStyleSheetsTest, ParsedOnce) {
  DefaultStyleSheets sheets(RuntimeFeatureSet::Stable());
  EXPECT_EQ(sheets.Rules(DefaultStyleSheet::kQuirks).get(),
            sheets.Rules(DefaultStyleSheet::kQuirks).get());
}

TEST(DefaultStyleSheetsTest, Features) {
  const auto has = [](const RuntimeFeatureSet& features,
                      std::u16string_view pseudo_element) {
    return !DefaultStyleSheets(features)
                .Rules(DefaultStyleSheet::kHtml)
                ->UaShadowPseudoElementRules(pseudo_element)
                .empty();
  };
  EXPECT_TRUE(
      has(RuntimeFeatureSet::Stable(), u"-internal-datetime-container"));
  EXPECT_FALSE(
      has(RuntimeFeatureSet::FromSwitches("", "InputMultipleFieldsUI").value(),
          u"-internal-datetime-container"));
}

}  // namespace

}  // namespace mitto
