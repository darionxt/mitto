// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A row group of a table, its header or its footer. What is not a row goes into
// an anonymous one.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_section.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_section.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_SECTION_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_SECTION_H_

#include <stdint.h>

#include "mitto/layout/layout_block.h"

namespace mitto {

class LayoutTable;

class LayoutTableSection final : public LayoutBlock {
 public:
  explicit LayoutTableSection(Node* node);

  static LayoutTableSection* CreateAnonymousWithParent(
      const LayoutObject& parent);

  const char* GetName() const override;

  bool IsEmpty() const;
  LayoutTable* Table() const;
  uint32_t NumRows() const;

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;
  void RemoveChild(LayoutObject* child) override;
  LayoutBox* CreateAnonymousBoxWithSameTypeAs(
      const LayoutObject* parent) const override;
  bool CanMergeWith(const LayoutBoxModelObject& other) const override;
  bool RespectsCSSOverflow() const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void WillBeRemovedFromTree() override;

 private:
  void AddChildBeforeDescendant(LayoutObject* new_child,
                                LayoutObject* before_descendant);
};

template <>
struct DowncastTraits<LayoutTableSection> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsTableSection();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_SECTION_H_
