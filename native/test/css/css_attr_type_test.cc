// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the types of attr(), which are Blink's. Left out: what a type
// makes of an attribute's value, which a style resolves.
//
// Upstream: third_party/blink/renderer/core/css/css_attr_type_test.cc

#include "mitto/css/css_attr_type.h"

#include <optional>
#include <string_view>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::optional<CssAttrType> Consume(CssTokenStream& stream) {
  return CssAttrType::Consume(stream, bindings::RuntimeFeatureSet::Stable());
}

TEST(CssAttrTypeTest, ConsumeRawStringType) {
  CssTokenStream stream(u"raw-string");
  const std::optional<CssAttrType> type = Consume(stream);
  ASSERT_TRUE(type.has_value());
  EXPECT_TRUE(type->IsString());
  EXPECT_TRUE(stream.AtEnd());
}

TEST(CssAttrTypeTest, ConsumeUnits) {
  for (std::u16string_view unit :
       {u"number", u"em", u"ex", u"cap", u"ch", u"ic", u"rem", u"lh", u"rlh",
        u"vw", u"vh", u"vi", u"vb", u"vmin", u"vmax", u"deg", u"grad", u"rad",
        u"turn", u"ms", u"hz", u"khz",
        // No unit, which Blink consumes as well.
        u"unknown"}) {
    SCOPED_TRACE(unit);
    CssTokenStream stream(unit);
    const std::optional<CssAttrType> type = Consume(stream);
    ASSERT_TRUE(type.has_value());
    ASSERT_TRUE(type->dimension_unit().has_value());
    EXPECT_EQ(unit == u"unknown", *type->dimension_unit() == CssUnit::kUnknown);
    EXPECT_EQ(unit == u"number", *type->dimension_unit() == CssUnit::kNumber);
    EXPECT_TRUE(stream.AtEnd());
  }
}

TEST(CssAttrTypeTest, ConsumeValidSyntaxType) {
  for (std::u16string_view text :
       {u"type(<color>)", u"type(<length> | <percentage>)", u"type(<angle>#)",
        u"type(<color>+ | <image>#)", u"type(<color> )", u"type( <color>)",
        u"type( <color> )", u"type(<length>)   "}) {
    SCOPED_TRACE(text);
    CssTokenStream stream(text);
    const std::optional<CssAttrType> type = Consume(stream);
    ASSERT_TRUE(type.has_value());
    EXPECT_TRUE(type->syntax().has_value());
    EXPECT_TRUE(stream.AtEnd());
  }
}

TEST(CssAttrTypeTest, ConsumeInvalidType) {
  for (std::u16string_view text :
       {u"invalid()", u"type(<number >)", u"type(< angle>)",
        u"type(<length> +)", u"type(<color> !)", u"type(!<color>)"}) {
    SCOPED_TRACE(text);
    CssTokenStream stream(text);
    EXPECT_FALSE(Consume(stream).has_value());
    EXPECT_EQ(stream.Offset(), 0u);
  }
}

}  // namespace

}  // namespace mitto
