// Copyright (C) 2006, 2007 Apple, Inc.  All rights reserved.
// Copyright (C) 2012 Google, Inc.  All rights reserved.
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/editor_key_bindings.h"

#include <stdint.h>

#include <algorithm>

#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_modifier.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/us_keyboard.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/style/writing_mode_utils.h"
#include "mitto/text/text_direction.h"

namespace mitto {
namespace {

constexpr uint32_t kControlKey = WebInputEvent::kControlKey;

// What a key without Shift moves the caret by, and with Shift the focus of the
// selection.
struct MoveKey {
  int32_t key_code;
  uint32_t modifiers;
  SelectionModifyDirection direction;
  TextGranularity granularity;
  // Whether the command of the key without Shift returns what became of the
  // move, and not true.
  bool returns_modified = false;
};

constexpr MoveKey kMoveKeys[] = {
    {VKEY_LEFT, 0, SelectionModifyDirection::kLeft, TextGranularity::kCharacter,
     true},
    {VKEY_LEFT, kControlKey, SelectionModifyDirection::kLeft,
     TextGranularity::kWord},
    {VKEY_RIGHT, 0, SelectionModifyDirection::kRight,
     TextGranularity::kCharacter, true},
    {VKEY_RIGHT, kControlKey, SelectionModifyDirection::kRight,
     TextGranularity::kWord},
    {VKEY_UP, 0, SelectionModifyDirection::kBackward, TextGranularity::kLine,
     true},
    {VKEY_UP, kControlKey, SelectionModifyDirection::kBackward,
     TextGranularity::kParagraph},
    {VKEY_DOWN, 0, SelectionModifyDirection::kForward, TextGranularity::kLine,
     true},
    {VKEY_DOWN, kControlKey, SelectionModifyDirection::kForward,
     TextGranularity::kParagraph},
    {VKEY_HOME, 0, SelectionModifyDirection::kBackward,
     TextGranularity::kLineBoundary},
    {VKEY_HOME, kControlKey, SelectionModifyDirection::kBackward,
     TextGranularity::kDocumentBoundary},
    {VKEY_END, 0, SelectionModifyDirection::kForward,
     TextGranularity::kLineBoundary},
    {VKEY_END, kControlKey, SelectionModifyDirection::kForward,
     TextGranularity::kDocumentBoundary},
};

// The arrow key that goes the way in horizontal text that `key_code` goes in
// text of `writing_mode`.
int32_t TransposeArrowKey(int32_t key_code, WritingMode writing_mode) {
  const LogicalToPhysical<int32_t> key_map({writing_mode, TextDirection::kLtr},
                                           VKEY_LEFT, VKEY_RIGHT, VKEY_UP,
                                           VKEY_DOWN);
  switch (key_code) {
    case VKEY_LEFT:
      return key_map.Left();
    case VKEY_RIGHT:
      return key_map.Right();
    case VKEY_UP:
      return key_map.Top();
    case VKEY_DOWN:
      return key_map.Bottom();
    default:
      return key_code;
  }
}

// Of the text that the selection's focus is in, or without a selection of the
// element with the focus.
WritingMode WritingModeOfFocus(const Document& document,
                               const FrameSelection& selection) {
  const Node* node = selection.GetSelectionInDomTree().focus.AnchorNode();
  if (!node) {
    node = document.FocusedElement();
  }
  if (node && node->IsElementNode()) {
    if (const ComputedStyle* const style =
            static_cast<const Element*>(node)->GetComputedStyle()) {
      return style->GetWritingMode();
    }
  } else if (node && node->GetLayoutObject()) {
    return node->GetLayoutObject()->Style().GetWritingMode();
  }
  return WritingMode::kHorizontalTb;
}

// Blink's EnabledInTextControlOrEditableText(), without the caret browsing that
// a user turns on in Chrome.
bool IsMoveEnabled(const FrameSelection& selection) {
  return selection.SelectionHasFocus() &&
         RootEditableElementOf(
             CreateVisiblePosition(selection.GetSelectionInDomTree().anchor)
                 .GetPosition());
}

// EnabledVisibleSelection(): for a caret in editable text and for a range in
// any text.
bool IsExtendEnabled(const FrameSelection& selection) {
  if (!selection.SelectionHasFocus()) {
    return false;
  }
  const VisibleSelection visible_selection =
      selection.ComputeVisibleSelectionInDomTree();
  return visible_selection.IsRange() ||
         (visible_selection.IsCaret() &&
          IsEditablePosition(visible_selection.Start()));
}

// EnabledSelectAll().
bool IsSelectAllEnabled(const FrameSelection& selection) {
  const VisibleSelection visible_selection =
      selection.ComputeVisibleSelectionInDomTree();
  // Hidden selection appears as no selection to users, in which case user-
  // triggered SelectAll should be enabled and act as if there is no selection.
  if (visible_selection.IsNone() || selection.IsHidden()) {
    return true;
  }
  const Node* const root = HighestEditableRoot(visible_selection.Start());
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

// MoveCommands::VerticalScrollDistance(): how far Page Up and Page Down go in
// the element with the focus, or 0 where they don't move the caret. A page is
// cc's ScrollUtils::CalculatePageStep() on Windows.
int32_t VerticalScrollDistance(const Document& document) {
  constexpr float kMinFractionToStepWhenPaging = 0.875f;
  const Element* const focused_element = document.FocusedElement();
  const LayoutObject* const layout_object =
      focused_element ? focused_element->GetLayoutObject() : nullptr;
  if (!layout_object || !layout_object->IsBox()) {
    return 0;
  }
  const EOverflow overflow = layout_object->Style().OverflowY();
  if (overflow != EOverflow::kScroll && overflow != EOverflow::kAuto &&
      !IsEditable(*focused_element)) {
    return 0;
  }
  const int32_t height =
      std::min(static_cast<const LayoutBox*>(layout_object)
                   ->PhysicalPaddingBoxRect()
                   .Height()
                   .ToInt(),
               ViewportClientSize(*document.GetLayoutView()).height());
  return std::max(static_cast<int32_t>(height * kMinFractionToStepWhenPaging),
                  1);
}

}  // namespace

bool HandleEditingKeyboardEvent(Document& document,
                                const KeyboardEvent& event) {
  // No key moves the caret of a text control yet, and none that goes to one is
  // for the document around it.
  if (const Element* const focused_element = document.FocusedElement();
      focused_element && IsTextControl(*focused_element)) {
    return false;
  }

  const uint32_t modifiers =
      event.GetModifiers() &
      (WebInputEvent::kShiftKey | WebInputEvent::kAltKey |
       WebInputEvent::kControlKey | WebInputEvent::kMetaKey);
  const bool has_shift = modifiers & WebInputEvent::kShiftKey;
  const uint32_t other_modifiers = modifiers & ~WebInputEvent::kShiftKey;
  FrameSelection& selection = document.EnsureFrameSelection();
  const int32_t key_code = TransposeArrowKey(
      event.KeyCode(), WritingModeOfFocus(document, selection));

  if (key_code == VKEY_A && modifiers == kControlKey) {
    document.UpdateStyleAndLayout();
    if (!IsSelectAllEnabled(selection)) {
      return false;
    }
    selection.SelectAllByUser();
    return true;
  }

  const SelectionModifyAlteration alter =
      has_shift ? SelectionModifyAlteration::kExtend
                : SelectionModifyAlteration::kMove;
  const auto is_enabled = [&] {
    document.UpdateStyleAndLayout();
    return has_shift ? IsExtendEnabled(selection) : IsMoveEnabled(selection);
  };

  if ((key_code == VKEY_PRIOR || key_code == VKEY_NEXT) && !other_modifiers) {
    return is_enabled() &&
           selection.ModifyByPage(alter, VerticalScrollDistance(document),
                                  key_code == VKEY_PRIOR
                                      ? SelectionModifyDirection::kBackward
                                      : SelectionModifyDirection::kForward);
  }

  const auto* const move =
      std::ranges::find_if(kMoveKeys, [&](const MoveKey& key) {
        return key.key_code == key_code && key.modifiers == other_modifiers;
      });
  if (move == std::ranges::end(kMoveKeys) || !is_enabled()) {
    return false;
  }
  const bool modified = selection.Modify(
      alter, move->direction, move->granularity, SetSelectionBy::kUser);
  return modified || has_shift || !move->returns_modified;
}

}  // namespace mitto
