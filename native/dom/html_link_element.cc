// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2009 Rob Buis (rwlbuis@gmail.com)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2003, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.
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
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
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
// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/html_link_element.h"

#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_link_element.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_query_parser.h"
#include "mitto/css/media_values.h"
#include "mitto/css/sizes_attribute_parser.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_srcset_parser.h"
#include "mitto/dom/media_list.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/subresource_integrity.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/mime_types.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// The window whose active document `document` is.
Window* ActiveWindowOf(const Document& document) {
  Window* const window = document.DefaultView();
  if (!window || !window->HasContext() || &window->GetDocument() != &document) {
    return nullptr;
  }
  return window;
}

// IsValidButUnsupportedAsAttribute().
bool IsValidButUnsupportedAs(std::u16string_view as) {
  return as == u"audio" || as == u"audioworklet" || as == u"document" ||
         as == u"embed" || as == u"manifest" || as == u"object" ||
         as == u"paintworklet" || as == u"report" || as == u"sharedworker" ||
         as == u"video" || as == u"worker" || as == u"xslt";
}

// PreloadHelper's IsSupportedType().
bool IsSupportedType(ResourceType type, std::u16string_view mime_type) {
  if (mime_type.empty()) {
    return true;
  }
  const std::string ascii = base::UTF16ToUTF8(mime_type);
  switch (type) {
    case ResourceType::kImage:
      return IsSupportedImagePrefixedMimeType(ascii);
    case ResourceType::kScript:
      return IsSupportedJavaScriptMimeType(ascii);
    case ResourceType::kCSSStyleSheet:
      return base::EqualsCaseInsensitiveASCII(ascii, "text/css");
    case ResourceType::kFont:
      return IsSupportedFontMimeType(ascii);
    // MIMETypeRegistry::IsSupportedTextTrackMIMEType().
    case ResourceType::kTextTrack:
      return base::EqualsCaseInsensitiveASCII(ascii, "text/vtt");
    case ResourceType::kRaw:
    case ResourceType::kLinkPrefetch:
    case ResourceType::kXSLStyleSheet:
    case ResourceType::kSVGDocument:
      return true;
  }
}

// ContentType::GetType(): the type without white space or parameters.
std::u16string_view MimeTypeOfContentType(std::u16string_view type) {
  type = base::TrimWhitespace(type, base::TRIM_ALL);
  const size_t semicolon = type.find(';');
  if (semicolon != std::u16string_view::npos) {
    type = base::TrimWhitespace(type.substr(0, semicolon), base::TRIM_ALL);
  }
  return type;
}

// An attribute's value, or "" for none.
std::u16string_view AttributeOrEmpty(const Element& element,
                                     std::u16string_view name) {
  const std::u16string* value = element.FindAttribute(name);
  return value ? std::u16string_view(*value) : std::u16string_view();
}

// HTMLLinkElement::ShouldLoadLink()'s last test: the URL that the link's
// `href` gives may be dangling markup, of any scheme.
bool HrefIsPotentiallyDanglingMarkup(const HTMLLinkElement& link) {
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(link, u"href"));
  return !href.empty() && link.GetDocument()
                              .CompleteUrl(href)
                              .parsed_for_possibly_invalid_spec()
                              .potentially_dangling_markup;
}

void FireSimpleEvent(EventTarget& target, const std::u16string& type) {
  bindings::EventInit init;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  target.DispatchEvent(event);
}

}  // namespace

// Blink's PendingLinkPreload, as a module preload's client: tells the link of
// the module script that it waits for, until the link lets it go.
class HTMLLinkElement::ModulePreloadClient final : public SingleModuleClient {
 public:
  explicit ModulePreloadClient(HTMLLinkElement& link) : link_(&link) {}

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(link_);
    SingleModuleClient::Trace(visitor);
  }

  // PendingLinkPreload::Dispose(): the link no longer waits.
  void Dispose() { link_ = nullptr; }

  // SingleModuleClient:
  void NotifyModuleLoadFinished(ModuleScript* module_script) override {
    if (HTMLLinkElement* const link = link_.Get()) {
      link_ = nullptr;
      link->ModulePreloadFinished(*this, module_script != nullptr);
    }
  }

 private:
  cppgc::Member<HTMLLinkElement> link_;
};

LinkRelAttribute::LinkRelAttribute(std::u16string_view rel) {
  for (const std::u16string_view token :
       base::SplitStringPiece(rel, u" \t\n\f\r", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    const std::u16string link_type = base::ToLowerASCII(token);
    if (link_type == u"stylesheet") {
      is_style_sheet = true;
    } else if (link_type == u"alternate") {
      is_alternate = true;
    } else if (link_type == u"icon") {
      // "shortcut icon" too, as "shortcut" is ignored. The last icon type
      // that the relations name is the link's, as Blink keeps one.
      is_icon = true;
      is_touch_icon = false;
      is_touch_precomposed_icon = false;
    } else if (link_type == u"apple-touch-icon" ||
               link_type == u"apple-touch-icon-precomposed") {
      is_touch_icon = true;
      is_touch_precomposed_icon = link_type == u"apple-touch-icon-precomposed";
      is_icon = false;
    } else if (link_type == u"prefetch") {
      is_link_prefetch = true;
    } else if (link_type == u"dns-prefetch") {
      is_dns_prefetch = true;
    } else if (link_type == u"preconnect") {
      is_preconnect = true;
    } else if (link_type == u"preload") {
      is_link_preload = true;
    } else if (link_type == u"modulepreload") {
      is_module_preload = true;
    } else if (link_type == u"expect") {
      is_expect = true;
    }
  }
}

// static
HTMLLinkElement* HTMLLinkElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLLinkElement>(document);
}

HTMLLinkElement::HTMLLinkElement(Document& document)
    : HTMLElement(document, u"link") {}

HTMLLinkElement::~HTMLLinkElement() = default;

const bindings::WrapperTypeInfo* HTMLLinkElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLLinkElement::kWrapperTypeInfo;
}

void HTMLLinkElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(pending_resource_);
  visitor->Trace(module_preload_);
  visitor->Trace(style_resource_);
  visitor->Trace(sheet_);
  HTMLElement::Trace(visitor);
}

void HTMLLinkElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  // HTMLLinkElement::ParseAttribute() keeps the links of rel=expect in the
  // render-blocking element set first, whatever the value was. A link whose
  // rel was expect leaves it before its new rel puts it back.
  if (name.local_name == u"rel") {
    if (old_value && LinkRelAttribute(*old_value).is_expect) {
      RemovePendingParsingElementLink(nullptr);
    }
    AddExpectRenderBlockingLinkIfNeeded();
  } else if (name.local_name == u"href") {
    HandleExpectHrefChanges(old_value, new_value);
  } else if (name.local_name == u"media") {
    HandleExpectMediaChanges();
  }
  // The attributes that HTMLLinkElement::ParseAttribute() processes the link
  // anew for, unless the value stays the same, as
  // HTMLLinkElementAttributeValueChanges, stable, has it.
  if (name.local_name == u"title") {
    SetSheetTitle(new_value ? *new_value : std::u16string());
    return;
  }
  if (name.local_name == u"disabled") {
    SetDisabledState(new_value != nullptr);
    return;
  }
  if (name.local_name == u"blocking") {
    // UnblockRenderingForPendingSheet(): a sheet that a script inserted, and
    // that no longer asks to block rendering, blocks nothing more.
    if (!IsPotentiallyRenderBlocking() && StyleSheetIsLoading() &&
        pending_sheet_type_ ==
            Document::PendingSheetType::kDynamicRenderBlocking) {
      GetDocument().RemovePendingBlockingSheet(*this, pending_sheet_type_);
      pending_sheet_type_ = Document::PendingSheetType::kNonBlocking;
    }
    // HandleExpectBlockingChanges().
    if (IsExpectLink()) {
      if (HasRenderToken()) {
        AddExpectRenderBlockingLinkIfNeeded();
      } else {
        RemoveExpectRenderBlockingLink();
      }
    }
    return;
  }
  if (name.local_name != u"rel" && name.local_name != u"href" &&
      name.local_name != u"type" && name.local_name != u"as" &&
      name.local_name != u"media" && name.local_name != u"sizes") {
    return;
  }
  const bool same = old_value && new_value && *old_value == *new_value;
  if (same && name.local_name != u"sizes") {
    return;
  }
  Process(/*media_change=*/name.local_name == u"media");
}

Node::InsertionNotificationRequest HTMLLinkElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  if (!insertion_point.IsConnected()) {
    return InsertionNotificationRequest::kInsertionDone;
  }
  GetDocument().DidChangeStyleSheetCandidates(TreeRoot());
  // A link in a shadow tree that would not load, such as one of rel=expect or
  // one whose URL may be dangling markup, goes no further, with Chrome's
  // warning in the console of its document's window.
  if (IsInShadowTree() &&
      (!ShouldLoadLink() || HrefIsPotentiallyDanglingMarkup(*this))) {
    if (Window* const window = ActiveWindowOf(GetDocument())) {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "HTML element <link> is ignored in shadow tree.");
    }
    return InsertionNotificationRequest::kInsertionDone;
  }
  Process();
  AddExpectRenderBlockingLinkIfNeeded();
  return InsertionNotificationRequest::kInsertionDone;
}

void HTMLLinkElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  if (insertion_point.IsConnected()) {
    GetDocument().DidChangeStyleSheetCandidates(
        IsInShadowTree() ? TreeRoot() : insertion_point.TreeRoot());
  }
  if (insertion_point.IsConnected() &&
      !GetDocument().StatePreservingAtomicMoveInProgress()) {
    Abort();
    // LinkStyle::OwnerRemoved(): its sheet goes, and blocks nothing more.
    if (StyleSheetIsLoading()) {
      RemovePendingSheet();
    }
    if (sheet_) {
      ClearSheet();
    }
    RemoveExpectRenderBlockingLink();
  }
}

bool HTMLLinkElement::ShouldLoadLink() const {
  // A link in a document that will be rendered, but for a style sheet's in
  // any document's tree.
  const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
  if (!IsConnected() ||
      (!ActiveWindowOf(GetDocument()) && !rel.is_style_sheet)) {
    return false;
  }
  return !rel.is_expect;
}

void HTMLLinkElement::Abort() {
  ++load_generation_;
  // PendingLinkPreload::Dispose(): a font that it preloaded blocks rendering
  // no more.
  UnblockRendering();
  if (Resource* const resource = pending_resource_.Get()) {
    pending_resource_ = nullptr;
    resource->RemoveClient(this);
  }
  if (ModulePreloadClient* const client = module_preload_.Get()) {
    module_preload_ = nullptr;
    client->Dispose();
  }
}

void HTMLLinkElement::Process(bool media_change) {
  // LinkStyle::Process(): a link that moves keeps what it loads, and a sheet
  // that has come takes the new media without a fetch.
  if (GetDocument().StatePreservingAtomicMoveInProgress()) {
    return;
  }
  if (sheet_ && media_change) {
    sheet_->SetMediaQueries(
        ParseMediaText(base::ToLowerASCII(AttributeOrEmpty(*this, u"media"))));
    return;
  }
  // LinkStyle::Process(): an icon link of a URL, of any icon type, goes no
  // further where it
  // loads nothing, where its document has no execution context or may not
  // show the URL, or where the
  // window's img-src refuses the URL, which it reports, before it tells the
  // browser of the page's icons and loads what its other relations ask for.
  if (const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
      rel.is_icon || rel.is_touch_icon) {
    const std::u16string_view href =
        StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
    const GURL url = href.empty() ? GURL() : GetDocument().CompleteUrl(href);
    if (url.is_valid()) {
      // HTMLLinkElement::ShouldLoadLink() also refuses a URL that may be
      // dangling markup.
      if (!ShouldLoadLink() || ExecutionContext::BlocksDanglingMarkup(url)) {
        return;
      }
      Window* const window = GetDocument().ExecutionContextWindow();
      if (!window || !CanDisplaySubresource(window->GetSecurityOrigin(), url)) {
        return;
      }
      if (ContentSecurityPolicy* const csp = window->GetContentSecurityPolicy();
          csp &&
          !csp->AllowImageFromSource(
              url, url, ContentSecurityPolicy::RedirectStatus::kNoRedirect)) {
        return;
      }
      GetDocument().UpdateFaviconURL();
    }
  }
  // LinkLoader::LoadLink(), unless the link has a sheet: what it preloaded
  // before goes, but for a preload that is pending on a media change that its
  // media still matches, which stays, with the font that it blocks rendering
  // with, and is not fetched again, as PreloadHelper::PreloadIfNeeded()
  // returns then. One whose media matches no more goes.
  if (!sheet_) {
    const bool keeps_preload = media_change && KeepsPendingPreload();
    if (!keeps_preload) {
      Abort();
    }
    if (!ShouldLoadLink()) {
      return;
    }
    HintIfNeeded();
    if (!keeps_preload) {
      Resource* resource = PreloadIfNeeded();
      if (!resource) {
        resource = PrefetchIfNeeded();
      }
      if (resource) {
        pending_resource_ = resource;
        adding_client_ = true;
        resource->AddClient(this);
        adding_client_ = false;
      }
    }
    ModulePreloadIfNeeded();
  }
  // A link that names no sheet any more keeps none.
  if (!LoadStylesheetIfNeeded() && sheet_) {
    ClearSheet();
  }
}

void HTMLLinkElement::SetSheetTitle(const std::u16string& title) {
  if (!IsInDocumentTree() ||
      !LinkRelAttribute(AttributeOrEmpty(*this, u"rel")).is_style_sheet) {
    return;
  }
  if (sheet_) {
    sheet_->SetTitle(title);
  }
  if (title.empty() || disabled_state_ != DisabledState::kUnset ||
      IsAlternate()) {
    return;
  }
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
  if (!href.empty() && GetDocument().CompleteUrl(href).is_valid()) {
    GetDocument().SetPreferredStyleSheetSetNameIfNotSet(title);
  }
}

void HTMLLinkElement::SetDisabledState(bool disabled) {
  const DisabledState old_state = disabled_state_;
  disabled_state_ =
      disabled ? DisabledState::kDisabled : DisabledState::kEnabledViaScript;
  if (!disabled) {
    explicitly_enabled_ = true;
  }
  if (old_state == disabled_state_) {
    return;
  }
  const bool is_alternate =
      LinkRelAttribute(AttributeOrEmpty(*this, u"rel")).is_alternate;
  if (StyleSheetIsLoading()) {
    // A sheet that loads blocks nothing once disabled, and blocks scripts
    // once a script enables it, if it is an alternate one or was disabled.
    if (disabled_state_ == DisabledState::kDisabled) {
      RemovePendingSheet();
    }
    if (disabled_state_ == DisabledState::kEnabledViaScript &&
        (is_alternate || old_state == DisabledState::kDisabled)) {
      AddPendingSheet(Document::PendingSheetType::kBlocking);
    }
    return;
  }
  if (sheet_) {
    ClearSheet();
    return;
  }
  if (disabled_state_ == DisabledState::kEnabledViaScript) {
    Process();
  }
}

bool HTMLLinkElement::StyleSheetIsLoading() const {
  return loading_ || (sheet_ && sheet_->Contents().IsLoading());
}

void HTMLLinkElement::ClearSheet() {
  CSSStyleSheet* const sheet = sheet_.Get();
  sheet_ = nullptr;
  sheet->ClearOwnerNode();
}

bool HTMLLinkElement::IsAlternate() const {
  return disabled_state_ == DisabledState::kUnset &&
         LinkRelAttribute(AttributeOrEmpty(*this, u"rel")).is_alternate &&
         !explicitly_enabled_;
}

bool HTMLLinkElement::LoadStylesheetIfNeeded() {
  const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
  const std::u16string type = base::ToLowerASCII(
      MimeTypeOfContentType(AttributeOrEmpty(*this, u"type")));
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
  Document& document = GetDocument();
  const GURL url = href.empty() ? GURL() : document.CompleteUrl(href);
  // A sheet loads only for a document in a frame.
  if (disabled_state_ == DisabledState::kDisabled || !rel.is_style_sheet ||
      !(type.empty() || type == u"text/css") || !ActiveWindowOf(document) ||
      !url.is_valid()) {
    return false;
  }
  // What it loaded before goes.
  if (Resource* const resource = style_resource_.Get()) {
    RemovePendingSheet();
    style_resource_ = nullptr;
    loading_ = false;
    resource->RemoveClient(this);
  }
  if (!ShouldLoadLink()) {
    return true;
  }
  if (const std::u16string_view title = AttributeOrEmpty(*this, u"title");
      !title.empty() && !IsAlternate() && !IsEnabledViaScript() &&
      IsInDocumentTree()) {
    document.SetPreferredStyleSheetSetNameIfNotSet(title);
  }
  const std::u16string* media = FindAttribute(u"media");
  const bool media_matches = !media || MediaAttributeMatches(document, *media);
  // ComputePendingSheetTypeAndRenderBlockingBehavior(): what is not needed
  // for layout now holds nothing back, and loads at a low priority.
  const bool critical = media_matches && !IsAlternate();
  Document::PendingSheetType sheet_type =
      Document::PendingSheetType::kNonBlocking;
  bool render_blocking = false;
  if (critical) {
    if (created_by_parser_) {
      // A sheet that the parser put in the body blocks the parser, but not
      // rendering, and its fetch gets no boost for it.
      HTMLElement* const body = document.Body();
      sheet_type = Document::PendingSheetType::kBlocking;
      render_blocking = !body || !body->IsInclusiveAncestorOf(*this);
    } else if (IsPotentiallyRenderBlocking()) {
      sheet_type = Document::PendingSheetType::kDynamicRenderBlocking;
      render_blocking = true;
    }
  }
  AddPendingSheet(sheet_type);
  render_blocking_ = render_blocking;
  FetchParameters params;
  params.url = url;
  params.type = ResourceType::kCSSStyleSheet;
  params.lazy = !critical;
  params.render_blocking = render_blocking;
  const std::u16string* cross_origin = FindAttribute(u"crossorigin");
  switch (CrossOriginAttributeFromValue(
      cross_origin ? std::optional<std::u16string>(*cross_origin)
                   : std::nullopt)) {
    case CrossOriginAttribute::kNotSet:
      break;
    case CrossOriginAttribute::kAnonymous:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kSameOrigin;
      break;
    case CrossOriginAttribute::kUseCredentials:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kInclude;
      break;
  }
  if (const std::u16string* policy = FindAttribute(u"referrerpolicy")) {
    params.referrer_policy = FetchReferrerPolicyFromString(*policy);
  }
  if (const std::u16string* hint = FindAttribute(u"fetchpriority")) {
    params.priority_hint = FetchPriorityHintFromAttribute(*hint);
  }
  const std::u16string* integrity = FindAttribute(u"integrity");
  if (integrity && !integrity->empty()) {
    params.integrity = ParseIntegrityAttribute(*integrity, nullptr);
  }
  // LinkStyle::GetCharset(): its charset attribute, if it names an
  // encoding, or else the document's.
  const std::u16string* charset = FindAttribute(u"charset");
  params.charset = charset ? CanonicalTextEncodingName(*charset) : "";
  if (params.charset.empty()) {
    params.charset = document.Encoding();
  }
  loading_ = true;
  // LinkLoader: the element's local name, and its nonce, which the
  // document's policies take.
  params.initiator_name = u"link";
  params.nonce = Nonce();
  Resource* const resource = document.Fetcher().RequestResource(params);
  if (!resource) {
    // A fetch that never starts fails at once.
    loading_ = false;
    RemovePendingSheet();
    ScheduleEvent(/*loaded=*/false);
    return true;
  }
  style_resource_ = resource;
  resource->AddClient(this);
  return true;
}

bool HTMLLinkElement::IsPotentiallyRenderBlocking() const {
  return HasRenderToken() ||
         (created_by_parser_ &&
          LinkRelAttribute(AttributeOrEmpty(*this, u"rel")).is_style_sheet);
}

bool HTMLLinkElement::HasRenderToken() const {
  for (const std::u16string_view token : base::SplitStringPiece(
           AttributeOrEmpty(*this, u"blocking"), u" \t\n\f\r",
           base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    if (token == u"render") {
      return true;
    }
  }
  return false;
}

bool HTMLLinkElement::IsExpectLink() const {
  return LinkRelAttribute(AttributeOrEmpty(*this, u"rel")).is_expect;
}

bool HTMLLinkElement::MediaQueryMatches() const {
  Window* const window = ActiveWindowOf(GetDocument());
  return !window || PreloadMediaMatches(*window);
}

void HTMLLinkElement::HandleExpectHrefChanges(const std::u16string* old_value,
                                              const std::u16string* new_value) {
  if (!IsExpectLink()) {
    return;
  }
  RemoveExpectRenderBlockingLink(old_value);
  AddExpectRenderBlockingLinkIfNeeded(new_value);
}

void HTMLLinkElement::HandleExpectMediaChanges() {
  if (!IsExpectLink()) {
    return;
  }
  if (MediaQueryMatches()) {
    AddExpectRenderBlockingLinkIfNeeded(nullptr,
                                        /*media_known_to_match=*/true);
  } else {
    RemoveExpectRenderBlockingLink();
  }
}

std::u16string HTMLLinkElement::ParseSameDocumentIdFromHref(
    const std::u16string* href) const {
  const std::u16string* const actual_href =
      href ? href : FindAttribute(u"href");
  if (!actual_href || actual_href->empty()) {
    return std::u16string();
  }
  const GURL url = GetDocument().CompleteUrl(*actual_href);
  if (!url.is_valid() || !url.has_ref()) {
    return std::u16string();
  }
  // EqualIgnoringFragmentIdentifier().
  const GURL document_url(GetDocument().url());
  if (!document_url.is_valid() ||
      url.GetWithoutRef() != document_url.GetWithoutRef()) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(url.ref());
}

void HTMLLinkElement::AddExpectRenderBlockingLinkIfNeeded(
    const std::u16string* href,
    bool media_known_to_match) {
  if (!IsExpectLink()) {
    return;
  }
  const bool media_matches = media_known_to_match || MediaQueryMatches();
  if (!media_matches || !HasRenderToken() || !IsConnected()) {
    return;
  }
  if (RenderBlockingResourceManager* const manager =
          GetDocument().GetRenderBlockingResourceManager()) {
    manager->AddPendingParsingElementLink(ParseSameDocumentIdFromHref(href),
                                          *this);
  }
}

void HTMLLinkElement::RemoveExpectRenderBlockingLink(
    const std::u16string* href) {
  if (IsExpectLink()) {
    RemovePendingParsingElementLink(href);
  }
}

void HTMLLinkElement::RemovePendingParsingElementLink(
    const std::u16string* href) {
  if (RenderBlockingResourceManager* const manager =
          GetDocument().GetRenderBlockingResourceManager()) {
    manager->RemovePendingParsingElementLink(ParseSameDocumentIdFromHref(href),
                                             *this);
  }
}

void HTMLLinkElement::StyleSheetFinished(Resource& resource) {
  style_resource_ = nullptr;
  resource.RemoveClient(this);
  // A link that left its document while its sheet loaded keeps none.
  if (!IsConnected()) {
    loading_ = false;
    RemovePendingSheet();
    if (sheet_) {
      ClearSheet();
    }
    return;
  }
  Document& document = GetDocument();
  // LinkStyle::NotifyFinished(): a sheet whose link has integrity metadata,
  // which the resource has too, or whose resource forces a check, as a link
  // preload's and one with digests do, sends the resource's integrity report
  // and fails if it did not pass.
  const std::u16string* integrity = FindAttribute(u"integrity");
  if ((!resource.ErrorOccurred() && integrity && !integrity->empty() &&
       !resource.Integrity().empty()) ||
      resource.ForceIntegrityChecks()) {
    if (Window* const window = ActiveWindowOf(document)) {
      for (const std::string& message : resource.IntegrityReport()) {
        window->AddConsoleMessage(ConsoleLevel::kError, message);
      }
    }
    if (!resource.PassedIntegrityChecks()) {
      loading_ = false;
      RemovePendingSheet();
      ScheduleEvent(/*loaded=*/false);
      return;
    }
  }
  // The sheet's imports resolve against its response's URL and go with it as
  // referrer, under the policy that its response names.
  StyleSheetReferrer referrer;
  referrer.referrer = resource.Response().url;
  referrer.policy = StyleSheetReferrerPolicy(resource);
  if (sheet_) {
    ClearSheet();
  }
  DecodedStyleSheet decoded =
      DecodeStyleSheet(resource, IsLaxMimeTypeCheck(document, resource));
  auto* const contents = bindings::MakeGarbageCollected<StyleSheetContents>(
      document, GURL(resource.Response().url), resource.Url(),
      std::move(referrer), std::move(decoded.encoding), this, nullptr);
  sheet_ = bindings::MakeGarbageCollected<CSSStyleSheet>(*contents, *this);
  sheet_->SetMediaQueries(
      ParseMediaText(base::ToLowerASCII(AttributeOrEmpty(*this, u"media"))));
  SetSheetTitle(std::u16string(AttributeOrEmpty(*this, u"title")));
  contents->SetRenderBlocking(render_blocking_);
  contents->SetOriginClean(resource.IsCorsSameOrigin());
  contents->ParseAuthorStyleSheet(decoded.text);
  loading_ = false;
  if (resource.ErrorOccurred()) {
    contents->SetLoadErrorOccurred();
  }
  contents->CheckLoaded();
  // StyleSheetContents::IsCacheableForResource() and
  // CSSStyleSheetResource::SaveParsedStyleSheet().
  if (document.Fetcher().IsInMemoryCache(resource) &&
      contents->Rules().starts_with_rule &&
      contents->Rules().import_rules.empty() && !resource.ErrorOccurred()) {
    contents->SetReferencedFromResource();
  }
}

bool HTMLLinkElement::SheetLoaded(bool error) {
  // LinkStyle::SheetLoaded(), then
  // NotifyLoadedSheetAndAllCriticalSubresources().
  if (StyleSheetIsLoading()) {
    return false;
  }
  RemovePendingSheet();
  ScheduleEvent(/*loaded=*/!error);
  return true;
}

void HTMLLinkElement::SetToPendingState() {
  AddPendingSheet(Document::PendingSheetType::kBlocking);
}

void HTMLLinkElement::DidLoadImportOfCopy() {
  GetDocument().DidChangeStyleSheets(TreeRoot());
}

void HTMLLinkElement::AddPendingSheet(Document::PendingSheetType type) {
  if (type <= pending_sheet_type_) {
    return;
  }
  pending_sheet_type_ = type;
  if (type != Document::PendingSheetType::kNonBlocking) {
    GetDocument().AddPendingBlockingSheet(*this, type);
  }
}

void HTMLLinkElement::RemovePendingSheet() {
  const Document::PendingSheetType type = pending_sheet_type_;
  pending_sheet_type_ = Document::PendingSheetType::kNone;
  if (IsConnected() && type != Document::PendingSheetType::kNone) {
    GetDocument().DidChangeStyleSheets(TreeRoot());
  }
  if (type == Document::PendingSheetType::kDynamicRenderBlocking ||
      type == Document::PendingSheetType::kBlocking) {
    GetDocument().RemovePendingBlockingSheet(*this, type);
  }
}

void HTMLLinkElement::ScheduleEvent(bool loaded) {
  Document& document = GetDocument();
  Window* const window = ActiveWindowOf(document);
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  // The task holds the load event back until it fires, and checks it then.
  document.IncrementLoadEventDelayCount();
  tasks->PostTask(
      TaskType::kDOMManipulation,
      base::BindOnce(
          [](const cppgc::Persistent<HTMLLinkElement>& link,
             const cppgc::WeakPersistent<Document>& document, bool loaded) {
            link->DispatchLinkEvent(loaded);
            if (document) {
              document->DecrementLoadEventDelayCountAndCheckLoadEvent();
            }
          },
          cppgc::Persistent<HTMLLinkElement>(this),
          cppgc::WeakPersistent<Document>(&document), loaded));
}

void HTMLLinkElement::HintIfNeeded() {
  const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
  Window* const window = ActiveWindowOf(GetDocument());
  Fetcher* const fetcher = window ? window->GetFetcher() : nullptr;
  if ((!rel.is_dns_prefetch && !rel.is_preconnect) || !fetcher) {
    return;
  }
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
  const GURL url = href.empty() ? GURL() : GetDocument().CompleteUrl(href);
  // Only an origin of HTTP or HTTPS gets anything from the browser's
  // PreconnectManager.
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  if (rel.is_dns_prefetch) {
    fetcher->PrefetchDns(url);
  }
  if (rel.is_preconnect) {
    // A connection for requests with credentials, unless crossorigin says
    // anonymous, or a value that counts as it.
    const std::u16string* cross_origin = FindAttribute(u"crossorigin");
    fetcher->Preconnect(
        url,
        CrossOriginAttributeFromValue(
            cross_origin ? std::optional<std::u16string>(*cross_origin)
                         : std::nullopt) != CrossOriginAttribute::kAnonymous);
  }
}

bool HTMLLinkElement::KeepsPendingPreload() const {
  if (!pending_resource_ || !ShouldLoadLink() ||
      !LinkRelAttribute(AttributeOrEmpty(*this, u"rel")).is_link_preload) {
    return false;
  }
  Window* const window = ActiveWindowOf(GetDocument());
  return window && PreloadMediaMatches(*window);
}

bool HTMLLinkElement::PreloadMediaMatches(Window& window) const {
  const std::u16string* media = FindAttribute(u"media");
  if (!media || media->empty()) {
    return true;
  }
  MediaValues values = MediaValuesFor(window);
  values.strict_mode = !GetDocument().InQuirksMode();
  return MediaQueryEvaluator(values).Eval(*ParseMediaQuerySet(
      *media, MediaQueryFeatures::From(
                  bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
                      ->features())));
}

Resource* HTMLLinkElement::PreloadIfNeeded() {
  const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
  Window* const window = ActiveWindowOf(GetDocument());
  if (!rel.is_link_preload || !window) {
    return nullptr;
  }
  Document& document = GetDocument();
  const std::u16string as = base::ToLowerASCII(AttributeOrEmpty(*this, u"as"));
  const std::optional<ResourceType> type = ResourceTypeFromAsAttribute(as);
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
  GURL url = href.empty() ? GURL() : document.CompleteUrl(href);
  MediaValues values = MediaValuesFor(*window);
  values.strict_mode = !document.InQuirksMode();
  const MediaQueryFeatures features = MediaQueryFeatures::From(
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  // An image's imagesrcset and imagesizes choose its URL, as an img's do.
  const std::u16string* image_srcset = FindAttribute(u"imagesrcset");
  if (type == ResourceType::kImage && image_srcset && !image_srcset->empty()) {
    const std::u16string* image_sizes = FindAttribute(u"imagesizes");
    const float source_size =
        SizesAttributeParser(
            values, features,
            image_sizes ? std::optional<std::u16string_view>(*image_sizes)
                        : std::nullopt)
            .Size();
    const ImageCandidate candidate = BestFitSourceForImageAttributes(
        static_cast<float>(window->DevicePixelRatio()), source_size,
        url.is_valid()
            ? std::optional<std::u16string>(base::UTF8ToUTF16(url.spec()))
            : std::nullopt,
        *image_srcset);
    url = candidate.Url()
              ? document.CompleteUrl(StripHTMLSpaces(*candidate.Url()))
              : GURL();
  }
  if (!url.is_valid() || url.is_empty()) {
    window->AddConsoleMessage(ConsoleLevel::kWarning,
                              "<link rel=preload> has an invalid `href` value");
    return nullptr;
  }
  // Only if media matches.
  if (!PreloadMediaMatches(*window)) {
    return nullptr;
  }
  if (!type) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        IsValidButUnsupportedAs(as)
            ? "<link rel=preload> uses an unsupported `as` value"
            : "<link rel=preload> must have a valid `as` value");
    return nullptr;
  }
  if (!IsSupportedType(*type, AttributeOrEmpty(*this, u"type"))) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "<link rel=preload> has an unsupported `type` value");
    return nullptr;
  }
  FetchParameters params;
  params.url = url;
  params.type = *type;
  // Without crossorigin, a preload goes in mode no-cors with credentials,
  // even a font's, unlike @font-face's.
  const std::u16string* cross_origin = FindAttribute(u"crossorigin");
  switch (CrossOriginAttributeFromValue(
      cross_origin ? std::optional<std::u16string>(*cross_origin)
                   : std::nullopt)) {
    case CrossOriginAttribute::kNotSet:
      break;
    case CrossOriginAttribute::kAnonymous:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kSameOrigin;
      break;
    case CrossOriginAttribute::kUseCredentials:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kInclude;
      break;
  }
  if (const std::u16string* policy = FindAttribute(u"referrerpolicy")) {
    params.referrer_policy = FetchReferrerPolicyFromString(*policy);
  }
  if (const std::u16string* hint = FindAttribute(u"fetchpriority")) {
    params.priority_hint = FetchPriorityHintFromAttribute(*hint);
  }
  const std::u16string* integrity = FindAttribute(u"integrity");
  if (integrity && !integrity->empty()) {
    if (type == ResourceType::kScript || type == ResourceType::kCSSStyleSheet ||
        type == ResourceType::kFont) {
      params.integrity = ParseIntegrityAttribute(*integrity, nullptr);
    } else {
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "The `integrity` attribute is currently ignored for preload "
          "destinations that do not support subresource integrity. See "
          "https://crbug.com/981419 for more information");
    }
  }
  params.charset = document.Encoding();
  params.is_link_preload = true;
  // PreloadHelper::StartPreload() streams a fetch's and a text track's body.
  params.use_stream_on_response =
      type == ResourceType::kRaw || type == ResourceType::kTextTrack;
  params.initiator_name = u"link";
  // LinkLoader::LoadLink(): its nonce, and whether the parser made the link,
  // which 'strict-dynamic' takes for a script.
  params.nonce = Nonce();
  params.parser_disposition = created_by_parser_ || created_by_xml_parser_
                                  ? ParserDisposition::kParserInserted
                                  : ParserDisposition::kNotParserInserted;
  // A font blocks rendering from before its fetch starts, so that one that
  // fails at once, or is refused, has blocked it, as Blink's does.
  if (as == u"font") {
    if (RenderBlockingResourceManager* const manager =
            document.GetRenderBlockingResourceManager()) {
      manager->AddPendingFontPreload(*this);
    }
  }
  return document.Fetcher().RequestResource(params);
}

void HTMLLinkElement::ModulePreloadIfNeeded() {
  const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
  Window* const window = ActiveWindowOf(GetDocument());
  if (!rel.is_module_preload || !window) {
    return;
  }
  Document& document = GetDocument();
  // Step 1: no href, no fetch.
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
  if (href.empty()) {
    window->AddConsoleMessage(ConsoleLevel::kWarning,
                              "<link rel=modulepreload> has no `href` value");
    return;
  }
  Modulator* const modulator = window->GetModulator();
  if (!modulator) {
    return;
  }
  // Steps 2 and 3: the destination that as names, script where it names
  // none, and style and json, as ModulePreloadStyleJson, stable, has it.
  // Any other fails from a task.
  const std::u16string as = base::ToLowerASCII(AttributeOrEmpty(*this, u"as"));
  ModuleType module_type = ModuleType::kInvalid;
  if (as.empty() || as == u"script") {
    module_type = ModuleType::kJavaScriptOrWasm;
  } else if (as == u"style") {
    module_type = ModuleType::kCSS;
  } else if (as == u"json") {
    module_type = ModuleType::kJSON;
  } else {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "<link rel=modulepreload> has an invalid `as` value " +
            base::UTF16ToUTF8(as));
    module_preload_ =
        bindings::MakeGarbageCollected<ModulePreloadClient>(*this);
    modulator->PostTask(base::BindOnce(
        &ModulePreloadClient::NotifyModuleLoadFinished,
        cppgc::Persistent<ModulePreloadClient>(module_preload_.Get()),
        nullptr));
    return;
  }
  // Step 4.
  const GURL url = document.CompleteUrl(href);
  if (!url.is_valid()) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "<link rel=modulepreload> has an invalid `href` value " +
            base::UTF16ToUTF8(href));
    return;
  }
  // Only if media matches.
  const std::u16string* media = FindAttribute(u"media");
  if (media && !media->empty()) {
    MediaValues values = MediaValuesFor(*window);
    values.strict_mode = !document.InQuirksMode();
    const MediaQueryFeatures features = MediaQueryFeatures::From(
        bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
    if (!MediaQueryEvaluator(values).Eval(
            *ParseMediaQuerySet(*media, features))) {
      return;
    }
  }
  // Step 6: the module script credentials mode for crossorigin.
  ScriptFetchOptions options;
  const std::u16string* cross_origin = FindAttribute(u"crossorigin");
  options.credentials_mode =
      CrossOriginAttributeFromValue(
          cross_origin ? std::optional<std::u16string>(*cross_origin)
                       : std::nullopt) == CrossOriginAttribute::kUseCredentials
          ? FetchCredentialsMode::kInclude
          : FetchCredentialsMode::kSameOrigin;
  // Step 7.
  options.nonce = Nonce();
  // Steps 9 and 10: the integrity attribute's metadata, or, with no such
  // attribute, what the import map's integrity says of url.
  if (const std::u16string* integrity = FindAttribute(u"integrity")) {
    options.integrity_attribute = *integrity;
    if (!integrity->empty()) {
      std::vector<std::string> messages;
      options.integrity_metadata =
          ParseIntegrityAttribute(*integrity, &messages);
      for (std::string& message : messages) {
        window->AddConsoleMessage(ConsoleLevel::kError, std::move(message));
      }
    }
  } else {
    options.integrity_attribute = modulator->GetIntegrityMetadataString(url);
    options.integrity_metadata = modulator->GetIntegrityMetadata(url);
  }
  // Steps 11 to 13.
  options.parser_state = ParserDisposition::kNotParserInserted;
  options.referrer_policy =
      FetchReferrerPolicyFromString(AttributeOrEmpty(*this, u"referrerpolicy"));
  options.fetch_priority_hint =
      FetchPriorityHintFromAttribute(AttributeOrEmpty(*this, u"fetchpriority"));
  options.render_blocking = RenderBlockingBehavior::kNonBlocking;
  // Step 14, with the document's referrer, as ModulePreloadReferrer, stable,
  // has it: the single module script, not its imports.
  modulator->SetAcquiringImportMapsState(
      Modulator::AcquiringImportMapsState::kAfterModuleScriptLoad);
  module_preload_ = bindings::MakeGarbageCollected<ModulePreloadClient>(*this);
  modulator->FetchSingle(
      // A JavaScript module's destination; a JSON or CSS one has its own.
      ModuleScriptFetchRequest(url, module_type, FetchDestination::kScript,
                               options, kClientReferrer),
      ModuleGraphLevel::kDependentModuleFetch, module_preload_.Get());
}

void HTMLLinkElement::ModulePreloadFinished(ModulePreloadClient& client,
                                            bool loaded) {
  if (&client != module_preload_.Get()) {
    return;
  }
  module_preload_ = nullptr;
  // Steps 14 and 15.
  DispatchLinkEvent(loaded);
}

Resource* HTMLLinkElement::PrefetchIfNeeded() {
  const LinkRelAttribute rel(AttributeOrEmpty(*this, u"rel"));
  if (!rel.is_link_prefetch || !ActiveWindowOf(GetDocument())) {
    return nullptr;
  }
  Document& document = GetDocument();
  const std::u16string_view href =
      StripHTMLSpaces(AttributeOrEmpty(*this, u"href"));
  const GURL url = href.empty() ? GURL() : document.CompleteUrl(href);
  if (!url.is_valid()) {
    return nullptr;
  }
  FetchParameters params;
  params.url = url;
  params.type = ResourceType::kLinkPrefetch;
  // Without crossorigin, in mode no-cors with credentials.
  const std::u16string* cross_origin = FindAttribute(u"crossorigin");
  switch (CrossOriginAttributeFromValue(
      cross_origin ? std::optional<std::u16string>(*cross_origin)
                   : std::nullopt)) {
    case CrossOriginAttribute::kNotSet:
      break;
    case CrossOriginAttribute::kAnonymous:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kSameOrigin;
      break;
    case CrossOriginAttribute::kUseCredentials:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kInclude;
      break;
  }
  if (const std::u16string* policy = FindAttribute(u"referrerpolicy")) {
    params.referrer_policy = FetchReferrerPolicyFromString(*policy);
  }
  if (const std::u16string* hint = FindAttribute(u"fetchpriority")) {
    params.priority_hint = FetchPriorityHintFromAttribute(*hint);
  }
  params.initiator_name = u"link";
  return document.Fetcher().RequestResource(params);
}

void HTMLLinkElement::NotifyFinished(Resource& resource) {
  if (&resource == style_resource_.Get()) {
    StyleSheetFinished(resource);
    return;
  }
  if (&resource != pending_resource_.Get()) {
    return;
  }
  // LinkLoader::NotifyFinished(): a preload whose resource forces a check, as
  // a link preload's does, fails if it did not pass, and tells the console
  // nothing, which hears of it from the element that takes the resource.
  const bool loaded =
      !resource.ErrorOccurred() &&
      (!resource.ForceIntegrityChecks() || resource.PassedIntegrityChecks());
  pending_resource_ = nullptr;
  resource.RemoveClient(this);
  if (!adding_client_) {
    // PendingLinkPreload::NotifyFinished(): a font lets rendering go first.
    UnblockRendering();
    DispatchLinkEvent(loaded);
    return;
  }
  // A resource that has ended tells a finish observer from a task, as
  // Resource::TriggerNotificationForFinishObservers() posts it.
  Window* const window = ActiveWindowOf(GetDocument());
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  tasks->PostTask(
      TaskType::kNetworking,
      base::BindOnce(
          [](const cppgc::Persistent<HTMLLinkElement>& link,
             uint64_t generation, bool loaded) {
            if (link->load_generation_ == generation) {
              link->UnblockRendering();
              link->DispatchLinkEvent(loaded);
            }
          },
          cppgc::Persistent<HTMLLinkElement>(this), load_generation_, loaded));
}

void HTMLLinkElement::UnblockRendering() {
  if (RenderBlockingResourceManager* const manager =
          GetDocument().GetRenderBlockingResourceManager()) {
    manager->RemovePendingFontPreload(*this);
  }
}

void HTMLLinkElement::DispatchLinkEvent(bool loaded) {
  FireSimpleEvent(*this, loaded ? u"load" : u"error");
}

}  // namespace mitto
