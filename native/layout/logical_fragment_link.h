// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A child of a fragment that is still being built, with its place in logical
// coordinates.
//
// Upstream: third_party/blink/renderer/core/layout/logical_fragment_link.h

#ifndef MITTO_LAYOUT_LOGICAL_FRAGMENT_LINK_H_
#define MITTO_LAYOUT_LOGICAL_FRAGMENT_LINK_H_

#include "mitto/dom/heap_value_vector.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class PhysicalFragment;

// Similar to |PhysicalFragmentLink| but with |LogicalOffset| instead of
// |PhysicalOffset|.
struct LogicalFragmentLink {
  CPPGC_DISALLOW_NEW();

 public:
  LogicalFragmentLink() = default;
  LogicalFragmentLink(const PhysicalFragment& fragment, LogicalOffset offset)
      : fragment(&fragment), offset(offset) {}

  const LogicalOffset& Offset() const { return offset; }
  const PhysicalFragment* get() const { return fragment.Get(); }

  explicit operator bool() const { return fragment != nullptr; }
  const PhysicalFragment& operator*() const { return *fragment; }
  const PhysicalFragment* operator->() const { return fragment.Get(); }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(fragment); }

  cppgc::Member<const PhysicalFragment> fragment;
  LogicalOffset offset;
};

using LogicalFragmentLinkVector = HeapValueVector<LogicalFragmentLink>;

}  // namespace mitto

#endif  // MITTO_LAYOUT_LOGICAL_FRAGMENT_LINK_H_
