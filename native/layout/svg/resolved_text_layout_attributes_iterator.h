// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/resolved_text_layout_attributes_iterator.h

#ifndef MITTO_LAYOUT_SVG_RESOLVED_TEXT_LAYOUT_ATTRIBUTES_ITERATOR_H_
#define MITTO_LAYOUT_SVG_RESOLVED_TEXT_LAYOUT_ATTRIBUTES_ITERATOR_H_

#include <stddef.h>
#include <stdint.h>

#include "base/memory/raw_ref.h"
#include "mitto/layout/svg/svg_character_data.h"

namespace mitto {

// Gives the data of any character from a list that leaves out those with none.
//
// For example, if the list has data of the characters 0, 10 and 42:
//
// AdvanceTo(0) returns the first.
// AdvanceTo(1 - 9) returns the default SvgCharacterData, which has no data.
// AdvanceTo(10) returns the second.
// AdvanceTo(11 - 41) returns the default SvgCharacterData.
// AdvanceTo(42) returns the third.
// AdvanceTo(43 or greater) returns the default SvgCharacterData.
class ResolvedTextLayoutAttributesIterator final {
 public:
  // The list outlives the iterator.
  explicit ResolvedTextLayoutAttributesIterator(
      const SvgCharacterDataList& resolved)
      : resolved_(resolved) {}
  ResolvedTextLayoutAttributesIterator(
      const ResolvedTextLayoutAttributesIterator&) = delete;
  ResolvedTextLayoutAttributesIterator& operator=(
      const ResolvedTextLayoutAttributesIterator&) = delete;

  // The indexes come in their order.
  const SvgCharacterData& AdvanceTo(uint32_t addressable_index) {
    while (index_ < resolved_->size() &&
           (*resolved_)[index_].first < addressable_index) {
      ++index_;
    }
    return index_ < resolved_->size() &&
                   (*resolved_)[index_].first == addressable_index
               ? (*resolved_)[index_].second
               : default_data_;
  }

 private:
  const SvgCharacterData default_data_;
  const raw_ref<const SvgCharacterDataList> resolved_;
  size_t index_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_RESOLVED_TEXT_LAYOUT_ATTRIBUTES_ITERATOR_H_
