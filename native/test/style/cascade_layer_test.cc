// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/cascade_layer_test.cc

#include "mitto/style/cascade_layer.h"

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/style/rule_set.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(CascadeLayerTest, Basic) {
  CascadeLayer root;
  root.GetOrAddSubLayer({u"one"}).GetOrAddSubLayer({u"two"});
  root.GetOrAddSubLayer({u"three", u"four"});
  root.GetOrAddSubLayer({u""});
  root.GetOrAddSubLayer({u"five"});

  EXPECT_EQ(root.ToStringForTesting(),
            "one,one.two,three,three.four,(anonymous),five");
}

TEST(CascadeLayerTest, RepeatedGetOrAdd) {
  CascadeLayer root;
  root.GetOrAddSubLayer({u"one", u"two"});
  root.GetOrAddSubLayer({u"three"});
  root.GetOrAddSubLayer({u"one"}).GetOrAddSubLayer({u"two"});
  root.GetOrAddSubLayer({u"three"});

  EXPECT_EQ(root.ToStringForTesting(), "one,one.two,three");
}

// Each anonymous layer is another.
TEST(CascadeLayerTest, RepeatedGetOrAddAnonymous) {
  CascadeLayer root;
  root.GetOrAddSubLayer({u""});
  root.GetOrAddSubLayer({u""});

  CascadeLayer& one = root.GetOrAddSubLayer({u"one"});
  root.GetOrAddSubLayer({u"one", u""});
  one.GetOrAddSubLayer({u""}).GetOrAddSubLayer({u"two"});
  root.GetOrAddSubLayer({u"one", u"", u"two"});

  EXPECT_EQ(root.ToStringForTesting(),
            "(anonymous),(anonymous),one,one.(anonymous),one.(anonymous),"
            "one.(anonymous).two,one.(anonymous),one.(anonymous).two");
}

TEST(CascadeLayerTest, LayerOrderNotInsertionOrder) {
  CascadeLayer root;
  root.GetOrAddSubLayer({u"one"});
  root.GetOrAddSubLayer({u"two"});
  root.GetOrAddSubLayer({u"one", u"three"});

  EXPECT_EQ(root.ToStringForTesting(), "one,one.three,two");
}

// A sheet after another that has named some of its layers.
TEST(CascadeLayerMapTest, SheetsTogether) {
  const auto make_rule_set = [](const char16_t* text) {
    MediaValues values;
    const std::unique_ptr<StyleSheetRules> sheet =
        ParseStyleSheet(text, MakeTestParserContext());
    return base::MakeRefCounted<RuleSet>(StyleSheetWithImports(sheet.get()),
                                         MediaQueryEvaluator(values));
  };
  const auto first = make_rule_set(
      u"@layer a, b; @layer b { #b { } } @layer { #anonymous { } }");
  const auto without = make_rule_set(u"#c { }");
  const auto second = make_rule_set(
      u"@layer c { #c { } } @layer a { #a { } @layer d { #d { } } } "
      u"@layer { #anonymous { } } #none { }");
  const RuleSet* const rule_sets[] = {first.get(), without.get(), second.get()};
  const CascadeLayerMap map(rule_sets);

  EXPECT_EQ(map.Root().ToStringForTesting(),
            "a,a.d,b,(anonymous),c,(anonymous)");
  const auto order = [&map](const RuleSet& rule_set, const char16_t* id) {
    return map.LayerOrder(rule_set.IdRules(id).front().Layer());
  };
  EXPECT_EQ(order(*second, u"d"), 0);
  EXPECT_EQ(order(*second, u"a"), 1);
  EXPECT_EQ(order(*first, u"b"), 2);
  EXPECT_EQ(order(*first, u"anonymous"), 3);
  EXPECT_EQ(order(*second, u"c"), 4);
  EXPECT_EQ(order(*second, u"anonymous"), 5);
  EXPECT_EQ(order(*second, u"none"), CascadeLayerMap::kImplicitOuterLayerOrder);
  EXPECT_EQ(order(*without, u"c"), CascadeLayerMap::kImplicitOuterLayerOrder);
  EXPECT_EQ(map.LayerOrder(second->CascadeLayers()),
            CascadeLayerMap::kImplicitOuterLayerOrder);
}

}  // namespace mitto
