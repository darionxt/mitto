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
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/style/interpolation/interpolation.h"

namespace mitto {

ElementAnimations::ElementAnimations() = default;

ElementAnimations::~ElementAnimations() = default;

void ElementAnimations::Trace(cppgc::Visitor* visitor) const {
  effects_.Trace(visitor);
}

void ElementAnimations::DidAttachEffect() {
  ++attached_effect_count_;
}

void ElementAnimations::DidDetachEffect() {
  DCHECK_GT(attached_effect_count_, 0u);
  --attached_effect_count_;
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

ActiveInterpolations ElementAnimations::ActiveInterpolationsOf(
    PseudoId pseudo_id,
    const KeyframeEffect* last) const {
  std::vector<KeyframeEffect*> effects = effects_.ToStdVector();
  std::erase_if(effects, [pseudo_id](const KeyframeEffect* effect) {
    return effect->TargetPseudoId() != pseudo_id;
  });
  std::ranges::sort(effects, &Animation::HasLowerCompositeOrdering,
                    &KeyframeEffect::GetAnimation);
  ActiveInterpolations result;
  for (const KeyframeEffect* const effect : effects) {
    for (const Interpolation& interpolation : effect->Interpolations()) {
      result.Add(interpolation);
    }
    // As in Blink, one that does nothing now is not among them, and then those
    // above it count too.
    if (effect == last) {
      break;
    }
  }
  return result;
}

}  // namespace mitto
