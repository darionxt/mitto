// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copies the fragments of a table's header or footer for each fragment of the
// table that repeats it.
//
// Upstream: third_party/blink/renderer/core/layout/fragment_repeater.h
// Upstream: third_party/blink/renderer/core/layout/fragment_repeater.cc

#ifndef MITTO_LAYOUT_FRAGMENT_REPEATER_H_
#define MITTO_LAYOUT_FRAGMENT_REPEATER_H_

#include "v8/include/cppgc/macros.h"

namespace mitto {

class LayoutBox;
class LayoutResult;
class PhysicalBoxFragment;

// Fragment tree mutator / cloner / repeater.
//
// On the layout side, we only lay out the element once, but whoever asks where
// its boxes are, or hits one, requires one unique fragment for each time it
// repeats, as each has a place of its own.
class FragmentRepeater {
  CPPGC_STACK_ALLOCATED();

 public:
  // When regular layout is complete, we will have the right number of cloned
  // root fragments, but its child fragments have not yet been cloned. Do that
  // now, and update break tokens accordingly.
  static void DeepCloneRepeatableRoot(LayoutBox& repeatable_root);

 private:
  FragmentRepeater(bool is_first_clone, bool is_last_fragment)
      : is_first_clone_(is_first_clone), is_last_fragment_(is_last_fragment) {}

  // Deep-clone the subtree of an already shallowly cloned fragment. This will
  // also create new break tokens inside, in order to set unique sequence
  // numbers. The result is not for actual layout.
  void CloneChildFragments(const PhysicalBoxFragment& cloned_fragment);

  // Returns the copy of `fragment`, one of a box, which the box keeps.
  const PhysicalBoxFragment& Repeat(const PhysicalBoxFragment& fragment);

  // True when at the first cloned fragment.
  const bool is_first_clone_;

  // True when at the last container fragment. No outgoing "repeat" break tokens
  // should be created then.
  const bool is_last_fragment_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FRAGMENT_REPEATER_H_
