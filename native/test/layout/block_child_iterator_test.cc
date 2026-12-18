// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/block_child_iterator_test.cc

#include "mitto/layout/block_child_iterator.h"

#include <initializer_list>

#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Entry = BlockChildIterator::Entry;

const BlockBreakToken* CreateBreakToken(
    const BlockNode& node,
    std::initializer_list<const BreakToken*> child_break_tokens = {},
    bool has_seen_all_children = false) {
  const WritingDirectionMode writing_direction(WritingMode::kHorizontalTb,
                                               TextDirection::kLtr);
  const ConstraintSpace space =
      ConstraintSpaceBuilder(writing_direction.GetWritingMode(),
                             writing_direction, /*is_new_fc=*/true)
          .ToConstraintSpace();
  BoxFragmentBuilder fragment_builder(node, &node.Style(), space,
                                      writing_direction,
                                      /*previous_break_token=*/nullptr);
  if (has_seen_all_children) {
    fragment_builder.SetHasSeenAllChildren();
  }
  for (const BreakToken* const token : child_break_tokens) {
    fragment_builder.AddBreakToken(token);
  }
  return BlockBreakToken::Create(&fragment_builder);
}

TEST(BlockChildIteratorTest, NullFirstChild) {
  BlockChildIterator iterator(nullptr, nullptr);
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));
}

TEST(BlockChildIteratorTest, NoBreakToken) {
  BoxTreeForTest tree;
  const BlockNode node1(tree.AddBox(&tree.View(), ""));
  const BlockNode node2(tree.AddBox(&tree.View(), ""));
  const BlockNode node3(tree.AddBox(&tree.View(), ""));

  // The iterator should loop through three children.
  BlockChildIterator iterator(node1, nullptr);
  EXPECT_TRUE(iterator.NextChild() == Entry(node1, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(node2, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(node3, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));
}

TEST(BlockChildIteratorTest, BreakTokens) {
  BoxTreeForTest tree;
  LayoutBox* const container_box = tree.AddBox(&tree.View(), "");
  const BlockNode container(container_box);
  const BlockNode node1(tree.AddBox(container_box, ""));
  const BlockNode node2(tree.AddBox(container_box, ""));
  const BlockNode node3(tree.AddBox(container_box, ""));
  const BlockNode node4(tree.AddBox(container_box, ""));
  const BreakToken* const child_token1 = CreateBreakToken(node1);
  const BreakToken* const child_token2 = CreateBreakToken(node2);
  const BreakToken* const child_token3 = CreateBreakToken(node3);

  BlockChildIterator iterator(node1,
                              CreateBreakToken(container, {child_token1}));
  EXPECT_TRUE(iterator.NextChild() == Entry(node1, child_token1));
  EXPECT_TRUE(iterator.NextChild() == Entry(node2, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(node3, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(node4, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));

  iterator = BlockChildIterator(
      node1, CreateBreakToken(container, {child_token1, child_token2}));
  EXPECT_TRUE(iterator.NextChild() == Entry(node1, child_token1));
  EXPECT_TRUE(iterator.NextChild() == Entry(node2, child_token2));
  EXPECT_TRUE(iterator.NextChild() == Entry(node3, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(node4, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));

  iterator = BlockChildIterator(
      node1, CreateBreakToken(container, {child_token2, child_token3}));
  EXPECT_TRUE(iterator.NextChild() == Entry(node2, child_token2));
  EXPECT_TRUE(iterator.NextChild() == Entry(node3, child_token3));
  EXPECT_TRUE(iterator.NextChild() == Entry(node4, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));

  iterator = BlockChildIterator(
      node1, CreateBreakToken(container, {child_token1, child_token3}));
  EXPECT_TRUE(iterator.NextChild() == Entry(node1, child_token1));
  EXPECT_TRUE(iterator.NextChild() == Entry(node3, child_token3));
  EXPECT_TRUE(iterator.NextChild() == Entry(node4, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));
}

TEST(BlockChildIteratorTest, SeenAllChildren) {
  BoxTreeForTest tree;
  LayoutBox* const container_box = tree.AddBox(&tree.View(), "");
  const BlockNode container(container_box);
  const BlockNode node1(tree.AddBox(container_box, ""));
  tree.AddBox(container_box, "");
  const BlockBreakToken* const child_token1 = CreateBreakToken(node1);

  // We have a break token for #child1, but have seen all children. This happens
  // e.g. when #child1 has overflow into a new fragmentainer, while #child2 was
  // finished in an earlier fragmentainer.
  BlockChildIterator iterator(node1,
                              CreateBreakToken(container, {child_token1},
                                               /*has_seen_all_children=*/true));
  EXPECT_TRUE(iterator.NextChild() == Entry(node1, child_token1));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));

  // We have no break tokens, but have seen all children. This happens e.g. when
  // we have a large container with fixed block-size, with empty space at the
  // end, not occupied by any children.
  iterator = BlockChildIterator(
      node1, CreateBreakToken(container, {}, /*has_seen_all_children=*/true));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));
}

TEST(BlockChildIteratorTest, DeleteNodeWhileIteration) {
  BoxTreeForTest tree;
  const BlockNode node1(tree.AddBox(&tree.View(), ""));
  const BlockNode node2(tree.AddBox(&tree.View(), ""));
  const BlockNode node3(tree.AddBox(&tree.View(), ""));
  BlockChildIterator iterator(node1, nullptr);
  EXPECT_TRUE(iterator.NextChild() == Entry(node1, nullptr));
  node2.GetLayoutBox()->Remove();
  EXPECT_TRUE(iterator.NextChild() == Entry(node3, nullptr));
  EXPECT_TRUE(iterator.NextChild() == Entry(nullptr, nullptr));
}

}  // namespace

}  // namespace mitto
