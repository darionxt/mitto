// Copyright (C) 2016 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// Upstream: third_party/blink/renderer/core/events/security_policy_violation_event.cc

#include "mitto/dom/security_policy_violation_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_security_policy_violation_event.h"

namespace mitto {

namespace {

// What Blink's constructor gives the base event whatever the init says: it
// bubbles, is composed and cannot be canceled.
bindings::SecurityPolicyViolationEventInit AsBlinkEvent(
    bindings::SecurityPolicyViolationEventInit init) {
  init.bubbles = true;
  init.cancelable = false;
  init.composed = true;
  return init;
}

}  // namespace

// static
SecurityPolicyViolationEvent* SecurityPolicyViolationEvent::Create(
    const std::u16string& type) {
  return Create(type, bindings::SecurityPolicyViolationEventInit());
}

// static
SecurityPolicyViolationEvent* SecurityPolicyViolationEvent::Create(
    const std::u16string& type,
    const bindings::SecurityPolicyViolationEventInit& init) {
  return bindings::MakeGarbageCollected<SecurityPolicyViolationEvent>(type,
                                                                      init);
}

SecurityPolicyViolationEvent::SecurityPolicyViolationEvent(
    const std::u16string& type,
    const bindings::SecurityPolicyViolationEventInit& init)
    : Event(type, AsBlinkEvent(init)),
      document_uri_(init.document_uri),
      referrer_(init.referrer),
      blocked_uri_(init.blocked_uri),
      violated_directive_(init.violated_directive),
      effective_directive_(init.effective_directive),
      original_policy_(init.original_policy),
      report_(init.disposition == u"report"),
      source_file_(init.source_file),
      status_code_(init.status_code),
      line_number_(init.line_number),
      column_number_(init.column_number),
      sample_(init.sample) {}

SecurityPolicyViolationEvent::~SecurityPolicyViolationEvent() = default;

const bindings::WrapperTypeInfo*
SecurityPolicyViolationEvent::GetWrapperTypeInfo() const {
  return &bindings::V8SecurityPolicyViolationEvent::kWrapperTypeInfo;
}

}  // namespace mitto
