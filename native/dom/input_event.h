// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Input Events specification's InputEvent, which says what an edit is
// about to do or did.
//
// Its target ranges are live while it is dispatched, so that listeners which
// change the document see them where they are now, and getTargetRanges() gives
// copies that no longer move.
//
// Upstream: third_party/blink/renderer/core/events/input_event.h
// Upstream: third_party/blink/renderer/core/events/input_event.cc

#ifndef MITTO_DOM_INPUT_EVENT_H_
#define MITTO_DOM_INPUT_EVENT_H_

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/ui_event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class DataTransfer;
class Range;
class StaticRange;

class InputEvent final : public UIEvent {
 public:
  // Blink's InputType, whose name the member of the interface has here:
  // https://w3c.github.io/input-events/#h-interface-inputevent-attributes
  enum class Kind {
    kNone,
    // Insertion.
    kInsertText,
    kInsertLineBreak,
    kInsertParagraph,
    kInsertOrderedList,
    kInsertUnorderedList,
    kInsertHorizontalRule,
    kInsertFromPaste,
    kInsertFromDrop,
    kInsertFromYank,
    kInsertTranspose,
    kInsertReplacementText,
    kInsertCompositionText,
    kInsertLink,
    // Deletion.
    kDeleteWordBackward,
    kDeleteWordForward,
    kDeleteSoftLineBackward,
    kDeleteSoftLineForward,
    kDeleteHardLineBackward,
    kDeleteHardLineForward,
    kDeleteContentBackward,
    kDeleteContentForward,
    kDeleteByCut,
    kDeleteByDrag,
    // History.
    kHistoryUndo,
    kHistoryRedo,
    // Formatting.
    kFormatBold,
    kFormatItalic,
    kFormatUnderline,
    kFormatStrikeThrough,
    kFormatSuperscript,
    kFormatSubscript,
    kFormatJustifyCenter,
    kFormatJustifyFull,
    kFormatJustifyRight,
    kFormatJustifyLeft,
    kFormatIndent,
    kFormatOutdent,
    kFormatRemove,
    kFormatSetBlockTextDirection,
  };

  // Null, with what toRange() threw in `exception_state`, for a target range
  // that is not one of its document.
  static InputEvent* Create(const std::u16string& type,
                            const bindings::InputEventInit& init,
                            bindings::ExceptionState& exception_state);
  // The beforeinput event of an edit, which a listener may cancel, and which
  // tells of `target_range` unless it is null.
  static InputEvent* CreateBeforeInput(
      Kind kind,
      const std::optional<std::u16string>& data,
      Range* target_range);
  // The same with what a user pastes, or null.
  static InputEvent* CreateBeforeInput(Kind kind,
                                       mitto::DataTransfer* data_transfer,
                                       Range* target_range);
  // The input event that tells of an edit, by its text or by what was pasted,
  // where `data_transfer` is not null.
  static InputEvent* CreateInput(Kind kind,
                                 const std::optional<std::u16string>& data,
                                 mitto::DataTransfer* data_transfer = nullptr);

  InputEvent(const std::u16string& type,
             const bindings::InputEventInit& init,
             bindings::ExceptionState& exception_state);
  InputEvent(const std::u16string& type,
             const bindings::UIEventInit& init,
             Kind kind,
             const std::optional<std::u16string>& data,
             mitto::DataTransfer* data_transfer,
             Range* target_range);
  ~InputEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::optional<std::u16string>& Data() const { return data_; }
  bool IsComposing() const { return is_composing_; }
  std::u16string InputType() const;
  mitto::DataTransfer* DataTransfer() const;
  // Returns a copy of target ranges during event dispatch, and returns an empty
  // vector after dispatch.
  std::vector<StaticRange*> GetTargetRanges();

  // Event:
  bool IsInputEvent() const override;
  DispatchEventResult DispatchEvent(EventDispatcher& dispatcher) override;

 private:
  Kind kind_;
  std::optional<std::u16string> data_;
  cppgc::Member<mitto::DataTransfer> data_transfer_;
  bool is_composing_;
  HeapVector<Range> ranges_;
  // What GetTargetRanges() gave last, which the bindings make wrappers of once
  // it returns, as that can run the collector.
  HeapVector<StaticRange> given_ranges_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INPUT_EVENT_H_
