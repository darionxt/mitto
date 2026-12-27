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
#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class ComputedStyle;
class Element;
class InterpolationType;

class TransitionKeyframe final : public Keyframe {
 public:
  // `property` has its computed value in `style`, which is null for a property
  // whose values give way to each other halfway. `controls_style` is the style
  // that the transition goes to, whose `interpolate-size` counts on the way,
  // whatever becomes of it. `type` and `is_attr_tainted` are KeyframeValue's.
  TransitionKeyframe(CssPropertyValue property,
                     scoped_refptr<const ComputedStyle> style,
                     scoped_refptr<const ComputedStyle> controls_style,
                     const InterpolationType* type,
                     bool is_attr_tainted);
  ~TransitionKeyframe() override;

  // Keyframe:
  base::span<const CssPropertyValue> PropertyValues() const override;
  scoped_refptr<const ComputedStyle> StyleOfValues() const override;
  scoped_refptr<const ComputedStyle> ControlsStyle() const override;
  bool JumpsHalfway() const override;
  const InterpolationType* TypeOfValues() const override;
  bool IsAttrTainted() const override;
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
  const scoped_refptr<const ComputedStyle> controls_style_;
  // A constant.
  RAW_PTR_EXCLUSION const InterpolationType* const type_;
  const bool is_attr_tainted_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_TRANSITION_KEYFRAME_H_
