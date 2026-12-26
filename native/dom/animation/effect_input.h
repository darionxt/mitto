// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2017 Google Inc. All rights reserved.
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
// The keyframes that a page passes, in either of their forms.
//
// Upstream: third_party/blink/renderer/core/animation/effect_input.h
// Upstream: third_party/blink/renderer/core/animation/effect_input.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_binding_for_core.cc

#ifndef MITTO_DOM_ANIMATION_EFFECT_INPUT_H_
#define MITTO_DOM_ANIMATION_EFFECT_INPUT_H_

#include <optional>

#include "mitto/dom/animation/keyframe_effect_model.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Element;

// The keyframes that `keyframes` gives for `target`, or nullopt with an
// exception pending. An empty handle stands for null, and `target` may be null.
// https://drafts.csswg.org/web-animations-1/#processing-a-keyframes-argument
std::optional<KeyframeVector> ParseKeyframesArgument(
    v8::Isolate* isolate,
    Element* target,
    v8::Local<v8::Object> keyframes,
    bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_EFFECT_INPUT_H_
