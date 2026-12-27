// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The DOM's OpaqueRange, as Blink's: two offsets in the value of a textarea or
// a text field, which createValueRange() makes, and which follow the edits of
// the value until disconnect() or the control's removal from a document.
// range_geometry.cc has its rects.
//
// Upstream: third_party/blink/renderer/core/dom/opaque_range.h
// Upstream: third_party/blink/renderer/core/dom/opaque_range.cc

#ifndef MITTO_DOM_OPAQUE_RANGE_H_
#define MITTO_DOM_OPAQUE_RANGE_H_

#include <stdint.h>

#include "mitto/dom/abstract_range.h"
#include "mitto/dom/editing_forward.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DOMRect;
class DOMRectList;
class Document;
class TextControlElement;

class OpaqueRange final : public AbstractRange {
 public:
  static OpaqueRange* Create(Document& document,
                             TextControlElement* element,
                             uint32_t start_offset,
                             uint32_t end_offset);

  OpaqueRange(Document& document,
              TextControlElement* element,
              uint32_t start_offset,
              uint32_t end_offset);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // AbstractRange implementation:
  // Offsets are UTF-16 code unit indices into the element's text content.
  uint32_t StartOffset() const override;
  uint32_t EndOffset() const override;
  bool Collapsed() const override;

  // Update after a text replacement at `change_offset`: removes
  // `deleted_count` code units and adds `inserted_count`.
  // `start_offset_in_value_` and `end_offset_in_value_` are adjusted to reflect
  // the edit and clamped to the element's current value, `value_length` code
  // units long, which Blink reads from the element for each range.
  void UpdateOffsetsForTextChange(uint32_t change_offset,
                                  uint32_t deleted_count,
                                  uint32_t inserted_count,
                                  uint32_t value_length);

  // Detaches this range from its element, stopping live offset updates.
  // After calling disconnect(), startOffset/endOffset return 0.
  void Disconnect();

  // The rects of what the range holds of the control's text, after the
  // document's style and layout are up to date: none for a collapsed one.
  DOMRectList* GetClientRects() const;
  DOMRect* GetBoundingClientRect() const;

  // The range in the text of the control's inner editor, whose style and layout
  // it brings up to date, or a null one while the control has no box.
  EphemeralRange GetRangeForValue() const;
  // The same in a document whose layout is up to date. A start before a newline
  // that the value starts with is at the end of the first text, as in Chrome,
  // or at the end of the range if that comes first.
  EphemeralRange GetRangeForValueInLayout() const;

  // Returns the associated text control element, or nullptr if disconnected.
  TextControlElement* GetElement() const { return element_.Get(); }
  Document& OwnerDocument() const { return *owner_document_; }

 private:
  // Whether both ends are the same in the text, for `range`, the one in it,
  // which is not null. A start before the first text is never the same as an
  // end in it, whatever place it has.
  bool IsCollapsedInText(const EphemeralRange& range) const;

  cppgc::Member<Document> owner_document_;

  // The observed text-control element.
  cppgc::Member<TextControlElement> element_;

  // UTF-16 code unit offsets into the element's text content; updated live on
  // text edits.
  uint32_t start_offset_in_value_ = 0;
  uint32_t end_offset_in_value_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_OPAQUE_RANGE_H_
