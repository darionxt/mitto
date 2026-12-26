// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A position that stays at its place while the DOM changes around it, as a
// range's ends do.
//
// Upstream: third_party/blink/renderer/core/editing/relocatable_position.h
// Upstream: third_party/blink/renderer/core/editing/relocatable_position.cc

#ifndef MITTO_DOM_RELOCATABLE_POSITION_H_
#define MITTO_DOM_RELOCATABLE_POSITION_H_

#include "mitto/dom/position.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class Range;

// Lives on the stack, where Blink has it on the heap.
class RelocatablePosition {
  CPPGC_STACK_ALLOCATED();

 public:
  // Of null, one that stays null.
  explicit RelocatablePosition(const Position& position);
  RelocatablePosition(const RelocatablePosition&) = delete;
  RelocatablePosition& operator=(const RelocatablePosition&) = delete;
  ~RelocatablePosition();

  // Where it is now: an offset in its container, unless that is still the same
  // point as the position that it was made of.
  Position GetPosition() const;

 private:
  cppgc::Persistent<Range> range_;
  const Position original_position_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RELOCATABLE_POSITION_H_
