// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Navigation Timing's legacy PerformanceNavigation, performance.navigation:
// the navigation's type, which for a Page is always a navigation, as a typed
// URL is, and how many redirects it followed, none if one went to another
// origin.
//
// Upstream: third_party/blink/renderer/core/timing/performance_navigation.h
// Upstream: third_party/blink/renderer/core/timing/performance_navigation.cc

#ifndef MITTO_DOM_PERFORMANCE_NAVIGATION_H_
#define MITTO_DOM_PERFORMANCE_NAVIGATION_H_

#include <stdint.h>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class DocumentLoadTiming;

class PerformanceNavigation final : public bindings::ScriptWrappable {
 public:
  explicit PerformanceNavigation(DocumentLoadTiming* timing);
  ~PerformanceNavigation() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint16_t Type() const;
  uint16_t RedirectCount() const;
  v8::Local<v8::Object> ToJSONForBinding() const;

 private:
  const cppgc::Member<DocumentLoadTiming> timing_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_NAVIGATION_H_
