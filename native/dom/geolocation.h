// Copyright (C) 2008, 2009, 2010, 2011 Apple Inc. All Rights Reserved.
// Copyright (C) 2009 Torch Mobile, Inc.
// Copyright 2010, The Android Open Source Project
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2007 Apple Inc. All rights reserved.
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
// Geolocation, navigator.geolocation, as Chrome answers a page whose profile
// has granted nothing: on a secure page Chrome's prompt waits for a person
// and gives no position, while each request's timeout runs, as Blink starts it
// before it asks; elsewhere every request fails at once with Blink's message
// that only secure origins are allowed.
//
// Upstream: third_party/blink/renderer/core/geolocation/geolocation.cc
// Upstream: third_party/blink/renderer/core/geolocation/geo_notifier.cc
// Upstream: third_party/blink/renderer/platform/weborigin/security_origin.cc

#ifndef MITTO_DOM_GEOLOCATION_H_
#define MITTO_DOM_GEOLOCATION_H_

#include <stddef.h>
#include <stdint.h>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class GeoNotifier;
class Window;

class Geolocation final : public bindings::ScriptWrappable {
 public:
  static Geolocation* Create();

  Geolocation();
  ~Geolocation() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void GetCurrentPositionForBindings(v8::Local<v8::Function> success_callback,
                                     v8::Local<v8::Function> error_callback,
                                     const bindings::PositionOptions& options);
  int32_t WatchPositionForBindings(v8::Local<v8::Function> success_callback,
                                   v8::Local<v8::Function> error_callback,
                                   const bindings::PositionOptions& options);
  void ClearWatch(int32_t watch_id);

  // How many requests wait on a timer that will end them: a timeout, or an
  // error reported from a task of its own. A request with no timeout ends only
  // once a person answers the prompt, so it counts for none.
  size_t TimerCount() const;

  // What a request's timer does once it fires.
  void Fire(GeoNotifier* notifier);

 private:
  void StartRequest(Window& window, GeoNotifier* notifier);
  // Whether the request of `notifier` has not ended.
  bool Has(const GeoNotifier& notifier) const;
  // Its requests go with its window's context.
  void ContextDestroyed();
  void Remove(GeoNotifier* notifier);

  // The requests, one-shots and watches alike, in a list on the heap, as
  // EventTarget keeps its listeners.
  cppgc::Member<GeoNotifier> first_;
  int32_t last_watch_id_ = 0;
  bool observes_context_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_GEOLOCATION_H_
