// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/clipboard_commands.h"

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/clipboard_event.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_fragments.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/system_clipboard.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_event.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

constexpr char16_t kPlainTextType[] = u"text/plain";

VisibleSelection VisibleSelectionOf(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().ComputeVisibleSelectionInDomTree();
}

bool SelectionHasFocus(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().SelectionHasFocus();
}

bool IsSelectionHidden(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().IsHidden();
}

// Editor::CanCopy(), Editor::CanDelete() and Editor::CanPaste().
bool CanCopy(Document& document) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  return selection.IsRange() && !IsInPasswordField(selection.Start());
}

bool CanCut(Document& document) {
  return CanCopy(document) &&
         VisibleSelectionOf(document).RootEditableElement();
}

bool CanPaste(Document& document) {
  return VisibleSelectionOf(document).RootEditableElement();
}

// FindEventTargetForClipboardEvent(): the element that contains the start of
// the selection, or the body if there is no selection or cursor, as which the
// user's key takes a hidden one. Then it is the focused one, if that is not
// editable. Null without a body.
Element* FindEventTarget(Document& document, EditorCommandSource source) {
  if (source == EditorCommandSource::kKeyBinding &&
      IsSelectionHidden(document)) {
    Element* const focused_element = document.FocusedElement();
    return focused_element && !IsEditable(*focused_element) ? focused_element
                                                            : document.Body();
  }
  Node* node = VisibleSelectionOf(document).Start().ComputeContainerNode();
  while (node && !node->IsElementNode()) {
    node = node->ParentNode();
  }
  if (!node) {
    return document.Body();
  }
  return node->IsInUserAgentShadowRoot() ? node->OwnerShadowHost()
                                         : static_cast<Element*>(node);
}

// Blink's PasteMode.
enum class PasteMode : uint8_t {
  kPlainTextOnly,
  kAllMimeTypes,
};

// What a paste event and a beforeinput event tell of the clipboard.
DataTransfer* CreateDataTransferFromClipboard(PasteMode paste_mode) {
  DataObject* const data_object = DataObject::Create();
  const SystemClipboard& clipboard = SystemClipboard::Get();
  if (paste_mode == PasteMode::kAllMimeTypes && clipboard.LacksTypes()) {
    bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
        ->ReportKnownGapOfBehaviour("ClipboardEvent.prototype.clipboardData");
  }
  const std::u16string& text = clipboard.ReadPlainText();
  if (!text.empty()) {
    data_object->SetData(kPlainTextType, text);
  }
  return DataTransfer::Create(DataTransfer::DataTransferType::kCopyAndPaste,
                              DataTransfer::DataTransferAccessPolicy::kReadable,
                              data_object);
}

// SystemClipboard::WriteDataObject(). Nothing changes for a page that wrote
// nothing.
void WriteToClipboard(const DataTransfer& data_transfer) {
  const DataObject& data_object = *data_transfer.GetDataObject();
  if (data_object.Types().empty()) {
    return;
  }
  const std::u16string* const text = data_object.GetData(kPlainTextType);
  SystemClipboard::Get().WriteText(
      text ? *text : std::u16string(),
      /*lacks_types=*/data_object.Types().size() > (text ? 1u : 0u));
}

// DispatchClipboardEvent(): fires the event at its target, and gives whether
// the command goes on.
bool DispatchClipboardEvent(Document& document,
                            const std::u16string& type,
                            DataTransfer& data_transfer,
                            EditorCommandSource source) {
  Element* const target = FindEventTarget(document, source);
  if (!target) {
    return true;
  }
  const bool goes_on =
      target->DispatchEvent(ClipboardEvent::Create(type, data_transfer));
  if (!goes_on && data_transfer.CanWriteData()) {
    WriteToClipboard(data_transfer);
  }
  // Invalidate clipboard here for security.
  data_transfer.SetAccessPolicy(DataTransfer::DataTransferAccessPolicy::kNumb);
  return goes_on;
}

bool DispatchCopyOrCutEvent(Document& document,
                            const std::u16string& type,
                            EditorCommandSource source) {
  if (IsInPasswordField(VisibleSelectionOf(document).Start())) {
    return true;
  }
  return DispatchClipboardEvent(
      document, type,
      *DataTransfer::Create(DataTransfer::DataTransferType::kCopyAndPaste,
                            DataTransfer::DataTransferAccessPolicy::kWritable,
                            DataObject::Create()),
      source);
}

// DispatchBeforeInputDataTransfer(): whether the command goes on.
bool DispatchBeforeInputDataTransfer(Document& document,
                                     InputEvent::Kind kind,
                                     DataTransfer* data_transfer) {
  Element* const target =
      FindEventTarget(document, EditorCommandSource::kKeyBinding);
  if (!target) {
    return true;
  }
  document.UpdateStyleAndLayoutTree();
  const bool has_data = data_transfer && !IsRichlyEditable(*target);
  InputEvent* const event =
      has_data ? InputEvent::CreateBeforeInput(
                     kind,
                     std::optional<std::u16string>(
                         data_transfer->GetData(kPlainTextType)),
                     RangeFromCurrentSelection(*target))
               : InputEvent::CreateBeforeInput(
                     kind, data_transfer, RangeFromCurrentSelection(*target));
  event->SetTrusted(true);
  // A listener may take the document's frame away.
  return target->DispatchEvent(event) && document.GetFrame();
}

// WriteSelectionToClipboard(), and what a copy from a text control writes.
void WriteSelection(Document& document) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  std::u16string text =
      ClipboardText(document.EnsureFrameSelection().GetSelectionInDomTree());
  const bool is_of_text_control = EnclosingTextControl(selection.Start());
  if (!is_of_text_control) {
    std::ranges::replace(text, u'\u00A0', u' ');
  }
  SystemClipboard::Get().WritePlainText(text,
                                        /*lacks_types=*/!is_of_text_control);
}

// CanDeleteRange() of the selection.
bool CanDeleteSelection(Document& document) {
  const EphemeralRange range =
      VisibleSelectionOf(document).ToNormalizedEphemeralRange();
  return !range.IsNull() && !range.IsCollapsed() &&
         IsEditable(*range.StartPosition().ComputeContainerNode()) &&
         IsEditable(*range.EndPosition().ComputeContainerNode());
}

}  // namespace

bool CanScriptWriteClipboard(Document& document) {
  // A listener of the events before a copy or a cut may take the frame away.
  const Frame* const frame = document.GetFrame();
  return frame && frame->HasTransientUserActivation() && document.HasFocus();
}

bool IsCopyEnabled(Document& document, EditorCommandSource source) {
  if (source == EditorCommandSource::kDom &&
      !CanScriptWriteClipboard(document)) {
    return false;
  }
  return !DispatchCopyOrCutEvent(document, u"beforecopy", source) ||
         (document.GetFrame() && CanCopy(document));
}

bool IsCutEnabled(Document& document, EditorCommandSource source) {
  if (source == EditorCommandSource::kDom ? !CanScriptWriteClipboard(document)
                                          : !SelectionHasFocus(document)) {
    return false;
  }
  return !DispatchCopyOrCutEvent(document, u"beforecut", source) ||
         (document.GetFrame() && CanCut(document));
}

void Copy(Document& document, EditorCommandSource source) {
  if (!DispatchCopyOrCutEvent(document, u"copy", source) ||
      !document.GetFrame() || !CanCopy(document)) {
    return;
  }
  // Since copy is a read-only operation it succeeds anytime a selection
  // is *visible*. In contrast to cut or paste, the selection does not
  // need to be focused - being visible is enough.
  if (source == EditorCommandSource::kKeyBinding &&
      IsSelectionHidden(document)) {
    return;
  }
  WriteSelection(document);
}

void Cut(Document& document, EditorCommandSource source) {
  if (!DispatchCopyOrCutEvent(document, u"cut", source) ||
      !document.GetFrame() || !CanCut(document)) {
    return;
  }
  const bool is_by_key = source == EditorCommandSource::kKeyBinding;
  if ((is_by_key && !SelectionHasFocus(document)) ||
      !CanDeleteSelection(document)) {
    return;
  }
  WriteSelection(document);
  if (is_by_key &&
      !DispatchBeforeInputDataTransfer(document, InputEvent::Kind::kDeleteByCut,
                                       /*data_transfer=*/nullptr)) {
    return;
  }

  // Editor::DeleteSelectionWithSmartDelete().
  if (VisibleSelectionOf(document).IsNone()) {
    return;
  }
  bindings::MakeGarbageCollected<DeleteSelectionCommand>(
      document,
      DeleteSelectionOptions{.expand_for_special_elements = true,
                             .merge_blocks_after_delete = true,
                             .sanitize_markup = true},
      InputEvent::Kind::kDeleteByCut)
      ->Apply();
}

void PasteByKey(Document& document, bool is_plain_text) {
  constexpr EditorCommandSource kSource = EditorCommandSource::kKeyBinding;
  SystemClipboard& clipboard = SystemClipboard::Get();
  const uint64_t sequence_number = clipboard.SequenceNumber();

  if (!DispatchClipboardEvent(document, u"paste",
                              *CreateDataTransferFromClipboard(
                                  is_plain_text ? PasteMode::kPlainTextOnly
                                                : PasteMode::kAllMimeTypes),
                              kSource) ||
      // A 'paste' event handler may destroy target frame.
      !document.GetFrame() || !CanPaste(document) ||
      !SelectionHasFocus(document)) {
    return;
  }

  const PasteMode paste_mode =
      !is_plain_text &&
              IsRichlyEditablePosition(VisibleSelectionOf(document).Anchor())
          ? PasteMode::kAllMimeTypes
          : PasteMode::kPlainTextOnly;
  // Without what the clipboard had for a listener that changed it.
  DataTransfer* const data_transfer =
      clipboard.SequenceNumber() == sequence_number
          ? CreateDataTransferFromClipboard(paste_mode)
          : DataTransfer::Create(
                DataTransfer::DataTransferType::kCopyAndPaste,
                DataTransfer::DataTransferAccessPolicy::kReadable,
                DataObject::Create());
  if (!DispatchBeforeInputDataTransfer(
          document, InputEvent::Kind::kInsertFromPaste, data_transfer) ||
      clipboard.SequenceNumber() != sequence_number) {
    return;
  }

  Element* const target = FindEventTarget(document, kSource);
  if (!target) {
    return;
  }
  Window& window = *document.GetFrame()->DomWindow();
  const std::u16string text = clipboard.ReadPlainText();
  if (paste_mode == PasteMode::kPlainTextOnly) {
    target->DispatchEvent(TextEvent::CreateForPlainTextPaste(window, text));
    return;
  }
  // GetFragmentFromClipboard().
  const VisibleSelection selection = VisibleSelectionOf(document);
  if (text.empty() || selection.IsNone()) {
    return;
  }
  target->DispatchEvent(TextEvent::CreateForFragmentPaste(
      window,
      *CreateFragmentFromText(selection.ToNormalizedEphemeralRange(), text),
      data_transfer));
}

}  // namespace mitto
