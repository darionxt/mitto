// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Makes the fragment items of the lines of an inline formatting context, line
// by line as the block adds them, and keeps the items of each line until then.
// Blink's also copies the lines of the last layout that it can reuse, and the
// items of SVG text, which come later.
//
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_items_builder.h
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_items_builder.cc

#ifndef MITTO_LAYOUT_INLINE_FRAGMENT_ITEMS_BUILDER_H_
#define MITTO_LAYOUT_INLINE_FRAGMENT_ITEMS_BUILDER_H_

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/logical_line_container.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FragmentItems;
class LogicalLineItems;
class PhysicalBoxFragment;
class PhysicalFragment;
class PhysicalLineBoxFragment;
struct LogicalLineItem;

// This class builds |FragmentItems|.
//
// Once |FragmentItems| is built, it is immutable.
class FragmentItemsBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit FragmentItemsBuilder(WritingDirectionMode writing_direction);
  FragmentItemsBuilder(const InlineNode& node,
                       WritingDirectionMode writing_direction,
                       bool is_block_fragmented);
  FragmentItemsBuilder(const FragmentItemsBuilder&) = delete;
  FragmentItemsBuilder& operator=(const FragmentItemsBuilder&) = delete;
  ~FragmentItemsBuilder();

  WritingDirectionMode GetWritingDirection() const {
    return writing_direction_;
  }
  WritingMode GetWritingMode() const {
    return writing_direction_.GetWritingMode();
  }
  TextDirection Direction() const { return writing_direction_.Direction(); }

  uint32_t Size() const { return static_cast<uint32_t>(items_.size()); }

  // The text of the block that the items are of.
  const std::u16string& TextContent(bool first_line) const {
    if (first_line && first_line_text_content_) [[unlikely]] {
      return *first_line_text_content_;
    }
    return text_content_;
  }

  // Acquire |LogicalLineContainer| to build a line.
  //
  // |ReleaseCurrentLogicalLineContainer| should be called when it is done.
  LogicalLineContainer* AcquireLogicalLineContainer();
  void ReleaseCurrentLogicalLineContainer();

  // Returns the items of a line that was associated but not added yet.
  const LogicalLineItems& GetLogicalLineItems(
      const PhysicalLineBoxFragment&) const;
  void AssociateLogicalLineContainer(LogicalLineContainer* line_container,
                                     const PhysicalFragment& line_fragment);

  // Add a line at once. The children of the line may have been added already.
  void AddLine(const PhysicalLineBoxFragment& line,
               const LogicalOffset& offset);

  // Add a list marker to the current line.
  void AddListMarker(const PhysicalBoxFragment& marker_fragment,
                     const LogicalOffset& offset);

  struct ItemWithOffset {
    CPPGC_DISALLOW_NEW();

   public:
    ItemWithOffset();
    template <class... Args>
    explicit ItemWithOffset(const LogicalOffset& offset, Args&&... args)
        : item(std::forward<Args>(args)...), offset(offset) {}
    ItemWithOffset(const ItemWithOffset&);
    ItemWithOffset(ItemWithOffset&&);
    ItemWithOffset& operator=(const ItemWithOffset&);
    ItemWithOffset& operator=(ItemWithOffset&&);
    ~ItemWithOffset();

    const FragmentItem& operator*() const { return item; }
    const FragmentItem* operator->() const { return &item; }

    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(item); }

    FragmentItem item;
    LogicalOffset offset;
  };

  using ItemWithOffsetList = HeapValueVector<ItemWithOffset>;

  // Moves all the |FragmentItem|s by |offset| in the block-direction.
  void MoveChildrenInDirection(LayoutUnit offset, bool is_block_direction);

  // Returns items with the logical offsets, before they are converted to the
  // physical coordinate system of the container.
  const ItemWithOffsetList& Items() const {
    DCHECK(is_converted_to_physical_);
    return items_;
  }

  // Convert internal logical offsets to physical. Items are kept with logical
  // offset until outer box size is determined.
  void ConvertToPhysical(const PhysicalSize& outer_size);

  // Converts the |FragmentItem| vector to the physical coordinate space and
  // returns the result, for the box fragment to hold. The items of a <text> go
  // where its attributes put them, which gives its box another size in `size`.
  const FragmentItems* ToFragmentItems(PhysicalSize& size);

 private:
  void MoveCurrentLogicalLineItemsToMap();

  void AddItems(base::span<LogicalLineItem> child_span);

  // A line that was laid out and associated with its items, but not added to
  // the block yet.
  struct LineContainerEntry {
    CPPGC_DISALLOW_NEW();

   public:
    void Trace(cppgc::Visitor* visitor) const {
      visitor->Trace(fragment);
      visitor->Trace(container);
    }

    cppgc::Member<const PhysicalFragment> fragment;
    cppgc::Member<LogicalLineContainer> container;
  };

  ItemWithOffsetList items_;
  std::u16string text_content_;
  std::optional<std::u16string> first_line_text_content_;

  // Keeps the items of a line until the block adds the line. There is rarely
  // more than one at a time, so Blink's map is a list here.
  raw_ptr<LogicalLineContainer> current_line_container_ = nullptr;
  raw_ptr<const PhysicalFragment> current_line_fragment_ = nullptr;
  HeapValueVector<LineContainerEntry> line_container_map_;
  const raw_ptr<LogicalLineContainer> line_container_pool_;

  // Null for the items of no block of its own.
  InlineNode node_;

  WritingDirectionMode writing_direction_;

  bool is_converted_to_physical_ = false;
  bool is_line_items_pool_acquired_ = false;

  friend class FragmentItems;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_FRAGMENT_ITEMS_BUILDER_H_
