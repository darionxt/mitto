// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The items of the lines of an inline formatting context that one fragment of
// its block holds, and the text they are of. Blink keeps them in the memory of
// the box fragment; here the fragment points to them. The reuse of lines from
// the last layout, culled inline boxes, and what happens to the items of a
// moved or destroyed object, which need a cursor over the items, come later.
//
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_items.h
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_items.cc

#ifndef MITTO_LAYOUT_INLINE_FRAGMENT_ITEMS_H_
#define MITTO_LAYOUT_INLINE_FRAGMENT_ITEMS_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/inline/fragment_item.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FragmentItemsBuilder;
class LayoutBox;
class LayoutObject;

class FragmentItems final : public cppgc::GarbageCollected<FragmentItems> {
 public:
  explicit FragmentItems(FragmentItemsBuilder* builder);
  // For content that repeats.
  FragmentItems(const FragmentItems&);
  FragmentItems& operator=(const FragmentItems&) = delete;
  ~FragmentItems();

  uint32_t Size() const { return static_cast<uint32_t>(items_.size()); }

  using Span = base::span<const FragmentItem>;
  Span Items() const { return items_.AsSpan(); }
  bool Equals(const Span& span) const {
    return Items().data() == span.data() && Size() == span.size();
  }
  bool IsSubSpan(const Span& span) const;

  const FragmentItem& operator[](uint32_t index) const { return items_[index]; }
  const FragmentItem& front() const {
    CHECK_GE(items_.size(), 1u);
    return items_[0];
  }

  const std::u16string& NormalText() const { return text_content_; }
  const std::optional<std::u16string>& FirstLineText() const {
    return first_line_text_content_;
  }
  const std::u16string& Text(bool first_line) const {
    if (first_line && first_line_text_content_) [[unlikely]] {
      return *first_line_text_content_;
    }
    return text_content_;
  }

  // The number of items of the earlier fragments of the same block, and the
  // index after the last item of this one, counted over all of them.
  uint32_t SizeOfEarlierFragments() const { return size_of_earlier_fragments_; }
  uint32_t EndItemIndex() const { return size_of_earlier_fragments_ + Size(); }
  bool HasItemIndex(uint32_t index) const {
    return index >= SizeOfEarlierFragments() && index < EndItemIndex();
  }

  // Associate |FragmentItem|s with |LayoutObject|s and finalize the items
  // (set which ones are the first / last for the LayoutObject).
  static void FinalizeAfterLayout(const LayoutBox& container);

  // Disassociate |FragmentItem|s with |LayoutObject|s. And more.
  static void ClearAssociatedFragments(LayoutObject* container);

  void Trace(cppgc::Visitor* visitor) const;

 private:
  std::u16string text_content_;
  std::optional<std::u16string> first_line_text_content_;

  // Total size of |FragmentItem| in this and previous fragments of the
  // container.
  mutable uint32_t size_of_earlier_fragments_ = 0;

  HeapValueVector<FragmentItem> items_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_FRAGMENT_ITEMS_H_
