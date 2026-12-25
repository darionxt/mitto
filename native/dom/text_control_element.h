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
// The selection is always the one that Blink keeps for a control while it
// has no focus, which its ShouldApplySelectionCache() then reads, as there is
// no inner editor, whose selection would be the frame's while the control has
// the focus (a Known Gap): what Blink reads from one is the control's value. A
// document of a frame takes a selection of no direction as forward, as Chrome
// on Windows does (EditingBehavior::ShouldConsiderSelectionAsDirectional()).
//
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.h
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.cc

#ifndef MITTO_DOM_TEXT_CONTROL_ELEMENT_H_
#define MITTO_DOM_TEXT_CONTROL_ELEMENT_H_

#include <stdint.h>

#include <map>
#include <optional>
#include <string>

#include "base/auto_reset.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_form_control_element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class OpaqueRange;

namespace bindings {
class ExceptionState;
}  // namespace bindings

enum TextFieldSelectionDirection {
  kSelectionHasNoDirection,
  kSelectionHasForwardDirection,
  kSelectionHasBackwardDirection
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

  virtual std::u16string Value() const = 0;
  // Sets the value as a script's setting of the value does, which fires no
  // event, and the selection as `selection` says.
  virtual void SetValue(const std::u16string& value,
                        TextControlSetValueSelection selection) = 0;
  // What Blink's inner editor would hold: the value, as the control shows it,
  // and its length, which needs no copy of it.
  virtual std::u16string InnerEditorValue() const = 0;
  virtual uint32_t InnerEditorValueLength() const = 0;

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

  // Sets the selection that Blink's RestoreCachedSelection() sets again,
  // which schedules a select event if it changed.
  void RestoreCachedSelection();
  // A select event, which fires in the next animation frame.
  void ScheduleSelectEvent();

 private:
  bool CacheSelection(uint32_t start,
                      uint32_t end,
                      TextFieldSelectionDirection direction);
  // A selectionchange event at the control, or at its document for one in a
  // shadow tree, in a task.
  void ScheduleSelectionchangeEventOnThisOrDocument();
  void ScheduleSelectionchangeEvent();
  // Posts the selectionchange event that has been scheduled to the tasks of
  // the control's document, if it has any, and whether it did.
  bool PostSelectionchangeEvent();
  void NotifyOpaqueRangesOfTextChange(uint32_t change_offset,
                                      uint32_t deleted_count,
                                      uint32_t inserted_count,
                                      uint32_t value_length) const;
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

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_CONTROL_ELEMENT_H_
