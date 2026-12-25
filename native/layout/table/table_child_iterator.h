// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Goes through the captions and sections of a table in the order that layout
// places them in.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_child_iterator.h
// Upstream: third_party/blink/renderer/core/layout/table/table_child_iterator.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_CHILD_ITERATOR_H_
#define MITTO_LAYOUT_TABLE_TABLE_CHILD_ITERATOR_H_

#include <stddef.h>

#include <optional>

#include "base/check.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class BlockBreakToken;

// A utility class for table layout which given the first child and a break
// token will iterate through unfinished children.
//
// NextChild() is used to iterate through the children. This will be done in
// child layout order (i.e. in this order: top captions, table header, table
// bodies, table footer, bottom captions). If there are child break tokens,
// though, their nodes will be processed first, in break token order.
class TableChildIterator {
  CPPGC_STACK_ALLOCATED();

 public:
  TableChildIterator(const TableGroupedChildren& grouped_children,
                     const BlockBreakToken* break_token);
  TableChildIterator(const TableChildIterator&) = delete;
  TableChildIterator& operator=(const TableChildIterator&) = delete;
  ~TableChildIterator();

  class Entry {
    CPPGC_STACK_ALLOCATED();

   public:
    Entry(BlockNode node, const BlockBreakToken* token, size_t section_index)
        : node_(node), token_(token), section_index_(section_index) {}

    BlockNode GetNode() const { return node_; }
    const BlockBreakToken* GetBreakToken() const { return token_; }
    size_t GetSectionIndex() const {
      DCHECK(!node_.IsTableCaption());
      return section_index_;
    }
    explicit operator bool() const { return !!node_; }

   private:
    BlockNode node_;
    const BlockBreakToken* token_;
    size_t section_index_;
  };

  // Returns the next node which should be laid out, along with its
  // respective break token.
  Entry NextChild();

 private:
  BlockNode CurrentChild() const;
  void AdvanceChild();

  const TableGroupedChildren* grouped_children_;
  const BlockBreakToken* break_token_;

  // The sections iterator is used to walk through the table sections in layout
  // order, i.e. table header, table bodies, table footer. If it is unset, it
  // means that we're processing top captions. If it's at end(), it means that
  // we should look for bottom captions.
  std::optional<TableGroupedChildrenIterator> section_iterator_;

  // An index into break_token_'s ChildBreakTokens() vector. Used for keeping
  // track of the next child break token to inspect.
  size_t child_token_idx_ = 0;

  // An index into the current table caption. We're walking through the captions
  // twice. First we look for top captions. Then we walk through the sections
  // iterator. Then we walk through the captions again, looking for bottom
  // captions.
  size_t caption_idx_ = 0;

  size_t section_idx_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_CHILD_ITERATOR_H_
