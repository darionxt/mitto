// Copyright (C) 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Ericsson AB. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/html_frame_owner_element.h"

#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/permissions_policy.h"
#include "mitto/dom/permissions_policy_parser.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/window.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_embedded_content.h"
#include "mitto/style/computed_style.h"
#include "url/gurl.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The URL of a srcdoc document, which a frame with srcdoc shows.
constexpr char16_t kSrcdocUrl[] = u"about:srcdoc";

// DoesParentAllowLazyLoadingChildren(): what the element of the document's
// frame says, and yes for a document of no frame's element.
bool DoesParentAllowLazyLoadingChildren(const mitto::Document& document) {
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  const HTMLFrameOwnerElement* const owner = frame ? frame->Owner() : nullptr;
  return !owner || owner->ShouldLazyLoadChildren();
}

// The longest csp attribute that an iframe keeps.
constexpr size_t kMaxLengthCSPAttribute = 4096;

// Blink's IsAsciiSpace(): a space, or a tab, line feed, line tabulation, form
// feed or carriage return.
bool IsCSPSpace(char16_t c) {
  return c == ' ' || (c >= '\t' && c <= '\r');
}

bool IsCSPDirectiveNameCharacter(char16_t c) {
  return base::IsAsciiAlphaNumeric(c) || c == '-';
}

bool IsCSPDirectiveValueCharacter(char16_t c) {
  return IsCSPSpace(c) || (base::IsAsciiPrintable(c) && c != ',' && c != ';');
}

// MatchesTheSerializedCSPGrammar(): whether `value` is a serialized policy,
// directives with names and values of the characters that they may have,
// between semicolons.
bool MatchesTheSerializedCSPGrammar(std::u16string_view value) {
  size_t i = 0;
  while (i < value.size()) {
    while (i < value.size() && IsCSPSpace(value[i])) {
      ++i;
    }
    // A directive's name, then its value after at least one space.
    bool directive_name_found = false;
    while (i < value.size() && IsCSPDirectiveNameCharacter(value[i])) {
      ++i;
      directive_name_found = true;
    }
    if (directive_name_found) {
      bool space_found = false;
      while (i < value.size() && IsCSPSpace(value[i])) {
        ++i;
        space_found = true;
      }
      if (space_found) {
        while (i < value.size() && IsCSPDirectiveValueCharacter(value[i])) {
          ++i;
        }
      }
    }
    if (i == value.size()) {
      return true;
    }
    // At least one semicolon.
    bool semicolon_found = false;
    while (i < value.size() && value[i] == ';') {
      ++i;
      semicolon_found = true;
    }
    if (!semicolon_found) {
      return false;
    }
  }
  return true;
}

}  // namespace

HTMLFrameOwnerElement::HTMLFrameOwnerElement(mitto::Document& document,
                                             const std::u16string& local_name)
    : HTMLElement(document, local_name),
      should_lazy_load_children_(DoesParentAllowLazyLoadingChildren(document)) {
}

HTMLFrameOwnerElement::~HTMLFrameOwnerElement() = default;

void HTMLFrameOwnerElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(feature_policy_);
}

FrameOwnerElementType HTMLFrameOwnerElement::OwnerType() const {
  if (HasHTMLTagName(u"object")) {
    return FrameOwnerElementType::kObject;
  }
  if (HasHTMLTagName(u"embed")) {
    return FrameOwnerElementType::kEmbed;
  }
  return HasHTMLTagName(u"frame") ? FrameOwnerElementType::kFrame
                                  : FrameOwnerElementType::kIframe;
}

void HTMLFrameOwnerElement::RenderFallbackContent(Frame& frame) {}

Window* HTMLFrameOwnerElement::ContentWindow() const {
  return content_frame_ ? content_frame_->DomWindow() : nullptr;
}

mitto::Document* HTMLFrameOwnerElement::ContentDocument() const {
  Window* const window = ContentWindow();
  if (!window || !window->HasDocument()) {
    return nullptr;
  }
  // The HTML Standard's contentDocument: null unless the document's origin is
  // same origin-domain with the current settings object's, and, as
  // [CheckSecurity=ReturnValue] asks BindingSecurity, of its agent cluster,
  // which Chrome has in another process otherwise.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (isolate && isolate->InContext() &&
      !Window::CanAccess(Window::Current(), *window)) {
    return nullptr;
  }
  return &window->GetDocument();
}

mitto::Document* HTMLFrameOwnerElement::GetSVGDocument() const {
  mitto::Document* const document = ContentDocument();
  return document && document->IsSVGDocument() ? document : nullptr;
}

void HTMLFrameOwnerElement::DispatchLoad() {
  bindings::EventInit init;
  Event* const event = Event::Create(u"load", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

Node::InsertionNotificationRequest HTMLFrameOwnerElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  return InsertionNotificationRequest::
      kInsertionShouldCallDidNotifySubtreeInsertions;
}

void HTMLFrameOwnerElement::DidRecalcStyle(const ComputedStyle& style) {
  may_have_box_ = !style.IsEnsuredInDisplayNone();
  if (may_have_box_) {
    // LayoutEmbeddedContent::PropagateZoomFactor().
    SetFrameZoom(style.EffectiveZoom());
  }
  const bool had_box = std::exchange(last_style_had_box_, may_have_box_);
  if (!may_have_box_ && content_frame_) {
    AwaitChangeForBox();
  }
  const Element* const parent = FlatTreeParentElement();
  if (parent && parent->LastComputedStyle()->IsEnsuredInDisplayNone() &&
      !had_box) {
    // Blink gives it no style, but for a script that asks for it. One that it
    // had goes as the parent is hidden, which counts as below.
    return;
  }
  // StyleEngine::ResolveColorSchemeForEmbedding().
  const bool prefers_dark = !may_have_box_ || style.ColorSchemeFlagsIsNormal()
                                ? GetDocument().GetStyleEngine()->PrefersDark()
                                : style.DarkColorScheme();
  if (prefers_dark_ == prefers_dark) {
    return;
  }
  prefers_dark_ = prefers_dark;
  // Document::ColorSchemeChanged().
  const Window* const window = ContentWindow();
  if (!window || !window->HasDocument()) {
    return;
  }
  Document& document = window->GetDocument();
  if (StyleEngine* const engine = document.GetStyleEngine()) {
    engine->SetPrefersDark(prefers_dark);
  }
  document.MediaQueryAffectingValueChanged();
}

void HTMLFrameOwnerElement::UpdateFrameZoom() {
  const Window* const window = GetDocument().DefaultView();
  if (!window ||
      (!is_frame_zoom_outdated_ && !window->HadFrameSinceStyleChange())) {
    return;
  }
  GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
  is_frame_zoom_outdated_ = false;
  const ComputedStyle* const style = LastComputedStyle().get();
  if (style && !style->IsEnsuredInDisplayNone()) {
    // The style may be older than the frame.
    SetFrameZoom(style->EffectiveZoom());
  }
}

void HTMLFrameOwnerElement::SetFrameZoom(float zoom) {
  if (frame_zoom_ == zoom) {
    return;
  }
  Window* const window = ContentWindow();
  Document* const document =
      window && window->HasDocument() ? &window->GetDocument() : nullptr;
  // LocalFrame::SetZoomFactors()
  if (document && document->IsSVGDocument()) {
    const SVGSVGElement* const root = document->RootElement();
    if (root && !root->ZoomAndPanEnabled()) {
      return;
    }
  }
  frame_zoom_ = zoom;
  if (document) {
    document->LayoutZoomFactorChanged();
  }
}

void HTMLFrameOwnerElement::UpdateFrameGeometry() {
  Window* const window = ContentWindow();
  if (!window) {
    return;
  }
  if (const std::optional<gfx::Size> size = LaidOutFrameSize()) {
    window->SetLayoutSize(*size);
  } else if (!window->HasLayoutSize()) {
    window->SetLayoutSize(gfx::Size());
  }
}

std::optional<gfx::Size> HTMLFrameOwnerElement::LaidOutFrameSize() const {
  const auto* const box = DynamicTo<LayoutEmbeddedContent>(GetLayoutObject());
  return box && !box->NeedsLayout() ? std::optional(box->FrameSize())
                                    : std::nullopt;
}

void HTMLFrameOwnerElement::DidNotifySubtreeInsertionsToDocument() {
  // HTMLFrameElementBase::DidNotifySubtreeInsertionsToDocument(): only in a
  // document that has a frame, and only once.
  if (!IsConnected() || content_frame_) {
    return;
  }
  Window* const window = GetDocument().DefaultView();
  if (!window || !window->GetFrame()) {
    return;
  }
  // SetNameAndOpenURL().
  const std::u16string* const name = FindAttribute(u"name");
  frame_name_ = name ? *name : std::u16string();
  OpenURL();
}

void HTMLFrameOwnerElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  // ChildFrameDisconnector: a frame whose element leaves the document goes,
  // but for one that moveBefore() moves, which keeps its frame.
  if (!IsConnected() && !GetDocument().StatePreservingAtomicMoveInProgress()) {
    DisconnectContentFrame();
  }
}

void HTMLFrameOwnerElement::AttributeChanged(const QualifiedName& name,
                                             const std::u16string* old_value,
                                             const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  ParseFrameAttribute(name, old_value, new_value);
}

void HTMLFrameOwnerElement::DidCloneAttributes() {
  HTMLElement::DidCloneAttributes();
  for (const Attribute& attribute : attributes()) {
    ParseFrameAttribute(attribute.name, nullptr, &attribute.value);
  }
}

void HTMLFrameOwnerElement::ParseFrameAttribute(
    const QualifiedName& name,
    const std::u16string* old_value,
    const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  // HTMLIFrameElement::ParseAttribute() tells the browser of the element's
  // attributes again when its src, id or name changes, when its csp or
  // credentialless attribute does, and when its adauctionheaders comes or
  // goes in a secure context.
  bool did_change_attributes =
      HasHTMLTagName(u"iframe") &&
      (name.local_name == u"src" || name.local_name == u"id" ||
       name.local_name == u"name") &&
      ((old_value == nullptr) != (new_value == nullptr) ||
       (old_value && *old_value != *new_value));
  if (name.local_name == u"srcdoc") {
    if (new_value) {
      SetLocation(kSrcdocUrl);
    } else if (const std::u16string* const src = FindAttribute(u"src")) {
      SetLocation(std::u16string(StripHTMLSpaces(*src)));
    } else if (old_value) {
      // A srcdoc that goes with no src left loads about:blank
      // (https://crbug.com/1233143).
      SetLocation(base::ASCIIToUTF16(std::string_view(url::kAboutBlankURL)));
    }
  } else if (name.local_name == u"src" && !FindAttribute(u"srcdoc")) {
    SetLocation(new_value ? std::u16string(StripHTMLSpaces(*new_value))
                          : std::u16string());
  } else if (name.local_name == u"id" || name.local_name == u"name") {
    frame_name_ = new_value ? *new_value : std::u16string();
  } else if ((name.local_name == u"marginwidth" ||
              name.local_name == u"marginheight") &&
             (HasHTMLTagName(u"iframe") || HasHTMLTagName(u"frame"))) {
    const std::optional<uint32_t> value =
        new_value ? ParseHTMLNonNegativeInteger(*new_value) : std::nullopt;
    SetMargin(
        name.local_name, value ? base::saturated_cast<int32_t>(*value) : -1,
        name.local_name == u"marginwidth" ? margin_width_ : margin_height_);
  } else if (name.local_name == u"sandbox" && HasHTMLTagName(u"iframe")) {
    // It holds from the frame's next navigation on.
    sandbox_flags_ = SandboxFlags::kNone;
    if (new_value) {
      const SandboxPolicy policy =
          ParseSandboxPolicy(base::UTF16ToUTF8(*new_value));
      sandbox_flags_ = policy.flags;
      Window* const window = GetDocument().DefaultView();
      if (!policy.error_message.empty() && window) {
        window->AddConsoleMessage(
            ConsoleLevel::kError,
            base::StrCat({"Error while parsing the 'sandbox' attribute: ",
                          policy.error_message}));
      }
    }
    UpdateContainerPolicy();
  } else if ((name.local_name == u"allow" ||
              name.local_name == u"allowfullscreen" ||
              name.local_name == u"allowpaymentrequest") &&
             HasHTMLTagName(u"iframe")) {
    UpdateContainerPolicy();
  } else if (name.local_name == u"loading") {
    LoadingAttributeChanged(new_value);
  } else if (name.local_name == u"csp" && HasHTMLTagName(u"iframe")) {
    // HTMLIFrameElement::ParseAttribute(): a value with a line break, or that
    // is no serialized policy or is too long, leaves the element none, with a
    // console error, but its frame tells the browser of none only with its
    // next change of attributes. Another value is the required policy of the
    // frame's next navigation, which the browser hears of at once.
    Window* const window = GetDocument().DefaultView();
    if (new_value &&
        (new_value->find_first_of(u"\n\r") != std::u16string::npos ||
         !MatchesTheSerializedCSPGrammar(*new_value))) {
      required_csp_.reset();
      if (window) {
        window->AddConsoleMessage(
            ConsoleLevel::kError,
            base::StrCat({"'csp' attribute is invalid: ",
                          base::UTF16ToUTF8(*new_value)}));
      }
    } else if (new_value && new_value->size() > kMaxLengthCSPAttribute) {
      required_csp_.reset();
      if (window) {
        window->AddConsoleMessage(
            ConsoleLevel::kError,
            base::StrCat({"'csp' attribute too long. The max length for the "
                          "'csp' attribute is ",
                          base::NumberToString(kMaxLengthCSPAttribute),
                          " bytes."}));
      }
    } else {
      std::optional<std::u16string> value;
      if (new_value) {
        value = *new_value;
      }
      if (value != required_csp_) {
        required_csp_ = std::move(value);
        did_change_attributes = true;
      }
    }
  } else if (name.local_name == u"credentialless" &&
             HasHTMLTagName(u"iframe")) {
    // HTMLIFrameElement::ParseAttribute(): its frame tells the browser of a
    // change, for its next navigation.
    const bool credentialless = new_value != nullptr;
    if (credentialless != credentialless_) {
      credentialless_ = credentialless;
      did_change_attributes = true;
    }
  } else if (name.local_name == u"adauctionheaders" &&
             HasHTMLTagName(u"iframe")) {
    // HTMLIFrameElement::ParseAttribute(): the browser hears of the element's
    // attributes again, so of a csp attribute that a value since found
    // invalid took away.
    Window* const window = GetDocument().ContextWindow();
    if (window && window->IsSecureContext() &&
        (old_value == nullptr) != (new_value == nullptr)) {
      did_change_attributes = true;
    }
  }
  if (did_change_attributes && content_frame_) {
    content_frame_->DidChangeIframeAttributes();
  }
}

void HTMLFrameOwnerElement::SetMargin(std::u16string_view name,
                                      int32_t value,
                                      int32_t& margin) {
  if (margin == value) {
    return;
  }
  // Document::WillChangeFrameOwnerProperties().
  Window* const window = ContentWindow();
  HTMLElement* const body =
      window && window->HasDocument() ? window->GetDocument().Body() : nullptr;
  if (body) {
    body->SetReflectedIntegerAttribute(name, value);
  }
  margin = value;
}

PermissionsPolicy* HTMLFrameOwnerElement::FeaturePolicy() {
  Window* const window = GetDocument().ContextWindow();
  if (!feature_policy_ && window) {
    feature_policy_ = PermissionsPolicy::Create(*window, FrameState(*window));
  }
  return feature_policy_.Get();
}

std::unique_ptr<PermissionsPolicyState> HTMLFrameOwnerElement::FrameState(
    Window& window) const {
  const url::Origin origin = OriginForPermissionsPolicy();
  return std::make_unique<PermissionsPolicyState>(
      &window.GetDocument().GetPermissionsPolicyState(), container_policy_,
      origin,
      IsUnloadDeprecated(window.Start().features.deprecated_unload, origin),
      /*is_headerless=*/false, ParsedPolicy());
}

url::Origin HTMLFrameOwnerElement::OriginForPermissionsPolicy() const {
  // MakeOriginForPermissionsPolicy(): a sandboxed document's origin is opaque,
  // and one that inherits its origin has its parent's.
  if ((sandbox_flags_ & SandboxFlags::kOrigin) != SandboxFlags::kNone) {
    return url::Origin();
  }
  // Document::ShouldInheritSecurityOriginFromOwner(). A URL that does not parse
  // is no empty one, unless nothing of it is left.
  const Document& document = GetDocument();
  const GURL url = document.CompleteUrl(url_);
  const bool inherits =
      url_.empty() ||
      (url.is_valid() ? url.SchemeIs(url::kAboutScheme)
                      : document.UnresolvedUrlSpec(url_).empty());
  return inherits ? document.ContextWindow()->GetSecurityOrigin()
                  : url::Origin::Create(url);
}

void HTMLFrameOwnerElement::UpdateContainerPolicy() {
  container_policy_.clear();
  if (!HasHTMLTagName(u"iframe")) {
    // GetLegacyFramePolicies(): the documents of a frame, object or embed
    // element have no fullscreen, and may have unload for any origin, which
    // the parent's own policy still decides, as they have no allow.
    container_policy_.emplace_back(PolicyFeatureNamed("fullscreen"),
                                   PolicyAllowlist());
    container_policy_.emplace_back(
        PolicyFeatureNamed("unload"),
        PolicyAllowlist{.all_origins = true, .opaque_source = true});
    return;
  }
  // HTMLIFrameElement::ConstructContainerPolicy().
  Window* const window = GetDocument().ContextWindow();
  if (!window) {
    return;
  }
  std::vector<PolicyMessage> messages;
  const std::u16string* const allow = FindAttribute(u"allow");
  container_policy_ = ParseAllowAttribute(
      allow ? std::u16string_view(*allow) : std::u16string_view(),
      window->GetSecurityOrigin(), OriginForPermissionsPolicy(),
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features(),
      messages);
  for (const auto& [attribute, feature] :
       {std::pair(u"allowfullscreen", "fullscreen"),
        std::pair(u"allowpaymentrequest", "payment")}) {
    if (FindAttribute(attribute) &&
        !AllowEverywhereIfNotPresent(feature, container_policy_)) {
      messages.push_back(
          {.text = base::StrCat({"Allow attribute will take precedence over '",
                                 base::UTF16ToUTF8(attribute), "'."})});
    }
  }
  if (feature_policy_) {
    feature_policy_->SetFrameState(FrameState(*window));
  }
  // Document::AddConsoleMessage(): one of no window says nothing.
  if (Window* const view = GetDocument().DefaultView()) {
    for (PolicyMessage& message : messages) {
      view->AddPolicyMessage(
          message.is_error ? ConsoleLevel::kError : ConsoleLevel::kWarning,
          std::move(message.text),
          /*discard_duplicate=*/true);
    }
  }
}

void HTMLFrameOwnerElement::SetLocation(std::u16string location) {
  url_ = std::move(location);
  if (IsConnected()) {
    OpenURL();
  }
}

void HTMLFrameOwnerElement::OpenURL() {
  Window* const window = GetDocument().DefaultView();
  Frame* const parent = window ? window->GetFrame() : nullptr;
  if (!parent) {
    return;
  }
  // An empty URL is about:blank's.
  const GURL url = url_.empty() ? GURL(url::kAboutBlankURL)
                                : GetDocument().CompleteUrl(url_);
  // loading=eager holds for the frames under the element's frame at once,
  // whichever of its attributes the parser set first.
  if (should_lazy_load_children_) {
    const std::u16string* const loading = FindAttribute(u"loading");
    if (loading && base::EqualsCaseInsensitiveASCII(*loading, u"eager")) {
      should_lazy_load_children_ = false;
    }
  }
  UpdateContainerPolicy();
  if (!content_frame_) {
    content_frame_ = parent->CreateChildFrame(*this, frame_name_);
    if (!content_frame_) {
      return;
    }
    DidCreateFrame(*window);
    // A frame that the element makes again, once it has had a lazy one, does
    // not wait.
    if (!has_lazy_load_observer_ && LazyLoadIfPossible(url)) {
      return;
    }
    // HTMLFrameOwnerElement::LoadOrRedirectSubframe() asks
    // FrameLoader::AllowRequestForThisFrame() about a new frame's request
    // before its navigation asks again: a javascript: URL goes through the
    // policies of the element's window twice, so a report-only one reports it
    // twice, and a sandbox that withholds the frame's origin stops it after
    // the first.
    if (url.SchemeIs(url::kJavaScriptScheme) &&
        (!AllowInlineJavascriptUrl(*window, JavascriptUrlSource(url), this) ||
         (GetSandboxFlags() & SandboxFlags::kOrigin) != SandboxFlags::kNone)) {
      return;
    }
  } else if (!CanNavigate(*parent, *content_frame_, url) ||
             LazyLoadIfPossible(url)) {
    return;
  }
  content_frame_->NavigateFromOwner(url, ReferrerPolicyAttribute(),
                                    /*replace_current_item=*/false);
}

bool HTMLFrameOwnerElement::LoadOrRedirectSubframe(const GURL& url,
                                                   std::u16string name,
                                                   bool replace_current_item) {
  Window* const window = GetDocument().DefaultView();
  Frame* const parent = window ? window->GetFrame() : nullptr;
  if (!parent) {
    return false;
  }
  frame_name_ = std::move(name);
  // loading=eager holds for the frames under the element's frame at once.
  if (should_lazy_load_children_) {
    const std::u16string* const loading = FindAttribute(u"loading");
    if (loading && base::EqualsCaseInsensitiveASCII(*loading, u"eager")) {
      should_lazy_load_children_ = false;
    }
  }
  UpdateContainerPolicy();
  if (content_frame_) {
    // The frame that the element has navigates, or waits to, as Blink's
    // ContentFrame()->Navigate() does.
    if (!CanNavigate(*parent, *content_frame_, url)) {
      return false;
    }
    if (!LazyLoadIfPossible(url, replace_current_item)) {
      content_frame_->NavigateFromOwner(url, ReferrerPolicyAttribute(),
                                        replace_current_item);
    }
    return true;
  }
  content_frame_ = parent->CreateChildFrame(*this, frame_name_);
  if (!content_frame_) {
    return false;
  }
  DidCreateFrame(*window);
  if (!has_lazy_load_observer_ &&
      LazyLoadIfPossible(url, replace_current_item)) {
    return true;
  }
  // FrameLoader::AllowRequestForThisFrame(): a URL that the parent's window
  // may not display starts nothing, which the element hears of, as an
  // object falls back for it.
  if (!CanDisplay(*window, url)) {
    return false;
  }
  content_frame_->NavigateFromOwner(url, ReferrerPolicyAttribute(),
                                    replace_current_item);
  return true;
}

void HTMLFrameOwnerElement::LoadingAttributeChanged(
    const std::u16string* new_value) {
  // HTMLFrameOwnerElement::ParseAttribute(): eager, or anything but lazy in
  // a page in front, loads a frame that waits now.
  const bool eager =
      new_value && base::EqualsCaseInsensitiveASCII(*new_value, u"eager");
  const bool lazy =
      new_value && base::EqualsCaseInsensitiveASCII(*new_value, u"lazy");
  if (GetDocument().DefaultView() &&
      (eager || !lazy || GetDocument().Hidden())) {
    should_lazy_load_children_ = false;
    if (IsLazyLoadPending()) {
      LoadLazyFrameImmediately();
    }
  }
}

FetchReferrerPolicy HTMLFrameOwnerElement::ReferrerPolicyAttribute() const {
  if (!HasHTMLTagName(u"iframe")) {
    return FetchReferrerPolicy::kDefault;
  }
  const std::u16string* const policy = FindAttribute(u"referrerpolicy");
  return policy ? FetchReferrerPolicyFromString(*policy)
                : FetchReferrerPolicy::kDefault;
}

bool HTMLFrameOwnerElement::LazyLoadIfPossible(const GURL& url,
                                               bool replace_current_item) {
  const std::u16string* const loading = FindAttribute(u"loading");
  const bool loading_lazy =
      loading && base::EqualsCaseInsensitiveASCII(*loading, u"lazy");
  // IsFrameLazyLoadable(): an HTTP or HTTPS URL, from a document that runs
  // scripts, of loading=lazy, or one that Blink's automatic lazy loading would
  // take, of an origin that the document's may not access where it may, as
  // after document.domain set its own, whatever the URL's.
  Window* const window = GetDocument().DefaultView();
  if (!url.SchemeIsHTTPOrHTTPS() || !window ||
      !window->CanExecuteScripts(/*about_to_execute=*/false)) {
    return false;
  }
  if (!loading_lazy &&
      (!should_lazy_load_children_ || window->CanAccessOriginOf(url))) {
    return false;
  }
  should_lazy_load_children_ = false;
  CancelPendingLazyLoad();
  has_lazy_load_observer_ = true;
  // CheckAndRecordIfShouldLazilyLoadFrame(): only loading=lazy, in a page in
  // front.
  if (!loading_lazy || GetDocument().Hidden()) {
    return false;
  }
  // LazyLoadFrameObserver::DeferLoadUntilNearViewport(): its intersection
  // observer goes from the next rendering opportunity's post-lifecycle steps.
  // A Page lays nothing out, so a frame that waits comes near the viewport
  // then, as a lazy image does.
  // It keeps its request as it was, with the referrer policy that the element
  // had then.
  lazy_load_url_ = url;
  lazy_load_referrer_policy_ = ReferrerPolicyAttribute();
  lazy_load_replace_current_item_ = replace_current_item;
  const uint64_t number = ++lazy_load_number_;
  window->RequestPostLifecycleSteps(base::BindOnce(
      [](const cppgc::WeakPersistent<HTMLFrameOwnerElement>& element,
         uint64_t number) {
        if (element && element->lazy_load_number_ == number &&
            element->IsLazyLoadPending()) {
          element->LoadLazyFrameImmediately();
        }
      },
      cppgc::WeakPersistent<HTMLFrameOwnerElement>(this), number));
  return true;
}

void HTMLFrameOwnerElement::DidCreateFrame(Window& window) {
  // A new LocalFrame has its parent's until LayoutEmbeddedContent::
  // UpdateOnEmbeddedContentViewChange() gives it the box's.
  const LayoutObject* const box = GetLayoutObject();
  SetFrameZoom(box ? box->Style().EffectiveZoom() : window.LayoutZoomFactor());
  may_have_box_ = false;
  MayHaveBoxAfterFrame(window);
}

void HTMLFrameOwnerElement::AwaitChangeForBox() {
  if (std::exchange(awaits_change_for_box_, true)) {
    return;
  }
  RunAtNextStyleChange(base::BindOnce(
      [](const cppgc::WeakPersistent<HTMLFrameOwnerElement>& element) {
        if (!element) {
          return;
        }
        element->awaits_change_for_box_ = false;
        if (Window* const window = element->GetDocument().DefaultView()) {
          element->MayHaveBoxAfterFrame(*window);
        }
      },
      cppgc::WeakPersistent<HTMLFrameOwnerElement>(this)));
}

void HTMLFrameOwnerElement::MayHaveBoxAfterFrame(Window& window) {
  window.RequestPostLifecycleSteps(base::BindOnce(
      [](const cppgc::WeakPersistent<HTMLFrameOwnerElement>& element) {
        if (!element || !element->IsConnected() || !element->content_frame_) {
          return;
        }
        // Nothing has gone by a style that was never asked for.
        if (element->LastComputedStyle()) {
          element->GetDocument().UpdateStyleAndLayoutTreeForElement(*element);
          if (element->LastComputedStyle()->IsEnsuredInDisplayNone()) {
            element->AwaitChangeForBox();
            return;
          }
        } else {
          element->WillTakeFrameZoom();
        }
        element->may_have_box_ = true;
      },
      cppgc::WeakPersistent<HTMLFrameOwnerElement>(this)));
}

void HTMLFrameOwnerElement::LoadLazyFrameImmediately() {
  const GURL url = *std::exchange(lazy_load_url_, std::nullopt);
  ++lazy_load_number_;
  // Its frame stays the one it waited in, as the element's disconnect cancels
  // the wait.
  if (content_frame_) {
    content_frame_->NavigateFromOwner(url, lazy_load_referrer_policy_,
                                      lazy_load_replace_current_item_);
  }
}

void HTMLFrameOwnerElement::CancelPendingLazyLoad() {
  lazy_load_url_.reset();
  ++lazy_load_number_;
}

void HTMLFrameOwnerElement::DisconnectContentFrame() {
  Frame* const frame = content_frame_;
  if (!frame) {
    return;
  }
  CancelPendingLazyLoad();
  // The frame clears itself from the element as it goes.
  frame->Detach();
  content_frame_ = nullptr;
}

Element::FocusableState HTMLFrameOwnerElement::SupportsFocus() const {
  return FocusableState::kFocusable;
}

bool HTMLFrameOwnerElement::IsKeyboardFocusable() const {
  return content_frame_ && HTMLElement::IsKeyboardFocusable();
}

void HTMLFrameOwnerElement::SetFocused(bool now_focused, FocusType focus_type) {
  HTMLElement::SetFocused(now_focused, focus_type);
  // HTMLFrameElementBase::SetFocused().
  const FrameOwnerElementType type = OwnerType();
  if (type != FrameOwnerElementType::kIframe &&
      type != FrameOwnerElementType::kFrame) {
    return;
  }
  Frame* const frame = GetDocument().GetFrame();
  if (!frame) {
    return;
  }
  FocusController& focus = frame->GetFocusController();
  if (now_focused) {
    focus.SetFocusedFrame(content_frame_);
  } else if (focus.FocusedFrame() == content_frame_) {
    // Another frame may have the focus already, which it keeps.
    focus.SetFocusedFrame(nullptr);
  }
}

}  // namespace mitto
