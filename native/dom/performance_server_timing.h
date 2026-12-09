// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All Rights Reserved.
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
// Server Timing's PerformanceServerTiming: a metric of a response's
// Server-Timing header, which a resource's entry and the navigation's give
// when the response passed the TAO check, parsed as Blink parses the header.
//
// Upstream: third_party/blink/renderer/core/timing/performance_server_timing.cc
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc
// Upstream: third_party/blink/renderer/platform/network/header_field_tokenizer.cc
// Upstream: third_party/blink/renderer/platform/network/server_timing_header.cc

#ifndef MITTO_DOM_PERFORMANCE_SERVER_TIMING_H_
#define MITTO_DOM_PERFORMANCE_SERVER_TIMING_H_

#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document_load_timing.h"
#include "v8/include/v8-forward.h"

namespace mitto {

// ParseServerTimingHeader(): the metrics of a Server-Timing value, its bytes
// read as Latin-1, as many as parse before the first that does not.
std::vector<ServerTimingInfo> ParseServerTimingHeader(std::string_view value);

class PerformanceServerTiming final : public bindings::ScriptWrappable {
 public:
  explicit PerformanceServerTiming(const ServerTimingInfo& info);
  ~PerformanceServerTiming() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  const std::u16string& Name() const { return info_.name; }
  double Duration() const { return info_.duration; }
  const std::u16string& Description() const { return info_.description; }
  v8::Local<v8::Object> ToJSONForBinding() const;

 private:
  const ServerTimingInfo info_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_SERVER_TIMING_H_
