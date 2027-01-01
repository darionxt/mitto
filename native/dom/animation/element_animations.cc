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

#include "mitto/dom/animation/element_animations.h"

#include <algorithm>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/css_animations.h"
#include "mitto/dom/animation/css_transitions.h"
#include "mitto/dom/animation/keyframe_effect_model.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/dom/element.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/interpolation.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// UpdateAnimationFlagsForEffect(), for those that something here goes by.
void SetAnimationFlagsOf(const KeyframeEffectModel& model,
                         ComputedStyleBuilder& builder) {
  for (const CssPropertyName& property : model.Properties()) {
    switch (property.id()) {
      case CssPropertyId::kBackdropFilter:
        builder.SetHasCurrentBackdropFilterAnimation(true);
        break;
      case CssPropertyId::kClipPath:
        builder.SetHasCurrentClipPathAnimation(true);
        break;
      case CssPropertyId::kFilter:
        builder.SetHasCurrentFilterAnimation(true);
        break;
      case CssPropertyId::kOpacity:
        builder.SetHasCurrentOpacityAnimation(true);
        break;
      case CssPropertyId::kRotate:
        builder.SetHasCurrentRotateAnimation(true);
        break;
      case CssPropertyId::kScale:
        builder.SetHasCurrentScaleAnimation(true);
        break;
      case CssPropertyId::kTransform:
        builder.SetHasCurrentTransformAnimation(true);
        break;
      case CssPropertyId::kTranslate:
        builder.SetHasCurrentTranslateAnimation(true);
        break;
      default:
        break;
    }
  }
}

}  // namespace

ElementAnimations::ElementAnimations() = default;

ElementAnimations::~ElementAnimations() = default;

void ElementAnimations::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(effects_);
  visitor->Trace(attached_effects_);
  visitor->Trace(css_animations_);
}

void ElementAnimations::DidAttachEffect(KeyframeEffect& effect) {
  ++attached_effect_count_;
  attached_effects_.push_back(&effect);
}

void ElementAnimations::DidDetachEffect(KeyframeEffect& effect) {
  DCHECK_GT(attached_effect_count_, 0u);
  --attached_effect_count_;
  attached_effects_.EraseIf([&effect](const KeyframeEffect* other) {
    return !other || other == &effect;
  });
}

void ElementAnimations::Add(KeyframeEffect& effect) {
  DCHECK(effect.GetAnimation());
  effects_.push_back(&effect);
}

void ElementAnimations::Remove(KeyframeEffect& effect) {
  effects_.EraseIf(
      [&effect](const KeyframeEffect* other) { return other == &effect; });
}

bool ElementAnimations::HasEffectsOn(PseudoId pseudo_id) const {
  return std::ranges::contains(effects_.ToStdVector(), pseudo_id,
                               &KeyframeEffect::TargetPseudoId);
}

void ElementAnimations::SetWritingDirection(
    PseudoId pseudo_id,
    WritingDirectionMode writing_direction) {
  for (KeyframeEffect* const effect : effects_.ToStdVector()) {
    if (effect->TargetPseudoId() == pseudo_id) {
      effect->SetLogicalPropertyResolutionContext(writing_direction);
    }
  }
}

std::vector<KeyframeEffect*> ElementAnimations::SortedEffects(
    PseudoId pseudo_id,
    const CssAnimations* css_animations) const {
  CPPGC_PLUGIN_IGNORE("|effects_| holds the effects.")
  std::vector<KeyframeEffect*> effects = effects_.ToStdVector();
  std::erase_if(effects, [&](const KeyframeEffect* effect) {
    return effect->TargetPseudoId() != pseudo_id ||
           (css_animations &&
            !css_animations->IsKeptInUpdate(*effect->GetAnimation()));
  });
  std::ranges::sort(effects, &Animation::HasLowerCompositeOrderingByAddress,
                    &KeyframeEffect::GetAnimation);
  return effects;
}

ActiveInterpolations ElementAnimations::ActiveInterpolationsOf(
    PseudoId pseudo_id,
    const KeyframeEffect* last,
    const CssAnimations* css_animations) const {
  ActiveInterpolations result;
  for (const KeyframeEffect* const effect :
       SortedEffects(pseudo_id, css_animations)) {
    if (effect->GetPriority() == KeyframeEffect::Priority::kDefault) {
      for (const Interpolation& interpolation : effect->Interpolations()) {
        result.Add(interpolation);
      }
    }
    // As in Blink, one that does nothing now is not among them, and then those
    // above it count too.
    if (effect == last) {
      break;
    }
  }
  // As in Blink, those that are new or become others are above all until then.
  if (css_animations && css_animations->PendingUpdate()) {
    const CssAnimationUpdate& update = *css_animations->PendingUpdate();
    for (const std::vector<CssAnimationUpdate::Entry>* const entries :
         {&update.added, &update.updated}) {
      for (const CssAnimationUpdate::Entry& entry : *entries) {
        for (const Interpolation& interpolation : entry.sample.interpolations) {
          result.Add(interpolation);
        }
      }
    }
  }
  return result;
}

void ElementAnimations::AddTransitionsTo(
    PseudoId pseudo_id,
    const CssAnimations* css_animations,
    ActiveInterpolations& interpolations) const {
  interpolations.BeginTransitions();
  for (const KeyframeEffect* const effect :
       SortedEffects(pseudo_id, css_animations)) {
    if (effect->GetPriority() != KeyframeEffect::Priority::kTransition) {
      continue;
    }
    for (const Interpolation& interpolation : effect->Interpolations()) {
      interpolations.Add(interpolation);
    }
  }
  const CssTransitionUpdate* const update =
      css_animations ? css_animations->Transitions().PendingUpdate() : nullptr;
  if (!update) {
    return;
  }
  for (const auto* const entry : update->added.InOrder()) {
    for (const Interpolation& interpolation :
         entry->value.sample.interpolations) {
      interpolations.Add(interpolation);
    }
  }
}

void ElementAnimations::SetAnimationFlags(PseudoId pseudo_id,
                                          const CssAnimations* css_animations,
                                          ComputedStyleBuilder& builder) const {
  if (css_animations && css_animations->PendingUpdate()) {
    const CssAnimationUpdate& update = *css_animations->PendingUpdate();
    for (const std::vector<CssAnimationUpdate::Entry>* const entries :
         {&update.added, &update.updated}) {
      for (const CssAnimationUpdate::Entry& entry : *entries) {
        if (entry.sample.is_current) {
          SetAnimationFlagsOf(*entry.model, builder);
        }
      }
    }
  }
  if (const CssTransitionUpdate* const update =
          css_animations ? css_animations->Transitions().PendingUpdate()
                         : nullptr) {
    for (const auto* const entry : update->added.InOrder()) {
      if (entry->value.sample.is_current) {
        SetAnimationFlagsOf(*entry->value.model, builder);
      }
    }
  }
  // Nothing is allocated on the C++ heap here, so that the weak ones stay.
  for (const KeyframeEffect* const effect : attached_effects_.ToStdVector()) {
    if (!effect || effect->TargetPseudoId() != pseudo_id ||
        (css_animations &&
         !css_animations->IsKeptInUpdate(*effect->GetAnimation()))) {
      continue;
    }
    const Timing::CalculatedTiming& timing = effect->LastCalculated();
    if (timing.is_current || timing.is_in_effect) {
      SetAnimationFlagsOf(effect->Model(), builder);
    }
  }
}

CssAnimations* ElementAnimations::GetCssAnimations(PseudoId pseudo_id) const {
  for (size_t i = 0; i < css_animations_.size(); ++i) {
    if (css_animations_[i]->GetPseudoId() == pseudo_id) {
      return css_animations_[i];
    }
  }
  return nullptr;
}

CssAnimations& ElementAnimations::EnsureCssAnimations(Element& element,
                                                      PseudoId pseudo_id) {
  if (CssAnimations* const css_animations = GetCssAnimations(pseudo_id)) {
    return *css_animations;
  }
  css_animations_.push_back(
      bindings::MakeGarbageCollected<CssAnimations>(element, pseudo_id));
  return *css_animations_.back();
}

bool HasPseudoElementAnimations(const Element& element, PseudoId pseudo_id) {
  const PseudoElement* const pseudo_element =
      element.GetPseudoElement(pseudo_id);
  if (!pseudo_element) {
    return false;
  }
  if (const ElementAnimations* const animations =
          pseudo_element->GetElementAnimations();
      animations && !animations->IsEmpty()) {
    return true;
  }
  const ElementAnimations* const animations = element.GetElementAnimations();
  const CssAnimations* const css_animations =
      animations ? animations->GetCssAnimations(pseudo_id) : nullptr;
  return css_animations && !css_animations->IsEmpty() &&
         !css_animations->IsCancelledInUpdate();
}

}  // namespace mitto
