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
// The effects that animate an element and its pseudo-elements: the effect
// stacks of Web Animations.
//
// Upstream: third_party/blink/renderer/core/animation/effect_stack.h
// Upstream: third_party/blink/renderer/core/animation/effect_stack.cc
// Upstream: third_party/blink/renderer/core/animation/element_animations.h
// Upstream: third_party/blink/renderer/core/animation/element_animations.cc

#ifndef MITTO_DOM_ANIMATION_ELEMENT_ANIMATIONS_H_
#define MITTO_DOM_ANIMATION_ELEMENT_ANIMATIONS_H_

#include <stddef.h>

#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyleBuilder;
class CssAnimations;
class Element;

// The animations of an element. A pseudo-element that is an element here has
// one of its own, as in Blink, and the others, such as `::first-line`, share
// that of the element that they are of.
class ElementAnimations final
    : public cppgc::GarbageCollected<ElementAnimations> {
 public:
  ElementAnimations();
  ElementAnimations(const ElementAnimations&) = delete;
  ElementAnimations& operator=(const ElementAnimations&) = delete;
  ~ElementAnimations();

  void Trace(cppgc::Visitor* visitor) const;

  // An animation's effect comes to the element or leaves it, whether it does
  // something to it now or not. One that the garbage collector takes goes on
  // counting.
  void DidAttachEffect(KeyframeEffect& effect);
  void DidDetachEffect(KeyframeEffect& effect);
  bool IsEmpty() const { return attached_effect_count_ == 0; }

  // An effect is here while it has interpolations for the element, which keeps
  // it alive, as one that has ended may go on filling.
  void Add(KeyframeEffect& effect);
  void Remove(KeyframeEffect& effect);

  // Whether one does something to the element, or to its pseudo-element
  // `pseudo_id` that is not kPseudoIdNone.
  bool HasEffectsOn(PseudoId pseudo_id) const;
  // The style of what those are on, which is being made, has its text run in
  // `writing_direction`, which says what their logical properties are.
  void SetWritingDirection(PseudoId pseudo_id,
                           WritingDirectionMode writing_direction);

  // EffectStack::ActiveInterpolations(): what the effects but for those of
  // transitions do to the element, or to its pseudo-element `pseudo_id` that is
  // not kPseudoIdNone. With `last`, those above that one do not count, which is
  // all of them where that one is of a transition. With
  // `css_animations`, whose update is pending, they do so once that is applied.
  // It holds until an effect or the update changes.
  ActiveInterpolations ActiveInterpolationsOf(
      PseudoId pseudo_id,
      const KeyframeEffect* last = nullptr,
      const CssAnimations* css_animations = nullptr) const;
  // Adds what the transitions do, in the same way.
  void AddTransitionsTo(PseudoId pseudo_id,
                        const CssAnimations* css_animations,
                        ActiveInterpolations& interpolations) const;

  // CSSAnimations::UpdateAnimationFlags(): has `builder`, the style of those,
  // say which properties an animation has that is under way or about to be, as
  // the boxes go by some of them. `css_animations` is the same.
  void SetAnimationFlags(PseudoId pseudo_id,
                         const CssAnimations* css_animations,
                         ComputedStyleBuilder& builder) const;

  // The CSS animations of the element, or of its pseudo-element that is not
  // kPseudoIdNone, or null. Those are here even for one with an element, which
  // is made only once its style is.
  CssAnimations* GetCssAnimations(PseudoId pseudo_id) const;
  CssAnimations& EnsureCssAnimations(Element& element, PseudoId pseudo_id);

 private:
  // Those of `effects_` on `pseudo_id` that the pending update of
  // `css_animations`, which may be null, leaves as they are, from the lowest
  // one up.
  HeapValueVector<cppgc::Member<KeyframeEffect>> SortedEffects(
      PseudoId pseudo_id,
      const CssAnimations* css_animations) const;

  HeapVector<KeyframeEffect> effects_;
  WeakHeapVector<KeyframeEffect> attached_effects_;
  size_t attached_effect_count_ = 0;
  HeapVector<CssAnimations> css_animations_;
};

// Element::HasAnimations() of the pseudo-element of `element`, if it is there:
// whether an animation plays on it, or is about to by its style.
bool HasPseudoElementAnimations(const Element& element, PseudoId pseudo_id);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ELEMENT_ANIMATIONS_H_
