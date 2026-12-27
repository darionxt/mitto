// The user agent's shadow trees of a select, its options and its optgroups
// (select_type.h, html_option_element.h, html_opt_group_element.h), their boxes
// and their sizes (form_control_sizes.h). tests/test_page_select_boxes.py
// compares what a script sees of them with Chrome.

#include <cmath>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_opt_group_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_slot_element.h"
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
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Each character is 563/64 pixels wide, and a line 19 pixels high, which no
// line-height of the page's changes in a select with the theme's look.
constexpr char16_t kStyle[] =
    u"<!DOCTYPE html><style>select { font: 16px/20px Consolas; margin: 0 } "
    u"select::picker-icon, option::checkmark { display: none }"
    u"</style><body>";

constexpr LayoutUnit CharacterWidth(int count) {
  return LayoutUnit::FromRawValue(563 * count);
}

// 1.2em of 16 pixels, which every option of a list box is high at least, and a
// padding of 1.
constexpr LayoutUnit kRowHeight = LayoutUnit::FromRawValue(1228 + 64);

std::string ToString(LayoutUnit value) {
  return base::NumberToString(value.ToDouble());
}

std::string ToString(LayoutUnit width, LayoutUnit height) {
  return base::StrCat({ToString(width), "x", ToString(height)});
}

HTMLSelectElement& SelectOf(Element& element) {
  CHECK(element.HasHTMLTagName(u"select"));
  return static_cast<HTMLSelectElement&>(element);
}

HTMLOptionElement& OptionOf(Element& element) {
  CHECK(element.HasHTMLTagName(u"option"));
  return static_cast<HTMLOptionElement&>(element);
}

// What an option shows if it has the theme's look.
std::u16string LabelIn(const Element& option) {
  const ShadowRoot* const root = option.UserAgentShadowRoot();
  CHECK(root);
  const auto& container = static_cast<const Element&>(*root->FirstChild());
  EXPECT_EQ(container.ShadowPseudoId(), kPseudoOptionLabelContainer);
  return container.DescendantTextContent();
}

class SelectDocument final : public BoxedDocument {
 public:
  explicit SelectDocument(std::u16string_view markup)
      : BoxedDocument(base::StrCat({kStyle, markup})) {}

  HTMLSelectElement& Select(std::u16string_view id) const {
    return SelectOf(ById(id));
  }

  const LayoutBox& LaidOutBox(const Element& element) const {
    UpdateUserAgentTrees(**this);
    Place(u"select");
    const LayoutObject* const object = element.GetLayoutObject();
    CHECK(object);
    return *To<LayoutBox>(object);
  }

  std::string Size(std::u16string_view id = u"select") const {
    const PhysicalSize size = LaidOutBox(ById(id)).StitchedSize();
    return ToString(size.width, size.height);
  }

  // The box of `element` in the select's, such as "30x40@8,0".
  std::string PlaceIn(const Element& element) const {
    const LayoutBox& box = LaidOutBox(element);
    const PhysicalSize size = box.StitchedSize();
    const PhysicalOffset offset = LocalToAncestorPoint(
        box, PhysicalOffset(), &LaidOutBox(ById(u"select")));
    return base::StrCat({ToString(size.width, size.height), "@",
                         ToString(offset.left), ",", ToString(offset.top)});
  }
  std::string PlaceIn(std::u16string_view id) const {
    return PlaceIn(ById(id));
  }
};

TEST(SelectBoxesTest, Boxes) {
  const SelectDocument document(
      u"<select id=menu><option>ab<option id=o selected>cd<optgroup label=x>"
      u"<option>ef</optgroup></select>"
      u"<select id=list size=4><option id=p>a<b>b</b>c<optgroup id=g label=x>"
      u"<option id=q label=y>ef</optgroup><p>gh</p></select>"
      u"<select id=base style='appearance: base-select'><option>ab</select>");
  EXPECT_EQ(document.Boxes(),
            "select#menu(div('cd')) "
            "select#list(option#p('abc') optgroup#g(div('x') option#q('y'))) "
            "select#base(div('ab'))");
}

TEST(SelectBoxesTest, DropDowns) {
  // The room for the arrow is 4 pixels before the text and 16 after it.
  constexpr int kRoom = 4 + 16;
  constexpr int kBorders = 2;
  const auto width_of = [](LayoutUnit text) {
    return LayoutUnit(std::ceil(text.ToFloat())) + kRoom + kBorders;
  };

  const SelectDocument document(
      u"<select id=select><option id=a>ab<option id=b>abcdef</select>");
  EXPECT_EQ(document.Size(),
            ToString(width_of(CharacterWidth(6)), LayoutUnit(19 + 2 + 2)));
  const Element& inner_element = *document.Select(u"select").InnerElement();
  EXPECT_EQ(document.PlaceIn(inner_element), "53x21@5,1");

  document.SetStyle(u"select", u"padding: 5px 9px");
  EXPECT_EQ(document.Size(),
            ToString(width_of(CharacterWidth(6)) + 18, LayoutUnit(23 + 10)));
  EXPECT_EQ(document.PlaceIn(inner_element), "53x21@14,6");

  // The text of each option counts with the select's style.
  document.SetStyle(u"select", u"letter-spacing: 3px");
  EXPECT_EQ(document.Size(),
            ToString(width_of(CharacterWidth(6) + 18), LayoutUnit(23)));
  document.SetStyle(u"b", u"font-size: 50px; letter-spacing: 9px");
  document.SetStyle(u"select", u"");
  EXPECT_EQ(document.Size(),
            ToString(width_of(CharacterWidth(6)), LayoutUnit(23)));

  document.SetStyle(u"select", u"width: 200px; height: 63px");
  EXPECT_EQ(document.Size(), "200x63");
  EXPECT_EQ(document.PlaceIn(inner_element), "178x21@5,21");

  document.SetStyle(u"select", u"direction: rtl");
  EXPECT_EQ(document.PlaceIn(inner_element), "53x21@17,1");

  // Without the theme's look there is no arrow, and the page's line height
  // holds.
  document.SetStyle(u"select", u"appearance: none");
  EXPECT_EQ(document.Size(), "55x22");
  EXPECT_EQ(document.PlaceIn(inner_element), "53x20@1,1");

  // It shows the first option, which is chosen.
  document.SetStyle(u"select", u"field-sizing: content");
  EXPECT_EQ(document.Size(),
            ToString(CharacterWidth(2) + kRoom + kBorders, LayoutUnit(23)));

  document.SetStyle(u"select", u"contain: size");
  EXPECT_EQ(document.Size(), "22x23");
}

TEST(SelectBoxesTest, WidestOption) {
  const auto size_of = [](std::u16string_view inside) {
    return SelectDocument(
               base::StrCat({u"<select id=select>", inside, u"</select>"}))
        .Size();
  };
  const auto width = [](int characters) {
    return ToString(
        LayoutUnit(std::ceil(CharacterWidth(characters).ToFloat())) + 22,
        LayoutUnit(23));
  };
  EXPECT_EQ(size_of(u""), "22x23");
  EXPECT_EQ(size_of(u"<option>  a   b  "), width(3));
  EXPECT_EQ(size_of(u"<option label=abcd>a"), width(4));
  EXPECT_EQ(size_of(u"<option label=''>ab"), width(2));
  // Four spaces stand before the text of an option in a group, whose own label
  // doesn't count.
  EXPECT_EQ(size_of(u"<optgroup label=abcdefghi><option>ab</optgroup>"),
            width(6));
  EXPECT_EQ(size_of(u"<option>ab<option hidden>abcdef"), width(6));

  const SelectDocument several(
      u"<select id=select multiple size=1><option>a<option>b</select>");
  // "2 selected".
  EXPECT_EQ(several.Size(), width(10));
}

TEST(SelectBoxesTest, ListBoxes) {
  // Beside the scrollbar.
  const auto size_of = [](LayoutUnit width, LayoutUnit row, int rows) {
    return ToString(width + 15 + 2, row * rows + 2);
  };

  const SelectDocument document(
      u"<select id=select size=3><option id=a>ab<option id=b>abcdef</select>");
  const LayoutUnit width = CharacterWidth(6) + 4;
  EXPECT_EQ(document.Size(), size_of(width, kRowHeight, 3));
  EXPECT_EQ(document.PlaceIn(u"a"),
            base::StrCat({ToString(width, kRowHeight), "@1,1"}));
  EXPECT_EQ(document.PlaceIn(u"b"),
            base::StrCat({ToString(width, kRowHeight), "@1,",
                          ToString(kRowHeight + 1)}));

  document.SetStyle(u"select", u"scrollbar-width: none");
  EXPECT_EQ(document.Size(), ToString(width + 2, kRowHeight * 3 + 2));
  document.SetStyle(u"select", u"line-height: 50px");
  EXPECT_EQ(document.Size(), size_of(width, kRowHeight, 3));

  // Each row is as high as the highest option.
  document.SetStyle(u"b", u"height: 40px");
  EXPECT_EQ(document.Size(), size_of(width, LayoutUnit(41), 3));
  document.SetStyle(u"b", u"");
  EXPECT_EQ(document.Size(), size_of(width, kRowHeight, 3));

  document.ById(u"select").SetAttributeWithoutValidation(u"size", u"5");
  EXPECT_EQ(document.Size(), size_of(width, kRowHeight, 5));

  // Without an option a row is as high as a line and its padding.
  document.Remove(u"a");
  document.Remove(u"b");
  EXPECT_EQ(document.Size(), size_of(LayoutUnit(), LayoutUnit(20), 5));

  const SelectDocument several(
      u"<select id=select multiple><option>a</select>");
  EXPECT_EQ(several.Size(), size_of(CharacterWidth(1) + 4, kRowHeight, 4));
}

TEST(SelectBoxesTest, GroupsInListBoxes) {
  const SelectDocument document(
      u"<select id=select size=4><optgroup id=group label=abcdefgh>"
      u"<option id=a>ab<option id=b>abc</optgroup><option id=c>d</select>");
  const auto& group =
      static_cast<const HTMLOptGroupElement&>(document.ById(u"group"));
  const LayoutUnit width = CharacterWidth(8) + 4;
  const auto place = [&](LayoutUnit height, int row) {
    return base::StrCat(
        {ToString(width, height), "@1,", ToString(kRowHeight * row + 1)});
  };
  EXPECT_EQ(document.PlaceIn(*group.LabelElement()), place(kRowHeight, 0));
  EXPECT_EQ(document.PlaceIn(u"a"), place(kRowHeight, 1));
  EXPECT_EQ(document.PlaceIn(u"b"), place(kRowHeight, 2));
  EXPECT_EQ(document.PlaceIn(u"group"), place(kRowHeight * 3, 0));
  EXPECT_EQ(document.PlaceIn(u"c"), place(kRowHeight, 3));
}

TEST(SelectBoxesTest, BaseAppearance) {
  // Half an em at each side and a quarter above and below.
  const auto size_of = [](int characters) {
    return ToString(CharacterWidth(characters) + 16 + 2,
                    LayoutUnit(20 + 8 + 2));
  };
  const SelectDocument document(
      u"<style>select { appearance: base-select }</style>"
      u"<select id=select><option>ab<option>abcdef</select>");
  // Only the option that is chosen counts.
  EXPECT_EQ(document.Size(), size_of(2));
  document.Select(u"select").SetSelectedIndex(1);
  EXPECT_EQ(document.Size(), size_of(6));

  const SelectDocument with_button(
      u"<style>select { appearance: base-select }</style><select id=select>"
      u"<button><b id=b>abcd</b></button><option>abcdef</select>");
  EXPECT_EQ(with_button.Size(), size_of(4));
  EXPECT_TRUE(with_button.ById(u"b").GetLayoutObject() != nullptr);
  EXPECT_FALSE(with_button.Select(u"select").InnerElement()->GetLayoutObject());
  with_button.SetStyle(u"select", u"appearance: auto");
  with_button.Size();
  EXPECT_FALSE(with_button.ById(u"b").GetLayoutObject());
  EXPECT_TRUE(with_button.Select(u"select").InnerElement()->GetLayoutObject() !=
              nullptr);

  const SelectDocument list(
      u"<style>select { appearance: base-select }</style><select id=select "
      u"size=3><option id=a>a<b>b</b><option id=b>abcdef</select>");
  const LayoutUnit width = CharacterWidth(6) + 16;
  EXPECT_EQ(list.Size(), ToString(width + 2, LayoutUnit(3 * 24 + 2)));
  EXPECT_EQ(list.PlaceIn(u"b"),
            base::StrCat({ToString(width, LayoutUnit(24)), "@1,25"}));
}

// The boxes bring what a select shows up to date.
TEST(SelectTreesTest, Label) {
  ShownDocument document(
      u"<select id=select><option id=a> a  b <option id=b>cd</select>");
  HTMLSelectElement& select = SelectOf(document.ById(u"select"));
  const auto label = [&] {
    (*document).UpdateStyleAndLayoutTree();
    return select.InnerElement()->DescendantTextContent();
  };
  EXPECT_EQ(label(), u"a b");
  select.SetSelectedIndex(1);
  EXPECT_EQ(label(), u"cd");
  OptionOf(document.ById(u"b")).SetText(u"ef");
  EXPECT_EQ(label(), u"ef");
  document.ById(u"b").SetAttributeWithoutValidation(u"label", u"gh");
  EXPECT_EQ(label(), u"gh");
  document.ById(u"b").SetAttributeWithoutValidation(u"label", u"");
  EXPECT_EQ(label(), u"ef");
  select.SetSelectedIndex(-1);
  EXPECT_EQ(label(), u"");

  // No option has a tree while it has no box.
  EXPECT_FALSE(document.ById(u"a").UserAgentShadowRoot());
  EXPECT_FALSE(document.ById(u"b").UserAgentShadowRoot());

  select.SetAttributeWithoutValidation(u"multiple", u"");
  select.SetAttributeWithoutValidation(u"size", u"1");
  EXPECT_EQ(label(), u"0 selected");
  OptionOf(document.ById(u"a")).SetSelectedForBinding(true);
  EXPECT_EQ(label(), u"a b");
  OptionOf(document.ById(u"b")).SetSelectedForBinding(true);
  EXPECT_EQ(label(), u"2 selected");
}

TEST(SelectTreesTest, OptionsOfListBoxes) {
  ShownDocument document(
      u"<select id=select><option id=a>a<i id=i></i><optgroup id=group label=x>"
      u"<option id=b>b</optgroup></select>");
  Element& select = document.ById(u"select");
  (*document).UpdateStyleAndLayoutTree();
  // Those of a closed drop-down have a style, but no box. One with an element
  // has its tree, whose slot, which does not show, leaves that without a style.
  EXPECT_TRUE(document.ById(u"a").GetComputedStyle());
  EXPECT_TRUE(document.ById(u"b").GetComputedStyle());
  EXPECT_FALSE(document.ById(u"b").GetLayoutObject());
  EXPECT_FALSE(document.ById(u"b").UserAgentShadowRoot());
  EXPECT_EQ(LabelIn(document.ById(u"a")), u"a");
  EXPECT_FALSE(document.ById(u"i").GetComputedStyle());

  select.SetAttributeWithoutValidation(u"size", u"3");
  (*document).UpdateStyleAndLayoutTree();
  EXPECT_FALSE(SelectOf(select).InnerElement());
  EXPECT_EQ(LabelIn(document.ById(u"a")), u"a");
  EXPECT_EQ(LabelIn(document.ById(u"b")), u"b");

  OptionOf(document.ById(u"b")).SetText(u"  new  text ");
  (*document).UpdateStyleAndLayoutTree();
  EXPECT_EQ(LabelIn(document.ById(u"b")), u"new text");
  document.ById(u"b").SetAttributeWithoutValidation(u"label", u"label");
  (*document).UpdateStyleAndLayoutTree();
  EXPECT_EQ(LabelIn(document.ById(u"b")), u"label");

  auto& group = static_cast<HTMLOptGroupElement&>(document.ById(u"group"));
  EXPECT_EQ(group.LabelElement()->DescendantTextContent(), u"x");
  group.SetAttributeWithoutValidation(u"label", u"y");
  (*document).UpdateStyleAndLayoutTree();
  EXPECT_EQ(group.LabelElement()->DescendantTextContent(), u"y");

  // They keep it as the select becomes a drop-down again.
  select.SetAttributeWithoutValidation(u"size", u"1");
  OptionOf(document.ById(u"a")).SetText(u"c");
  (*document).UpdateStyleAndLayoutTree();
  EXPECT_EQ(SelectOf(select).InnerElement()->DescendantTextContent(), u"c");
  EXPECT_EQ(LabelIn(document.ById(u"a")), u"c");
}

// What no script may see of the trees, by each way in.
TEST(SelectTreesTest, HiddenFromScripts) {
  const SelectDocument document(
      u"<p id=p><select id=select size=2><optgroup id=group label=x><option "
      u"id=a>a</optgroup></select><select id=menu><option id=b>b</select></p>");
  Document& page = *document;
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  for (const std::u16string_view id : {u"select", u"group", u"a", u"menu"}) {
    SCOPED_TRACE(id);
    const Element& element = document.ById(id);
    const ShadowRoot* const root = element.UserAgentShadowRoot();
    ASSERT_TRUE(root);
    EXPECT_FALSE(element.OpenShadowRoot());
    EXPECT_FALSE(element.AuthorShadowRoot());
    EXPECT_FALSE(element.AssignedSlotForBinding());
    for (Node* node = root->FirstChild(); node; node = node->NextInTree(root)) {
      EXPECT_FALSE(element.Contains(node));
      EXPECT_FALSE(page.Contains(node));
    }
  }
  Element& p = document.ById(u"p");
  EXPECT_EQ(p.InnerHTML(),
            u"<select id=\"select\" size=\"2\"><optgroup id=\"group\" "
            u"label=\"x\"><option id=\"a\">a</option></optgroup></select>"
            u"<select id=\"menu\"><option id=\"b\">b</option></select>");
  EXPECT_EQ(p.DescendantTextContent(), u"ab");
  EXPECT_FALSE(page.QuerySelector(u"slot, span, div", exception_state));

  const cppgc::Persistent<Node> clone =
      p.CloneNode(/*deep=*/true, exception_state);
  EXPECT_EQ(static_cast<const Element&>(*clone).InnerHTML(), p.InnerHTML());
  EXPECT_FALSE(
      static_cast<const Element&>(*clone->FirstChild()).UserAgentShadowRoot());
}

}  // namespace

}  // namespace mitto
