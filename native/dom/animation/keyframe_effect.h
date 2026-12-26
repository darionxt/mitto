// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// An effect that animates the properties of an element, or of one of its
// pseudo-elements, by keyframes.
//
// Upstream: third_party/blink/renderer/core/animation/compositor_animations.cc
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect.h
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect.cc

#ifndef MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_H_
#define MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/keyframe_effect_model.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Element;

// https://drafts.csswg.org/web-animations-1/#the-keyframeeffect-interface
class KeyframeEffect final : public AnimationEffect {
 public:
  // The constructors of the interface. An empty `keyframes` stands for null.
  static KeyframeEffect* Create(
      Element* target,
      v8::Local<v8::Object> keyframes,
      const std::optional<bindings::UnrestrictedDoubleOrKeyframeEffectOptions>&
          options,
      bindings::ExceptionState& exception_state);
  static KeyframeEffect* Create(KeyframeEffect* source,
                                bindings::ExceptionState& exception_state);

  KeyframeEffect(Element* target,
                 std::unique_ptr<KeyframeEffectModel> model,
                 const Timing& timing);
  ~KeyframeEffect() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Element* Target() const { return target_.Get(); }
  void SetTarget(Element* target);
  const std::optional<std::u16string>& PseudoElement() const {
    return pseudo_element_;
  }
  void SetPseudoElement(const std::optional<std::u16string>& pseudo_element,
                        bindings::ExceptionState& exception_state);
  std::u16string Composite() const;
  void SetComposite(const std::u16string& composite);
  std::vector<v8::Local<v8::Value>> GetKeyframes();
  void SetKeyframes(v8::Local<v8::Object> keyframes,
                    bindings::ExceptionState& exception_state);

  // What the effect animates: the target, or its pseudo-element, null if it
  // had none when a script last named either. One that comes later is not the
  // effect's.
  Element* EffectTarget() const { return effect_target_.Get(); }

  const KeyframeEffectModel& Model() const { return *model_; }

  // Whether Chrome's compositor runs an animation of the effect that plays now,
  // going by the target, whose box is up to date, the timing and the keyframes:
  // those that set nothing but the opacity and the transform properties. It
  // goes by less than Blink does: docs/runtime.md, "Web Animations".
  bool CanStartOnCompositor();

 private:
  // Works out what the effect animates, once a script named the target or the
  // pseudo-element.
  void RefreshTarget();

  // AnimationEffect:
  AnimationTimeDelta CalculateTimeToEffectChange(
      bool forwards,
      std::optional<AnimationTimeDelta> local_time) const override;

  cppgc::Member<Element> target_;
  cppgc::Member<Element> effect_target_;
  // The selector of the pseudo-element, and what it stands for.
  std::optional<std::u16string> pseudo_element_;
  PseudoId pseudo_id_ = kPseudoIdNone;
  std::unique_ptr<KeyframeEffectModel> model_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_H_
