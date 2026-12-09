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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/dom/url.h"

#include <string_view>

#include "base/auto_reset.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_url.h"
#include "mitto/dom/blob.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/url_search_params.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"

namespace mitto {

namespace {

// The query of `url`, without its "?".
std::u16string QueryOf(const ResolvedURL& url) {
  std::u16string query = url.QueryWithLeadingQuestionMark();
  if (!query.empty()) {
    query.erase(0, 1);
  }
  return query;
}

}  // namespace

// static
URL* URL::Create(const std::u16string& url,
                 const std::optional<std::u16string>& base,
                 bindings::ExceptionState& exception_state) {
  ResolvedURL base_url;
  if (base) {
    base_url = ResolvedURL(*base);
    if (!base_url.IsValid()) {
      exception_state.ThrowTypeError("Invalid base URL");
      return nullptr;
    }
  }
  const ResolvedURL resolved(base_url, url);
  if (!resolved.IsValid()) {
    exception_state.ThrowTypeError("Invalid URL");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<URL>(resolved);
}

// static
URL* URL::Parse(const std::u16string& url,
                const std::optional<std::u16string>& base) {
  ResolvedURL base_url;
  if (base) {
    base_url = ResolvedURL(*base);
    if (!base_url.IsValid()) {
      return nullptr;
    }
  }
  const ResolvedURL resolved(base_url, url);
  if (!resolved.IsValid()) {
    return nullptr;
  }
  return bindings::MakeGarbageCollected<URL>(resolved);
}

// static
bool URL::CanParse(const std::u16string& url,
                   const std::optional<std::u16string>& base) {
  ResolvedURL base_url;
  if (base) {
    base_url = ResolvedURL(*base);
    if (!base_url.IsValid()) {
      return false;
    }
  }
  return ResolvedURL(base_url, url).IsValid();
}

// static
std::u16string URL::CreateObjectURL(Blob* blob,
                                    bindings::ExceptionState& exception_state) {
  return PublicUrlManager::RegisterUrl(ExecutionContext::Current(),
                                       blob->GetBlobDataHandle());
}

// static
std::u16string URL::CreateObjectURL(MediaSource* source) {
  return PublicUrlManager::RegisterUrl(ExecutionContext::Current(), nullptr);
}

// static
void URL::RevokeObjectURL(const std::u16string& url) {
  ExecutionContext& context = ExecutionContext::Current();
  const GURL parsed(base::UTF16ToUTF8(url));
  // URLFileAPI::revokeObjectURL(): the URL leaves the memory cache too, so a
  // later load of it fetches again, and fails.
  if (context.IsWindow()) {
    static_cast<Window&>(context).GetDocument().Fetcher().RemoveUrlFromCache(
        parsed);
  }
  PublicUrlManager::Revoke(context, parsed);
}

URL::URL(const ResolvedURL& url) : url_(url) {}

URL::~URL() = default;

const bindings::WrapperTypeInfo* URL::GetWrapperTypeInfo() const {
  return &bindings::V8URL::kWrapperTypeInfo;
}

void URL::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(search_params_);
  bindings::ScriptWrappable::Trace(visitor);
}

ResolvedURL URL::Url() const {
  return url_;
}

void URL::SetUrl(const ResolvedURL& url) {
  url_ = url;
}

std::u16string URL::Input() const {
  // A URL object always has a URL.
  NOTREACHED();
}

void URL::SetHref(const std::u16string& value,
                  bindings::ExceptionState& exception_state) {
  const ResolvedURL url(value);
  if (!url.IsValid()) {
    exception_state.ThrowTypeError("Invalid URL");
    return;
  }
  url_ = url;
  Update();
}

void URL::SetSearch(const std::u16string& value) {
  UrlUtils::SetSearch(value);
  // Blink's search parameters take the value given, not the query that the
  // URL keeps, so a tab or a line break that the URL drops stays in them, as
  // Chrome 157 gives it.
  std::u16string_view query(value);
  if (query.starts_with(u'?')) {
    query.remove_prefix(1);
  }
  UpdateSearchParams(query);
}

URLSearchParams* URL::SearchParams() {
  if (!search_params_) {
    search_params_ = URLSearchParams::Create(QueryOf(url_), this);
  }
  return search_params_.Get();
}

void URL::Update() {
  UpdateSearchParams(QueryOf(url_));
}

void URL::UpdateSearchParams(std::u16string_view query) {
  if (!search_params_) {
    return;
  }
  const base::AutoReset<bool> in_update(&is_in_update_, true);
  search_params_->SetInputWithoutUpdate(query);
}

}  // namespace mitto
