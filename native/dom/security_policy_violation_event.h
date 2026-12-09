// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS'' AND
// ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
// LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
// OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
// DAMAGE.
//
// The event that a document or a worker fires at an element or at itself when
// one of its Content-Security-Policies is violated, securitypolicyviolation.
// It bubbles and is composed whatever its init says, as Blink's constructor
// has it.
//
// Upstream: third_party/blink/renderer/core/events/security_policy_violation_event.h

#ifndef MITTO_DOM_SECURITY_POLICY_VIOLATION_EVENT_H_
#define MITTO_DOM_SECURITY_POLICY_VIOLATION_EVENT_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"

namespace mitto {

class SecurityPolicyViolationEvent final : public Event {
 public:
  static SecurityPolicyViolationEvent* Create(const std::u16string& type);
  static SecurityPolicyViolationEvent* Create(
      const std::u16string& type,
      const bindings::SecurityPolicyViolationEventInit& init);

  SecurityPolicyViolationEvent(
      const std::u16string& type,
      const bindings::SecurityPolicyViolationEventInit& init);
  ~SecurityPolicyViolationEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  const std::u16string& DocumentURI() const { return document_uri_; }
  const std::u16string& Referrer() const { return referrer_; }
  const std::u16string& BlockedURI() const { return blocked_uri_; }
  const std::u16string& ViolatedDirective() const {
    return violated_directive_;
  }
  const std::u16string& EffectiveDirective() const {
    return effective_directive_;
  }
  const std::u16string& OriginalPolicy() const { return original_policy_; }
  std::u16string Disposition() const {
    return report_ ? u"report" : u"enforce";
  }
  const std::u16string& SourceFile() const { return source_file_; }
  uint16_t StatusCode() const { return status_code_; }
  int32_t LineNumber() const { return line_number_; }
  int32_t ColumnNumber() const { return column_number_; }
  const std::u16string& Sample() const { return sample_; }

 private:
  std::u16string document_uri_;
  std::u16string referrer_;
  std::u16string blocked_uri_;
  std::u16string violated_directive_;
  std::u16string effective_directive_;
  std::u16string original_policy_;
  bool report_ = false;
  std::u16string source_file_;
  uint16_t status_code_ = 0;
  int32_t line_number_ = 0;
  int32_t column_number_ = 0;
  std::u16string sample_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SECURITY_POLICY_VIOLATION_EVENT_H_
