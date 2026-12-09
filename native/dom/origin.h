// Copyright 2025 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2010 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2012 Motorola Mobility Inc.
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
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
// Copyright (C) 2009, 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2007 Henry Mason (hmason@mac.com)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// The HTML Standard's Origin: an origin that a script holds, a tuple or an
// opaque one, which it makes new, or takes with Origin.from() from a string
// that parses as a URL, from another Origin, or from one of the objects that
// Blink's DOMOriginUtils covers, and compares with another for the same origin
// or the same site, as Blink's DOMOrigin does. An opaque origin is the same
// only as itself and its copies.
//
// Upstream: third_party/blink/renderer/core/url/dom_origin.h
// Upstream: third_party/blink/renderer/core/url/dom_origin.cc
// Upstream: third_party/blink/renderer/core/url/dom_origin_utils.h
// Upstream: third_party/blink/renderer/core/frame/dom_window.cc
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_a_element.cc
// Upstream: third_party/blink/renderer/core/url/url.cc
// Upstream: third_party/blink/renderer/core/workers/worker_global_scope.cc
// Upstream: third_party/blink/renderer/core/events/message_event.cc
// Upstream: third_party/blink/renderer/platform/weborigin/security_origin.cc
// Upstream: third_party/blink/renderer/platform/blob/blob_url_null_origin_map.cc
// Upstream: services/network/public/cpp/cors/origin_access_entry.cc

#ifndef MITTO_DOM_ORIGIN_H_
#define MITTO_DOM_ORIGIN_H_

#include "mitto/bindings/script_wrappable.h"
#include "url/origin.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Origin final : public bindings::ScriptWrappable {
 public:
  explicit Origin(url::Origin origin);
  ~Origin() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  const url::Origin& origin() const { return origin_; }

  // The members of the interface.
  //
  // `new Origin()`: a new opaque origin.
  static Origin* Create();
  // Origin.from(): the origin of a string that parses as an absolute URL, of
  // an Origin, a copy of it, or of a window that the current one may access,
  // a worker's global scope, a message event that a message, not a script,
  // made, a URL object, or an <a>, <area> or SVG <a> with an href; a
  // TypeError otherwise.
  static Origin* From(v8::Local<v8::Value> value,
                      bindings::ExceptionState& exception_state);
  bool Opaque() const { return origin_.opaque(); }
  bool IsSameOrigin(const Origin* other) const;
  // SecurityOrigin::IsSameSiteWith(): both opaque and the same, or both
  // tuples of one scheme and of one registrable domain, or of one host where
  // the host has none, such as an IP address or a public suffix.
  bool IsSameSite(const Origin* other) const;

 private:
  const url::Origin origin_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ORIGIN_H_
