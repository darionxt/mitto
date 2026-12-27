// Copyright 2013 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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

#include "mitto/dom/animation/css_transitions.h"

#include <stddef.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/property_registry.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/animation_utils.h"
#include "mitto/dom/animation/css_animations.h"
#include "mitto/dom/animation/css_transition.h"
#include "mitto/dom/animation/css_transition_data.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/element_animations.h"
#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/dom/animation/timing_calculations.h"
#include "mitto/dom/animation/transition_keyframe.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/transition_event.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/css_property_equality.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/list_style_type_data.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/transform_blending.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/garbage-collected.h"

namespace mitto {

namespace {

// The place in the composite order of each of `properties`, whose transitions
// one update starts in their order. In Blink's HasLowerCompositeOrdering() the
// names decide between two properties, but where one of the two is custom, what
// started first does. With several of both that can go round in a circle, where
// Blink's std::sort() gives one order or another by where the animations lie in
// memory. The names only ordering what is between two custom properties gives
// one of these, and Blink's order wherever there is only one.
std::vector<size_t> PlacesInCompositeOrder(
    const std::vector<CssPropertyName>& properties) {
  std::vector<size_t> places(properties.size());
  std::vector<std::string> names;
  // Those since the last custom property, which start with place `first`.
  std::vector<size_t> run;
  size_t first = 0;
  const auto end_run = [&] {
    std::ranges::sort(run, {}, [&](size_t index) -> const std::string& {
      return names[index];
    });
    for (const size_t index : run) {
      places[index] = first++;
    }
    run.clear();
  };
  for (size_t i = 0; i < properties.size(); ++i) {
    names.push_back(base::UTF16ToUTF8(properties[i].ToString()));
    if (properties[i].IsCustomProperty()) {
      end_run();
      places[i] = first++;
    } else {
      run.push_back(i);
    }
  }
  end_run();
  return places;
}

class TransitionEventDelegate final : public AnimationEffect::EventDelegate {
 public:
  static constexpr Kind kKind = Kind::kCssTransition;

  TransitionEventDelegate(Element& target,
                          PseudoId pseudo_id,
                          const CssPropertyName& property,
                          const TransitionEventDelegate* old)
      : EventDelegate(kKind),
        target_(&target),
        pseudo_id_(pseudo_id),
        property_(property),
        previous_phase_(old ? old->previous_phase_ : Timing::Phase::kNone) {}

  void Trace(cppgc::Visitor* visitor) const override {
    EventDelegate::Trace(visitor);
    visitor->Trace(target_);
  }

  bool RequiresIterationEvents() const override { return false; }

  void OnEventCondition(const AnimationEffect& effect,
                        Timing::Phase phase) override;

 private:
  void MaybeDispatch(AnimationListener listener,
                     const std::u16string& type,
                     AnimationTimeDelta elapsed_time,
                     Animation* animation);

  const cppgc::Member<Element> target_;
  const PseudoId pseudo_id_;
  const CssPropertyName property_;
  Timing::Phase previous_phase_;
};

// How far into its duration a transition with the delay starts.
AnimationTimeDelta StartTimeFromDelay(AnimationTimeDelta start_delay) {
  return start_delay < AnimationTimeDelta() ? -start_delay
                                            : AnimationTimeDelta();
}

void TransitionEventDelegate::OnEventCondition(const AnimationEffect& effect,
                                               Timing::Phase phase) {
  using Phase = Timing::Phase;
  const Phase previous_phase = std::exchange(previous_phase_, phase);
  if (phase == previous_phase) {
    return;
  }
  Animation* const animation = effect.GetAnimation();
  const Timing::NormalizedTiming& timing = effect.NormalizedTiming();
  const AnimationTimeDelta start_time = StartTimeFromDelay(timing.start_delay);

  if (previous_phase == Phase::kNone) {
    MaybeDispatch(AnimationListener::kTransitionRun, u"transitionrun",
                  start_time, animation);
  }

  const bool is_active = phase == Phase::kActive;
  const bool was_after = previous_phase == Phase::kAfter;
  if ((is_active || phase == Phase::kAfter) &&
      (previous_phase == Phase::kNone || previous_phase == Phase::kBefore)) {
    MaybeDispatch(AnimationListener::kTransitionStart, u"transitionstart",
                  start_time, animation);
  } else if ((is_active || phase == Phase::kBefore) && was_after) {
    // One that runs backwards starts at its end.
    MaybeDispatch(AnimationListener::kTransitionStart, u"transitionstart",
                  timing.iteration_duration, animation);
  }

  if (phase == Phase::kAfter) {
    MaybeDispatch(AnimationListener::kTransitionEnd, u"transitionend",
                  timing.iteration_duration, animation);
  } else if (phase == Phase::kBefore &&
             (previous_phase == Phase::kActive || was_after)) {
    MaybeDispatch(AnimationListener::kTransitionEnd, u"transitionend",
                  start_time, animation);
  }

  if (phase == Phase::kNone && !was_after) {
    MaybeDispatch(AnimationListener::kTransitionCancel, u"transitioncancel",
                  *CalculateActiveTime(timing, Timing::FillMode::kBoth,
                                       effect.LastCalculated().local_time,
                                       previous_phase),
                  animation);
  }
}

void TransitionEventDelegate::MaybeDispatch(AnimationListener listener,
                                            const std::u16string& type,
                                            AnimationTimeDelta elapsed_time,
                                            Animation* animation) {
  Document& document = target_->GetDocument();
  Window* const window = document.DefaultView();
  if (!window || !document.HasAnimationListener(listener)) {
    return;
  }
  window->EnqueueAnimationFrameEvent(
      *target_, *TransitionEvent::CreateTrusted(
                    type, property_.ToString(), elapsed_time.InSecondsF(),
                    pseudo_id_ == kPseudoIdNone
                        ? std::u16string()
                        : std::u16string(PseudoElementTagName(pseudo_id_)),
                    animation));
}

// Whether the property is the same in styles whose zoom may not be.
bool ComputedValuesEqual(const CssPropertyName& property,
                         const ComputedStyle& a,
                         const ComputedStyle& b) {
  if (a.EffectiveZoom() == b.EffectiveZoom() || property.IsCustomProperty()) {
    return PropertiesEqual(property, a, b);
  }
  if (property.id() == CssPropertyId::kTransform) {
    // A list that waits for the size of its box has no value.
    return ZoomTransforms(a.Transform(), 1 / a.EffectiveZoom()) ==
           ZoomTransforms(b.Transform(), 1 / b.EffectiveZoom());
  }
  const scoped_refptr<const CssValue> a_value =
      ComputedValue(property.id(), a, CssValuePhase::kComputedValue);
  const scoped_refptr<const CssValue> b_value =
      ComputedValue(property.id(), b, CssValuePhase::kComputedValue);
  return a_value && b_value ? *a_value == *b_value
                            : PropertiesEqual(property, a, b);
}

// Without a box: only a transform on its way goes by one, and what a transform
// goes over from is in the style.
scoped_refptr<const CssValue> ComputedValueOf(const CssPropertyName& property,
                                              const ComputedStyle& style) {
  return KeyframeValueFromComputedStyle(property, style,
                                        /*layout_object=*/nullptr);
}

// The tree that the names in the property's computed value are of. Blink keeps
// it in the values of these alone, so that a counter style in `content` is
// Chrome's own on the way.
StyleTreeId TreeOfNames(CssPropertyId id, const ComputedStyle& style) {
  switch (id) {
    case CssPropertyId::kAnchorName:
      return style.AnchorName() ? style.AnchorName()->Tree() : StyleTreeId();
    case CssPropertyId::kAnchorScope:
      return style.AnchorScope().Tree();
    case CssPropertyId::kListStyleType:
      return style.ListStyleType() ? style.ListStyleType()->Tree()
                                   : StyleTreeId();
    case CssPropertyId::kPositionAnchor:
      return style.PositionAnchor().Name().tree;
    case CssPropertyId::kPositionTryFallbacks:
      if (const PositionTryFallbacks* const fallbacks =
              style.GetPositionTryFallbacks()) {
        // One declaration gives them all.
        for (const PositionTryFallback& fallback : fallbacks->Fallbacks()) {
          if (!fallback.rule_name.tree.is_null()) {
            return fallback.rule_name.tree;
          }
        }
      }
      return StyleTreeId();
    default:
      return StyleTreeId();
  }
}

// The value of a custom property that has none, which goes over into another
// halfway like any other.
scoped_refptr<const CssValue> MissingValue() {
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(
      base::MakeRefCounted<CssVariableData>(
          std::u16string_view(), /*is_animation_tainted=*/false,
          /*is_attr_tainted=*/false, CssVariableData::Features()),
      /*context=*/nullptr);
}

bool IsAttrTainted(const ComputedStyle& style, const std::u16string& name) {
  const CssVariableData* const data = style.GetVariableData(name);
  return data && data->IsAttrTainted();
}

const CssAnimations* CssAnimationsOf(const Element& element) {
  const ElementAnimations* const animations = element.GetElementAnimations();
  return animations ? animations->GetCssAnimations(kPseudoIdNone) : nullptr;
}

}  // namespace

// A transition that runs, or that has ended since the last style was made.
class RunningCssTransition final
    : public cppgc::GarbageCollected<RunningCssTransition> {
 public:
  RunningCssTransition(CSSTransition& transition,
                       const CssPropertyName& property,
                       const CssTransitionUpdate::NewTransition& update)
      : transition(&transition),
        property(property),
        to(update.to),
        reversing_adjusted_start_value(update.reversing_adjusted_start_value),
        reversing_shortening_factor(update.reversing_shortening_factor) {}

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(transition); }

  const cppgc::Member<CSSTransition> transition;
  const CssPropertyName property;
  const scoped_refptr<const ComputedStyle> to;
  const scoped_refptr<const ComputedStyle> reversing_adjusted_start_value;
  const double reversing_shortening_factor;
};

CssTransitionUpdate::NewTransition::NewTransition() = default;

CssTransitionUpdate::NewTransition::NewTransition(NewTransition&&) = default;

CssTransitionUpdate::NewTransition&
CssTransitionUpdate::NewTransition::operator=(NewTransition&&) = default;

CssTransitionUpdate::NewTransition::~NewTransition() = default;

CssTransitionUpdate::CssTransitionUpdate() = default;

CssTransitionUpdate::~CssTransitionUpdate() = default;

// TransitionUpdateState, and what goes by it.
class CssTransitions::Calculator {
  STACK_ALLOCATED();

 public:
  Calculator(const CssTransitions& transitions,
             const StyleChange& change,
             CssTransitionUpdate& update)
      : transitions_(transitions),
        element_(*transitions.element_),
        engine_(*element_.GetDocument().GetStyleEngine()),
        change_(change),
        data_(change.base_style.Transitions()),
        update_(update) {}

  void Calculate();

 private:
  bool HasRunning() const { return !transitions_.running_.empty(); }
  Element* Parent() const {
    return transitions_.pseudo_id_ == kPseudoIdNone
               ? element_.FlatTreeParentElement()
               : &element_;
  }
  bool IsAnimated(const CssPropertyName& property) const {
    return change_.animations.Contains(property) ||
           std::ranges::contains(change_.previously_animated, property);
  }
  CssPropertyName ToPhysical(CssPropertyId id) const;
  bool IsUnregistered(const CssPropertyName& property) const;
  // ComputedTransitionValuesEqual()
  bool TransitionValuesEqual(const CssPropertyName& property,
                             const ComputedStyle& a,
                             const ComputedStyle& b) const;

  // Each for the entry at `index` of the style's lists.
  void CalculateFor(const CssPropertyName& property, size_t index);
  void CalculateForAll(size_t index);
  void CalculateForLonghand(const CssPropertyName& property, size_t index);
  // The keyframes from `before` to `after`, or null where no transition of the
  // property starts.
  std::unique_ptr<KeyframeEffectModel> CreateModel(
      const CssPropertyName& property,
      const ComputedStyle& before,
      const ComputedStyle& after,
      bool allows_discrete) const;

  // https://drafts.csswg.org/css-transitions-2/#before-change-style
  const ComputedStyle& BeforeChangeStyle(const CssPropertyName* property);
  // https://drafts.csswg.org/css-transitions-2/#after-change-style
  const ComputedStyle& AfterChangeStyle(const CssPropertyName& property);
  // Whether something around the element is animated right now.
  bool HasAnimatingAncestor();
  // Null where that has the property as `base_style` does.
  scoped_refptr<const ComputedStyle> EnsureAfterChangeStyleIfNecessary(
      const ComputedStyle& base_style,
      const CssPropertyName& property,
      bool for_starting_style) const;

  const CssTransitions& transitions_;
  Element& element_;
  StyleEngine& engine_;
  const StyleChange& change_;
  const CssTransitionData data_;
  CssTransitionUpdate& update_;

  PropertySet listed_properties_;
  scoped_refptr<const ComputedStyle> before_change_style_;
  bool before_change_style_is_accurate_for_starting_style_ = false;
  scoped_refptr<const ComputedStyle> after_change_style_;
  std::optional<bool> has_animating_ancestor_;
};

void CssTransitions::Calculator::Calculate() {
  bool has_all = false;
  if (!change_.is_only_animated && change_.old_style &&
      (change_.is_starting_style ||
       element_.GetDocument().RenderingHadBegunForLastStyleUpdate())) {
    if (change_.base_style.Transitions()) {
      for (size_t i = 0; i < data_.Count(); ++i) {
        const std::optional<CssPropertyName> property = data_.Property(i);
        if (!property) {
          continue;
        }
        has_all |= property->id() == CssPropertyId::kAll;
        CalculateFor(*property, i);
      }
    } else if (HasRunning()) {
      // `transition: all 0s`, which starts none.
      has_all = true;
      CalculateForAll(/*index=*/0);
    }
  }

  for (const auto* const entry : transitions_.properties_.InOrder()) {
    const CssPropertyName& property = entry->name;
    if (!change_.is_only_animated && !has_all &&
        !listed_properties_.Contains(property)) {
      update_.cancelled.Set({property});
    } else if (transitions_.Find(property)->transition->Inactive()) {
      update_.finished.Set({property});
    }
  }
}

CssPropertyName CssTransitions::Calculator::ToPhysical(CssPropertyId id) const {
  const CssProperty& property = CssProperty::Get(id);
  const WritingDirectionMode direction =
      change_.base_style.GetWritingDirection();
  return CssPropertyName(property.IsLogical()
                             ? ResolveSurrogate(property,
                                                direction.GetWritingMode(),
                                                direction.Direction())
                             : id);
}

bool CssTransitions::Calculator::IsUnregistered(
    const CssPropertyName& property) const {
  if (!property.IsCustomProperty()) {
    return false;
  }
  const PropertyRegistry* const registry =
      element_.GetDocument().GetPropertyRegistry();
  return !registry || !registry->Registration(property.custom_property_name());
}

bool CssTransitions::Calculator::TransitionValuesEqual(
    const CssPropertyName& property,
    const ComputedStyle& a,
    const ComputedStyle& b) const {
  if (!IsUnregistered(property)) {
    return ComputedValuesEqual(property, a, b);
  }
  const std::u16string& name = property.custom_property_name();
  return base::ValuesEquivalent(a.GetVariableData(name),
                                b.GetVariableData(name));
}

void CssTransitions::Calculator::CalculateFor(const CssPropertyName& property,
                                              size_t index) {
  if (property.id() == CssPropertyId::kAll) {
    CalculateForAll(index);
    return;
  }
  if (property.IsCustomProperty()) {
    CalculateForLonghand(property, index);
    return;
  }
  const StylePropertyShorthand shorthand =
      ShorthandForProperty(property.id(), engine_.features());
  if (shorthand.longhands.empty()) {
    CalculateForLonghand(ToPhysical(property.id()), index);
    return;
  }
  for (const CssPropertyId longhand : shorthand.longhands) {
    CalculateForLonghand(ToPhysical(longhand), index);
  }
}

void CssTransitions::Calculator::CalculateForAll(size_t index) {
  // CalculateTransitionUpdateForAll(): most properties are as they were, which
  // is quick to find out where the styles are the same for all of them.
  const ComputedStyle* before = nullptr;
  const ComputedStyle& after = change_.base_style;
  if (!HasAnimatingAncestor()) {
    before = &BeforeChangeStyle(/*property=*/nullptr);
    if (before->EffectiveZoom() != after.EffectiveZoom()) {
      before = nullptr;
    } else if (!HasRunning() && *before == after) {
      return;
    }
  }
  for (const CssPropertyId id :
       engine_.PropertiesForTransitionAll(data_.AllowsDiscrete(index))) {
    const CssPropertyName property = ToPhysical(id);
    if (before && PropertiesEqual(property, *before, after) &&
        !transitions_.properties_.Contains(property)) {
      continue;
    }
    CalculateForLonghand(property, index);
  }
}

void CssTransitions::Calculator::CalculateForLonghand(
    const CssPropertyName& property,
    size_t index) {
  listed_properties_.Set({property});
  if (IsAnimated(property) ||
      CssProperty::Get(property.id()).IsAnimationAffecting()) {
    return;
  }

  const ComputedStyle& after = AfterChangeStyle(property);
  const RunningCssTransition* const running = transitions_.Find(property);
  if (running) {
    if (TransitionValuesEqual(property, after, *running->to)) {
      return;
    }
    update_.cancelled.Set({property});
  }
  if (!change_.base_style.Transitions()) {
    return;
  }
  const ComputedStyle& before = BeforeChangeStyle(&property);
  if (TransitionValuesEqual(property, before, after)) {
    return;
  }

  // Of more than one entry for the property, the last one counts, also where it
  // starts none.
  const bool allows_discrete = data_.AllowsDiscrete(index);
  CssTransitionUpdate::NewTransition transition;
  transition.timing = data_.ConvertToTiming(index);
  transition.model = CreateModel(property, before, after, allows_discrete);
  if (!transition.model ||
      transition.timing.start_delay + *transition.timing.iteration_duration <=
          AnimationTimeDelta()) {
    update_.added.Erase(property);
    return;
  }

  transition.from = base::WrapRefCounted(&before);
  transition.to = base::WrapRefCounted(&after);
  transition.reversing_adjusted_start_value = transition.from;
  if (running &&
      ComputedValuesEqual(property, after,
                          *running->reversing_adjusted_start_value)) {
    KeyframeEffect* const effect = running->transition->GetKeyframeEffect();
    if (const std::optional<double> progress =
            effect ? effect->Calculated().progress : std::nullopt) {
      const double old_factor = running->reversing_shortening_factor;
      const double factor =
          std::clamp(*progress * old_factor + (1 - old_factor), 0.0, 1.0);
      transition.reversing_adjusted_start_value = running->to;
      transition.reversing_shortening_factor = factor;
      transition.timing.iteration_duration =
          *transition.timing.iteration_duration * factor;
      if (transition.timing.start_delay < AnimationTimeDelta()) {
        transition.timing.start_delay = transition.timing.start_delay * factor;
      }
    }
  }
  transition.sample = InertSample(*transition.model, transition.timing,
                                  /*time=*/AnimationTimeDelta());
  update_.added.Set({property, std::move(transition)});
}

std::unique_ptr<KeyframeEffectModel> CssTransitions::Calculator::CreateModel(
    const CssPropertyName& property,
    const ComputedStyle& before,
    const ComputedStyle& after,
    bool allows_discrete) const {
  const PseudoId pseudo_id = transitions_.pseudo_id_;
  scoped_refptr<const CssValue> start = ComputedValueOf(property, before);
  scoped_refptr<const CssValue> end = ComputedValueOf(property, after);
  const InterpolationWay way =
      start && end
          ? engine_.FindInterpolationWay(
                element_, pseudo_id, property,
                KeyframeValue(start, CompositeOperation::kReplace,
                              StyleTreeId(), base::WrapRefCounted(&before)),
                KeyframeValue(end, CompositeOperation::kReplace, StyleTreeId(),
                              base::WrapRefCounted(&after)))
          : InterpolationWay::kNone;
  if (!allows_discrete &&
      (way != InterpolationWay::kSmooth ||
       // Where a matrix cannot be taken apart, the change would be a jump too.
       (property.id() == CssPropertyId::kTransform &&
        !CanSmoothlyBlendTransforms(before.Transform(), after.Transform())))) {
    return nullptr;
  }

  if (way == InterpolationWay::kNone) {
    // One value gives way to the other halfway. As in Blink, the first is that
    // of the old style, also where a transition runs.
    start = ComputedValueOf(property, *change_.old_style);
    if (IsUnregistered(property) && !start != !end) {
      (start ? end : start) = MissingValue();
    }
    if (!start || !end) {
      return nullptr;
    }
  }
  const auto style_of = [way](const ComputedStyle& style) {
    return way == InterpolationWay::kNone ? nullptr
                                          : base::WrapRefCounted(&style);
  };
  // Both have the mark if one does.
  const bool is_attr_tainted =
      property.IsCustomProperty() &&
      (IsAttrTainted(before, property.custom_property_name()) ||
       IsAttrTainted(after, property.custom_property_name()));
  KeyframeVector keyframes;
  keyframes.push_back(std::make_unique<TransitionKeyframe>(
      CssPropertyValue(property, std::move(start)), style_of(before),
      style_of(after), is_attr_tainted));
  keyframes.push_back(std::make_unique<TransitionKeyframe>(
      CssPropertyValue(property, std::move(end)), style_of(after),
      style_of(after), is_attr_tainted));
  keyframes.front()->SetOffset(0);
  keyframes.back()->SetOffset(1);
  if (way == InterpolationWay::kNone) {
    keyframes.front()->SetTree(TreeOfNames(property.id(), *change_.old_style));
    keyframes.back()->SetTree(TreeOfNames(property.id(), after));
  }
  return std::make_unique<KeyframeEffectModel>(std::move(keyframes));
}

const ComputedStyle& CssTransitions::Calculator::BeforeChangeStyle(
    const CssPropertyName* property) {
  if (before_change_style_ &&
      (!change_.is_starting_style ||
       before_change_style_is_accurate_for_starting_style_)) {
    return *before_change_style_;
  }
  const ComputedStyle& old_style = *change_.old_style;
  scoped_refptr<const ComputedStyle> base_style =
      base::WrapRefCounted(&old_style.BaseStyleOrThis());
  if (change_.is_starting_style && HasAnimatingAncestor()) {
    DCHECK(property);
    // It inherits from the after-change style of what it is in.
    if (scoped_refptr<const ComputedStyle> style =
            EnsureAfterChangeStyleIfNecessary(old_style, *property,
                                              /*for_starting_style=*/true)) {
      base_style = std::move(style);
      before_change_style_is_accurate_for_starting_style_ = true;
    }
  }

  // With what the transitions that run do as of now. As in Blink, animations
  // do not count, though the standard has them do so.
  std::vector<const CSSTransition*> running;
  for (const RunningCssTransition* const transition :
       transitions_.running_.ToStdVector()) {
    running.push_back(transition->transition.Get());
  }
  std::ranges::sort(running, &Animation::HasLowerCompositeOrderingByAddress);
  std::vector<InertSample> samples;
  for (const CSSTransition* const transition : running) {
    const std::optional<AnimationTimeDelta> time =
        transition->CurrentTimeInternal();
    const KeyframeEffect* const effect = transition->GetKeyframeEffect();
    if (time && effect) {
      samples.emplace_back(effect->Model(), effect->SpecifiedTiming(), time);
    }
  }
  ActiveInterpolations interpolations;
  for (const InertSample& sample : samples) {
    for (const Interpolation& interpolation : sample.interpolations) {
      interpolations.Add(interpolation);
    }
  }
  before_change_style_ =
      interpolations.empty()
          ? std::move(base_style)
          : engine_.StyleWithTransitions(element_, transitions_.pseudo_id_,
                                         *base_style, interpolations);
  return *before_change_style_;
}

const ComputedStyle& CssTransitions::Calculator::AfterChangeStyle(
    const CssPropertyName& property) {
  if (!HasAnimatingAncestor()) {
    return change_.base_style;
  }
  if (!after_change_style_) {
    after_change_style_ = EnsureAfterChangeStyleIfNecessary(
        change_.base_style, property, /*for_starting_style=*/false);
  }
  return after_change_style_ ? *after_change_style_ : change_.base_style;
}

bool CssTransitions::Calculator::HasAnimatingAncestor() {
  if (!has_animating_ancestor_) {
    has_animating_ancestor_ = false;
    for (const Element* ancestor = Parent(); ancestor;
         ancestor = ancestor->FlatTreeParentElement()) {
      const CssAnimations* const animations = CssAnimationsOf(*ancestor);
      if (animations && animations->HasActiveProperties()) {
        has_animating_ancestor_ = true;
        break;
      }
    }
  }
  return *has_animating_ancestor_;
}

scoped_refptr<const ComputedStyle>
CssTransitions::Calculator::EnsureAfterChangeStyleIfNecessary(
    const ComputedStyle& base_style,
    const CssPropertyName& property,
    bool for_starting_style) const {
  const bool is_inherited = engine_.IsInherited(property);
  if (!is_inherited && !base_style.HasExplicitInheritance()) {
    return nullptr;
  }

  // The outermost one that is animated, and whether one of them animates the
  // property, whose value comes down to the element from there.
  Element* root = nullptr;
  bool is_needed = false;
  for (Element* ancestor = Parent(); ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    const ComputedStyle& style = *ancestor->ComputedStyleOf(engine_.Version());
    if (!is_needed && !ComputedValuesEqual(property, style, base_style)) {
      break;
    }
    const CssAnimations* const animations = CssAnimationsOf(*ancestor);
    if (animations && animations->HasActiveProperties()) {
      root = ancestor;
      is_needed |= animations->IsActiveProperty(property);
    }
    if (!is_needed && !is_inherited && !style.HasExplicitInheritance()) {
      break;
    }
  }
  return is_needed ? engine_.StyleWithoutAnimationsAround(
                         element_, transitions_.pseudo_id_, *root,
                         for_starting_style, change_.positioning)
                   : nullptr;
}

CssTransitions::CssTransitions(Element& element, PseudoId pseudo_id)
    : element_(&element), pseudo_id_(pseudo_id) {}

CssTransitions::~CssTransitions() = default;

void CssTransitions::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  running_.Trace(visitor);
}

void CssTransitions::CalculateUpdate(const StyleChange& change) {
  pending_update_ = nullptr;
  if (running_.empty() &&
      (!change.old_style || !change.base_style.Transitions())) {
    return;
  }
  auto update = std::make_unique<CssTransitionUpdate>();
  Calculator(*this, change, *update).Calculate();
  if (!update->IsEmpty()) {
    pending_update_ = std::move(update);
  }
}

bool CssTransitions::Has(const Animation& animation) const {
  for (size_t i = 0; i < running_.size(); ++i) {
    if (running_[i]->transition.Get() == &animation) {
      return true;
    }
  }
  return false;
}

bool CssTransitions::IsCancelledInUpdate(const Animation& animation) const {
  return pending_update_ &&
         std::ranges::any_of(
             pending_update_->cancelled.InOrder(), [&](const auto* entry) {
               return Find(entry->name)->transition.Get() == &animation;
             });
}

RunningCssTransition* CssTransitions::Find(
    const CssPropertyName& property) const {
  if (!properties_.Contains(property)) {
    return nullptr;
  }
  for (size_t i = 0; i < running_.size(); ++i) {
    if (running_[i]->property == property) {
      return running_[i];
    }
  }
  NOTREACHED();
}

RunningCssTransition* CssTransitions::Take(const CssPropertyName& property) {
  RunningCssTransition* const transition = Find(property);
  if (transition) {
    properties_.Erase(property);
    running_.EraseIf([transition](const RunningCssTransition* other) {
      return other == transition;
    });
  }
  return transition;
}

void CssTransitions::ApplyPendingUpdate() {
  if (!pending_update_) {
    return;
  }
  const std::unique_ptr<CssTransitionUpdate> update =
      std::move(pending_update_);
  // One that a script plays again counts as its own from then on.
  const auto downgrade = [](const CSSTransition& transition) {
    if (KeyframeEffect* const effect = transition.GetKeyframeEffect()) {
      effect->DowngradeToNormal();
    }
  };
  for (const auto* const entry : std::as_const(update->cancelled).InOrder()) {
    CSSTransition& transition = *Take(entry->name)->transition;
    transition.ClearOwningElement();
    transition.Cancel();
    downgrade(transition);
    transition.Update(TimingUpdateReason::kOnDemand);
  }
  for (const auto* const entry : std::as_const(update->finished).InOrder()) {
    // It may have been cancelled too.
    if (const RunningCssTransition* const running = Take(entry->name)) {
      downgrade(*running->transition);
    }
  }
  if (update->added.empty()) {
    return;
  }
  const uint64_t generation = element_->GetDocument()
                                  .GetDocumentAnimations()
                                  .IncrementTransitionGeneration();
  const auto added = update->added.InOrder();
  std::vector<CssPropertyName> properties;
  properties.reserve(added.size());
  for (const auto* const entry : added) {
    properties.push_back(entry->name);
  }
  const std::vector<size_t> places = PlacesInCompositeOrder(properties);
  for (size_t i = 0; i < added.size(); ++i) {
    Start(properties[i], generation, places[i], added[i]->value);
  }
}

void CssTransitions::Start(const CssPropertyName& property,
                           uint64_t generation,
                           size_t place,
                           CssTransitionUpdate::NewTransition& update) {
  DCHECK(!properties_.Contains(property));
  auto* const effect = KeyframeEffect::CreateForStyle(
      *element_, pseudo_id_, std::move(update.model), update.timing,
      KeyframeEffect::Priority::kTransition);
  AnimationEffect::EventDelegate* const delegate =
      CreateTransitionEventDelegate(*element_, pseudo_id_, property,
                                    /*old_delegate=*/nullptr);
  effect->SetEventDelegate(delegate);
  auto* const transition = bindings::MakeGarbageCollected<CSSTransition>(
      element_->GetDocument(), effect, *element_, pseudo_id_, generation, place,
      property);
  transition->PlayByStyle();
  transition->Update(TimingUpdateReason::kOnDemand);
  properties_.Set({property});
  running_.push_back(bindings::MakeGarbageCollected<RunningCssTransition>(
      *transition, property, update));
  // The events of its start are in the frame whose styles start it.
  delegate->OnEventCondition(*effect, effect->Calculated().phase);
}

void CssTransitions::Cancel() {
  pending_update_ = nullptr;
  // They stay the element's, should a script play one again.
  for (const auto* const entry : std::as_const(properties_).InOrder()) {
    Find(entry->name)->transition->Cancel();
  }
  running_.clear();
  properties_ = PropertySet();
}

AnimationEffect::EventDelegate* CreateTransitionEventDelegate(
    Element& target,
    PseudoId pseudo_id,
    const CssPropertyName& property,
    const AnimationEffect::EventDelegate* old_delegate) {
  return bindings::MakeGarbageCollected<TransitionEventDelegate>(
      target, pseudo_id, property,
      old_delegate && old_delegate->GetKind() == TransitionEventDelegate::kKind
          ? static_cast<const TransitionEventDelegate*>(old_delegate)
          : nullptr);
}

}  // namespace mitto
