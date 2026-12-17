// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own tests of the order of declarations.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_priority_test.cc

#include "mitto/style/cascade_priority.h"

#include <stdint.h>

#include <vector>

#include "mitto/style/match_result.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Declaration = CascadePriority::Declaration;
using Origin = CascadeOrigin;

// Of the author, unless `declaration` says another origin.
CascadePriority Priority(Declaration declaration) {
  if (declaration.origin == Origin::kNone) {
    declaration.origin = Origin::kAuthor;
  }
  return CascadePriority(declaration);
}

TEST(CascadePriorityTest, OriginAndImportance) {
  const std::vector<CascadePriority> priorities = {
      CascadePriority(),
      Priority({.origin = Origin::kUserAgent}),
      Priority({.origin = Origin::kUser}),
      Priority({.origin = Origin::kAuthorPresentationalHint}),
      Priority({.origin = Origin::kAuthor}),
      Priority({.origin = Origin::kAnimation}),
      Priority({.origin = Origin::kAuthor, .is_important = true}),
      Priority({.origin = Origin::kUser, .is_important = true}),
      Priority({.origin = Origin::kUserAgent, .is_important = true}),
      Priority({.origin = Origin::kTransition}),
  };
  for (size_t i = 0; i < priorities.size(); ++i) {
    for (size_t j = 0; j < priorities.size(); ++j) {
      EXPECT_EQ(priorities[i] < priorities[j], i < j);
      EXPECT_EQ(priorities[i] == priorities[j], i == j);
    }
  }
}

TEST(CascadePriorityTest, SaysWhatItIsMadeOf) {
  for (const Origin origin :
       {Origin::kUserAgent, Origin::kUser, Origin::kAuthorPresentationalHint,
        Origin::kAuthor, Origin::kAnimation, Origin::kTransition}) {
    EXPECT_TRUE(CascadePriority(origin).Origin() == origin);
    EXPECT_TRUE(CascadePriority(origin).HasOrigin());
    EXPECT_FALSE(CascadePriority(origin).IsImportant());
  }
  for (const Origin origin :
       {Origin::kUserAgent, Origin::kUser, Origin::kAuthor}) {
    const CascadePriority priority =
        Priority({.origin = origin, .is_important = true});
    EXPECT_TRUE(priority.Origin() == origin);
    EXPECT_TRUE(priority.IsImportant());
  }
  EXPECT_FALSE(CascadePriority().HasOrigin());

  for (const uint16_t index : {0, 1, 0x00FF, 0x8000, 0xFFFF}) {
    EXPECT_EQ(Priority({.rule_index = index}).RuleIndex(), index);
    EXPECT_EQ(Priority({.rule_index = index}).DeclarationIndex(), 0u);
    EXPECT_EQ(Priority({.declaration_index = index}).DeclarationIndex(), index);
    EXPECT_EQ(Priority({.declaration_index = index}).RuleIndex(), 0u);
  }
  EXPECT_TRUE(Priority({.is_inline_style = true}).IsInlineStyle());
  EXPECT_FALSE(Priority({.is_try_style = true}).IsInlineStyle());
  EXPECT_TRUE(Priority({.is_try_style = true}).IsTryStyle());
  EXPECT_FALSE(Priority({.is_try_tactics_style = true}).IsTryStyle());
}

TEST(CascadePriorityTest, TreeOrder) {
  EXPECT_TRUE(Priority({.tree_order = 6}) < Priority({.tree_order = 7}));
  EXPECT_TRUE(Priority({.is_important = true, .tree_order = 7}) <
              Priority({.is_important = true, .tree_order = 6}));
  EXPECT_TRUE(Priority({.tree_order = 42}) <
              Priority({.origin = Origin::kTransition, .tree_order = 1}));
  // A tree counts above everything within it.
  EXPECT_TRUE(Priority({.is_inline_style = true,
                        .layer_order = 0xFFFF,
                        .rule_index = 0xFFFF,
                        .declaration_index = 0xFFFF}) <
              Priority({.tree_order = 1}));
}

TEST(CascadePriorityTest, Position) {
  EXPECT_TRUE(Priority({.declaration_index = 1}) <
              Priority({.declaration_index = 2}));
  EXPECT_TRUE(Priority({.rule_index = 1, .declaration_index = 0xFFFF}) <
              Priority({.rule_index = 2}));
  EXPECT_TRUE(Priority({.rule_index = 0xFFFF, .declaration_index = 0xFFFF}) <
              Priority({.is_important = true}));
}

TEST(CascadePriorityTest, LayerOrder) {
  EXPECT_TRUE(Priority({.layer_order = 6}) < Priority({.layer_order = 7}));
  EXPECT_TRUE(Priority({.is_important = true, .layer_order = 7}) <
              Priority({.is_important = true, .layer_order = 6}));
  EXPECT_TRUE(Priority({.rule_index = 0xFFFF}) < Priority({.layer_order = 1}));
}

TEST(CascadePriorityTest, InlineStyle) {
  EXPECT_TRUE(Priority({.layer_order = 1, .declaration_index = 1}) <
              Priority({.is_inline_style = true}));
  EXPECT_TRUE(Priority({.is_inline_style = true}) <
              Priority({.is_important = true}));
  EXPECT_TRUE(Priority({.is_important = true, .layer_order = 0}) <
              Priority({.is_important = true, .is_inline_style = true}));
  EXPECT_TRUE(
      Priority(
          {.is_important = true, .tree_order = 1, .is_inline_style = true}) <
      Priority({.is_important = true}));
  EXPECT_TRUE(Priority({.is_important = true, .is_inline_style = true}) <
              Priority({.origin = Origin::kUser, .is_important = true}));
}

TEST(CascadePriorityTest, TryStyle) {
  EXPECT_TRUE(Priority({.is_inline_style = true, .layer_order = 1000}) <
              Priority({.is_try_style = true}));
  EXPECT_TRUE(Priority({.is_try_style = true}) <
              Priority({.is_try_tactics_style = true}));
  EXPECT_TRUE(Priority({.is_try_tactics_style = true}) <
              Priority({.origin = Origin::kAnimation}));
  EXPECT_TRUE(Priority({.is_try_tactics_style = true}) <
              Priority({.is_important = true}));
}

TEST(CascadePriorityTest, IsApplied) {
  CascadePriority priority = Priority({.rule_index = 3});
  const CascadePriority before = priority;
  EXPECT_FALSE(priority.IsApplied());
  priority.SetIsApplied(true);
  EXPECT_TRUE(priority.IsApplied());
  EXPECT_EQ(priority.RuleIndex(), 3u);
  EXPECT_TRUE(priority < Priority({.rule_index = 3, .declaration_index = 1}));
  priority.SetIsApplied(false);
  EXPECT_TRUE(priority == before);
}

TEST(CascadePriorityTest, ForLayerComparison) {
  const auto layer = [](const Declaration& declaration) {
    return Priority(declaration).ForLayerComparison();
  };
  // The place in the layer and importance count for nothing.
  EXPECT_EQ(layer({.layer_order = 1, .declaration_index = 2}),
            layer({.layer_order = 1, .declaration_index = 8}));
  EXPECT_EQ(layer({.is_important = true,
                   .tree_order = 1,
                   .layer_order = 1,
                   .declaration_index = 16}),
            layer({.tree_order = 1, .layer_order = 1, .rule_index = 32}));
  EXPECT_EQ(
      layer({.is_important = true, .tree_order = 1, .is_inline_style = true}),
      layer({.tree_order = 1, .is_inline_style = true}));

  for (const bool is_important : {false, true}) {
    for (const bool is_other_important : {false, true}) {
      const uint64_t user = layer({.origin = Origin::kUser,
                                   .is_important = is_important,
                                   .declaration_index = 1});
      EXPECT_TRUE(user < layer({.origin = Origin::kUser,
                                .is_important = is_other_important,
                                .layer_order = 1}));
      EXPECT_TRUE(user < layer({.origin = Origin::kUser,
                                .is_important = is_other_important,
                                .is_inline_style = true}));
      EXPECT_TRUE(user < layer({.origin = Origin::kUser,
                                .is_important = is_other_important,
                                .tree_order = 1}));
      EXPECT_TRUE(user < layer({.is_important = is_other_important}));
    }
  }
  EXPECT_TRUE(layer({}) < layer({.is_try_style = true}));
  EXPECT_TRUE(layer({.is_try_style = true}) <
              layer({.is_try_tactics_style = true}));
}

}  // namespace

}  // namespace mitto
