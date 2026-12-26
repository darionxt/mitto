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
