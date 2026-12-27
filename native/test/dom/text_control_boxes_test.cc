// The boxes of text fields and textareas (layout_text_control.h), and of what
// the user agent's shadow tree has in them.

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/opaque_range.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

// Controls with nothing around their text, whose lines are 20 pixels high. Each
// character is 563/64 pixels wide, which makes 9 of the average that the
// controls are sized by.
constexpr char16_t kStyle[] =
    u"<!DOCTYPE html><style>input, textarea { font: 16px/20px Consolas; "
    u"margin: 0; border: 0; padding: 0; box-sizing: content-box }</style>";

std::string ToString(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

class TextControlDocument final : public BoxedDocument {
 public:
  explicit TextControlDocument(std::u16string_view markup)
      : BoxedDocument(base::StrCat({kStyle, markup})) {}

  // The control with this id, which has its tree.
  TextControlElement& Control(std::u16string_view id) const {
    TextControlElement* const control = AsTextControl(ById(id));
    CHECK(control);
    CHECK(control->EnsureInnerEditorElement());
    return *control;
  }

  const LayoutBox& LaidOutBox(std::u16string_view id) const {
    const TextControlElement& control = Control(id);
    Place(id);
    return *To<LayoutBox>(control.GetLayoutObject());
  }
  LayoutUnit Width(std::u16string_view id) const {
    return LaidOutBox(id).StitchedSize().width;
  }
  std::string Size(std::u16string_view id) const {
    const PhysicalSize size = LaidOutBox(id).StitchedSize();
    return base::StrCat({ToString(size.width), "x", ToString(size.height)});
  }

  // A part of a control, by its id in the tree, in the control's box, such as
  // "30x40@8,0".
  std::string Part(std::u16string_view id, const std::u16string& part) const {
    const Element* const element =
        Control(id).UserAgentShadowRoot()->GetElementById(part);
    return element ? PlaceIn(LaidOutBox(id), *element) : "none";
  }
  std::string InnerEditor(std::u16string_view id) const {
    return PlaceIn(LaidOutBox(id), *Control(id).InnerEditorElement());
  }

  static std::string PlaceIn(const LayoutBox& control_box,
                             const Element& part) {
    const auto& box = *To<LayoutBox>(part.GetLayoutObject());
    const PhysicalSize size = box.StitchedSize();
    const PhysicalOffset offset =
        LocalToAncestorPoint(box, PhysicalOffset(), &control_box);
    return base::StrCat({ToString(size.width), "x", ToString(size.height), "@",
                         ToString(offset.left), ",", ToString(offset.top)});
  }

  // How far below the control's top the first line of a part has its baseline.
  std::optional<LayoutUnit> Baseline(std::u16string_view id,
                                     const Element& part) const {
    const LayoutBox& control_box = LaidOutBox(id);
    const auto& box = *To<LayoutBox>(part.GetLayoutObject());
    const std::optional<LayoutUnit> baseline =
        box.GetPhysicalFragment(0)->FirstBaseline();
    if (!baseline) {
      return std::nullopt;
    }
    return *baseline +
           LocalToAncestorPoint(box, PhysicalOffset(), &control_box).top;
  }

  // The node of the user agent's tree of `id` that a hit at the point of the
  // control is of.
  std::string Hit(std::u16string_view id, float x, float y) const {
    const LayoutBox& control_box = LaidOutBox(id);
    const PhysicalOffset origin =
        LocalToAncestorPoint(control_box, PhysicalOffset(), nullptr);
    const HitTestLocation location(
        gfx::PointF(origin.left.ToFloat() + x, origin.top.ToFloat() + y));
    HitTestResult result(
        HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
        location);
    HitTestView(View(), location, result);
    const Node* const node = result.InnerNode();
    if (node == Control(id).InnerEditorElement()) {
      return base::StrCat({"inner editor@", ToString(result.LocalPoint().left),
                           ",", ToString(result.LocalPoint().top)});
    }
    for (const std::u16string_view part :
         {kIdSearchClearButton, kIdSpinButton, kIdTextFieldContainer}) {
      if (node && node == Control(id).UserAgentShadowRoot()->GetElementById(
                              std::u16string(part))) {
        return base::StrCat({"part ", base::NumberToString(part.size())});
      }
    }
    return node && node->IsTextNode() ? "text" : "other";
  }
};

void SetValue(TextControlElement& control, const std::u16string& value) {
  control.SetValue(value, TextControlSetValueSelection::kSetSelectionToEnd);
}

TEST(TextControlBoxesTest, TextFieldSizes) {
  const TextControlDocument document(
      u"<body><input id=a><input id=b size=10><input id=c size=0>"
      u"<input id=d type=password size=10><input id=e type=search size=10>"
      u"<input id=f style='writing-mode: vertical-lr'>"
      u"<input id=g style='width: 50px; height: 30px'>"
      u"<input id=h style='font-size: 32px; line-height: 40px' size=10>");
  const LayoutUnit width = document.Width(u"a");
  EXPECT_EQ(document.LaidOutBox(u"a").StitchedSize().height, 20);
  EXPECT_EQ(document.Width(u"b"), width - 90);
  // 0 is no size.
  EXPECT_EQ(document.Width(u"c"), width);
  // The buttons of a search field take their room from the text.
  EXPECT_EQ(document.Width(u"d"), width - 90);
  EXPECT_EQ(document.Width(u"e"), width - 90);
  const PhysicalSize vertical = document.LaidOutBox(u"f").StitchedSize();
  EXPECT_EQ(vertical.width, 20);
  EXPECT_EQ(vertical.height, width);
  EXPECT_EQ(document.Size(u"g"), "50x30");
  EXPECT_EQ(document.LaidOutBox(u"h").StitchedSize().height, 40);

  document.ById(u"a").SetAttributeWithoutValidation(u"size", u"15");
  EXPECT_EQ(document.Width(u"a"), width - 45);
}

// A font whose average width does not count is measured by its "0", with the
// letter spacing that a text has.
TEST(TextControlBoxesTest, LetterSpacing) {
  const TextControlDocument document(
      u"<style>.zero { font-family: Courier, Consolas }"
      u" .spaced { letter-spacing: 2px }</style><body>"
      u"<input id=a size=10 class=zero><input id=b size=10 class='zero spaced'>"
      u"<input id=c size=10><input id=d size=10 class=spaced>");
  EXPECT_EQ(document.Width(u"b"), document.Width(u"a") + 20);
  EXPECT_EQ(document.Width(u"d"), document.Width(u"c"));
}

// As wide as the longest number that the attributes allow, and the button.
TEST(TextControlBoxesTest, NumberFieldSizes) {
  const TextControlDocument document(
      u"<body><input id=text><input id=six size=6>"
      u"<input id=a type=number><input id=b type=number min=0>"
      u"<input id=c type=number min=0 max=9 step=any>"
      u"<input id=d type=number min=-10000 max=9>"
      u"<input id=e type=number min=-1 max=.25 step=.125>"
      u"<input id=f type=number min=0 max=1e5>"
      u"<input id=g type=number min=0 max=1e5 "
      u"style='writing-mode: vertical-rl'>");
  const LayoutUnit default_width = document.Width(u"text");
  for (const std::u16string_view id : {u"a", u"b", u"c"}) {
    SCOPED_TRACE(id);
    EXPECT_EQ(document.Width(id), default_width);
  }
  const LayoutUnit six_and_button = document.Width(u"six") + 15;
  // "-10000", "-1.125" and "1e5", whose coefficient alone counts.
  EXPECT_EQ(document.Width(u"d"), six_and_button);
  EXPECT_EQ(document.Width(u"e"), six_and_button);
  EXPECT_EQ(document.Width(u"f"), six_and_button - 45);
  EXPECT_EQ(document.LaidOutBox(u"g").StitchedSize().height,
            six_and_button - 45);
}

TEST(TextControlBoxesTest, TextAreaSizes) {
  const TextControlDocument document(
      u"<body><textarea id=a></textarea>"
      u"<textarea id=b cols=10 rows=3>a</textarea>"
      u"<textarea id=c cols=10 rows=3 style='overflow: scroll'></textarea>"
      u"<textarea id=d cols=10 rows=3 style='overflow: hidden'></textarea>"
      u"<textarea id=e cols=10 rows=3 style='scrollbar-width: none'></textarea>"
      u"<textarea id=f cols=10 rows=3 style='writing-mode: vertical-rl'>"
      u"</textarea>");
  // 20 columns, 2 rows and the room for a scrollbar beside them.
  EXPECT_EQ(document.Size(u"a"), "195x40");
  EXPECT_EQ(document.Size(u"b"), "105x60");
  EXPECT_EQ(document.Size(u"c"), "105x75");
  EXPECT_EQ(document.Size(u"d"), "90x60");
  EXPECT_EQ(document.Size(u"e"), "90x60");
  EXPECT_EQ(document.Size(u"f"), "60x105");
  // The scrollbar takes its room from the lines.
  EXPECT_EQ(document.InnerEditor(u"b"), "105x20@0,0");
  SetValue(document.Control(u"b"), u"1\n2\n3\n4");
  EXPECT_EQ(document.Size(u"b"), "105x60");
  EXPECT_EQ(document.InnerEditor(u"b"), "90x80@0,0");
}

TEST(TextControlBoxesTest, SizesByContent) {
  const TextControlDocument document(
      u"<style>input, textarea { field-sizing: content }</style><body>"
      u"<input id=a value=abcd size=10><textarea id=b cols=10 rows=3>ab&#10;"
      u"&#10;c</textarea><input id=c><textarea id=d></textarea>"
      u"<input id=e style='caret-shape: block'>");
  EXPECT_EQ(document.Size(u"a"), "35.1875x20");
  EXPECT_EQ(document.Size(u"b"), "17.59375x60");
  // Room for the caret.
  EXPECT_EQ(document.Size(u"c"), "1x20");
  EXPECT_EQ(document.Size(u"d"), "1x20");
  EXPECT_EQ(document.Size(u"e"), "8.796875x20");
  SetValue(document.Control(u"a"), u"abcde");
  EXPECT_EQ(document.Size(u"a"), "43.984375x20");
}

// A percentage of a width that goes by the content makes a control as narrow as
// its borders and padding.
TEST(TextControlBoxesTest, PercentagesOfMinContent) {
  const TextControlDocument document(
      u"<style>div { width: min-content } input, textarea { width: 100%; "
      u"padding: 0 3px }</style><body><div id=a><input id=in_a></div>"
      u"<div id=b><textarea id=in_b></textarea></div>"
      u"<div id=c><input id=in_c style='width: calc(10px + 10%); "
      u"box-sizing: border-box'></div>"
      u"<div id=d><input id=in_d style='width: 40px'></div>");
  const auto width = [&document](std::u16string_view id,
                                 std::u16string_view control) {
    document.Control(control);
    const std::string place = document.Place(id);
    return place.substr(0, place.find('x'));
  };
  EXPECT_EQ(width(u"a", u"in_a"), "6");
  EXPECT_EQ(width(u"b", u"in_b"), "6");
  EXPECT_EQ(width(u"c", u"in_c"), "10");
  EXPECT_EQ(width(u"d", u"in_d"), "46");
}

TEST(TextControlBoxesTest, Buttons) {
  const TextControlDocument document(
      u"<style>input { width: 300px }</style><body>"
      u"<input id=a type=search value=abc><input id=b type=number>"
      u"<input id=c type=search dir=rtl>"
      u"<input id=d type=number style='zoom: 2; width: 100px'>"
      u"<input id=e type=search style='font-size: 5px; line-height: 40px'>"
      u"<input id=f type=search style='font-size: 50px; line-height: 40px'>"
      u"<input id=g>");
  EXPECT_EQ(document.Part(u"a", kIdTextFieldContainer), "300x20@0,0");
  EXPECT_EQ(document.Part(u"a", kIdEditingViewPort), "285x20@0,0");
  EXPECT_EQ(document.InnerEditor(u"a"), "285x20@0,0");
  EXPECT_EQ(document.Part(u"a", kIdSearchClearButton), "11x11@286,4.5");
  EXPECT_EQ(document.Part(u"a", kIdSpinButton), "none");

  EXPECT_EQ(document.Part(u"b", kIdEditingViewPort), "285x20@0,0");
  EXPECT_EQ(document.Part(u"b", kIdSpinButton), "15x20@285,0");
  EXPECT_EQ(document.Part(u"b", kIdSearchClearButton), "none");

  EXPECT_EQ(document.Part(u"c", kIdEditingViewPort), "285x20@15,0");
  EXPECT_EQ(document.Part(u"c", kIdSearchClearButton), "11x11@3,4.5");

  EXPECT_EQ(document.Part(u"d", kIdSpinButton), "30x40@170,0");

  // Its size stays between 5 and 21 pixels.
  EXPECT_EQ(document.Part(u"e", kIdSearchClearButton), "5x5@292,17.5");
  EXPECT_EQ(document.Part(u"f", kIdSearchClearButton).substr(0, 5), "21x21");

  EXPECT_EQ(document.Part(u"g", kIdTextFieldContainer), "none");
  EXPECT_EQ(document.InnerEditor(u"g"), "300x20@0,0");
}

// The arrow of a field with a list takes 1.34em from the text, before a spin
// button and after a search field's.
TEST(TextControlBoxesTest, ListArrows) {
  const TextControlDocument document(
      u"<style>input { width: 300px }</style><body>"
      u"<input id=a list=l><input id=b type=number list=l>"
      u"<input id=c type=search list=l><input id=d type=password list=l>"
      u"<input id=e list=empty><input id=f value=abc>"
      u"<datalist id=l><option id=o>1</datalist><datalist "
      u"id=empty></datalist>");
  EXPECT_EQ(document.Part(u"a", kIdTextFieldContainer),
            "300x21.4375@0,-0.71875");
  EXPECT_EQ(document.Part(u"a", kIdEditingViewPort), "278.578125x20@0,0");
  EXPECT_EQ(document.Part(u"a", kIdPickerIndicator),
            "21.421875x21.4375@278.578125,-0.71875");
  EXPECT_EQ(document.Part(u"b", kIdPickerIndicator),
            "21.421875x21.4375@263.578125,-0.71875");
  EXPECT_EQ(document.Part(u"b", kIdSpinButton).substr(0, 3), "15x");
  EXPECT_EQ(document.Part(u"c", kIdSearchClearButton).substr(0, 17),
            "11x11@264.578125,");
  EXPECT_EQ(document.Part(u"c", kIdPickerIndicator),
            "21.421875x21.4375@278.578125,-0.71875");
  EXPECT_EQ(document.Part(u"d", kIdPickerIndicator), "none");
  EXPECT_EQ(document.Part(u"e", kIdTextFieldContainer), "none");

  // A list that comes later puts the inner editor in a container, which stays
  // when the arrow goes.
  EXPECT_EQ(document.InnerEditor(u"f"), "300x20@0,0");
  document.ById(u"f").SetAttributeWithoutValidation(u"list", u"l");
  EXPECT_EQ(document.Part(u"f", kIdPickerIndicator),
            "21.421875x21.4375@278.578125,-0.71875");
  EXPECT_EQ(document.InnerEditor(u"f"), "278.578125x20@0,0");
  document.ById(u"o").SetAttributeWithoutValidation(u"value", u"");
  EXPECT_EQ(document.Part(u"a", kIdPickerIndicator), "none");
  EXPECT_EQ(document.Part(u"f", kIdPickerIndicator), "none");
  EXPECT_EQ(document.Part(u"f", kIdTextFieldContainer), "300x20@0,0");
  EXPECT_EQ(document.InnerEditor(u"f"), "300x20@0,0");
}

// The line height of the text goes by the height of the control, which nothing
// between the two inherits.
TEST(TextControlBoxesTest, HeightChangesLineHeight) {
  const TextControlDocument document(
      u"<style>input { font: 16px/50px Consolas; height: 40px }</style><body>"
      u"<input id=a><input id=b type=search>"
      u"<input id=c style='height: 100px'>"
      u"<input id=d type=search style='height: 100px'>");
  const auto height = [&document](std::u16string_view id) {
    document.LaidOutBox(id);
    return To<LayoutBox>(
               document.Control(id).InnerEditorElement()->GetLayoutObject())
        ->StitchedSize()
        .height;
  };
  EXPECT_EQ(height(u"a"), 50);
  EXPECT_EQ(height(u"b"), 50);
  EXPECT_TRUE(height(u"d") < 50);
  document.SetStyle(u"a", u"height: 100px");
  document.SetStyle(u"b", u"height: 100px");
  EXPECT_EQ(height(u"a"), height(u"c"));
  EXPECT_EQ(height(u"b"), height(u"d"));
}

// The text is in the middle of a field that is higher than a line.
TEST(TextControlBoxesTest, TallFields) {
  const TextControlDocument document(
      u"<style>input { width: 100px; height: 60px }</style><body>"
      u"<input id=a value=abc><input id=b type=search value=abc>");
  for (const std::u16string_view id : {u"a", u"b"}) {
    SCOPED_TRACE(id);
    const LayoutBox& control_box = document.LaidOutBox(id);
    const auto& editor_box = *To<LayoutBox>(
        document.Control(id).InnerEditorElement()->GetLayoutObject());
    const LayoutUnit top =
        LocalToAncestorPoint(editor_box, PhysicalOffset(), &control_box).top;
    EXPECT_TRUE(top > 0);
    EXPECT_EQ(top + top + editor_box.StitchedSize().height, 60);
  }
}

TEST(TextControlBoxesTest, Placeholders) {
  const TextControlDocument document(
      u"<style>.large::placeholder { font-size: 32px }"
      u" .content { field-sizing: content }</style><body>"
      u"<input id=a placeholder=hint style='width: 200px'>"
      u"<input id=b placeholder=hint style='width: 200px' class=large>"
      u"<input id=c placeholder=hint class='large content'>"
      u"<input id=d type=number placeholder=hint style='width: 200px'>"
      u"<textarea id=e placeholder='a&#10;b' style='width: 200px; "
      u"height: 100px'></textarea>"
      u"<textarea id=f placeholder='a&#10;bcd' class=content></textarea>");
  const auto has_one_baseline = [&document](std::u16string_view id) {
    const TextControlElement& control = document.Control(id);
    const std::optional<LayoutUnit> placeholder =
        document.Baseline(id, *control.PlaceholderElement());
    return placeholder &&
           placeholder == document.Baseline(id, *control.InnerEditorElement());
  };
  // It lies over the text, on the same line, and has no part in the size of a
  // field that does not go by its content.
  EXPECT_EQ(document.Size(u"a"), "200x20");
  EXPECT_EQ(document.Size(u"b"), "200x20");
  EXPECT_TRUE(has_one_baseline(u"a"));
  EXPECT_TRUE(has_one_baseline(u"b"));
  EXPECT_TRUE(document.Part(u"a", kIdPlaceholder).starts_with("200x"));

  // Four characters of twice the size, from the top.
  EXPECT_EQ(ToString(document.Width(u"c")), "70.375");
  EXPECT_TRUE(document.Part(u"c", kIdPlaceholder).ends_with("@0,0"));
  EXPECT_TRUE(has_one_baseline(u"c"));

  // Beside the button.
  EXPECT_TRUE(document.Part(u"d", kIdPlaceholder).starts_with("185x"));

  EXPECT_EQ(document.Part(u"e", kIdPlaceholder), "200x40@0,0");
  EXPECT_EQ(document.InnerEditor(u"e"), "200x20@0,0");
  EXPECT_EQ(document.Size(u"f"), "26.390625x40");

  SetValue(document.Control(u"f"), u"x");
  EXPECT_EQ(document.Size(u"f"), "8.796875x20");
}

// Each line of a textarea is in a block of its own.
TEST(TextControlBoxesTest, Lines) {
  const TextControlDocument document(
      u"<body><textarea id=a>b&#10;&#10;c</textarea>");
  TextControlElement& control = document.Control(u"a");
  EXPECT_EQ(document.Boxes(), "textarea#a(div(*('b' '\n') *('\n') *('c')))");
  // Its two rows have no room for three lines without a scrollbar.
  EXPECT_EQ(document.InnerEditor(u"a"), "180x60@0,0");
  SetValue(control, u"d\n");
  EXPECT_EQ(document.Boxes(), "textarea#a(div(*('d' '\n') *('\n')))");
  SetValue(control, u"");
  EXPECT_EQ(document.Boxes(), "textarea#a(div(*('\n')))");
  SetValue(control, u"\n\nef\ng");
  EXPECT_EQ(document.Boxes(),
            "textarea#a(div(*('\n') *('\n') *('ef' '\n') *('g')))");
  EXPECT_EQ(document.InnerEditor(u"a"), "180x80@0,0");
}

TEST(TextControlBoxesTest, Hits) {
  const TextControlDocument document(
      u"<style>input, textarea { position: absolute; left: 10px; "
      u"width: 200px; border: 5px solid }"
      u" #a::-webkit-search-cancel-button { pointer-events: auto }"
      u" #a { top: 0 } #b { top: 100px } #c { top: 200px }</style><body>"
      u"<input id=a type=search value=abc><input id=b value=abc>"
      u"<textarea id=c>abc</textarea>");
  // The border, the text and the room beside it are all the inner editor's.
  EXPECT_EQ(document.Hit(u"b", 1, 1), "inner editor@-4,-4");
  EXPECT_EQ(document.Hit(u"b", 6, 10), "inner editor@1,5");
  EXPECT_EQ(document.Hit(u"b", 150, 10), "inner editor@145,5");
  // So is the room around a button, but not the button, which a script cannot
  // hit in an empty field.
  EXPECT_EQ(document.Hit(u"a", 192, 15), "part 12");
  EXPECT_EQ(document.Hit(u"a", 192, 6), "inner editor@187,1");
  SetValue(document.Control(u"a"), u"");
  EXPECT_EQ(document.Hit(u"a", 192, 15), "inner editor@187,10");
  // The text of a textarea is hit itself.
  EXPECT_EQ(document.Hit(u"c", 6, 10), "text");
  EXPECT_EQ(document.Hit(u"c", 150, 10), "inner editor@145,5");
  EXPECT_EQ(document.Hit(u"c", 1, 1), "inner editor@-4,-4");
}

// The offsets in a value, which OpaqueRange has, in the Text nodes.
TEST(TextControlBoxesTest, ResolveValueOffset) {
  const TextControlDocument document(
      u"<body><textarea id=a>ab&#10;&#10;c</textarea><textarea id=b>"
      u"</textarea><input id=c value=abc><textarea id=d></textarea>");
  const auto offset = [&document](std::u16string_view id, uint32_t target) {
    const auto [text, local] = document.Control(id).ResolveValueOffset(target);
    return text
               ? base::StrCat({base::NumberToString(text->Length()), ":",
                               local ? base::NumberToString(*local) : "before"})
               : "none";
  };
  EXPECT_EQ(offset(u"a", 0), "2:0");
  EXPECT_EQ(offset(u"a", 2), "2:2");
  // The offsets of the empty line go to the start of the next text.
  EXPECT_EQ(offset(u"a", 3), "2:2");
  EXPECT_EQ(offset(u"a", 4), "1:0");
  EXPECT_EQ(offset(u"a", 5), "1:1");
  EXPECT_EQ(offset(u"a", 9), "1:1");
  EXPECT_EQ(offset(u"b", 0), "none");
  EXPECT_EQ(offset(u"c", 3), "3:3");
  // The first text is behind the newlines that a value starts with.
  SetValue(document.Control(u"d"), u"\n\nabc");
  EXPECT_EQ(offset(u"d", 0), "3:before");
  EXPECT_EQ(offset(u"d", 1), "3:before");
  EXPECT_EQ(offset(u"d", 2), "3:0");
  EXPECT_EQ(offset(u"d", 5), "3:3");
  SetValue(document.Control(u"d"), u"\n\n");
  EXPECT_EQ(offset(u"d", 1), "none");
}

// What is before the first text is at that text's end, or at the end of the
// range if it comes first.
TEST(TextControlBoxesTest, RangeFromBeforeTheFirstText) {
  const TextControlDocument document(u"<body><textarea id=a></textarea>");
  TextControlElement& control = document.Control(u"a");
  const auto range = [&](uint32_t start, uint32_t end) -> std::string {
    document.Place(u"a");
    const EphemeralRange text =
        OpaqueRange::Create(control.GetDocument(), &control, start, end)
            ->GetRangeForValueInLayout();
    if (text.IsNull()) {
      return "none";
    }
    const Position& from = text.StartPosition();
    const Position& to = text.EndPosition();
    return base::StrCat(
        {base::NumberToString(from.OffsetInContainerNode()), "-",
         base::NumberToString(to.OffsetInContainerNode()),
         from.AnchorNode() == to.AnchorNode() ? "" : " of another text"});
  };
  SetValue(control, u"\n\nabc\nde");
  EXPECT_EQ(range(0, 0), "3-3");
  EXPECT_EQ(range(0, 1), "3-3");
  EXPECT_EQ(range(1, 2), "0-0");
  EXPECT_EQ(range(0, 4), "2-2");
  EXPECT_EQ(range(0, 7), "3-1 of another text");
  EXPECT_EQ(range(2, 5), "0-3");
  SetValue(control, u"\n");
  EXPECT_EQ(range(0, 1), "none");
}

// Blink's HTMLTextAreaElementTest.ValueWithHardLineBreaks and ...Rtl.
TEST(TextControlBoxesTest, ValueWithHardLineBreaks) {
  const TextControlDocument document(
      u"<body><style>textarea { height: 200px }</style>"
      // Four characters in a line, and 16.
      u"<textarea id=a style='width: 36px'></textarea>"
      u"<textarea id=b style='width: 141px'></textarea>"
      u"<textarea id=c style='display: none'>12345678</textarea>");
  const auto value = [&document](std::u16string_view id) {
    document.Place(id);
    return document.Control(id).ValueWithHardLineBreaks();
  };
  TextControlElement& control = document.Control(u"a");
  EXPECT_EQ(value(u"a"), u"");
  SetValue(control, u"12345678");
  EXPECT_EQ(value(u"a"), u"1234\n5678");
  SetValue(control, u"1234567890\n");
  EXPECT_EQ(value(u"a"), u"1234\n5678\n90\n");
  SetValue(control, u"ab\n\nabcdef\n\n");
  EXPECT_EQ(value(u"a"), u"ab\n\nabcd\nef\n\n");
  // A line keeps the space that it breaks at.
  SetValue(control, u"ab cd ef");
  EXPECT_EQ(value(u"a"), u"ab \ncd \nef");

  SetValue(document.Control(u"b"),
           u"\u202eHebrew\u202d English \u202eArabic\u202d");
  EXPECT_EQ(value(u"b"), u"\u202eHebrew\u202d English \n\u202eArabic\u202d");
  // Without a box there are no lines.
  EXPECT_EQ(document.Control(u"c").ValueWithHardLineBreaks(), u"12345678");
}

}  // namespace

}  // namespace mitto
