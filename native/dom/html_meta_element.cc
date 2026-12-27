// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/html_meta_element.cc
// Upstream: third_party/blink/renderer/core/loader/http_equiv.cc

#include "mitto/dom/html_meta_element.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_meta_element.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/http_refresh_scheduler.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/window.h"
#include "url/origin.h"

namespace mitto {

namespace {

// Whether a head element holds it, wherever that head is.
bool InDocumentHead(const HTMLMetaElement& element) {
  if (!element.IsConnected()) {
    return false;
  }
  for (const Node* node = element.ParentNode(); node;
       node = node->ParentNode()) {
    if (node->IsElementNode() &&
        static_cast<const Element*>(node)->HasHTMLTagName(u"head")) {
      return true;
    }
  }
  return false;
}

}  // namespace

// static
HTMLMetaElement* HTMLMetaElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMetaElement>(document);
}

HTMLMetaElement::HTMLMetaElement(Document& document)
    : HTMLElement(document, u"meta") {}

const bindings::WrapperTypeInfo* HTMLMetaElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLMetaElement::kWrapperTypeInfo;
}

Node::InsertionNotificationRequest HTMLMetaElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  return InsertionNotificationRequest::
      kInsertionShouldCallDidNotifySubtreeInsertions;
}

void HTMLMetaElement::DidNotifySubtreeInsertionsToDocument() {
  ProcessContent();
  ProcessHttpEquiv();
}

void HTMLMetaElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"name" || name.local_name == u"content" ||
      name.local_name == u"media") {
    ProcessContent();
  }
  if (name.local_name == u"content" || name.local_name == u"http-equiv") {
    ProcessHttpEquiv();
  }
}

void HTMLMetaElement::ProcessContent() {
  // In the document's tree, not a shadow tree's, of a document that a window
  // shows.
  if (!IsInDocumentTree()) {
    return;
  }
  const std::u16string* const name = FindAttribute(u"name");
  const std::u16string* const content = FindAttribute(u"content");
  if (!name || name->empty() || !content) {
    return;
  }
  Document& document = GetDocument();
  if (base::EqualsCaseInsensitiveASCII(*name, u"responsive-embedded-sizing") &&
      !document.Body() && IsAllowOrigins()) {
    document.SetResponsiveEmbeddedSizing();
  }
  if (base::EqualsCaseInsensitiveASCII(*name, u"color-scheme")) {
    document.SetMayHaveColorSchemeMeta();
  }
  Window* const window = document.DefaultView();
  if (base::EqualsCaseInsensitiveASCII(*name, u"referrer") && window &&
      window->HasContext() && &window->GetDocument() == &document) {
    document.ParseAndSetReferrerPolicy(
        *content, Document::ReferrerPolicySource::kMetaTag);
  }
}

bool HTMLMetaElement::IsAllowOrigins() const {
  const Window* const window = GetDocument().DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  const Frame* const parent = frame ? frame->Parent() : nullptr;
  const std::u16string* const content = FindAttribute(u"content");
  constexpr std::u16string_view kPrefix = u"allow-origins=";
  if (!parent || !content || !content->starts_with(kPrefix)) {
    return false;
  }
  // ParseAllowOrigins(): the syntax is that of frame-ancestors.
  std::vector<std::string> parsing_errors;
  const network::CSPSourceList source_list = network::ParseSourceList(
      network::CSPDirectiveName::kFrameAncestors,
      base::UTF16ToUTF8(std::u16string_view(*content).substr(kPrefix.size())),
      parsing_errors);
  const url::Origin self_origin = window->GetSecurityOrigin();
  const network::CSPSource self_source(
      self_origin.scheme(), self_origin.host(), self_origin.port(),
      /*path=*/std::string(), /*is_host_wildcard=*/false,
      /*is_port_wildcard=*/false);
  return CSPSourceListAllows(source_list, self_source,
                             parent->DomWindow()->GetSecurityOrigin().GetURL(),
                             /*followed_redirect=*/false)
      .IsAllowed();
}

void HTMLMetaElement::ProcessHttpEquiv() {
  // In the document's tree, not a shadow tree's.
  if (!IsInDocumentTree()) {
    return;
  }
  const std::u16string* const content = FindAttribute(u"content");
  const std::u16string* const http_equiv = FindAttribute(u"http-equiv");
  if (!content || !http_equiv || http_equiv->empty()) {
    return;
  }
  // HttpEquiv::Process().
  if (base::EqualsCaseInsensitiveASCII(*http_equiv, u"refresh")) {
    GetDocument().GetHttpRefreshScheduler().MaybeHandle(
        *content, HttpRefreshScheduler::Source::kMetaTag);
  } else if (base::EqualsCaseInsensitiveASCII(*http_equiv,
                                              u"content-language")) {
    GetDocument().SetContentLanguage(*content);
  } else if (base::EqualsCaseInsensitiveASCII(*http_equiv, u"default-style")) {
    GetDocument().SetPreferredStyleSheetSetNameIfNotSet(*content);
  } else if (base::EqualsCaseInsensitiveASCII(*http_equiv,
                                              u"content-security-policy") ||
             base::EqualsCaseInsensitiveASCII(
                 *http_equiv, u"content-security-policy-report-only")) {
    ProcessContentSecurityPolicy(*http_equiv, *content);
  }
}

void HTMLMetaElement::ProcessContentSecurityPolicy(
    const std::u16string& http_equiv,
    const std::u16string& content) {
  // A document that a window shows, whose policies they are, while the window
  // is its frame's: a window that its frame left has no console in Blink and
  // takes no policy.
  Document& document = GetDocument();
  Window* const window = document.DefaultView();
  if (!window || &window->GetDocument() != &document || !window->GetFrame()) {
    return;
  }
  ContentSecurityPolicy& csp = *document.GetContentSecurityPolicy();
  if (!InDocumentHead(*this)) {
    csp.ReportMetaOutsideHead(content);
    return;
  }
  // HttpEquiv::ProcessHttpEquivContentSecurityPolicy(): an enforced policy,
  // whose 'self' is the window's origin or, for an opaque one, the origin it
  // was made from, as Blink's ParseContentSecurityPolicies() takes it.
  // The browser keeps it in the document's policy container too, which
  // holds the document's navigations and its keepalive requests to it.
  if (base::EqualsCaseInsensitiveASCII(http_equiv,
                                       u"content-security-policy")) {
    const std::string utf8 = base::UTF16ToUTF8(content);
    csp.AddPolicies(network::ParseContentSecurityPolicies(
        utf8, network::ContentSecurityPolicyType::kEnforce,
        network::ContentSecurityPolicySource::kMeta,
        window->GetSecurityOrigin()
            .GetTupleOrPrecursorTupleIfOpaque()
            .GetURL()));
    if (NavigationClient* const client = window->GetNavigationClient()) {
      client->DidAddContentSecurityPolicy(*window, utf8);
    }
  } else {
    csp.ReportReportOnlyInMeta(content);
  }
}

}  // namespace mitto
