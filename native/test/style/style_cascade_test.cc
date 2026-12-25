// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of the cascade, without those of animations, visited links
// and @position-try, and without a document: the styles around the element are
// the test's own. attr(), if() and the functions of @function are in
// style_cascade_substitution_test.cc, and registered custom properties in
// custom_property_test.cc.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade_test.cc

#include "mitto/style/style_cascade.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/style/cascade_expansion.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/match_result.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(StyleCascadeTest, ApplySingle) {
  TestCascade cascade;
  cascade.Add("width", "1px", CascadeOrigin::kUserAgent);
  cascade.Add("width", "2px", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "2px");
}

TEST(StyleCascadeTest, ApplyImportance) {
  TestCascade cascade;
  cascade.Add("width:1px !important", CascadeOrigin::kUserAgent);
  cascade.Add("width:2px", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "1px");
}

TEST(StyleCascadeTest, ApplyAll) {
  TestCascade cascade;
  cascade.Add("width:1px", CascadeOrigin::kUserAgent);
  cascade.Add("height:1px", CascadeOrigin::kUserAgent);
  cascade.Add("all:initial", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "auto");
  EXPECT_EQ(cascade.ComputedValue("height"), "auto");
}

TEST(StyleCascadeTest, ApplyAllImportance) {
  TestCascade cascade;
  cascade.Add("opacity:0.5", CascadeOrigin::kUserAgent);
  cascade.Add("display:block !important", CascadeOrigin::kUserAgent);
  cascade.Add("all:initial", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->Opacity() == 1);
  EXPECT_TRUE(cascade.Style()->Display() == EDisplay::kBlock);
}

TEST(StyleCascadeTest, ApplyAllWithPhysicalLonghands) {
  TestCascade cascade;
  cascade.Add("width:1px", CascadeOrigin::kUserAgent);
  cascade.Add("height:1px !important", CascadeOrigin::kUserAgent);
  cascade.Add("all:initial", CascadeOrigin::kAuthor);
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("width"), "auto");
  EXPECT_EQ(cascade.ComputedValue("height"), "1px");
}

TEST(StyleCascadeTest, ApplyCustomProperty) {
  TestCascade cascade;
  cascade.Add("--x", " 10px ");
  cascade.Add("--y", "nope");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), "10px");
  EXPECT_EQ(cascade.ComputedValue("--y"), "nope");
}

TEST(StyleCascadeTest, ApplyCustomPropertyVar) {
  // Apply --x first.
  {
    TestCascade cascade;
    cascade.Add("--x", "yes and var(--y)");
    cascade.Add("--y", "no");
    cascade.Apply();

    EXPECT_EQ(cascade.ComputedValue("--x"), "yes and no");
    EXPECT_EQ(cascade.ComputedValue("--y"), "no");
  }

  // Apply --y first.
  {
    TestCascade cascade;
    cascade.Add("--y", "no");
    cascade.Add("--x", "yes and var(--y)");
    cascade.Apply();

    EXPECT_EQ(cascade.ComputedValue("--x"), "yes and no");
    EXPECT_EQ(cascade.ComputedValue("--y"), "no");
  }
}

TEST(StyleCascadeTest, InvalidVarReferenceCauseInvalidVariable) {
  TestCascade cascade;
  cascade.Add("--x", "nope var(--y)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), kNoValue);
}

TEST(StyleCascadeTest, ApplyCustomPropertyFallback) {
  TestCascade cascade;
  cascade.Add("--x", "yes and var(--y,no)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), "yes and no");
}

TEST(StyleCascadeTest, VarInFallback) {
  TestCascade cascade;
  cascade.Add("--x", "one var(--z,two var(--y))");
  cascade.Add("--y", "three");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), "one two three");
}

TEST(StyleCascadeTest, VarReferenceInNormalProperty) {
  TestCascade cascade;
  cascade.Add("--x", "10px");
  cascade.Add("width", "var(--x)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
}

TEST(StyleCascadeTest, MultipleVarRefs) {
  TestCascade cascade;
  cascade.Add("--x", "var(--y) bar var(--y)");
  cascade.Add("--y", "foo");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), "foo bar foo");
}

TEST(StyleCascadeTest, BasicShorthand) {
  TestCascade cascade;
  cascade.Add("margin", "1px 2px 3px 4px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-top"), "1px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "2px");
  EXPECT_EQ(cascade.ComputedValue("margin-bottom"), "3px");
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "4px");
}

TEST(StyleCascadeTest, BasicVarShorthand) {
  TestCascade cascade;
  cascade.Add("margin", "1px var(--x) 3px 4px");
  cascade.Add("--x", "2px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-top"), "1px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "2px");
  EXPECT_EQ(cascade.ComputedValue("margin-bottom"), "3px");
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "4px");
}

TEST(StyleCascadeTest, ApplyingPendingSubstitutionFirst) {
  TestCascade cascade;
  cascade.Add("margin", "1px var(--x) 3px 4px");
  cascade.Add("--x", "2px");
  cascade.Add("margin-right", "5px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-top"), "1px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "5px");
  EXPECT_EQ(cascade.ComputedValue("margin-bottom"), "3px");
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "4px");
}

TEST(StyleCascadeTest, ApplyingPendingSubstitutionLast) {
  TestCascade cascade;
  cascade.Add("margin-right", "5px");
  cascade.Add("margin", "1px var(--x) 3px 4px");
  cascade.Add("--x", "2px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-top"), "1px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "2px");
  EXPECT_EQ(cascade.ComputedValue("margin-bottom"), "3px");
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "4px");
}

TEST(StyleCascadeTest, PendingSubstitutionInLogicalShorthand) {
  TestCascade cascade;
  cascade.Add("margin-inline:var(--x)");
  cascade.Add("--x:10px 20px");
  cascade.Add("direction:rtl");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-left"), "20px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "10px");
}

TEST(StyleCascadeTest, SelfCycleInFallback) {
  TestCascade cascade;
  cascade.Add("--a", "var(--x, var(--a))");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
}

TEST(StyleCascadeTest, SelfCycleInUnusedFallback) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b, var(--a))");
  cascade.Add("--b", "10px");
  cascade.Apply();

  // No longer a cycle after https://github.com/w3c/csswg-drafts/issues/11500.
  EXPECT_EQ(cascade.ComputedValue("--a"), "10px");
  EXPECT_EQ(cascade.ComputedValue("--b"), "10px");
}

TEST(StyleCascadeTest, LongCycle) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b)");
  cascade.Add("--b", "var(--c)");
  cascade.Add("--c", "var(--d)");
  cascade.Add("--d", "var(--e)");
  cascade.Add("--e", "var(--a)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--d"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--e"), kNoValue);
}

TEST(StyleCascadeTest, PartialCycle) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b)");
  cascade.Add("--b", "var(--a)");
  cascade.Add("--c", "bar var(--d) var(--a)");
  cascade.Add("--d", "foo");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--d"), "foo");
}

TEST(StyleCascadeTest, VarCycleViaFallback) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b)");
  cascade.Add("--b", "var(--x, var(--a))");
  cascade.Add("--c", "var(--a)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), kNoValue);
}

TEST(StyleCascadeTest, FallbackTriggeredByCycle) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b)");
  cascade.Add("--b", "var(--a)");
  cascade.Add("--c", "var(--a,foo)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), "foo");
}

TEST(StyleCascadeTest, CycleStillInvalidWithFallback) {
  TestCascade cascade;
  // Cycle:
  cascade.Add("--a", "var(--b,red)");
  cascade.Add("--b", "var(--a,red)");
  // References to cycle:
  cascade.Add("--c", "var(--a,green)");
  cascade.Add("--d", "var(--b,green)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), "green");
  EXPECT_EQ(cascade.ComputedValue("--d"), "green");
}

TEST(StyleCascadeTest, CycleInFallbackStillInvalid) {
  TestCascade cascade;
  // Cycle:
  cascade.Add("--a", "var(--b,red)");
  cascade.Add("--b", "var(--x,var(--a))");
  // References to cycle:
  cascade.Add("--c", "var(--a,green)");
  cascade.Add("--d", "var(--b,green)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), "green");
  EXPECT_EQ(cascade.ComputedValue("--d"), "green");
}

TEST(StyleCascadeTest, CycleMultiple) {
  TestCascade cascade;
  // Cycle:
  cascade.Add("--a", "var(--c, red)");
  cascade.Add("--b", "var(--c, red)");
  cascade.Add("--c", "var(--a, blue) var(--b, blue)");
  // References to cycle:
  cascade.Add("--d", "var(--a,green)");
  cascade.Add("--e", "var(--b,green)");
  cascade.Add("--f", "var(--c,green)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--d"), "green");
  EXPECT_EQ(cascade.ComputedValue("--e"), "green");
  EXPECT_EQ(cascade.ComputedValue("--f"), "green");
}

TEST(StyleCascadeTest, CycleMultipleFallback) {
  TestCascade cascade;
  // Cycle:
  cascade.Add("--a", "var(--b, red)");
  cascade.Add("--b", "var(--a, var(--c, red))");
  // Formerly part of a cycle, but no longer after Issue 11500 [1]:
  cascade.Add("--c", "var(--b, pink)");
  // References to cycle:
  cascade.Add("--d", "var(--a,green)");
  cascade.Add("--e", "var(--b,green)");
  // References to former cycle:
  cascade.Add("--f", "var(--c,green)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), "pink");
  EXPECT_EQ(cascade.ComputedValue("--d"), "green");
  EXPECT_EQ(cascade.ComputedValue("--e"), "green");
  EXPECT_EQ(cascade.ComputedValue("--f"), "pink");

  // [1] https://github.com/w3c/csswg-drafts/issues/11500
}

TEST(StyleCascadeTest, CycleMultipleUnusedFallback) {
  TestCascade cascade;
  cascade.Add("--a", "pink");
  // Formerly a cycle, but no longer after Issue 11500 [1]:
  cascade.Add("--b", "var(--c, red)");
  cascade.Add("--c", "var(--a, var(--b, red) var(--d, red))");
  cascade.Add("--d", "var(--c, red)");
  // References to former cycle:
  cascade.Add("--e", "var(--b,red)");
  cascade.Add("--f", "var(--c,red)");
  cascade.Add("--g", "var(--d,red)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--b"), "pink");
  EXPECT_EQ(cascade.ComputedValue("--c"), "pink");
  EXPECT_EQ(cascade.ComputedValue("--d"), "pink");
  EXPECT_EQ(cascade.ComputedValue("--e"), "pink");
  EXPECT_EQ(cascade.ComputedValue("--f"), "pink");
  EXPECT_EQ(cascade.ComputedValue("--g"), "pink");

  // [1] https://github.com/w3c/csswg-drafts/issues/11500
}

// web-platform-tests' css/css-variables/variable-cycles.html, "Cycle with
// overlapping secondary cycle". Which properties take part in the cycle
// depends on which one the cascade applies first: from --c, --b is already
// invalid and off the stack when --a needs it, so --a takes its fallback.
// Blink applies them in the order of its hash table of their names, where --x
// comes before the others.
TEST(StyleCascadeTest, CycleWithOverlappingSecondaryCycle) {
  TestCascade cascade;
  cascade.Add(
      "--x:var(--a, valid); --a:var(--b, cycle); --b:var(--c, cycle); "
      "--c:var(--d, cycle) var(--a, cycle); --d:var(--b, cycle) var(--y); "
      "--y:valid; --sanity:valid");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--c"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--d"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--x"), "valid");
  EXPECT_EQ(cascade.ComputedValue("--y"), "valid");
  EXPECT_EQ(cascade.ComputedValue("--sanity"), "valid");
}

TEST(StyleCascadeTest, CycleReferencedFromStandardProperty) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b)");
  cascade.Add("--b", "var(--a)");
  cascade.Add("color:var(--a,green)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("color"), "rgb(0, 128, 0)");
}

TEST(StyleCascadeTest, CycleReferencedFromShorthand) {
  TestCascade cascade;
  cascade.Add("--a", "var(--b)");
  cascade.Add("--b", "var(--a)");
  cascade.Add("margin", "var(--a,3px)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("--b"), kNoValue);
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "3px");
}

TEST(StyleCascadeTest, EmUnit) {
  TestCascade cascade;
  cascade.Add("font-size", "10px");
  cascade.Add("width", "10em");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "100px");
}

TEST(StyleCascadeTest, EmUnitNonCycle) {
  TestCascade parent;
  parent.Add("font-size", "10px");
  parent.Apply();

  TestCascade cascade({.parent_style = parent.Style().get()});
  cascade.Add("font-size", "var(--x)");
  cascade.Add("--x", "10em");
  cascade.Apply();

  // Note: Only registered properties can have cycles with font-size.
  EXPECT_EQ(cascade.ComputedValue("font-size"), "100px");
}

TEST(StyleCascadeTest, RemUnit) {
  TestCascade root;
  root.Add("font-size", "10px");
  root.Apply();

  TestCascade cascade({.root_style = root.Style().get()});
  cascade.Add("width", "10rem");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "100px");
}

TEST(StyleCascadeTest, RevertUA) {
  TestCascade cascade;
  cascade.Add("display:block", CascadeOrigin::kUserAgent);
  cascade.Add("display:revert", CascadeOrigin::kUserAgent);

  cascade.Add("display:block", CascadeOrigin::kUser);
  cascade.Add("display:revert", CascadeOrigin::kUser);

  cascade.Add("display:block", CascadeOrigin::kAuthor);
  cascade.Add("display:revert", CascadeOrigin::kAuthor);

  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->Display() == EDisplay::kInline);
}

TEST(StyleCascadeTest, RevertStandardProperty) {
  TestCascade cascade;
  cascade.Add("left:10px", CascadeOrigin::kUserAgent);
  cascade.Add("right:10px", CascadeOrigin::kUserAgent);

  cascade.Add("right:20px", CascadeOrigin::kUser);
  cascade.Add("right:revert", CascadeOrigin::kUser);
  cascade.Add("top:20px", CascadeOrigin::kUser);
  cascade.Add("bottom:20px", CascadeOrigin::kUser);

  cascade.Add("bottom:30px", CascadeOrigin::kAuthor);
  cascade.Add("bottom:revert", CascadeOrigin::kAuthor);
  cascade.Add("left:30px", CascadeOrigin::kAuthor);
  cascade.Add("left:revert", CascadeOrigin::kAuthor);
  cascade.Add("right:revert", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("top"), "20px");
  EXPECT_EQ(cascade.ComputedValue("right"), "10px");
  EXPECT_EQ(cascade.ComputedValue("bottom"), "20px");
  EXPECT_EQ(cascade.ComputedValue("left"), "10px");
}

TEST(StyleCascadeTest, RevertCustomProperty) {
  TestCascade cascade;
  cascade.Add("--x:10px", CascadeOrigin::kUser);

  cascade.Add("--y:fail", CascadeOrigin::kAuthor);

  cascade.Add("--x:revert", CascadeOrigin::kAuthor);
  cascade.Add("--y:revert", CascadeOrigin::kAuthor);

  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), "10px");
  EXPECT_EQ(cascade.ComputedValue("--y"), kNoValue);
}

TEST(StyleCascadeTest, RevertChain) {
  TestCascade cascade;
  cascade.Add("width:10px", CascadeOrigin::kUserAgent);

  cascade.Add("width:revert", CascadeOrigin::kUser);
  cascade.Add("--x:revert", CascadeOrigin::kUser);

  cascade.Add("width:revert", CascadeOrigin::kAuthor);
  cascade.Add("--x:revert", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
  EXPECT_EQ(cascade.ComputedValue("--x"), kNoValue);
}

TEST(StyleCascadeTest, RevertFromAuthorToUA) {
  TestCascade cascade;
  cascade.Add("width:10px", CascadeOrigin::kUserAgent);
  cascade.Add("height:10px", CascadeOrigin::kUserAgent);

  cascade.Add("width:20px", CascadeOrigin::kAuthor);
  cascade.Add("height:20px", CascadeOrigin::kAuthor);
  cascade.Add("width:revert", CascadeOrigin::kAuthor);
  cascade.Add("height:revert", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
  EXPECT_EQ(cascade.ComputedValue("height"), "10px");
}

TEST(StyleCascadeTest, RevertInitialFallback) {
  TestCascade cascade;
  cascade.Add("width:20px", CascadeOrigin::kAuthor);
  cascade.Add("width:revert", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "auto");
}

TEST(StyleCascadeTest, RevertInheritedFallback) {
  TestCascade parent;
  parent.Add("color", "red");
  parent.Apply();

  TestCascade cascade({.parent_style = parent.Style().get()});
  EXPECT_EQ(cascade.ComputedValue("color"), "rgb(255, 0, 0)");

  cascade.Add("color:black", CascadeOrigin::kAuthor);
  cascade.Add("color:revert", CascadeOrigin::kAuthor);
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("color"), "rgb(255, 0, 0)");
}

TEST(StyleCascadeTest, RevertUASurrogate) {
  TestCascade cascade;

  // User-agent:

  // Only logical:
  cascade.Add("inline-size:10px", CascadeOrigin::kUserAgent);
  cascade.Add("min-inline-size:11px", CascadeOrigin::kUserAgent);
  // Only physical:
  cascade.Add("height:12px", CascadeOrigin::kUserAgent);
  cascade.Add("min-height:13px", CascadeOrigin::kUserAgent);
  // Physical first:
  cascade.Add("margin-left:14px", CascadeOrigin::kUserAgent);
  cascade.Add("padding-left:15px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-inline-start:16px", CascadeOrigin::kUserAgent);
  cascade.Add("padding-inline-start:17px", CascadeOrigin::kUserAgent);
  // Logical first:
  cascade.Add("margin-inline-end:18px", CascadeOrigin::kUserAgent);
  cascade.Add("padding-inline-end:19px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-right:20px", CascadeOrigin::kUserAgent);
  cascade.Add("padding-right:21px", CascadeOrigin::kUserAgent);

  // Author:

  cascade.Add("width:100px", CascadeOrigin::kAuthor);
  cascade.Add("height:101px", CascadeOrigin::kAuthor);
  cascade.Add("margin:102px", CascadeOrigin::kAuthor);
  cascade.Add("padding:103px", CascadeOrigin::kAuthor);
  cascade.Add("min-width:104px", CascadeOrigin::kAuthor);
  cascade.Add("min-height:105px", CascadeOrigin::kAuthor);
  // Revert via physical:
  cascade.Add("width:revert", CascadeOrigin::kAuthor);
  cascade.Add("height:revert", CascadeOrigin::kAuthor);
  cascade.Add("margin-left:revert", CascadeOrigin::kAuthor);
  cascade.Add("margin-right:revert", CascadeOrigin::kAuthor);
  // Revert via logical:
  cascade.Add("min-inline-size:revert", CascadeOrigin::kAuthor);
  cascade.Add("min-block-size:revert", CascadeOrigin::kAuthor);
  cascade.Add("padding-inline-start:revert", CascadeOrigin::kAuthor);
  cascade.Add("padding-inline-end:revert", CascadeOrigin::kAuthor);

  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
  EXPECT_EQ(cascade.ComputedValue("height"), "12px");
  EXPECT_EQ(cascade.ComputedValue("min-width"), "11px");
  EXPECT_EQ(cascade.ComputedValue("min-height"), "13px");
  EXPECT_EQ(cascade.ComputedValue("margin-top"), "102px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "20px");
  EXPECT_EQ(cascade.ComputedValue("margin-bottom"), "102px");
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "16px");
  EXPECT_EQ(cascade.ComputedValue("padding-top"), "103px");
  EXPECT_EQ(cascade.ComputedValue("padding-right"), "21px");
  EXPECT_EQ(cascade.ComputedValue("padding-bottom"), "103px");
  EXPECT_EQ(cascade.ComputedValue("padding-left"), "17px");

  EXPECT_EQ(cascade.ComputedValue("inline-size"), "10px");
  EXPECT_EQ(cascade.ComputedValue("block-size"), "12px");
  EXPECT_EQ(cascade.ComputedValue("min-inline-size"), "11px");
  EXPECT_EQ(cascade.ComputedValue("min-block-size"), "13px");
  EXPECT_EQ(cascade.ComputedValue("margin-block-start"), "102px");
  EXPECT_EQ(cascade.ComputedValue("margin-inline-end"), "20px");
  EXPECT_EQ(cascade.ComputedValue("margin-block-end"), "102px");
  EXPECT_EQ(cascade.ComputedValue("margin-inline-start"), "16px");
  EXPECT_EQ(cascade.ComputedValue("padding-block-start"), "103px");
  EXPECT_EQ(cascade.ComputedValue("padding-inline-end"), "21px");
  EXPECT_EQ(cascade.ComputedValue("padding-block-end"), "103px");
  EXPECT_EQ(cascade.ComputedValue("padding-inline-start"), "17px");
}

TEST(StyleCascadeTest, RevertWithImportantPhysical) {
  TestCascade cascade;
  cascade.Add("inline-size:10px", CascadeOrigin::kUserAgent);
  cascade.Add("block-size:11px", CascadeOrigin::kUserAgent);

  cascade.Add("width:100px", CascadeOrigin::kAuthor);
  cascade.Add("height:101px", CascadeOrigin::kAuthor);
  cascade.Add("width:revert !important", CascadeOrigin::kAuthor);
  cascade.Add("inline-size:101px", CascadeOrigin::kAuthor);
  cascade.Add("block-size:102px", CascadeOrigin::kAuthor);
  cascade.Add("height:revert !important", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
  EXPECT_EQ(cascade.ComputedValue("height"), "11px");
  EXPECT_EQ(cascade.ComputedValue("inline-size"), "10px");
  EXPECT_EQ(cascade.ComputedValue("block-size"), "11px");
}

TEST(StyleCascadeTest, RevertWithImportantLogical) {
  TestCascade cascade;
  cascade.Add("inline-size:10px", CascadeOrigin::kUserAgent);
  cascade.Add("block-size:11px", CascadeOrigin::kUserAgent);

  cascade.Add("inline-size:revert !important", CascadeOrigin::kAuthor);
  cascade.Add("width:100px", CascadeOrigin::kAuthor);
  cascade.Add("height:101px", CascadeOrigin::kAuthor);
  cascade.Add("block-size:revert !important", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
  EXPECT_EQ(cascade.ComputedValue("height"), "11px");
  EXPECT_EQ(cascade.ComputedValue("inline-size"), "10px");
  EXPECT_EQ(cascade.ComputedValue("block-size"), "11px");
}

TEST(StyleCascadeTest, RevertSurrogateChain) {
  TestCascade cascade;

  cascade.Add("inline-size:revert", CascadeOrigin::kUserAgent);
  cascade.Add("block-size:10px", CascadeOrigin::kUserAgent);
  cascade.Add("min-inline-size:11px", CascadeOrigin::kUserAgent);
  cascade.Add("min-block-size:12px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-inline:13px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-block:14px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-top:revert", CascadeOrigin::kUserAgent);
  cascade.Add("margin-left:15px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-bottom:16px", CascadeOrigin::kUserAgent);
  cascade.Add("margin-block-end:17px", CascadeOrigin::kUserAgent);

  cascade.Add("inline-size:101px", CascadeOrigin::kUser);
  cascade.Add("block-size:102px", CascadeOrigin::kUser);
  cascade.Add("width:revert", CascadeOrigin::kUser);
  cascade.Add("height:revert", CascadeOrigin::kUser);
  cascade.Add("min-inline-size:103px", CascadeOrigin::kUser);
  cascade.Add("min-block-size:104px", CascadeOrigin::kUser);
  cascade.Add("margin:105px", CascadeOrigin::kUser);
  cascade.Add("margin-block-start:revert", CascadeOrigin::kUser);
  cascade.Add("margin-inline-start:106px", CascadeOrigin::kUser);
  cascade.Add("margin-block-end:revert", CascadeOrigin::kUser);
  cascade.Add("margin-right:107px", CascadeOrigin::kUser);

  cascade.Add("inline-size:revert", CascadeOrigin::kAuthor);
  cascade.Add("block-size:revert", CascadeOrigin::kAuthor);
  cascade.Add("min-inline-size:revert", CascadeOrigin::kAuthor);
  cascade.Add("min-block-size:1001px", CascadeOrigin::kAuthor);
  cascade.Add("margin:1002px", CascadeOrigin::kAuthor);
  cascade.Add("margin-top:revert", CascadeOrigin::kAuthor);
  cascade.Add("margin-left:1003px", CascadeOrigin::kAuthor);
  cascade.Add("margin-bottom:1004px", CascadeOrigin::kAuthor);
  cascade.Add("margin-right:1005px", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "auto");
  EXPECT_EQ(cascade.ComputedValue("height"), "10px");
  EXPECT_EQ(cascade.ComputedValue("min-width"), "103px");
  EXPECT_EQ(cascade.ComputedValue("min-height"), "1001px");
  EXPECT_EQ(cascade.ComputedValue("margin-top"), "0px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "1005px");
  EXPECT_EQ(cascade.ComputedValue("margin-bottom"), "1004px");
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "1003px");
}

TEST(StyleCascadeTest, CssWideKeywordsInFallbacks) {
  {
    TestCascade cascade;
    cascade.Add("display:var(--u,initial)");
    cascade.Add("margin:var(--u,initial)");
    cascade.Apply();
  }
  {
    TestCascade cascade;
    cascade.Add("display:var(--u,inherit)");
    cascade.Add("margin:var(--u,inherit)");
    cascade.Apply();
  }
  {
    TestCascade cascade;
    cascade.Add("display:var(--u,unset)");
    cascade.Add("margin:var(--u,unset)");
    cascade.Apply();
  }
  {
    TestCascade cascade;
    cascade.Add("display:var(--u,revert)");
    cascade.Add("margin:var(--u,revert)");
    cascade.Apply();
  }
}

TEST(StyleCascadeTest, EnvMissingNestedVar) {
  TestCascade cascade;
  cascade.Add("--x", "rgb(0, 0, 0)");
  cascade.Add("background-color", "env(missing, var(--x))");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--x"), "rgb(0, 0, 0)");
  EXPECT_EQ(cascade.ComputedValue("background-color"), "rgb(0, 0, 0)");
}

TEST(StyleCascadeTest, EnvMissingNestedVarFallback) {
  TestCascade cascade;
  cascade.Add("background-color", "env(missing, var(--missing, blue))");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("background-color"), "rgb(0, 0, 255)");
}

TEST(StyleCascadeTest, EnvMissingFallback) {
  TestCascade cascade;
  cascade.Add("background-color", "env(missing, blue)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("background-color"), "rgb(0, 0, 255)");
}

TEST(StyleCascadeTest, ZoomCascadeOrder) {
  TestCascade cascade;
  cascade.Add("zoom:200%", CascadeOrigin::kUserAgent);
  cascade.Add("zoom:normal", CascadeOrigin::kUserAgent);
  cascade.Apply();

  EXPECT_EQ(cascade.Style()->EffectiveZoom(), 1.0f);
}

TEST(StyleCascadeTest, ZoomVsAll) {
  TestCascade cascade;
  cascade.Add("zoom:200%", CascadeOrigin::kUserAgent);
  cascade.Add("all:initial");
  cascade.Apply();

  EXPECT_EQ(cascade.Style()->EffectiveZoom(), 1.0f);
}

TEST(StyleCascadeTest, ZoomReversedCascadeOrder) {
  TestCascade cascade;
  cascade.Add("zoom:normal", CascadeOrigin::kUserAgent);
  cascade.Add("zoom:200%", CascadeOrigin::kUserAgent);
  cascade.Apply();

  EXPECT_EQ(cascade.Style()->EffectiveZoom(), 2.0f);
}

TEST(StyleCascadeTest, ZoomImportant) {
  TestCascade cascade;
  cascade.Add("zoom:200% !important", CascadeOrigin::kUserAgent);
  cascade.Add("zoom:normal", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_EQ(cascade.Style()->EffectiveZoom(), 2.0f);
}

TEST(StyleCascadeTest, WritingModeCascadeOrder) {
  TestCascade cascade;
  cascade.Add("writing-mode", "vertical-lr");
  cascade.Add("-webkit-writing-mode", "vertical-rl");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetWritingMode() == WritingMode::kVerticalRl);
}

TEST(StyleCascadeTest, WritingModeReversedCascadeOrder) {
  TestCascade cascade;
  cascade.Add("-webkit-writing-mode", "vertical-rl");
  cascade.Add("writing-mode", "vertical-lr");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetWritingMode() == WritingMode::kVerticalLr);
}

TEST(StyleCascadeTest, WritingModePriority) {
  TestCascade cascade;
  cascade.Add("writing-mode:vertical-lr !important", CascadeOrigin::kAuthor);
  cascade.Add("-webkit-writing-mode:vertical-rl", CascadeOrigin::kAuthor);
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetWritingMode() == WritingMode::kVerticalLr);
}

TEST(StyleCascadeTest, RubyPositionCascadeOrder) {
  TestCascade cascade;
  cascade.Add("ruby-position", "over");
  cascade.Add("-webkit-ruby-position", "after");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetRubyPosition() == RubyPosition::kUnder);
}

TEST(StyleCascadeTest, RubyPositionReverseCascadeOrder) {
  TestCascade cascade;
  cascade.Add("-webkit-ruby-position", "after");
  cascade.Add("ruby-position", "over");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetRubyPosition() == RubyPosition::kOver);
}

TEST(StyleCascadeTest, TextOrientationPriority) {
  TestCascade cascade;
  cascade.Add("text-orientation:upright !important");
  cascade.Add("-webkit-text-orientation:sideways");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetTextOrientation() ==
              ETextOrientation::kUpright);
}

TEST(StyleCascadeTest, TextOrientationRevert) {
  TestCascade cascade;
  cascade.Add("text-orientation:upright", CascadeOrigin::kUserAgent);
  cascade.Add("-webkit-text-orientation:mixed");
  cascade.Add("-webkit-text-orientation:revert");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetTextOrientation() ==
              ETextOrientation::kUpright);
}

TEST(StyleCascadeTest, TextOrientationLegacyKeyword) {
  TestCascade cascade;
  cascade.Add("-webkit-text-orientation:vertical-right");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->GetTextOrientation() ==
              ETextOrientation::kMixed);
}

TEST(StyleCascadeTest, WebkitBoxDecorationBreakOverlap) {
  TestCascade cascade;
  cascade.Add("-webkit-box-decoration-break", "slice");
  cascade.Add("box-decoration-break", "clone");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->BoxDecorationBreak() ==
              EBoxDecorationBreak::kClone);
}

TEST(StyleCascadeTest, WebkitBoxDecorationBreakOverlapReverse) {
  TestCascade cascade;
  cascade.Add("box-decoration-break", "slice");
  cascade.Add("-webkit-box-decoration-break", "clone");
  cascade.Apply();

  EXPECT_TRUE(cascade.Style()->BoxDecorationBreak() ==
              EBoxDecorationBreak::kClone);
}

TEST(StyleCascadeTest, InitialDirection) {
  TestCascade cascade;
  cascade.Add("margin-inline-start:10px");
  cascade.Add("margin-inline-end:20px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-left"), "10px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "20px");
}

TEST(StyleCascadeTest, NonInitialDirection) {
  TestCascade cascade;
  cascade.Add("margin-inline-start:10px");
  cascade.Add("margin-inline-end:20px");
  cascade.Add("direction:rtl");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("margin-left"), "20px");
  EXPECT_EQ(cascade.ComputedValue("margin-right"), "10px");
}

TEST(StyleCascadeTest, InitialWritingMode) {
  TestCascade cascade;
  cascade.Add("inline-size:10px");
  cascade.Add("block-size:20px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "10px");
  EXPECT_EQ(cascade.ComputedValue("height"), "20px");
}

TEST(StyleCascadeTest, NonInitialWritingMode) {
  TestCascade cascade;
  cascade.Add("inline-size:10px");
  cascade.Add("block-size:20px");
  cascade.Add("writing-mode:vertical-lr");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "20px");
  EXPECT_EQ(cascade.ComputedValue("height"), "10px");
}

TEST(StyleCascadeTest, MarkHasVariableReferenceLonghand) {
  TestCascade cascade;
  cascade.Add("--x", "1px");
  cascade.Add("width", "var(--x)");
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_TRUE(style->HasVariableReference());
}

TEST(StyleCascadeTest, MarkHasVariableReferenceShorthand) {
  TestCascade cascade;
  cascade.Add("--x", "1px");
  cascade.Add("margin", "var(--x)");
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_TRUE(style->HasVariableReference());
}

TEST(StyleCascadeTest, MarkHasVariableReferenceLonghandMissingVar) {
  TestCascade cascade;
  cascade.Add("width", "var(--x)");
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_TRUE(style->HasVariableReference());
}

TEST(StyleCascadeTest, MarkHasVariableReferenceShorthandMissingVar) {
  TestCascade cascade;
  cascade.Add("margin", "var(--x)");
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_TRUE(style->HasVariableReference());
}

TEST(StyleCascadeTest, NoMarkHasVariableReferenceWithoutVar) {
  TestCascade cascade;
  cascade.Add("width", "1px");
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_FALSE(style->HasVariableReference());
}

TEST(StyleCascadeTest, HasAuthorBackground) {
  static constexpr std::string_view kProperties[] = {
      "background-attachment", "background-clip",       "background-image",
      "background-origin",     "background-position-x", "background-position-y",
      "background-size"};

  for (const std::string_view property : kProperties) {
    TestCascade cascade;
    cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
    cascade.Add(property, "unset", CascadeOrigin::kAuthor);
    cascade.Apply();
    EXPECT_TRUE(cascade.Style()->HasAuthorBackground());
  }
}

TEST(StyleCascadeTest, HasAuthorBorder) {
  static constexpr std::string_view kProperties[] = {
      "border-top-color",          "border-right-color",
      "border-bottom-color",       "border-left-color",
      "border-top-style",          "border-right-style",
      "border-bottom-style",       "border-left-style",
      "border-top-width",          "border-right-width",
      "border-bottom-width",       "border-left-width",
      "border-top-left-radius",    "border-top-right-radius",
      "border-bottom-left-radius", "border-bottom-right-radius",
      "border-image-source",       "border-image-slice",
      "border-image-width",        "border-image-outset",
      "border-image-repeat"};

  for (const std::string_view property : kProperties) {
    TestCascade cascade;
    cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
    cascade.Add(property, "unset", CascadeOrigin::kAuthor);
    cascade.Apply();
    EXPECT_TRUE(cascade.Style()->HasAuthorBorder());
  }
}

TEST(StyleCascadeTest, HasAuthorBorderLogical) {
  TestCascade cascade;
  cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
  cascade.Add("border-block-start-color", "red", CascadeOrigin::kUserAgent);
  cascade.Add("border-block-start-color", "green", CascadeOrigin::kAuthor);
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_TRUE(style->HasAuthorBorder());
}

TEST(StyleCascadeTest, NoAuthorBackgroundOrBorder) {
  TestCascade cascade;
  cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
  cascade.Add("background-color", "red", CascadeOrigin::kUserAgent);
  cascade.Add("border-left-color", "green", CascadeOrigin::kUserAgent);
  cascade.Add("background-clip", "padding-box", CascadeOrigin::kUser);
  cascade.Add("border-right-color", "green", CascadeOrigin::kUser);
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_FALSE(style->HasAuthorBackground());
  EXPECT_FALSE(style->HasAuthorBorder());
}

TEST(StyleCascadeTest, AuthorBackgroundRevert) {
  TestCascade cascade;
  cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
  cascade.Add("background-color", "red", CascadeOrigin::kUserAgent);
  cascade.Add("background-color", "revert", CascadeOrigin::kAuthor);
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_FALSE(style->HasAuthorBackground());
}

TEST(StyleCascadeTest, AuthorBorderRevert) {
  TestCascade cascade;
  cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
  cascade.Add("border-top-color", "red", CascadeOrigin::kUserAgent);
  cascade.Add("border-top-color", "revert", CascadeOrigin::kAuthor);
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_FALSE(style->HasAuthorBorder());
}

TEST(StyleCascadeTest, AuthorBorderRevertLogical) {
  TestCascade cascade;
  cascade.Add("-webkit-appearance", "button", CascadeOrigin::kUserAgent);
  cascade.Add("border-block-start-color", "red", CascadeOrigin::kUserAgent);
  cascade.Add("border-block-start-color", "revert", CascadeOrigin::kAuthor);
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  EXPECT_FALSE(style->HasAuthorBorder());
}

TEST(StyleCascadeTest, HasNoEnv) {
  TestCascade cascade;
  cascade.Add("margin:1px");
  cascade.Add("width:1px");
  cascade.Add("--x:1px");
  cascade.Apply();

  EXPECT_FALSE(cascade.Style()->HasEnv());
}

TEST(StyleCascadeTest, MarkHasEnvLonghand) {
  TestCascade cascade;
  cascade.Add("width:env(unknown)");
  cascade.Apply();
  EXPECT_TRUE(cascade.Style()->HasEnv());
}

TEST(StyleCascadeTest, MarkHasEnvShorthand) {
  TestCascade cascade;
  cascade.Add("padding:env(unknown)");
  cascade.Apply();
  EXPECT_TRUE(cascade.Style()->HasEnv());
}

TEST(StyleCascadeTest, MarkHasEnvCustomProperty) {
  TestCascade cascade;
  cascade.Add("--x:env(unknown)");
  cascade.Apply();
  EXPECT_TRUE(cascade.Style()->HasEnv());
}

TEST(StyleCascadeTest, RevertToAnchor) {
  TestCascade cascade;
  cascade.Add("top:anchor(top, 10px)", {.origin = CascadeOrigin::kUser});
  cascade.Add("top:revert");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "10px");
}

TEST(StyleCascadeTest, RevertToAnchorInvalid) {
  TestCascade cascade;
  cascade.Add("top:anchor(top)", {.origin = CascadeOrigin::kUser});
  cascade.Add("top:revert");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "auto");
}

TEST(StyleCascadeTest, RevertLayerToAnchor) {
  TestCascade cascade;
  cascade.Add("top:anchor(top, 10px)", {.layer_order = 1});
  cascade.Add("top:revert-layer", {.layer_order = 2});
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "10px");
}

TEST(StyleCascadeTest, RevertLayerToAnchorInvalid) {
  TestCascade cascade;
  cascade.Add("top:anchor(top)", {.layer_order = 1});
  cascade.Add("top:revert-layer", {.layer_order = 2});
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "auto");
}

TEST(StyleCascadeTest, VarInAnchor) {
  TestCascade cascade;
  cascade.Add("--x:top");
  cascade.Add("top:anchor(var(--x), 10px)");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "10px");
}

TEST(StyleCascadeTest, VarInAnchorInvalid) {
  TestCascade cascade;
  cascade.Add("--x:top");
  cascade.Add("top:anchor(var(--x))");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "auto");
}

TEST(StyleCascadeTest, RevertToVarAnchor) {
  TestCascade cascade;
  cascade.Add("--x:top", {.origin = CascadeOrigin::kUser});
  cascade.Add("top:anchor(var(--x), 10px)", {.origin = CascadeOrigin::kUser});
  cascade.Add("top:revert");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "10px");
}

TEST(StyleCascadeTest, RevertToVarAnchorInvalid) {
  TestCascade cascade;
  cascade.Add("--x:top", {.origin = CascadeOrigin::kUser});
  cascade.Add("top:anchor(var(--x))", {.origin = CascadeOrigin::kUser});
  cascade.Add("top:revert");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("top"), "auto");
}

// With the area of a window that nothing covers for Blink's own variable.
TEST(StyleCascadeTest, ValidEnv) {
  TestCascade cascade;
  cascade.Add("width", "env(safe-area-inset-top)");
  cascade.Add("height", "env(safe-area-inset-top, 5px)");
  cascade.Add("--x", "7px");
  cascade.Add("top", "var(--x, env(safe-area-inset-top))");
  cascade.Add("left", "var(--missing, env(safe-area-inset-top))");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "0px");
  EXPECT_EQ(cascade.ComputedValue("height"), "0px");
  EXPECT_EQ(cascade.ComputedValue("top"), "7px");
  EXPECT_EQ(cascade.ComputedValue("left"), "0px");
}

TEST(StyleCascadeTest, CycleIsGoneWithItsDeclarations) {
  for (const std::string_view name : {"--a", "--b"}) {
    SCOPED_TRACE(std::string(name));
    TestCascade cascade;
    cascade.Add("--a", "var(--b)");
    cascade.Add("--b", "var(--a)");
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue(name), kNoValue);

    TestCascade other;
    other.Add("--a", "var(--b)");
    other.Add("--b", "var(--a)");
    other.Add("--b", "bar");
    other.Apply();
    EXPECT_EQ(other.ComputedValue(name), "bar");
  }
  TestCascade cascade;
  cascade.Add("--a", "var(--a)");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("--a"), kNoValue);
}

TEST(StyleCascadeTest, KeywordsOfCustomProperties) {
  TestCascade parent;
  parent.Add("--x", "foo");
  parent.Apply();
  EXPECT_EQ(
      TestCascade({.parent_style = parent.Style().get()}).ComputedValue("--x"),
      "foo");

  static constexpr struct {
    std::string_view keyword;
    std::string_view inherited;
  } kCases[] = {
      {"initial", kNoValue}, {"inherit", "foo"},      {"unset", "foo"},
      {"revert", "foo"},     {"revert-layer", "foo"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(std::string(test.keyword));
    TestCascade cascade({.parent_style = parent.Style().get()});
    cascade.Add("--x", "bar");
    cascade.Add("--x", test.keyword);
    cascade.Add("--y", "bar");
    cascade.Add("--y", test.keyword);
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue("--x"), test.inherited);
    EXPECT_EQ(cascade.ComputedValue("--y"), kNoValue);
  }
}

TEST(StyleCascadeTest, KeywordsOfStandardProperties) {
  TestCascade parent;
  parent.Add("color:red; width:5px");
  parent.Apply();
  const scoped_refptr<const ComputedStyle> parent_style = parent.Style();

  static constexpr struct {
    std::string_view keyword;
    std::string_view color;
    std::string_view width;
  } kCases[] = {
      {"initial", "rgb(0, 0, 0)", "auto"},
      {"inherit", "rgb(255, 0, 0)", "5px"},
      {"unset", "rgb(255, 0, 0)", "auto"},
      {"revert", "rgb(0, 0, 255)", "2px"},
      {"revert-layer", "rgb(0, 128, 0)", "3px"},
      {"revert-rule", "rgb(255, 255, 0)", "4px"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(std::string(test.keyword));
    TestCascade cascade({.parent_style = parent_style.get()});
    cascade.Add("color:blue; width:2px", CascadeOrigin::kUserAgent);
    cascade.Add("color:green; width:3px", {.layer_order = 1});
    cascade.Add("color:yellow; width:4px", {.layer_order = 2});
    cascade.Add(
        base::StrCat({"color:", test.keyword, "; width:", test.keyword}),
        {.layer_order = 2});
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue("color"), test.color);
    EXPECT_EQ(cascade.ComputedValue("width"), test.width);
    EXPECT_EQ(cascade.Style()->HasExplicitInheritance(),
              test.keyword == "inherit");
  }
  EXPECT_TRUE(parent_style->ChildHasExplicitInheritance());
}

TEST(StyleCascadeTest, LayersAreReversedByImportance) {
  TestCascade cascade;
  cascade.Add("width:1px !important; height:1px", {.layer_order = 1});
  cascade.Add("width:2px !important; height:2px", {.layer_order = 2});
  cascade.Add("width:3px !important; height:3px");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "1px");
  EXPECT_EQ(cascade.ComputedValue("height"), "3px");
}

TEST(StyleCascadeTest, RevertOrigin) {
  TestCascade cascade;
  cascade.Add("width:1px; height:1px; display:block",
              CascadeOrigin::kUserAgent);
  cascade.Add("width:2px; height:revert", CascadeOrigin::kUser);
  cascade.Add(
      "width:revert; height:revert; display:revert; margin-left:revert");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("width"), "2px");
  EXPECT_EQ(cascade.ComputedValue("height"), "1px");
  EXPECT_TRUE(cascade.Style()->Display() == EDisplay::kBlock);
  EXPECT_EQ(cascade.ComputedValue("margin-left"), "0px");
}

TEST(StyleCascadeTest, VerticalAlignAndBaselineSource) {
  {
    TestCascade cascade;
    cascade.Add("vertical-align", "top");
    cascade.Add("baseline-source", "first");
    cascade.Apply();
    EXPECT_TRUE(cascade.Style()->VerticalAlign() == EVerticalAlign::kTop);
    EXPECT_TRUE(cascade.Style()->BaselineSource() == EBaselineSource::kFirst);
  }
  {
    // vertical-align sets both.
    TestCascade cascade;
    cascade.Add("baseline-source", "first");
    cascade.Add("vertical-align", "top");
    cascade.Apply();
    EXPECT_TRUE(cascade.Style()->VerticalAlign() == EVerticalAlign::kTop);
    EXPECT_TRUE(cascade.Style()->BaselineSource() == EBaselineSource::kAuto);
  }
}

TEST(StyleCascadeTest, RubyPositionSurrogateCanCascadeAsOriginal) {
  static constexpr struct {
    std::string_view name;
    std::string_view specified;
    RubyPosition expected;
  } kCases[] = {
      {"-webkit-ruby-position", "before", RubyPosition::kOver},
      {"-webkit-ruby-position", "after", RubyPosition::kUnder},
      {"ruby-position", "over", RubyPosition::kOver},
      {"ruby-position", "under", RubyPosition::kUnder},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(std::string(test.specified));
    TestCascade cascade;
    cascade.Add(test.name, test.specified);
    cascade.Apply();
    EXPECT_TRUE(cascade.Style()->GetRubyPosition() == test.expected);
  }
}

TEST(StyleCascadeTest, UnicodeEscapeInCustomProperty) {
  TestCascade cascade;
  cascade.Add("--a", "\"\\65e5\\672c\"");
  cascade.Add("text-overflow", "var(--a)");
  cascade.Apply();

  EXPECT_EQ(cascade.ComputedValue("--a"), "\"\\65e5\\672c\"");
  EXPECT_EQ(cascade.Style()->TextOverflow().StringValue(), u"日本");
}

TEST(StyleCascadeTest, LongestVariable) {
  const std::string longest(CssVariableData::kMaxVariableLength, ':');
  TestCascade cascade;
  cascade.Add("--at-limit", longest);
  cascade.Add("--above-limit", longest + ":");
  cascade.Add("--at-limit-reference", "var(--at-limit)");
  cascade.Add("--above-limit-reference", "var(--above-limit)");
  cascade.Add("--at-limit-fallback", "var(--unknown,var(--at-limit))");
  cascade.Add("--above-limit-fallback", "var(--unknown,var(--above-limit))");
  cascade.Apply();

  // Not EXPECT_EQ(), which would write both out.
  for (const std::string_view name :
       {"--at-limit", "--at-limit-reference", "--at-limit-fallback"}) {
    SCOPED_TRACE(std::string(name));
    EXPECT_TRUE(cascade.ComputedValue(name) == longest);
  }
  for (const std::string_view name :
       {"--above-limit", "--above-limit-reference", "--above-limit-fallback"}) {
    SCOPED_TRACE(std::string(name));
    EXPECT_TRUE(cascade.ComputedValue(name) == kNoValue);
  }
}

TEST(StyleCascadeTest, ColorsOfDarkSchemes) {
  for (const bool prefers_dark : {false, true}) {
    SCOPED_TRACE(prefers_dark ? "dark" : "light");
    TestCascade cascade({.prefers_dark = prefers_dark});
    cascade.Add("color-scheme:light dark");
    cascade.Add("color:initial");
    cascade.Add("background-color:light-dark(red, blue)");
    cascade.Apply();

    EXPECT_EQ(cascade.Style()->DarkColorScheme(), prefers_dark);
    EXPECT_EQ(cascade.ComputedValue("color"),
              prefers_dark ? "rgb(255, 255, 255)" : "rgb(0, 0, 0)");
    EXPECT_EQ(cascade.ComputedValue("background-color"),
              prefers_dark ? "rgb(0, 0, 255)" : "rgb(255, 0, 0)");
  }
  // The only scheme there is, whatever the user prefers.
  TestCascade cascade;
  cascade.Add("color-scheme:dark; color:initial");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("color"), "rgb(255, 255, 255)");
}

TEST(StyleCascadeTest, LengthsThatSnapGoByTheZoom) {
  TestCascade parent;
  parent.Add("line-height:20px; border-top-style:solid");
  parent.Apply();

  TestCascade cascade({.parent_style = parent.Style().get()});
  cascade.Add("zoom:200%; width:10px");
  cascade.Apply();
  EXPECT_EQ(cascade.Style()->Width().Pixels(), 20);
  EXPECT_EQ(cascade.Style()->SpecifiedBorderTopWidth(), 6);
}

// web-platform-tests' css/css-viewport/zoom/
// length-implicit-and-explicit-inheritance.html: a length is the same length
// in a child at another zoom, whether it inherits it or is told to.
TEST(StyleCascadeTest, InheritedLengthsGoByTheZoom) {
  TestCascade parent;
  parent.Add(
      "zoom:400%; width:100px; height:100px; word-spacing:100px; "
      "line-height:20px; vertical-align:10px");
  parent.Apply();

  TestCascade cascade({.parent_style = parent.Style().get()});
  cascade.Add(
      "zoom:200%; width:inherit; height:inherit; word-spacing:unset; "
      "vertical-align:inherit");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("width"), "100px");
  EXPECT_EQ(cascade.ComputedValue("height"), "100px");
  EXPECT_EQ(cascade.ComputedValue("word-spacing"), "100px");
  EXPECT_EQ(cascade.ComputedValue("line-height"), "20px");
  EXPECT_EQ(cascade.ComputedValue("vertical-align"), "10px");
  EXPECT_EQ(cascade.Style()->Width().Pixels(), 800);
  EXPECT_EQ(cascade.Style()->LineHeight().Pixels(), 160);
}

// Without the standardized zoom, an inherited length keeps the parent's size
// on the screen, as in Chrome started with
// --disable-blink-features=StandardizedBrowserZoom or with
// --enable-blink-features=StandardizedBrowserZoomOptOut.
TEST(StyleCascadeTest,
     InheritedLengthsKeepTheirSizeWithoutTheStandardizedZoom) {
  static constexpr struct {
    std::string_view enabled;
    std::string_view disabled;
  } kFeatures[] = {
      {.disabled = "StandardizedBrowserZoom"},
      {.enabled = "StandardizedBrowserZoomOptOut"},
  };
  for (const auto& features : kFeatures) {
    SCOPED_TRACE(base::StrCat({features.enabled, " | ", features.disabled}));
    TestCascade parent({.enabled_features = features.enabled,
                        .disabled_features = features.disabled});
    parent.Add("zoom:400%; width:100px; line-height:20px; vertical-align:10px");
    parent.Apply();

    TestCascade cascade({.parent_style = parent.Style().get(),
                         .enabled_features = features.enabled,
                         .disabled_features = features.disabled});
    cascade.Add("zoom:200%; width:inherit; vertical-align:inherit");
    cascade.Apply();
    EXPECT_EQ(cascade.Style()->Width().Pixels(), 400);
    EXPECT_EQ(cascade.Style()->LineHeight().Pixels(), 80);
    EXPECT_EQ(cascade.ComputedValue("width"), "50px");
    EXPECT_EQ(cascade.ComputedValue("line-height"), "10px");
    EXPECT_EQ(cascade.ComputedValue("vertical-align"), "5px");
  }
}

// The inherits that Blink writes by hand for the widths of gap rules and the
// tracks of a grid apply the parent's value again at another zoom as the others
// do, and only under the standardized zoom.
TEST(StyleCascadeTest, HandWrittenInheritsApplyTheParentsValueAtTheZoom) {
  static constexpr struct {
    std::string_view enabled;
    std::string_view disabled;
    std::string_view length;
  } kCases[] = {
      {.length = "10px"},
      {.disabled = "StandardizedBrowserZoom", .length = "5px"},
      {.enabled = "StandardizedBrowserZoomOptOut", .length = "5px"},
  };
  static constexpr std::string_view kProperties[] = {
      "column-rule-width", "row-rule-width", "grid-template-columns",
      "grid-template-rows"};
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(base::StrCat({test_case.enabled, " | ", test_case.disabled}));
    TestCascade parent({.enabled_features = test_case.enabled,
                        .disabled_features = test_case.disabled});
    parent.Add(
        "zoom:400%; column-rule-width:10px; row-rule-width:10px;"
        "grid-template-columns:10px; grid-template-rows:10px");
    parent.Apply();

    TestCascade cascade({.parent_style = parent.Style().get(),
                         .enabled_features = test_case.enabled,
                         .disabled_features = test_case.disabled});
    cascade.Add(
        "zoom:200%; column-rule-width:inherit; row-rule-width:inherit;"
        "grid-template-columns:inherit; grid-template-rows:inherit");
    cascade.Apply();
    for (std::string_view property : kProperties) {
      EXPECT_EQ(cascade.ComputedValue(property), test_case.length) << property;
    }
  }
}

// The initial values of the timelines' lists apply again at another zoom as the
// lists that Blink's InitialValue() gives.
TEST(StyleCascadeTest, InitialTimelineListsApplyAgainAtTheZoom) {
  TestCascade parent;
  parent.Apply();

  TestCascade cascade({.parent_style = parent.Style().get()});
  cascade.Add(
      "zoom:200%; view-timeline-inset:inherit; view-timeline-axis:inherit");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("view-timeline-inset"), "auto");
  EXPECT_EQ(cascade.ComputedValue("view-timeline-axis"), "block");
}

// Where no zoom check applies the parent's value again, the lengths of
// timelines and ranges are the parent's zoomed ones, which the element's zoom
// unzooms, as Blink copies them.
TEST(StyleCascadeTest, InheritedTimelinesKeepTheParentsZoomedLengths) {
  static constexpr struct {
    std::string_view disabled;
    std::string_view timeline;
    std::string_view range;
  } kCases[] = {
      {.timeline = "view(10px)", .range = "cover 10px"},
      {.disabled = "StandardizedBrowserZoom",
       .timeline = "view(5px)",
       .range = "cover 5px"},
  };
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(test_case.disabled);
    TestCascade parent({.disabled_features = test_case.disabled});
    parent.Add(
        "animation-timeline:view(10px); animation-range-start:cover 10px;"
        "timeline-trigger-source:view(10px)");
    parent.Apply();

    TestCascade cascade({.parent_style = parent.Style().get(),
                         .disabled_features = test_case.disabled});
    cascade.Add(
        "zoom:200%; animation-timeline:inherit; animation-range-start:inherit;"
        "timeline-trigger-source:inherit");
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue("animation-timeline"), test_case.timeline);
    EXPECT_EQ(cascade.ComputedValue("animation-range-start"), test_case.range);
    // The zoom does not affect it, so no zoom check applies it again.
    EXPECT_EQ(cascade.ComputedValue("timeline-trigger-source"), "view(5px)");
  }
}

// A group of scroll markers has no mode where its modes are off, as Chrome
// gives it.
TEST(StyleCascadeTest, ScrollMarkerGroupsHaveModesWithTheirFeature) {
  for (const bool enabled : {true, false}) {
    SCOPED_TRACE(enabled ? "modes on" : "modes off");
    TestCascade cascade(
        {.disabled_features = enabled ? "" : "CSSScrollMarkerGroupModes"});
    cascade.Add("scroll-marker-group:after");
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue("scroll-marker-group"),
              enabled ? "after links" : "after");
  }
}

// A cascade parses its declarations with its own features.
TEST(StyleCascadeTest, ParsesWithItsFeatures) {
  TestCascade cascade({.disabled_features = "CSSHexAlphaColor"});
  cascade.Add("color:#abc; background-color:#abcd");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("color"), "rgb(170, 187, 204)");
  EXPECT_EQ(cascade.ComputedValue("background-color"), "rgba(0, 0, 0, 0)");
}

TEST(StyleCascadeTest, InheritedLengthsKeepTheirZoomWithoutAChange) {
  TestCascade parent;
  parent.Add("zoom:200%; width:100px; line-height:20px");
  parent.Apply();

  TestCascade cascade({.parent_style = parent.Style().get()});
  cascade.Add("width:inherit");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("width"), "100px");
  EXPECT_EQ(cascade.ComputedValue("line-height"), "20px");
  EXPECT_EQ(cascade.Style()->Width().Pixels(), 200);
  EXPECT_EQ(cascade.Style()->LineHeight().Pixels(), 40);
}

// web-platform-tests' css/css-viewport/zoom/explicit-inherit/
// all-length-properties.html: each longhand whose value has a length in pixels
// keeps it when a child at another zoom inherits it.
TEST(StyleCascadeTest, EveryLengthInheritsTheSameAtAnotherZoom) {
  static constexpr std::string_view kCandidates[] = {
      "10px",
      "10px 20px",
      "10px 20px 30px",
      "10px 20px 30px 40px",
      "10px / 20px",
      "10px 20px / 30px 40px",
      "10px auto",
      "auto 10px",
      "10px normal",
      "normal 10px",
      "10px solid black",
      "solid 10px black",
      "translate(10px, 20px)",
      "translateX(10px)",
      "perspective(10px)",
      "blur(10px)",
      "drop-shadow(10px 20px 30px black)",
      "10px 20px 30px black",
      "inset 10px 20px 30px black",
      "inset(10px)",
      "circle(10px at 20px 30px)",
      "ellipse(10px 20px at 30px 40px)",
      "rect(10px 20px 30px 40px)",
      "xywh(10px 20px 30px 40px)",
      "polygon(10px 20px, 30px 40px, 50px 60px)",
      "linear-gradient(black 10px, white 20px)",
      "radial-gradient(circle 10px at 20px 30px, black, white)",
      "below 10px",
  };
  const bindings::RuntimeFeatureSet features =
      bindings::RuntimeFeatureSet::Stable();
  int checked = 0;
  for (int number = kFirstCssPropertyId; number <= kLastCssPropertyId;
       ++number) {
    const CssPropertyId id = static_cast<CssPropertyId>(number);
    if (id == CssPropertyId::kZoom || !IsInAllExpansion(id, features) ||
        CssProperty::Get(id).Has(CssProperty::kVisited)) {
      continue;
    }
    const std::string name = base::UTF16ToUTF8(CssPropertyName(id).ToString());
    for (const std::string_view candidate : kCandidates) {
      const std::string declaration = base::StrCat({name, ":", candidate});
      if (ParseTestDeclarations(base::UTF8ToUTF16(declaration))->empty()) {
        continue;
      }
      TestCascade parent;
      parent.Add(declaration);
      parent.Apply();
      const std::string parent_value = parent.ComputedValue(name);
      if (parent_value.find("px") == std::string::npos) {
        continue;
      }
      // As the test, only what a child at the same zoom inherits as it is.
      TestCascade same({.parent_style = parent.Style().get()});
      same.Add(name, "inherit");
      same.Apply();
      if (same.ComputedValue(name) != parent_value) {
        continue;
      }
      TestCascade zoomed({.parent_style = parent.Style().get()});
      zoomed.Add(base::StrCat({"zoom:3; ", name, ":inherit"}));
      zoomed.Apply();
      EXPECT_EQ(zoomed.ComputedValue(name), parent_value) << declaration;
      ++checked;
      break;
    }
  }
  EXPECT_TRUE(checked > 60) << checked;
}

}  // namespace mitto
