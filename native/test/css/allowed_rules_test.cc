// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's AllowedRulesTest, with the constructors that native/css has.
//
// Upstream: third_party/blink/renderer/core/css/parser/allowed_rules_test.cc

#include "mitto/css/allowed_rules.h"

#include "mitto/css/css_at_rule_id.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(AllowedRulesTest, QualifiedRule) {
  const AllowedRules allowed(CssQualifiedRuleType::kStyle);

  EXPECT_TRUE(allowed.Has(CssQualifiedRuleType::kStyle));
  EXPECT_FALSE(allowed.Has(CssQualifiedRuleType::kKeyframe));
  EXPECT_FALSE(allowed.Has(CssAtRuleId::kMedia));
}

TEST(AllowedRulesTest, QualifiedRuleMultiple) {
  const AllowedRules allowed = AllowedRules(CssQualifiedRuleType::kStyle) |
                               AllowedRules(CssQualifiedRuleType::kKeyframe);

  EXPECT_TRUE(allowed.Has(CssQualifiedRuleType::kStyle));
  EXPECT_TRUE(allowed.Has(CssQualifiedRuleType::kKeyframe));
  EXPECT_FALSE(allowed.Has(CssAtRuleId::kMedia));
}

TEST(AllowedRulesTest, AtRuleIdMultiple) {
  AllowedRules allowed = {CssAtRuleId::kMedia, CssAtRuleId::kSupports};

  EXPECT_TRUE(allowed.Has(CssAtRuleId::kMedia));
  EXPECT_TRUE(allowed.Has(CssAtRuleId::kSupports));
  EXPECT_FALSE(allowed.Has(CssQualifiedRuleType::kStyle));
  EXPECT_FALSE(allowed.Has(CssQualifiedRuleType::kKeyframe));
  EXPECT_FALSE(allowed.Has(CssAtRuleId::kContainer));

  allowed.Remove(CssAtRuleId::kMedia);
  EXPECT_FALSE(allowed.Has(CssAtRuleId::kMedia));
  EXPECT_TRUE(allowed.Has(CssAtRuleId::kSupports));
}

TEST(AllowedRulesTest, Mixed) {
  AllowedRules allowed =
      AllowedRules(CssQualifiedRuleType::kStyle) |
      AllowedRules{CssAtRuleId::kMedia, CssAtRuleId::kSupports};

  EXPECT_TRUE(allowed.Has(CssQualifiedRuleType::kStyle));
  EXPECT_FALSE(allowed.Has(CssQualifiedRuleType::kKeyframe));
  EXPECT_TRUE(allowed.Has(CssAtRuleId::kMedia));
  EXPECT_TRUE(allowed.Has(CssAtRuleId::kSupports));
  EXPECT_FALSE(allowed.Has(CssAtRuleId::kContainer));

  allowed.Remove(CssAtRuleId::kMedia);
  EXPECT_TRUE(allowed.Has(CssQualifiedRuleType::kStyle));
  EXPECT_FALSE(allowed.Has(CssAtRuleId::kMedia));
  EXPECT_TRUE(allowed.Has(CssAtRuleId::kSupports));
}

}  // namespace

}  // namespace mitto
