// Copyright 2016 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/keyframe.h"

#include <limits>

#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_token.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/dom/script_values.h"
#include "mitto/style/computed_style.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

Keyframe::Keyframe()
    : computed_offset_(std::numeric_limits<double>::quiet_NaN()),
      easing_(LinearTimingFunction::Shared()) {}

Keyframe::Keyframe(const Keyframe&) = default;

Keyframe::~Keyframe() = default;

scoped_refptr<const ComputedStyle> Keyframe::StyleOfValues() const {
  return nullptr;
}

scoped_refptr<const ComputedStyle> Keyframe::ControlsStyle() const {
  return nullptr;
}

bool Keyframe::JumpsHalfway() const {
  return false;
}

const InterpolationType* Keyframe::TypeOfValues() const {
  return nullptr;
}

bool Keyframe::IsAttrTainted() const {
  return false;
}

void Keyframe::AddScriptMembers(v8::Isolate* isolate,
                                const Element* target,
                                ScriptMembers& members) const {
  if (timeline_offset_) {
    members.emplace_back(
        "offset",
        PlainObject(
            isolate,
            {{"offset", bindings::ToV8(isolate, CSSUnitValue::Create(
                                                    timeline_offset_->percent,
                                                    CssUnit::kPercentage))},
             {"rangeName",
              bindings::ToV8String(isolate, timeline_offset_->range_name)}}));
  } else if (offset_) {
    members.emplace_back("offset", v8::Number::New(isolate, *offset_));
  } else {
    members.emplace_back("offset", v8::Null(isolate));
  }
  members.emplace_back("easing",
                       bindings::ToV8String(isolate, easing_->ToString()));
  members.emplace_back(
      "composite",
      bindings::ToV8String(
          isolate, composite_ ? CompositeOperationName(*composite_) : u"auto"));
}

}  // namespace mitto
