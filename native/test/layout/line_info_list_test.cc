// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The test of the list of lines that a line breaker has broken ahead: which
// line it gives again for a break token.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_info_list_test.cc

#include "mitto/layout/inline/line_info_list.h"

#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/test/layout/inline_tree_for_test.h"
#include "mitto/test/unit_test.h"

namespace mitto {
namespace {

TEST(LineInfoListTest, Get) {
  LineInfoListOf<4> list;
  LineInfo& first = list.Append();
  EXPECT_EQ(list.Size(), 1u);
  EXPECT_EQ(&first, &list.Front());
  EXPECT_EQ(&first, &list.Back());

  LineInfo& second = list.Append();
  EXPECT_EQ(list.Size(), 2u);
  EXPECT_NE(&second, &first);
  EXPECT_NE(&second, &list.Front());
  EXPECT_EQ(&second, &list.Back());
  second.SetStart({0, 1});

  // `Get` with a null break token should get the first instance.
  bool is_cached = false;
  LineInfo& first_cached = list.Get(/*break_token=*/nullptr, is_cached);
  EXPECT_TRUE(is_cached);
  EXPECT_EQ(&first_cached, &first);

  // `Get` with a `second.Start()` break token should get the second instance.
  const InlineTreeForTest tree(u"<div>test</div>");
  const InlineNode node(&tree.Block());
  const InlineBreakToken* const second_break_token = InlineBreakToken::Create(
      node, &node.Style(), second.Start(), InlineBreakToken::kDefault);
  is_cached = false;
  LineInfo& second_cached = list.Get(second_break_token, is_cached);
  EXPECT_TRUE(is_cached);
  EXPECT_EQ(&second_cached, &second);

  // When it can't find a cached instance, it should return an unused instance.
  list.Clear();
  is_cached = false;
  LineInfo& not_exist = list.Get(/*break_token=*/nullptr, is_cached);
  EXPECT_FALSE(is_cached);
  EXPECT_EQ(&not_exist, &first);
}

}  // namespace
}  // namespace mitto
