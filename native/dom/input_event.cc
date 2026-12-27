// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/input_event.h"

#include <string_view>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_input_event.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/node.h"
#include "mitto/dom/range.h"
#include "mitto/dom/static_range.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

struct KindName {
  InputEvent::Kind kind;
  std::u16string_view name;
};

constexpr KindName kKindNames[] = {
    {InputEvent::Kind::kNone, u""},
    {InputEvent::Kind::kInsertText, u"insertText"},
    {InputEvent::Kind::kInsertLineBreak, u"insertLineBreak"},
    {InputEvent::Kind::kInsertParagraph, u"insertParagraph"},
    {InputEvent::Kind::kInsertOrderedList, u"insertOrderedList"},
    {InputEvent::Kind::kInsertUnorderedList, u"insertUnorderedList"},
    {InputEvent::Kind::kInsertHorizontalRule, u"insertHorizontalRule"},
    {InputEvent::Kind::kInsertFromPaste, u"insertFromPaste"},
    {InputEvent::Kind::kInsertFromDrop, u"insertFromDrop"},
    {InputEvent::Kind::kInsertFromYank, u"insertFromYank"},
    {InputEvent::Kind::kInsertTranspose, u"insertTranspose"},
    {InputEvent::Kind::kInsertReplacementText, u"insertReplacementText"},
    {InputEvent::Kind::kInsertCompositionText, u"insertCompositionText"},
    {InputEvent::Kind::kInsertLink, u"insertLink"},
    {InputEvent::Kind::kDeleteWordBackward, u"deleteWordBackward"},
    {InputEvent::Kind::kDeleteWordForward, u"deleteWordForward"},
    {InputEvent::Kind::kDeleteSoftLineBackward, u"deleteSoftLineBackward"},
    {InputEvent::Kind::kDeleteSoftLineForward, u"deleteSoftLineForward"},
    {InputEvent::Kind::kDeleteHardLineBackward, u"deleteHardLineBackward"},
    {InputEvent::Kind::kDeleteHardLineForward, u"deleteHardLineForward"},
    {InputEvent::Kind::kDeleteContentBackward, u"deleteContentBackward"},
    {InputEvent::Kind::kDeleteContentForward, u"deleteContentForward"},
    {InputEvent::Kind::kDeleteByCut, u"deleteByCut"},
    {InputEvent::Kind::kDeleteByDrag, u"deleteByDrag"},
    {InputEvent::Kind::kHistoryUndo, u"historyUndo"},
    {InputEvent::Kind::kHistoryRedo, u"historyRedo"},
    {InputEvent::Kind::kFormatBold, u"formatBold"},
    {InputEvent::Kind::kFormatItalic, u"formatItalic"},
    {InputEvent::Kind::kFormatUnderline, u"formatUnderline"},
    {InputEvent::Kind::kFormatStrikeThrough, u"formatStrikeThrough"},
    {InputEvent::Kind::kFormatSuperscript, u"formatSuperscript"},
    {InputEvent::Kind::kFormatSubscript, u"formatSubscript"},
    {InputEvent::Kind::kFormatJustifyCenter, u"formatJustifyCenter"},
    {InputEvent::Kind::kFormatJustifyFull, u"formatJustifyFull"},
    {InputEvent::Kind::kFormatJustifyRight, u"formatJustifyRight"},
    {InputEvent::Kind::kFormatJustifyLeft, u"formatJustifyLeft"},
    {InputEvent::Kind::kFormatIndent, u"formatIndent"},
    {InputEvent::Kind::kFormatOutdent, u"formatOutdent"},
    {InputEvent::Kind::kFormatRemove, u"formatRemove"},
    {InputEvent::Kind::kFormatSetBlockTextDirection,
     u"formatSetBlockTextDirection"},
};

// ConvertStringToInputType(): kNone for a name that is not in the table, so
// that inputType reads as an empty string.
InputEvent::Kind KindOfName(std::u16string_view name) {
  for (const KindName& entry : kKindNames) {
    if (name == entry.name) {
      return entry.kind;
    }
  }
  return InputEvent::Kind::kNone;
}

bindings::UIEventInit BeforeInputInit(InputEvent::Kind kind) {
  bindings::UIEventInit init;
  init.bubbles = true;
  // InputTypeIsCancelable().
  init.cancelable = kind != InputEvent::Kind::kInsertCompositionText;
  init.composed = true;
  return init;
}

}  // namespace

// static
InputEvent* InputEvent::Create(const std::u16string& type,
                               const bindings::InputEventInit& init,
                               bindings::ExceptionState& exception_state) {
  InputEvent* const event =
      bindings::MakeGarbageCollected<InputEvent>(type, init, exception_state);
  return exception_state.HadException() ? nullptr : event;
}

// static
InputEvent* InputEvent::CreateBeforeInput(
    Kind kind,
    const std::optional<std::u16string>& data,
    Range* target_range) {
  return bindings::MakeGarbageCollected<InputEvent>(
      u"beforeinput", BeforeInputInit(kind), kind, data,
      /*data_transfer=*/nullptr, target_range);
}

// static
InputEvent* InputEvent::CreateBeforeInput(Kind kind,
                                          mitto::DataTransfer* data_transfer,
                                          Range* target_range) {
  return bindings::MakeGarbageCollected<InputEvent>(
      u"beforeinput", BeforeInputInit(kind), kind, std::nullopt, data_transfer,
      target_range);
}

// static
InputEvent* InputEvent::CreateInput(Kind kind,
                                    const std::optional<std::u16string>& data,
                                    mitto::DataTransfer* data_transfer) {
  bindings::UIEventInit init;
  init.bubbles = true;
  init.composed = true;
  return bindings::MakeGarbageCollected<InputEvent>(
      u"input", init, kind, data_transfer ? std::nullopt : data, data_transfer,
      /*target_range=*/nullptr);
}

InputEvent::InputEvent(const std::u16string& type,
                       const bindings::InputEventInit& init,
                       bindings::ExceptionState& exception_state)
    : UIEvent(type, init),
      kind_(KindOfName(init.input_type)),
      data_(init.data.value_or(std::nullopt)),
      data_transfer_(init.data_transfer.value_or(nullptr)),
      is_composing_(init.is_composing) {
  for (const StaticRange* const range : init.target_ranges) {
    Range* const live = range->ToRange(exception_state);
    if (!live) {
      return;
    }
    ranges_.push_back(live);
  }
}

InputEvent::InputEvent(const std::u16string& type,
                       const bindings::UIEventInit& init,
                       Kind kind,
                       const std::optional<std::u16string>& data,
                       mitto::DataTransfer* data_transfer,
                       Range* target_range)
    : UIEvent(type, init),
      kind_(kind),
      data_(data),
      data_transfer_(data_transfer),
      is_composing_(false) {
  if (target_range) {
    ranges_.push_back(target_range);
  }
}

InputEvent::~InputEvent() = default;

const bindings::WrapperTypeInfo* InputEvent::GetWrapperTypeInfo() const {
  return &bindings::V8InputEvent::kWrapperTypeInfo;
}

void InputEvent::Trace(cppgc::Visitor* visitor) const {
  UIEvent::Trace(visitor);
  visitor->Trace(data_transfer_);
  ranges_.Trace(visitor);
  given_ranges_.Trace(visitor);
}

std::u16string InputEvent::InputType() const {
  for (const KindName& entry : kKindNames) {
    if (kind_ == entry.kind) {
      return std::u16string(entry.name);
    }
  }
  return std::u16string();
}

mitto::DataTransfer* InputEvent::DataTransfer() const {
  return data_transfer_.Get();
}

std::vector<StaticRange*> InputEvent::GetTargetRanges() {
  const bool retarget =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(bindings::RuntimeFeature::kGetTargetRangesRetargeting);
  given_ranges_.clear();
  for (size_t i = 0; i < ranges_.size(); ++i) {
    const Range& range = *ranges_[i];
    Node* const start_container = range.StartContainer();
    Node* const end_container = range.EndContainer();
    // A listener outside a shadow tree learns nothing of a range in it.
    if (retarget && (Retarget(start_container) != start_container ||
                     Retarget(end_container) != end_container)) {
      continue;
    }
    given_ranges_.push_back(bindings::MakeGarbageCollected<StaticRange>(
        start_container, range.StartOffset(), end_container,
        range.EndOffset()));
  }
  return given_ranges_.ToStdVector();
}

bool InputEvent::IsInputEvent() const {
  return true;
}

DispatchEventResult InputEvent::DispatchEvent(EventDispatcher& dispatcher) {
  const DispatchEventResult result = dispatcher.Dispatch();
  // It's weird to hold and clear live `Range` objects internally, and only
  // expose `StaticRange` through getTargetRanges(). However there is no
  // better solutions due to the following issues:
  //   1. We don't want to expose live `Range` objects for the author to hold as
  //      it will slow down all DOM operations. So we just expose `StaticRange`.
  //   2. Event handlers in chain might modify DOM, which means we have to keep
  //      a copy of live `Range` internally and return snapshots.
  //   3. We don't want authors to hold live `Range` indefinitely by holding
  //      `InputEvent`, so we clear them after dispatch.
  ranges_.clear();
  // Nor do the snapshots of the last call keep their nodes.
  given_ranges_.clear();
  return result;
}

}  // namespace mitto
