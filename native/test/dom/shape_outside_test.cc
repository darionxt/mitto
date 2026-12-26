// How much of a line a float with a shape leaves free, which is where Chrome
// 157 puts the lines of the same page.

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/exclusions/exclusion_space.h"
#include "mitto/layout/exclusions/layout_opportunity.h"
#include "mitto/layout/exclusions/line_layout_opportunity.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_result.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr std::u16string_view kFloat =
    u"float: left; width: 100px; height: 100px; ";
constexpr std::u16string_view kSmallFloat =
    u"float: left; width: 70px; height: 60px; ";
#define BOX_EDGES                                             \
  u"width: 70px; height: 60px; margin: 10px 12px 14px 16px; " \
  u"border: 4px solid; border-width: 4px 6px 8px 10px; "      \
  u"padding: 3px 5px 7px 9px; "
constexpr std::u16string_view kBox = u"float: left; " BOX_EDGES;
constexpr std::u16string_view kRightBox = u"float: right; " BOX_EDGES;
constexpr std::u16string_view kInlineStartBox =
    u"float: inline-start; " BOX_EDGES;
#undef BOX_EDGES

// Where lines of 10px begin beside the floats of `content`, one below the other
// from the top of a container of 400px by 400px, and where they end if a float
// is there.
std::string Lines(std::u16string_view container_style,
                  std::u16string_view content) {
  // `root` gives the floats on to its container only if it takes part in the
  // formatting context of that one, which has the same writing mode.
  const BoxedDocument document(base::StrCat(
      {u"<!DOCTYPE html><body style='margin: 0'><div style='width: 400px; "
       u"height: 400px; ",
       container_style, u"'><div id=root style='width: 400px; height: 400px'>",
       content, u"</div></div>"}));
  EXPECT_EQ(document.Place(u"root"), "400x400@0,0");

  const auto& box = *To<LayoutBox>(document.ById(u"root").GetLayoutObject());
  const ExclusionSpace& exclusion_space =
      box.GetSingleCachedLayoutResult()->GetExclusionSpace();
  constexpr LayoutUnit kInlineSize(400);
  constexpr LayoutUnit kLineHeight(10);
  const WritingDirectionMode writing_direction =
      box.Style().GetWritingDirection();
  ConstraintSpaceBuilder builder(writing_direction.GetWritingMode(),
                                 writing_direction, /*is_new_fc=*/false);
  builder.SetAvailableSize({kInlineSize, kIndefiniteSize});
  const ConstraintSpace space = builder.ToConstraintSpace();

  std::vector<std::string> lines;
  for (int i = 0; i < 14; ++i) {
    const LineLayoutOpportunity line =
        exclusion_space
            .FindLayoutOpportunity({LayoutUnit(), kLineHeight * i}, kInlineSize,
                                   writing_direction.Direction())
            .ComputeLineLayoutOpportunity(space, kLineHeight, LayoutUnit());
    std::string text = base::NumberToString(line.line_left_offset.ToDouble());
    if (line.line_right_offset != kInlineSize) {
      text += "-" + base::NumberToString(line.line_right_offset.ToDouble());
    }
    lines.push_back(std::move(text));
  }
  return base::JoinString(lines, " ");
}

struct Case {
  std::u16string_view style;
  std::string_view lines;
};

// One float at a time, whose style `float_style` begins.
void ExpectLines(std::u16string_view container_style,
                 std::u16string_view float_style,
                 std::initializer_list<Case> cases) {
  for (const Case& each : cases) {
    const std::string name = base::UTF16ToUTF8(each.style) + ": ";
    EXPECT_EQ(name + Lines(container_style,
                           base::StrCat({u"<div style='", float_style,
                                         each.style, u"'></div>"})),
              base::StrCat({name, each.lines}));
  }
}

TEST(ShapeOutsideTest, BasicShapes) {
  ExpectLines(
      u"", kFloat,
      {
          {u"shape-outside: circle()",
           "80 90 95.8125 98.984375 100 100 98.984375 95.8125 90 80 0 0 0 0"},
          {u"shape-outside: circle(50%)",
           "80 90 95.8125 98.984375 100 100 98.984375 95.8125 90 80 0 0 0 0"},
          {u"shape-outside: circle(40px at 30px 60px)",
           "0 0 56.453125 64.640625 68.71875 70 70 68.71875 64.640625 "
           "56.453125 0 0 0 0"},
          {u"shape-outside: circle(closest-corner at 20px 30px)",
           "100 100 100 100 100 100 100 100 100 100 0 0 0 0"},
          {u"shape-outside: circle(farthest-side at 30% 40%)",
           "93.234375 97.078125 99.28125 100 100 99.28125 97.078125 93.234375 "
           "87.4375 78.984375 0 0 0 0"},
          {u"shape-outside: circle(farthest-corner at 40px 50px)",
           "100 100 100 100 100 100 100 100 100 100 0 0 0 0"},
          {u"shape-outside: circle(200px)",
           "100 100 100 100 100 100 100 100 100 100 0 0 0 0"},
          {u"shape-outside: circle(calc(50% - 10px) at right 20px bottom 30px)",
           "0 0 0 100 100 100 100 100 100 100 0 0 0 0"},
          {u"shape-outside: circle(0px at 50px 50px)",
           "0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
          {u"shape-outside: ellipse()",
           "80 90 95.8125 98.984375 100 100 98.984375 95.8125 90 80 0 0 0 0"},
          {u"shape-outside: ellipse(40px 20px at 50px 50px)",
           "0 0 0 84.640625 90 90 84.640625 0 0 0 0 0 0 0"},
          {u"shape-outside: ellipse(closest-side farthest-side at 30px 40px)",
           "55.96875 58.28125 59.578125 60 60 59.578125 58.28125 55.96875 "
           "52.359375 46.578125 0 0 0 0"},
          {u"shape-outside: ellipse(farthest-corner 30%)",
           "100 100 100 100 100 100 100 100 100 100 0 0 0 0"},
          {u"shape-outside: inset(10px 20px 30px 40px)",
           "0 80 80 80 80 80 80 0 0 0 0 0 0 0"},
          {u"shape-outside: inset(10px round 30px)",
           "0 82.359375 88.28125 90 90 90 90 88.28125 82.359375 0 0 0 0 0"},
          {u"shape-outside: inset(5px round 40px / 20px)",
           "81.453125 93.71875 95 95 95 95 95 95 93.71875 81.453125 0 0 0 0"},
          {u"shape-outside: inset(30% 10% 5% 20% round 10px 20px 30px 40px)",
           "0 0 0 87.3125 90 90 90 89.578125 85.96875 76.578125 0 0 0 0"},
          {u"shape-outside: inset(60px)", "0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
          {u"shape-outside: rect(10px 80px 90px 20px round 15px)",
           "0 79.140625 80 80 80 80 80 80 79.140625 0 0 0 0 0"},
          {u"shape-outside: rect(auto 80px auto 20px)",
           "80 80 80 80 80 80 80 80 80 80 0 0 0 0"},
          {u"shape-outside: xywh(10px 20px 50% 40px)",
           "0 0 60 60 60 60 0 0 0 0 0 0 0 0"},
          {u"shape-outside: polygon(0 0, 100% 0, 0 100%)",
           "100 90 80 70 60 50 40 30 20 10 0 0 0 0"},
          {u"shape-outside: polygon(round calc(0px), 0 0, 100% 0, 0 100%)",
           "100 90 80 70 60 50 40 30 20 10 0 0 0 0"},
          {u"shape-outside: polygon(50% 0, 100% 50%, 50% 100%, 0 50%)",
           "60 70 80 90 100 100 90 80 70 60 0 0 0 0"},
          {u"shape-outside: polygon(50% 100%, 100% 50%, 50% 0, 0 50%)",
           "60 70 80 90 100 100 90 80 70 60 0 0 0 0"},
          {u"shape-outside: polygon(0 0, 100% 0, 50% 50%, 100% 100%, 0 100%)",
           "100 90 80 70 60 60 70 80 90 100 0 0 0 0"},
          {u"shape-outside: polygon(0 0, 50px 0, 80px 0, 80px 40px, 80px 70px, "
           u"0 70px)",
           "80 80 80 80 80 80 80 0 0 0 0 0 0 0"},
          {u"shape-outside: polygon(0 0, 100px 100px)",
           "0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
          {u"shape-outside: polygon(0 0, 50px 50px, 100px 100px)",
           "0 0 0 0 0 0 0 0 0 0 0 0 0 0"},
          {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
           "0 26.75 50.671875 74.59375 77 68.5625 59.203125 49.84375 40.484375 "
           "0 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, NoShape) {
  ExpectLines(u"", kFloat,
              {
                  {u"shape-outside: none",
                   "100 100 100 100 100 100 100 100 100 100 0 0 0 0"},
              });
}

TEST(ShapeOutsideTest, ShapeMargins) {
  ExpectLines(
      u"", kFloat,
      {
          {u"shape-outside: circle(40px); shape-margin: 7px",
           "74.671875 86.171875 92.53125 95.921875 97 97 95.921875 92.53125 "
           "86.171875 74.671875 0 0 0 0"},
          {u"shape-outside: circle(40px); shape-margin: 5%",
           "94.71875 100 100 100 100 100 100 100 100 94.71875 0 0 0 0"},
          {u"shape-outside: ellipse(30px 20px); shape-margin: 7px",
           "0 0 74.84375 84.359375 87 87 84.359375 74.84375 0 0 0 0 0 0"},
          {u"shape-outside: ellipse(30px 20px); shape-margin: 5%",
           "0 83.0625 93.296875 98.40625 100 100 98.40625 93.296875 83.0625 0 "
           "0 0 0 0"},
          {u"shape-outside: inset(20px); shape-margin: 7px",
           "0 87 87 87 87 87 87 87 87 0 0 0 0 0"},
          {u"shape-outside: inset(20px); shape-margin: 5%",
           "97.3125 100 100 100 100 100 100 100 100 97.3125 0 0 0 0"},
          {u"shape-outside: inset(20px round 10px); shape-margin: 7px",
           "0 83.734375 87 87 87 87 87 87 83.734375 0 0 0 0 0"},
          {u"shape-outside: inset(20px round 10px); shape-margin: 5%",
           "92.359375 98.28125 100 100 100 100 100 100 98.28125 92.359375 0 0 "
           "0 0"},
          {u"shape-outside: polygon(50% 20%, 80% 50%, 50% 80%, 20% 50%); "
           u"shape-margin: 7px",
           "0 59.890625 69.890625 79.890625 87 87 79.890625 69.890625 "
           "59.890625 0 0 0 0 0"},
          {u"shape-outside: polygon(50% 20%, 80% 50%, 50% 80%, 20% 50%); "
           u"shape-margin: 5%",
           "68.28125 78.28125 88.28125 97.3125 100 100 97.3125 88.28125 "
           "78.28125 68.28125 0 0 0 0"},
          {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px); "
           u"shape-margin: 7px",
           "20.96875 44.890625 68.828125 83.921875 84 78.15625 68.796875 "
           "59.4375 50.0625 40.703125 0 0 0 0"},
          {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px); "
           u"shape-margin: 5%",
           "54.6875 78.609375 93.703125 96.96875 97 94.859375 86.59375 "
           "77.234375 67.875 58.515625 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, ReferenceBoxes) {
  ExpectLines(
      u"", kBox,
      {
          {u"shape-outside: margin-box",
           "128 128 128 128 128 128 128 128 128 128 128 0 0 0"},
          {u"shape-outside: margin-box; border-radius: 40px 30px 20px 50% / "
           u"20px 30px 40px 50px",
           "120.359375 126.28125 128 128 128 128 128 127.890625 126.734375 124 "
           "118.53125 0 0 0"},
          {u"shape-outside: margin-box circle(farthest-side)",
           "111.390625 118.828125 123.71875 126.65625 127.921875 128 "
           "127.609375 125.6875 122.015625 116.21875 107.4375 0 0 0"},
          {u"shape-outside: margin-box; border-radius: 50%; shape-margin: 5px",
           "110.296875 120.734375 127.328125 128 128 128 128 128 125.0625 "
           "117.125 104.421875 0 0 0"},
          {u"shape-outside: border-box",
           "0 116 116 116 116 116 116 116 116 116 0 0 0 0"},
          {u"shape-outside: border-box; border-radius: 40px 30px 20px 50% / "
           u"20px 30px 40px 50px",
           "0 108.359375 114.28125 116 116 116 115.59375 113.859375 110.28125 "
           "102.234375 0 0 0 0"},
          {u"shape-outside: border-box circle(farthest-side)",
           "94.609375 105.21875 111.375 114.765625 115.984375 116 115.171875 "
           "112.234375 106.71875 97.28125 75.9375 0 0 0"},
          {u"shape-outside: border-box; border-radius: 50%; shape-margin: 5px",
           "90.921875 106.625 114.921875 119.390625 120.984375 121 119.921875 "
           "116.078125 108.6875 95.15625 0 0 0 0"},
          {u"shape-outside: padding-box",
           "0 110 110 110 110 110 110 110 110 0 0 0 0 0"},
          {u"shape-outside: padding-box; border-radius: 40px 30px 20px 50% / "
           u"20px 30px 40px 50px",
           "0 98 106.53125 109.71875 110 109.765625 108.328125 105.1875 "
           "98.703125 0 0 0 0 0"},
          {u"shape-outside: padding-box circle(farthest-side)",
           "83.578125 98.375 105.453125 109.015625 110 109.984375 108.53125 "
           "104.359375 96.328125 77.109375 0 0 0 0"},
          {u"shape-outside: padding-box; border-radius: 50%; shape-margin: 5px",
           "78.4375 100.359375 109.34375 113.78125 115 114.984375 113.1875 108 "
           "97.6875 0 0 0 0 0"},
          {u"shape-outside: content-box",
           "0 105 105 105 105 105 105 105 0 0 0 0 0 0"},
          {u"shape-outside: content-box; border-radius: 40px 30px 20px 50% / "
           u"20px 30px 40px 50px",
           "0 91.328125 101.625 104.84375 105 104.59375 102.65625 98.234375 0 "
           "0 0 0 0 0"},
          {u"shape-outside: content-box circle(farthest-side)",
           "0 92.265625 100.59375 104.28125 105 104.859375 102.484375 96.375 "
           "81.65625 0 0 0 0 0"},
          {u"shape-outside: content-box; border-radius: 50%; shape-margin: 5px",
           "0 95.4375 104.953125 109.1875 110 109.84375 107.125 100.140625 "
           "83.3125 0 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, CornerShapes) {
  ExpectLines(u"", kFloat,
              {
                  {u"border-radius: 40px; corner-shape: bevel; shape-outside: "
                   u"border-box",
                   "70 80 90 100 100 100 100 90 80 70 0 0 0 0"},
                  {u"border-radius: 40px; corner-shape: squircle; "
                   u"shape-outside: border-box",
                   "96.359375 99.359375 99.953125 100 100 100 100 99.953125 "
                   "99.359375 96.359375 0 0 0 0"},
                  {u"border-radius: 40px; corner-shape: scoop; shape-outside: "
                   u"border-box",
                   "61.265625 65.34375 73.53125 100 100 100 100 73.53125 "
                   "65.34375 61.265625 0 0 0 0"},
                  {u"border-radius: 40px; corner-shape: notch; shape-outside: "
                   u"border-box",
                   "60 60 60 100 100 100 100 60 60 60 0 0 0 0"},
                  {u"border-radius: 40px; corner-shape: square; shape-outside: "
                   u"border-box",
                   "100 100 100 100 100 100 100 100 100 100 0 0 0 0"},
                  {u"border-radius: 40px; corner-shape: superellipse(1.5); "
                   u"shape-outside: border-box",
                   "92.515625 97.90625 99.703125 100 100 100 100 99.703125 "
                   "97.90625 92.515625 0 0 0 0"},
                  {u"border-radius: 40px; corner-shape: superellipse(-0.5); "
                   u"shape-outside: border-box",
                   "64.0625 71.3125 81.5625 100 100 100 100 81.5625 71.3125 "
                   "64.0625 0 0 0 0"},
              });
}

// Those that would cross get smaller, and all others with them.
TEST(ShapeOutsideTest, ConcaveCorners) {
  ExpectLines(u"", kFloat,
              {
                  {u"border-radius: 100px 0; corner-shape: scoop; "
                   u"shape-outside: border-box",
                   "100 100 100 100 73.40625 57.484375 47.96875 41.625 "
                   "37.484375 35.140625 0 0 0 0"},
                  {u"border-radius: 0 100px; corner-shape: scoop; "
                   u"shape-outside: border-box",
                   "35.140625 37.484375 41.625 47.96875 57.484375 73.40625 "
                   "100 100 100 100 0 0 0 0"},
                  {u"border-radius: 0 80px; corner-shape: notch; "
                   u"shape-outside: border-box",
                   "52.5 52.5 52.5 52.5 100 100 100 100 100 100 0 0 0 0"},
                  {u"border-radius: 0 50px; corner-shape: notch; "
                   u"shape-outside: border-box",
                   "50 50 50 50 100 100 100 100 100 100 0 0 0 0"},
                  {u"border-radius: 0 90px 0 80px; corner-shape: "
                   u"superellipse(-0.5); shape-outside: border-box",
                   "18.5625 23.5625 29.96875 37.640625 46.640625 57.21875 "
                   "69.953125 86.796875 100 100 0 0 0 0"},
                  {u"border-radius: 0 90px 0 60px; corner-shape: scoop round "
                   u"bevel superellipse(-0.5); shape-outside: border-box",
                   "51.21875 66.5625 77.078125 84.828125 90.609375 94.84375 "
                   "97.734375 99.4375 100 100 0 0 0 0"},
              });
}

TEST(ShapeOutsideTest, NegativeMargins) {
  ExpectLines(
      u"", kFloat,
      {
          {u"margin: -20px; shape-outside: circle()",
           "52.359375 58.28125 60 60 58.28125 52.359375 0 0 0 0 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, RightFloats) {
  ExpectLines(u"", kRightBox,
              {
                  {u"shape-outside: circle(40px at 30px 60px)",
                   "0 0 0-275.53125 0-272 0-272 0-272 0-272 0-272 0-272 "
                   "0-275.53125 0 0 0 0"},
                  {u"shape-outside: inset(10px round 10px 20px 30px 40px)",
                   "0 0-282 0-282 0-282 0-282 0-282 0-282.1875 0-284.515625 "
                   "0-290 0-300.921875 0 0 0 0"},
                  {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
                   "0 0-282 0-284.140625 0-287.203125 0-290.265625 0-293.34375 "
                   "0-296.40625 0-299.46875 0-302.53125 0 0 0 0 0"},
              });
}

TEST(ShapeOutsideTest, Zoom) {
  ExpectLines(
      u"", kSmallFloat,
      {
          {u"zoom: 1.5; shape-outside: circle(40px at 30px 60px); "
           u"shape-margin: 3px",
           "0 0 68.65625 85.734375 95.59375 102.09375 105 105 105 0 0 0 0 0"},
          {u"zoom: 1.5; shape-outside: inset(10px round 10px 20px 30px 40px); "
           u"shape-margin: 3px",
           "0 88.625 93.6875 94.5 94.5 93.796875 90.234375 82.46875 0 0 0 0 0 "
           "0"},
          {u"zoom: 1.5; shape-outside: polygon(10px 13px, 77px 41px, 33px "
           u"88px); shape-margin: 3px",
           "0 27.859375 51.78125 75.71875 99.640625 105 105 105 104.34375 0 0 "
           "0 0 0"},
      });
}

TEST(ShapeOutsideTest, RightToLeft) {
  ExpectLines(u"direction: rtl", kInlineStartBox,
              {
                  {u"shape-outside: circle(40px at 30px 60px)",
                   "0 0 0-275.53125 0-272 0-272 0-272 0-272 0-272 0-272 "
                   "0-275.53125 0 0 0 0"},
                  {u"shape-outside: inset(10px round 10px 20px 30px 40px)",
                   "0 0-282 0-282 0-282 0-282 0-282 0-282.1875 0-284.515625 "
                   "0-290 0-300.921875 0 0 0 0"},
                  {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
                   "0 0-282 0-284.140625 0-287.203125 0-290.265625 0-293.34375 "
                   "0-296.40625 0-299.46875 0-302.53125 0 0 0 0 0"},
              });
}

TEST(ShapeOutsideTest, VerticalRl) {
  ExpectLines(u"writing-mode: vertical-rl", kBox,
              {
                  {u"shape-outside: circle(40px at 30px 60px)",
                   "0 0 0 0 0 72.484375 88.5625 95.71875 99.1875 100 99.9375 "
                   "98.15625 93.40625 0"},
                  {u"shape-outside: inset(10px round 10px 20px 30px 40px)",
                   "0 88.359375 94.28125 96 96 96 96 96 95.9375 94.15625 "
                   "89.40625 80 0 0"},
                  {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
                   "0 0 0 0 0 50.609375 61.28125 71.96875 82.65625 88 71.6875 "
                   "39.078125 0 0"},
                  {u"shape-outside: padding-box; border-radius: 40px 30px 20px "
                   u"50% / 20px 30px 40px 50px",
                   "0 61.421875 80.65625 84 84 84 84 82.546875 77.953125 "
                   "68.984375 49.234375 0 0 0"},
              });
}

TEST(ShapeOutsideTest, VerticalRlEllipse) {
  ExpectLines(
      u"writing-mode: vertical-rl", kFloat,
      {
          {u"shape-outside: ellipse(40px 20px at 30px 40px)",
           "0 0 0 53.21875 57.3125 59.359375 60 60 59.359375 57.3125 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, VerticalLr) {
  ExpectLines(u"writing-mode: vertical-lr", kBox,
              {
                  {u"shape-outside: circle(40px at 30px 60px)",
                   "94.640625 98.71875 100 100 98.71875 94.640625 86.453125 0 "
                   "0 0 0 0 0 0"},
                  {u"shape-outside: inset(10px round 10px 20px 30px 40px)",
                   "0 82.453125 90.640625 94.71875 96 96 96 96 96 95.921875 "
                   "93.484375 86.390625 0 0"},
                  {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
                   "0 45.59375 78.203125 88 80.515625 69.828125 59.15625 "
                   "48.46875 0 0 0 0 0 0"},
                  {u"shape-outside: padding-box; border-radius: 40px 30px 20px "
                   u"50% / 20px 30px 40px 50px",
                   "0 0 55.28125 71.265625 79.171875 83.078125 84 84 84 84 "
                   "78.640625 0 0 0"},
              });
}

TEST(ShapeOutsideTest, VerticalLrEllipse) {
  ExpectLines(
      u"writing-mode: vertical-lr", kFloat,
      {
          {u"shape-outside: ellipse(40px 20px at 30px 40px)",
           "57.3125 59.359375 60 60 59.359375 57.3125 53.21875 0 0 0 0 0 0 0"},
      });
}

// Blink gives the shapes of the two bottom corners of a vertical box to each
// other, as Chrome does.
TEST(ShapeOutsideTest, VerticalCornerShapes) {
  ExpectLines(u"writing-mode: vertical-lr", kFloat,
              {
                  {u"border-radius: 50px; corner-shape: round bevel round "
                   u"round; shape-outside: border-box",
                   "80 90 95.8125 98.984375 100 100 90 80 70 60 0 0 0 0"},
                  {u"border-radius: 50px; corner-shape: round round round "
                   u"bevel; shape-outside: border-box",
                   "60 70 80 90 100 100 98.984375 95.8125 90 80 0 0 0 0"},
                  {u"border-radius: 10px 20px 30px 40px; corner-shape: scoop "
                   u"bevel notch squircle; shape-outside: border-box",
                   "96.359375 99.359375 99.953125 100 100 100 100 100 90 80 0 "
                   "0 0 0"},
              });
  ExpectLines(u"writing-mode: vertical-rl", kFloat,
              {
                  {u"border-radius: 50px; corner-shape: round round bevel "
                   u"round; shape-outside: border-box",
                   "60 70 80 90 100 100 98.984375 95.8125 90 80 0 0 0 0"},
                  {u"border-radius: 10px 20px 30px 40px; corner-shape: scoop "
                   u"bevel notch squircle; shape-outside: border-box",
                   "70 70 100 100 100 100 100 73.53125 65.34375 61.265625 0 0 "
                   "0 0"},
              });
  ExpectLines(u"writing-mode: sideways-lr", kFloat,
              {
                  {u"border-radius: 50px; corner-shape: bevel round round "
                   u"round; shape-outside: border-box",
                   "60 70 80 90 100 100 98.984375 95.8125 90 80 0 0 0 0"},
                  {u"border-radius: 10px 20px 30px 40px; corner-shape: scoop "
                   u"bevel notch squircle; shape-outside: border-box",
                   "100 100 100 100 100 100 100 100 100 80 0 0 0 0"},
              });
}

TEST(ShapeOutsideTest, FractionalZoom) {
  ExpectLines(
      u"", kFloat,
      {
          {u"zoom: 1.5; shape-outside: inset(1.13px 2.07px round 3.3px)",
           "146.890625 146.890625 146.890625 146.890625 146.890625 146.890625 "
           "146.890625 146.890625 146.890625 146.890625 146.890625 146.890625 "
           "146.890625 146.890625"},
          {u"zoom: 1.25; shape-outside: ellipse(10.1px 33.3px at 20.2px "
           u"40.4px)",
           "28.15625 33.828125 36.234375 37.453125 37.859375 37.875 37.53125 "
           "36.390625 34.15625 29.21875 0 0 0 0"},
          // Shorter by a layout unit without the zoom in the lengths.
          {u"zoom: 1.5; shape-outside: circle(4.18px at 0.07px 50%)",
           "0 0 0 0 0 0 3.875 6.375 3.875 0 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, SidewaysRl) {
  ExpectLines(u"writing-mode: sideways-rl", kBox,
              {
                  {u"shape-outside: circle(40px at 30px 60px)",
                   "0 0 0 0 0 72.484375 88.5625 95.71875 99.1875 100 99.9375 "
                   "98.15625 93.40625 0"},
                  {u"shape-outside: inset(10px round 10px 20px 30px 40px)",
                   "0 88.359375 94.28125 96 96 96 96 96 95.9375 94.15625 "
                   "89.40625 80 0 0"},
                  {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
                   "0 0 0 0 0 50.609375 61.28125 71.96875 82.65625 88 71.6875 "
                   "39.078125 0 0"},
              });
}

TEST(ShapeOutsideTest, SidewaysLr) {
  ExpectLines(u"writing-mode: sideways-lr", kBox,
              {
                  {u"shape-outside: circle(40px at 30px 60px)",
                   "80.640625 84.71875 86 86 84.71875 80.640625 72.453125 0 0 "
                   "0 0 0 0 0"},
                  {u"shape-outside: inset(10px round 10px 20px 30px 40px)",
                   "0 96 96 96 96 96 96 96 96 96 95.890625 92 0 0"},
                  {u"shape-outside: polygon(10px 13px, 77px 41px, 33px 88px)",
                   "0 93 88.8125 84.640625 80.453125 76.28125 72.09375 "
                   "67.921875 0 0 0 0 0 0"},
                  {u"shape-outside: padding-box; border-radius: 40px 30px 20px "
                   u"50% / 20px 30px 40px 50px",
                   "0 0 80.703125 87.1875 90.328125 91.765625 92 92 92 "
                   "90.28125 84.359375 0 0 0"},
              });
}

TEST(ShapeOutsideTest, SidewaysLrEllipse) {
  ExpectLines(
      u"writing-mode: sideways-lr", kFloat,
      {
          {u"shape-outside: ellipse(40px 20px at 30px 40px)",
           "77.3125 79.359375 80 80 79.359375 77.3125 73.21875 0 0 0 0 0 0 0"},
      });
}

TEST(ShapeOutsideTest, SeveralFloats) {
  // Two on the left.
  EXPECT_EQ(Lines(u"",
                  u"<div style='float: left; width: 50px; height: 50px; "
                  u"shape-outside: circle()'></div><div style='float: left; "
                  u"width: 60px; height: 60px; clear: left; shape-outside: "
                  u"polygon(0 0, 100% 0, 0 100%)'></div>"),
            "45 49.484375 50 49.484375 45 60 50 40 30 20 10 0 0 0");
  // Beside each other.
  EXPECT_EQ(
      Lines(u"",
            u"<div style='float: left; width: 50px; height: 50px; "
            u"shape-outside: circle()'></div><div style='float: left; width: "
            u"60px; height: 60px; shape-outside: circle()'></div>"),
      "102.359375 108.28125 110 110 108.28125 102.359375 0 0 0 0 0 0 0 0");
  // On both sides.
  EXPECT_EQ(
      Lines(u"",
            u"<div style='float: left; width: 80px; height: 80px; "
            u"shape-outside: circle()'></div><div style='float: right; width: "
            u"100px; height: 100px; shape-outside: circle()'></div>"),
      "66.453125-319.984375 74.640625-310 78.71875-304.171875 80-301 80-300 "
      "78.71875-300 74.640625-301 66.453125-304.171875 0-310 0-319.984375 0 0 "
      "0 0");
  // A float without a shape below.
  EXPECT_EQ(Lines(u"",
                  u"<div style='float: left; width: 50px; height: 50px; "
                  u"shape-outside: circle()'></div><div style='float: left; "
                  u"width: 30px; height: 30px; clear: left'></div>"),
            "45 49.484375 50 49.484375 45 30 30 30 0 0 0 0 0 0");
}

}  // namespace

}  // namespace mitto
