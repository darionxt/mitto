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

#include "mitto/dom/heap_vector.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class KeyframeEffect;

// The animations of an element. A pseudo-element that is an element here has
// one of its own, as in Blink, and the others, such as `::placeholder`, share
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
  void DidAttachEffect();
  void DidDetachEffect();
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

  // EffectStack::ActiveInterpolations(): what the effects do to the element, or
  // to its pseudo-element `pseudo_id` that is not kPseudoIdNone. With `last`,
  // those above that one do not count. It holds until an effect changes.
  ActiveInterpolations ActiveInterpolationsOf(
      PseudoId pseudo_id,
      const KeyframeEffect* last = nullptr) const;

 private:
  HeapVector<KeyframeEffect> effects_;
  size_t attached_effect_count_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ELEMENT_ANIMATIONS_H_
