// Copyright (C) 2008, 2010 Apple Inc. All rights reserved.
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
// Copyright (C) 2009 Google Inc. All rights reserved.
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

#include "mitto/dom/location.h"

#include <optional>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_location.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_string_list.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/window.h"
#include "mitto/url_user_info.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// static
Location* Location::Create(Window* window) {
  return bindings::MakeGarbageCollected<Location>(window);
}

// static
bindings::ScriptWrappable* Location::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<Location>(
      info, bindings::V8Location::kWrapperTypeInfo, nullptr);
}

// static
bool Location::AccessCheckCallback(v8::Local<v8::Context> accessing_context,
                                   v8::Local<v8::Object> accessed_object,
                                   v8::Local<v8::Value> data) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const Location* const location =
      bindings::V8Location::ToWrappable(isolate, accessed_object);
  // A Known Gap's Location of no window has nothing of a window to keep.
  if (location && !location->window_) {
    return true;
  }
  const Window* const accessing = Window::From(isolate, accessing_context);
  const Window* const accessed = location ? location->window_.Get() : nullptr;
  return accessing && accessing->HasDocument() && accessed &&
         accessed->HasDocument() && Window::CanAccess(*accessing, *accessed);
}

// static
void Location::FailedAccessCheckFor(v8::Isolate* isolate,
                                    v8::Local<v8::Object> holder) {
  const Location* const location =
      bindings::V8Location::ToWrappable(isolate, holder);
  // Throwing nothing could let a caller through, so a holder of no window's
  // Location crashes, as in Blink.
  CHECK(location && location->window_);
  Window::FailedAccessCheckFor(isolate, *location->window_);
}

Location::Location(Window* window) : window_(window) {}

Location::~Location() = default;

const bindings::WrapperTypeInfo* Location::GetWrapperTypeInfo() const {
  return &bindings::V8Location::kWrapperTypeInfo;
}

void Location::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(window_);
  visitor->Trace(ancestor_origins_);
}

// The origin of each of its frame's ancestors, from the parent up, and an
// empty list once the window has no frame, made once with
// AncestorOriginsStoredOnDocument and on each read without it.
DOMStringList* Location::AncestorOrigins() {
  const bool stored =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(
              bindings::RuntimeFeature::kAncestorOriginsStoredOnDocument);
  if (!window_ || !window_->GetFrame()) {
    if (!ancestor_origins_ || ancestor_origins_->Length() > 0 || !stored) {
      ancestor_origins_ = bindings::MakeGarbageCollected<DOMStringList>();
    }
    return ancestor_origins_.Get();
  }
  if (!ancestor_origins_ || !stored) {
    ancestor_origins_ = bindings::MakeGarbageCollected<DOMStringList>();
    for (Frame* frame = window_->GetFrame()->Parent(); frame;
         frame = frame->Parent()) {
      ancestor_origins_->Append(base::UTF8ToUTF16(
          frame->DomWindow()->GetSecurityOrigin().Serialize()));
    }
  }
  return ancestor_origins_.Get();
}

// The URL of the window's document, as Blink's Location reads it from its
// window's document each time.
GURL Location::Url() const {
  if (!window_) {
    return GURL(url::kAboutBlankURL);
  }
  return GURL(window_->GetDocument().UrlForBinding());
}

std::u16string Location::Href() const {
  // KURL::StrippedForUseAsHref().
  return base::UTF8ToUTF16(WithoutUserInfo(Url()).spec());
}

std::u16string Location::Origin() const {
  return base::UTF8ToUTF16(url::Origin::Create(Url()).Serialize());
}

std::u16string Location::Protocol() const {
  return base::StrCat({base::UTF8ToUTF16(Url().scheme()), u":"});
}

std::u16string Location::Host() const {
  const GURL url = Url();
  if (!url.has_port()) {
    return base::UTF8ToUTF16(url.host());
  }
  return base::UTF8ToUTF16(base::StrCat({url.host(), ":", url.port()}));
}

std::u16string Location::Hostname() const {
  return base::UTF8ToUTF16(Url().host());
}

std::u16string Location::Port() const {
  return base::UTF8ToUTF16(Url().port());
}

std::u16string Location::Pathname() const {
  return base::UTF8ToUTF16(Url().path());
}

// "?" and the query, or nothing for none or an empty one, as Blink's
// DOMURLUtilsReadOnly::search() gives it.
std::u16string Location::Search() const {
  const GURL url = Url();
  if (url.query().empty()) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(base::StrCat({"?", url.query()}));
}

std::u16string Location::Hash() const {
  const GURL url = Url();
  if (url.ref().empty()) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(base::StrCat({"#", url.ref()}));
}

std::u16string Location::ToString() const {
  return Href();
}

namespace {

// The URL of the window's document as Blink's Location setters change it: the
// document's own, not the about:blank that the getters give a document of no
// URL.
ResolvedURL DocumentUrl(const Window* window) {
  return ResolvedURL(window ? window->GetDocument().UrlForBinding()
                            : std::u16string());
}

// What a fragment is once a setter has taken its "#", null and empty alike,
// as EqualIgnoringNullity() compares them.
std::u16string FragmentOf(const ResolvedURL& url) {
  std::u16string fragment = url.FragmentIdentifierWithLeadingNumberSign();
  if (!fragment.empty()) {
    fragment.erase(0, 1);
  }
  return fragment;
}

// The string that KURL keeps of `url` resolved against the document's base
// URL, and of one that does not parse what the canonicalizer wrote of it, such
// as "http://[/" for "http://[".
std::u16string KurlString(Document& document, const std::u16string& url) {
  return ResolvedURL(ResolvedURL(base::UTF8ToUTF16(document.BaseUrl().spec())),
                     url)
      .GetString();
}

}  // namespace

void Location::SetLocation(const std::u16string& url,
                           bindings::ExceptionState& exception_state,
                           FrameLoadType type) {
  // A Location whose window's context has gone navigates nothing.
  if (!window_ || !window_->HasContext()) {
    return;
  }
  // Blink's Location::SetLocation(): the URL is completed against the
  // entered window's document, and the incumbent window, whose script set it,
  // starts the navigation, as a parent does its frame's.
  Window* const entered = Window::Entered();
  Document& document = entered && entered->HasDocument()
                           ? entered->GetDocument()
                           : window_->GetDocument();
  const GURL completed = document.CompleteUrl(url);
  // The incumbent window's frame has to be there, and may have to be allowed.
  Window* const incumbent = Window::Incumbent();
  Frame* const frame = window_->GetFrame();
  if (incumbent && incumbent->HasDocument() && frame) {
    if (!incumbent->GetFrame()) {
      return;
    }
    if (!CanNavigate(*incumbent->GetFrame(), *frame, completed)) {
      exception_state.ThrowDOMException(
          "SecurityError",
          base::StrCat({"The current window does not have permission to "
                        "navigate the target frame to '",
                        completed.is_valid()
                            ? completed.spec()
                            : base::UTF16ToUTF8(KurlString(document, url)),
                        "'."}));
      return;
    }
  }
  if (!completed.is_valid()) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        base::StrCat({"'", base::UTF16ToUTF8(KurlString(document, url)),
                      "' is not a valid URL."}));
    return;
  }
  FrameLoadRequest request;
  request.url = completed;
  request.reason = ClientNavigationReason::kFrameNavigation;
  // A navigation is the caller's: an about:blank that it commits takes the
  // caller's origin and URL, and one through the Session names the caller's
  // document as its Initiator.
  if (incumbent && incumbent->HasDocument()) {
    request.origin_window = incumbent;
  }
  Navigate(*window_, request, type);
}

void Location::SetHref(const std::u16string& value,
                       bindings::ExceptionState& exception_state) {
  SetLocation(value, exception_state);
}

void Location::SetProtocol(const std::u16string& value,
                           bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  if (!url.SetProtocol(value)) {
    exception_state.ThrowDOMException(
        "SyntaxError", base::StrCat({"'", base::UTF16ToUTF8(value),
                                     "' is an invalid protocol."}));
    return;
  }
  SetLocation(url.GetString(), exception_state);
}

void Location::SetHost(const std::u16string& value,
                       bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  url.SetHostAndPort(value);
  SetLocation(url.GetString(), exception_state);
}

void Location::SetHostname(const std::u16string& value,
                           bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  url.SetHost(value);
  SetLocation(url.GetString(), exception_state);
}

void Location::SetPort(const std::u16string& value,
                       bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  url.SetPort(value);
  SetLocation(url.GetString(), exception_state);
}

void Location::SetPathname(const std::u16string& value,
                           bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  url.SetPath(value);
  SetLocation(url.GetString(), exception_state);
}

void Location::SetSearch(const std::u16string& value,
                         bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  url.SetQuery(value);
  SetLocation(url.GetString(), exception_state);
}

void Location::SetHash(const std::u16string& value,
                       bindings::ExceptionState& exception_state) {
  ResolvedURL url = DocumentUrl(window_);
  const std::u16string old_fragment = FragmentOf(url);
  url.SetFragmentIdentifier(value.starts_with(u'#') ? value.substr(1) : value);
  // Compared once the URL has canonicalized it: the same fragment navigates
  // nowhere.
  if (old_fragment == FragmentOf(url)) {
    return;
  }
  SetLocation(url.GetString(), exception_state);
}

void Location::Assign(const std::u16string& url,
                      bindings::ExceptionState& exception_state) {
  SetLocation(url, exception_state);
}

void Location::Replace(const std::u16string& url,
                       bindings::ExceptionState& exception_state) {
  SetLocation(url, exception_state, FrameLoadType::kReplaceCurrentItem);
}

// LocalFrame::Reload(): the document's URL again, with the form's POST that
// its entry keeps, validating what the cache holds, with no rate limit, and
// nothing for a javascript: URL, nor for the
// initial about:blank that FrameLoader::Init() commits, whose DocumentLoader
// has no HistoryItem, so that a lazy frame's deferred navigation goes on,
// unless a navigation within it gave it one, which document.open() does not.
// The about:blank that a frame with no URL commits at once reloads.
void Location::Reload() {
  if (!window_ || !window_->HasContext() ||
      !window_->GetDocument().LoaderHasHistoryItem()) {
    return;
  }
  const FrameLoadRequest request = ResourceRequestForReload(*window_);
  if (request.url.SchemeIs("javascript")) {
    return;
  }
  StartNavigation(*window_, request, FrameLoadType::kReload);
}

}  // namespace mitto
