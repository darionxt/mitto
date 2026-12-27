// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2009, 2010, 2011 Google Inc. All rights reserved.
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
// The base of a textarea and an input, as Blink's TextControlElement: the
// selection of a text control, setRangeText() and select(), the select and
// selectionchange events that a change of the selection fires, maxLength and
// minLength, and the OpaqueRanges of its value, which follow its edits.
//
// The text is in the inner editor, an element of the user agent's shadow tree
// of the control: Text nodes, and in a textarea a br for each newline. While
// the control has the focus its selection is the frame's, in the inner editor,
// and otherwise the one that the control keeps. A document of a frame takes a
// selection of no direction as forward, as Chrome on Windows does
// (EditingBehavior::ShouldConsiderSelectionAsDirectional()).
//
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.h
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.cc

#ifndef MITTO_DOM_TEXT_CONTROL_ELEMENT_H_
#define MITTO_DOM_TEXT_CONTROL_ELEMENT_H_

#include <stdint.h>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/auto_reset.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLBRElement;
class InputDeviceCapabilities;
class OpaqueRange;
class TextControlInnerEditorElement;
class TextOverflowData;

namespace bindings {
class ExceptionState;
}  // namespace bindings

enum TextFieldSelectionDirection {
  kSelectionHasNoDirection,
  kSelectionHasForwardDirection,
  kSelectionHasBackwardDirection
};

// Which events a new value fires. A script's fires none, and one that a user
// steps to fires them for the control: the change event of a text field that
// has the focus waits until it loses it, and an input event fires instead.
enum class TextFieldEventBehavior {
  kDispatchNoEvent,
  kDispatchChangeEvent,
  kDispatchInputAndChangeEvent,
};

enum class TextControlSetValueSelection {
  kSetSelectionToEnd,
  kSetSelectionToStart,
  kClamp,
  kDoNotSet,
};

// While it lasts, DirectionForFormData() keeps the directionality of each
// element with dir=auto that it looks at, as Blink keeps an element's
// directionality, so that an entry list finds that of a shared ancestor once
// rather than for each control under it. A form constructing its entry list
// makes one.
class DirectionForFormDataScope final {
 public:
  DirectionForFormDataScope();
  DirectionForFormDataScope(const DirectionForFormDataScope&) = delete;
  DirectionForFormDataScope& operator=(const DirectionForFormDataScope&) =
      delete;
  ~DirectionForFormDataScope();

  // The innermost, or null.
  static DirectionForFormDataScope* Current();

  // Whether `element` is right-to-left, found once while the scope lasts.
  bool IsRightToLeft(const Element& element);

 private:
  // A scope lives on the stack, inside the one before it.
  RAW_PTR_EXCLUSION DirectionForFormDataScope* const previous_;
  // The elements are looked up by identity alone, while the entry list,
  // which runs no script, holds them in their tree.
  std::map<const Element*, bool> directions_;
};

class TextControlElement : public HTMLFormControlElement {
 public:
  ~TextControlElement() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // Whether the control has a text value of its own, whose selection it
  // keeps: a textarea, and an input of a text field type, number among them.
  virtual bool IsTextControl() const = 0;

  // The members of the interfaces: the selection, which a binding of an input
  // of a type without the selection API does not reach.
  uint32_t SelectionStart() const;
  uint32_t SelectionEnd() const;
  std::u16string SelectionDirection() const;

  // The entry of its dirname attribute, as Blink's DirectionForFormData()
  // finds it: the dir attribute of it or its nearest HTML ancestor with an
  // ltr or rtl one, as written, or the directionality of one with auto, or
  // "ltr"; a telephone input looks no further than itself.
  std::u16string DirectionForFormData() const;
  void SetSelectionStart(uint32_t start);
  void SetSelectionEnd(uint32_t end);
  void SetSelectionDirection(const std::u16string& direction);
  void Select();
  void SetRangeText(const std::u16string& replacement,
                    bindings::ExceptionState& exception_state);
  void SetRangeText(const std::u16string& replacement,
                    uint32_t start,
                    uint32_t end,
                    const std::u16string& selection_mode,
                    bindings::ExceptionState& exception_state);
  void SetSelectionRangeForBinding(
      uint32_t start,
      uint32_t end,
      const std::optional<std::u16string>& direction = std::nullopt);
  // createValueRange(): an OpaqueRange of the value, which follows its edits.
  OpaqueRange* CreateValueRange(uint32_t start_offset,
                                uint32_t end_offset,
                                bindings::ExceptionState& exception_state);

  int32_t MaxLength() const;
  void SetMaxLength(int32_t new_value,
                    bindings::ExceptionState& exception_state);
  int32_t MinLength() const;
  void SetMinLength(int32_t new_value,
                    bindings::ExceptionState& exception_state);

  // Blink's SetSelectionRange(): the selection, clamped to the value, which
  // schedules a selectionchange event if it changed, and whether it did. It
  // does nothing for a control that is no text control.
  bool SetSelectionRange(
      uint32_t start,
      uint32_t end,
      TextFieldSelectionDirection direction = kSelectionHasNoDirection);

  // The element of the control's user agent shadow tree that holds its text,
  // or null for one that has none (yet): an input makes its tree for its
  // boxes (HTMLInputElement::EnsureShadowSubtree()), and a textarea with
  // itself.
  TextControlInnerEditorElement* InnerEditorElement() const {
    return inner_editor_.Get();
  }
  // Makes the tree where the control has a text and no tree yet.
  TextControlInnerEditorElement* EnsureInnerEditorElement();
  // The element of the tree that shows the placeholder, or null.
  Element* PlaceholderElement() const;
  // Whether the placeholder shows, as `:placeholder-shown` says too.
  bool PlaceholderShouldBeVisible() const;
  virtual bool SupportsPlaceholder() const = 0;
  // The text-overflow of the control, whose style is up to date, or clip while
  // it has the focus, so that no ellipsis is in the way of the caret.
  TextOverflowData ValueForTextOverflow() const;
  // Whether its text can't be edited now.
  bool IsDisabledOrReadOnly() const;

  // The offset in the value of a position in `inner_editor`, 0 for one
  // elsewhere, and the position of an offset.
  static uint32_t IndexForPosition(const Element* inner_editor,
                                   const Position& position);
  static Position PositionForIndex(const Element& inner_editor, uint32_t index);
  // The Text node of the inner editor that an offset in the value is in, or at
  // the end of, and the offset in it, or null for no text. An offset before a
  // newline that the value starts with has the first Text node and no offset.
  std::pair<Text*, std::optional<uint32_t>> ResolveValueOffset(
      uint32_t target) const;
  // The value with a newline also where the layout, which must be up to date,
  // breaks a line of its text, or as it is while the control has no box.
  std::u16string ValueWithHardLineBreaks() const;
  // Appends `value` to a textarea's inner editor, or to what goes into one, as
  // Text nodes and a br for each newline.
  static void AppendTextOrBr(std::u16string_view value, Node& container);
  // A line break after the text that lets the caret go to the line after a last
  // newline, and that no value has.
  HTMLBRElement* CreatePlaceholderBreakElement() const;
  static bool IsPlaceholderBreakElement(const Node* node);
  // Has the inner editor end with such a line break where its text needs one.
  void AdjustPlaceholderBreakElement();

  // The selection that the control keeps, as one in its inner editor, or none
  // where that is not there.
  SelectionInDomTree Selection() const;

  // The frame's selection, in this control, changed. `user_triggered` says
  // that a user did it, who then also selects.
  void SelectionChanged(bool user_triggered);
  // Fires `selectionchange` at the control in a task, once for all changes
  // until then.
  void ScheduleSelectionchangeEvent();

  virtual std::u16string Value() const = 0;
  // Sets the value as a script's setting of the value does, which fires no
  // event, and the selection as `selection` says.
  virtual void SetValue(const std::u16string& value,
                        TextControlSetValueSelection selection) = 0;
  // What the inner editor holds: the value as the control shows it, or what a
  // user has typed instead, and its length, which needs no copy of it. An
  // input without one says what its inner editor would hold.
  virtual std::u16string InnerEditorValue() const;
  virtual uint32_t InnerEditorValueLength() const;

  // The value before the user's first edit since the last change event, if
  // there was one. SetValueBeforeFirstUserEditIfNotSet() keeps the value for
  // it, and CheckIfValueWasReverted() drops it if `value` is that again.
  void SetValueBeforeFirstUserEditIfNotSet();
  void CheckIfValueWasReverted(const std::u16string& value);
  void ClearValueBeforeFirstUserEdit();
  // Fires a change event if the user's edits since the last one have changed
  // the value.
  void DispatchFormControlChangeEvent();
  // How much of its text an insertion replaces: what is selected in a control
  // that has the focus.
  uint32_t LengthToReplace() const;
  // Whether the user, not a script, made the last change of the value, which
  // `tooLong` and `tooShort` take.
  bool LastChangeWasUserEdit() const;
  void SetLastChangeWasNotUserEdit() { last_change_was_user_edit_ = false; }

  // The OpaqueRanges of the control's value.
  void RegisterOpaqueRange(OpaqueRange* range);
  void UnregisterOpaqueRange(OpaqueRange* range);
  void DisconnectAllOpaqueRanges();
  // A programmatic edit of the value from `old_value`, within the selection
  // from `old_selection_start` to `old_selection_end`, which moves the ranges
  // by what changed.
  void CommitProgrammaticOpaqueRangeEdit(const std::u16string& old_value,
                                         uint32_t old_selection_start,
                                         uint32_t old_selection_end);
  // While set, the next setting of the value moves no range, as
  // setRangeText() moves them by its own edit.
  bool ShouldSkipNextSetValueAutoDiff() const {
    return skip_next_set_value_auto_diff_;
  }

  // Element: a command has changed the inner editor. The value follows it, and
  // the selection that the control keeps.
  void NotifyEditableContentChanged() final;
  // A control that loses the focus fires the change event of the edits.
  void SetFocused(bool now_focused, FocusType focus_type) override;
  // Node: beforeinput takes what the OpaqueRanges need of the value.
  void DefaultEventHandler(Event& event) override;
  // Element: the placeholder's visibility is up to date for the listeners.
  void DispatchFocusEvent(
      Element* old_focused_element,
      FocusType type,
      InputDeviceCapabilities* source_capabilities) override;
  void DispatchBlurEvent(Element* new_focused_element,
                         FocusType type,
                         InputDeviceCapabilities* source_capabilities) override;
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

  // Node:
  void RemovedFrom(Node& insertion_point) override;
  // A selectionchange that waits in a window's tasks goes to the tasks of the
  // new document too, since the old window may stop its tasks before it
  // fires, and Chrome still fires it at a control that a removed frame's
  // document had. The posting that runs first fires it, so one that the old
  // tasks still run keeps its place. One that went to no tasks, as from a
  // document whose window has gone, stays unposted, as in Chrome, whose flag
  // stays set then.
  void DidMoveToNewDocument(Document& old_document) override;

 protected:
  TextControlElement(Document& document, const std::u16string& local_name);

  // ListedElement: the readonly attribute bars an input and a textarea from
  // constraint validation.
  bool ReadOnlyPreventsConstraintValidation() const final;

  // Makes the inner editor, which the caller puts into the tree.
  TextControlInnerEditorElement& CreateInnerEditorElement();
  // For a new type of an input, whose tree has gone.
  void DropInnerEditorElement() { inner_editor_ = nullptr; }
  // Makes the control's tree unless it is there.
  virtual void CreateInnerEditorElementIfNecessary() = 0;
  // Has the inner editor, which is made if need be, hold `value`.
  void SetInnerEditorValue(const std::u16string& value);
  // Has its box laid out again, after an attribute that gives it another size
  // and no other style.
  void SetNeedsLayoutForAttribute();
  // Whether the control has no text to show in place of the placeholder.
  virtual bool IsInnerEditorValueEmpty() const = 0;

  // Has the tree show the text of the placeholder attribute, or no such
  // element without the attribute. A control without a tree does nothing.
  virtual Element* UpdatePlaceholderText() = 0;
  // The element that shows it, before `next`, which is made and put there
  // unless it is there.
  Element& EnsurePlaceholderElement(Node& next);
  // Shows or hides that element by the value.
  void UpdatePlaceholderVisibility();

  // The value follows the inner editor, which a command has changed.
  virtual void SubtreeHasChanged() = 0;
  // CloneNonAttributePropertiesFrom(): what a copy of `source` keeps of it.
  void CopyUserEditStateFrom(const TextControlElement& source);
  // Moves the OpaqueRanges by the user's edit since beforeinput.
  void CommitOpaqueRangeEdit();

  // Sets the selection that Blink's RestoreCachedSelection() sets again,
  // which schedules a select event if it changed.
  void RestoreCachedSelection();
  // A select event, which fires in the next animation frame.
  void ScheduleSelectEvent();

 private:
  struct ComputedSelection {
    uint32_t start = 0;
    uint32_t end = 0;
    TextFieldSelectionDirection direction = kSelectionHasNoDirection;
  };

  // The selection of the frame, which is in the inner editor.
  ComputedSelection ComputeSelection() const;
  // Whether the selection is the one that the control keeps, not the
  // frame's: the control has no focus, or a new tree that the frame's
  // selection is not in yet.
  bool ShouldApplySelectionCache() const;
  bool CacheSelection(uint32_t start,
                      uint32_t end,
                      TextFieldSelectionDirection direction);
  // A selectionchange event at the control, or at its document for one in a
  // shadow tree, in a task.
  void ScheduleSelectionchangeEventOnThisOrDocument();
  // Posts the selectionchange event that has been scheduled to the tasks of
  // the control's document, if it has any, and whether it did.
  bool PostSelectionchangeEvent();
  void NotifyOpaqueRangesOfTextChange(uint32_t change_offset,
                                      uint32_t deleted_count,
                                      uint32_t inserted_count,
                                      uint32_t value_length) const;
  void CaptureOpaqueRangePreEdit();
  void ApplyOpaqueRangeUpdate(const std::u16string& old_value,
                              uint32_t selection_start,
                              uint32_t selection_end);

  // RAII helper that temporarily skips SetValue()'s automatic OpaqueRange
  // full-value diff for this scope. The flag is restored on destruction.
  class ScopedSkipValueAutoDiff final {
   public:
    explicit ScopedSkipValueAutoDiff(TextControlElement& element);
    ScopedSkipValueAutoDiff(const ScopedSkipValueAutoDiff&) = delete;
    ScopedSkipValueAutoDiff& operator=(const ScopedSkipValueAutoDiff&) = delete;
    ~ScopedSkipValueAutoDiff();

   private:
    base::AutoReset<bool> auto_reset_;
  };

  // The value before a user's edit, and the selection in it.
  struct PendingUserEditSnapshot {
    std::u16string old_value;
    uint32_t selection_start;
    uint32_t selection_end;
  };

  cppgc::Member<TextControlInnerEditorElement> inner_editor_;
  std::optional<std::u16string> value_before_first_user_edit_;
  bool last_change_was_user_edit_ = false;
  std::optional<PendingUserEditSnapshot> pending_user_edit_;
  // Whether its placeholder shows, as of UpdatePlaceholderVisibility().
  bool is_placeholder_visible_ = false;
  uint32_t cached_selection_start_ = 0;
  uint32_t cached_selection_end_ = 0;
  TextFieldSelectionDirection cached_selection_direction_;
  // Skip SetValue's automatic OpaqueRange full-value diff on the next
  // call. Used by setRangeText(), which issues its own precise, range-scoped
  // update. Cleared immediately after that SetValue() call.
  bool skip_next_set_value_auto_diff_ = false;
  // Indicate whether there is one scheduled selectionchange event.
  bool has_scheduled_selectionchange_event_ = false;
  // The postings of it, counted, and the last of them when one last fired,
  // which those up to it then leave alone.
  uint64_t selectionchange_task_ = 0;
  uint64_t selectionchange_fired_through_ = 0;
  // Whether the one that waits went to a window's tasks.
  bool selectionchange_posted_ = false;
  HeapVector<OpaqueRange> opaque_ranges_;
};

// `element` where it is an input or a textarea, whatever its type, or null.
TextControlElement* AsTextControl(Element& element);
// The text control that has `node`, or what the position is in, in its user
// agent shadow tree, or null. In the flat tree a position in the control itself
// is in it too.
TextControlElement* EnclosingTextControl(const Node* node);
TextControlElement* EnclosingTextControl(const Position& position);
TextControlElement* EnclosingTextControl(const PositionInFlatTree& position);

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_CONTROL_ELEMENT_H_
