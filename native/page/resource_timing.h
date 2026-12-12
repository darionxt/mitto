// Copyright 2023 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// What the Page's loading tells the Performance Timeline of a response: the
// ResourceTimingInfo of a request, as Blink's CreateResourceTimingInfo() makes
// it from the response that Chrome's network service gave, and the header
// helpers it shares with the document's loading.
//
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_timing_utils.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_response.cc
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc
// Upstream: third_party/blink/common/mime_util/mime_util.cc
// Upstream: media/base/mime_util_internal.cc
// Upstream: net/base/mime_util.cc

#ifndef MITTO_PAGE_RESOURCE_TIMING_H_
#define MITTO_PAGE_RESOURCE_TIMING_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/header_rules.h"
#include "mitto/page_messages.h"

namespace mitto {

// The MIME Sniffing Standard's minimized supported MIME type of `mime_type`,
// as Blink's MinimizedMIMEType() works it out, or empty.
std::string MinimizedMimeType(std::string_view mime_type);

// ResourceResponse::GetFilteredHttpContentEncoding(): Content-Encoding when it
// is one coding that Chrome knows, "multiple" for a list, "@unknown" for any
// other, and empty without one.
std::string FilteredContentEncoding(std::string_view headers);

// base::TimeTicks of a time that a message carries, null for 0.
base::TimeTicks TicksOf(int64_t microseconds);

// Whether `response` is a redirect that //net would follow.
bool IsRedirect(const PageResponseStarted& response);

// CreateResourceTimingInfo() for the request that started at `start_time` at
// `initial_url`, with `response`, or none for one that failed before it had
// one, which ended at `response_end`.
ResourceTimingInfo CreateResourceTimingInfo(base::TimeTicks start_time,
                                            std::u16string initial_url,
                                            const PageResponseStarted* response,
                                            base::TimeTicks response_end);

// The sizes of a request's body, and the cache's state, which Blink takes
// from the bytes it had received, headers included: in all at its end, or by
// its response's start for a load that failed before that end.
void SetResourceTimingSizes(ResourceTimingInfo& info,
                            const PageResponseStarted& response,
                            int64_t encoded_body_size,
                            int64_t received_bytes,
                            uint64_t decoded_body_size);

}  // namespace mitto

#endif  // MITTO_PAGE_RESOURCE_TIMING_H_
