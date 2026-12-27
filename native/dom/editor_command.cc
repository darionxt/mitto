// Copyright 2006 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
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
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/insert_commands.cc
// Upstream: third_party/blink/renderer/core/editing/commands/style_commands.cc
// Upstream: third_party/blink/renderer/core/editing/editor.cc
// Upstream: third_party/blink/renderer/core/editing/commands/clipboard_commands.cc

#include "mitto/dom/editor_command.h"

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/clipboard_commands.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_fragments.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/editor_text_input.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/range.h"
#include "mitto/dom/replace_selection_command.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/typing_command.h"
#include "mitto/dom/undo_step.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/scroll_into_view_util.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

VisibleSelection VisibleSelectionOf(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().ComputeVisibleSelectionInDomTree();
}

void ReportKnownGap(std::string_view name) {
  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->ReportKnownGapOfBehaviour(name);
}

// Enabled functions

bool Enabled(Document& document) {
  return true;
}

bool EnabledInEditableText(Document& document) {
  document.UpdateStyleAndLayout();
  return RootEditableElementOf(
      CreateVisiblePosition(
          document.EnsureFrameSelection().GetSelectionInDomTree().anchor)
          .GetPosition());
}

bool EnabledInRichlyEditableText(Document& document) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  return !selection.IsNone() && IsRichlyEditablePosition(selection.Anchor()) &&
         selection.RootEditableElement();
}

bool EnabledRangeInRichlyEditableText(Document& document) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  return selection.IsRange() && IsRichlyEditablePosition(selection.Anchor());
}

bool EnabledCaretInEditableText(Document& document) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  return selection.IsCaret() && selection.RootEditableElement();
}

// The term "visible" here includes a caret in editable text or in a text
// control, or a range in any text.
bool EnabledUnselect(Document& document) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  return selection.IsRange() ||
         (selection.IsCaret() && (selection.RootEditableElement() ||
                                  EnclosingTextControl(selection.Anchor())));
}

bool IsSelectAllEnabled(Document& document, SetSelectionBy set_selection_by) {
  const VisibleSelection selection = VisibleSelectionOf(document);
  if (selection.IsNone()) {
    return true;
  }
  // Hidden selection appears as no selection to users, in which case user-
  // triggered SelectAll should be enabled and act as if there is no selection.
  if (set_selection_by == SetSelectionBy::kUser &&
      document.EnsureFrameSelection().IsHidden()) {
    return true;
  }
  const Node* const root = HighestEditableRoot(selection.Start());
  if (!root) {
    return true;
  }
  const Node* const child = root->FirstChild();
  if (!child) {
    return false;
  }
  // When the editable appears as an empty line without any visible content,
  // allowing select-all confuses users.
  if (child == root->LastChild()) {
    if (IsHTMLElementNamed(*child, u"br")) {
      return false;
    }
    if (child->IsTextNode()) {
      const LayoutText* const layout_text =
          static_cast<const LayoutText*>(child->GetLayoutObject());
      return layout_text && layout_text->HasNonCollapsedText();
    }
  }
  return true;
}

bool EnabledSelectAll(Document& document) {
  return IsSelectAllEnabled(document, SetSelectionBy::kSystem);
}

bool EnabledUndo(Document& document) {
  const Editor* const editor = document.ExistingEditor();
  return editor && editor->CanUndo();
}

bool EnabledRedo(Document& document) {
  const Editor* const editor = document.ExistingEditor();
  return editor && editor->CanRedo();
}

bool EnabledCopy(Document& document) {
  return IsCopyEnabled(document, EditorCommandSource::kDom);
}

bool EnabledCut(Document& document) {
  return IsCutEnabled(document, EditorCommandSource::kDom);
}

// No page may read the clipboard so.
bool EnabledPaste(Document& document) {
  return false;
}

// State and value functions

// Of a command that formats, a Known Gap where there is a selection.
EditingTriState StateOfFormat(Document& document) {
  if (!VisibleSelectionOf(document).IsNone()) {
    ReportKnownGap("Document.prototype.queryCommandState");
  }
  return EditingTriState::kFalse;
}

std::u16string ValueOfFormat(Document& document) {
  if (!VisibleSelectionOf(document).IsNone()) {
    ReportKnownGap("Document.prototype.queryCommandValue");
  }
  return std::u16string();
}

EditingTriState StateStyleWithCSS(Document& document) {
  return document.EnsureEditor().ShouldStyleWithCSS() ? EditingTriState::kTrue
                                                      : EditingTriState::kFalse;
}

// styleWithCSS has a state and no value:
// https://w3c.github.io/editing/execCommand.html#querycommandvalue()
std::u16string ValueEmpty(Document& document) {
  return std::u16string();
}

std::u16string ValueDefaultParagraphSeparator(Document& document) {
  return document.EnsureEditor().DefaultParagraphSeparator();
}

// Execute functions

bool ExecuteCopy(Document& document, const std::u16string& value) {
  Copy(document, EditorCommandSource::kDom);
  return true;
}

bool ExecuteCut(Document& document, const std::u16string& value) {
  Cut(document, EditorCommandSource::kDom);
  return true;
}

bool ExecuteDefaultParagraphSeparator(Document& document,
                                      const std::u16string& value) {
  for (const std::u16string_view name : {u"div", u"p"}) {
    if (base::EqualsCaseInsensitiveASCII(value, name)) {
      document.EnsureEditor().SetDefaultParagraphSeparator(
          std::u16string(name));
    }
  }
  return true;
}

// If the current selection is a caret, delete the preceding character. IE
// performs forwardDelete, but we currently side with Firefox.
bool ExecuteDelete(Document& document, const std::u16string& value) {
  TypingCommand::DeleteKeyPressed(document);
  return true;
}

// ForwardDelete is not implemented in IE or Firefox, so this behavior is
// only needed for backward compatibility with ourselves, and for
// consistency with Delete.
bool ExecuteForwardDelete(Document& document, const std::u16string& value) {
  EditingState editing_state;
  TypingCommand::ForwardDeleteKeyPressed(document, editing_state);
  return !editing_state.IsAborted();
}

bool ExecuteInsertText(Document& document, const std::u16string& value) {
  EditingState editing_state;
  TypingCommand::InsertText(
      document, value, document.EnsureFrameSelection().GetSelectionInDomTree(),
      editing_state);
  return true;
}

// textContent() with a line feed for each `<br>`.
std::u16string TextWithLineFeeds(const DocumentFragment& fragment) {
  std::u16string text;
  for (const Node* node = &fragment; node; node = node->NextInTree(&fragment)) {
    if (node->IsTextNode()) {
      text += static_cast<const CharacterData*>(node)->Data();
    } else if (node->IsElementNode() &&
               static_cast<const Element*>(node)->HasHTMLTagName(u"br")) {
      text += u'\n';
    }
  }
  return text;
}

// Where only plain text goes, the text that the markup shows, and in an editing
// host only markup that is a text: what elements bring with them is a Known
// Gap.
bool ExecuteInsertHTML(Document& document, const std::u16string& value) {
  DocumentFragment* const fragment = CreateFragmentFromMarkup(document, value);
  const VisibleSelection selection = VisibleSelectionOf(document);
  // An `<input>` takes the text of any element, a style or a script too.
  if (const TextControlElement* const control =
          EnclosingTextControl(selection.Anchor());
      control && control->HasHTMLTagName(u"input")) {
    return ExecuteInsertText(document, TextWithLineFeeds(*fragment));
  }
  const Node* const child = fragment->FirstChild();
  if (IsRichlyEditablePosition(selection.Anchor()) && child &&
      (!child->IsTextNode() || child->NextSibling())) {
    ReportKnownGap("Document.prototype.execCommand");
    return false;
  }
  // ExecuteInsertFragment().
  return bindings::MakeGarbageCollected<ReplaceSelectionCommand>(
             document, *fragment,
             ReplaceSelectionCommand::Options{.prevent_nesting = true})
      ->Apply();
}

// InsertLineBreak is not implemented in IE or Firefox, so this behavior
// is only needed for backward compatibility with ourselves, and for
// consistency with other commands.
bool ExecuteInsertLineBreak(Document& document, const std::u16string& value) {
  return TypingCommand::InsertLineBreak(document);
}

bool ExecuteInsertNewlineInQuotedContent(Document& document,
                                         const std::u16string& value) {
  return TypingCommand::InsertParagraphSeparatorInQuotedContent(document);
}

bool ExecuteInsertParagraph(Document& document, const std::u16string& value) {
  return TypingCommand::InsertParagraphSeparator(document);
}

bool ExecuteRedo(Document& document, const std::u16string& value) {
  document.EnsureEditor().Redo();
  return true;
}

bool ExecuteSelectAll(Document& document, const std::u16string& value) {
  document.EnsureFrameSelection().SelectAll(SetSelectionBy::kSystem);
  return true;
}

bool ExecuteStyleWithCSS(Document& document, const std::u16string& value) {
  document.EnsureEditor().SetShouldStyleWithCSS(
      !base::EqualsCaseInsensitiveASCII(value, u"false"));
  return true;
}

bool ExecuteUndo(Document& document, const std::u16string& value) {
  document.EnsureEditor().Undo();
  return true;
}

bool ExecuteUnselect(Document& document, const std::u16string& value) {
  document.EnsureFrameSelection().Clear();
  return true;
}

bool ExecuteUseCSS(Document& document, const std::u16string& value) {
  document.EnsureEditor().SetShouldStyleWithCSS(
      base::EqualsCaseInsensitiveASCII(value, u"false"));
  return true;
}

}  // namespace

struct EditorCommand::Entry {
  std::u16string_view name;
  bool (*is_enabled)(Document& document);
  // Null for a Known Gap.
  bool (*execute)(Document& document, const std::u16string& value) = nullptr;
  // Null for a command without a state.
  EditingTriState (*state)(Document& document) = nullptr;
  // Null for a command whose value says whether its state is true, or that has
  // none.
  std::u16string (*value)(Document& document) = nullptr;
  // Whether it runs where it is not enabled. Null for no.
  bool (*can_execute)(Document& document) = nullptr;
};

namespace {

constexpr std::u16string_view kInsertHTML = u"InsertHTML";

// Those of Blink's commands that a script may use.
constexpr EditorCommand::Entry kEntries[] = {
    {u"BackColor", EnabledInRichlyEditableText, nullptr, nullptr,
     ValueOfFormat},
    {u"Bold", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"Copy", EnabledCopy, ExecuteCopy, nullptr, nullptr,
     CanScriptWriteClipboard},
    {u"CreateLink", EnabledInRichlyEditableText},
    {u"Cut", EnabledCut, ExecuteCut, nullptr, nullptr, CanScriptWriteClipboard},
    {u"DefaultParagraphSeparator", Enabled, ExecuteDefaultParagraphSeparator,
     nullptr, ValueDefaultParagraphSeparator},
    // It is like delete/backspace keypress, affects selected range if
    // non-empty, otherwise removes a character.
    {u"Delete", EnabledInEditableText, ExecuteDelete},
    {u"FindString", Enabled},
    {u"FontName", EnabledInRichlyEditableText, nullptr, nullptr, ValueOfFormat},
    {u"FontSize", EnabledInRichlyEditableText, nullptr, nullptr, ValueOfFormat},
    {u"FontSizeDelta", EnabledInRichlyEditableText, nullptr, nullptr,
     ValueOfFormat},
    {u"ForeColor", EnabledInRichlyEditableText, nullptr, nullptr,
     ValueOfFormat},
    {u"FormatBlock", EnabledInRichlyEditableText, nullptr, nullptr,
     ValueOfFormat},
    {u"ForwardDelete", EnabledInEditableText, ExecuteForwardDelete},
    {u"HiliteColor", EnabledInRichlyEditableText},
    {u"Indent", EnabledInRichlyEditableText},
    {kInsertHTML, EnabledInEditableText, ExecuteInsertHTML},
    {u"InsertHorizontalRule", EnabledInRichlyEditableText},
    {u"InsertImage", EnabledInRichlyEditableText},
    {u"InsertLineBreak", EnabledInEditableText, ExecuteInsertLineBreak},
    {u"InsertNewlineInQuotedContent", EnabledInRichlyEditableText,
     ExecuteInsertNewlineInQuotedContent},
    {u"InsertOrderedList", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"InsertParagraph", EnabledInEditableText, ExecuteInsertParagraph},
    {u"InsertText", EnabledInEditableText, ExecuteInsertText},
    {u"InsertUnorderedList", EnabledInRichlyEditableText, nullptr,
     StateOfFormat},
    {u"Italic", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"JustifyCenter", EnabledInRichlyEditableText, nullptr, StateOfFormat,
     ValueOfFormat},
    {u"JustifyFull", EnabledInRichlyEditableText, nullptr, StateOfFormat,
     ValueOfFormat},
    {u"JustifyLeft", EnabledInRichlyEditableText, nullptr, StateOfFormat,
     ValueOfFormat},
    {u"JustifyNone", EnabledInRichlyEditableText, nullptr, nullptr,
     ValueOfFormat},
    {u"JustifyRight", EnabledInRichlyEditableText, nullptr, StateOfFormat,
     ValueOfFormat},
    {u"Outdent", EnabledInRichlyEditableText},
    {u"PasteAndMatchStyle", EnabledPaste},
    {u"Print", Enabled},
    {u"Redo", EnabledRedo, ExecuteRedo},
    {u"RemoveFormat", EnabledRangeInRichlyEditableText},
    {u"SelectAll", EnabledSelectAll, ExecuteSelectAll},
    {u"Strikethrough", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"StyleWithCSS", Enabled, ExecuteStyleWithCSS, StateStyleWithCSS,
     ValueEmpty},
    {u"Subscript", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"Superscript", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"Transpose", EnabledCaretInEditableText},
    {u"Underline", EnabledInRichlyEditableText, nullptr, StateOfFormat},
    {u"Undo", EnabledUndo, ExecuteUndo},
    {u"Unlink", EnabledRangeInRichlyEditableText},
    {u"Unselect", EnabledUnselect, ExecuteUnselect},
    {u"UseCSS", Enabled, ExecuteUseCSS},
};

const EditorCommand::Entry* FindEntry(Document& document,
                                      std::u16string_view name) {
  if (!document.GetFrame()) {
    return nullptr;
  }
  document.UpdateStyleAndLayoutTree();
  const auto* const entry =
      std::ranges::find_if(kEntries, [&](const EditorCommand::Entry& entry) {
        return base::EqualsCaseInsensitiveASCII(entry.name, name);
      });
  return entry == std::ranges::end(kEntries) ? nullptr : entry;
}

// Whether a key's command may run on the selection.
bool IsEnabledForKeyInEditableText(Document& document) {
  document.UpdateStyleAndLayout();
  return document.EnsureFrameSelection().SelectionHasFocus() &&
         EnabledInEditableText(document);
}

// Fires the beforeinput event of a key's command of `kind` at `target`, unless
// that is null, and gives what the command returns if it ends with that: true
// if a listener canceled the event, false if one took the document away.
std::optional<bool> DispatchBeforeInputByKey(Document& document,
                                             Node* target,
                                             InputEvent::Kind kind,
                                             Range* target_range) {
  if (!target) {
    return std::nullopt;
  }
  if (!DispatchBeforeInput(*target, kind, std::nullopt, target_range)) {
    return true;
  }
  return document.GetFrame() ? std::nullopt : std::optional<bool>(false);
}

// UndoByKey() and RedoByKey() of `step`, the next one, or null.
bool ApplyHistoryByKey(Document& document,
                       const UndoStep* step,
                       InputEvent::Kind kind,
                       void (Editor::*apply)()) {
  if (!step) {
    return false;
  }
  // The node associated with the Undo/Redo command may not necessarily be the
  // currently focused node.
  Element* const target = step->StartingSelection().RootEditableElement();
  const Node* const focused = EventTargetNodeForDocument(document);
  if (const std::optional<bool> result = DispatchBeforeInputByKey(
          document, target, kind,
          focused ? RangeFromCurrentSelection(*focused) : nullptr)) {
    return *result;
  }
  document.UpdateStyleAndLayout();
  (document.EnsureEditor().*apply)();
  return true;
}

// What a user's deletion from the selection removes, as the target ranges of
// its beforeinput event tell it, or null.
Range* RangeFromCurrentSelectionOrExtendCaret(Document& document,
                                              DeleteDirection direction,
                                              TextGranularity granularity) {
  document.UpdateStyleAndLayout();
  const bool is_backward = direction == DeleteDirection::kBackward;
  const SelectionInDomTree original =
      document.EnsureFrameSelection().GetSelectionInDomTree();
  VisibleSelection visible_selection(original);
  const bool extended_caret = visible_selection.IsCaret();
  if (extended_caret) {
    if (const std::optional<ModifiedSelection> modified =
            ModifySelection(original, SelectionModifyAlteration::kExtend,
                            is_backward ? SelectionModifyDirection::kBackward
                                        : SelectionModifyDirection::kForward,
                            granularity)) {
      visible_selection = VisibleSelection(modified->selection);
    }
  }
  if (visible_selection.IsNone()) {
    return nullptr;
  }
  SelectionInDomTree selection = visible_selection.AsSelection();
  // Report only the code points backward deletion actually removes, which can
  // be a part of the grapheme cluster the caret was extended over. This must
  // match |AdjustSelectionForBackwardDelete()| in |TypingCommand|. See
  // https://w3c.github.io/input-events/#dom-inputevent-getTargetRanges
  if (extended_caret && is_backward &&
      granularity == TextGranularity::kCharacter) {
    selection = NarrowSelectionToBackwardDeletionUnit(selection);
  }
  return CreateRange(document, selection.ComputeStartPosition(),
                     selection.ComputeEndPosition());
}

}  // namespace

EditorCommand::EditorCommand(Document& document, std::u16string_view name)
    : document_(document), entry_(FindEntry(document, name)) {}

bool EditorCommand::IsEnabled() const {
  return entry_ && entry_->is_enabled(document_);
}

EditingTriState EditorCommand::GetState() const {
  return entry_ && entry_->state ? entry_->state(document_)
                                 : EditingTriState::kFalse;
}

std::u16string EditorCommand::GetValue() const {
  if (!entry_) {
    return std::u16string();
  }
  if (entry_->value) {
    return entry_->value(document_);
  }
  // ValueStateOrNull().
  if (!entry_->state) {
    return std::u16string();
  }
  return entry_->state(document_) == EditingTriState::kTrue ? u"true"
                                                            : u"false";
}

bool EditorCommand::IsValueInterpretedAsHTML() const {
  return entry_ && entry_->name == kInsertHTML;
}

bool EditorCommand::Execute(const std::u16string& value) const {
  if (!IsEnabled() &&
      !(entry_ && entry_->can_execute && entry_->can_execute(document_))) {
    return false;
  }
  if (!entry_->execute) {
    ReportKnownGap("Document.prototype.execCommand");
    return false;
  }
  document_.UpdateStyleAndLayout();
  return entry_->execute(document_, value);
}

bool DeleteByKey(Document& document,
                 DeleteDirection direction,
                 TextGranularity granularity) {
  if (!IsEnabledForKeyInEditableText(document)) {
    return false;
  }

  // A range is deleted whatever a caret would have done.
  const InputEvent::Kind kind = DeletionInputTypeFromTextGranularity(
      direction, VisibleSelectionOf(document).IsRange()
                     ? TextGranularity::kCharacter
                     : granularity);
  Node* const target = EventTargetNodeForDocument(document);
  if (const std::optional<bool> result =
          DispatchBeforeInputByKey(document, target, kind,
                                   target && IsRichlyEditable(*target)
                                       ? RangeFromCurrentSelectionOrExtendCaret(
                                             document, direction, granularity)
                                       : nullptr)) {
    return *result;
  }

  // DeleteWithDirection(), whose outcome the key does not wait for.
  const VisibleSelection selection = VisibleSelectionOf(document);
  if (!selection.RootEditableElement()) {
    return true;
  }
  if (selection.IsRange() && granularity != TextGranularity::kCharacter) {
    bindings::MakeGarbageCollected<DeleteSelectionCommand>(
        document,
        DeleteSelectionOptions{.expand_for_special_elements = true,
                               .merge_blocks_after_delete = true,
                               .sanitize_markup = true},
        direction == DeleteDirection::kBackward
            ? InputEvent::Kind::kDeleteContentBackward
            : InputEvent::Kind::kDeleteContentForward)
        ->Apply();
    return true;
  }
  switch (direction) {
    case DeleteDirection::kForward: {
      EditingState editing_state;
      TypingCommand::ForwardDeleteKeyPressed(document, editing_state,
                                             granularity);
      if (editing_state.IsAborted()) {
        return true;
      }
      break;
    }
    case DeleteDirection::kBackward:
      TypingCommand::DeleteKeyPressed(document, granularity);
      break;
  }
  document.EnsureFrameSelection().RevealSelection(
      ScrollAlignment::ToEdgeIfNeeded());
  return true;
}

bool InsertNewlineByKey(Document& document,
                        const KeyboardEvent& keypress,
                        bool is_line_break) {
  if (!IsEnabledForKeyInEditableText(document)) {
    return false;
  }
  const auto can_edit_richly = [&] {
    return IsRichlyEditablePosition(VisibleSelectionOf(document).Anchor());
  };
  Node* const target = EventTargetNodeForDocument(document);
  if (const std::optional<bool> result = DispatchBeforeInputByKey(
          document, target,
          is_line_break || !can_edit_richly()
              ? InputEvent::Kind::kInsertLineBreak
              : InputEvent::Kind::kInsertParagraph,
          target ? RangeFromCurrentSelection(*target) : nullptr)) {
    return *result;
  }
  return HandleTextInputEvent(document, u"\n", keypress,
                              is_line_break || !can_edit_richly());
}

bool InsertTabByKey(Document& document, const KeyboardEvent& keypress) {
  if (!IsEnabledForKeyInEditableText(document)) {
    return false;
  }
  if (keypress.ShiftKey()) {
    Node* const target = EventTargetNodeForDocument(document);
    if (const std::optional<bool> result = DispatchBeforeInputByKey(
            document, target, InputEvent::Kind::kInsertText,
            target ? RangeFromCurrentSelection(*target) : nullptr)) {
      return *result;
    }
  }
  return HandleTextInputEvent(document, u"\t", keypress,
                              /*is_line_break=*/false);
}

bool InsertTextByKey(Document& document, const KeyboardEvent& keypress) {
  // We should not insert text at selection start if selection doesn't have
  // focus, nor if the root editable element of the selection is null and the
  // focused element is not a text control.
  const Element* const focused_element = document.FocusedElement();
  if (!focused_element ||
      !document.EnsureFrameSelection().SelectionHasFocus() ||
      (!VisibleSelectionOf(document).RootEditableElement() &&
       !IsTextControl(*focused_element))) {
    return false;
  }
  // Return true to prevent default action. e.g. Space key scroll.
  if (Node* const target = keypress.Target()->ToNode();
      target && !DispatchBeforeInput(*target, InputEvent::Kind::kInsertText,
                                     keypress.Text(),
                                     RangeFromCurrentSelection(*target))) {
    return true;
  }
  return HandleTextInputEvent(document, keypress.Text(), keypress,
                              /*is_line_break=*/false);
}

bool UndoByKey(Document& document) {
  return ApplyHistoryByKey(document, document.EnsureEditor().NextUndoStep(),
                           InputEvent::Kind::kHistoryUndo, &Editor::Undo);
}

bool RedoByKey(Document& document) {
  return ApplyHistoryByKey(document, document.EnsureEditor().NextRedoStep(),
                           InputEvent::Kind::kHistoryRedo, &Editor::Redo);
}

bool CopyByKey(Document& document) {
  // The beforecopy event decides nothing: a key's command always runs.
  IsCopyEnabled(document, EditorCommandSource::kKeyBinding);
  if (document.GetFrame()) {
    Copy(document, EditorCommandSource::kKeyBinding);
  }
  return true;
}

bool CutByKey(Document& document) {
  IsCutEnabled(document, EditorCommandSource::kKeyBinding);
  if (document.GetFrame()) {
    Cut(document, EditorCommandSource::kKeyBinding);
  }
  return true;
}

bool SelectAllByKey(Document& document) {
  if (!IsSelectAllEnabled(document, SetSelectionBy::kUser)) {
    return false;
  }
  document.EnsureFrameSelection().SelectAll(SetSelectionBy::kUser);
  return true;
}

}  // namespace mitto
