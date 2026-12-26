// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A keyframe of a CSS transition, which has one property's value in the style
// before or after a change.
//
// Upstream: third_party/blink/renderer/core/animation/transition_keyframe.h
// Upstream: third_party/blink/renderer/core/animation/transition_keyframe.cc

#ifndef MITTO_DOM_ANIMATION_TRANSITION_KEYFRAME_H_
#define MITTO_DOM_ANIMATION_TRANSITION_KEYFRAME_H_

#include <memory>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class ComputedStyle;
class Element;

class TransitionKeyframe final : public Keyframe {
 public:
  // `property` has its computed value in `style`, which is null for a property
  // whose values give way to each other halfway.
  TransitionKeyframe(CssPropertyValue property,
                     scoped_refptr<const ComputedStyle> style);
  ~TransitionKeyframe() override;

  // Keyframe:
  base::span<const CssPropertyValue> PropertyValues() const override;
  scoped_refptr<const ComputedStyle> StyleOfValues() const override;
  bool HasLogicalProperty() const override;
  bool SetLogicalPropertyResolutionContext(
      WritingDirectionMode writing_direction) override;
  std::unique_ptr<Keyframe> Clone() const override;
  void AddScriptMembers(v8::Isolate* isolate,
                        const Element* target,
                        ScriptMembers& members) const override;

 private:
  TransitionKeyframe(const TransitionKeyframe&);

  const CssPropertyValue property_;
  const scoped_refptr<const ComputedStyle> style_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_TRANSITION_KEYFRAME_H_
