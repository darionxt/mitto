// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
//
// The HTML Standard's WorkerLocation, a worker's `location`: the parts of the
// worker's URL, its script's final one, as Blink's WorkerLocation reads them
// through DOMURLUtilsReadOnly.
//
// Upstream: third_party/blink/renderer/core/workers/worker_location.h

#ifndef MITTO_DOM_WORKER_LOCATION_H_
#define MITTO_DOM_WORKER_LOCATION_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/url_utils.h"
#include "url/gurl.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class WorkerLocation final : public bindings::ScriptWrappable, public UrlUtils {
 public:
  // The location of a worker at `url`.
  static WorkerLocation* Create(const GURL& url);

  explicit WorkerLocation(const GURL& url);
  ~WorkerLocation() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface are UrlUtils' readers.

 private:
  // UrlUtils:
  ResolvedURL Url() const override;
  void SetUrl(const ResolvedURL& url) override;
  std::u16string Input() const override;

  const GURL url_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WORKER_LOCATION_H_
