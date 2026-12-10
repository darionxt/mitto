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

#include "mitto/dom/origin.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_html_anchor_element.h"
#include "mitto/bindings/v8_html_area_element.h"
#include "mitto/bindings/v8_message_event.h"
#include "mitto/bindings/v8_origin.h"
#include "mitto/bindings/v8_svg_a_element.h"
#include "mitto/bindings/v8_url.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/bindings/v8_worker_global_scope.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/html_anchor_element.h"
#include "mitto/dom/html_area_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/message_event.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/url.h"
#include "mitto/dom/window.h"
#include "mitto/dom/worker_global_scope.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/url_util.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

constexpr std::string_view kNoOrigin =
    "An origin cannot be extracted from the given parameter.";

// OriginAccessEntry's registrable domain, which SecurityOrigin's
// RegistrableDomain() takes: the host's public suffix, of the private
// registries too and an unknown one as its last label, with the label before
// it; none for an IP address, or for a host no longer than its suffix and a
// dot.
std::string RegistrableDomainOf(const std::string& host) {
  if (url::HostIsIPAddress(host)) {
    return std::string();
  }
  size_t public_suffix_length =
      net::registry_controlled_domains::PermissiveGetHostRegistry(
          host, net::registry_controlled_domains::INCLUDE_UNKNOWN_REGISTRIES,
          net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)
          .transform(&std::string_view::size)
          .value_or(0);
  if (public_suffix_length == 0) {
    public_suffix_length = host.length();
  }
  if (host.length() <= public_suffix_length + 1) {
    return std::string();
  }
  // The "2" is 1 for the '.', and 1 for a label of one character at least.
  const size_t dot = host.rfind('.', host.length() - public_suffix_length - 2);
  return dot == std::string::npos ? host : host.substr(dot + 1);
}

// The origin of `element`'s link, as each GetDOMOrigin() of Blink's takes it
// in `current`, which asks no access check, since no script reaches an element
// of another origin: an <a>'s or an <area>'s href, resolved against its
// document, and an SVG <a>'s href, or else its xlink:href; none without such
// an attribute.
std::optional<url::Origin> OriginOfLink(const Element& element,
                                        const std::u16string* href,
                                        const ExecutionContext* current) {
  if (!href) {
    return std::nullopt;
  }
  return PublicUrlManager::OriginOf(
      element.GetDocument().CompleteUrl(StripHTMLSpaces(*href)), current);
}

std::optional<url::Origin> OriginOfSvgLink(const Element& element,
                                           const ExecutionContext* current) {
  std::optional<std::u16string> href =
      element.GetAttributeNS(std::nullopt, u"href");
  if (!href) {
    href = element.GetAttributeNS(std::u16string(html_names::kXlinkNamespace),
                                  u"href");
  }
  return OriginOfLink(element, href ? &*href : nullptr, current);
}

// GetDOMOriginUtilsFromV8Object() and GetDOMOrigin() of what `object` is, in
// the current context `current`, null for none: none if it is none of them,
// or one that gives none.
std::optional<url::Origin> OriginOfObject(v8::Isolate* isolate,
                                          v8::Local<v8::Value> object,
                                          const ExecutionContext* current) {
  // An event other than a message's has none, and so has a message event that
  // a script made or initialized, whose origin is but a string.
  if (const MessageEvent* const event =
          bindings::V8MessageEvent::ToWrappable(isolate, object)) {
    return event->SenderOrigin();
  }
  if (const Element* const element =
          bindings::V8HTMLAnchorElement::ToWrappable(isolate, object)) {
    return OriginOfLink(*element, element->FindAttribute(u"href"), current);
  }
  if (const Element* const element =
          bindings::V8HTMLAreaElement::ToWrappable(isolate, object)) {
    return OriginOfLink(*element, element->FindAttribute(u"href"), current);
  }
  if (const Element* const element =
          bindings::V8SVGAElement::ToWrappable(isolate, object)) {
    return OriginOfSvgLink(*element, current);
  }
  if (const URL* const url = bindings::V8URL::ToWrappable(isolate, object)) {
    return PublicUrlManager::OriginOf(GURL(url->Href()), current);
  }
  // A window that the current one may access, as
  // BindingSecurity::ShouldAllowAccessTo() asks.
  if (const Window* const window =
          bindings::V8Window::ToWrappable(isolate, object)) {
    const Window* const accessing = current && current->IsWindow()
                                        ? static_cast<const Window*>(current)
                                        : nullptr;
    if (!accessing || !accessing->HasDocument() || !window->HasDocument() ||
        !Window::CanAccess(*accessing, *window)) {
      return std::nullopt;
    }
    return window->GetSecurityOrigin();
  }
  if (const WorkerGlobalScope* const scope =
          bindings::V8WorkerGlobalScope::ToWrappable(isolate, object)) {
    return scope->GetSecurityOrigin();
  }
  return std::nullopt;
}

}  // namespace

Origin::Origin(url::Origin origin) : origin_(std::move(origin)) {}

Origin::~Origin() = default;

const bindings::WrapperTypeInfo* Origin::GetWrapperTypeInfo() const {
  return &bindings::V8Origin::kWrapperTypeInfo;
}

// static
Origin* Origin::Create() {
  return bindings::MakeGarbageCollected<Origin>(url::Origin());
}

// static
Origin* Origin::From(v8::Local<v8::Value> value,
                     bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  // The current realm's ScriptState, whose window LocalDOMWindow::From()
  // gives, and whose thread SecurityOrigin::Create() runs on.
  const ExecutionContext* const current =
      ExecutionContext::From(isolate, isolate->GetCurrentContext());
  if (value->IsString()) {
    std::u16string serialized_url;
    if (!bindings::FromV8String(isolate, value, &serialized_url)) {
      return nullptr;
    }
    // KURL(), which resolves it against no base, so that a reference such as
    // "//host/path" parses as no URL, where GURL takes it on Windows for a
    // UNC path's file: URL.
    const ResolvedURL url(serialized_url);
    if (!url.IsValid()) {
      exception_state.ThrowTypeError(
          "The string provided cannot be parsed as a serialized URL.");
      return nullptr;
    }
    return bindings::MakeGarbageCollected<Origin>(
        PublicUrlManager::OriginOf(GURL(url.GetString()), current));
  }
  if (!value->IsObject()) {
    exception_state.ThrowTypeError(kNoOrigin);
    return nullptr;
  }
  if (const Origin* const origin =
          bindings::V8Origin::ToWrappable(isolate, value)) {
    return bindings::MakeGarbageCollected<Origin>(origin->origin_);
  }
  if (std::optional<url::Origin> origin =
          OriginOfObject(isolate, value, current)) {
    return bindings::MakeGarbageCollected<Origin>(*std::move(origin));
  }
  exception_state.ThrowTypeError(kNoOrigin);
  return nullptr;
}

bool Origin::IsSameOrigin(const Origin* other) const {
  return origin_.IsSameOriginWith(other->origin_);
}

bool Origin::IsSameSite(const Origin* other) const {
  if (origin_.opaque() != other->origin_.opaque()) {
    return false;
  }
  if (origin_.opaque()) {
    return IsSameOrigin(other);
  }
  if (origin_.scheme() != other->origin_.scheme()) {
    return false;
  }
  const std::string registrable_domain = RegistrableDomainOf(origin_.host());
  if (registrable_domain.empty()) {
    return origin_.host() == other->origin_.host();
  }
  return registrable_domain == RegistrableDomainOf(other->origin_.host());
}

}  // namespace mitto
