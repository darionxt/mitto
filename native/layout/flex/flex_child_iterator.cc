// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/flex_child_iterator.h"

#include <algorithm>

#include "mitto/layout/casting.h"
#include "mitto/style/computed_style.h"

namespace mitto {

FlexChildIterator::FlexChildIterator(const BlockNode node) {
  bool is_deprecated_webkit_box = node.Style().IsDeprecatedFlexbox();
  const ComputedStyle& initial_style = ComputedStyle::Initial();
  int initial_order = is_deprecated_webkit_box
                          ? static_cast<int>(initial_style.BoxOrdinalGroup())
                          : initial_style.Order();
  bool needs_sort = false;

  // Collect all our children, and order them by either their
  // -webkit-box-ordinal-group/order property.
  for (LayoutInputNode child = node.FirstChild(); child;
       child = child.NextSibling()) {
    int order = is_deprecated_webkit_box
                    ? static_cast<int>(child.Style().BoxOrdinalGroup())
                    : child.Style().Order();
    needs_sort |= order != initial_order;
    children_.emplace_back(To<BlockNode>(child), order);
  }

  // We only need to sort this vector if we encountered a non-initial
  // -webkit-box-ordinal-group/order property.
  if (needs_sort) {
    std::stable_sort(children_.begin(), children_.end(),
                     [](const ChildWithOrder& c1, const ChildWithOrder& c2) {
                       return c1.order < c2.order;
                     });
  }
}

}  // namespace mitto
