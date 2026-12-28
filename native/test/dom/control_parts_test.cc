// The sizes of form controls that are no text fields (form_control_sizes.h),
// and the boxes of what the user agent's shadow trees have in them.

#include <cmath>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr char16_t kMeterBar[] = u"-webkit-meter-bar";
constexpr char16_t kOptimumValue[] = u"-webkit-meter-optimum-value";
constexpr char16_t kProgressInnerElement[] = u"-webkit-progress-inner-element";
constexpr char16_t kProgressBar[] = u"-webkit-progress-bar";
constexpr char16_t kProgressValue[] = u"-webkit-progress-value";
constexpr char16_t kColorSwatchWrapper[] = u"-webkit-color-swatch-wrapper";
constexpr char16_t kColorSwatch[] = u"-webkit-color-swatch";

// Each character is 563/64 pixels wide and each line 20 pixels high.
constexpr char16_t kStyle[] =
    u"<!DOCTYPE html><style>input, meter, progress, ::file-selector-button { "
    u"font: 16px/20px Consolas; margin: 0 }</style>";

constexpr LayoutUnit CharacterWidth(int count) {
  return LayoutUnit::FromRawValue(563 * count);
}

std::string ToString(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

// The first element in `root`, but not in a shadow tree in it, that is this
// part of the control.
const Element* FindPart(const Node& root, std::u16string_view pseudo) {
  for (const Node* child = root.FirstChild(); child;
       child = child->NextSibling()) {
    if (!child->IsElementNode()) {
      continue;
    }
    const auto* const element = static_cast<const Element*>(child);
    if (element->ShadowPseudoId() == pseudo) {
      return element;
    }
    if (const Element* const part = FindPart(*element, pseudo)) {
      return part;
    }
  }
  return nullptr;
}

class ControlDocument final : public BoxedDocument {
 public:
  explicit ControlDocument(std::u16string_view markup)
      : BoxedDocument(base::StrCat({kStyle, markup})) {}

  HTMLInputElement& Input(std::u16string_view id) const {
    Element& element = ById(id);
    CHECK(element.HasHTMLTagName(u"input"));
    return static_cast<HTMLInputElement&>(element);
  }

  const LayoutBox& LaidOutBox(std::u16string_view id) const {
    Element& element = ById(id);
    // Only a document with a window makes the parts of its inputs before it
    // updates its boxes.
    if (element.HasHTMLTagName(u"input")) {
      auto& input = static_cast<HTMLInputElement&>(element);
      input.EnsureShadowSubtree();
      if (HTMLInputElement* const button =
              input.GetInputType().UploadButton()) {
        button->EnsureShadowSubtree();
      }
    }
    Place(id);
    return *To<LayoutBox>(element.GetLayoutObject());
  }
  std::string Size(std::u16string_view id) const {
    const PhysicalSize size = LaidOutBox(id).StitchedSize();
    return base::StrCat({ToString(size.width), "x", ToString(size.height)});
  }
  LayoutUnit Width(std::u16string_view id) const {
    return LaidOutBox(id).StitchedSize().width;
  }

  // A part of a control in the control's box, such as "30x40@8,0".
  std::string Part(std::u16string_view id, std::u16string_view pseudo) const {
    const LayoutBox* const box = PartBox(id, pseudo);
    if (!box) {
      return "none";
    }
    const PhysicalSize size = box->StitchedSize();
    const PhysicalOffset offset =
        LocalToAncestorPoint(*box, PhysicalOffset(), &LaidOutBox(id));
    return base::StrCat({ToString(size.width), "x", ToString(size.height), "@",
                         ToString(offset.left), ",", ToString(offset.top)});
  }

  // Null for a part without a box.
  const LayoutBox* PartBox(std::u16string_view id,
                           std::u16string_view pseudo) const {
    LaidOutBox(id);
    const Element* const part =
        FindPart(*ById(id).UserAgentShadowRoot(), pseudo);
    CHECK(part);
    const LayoutObject* const object = part->GetLayoutObject();
    return object ? To<LayoutBox>(object) : nullptr;
  }
};

TEST(ControlPartsTest, CheckboxesAndRadioButtons) {
  const ControlDocument document(
      u"<body><input id=a type=checkbox><input id=b type=radio>"
      u"<input id=c type=checkbox style='zoom: 2'>"
      u"<input id=d type=checkbox style='appearance: none'>"
      u"<input id=e type=radio style='width: 20px'>"
      u"<input id=f type=checkbox style='display: block'>"
      u"<input id=g type=checkbox style='display: flex'>"
      u"<input id=h type=radio style='display: grid'>"
      u"<input id=i type=checkbox style='writing-mode: vertical-rl'>"
      u"<input id=j type=checkbox style='field-sizing: content'>"
      u"<input id=k type=checkbox style='contain: size'>");
  EXPECT_EQ(document.Size(u"a"), "13x13");
  EXPECT_EQ(document.Size(u"b"), "13x13");
  EXPECT_EQ(document.Size(u"c"), "26x26");
  // Only the theme's part has a size.
  EXPECT_EQ(document.Size(u"d"), "0x0");
  EXPECT_EQ(document.Size(u"e"), "20x13");
  // Containment takes away the size of what is in a box, not this one.
  for (const std::u16string_view id : {u"f", u"g", u"i", u"j", u"k"}) {
    SCOPED_TRACE(id);
    EXPECT_EQ(document.Size(id), "13x13");
  }
  // A grid without tracks has no width of its own.
  EXPECT_EQ(document.Size(u"h"), "0x13");

  document.SetStyle(u"d", u"");
  EXPECT_EQ(document.Size(u"d"), "13x13");
}

TEST(ControlPartsTest, Sliders) {
  const ControlDocument document(
      u"<body><input id=a type=range><input id=b type=range value=0>"
      u"<input id=c type=range value=100>"
      u"<input id=d type=range value=0 dir=rtl>"
      u"<input id=e type=range value=100 style='zoom: 2'>"
      u"<input id=f type=range style='width: 200px; height: 40px'>"
      u"<input id=g type=range style='appearance: none'>"
      u"<input id=h type=range min=0 max=1 step=any value=.25>");
  EXPECT_EQ(document.Size(u"a"), "129x16");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderContainer), "129x16@0,0");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderTrack), "129x16@0,0");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@56.5,0");
  EXPECT_EQ(document.Part(u"b", kPseudoSliderThumb), "16x16@0,0");
  EXPECT_EQ(document.Part(u"c", kPseudoSliderThumb), "16x16@113,0");
  EXPECT_EQ(document.Part(u"d", kPseudoSliderThumb), "16x16@113,0");

  EXPECT_EQ(document.Size(u"e"), "258x32");
  EXPECT_EQ(document.Part(u"e", kPseudoSliderThumb), "32x32@226,0");

  // The track is in the middle of the box around it.
  EXPECT_EQ(document.Part(u"f", kPseudoSliderContainer), "200x40@0,0");
  EXPECT_EQ(document.Part(u"f", kPseudoSliderTrack), "200x16@0,12");
  EXPECT_EQ(document.Part(u"f", kPseudoSliderThumb), "16x16@92,12");

  // The thumb keeps a look of its own.
  EXPECT_EQ(document.Size(u"g"), "129x16");
  EXPECT_EQ(document.Part(u"g", kPseudoSliderThumb), "16x16@56.5,0");
  EXPECT_EQ(document.Part(u"h", kPseudoSliderThumb), "16x16@28.25,0");
}

TEST(ControlPartsTest, VerticalSliders) {
  const ControlDocument document(
      u"<style>input { writing-mode: vertical-lr }</style><body>"
      u"<input id=a type=range value=0><input id=b type=range value=100>"
      u"<input id=c type=range value=0 style='direction: rtl'>");
  EXPECT_EQ(document.Size(u"a"), "16x129");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@0,0");
  EXPECT_EQ(document.Part(u"b", kPseudoSliderThumb), "16x16@0,113");
  EXPECT_EQ(document.Part(u"c", kPseudoSliderThumb), "16x16@0,113");
}

TEST(ControlPartsTest, StyledSliders) {
  const ControlDocument document(
      u"<style>input { appearance: none } #c { appearance: auto } "
      u"input::-webkit-slider-thumb { appearance: none; width: 10px; "
      u"height: 30px } #b::-webkit-slider-runnable-track { padding: 5px }"
      u"</style><body><input id=a type=range><input id=b type=range value=0>"
      u"<input id=c type=range>");
  EXPECT_EQ(document.Size(u"a"), "129x30");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "10x30@59.5,0");
  EXPECT_EQ(document.Size(u"b"), "129x40");
  EXPECT_EQ(document.Part(u"b", kPseudoSliderThumb), "10x30@5,5");
  // The theme sizes the thumb of a range that has its look.
  EXPECT_EQ(document.Part(u"c", kPseudoSliderThumb), "16x16@56.5,0");
}

// The thumb goes where a new value or a new limit puts it.
TEST(ControlPartsTest, SlidersFollowTheirValue) {
  const ControlDocument document(u"<body><input id=a type=range>");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@56.5,0");
  document.Input(u"a").SetValue(u"100");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@113,0");
  document.Input(u"a").SetAttributeWithoutValidation(u"max", u"200");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@56.5,0");
  document.Input(u"a").SetAttributeWithoutValidation(u"min", u"100");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@0,0");
  document.SetStyle(u"a", u"width: 216px");
  document.Input(u"a").SetValue(u"150");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@100,0");
}

TEST(ControlPartsTest, Buttons) {
  const ControlDocument document(
      u"<body><input id=a type=button value=abc>"
      u"<input id=b type=submit value=abc><input id=c type=reset value=abc>"
      u"<input id=d type=button><input id=e type=button value='a  b'>"
      u"<input id=f type=button value='a&#10;b'>"
      u"<input id=g type=submit value=''>"
      u"<input id=h type=button value=abc style='width: 100px; height: 50px'>"
      u"<input id=i type=submit>");
  const LayoutUnit frame(16);
  // The theme takes the font's own height for a line, which is 19 pixels.
  for (const std::u16string_view id : {u"a", u"b", u"c"}) {
    SCOPED_TRACE(id);
    EXPECT_EQ(document.Width(id), CharacterWidth(3) + frame);
    EXPECT_EQ(document.LaidOutBox(id).StitchedSize().height, 25);
  }
  // Without a text it still has the height of a line.
  EXPECT_EQ(document.Size(u"d"), "16x25");
  EXPECT_EQ(document.Width(u"e"), CharacterWidth(4) + frame);
  EXPECT_EQ(document.Width(u"f"), CharacterWidth(1) + frame);
  EXPECT_EQ(document.LaidOutBox(u"f").StitchedSize().height, 44);
  EXPECT_EQ(document.Size(u"g"), "16x25");
  EXPECT_EQ(document.Size(u"h"), "100x50");
  // "Submit".
  EXPECT_EQ(document.Width(u"i"), CharacterWidth(6) + frame);

  document.Input(u"a").SetAttributeWithoutValidation(u"value", u"abcdef");
  EXPECT_EQ(document.Width(u"a"), CharacterWidth(6) + frame);
  document.Input(u"i").SetAttributeWithoutValidation(u"value", u"a");
  EXPECT_EQ(document.Width(u"i"), CharacterWidth(1) + frame);
}

TEST(ControlPartsTest, FileInputs) {
  const ControlDocument document(
      u"<style>#b::file-selector-button { padding: 0 150px }"
      u" #c::file-selector-button { display: none }</style><body>"
      u"<input id=a type=file><input id=b type=file><input id=c type=file>"
      u"<input id=d type=file style='width: 400px'>"
      u"<input id=e type=file style='letter-spacing: 1px'>"
      u"<input id=f type=file style='display: flex'>");
  // As wide as 34 digits, or as the button and "No file chosen".
  const int width = std::ceil(CharacterWidth(34).ToFloat());
  EXPECT_EQ(document.Width(u"a"), width);
  const LayoutBox* const button =
      document.PartBox(u"a", kPseudoFileUploadButton);
  ASSERT_TRUE(button);
  // "Choose File".
  EXPECT_EQ(button->StitchedSize().width, CharacterWidth(11) + 16);
  // The borders of the button are 4 pixels wide, and so is its margin.
  EXPECT_EQ(document.Width(u"b"),
            static_cast<int>(
                std::ceil(CharacterWidth(14 + 11).ToFloat() + 300 + 4 + 4)));
  EXPECT_EQ(document.Width(u"c"), width);
  EXPECT_EQ(document.Width(u"d"), 400);
  EXPECT_EQ(document.Width(u"e"), width + 34);
  EXPECT_EQ(document.Width(u"f"), width);

  // No theme's part and no text of its own has a height.
  EXPECT_EQ(document.LaidOutBox(u"a").StitchedSize().height,
            button->StitchedSize().height);
}

TEST(ControlPartsTest, ColorInputs) {
  const ControlDocument document(
      u"<body><input id=a type=color>"
      u"<input id=b type=color style='width: 100px; height: 60px'>"
      u"<input id=c type=color style='writing-mode: vertical-rl'>");
  EXPECT_EQ(document.Size(u"a"), "50x27");
  EXPECT_EQ(document.Part(u"a", kColorSwatchWrapper), "44x23@3,2");
  EXPECT_EQ(document.Part(u"a", kColorSwatch), "40x15@5,6");
  EXPECT_EQ(document.Part(u"b", kColorSwatchWrapper), "94x56@3,2");
  EXPECT_EQ(document.Part(u"b", kColorSwatch), "90x48@5,6");
  EXPECT_EQ(document.Size(u"c"), "27x50");
}

TEST(ControlPartsTest, Meters) {
  const ControlDocument document(
      u"<body><meter id=a value=.25></meter>"
      u"<meter id=b value=.25 style='appearance: none'></meter>"
      u"<meter id=c value=5 max=10 style='appearance: none; width: 200px; "
      u"height: 40px'></meter>");
  EXPECT_EQ(document.Size(u"a"), "80x16");
  EXPECT_EQ(document.Part(u"a", kPseudoMeterInnerElement), "80x16@0,0");
  // The bar is in the second of three rows.
  EXPECT_EQ(document.Part(u"a", kMeterBar), "80x8@0,4");
  // It has a border as long as the control has its native look.
  EXPECT_EQ(document.Part(u"a", kOptimumValue), "19.5x6@1,5");
  EXPECT_EQ(document.Part(u"b", kMeterBar), "80x8@0,4");
  EXPECT_EQ(document.Part(u"b", kOptimumValue), "20x8@0,4");
  EXPECT_EQ(document.Part(u"c", kMeterBar), "200x20@0,10");
  EXPECT_EQ(document.Part(u"c", kOptimumValue), "100x20@0,10");

  document.ById(u"b").SetAttributeWithoutValidation(u"value", u".5");
  EXPECT_EQ(document.Part(u"b", kOptimumValue), "40x8@0,4");
  document.SetStyle(u"a", u"appearance: none");
  EXPECT_EQ(document.Part(u"a", kOptimumValue), "20x8@0,4");
}

// The parts have boxes only where the control has no native look.
TEST(ControlPartsTest, Progress) {
  const ControlDocument document(
      u"<body><progress id=a value=.25></progress>"
      u"<progress id=b value=.25 style='appearance: none'></progress>"
      u"<progress id=c style='appearance: none'></progress>");
  EXPECT_EQ(document.Size(u"a"), "160x16");
  EXPECT_EQ(document.Part(u"a", kProgressInnerElement), "none");
  EXPECT_EQ(document.Part(u"b", kProgressInnerElement), "160x16@0,0");
  EXPECT_EQ(document.Part(u"b", kProgressBar), "160x16@0,0");
  EXPECT_EQ(document.Part(u"b", kProgressValue), "40x16@0,0");
  EXPECT_EQ(document.Part(u"c", kProgressValue), "0x16@0,0");

  document.ById(u"b").SetAttributeWithoutValidation(u"max", u".5");
  EXPECT_EQ(document.Part(u"b", kProgressValue), "80x16@0,0");
  document.SetStyle(u"b", u"");
  EXPECT_EQ(document.Part(u"b", kProgressInnerElement), "none");
  document.SetStyle(u"a", u"appearance: none");
  EXPECT_EQ(document.Part(u"a", kProgressValue), "40x16@0,0");
}

// The parts are those of the new type.
TEST(ControlPartsTest, TypesChange) {
  const ControlDocument document(u"<body><input id=a type=range>");
  EXPECT_EQ(document.Size(u"a"), "129x16");
  document.Input(u"a").SetAttributeWithoutValidation(u"type", u"checkbox");
  EXPECT_EQ(document.Size(u"a"), "13x13");
  document.Input(u"a").SetAttributeWithoutValidation(u"type", u"color");
  EXPECT_EQ(document.Part(u"a", kColorSwatch), "40x15@5,6");
  document.Input(u"a").SetAttributeWithoutValidation(u"type", u"range");
  EXPECT_EQ(document.Part(u"a", kPseudoSliderThumb), "16x16@56.5,0");
}

}  // namespace

}  // namespace mitto
