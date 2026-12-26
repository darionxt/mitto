// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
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

#include "mitto/dom/animation/css_transition.h"

#include <compare>
#include <utility>

#include "base/check.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_css_transition.h"
#include "mitto/dom/animation/css_transitions.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"

namespace mitto {

CSSTransition::CSSTransition(Document& document,
                             AnimationEffect* effect,
                             Element& owning_element,
                             PseudoId pseudo_id,
                             uint64_t generation,
                             CssPropertyName property)
    : Animation(document, document.Timeline(), effect),
      owning_element_(&owning_element),
      pseudo_id_(pseudo_id),
      generation_(generation),
      property_(std::move(property)) {}

CSSTransition::~CSSTransition() = default;

const bindings::WrapperTypeInfo* CSSTransition::GetWrapperTypeInfo() const {
  return &bindings::V8CSSTransition::kWrapperTypeInfo;
}

void CSSTransition::Trace(cppgc::Visitor* visitor) const {
  Animation::Trace(visitor);
  visitor->Trace(owning_element_);
}

std::u16string CSSTransition::PlayState() const {
  FlushPendingUpdates();
  return Animation::PlayState();
}

bool CSSTransition::Pending() const {
  FlushPendingUpdates();
  return Animation::Pending();
}

void CSSTransition::PlayByStyle() {
  PlayWithoutException(AutoRewind::kEnabled);
}

// static
bool CSSTransition::HasLowerCompositeOrdering(const CSSTransition& left,
                                              const CSSTransition& right) {
  Element* const left_element = left.owning_element_.Get();
  Element* const right_element = right.owning_element_.Get();
  DCHECK(left_element && right_element);
  const std::weak_ordering owners = CompareOwners(
      *left_element, left.pseudo_id_, *right_element, right.pseudo_id_);
  if (owners != std::weak_ordering::equivalent) {
    return owners < 0;
  }
  if (left.generation_ != right.generation_) {
    return left.generation_ < right.generation_;
  }
  return base::UTF16ToUTF8(left.TransitionProperty()) <
         base::UTF16ToUTF8(right.TransitionProperty());
}

const CSSTransition* CSSTransition::AsCssTransition() const {
  return this;
}

Element* CSSTransition::OwningElement() const {
  return owning_element_.Get();
}

void CSSTransition::FlushPendingUpdates() const {
  GetDocument().UpdateStyleAndLayoutTree();
}

bool CSSTransition::IsEventDispatchAllowed() const {
  // https://drafts.csswg.org/css-transitions-2/#event-dispatch
  return owning_element_ && Animation::IsEventDispatchAllowed();
}

AnimationEffect::EventDelegate* CSSTransition::CreateEventDelegate(
    Element& target,
    const AnimationEffect::EventDelegate& old_delegate) {
  return CreateTransitionEventDelegate(target, pseudo_id_, property_,
                                       &old_delegate);
}

}  // namespace mitto
