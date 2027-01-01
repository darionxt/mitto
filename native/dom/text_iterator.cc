// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov.
// Copyright (C) 2004, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/text_iterator.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/table/layout_table.h"
#include "mitto/layout/table/layout_table_cell.h"
#include "mitto/layout/table/layout_table_row.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

using layout_tree_builder_traversal::HasDisplayContentsStyle;

// What Blink's TextIteratorBehavior has that differs between the uses.
struct TextIteratorBehavior {
  bool skips_unselectable_content = false;
  bool emits_characters_between_all_visible_positions = false;
  bool emits_small_x_for_text_security = false;
  bool emits_original_text = false;
  bool ignores_style_visibility = false;
  bool enters_text_controls = false;
  bool ignores_css_text_transforms = false;
  bool emits_image_alt_text = false;
};

constexpr TextIteratorBehavior kSelectionToString = {
    .skips_unselectable_content = true};
constexpr TextIteratorBehavior kCaretText = {
    .emits_characters_between_all_visible_positions = true,
    .emits_small_x_for_text_security = true};
constexpr TextIteratorBehavior kOriginalText = {.emits_original_text = true};
constexpr TextIteratorBehavior kOriginalTextIgnoringVisibility = {
    .emits_original_text = true,
    .ignores_style_visibility = true};
constexpr TextIteratorBehavior kClipboardText = {
    .skips_unselectable_content = true,
    .enters_text_controls = true,
    .ignores_css_text_transforms = true,
    .emits_image_alt_text = true};

// The node that `node` is in, where a shadow root is in its host.
template <typename Strategy>
const Node* ParentCrossingShadowBoundaries(const Node& node);
template <>
const Node* ParentCrossingShadowBoundaries<EditingStrategy>(const Node& node) {
  return node.ParentOrShadowHostNode();
}
template <>
const Node* ParentCrossingShadowBoundaries<EditingInFlatTreeStrategy>(
    const Node& node) {
  return FlatTreeTraversal::Parent(node);
}

// Checks if Advance() skips the descendants of `node`, which is the case if
// `node` is neither a shadow root nor the owner of a layout object.
bool NotSkipping(const Node& node) {
  return node.GetLayoutObject() || HasDisplayContentsStyle(node) ||
         (node.IsShadowRoot() &&
          static_cast<const ShadowRoot&>(node).Host()->GetLayoutObject());
}

template <typename Strategy>
const Node* StartNode(const Node& start_container, uint32_t start_offset) {
  if (start_container.IsCharacterDataNode()) {
    return &start_container;
  }
  if (const Node* const child =
          Strategy::ChildAt(start_container, start_offset)) {
    return child;
  }
  if (!start_offset) {
    return &start_container;
  }
  return Strategy::NextSkippingChildren(start_container);
}

template <typename Strategy>
const Node* EndNode(const Node& end_container, uint32_t end_offset) {
  if (!end_container.IsCharacterDataNode() && end_offset) {
    return Strategy::ChildAt(end_container, end_offset - 1);
  }
  return nullptr;
}

// This function is like Range::PastLastNode, except for the fact that it can
// climb up out of shadow trees and ignores all nodes that will be skipped in
// Advance().
template <typename Strategy>
const Node* PastLastNode(const Node& range_end_container,
                         uint32_t range_end_offset) {
  if (!range_end_container.IsCharacterDataNode() &&
      NotSkipping(range_end_container)) {
    for (const Node* next =
             Strategy::ChildAt(range_end_container, range_end_offset);
         next; next = Strategy::NextSibling(*next)) {
      if (NotSkipping(*next)) {
        return next;
      }
    }
  }
  for (const Node* node = &range_end_container; node;) {
    const Node* const parent = ParentCrossingShadowBoundaries<Strategy>(*node);
    if (parent && NotSkipping(*parent)) {
      if (const Node* const next = Strategy::NextSibling(*node)) {
        return next;
      }
    }
    node = parent;
  }
  return nullptr;
}

bool IsRenderedAsTable(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return node.IsElementNode() && layout_object && layout_object->IsTable();
}

// Whether `node`, whose box is `layout_object`, shows something else than text.
// Blink asks for an image, for what holds another document and for some
// elements by name. The box of a video, an audio, a canvas or an svg is none of
// these, though it is replaced too.
bool IsReplacedForText(const Node& node, const LayoutObject& layout_object) {
  if (!node.IsElementNode() ||
      !static_cast<const Element&>(node).IsHTMLElement()) {
    return false;
  }
  if (static_cast<const HTMLElement&>(node).IsFormControlElement()) {
    return true;
  }
  static constexpr std::u16string_view kWhateverTheBox[] = {
      u"img", u"legend", u"meter", u"progress"};
  static constexpr std::u16string_view kNotAnImage[] = {u"audio", u"canvas",
                                                        u"frameset", u"video"};
  const auto is_named = [&](std::u16string_view name) {
    return IsHTMLElementNamed(node, name);
  };
  return std::ranges::any_of(kWhateverTheBox, is_named) ||
         (layout_object.IsLayoutReplaced() &&
          std::ranges::none_of(kNotAnImage, is_named));
}

// The text of `node` in the place of its image, or null if it is none.
std::optional<std::u16string> AltTextOf(const Node& node) {
  if (IsHTMLElementNamed(node, u"img")) {
    for (const std::u16string_view name : {u"alt", u"title"}) {
      if (const std::u16string* const value =
              static_cast<const Element&>(node).FindAttribute(name)) {
        return *value;
      }
    }
    return std::u16string();
  }
  if (IsHTMLElementNamed(node, u"input") &&
      static_cast<const HTMLInputElement&>(node).IsImageButton()) {
    return static_cast<const HTMLInputElement&>(node).AltText();
  }
  return std::nullopt;
}

bool ShouldEmitTabBeforeNode(const Node& node) {
  // Table cells are delimited by tabs.
  const auto* const cell = DynamicTo<LayoutTableCell>(node.GetLayoutObject());
  if (!cell) {
    return false;
  }
  // Want a tab before every cell other than the first one.
  const LayoutTable* const table = To<LayoutTableRow>(*cell->Parent()).Table();
  return table && !table->IsFirstCell(*cell);
}

bool ShouldEmitNewlinesBeforeAndAfterNode(const Node& node) {
  // Block flow (versus inline flow) is represented by having
  // a newline both before and after the element.
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object) {
    if (HasDisplayContentsStyle(node)) {
      return false;
    }
    static constexpr std::u16string_view kBlocks[] = {
        u"blockquote", u"dd", u"div", u"dl", u"dt", u"h1", u"h2",
        u"h3",         u"h4", u"h5",  u"h6", u"hr", u"li", u"listing",
        u"ol",         u"p",  u"pre", u"tr", u"ul"};
    return std::ranges::any_of(kBlocks, [&](std::u16string_view name) {
      return IsHTMLElementNamed(node, name);
    });
  }

  // Need to make an exception for option and optgroup, because we want to
  // keep the legacy behavior before we added layoutObjects to them.
  if (IsHTMLElementNamed(node, u"option") ||
      IsHTMLElementNamed(node, u"optgroup")) {
    return false;
  }

  // Need to make an exception for table cells, because they are blocks, but we
  // want them tab-delimited rather than having newlines before and after.
  if (layout_object->IsTableCell()) {
    return false;
  }

  // Need to make an exception for table row elements, because they are neither
  // "inline" or "LayoutBlock", but we want newlines for them.
  if (const auto* const row = DynamicTo<LayoutTableRow>(layout_object)) {
    const LayoutTable* const table = row->Table();
    if (table && !table->IsInline()) {
      return true;
    }
  }

  return !layout_object->IsInline() && layout_object->IsLayoutBlock() &&
         !layout_object->IsFloatingOrOutOfFlowPositioned() &&
         !layout_object->IsBody();
}

template <typename Strategy>
bool ShouldEmitNewlineAfterNode(const Node& node) {
  // FIXME: It should be better but slower to create a VisiblePosition here.
  if (!ShouldEmitNewlinesBeforeAndAfterNode(node)) {
    return false;
  }
  // Check if this is the very last layoutObject in the document.
  // If so, then we should not emit a newline.
  const Node* next = &node;
  do {
    next = Strategy::NextSkippingChildren(*next);
    if (next && next->GetLayoutObject()) {
      return true;
    }
  } while (next);
  return false;
}

bool ShouldEmitExtraNewlineForNode(const Node& node) {
  // https://html.spec.whatwg.org/C/#the-innertext-idl-attribute
  // Append two required linebreaks after a P element.
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return layout_object && layout_object->IsBox() &&
         IsHTMLElementNamed(node, u"p");
}

bool FullyClipsContents(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object || !layout_object->IsBox() ||
      !layout_object->IsScrollContainer() || layout_object->IsLayoutView()) {
    return false;
  }
  return To<LayoutBox>(*layout_object).StitchedSize().IsEmpty();
}

bool IgnoresContainerClip(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object || layout_object->IsText()) {
    return false;
  }
  return layout_object->Style().HasOutOfFlowPosition();
}

// The box whose lines a caret at `position` is in, or that it is beside.
template <typename Strategy>
const LayoutObject* BlockOfLinesAt(const PositionTemplate<Strategy>& position) {
  const LayoutObject* const layout_object =
      position.AnchorNode()->GetLayoutObject();
  return layout_object && layout_object->IsInline()
             ? layout_object->FragmentItemsContainer()
             : layout_object;
}

// Blink's InSameLine() as far as the blocks tell, for candidates: it also has
// two lines of one block as two.
template <typename Strategy>
bool InSameBlockOfLines(const PositionTemplate<Strategy>& a,
                        const PositionTemplate<Strategy>& b) {
  return BlockOfLinesAt(a) == BlockOfLinesAt(b) &&
         RootEditableElementOf(a) == RootEditableElementOf(b);
}

// Iterates through the range, returning all the text, and 0-length
// boundaries at points where replaced elements break up the text flow.  The
// text comes back in chunks so as to optimize for performance of the iteration.
template <typename Strategy>
class TextIterator final {
  CPPGC_STACK_ALLOCATED();

 public:
  // [start, end] indicates the document range that the iteration should take
  // place within (both ends inclusive).
  TextIterator(const EphemeralRangeTemplate<Strategy>& range,
               const TextIteratorBehavior& behavior);
  TextIterator(const TextIterator&) = delete;
  TextIterator& operator=(const TextIterator&) = delete;

  bool AtEnd() const { return position_type_ == PositionType::kNone; }
  void Advance();

  // The current run, until Advance().
  std::u16string_view Text() const {
    return character_ ? std::u16string_view(&character_, 1) : text_;
  }
  // The place before or after the character at `offset` of Text().
  PositionTemplate<Strategy> GetPositionBefore(uint32_t offset) const;
  PositionTemplate<Strategy> GetPositionAfter(uint32_t offset) const;

 private:
  // The place `offset` code units after the start of the current run, which is
  // in a text.
  PositionTemplate<Strategy> PositionInRun(uint32_t offset) const;

  enum class Progress : uint8_t {
    kHandledNone,
    kHandledNode,
    kHandledChildren,
  };

  // Where the current run is: at `position_node_`, as a whole or before or
  // after it, or in it if it is a text, from `position_offset_` on.
  enum class PositionType : uint8_t {
    kNone,
    kBeforeNode,
    kAsNode,
    kAfterNode,
    kInText,
  };

  // Returns true if text is emitted from the remembered progress (if any).
  bool HandleRememberedProgress();
  void HandleNode(const LayoutObject& layout_object);
  void HandleTextNode();
  // Takes the units of the text from `text_offset_` on that are in the same
  // lines. A ::first-letter that floats is in other lines than the rest.
  // Returns false if there is none.
  bool CollectMappingUnits();
  // Returns true if more text is emitted without traversing to the next node.
  bool HandleRemainingTextRuns();
  void HandleReplacedElement(const LayoutObject& layout_object);
  void HandleNonTextNode(const LayoutObject& layout_object);

  void ExitNode();
  bool ShouldEmitSpaceBeforeAndAfterNode() const;
  bool ShouldRepresentNodeOffsetZero() const;
  void RepresentNodeOffsetZero();

  // Goes to the parent of `node_`, which has one.
  void GoToParent();
  void PushFullyClippedState(const Node& node);

  void EmitCharacter(char16_t character, PositionType type, const Node& node);
  // Emits a character *inside* `node_`, after its contents, in case it is a
  // block, because the run should start where the emitted character is
  // positioned visually.
  void EmitCharacterAfterContents(char16_t character);
  void EmitText(std::u16string_view text,
                PositionType type,
                uint32_t offset_in_node);

  const TextIteratorBehavior behavior_;
  // The range.
  const Node* const start_container_;
  const uint32_t start_offset_;
  const Node* const end_container_;
  const uint32_t end_offset_;
  // The child of `end_container_` before `end_offset_`, if any.
  const Node* const end_node_;
  const Node* const past_end_node_;

  // Current position, not necessarily of the text being returned, but position
  // as we walk through the tree.
  const Node* node_;
  Progress progress_ = Progress::kHandledNone;
  // For `node_` and each node that it is in, the outermost first: whether it
  // shows nothing of what is in it, as a scroll container without a size does,
  // or is itself in one that does.
  std::vector<bool> fully_clipped_;

  // Used when there is still some pending text from the current node; when
  // this is false, we go back to normal iterating.
  bool needs_another_newline_ = false;
  // Whether a Text node that shows was reached. Before one, no block gives a
  // line break where it ends.
  bool has_handled_text_ = false;

  // The rest of the current node's text that is in the range, and what of it is
  // in the same lines, whose text is `text_content_`.
  uint32_t text_offset_ = 0;
  uint32_t text_end_ = 0;
  HeapValueVector<OffsetMappingUnit> mapping_units_;
  size_t mapping_unit_index_ = 0;
  std::u16string_view text_content_;

  // The current run: `character_`, or `text_` if that is 0. A replaced
  // element's is empty.
  PositionType position_type_ = PositionType::kNone;
  const Node* position_node_ = nullptr;
  uint32_t position_offset_ = 0;
  char16_t character_ = 0;
  std::u16string_view text_;
  // What `text_` is of where it is neither of a node nor of its lines.
  std::u16string own_text_;

  // Used when deciding whether to emit a "positioning" (e.g. newline) before
  // any other content.
  bool has_emitted_ = false;
  char16_t last_character_ = 0;
};

template <typename Strategy>
TextIterator<Strategy>::TextIterator(
    const EphemeralRangeTemplate<Strategy>& range,
    const TextIteratorBehavior& behavior)
    : behavior_(behavior),
      start_container_(range.StartPosition().ComputeContainerNode()),
      start_offset_(range.StartPosition().ComputeOffsetInContainerNode()),
      end_container_(range.EndPosition().ComputeContainerNode()),
      end_offset_(range.EndPosition().ComputeOffsetInContainerNode()),
      end_node_(EndNode<Strategy>(*end_container_, end_offset_)),
      past_end_node_(PastLastNode<Strategy>(*end_container_, end_offset_)),
      node_(StartNode<Strategy>(*start_container_, start_offset_)) {
  if (!node_) {
    return;
  }

  // Push the state of each node starting with the earliest ancestor.
  CPPGC_PLUGIN_IGNORE("|node_| holds its ancestors.")
  std::vector<const Node*> ancestry;
  for (const Node* node = node_; node;
       node = ParentCrossingShadowBoundaries<Strategy>(*node)) {
    ancestry.push_back(node);
  }
  for (size_t i = ancestry.size(); i > 0; --i) {
    PushFullyClippedState(*ancestry[i - 1]);
  }

  // Identify the first run.
  Advance();
}

template <typename Strategy>
void TextIterator<Strategy>::Advance() {
  position_type_ = PositionType::kNone;
  position_node_ = nullptr;
  if (HandleRememberedProgress()) {
    return;
  }

  while (node_ && node_ != past_end_node_) {
    // if the range ends at offset 0 of an element, represent the
    // position, but not the content, of that element e.g. if the
    // node is a blockflow element, emit a newline that
    // precedes the element
    if (node_ == end_container_ && !end_offset_) {
      RepresentNodeOffsetZero();
      node_ = nullptr;
      return;
    }

    const LayoutObject* const layout_object = node_->GetLayoutObject();
    if (!layout_object) {
      // Shadow roots or display: contents elements don't have LayoutObjects,
      // but we want to visit children anyway. Nothing in an element that is
      // locked has a box or a style.
      progress_ = node_->IsShadowRoot() || HasDisplayContentsStyle(*node_)
                      ? std::max(progress_, Progress::kHandledNode)
                      : Progress::kHandledChildren;
    } else if (node_->IsElementNode() &&
               HidesContent(static_cast<const Element&>(*node_),
                            layout_object->Style())) {
      // If an element is locked, we shouldn't recurse down into its children
      // since they might not have up-to-date layout.
      progress_ = Progress::kHandledChildren;
    } else if (progress_ < Progress::kHandledNode) {
      // Handle the current node according to its type.
      if (!behavior_.skips_unselectable_content ||
          layout_object->Style().IsSelectable()) {
        HandleNode(*layout_object);
      }
      progress_ = Progress::kHandledNode;
      if (!AtEnd()) {
        return;
      }
    }

    // Find a new current node to handle in depth-first manner,
    // calling ExitNode() as we come back thru a parent node.
    //
    // 1. Iterate over child nodes, if we haven't done yet.
    const Node* next =
        progress_ < Progress::kHandledChildren &&
                !IsHTMLElementNamed(*node_, u"img") &&
                (behavior_.enters_text_controls || !IsTextControl(*node_))
            ? Strategy::FirstChild(*node_)
            : nullptr;
    if (!next) {
      // We are skipping children, check that `past_end_node_` is not a
      // descendant, since we shouldn't iterate past it.
      if (past_end_node_ && Strategy::IsDescendantOf(*past_end_node_, *node_)) {
        node_ = past_end_node_;
        progress_ = Progress::kHandledNone;
        return;
      }

      // 2. If we've already iterated children or they are not available, go
      // to the next sibling node.
      next = Strategy::NextSibling(*node_);
      // 3. If we are at the last child, go up the node tree until we find a
      // next sibling.
      while (!next && Strategy::Parent(*node_)) {
        if (node_ == end_node_ ||
            Strategy::IsDescendantOf(*end_container_,
                                     *Strategy::Parent(*node_))) {
          return;
        }
        GoToParent();
        if (!AtEnd()) {
          progress_ = Progress::kHandledChildren;
          return;
        }
        next = Strategy::NextSibling(*node_);
      }
      fully_clipped_.pop_back();
    }

    // set the new current node
    node_ = next;
    if (node_) {
      PushFullyClippedState(*node_);
    }
    progress_ = Progress::kHandledNone;
  }
}

template <typename Strategy>
void TextIterator<Strategy>::GoToParent() {
  // ExitNode() is invoked if `node_` is the last child under its parent,
  // irrespective of whether `node_` possesses a layout object. However, if any
  // block node resides within a node that has an inline layout it should not be
  // called.
  const bool had_layout_object = node_->GetLayoutObject();
  node_ = Strategy::Parent(*node_);
  fully_clipped_.pop_back();
  const Node* const parent = Strategy::Parent(*node_);
  const LayoutObject* const layout_object = node_->GetLayoutObject();
  const LayoutObject* const parent_layout_object =
      parent ? parent->GetLayoutObject() : nullptr;
  if (had_layout_object ||
      (layout_object && parent_layout_object &&
       layout_object->IsLayoutBlock() && !parent_layout_object->IsInline())) {
    ExitNode();
  }
}

template <typename Strategy>
bool TextIterator<Strategy>::HandleRememberedProgress() {
  // Handle remembered node that needed a newline after the text node's newline
  if (needs_another_newline_) {
    EmitCharacterAfterContents(u'\n');
    needs_another_newline_ = false;
    return true;
  }
  // Try to emit more text runs if we are handling a text node.
  return HandleRemainingTextRuns();
}

template <typename Strategy>
void TextIterator<Strategy>::HandleNode(const LayoutObject& layout_object) {
  if (layout_object.IsText() &&
      node_->GetNodeType() ==
          Node::kTextNode) {  // FIXME: What about kCdataSectionNode?
    if (!fully_clipped_.back()) {
      HandleTextNode();
    }
  } else if (IsReplacedForText(*node_, layout_object)) {
    HandleReplacedElement(layout_object);
  } else {
    HandleNonTextNode(layout_object);
  }
}

template <typename Strategy>
void TextIterator<Strategy>::HandleTextNode() {
  // Blink leaves out here the text that autofill suggests in a control's
  // shadow tree.
  has_handled_text_ = true;
  text_offset_ = node_ == start_container_ ? start_offset_ : 0;
  text_end_ =
      node_ == end_container_
          ? end_offset_
          : static_cast<uint32_t>(
                static_cast<const CharacterData*>(node_)->Data().size());
  mapping_units_.clear();
  mapping_unit_index_ = 0;
  HandleRemainingTextRuns();
}

template <typename Strategy>
bool TextIterator<Strategy>::CollectMappingUnits() {
  const LayoutObject* const layout_object =
      AssociatedLayoutObjectOf(*node_, text_offset_);
  const OffsetMapping* const mapping = OffsetMapping::GetFor(layout_object);
  if (!mapping) {
    return false;
  }
  // What Blink's OffsetMapping::GetText() gives.
  text_content_ = layout_object->FragmentItemsContainer()
                      ->GetInlineNodeData()
                      ->text_content;
  mapping_units_ =
      mapping->GetMappingUnitsForDOMRange(*node_, text_offset_, text_end_);
  mapping_unit_index_ = 0;
  // Else HandleRemainingTextRuns() would ask for the same again and again.
  return !mapping_units_.empty() &&
         mapping_units_.back().DOMEnd() > text_offset_;
}

template <typename Strategy>
bool TextIterator<Strategy>::HandleRemainingTextRuns() {
  while (text_offset_ < text_end_) {
    if (mapping_unit_index_ == mapping_units_.size() &&
        !CollectMappingUnits()) {
      text_offset_ = text_end_;
      break;
    }
    const OffsetMappingUnit& unit = mapping_units_[mapping_unit_index_];
    ++mapping_unit_index_;
    text_offset_ = unit.DOMEnd();
    if (unit.TextContentStart() == unit.TextContentEnd()) {
      continue;
    }
    const LayoutObject* const layout_object =
        AssociatedLayoutObjectOf(*node_, unit.DOMStart());
    if (!layout_object ||
        (layout_object->Style().Visibility() != EVisibility::kVisible &&
         !behavior_.ignores_style_visibility)) {
      continue;
    }
    const uint32_t length = unit.TextContentEnd() - unit.TextContentStart();
    std::u16string_view text =
        text_content_.substr(unit.TextContentStart(), length);
    if (behavior_.emits_small_x_for_text_security &&
        layout_object->Style().TextSecurity() != ETextSecurity::kNone) {
      own_text_.assign(length, u'x');
      text = own_text_;
    }
    if (behavior_.ignores_css_text_transforms &&
        layout_object->Style().TextTransform() != ETextTransform::kNone &&
        layout_object->Style().TextSecurity() == ETextSecurity::kNone) {
      own_text_ = static_cast<const CharacterData*>(node_)->Data().substr(
          unit.DOMStart(), unit.DOMEnd() - unit.DOMStart());
      if (!layout_object->Style().ShouldPreserveBreaks()) {
        std::ranges::replace(own_text_, u'\n', u' ');
        std::ranges::replace(own_text_, u'\t', u' ');
      }
      text = own_text_;
    }
    if (behavior_.emits_original_text) {
      text =
          std::u16string_view(static_cast<const CharacterData*>(node_)->Data())
              .substr(unit.DOMStart(), unit.DOMEnd() - unit.DOMStart());
    }
    EmitText(text, PositionType::kInText, unit.DOMStart());
    return true;
  }
  return false;
}

template <typename Strategy>
void TextIterator<Strategy>::HandleReplacedElement(
    const LayoutObject& layout_object) {
  if (fully_clipped_.back() ||
      (layout_object.Style().Visibility() != EVisibility::kVisible &&
       !behavior_.ignores_style_visibility)) {
    return;
  }
  if (behavior_.enters_text_controls && IsTextControl(*node_)) {
    // What is in it comes next.
    return;
  }
  if (behavior_.emits_characters_between_all_visible_positions) {
    // We want replaced elements to behave like punctuation for boundary
    // finding, so we use a comma.
    EmitCharacter(u',', PositionType::kAsNode, *node_);
    return;
  }
  if (behavior_.emits_image_alt_text) {
    if (std::optional<std::u16string> alt_text = AltTextOf(*node_)) {
      own_text_ = *std::move(alt_text);
      EmitText(own_text_, PositionType::kAsNode, /*offset_in_node=*/0);
      return;
    }
  }
  EmitText({}, PositionType::kAsNode, /*offset_in_node=*/0);
}

template <typename Strategy>
void TextIterator<Strategy>::HandleNonTextNode(
    const LayoutObject& layout_object) {
  if (layout_object.IsBR()) {
    EmitCharacter(u'\n', PositionType::kAsNode, *node_);
  } else if (behavior_.emits_characters_between_all_visible_positions &&
             IsHTMLElementNamed(*node_, u"hr")) {
    EmitCharacter(u' ', PositionType::kAsNode, *node_);
  } else {
    RepresentNodeOffsetZero();
  }
}

template <typename Strategy>
bool TextIterator<Strategy>::ShouldEmitSpaceBeforeAndAfterNode() const {
  return IsRenderedAsTable(*node_) &&
         (node_->GetLayoutObject()->IsInline() ||
          behavior_.emits_characters_between_all_visible_positions);
}

// Whether or not we should emit a character as we enter node_ (if it's a
// container) or as we hit it (if it's atomic).
template <typename Strategy>
bool TextIterator<Strategy>::ShouldRepresentNodeOffsetZero() const {
  if (behavior_.emits_characters_between_all_visible_positions &&
      IsRenderedAsTable(*node_)) {
    return true;
  }

  // Leave element positioned flush with start of a paragraph
  // (e.g. do not insert tab before a table cell at the start of a paragraph)
  if (last_character_ == u'\n') {
    return false;
  }

  // Otherwise, show the position if we have emitted any characters
  if (has_emitted_) {
    return true;
  }

  // We've not emitted anything yet. Generally, there is no need for any
  // positioning then. The only exception is when the element is visually not in
  // the same line as the start of the range (e.g. the range starts at the end
  // of the previous paragraph).
  // NOTE: Creating VisiblePositions and comparing them is relatively expensive,
  // so we make quicker checks to possibly avoid that. Another check that we
  // could make is is whether the inline vs block flow changed since the
  // previous visible element. I think we're already in a special enough case
  // that that won't be needed, tho.

  // No character needed if this is the first node in the range.
  if (node_ == start_container_) {
    return false;
  }

  // If we are outside the start container's subtree, assume we need to emit.
  // FIXME: start_container_ could be an inline block
  if (!Strategy::IsDescendantOf(*node_, *start_container_)) {
    return true;
  }

  // If we started as start_container_ offset 0 and the current node is a
  // descendant of the start container, we already had enough context to
  // correctly decide whether to emit after a preceding block. We chose not to
  // emit (has_emitted_ is false), so don't second guess that now.
  // NOTE: Is this really correct when node_ is not a leftmost descendant?
  // Probably immaterial since we likely would have already emitted something by
  // now.
  if (!start_offset_) {
    return false;
  }

  // If this node is unrendered or invisible the VisiblePosition checks below
  // won't have much meaning.
  // Additionally, if the range we are iterating over contains huge sections of
  // unrendered content, we would create VisiblePositions on every call to this
  // function without this check.
  const LayoutObject* const layout_object = node_->GetLayoutObject();
  if (!layout_object ||
      layout_object->Style().Visibility() != EVisibility::kVisible ||
      (layout_object->IsLayoutBlockFlow() &&
       !To<LayoutBox>(*layout_object).StitchedSize().height &&
       !IsHTMLElementNamed(*node_, u"body"))) {
    return false;
  }

  // The first check is needed because the start could be before the body, and
  // in that case we'll get null. We don't want to put in newlines at the start
  // in that case. The second check is needed because positions in non-HTML
  // content (like SVG) do not have visible positions, and we don't want to emit
  // for them either.
  const PositionTemplate<Strategy> start = CanonicalPositionOf(
      PositionTemplate<Strategy>(start_container_, start_offset_));
  const PositionTemplate<Strategy> current =
      CanonicalPositionOf(PositionTemplate<Strategy>::BeforeNode(*node_));
  return start.IsNotNull() && current.IsNotNull() &&
         !InSameBlockOfLines(start, current);
}

template <typename Strategy>
void TextIterator<Strategy>::RepresentNodeOffsetZero() {
  // Emit a character to show the positioning of node_.
  //
  // When we haven't been emitting any characters,
  // ShouldRepresentNodeOffsetZero() can create VisiblePositions, which is
  // expensive. So, we perform the inexpensive checks on `node_` to see if it
  // necessitates emitting a character first.
  char16_t character;
  if (ShouldEmitTabBeforeNode(*node_)) {
    character = u'\t';
  } else if (ShouldEmitNewlinesBeforeAndAfterNode(*node_)) {
    character = u'\n';
  } else if (ShouldEmitSpaceBeforeAndAfterNode()) {
    character = u' ';
  } else {
    return;
  }
  if (ShouldRepresentNodeOffsetZero()) {
    EmitCharacter(character, PositionType::kBeforeNode, *node_);
  }
}

template <typename Strategy>
void TextIterator<Strategy>::ExitNode() {
  // prevent emitting a newline when exiting a collapsed block at beginning of
  // the range
  // FIXME: !has_emitted_ does not necessarily mean there was a collapsed
  // block... it could have been an hr (e.g.). Also, a collapsed block could
  // have height (e.g. a table) and therefore look like a blank line.
  if (!has_emitted_) {
    return;
  }

  if (has_handled_text_ && ShouldEmitNewlineAfterNode<Strategy>(*node_)) {
    // use extra newline to represent margin bottom, as needed
    const bool add_newline = ShouldEmitExtraNewlineForNode(*node_);
    if (last_character_ != u'\n') {
      // insert a newline with a position following this block's contents.
      EmitCharacterAfterContents(u'\n');
      // remember whether to later add a newline for the current node
      DCHECK(!needs_another_newline_);
      needs_another_newline_ = add_newline;
    } else if (add_newline) {
      // insert a newline with a position following this block's contents.
      EmitCharacterAfterContents(u'\n');
    }
  }

  // If nothing was emitted, see if we need to emit a space.
  if (AtEnd() && ShouldEmitSpaceBeforeAndAfterNode()) {
    EmitCharacterAfterContents(u' ');
  }
}

// FIXME: this was added in response to
// <https://bugs.webkit.org/show_bug.cgi?id=26364> ("Search can find text that's
// hidden by overflow:hidden"), but the logic here will not work correctly if a
// shadow tree redistributes nodes. It relies on the assumption that DOM node
// hierarchy matches the layout tree, which is not necessarily true if there
// happens to be shadow DOM distribution or other mechanics that shuffle around
// the layout objects regardless of node tree hierarchy (like CSS flexbox).
template <typename Strategy>
void TextIterator<Strategy>::PushFullyClippedState(const Node& node) {
  // Push true if this node full clips its contents, or if a parent already has
  // fully clipped and this is not a node that ignores its container's clip.
  const bool in_clipped = !fully_clipped_.empty() && fully_clipped_.back();
  fully_clipped_.push_back(FullyClipsContents(node) ||
                           (in_clipped && !IgnoresContainerClip(node)));
}

template <typename Strategy>
void TextIterator<Strategy>::EmitCharacter(char16_t character,
                                           PositionType type,
                                           const Node& node) {
  DCHECK(character);
  position_type_ = type;
  position_node_ = &node;
  has_emitted_ = true;
  character_ = character;
  last_character_ = character;
}

template <typename Strategy>
void TextIterator<Strategy>::EmitCharacterAfterContents(char16_t character) {
  const Node* const last_child = Strategy::LastChild(*node_);
  EmitCharacter(character, PositionType::kAfterNode,
                last_child ? *last_child : *node_);
}

template <typename Strategy>
void TextIterator<Strategy>::EmitText(std::u16string_view text,
                                      PositionType type,
                                      uint32_t offset_in_node) {
  position_type_ = type;
  position_node_ = node_;
  position_offset_ = offset_in_node;
  has_emitted_ = true;
  character_ = 0;
  text_ = text;
  last_character_ = text.empty() ? 0 : text.back();
}

// Blink counts a code unit of the text for each one that the run shows, so
// where text-transform makes the text longer, as U+00DF to "SS", the place is
// past that of the character. It may be past the end of the text, which Blink
// takes for the end only where it reads the offset.
template <typename Strategy>
PositionTemplate<Strategy> TextIterator<Strategy>::PositionInRun(
    uint32_t offset) const {
  DCHECK(position_type_ == PositionType::kInText);
  return PositionTemplate<Strategy>(
      position_node_,
      std::min(position_offset_ + offset,
               PositionTemplate<Strategy>::LastOffsetInNode(*position_node_)));
}

template <typename Strategy>
PositionTemplate<Strategy> TextIterator<Strategy>::GetPositionBefore(
    uint32_t offset) const {
  DCHECK_LT(offset, Text().size());
  if (position_type_ == PositionType::kInText) {
    return PositionInRun(offset);
  }
  const bool is_after = position_type_ == PositionType::kAfterNode;
  if (position_node_->IsTextNode()) {
    return is_after
               ? PositionTemplate<Strategy>::LastPositionInNode(*position_node_)
               : PositionTemplate<Strategy>(position_node_, 0);
  }
  return is_after ? PositionTemplate<Strategy>::AfterNode(*position_node_)
                  : PositionTemplate<Strategy>::BeforeNode(*position_node_);
}

template <typename Strategy>
PositionTemplate<Strategy> TextIterator<Strategy>::GetPositionAfter(
    uint32_t offset) const {
  DCHECK_LT(offset, Text().size());
  if (position_type_ == PositionType::kInText) {
    return PositionInRun(offset + 1);
  }
  const bool is_before = position_type_ == PositionType::kBeforeNode;
  if (position_node_->IsTextNode()) {
    return is_before ? PositionTemplate<Strategy>(position_node_, 0)
                     : PositionTemplate<Strategy>::LastPositionInNode(
                           *position_node_);
  }
  return is_before ? PositionTemplate<Strategy>::BeforeNode(*position_node_)
                   : PositionTemplate<Strategy>::AfterNode(*position_node_);
}

template <typename Strategy>
std::u16string PlainTextWith(const EphemeralRangeTemplate<Strategy>& range,
                             const TextIteratorBehavior& behavior) {
  std::u16string text;
  if (range.IsNull()) {
    return text;
  }
  for (TextIterator<Strategy> it(range, behavior); !it.AtEnd(); it.Advance()) {
    text += it.Text();
  }
  return text;
}

}  // namespace

std::u16string PlainText(const EphemeralRange& range) {
  DCHECK(range.IsNull() ||
         &TreeScopeOf(*range.StartPosition().ComputeContainerNode()) ==
             &TreeScopeOf(*range.EndPosition().ComputeContainerNode()));
  return PlainTextWith(range, kSelectionToString);
}

std::u16string OriginalText(const EphemeralRange& range) {
  return PlainTextWith(range, kOriginalText);
}

std::u16string OriginalTextIgnoringVisibility(const EphemeralRange& range) {
  return PlainTextWith(range, kOriginalTextIgnoringVisibility);
}

std::u16string ClipboardText(const SelectionInDomTree& selection) {
  const SelectionInFlatTree in_flat_tree = ToSelectionInFlatTree(selection);
  if (in_flat_tree.IsNone()) {
    return std::u16string();
  }
  // ComputeRangeForSerialization().
  const PositionInFlatTree start =
      CreateVisiblePosition(in_flat_tree.ComputeStartPosition()).GetPosition();
  const PositionInFlatTree end =
      CreateVisiblePosition(in_flat_tree.ComputeEndPosition()).GetPosition();
  if (start.IsNull() || end.IsNull() || ComparePositions(start, end) >= 0) {
    return std::u16string();
  }
  std::u16string text =
      PlainTextWith(SelectionInFlatTree{MostForwardCaretPosition(start),
                                        MostBackwardCaretPosition(end)}
                        .ComputeRange(),
                    kClipboardText);
  // They do not show.
  std::erase(text, u'\0');
  return text;
}

std::u16string CaretText(const EphemeralRangeInFlatTree& range) {
  return PlainTextWith(range, kCaretText);
}

PositionInFlatTree PositionInCaretText(const EphemeralRangeInFlatTree& range,
                                       size_t offset,
                                       CharacterSide side) {
  DCHECK(!range.IsNull());
  for (TextIterator<EditingInFlatTreeStrategy> it(range, kCaretText);
       !it.AtEnd(); it.Advance()) {
    const size_t length = it.Text().size();
    if (offset < length) {
      const uint32_t offset_in_run = static_cast<uint32_t>(offset);
      return side == CharacterSide::kBefore
                 ? it.GetPositionBefore(offset_in_run)
                 : it.GetPositionAfter(offset_in_run);
    }
    offset -= length;
  }
  return PositionInFlatTree(range.EndPosition().ComputeContainerNode(),
                            range.EndPosition().ComputeOffsetInContainerNode());
}

}  // namespace mitto
