// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A child of a fragment: a fragment and where it is in the other one.
//
// Upstream: third_party/blink/renderer/core/layout/physical_fragment_link.h

#ifndef MITTO_LAYOUT_PHYSICAL_FRAGMENT_LINK_H_
#define MITTO_LAYOUT_PHYSICAL_FRAGMENT_LINK_H_

#include "mitto/geometry/physical_offset.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class PhysicalFragment;

// Class representing the offset of a child fragment relative to the
// parent fragment. Fragments themselves have no position information
// allowing entire fragment subtrees to be reused and cached regardless
// of placement.
struct PhysicalFragmentLink {
  CPPGC_DISALLOW_NEW();

 public:
  PhysicalOffset Offset() const { return offset; }
  const PhysicalFragment* get() const { return fragment.Get(); }

  explicit operator bool() const { return fragment != nullptr; }
  const PhysicalFragment& operator*() const { return *fragment; }
  const PhysicalFragment* operator->() const { return fragment.Get(); }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(fragment); }

  cppgc::Member<const PhysicalFragment> fragment;
  PhysicalOffset offset;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_PHYSICAL_FRAGMENT_LINK_H_
