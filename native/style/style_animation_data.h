// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of an element's animations, or of its transitions: for each
// property of them, a list with an item for every animation.
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_timing_data.h
// Upstream: third_party/blink/renderer/core/animation/css/css_transition_data.h

#ifndef MITTO_STYLE_STYLE_ANIMATION_DATA_H_
#define MITTO_STYLE_STYLE_ANIMATION_DATA_H_

#include <stddef.h>
#include <stdint.h>

#include <array>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_value.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

class StyleAnimationData : public base::RefCounted<StyleAnimationData> {
 public:
  enum class Part : uint8_t {
    // Of both.
    kDelayStart,
    kTimingFunction,
    // Of animations.
    kComposition,
    kDirection,
    kDuration,
    kFillMode,
    kIterationCount,
    kName,
    kPlayState,
    kRangeEnd,
    kRangeStart,
    kTimeline,
    kTimelineTriggerActivationRangeEnd,
    kTimelineTriggerActivationRangeStart,
    kTimelineTriggerActiveRangeEnd,
    kTimelineTriggerActiveRangeStart,
    kTimelineTriggerName,
    kTimelineTriggerSource,
    kTriggerAttachments,
    // Of transitions.
    kBehavior,
    kProperty,
    kTransitionDuration,
    kMaxValue = kTransitionDuration,
  };

  StyleAnimationData(const StyleAnimationData&) = delete;
  StyleAnimationData& operator=(const StyleAnimationData&) = delete;

  // `data` with another value for a part, where null is the initial value.
  // `data` itself is null as long as nothing sets a part to another one. `tree`
  // is that of the sheet that has the names of kName, and counts for no other
  // part.
  static scoped_refptr<const StyleAnimationData> With(
      const StyleAnimationData* data,
      Part part,
      scoped_refptr<const CssValue> value,
      StyleTreeId tree = StyleTreeId());

  // `data` with the part of `parent_data`, which is null like `data`.
  static scoped_refptr<const StyleAnimationData> WithInherited(
      const StyleAnimationData* data,
      Part part,
      const StyleAnimationData* parent_data);

  // The computed value of a part, a list, or null for the initial one. A length
  // in it is in pixels without the zoom.
  static const CssValue* ValueOf(const StyleAnimationData* data, Part part) {
    return data ? data->values_[static_cast<size_t>(part)].get() : nullptr;
  }

  // The tree of the sheet that has the names of kName, which they keep when
  // they are inherited, or null for none.
  static StyleTreeId NameTree(const StyleAnimationData* data) {
    return data ? data->name_tree_ : StyleTreeId();
  }

  bool operator==(const StyleAnimationData& other) const;

 private:
  friend class base::RefCounted<StyleAnimationData>;

  using Values = std::array<scoped_refptr<const CssValue>,
                            static_cast<size_t>(Part::kMaxValue) + 1>;

  StyleAnimationData(Values values, StyleTreeId name_tree);
  ~StyleAnimationData();

  const Values values_;
  const StyleTreeId name_tree_;
};

// The initial value of an item in a part.
scoped_refptr<const CssValue> InitialAnimationPart(
    StyleAnimationData::Part part);

// The lists of an element's animations, or of its transitions, where a shorter
// one repeats.
class AnimationParts {
  STACK_ALLOCATED();

 public:
  using Part = StyleAnimationData::Part;

  // Null for the initial values.
  explicit AnimationParts(const StyleAnimationData* data) : data_(data) {}

  size_t Count(Part part) const;
  scoped_refptr<const CssValue> Item(Part part, size_t index) const;
  bool IsInitial(Part part, size_t index) const;
  bool HasSingleInitial(Part part) const;

 private:
  const StyleAnimationData* const data_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_ANIMATION_DATA_H_
