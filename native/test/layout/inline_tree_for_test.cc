#include "mitto/test/layout/inline_tree_for_test.h"

#include <optional>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/fixed_flat_map.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/layout_object_factory.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// Chrome's styles for the elements that are not plain inline ones.
constexpr auto kElementStyles =
    base::MakeFixedFlatMap<std::u16string_view, std::string_view>({
        {u"div", "display: block"},
        {u"p", "display: block"},
        {u"pre", "display: block; white-space: pre"},
        {u"rt", "display: ruby-text"},
        {u"ruby", "display: ruby"},
    });

scoped_refptr<const ComputedStyle> StyleOf(const Element& element,
                                           const ComputedStyle& parent_style) {
  ComputedStyleBuilder builder(ComputedStyle::Initial(), parent_style);
  std::string declarations;
  const std::u16string name = element.LocalName();
  if (const auto style = kElementStyles.find(name);
      style != kElementStyles.end()) {
    base::StrAppend(&declarations, {style->second, ";"});
  }
  if (const std::optional<std::u16string> direction =
          element.GetAttribute(u"dir")) {
    base::StrAppend(
        &declarations,
        {"direction:", base::UTF16ToUTF8(*direction),
         "; unicode-bidi:", name == u"bdo" ? "isolate-override;" : "isolate;"});
  }
  if (const std::optional<std::u16string> style =
          element.GetAttribute(u"style")) {
    declarations += base::UTF16ToUTF8(*style);
  }
  BoxTreeForTest::SetDeclarations(builder, declarations);
  // The lines of `text-decoration` go on to the boxes in it, but not into ruby
  // text, as the style adjuster has it.
  builder.SetBaseTextDecorationData(
      builder.Display() == EDisplay::kRubyText
          ? TextDecorationLine::kNone
          : parent_style.AppliedTextDecorationData());
  return builder.BuildStyle();
}

// The nodes after `node` in `root`'s tree, or null at the end.
const Node* NextNode(const Node& node, const Node& root) {
  if (node.FirstChild()) {
    return node.FirstChild();
  }
  const Node* next = &node;
  while (next != &root && !next->NextSibling()) {
    next = next->ParentNode();
  }
  return next == &root ? nullptr : next->NextSibling();
}

std::string_view ToString(InlineItem::InlineItemType type) {
  switch (type) {
    case InlineItem::kText:
      return "text";
    case InlineItem::kControl:
      return "control";
    case InlineItem::kAtomicInline:
      return "atomic";
    case InlineItem::kBlockInInline:
      return "block";
    case InlineItem::kOpenTag:
      return "open";
    case InlineItem::kCloseTag:
      return "close";
    case InlineItem::kFloating:
      return "float";
    case InlineItem::kOutOfFlowPositioned:
      return "positioned";
    case InlineItem::kListMarker:
      return "marker";
    case InlineItem::kBidiControl:
      return "bidi";
    case InlineItem::kOpenRubyColumn:
      return "open-ruby";
    case InlineItem::kCloseRubyColumn:
      return "close-ruby";
    case InlineItem::kRubyLinePlaceholder:
      return "placeholder";
  }
  NOTREACHED();
}

std::string DumpItem(const InlineItem& item) {
  return base::StrCat({ToString(item.Type()), "(",
                       base::NumberToString(item.StartOffset()), ",",
                       base::NumberToString(item.EndOffset()), ")"});
}

std::string DumpUnit(const OffsetMappingUnit& unit) {
  const std::string dom =
      base::StrCat({base::NumberToString(unit.DOMStart()), "-",
                    base::NumberToString(unit.DOMEnd())});
  const std::string start = base::NumberToString(unit.TextContentStart());
  if (unit.IsCollapsed()) {
    CHECK_EQ(unit.TextContentStart(), unit.TextContentEnd());
    return base::StrCat({dom, ">", start});
  }
  return base::StrCat(
      {dom, unit.GetType() == OffsetMappingUnitType::kIdentity ? "=" : "~",
       start, "-", base::NumberToString(unit.TextContentEnd())});
}

}  // namespace

InlineTreeForTest::InlineTreeForTest(std::u16string_view markup) {
  Element& context = tree_.CreateElement(u"div");
  const NodeVector nodes = ParseHtmlFragment(context, markup);
  CHECK(!nodes.empty());
  CHECK(nodes.front()->IsElementNode());
  root_ = static_cast<Element*>(nodes.front().Get());
  AddBoxes(tree_.View(), *root_);
  block_ = To<LayoutBlockFlow>(tree_.View().LastChild());
}

InlineTreeForTest::~InlineTreeForTest() = default;

Element& InlineTreeForTest::GetElement(std::u16string_view id) const {
  for (const Node* node = root_.Get(); node; node = NextNode(*node, *root_)) {
    if (node->IsElementNode()) {
      const auto* const element = static_cast<const Element*>(node);
      if (element->GetAttribute(u"id") == id) {
        return const_cast<Element&>(*element);
      }
    }
  }
  NOTREACHED() << base::UTF16ToUTF8(id);
}

LayoutObject& InlineTreeForTest::BoxOf(std::u16string_view id) const {
  return BoxOf(GetElement(id));
}

LayoutObject& InlineTreeForTest::BoxOf(const Node& node) const {
  for (LayoutObject* box = block_.Get(); box;
       box = box->NextInPreOrder(block_.Get())) {
    if (box->GetNode() == &node) {
      return *box;
    }
  }
  NOTREACHED();
}

LayoutObject* InlineTreeForTest::Add(LayoutObject& parent,
                                     std::u16string_view markup,
                                     LayoutObject* before) {
  const NodeVector nodes = ParseHtmlFragment(*root_, markup);
  CHECK_EQ(nodes.size(), 1u);
  return AddBoxes(parent, *nodes.front(), before);
}

// static
void InlineTreeForTest::AddStyle(LayoutObject& box,
                                 std::string_view declarations) {
  ComputedStyleBuilder builder(box.Style());
  BoxTreeForTest::SetDeclarations(builder, declarations);
  box.SetStyle(builder.BuildStyle());
}

MinMaxSizes InlineTreeForTest::ContentSizes() const {
  const InlineNode node(block_);
  const ComputedStyle& style = node.Style();
  const ConstraintSpace space =
      ConstraintSpaceBuilder(style.GetWritingMode(),
                             style.GetWritingDirection(), /*is_new_fc=*/false)
          .ToConstraintSpace();
  return node
      .ComputeMinMaxSizes(style.GetWritingMode(), space,
                          MinMaxSizesInput::Unconstrained())
      .sizes;
}

const InlineNodeData& InlineTreeForTest::Data() const {
  Update();
  const InlineNodeData* const data = block_->GetInlineNodeData();
  CHECK(data);
  return *data;
}

std::string InlineTreeForTest::ItemsWithLevels() const {
  std::vector<std::string> items;
  const InlineItems& all_items = Data().items;
  for (size_t i = 0; i < all_items.size(); ++i) {
    items.push_back(
        base::StrCat({DumpItem(*all_items[i]), ":",
                      base::NumberToString(all_items[i]->BidiLevel())}));
  }
  return base::JoinString(items, " ");
}

// static
std::string InlineTreeForTest::DumpItems(const InlineItems& items) {
  std::vector<std::string> texts;
  for (size_t i = 0; i < items.size(); ++i) {
    texts.push_back(DumpItem(*items[i]));
  }
  return base::JoinString(texts, " ");
}

std::string InlineTreeForTest::Units() const {
  std::string units;
  const LayoutObject* box = nullptr;
  for (const OffsetMappingUnit& unit : Mapping().GetUnits()) {
    if (&unit.GetLayoutObject() == box) {
      units += ' ';
    } else {
      base::StrAppend(&units, {box ? "] [" : "["});
      box = &unit.GetLayoutObject();
    }
    units += DumpUnit(unit);
  }
  if (box) {
    units += ']';
  }
  return units;
}

std::string InlineTreeForTest::CollapsedOffsets() const {
  const OffsetMapping& mapping = Mapping();
  std::string offsets;
  for (const Node* node = root_.Get(); node; node = NextNode(*node, *root_)) {
    if (!node->IsTextNode()) {
      continue;
    }
    const uint32_t length = base::checked_cast<uint32_t>(
        static_cast<const mitto::Text*>(node)->Data().size());
    std::vector<std::string> collapsed;
    for (const OffsetMappingUnit& unit :
         mapping.GetMappingUnitsForDOMRange(*node, 0, length)) {
      if (!unit.IsCollapsed()) {
        continue;
      }
      for (uint32_t i = unit.DOMStart(); i < unit.DOMEnd(); ++i) {
        collapsed.push_back(base::NumberToString(i));
      }
    }
    base::StrAppend(&offsets, {"{", base::JoinString(collapsed, ", "), "}"});
  }
  return offsets;
}

LayoutObject* InlineTreeForTest::AddBoxes(LayoutObject& parent,
                                          Node& node,
                                          LayoutObject* before) {
  if (node.IsTextNode()) {
    auto* const text = bindings::MakeGarbageCollected<LayoutText>(
        &node, static_cast<mitto::Text&>(node).Data());
    text->SetStyle(base::WrapRefCounted(&parent.Style()));
    parent.AddChild(text, before);
    return text;
  }
  if (!node.IsElementNode()) {
    return nullptr;
  }
  auto& element = static_cast<Element&>(node);
  const scoped_refptr<const ComputedStyle> style =
      StyleOf(element, parent.Style());
  LayoutObject* const box = CreateLayoutObject(element, *style);
  CHECK(box);
  box->SetStyle(style);
  parent.AddChild(box, before);
  for (Node* child = element.FirstChild(); child;
       child = child->NextSibling()) {
    AddBoxes(*box, *child);
  }
  return box;
}

}  // namespace mitto
