// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A table: its captions, columns and sections. Anything else goes into an
// anonymous section.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_H_

#include "mitto/layout/layout_block.h"

namespace mitto {

class LayoutTable final : public LayoutBlock {
 public:
  explicit LayoutTable(Node* node);

  // In an inline box it is an inline table.
  static LayoutTable* CreateAnonymousWithParent(const LayoutObject& parent);

  const char* GetName() const override;

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;
  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;
  bool CanMergeWith(const LayoutBoxModelObject& other) const override;

 private:
  void AddChildBeforeDescendant(LayoutObject* new_child,
                                LayoutObject* before_descendant);
};

template <>
struct DowncastTraits<LayoutTable> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsTable(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_H_
