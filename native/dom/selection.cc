// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/selection.h"

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_selection.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/range.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/static_range.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/window.h"
#include "mitto/page_messages.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Blink's CreateRange(), whose boundary points no check of a Range refuses, or
// null for a null range.
Range* CreateRange(const EphemeralRange& ephemeral_range) {
  if (ephemeral_range.IsNull()) {
    return nullptr;
  }
  const Position& start = ephemeral_range.StartPosition();
  const Position& end = ephemeral_range.EndPosition();
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Range* const range = Range::Create(*start.GetDocument());
  range->SetStart(start.ComputeContainerNode(),
                  start.ComputeOffsetInContainerNode(), exception_state);
  range->SetEnd(end.ComputeContainerNode(), end.ComputeOffsetInContainerNode(),
                exception_state);
  return range;
}

// Blink's Rescope(): `position` moved out of each shadow tree that is no
// shadow-including inclusive ancestor of one of `shadow_roots`, to the place
// of the tree's host, after it for an end.
Position Rescope(const Position& position,
                 const std::vector<ShadowRoot*>& shadow_roots,
                 bool is_end) {
  Node* node = position.ComputeContainerNode();
  uint32_t offset = position.ComputeOffsetInContainerNode();
  while (node) {
    const ShadowRoot* const root = node->ContainingShadowRoot();
    Element* const host = node->OwnerShadowHost();
    if (!root || !host) {
      return Position(node, offset);
    }
    for (const ShadowRoot* const shadow_root : shadow_roots) {
      if (root->IsShadowIncludingInclusiveAncestorOf(*shadow_root)) {
        return Position(node, offset);
      }
    }
    node = host->ParentNode();
    offset = NodeTraversal::Index(*host) + (is_end ? 1 : 0);
  }
  return Position();
}

// What Selection.modify() takes `name`, in any case, for.
template <typename Value, size_t kSize>
std::optional<Value> ValueOfName(
    const std::pair<std::string_view, Value> (&values)[kSize],
    std::u16string_view name) {
  for (const auto& [value_name, value] : values) {
    if (base::EqualsCaseInsensitiveASCII(name, value_name)) {
      return value;
    }
  }
  return std::nullopt;
}

// The first and the last boundary point of `range`.
Position StartPositionOf(const Range& range) {
  return Position(range.StartContainer(), range.StartOffset());
}
Position EndPositionOf(const Range& range) {
  return Position(range.EndContainer(), range.EndOffset());
}

}  // namespace

// static
Selection* Selection::Create(Node& root) {
  return bindings::MakeGarbageCollected<Selection>(root);
}

Selection::Selection(Node& root)
    : root_(&root), window_(root.GetDocument().DefaultView()) {}

Selection::~Selection() = default;

const bindings::WrapperTypeInfo* Selection::GetWrapperTypeInfo() const {
  return &bindings::V8Selection::kWrapperTypeInfo;
}

void Selection::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(root_);
  visitor->Trace(window_);
}

FrameSelection* Selection::AvailableSelection() const {
  if (!window_ || !window_->HasContext() || !window_->GetFrame()) {
    return nullptr;
  }
  FrameSelection& selection = GetDocument().EnsureFrameSelection();
  return selection.IsAvailable() ? &selection : nullptr;
}

Document& Selection::GetDocument() const {
  return *window_->Document();
}

VisibleSelection Selection::GetVisibleSelection() const {
  GetDocument().UpdateStyleAndLayout();
  return AvailableSelection()->ComputeVisibleSelectionInDomTree();
}

bool Selection::IsSelectionOfDocument() const {
  return root_->IsDocumentNode();
}

Range* Selection::DocumentCachedRange() const {
  if (!IsSelectionOfDocument() || !window_) {
    return nullptr;
  }
  const FrameSelection* const selection =
      GetDocument().ExistingFrameSelection();
  return selection ? selection->DocumentCachedRange() : nullptr;
}

void Selection::CacheRangeIfSelectionOfDocument(Range* range) const {
  if (!IsSelectionOfDocument()) {
    return;
  }
  if (FrameSelection* const selection = AvailableSelection()) {
    selection->CacheRangeOfDocument(range);
  }
}

void Selection::ClearCachedRangeIfSelectionOfDocument() const {
  if (!IsSelectionOfDocument()) {
    return;
  }
  if (FrameSelection* const selection = AvailableSelection()) {
    selection->ClearDocumentCachedRange();
  }
}

void Selection::UpdateFrameSelection(const SelectionInDomTree& selection,
                                     Range* new_cached_range) const {
  FrameSelection& frame_selection = *AvailableSelection();
  const bool did_set = frame_selection.SetSelectionDeprecated(selection);
  CacheRangeIfSelectionOfDocument(new_cached_range);
  if (!did_set) {
    return;
  }
  frame_selection.DidSetSelectionDeprecated(selection, SelectionFocus::kSet);
}

bool Selection::IsAnchorFirstInSelection() const {
  return AvailableSelection()->GetSelectionInDomTree().IsAnchorFirst();
}

Node* Selection::AnchorNode() const {
  Range* const range = PrimaryRangeOrNull();
  if (!range) {
    return nullptr;
  }
  return IsAnchorFirstInSelection() ? range->StartContainer()
                                    : range->EndContainer();
}

uint32_t Selection::AnchorOffset() const {
  Range* const range = PrimaryRangeOrNull();
  if (!range) {
    return 0;
  }
  return IsAnchorFirstInSelection() ? range->StartOffset() : range->EndOffset();
}

Node* Selection::FocusNode() const {
  Range* const range = PrimaryRangeOrNull();
  if (!range) {
    return nullptr;
  }
  return IsAnchorFirstInSelection() ? range->EndContainer()
                                    : range->StartContainer();
}

uint32_t Selection::FocusOffset() const {
  Range* const range = PrimaryRangeOrNull();
  if (!range) {
    return 0;
  }
  return IsAnchorFirstInSelection() ? range->EndOffset() : range->StartOffset();
}

bool Selection::IsCollapsed() const {
  if (!AvailableSelection()) {
    return true;
  }
  GetDocument().UpdateStyleAndLayout();
  Range* const range = PrimaryRangeOrNull();
  return !range || range->Collapsed();
}

std::u16string Selection::Type() const {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return std::u16string();
  }
  if (RangeCount() == 0) {
    return u"None";
  }
  // Not isCollapsed, which a range across a shadow tree's boundary is.
  if (selection->GetSelectionInDomTree().IsCaret()) {
    return u"Caret";
  }
  return u"Range";
}

std::u16string Selection::Direction() const {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return u"none";
  }
  // SelectionCollapsedDirectionNone is stable. A selection is directional on
  // Windows. Not isCollapsed, so that one that crosses shadow boundaries has a
  // direction.
  if (GetVisibleSelection().IsNone() ||
      selection->GetSelectionInDomTree().IsCaret()) {
    return u"none";
  }
  return IsAnchorFirstInSelection() ? u"forward" : u"backward";
}

uint32_t Selection::RangeCount() const {
  if (!AvailableSelection()) {
    return 0;
  }
  if (DocumentCachedRange()) {
    return 1;
  }
  if (GetVisibleSelection().IsNone()) {
    return 0;
  }
  // Any selection makes a Range of the document. One of a shadow root's
  // needs the shadow root to hold its anchor.
  if (IsSelectionOfDocument()) {
    return 1;
  }
  return CreateRangeFromSelectionEditor().IsNull() ? 0 : 1;
}

void Selection::Collapse(Node* node,
                         uint32_t offset,
                         bindings::ExceptionState& exception_state) {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return;
  }
  // A null node removes every range.
  if (!node) {
    selection->Clear();
    return;
  }
  Range::CheckNodeWithOffset(node, offset, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  if (!IsValidForPosition(node)) {
    return;
  }
  Range* const new_range = Range::Create(GetDocument());
  new_range->SetStart(node, offset, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  new_range->SetEnd(node, offset, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  UpdateFrameSelection(SelectionInDomTree::Collapsed(Position(node, offset)),
                       new_range);
}

void Selection::CollapseToEnd(bindings::ExceptionState& exception_state) {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return;
  }
  if (RangeCount() == 0) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "there is no selection.");
    return;
  }
  if (Range* const current_range = DocumentCachedRange()) {
    Range* const new_range = current_range->CloneRange();
    new_range->Collapse(/*to_start=*/false);
    UpdateFrameSelection(
        SelectionInDomTree::Collapsed(EndPositionOf(*new_range)), new_range);
    return;
  }
  UpdateFrameSelection(
      SelectionInDomTree::Collapsed(
          selection->GetSelectionInDomTree().ComputeEndPosition()),
      nullptr);
}

void Selection::CollapseToStart(bindings::ExceptionState& exception_state) {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return;
  }
  if (RangeCount() == 0) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "there is no selection.");
    return;
  }
  if (Range* const current_range = DocumentCachedRange()) {
    Range* const new_range = current_range->CloneRange();
    new_range->Collapse(/*to_start=*/true);
    UpdateFrameSelection(
        SelectionInDomTree::Collapsed(StartPositionOf(*new_range)), new_range);
    return;
  }
  UpdateFrameSelection(
      SelectionInDomTree::Collapsed(
          selection->GetSelectionInDomTree().ComputeStartPosition()),
      nullptr);
}

void Selection::Empty() {
  if (FrameSelection* const selection = AvailableSelection()) {
    selection->Clear();
  }
}

void Selection::SetBaseAndExtent(Node* base_node,
                                 uint32_t base_offset,
                                 Node* extent_node,
                                 uint32_t extent_offset,
                                 bindings::ExceptionState& exception_state) {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return;
  }
  if (bindings::PerIsolateData::From(exception_state.GetIsolate())
          ->features()
          .IsEnabled(bindings::RuntimeFeature::
                         kSelectionSetBaseAndExtentNonNullNode)) {
    if (!base_node) {
      exception_state.ThrowTypeError("anchorNode is null");
      return;
    }
    if (!extent_node) {
      exception_state.ThrowTypeError("focusNode is null");
      return;
    }
  } else {
    if (!base_node) {
      selection->Clear();
      return;
    }
    if (!extent_node) {
      extent_offset = 0;
    }
  }
  Range::CheckNodeWithOffset(base_node, base_offset, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  if (extent_node) {
    Range::CheckNodeWithOffset(extent_node, extent_offset, exception_state);
    if (exception_state.HadException()) {
      return;
    }
  }
  if (!IsValidForPosition(base_node) || !IsValidForPosition(extent_node)) {
    return;
  }
  ClearCachedRangeIfSelectionOfDocument();
  const Position base(base_node, base_offset);
  const Position extent(extent_node, extent_offset);
  // The new range runs from the one of the two that comes first.
  Range* const new_range = Range::Create(base_node->GetDocument());
  if (extent.IsNull()) {
    new_range->SetStart(base_node, base_offset, exception_state);
    new_range->SetEnd(base_node, base_offset, exception_state);
  } else if (ComparePositions(base, extent) < 0) {
    new_range->SetStart(base_node, base_offset, exception_state);
    new_range->SetEnd(extent_node, extent_offset, exception_state);
  } else {
    new_range->SetStart(extent_node, extent_offset, exception_state);
    new_range->SetEnd(base_node, base_offset, exception_state);
  }
  UpdateFrameSelection(SelectionInDomTree::FromBaseAndExtent(base, extent),
                       new_range);
}

void Selection::Extend(Node* node,
                       uint32_t offset,
                       bindings::ExceptionState& exception_state) {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return;
  }
  if (!IsValidForPosition(node)) {
    return;
  }
  if (RangeCount() == 0) {
    exception_state.ThrowDOMException(
        "InvalidStateError", "This Selection object doesn't have any Ranges.");
    return;
  }
  Range::CheckNodeWithOffset(node, offset, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  const Position old_anchor =
      selection->GetSelectionInDomTree().anchor.ToOffsetInAnchor();
  if (old_anchor.IsNull()) {
    return;
  }
  const Position new_focus(node, offset);
  ClearCachedRangeIfSelectionOfDocument();
  Range* const new_range = Range::Create(GetDocument());
  // A focus in another tree than the anchor's collapses the range at it.
  if (&old_anchor.AnchorNode()->TreeRoot() != &node->TreeRoot()) {
    new_range->SetStart(node, offset, exception_state);
    new_range->SetEnd(node, offset, exception_state);
  } else if (ComparePositions(old_anchor, new_focus) <= 0) {
    new_range->SetStart(old_anchor.AnchorNode(),
                        old_anchor.OffsetInContainerNode(), exception_state);
    new_range->SetEnd(node, offset, exception_state);
  } else {
    new_range->SetStart(node, offset, exception_state);
    new_range->SetEnd(old_anchor.AnchorNode(),
                      old_anchor.OffsetInContainerNode(), exception_state);
  }
  UpdateFrameSelection(new_range->Collapsed()
                           ? SelectionInDomTree::Collapsed(new_focus)
                           : SelectionInDomTree{old_anchor, new_focus},
                       new_range);
}

Range* Selection::GetRangeAt(uint32_t index,
                             bindings::ExceptionState& exception_state) const {
  if (!AvailableSelection()) {
    return nullptr;
  }
  if (index >= RangeCount()) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat({base::NumberToString(index), " is not a valid index."}));
    return nullptr;
  }
  return PrimaryRange();
}

Range* Selection::PrimaryRangeOrNull() const {
  return RangeCount() > 0 ? PrimaryRange() : nullptr;
}

Range* Selection::PrimaryRange() const {
  if (Range* const cached_range = DocumentCachedRange()) {
    return cached_range;
  }
  Range* const range = CreateRange(CreateRangeFromSelectionEditor());
  CacheRangeIfSelectionOfDocument(range);
  return range;
}

EphemeralRange Selection::CreateRangeFromSelectionEditor() const {
  const VisibleSelection selection = GetVisibleSelection();
  if (selection.IsNone()) {
    return EphemeralRange();
  }
  const Position anchor = selection.Anchor().ParentAnchoredEquivalent();
  if (IsSelectionOfDocument() && !anchor.AnchorNode()->IsInShadowTree()) {
    return FirstEphemeralRangeOf(selection);
  }

  const Position focus = selection.Focus().ParentAnchoredEquivalent();
  const Position shadow_adjusted_anchor(ShadowAdjustedNode(anchor),
                                        ShadowAdjustedOffset(anchor));
  const Position shadow_adjusted_focus(ShadowAdjustedNode(focus),
                                       ShadowAdjustedOffset(focus));
  if (shadow_adjusted_anchor.IsNull() || shadow_adjusted_focus.IsNull()) {
    return EphemeralRange();
  }
  return selection.IsAnchorFirst()
             ? EphemeralRange(shadow_adjusted_anchor, shadow_adjusted_focus)
             : EphemeralRange(shadow_adjusted_focus, shadow_adjusted_anchor);
}

void Selection::RemoveRange(Range* range,
                            bindings::ExceptionState& exception_state) {
  Range* const primary_range = PrimaryRangeOrNull();
  FrameSelection* const selection = AvailableSelection();
  if (selection && range == primary_range) {
    selection->Clear();
    return;
  }
  // SelectionRemoveRangeNotFoundError is stable.
  exception_state.ThrowDOMException("NotFoundError", "Range not found.");
}

void Selection::RemoveAllRanges() {
  if (FrameSelection* const selection = AvailableSelection()) {
    selection->Clear();
  }
}

void Selection::AddRange(Range* range) {
  if (!AvailableSelection()) {
    return;
  }
  if (&range->OwnerDocument() != &GetDocument()) {
    return;
  }
  if (!range->IsConnected()) {
    // Blink tells the console of the tree scope's document, which is another
    // than the window's once a host moved, and none for one of no window.
    if (Window* const window = root_->GetDocument().DefaultView()) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "addRange(): The given range isn't in document.");
    }
    return;
  }
  // A selection that has a range keeps it: one range at most.
  if (RangeCount() == 0) {
    UpdateFrameSelection({StartPositionOf(*range), EndPositionOf(*range)},
                         range);
  }
}

void Selection::DeleteFromDocument() {
  if (!AvailableSelection()) {
    return;
  }
  Range* range = DocumentCachedRange();
  if (!range) {
    range = CreateRange(GetVisibleSelection().ToNormalizedEphemeralRange());
    if (!range) {
      return;
    }
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  range->DeleteContents(exception_state);
}

bool Selection::ContainsNode(Node* node, bool allow_partial_containment) const {
  if (!AvailableSelection()) {
    return false;
  }
  if (&GetDocument() != &node->GetDocument()) {
    return false;
  }
  const EphemeralRange selected_range =
      GetVisibleSelection().ToNormalizedEphemeralRange();
  if (selected_range.IsNull()) {
    return false;
  }
  const Node* const parent = node->ParentNode();
  if (!parent) {
    return false;
  }
  const uint32_t node_index = NodeTraversal::Index(*node);
  const Position start = selected_range.StartPosition().ToOffsetInAnchor();
  const Position end = selected_range.EndPosition().ToOffsetInAnchor();
  // Blink's Range::compareBoundaryPoints(), which throws for points of
  // different trees, and whose throw makes the node one that is not in it.
  bool had_exception = false;
  const auto compare = [&](uint32_t offset, const Position& point) {
    bool disconnected = false;
    const int16_t result =
        ComparePositionsInDomTree(*parent, offset, *point.AnchorNode(),
                                  point.OffsetInContainerNode(), &disconnected);
    had_exception = had_exception || disconnected;
    return result;
  };
  const bool node_fully_selected =
      compare(node_index, start) >= 0 && !had_exception &&
      compare(node_index + 1, end) <= 0 && !had_exception;
  if (had_exception) {
    return false;
  }
  if (node_fully_selected) {
    return true;
  }
  const bool node_fully_unselected =
      (compare(node_index, end) > 0 && !had_exception) ||
      (compare(node_index + 1, start) < 0 && !had_exception);
  if (node_fully_unselected) {
    return false;
  }
  return allow_partial_containment || node->IsTextNode();
}

void Selection::SelectAllChildren(Node* node,
                                  bindings::ExceptionState& exception_state) {
  // Not a Text node's characters.
  SetBaseAndExtent(node, 0, node, NodeTraversal::CountChildren(*node),
                   exception_state);
}

std::u16string Selection::ToString() const {
  if (!AvailableSelection()) {
    return std::u16string();
  }
  return PlainText(GetVisibleSelection().ToNormalizedEphemeralRange());
}

std::vector<StaticRange*> Selection::GetComposedRanges(
    const bindings::GetComposedRangesOptions& options) const {
  std::vector<StaticRange*> ranges;
  FrameSelection* const selection = AvailableSelection();
  // As Blink, the Range that getRangeAt(0) gives is made, and the document
  // keeps it.
  if (!selection || !PrimaryRangeOrNull()) {
    return ranges;
  }
  const SelectionInDomTree current = selection->GetSelectionInDomTree();
  const Position start =
      Rescope(current.ComputeStartPosition(), options.shadow_roots,
              /*is_end=*/false);
  const Position end = Rescope(current.ComputeEndPosition(),
                               options.shadow_roots, /*is_end=*/true);
  ranges.push_back(bindings::MakeGarbageCollected<StaticRange>(
      start.ComputeContainerNode(), start.ComputeOffsetInContainerNode(),
      end.ComputeContainerNode(), end.ComputeOffsetInContainerNode()));
  return ranges;
}

void Selection::Modify(const std::u16string& alter,
                       const std::u16string& direction,
                       const std::u16string& granularity) const {
  FrameSelection* const selection = AvailableSelection();
  if (!selection) {
    return;
  }

  static constexpr std::pair<std::string_view, SelectionModifyAlteration>
      kAlterations[] = {{"extend", SelectionModifyAlteration::kExtend},
                        {"move", SelectionModifyAlteration::kMove}};
  static constexpr std::pair<std::string_view, SelectionModifyDirection>
      kDirections[] = {{"forward", SelectionModifyDirection::kForward},
                       {"backward", SelectionModifyDirection::kBackward},
                       {"left", SelectionModifyDirection::kLeft},
                       {"right", SelectionModifyDirection::kRight}};
  static constexpr std::pair<std::string_view, TextGranularity>
      kGranularities[] = {
          {"character", TextGranularity::kCharacter},
          {"word", TextGranularity::kWord},
          {"sentence", TextGranularity::kSentence},
          {"sentenceboundary", TextGranularity::kSentenceBoundary},
          {"documentboundary", TextGranularity::kDocumentBoundary}};
  const std::optional alteration_value = ValueOfName(kAlterations, alter);
  const std::optional direction_value = ValueOfName(kDirections, direction);
  if (!alteration_value || !direction_value) {
    return;
  }
  const std::optional granularity_value =
      ValueOfName(kGranularities, granularity);
  if (!granularity_value) {
    static constexpr std::string_view kKnownGaps[] = {
        "line", "lineboundary", "paragraph", "paragraphboundary"};
    if (std::ranges::any_of(kKnownGaps, [&](std::string_view name) {
          return base::EqualsCaseInsensitiveASCII(granularity, name);
        })) {
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->ReportKnownGapOfBehaviour("Selection.prototype.modify");
    }
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  selection->Modify(*alteration_value, *direction_value, *granularity_value);
}

Node* Selection::ShadowAdjustedNode(const Position& position) const {
  Node* const container_node = position.ComputeContainerNode();
  Node* const adjusted_node = AncestorInTreeScope(*root_, container_node);
  if (!adjusted_node || adjusted_node == container_node) {
    return adjusted_node;
  }
  return adjusted_node->ParentOrShadowHostNode();
}

uint32_t Selection::ShadowAdjustedOffset(const Position& position) const {
  Node* const container_node = position.ComputeContainerNode();
  Node* const adjusted_node = AncestorInTreeScope(*root_, container_node);
  if (!adjusted_node) {
    return 0;
  }
  return adjusted_node == container_node
             ? position.ComputeOffsetInContainerNode()
             : NodeTraversal::Index(*adjusted_node);
}

bool Selection::IsValidForPosition(Node* node) const {
  if (!node) {
    return true;
  }
  return &node->GetDocument() == &GetDocument() && node->IsConnected();
}

}  // namespace mitto
