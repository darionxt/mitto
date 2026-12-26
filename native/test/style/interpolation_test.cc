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
