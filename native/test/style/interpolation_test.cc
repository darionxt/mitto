// How the values of two keyframes go over into each other, and how the
// animations of an element add up in its cascade.

#include "mitto/style/interpolation/interpolation.h"

#include <algorithm>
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
#include "mitto/css/css_shape_values.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/interpolation/interpolable_value.h"
#include "mitto/style/interpolation/shape_interpolation_functions.h"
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

  // Those of the element's transitions are next.
  void BeginTransitions() { active_.BeginTransitions(); }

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

std::string Times(int count, std::string_view text) {
  std::string result;
  for (int i = 0; i < count; ++i) {
    result += text;
  }
  return result;
}

// The rule that registers `--x`.
std::string Registering(std::string_view syntax,
                        std::string_view initial_value,
                        std::string_view inherits = "false") {
  return base::StrCat({"@property --x { syntax: \"", syntax, "\"; inherits: ",
                       inherits, "; initial-value: ", initial_value, " }"});
}

// `--x` of an element without any rule, whose initial value is what the
// keyframes add to.
std::string RegisteredBetween(std::string_view syntax,
                              std::string_view initial_value,
                              TestKeyframe start,
                              TestKeyframe end,
                              double fraction) {
  const std::string properties = Registering(syntax, initial_value);
  TestAnimations animations;
  animations.Add("--x", start, end, fraction);
  return animations.Apply("", "--x", {.properties = properties});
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

  // As css/css-animations/animate-with-background-color-oklch-002.html, whose
  // first color is no oklab() in Chrome.
  TestAnimations oklch;
  oklch.Add("background-color", {}, {"oklch(45% 0.2 264)"}, 0);
  EXPECT_EQ(oklch.Apply("background-color:red", "background-color"),
            "rgb(255, 0, 0)");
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

// As the files of css/css-masking/animations/ of web-platform-tests have them.
TEST(InterpolationTest, BasicShapes) {
  struct Case {
    std::string_view start;
    std::string_view end;
    double fraction;
    std::string_view value;
  };
  static constexpr Case kCases[] = {
      {"circle(100% at 0% 0%)", "circle(50% at 25% 25%)", 0.3,
       "circle(85% at 7.5% 7.5%)"},
      {"circle(25% at right 5% bottom 15px)",
       "circle(45% at right 25% bottom 35px)", 0.25,
       "circle(30% at 90% calc(100% - 20px))"},
      {"ellipse(100% 100% at 0% 0%)", "ellipse(50% 50% at 25% 25%)", 1.5,
       "ellipse(25% 25% at 37.5% 37.5%)"},
      {"inset(100%)", "inset(120%)", -0.3, "inset(94%)"},
      {"polygon(0px 0px, 25px 25px, 50px 50px)",
       "polygon(25px 25px, 50px 50px, 75px 75px)", 0.6,
       "polygon(15px 15px, 40px 40px, 65px 65px)"},
      {"polygon(0px 0px, 100px 0px, 100px 100px)",
       "polygon(round 20px, 0px 0px, 100px 0px, 100px 100px)", 0.5,
       "polygon(round 10px, 0px 0px, 100px 0px, 100px 100px)"},
      // Each rectangle is an inset().
      {"rect(auto auto auto auto)", "rect(80% 20% 20% 80%)", 0.125,
       "inset(10%)"},
      {"xywh(5px 5px 100% 100%)", "inset(15px)", 0.5,
       "inset(10px calc(0% + 5px) calc(0% + 5px) 10px)"},
      // The box has to be the same one.
      {"circle(10px) margin-box", "circle(30px) margin-box", 0.4,
       "circle(18px) margin-box"},
      {"circle(10px)", "circle(30px) content-box", 0.4, "circle(10px)"},
      {"circle(10px)", "circle(30px) content-box", 0.5,
       "circle(30px) content-box"},
      // What does not go over.
      {"polygon(evenodd, 0px 0px, 25px 25px)", "polygon(25px 25px, 50px 50px)",
       0.4, "polygon(evenodd, 0px 0px, 25px 25px)"},
      {"circle(10px)", "ellipse(10px 10px)", 0.4, "circle(10px)"},
      {"circle(10px)", "circle(farthest-side)", 0.4, "circle(10px)"},
      {"none", "circle(10px)", 0.4, "none"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.start);
    EXPECT_EQ(Between("clip-path", test.start, test.end, test.fraction),
              test.value);
  }
}

TEST(InterpolationTest, ShapesAddToWhatIsUnderneath) {
  // As css/css-masking/animations/clip-path-composition.html has them.
  EXPECT_EQ(OnTopOf("circle(100px at 25px 25%)", "clip-path",
                    {"circle(10px at 25px 75%)", kAdd},
                    {"circle(50px at 50px center)", kAdd}, 0.3),
            "circle(122px at 57.5px 92.5%)");
  EXPECT_EQ(OnTopOf("ellipse(10px 20px at 30px 40px)", "clip-path",
                    {"ellipse(40px 30px at 20px 10px)"},
                    {"ellipse(40px 30px at 20px 10px)", kAdd}, 0.6),
            "ellipse(46px 42px at 38px 34px)");
  EXPECT_EQ(OnTopOf("ellipse(25px 75%)", "clip-path", {"ellipse()", kAdd},
                    {"ellipse(closest-side farthest-side)", kAdd}, 0.25),
            "ellipse()");
  EXPECT_EQ(OnTopOf("circle(60% at 10% 30%)", "clip-path", {},
                    {"circle(40% at 20% 20%)"}, 0.3),
            "circle(54% at 13% 27%)");
}

TEST(InterpolationTest, ShapesOfOtherProperties) {
  EXPECT_EQ(Between("shape-outside", "circle(10px)", "circle(30px)", 0.5),
            "circle(20px)");
  EXPECT_EQ(Between("offset-path", "circle(10px)", "circle(30px)", 0.5),
            "circle(20px)");
  EXPECT_EQ(Between("object-view-box", "xywh(0px 10px 20px 30px)",
                    "xywh(10px 20px 30px 40px)", 0.5),
            "inset(15px calc(100% - 30px) calc(100% - 50px) 5px)");
  EXPECT_EQ(Between("object-view-box", "none", "inset(20px)", 0.4), "none");
}

// As css/css-masking/animations/clip-path-interpolation-shape.html and
// clip-path-interpolation-shape-control-points.html have them.
TEST(InterpolationTest, CommandsOfShapes) {
  struct Case {
    std::string_view start;
    std::string_view end;
    double fraction;
    std::string_view value;
  };
  static constexpr Case kCases[] = {
      {"shape(from 5px 5px, line to 10px 10%)",
       "shape(from -5px 5px, line to 20px 20%)", 0.6,
       "shape(from -1px 5px, line to 16px 16%)"},
      {"shape(from 5% 5px, hline to 5%, vline to -5px, close)",
       "shape(from 15% 15px, hline to 25%, vline to -15px, close)", 0.5,
       "shape(from 10% 10px, hline to 15%, vline to -10px, close)"},
      {"shape(from 5% 5px, curve by 10% 10px with 0% 80px)",
       "shape(from 15% 15px, curve by 20% 0px with 10% 60px)", 0.5,
       "shape(from 10% 10px, curve by 15% 5px with 5% 70px)"},
      // Control points from one origin, which each kind of command has.
      {"shape(from 0px 0px, curve to 100% 50% with 20px 30px from origin / "
       "40px 50px)",
       "shape(from 0px 0px, curve to 100% 50% with 20px 30px / 40px 150px from "
       "origin)",
       0.5,
       "shape(from 0px 0px, curve to 100% 50% with 20px 30px / 40px 100px)"},
      {"shape(from 0px 0px, smooth to 100% 50% with 20px 50px from start)",
       "shape(from 0px 0px, smooth to 100% 50% with 20px 150px from start)",
       0.5,
       "shape(from 0px 0px, smooth to 100% 50% with 20px 100px from start)"},
      // What does not go over.
      {"shape(from 10px 10px, move to 10% 10%)", "shape(from 10px 10px, close)",
       0.4, "shape(from 10px 10px, move to 10% 10%)"},
      {"shape(from 0px 0px, line to 10px 10px)",
       "shape(from 0px 0px, line by 10px 10px)", 0.4,
       "shape(from 0px 0px, line to 10px 10px)"},
      {"shape(from 0px 0px, line to 10px 10px)",
       "shape(from 1px 1px, line to 20px 20px) content-box", 0.4,
       "shape(from 0px 0px, line to 10px 10px)"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.start);
    EXPECT_EQ(Between("clip-path", test.start, test.end, test.fraction),
              test.value);
  }
}

// As css/motion/animation/offset-path-interpolation-00*.html and
// svg/path/property/d-interpolation-relative-absolute.svg have them.
TEST(InterpolationTest, Paths) {
  struct Case {
    std::string_view start;
    std::string_view end;
    double fraction;
    std::string_view value;
  };
  static constexpr Case kCases[] = {
      {"path('M 20 70')", "path('M 100 30')", 0.125, "path(\"M 30 65\")"},
      {"path('M 20 10 C 32 42 52 62 120 2200')",
       "path('M 20 10 C 40 50 60 70 200 3000')", 0.125,
       "path(\"M 20 10 C 33 43 53 63 130 2300\")"},
      {"path('M 50 60 H 70')", "path('M 10 140 H 270')", 0.875,
       "path(\"M 15 130 H 245\")"},
      // Two of relative commands are one, and one is of absolute ones.
      {"path('m 20 10 q 12 32 100 2190')", "path('M 20 10 Q 40 50 200 3000')",
       0.125, "path(\"M 20 10 Q 33 43 130 2300\")"},
      {"path('m 10 20 l 40 50 z l 40 60 z m 60 70 l 90 60 z t 70 130')",
       "path('M 210 220 L 170 190 Z L 90 120 Z M 110 130 L 200 230 Z T 220 "
       "220')",
       -1,
       "path(\"M -190 -180 L -70 -50 Z L 10 40 Z M 30 50 L 120 70 Z T 60 "
       "220\")"},
      // What does not go over.
      {"path('M 0 0 H 1 H 2')", "path('M 0 0 H 3')", 0.4,
       "path(\"M 0 0 H 1 H 2\")"},
      {"path('M 10 0 H 11')", "path('M 20 0 V 2')", 0.4,
       "path(\"M 10 0 H 11\")"},
      {"path('M 1 2 L 3 4 Z')", "none", 0.4, "path(\"M 1 2 L 3 4 Z\")"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.start);
    EXPECT_EQ(Between("d", test.start, test.end, test.fraction), test.value);
    EXPECT_EQ(Between("offset-path", test.start, test.end, test.fraction),
              test.value);
  }
  EXPECT_EQ(Between("clip-path", "path(evenodd, 'M 0 0 H 10')",
                    "path(evenodd, 'M 0 0 H 20')", 0.5),
            "path(evenodd, \"M 0 0 H 15\")");
  EXPECT_EQ(Between("clip-path", "path(evenodd, 'M 0 0 H 10')",
                    "path('M 0 0 H 20')", 0.4),
            "path(evenodd, \"M 0 0 H 10\")");
}

TEST(InterpolationTest, PathsOfAStyleIntoShapes) {
  constexpr std::string_view kPath = "clip-path:path('m 0 0 l 40 0 l 0 40 z')";
  TestAnimations animations;
  animations.Add("clip-path", {"inherit"},
                 {"shape(from 0px 0px, line by 80px 0px, line by 0px 80px, "
                  "close)"},
                 0.5);
  // A style's path keeps its relative commands, which its text has none of.
  const scoped_refptr<const ComputedStyle> parent_style = TestStyle(kPath);
  CascadeOptions options;
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();
  EXPECT_EQ(animations.Apply("clip-path:inherit", "clip-path", options),
            "shape(from 0px 0px, line by 60px 0px, line by 0px 60px, close)");

  // One underneath counts as a path() alone, whose commands are absolute.
  TestAnimations neutral;
  neutral.Add("clip-path", {},
              {"shape(from 0px 0px, line by 80px 0px, line by 0px 80px, "
               "close)"},
              0.4);
  EXPECT_EQ(neutral.Apply(kPath, "clip-path"),
            "path(\"M 0 0 L 40 0 L 40 40 Z\")");
}

TEST(InterpolationTest, InheritedShapesAtAnotherZoom) {
  constexpr TestKeyframe kCircle = {"circle(20px)", kAdd};
  TestAnimations animations;
  animations.Add("clip-path", kCircle, kCircle, 0.5);
  TestCascade parent;
  parent.Add("clip-path:circle(20px)");
  parent.ApplyWith(animations.active());
  const scoped_refptr<const ComputedStyle> parent_style = parent.Style();
  CascadeOptions options;
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();
  // Whether the circle has a center, which its text has none of.
  const auto has_center = [&](std::string_view declarations) {
    TestCascade cascade(options);
    cascade.Add(declarations);
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue("clip-path"), "circle(40px)");
    const ShapeInBox shape =
        ShapeInBoxOf(CssPropertyId::kClipPath, *cascade.Style()->ClipPath());
    return To<CssCircleValue>(*shape.shape).Center().x != nullptr;
  };
  EXPECT_TRUE(has_center("clip-path:inherit"));
  EXPECT_FALSE(has_center("zoom:2;clip-path:inherit"));
}

TEST(InterpolationTest, Rays) {
  // As css/motion/animation/offset-path-interpolation-005.html has them.
  EXPECT_EQ(Between("offset-path", "ray(10deg closest-side)",
                    "ray(20deg closest-side)", 1.5),
            "ray(25deg)");
  EXPECT_EQ(Between("offset-path", "ray(10deg farthest-side contain)",
                    "ray(20deg farthest-side contain)", 0.3),
            "ray(13deg farthest-side contain)");
  EXPECT_EQ(Between("offset-path", "ray(0deg closest-corner)",
                    "ray(20deg farthest-side)", 0.4),
            "ray(0deg closest-corner)");
  EXPECT_EQ(Between("offset-path", "ray(0deg)", "path('M 0 0 H 3')", 0.4),
            "ray(0deg)");
}

TEST(InterpolationTest, RaysOfAZoomedElement) {
  // A center in a keyframe takes the element's own zoom twice.
  TestAnimations animations;
  animations.Add("offset-path", {"ray(0deg at 10px 10%)"},
                 {"ray(0deg at 30px 30%)"}, 0.5);
  EXPECT_EQ(animations.Apply("zoom:2", "offset-path"), "ray(0deg at 40px 20%)");
  TestAnimations neutral;
  neutral.Add("offset-path", {}, {"ray(0deg at 30px 30%)"}, 0.5);
  EXPECT_EQ(
      neutral.Apply("zoom:2;offset-path:ray(0deg at 10px 10%)", "offset-path"),
      "ray(0deg at 35px 20%)");

  // The parent's zoom counts once, as any length's.
  const scoped_refptr<const ComputedStyle> parent_style = TestStyle("zoom:2");
  CascadeOptions options;
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();
  EXPECT_EQ(animations.Apply("", "offset-path", options),
            "ray(0deg at 20px 20%)");
}

TEST(InterpolationTest, ShapesOfBorders) {
  // As css/css-borders/border-shape/border-shape-animation.html has them.
  EXPECT_EQ(Between("border-shape", "circle(10px at 10px 10px)",
                    "circle(30px at 30px 30px)", 0.5),
            "circle(20px at 20px 20px)");
  EXPECT_EQ(Between("border-shape",
                    "circle(20px at 10px 20px) circle(10px at 10px 20px)",
                    "circle(40px at 30px 40px) circle(20px at 30px 40px)", 0.5),
            "circle(30px at 20px 30px) circle(15px at 20px 30px)");
  EXPECT_EQ(Between("border-shape", "none", "circle(10px)", 0.4), "none");
}

TEST(InterpolationTest, ShapesOfCorners) {
  // As css/css-borders/corner-shape/corner-shape-interpolation.html has them.
  EXPECT_EQ(Between("corner-top-left-shape", "round", "scoop", 0.5),
            "superellipse(0)");
  EXPECT_EQ(Between("corner-bottom-right-shape", "square", "square", 0.5),
            "superellipse(infinity)");
  EXPECT_EQ(Between("corner-top-right-shape", "round", "bevel", 1),
            "superellipse(0)");
}

TEST(InterpolationTest, ShapesOverNone) {
  struct Case {
    std::string_view property;
    std::string_view end;
  };
  static constexpr Case kCases[] = {
      {"border-shape", "circle(10px)"},      {"clip-path", "circle(10px)"},
      {"clip-path", "path(\"M 0 0 H 10\")"}, {"d", "path(\"M 0 0 H 10\")"},
      {"offset-path", "ray(10deg)"},         {"shape-outside", "circle(10px)"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.property);
    EXPECT_EQ(OnTopOf("none", test.property, {}, {test.end}, 0.4), "none");
    EXPECT_EQ(OnTopOf("none", test.property, {}, {test.end}, 0.6), test.end);
    EXPECT_EQ(
        OnTopOf("none", test.property, {test.end, kAdd}, {test.end, kAdd}, 0.6),
        test.end);
  }
}

// As css/css-backgrounds/animations/box-shadow-interpolation.html and
// box-shadow-composition.html of web-platform-tests have them.
TEST(InterpolationTest, Shadows) {
  constexpr std::string_view kStart = "rgb(100, 100, 100) 10px 20px 30px 40px";
  constexpr std::string_view kEnd = "rgb(200, 200, 200) 20px 40px 60px 80px";
  EXPECT_EQ(Between("box-shadow", kStart, kEnd, 0.5),
            "rgb(150, 150, 150) 15px 30px 45px 60px");
  // The shorter list gets shadows that show nothing.
  EXPECT_EQ(Between("box-shadow", "none", kEnd, 0.5),
            "rgba(200, 200, 200, 0.5) 10px 20px 30px 40px");
  // The blur is of nothing less than 0.
  EXPECT_EQ(Between("text-shadow", "rgb(100, 100, 100) 10px 10px 10px",
                    "rgb(100, 100, 100) 20px 20px 20px", -2),
            "rgb(100, 100, 100) -10px -10px 0px");
  // One within the box and one outside do not go over.
  EXPECT_EQ(Between("box-shadow", "rgb(1, 2, 3) 1px 2px 3px 4px inset",
                    "rgb(1, 2, 3) 1px 2px 3px 4px", 0.4),
            "rgb(1, 2, 3) 1px 2px 3px 4px inset");

  constexpr std::string_view kUnderneath = "rgb(10, 20, 30) 1px 2px 3px 4px";
  EXPECT_EQ(
      OnTopOf(kUnderneath, "box-shadow", {kStart, kAdd}, {kEnd, kAdd}, 0.5),
      "rgb(10, 20, 30) 1px 2px 3px 4px, "
      "rgb(150, 150, 150) 15px 30px 45px 60px");
  EXPECT_EQ(OnTopOf("rgb(10, 20, 30) 1px 2px 3px 4px, "
                    "rgb(20, 40, 60) 2px 4px 6px 8px",
                    "box-shadow", {kStart, kAdd}, {kEnd}, 0.5),
            "rgb(105, 110, 115) 10.5px 21px 31.5px 42px, "
            "rgba(20, 40, 60, 0.5) 1px 2px 3px 4px, "
            "rgba(100, 100, 100, 0.5) 5px 10px 15px 20px");
  EXPECT_EQ(
      OnTopOf(kUnderneath, "box-shadow", {"rgb(1, 1, 1) 1px 1px", kAccumulate},
              {"rgb(1, 1, 1) 1px 1px", kAccumulate}, 0.5),
      "rgb(11, 21, 31) 2px 3px 3px 4px");
}

TEST(InterpolationTest, ShadowsOfTwoColorSpacesThatAccumulate) {
  // As in Blink, the components add up as they are, in the space of the one
  // underneath.
  constexpr TestKeyframe kOklab = {"oklab(0.4 0.1 0.1) 1px 1px", kAccumulate};
  EXPECT_EQ(OnTopOf("rgb(100, 0, 0) 1px 1px", "box-shadow", kOklab, kOklab, 0),
            "rgb(100, 0, 0) 2px 2px 0px 0px");
  EXPECT_EQ(
      OnTopOf("drop-shadow(rgb(100, 0, 0) 1px 1px)", "filter",
              {"drop-shadow(oklab(0.4 0.1 0.1) 1px 1px)", kAccumulate},
              {"drop-shadow(oklab(0.4 0.1 0.1) 1px 1px)", kAccumulate}, 0),
      "drop-shadow(rgb(100, 0, 0) 2px 2px 0px)");

  // Where a later shadow does not go with the one underneath, the first one
  // stays as it is too.
  constexpr TestKeyframe kTwo = {"red 3px 3px, black 3px 3px", kAccumulate};
  EXPECT_EQ(OnTopOf("oklab(0.4 0.1 0.1) 1px 1px, black 1px 1px inset",
                    "box-shadow", kTwo, kTwo, 0),
            "rgb(255, 0, 0) 3px 3px 0px 0px, rgb(0, 0, 0) 3px 3px 0px 0px");
}

TEST(InterpolationTest, ShadowsOfAZoomedElement) {
  TestAnimations animations;
  animations.Add("box-shadow", {}, {"rgb(1, 2, 3) 30px 30px"}, 0.5);
  animations.Add("filter", {}, {"blur(30px)"}, 0.5);
  constexpr std::string_view kDeclarations =
      "zoom:2;box-shadow:rgb(1, 2, 3) 10px 10px;filter:blur(10px)";
  EXPECT_EQ(animations.Apply(kDeclarations, "box-shadow"),
            "rgb(1, 2, 3) 20px 20px 0px 0px");
  EXPECT_EQ(animations.Apply(kDeclarations, "filter"), "blur(20px)");
}

TEST(InterpolationTest, InheritedFiltersOfAZoomedElement) {
  // In a keyframe, the parent's zoomed pixels count at the element's zoom.
  const scoped_refptr<const ComputedStyle> parent_style =
      TestStyle("filter:blur(10px)");
  CascadeOptions options;
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();
  TestAnimations animations;
  EXPECT_EQ(animations.Apply("zoom:2;filter:inherit", "filter", options),
            "blur(10px)");
  animations.Add("filter", {"inherit"}, {"blur(30px)"}, 0.5);
  EXPECT_EQ(animations.Apply("zoom:2", "filter", options), "blur(17.5px)");
}

// As css/filter-effects/animation/filter-interpolation-00*.html of
// web-platform-tests have them.
TEST(InterpolationTest, Filters) {
  struct Case {
    std::string_view start;
    std::string_view end;
    double fraction;
    std::string_view value;
  };
  static constexpr Case kCases[] = {
      {"none", "blur(10px)", 0.5, "blur(5px)"},
      {"none", "blur(10px)", -1, "blur(0px)"},
      {"brightness(0)", "none", 1.5, "brightness(1.5)"},
      {"brightness(0)", "none", -1, "brightness(0)"},
      {"none", "grayscale(1)", 1.5, "grayscale(1)"},
      {"none", "opacity(0.5) hue-rotate(180deg)", 0.25,
       "opacity(0.875) hue-rotate(45deg)"},
      {"none", "opacity(0.5) hue-rotate(180deg)", -0.5,
       "opacity(1) hue-rotate(-90deg)"},
      {"blur(6px)", "blur(10px) hue-rotate(180deg)", 0.5,
       "blur(8px) hue-rotate(90deg)"},
      {"contrast(50%)", "contrast(100%)", 0.5, "contrast(0.75)"},
      // An amount out of the range counts on the way.
      {"brightness(calc(-1))", "brightness(1)", 0.5, "brightness(0)"},
      {"brightness(calc(-1))", "brightness(1)", 0.75, "brightness(0.5)"},
      {"saturate(calc(-100%))", "saturate(100%)", 0.75, "saturate(0.5)"},
      {"none", "drop-shadow(20px 10px green)", 0.5,
       "drop-shadow(rgba(0, 128, 0, 0.5) 10px 5px 0px)"},
      // What does not go over.
      {"grayscale(0) blur(0px)", "blur(10px)", 0.4, "grayscale(0) blur(0px)"},
      {"url(\"#a\")", "blur(10px)", 0.4, "url(\"#a\")"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.end);
    EXPECT_EQ(Between("filter", test.start, test.end, test.fraction),
              test.value);
    EXPECT_EQ(Between("backdrop-filter", test.start, test.end, test.fraction),
              test.value);
  }
}

TEST(InterpolationTest, FiltersAddToWhatIsUnderneath) {
  EXPECT_EQ(OnTopOf("blur(10px)", "filter", {"blur(40px)", kAdd},
                    {"blur(90px)", kAdd}, 0.5),
            "blur(10px) blur(65px)");
  EXPECT_EQ(OnTopOf("blur(10px)", "filter", {"blur(40px)", kAccumulate},
                    {"blur(90px)", kAccumulate}, 0.5),
            "blur(75px)");
  // Amounts of which 1 changes nothing add up from there.
  EXPECT_EQ(
      OnTopOf("brightness(0.5)", "filter", {"brightness(0.75)", kAccumulate},
              {"brightness(0.75)", kAccumulate}, 0.5),
      "brightness(0.25)");
  EXPECT_EQ(OnTopOf("blur(10px)", "filter", {}, {"blur(20px)"}, 0.5),
            "blur(15px)");
}

TEST(InterpolationTest, KeywordsGoOverHalfway) {
  EXPECT_EQ(Between("visibility", "visible", "collapse", 0.4), "visible");
  EXPECT_EQ(Between("position", "static", "relative", 0.4), "static");
  EXPECT_EQ(Between("position", "static", "relative", 0.5), "relative");
  EXPECT_EQ(Between("position", "static", "relative", -1), "static");
  EXPECT_EQ(Between("position", "static", "relative", 2), "relative");
}

TEST(InterpolationTest, WhatIsShownOnTheWayIsShownAllTheWay) {
  EXPECT_EQ(Between("display", "none", "block", 0), "none");
  EXPECT_EQ(Between("display", "none", "block", 0.1), "block");
  EXPECT_EQ(Between("display", "block", "none", 0.9), "block");
  EXPECT_EQ(Between("display", "block", "none", 1), "none");
  EXPECT_EQ(Between("display", "block", "flex", 0.4), "block");
  EXPECT_EQ(Between("display", "block", "flex", 0.5), "flex");
  EXPECT_EQ(Between("content-visibility", "visible", "hidden", 0.9), "visible");
  EXPECT_EQ(Between("content-visibility", "hidden", "auto", 0.1), "auto");
  EXPECT_EQ(Between("content-visibility", "visible", "auto", 0.4), "visible");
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

TEST(InterpolationTest, TransitionsWinOverImportantRules) {
  TestAnimations animations;
  animations.BeginTransitions();
  animations.Add("order", {"1"}, {"1"}, 0);
  EXPECT_EQ(animations.Apply("order:10 !important", "order"), "1");
}

// As grid-template-columns-interpolation.html in css/css-grid/animation of
// web-platform-tests has them.
TEST(InterpolationTest, GridTracks) {
  struct Case {
    std::string_view start;
    std::string_view end;
    double fraction;
    std::string_view value;
  };
  constexpr Case kCases[] = {
      {"10px 20px 30px", "20px 30px 40px", 0.4, "14px 24px 34px"},
      {"10px 20px", "20% 40px", 0.4, "calc(8% + 6px) 28px"},
      {"1fr 1fr", "2fr 3fr", 0.6, "1.6fr 2.2fr"},
      {"minmax(10px, 1fr)", "minmax(20px, 2fr)", 0.4, "minmax(14px, 1.4fr)"},
      {"fit-content(10px)", "fit-content(20px)", 0.4, "fit-content(14px)"},
      {"repeat(2, 1fr 10px)", "repeat(2, 2fr 20px)", 0.4,
       "repeat(2, 1.4fr 14px)"},
      // A track that does not go over changes halfway, and only that one.
      {"1fr 1fr 1fr", "2fr auto 2fr", 0.4, "1.4fr 1fr 1.4fr"},
      {"1fr 1fr 1fr", "2fr auto 2fr", 0.6, "1.6fr auto 1.6fr"},
      {"auto auto", "auto min-content", 0.4, "auto auto"},
      {"minmax(20px, 2fr)", "minmax(30px, auto)", 0.6, "minmax(26px, auto)"},
      {"10px 10px", "1fr fit-content(20px)", 0.4, "10px 10px"},
      {"10px 10px", "1fr fit-content(20px)", 0.6, "1fr fit-content(20px)"},
      // The names of the lines do too.
      {"1fr [a b] 1fr [d] 1fr", "2fr [c] auto 2fr", 0.4,
       "1.4fr [a b] 1fr [d] 1.4fr"},
      {"1fr [a b] 1fr [d] 1fr", "2fr [c] auto 2fr", 0.6,
       "1.6fr [c] auto 1.6fr"},
      // No track of these goes over.
      {"10px 20px 30px", "20px 30px", 0.4, "10px 20px 30px"},
      {"10px 20px 30px", "20px 30px", 0.6, "20px 30px"},
      {"none", "20px 30px", 0.4, "none"},
      {"1fr repeat(2, 1fr 10px)", "2fr repeat(3, 2fr 20px)", 0.4,
       "1fr repeat(2, 1fr 10px)"},
      {"1fr 1fr", "repeat(2, 2fr)", 0.4, "1fr 1fr"},
      {"10px repeat(auto-fill, 20px)", "20px repeat(auto-fill, 40px)", 0.4,
       "10px repeat(auto-fill, 20px)"},
      {"subgrid [a]", "subgrid [b]", 0.4, "subgrid [a]"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.end);
    EXPECT_EQ(
        Between("grid-template-columns", test.start, test.end, test.fraction),
        test.value);
    EXPECT_EQ(
        Between("grid-template-rows", test.start, test.end, test.fraction),
        test.value);
  }
}

// As grid-template-columns-composition.html and the tests of neutral keyframes
// beside it have them.
TEST(InterpolationTest, GridTracksAddToWhatIsUnderneath) {
  constexpr std::string_view kColumns = "grid-template-columns";
  EXPECT_EQ(OnTopOf("50px 10%", kColumns, {"100px 100px", kAdd},
                    {"200px 20%", kAdd}, 0.5),
            "200px calc(20% + 50px)");
  EXPECT_EQ(
      OnTopOf("1fr 1fr", kColumns, {"1fr 2fr", kAdd}, {"2fr 1fr", kAdd}, 0.5),
      "2.5fr 2.5fr");
  EXPECT_EQ(OnTopOf("1fr", kColumns, {"1fr", kAdd}, {"3fr"}, 0.5), "2.5fr");
  // A track that does not go with the one underneath takes its place, with the
  // names of the lines.
  EXPECT_EQ(
      OnTopOf("1fr 1fr", kColumns, {"1fr auto", kAdd}, {"3fr 3fr", kAdd}, 0),
      "2fr auto");
  EXPECT_EQ(OnTopOf("[x] 1fr 1fr", kColumns, {"1fr [a b] 1fr [d]", kAdd},
                    {"3fr [c] 3fr", kAdd}, 0),
            "2fr [a b] 2fr [d]");
  EXPECT_EQ(OnTopOf("[x] 1fr 1fr", kColumns, {"1fr [a b] 1fr [d]", kAdd},
                    {"3fr [c] 3fr", kAdd}, 0.5),
            "3fr [c] 3fr");
  EXPECT_EQ(OnTopOf("1fr 1fr 1fr", kColumns, {"1fr 1fr", kAdd},
                    {"3fr 3fr", kAdd}, 0.5),
            "2fr 2fr");
  EXPECT_EQ(OnTopOf("1fr 1fr", kColumns, {"none", kAdd}, {"1fr 1fr", kAdd}, 0),
            "none");

  EXPECT_EQ(OnTopOf("[a] 10px minmax(10px, 1fr)", kColumns, {},
                    {"30px [b] minmax(30px, 3fr)"}, 0.25),
            "[a] 15px minmax(15px, 1.5fr)");
  EXPECT_EQ(OnTopOf("10px fit-content(10px)", kColumns, {},
                    {"30px minmax(30px, 3fr)"}, 0.5),
            "20px minmax(30px, 3fr)");
  EXPECT_EQ(OnTopOf("none", kColumns, {}, {"30px"}, 0.4), "none");
}

// As css/css-gaps/animation of web-platform-tests has them.
TEST(InterpolationTest, ColorsOfGapRules) {
  constexpr std::string_view kColumns = "column-rule-color";
  EXPECT_EQ(Between(kColumns, "black", "red", 0.3), "rgb(77, 0, 0)");
  EXPECT_EQ(
      Between("row-rule-color", "black, red, blue", "red, blue, red", 0.3),
      "rgb(77, 0, 0), rgb(179, 0, 77), rgb(77, 0, 179)");
  // repeat() with a number is as many values as it comes to.
  EXPECT_EQ(Between(kColumns, "repeat(2, red)", "blue", 0.3),
            "rgb(179, 0, 77), rgb(179, 0, 77)");
  // The values of an automatic one go over among each other.
  EXPECT_EQ(
      Between(kColumns, "repeat(auto, red)", "repeat(auto, blue, blue)", 0.3),
      "repeat(auto, rgb(179, 0, 77), rgb(179, 0, 77))");
  EXPECT_EQ(Between(kColumns, "repeat(2, red), repeat(auto, red), red",
                    "blue, blue, repeat(auto, blue), blue", 0.6),
            "rgb(102, 0, 153), rgb(102, 0, 153), "
            "repeat(auto, rgb(102, 0, 153)), rgb(102, 0, 153)");
  EXPECT_EQ(Between(kColumns, "red, repeat(auto, red)",
                    "blue, blue, repeat(auto, blue)", 0.4),
            "rgb(255, 0, 0), repeat(auto, rgb(255, 0, 0))");
  EXPECT_EQ(Between(kColumns, "red, repeat(auto, red)",
                    "blue, repeat(auto, blue), blue", 0.6),
            "rgb(0, 0, 255), repeat(auto, rgb(0, 0, 255)), rgb(0, 0, 255)");

  TestAnimations animations;
  animations.Add(kColumns, {"currentcolor"}, {"rgb(0, 0, 100)"}, 0.5);
  EXPECT_EQ(animations.Apply("color:rgb(100, 0, 0)", kColumns),
            "rgb(50, 0, 50)");
}

TEST(InterpolationTest, ColorsOfGapRulesAddToWhatIsUnderneath) {
  constexpr std::string_view kRows = "row-rule-color";
  EXPECT_EQ(OnTopOf("repeat(2, black, black), red", kRows, {},
                    {"repeat(2, red, red), black"}, 0.5),
            "rgb(128, 0, 0), rgb(128, 0, 0), rgb(128, 0, 0), rgb(128, 0, 0), "
            "rgb(128, 0, 0)");
  EXPECT_EQ(OnTopOf("repeat(auto, black)", kRows, {},
                    {"repeat(auto, red, blue)"}, 0.5),
            "repeat(auto, rgb(128, 0, 0), rgb(0, 0, 128))");
  EXPECT_EQ(OnTopOf("rgb(10, 20, 30)", kRows, {"rgb(1, 2, 3)", kAdd},
                    {"rgb(3, 2, 1)", kAdd}, 0.5),
            "rgb(12, 22, 32)");
  EXPECT_EQ(
      OnTopOf("rgb(10, 20, 30)", kRows, {"repeat(auto, rgb(1, 2, 3))", kAdd},
              {"repeat(auto, rgb(3, 2, 1))", kAdd}, 0.5),
      "repeat(auto, rgb(2, 2, 2))");
  // Unlike for a property of one color, Blink adds the components of two color
  // spaces as they are, of which those in Oklab are next to nothing in sRGB.
  EXPECT_EQ(OnTopOf("rgb(100, 0, 0)", kRows, {}, {"oklab(0.5 0.1 0.1)"}, 0.5),
            "rgb(50, 0, 0)");
}

// As css/css-gaps/animation of web-platform-tests has them.
TEST(InterpolationTest, WidthsOfGapRules) {
  constexpr std::string_view kColumns = "column-rule-width";
  EXPECT_EQ(Between(kColumns, "10px", "20px", 0.3), "13px");
  EXPECT_EQ(Between(kColumns, "thin, thick", "medium, 1em", 0.5), "2px, 10px");
  EXPECT_EQ(Between("row-rule-width", "10px, 20px", "20px, 40px", 0.3),
            "13px, 26px");
  EXPECT_EQ(Between(kColumns, "10px, 20px", "20px, 30px, 40px", 0.5),
            "15px, 25px, 25px, 20px, 20px, 30px");
  EXPECT_EQ(Between(kColumns, "repeat(1, 20px)", "repeat(2, 30px, 30px)", 0.6),
            "26px, 26px, 26px, 26px");
  EXPECT_EQ(
      Between(kColumns, "repeat(auto, 20px)", "repeat(auto, 30px, 30px)", -0.3),
      "repeat(auto, 17px, 17px)");
  EXPECT_EQ(Between(kColumns, "repeat(2, 20px), repeat(auto, 20px), 20px",
                    "30px, 30px, repeat(auto, 30px), 30px", 0.3),
            "23px, 23px, repeat(auto, 23px), 23px");
  EXPECT_EQ(Between(kColumns, "20px, repeat(auto, 20px)",
                    "30px, 30px, repeat(auto, 30px)", 0.4),
            "20px, repeat(auto, 20px)");
  EXPECT_EQ(Between(kColumns, "10px", "20px", -2), "0px");
  // Part of a pixel is lost, with no regard to those of the screen.
  EXPECT_EQ(Between(kColumns, "0px", "1px", 0.9), "0px");
  EXPECT_EQ(Between(kColumns, "10px", "11px", 0.9), "10px");

  // A list repeats up to 1000 values, however many its repeat() asks for.
  const std::string many =
      Between(kColumns, "repeat(100000, 10px, 20px)", "30px", 0.5);
  EXPECT_EQ(std::ranges::count(many, ','), 999);
  EXPECT_TRUE(many.ends_with("20px, 25px"));

  // One with an automatic repeat() does not repeat, and goes over only into one
  // that has as many values before and after it.
  constexpr std::string_view kLong = "repeat(1200, 10px), repeat(auto, 20px)";
  EXPECT_EQ(
      Between(kColumns, kLong, "repeat(1200, 20px), repeat(auto, 40px)", 0.5),
      Times(1200, "15px, ") + "repeat(auto, 30px)");
  EXPECT_EQ(
      Between(kColumns, kLong, "repeat(1100, 20px), repeat(auto, 40px)", 0.4),
      Times(1200, "10px, ") + "repeat(auto, 20px)");
  EXPECT_EQ(Between(kColumns, "repeat(1000, 10px), repeat(auto, 20px)",
                    "repeat(1000, 30px)", 0.4),
            Times(1000, "10px, ") + "repeat(auto, 20px)");
  // Blink makes as many values of this one too.
  constexpr std::string_view kTooMany =
      "repeat(100000, 10px), repeat(auto, 20px)";
  EXPECT_EQ(Between(kColumns, kTooMany,
                    "repeat(100000, 20px), repeat(auto, 40px)", 0.4),
            kTooMany);
}

TEST(InterpolationTest, WidthsOfGapRulesAddToWhatIsUnderneath) {
  constexpr std::string_view kRows = "row-rule-width";
  EXPECT_EQ(OnTopOf("repeat(2, 20px, 20px), repeat(1, 30px)", kRows, {},
                    {"repeat(2, 40px, 40px), repeat(1, 40px)"}, 0.5),
            "30px, 30px, 30px, 30px, 35px");
  EXPECT_EQ(
      OnTopOf("10px", kRows, {"5px, 10px", kAdd}, {"15px, 20px", kAdd}, 0.5),
      "20px, 25px");
  EXPECT_EQ(
      OnTopOf("repeat(auto, 10px)", kRows, {"repeat(auto, 5px, 10px)", kAdd},
              {"repeat(auto, 15px, 20px)", kAdd}, 0.5),
      "repeat(auto, 20px, 25px)");
  EXPECT_EQ(
      OnTopOf("repeat(auto, 10px)", kRows, {"5px", kAdd}, {"15px", kAdd}, 0.5),
      "10px");
  EXPECT_EQ(OnTopOf("repeat(1000, 10px), repeat(auto, 10px)", kRows,
                    {"5px", kAdd}, {"15px", kAdd}, 0.5),
            "10px");
  // Too many to add anything to.
  EXPECT_EQ(OnTopOf("repeat(100000000, 10px), repeat(auto, 10px)", kRows,
                    {"5px", kAdd}, {"15px", kAdd}, 0.5),
            "10px");
}

TEST(InterpolationTest, WidthsOfGapRulesOfAZoomedElement) {
  TestAnimations animations;
  animations.Add("column-rule-width", {}, {"30px"}, 0.5);
  animations.Add("row-rule-width", {"repeat(auto, 10px)"},
                 {"repeat(auto, 30px)"}, 0.5);
  constexpr std::string_view kDeclarations = "zoom:2;column-rule-width:10px";
  EXPECT_EQ(animations.Apply(kDeclarations, "column-rule-width"), "20px");
  // Blink zooms the values of an automatic repeat() twice.
  EXPECT_EQ(animations.Apply(kDeclarations, "row-rule-width"),
            "repeat(auto, 40px)");

  // And those of the parent.
  const scoped_refptr<const ComputedStyle> parent_style =
      TestStyle("zoom:2;column-rule-width:10px");
  CascadeOptions options;
  options.parent_style = parent_style.get();
  options.root_style = parent_style.get();
  TestAnimations inherited;
  inherited.Add("column-rule-width", {"inherit"}, {"inherit"}, 0.5);
  EXPECT_EQ(inherited.Apply("", "column-rule-width", options), "20px");
}

TEST(InterpolationTest, Images) {
  constexpr std::string_view kA = "url(data:,a)";
  constexpr std::string_view kB = "url(data:,b)";
  for (const std::string_view property :
       {"border-image-source", "list-style-image",
        "-webkit-mask-box-image-source", "background-image"}) {
    SCOPED_TRACE(property);
    EXPECT_EQ(Between(property, kA, kB, -0.3), "url(\"data:,a\")");
    EXPECT_EQ(Between(property, kA, kB, 0), "url(\"data:,a\")");
    EXPECT_EQ(Between(property, kA, kB, 0.3),
              "cross-fade(url(\"data:,a\") 70%, url(\"data:,b\"))");
    EXPECT_EQ(Between(property, kA, kB, 1), "url(\"data:,b\")");
    EXPECT_EQ(Between(property, kA, kB, 1.5), "url(\"data:,b\")");
    EXPECT_EQ(Between(property, "none", kB, 0.4), "none");
    EXPECT_EQ(Between(property, "none", kB, 0.5), "url(\"data:,b\")");
    // Images have no sum.
    EXPECT_EQ(OnTopOf(kA, property, {}, {kB, kAdd}, 0.5),
              "cross-fade(url(\"data:,a\") 50%, url(\"data:,b\"))");
  }
  EXPECT_EQ(Between("mask-image", kA, kB, 0.4), "url(\"data:,a\")");
}

TEST(InterpolationTest, KindsOfImages) {
  constexpr std::string_view kSource = "border-image-source";
  constexpr std::string_view kGradient = "linear-gradient(red, blue)";
  constexpr std::string_view kUrl = "url(data:,b)";
  EXPECT_EQ(Between(kSource, kGradient, kUrl, 0.5),
            "cross-fade(linear-gradient(rgb(255, 0, 0), rgb(0, 0, 255)) 50%, "
            "url(\"data:,b\"))");
  EXPECT_EQ(Between(kSource, "-webkit-cross-fade(url(data:,a), none, 50%)",
                    kUrl, 0.4),
            "-webkit-cross-fade(url(\"data:,a\"), none, 0.5)");
  // Only a url() goes over in a list.
  EXPECT_EQ(Between("background-image", kGradient, kUrl, 0.4),
            "linear-gradient(rgb(255, 0, 0), rgb(0, 0, 255))");
  EXPECT_EQ(Between("background-image", kGradient, kUrl, 0.5),
            "url(\"data:,b\")");
}

TEST(InterpolationTest, ListsOfImages) {
  EXPECT_EQ(Between("background-image", "url(data:,a), url(data:,b)",
                    "url(data:,c)", 0.25),
            "cross-fade(url(\"data:,a\") 75%, url(\"data:,c\")), "
            "cross-fade(url(\"data:,b\") 75%, url(\"data:,c\"))");

  // One that is on its way already does not go over to a third.
  TestAnimations animations;
  animations.Add("background-image", {"url(data:,a)"}, {"url(data:,b)"}, 0.5);
  animations.Add("background-image", {}, {"url(data:,c)"}, 0.4);
  EXPECT_EQ(animations.Apply("", "background-image"),
            "cross-fade(url(\"data:,a\") 50%, url(\"data:,b\"))");
}

// The values are those of Blink's own tests.
TEST(InterpolationTest, SlicesOfImages) {
  constexpr std::string_view kSlice = "border-image-slice";
  EXPECT_EQ(Between(kSlice, "10 20% 30", "50 60% 90", 0.25), "20 30% 45");
  // A declaration has whole numbers alone.
  EXPECT_EQ(Between(kSlice, "0", "1", 0.25), "0.25");
  EXPECT_EQ(Between(kSlice, "50", "50", 1.3), "50");
  EXPECT_EQ(OnTopOf("1 2 3 4", kSlice, {"1 2 3 4", kAdd},
                    {"101 102 103 104", kAdd}, -0.25),
            "0");
  EXPECT_EQ(OnTopOf("1 2 3% 4%", kSlice, {"1 2 3% 4%", kAdd},
                    {"101 102 103% 104%", kAdd}, 0.25),
            "27 29 31% 33%");
  EXPECT_EQ(OnTopOf("100 200 300 400 fill", kSlice, {"100 fill", kAdd},
                    {"200 300 500 fill", kAdd}, 0.25),
            "225 350 500 550 fill");
  // Numbers and percentages do not go over into each other.
  EXPECT_EQ(OnTopOf("10 20", kSlice, {"100% 150%", kAdd},
                    {"200% 250% fill", kAdd}, 0.25),
            "100% 150%");
  EXPECT_EQ(OnTopOf("10 20", kSlice, {"100% 150%", kAdd},
                    {"200% 250% fill", kAdd}, 0.5),
            "200% 250% fill");
  EXPECT_EQ(Between("-webkit-mask-box-image-slice", "10 fill", "30 fill", 0.5),
            "20 fill");
}

TEST(InterpolationTest, WidthsOfBorderImages) {
  constexpr std::string_view kWidth = "border-image-width";
  EXPECT_EQ(Between(kWidth, "10px 20% 30 40px", "80px 70% 60 50px", 0.3),
            "31px 35% 39 43px");
  EXPECT_EQ(Between(kWidth, "10px 20% 30 40px", "80px 70% 60 50px", -0.3),
            "0px 5% 21 37px");
  EXPECT_EQ(Between(kWidth, "10%", "20px", 0), "10%");
  EXPECT_EQ(Between(kWidth, "10%", "20px", 0.3), "calc(7% + 6px)");
  EXPECT_EQ(Between(kWidth, "auto 10px", "auto 20px", 0.5), "auto 15px");
  EXPECT_EQ(Between(kWidth, "auto", "20px", 0.4), "auto");
  EXPECT_EQ(Between(kWidth, "10px", "20", 0.5), "20");
  EXPECT_EQ(OnTopOf("auto 10px", kWidth, {}, {"auto 20px", kAdd}, 0.5),
            "auto 20px");
  EXPECT_EQ(OnTopOf("1 2 3px 4px", "border-image-outset", {"1 2 3px 4px", kAdd},
                    {"101 102 103px 104px", kAdd}, 0.25),
            "27 29 31px 33px");
  EXPECT_EQ(Between("-webkit-mask-box-image-width", "10px", "20px", 0.5),
            "15px");
  EXPECT_EQ(Between("-webkit-mask-box-image-outset", "1", "2", 0.5), "1.5");
}

TEST(InterpolationTest, BorderImagesOfAZoomedElement) {
  TestAnimations animations;
  animations.Add("border-image-slice", {"10"}, {"30"}, 0.5);
  animations.Add("border-image-width", {"10px"}, {"30px"}, 0.5);
  EXPECT_EQ(animations.Apply("zoom:2", "border-image-width"), "20px");
  // Blink zooms the number of pixels of the image, though no declaration's.
  EXPECT_EQ(animations.Apply("zoom:2", "border-image-slice"), "40");
}

// The values of the tests from here on are those of the web-platform-tests and
// of Blink's own tests, where they have one.
TEST(InterpolationTest, FontSizes) {
  constexpr std::string_view kSize = "font-size";
  EXPECT_EQ(Between(kSize, "4px", "14px", -2), "0px");
  EXPECT_EQ(Between(kSize, "4px", "14px", 0.3), "7px");
  EXPECT_EQ(Between(kSize, "4px", "14px", 1.5), "19px");
  EXPECT_EQ(Between(kSize, "initial", "20px", 0.3), "17.2px");
  // The parent has 16px.
  EXPECT_EQ(Between(kSize, "100%", "30px", 0.5), "23px");
  EXPECT_EQ(Between(kSize, "larger", "10px", 0), "19.2px");
  EXPECT_EQ(Between(kSize, "xx-large", "10px", 0.5), "21px");
  EXPECT_EQ(OnTopOf("50px", kSize, {"10px", kAdd}, {"20px", kAdd}, 0.5),
            "65px");

  // A keyword goes by the element's family.
  TestAnimations animations;
  animations.Add(kSize, {"initial"}, {"23px"}, 0.5);
  EXPECT_EQ(animations.Apply("font-family:monospace", kSize), "18px");
}

TEST(InterpolationTest, FontWeights) {
  constexpr std::string_view kWeight = "font-weight";
  EXPECT_EQ(Between(kWeight, "initial", "900", -0.8), "1");
  EXPECT_EQ(Between(kWeight, "normal", "900", 0.5), "650");
  EXPECT_EQ(Between(kWeight, "bold", "900", 0.5), "800");
  EXPECT_EQ(Between(kWeight, "bold", "900", 2), "1000");
  EXPECT_EQ(Between(kWeight, "lighter", "900", 0), "100");
  // A calculation that leaves the range is brought back into it first.
  EXPECT_EQ(Between(kWeight, "calc(2000)", "500", 0.5), "750");
  EXPECT_EQ(Between(kWeight, "calc(-500)", "500", 0.5), "250.5");
  EXPECT_EQ(OnTopOf("200", kWeight, {"100", kAdd}, {"200", kAdd}, 0.5), "350");
}

TEST(InterpolationTest, FontStretches) {
  constexpr std::string_view kStretch = "font-stretch";
  EXPECT_EQ(Between(kStretch, "100%", "200%", -2), "0%");
  EXPECT_EQ(Between(kStretch, "100%", "200%", 0.25), "125%");
  EXPECT_EQ(Between(kStretch, "ultra-condensed", "condensed", 0.5), "62.5%");
  // A calculation may leave the range on the way.
  EXPECT_EQ(Between(kStretch, "calc(50% - 100%)", "100%", 0.5), "25%");
}

TEST(InterpolationTest, FontStyles) {
  constexpr std::string_view kStyle = "font-style";
  EXPECT_EQ(Between(kStyle, "normal", "oblique 10deg", -0.25),
            "oblique -2.5deg");
  EXPECT_EQ(Between(kStyle, "normal", "oblique 10deg", 0), "normal");
  EXPECT_EQ(Between(kStyle, "normal", "oblique 10deg", 0.25), "oblique 2.5deg");
  EXPECT_EQ(Between(kStyle, "oblique -90deg", "oblique 90deg", 0.5), "normal");
  EXPECT_EQ(Between(kStyle, "oblique -90deg", "oblique 90deg", 1.5),
            "oblique 90deg");
  EXPECT_EQ(Between(kStyle, "italic", "oblique 20deg", 0.4), "italic");
  EXPECT_EQ(Between(kStyle, "italic", "oblique 20deg", 0.5), "oblique 20deg");
  EXPECT_EQ(Between(kStyle, "oblique", "oblique 14deg", 0.4), "oblique");
  EXPECT_EQ(OnTopOf("oblique 10deg", kStyle, {"oblique 5deg", kAdd},
                    {"oblique 15deg", kAdd}, 0.5),
            "oblique 20deg");
  EXPECT_EQ(OnTopOf("italic", kStyle, {"oblique 5deg", kAdd},
                    {"oblique 15deg", kAdd}, 0.5),
            "oblique 10deg");
}

TEST(InterpolationTest, FontVariationSettings) {
  constexpr std::string_view kSettings = "font-variation-settings";
  EXPECT_EQ(Between(kSettings, "'test' 10", "'test' 20", 0.25),
            "\"test\" 12.5");
  EXPECT_EQ(Between(kSettings, "'aaaa' 0, 'bbbb' 10, 'cccc' 20",
                    "'cccc' 10, 'bbbb' 20, 'aaaa' 30", 0.5),
            "\"aaaa\" 15, \"bbbb\" 15, \"cccc\" 15");
  EXPECT_EQ(Between(kSettings, "normal", "'test' 50", 0.4), "normal");
  EXPECT_EQ(Between(kSettings, "'aaaa' 1", "'bbbb' 1", 0.5), "\"bbbb\" 1");
  EXPECT_EQ(OnTopOf("'wght' 400", kSettings, {"'wght' 10", kAdd},
                    {"'wght' 20", kAdd}, 0.5),
            "\"wght\" 415");
  EXPECT_EQ(OnTopOf("'wght' 400", kSettings, {"'wdth' 10", kAdd},
                    {"'wdth' 20", kAdd}, 0.5),
            "\"wdth\" 15");
}

TEST(InterpolationTest, FontSizeAdjusts) {
  constexpr std::string_view kAdjust = "font-size-adjust";
  EXPECT_EQ(Between(kAdjust, "1", "2", 0.25), "1.25");
  EXPECT_EQ(Between(kAdjust, "1", "2", -2), "0");
  EXPECT_EQ(Between(kAdjust, "cap-height 0", "cap-height 1", 0.5),
            "cap-height 0.5");
  EXPECT_EQ(Between(kAdjust, "1", "cap-height 2", 0.4), "1");
  EXPECT_EQ(Between(kAdjust, "none", "2", 0.4), "none");
  EXPECT_EQ(Between(kAdjust, "calc(1 - 2)", "1", 0.75), "0.5");
  EXPECT_EQ(OnTopOf("2", kAdjust, {"1", kAdd}, {"2", kAdd}, 0.5), "3.5");
  EXPECT_EQ(OnTopOf("cap-height 2", kAdjust, {"1", kAdd}, {"2", kAdd}, 0.5),
            "1.5");
}

TEST(InterpolationTest, FontPalettes) {
  constexpr std::string_view kPalette = "font-palette";
  EXPECT_EQ(Between(kPalette, "light", "dark", -0.25), "light");
  EXPECT_EQ(Between(kPalette, "light", "dark", 0.25),
            "palette-mix(in oklab, light 75%, dark 25%)");
  EXPECT_EQ(Between(kPalette, "light", "dark", 1.5), "dark");
  EXPECT_EQ(Between(kPalette, "--a", "normal", 0.75),
            "palette-mix(in oklab, --a 25%, normal 75%)");
  EXPECT_EQ(Between(kPalette, "initial", "normal", 0.5), "normal");
  // Palettes have no sum.
  EXPECT_EQ(OnTopOf("light", kPalette, {"dark", kAdd}, {"dark", kAdd}, 0.5),
            "dark");
}

TEST(InterpolationTest, AspectRatios) {
  constexpr std::string_view kRatio = "aspect-ratio";
  EXPECT_EQ(Between(kRatio, "1 / 2", "2 / 1", -0.5), "0.25 / 1");
  EXPECT_EQ(Between(kRatio, "1 / 2", "2 / 1", 0.5), "1 / 1");
  EXPECT_EQ(Between(kRatio, "auto 0.5", "auto 2", 1.5), "auto 4 / 1");
  EXPECT_EQ(Between(kRatio, "auto", "2", 0.4), "auto");
  EXPECT_EQ(Between(kRatio, "auto 1", "2", 0.4), "auto 1 / 1");
  EXPECT_EQ(Between(kRatio, "1 / 0", "1", 0.4), "1 / 0");
  // Blink adds up what it interpolates, the logarithms.
  EXPECT_EQ(OnTopOf("2", kRatio, {"2", kAdd}, {"2", kAdd}, 0.5), "4 / 1");
}

TEST(InterpolationTest, IntrinsicSizes) {
  constexpr std::string_view kWidth = "contain-intrinsic-width";
  for (const std::string_view property :
       {kWidth, std::string_view("contain-intrinsic-height")}) {
    SCOPED_TRACE(property);
    EXPECT_EQ(Between(property, "10px", "20px", 0.5), "15px");
    EXPECT_EQ(Between(property, "10px", "20px", -2), "0px");
    EXPECT_EQ(Between(property, "auto 10px", "auto 20px", 0.5), "auto 15px");
    EXPECT_EQ(Between(property, "10px", "auto 20px", 0.4), "10px");
    EXPECT_EQ(Between(property, "none", "20px", 0.4), "none");
    EXPECT_EQ(OnTopOf("auto 50px", property, {"auto 10px", kAdd},
                      {"auto 20px", kAdd}, 0.5),
              "auto 65px");
  }
  TestAnimations animations;
  animations.Add(kWidth, {"10px"}, {"20px"}, 0.5);
  EXPECT_EQ(animations.Apply("zoom:2", kWidth), "15px");
}

TEST(InterpolationTest, DynamicRangeLimits) {
  constexpr std::string_view kLimit = "dynamic-range-limit";
  EXPECT_EQ(Between(kLimit, "no-limit", "standard", 0.25),
            "dynamic-range-limit-mix(standard 25%, no-limit 75%)");
  EXPECT_EQ(Between(kLimit, "constrained", "standard", 0.5),
            "dynamic-range-limit-mix(standard 50%, constrained 50%)");
  EXPECT_EQ(Between(kLimit, "no-limit", "standard", 2), "standard");
  // Limits have no sum.
  EXPECT_EQ(
      OnTopOf("standard", kLimit, {"no-limit", kAdd}, {"no-limit", kAdd}, 0.5),
      "no-limit");
}

TEST(InterpolationTest, TextSizeAdjusts) {
  constexpr std::string_view kAdjust = "text-size-adjust";
  EXPECT_EQ(Between(kAdjust, "60%", "50%", 0.5), "55%");
  EXPECT_EQ(Between(kAdjust, "10%", "0%", 1.5), "0%");
  EXPECT_EQ(Between(kAdjust, "auto", "50%", 0.4), "auto");
  EXPECT_EQ(OnTopOf("70%", kAdjust, {}, {"50%"}, 0.5), "60%");
}

TEST(InterpolationTest, InterestDelays) {
  for (const std::string_view property :
       {"interest-delay-start", "interest-delay-end"}) {
    SCOPED_TRACE(property);
    EXPECT_EQ(Between(property, "1s", "2000ms", 0.5), "1.5s");
    EXPECT_EQ(Between(property, "1s", "2s", -2), "0s");
    EXPECT_EQ(Between(property, "normal", "2s", 0.4), "normal");
  }
  // The element's own `normal` stands for a time.
  EXPECT_EQ(OnTopOf("normal", "interest-delay-start", {}, {"1.25s"}, 0.5),
            "0.75s");
}

TEST(InterpolationTest, TextIndents) {
  constexpr std::string_view kIndent = "text-indent";
  EXPECT_EQ(Between(kIndent, "10px", "30px", -1), "-10px");
  EXPECT_EQ(Between(kIndent, "10%", "30px", 0.5), "calc(5% + 15px)");
  EXPECT_EQ(Between(kIndent, "0px hanging", "50px hanging", 0.5),
            "25px hanging");
  EXPECT_EQ(Between(kIndent, "10px", "20px hanging", 0.4), "10px");
  EXPECT_EQ(OnTopOf("50%", kIndent, {"-100%"}, {"50%", kAdd}, 0.5), "0%");
  EXPECT_EQ(OnTopOf("250px each-line", kIndent, {"50px each-line", kAdd},
                    {"150px hanging"}, 0.4),
            "300px each-line");
  EXPECT_EQ(OnTopOf("10px", kIndent, {}, {"40px"}, 0.5), "25px");
  // Blink takes a keyframe that is left out for one without a keyword, so
  // nothing of what is underneath stays.
  EXPECT_EQ(OnTopOf("10px hanging", kIndent, {}, {"40px"}, 0.5), "20px");
}

TEST(InterpolationTest, TextDecorationInsets) {
  constexpr std::string_view kInset = "text-decoration-inset";
  EXPECT_EQ(Between(kInset, "10px 20px", "20px 40px", 0.5), "15px 30px");
  EXPECT_EQ(Between(kInset, "0px", "1em", 0.5), "8px");
  // auto is half of a thickness of 1.6px, but at least 1px.
  EXPECT_EQ(Between(kInset, "auto", "11px 21px", 0), "1px");
  EXPECT_EQ(Between(kInset, "auto", "11px 21px", 0.5), "6px 11px");
  EXPECT_EQ(Between(kInset, "auto", "auto", 0.5), "auto");
  TestAnimations animations;
  animations.Add(kInset, {"auto"}, {"0px"}, 0.5);
  EXPECT_EQ(animations.Apply("text-decoration-thickness:3px", kInset),
            "0.75px");
  EXPECT_EQ(animations.Apply("text-decoration-thickness:100%", kInset), "1px");
  EXPECT_EQ(animations.Apply("text-decoration-thickness:3px;zoom:2", kInset),
            "0.5px");
}

TEST(InterpolationTest, ScrollbarColors) {
  constexpr std::string_view kColor = "scrollbar-color";
  EXPECT_EQ(Between(kColor, "rgb(0, 0, 0) rgb(100, 100, 100)",
                    "rgb(20, 40, 60) rgb(0, 0, 0)", 0.5),
            "rgb(10, 20, 30) rgb(50, 50, 50)");
  EXPECT_EQ(Between(kColor, "auto", "red blue", 0.4), "auto");
  EXPECT_EQ(OnTopOf("rgb(10, 20, 30) rgb(1, 2, 3)", kColor,
                    {"rgb(1, 1, 1) rgb(1, 1, 1)", kAdd},
                    {"rgb(3, 3, 3) rgb(3, 3, 3)", kAdd}, 0.5),
            "rgb(12, 22, 32) rgb(3, 4, 5)");
  // currentcolor has no color in Blink here.
  EXPECT_EQ(Between(kColor, "currentcolor red", "rgb(0, 0, 100) red", 0.5),
            "rgba(0, 0, 100, 0.5) rgb(255, 0, 0)");
  // Nor does Blink convert one of two color spaces, of which an older syntax
  // has numbers up to 255.
  EXPECT_EQ(Between(kColor, "rgb(200, 0, 0) red", "oklab(0.5 0 0) red", 0.5),
            "rgb(100, 0, 0) rgb(255, 0, 0)");
}

TEST(InterpolationTest, TransitionsGiveWayToAnimations) {
  TestAnimations animations;
  animations.Add("order", {"1"}, {"1"}, 0);
  animations.BeginTransitions();
  animations.Add("order", {"2"}, {"2"}, 0);
  animations.Add("orphans", {"3"}, {"3"}, 0);
  EXPECT_EQ(animations.Apply("", "order"), "1");
  EXPECT_EQ(animations.Apply("", "orphans"), "3");
  EXPECT_EQ(animations.active().Stacks().size(), 2u);
  EXPECT_FALSE(animations.active().IsTransition(0));
  EXPECT_TRUE(animations.active().IsTransition(1));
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

TEST(InterpolationTest, RegisteredPropertiesByTheirSyntax) {
  struct Case {
    std::string_view syntax;
    std::string_view initial_value;
    std::string_view start;
    std::string_view end;
    double fraction;
    std::string_view expected;
  };
  constexpr Case kCases[] = {
      {"<angle>", "0deg", "100deg", "0.5turn", 0.25, "120deg"},
      // The largest angle counts only for what comes out.
      {"<angle>", "0deg", "4e15deg", "0deg", 0, "2.86708e+15deg"},
      {"<angle>", "0deg", "4e15deg", "0deg", 0.5, "2e+15deg"},
      {"<angle>", "0deg", "calc(infinity * 1deg)", "0deg", 0.5,
       "2.86708e+15deg"},
      {"<color>", "black", "rgb(100, 100, 100)", "rgb(200, 200, 200)", 0.5,
       "rgb(150, 150, 150)"},
      {"<integer>", "0", "1", "4", 0.4, "2"},
      // Away from zero, unlike an integer property.
      {"<integer>", "0", "-3", "-2", 0.5, "-3"},
      {"<length>", "0px", "1em", "36px", 0.5, "26px"},
      {"<length-percentage>", "0px", "100px", "50%", 0.5, "calc(25% + 50px)"},
      {"<number>", "0", "1", "calc(1 + 2)", 0.25, "1.5"},
      {"<percentage>", "0%", "10%", "20%", 0.5, "15%"},
      {"<resolution>", "1dppx", "96dpi", "3dppx", 0.5, "2dppx"},
      {"<time>", "0s", "500ms", "1.5s", 0.5, "1s"},
      {"<transform-function>", "scale(1)", "rotate(10deg)", "rotate(30deg)",
       0.5, "rotate(20deg)"},
      {"<transform-list>", "scale(1)", "translateX(100px) scale(2)",
       "translateX(200px) scale(4)", 0.5, "translateX(150px) scale(3)"},
      {"<transform-function>+", "scale(1)", "translateX(100px) scale(2)",
       "translateX(200px) scale(4)", 0.5, "translateX(150px) scale(3)"},
      // Lists, which go over one by one.
      {"<length>+", "1px", "10px 20px", "30px 60px", 0.25, "15px 30px"},
      {"<color>#", "black", "red, lime", "blue, blue", 0.5,
       "rgb(128, 0, 128), rgb(0, 128, 128)"},
      {"<transform-function>#", "scale(1)", "translateX(20px), scale(3)",
       "translateX(40px), scale(5)", 0.5, "translateX(30px), scale(4)"},
      // The first type of the syntax that takes both.
      {"<number> | <length>", "0", "10px", "20px", 0.5, "15px"},
      // The test element's random numbers are halfway too.
      {"<number>", "0", "random(0, 100, 1)", "300", 0.5, "175"},
      // The text that Chrome 157 gives.
      {"<length-percentage>", "0px", "min(10px, 5%)", "max(20px, 15%)", 0,
       "calc(min(10px, 5%) + (0 * max(20px, 15%)))"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(base::StrCat({test.syntax, " ", test.start}));
    EXPECT_EQ(RegisteredBetween(test.syntax, test.initial_value, {test.start},
                                {test.end}, test.fraction),
              test.expected);
  }
}

TEST(InterpolationTest, RegisteredValuesThatDoNotGoOver) {
  struct Case {
    std::string_view syntax;
    std::string_view initial_value;
    std::string_view start;
    std::string_view end;
  };
  constexpr Case kCases[] = {
      {"*", "z", "1px", "2px"},
      {"<custom-ident>", "z", "a", "b"},
      {"<string>", "'z'", "\"a\"", "\"b\""},
      {"<number> | <length>", "0", "10", "20px"},
      {"<length>+", "0px", "10px 20px", "30px"},
      // A matrix that waits for the box is no value of a custom property.
      {"<transform-function>", "scale(1)", "translateX(50%)", "scale(4)"},
      {"<transform-list>", "scale(1)", "translateX(50%)", "rotate(90deg)"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(base::StrCat({test.syntax, " ", test.start}));
    EXPECT_EQ(RegisteredBetween(test.syntax, test.initial_value, {test.start},
                                {test.end}, 0.4),
              test.start);
    EXPECT_EQ(RegisteredBetween(test.syntax, test.initial_value, {test.start},
                                {test.end}, 0.5),
              test.end);
  }
}

TEST(InterpolationTest, RegisteredValuesOnTopOfOthers) {
  struct Case {
    std::string_view syntax;
    std::string_view underlying;
    TestKeyframe start;
    TestKeyframe end;
    std::string_view expected;
  };
  constexpr Case kCases[] = {
      {"<color>",
       "rgb(50, 50, 50)",
       {},
       {"rgb(150, 150, 150)"},
       "rgb(100, 100, 100)"},
      {"<color>",
       "rgb(50, 50, 50)",
       {"rgb(100, 100, 100)", kAdd},
       {"rgb(200, 200, 200)", kAdd},
       "rgb(200, 200, 200)"},
      {"<integer>", "10", {"1", kAdd}, {"2", kAdd}, "12"},
      {"<length>", "100px", {}, {"200px"}, "150px"},
      {"<length>", "100px", {"200px", kAdd}, {"300px", kAdd}, "350px"},
      {"<length-percentage>", "100px", {}, {"100%"}, "calc(50% + 50px)"},
      {"<length-percentage>",
       "100px",
       {"200%", kAdd},
       {"300%", kAdd},
       "calc(250% + 100px)"},
      {"<transform-function>",
       "translateX(100px)",
       {},
       {"translateX(200px)"},
       "translateX(150px)"},
      {"<transform-function>",
       "translateX(100px)",
       {"translateX(200px)", kAdd},
       {"translateX(300px)", kAdd},
       "translateX(350px)"},
      {"<transform-list>",
       "translateX(100px) scale(2)",
       {"translateX(200px) scale(3)", kAdd},
       {"translateX(300px) scale(4)", kAdd},
       "translateX(100px) scale(2) translateX(250px) scale(3.5)"},
      {"<transform-list>",
       "translateX(100px) scale(2)",
       {"translateX(200px) scale(3)", kAccumulate},
       {"translateX(300px) scale(4)", kAccumulate},
       "translateX(350px) scale(4.5)"},
      {"<length>+", "1px 2px", {}, {"11px 22px"}, "6px 12px"},
      {"<length>+",
       "1px 2px",
       {"10px 20px", kAdd},
       {"30px 40px", kAdd},
       "21px 32px"},
      {"<length-percentage>#",
       "1px, 2%",
       {"10%, 20px", kAdd},
       {"30%, 40px", kAdd},
       "calc(20% + 1px), calc(2% + 30px)"},
      {"<transform-function>#",
       "translateX(10px), scale(2)",
       {"translateX(20px), scale(3)", kAdd},
       {"translateX(40px), scale(5)", kAdd},
       "translateX(40px), scale(5)"},
      // Nothing that they could add to.
      {"<length>+",
       "1px",
       {"10px 20px", kAdd},
       {"30px 40px", kAdd},
       "20px 30px"},
      {"<transform-list> | none",
       "none",
       {"scale(2)", kAdd},
       {"scale(4)", kAdd},
       "scale(3)"},
      {"<number> | <length>", "5", {"10px", kAdd}, {"20px", kAdd}, "15px"},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(base::StrCat({test.syntax, " ", test.expected}));
    EXPECT_EQ(RegisteredBetween(test.syntax, test.underlying, test.start,
                                test.end, 0.5),
              test.expected);
  }

  // A neutral keyframe is of the type of what is underneath, and so are two.
  constexpr std::string_view kSyntax = "<transform-function> | <number>";
  EXPECT_EQ(RegisteredBetween(kSyntax, "5", {}, {}, 0.5), "5");
  EXPECT_EQ(RegisteredBetween(kSyntax, "5", {}, {"scale(3)"}, 0.4), "5");
  EXPECT_EQ(RegisteredBetween(kSyntax, "5", {}, {"scale(3)"}, 0.5), "scale(3)");
}

TEST(InterpolationTest, RegisteredValuesOfOtherDeclarations) {
  const std::string properties = Registering("<length>", "40px");
  const auto halfway = [&](std::string_view declarations, TestKeyframe start) {
    TestAnimations animations;
    animations.Add("--x", start, {"20px"}, 0.5);
    return animations.Apply(declarations, "--x", {.properties = properties});
  };
  EXPECT_EQ(halfway("--x:10px", {"initial"}), "30px");
  EXPECT_EQ(halfway("--x:10px", {"unset"}), "30px");
  EXPECT_EQ(halfway("--x:10px", {"inherit"}), "30px");
  EXPECT_EQ(halfway("--x:10px", {"revert-layer"}), "15px");
  EXPECT_EQ(halfway("--y:60px", {"var(--y)"}), "40px");
  EXPECT_EQ(halfway("--x:10px", {"var(--none)"}), "30px");
  EXPECT_EQ(halfway("--x:10px", {"var(--none, 2em)"}), "26px");
  // One that the syntax does not take is as good as `unset`, up to the half.
  EXPECT_EQ(halfway("--x:10px", {"red"}), "20px");

  TestAnimations invalid;
  invalid.Add("--x", {"red"}, {"20px"}, 0.4);
  EXPECT_EQ(invalid.Apply("--x:10px", "--x", {.properties = properties}),
            "40px");

  // One that refers to itself unsets the property all the way.
  for (const double fraction : {0.0, 0.5, 1.0}) {
    TestAnimations circle;
    circle.Add("--x", {"var(--x)"}, {"20px"}, fraction);
    EXPECT_EQ(circle.Apply("--x:10px", "--x", {.properties = properties}),
              "40px");
  }
  // What is in the circle of either keyframe has no value.
  constexpr std::string_view kInCircle =
      "--y:var(--x);width:var(--x);height:var(--y, 5px)";
  for (const auto& [start, end] :
       {std::pair("var(--x)", "var(--y)"), std::pair("var(--y)", "var(--x)")}) {
    TestAnimations circles;
    circles.Add("--x", {start}, {end}, 0.5);
    EXPECT_EQ(circles.Apply(kInCircle, "width", {.properties = properties}),
              "40px");
    EXPECT_EQ(circles.Apply(kInCircle, "height", {.properties = properties}),
              "5px");
  }
}

TEST(InterpolationTest, RegisteredValuesOfAParent) {
  const std::string properties = Registering("<length>", "40px", "true");
  TestCascade parent({.properties = properties});
  parent.Add("--x:60px");
  parent.Apply();
  const scoped_refptr<const ComputedStyle> parent_style = parent.Style();
  for (const std::string_view keyword : {"inherit", "unset", "var(--none)"}) {
    TestAnimations animations;
    animations.Add("--x", {keyword}, {"20px"}, 0.5);
    EXPECT_EQ(animations.Apply("--x:10px", "--x",
                               {.parent_style = parent_style.get(),
                                .root_style = parent_style.get(),
                                .properties = properties}),
              "40px")
        << keyword;
  }
}

TEST(InterpolationTest, RegisteredValuesOfAZoomedElement) {
  constexpr std::string_view kDeclarations = "zoom:2;font-size:10px";
  const std::string length = Registering("<length>", "0px");
  TestAnimations lengths;
  lengths.Add("--x", {"1em"}, {"30px"}, 0.5);
  EXPECT_EQ(lengths.Apply(kDeclarations, "--x", {.properties = length}),
            "20px");

  const std::string transform = Registering("<transform-list>", "scale(1)");
  TestAnimations transforms;
  transforms.Add("--x", {"translateX(1em)"}, {"translateX(30px)"}, 0.5);
  EXPECT_EQ(transforms.Apply(kDeclarations, "--x", {.properties = transform}),
            "translateX(20px)");
}

// Which values count as those of attr(), of which no URL is made.
TEST(InterpolationTest, RegisteredValuesFromAttributes) {
  // How a type takes the value underneath in.
  enum class Adds { kNever, kAfterwards, kBefore, kToList };
  struct Case {
    std::string_view syntax;
    std::string_view initial_value;
    std::string_view plain;
    std::string_view from_attribute;
    Adds adds;
  };
  constexpr Case kCases[] = {
      {"<integer>", "0", "7", "attr(data-x type(<number>))", Adds::kAfterwards},
      {"<number>", "0", "7", "attr(data-x type(<number>))", Adds::kAfterwards},
      {"<length>", "0px", "7px", "attr(data-x px)", Adds::kAfterwards},
      {"<length-percentage>", "0px", "7%", "attr(data-x px)", Adds::kBefore},
      {"<transform-function>", "scale(1)", "translateX(7px)",
       "translateX(attr(data-x px))", Adds::kBefore},
      {"<transform-list>", "scale(1)", "translateX(7px)",
       "translateX(attr(data-x px))", Adds::kBefore},
      {"<number>+", "0", "7 8", "8 attr(data-x type(<number>))", Adds::kToList},
      {"<length-percentage>#", "0px", "7%, 8%", "8px, attr(data-x px)",
       Adds::kToList},
      {"<custom-ident>", "z", "a", "attr(data-name type(<custom-ident>))",
       Adds::kNever},
      {"*", "z", "a", "attr(data-name)", Adds::kNever},
  };
  // Whether an image is chosen by what `--x` comes to halfway.
  const auto makes_url = [](const Case& test, std::string_view underlying,
                            TestKeyframe start, TestKeyframe end) {
    const std::string properties = Registering(test.syntax, test.initial_value);
    TestAnimations animations;
    animations.Add("--x", start, end, 0.5);
    CascadeOptions options;
    options.properties = properties;
    options.attributes = {{"data-x", "42"}, {"data-name", "b"}};
    const std::string image = animations.Apply(
        base::StrCat({"--x:", underlying,
                      ";background-image:"
                      "if(style(--x): url(data:,a); else: none)"}),
        "background-image", options);
    return image != "none";
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.syntax);
    const std::string_view plain = test.plain;
    const std::string_view from_attribute = test.from_attribute;
    EXPECT_TRUE(makes_url(test, plain, {plain}, {plain}));
    EXPECT_TRUE(makes_url(test, plain, {}, {plain}));
    EXPECT_TRUE(makes_url(test, plain, {plain, kAdd}, {plain, kAdd}));
    // What is underneath has no part in this one.
    EXPECT_TRUE(makes_url(test, from_attribute, {plain}, {plain}));

    EXPECT_FALSE(makes_url(test, plain, {plain}, {from_attribute}));
    EXPECT_FALSE(makes_url(test, plain, {}, {from_attribute}));
    // Halfway, values that do not go over have nothing of the start any more.
    EXPECT_EQ(makes_url(test, plain, {from_attribute}, {plain}),
              test.adds == Adds::kNever);

    // Of two that add up, both count or, as in Blink, one of them.
    const bool is_replaced =
        test.adds == Adds::kNever || test.adds == Adds::kBefore;
    EXPECT_EQ(makes_url(test, from_attribute, {}, {plain}), is_replaced);
    EXPECT_EQ(makes_url(test, from_attribute, {plain, kAdd}, {plain, kAdd}),
              is_replaced);
    EXPECT_EQ(makes_url(test, plain, {plain, kAdd}, {from_attribute, kAdd}),
              test.adds == Adds::kToList);
  }
}

TEST(InterpolationTest, AnimatedValuesInPropertiesOfAnimations) {
  const std::string properties = Registering("<time>", "1s", "true");
  TestAnimations animations;
  animations.Add("--x", {"2s"}, {"4s"}, 0.5);
  TestCascade parent({.properties = properties});
  parent.ApplyWith(animations.active());
  const scoped_refptr<const ComputedStyle> parent_style = parent.Style();

  TestCascade child({.parent_style = parent_style.get(),
                     .root_style = parent_style.get(),
                     .properties = properties});
  child.Add(
      "transition-delay:var(--x);transition-duration:var(--x, 5s);"
      "interest-delay-start:var(--x, 5s)");
  child.Apply();
  EXPECT_EQ(child.ComputedValue("--x"), "3s");
  EXPECT_EQ(child.ComputedValue("transition-delay"), "0s");
  EXPECT_EQ(child.ComputedValue("transition-duration"), "5s");
  EXPECT_EQ(child.ComputedValue("interest-delay-start"), "3s");
}

}  // namespace mitto
