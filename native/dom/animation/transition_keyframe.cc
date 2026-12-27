// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/transition_keyframe.h"

#include <utility>

#include "base/memory/ptr_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/animation/animation_input_helpers.h"
#include "mitto/dom/animation/animation_utils.h"
#include "mitto/dom/element.h"
#include "mitto/style/computed_style.h"

namespace mitto {

TransitionKeyframe::TransitionKeyframe(
    CssPropertyValue property,
    scoped_refptr<const ComputedStyle> style,
    scoped_refptr<const ComputedStyle> controls_style,
    const InterpolationType* type,
    bool is_attr_tainted)
    : property_(std::move(property)),
      style_(std::move(style)),
      controls_style_(std::move(controls_style)),
      type_(type),
      is_attr_tainted_(is_attr_tainted) {}

TransitionKeyframe::TransitionKeyframe(const TransitionKeyframe&) = default;

TransitionKeyframe::~TransitionKeyframe() = default;

base::span<const CssPropertyValue> TransitionKeyframe::PropertyValues() const {
  return base::span_from_ref(property_);
}

scoped_refptr<const ComputedStyle> TransitionKeyframe::StyleOfValues() const {
  return style_;
}

scoped_refptr<const ComputedStyle> TransitionKeyframe::ControlsStyle() const {
  return controls_style_;
}

bool TransitionKeyframe::JumpsHalfway() const {
  return !style_;
}

const InterpolationType* TransitionKeyframe::TypeOfValues() const {
  return type_;
}

bool TransitionKeyframe::IsAttrTainted() const {
  return is_attr_tainted_;
}

bool TransitionKeyframe::HasLogicalProperty() const {
  return false;
}

bool TransitionKeyframe::SetLogicalPropertyResolutionContext(
    WritingDirectionMode writing_direction) {
  // Its property is a physical one.
  return false;
}

std::unique_ptr<Keyframe> TransitionKeyframe::Clone() const {
  return base::WrapUnique(new TransitionKeyframe(*this));
}

void TransitionKeyframe::AddScriptMembers(v8::Isolate* isolate,
                                          const Element* target,
                                          ScriptMembers& members) const {
  Keyframe::AddScriptMembers(isolate, target, members);
  // As in Blink, which needs the element to work out the value.
  if (!target) {
    return;
  }
  // The box is that of the element, also for a pseudo-element.
  const scoped_refptr<const CssValue> value =
      style_ ? KeyframeValueFromComputedStyle(property_.name(), *style_,
                                              target->GetLayoutObject())
             : nullptr;
  members.emplace_back(
      base::UTF16ToUTF8(CssPropertyToKeyframeAttribute(property_.name())),
      bindings::ToV8String(isolate,
                           (value ? *value : property_.Value()).CssText()));
}

}  // namespace mitto
