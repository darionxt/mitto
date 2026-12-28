#include "mitto/test/dom/boxed_document.h"

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

std::string Describe(const LayoutObject& object) {
  if (const auto* const text = DynamicTo<LayoutText>(object)) {
    return base::StrCat({"'", base::UTF16ToUTF8(text->OriginalText()), "'"});
  }
  std::string description = "*";
  if (const Element* const element = object.GetElement()) {
    description = base::UTF16ToUTF8(element->LocalName());
    if (const std::u16string* const id = element->FindAttribute(u"id")) {
      description += "#" + base::UTF16ToUTF8(*id);
    }
  }
  std::string children;
  for (const LayoutObject* child = object.SlowFirstChild(); child;
       child = child->NextSibling()) {
    if (!children.empty()) {
      children += " ";
    }
    children += Describe(*child);
  }
  return children.empty() ? description
                          : base::StrCat({description, "(", children, ")"});
}

BoxedDocument::BoxedDocument(std::u16string_view markup,
                             const StyledDocumentOptions& options)
    : document_(markup, options),
      tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                    document_.Engine())) {}

BoxedDocument::~BoxedDocument() = default;

std::string BoxedDocument::Boxes() const {
  tree_->Update();
  const std::string boxes = InBody();
  const std::string view = StyleOfView();
  document_->DocumentElement()->SetNeedsNewBoxes();
  tree_->Update();
  EXPECT_EQ(boxes, InBody());
  EXPECT_EQ(view, StyleOfView());
  return boxes;
}

const ComputedStyle& BoxedDocument::StyleOf(
    std::u16string_view id,
    PseudoId pseudo_id,
    std::u16string_view argument) const {
  return *document_.Engine().EnsurePseudoElementStyle(ById(id), pseudo_id,
                                                      argument);
}

std::string BoxedDocument::Place(std::u16string_view id, int width) const {
  return PlaceOf(ById(id), width);
}
std::string BoxedDocument::Place(std::u16string_view host,
                                 std::u16string_view id) const {
  return PlaceOf(ById(host, id), /*width=*/800);
}

std::string BoxedDocument::PlaceOf(const Element& element, int width) const {
  tree_->Update();
  tree_->Layout(PhysicalSize(LayoutUnit(width), LayoutUnit(600)));
  const auto& box = *To<LayoutBox>(element.GetLayoutObject());
  const PhysicalSize size = box.StitchedSize();
  const PhysicalOffset offset = box.PhysicalLocation();
  const auto text = [](LayoutUnit value) {
    return base::NumberToString(value.ToDouble());
  };
  return base::StrCat({text(size.width), "x", text(size.height), "@",
                       text(offset.left), ",", text(offset.top)});
}

void BoxedDocument::SetStyle(std::u16string_view id,
                             std::u16string_view style) const {
  ById(id).SetAttributeWithoutValidation(u"style", std::u16string(style));
}

void BoxedDocument::SetClass(std::u16string_view id,
                             std::u16string_view names) const {
  ById(id).SetAttributeWithoutValidation(u"class", std::u16string(names));
}

void BoxedDocument::Remove(std::u16string_view id) const {
  Element& element = ById(id);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  element.ParentNode()->RemoveChild(&element, exception_state);
}

void BoxedDocument::Move(std::u16string_view id,
                         std::u16string_view parent,
                         Node* next) const {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  ById(parent).InsertBefore(&ById(id), next, exception_state);
}

void BoxedDocument::MoveKeepingState(std::u16string_view id,
                                     std::u16string_view parent) const {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  ById(parent).MoveBefore(&ById(id), nullptr, exception_state);
  CHECK(!exception_state.HadException());
}

std::string BoxedDocument::InBody() const {
  const LayoutObject* const body =
      document_->Body() ? document_->Body()->GetLayoutObject() : nullptr;
  if (!body) {
    return "no body";
  }
  const std::string description = Describe(*body);
  const size_t start = description.find('(');
  return start == std::string::npos
             ? std::string()
             : description.substr(start + 1, description.size() - start - 2);
}

std::string BoxedDocument::StyleOfView() const {
  const ComputedStyle& style = View().Style();
  return base::StrCat(
      {style.IsHorizontalWritingMode() ? "horizontal " : "vertical ",
       style.Direction() == TextDirection::kRtl ? "rtl " : "ltr ",
       style.OverflowX() == EOverflow::kAuto ? "auto " : "other ",
       style.OverflowY() == EOverflow::kAuto ? "auto" : "other"});
}

}  // namespace mitto
