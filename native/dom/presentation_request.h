// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The Presentation API's PresentationRequest, as Chrome answers a page whose
// browser finds no display to present to: the constructor's checks of the
// URLs, an availability that stays false, and no presentation to reconnect
// to. start(), which needs a user's activation, is a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/presentation/presentation_request.cc
// Upstream: third_party/blink/renderer/modules/presentation/presentation_availability_state.cc
// Upstream: third_party/blink/renderer/modules/presentation/presentation_connection_callbacks.cc
// Upstream: third_party/blink/renderer/core/loader/mixed_content_checker.cc

#ifndef MITTO_DOM_PRESENTATION_REQUEST_H_
#define MITTO_DOM_PRESENTATION_REQUEST_H_

#include <string>
#include <vector>

#include "mitto/bindings/exception_state.h"
#include "mitto/dom/event_target.h"
#include "url/gurl.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class PresentationAvailability;

class PresentationRequest final : public EventTarget {
 public:
  static PresentationRequest* Create(const std::u16string& url,
                                     bindings::ExceptionState& exception_state);
  static PresentationRequest* Create(const std::vector<std::u16string>& urls,
                                     bindings::ExceptionState& exception_state);

  explicit PresentationRequest(std::vector<GURL> urls);
  ~PresentationRequest() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Promise> Reconnect(const std::u16string& id,
                                   bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> GetAvailability(
      bindings::ExceptionState& exception_state);

 private:
  const std::vector<GURL> urls_;
  // The same object for each call, made by the first.
  cppgc::Member<PresentationAvailability> availability_;
  // Whether the browser has answered the first request of the availability,
  // after which a request settles at once.
  bool availability_known_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_PRESENTATION_REQUEST_H_
