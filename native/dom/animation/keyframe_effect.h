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
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An effect that animates the properties of an element, or of one of its
// pseudo-elements, by keyframes.
//
// Upstream: third_party/blink/renderer/core/animation/compositor_animations.cc
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect.h
// Upstream: third_party/blink/renderer/core/animation/keyframe_effect.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text.cc

#ifndef MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_H_
#define MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/keyframe_effect_model.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/timing_function.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class ComputedStyle;
class Element;

// https://drafts.csswg.org/web-animations-1/#the-keyframeeffect-interface
class KeyframeEffect final : public AnimationEffect {
 public:
  // Those of transitions are above all others of the element, and above its
  // important declarations.
  enum class Priority { kDefault, kTransition };

  // The constructors of the interface. An empty `keyframes` stands for null.
  static KeyframeEffect* Create(
      Element* target,
      v8::Local<v8::Object> keyframes,
      const std::optional<bindings::UnrestrictedDoubleOrKeyframeEffectOptions>&
          options,
      bindings::ExceptionState& exception_state);
  static KeyframeEffect* Create(KeyframeEffect* source,
                                bindings::ExceptionState& exception_state);
  // That of an animation that the style of `target` asks for, or that of its
  // pseudo-element that is not kPseudoIdNone, which is there if it is an
  // element here.
  static KeyframeEffect* CreateForStyle(
      Element& target,
      PseudoId pseudo_id,
      std::unique_ptr<KeyframeEffectModel> model,
      const Timing& timing,
      Priority priority = Priority::kDefault);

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
  // Takes the keyframes that the style of a CSS animation gives, until a script
  // sets others.
  void SetModel(std::unique_ptr<KeyframeEffectModel> model);
  bool IgnoresCssKeyframes() const { return ignores_css_keyframes_; }
  void SetIgnoreCssKeyframes() { ignores_css_keyframes_ = true; }

  Priority GetPriority() const { return priority_; }
  // The style has no part any more in a transition's effect, which does
  // nothing right now.
  void DowngradeToNormal() { priority_ = Priority::kDefault; }

  // AnimationEffect:
  void Attach(Animation& animation) override;
  void Detach() override;

  // For ElementAnimations, which has the effect while it has any: what it does
  // now to the target, or to its pseudo-element that is not kPseudoIdNone.
  PseudoId TargetPseudoId() const { return pseudo_id_; }
  const std::vector<Interpolation>& Interpolations() const {
    return interpolations_;
  }
  // The style that they are for, which is being made, has its text run in
  // `writing_direction`. They are for that afterwards.
  void SetLogicalPropertyResolutionContext(
      WritingDirectionMode writing_direction);

  // For commitStyles(): the target's style with this effect and all below it,
  // also where the effect has none since its animation was replaced.
  scoped_refptr<const ComputedStyle> StyleToCommit();

  // Whether Chrome's compositor runs an animation of the effect while it plays,
  // going by the target, whose box is up to date, the timing and the keyframes:
  // those that change nothing but the opacity and the transform properties. It
  // goes by less than Blink does: docs/runtime.md, "Web Animations".
  bool IsForCompositor() const;
  // The same for one that plays now.
  bool CanStartOnCompositor() {
    return IsForCompositor() && Calculated().is_current;
  }
  // Whether the target's box, which it has, paints anything, without which the
  // compositor has nothing to animate. For after layout.
  bool IsTargetPainted() const;
  // Whether each frame has something to do for the effect while it is in its
  // active phase, in contrast to what the compositor runs and to what changes
  // nothing that shows, for which Blink wakes the page only at its end. The
  // compositor runs nothing that `is_hidden` with the content that it is in,
  // and has the page lay out again what goes by an anchor that it moves.
  bool NeedsFrames(bool is_hidden);

 private:
  // Takes the target and the pseudo-element that a script named, and works out
  // what the effect animates.
  void RefreshTarget(Element* target, PseudoId pseudo_id);
  // The element whose ElementAnimations is for the effect, or null.
  Element* StyledElement() const;
  void AttachTarget();
  void DetachTarget();

  // Samples the keyframes at the effect's progress, or has it do nothing.
  void ApplyEffects();
  void ClearEffects();
  void InvalidateTargetStyle();

  // AnimationEffect:
  void UpdateChildrenAndEffects() override;
  AnimationTimeDelta CalculateTimeToEffectChange(
      bool forwards,
      std::optional<AnimationTimeDelta> local_time) const override;

  cppgc::Member<Element> target_;
  cppgc::Member<Element> effect_target_;
  // The selector of the pseudo-element, and what it stands for.
  std::optional<std::u16string> pseudo_element_;
  PseudoId pseudo_id_ = kPseudoIdNone;
  std::unique_ptr<KeyframeEffectModel> model_;
  bool ignores_css_keyframes_ = false;
  Priority priority_ = Priority::kDefault;

  // Blink's SampledEffect. It has none while the effect does nothing.
  std::vector<Interpolation> interpolations_;
  // Whether they are of an earlier model.
  bool needs_sample_ = false;
  double sampled_progress_ = 0;
  TimingFunction::LimitDirection sampled_direction_ =
      TimingFunction::LimitDirection::kRight;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_KEYFRAME_EFFECT_H_
