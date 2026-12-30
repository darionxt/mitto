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

#include "mitto/dom/animation/keyframe_effect.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/containers/fixed_flat_set.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_keyframe_effect.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/css_keyframes.h"
#include "mitto/dom/animation/effect_input.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/dom/animation/element_animations.h"
#include "mitto/dom/animation/keyframe.h"
#include "mitto/dom/animation/timing_calculations.h"
#include "mitto/dom/animation/timing_input.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_image.h"
#include "mitto/layout/svg/layout_svg_shape.h"
#include "mitto/layout/svg/layout_svg_transformable_container.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_pseudo_id.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

bool IsTransformProperty(const CssPropertyName& property) {
  switch (property.id()) {
    case CssPropertyId::kRotate:
    case CssPropertyId::kScale:
    case CssPropertyId::kTransform:
    case CssPropertyId::kTranslate:
      return true;
    default:
      return false;
  }
}

// IsPartOfSVGResource() of Blink's compositor_animations.cc: whether the box is
// of an element that others refer to, or in one. Those are never painted
// themselves.
bool IsPartOfSvgResource(const LayoutObject& layout_object) {
  static constexpr auto kResources =
      base::MakeFixedFlatSet<std::u16string_view>(
          {u"clipPath", u"filter", u"linearGradient", u"marker", u"mask",
           u"pattern", u"radialGradient"});
  for (const LayoutObject* object = &layout_object;
       object && object->IsSVGChild(); object = object->Parent()) {
    if (object->IsSVGHiddenContainer() &&
        kResources.contains(object->GetElement()->LocalName())) {
      return true;
    }
  }
  return false;
}

// LayoutObject::TransformAffectsVectorEffect(), which Blink's layout keeps:
// whether the strokes of a shape or a text in it stay as wide as they are when
// it is transformed.
bool TransformAffectsVectorEffect(const LayoutObject& target) {
  const LayoutObject* object = target.IsSVGChild() ? &target : nullptr;
  while (object) {
    const auto* const shape = DynamicTo<LayoutSVGShape>(object);
    if (shape && shape->HasNonScalingStroke()) {
      return true;
    }
    // LayoutSVGText::UpdateTransformAffectsVectorEffect()
    if ((object->IsSVGText() || object->IsSVGInline()) &&
        object->Style().VectorEffect() == EVectorEffect::kNonScalingStroke) {
      return true;
    }
    // Nor does what HTML in it has count.
    object = object->IsSVGHiddenContainer() || !object->IsSVGChild()
                 ? object->NextInPreOrderAfterChildren(&target)
                 : object->NextInPreOrder(&target);
  }
  return false;
}

// CompositorAnimations::CheckCanStartTransformAnimationOnCompositorForSVG()
bool CanTransformSvgOnCompositor(const LayoutObject& layout_object) {
  const auto* const container =
      DynamicTo<LayoutSVGTransformableContainer>(&layout_object);
  return layout_object.Style().EffectiveZoom() == 1 &&
         !(container && container->HasAdditionalTransform()) &&
         !TransformAffectsVectorEffect(layout_object);
}

// Whether the compositor can change a property of the box in the first place.
bool IsPropertyForCompositor(const CssPropertyName& property,
                             const LayoutObject& layout_object) {
  if (property.id() == CssPropertyId::kOpacity) {
    return true;
  }
  // LayoutObject::IsTransformApplicable()
  if (!IsTransformProperty(property) || layout_object.IsLayoutInline()) {
    return false;
  }
  return !layout_object.IsSVG() ||
         (property.id() == CssPropertyId::kTransform &&
          CanTransformSvgOnCompositor(layout_object));
}

// Whether nothing of what is in a box is painted: in what SVG never draws, in
// an svg without a size or with an empty viewBox, in an empty scroller, and in
// what `content-visibility` hides.
bool HidesContent(const LayoutObject& object) {
  if (object.IsSVGHiddenContainer() ||
      object.ChildPaintBlockedByDisplayLock()) {
    return true;
  }
  if ((object.IsSVGRoot() || object.IsSVGViewportContainer()) &&
      static_cast<const SVGViewportContainerElement*>(object.GetElement())
          ->HasEmptyViewBox()) {
    return true;
  }
  const auto* const box = DynamicTo<LayoutBox>(&object);
  return box && (box->IsScrollContainer() || box->IsSVGRoot()) &&
         box->StitchedSize().IsEmpty();
}

// Whether a visible box of its own, without its content, is painted.
bool PaintsItself(const LayoutObject& object) {
  // SVGShapePainter::Paint()
  if (const auto* const shape = DynamicTo<LayoutSVGShape>(&object)) {
    return !shape->IsShapeEmpty() &&
           (!shape->DecoratedBoundingBox().IsEmpty() ||
            shape->Style().HasOutline());
  }
  if (object.Style().HasOutline()) {
    return true;
  }
  // SVGImagePainter::Paint()
  if (const auto* const image = DynamicTo<LayoutSVGImage>(&object)) {
    return image->ImageResource()->HasImage() &&
           !image->DecoratedBoundingBox().IsEmpty();
  }
  if (const auto* const box = DynamicTo<LayoutBox>(&object)) {
    return !box->StitchedSize().IsEmpty() && !box->IsTableRow() &&
           !box->IsTableSection();
  }
  return object.IsText() && object.HasInlineFragments();
}

// Whether `model` has a property with values for which MayLockDisplay() of the
// CSS parser holds.
bool MayLockDisplay(const KeyframeEffectModel& model) {
  return std::ranges::any_of(
      model.Properties(), [](const CssPropertyName& property) {
        switch (property.id()) {
          case CssPropertyId::kContentVisibility:
          case CssPropertyId::kContainIntrinsicWidth:
          case CssPropertyId::kContainIntrinsicHeight:
          case CssPropertyId::kContainIntrinsicInlineSize:
          case CssPropertyId::kContainIntrinsicBlockSize:
            return true;
          default:
            return false;
        }
      });
}

// The pseudo-element that `selector` names, whose text becomes the canonical
// one, or nullopt with a SyntaxError pending.
// https://drafts.csswg.org/web-animations-1/#dom-keyframeeffect-pseudoelement
std::optional<PseudoId> ParsePseudoElement(
    std::u16string& selector,
    bindings::ExceptionState& exception_state) {
  PseudoId pseudo_id = kPseudoIdNone;
  if (selector.starts_with(u':')) {
    const CssPseudoElementArgument parsed = ParseCssPseudoElement(
        selector,
        bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
    if (parsed.is_valid) {
      pseudo_id = PseudoIdOfSelector(parsed.type);
    }
  }
  if (pseudo_id == kPseudoIdNone) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({base::UTF16ToUTF8(selector),
                      " is a syntactically invalid pseudo-element"}));
    return std::nullopt;
  }
  if (!selector.starts_with(u"::")) {
    selector.insert(0, u":");
  }
  selector = base::ToLowerASCII(selector);
  return pseudo_id;
}

}  // namespace

// static
KeyframeEffect* KeyframeEffect::Create(
    Element* target,
    v8::Local<v8::Object> keyframes,
    const std::optional<bindings::UnrestrictedDoubleOrKeyframeEffectOptions>&
        options,
    bindings::ExceptionState& exception_state) {
  Timing timing;
  CompositeOperation composite = CompositeOperation::kReplace;
  std::optional<std::u16string> pseudo_element;
  PseudoId pseudo_id = kPseudoIdNone;
  if (options) {
    const std::optional<Timing> parsed = TimingFromOptions(
        *options, target ? &target->GetDocument() : nullptr, exception_state);
    if (!parsed) {
      return nullptr;
    }
    timing = *parsed;
    if (const auto* const effect_options =
            std::get_if<bindings::KeyframeEffectOptions>(&*options)) {
      composite = *CompositeOperationFromName(effect_options->composite);
      pseudo_element = effect_options->pseudo_element;
      if (pseudo_element) {
        const std::optional<PseudoId> parsed_id =
            ParsePseudoElement(*pseudo_element, exception_state);
        if (!parsed_id) {
          return nullptr;
        }
        pseudo_id = *parsed_id;
      }
    }
  }

  std::optional<KeyframeVector> frames = ParseKeyframesArgument(
      v8::Isolate::GetCurrent(), target, keyframes, exception_state);
  if (!frames) {
    return nullptr;
  }
  auto* const effect = bindings::MakeGarbageCollected<KeyframeEffect>(
      target,
      std::make_unique<KeyframeEffectModel>(std::move(*frames), composite),
      timing);
  effect->pseudo_element_ = std::move(pseudo_element);
  effect->RefreshTarget(target, pseudo_id);
  return effect;
}

// static
KeyframeEffect* KeyframeEffect::Create(
    KeyframeEffect* source,
    bindings::ExceptionState& exception_state) {
  auto* const effect = bindings::MakeGarbageCollected<KeyframeEffect>(
      source->Target(), source->model_->Clone(), source->SpecifiedTiming());
  effect->pseudo_element_ = source->pseudo_element_;
  effect->RefreshTarget(source->Target(), source->pseudo_id_);
  return effect;
}

// static
KeyframeEffect* KeyframeEffect::CreateForStyle(
    Element& target,
    PseudoId pseudo_id,
    std::unique_ptr<KeyframeEffectModel> model,
    const Timing& timing,
    Priority priority) {
  auto* const effect = bindings::MakeGarbageCollected<KeyframeEffect>(
      &target, std::move(model), timing);
  effect->priority_ = priority;
  if (pseudo_id != kPseudoIdNone) {
    effect->pseudo_element_ = std::u16string(PseudoElementTagName(pseudo_id));
    effect->pseudo_id_ = pseudo_id;
    effect->effect_target_ = target.GetPseudoElement(pseudo_id);
  }
  return effect;
}

KeyframeEffect::KeyframeEffect(Element* target,
                               std::unique_ptr<KeyframeEffectModel> model,
                               const Timing& timing)
    : AnimationEffect(timing),
      target_(target),
      effect_target_(target),
      model_(std::move(model)) {
  DCHECK(model_);
}

KeyframeEffect::~KeyframeEffect() = default;

const bindings::WrapperTypeInfo* KeyframeEffect::GetWrapperTypeInfo() const {
  return &bindings::V8KeyframeEffect::kWrapperTypeInfo;
}

void KeyframeEffect::Trace(cppgc::Visitor* visitor) const {
  AnimationEffect::Trace(visitor);
  visitor->Trace(target_);
  visitor->Trace(effect_target_);
}

void KeyframeEffect::SetTarget(Element* target) {
  RefreshTarget(target, pseudo_id_);
}

void KeyframeEffect::SetPseudoElement(
    const std::optional<std::u16string>& pseudo_element,
    bindings::ExceptionState& exception_state) {
  std::optional<std::u16string> selector = pseudo_element;
  PseudoId pseudo_id = kPseudoIdNone;
  if (selector) {
    const std::optional<PseudoId> parsed =
        ParsePseudoElement(*selector, exception_state);
    if (!parsed) {
      return;
    }
    pseudo_id = *parsed;
  }
  pseudo_element_ = std::move(selector);
  RefreshTarget(target_.Get(), pseudo_id);
}

std::u16string KeyframeEffect::Composite() const {
  return std::u16string(CompositeOperationName(model_->Composite()));
}

void KeyframeEffect::SetComposite(const std::u16string& composite) {
  model_->SetComposite(*CompositeOperationFromName(composite));
  ClearEffects();
  InvalidateAndNotifyOwner();
}

void KeyframeEffect::SetModel(std::unique_ptr<KeyframeEffectModel> model) {
  DCHECK(!ignores_css_keyframes_);
  model_ = std::move(model);
  needs_sample_ = true;
}

std::vector<v8::Local<v8::Value>> KeyframeEffect::GetKeyframes() {
  if (const Animation* const animation = GetAnimation()) {
    animation->FlushPendingUpdates();
  }
  KeyframeVector css_keyframes;
  const bool is_css = model_->IsCss() && !ignores_css_keyframes_;
  if (is_css) {
    css_keyframes = GetComputedCssKeyframes(*model_, target_.Get(), pseudo_id_);
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  std::vector<v8::Local<v8::Value>> keyframes;
  for (const std::unique_ptr<Keyframe>& keyframe :
       is_css ? css_keyframes : model_->Frames()) {
    Keyframe::ScriptMembers members;
    keyframe->AddScriptMembers(isolate, target_.Get(), members);
    members.emplace_back("computedOffset",
                         v8::Number::New(isolate, keyframe->ComputedOffset()));
    keyframes.push_back(PlainObject(isolate, {members.begin(), members.end()}));
  }
  return keyframes;
}

void KeyframeEffect::SetKeyframes(v8::Local<v8::Object> keyframes,
                                  bindings::ExceptionState& exception_state) {
  std::optional<KeyframeVector> frames = ParseKeyframesArgument(
      v8::Isolate::GetCurrent(), target_.Get(), keyframes, exception_state);
  if (!frames) {
    return;
  }
  ignores_css_keyframes_ = true;
  model_->SetFrames(std::move(*frames));
  ClearEffects();
  InvalidateAndNotifyOwner();
}

void KeyframeEffect::Attach(Animation& animation) {
  AnimationEffect::Attach(animation);
  AttachTarget();
}

void KeyframeEffect::Detach() {
  DetachTarget();
  AnimationEffect::Detach();
}

bool KeyframeEffect::NeedsFrames(bool is_hidden) {
  if (!effect_target_) {
    return true;
  }
  const std::vector<CssPropertyName> properties = model_->ChangingProperties();
  if (is_hidden) {
    return !properties.empty();
  }
  if (const LayoutObject* const box = effect_target_->GetLayoutObject()) {
    // LocalFrameView::ForceCommitCriteria(): each step of a transform on the
    // compositor has a frame of the page while a box goes by an anchor that one
    // moves. That one asks for them while it plays, and none that runs beside
    // it does.
    return !properties.empty() &&
           (!CanStartOnCompositor() ||
            (box->MayContainAnchor() &&
             std::ranges::any_of(properties, &IsTransformProperty) &&
             effect_target_->GetDocument()
                 .HasRunningAnchorTransformAnimation()));
  }
  // What the compositor can't do is reason enough for them without a box too.
  return !std::ranges::all_of(properties, [](const CssPropertyName& property) {
    return property.id() == CssPropertyId::kOpacity ||
           IsTransformProperty(property);
  });
}

// CompositorAnimations::CheckCanStartAnimationOnCompositor()
bool KeyframeEffect::IsForCompositor() const {
  const LayoutObject* const layout_object =
      effect_target_ ? effect_target_->GetLayoutObject() : nullptr;
  const Timing::NormalizedTiming& timing = NormalizedTiming();
  if (!layout_object || !timing.end_delay.is_zero() ||
      timing.iteration_duration.is_zero() ||
      timing.iteration_duration.is_max() ||
      SpecifiedTiming().iteration_count == 0) {
    return false;
  }
  const std::vector<CssPropertyName> properties = model_->ChangingProperties();
  return !properties.empty() && !IsPartOfSvgResource(*layout_object) &&
         std::ranges::all_of(properties,
                             [layout_object](const CssPropertyName& property) {
                               return IsPropertyForCompositor(property,
                                                              *layout_object);
                             }) &&
         std::ranges::none_of(
             model_->Frames(), [this](const std::unique_ptr<Keyframe>& frame) {
               return frame->Composite().value_or(model_->Composite()) !=
                      CompositeOperation::kReplace;
             });
}

// PaintArtifactCompositor::HasComposited(): the compositor has a node for the
// box only if something is painted in it. That is each visible box with a size,
// which PaintController::RecordHitTestData() notes for the hit tests, but for
// the rows and sections of a table, and each shape of SVG with an area or a
// stroke. A box too far outside of the viewport to be painted counts here.
bool KeyframeEffect::IsTargetPainted() const {
  const LayoutObject* const target = effect_target_->GetLayoutObject();
  if (IsInOpenHiddenContent(*effect_target_)) {
    return false;
  }
  // HTML in a <foreignObject> is in what is around that too.
  for (const LayoutObject* object = target; object && object->Parent();
       object = object->Parent()) {
    if (object->IsSVGChild() && HidesContent(*object->Parent())) {
      return false;
    }
  }
  const LayoutObject* object = target;
  while (object) {
    if (object->Style().Visibility() == EVisibility::kVisible &&
        PaintsItself(*object)) {
      return true;
    }
    object = HidesContent(*object) ? object->NextInPreOrderAfterChildren(target)
                                   : object->NextInPreOrder(target);
  }
  return false;
}

void KeyframeEffect::RefreshTarget(Element* target, PseudoId pseudo_id) {
  Element* effect_target = target;
  if (target && pseudo_id != kPseudoIdNone) {
    if (target->IsConnected()) {
      // Pseudo-elements are made along with the boxes.
      target->GetDocument().UpdateStyleAndLayoutTree();
    }
    effect_target = target->GetPseudoElement(pseudo_id);
  }
  if (target_ == target && pseudo_id_ == pseudo_id &&
      effect_target_ == effect_target) {
    return;
  }
  DetachTarget();
  target_ = target;
  pseudo_id_ = pseudo_id;
  effect_target_ = effect_target;
  if (target && !target->GetDocument().MayLockDisplay() &&
      MayLockDisplay(*model_)) {
    // The keyframes were parsed for another document.
    target->GetDocument().DidNameDisplayLock();
  }
  AttachTarget();
  InvalidateAndNotifyOwner();
}

Element* KeyframeEffect::StyledElement() const {
  // No element stands for the other pseudo-elements, such as `::first-line`,
  // whose effects the target has.
  return std::ranges::contains(kElementChildPseudoOrder, pseudo_id_)
             ? effect_target_.Get()
             : target_.Get();
}

void KeyframeEffect::AttachTarget() {
  if (Element* const element = StyledElement(); element && GetAnimation()) {
    element->EnsureElementAnimations().DidAttachEffect(*this);
    // The style also says which properties an animation of the element has.
    InvalidateTargetStyle();
  }
}

void KeyframeEffect::DetachTarget() {
  ClearEffects();
  if (Element* const element = StyledElement(); element && GetAnimation()) {
    element->EnsureElementAnimations().DidDetachEffect(*this);
  }
}

void KeyframeEffect::SetLogicalPropertyResolutionContext(
    WritingDirectionMode writing_direction) {
  DCHECK(!interpolations_.empty());
  if (model_->SetLogicalPropertyResolutionContext(writing_direction)) {
    interpolations_ = model_->Sample(sampled_progress_, sampled_direction_);
  }
}

scoped_refptr<const ComputedStyle> KeyframeEffect::StyleToCommit() {
  // One whose animation was cancelled after that has no progress.
  const bool is_applied_for_now =
      GetAnimation()->IsReplaceStateRemoved() && LastCalculated().is_in_effect;
  if (is_applied_for_now) {
    // The update of the styles passed it by.
    if (const ComputedStyle* const current = target_->GetComputedStyle()) {
      model_->SetLogicalPropertyResolutionContext(
          current->GetWritingDirection());
    }
    ApplyEffects();
  }
  scoped_refptr<const ComputedStyle> style =
      target_->GetDocument().GetStyleEngine()->StyleForInterpolations(
          *target_, kPseudoIdNone,
          target_->EnsureElementAnimations().ActiveInterpolationsOf(
              kPseudoIdNone, /*last=*/this));
  if (is_applied_for_now) {
    ClearEffects();
  }
  return style;
}

void KeyframeEffect::ApplyEffects() {
  const Timing::CalculatedTiming& calculated = LastCalculated();
  DCHECK(calculated.is_in_effect);
  Element* const element = StyledElement();
  if (!element) {
    return;
  }
  const double progress = *calculated.progress;
  const TimingFunction::LimitDirection direction = LimitDirectionForPhase(
      calculated.phase, calculated.is_current_direction_forward);
  const bool is_applied = !interpolations_.empty();
  if (is_applied && !needs_sample_ && progress == sampled_progress_ &&
      direction == sampled_direction_) {
    return;
  }
  needs_sample_ = false;
  interpolations_ = model_->Sample(progress, direction);
  sampled_progress_ = progress;
  sampled_direction_ = direction;
  if (is_applied == interpolations_.empty()) {
    if (is_applied) {
      element->EnsureElementAnimations().Remove(*this);
    } else {
      element->EnsureElementAnimations().Add(*this);
    }
  }
  InvalidateTargetStyle();
}

void KeyframeEffect::ClearEffects() {
  if (interpolations_.empty()) {
    return;
  }
  interpolations_.clear();
  StyledElement()->EnsureElementAnimations().Remove(*this);
  InvalidateTargetStyle();
  Invalidate();
}

void KeyframeEffect::InvalidateTargetStyle() {
  // Without one no style is up to date yet. While it has the animations do what
  // they do in the styles that it has just made, these stay so.
  StyleEngine* const engine = target_->GetDocument().GetStyleEngine();
  if (engine && !engine->IsApplyingAnimations()) {
    engine->DidAnimate(*target_);
    target_->GetDocument().DidAnimateStyle();
  }
}

void KeyframeEffect::UpdateChildrenAndEffects() {
  if (!model_->HasFrames()) {
    return;
  }
  if (LastCalculated().is_in_effect &&
      !GetAnimation()->IsReplaceStateRemoved()) {
    ApplyEffects();
  } else {
    ClearEffects();
  }
}

AnimationTimeDelta KeyframeEffect::CalculateTimeToEffectChange(
    bool forwards,
    std::optional<AnimationTimeDelta> local_time) const {
  const AnimationTimeDelta start_time = NormalizedTiming().start_delay;
  const AnimationTimeDelta end_time_minus_end_delay =
      start_time + NormalizedTiming().active_duration;
  const AnimationTimeDelta end_time =
      end_time_minus_end_delay + NormalizedTiming().end_delay;
  const AnimationTimeDelta after_time =
      std::min(end_time_minus_end_delay, end_time);

  const Timing::Phase phase = LastCalculated().phase;
  DCHECK(local_time || phase == Timing::Phase::kNone);
  switch (phase) {
    case Timing::Phase::kNone:
      return AnimationTimeDelta::Max();
    case Timing::Phase::kBefore:
      if (!forwards) {
        // A reversed animation with a start delay needs one more tick for its
        // finished promise.
        return start_time > *local_time
                   ? std::max(*local_time, AnimationTimeDelta())
                   : AnimationTimeDelta::Max();
      }
      return std::max(start_time - *local_time, AnimationTimeDelta());
    case Timing::Phase::kActive: {
      AnimationTimeDelta time_to_iteration = AnimationTimeDelta::Max();
      if (RequiresIterationEvents()) {
        const AnimationTimeDelta time_to_next =
            LastCalculated().time_to_next_iteration;
        time_to_iteration =
            forwards
                ? time_to_next
                : std::max(NormalizedTiming().iteration_duration - time_to_next,
                           AnimationTimeDelta());
      }
      return std::min(
          forwards ? after_time - *local_time
                   : std::max(*local_time - start_time, AnimationTimeDelta()),
          time_to_iteration);
    }
    case Timing::Phase::kAfter:
      DCHECK(GreaterThanOrEqualToWithinTimeTolerance(*local_time, after_time));
      if (forwards) {
        // One with an end delay needs one more tick at its end, for its finish
        // event.
        return end_time > *local_time ? end_time - *local_time
                                      : AnimationTimeDelta::Max();
      }
      return std::max(*local_time - after_time, AnimationTimeDelta());
  }
  NOTREACHED();
}

}  // namespace mitto
