// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 Google Inc.
// Copyright (C) 2011 Google Inc.
// Copyright (C) 2007 Apple Inc.  All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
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
// Upstream: third_party/blink/renderer/core/page/drag_controller.cc
// Upstream: third_party/blink/renderer/core/editing/editor.cc

#include "mitto/dom/edit_drag.h"

#include <algorithm>
#include <string>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/drag_and_drop_command.h"
#include "mitto/dom/drag_controller.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_fragments.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/range.h"
#include "mitto/dom/replace_selection_command.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_event.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

constexpr char16_t kPlainTextType[] = u"text/plain";
constexpr char16_t kHtmlType[] = u"text/html";
constexpr char16_t kUriListType[] = u"text/uri-list";

HitTestResult HitTestDrag(Document& document, const DragData& drag_data) {
  return event_handling_util::PerformMouseEventHitTest(
      document, drag_data.client_position,
      HitTestRequest::kReadOnly | HitTestRequest::kActive);
}

VisibleSelection VisibleSelectionOf(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().ComputeVisibleSelectionInDomTree();
}

bool IsContentEditable(const VisibleSelection& selection) {
  return IsEditablePosition(selection.Start());
}

// ElementUnderMouse(): the host for what is in a shadow tree, as a text field
// is for its text.
Element* ElementUnderMouse(const HitTestResult& result) {
  Node* node = result.InnerNode();
  while (node && !node->IsElementNode()) {
    node = node->ParentOrShadowHostNode();
  }
  Element* const element = static_cast<Element*>(node);
  Element* const host = element ? element->OwnerShadowHost() : nullptr;
  return host ? host : element;
}

// CanProcessDrag(): whether the text under the mouse can be edited, and is not
// the very selection that is dragged.
bool CanProcessDrag(const HitTestResult& result,
                    const DragData& drag_data,
                    Document& document,
                    const Window* drag_initiator) {
  // DragData::ContainsCompatibleContent(), without the files, which no drag of
  // a page takes along.
  if (std::ranges::none_of(drag_data.platform_data->Types(),
                           [](const std::u16string& type) {
                             return type == kPlainTextType ||
                                    type == kHtmlType || type == kUriListType;
                           })) {
    return false;
  }
  const Node* const inner_node = result.InnerNode();
  if (!inner_node || !IsEditable(*inner_node)) {
    return false;
  }
  return document.DefaultView() != drag_initiator ||
         !document.EnsureFrameSelection().Contains(
             gfx::ToFlooredPoint(event_handling_util::ConvertFromRootFrame(
                 *document.GetFrame(), drag_data.client_position)));
}

// Whether a drop takes away what was dragged: the selection of the same
// document, unless Control copies it.
bool DragIsMove(Document& document,
                const DragData& drag_data,
                const Window* drag_initiator) {
  if (document.DefaultView() != drag_initiator ||
      !document.EnsureFrameSelection().SelectionHasFocus()) {
    return false;
  }
  const VisibleSelection selection = VisibleSelectionOf(document);
  return IsContentEditable(selection) && selection.IsRange() &&
         !(drag_data.modifiers & WebInputEvent::kControlKey);
}

// DragData::CanSmartReplace(): whether what is dragged is a text and no link,
// before and behind which a space goes in.
bool CanSmartReplace(const DragData& drag_data) {
  return drag_data.platform_data->GetData(kPlainTextType) &&
         !drag_data.platform_data->GetData(kUriListType);
}

// FindEventTargetFrom().
Element* FindEventTargetFrom(Document& document,
                             const VisibleSelection& selection) {
  Node* const node = selection.Start().AnchorNode();
  Element* const target = !node || node->IsElementNode()
                              ? static_cast<Element*>(node)
                              : node->ParentElement();
  if (!target) {
    return document.Body();
  }
  return target->IsInUserAgentShadowRoot() ? target->OwnerShadowHost() : target;
}

// DispatchTextInputEventFor(): whether the drop goes on.
bool DispatchTextInputEvent(Document& document,
                            const PositionWithAffinity& caret_position,
                            const DragData& drag_data) {
  const std::u16string* const text =
      IsRichlyEditablePosition(caret_position.GetPosition())
          ? nullptr
          : drag_data.platform_data->GetData(kPlainTextType);
  Element* const target = FindEventTargetFrom(
      document, VisibleSelection(SelectionInDomTree::Collapsed(
                    caret_position.GetPosition())));
  return !target || target->DispatchEvent(TextEvent::CreateForDrop(
                        *document.DefaultView(), text ? *text : u""));
}

// What a drop puts in.
struct DroppedFragment {
  CPPGC_STACK_ALLOCATED();

 public:
  // Null for nothing.
  DocumentFragment* fragment = nullptr;
  bool is_plain_text = false;
  // An editing host gets elements, and the styles that they show with in
  // Chrome.
  bool is_known_gap = false;
};

// DocumentFragmentFromDragData(), at `caret`.
DroppedFragment FragmentFromDragData(Document& document,
                                     const DragData& drag_data,
                                     const EphemeralRange& caret,
                                     bool is_richly_editable,
                                     bool lacks_markup) {
  const DataObject& data = *drag_data.platform_data;
  if (const std::u16string* const html = data.GetData(kHtmlType);
      html && !html->empty()) {
    DocumentFragment* const fragment =
        CreateFragmentFromMarkup(document, *html);
    const Node* const child = fragment->FirstChild();
    return {.fragment = fragment,
            .is_known_gap = is_richly_editable && child &&
                            (!child->IsTextNode() || child->NextSibling())};
  }
  // A link that has no markup becomes one.
  if (const std::u16string* const url = data.GetData(kUriListType);
      url && !url->empty() && is_richly_editable && !lacks_markup) {
    return {.is_known_gap = true};
  }
  if (const std::u16string* const text = data.GetData(kPlainTextType)) {
    return {.fragment = CreateFragmentFromText(caret, *text),
            .is_plain_text = true};
  }
  return {};
}

// Editor::DeleteSelectionAfterDraggingWithEvents(): whether the drop goes on.
bool DeleteDraggedSelection(Document& document, const Position& destination) {
  Element* const drag_source =
      FindEventTargetFrom(document, VisibleSelectionOf(document));
  if (!drag_source || !drag_source->IsConnected()) {
    return true;
  }
  const bool should_delete = DispatchBeforeInputDataTransfer(
      *drag_source, InputEvent::Kind::kDeleteByDrag, /*data_transfer=*/nullptr);
  // 'beforeinput' event handler may destroy frame, return false to cancel
  // remaining actions;
  if (!document.GetFrame()) {
    return false;
  }
  if (should_delete && drag_source->IsConnected() &&
      !VisibleSelectionOf(document).IsNone()) {
    bindings::MakeGarbageCollected<DeleteSelectionCommand>(
        document,
        DeleteSelectionOptions{.expand_for_special_elements = true,
                               .merge_blocks_after_delete = true,
                               .sanitize_markup = true},
        InputEvent::Kind::kDeleteByDrag, destination)
        ->Apply();
  }
  return true;
}

// Editor::ReplaceSelectionAfterDraggingWithEvents().
void InsertDropped(Document& document,
                   Element& drop_target,
                   const DragData& drag_data,
                   DocumentFragment& fragment,
                   bool is_plain_text,
                   bool smart_replace) {
  if (!drop_target.IsConnected()) {
    return;
  }
  DataTransfer* const data_transfer =
      DataTransfer::Create(DataTransfer::kDragAndDrop,
                           DataTransfer::DataTransferAccessPolicy::kReadable,
                           drag_data.platform_data);
  data_transfer->SetSourceOperation(drag_data.source_operation_mask);
  if (!DispatchBeforeInputDataTransfer(
          drop_target, InputEvent::Kind::kInsertFromDrop, data_transfer) ||
      !document.GetFrame() || !drop_target.IsConnected()) {
    return;
  }
  bindings::MakeGarbageCollected<ReplaceSelectionCommand>(
      document, fragment,
      ReplaceSelectionCommand::Options{.match_style = is_plain_text,
                                       .prevent_nesting = true,
                                       .select_replacement = true,
                                       .smart_replace = smart_replace},
      InputEvent::Kind::kInsertFromDrop, data_transfer)
      ->Apply();
}

// SetSelectionToDragCaret(): puts the selection at the place of the drop, whose
// element gets the focus, or where the layout has none there any more at what
// the mouse is over now. Gives it, or none if no text there can be edited.
VisibleSelection SelectPlaceOfDrop(Document& document,
                                   const SelectionInDomTree& drag_caret,
                                   const DragData& drag_data) {
  FrameSelection& frame_selection = document.EnsureFrameSelection();
  frame_selection.SetSelection(drag_caret, SelectionFocus::kSet);
  if (!document.GetFrame()) {
    return VisibleSelection();
  }
  VisibleSelection selection = VisibleSelectionOf(document);
  if (selection.IsNone()) {
    const PositionWithAffinity position =
        HitTestDrag(document, drag_data).GetPosition();
    if (!position.IsConnected()) {
      return VisibleSelection();
    }
    frame_selection.SetSelection(
        SelectionInDomTree::Collapsed(position.GetPosition(),
                                      position.Affinity()),
        SelectionFocus::kSet);
    if (!document.GetFrame()) {
      return VisibleSelection();
    }
    selection = VisibleSelectionOf(document);
  }
  return !selection.IsNone() && IsContentEditable(selection)
             ? selection
             : VisibleSelection();
}

}  // namespace

EditDrag::EditDrag() = default;

EditDrag::~EditDrag() = default;

void EditDrag::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(caret_);
}

bool EditDrag::Update(const DragData& drag_data,
                      Document& document,
                      const Window* drag_initiator,
                      DragOperation& operation) {
  const HitTestResult result = HitTestDrag(document, drag_data);
  if (!CanProcessDrag(result, drag_data, document, drag_initiator)) {
    ClearCaret();
    return false;
  }
  const PositionWithAffinity position = result.GetPosition();
  caret_ = StoredPosition(position.GetPosition());
  caret_affinity_ = position.Affinity();
  operation = DragIsMove(document, drag_data, drag_initiator)
                  ? DragOperation::kMove
                  : DragOperation::kCopy;
  return true;
}

void EditDrag::ClearCaret() {
  caret_ = StoredPosition();
}

void EditDrag::Drop(const DragData& drag_data,
                    Document& document,
                    const Window* drag_initiator,
                    DragState& state) {
  Element* const element = ElementUnderMouse(HitTestDrag(document, drag_data));
  if (!element) {
    return;
  }
  if (const PositionWithAffinity position = CaretPosition();
      position.IsNotNull() &&
      !DispatchTextInputEvent(document, position, drag_data)) {
    ClearCaret();
    return;
  }
  // The listeners may have taken the frame away, or the text.
  const bool can_process_drag =
      document.GetFrame() &&
      CanProcessDrag(HitTestDrag(document, drag_data), drag_data, document,
                     drag_initiator);
  const PositionWithAffinity caret_position = CaretPosition();
  ClearCaret();
  if (!can_process_drag || caret_position.IsNull()) {
    return;
  }
  document.UpdateStyleAndLayout();
  const VisibleSelection drag_caret(SelectionInDomTree::Collapsed(
      caret_position.GetPosition(), caret_position.Affinity()));
  if (drag_caret.IsNone()) {
    return;
  }
  const EphemeralRange caret_range = drag_caret.ToNormalizedEphemeralRange();
  // It follows the text as the selection goes from before it.
  const Range* const range = CreateRange(document, caret_range.StartPosition(),
                                         caret_range.EndPosition());
  Element* const root_editable_element =
      const_cast<Element*>(VisibleSelectionOf(document).RootEditableElement());

  // Start new Drag&Drop command group, invalidate previous command group.
  document.EnsureEditor().SetLastEditCommand(
      bindings::MakeGarbageCollected<DragAndDropCommand>(document));

  const bool is_move = DragIsMove(document, drag_data, drag_initiator);
  const bool is_richly_editable = IsRichlyEditablePosition(drag_caret.Anchor());
  DroppedFragment dropped;
  if (is_move || is_richly_editable) {
    dropped = FragmentFromDragData(document, drag_data, caret_range,
                                   is_richly_editable, state.lacks_markup);
    if (dropped.is_known_gap) {
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->ReportKnownGapOfBehaviour("DragEvent.prototype.dataTransfer");
      return;
    }
    if (!dropped.fragment) {
      return;
    }
  }

  if (is_move) {
    if (!DeleteDraggedSelection(document, drag_caret.Anchor())) {
      return;
    }
    document.EnsureFrameSelection().SetSelection(
        SelectionInDomTree{
            Position(range->StartContainer(), range->StartOffset()),
            Position(range->EndContainer(), range->EndOffset())},
        SelectionFocus::kSet);
    if (document.GetFrame()) {
      // Windows leaves the spaces beside a word that moves as they are.
      InsertDropped(document, *element, drag_data, *dropped.fragment,
                    dropped.is_plain_text, /*smart_replace=*/false);
    }
  } else {
    const std::u16string* const text =
        drag_data.platform_data->GetData(kPlainTextType);
    if (!is_richly_editable && (!text || text->empty())) {
      return;
    }
    const VisibleSelection place =
        SelectPlaceOfDrop(document, drag_caret.AsSelection(), drag_data);
    if (!place.IsNone()) {
      if (!is_richly_editable) {
        dropped = {.fragment = CreateFragmentFromText(
                       place.ToNormalizedEphemeralRange(), *text),
                   .is_plain_text = true};
      }
      InsertDropped(document, *element, drag_data, *dropped.fragment,
                    dropped.is_plain_text,
                    is_richly_editable && CanSmartReplace(drag_data));
    }
  }

  // If inserting the dragged contents removed the drag source, we still want to
  // fire dragend at the root editble element.
  if (root_editable_element && document.GetFrame() && state.drag_src &&
      !state.drag_src->IsConnected()) {
    state.drag_src = root_editable_element;
  }
}

PositionWithAffinity EditDrag::CaretPosition() const {
  return caret_.IsConnected()
             ? PositionWithAffinity(caret_.ToPosition(), caret_affinity_)
             : PositionWithAffinity();
}

}  // namespace mitto
