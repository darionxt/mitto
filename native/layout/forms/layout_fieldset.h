// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a <fieldset>. It has the borders and at most two children: the
// rendered legend, which stands on the border at the block's start, and an
// anonymous box with everything else, which has the padding, scrolls, and is
// the flex container, the grid or the multicol container that `display` and the
// column properties ask for.
//
// Upstream: third_party/blink/renderer/core/layout/forms/layout_fieldset.h
// Upstream: third_party/blink/renderer/core/layout/forms/layout_fieldset.cc

#ifndef MITTO_LAYOUT_FORMS_LAYOUT_FIELDSET_H_
#define MITTO_LAYOUT_FORMS_LAYOUT_FIELDSET_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class ComputedStyle;
class Element;
class LayoutBlock;
class LayoutBox;

class LayoutFieldset final : public LayoutBlockFlow {
 public:
  explicit LayoutFieldset(Element* element);

  const char* GetName() const override;
  bool IsFieldset() const override;

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;

  bool CreatesNewFormattingContext() const override;
  bool RespectsCSSOverflow() const override;
  LayoutBox* ContentLayoutBox() override;
  // That of the anonymous box, with what counts for the content alone.
  scoped_refptr<const ComputedStyle> CreateAnonymousChildStyle(
      EDisplay display) const override;

  LayoutBlock* FindAnonymousFieldsetContentBox() const;

  // The first child of `fieldset` that may be its rendered legend, or null.
  static LayoutBox* FindInFlowLegend(const LayoutBlock& fieldset);
  LayoutBox* FindInFlowLegend() const { return FindInFlowLegend(*this); }

 protected:
  void InsertedIntoTree() override;
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
};

template <>
struct DowncastTraits<LayoutFieldset> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsFieldset();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_LAYOUT_FIELDSET_H_
