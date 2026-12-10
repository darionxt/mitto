// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/progress_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_progress_event.h"

namespace mitto {

// static
ProgressEvent* ProgressEvent::Create(const std::u16string& type,
                                     const bindings::ProgressEventInit& init) {
  return bindings::MakeGarbageCollected<ProgressEvent>(type, init);
}

// static
ProgressEvent* ProgressEvent::CreateTrusted(const std::u16string& type,
                                            bool length_computable,
                                            uint64_t loaded,
                                            uint64_t total) {
  bindings::ProgressEventInit init;
  init.length_computable = length_computable;
  init.loaded = static_cast<double>(loaded);
  init.total = static_cast<double>(total);
  ProgressEvent* const event = Create(type, init);
  event->SetTrusted(true);
  return event;
}

ProgressEvent::ProgressEvent(const std::u16string& type,
                             const bindings::ProgressEventInit& init)
    : Event(type, init),
      length_computable_(init.length_computable),
      loaded_(init.loaded),
      total_(init.total) {}

ProgressEvent::~ProgressEvent() = default;

const bindings::WrapperTypeInfo* ProgressEvent::GetWrapperTypeInfo() const {
  return &bindings::V8ProgressEvent::kWrapperTypeInfo;
}

}  // namespace mitto
