// Copyright (C) 2011, Google Inc. All rights reserved.
// Copyright (C) 2012, Samsung Electronics. All rights reserved.
// Copyright (C) 2014, Samsung Electronics. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2007, 2008, 2011, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2012 Research In Motion Limited. All rights reserved.
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The checks of navigator.registerProtocolHandler() and
// unregisterProtocolHandler(), as Blink's NavigatorContentUtils makes them at
// the security level that Chrome gives every web page: the scheme, then the
// URL's syntax, then its scheme and origin, each refused with Chrome's
// exception and message. A call that passes them asks Chrome's browser for
// what a page never sees, so a Page does nothing more.
//
// Upstream: third_party/blink/renderer/modules/navigatorcontentutils/navigator_content_utils.h
// Upstream: third_party/blink/renderer/modules/navigatorcontentutils/navigator_content_utils.cc
// Upstream: third_party/blink/common/custom_handlers/protocol_handler_utils.cc
// Upstream: third_party/blink/renderer/platform/weborigin/kurl.cc

#ifndef MITTO_DOM_NAVIGATOR_CONTENT_UTILS_H_
#define MITTO_DOM_NAVIGATOR_CONTENT_UTILS_H_

#include <string>

namespace mitto {

class Window;

namespace bindings {
class ExceptionState;
}  // namespace bindings

// Throws what Blink throws for `scheme` and `url`, given to `window`'s
// navigator, and returns whether they passed. A navigator whose window has gone
// (its frame removed, or its document replaced by a navigation) checks
// nothing, as Blink's navigator then has no DomWindow(), and gives false.
bool VerifyProtocolHandlerArguments(Window* window,
                                    const std::u16string& scheme,
                                    const std::u16string& url,
                                    bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATOR_CONTENT_UTILS_H_
