// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_names.json5

#include "mitto/dom/text_control_element.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_br_element.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/opaque_range.h"
#include "mitto/dom/position.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_text_types.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// Blink's Event::CreateBubble(): a trusted event that bubbles, which no one
// may cancel.
Event* CreateBubble(const std::u16string& type) {
  bindings::EventInit init;
  init.bubbles = true;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  return event;
}

// Whether the document's frame takes a selection of no direction as forward,
// as Blink's EditingBehavior::ShouldConsiderSelectionAsDirectional() does on
// Windows. A document of no frame has no editing behaviour.
bool ShouldConsiderSelectionAsDirectional(const Document& document) {
  const Window* const window = document.DefaultView();
  return window && window->GetFrame();
}

std::u16string DirectionString(TextFieldSelectionDirection direction) {
  switch (direction) {
    case kSelectionHasNoDirection:
      return u"none";
    case kSelectionHasForwardDirection:
      return u"forward";
    case kSelectionHasBackwardDirection:
      return u"backward";
  }
  NOTREACHED();
}

// The names of shadow_element_names.json5.
constexpr char16_t kIdPlaceholderBreak[] = u"textarea-placeholder-break";
constexpr char16_t kPseudoInputPlaceholder[] = u"-webkit-input-placeholder";

void AppendText(std::u16string_view value, Node& container) {
  Document& document = container.GetDocument();
  constexpr size_t kTextChunkSize = 8192u;
  for (size_t i = 0; i < value.length(); i += kTextChunkSize) {
    container.ParserAppendChild(Text::Create(
        document, std::u16string(value.substr(i, kTextChunkSize))));
  }
}

Text* AsText(Node* node) {
  return node && node->IsTextNode() ? static_cast<Text*>(node) : nullptr;
}

const Text* AsText(const Node* node) {
  return node && node->IsTextNode() ? static_cast<const Text*>(node) : nullptr;
}

bool IsBreak(const Node* node) {
  return node && node->IsElementNode() &&
         static_cast<const Element*>(node)->HasHTMLTagName(u"br");
}

// Where the next line after `cursor`'s begins that its text did not fit in
// the line before, or null after the last one.
std::optional<OffsetMapping::DOMPosition> GetNextSoftBreak(
    const OffsetMapping& mapping,
    InlineCursor& cursor) {
  while (cursor) {
    DCHECK(cursor.Current().IsLineBox());
    const InlineBreakToken* const break_token =
        cursor.Current().GetInlineBreakToken();
    cursor.MoveToNextLine();
    // We don't need to emit a LF for the last line.
    if (!cursor) {
      return std::nullopt;
    }
    if (break_token && !break_token->IsForcedBreak()) {
      return mapping.GetFirstPosition(break_token->StartTextOffset());
    }
  }
  return std::nullopt;
}

// Appends the text of `node` with a newline at each such break in it.
void AppendWrappedNode(
    const Node& node,
    const OffsetMapping& mapping,
    InlineCursor& cursor,
    std::optional<OffsetMapping::DOMPosition>& break_position,
    std::u16string& result) {
  if (IsBreak(&node)) {
    if (!TextControlElement::IsPlaceholderBreakElement(&node)) {
      result += u'\n';
    }
  } else if (const Text* const text = AsText(&node)) {
    const std::u16string_view data = text->Data();
    size_t position = 0;
    while (break_position && break_position->node == &node &&
           break_position->offset <= data.size()) {
      const size_t break_offset = break_position->offset;
      if (break_offset > position) {
        result += data.substr(position, break_offset - position);
        position = break_offset;
        result += u'\n';
      }
      break_position = GetNextSoftBreak(mapping, cursor);
    }
    result += data.substr(position);
  }
  while (break_position && break_position->node == &node) {
    break_position = GetNextSoftBreak(mapping, cursor);
  }
}

}  // namespace

TextControlElement::TextControlElement(Document& document,
                                       const std::u16string& local_name)
    : HTMLFormControlElement(document, local_name) {
  cached_selection_direction_ = ShouldConsiderSelectionAsDirectional(document)
                                    ? kSelectionHasForwardDirection
                                    : kSelectionHasNoDirection;
}

TextControlElement::~TextControlElement() = default;

TextControlElement::ScopedSkipValueAutoDiff::ScopedSkipValueAutoDiff(
    TextControlElement& element)
    : auto_reset_(&element.skip_next_set_value_auto_diff_, true) {}

TextControlElement::ScopedSkipValueAutoDiff::~ScopedSkipValueAutoDiff() =
    default;

void TextControlElement::Trace(cppgc::Visitor* visitor) const {
  HTMLFormControlElement::Trace(visitor);
  visitor->Trace(inner_editor_);
  visitor->Trace(opaque_ranges_);
}

TextControlInnerEditorElement* TextControlElement::EnsureInnerEditorElement() {
  if (!inner_editor_) {
    CreateInnerEditorElementIfNecessary();
  }
  return inner_editor_.Get();
}

TextControlInnerEditorElement& TextControlElement::CreateInnerEditorElement() {
  DCHECK(!inner_editor_);
  inner_editor_ = TextControlInnerEditorElement::Create(GetDocument());
  return *inner_editor_;
}

void TextControlElement::DispatchFocusEvent(
    Element* old_focused_element,
    FocusType type,
    InputDeviceCapabilities* source_capabilities) {
  if (SupportsPlaceholder()) {
    UpdatePlaceholderVisibility();
  }
  HTMLFormControlElement::DispatchFocusEvent(old_focused_element, type,
                                             source_capabilities);
}

void TextControlElement::DispatchBlurEvent(
    Element* new_focused_element,
    FocusType type,
    InputDeviceCapabilities* source_capabilities) {
  if (SupportsPlaceholder()) {
    UpdatePlaceholderVisibility();
  }
  HTMLFormControlElement::DispatchBlurEvent(new_focused_element, type,
                                            source_capabilities);
}

void TextControlElement::DefaultEventHandler(Event& event) {
  // OpaqueRange snapshots on beforeinput and commits after the value mutation,
  // ensuring updates are visible before input listeners run.
  if (event.Type() == u"beforeinput" && event.IsInputEvent()) {
    CaptureOpaqueRangePreEdit();
  }
  HTMLFormControlElement::DefaultEventHandler(event);
}

void TextControlElement::NotifyEditableContentChanged() {
  if (!GetLayoutObject() || !IsTextControl()) {
    return;
  }
  last_change_was_user_edit_ = !GetDocument().IsRunningExecCommand();
  if (last_change_was_user_edit_) {
    SetUserHasEditedTheField();
  }

  if (IsFocused()) {
    // Updating the cache in SelectionChanged() isn't enough because
    // SelectionChanged() is not called if:
    // - Text nodes in the inner-editor is split to multiple, and
    // - The caret is on the beginning of a Text node, and its previous node is
    //   updated, or
    // - The caret is on the end of a text node, and its next node is updated.
    const ComputedSelection computed = ComputeSelection();
    CacheSelection(computed.start, computed.end, computed.direction);
  } else {
    // If the element is not focused, the selection cache is not updated during
    // text mutations because the global Selection doesn't point to this
    // element. This can cause the cache to exceed the new text length, so it
    // is clamped here.
    const uint32_t length = InnerEditorValueLength();
    if (cached_selection_start_ > length || cached_selection_end_ > length) {
      CacheSelection(std::min(cached_selection_start_, length),
                     std::min(cached_selection_end_, length),
                     cached_selection_direction_);
    }
  }

  SubtreeHasChanged();
}

void TextControlElement::SetFocused(bool now_focused, FocusType focus_type) {
  HTMLFormControlElement::SetFocused(now_focused, focus_type);
  if (!now_focused) {
    DispatchFormControlChangeEvent();
  }
}

void TextControlElement::SetValueBeforeFirstUserEditIfNotSet() {
  if (!value_before_first_user_edit_) {
    value_before_first_user_edit_ = Value();
  }
}

void TextControlElement::CheckIfValueWasReverted(const std::u16string& value) {
  DCHECK(value_before_first_user_edit_.has_value())
      << "SetValueBeforeFirstUserEditIfNotSet should be called beforehand.";
  if (value_before_first_user_edit_ == value) {
    ClearValueBeforeFirstUserEdit();
  }
}

void TextControlElement::ClearValueBeforeFirstUserEdit() {
  value_before_first_user_edit_.reset();
}

void TextControlElement::DispatchFormControlChangeEvent() {
  const bool has_changed = value_before_first_user_edit_ &&
                           *value_before_first_user_edit_ != Value();
  ClearValueBeforeFirstUserEdit();
  if (has_changed) {
    DispatchChangeEvent();
  }
}

uint32_t TextControlElement::LengthToReplace() const {
  if (!IsFocused()) {
    return 0;
  }
  GetDocument().UpdateStyleAndLayout();
  return SelectionEnd() - SelectionStart();
}

SelectionInDomTree TextControlElement::Selection() const {
  if (!GetLayoutObject() || !IsTextControl() || !InnerEditorElement()) {
    return SelectionInDomTree();
  }
  const Element& inner_editor = *InnerEditorElement();
  return SelectionInDomTree{
      PositionForIndex(inner_editor, cached_selection_start_),
      PositionForIndex(inner_editor, cached_selection_end_)};
}

bool TextControlElement::LastChangeWasUserEdit() const {
  return IsTextControl() && last_change_was_user_edit_;
}

void TextControlElement::CopyUserEditStateFrom(
    const TextControlElement& source) {
  last_change_was_user_edit_ = source.last_change_was_user_edit_;
  CopyInteractedStateFrom(source);
}

void TextControlElement::SetNeedsLayoutForAttribute() {
  if (LayoutObject* const box = GetLayoutObject()) {
    box->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    RunStyleChangeCallbacks();
  }
}

void TextControlElement::AttributeChanged(const QualifiedName& name,
                                          const std::u16string* old_value,
                                          const std::u16string* new_value) {
  HTMLFormControlElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri && name.local_name == u"placeholder") {
    UpdatePlaceholderText();
    UpdatePlaceholderVisibility();
  }
}

bool TextControlElement::PlaceholderShouldBeVisible() const {
  return SupportsPlaceholder() && FindAttribute(u"placeholder") &&
         IsInnerEditorValueEmpty();
}

Element* TextControlElement::PlaceholderElement() const {
  const ShadowRoot* const root = UserAgentShadowRoot();
  if (!root || !SupportsPlaceholder()) {
    return nullptr;
  }
  return root->GetElementById(kIdPlaceholder);
}

Element& TextControlElement::EnsurePlaceholderElement(Node& next) {
  if (Element* const placeholder = PlaceholderElement()) {
    return *placeholder;
  }
  HTMLDivElement* const placeholder = HTMLDivElement::Create(GetDocument());
  placeholder->SetShadowPseudoId(kPseudoInputPlaceholder);
  placeholder->SetInlineStyleProperties(is_placeholder_visible_
                                            ? u"display: block !important"
                                            : u"display: none !important");
  placeholder->SetAttributeWithoutValidation(u"id", kIdPlaceholder);
  next.ParentNode()->ParserInsertBefore(placeholder, next);
  return *placeholder;
}

void TextControlElement::UpdatePlaceholderVisibility() {
  const bool was_visible = is_placeholder_visible_;
  Element* placeholder = PlaceholderElement();
  if (!placeholder && InnerEditorElement()) {
    placeholder = UpdatePlaceholderText();
  }
  is_placeholder_visible_ = PlaceholderShouldBeVisible();
  if (was_visible == is_placeholder_visible_) {
    // The element has the visibility since it was made or since the last
    // change.
    return;
  }
  if (placeholder) {
    placeholder->SetInlineStyleProperties(is_placeholder_visible_
                                              ? u"display: block !important"
                                              : u"display: none !important");
  }
  PseudoStateChanged(CssPseudoType::kPlaceholderShown);
}

TextOverflowData TextControlElement::ValueForTextOverflow() const {
  if (GetDocument().FocusedElement() == this) {
    return TextOverflowData(TextOverflowData::Type::kClip);
  }
  return LastComputedStyle()->TextOverflow();
}

bool TextControlElement::IsDisabledOrReadOnly() const {
  return IsDisabledFormControl() || IsReadOnly();
}

void TextControlElement::SetSelectionStart(uint32_t start) {
  SetSelectionRangeForBinding(start, std::max(start, SelectionEnd()),
                              SelectionDirection());
}

void TextControlElement::SetSelectionEnd(uint32_t end) {
  SetSelectionRangeForBinding(std::min(end, SelectionStart()), end,
                              SelectionDirection());
}

void TextControlElement::SetSelectionDirection(
    const std::u16string& direction) {
  SetSelectionRangeForBinding(SelectionStart(), SelectionEnd(), direction);
}

void TextControlElement::Select() {
  SetSelectionRangeForBinding(0, std::numeric_limits<uint32_t>::max());
  // Not SelectionBehaviorOnFocus::kRestore, which would scroll to show the
  // selection.
  Focus(FocusParams(SelectionBehaviorOnFocus::kNone, FocusType::kScript));
  RestoreCachedSelection();
}

void TextControlElement::SetRangeText(
    const std::u16string& replacement,
    bindings::ExceptionState& exception_state) {
  SetRangeText(replacement, SelectionStart(), SelectionEnd(), u"preserve",
               exception_state);
}

void TextControlElement::SetRangeText(
    const std::u16string& replacement,
    uint32_t start,
    uint32_t end,
    const std::u16string& selection_mode,
    bindings::ExceptionState& exception_state) {
  if (start > end) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat({"The provided start value (", base::NumberToString(start),
                      ") is larger than the provided end value (",
                      base::NumberToString(end), ")."}));
    return;
  }

  const std::u16string original_text = InnerEditorValue();
  const uint32_t text_length = static_cast<uint32_t>(original_text.length());
  const uint32_t replacement_length =
      static_cast<uint32_t>(replacement.length());
  uint32_t new_selection_start = SelectionStart();
  uint32_t new_selection_end = SelectionEnd();

  start = std::min(start, text_length);
  end = std::min(end, text_length);

  std::u16string text = original_text.substr(0, start);
  text += replacement;
  text += original_text.substr(end);

  // Suppress SetValue()'s automatic full-value diff within this scope to avoid
  // emitting a duplicate OpaqueRange update; then commit the precise
  // programmatic edit.
  {
    ScopedSkipValueAutoDiff skip_value_auto_diff(*this);
    SetValue(text, TextControlSetValueSelection::kDoNotSet);
    CommitProgrammaticOpaqueRangeEdit(original_text, start, end);
  }

  if (selection_mode == u"select") {
    new_selection_start = start;
    new_selection_end = start + replacement_length;
  } else if (selection_mode == u"start") {
    new_selection_start = new_selection_end = start;
  } else if (selection_mode == u"end") {
    new_selection_start = new_selection_end = start + replacement_length;
  } else {
    DCHECK(selection_mode == u"preserve");
    const int64_t delta = static_cast<int64_t>(replacement_length) -
                          (static_cast<int64_t>(end) - start);

    if (new_selection_start > end) {
      new_selection_start = static_cast<uint32_t>(new_selection_start + delta);
    } else if (new_selection_start > start) {
      new_selection_start = start;
    }

    if (new_selection_end > end) {
      new_selection_end = static_cast<uint32_t>(new_selection_end + delta);
    } else if (new_selection_end > start) {
      new_selection_end = start + replacement_length;
    }
  }

  SetSelectionRangeForBinding(new_selection_start, new_selection_end);
}

void TextControlElement::SetSelectionRangeForBinding(
    uint32_t start,
    uint32_t end,
    const std::optional<std::u16string>& direction_string) {
  TextFieldSelectionDirection direction = kSelectionHasNoDirection;
  if (direction_string == u"forward") {
    direction = kSelectionHasForwardDirection;
  } else if (direction_string == u"backward") {
    direction = kSelectionHasBackwardDirection;
  }
  if (SetSelectionRange(start, end, direction)) {
    ScheduleSelectEvent();
  }
}

// static
Position TextControlElement::PositionForIndex(const Element& inner_editor,
                                              uint32_t index) {
  const Node* node = inner_editor.FirstChild();
  if (index == 0) {
    return node && node->IsTextNode() ? Position(*node, 0)
                                      : Position(inner_editor, 0);
  }
  uint32_t remaining_characters_to_move_forward = index;
  const Node* last_br_or_text = &inner_editor;
  for (; node; node = node->NextSibling()) {
    last_br_or_text = node;
    if (const Text* const text = AsText(node)) {
      if (remaining_characters_to_move_forward < text->Length()) {
        return Position(*text, remaining_characters_to_move_forward);
      }
      remaining_characters_to_move_forward -= text->Length();
      continue;
    }
    DCHECK(IsBreak(node));
    if (remaining_characters_to_move_forward == 0) {
      return Position::BeforeNode(*node);
    }
    --remaining_characters_to_move_forward;
  }
  return Position::LastPositionInOrAfterNode(*last_br_or_text);
}

// static
uint32_t TextControlElement::IndexForPosition(const Element* inner_editor,
                                              const Position& position) {
  if (!inner_editor || position.IsNull() ||
      !inner_editor->Contains(position.AnchorNode())) {
    return 0;
  }
  if (Position::BeforeNode(*inner_editor) == position) {
    return 0;
  }

  uint32_t index = 0;
  const Node* const container = position.ComputeContainerNode();
  const Node* start_node = position.ComputeNodeBeforePosition();
  if (!start_node) {
    start_node = container;
  }
  if (start_node == inner_editor && position.IsAfterAnchor()) {
    start_node = inner_editor->LastChild();
  }
  for (const Node* node = start_node; node;
       node = NodeTraversal::Previous(*node, inner_editor)) {
    if (const Text* const text = AsText(node)) {
      const uint32_t length = text->Length();
      index += node == container
                   ? std::min(length, position.ComputeOffsetInContainerNode())
                   : length;
    } else if (IsBreak(node) && node != inner_editor->LastChild()) {
      // The last is the placeholder break, which no value has.
      ++index;
    }
  }
  return index;
}

// static
void TextControlElement::AppendTextOrBr(std::u16string_view value,
                                        Node& container) {
  Document& document = container.GetDocument();
  while (!value.empty()) {
    const size_t i = value.find(u'\n');
    AppendText(value.substr(0, i), container);
    if (i == std::u16string_view::npos) {
      break;
    }
    container.ParserAppendChild(HTMLBRElement::Create(document));
    value.remove_prefix(i + 1);
  }
}

HTMLBRElement* TextControlElement::CreatePlaceholderBreakElement() const {
  HTMLBRElement* const element = HTMLBRElement::Create(GetDocument());
  element->SetAttributeWithoutValidation(u"id", kIdPlaceholderBreak);
  return element;
}

std::pair<Text*, std::optional<uint32_t>>
TextControlElement::ResolveValueOffset(uint32_t target) const {
  if (!inner_editor_) {
    return {nullptr, std::nullopt};
  }

  uint32_t offset = 0;
  Text* last_text = nullptr;
  for (Node* child = inner_editor_->FirstChild(); child;
       child = child->NextSibling()) {
    if (Text* const text = AsText(child)) {
      if (target < offset) {
        // Only breaks came so far. Blink's offset wraps around here, and its
        // users take what is past the end of the text for that end.
        return {text, std::nullopt};
      }
      const uint32_t node_end = offset + text->Length();
      if (target <= node_end) {
        return {text, target - offset};
      }
      last_text = text;
      offset = node_end;
    } else if (IsBreak(child) && !IsPlaceholderBreakElement(child)) {
      if (last_text && target <= offset) {
        return {last_text, last_text->Length()};
      }
      // A hard line break serializes to a single "\n" code unit in the value
      // string, so it advances the offset by one.
      ++offset;
    }
  }
  if (last_text) {
    return {last_text, last_text->Length()};
  }
  return {nullptr, std::nullopt};
}

std::u16string TextControlElement::ValueWithHardLineBreaks() const {
  const LayoutBlockFlow* const layout_object =
      inner_editor_
          ? DynamicTo<LayoutBlockFlow>(inner_editor_->GetLayoutObject())
          : nullptr;
  if (!layout_object) {
    return Value();
  }

  std::u16string result;
  bool has_valid_ifcs = false;
  // Each line of the value is in an anonymous block of its own.
  for (LayoutObject* child = layout_object->FirstChild(); child;
       child = child->NextSibling()) {
    LayoutBlockFlow* const anonymous = To<LayoutBlockFlow>(child);
    InlineCursor cursor(*anonymous);
    if (!cursor) {
      continue;
    }
    const OffsetMapping* const mapping =
        InlineNode::GetOffsetMapping(anonymous);
    if (!mapping) {
      continue;
    }
    has_valid_ifcs = true;
    std::optional<OffsetMapping::DOMPosition> break_position =
        GetNextSoftBreak(*mapping, cursor);
    const Node* node =
        anonymous->FirstChild() ? anonymous->FirstChild()->GetNode() : nullptr;
    for (; node && node->GetLayoutObject() &&
           node->GetLayoutObject()->Parent() == anonymous;
         node = node->NextSibling()) {
      AppendWrappedNode(*node, *mapping, cursor, break_position, result);
    }
  }
  return has_valid_ifcs ? result : Value();
}

// static
bool TextControlElement::IsPlaceholderBreakElement(const Node* node) {
  if (!IsBreak(node)) {
    return false;
  }
  const std::u16string* const id =
      static_cast<const Element*>(node)->FindAttribute(u"id");
  return id && *id == kIdPlaceholderBreak;
}

void TextControlElement::AdjustPlaceholderBreakElement() {
  // Under a `white-space-collapse` that collapses breaks Blink adds none, but
  // no newline is left there for one to follow (StyleAdjuster::
  // AdjustStyleForEditing()).
  Element& inner_editor = *InnerEditorElement();
  Node* last_child = inner_editor.LastChild();

  // Remove the last empty text.  It prevents from adding the placeholder
  // break though it produces no height.
  while (const Text* const text = AsText(last_child)) {
    if (!text->Data().empty()) {
      break;
    }
    Node& empty_text = *last_child;
    last_child = last_child->PreviousSibling();
    inner_editor.ParserRemoveChild(empty_text);
  }

  if (IsBreak(last_child)) {
    if (!IsPlaceholderBreakElement(last_child)) {
      inner_editor.ParserAppendChild(CreatePlaceholderBreakElement());
    } else if (IsPlaceholderBreakElement(last_child->PreviousSibling())) {
      // Some editing commands removes the placeholder break, and this removal
      // operation is recorded to UndoStack. If an undo is executed, the
      // placeholder break is added back even if another placeholder break
      // exists.
      inner_editor.ParserRemoveChild(*last_child);
    }
    return;
  }
  if (!last_child && HasHTMLTagName(u"textarea")) {
    // We need a placeholder break for an empty value in order to provide one
    // line-height and a baseline even if this element is not editable.
    HTMLBRElement* const placeholder_break = CreatePlaceholderBreakElement();
    placeholder_break->SetAttributeWithoutValidation(u"aria-hidden", u"true");
    inner_editor.ParserAppendChild(placeholder_break);
    return;
  }
  const Text* const last_text = AsText(last_child);
  if (last_text && (last_text->Data().ends_with('\n') ||
                    last_text->Data().ends_with('\r'))) {
    inner_editor.ParserAppendChild(CreatePlaceholderBreakElement());
  }
}

void TextControlElement::SetInnerEditorValue(const std::u16string& value) {
  if (!IsTextControl()) {
    return;
  }
  TextControlInnerEditorElement& inner_editor = *EnsureInnerEditorElement();
  if (inner_editor.HasChildren() &&
      value == TextControlElement::InnerEditorValue()) {
    return;
  }
  inner_editor.RemoveChildren();
  if (HasHTMLTagName(u"input")) {
    AppendText(value, inner_editor);
  } else {
    // For <textarea>, \n is replaced with <br>.
    AppendTextOrBr(value, inner_editor);
  }

  // Add a placeholder <br> so that we can put the caret at the next line of
  // the last newline.
  AdjustPlaceholderBreakElement();
}

std::u16string TextControlElement::InnerEditorValue() const {
  std::u16string value;
  if (!inner_editor_ || !IsTextControl()) {
    return value;
  }
  value.reserve(TextControlElement::InnerEditorValueLength());
  for (const Node* child = inner_editor_->FirstChild(); child;
       child = child->NextSibling()) {
    if (const Text* const text = AsText(child)) {
      value += text->Data();
    } else if (!IsPlaceholderBreakElement(child)) {
      DCHECK(IsBreak(child));
      value.push_back('\n');
    }
  }
  return value;
}

uint32_t TextControlElement::InnerEditorValueLength() const {
  if (!inner_editor_ || !IsTextControl()) {
    return 0;
  }
  uint32_t length = 0;
  for (const Node* child = inner_editor_->FirstChild(); child;
       child = child->NextSibling()) {
    if (const Text* const text = AsText(child)) {
      length += text->Length();
    } else if (!IsPlaceholderBreakElement(child)) {
      ++length;
    }
  }
  return length;
}

bool TextControlElement::ShouldApplySelectionCache() const {
  const Document& document = GetDocument();
  return document.FocusedElement() != this ||
         document.ShouldUpdateSelectionAfterLayout();
}

bool TextControlElement::SetSelectionRange(
    uint32_t start,
    uint32_t end,
    TextFieldSelectionDirection direction) {
  if (!IsTextControl()) {
    return false;
  }
  const uint32_t editor_value_length = InnerEditorValueLength();
  end = std::min(end, editor_value_length);
  start = std::min(start, end);
  if (direction == kSelectionHasNoDirection &&
      ShouldConsiderSelectionAsDirectional(GetDocument())) {
    direction = kSelectionHasForwardDirection;
  }
  const bool did_change = CacheSelection(start, end, direction);

  // Blink makes the inner editor for any selection, and a Page, where no one
  // could tell, for one that goes into the frame's.
  if (ShouldApplySelectionCache() || !IsConnected() ||
      !GetDocument().GetFrame() || !EnsureInnerEditorElement()) {
    if (did_change) {
      ScheduleSelectionchangeEventOnThisOrDocument();
    }
    return did_change;
  }

  const Element& inner_editor = *InnerEditorElement();
  const Position start_position = PositionForIndex(inner_editor, start);
  const Position end_position =
      start == end ? start_position : PositionForIndex(inner_editor, end);
  DCHECK_EQ(start, IndexForPosition(&inner_editor, start_position));
  DCHECK_EQ(end, IndexForPosition(&inner_editor, end_position));

  SelectionInDomTree selection;
  const bool is_backward = direction == kSelectionHasBackwardDirection;
  selection.anchor = is_backward ? end_position : start_position;
  selection.focus = is_backward ? start_position : end_position;
  FrameSelection& frame_selection = GetDocument().EnsureFrameSelection();
  const bool is_unchanged =
      frame_selection.GetSelectionInDomTree() == selection;
  frame_selection.SetSelection(selection, SelectionFocus::kDoNotSet);
  if (is_unchanged) {
    frame_selection.MaybeNotifyEventHandlerForSelectionChange();
  }
  return did_change;
}

TextControlElement::ComputedSelection TextControlElement::ComputeSelection()
    const {
  DCHECK(IsTextControl());
  const FrameSelection* const frame_selection =
      GetDocument().ExistingFrameSelection();
  if (!frame_selection || !frame_selection->IsAvailable()) {
    return ComputedSelection();
  }
  const SelectionInDomTree selection = frame_selection->GetSelectionInDomTree();
  ComputedSelection computed;
  computed.start =
      IndexForPosition(InnerEditorElement(), selection.ComputeStartPosition());
  computed.end = selection.IsRange()
                     ? IndexForPosition(InnerEditorElement(),
                                        selection.ComputeEndPosition())
                     : computed.start;
  if (frame_selection->IsDirectional()) {
    computed.direction = selection.IsAnchorFirst()
                             ? kSelectionHasForwardDirection
                             : kSelectionHasBackwardDirection;
  }
  return computed;
}

void TextControlElement::SelectionChanged(bool user_triggered) {
  if (!GetLayoutObject() || !IsTextControl()) {
    return;
  }

  // The cached selection is authoritative when ShouldApplySelectionCache() is
  // true, so only refresh it from the live DOM selection otherwise.
  if (!ShouldApplySelectionCache()) {
    const ComputedSelection computed = ComputeSelection();
    CacheSelection(computed.start, computed.end, computed.direction);
  }

  if (!user_triggered) {
    return;
  }
  const FrameSelection* const frame_selection =
      GetDocument().ExistingFrameSelection();
  if (!frame_selection || !frame_selection->GetSelectionInDomTree().IsRange()) {
    return;
  }
  DispatchEvent(CreateBubble(u"select"));
}

bool TextControlElement::CacheSelection(uint32_t start,
                                        uint32_t end,
                                        TextFieldSelectionDirection direction) {
  DCHECK_LE(start, end);
  const bool did_change = cached_selection_start_ != start ||
                          cached_selection_end_ != end ||
                          cached_selection_direction_ != direction;
  cached_selection_start_ = start;
  cached_selection_end_ = end;
  cached_selection_direction_ = direction;
  return did_change;
}

uint32_t TextControlElement::SelectionStart() const {
  if (!IsTextControl()) {
    return 0;
  }
  return ShouldApplySelectionCache() ? cached_selection_start_
                                     : ComputeSelection().start;
}

uint32_t TextControlElement::SelectionEnd() const {
  if (!IsTextControl()) {
    return 0;
  }
  return ShouldApplySelectionCache() ? cached_selection_end_
                                     : ComputeSelection().end;
}

namespace {

DirectionForFormDataScope* g_direction_for_form_data_scope = nullptr;

}  // namespace

DirectionForFormDataScope::DirectionForFormDataScope()
    : previous_(g_direction_for_form_data_scope) {
  g_direction_for_form_data_scope = this;
}

DirectionForFormDataScope::~DirectionForFormDataScope() {
  g_direction_for_form_data_scope = previous_;
}

// static
DirectionForFormDataScope* DirectionForFormDataScope::Current() {
  return g_direction_for_form_data_scope;
}

bool DirectionForFormDataScope::IsRightToLeft(const Element& element) {
  const auto [found, inserted] = directions_.try_emplace(&element, false);
  if (inserted) {
    found->second = pseudo_class_state::IsRightToLeft(element);
  }
  return found->second;
}

std::u16string TextControlElement::DirectionForFormData() const {
  for (const Element* element = this; element;
       element = element->ParentElement()) {
    if (!element->IsHTMLElement()) {
      continue;
    }
    const std::u16string* const dir = element->FindAttribute(u"dir");
    if (!dir) {
      if (HasHTMLTagName(u"input") &&
          static_cast<const HTMLInputElement*>(this)->Type() == u"tel") {
        break;
      }
      continue;
    }
    if (base::EqualsCaseInsensitiveASCII(*dir, u"rtl") ||
        base::EqualsCaseInsensitiveASCII(*dir, u"ltr")) {
      return *dir;
    }
    if (base::EqualsCaseInsensitiveASCII(*dir, u"auto")) {
      DirectionForFormDataScope* const scope =
          DirectionForFormDataScope::Current();
      const bool rtl = scope ? scope->IsRightToLeft(*element)
                             : pseudo_class_state::IsRightToLeft(*element);
      return rtl ? u"rtl" : u"ltr";
    }
  }
  return u"ltr";
}

std::u16string TextControlElement::SelectionDirection() const {
  // Ensured by HTMLInputElement::SelectionDirectionForBinding().
  DCHECK(IsTextControl());
  return DirectionString(ShouldApplySelectionCache()
                             ? cached_selection_direction_
                             : ComputeSelection().direction);
}

int32_t TextControlElement::MaxLength() const {
  return TextControlMaxLength(*this);
}

int32_t TextControlElement::MinLength() const {
  return TextControlMinLength(*this);
}

void TextControlElement::SetMaxLength(
    int32_t new_value,
    bindings::ExceptionState& exception_state) {
  SetTextControlMaxLength(*this, new_value, exception_state);
}

void TextControlElement::SetMinLength(
    int32_t new_value,
    bindings::ExceptionState& exception_state) {
  SetTextControlMinLength(*this, new_value, exception_state);
}

void TextControlElement::RestoreCachedSelection() {
  if (SetSelectionRange(cached_selection_start_, cached_selection_end_,
                        cached_selection_direction_)) {
    ScheduleSelectEvent();
  }
}

void TextControlElement::ScheduleSelectEvent() {
  // Document::EnqueueAnimationFrameEvent(): a document of no window runs no
  // animation frames.
  if (Window* const window = GetDocument().DefaultView()) {
    window->EnqueueAnimationFrameEvent(*this, *CreateBubble(u"select"));
  }
}

void TextControlElement::ScheduleSelectionchangeEventOnThisOrDocument() {
  // DispatchSelectionchangeEventPerElement is stable.
  if (!IsInShadowTree()) {
    ScheduleSelectionchangeEvent();
  } else {
    GetDocument().ScheduleSelectionchangeEvent();
  }
}

void TextControlElement::ScheduleSelectionchangeEvent() {
  // CoalesceSelectionchangeEvent is stable.
  if (has_scheduled_selectionchange_event_) {
    return;
  }
  has_scheduled_selectionchange_event_ = true;
  selectionchange_posted_ = PostSelectionchangeEvent();
}

bool TextControlElement::PostSelectionchangeEvent() {
  // EnqueueEvent(): a task of the element's execution context, which resets
  // the flag as the event fires (ResetEventQueueStatus()).
  WindowTasks* const tasks = GetDocument().GetTasks();
  if (!tasks) {
    return false;
  }
  const uint64_t task = ++selectionchange_task_;
  tasks->PostTask(
      TaskType::kMiscPlatformAPI,
      base::BindOnce(
          [](const cppgc::Persistent<TextControlElement>& element,
             const cppgc::Persistent<Event>& event, uint64_t task) {
            if (!element->has_scheduled_selectionchange_event_ ||
                task <= element->selectionchange_fired_through_) {
              return;
            }
            // DispatchEnqueuedEvent(): a target whose document has lost its
            // window cancels the event and leaves the flag set, so no posting
            // of it fires.
            if (!element->GetDocument().GetTasks()) {
              element->selectionchange_fired_through_ =
                  element->selectionchange_task_;
              element->selectionchange_posted_ = false;
              return;
            }
            element->selectionchange_fired_through_ =
                element->selectionchange_task_;
            element->has_scheduled_selectionchange_event_ = false;
            element->DispatchEvent(event.Get());
          },
          cppgc::Persistent<TextControlElement>(this),
          cppgc::Persistent<Event>(CreateBubble(u"selectionchange")), task));
  return true;
}

void TextControlElement::DidMoveToNewDocument(Document& old_document) {
  HTMLFormControlElement::DidMoveToNewDocument(old_document);
  if (has_scheduled_selectionchange_event_ && selectionchange_posted_) {
    PostSelectionchangeEvent();
  }
}

void TextControlElement::DisconnectAllOpaqueRanges() {
  while (!opaque_ranges_.empty()) {
    opaque_ranges_.back()->Disconnect();
  }
}

void TextControlElement::RemovedFrom(Node& insertion_point) {
  if (insertion_point.IsConnected()) {
    DisconnectAllOpaqueRanges();
  }
  HTMLFormControlElement::RemovedFrom(insertion_point);
}

void TextControlElement::RegisterOpaqueRange(OpaqueRange* range) {
  opaque_ranges_.push_back(range);
}

void TextControlElement::UnregisterOpaqueRange(OpaqueRange* range) {
  // DisconnectAllOpaqueRanges() takes them from the back.
  if (!opaque_ranges_.empty() && opaque_ranges_.back() == range) {
    opaque_ranges_.pop_back();
    return;
  }
  bool found = false;
  opaque_ranges_.EraseIf([range, &found](OpaqueRange* item) {
    if (found || item != range) {
      return false;
    }
    found = true;
    return true;
  });
}

OpaqueRange* TextControlElement::CreateValueRange(
    uint32_t start_offset,
    uint32_t end_offset,
    bindings::ExceptionState& exception_state) {
  // Value().length(), which for a type with the selection API is the inner
  // editor's.
  const uint32_t length = InnerEditorValueLength();
  if (start_offset > length || end_offset > length) {
    exception_state.ThrowDOMException(
        "IndexSizeError", "Start or end offset exceeds value length.");
    return nullptr;
  }

  // Auto-collapse backwards ranges to match Range behavior.
  if (start_offset > end_offset) {
    end_offset = start_offset;
  }

  return OpaqueRange::Create(GetDocument(), this, start_offset, end_offset);
}

void TextControlElement::NotifyOpaqueRangesOfTextChange(
    uint32_t change_offset,
    uint32_t deleted_count,
    uint32_t inserted_count,
    uint32_t value_length) const {
  if (opaque_ranges_.empty()) {
    return;
  }
  for (OpaqueRange* const range : opaque_ranges_.ToVector()) {
    range->UpdateOffsetsForTextChange(change_offset, deleted_count,
                                      inserted_count, value_length);
  }
}

void TextControlElement::ApplyOpaqueRangeUpdate(const std::u16string& old_value,
                                                uint32_t sel_start,
                                                uint32_t sel_end) {
  const std::u16string new_value = InnerEditorValue();
  if (old_value == new_value) {
    return;
  }

  const uint32_t old_length = static_cast<uint32_t>(old_value.length());
  const uint32_t new_length = static_cast<uint32_t>(new_value.length());

  // Clamp selection to valid range.
  uint32_t selection_start = std::min(sel_start, old_length);
  uint32_t selection_end = std::min(sel_end, old_length);
  if (selection_start > selection_end) {
    std::swap(selection_start, selection_end);
  }

  // Longest common prefix that can't advance past the original selection start.
  uint32_t prefix = 0;
  while (prefix < old_length && prefix < new_length &&
         old_value[prefix] == new_value[prefix]) {
    ++prefix;
  }
  prefix = std::min(prefix, selection_start);

  // Longest common suffix that avoids overlapping the prefix and doesn't extend
  // beyond the original selection end.
  const uint32_t max_old_suffix = old_length - prefix;
  const uint32_t max_new_suffix = new_length - prefix;
  // Maximum suffix length bounded by the original selection end.
  const uint32_t maximum_suffix_length = old_length - selection_end;
  const uint32_t suffix_limit =
      std::min(max_old_suffix, std::min(max_new_suffix, maximum_suffix_length));

  uint32_t suffix = 0;
  while (suffix < suffix_limit && old_value[old_length - 1 - suffix] ==
                                      new_value[new_length - 1 - suffix]) {
    ++suffix;
  }

  // Compute net change as a delete + insert at the prefix.
  const uint32_t deleted_count = old_length - prefix - suffix;
  const uint32_t inserted_count = new_length - prefix - suffix;
  if (deleted_count || inserted_count) {
    // The value is the inner editor's.
    NotifyOpaqueRangesOfTextChange(prefix, deleted_count, inserted_count,
                                   new_length);
  }
}

void TextControlElement::CommitProgrammaticOpaqueRangeEdit(
    const std::u16string& old_value,
    uint32_t old_sel_start,
    uint32_t old_sel_end) {
  // OpaqueRange is stable.
  if (opaque_ranges_.empty()) {
    return;
  }
  ApplyOpaqueRangeUpdate(old_value, old_sel_start, old_sel_end);
}

void TextControlElement::CaptureOpaqueRangePreEdit() {
  if (opaque_ranges_.empty()) {
    return;
  }
  std::u16string old_value = InnerEditorValue();
  const uint32_t old_length = static_cast<uint32_t>(old_value.length());
  pending_user_edit_ = {std::move(old_value),
                        std::min(SelectionStart(), old_length),
                        std::min(SelectionEnd(), old_length)};
}

void TextControlElement::CommitOpaqueRangeEdit() {
  const std::optional<PendingUserEditSnapshot> edit =
      std::exchange(pending_user_edit_, std::nullopt);
  if (!edit || opaque_ranges_.empty()) {
    return;
  }
  // After observable value mutation and before 'input' listeners, compute and
  // apply a selection-bounded single replace using the pre-edit baseline.
  ApplyOpaqueRangeUpdate(edit->old_value, edit->selection_start,
                         edit->selection_end);
}

bool TextControlElement::ReadOnlyPreventsConstraintValidation() const {
  return true;
}

TextControlElement* AsTextControl(Element& element) {
  return element.HasHTMLTagName(u"input") || element.HasHTMLTagName(u"textarea")
             ? static_cast<TextControlElement*>(&element)
             : nullptr;
}

TextControlElement* EnclosingTextControl(const Node* node) {
  if (!node || !node->IsInUserAgentShadowRoot()) {
    return nullptr;
  }
  TextControlElement* const control = AsTextControl(*node->OwnerShadowHost());
  return control && control->IsTextControl() ? control : nullptr;
}

TextControlElement* EnclosingTextControl(const Position& position) {
  return EnclosingTextControl(position.ComputeContainerNode());
}

TextControlElement* EnclosingTextControl(const PositionInFlatTree& position) {
  Node* const container = position.ComputeContainerNode();
  if (container && container->IsElementNode()) {
    // For example, #inner-editor@beforeAnchor reaches here.
    TextControlElement* const control =
        AsTextControl(static_cast<Element&>(*container));
    if (control && control->IsTextControl()) {
      return control;
    }
  }
  return EnclosingTextControl(container);
}

}  // namespace mitto
