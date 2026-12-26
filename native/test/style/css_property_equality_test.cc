// Whether two styles have the same value for a property, which decides whether
// a transition starts.

#include "mitto/style/css_property_equality.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

CssPropertyName NameOf(std::string_view property) {
  const std::u16string name = base::UTF8ToUTF16(property);
  return name.starts_with(u"--")
             ? CssPropertyName(name)
             : CssPropertyName(CssPropertyIdFromName(
                   name, bindings::RuntimeFeatureSet::Stable()));
}

// Whether `property` is the same in styles with these values of it.
bool AreEqual(std::string_view property,
              std::string_view a,
              std::string_view b) {
  const auto style_with = [property](std::string_view value) {
    return TestStyle(base::StrCat({property, ":", value}));
  };
  return PropertiesEqual(NameOf(property), *style_with(a), *style_with(b));
}

}  // namespace

TEST(CssPropertyEqualityTest, ValuesThatDiffer) {
  struct {
    std::string_view property;
    std::string_view a;
    std::string_view b;
  } const kCases[] = {
      {"--x", "a", "b"},
      {"accent-color", "auto", "red"},
      {"align-items", "normal", "center"},
      {"aspect-ratio", "auto", "1"},
      {"background-color", "red", "blue"},
      {"background-image", "none", "linear-gradient(red, blue)"},
      {"background-image", "linear-gradient(red, blue)",
       "linear-gradient(red, lime)"},
      {"background-position-x", "1px", "right 1px"},
      {"background-size", "auto", "1px"},
      {"border-top-color", "currentcolor", "red"},
      {"border-top-left-radius", "1px", "1px 2px"},
      {"border-top-style", "none", "solid"},
      {"box-shadow", "none", "1px 1px red"},
      {"caret-color", "auto", "red"},
      {"clip-path", "none", "circle(1px)"},
      {"color", "red", "blue"},
      {"cursor", "auto", "pointer"},
      {"display", "block", "none"},
      {"fill", "red", "none"},
      {"fill", "red", "blue"},
      {"filter", "none", "blur(1px)"},
      {"font-family", "a", "b"},
      {"font-size", "10px", "20px"},
      {"font-style", "normal", "italic"},
      {"font-weight", "400", "700"},
      {"grid-template-columns", "none", "1px"},
      {"letter-spacing", "0px", "1px"},
      {"line-height", "normal", "2"},
      {"line-height", "2", "3"},
      {"list-style-type", "disc", "square"},
      {"margin-left", "0px", "auto"},
      {"object-position", "50% 50%", "0% 50%"},
      {"offset-path", "none", "ray(1deg)"},
      {"opacity", "0", "1"},
      {"rotate", "none", "1deg"},
      {"scale", "none", "2"},
      {"stroke-dasharray", "none", "1"},
      {"tab-size", "8", "8px"},
      {"text-decoration-line", "none", "underline"},
      {"text-indent", "1px", "2px"},
      {"transform", "none", "scale(2)"},
      {"transform", "scale(2)", "scale(3)"},
      {"translate", "none", "1px"},
      {"vertical-align", "baseline", "1px"},
      {"visibility", "visible", "hidden"},
      {"width", "auto", "1px"},
      {"width", "1px", "1%"},
      {"z-index", "auto", "0"},
      {"z-index", "0", "1"},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::StrCat({test.property, ": ", test.a, " / ", test.b}));
    EXPECT_FALSE(AreEqual(test.property, test.a, test.b));
    // Styles that are made apart share nothing.
    EXPECT_TRUE(AreEqual(test.property, test.a, test.a));
    EXPECT_TRUE(AreEqual(test.property, test.b, test.b));
  }
}

TEST(CssPropertyEqualityTest, ValuesOfOtherText) {
  EXPECT_TRUE(AreEqual("width", "1in", "96px"));
  EXPECT_TRUE(AreEqual("width", "calc(1px + 1px)", "2px"));
  EXPECT_TRUE(AreEqual("font-weight", "bold", "700"));
  EXPECT_TRUE(AreEqual("--x", "a", " a "));
  // As in Blink, `cover` is no other size than `contain`.
  EXPECT_TRUE(AreEqual("background-size", "cover", "contain"));
}

TEST(CssPropertyEqualityTest, EveryPropertyOfOneStyle) {
  const scoped_refptr<const ComputedStyle> a = TestStyle("color:red");
  const scoped_refptr<const ComputedStyle> b = TestStyle("color:red");
  for (int i = kFirstCssPropertyId; i <= kLastCssPropertyId; ++i) {
    const CssPropertyId id = static_cast<CssPropertyId>(i);
    const CssProperty& property = CssProperty::Get(id);
    if (property.IsProperty() && !property.IsShorthand()) {
      SCOPED_TRACE(base::NumberToString(i));
      EXPECT_TRUE(PropertiesEqual(CssPropertyName(id), *a, *b));
    }
  }
}

}  // namespace mitto
