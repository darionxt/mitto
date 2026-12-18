// Copyright 2024 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how shapes and the path data in them are parsed, which are
// Blink's of CSSBasicShapeValues and svg_path_parser. Path data with an error
// has no text here, where Blink keeps the commands before the error and then
// drops them.
//
// Upstream: third_party/blink/renderer/core/css/css_basic_shape_values_test.cc
// Upstream: third_party/blink/renderer/core/svg/svg_path_parser_test.cc

#include "mitto/css/css_shape_parsing.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/svg_path.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> ClipPath(
    std::u16string_view text,
    const CssParserContext& context = *MakeTestParserContext()) {
  return ParseTestValue(CssPropertyId::kClipPath, text, context);
}

TEST(CssBasicShapeValuesTest, PolygonEquals) {
  const scoped_refptr<const CssValue> default_wind_rule =
      ClipPath(u"polygon(0% 0%, 100% 0%, 50% 50%)");
  const scoped_refptr<const CssValue> evenodd =
      ClipPath(u"polygon(evenodd, 0% 0%, 100% 0%, 50% 50%)");
  const scoped_refptr<const CssValue> nonzero =
      ClipPath(u"polygon(nonzero, 0% 0%, 100% 0%, 50% 50%)");
  ASSERT_TRUE(default_wind_rule);
  ASSERT_TRUE(evenodd);
  ASSERT_TRUE(nonzero);
  EXPECT_TRUE(*default_wind_rule == *nonzero);
  EXPECT_FALSE(*default_wind_rule == *evenodd);
  EXPECT_FALSE(*nonzero == *evenodd);
}

TEST(CssBasicShapeValuesTest, PolygonRoundParsingIsFlagged) {
  EXPECT_FALSE(ClipPath(u"polygon(round 10px, 0% 0%, 100% 0%, 50% 50%)",
                        *MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                                               "CSSPolygonRounding")));
  const scoped_refptr<const CssValue> value =
      ClipPath(u"polygon(evenodd round 10px, 0% 0%, 100% 0%, 50% 50%)");
  ASSERT_TRUE(value);
  EXPECT_EQ(u"polygon(evenodd round 10px, 0% 0%, 100% 0%, 50% 50%)",
            value->CssText());
}

TEST(CssBasicShapeValuesTest, PolygonRoundAffectsEquality) {
  const scoped_refptr<const CssValue> rounded =
      ClipPath(u"polygon(round 10px, 0% 0%, 100% 0%, 50% 50%)");
  const scoped_refptr<const CssValue> sharp =
      ClipPath(u"polygon(0% 0%, 100% 0%, 50% 50%)");
  ASSERT_TRUE(rounded);
  ASSERT_TRUE(sharp);
  EXPECT_FALSE(*rounded == *sharp);
}

std::u16string PathText(std::u16string_view data) {
  const std::optional<SvgPath> path = ParseSvgPath(data);
  return path ? SvgPathText(*path) : u"none";
}

TEST(CssShapeParsingTest, ShapeOutsideWithoutItsFeatures) {
  const scoped_refptr<const CssParserContext> no_paths = MakeTestParserContext(
      CssParserMode::kHtmlStandardMode, "CSSShapeOutsidePathAndShapeSupport");
  const scoped_refptr<const CssParserContext> no_rects = MakeTestParserContext(
      CssParserMode::kHtmlStandardMode, "CSSShapeOutsideRectAndXywhSupport");
  for (std::u16string_view path :
       {u"path('M0 0')", u"shape(from 0 0, close)"}) {
    SCOPED_TRACE(path);
    EXPECT_FALSE(ParseTestValue(CssPropertyId::kShapeOutside, path, *no_paths));
    EXPECT_TRUE(ParseTestValue(CssPropertyId::kShapeOutside, path, *no_rects));
    EXPECT_TRUE(ParseTestValue(CssPropertyId::kClipPath, path, *no_paths));
  }
  for (std::u16string_view rect :
       {u"rect(1px 2px 3px 4px)", u"xywh(0 0 1px 1px)"}) {
    SCOPED_TRACE(rect);
    EXPECT_TRUE(ParseTestValue(CssPropertyId::kShapeOutside, rect, *no_paths));
    EXPECT_FALSE(ParseTestValue(CssPropertyId::kShapeOutside, rect, *no_rects));
    EXPECT_TRUE(ParseTestValue(CssPropertyId::kClipPath, rect, *no_rects));
  }
}

TEST(SvgPathParserTest, Absolute) {
  const std::optional<SvgPath> path = ParseSvgPath(
      u"m1 2h3v4l1 1zm1 1c1 1 2 2 3 3s1 1 2 2q1 1 2 2t1 1a5 6 7 1 0 1 1L1 2");
  ASSERT_TRUE(path);
  EXPECT_EQ(SvgPathText(AbsoluteSvgPath(*path)),
            u"M 1 2 H 4 V 6 L 5 7 Z M 2 3 C 3 4 4 5 5 6 S 6 7 7 8 Q 8 9 9 10 "
            u"T 10 11 A 5 6 7 1 0 11 12 L 1 2");
}

TEST(SvgPathParserTest, Valid) {
  const struct {
    std::u16string_view data;
    std::u16string_view expected;
  } kTestCases[] = {
      {u"M1,2", u"M 1 2"},
      {u"m1,2", u"m 1 2"},
      {u"M100,200 m3,4", u"M 100 200 m 3 4"},
      {u"M100,200 L3,4", u"M 100 200 L 3 4"},
      {u"M100,200 l3,4", u"M 100 200 l 3 4"},
      {u"M100,200 H3", u"M 100 200 H 3"},
      {u"M100,200 h3", u"M 100 200 h 3"},
      {u"M100,200 V3", u"M 100 200 V 3"},
      {u"M100,200 v3", u"M 100 200 v 3"},
      {u"M100,200 Z", u"M 100 200 Z"},
      {u"M100,200 z", u"M 100 200 Z"},
      {u"M100,200 C3,4,5,6,7,8", u"M 100 200 C 3 4 5 6 7 8"},
      {u"M100,200 c3,4,5,6,7,8", u"M 100 200 c 3 4 5 6 7 8"},
      {u"M100,200 S3,4,5,6", u"M 100 200 S 3 4 5 6"},
      {u"M100,200 s3,4,5,6", u"M 100 200 s 3 4 5 6"},
      {u"M100,200 Q3,4,5,6", u"M 100 200 Q 3 4 5 6"},
      {u"M100,200 q3,4,5,6", u"M 100 200 q 3 4 5 6"},
      {u"M100,200 T3,4", u"M 100 200 T 3 4"},
      {u"M100,200 t3,4", u"M 100 200 t 3 4"},
      {u"M100,200 A3,4,5,0,0,6,7", u"M 100 200 A 3 4 5 0 0 6 7"},
      {u"M100,200 A3,4,5,1,0,6,7", u"M 100 200 A 3 4 5 1 0 6 7"},
      {u"M100,200 A3,4,5,0,1,6,7", u"M 100 200 A 3 4 5 0 1 6 7"},
      {u"M100,200 A3,4,5,1,1,6,7", u"M 100 200 A 3 4 5 1 1 6 7"},
      {u"M100,200 a3,4,5,0,0,6,7", u"M 100 200 a 3 4 5 0 0 6 7"},
      {u"M100,200 a3,4,5,0,1,6,7", u"M 100 200 a 3 4 5 0 1 6 7"},
      {u"M100,200 a3,4,5,1,0,6,7", u"M 100 200 a 3 4 5 1 0 6 7"},
      {u"M100,200 a3,4,5,1,1,6,7", u"M 100 200 a 3 4 5 1 1 6 7"},
      {u"M100,200 a3,4,5,006,7", u"M 100 200 a 3 4 5 0 0 6 7"},
      {u"M100,200 a3,4,5,016,7", u"M 100 200 a 3 4 5 0 1 6 7"},
      {u"M100,200 a3,4,5,106,7", u"M 100 200 a 3 4 5 1 0 6 7"},
      {u"M100,200 a3,4,5,116,7", u"M 100 200 a 3 4 5 1 1 6 7"},
      {u"M100,200 a0,4,5,0,0,10,0 a4,0,5,0,0,0,10 a0,0,5,0,0,-10,0 z",
       u"M 100 200 a 0 4 5 0 0 10 0 a 4 0 5 0 0 0 10 a 0 0 5 0 0 -10 0 Z"},
      {u"M1,2,3,4", u"M 1 2 L 3 4"},
      {u"m100,200,3,4", u"m 100 200 l 3 4"},
      {u"M 100-200", u"M 100 -200"},
      {u"M 0.6.5", u"M 0.6 0.5"},
      {u" M1,2", u"M 1 2"},
      {u"  M1,2", u"M 1 2"},
      {u"\tM1,2", u"M 1 2"},
      {u"\nM1,2", u"M 1 2"},
      {u"\rM1,2", u"M 1 2"},
      {u"M1,2 ", u"M 1 2"},
      {u"M1,2\t", u"M 1 2"},
      {u"M1,2\n", u"M 1 2"},
      {u"M1,2\r", u"M 1 2"},
      {u"", u""},
      {u" ", u""},
      {u"M.1 .2 L.3 .4 .5 .6", u"M 0.1 0.2 L 0.3 0.4 L 0.5 0.6"},
      {u"M1,1h2,3", u"M 1 1 h 2 h 3"},
      {u"M1,1H2,3", u"M 1 1 H 2 H 3"},
      {u"M1,1v2,3", u"M 1 1 v 2 v 3"},
      {u"M1,1V2,3", u"M 1 1 V 2 V 3"},
      {u"M1,1c2,3 4,5 6,7 8,9 10,11 12,13",
       u"M 1 1 c 2 3 4 5 6 7 c 8 9 10 11 12 13"},
      {u"M1,1C2,3 4,5 6,7 8,9 10,11 12,13",
       u"M 1 1 C 2 3 4 5 6 7 C 8 9 10 11 12 13"},
      {u"M1,1s2,3 4,5 6,7 8,9", u"M 1 1 s 2 3 4 5 s 6 7 8 9"},
      {u"M1,1S2,3 4,5 6,7 8,9", u"M 1 1 S 2 3 4 5 S 6 7 8 9"},
      {u"M1,1q2,3 4,5 6,7 8,9", u"M 1 1 q 2 3 4 5 q 6 7 8 9"},
      {u"M1,1Q2,3 4,5 6,7 8,9", u"M 1 1 Q 2 3 4 5 Q 6 7 8 9"},
      {u"M1,1t2,3 4,5", u"M 1 1 t 2 3 t 4 5"},
      {u"M1,1T2,3 4,5", u"M 1 1 T 2 3 T 4 5"},
      {u"M1,1a2,3,4,0,0,5,6 7,8,9,0,0,10,11",
       u"M 1 1 a 2 3 4 0 0 5 6 a 7 8 9 0 0 10 11"},
      {u"M1,1A2,3,4,0,0,5,6 7,8,9,0,0,10,11",
       u"M 1 1 A 2 3 4 0 0 5 6 A 7 8 9 0 0 10 11"},
      {u"M1e2,10e1", u"M 100 100"},
      {u"M100e0,100", u"M 100 100"},
      {u"M1e+2,1000e-1", u"M 100 100"},
      {u"M1e2.5", u"M 100 0.5"},
      {u"M0.00000001e10 100", u"M 100 100"},
      {u"M1e-46,50 h1e38", u"M 0 50 h 1.00000e+38"},
      {u"M0,50 h1e-123456789123456789123", u"M 0 50 h 0"},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.data);
    EXPECT_EQ(test.expected, PathText(test.data));
  }
}

TEST(SvgPathParserTest, Malformed) {
  for (const std::u16string_view data : {u"M100,200 a3,4,5,2,1,6,7",
                                         u"M100,200 a3,4,5,1,2,6,7",
                                         u"\vM1,2",
                                         u"xM1,2",
                                         u"M1,2\v",
                                         u"M1,2x",
                                         u"M1,2 L40,0#90",
                                         u"x",
                                         u"L1,2",
                                         u"M",
                                         u"M1,1Z0",
                                         u"M1,1z0",
                                         u"M1,1c2,3 4,5 6,7 8",
                                         u"M1,1C2,3 4,5 6,7 8",
                                         u"M1,1s2,3 4,5 6",
                                         u"M1,1S2,3 4,5 6",
                                         u"M1,1q2,3 4,5 6",
                                         u"M1,1Q2,3 4,5 6",
                                         u"M1,1t2,3 4",
                                         u"M1,1T2,3 4",
                                         u"M1,1a2,3,4,0,0,5,6 7",
                                         u"M1,1A2,3,4,0,0,5,6 7",
                                         u"M0,50 h1e39",
                                         u"M0,50 h1e123456789123456789123",
                                         u"M0,50 h1e-.5",
                                         u"M0,50 h1e+.5"}) {
    SCOPED_TRACE(data);
    EXPECT_EQ(u"none", PathText(data));
  }
}

}  // namespace

}  // namespace mitto
