// How the values of two keyframes go over into each other, and how the
// animations of an element add up in its cascade.

#include "mitto/style/interpolation/interpolation.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr CompositeOperation kReplace = CompositeOperation::kReplace;
constexpr CompositeOperation kAdd = CompositeOperation::kAdd;
constexpr CompositeOperation kAccumulate = CompositeOperation::kAccumulate;

// A keyframe without a value is neutral.
struct TestKeyframe {
  std::optional<std::string_view> value;
  CompositeOperation composite = kReplace;
};

// The animations of one element, from the lowest one up.
class TestAnimations {
 public:
  void Add(std::string_view property,
           TestKeyframe start,
           TestKeyframe end,
           double fraction) {
    interpolations_.push_back(std::make_unique<const Interpolation>(
        NameOf(property), ValueOf(property, start), ValueOf(property, end),
        fraction));
    active_.Add(*interpolations_.back());
  }

  // What the element's `property` comes to, where its rules have
  // `declarations`.
  std::string Apply(std::string_view declarations,
                    std::string_view property,
                    const CascadeOptions& options = {}) const {
    TestCascade cascade(options);
    cascade.Add(declarations);
    cascade.ApplyWith(active_);
    return cascade.ComputedValue(property);
  }

  // The functions of the element's transform, of which its resolved value has
  // only the matrix.
  std::string ApplyTransform(std::string_view declarations) const {
    TestCascade cascade;
    cascade.Add(declarations);
    cascade.ApplyWith(active_);
    return ComputedValueText("transform", *cascade.Style(),
                             CssValuePhase::kComputedValue);
  }

  const ActiveInterpolations& active() const { return active_; }

 private:
  static scoped_refptr<const CssPropertyValueSet> Parse(
      std::string_view property,
      std::string_view value) {
    return ParseInlineStyleDeclaration(
        base::UTF8ToUTF16(base::StrCat({property, ":", value})),
        *MakeTestParserContext(CssParserMode::kHtmlStandardMode));
  }

  static CssPropertyName NameOf(std::string_view property) {
    return Parse(property, "initial")->Properties()[0].name();
  }

  static KeyframeValue ValueOf(std::string_view property,
                               const TestKeyframe& keyframe) {
    if (!keyframe.value) {
      return KeyframeValue();
    }
    const auto properties = Parse(property, *keyframe.value);
    CHECK_EQ(properties->Properties().size(), 1u) << *keyframe.value;
    return KeyframeValue(properties->Properties()[0].ValueRef(),
                         keyframe.composite);
  }

  std::vector<std::unique_ptr<const Interpolation>> interpolations_;
  ActiveInterpolations active_;
};

// `property` of an element without any rule, `fraction` of the way from
// `start` to `end`.
std::string Between(std::string_view property,
                    std::string_view start,
                    std::string_view end,
                    double fraction) {
  TestAnimations animations;
  animations.Add(property, {start}, {end}, fraction);
  return animations.Apply("", property);
}

std::string TransformBetween(std::string_view start,
                             std::string_view end,
                             double fraction) {
  TestAnimations animations;
  animations.Add("transform", {start}, {end}, fraction);
  return animations.ApplyTransform("");
}

// `property` of an element whose rules have `underlying`, which the keyframes
// add to.
std::string OnTopOf(std::string_view underlying,
                    std::string_view property,
                    TestKeyframe start,
                    TestKeyframe end,
                    double fraction) {
  TestAnimations animations;
  animations.Add(property, start, end, fraction);
  return animations.Apply(base::StrCat({property, ":", underlying}), property);
}

}  // namespace

TEST(InterpolationTest, NumbersAreExactAtBothEnds) {
  EXPECT_EQ(InterpolableNumber::Interpolate(0.1, 0.7, 0), 0.1);
  EXPECT_EQ(InterpolableNumber::Interpolate(0.1, 0.7, 1), 0.7);
  EXPECT_EQ(InterpolableNumber::Interpolate(0.1, 0.1, 0.3), 0.1);
  EXPECT_EQ(InterpolableNumber::Interpolate(2, 4, 0.5), 3);
  EXPECT_EQ(InterpolableNumber::Interpolate(2, 4, -1), 0);
  EXPECT_EQ(InterpolableNumber::Interpolate(2, 4, 2), 6);
}

TEST(InterpolationTest, Numbers) {
  EXPECT_EQ(Between("opacity", "0", "1", 0.25), "0.25");
  EXPECT_EQ(Between("flex-grow", "1", "3", 0.75), "2.5");
  EXPECT_EQ(Between("opacity", "calc(0.2 + 0.2)", "0.8", 0.5), "0.6");
}

TEST(InterpolationTest, NumbersStayInTheRangeOfTheProperty) {
  EXPECT_EQ(Between("opacity", "0.5", "1", 2), "1");
  EXPECT_EQ(Between("opacity", "0.5", "1", -2), "0");
  EXPECT_EQ(Between("flex-shrink", "1", "2", -3), "0");
  EXPECT_EQ(Between("stroke-miterlimit", "2", "4", -3), "1");
  EXPECT_EQ(Between("orphans", "2", "4", -3), "1");
  EXPECT_EQ(Between("column-count", "2", "4", -3), "1");
}

TEST(InterpolationTest, IntegersRoundHalvesUp) {
  EXPECT_EQ(Between("order", "2", "3", 0.5), "3");
  EXPECT_EQ(Between("order", "-3", "-2", 0.5), "-2");
  EXPECT_EQ(Between("order", "2", "3", 0.4), "2");
  EXPECT_EQ(Between("orphans", "2", "3", 0.5), "3");
}

TEST(InterpolationTest, Lengths) {
  EXPECT_EQ(Between("width", "100px", "200px", 0.25), "125px");
  EXPECT_EQ(Between("margin-left", "-10px", "10px", 0.25), "-5px");
  EXPECT_EQ(Between("left", "1in", "0px", 0.5), "48px");
  EXPECT_EQ(Between("height", "20%", "40%", 0.5), "30%");
  EXPECT_EQ(Between("letter-spacing", "normal", "10px", 0.5), "5px");
  EXPECT_EQ(Between("stroke-dashoffset", "10px", "20px", 0.5), "15px");
}

TEST(InterpolationTest, LengthsStayInTheRangeOfTheProperty) {
  EXPECT_EQ(Between("width", "10px", "20px", -2), "0px");
  EXPECT_EQ(Between("padding-top", "10%", "20%", -2), "0%");
  EXPECT_EQ(Between("margin-top", "10px", "20px", -2), "-10px");
}

TEST(InterpolationTest, LengthsAndPercentages) {
  EXPECT_EQ(Between("width", "10px", "50%", 0.5), "calc(25% + 5px)");
  EXPECT_EQ(Between("width", "calc(10px + 10%)", "calc(20px + 30%)", 0.5),
            "calc(20% + 15px)");
  // One that has only pixels keeps that it goes over to a percentage.
  EXPECT_EQ(Between("width", "10px", "50%", 0), "calc(0% + 10px)");
}

TEST(InterpolationTest, UnitsOfLengths) {
  TestAnimations animations;
  animations.Add("width", {"1em"}, {"20px"}, 0.5);
  EXPECT_EQ(animations.Apply("font-size:10px", "width"), "15px");
  EXPECT_EQ(Between("width", "10vw", "10vh", 0.5), "70px");

  // Blink keeps no amounts of these, which go over as expressions.
  TestAnimations line_heights;
  line_heights.Add("width", {"1lh"}, {"3lh"}, 0.5);
  EXPECT_EQ(line_heights.Apply("line-height:10px", "width"), "20px");
  EXPECT_EQ(Between("width", "10svw", "20px", 0.5), "50px");
  EXPECT_EQ(Between("width", "min(10px, 5px)", "max(1px, 15px)", 0.5), "10px");
}

TEST(InterpolationTest, LengthsOfAZoomedElement) {
  TestAnimations animations;
  animations.Add("width", {"10px"}, {"30px"}, 0.5);
  animations.Add("height", {}, {"30px"}, 0.5);
  EXPECT_EQ(animations.Apply("zoom:2", "width"), "20px");
  EXPECT_EQ(animations.Apply("zoom:2;height:10px", "height"), "20px");
}

TEST(InterpolationTest, WidthsOfBorders) {
  TestAnimations animations;
  animations.Add("border-top-width", {"thin"}, {"thick"}, 0.5);
  EXPECT_EQ(animations.Apply("border-top-style:solid", "border-top-width"),
            "3px");
}

TEST(InterpolationTest, LineHeights) {
  // Two numbers and two lengths go over, but not one of each.
  TestAnimations numbers;
  numbers.Add("line-height", {"1"}, {"2"}, 0.5);
  EXPECT_EQ(numbers.Apply("font-size:10px", "line-height"), "15px");
  EXPECT_EQ(Between("line-height", "10px", "20px", 0.5), "15px");
  TestAnimations both;
  both.Add("line-height", {"1"}, {"20px"}, 0.4);
  EXPECT_EQ(both.Apply("font-size:10px", "line-height"), "10px");
  EXPECT_EQ(Between("line-height", "normal", "20px", 0.4), "normal");

  EXPECT_EQ(Between("tab-size", "4", "8", 0.5), "6");
  EXPECT_EQ(Between("tab-size", "4px", "8px", 0.5), "6px");
  EXPECT_EQ(Between("tab-size", "4", "8px", 0.4), "4");
}

TEST(InterpolationTest, SizesByKeyword) {
  EXPECT_EQ(Between("width", "auto", "100px", 0.4), "auto");
  EXPECT_EQ(Between("width", "auto", "100px", 0.6), "100px");
  EXPECT_EQ(Between("max-width", "none", "100px", 0.4), "none");

  TestAnimations animations;
  animations.Add("width", {"auto"}, {"100px"}, 0.25);
  animations.Add("max-width", {"none"}, {"100px"}, 0.25);
  animations.Add("height", {"auto"}, {"min-content"}, 0.25);
  constexpr std::string_view kAllowKeywords = "interpolate-size:allow-keywords";
  EXPECT_EQ(animations.Apply(kAllowKeywords, "width"),
            "calc-size(auto, 25px + (0.75 * size))");
  // No size of the property, and two of them.
  EXPECT_EQ(animations.Apply(kAllowKeywords, "max-width"), "none");
  EXPECT_EQ(animations.Apply(kAllowKeywords, "height"), "auto");
}

// The values of the web-platform-test
// css/css-values/calc-size/animation/calc-size-interpolation-expansion.html,
// but for the one from 40% that Chrome fails, which is as Chrome has it.
TEST(InterpolationTest, CalcSizes) {
  struct Case {
    std::string_view start;
    std::string_view end;
    std::string_view expected;
  };
  constexpr Case kCases[] = {
      {"auto", "calc-size(any, 0px)", "calc-size(auto, 0px + (0.25 * size))"},
      {"0px", "calc-size(calc-size(min-content, size + 20px), 2 * size)",
       "calc-size(calc-size(min-content, 20px + size), 0px + (1.5 * size))"},
      {"calc-size(min-content, size * 4)",
       "calc-size(calc-size(min-content, size + 20px), 2 * size)",
       "calc-size(min-content, size + (1.5 * (20px + size)))"},
      {"calc-size(fit-content, 20px)",
       "calc-size(calc-size(fit-content, 40px), size)",
       "calc-size(fit-content, 35px)"},
      {"calc-size(any, 20px)", "calc-size(calc-size(fit-content, 40px), size)",
       "calc-size(fit-content, 35px)"},
      {"calc-size(calc-size(any, 30px), 20px)",
       "calc-size(calc-size(fit-content, 40px), size)",
       "calc-size(fit-content, 35px)"},
      {"calc-size(fit-content, 20px)",
       "calc-size(calc-size(fit-content, 3 * size + 10px), "
       "min(size + 20px, 2 * size - 30px) + ((2 * size) + 80px))",
       "calc-size(fit-content, 5px + (0.75 * (80px + min(30px + (3 * size), "
       "-30px + (2 * (10px + (3 * size)))) + (2 * (10px + (3 * size))))))"},
      {"calc-size(50%, size)",
       "calc-size(calc-size(45%, (2 * size)), size + 20px)",
       "calc-size(100%, (0.125 * size) + (0.75 * (20px + (0.9 * size))))"},
      {"calc-size(40%, size)",
       "calc-size(calc-size(10px, (2 * size)), size + 20px)",
       "calc-size(100%, 0% + 30px + (0.1 * size))"},
      {"calc-size(80px, size)",
       "calc-size(calc-size(10px, (2 * size)), size + 20px)",
       "calc-size(any, 50px)"},
      {"calc-size(80px, size)", "calc-size(calc-size(any, 20px), size + 20px)",
       "calc-size(any, 50px)"},
  };
  for (const Case& test : kCases) {
    // From one style to another, as a transition goes.
    CascadeOptions options;
    const scoped_refptr<const ComputedStyle> parent_style =
        TestStyle(base::StrCat({"width:", test.start}));
    options.parent_style = parent_style.get();
    options.root_style = parent_style.get();
    TestAnimations animations;
    animations.Add("width", {"inherit"}, {}, 0.75);
    EXPECT_EQ(
        animations.Apply(base::StrCat({"width:", test.end}), "width", options),
        test.expected);
  }

  // Sizes of two bases do not go over.
  EXPECT_EQ(Between("width", "auto", "calc-size(fit-content, size)", 0.4),
            "auto");
}

TEST(InterpolationTest, CalcSizesThatGrowTooLarge) {
  // Each basis has the size of the next one twice in it.
  std::string size = "calc-size(auto, size + min(size, 1px))";
  for (int i = 0; i < 20; ++i) {
    size = base::StrCat({"calc-size(", size, ", size + min(size, 1px))"});
  }
  EXPECT_EQ(Between("width", "calc-size(auto, size)", size, 0.4),
            "calc-size(auto, size)");
}

TEST(InterpolationTest, LengthsAddToWhatIsUnderneath) {
  TestAnimations animations;
  animations.Add("width", {"10px", kAdd}, {"30px", kAdd}, 0.5);
  EXPECT_EQ(animations.Apply("width:100px", "width"), "120px");
  EXPECT_EQ(animations.Apply("width:50%", "width"), "calc(50% + 20px)");
  // Nothing adds to a keyword.
  EXPECT_EQ(animations.Apply("width:auto", "width"), "20px");

  animations.Add("width", {"10px"}, {"100px", kAdd}, 0.5);
  EXPECT_EQ(animations.Apply("width:100px", "width"), "115px");

  TestAnimations neutral;
  neutral.Add("width", {}, {"50%"}, 0.5);
  EXPECT_EQ(neutral.Apply("width:100px", "width"), "calc(25% + 50px)");
  EXPECT_EQ(neutral.Apply("width:auto", "width"), "50%");
}

TEST(InterpolationTest, Colors) {
  // As css/css-color/animation/color-interpolation.html has them.
  EXPECT_EQ(Between("color", "black", "orange", -0.3), "rgb(0, 0, 0)");
  EXPECT_EQ(Between("color", "black", "orange", 0.3), "rgb(77, 50, 0)");
  EXPECT_EQ(Between("color", "black", "orange", 0.6), "rgb(153, 99, 0)");
  EXPECT_EQ(Between("color", "black", "orange", 1.5), "rgb(255, 248, 0)");

  // The components count by their alpha.
  EXPECT_EQ(Between("background-color", "transparent", "blue", 0.5),
            "rgba(0, 0, 255, 0.5)");
  // `auto` is no color.
  EXPECT_EQ(Between("accent-color", "auto", "blue", 0.4), "auto");
  EXPECT_EQ(Between("accent-color", "red", "blue", 0.5), "rgb(128, 0, 128)");
}

TEST(InterpolationTest, CurrentColor) {
  TestAnimations animations;
  animations.Add("border-top-color", {"currentcolor"}, {"rgb(100, 0, 0)"}, 0.5);
  EXPECT_EQ(animations.Apply("color:rgb(0, 0, 100)", "border-top-color"),
            "rgb(50, 0, 50)");
  // It is the animated color.
  animations.Add("color", {"rgb(0, 200, 0)"}, {"rgb(0, 200, 0)"}, 0);
  EXPECT_EQ(animations.Apply("color:rgb(0, 0, 100)", "border-top-color"),
            "rgb(50, 100, 0)");

  TestAnimations decoration;
  decoration.Add("text-decoration-color", {"currentcolor"}, {"rgb(100, 0, 0)"},
                 0.5);
  EXPECT_EQ(
      decoration.Apply("color:lime;-webkit-text-fill-color:rgb(0, 0, 100)",
                       "text-decoration-color"),
      "rgb(50, 0, 50)");
}

TEST(InterpolationTest, CurrentColorOfColorIsTheParents) {
  CascadeOptions options;
  const scoped_refptr<const ComputedStyle> parent_style =
      TestStyle("color:rgb(0, 0, 100)");
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();
  TestAnimations animations;
  animations.Add("color", {"currentcolor"}, {"rgb(100, 0, 0)"}, 0.5);
  EXPECT_EQ(animations.Apply("color:lime", "color", options), "rgb(50, 0, 50)");
}

TEST(InterpolationTest, ColorFunctionsOfCurrentColor) {
  // White, as currentcolor is black.
  TestAnimations animations;
  animations.Add("background-color", {"contrast-color(currentcolor)"},
                 {"rgb(55, 155, 255)"}, 0.5);
  EXPECT_EQ(animations.Apply("color:black", "background-color"),
            "rgb(155, 205, 255)");
}

TEST(InterpolationTest, ColorsAddToWhatIsUnderneath) {
  // As css/css-color/animation/color-composition.html has them.
  TestAnimations animations;
  animations.Add("color", {"rgb(10, 10, 10)", kAdd}, {"rgb(30, 30, 30)"}, 0.2);
  EXPECT_EQ(animations.Apply("color:rgb(50, 50, 50)", "color"),
            "rgb(54, 54, 54)");

  TestAnimations neutral;
  neutral.Add("background-color", {}, {"blue"}, 0.5);
  EXPECT_EQ(neutral.Apply("background-color:red", "background-color"),
            "rgb(128, 0, 128)");
}

TEST(InterpolationTest, ColorsAddToAColorFunction) {
  // The function is black here. The one on top adds to the first color alone,
  // as in Blink, which loses that it was on its way to the second.
  TestAnimations animations;
  animations.Add("background-color", {"contrast-color(currentcolor)"},
                 {"rgb(100, 100, 100)"}, 0.5);
  EXPECT_EQ(animations.Apply("color:white", "background-color"),
            "rgb(50, 50, 50)");
  animations.Add("background-color", {"rgb(10, 0, 0)", kAdd},
                 {"rgb(10, 0, 0)", kAdd}, 0.5);
  EXPECT_EQ(animations.Apply("color:white", "background-color"),
            "rgb(10, 0, 0)");
}

// As css/css-transforms/animation/transform-interpolation-inline-value.html of
// web-platform-tests has them.
TEST(InterpolationTest, FunctionsOfTransforms) {
  EXPECT_EQ(TransformBetween("translateX(0px)", "translateX(50px)", 0.5),
            "translateX(25px)");
  EXPECT_EQ(TransformBetween("translateY(0%)", "translateX(50%)", 0.5),
            "translate(25%)");
  EXPECT_EQ(TransformBetween("translateX(50px)", "translateY(50px)", 0.5),
            "translate(25px, 25px)");
  EXPECT_EQ(TransformBetween("translateX(50px)", "translateZ(50px)", 0.5),
            "translate3d(25px, 0px, 25px)");
  EXPECT_EQ(TransformBetween("translate(10px)", "translate(50%)", 0.5),
            "translate(calc(25% + 5px))");

  EXPECT_EQ(TransformBetween("rotate(30deg)", "rotate(90deg)", 0.5),
            "rotate(60deg)");
  EXPECT_EQ(TransformBetween("rotate(0deg)", "rotateZ(90deg)", 0.5),
            "rotate3d(0, 0, 1, 45deg)");
  EXPECT_EQ(TransformBetween("rotate(0deg)", "rotateX(90deg)", 0.5),
            "rotate3d(1, 0, 0, 45deg)");

  EXPECT_EQ(TransformBetween("scale(1, 3)", "scale(2)", 0.5),
            "scale(1.5, 2.5)");
  EXPECT_EQ(TransformBetween("scaleX(2)", "scaleY(3)", 0.5), "scale(1.5, 2)");
  EXPECT_EQ(TransformBetween("scaleZ(1)", "scale(2)", 0.5),
            "scale3d(1.5, 1.5, 1)");

  EXPECT_EQ(TransformBetween("skewX(0deg)", "skewX(180deg)", 0.5),
            "skewX(90deg)");
  EXPECT_EQ(TransformBetween("skew(45deg, 0deg)", "skew(0deg, 45deg)", 0.5),
            "skew(22.5deg, 22.5deg)");

  EXPECT_EQ(TransformBetween("perspective(10px)", "perspective(2.5px)", 0.5),
            "perspective(4px)");
  EXPECT_EQ(TransformBetween("perspective(10px)", "perspective(none)", 0.5),
            "perspective(20px)");
  EXPECT_EQ(TransformBetween("perspective(none)", "perspective(none)", 0.5),
            "perspective(none)");

  EXPECT_EQ(TransformBetween("matrix(2, 0, 0, 2, 10, 30)",
                             "matrix(4, 0, 0, 6, 14, 10)", 0.5),
            "matrix(3, 0, 0, 4, 12, 20)");
}

// As css/css-transforms/animation/list-interpolation.html of web-platform-tests
// has them.
TEST(InterpolationTest, ListsOfTransforms) {
  EXPECT_EQ(TransformBetween("none", "none", 0.25), "none");
  EXPECT_EQ(TransformBetween("none", "translate(200px) rotate(720deg)", 0.25),
            "translate(50px) rotate(180deg)");
  EXPECT_EQ(TransformBetween("translate(200px) rotate(720deg)", "none", 0.25),
            "translate(150px) rotate(540deg)");
  EXPECT_EQ(TransformBetween("translate(100px)",
                             "translate(200px) rotate(720deg)", 0.25),
            "translate(125px) rotate(180deg)");
  EXPECT_EQ(
      TransformBetween("translateX(100px) scaleX(3) translate(500px)",
                       "translateY(200px) scale(5) translateX(100px)", 0.25),
      "translate(75px, 50px) scale(3.5, 2) translate(400px)");
  EXPECT_EQ(TransformBetween("rotateX(90deg)", "rotateY(0deg)", 0.25),
            "rotate3d(1, 0, 0, 67.5deg)");

  // From the first functions that do not match on, there is one matrix.
  EXPECT_EQ(
      TransformBetween("rotate(0deg) scale(2)",
                       "rotate(720deg) translate(10px)", 0.5),
      "rotate(360deg) matrix3d(1.5, 0, 0, 0, 0, 1.5, 0, 0, 0, 0, 1, 0, 5, 0, "
      "0, 1)");
  // It waits for the box, of which an empty one gives this.
  EXPECT_EQ(TransformBetween("scale(2)", "translate(50%)", 0.5),
            "matrix(1.5, 0, 0, 1.5, 0, 0)");
  EXPECT_EQ(TransformBetween("scale(0)", "translate(10px)", 0.4), "scale(0)");
  EXPECT_EQ(TransformBetween("scale(0)", "translate(10px)", 0.6),
            "translate(10px)");
}

TEST(InterpolationTest, TransformsAddToWhatIsUnderneath) {
  // As css/css-transforms/animation/transform-composition.html of
  // web-platform-tests has them.
  TestAnimations animations;
  animations.Add("transform", {"translate(10px, 20px)", kAdd},
                 {"rotateX(200deg) rotateY(200deg) translate(110px, 220px)"},
                 0.5);
  EXPECT_EQ(
      animations.ApplyTransform("transform:rotateX(100deg) rotateY(100deg)"),
      "rotateX(150deg) rotateY(150deg) translate(60px, 120px)");

  TestAnimations neutral;
  neutral.Add("transform", {}, {"translate(30px)"}, 0.5);
  EXPECT_EQ(neutral.ApplyTransform("transform:translate(10px)"),
            "translate(20px)");
  EXPECT_EQ(neutral.ApplyTransform(""), "translate(15px)");
}

TEST(InterpolationTest, TransformsThatAccumulate) {
  const auto accumulate = [](std::string_view underlying,
                             std::string_view value) {
    TestAnimations animations;
    animations.Add("transform", {value, kAccumulate}, {value, kAccumulate}, 0);
    return animations.ApplyTransform(base::StrCat({"transform:", underlying}));
  };
  EXPECT_EQ(accumulate("translate(10px) scale(2)", "translate(20px) scale(3)"),
            "translateX(30px) scale(4)");
  EXPECT_EQ(accumulate("translateX(10px)", "translate3d(10%, 5px, 1px)"),
            "translate3d(calc(10% + 10px), 5px, 1px)");
  EXPECT_EQ(accumulate("rotate(40deg)", "rotate(30deg)"), "rotateZ(70deg)");
  EXPECT_EQ(accumulate("skewX(10deg)", "skewX(20deg)"), "skewX(30deg)");
  EXPECT_EQ(accumulate("perspective(10px)", "perspective(30px)"),
            "perspective(7.5px)");
  EXPECT_EQ(accumulate("scale(2)", "none"), "scale(2)");
  EXPECT_EQ(accumulate("none", "scale(2)"), "scale(2)");
  EXPECT_EQ(accumulate("matrix(2, 0, 0, 2, 10, 0)", "matrix(3, 0, 0, 1, 5, 5)"),
            "matrix(4, 0, 0, 2, 15, 5)");
}

TEST(InterpolationTest, Rotations) {
  EXPECT_EQ(Between("rotate", "100deg", "180deg", -1), "20deg");
  EXPECT_EQ(Between("rotate", "none", "30deg", 0.25), "7.5deg");
  EXPECT_EQ(Between("rotate", "none", "none", 0.25), "none");
  EXPECT_EQ(Between("rotate", "x 100deg", "x -100deg", 0.25), "x 50deg");
  EXPECT_EQ(Between("rotate", "x 90deg", "y 90deg", 0.5),
            "0.707107 0.707107 0 70.5288deg");

  // As css/css-transforms/animation/rotate-composition.html of
  // web-platform-tests has them.
  EXPECT_EQ(OnTopOf("100deg", "rotate", {"10deg", kAdd}, {"30deg", kAdd}, 0.25),
            "115deg");
  EXPECT_EQ(
      OnTopOf("x 200deg", "rotate", {"x -100deg", kAdd}, {"x 40deg"}, 0.25),
      "x 85deg");
  EXPECT_EQ(OnTopOf("10deg", "rotate", {}, {"30deg"}, 0.25), "15deg");
  EXPECT_EQ(OnTopOf("10deg", "rotate", {"none", kAdd}, {"none", kAdd}, 0.25),
            "10deg");
}

TEST(InterpolationTest, RotationOnTopOfOneOnItsWay) {
  // Blink takes the lower one's start alone, and then goes as far towards no
  // rotation as that one was on its way.
  TestAnimations animations;
  animations.Add("rotate", {"0deg"}, {"100deg"}, 0.5);
  animations.Add("rotate", {"10deg", kAdd}, {"10deg", kAdd}, 0);
  EXPECT_EQ(animations.Apply("", "rotate"), "5deg");
}

TEST(InterpolationTest, Scales) {
  EXPECT_EQ(Between("scale", "2 30 400", "10 110 1200", 0.125), "3 40 500");
  EXPECT_EQ(Between("scale", "none", "4 3 2", 0.5), "2.5 2 1.5");
  EXPECT_EQ(Between("scale", "none", "none", 0.5), "none");
  EXPECT_EQ(Between("scale", "2", "4", 0.5), "3");

  // As css/css-transforms/animation/scale-composition.html of
  // web-platform-tests has them.
  EXPECT_EQ(OnTopOf("2 1", "scale", {"3 1", kAdd}, {"4 1", kAdd}, 0.5), "7 1");
  EXPECT_EQ(OnTopOf("1 2 3", "scale", {"4 5 6", kAdd}, {"7 8 9"}, 0.25),
            "4.75 9.5 15.75");
  EXPECT_EQ(OnTopOf("none", "scale", {"none", kAdd}, {"1.5 1"}, 0), "1");
  EXPECT_EQ(OnTopOf("2", "scale", {}, {"4"}, 0.5), "3");
}

TEST(InterpolationTest, Translations) {
  EXPECT_EQ(Between("translate", "10px", "30px 20px 8px", 0.5),
            "20px 10px 4px");
  EXPECT_EQ(Between("translate", "none", "100px", 0.25), "25px");
  EXPECT_EQ(Between("translate", "none", "none", 0.25), "none");

  // As css/css-transforms/animation/translate-composition.html of
  // web-platform-tests has them.
  EXPECT_EQ(OnTopOf("100px 200px 300px", "translate", {"-50px 50%", kAdd},
                    {"100%", kAdd}, 0.25),
            "calc(25% + 62.5px) calc(37.5% + 200px) 300px");
  EXPECT_EQ(OnTopOf("none", "translate", {"none", kAdd}, {"100px", kAdd}, 0),
            "0px");
  EXPECT_EQ(OnTopOf("80px 20px", "translate", {"none", kAdd}, {"0px 40px 60px"},
                    0.25),
            "60px 25px 15px");
}

TEST(InterpolationTest, Positions) {
  EXPECT_EQ(Between("object-position", "initial", "left top", 0.25),
            "37.5% 37.5%");
  EXPECT_EQ(Between("object-position", "20px 20px", "100px 100px", 0.25),
            "40px 40px");
  EXPECT_EQ(Between("object-position", "right 10px bottom 10%", "left top", 0),
            "calc(100% - 10px) 90%");
  EXPECT_EQ(Between("perspective-origin", "0% 10px", "right 30px", 0.5),
            "50% 20px");
  EXPECT_EQ(Between("offset-anchor", "auto", "10px 10px", 0.4), "auto");
  EXPECT_EQ(Between("offset-anchor", "auto", "10px 10px", 0.6), "10px 10px");
  EXPECT_EQ(Between("offset-position", "normal", "10px 10px", 0.4), "normal");
  EXPECT_EQ(Between("offset-position", "0px 10px", "10px 20px", 0.5),
            "5px 15px");
  EXPECT_EQ(Between("transform-origin", "top left", "bottom right", 0.25),
            "25% 25%");
  EXPECT_EQ(Between("transform-origin", "0px 0px 10px", "10px 20px", 0.5),
            "5px 10px 5px");
}

TEST(InterpolationTest, PositionsOfLayers) {
  EXPECT_EQ(Between("background-position-x", "left", "right", 0.25), "25%");
  EXPECT_EQ(Between("background-position-y", "bottom 10px", "top 10px", 0.5),
            "50%");
  EXPECT_EQ(Between("-webkit-mask-position-x", "0px, 10px", "20px", 0.5),
            "10px, 15px");
  // Both lists repeat up to the lowest common multiple of their lengths.
  EXPECT_EQ(
      Between("background-position-x", "0px, 10px", "0px, 10px, 20px", 0.5),
      "0px, 10px, 10px, 5px, 5px, 15px");
  EXPECT_EQ(OnTopOf("10px, 20px", "background-position-x", {"1px", kAdd},
                    {"3px", kAdd}, 0.5),
            "12px, 22px");
  EXPECT_EQ(OnTopOf("right 10px", "background-position-x", {}, {"0px"}, 0.5),
            "calc(50% - 5px)");
}

TEST(InterpolationTest, SizesOfLayers) {
  // As css/css-backgrounds/animations/background-size-interpolation.html and
  // background-size-composition.html of web-platform-tests have them.
  EXPECT_EQ(Between("background-size", "0px 0px, contain", "40px 80px, contain",
                    0.25),
            "10px 20px, contain");
  EXPECT_EQ(
      Between("background-size", "0px 0px, contain", "40px 40px, cover", 0.4),
      "0px 0px, contain");
  EXPECT_EQ(Between("background-size", "auto 10px", "auto 20px", 0.5),
            "auto 15px");
  EXPECT_EQ(Between("background-size", "10px 10px", "20px 20px", -2),
            "0px 0px");
  EXPECT_EQ(OnTopOf("40px 40px", "mask-size", {"60px 60px, 260px 260px", kAdd},
                    {"160px 160px", kAdd}, 0.25),
            "125px 125px, 275px 275px");
  EXPECT_EQ(
      OnTopOf("10px 10px", "background-size", {}, {"20px 20px, 0px 0px"}, 0.25),
      "12.5px 12.5px, 7.5px 7.5px");
  // Another keyword underneath gives way.
  EXPECT_EQ(OnTopOf("contain", "background-size", {"100px 150px", kAdd},
                    {"200px 250px"}, 0.25),
            "125px 175px");
}

TEST(InterpolationTest, Radii) {
  EXPECT_EQ(Between("border-top-left-radius", "20px", "30px 50px", 0.5),
            "25px 35px");
  EXPECT_EQ(Between("border-top-left-radius", "10px", "20px", -2), "0px");
  EXPECT_EQ(OnTopOf("10px", "border-bottom-right-radius", {}, {"20px"}, 0.5),
            "15px");
}

TEST(InterpolationTest, Dashes) {
  EXPECT_EQ(Between("stroke-dasharray", "10px 20px", "30px", 0.5),
            "20px, 25px");
  EXPECT_EQ(Between("stroke-dasharray", "10px", "20px", -2), "0px");
  EXPECT_EQ(Between("stroke-dasharray", "none", "20px", 0.4), "none");
  EXPECT_EQ(Between("stroke-dasharray", "none", "20px", 0.6), "20px");
  // The result of a calculation with numbers is no length, which keeps the
  // whole list from going over.
  const std::string number = TestAnimations().Apply(
      "stroke-dasharray:5px calc(10)", "stroke-dasharray");
  EXPECT_NE(number, "none");
  EXPECT_EQ(Between("stroke-dasharray", "5px calc(10)", "20px", 0.4), number);
  EXPECT_EQ(Between("stroke-dasharray", "5px calc(10)", "20px", 0.6), "20px");
  EXPECT_EQ(Between("stroke-dasharray", "20px", "calc(10)", 0.4), "20px");
  // They do not add up.
  EXPECT_EQ(
      OnTopOf("10px", "stroke-dasharray", {"20px", kAdd}, {"30px", kAdd}, 0.5),
      "25px");
  EXPECT_EQ(OnTopOf("10px", "stroke-dasharray", {}, {"30px"}, 0.5), "20px");
}

TEST(InterpolationTest, Clips) {
  // As css/css-masking/animations/clip-interpolation.html and
  // clip-composition.html of web-platform-tests have them.
  EXPECT_EQ(Between("clip", "rect(0px, 75px, 80px, 10px)",
                    "rect(0px, 100px, 90px, 5px)", 0.25),
            "rect(0px, 81.25px, 82.5px, 8.75px)");
  EXPECT_EQ(Between("clip", "rect(auto, 0px, auto, 10px)",
                    "rect(auto, 50px, auto, 20px)", 0.5),
            "rect(auto, 25px, auto, 15px)");
  EXPECT_EQ(Between("clip", "rect(auto, 0px, auto, 10px)",
                    "rect(auto, 50px, 50px, auto)", 0.4),
            "rect(auto, 0px, auto, 10px)");
  EXPECT_EQ(Between("clip", "auto", "rect(0px, 50px, 50px, 0px)", 0.4), "auto");
  EXPECT_EQ(OnTopOf("rect(0px, 10px, 20px, 30px)", "clip",
                    {"rect(40px, 50px, 60px, 70px)", kAdd},
                    {"rect(140px, 150px, 160px, 170px)", kAdd}, 0.25),
            "rect(65px, 85px, 105px, 125px)");
  EXPECT_EQ(OnTopOf("rect(50px, 50px, 50px, 50px)", "clip",
                    {"rect(50px, auto, auto, 50px)", kAdd},
                    {"rect(100px, auto, auto, 100px)", kAdd}, 0.25),
            "rect(62.5px, auto, auto, 62.5px)");
}

TEST(InterpolationTest, RotationsAlongAPath) {
  // As css/motion/animation/offset-rotate-interpolation.html and
  // offset-rotate-composition.html of web-platform-tests have them.
  EXPECT_EQ(Between("offset-rotate", "100deg", "180deg", -1), "20deg");
  EXPECT_EQ(Between("offset-rotate", "auto 45deg", "auto 125deg", 0.125),
            "auto 55deg");
  EXPECT_EQ(Between("offset-rotate", "auto 100deg", "reverse", 0.125),
            "auto 110deg");
  EXPECT_EQ(Between("offset-rotate", "auto 10deg", "20deg", 0.4), "auto 10deg");
  EXPECT_EQ(
      OnTopOf("20deg", "offset-rotate", {"10deg", kAdd}, {"20deg", kAdd}, 0.5),
      "35deg");
  EXPECT_EQ(OnTopOf("auto 20deg", "offset-rotate", {"10deg", kAdd},
                    {"20deg", kAdd}, 0.5),
            "15deg");
  EXPECT_EQ(OnTopOf("auto 20deg", "offset-rotate", {}, {"auto 40deg"}, 0.5),
            "auto 30deg");
}

TEST(InterpolationTest, Paints) {
  EXPECT_EQ(Between("fill", "black", "orange", 0.3), "rgb(77, 50, 0)");
  EXPECT_EQ(Between("stroke", "none", "red", 0.4), "none");
  EXPECT_EQ(Between("stroke", "none", "red", 0.6), "rgb(255, 0, 0)");
  EXPECT_EQ(Between("fill", "context-stroke", "red", 0.4), "context-stroke");
}

TEST(InterpolationTest, Zooms) {
  EXPECT_EQ(Between("zoom", "1", "3", 0.5), "2");
  EXPECT_EQ(Between("zoom", "100%", "200%", 0.5), "1.5");
  EXPECT_EQ(Between("zoom", "normal", "3", 0.5), "2");
}

TEST(InterpolationTest, ListsOfAZoomedElement) {
  TestAnimations animations;
  animations.Add("translate", {"10px"}, {"30px"}, 0.5);
  animations.Add("border-top-left-radius", {}, {"30px"}, 0.5);
  animations.Add("clip", {}, {"rect(1px, 2px, 3px, 4px)"}, 0);
  constexpr std::string_view kDeclarations =
      "zoom:2;border-top-left-radius:10px;clip:rect(5px, 6px, 7px, 8px)";
  EXPECT_EQ(animations.Apply(kDeclarations, "translate"), "20px");
  EXPECT_EQ(animations.Apply(kDeclarations, "border-top-left-radius"), "20px");
  EXPECT_EQ(animations.Apply(kDeclarations, "clip"),
            "rect(5px, 6px, 7px, 8px)");
}

TEST(InterpolationTest, KeywordsGoOverHalfway) {
  EXPECT_EQ(Between("visibility", "visible", "collapse", 0.4), "visible");
  EXPECT_EQ(Between("position", "static", "relative", 0.4), "static");
  EXPECT_EQ(Between("position", "static", "relative", 0.5), "relative");
  EXPECT_EQ(Between("position", "static", "relative", -1), "static");
  EXPECT_EQ(Between("position", "static", "relative", 2), "relative");
}

TEST(InterpolationTest, NumberAndKeywordGoOverHalfway) {
  // It takes two numbers to go by numbers.
  EXPECT_EQ(Between("column-count", "auto", "4", 0.4), "auto");
  EXPECT_EQ(Between("column-count", "auto", "4", 0.6), "4");
  EXPECT_EQ(Between("column-count", "2", "4", 0.5), "3");
}

TEST(InterpolationTest, KeywordsOfEveryProperty) {
  CascadeOptions options;
  const scoped_refptr<const ComputedStyle> parent_style =
      TestStyle("opacity:0.5;orphans:6");
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();

  TestAnimations animations;
  animations.Add("opacity", {"inherit"}, {"initial"}, 0.5);
  animations.Add("orphans", {"unset"}, {"initial"}, 0.5);
  EXPECT_EQ(animations.Apply("", "opacity", options), "0.75");
  EXPECT_EQ(animations.Apply("", "orphans", options), "4");
  EXPECT_TRUE(parent_style->ChildHasExplicitInheritance());
}

TEST(InterpolationTest, InheritOfTheRootElement) {
  // It has no parent to go by, so that `inherit` is a keyword like others.
  TestAnimations animations;
  animations.Add("opacity", {"inherit"}, {"0"}, 0.4);
  EXPECT_EQ(animations.Apply("opacity:0.5", "opacity"), "1");
}

TEST(InterpolationTest, RevertGoesBackToTheRules) {
  TestAnimations animations;
  animations.Add("opacity", {"revert-layer"}, {"1"}, 0.5);
  EXPECT_EQ(animations.Apply("opacity:0.5", "opacity"), "0.75");

  TestAnimations to_user;
  to_user.Add("opacity", {"revert"}, {"0"}, 0.5);
  EXPECT_EQ(to_user.Apply("opacity:0.2", "opacity"), "0.5");
}

TEST(InterpolationTest, RevertGoesBackToQuirkyEms) {
  TestAnimations animations;
  animations.Add("margin-top", {"40px"}, {"revert"}, 0.5);
  TestCascade cascade;
  cascade.Add("font-size:10px;margin-top:2__qem", CascadeOrigin::kUserAgent);
  cascade.Add("margin-top:0");
  cascade.ApplyWith(animations.active());
  EXPECT_EQ(cascade.ComputedValue("margin-top"), "30px");
}

TEST(InterpolationTest, FallbacksOfAnchorFunctions) {
  TestAnimations animations;
  animations.Add("top", {"anchor(top, 10px)"}, {"30px"}, 0.5);
  animations.Add("left", {"calc(anchor(left, anchor(right, 10px)) * 2 + 4px)"},
                 {"revert-layer"}, 0.5);
  animations.Add("right", {"anchor(right)"}, {"30px"}, 0.25);
  // No `auto` goes over into it, so it holds.
  animations.Add("bottom", {"anchor(top, 10px)"}, {"auto"}, 0.25);
  constexpr std::string_view kRules = "left:anchor(--a left, 6px)";
  EXPECT_EQ(animations.Apply(kRules, "top"), "20px");
  EXPECT_EQ(animations.Apply(kRules, "left"), "15px");
  EXPECT_EQ(animations.Apply(kRules, "right"), "auto");
  EXPECT_EQ(animations.Apply(kRules, "bottom"), "10px");
}

TEST(InterpolationTest, References) {
  TestAnimations animations;
  animations.Add("opacity", {"var(--from)"}, {"var(--none, 1)"}, 0.5);
  animations.Add("order", {"var(--none)"}, {"4"}, 0.5);
  EXPECT_EQ(animations.Apply("--from:0.5", "opacity"), "0.75");
  // One that is invalid at computed-value time is as `unset`.
  EXPECT_EQ(animations.Apply("order:9", "order"), "2");
}

TEST(InterpolationTest, CustomProperties) {
  TestAnimations animations;
  animations.Add("--x", {"0"}, {"1"}, 0.6);
  EXPECT_EQ(animations.Apply("--x:0.5", "--x"), "1");
  EXPECT_EQ(animations.Apply("--x:0.5;opacity:calc(var(--x) / 2)", "opacity"),
            "0.5");
}

TEST(InterpolationTest, CustomPropertiesInACircle) {
  TestAnimations animations;
  animations.Add("--x", {"var(--y)"}, {"var(--y)"}, 0);
  EXPECT_EQ(animations.Apply("--x:1;--y:var(--x)", "--y"), kNoValue);
}

TEST(InterpolationTest, AddsToWhatIsUnderneath) {
  TestAnimations animations;
  animations.Add("order", {"1", kAdd}, {"3", kAdd}, 0.5);
  EXPECT_EQ(animations.Apply("order:10", "order"), "12");

  animations.Add("order", {"5", kAdd}, {"5", kAdd}, 0.5);
  EXPECT_EQ(animations.Apply("order:10", "order"), "17");

  animations.Add("order", {"1"}, {"1"}, 0.5);
  EXPECT_EQ(animations.active().Stacks()[0].size(), 1u);
  EXPECT_EQ(animations.Apply("order:10", "order"), "1");
}

TEST(InterpolationTest, OneKeyframeReplacesAndOneAdds) {
  // The part of what is underneath grows along with the keyframe that adds.
  TestAnimations animations;
  animations.Add("order", {"0"}, {"10", kAdd}, 0.5);
  EXPECT_EQ(animations.Apply("order:20", "order"), "15");
}

TEST(InterpolationTest, NeutralKeyframes) {
  TestAnimations animations;
  animations.Add("opacity", {}, {"1"}, 0.5);
  EXPECT_EQ(animations.Apply("opacity:0.2", "opacity"), "0.6");

  // A keyword has no value to add to.
  TestAnimations keywords;
  keywords.Add("position", {}, {"relative"}, 0.4);
  EXPECT_EQ(keywords.Apply("position:absolute", "position"), "absolute");
  TestAnimations later;
  later.Add("position", {}, {"relative"}, 0.6);
  EXPECT_EQ(later.Apply("position:absolute", "position"), "relative");
}

TEST(InterpolationTest, NeutralKeyframeOverAnotherAnimation) {
  TestAnimations animations;
  animations.Add("order", {"4"}, {"4"}, 0);
  animations.Add("order", {}, {"8"}, 0.5);
  EXPECT_EQ(animations.Apply("order:100", "order"), "6");
}

TEST(InterpolationTest, ImportantRulesWin) {
  TestAnimations animations;
  animations.Add("order", {"1"}, {"1"}, 0);
  EXPECT_EQ(animations.Apply("order:10 !important", "order"), "10");
  EXPECT_EQ(animations.Apply("order:10", "order"), "1");
}

TEST(InterpolationTest, ImportantRuleGoesBackToTheRuleBefore) {
  // Not to the animation, which is no rule.
  TestAnimations animations;
  animations.Add("order", {"1"}, {"1"}, 0);
  TestCascade cascade;
  cascade.Add("order:5");
  cascade.Add("order:revert-rule !important");
  cascade.ApplyWith(animations.active());
  EXPECT_EQ(cascade.ComputedValue("order"), "5");
}

TEST(InterpolationTest, OthersGoByTheAnimatedValue) {
  TestAnimations animations;
  animations.Add("font-size", {"40px"}, {"20px"}, 0);
  EXPECT_EQ(animations.Apply("font-size:10px;width:2em", "width"), "80px");

  TestAnimations color;
  color.Add("color", {"rgb(1, 2, 3)"}, {"red"}, 0);
  EXPECT_EQ(color.Apply("color:blue;border-top-color:currentcolor",
                        "border-top-color"),
            "rgb(1, 2, 3)");
}

TEST(InterpolationTest, LineHeightUnitsOfAnAnimatedElement) {
  // lh goes by the animated font and line height, not by those before.
  TestAnimations animations;
  animations.Add("font-size", {"40px"}, {"20px"}, 0);
  EXPECT_EQ(animations.Apply("font-size:10px;line-height:2;width:1lh", "width"),
            "80px");
}

TEST(InterpolationTest, ZoomOfAnAnimatedElement) {
  // A zoom has the cascade look at its declarations once more, among which the
  // animations stay.
  TestAnimations animations;
  animations.Add("zoom", {"2"}, {"2"}, 0);
  animations.Add("order", {"3"}, {"3"}, 0);
  EXPECT_EQ(animations.Apply("order:1", "zoom"), "2");
  EXPECT_EQ(animations.Apply("order:1", "order"), "3");
  EXPECT_EQ(animations.Apply("width:10px", "width"), "10px");
}

TEST(InterpolationTest, LogicalPropertiesOfAnAnimatedElement) {
  TestAnimations animations;
  animations.Add("inline-size", {"10px"}, {"10px"}, 0);
  EXPECT_EQ(animations.Apply("height:5px;writing-mode:vertical-rl", "height"),
            "10px");
}

TEST(InterpolationTest, PropertiesOfAnimationsAreLeftAsTheyAre) {
  TestAnimations animations;
  animations.Add("--name", {"b"}, {"b"}, 0);
  EXPECT_EQ(
      animations.Apply("--name:a;animation-name:var(--name)", "animation-name"),
      "a");
}

}  // namespace mitto
