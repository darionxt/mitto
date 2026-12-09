// Copyright (C) 2012 Motorola Mobility Inc.
// Copyright (C) 2013 Google Inc. All Rights Reserved.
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

#include "mitto/dom/public_url_manager.h"

#include <stdint.h>

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/threading/platform_thread.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace mitto {

// static
std::u16string PublicUrlManager::RegisterUrl(
    ExecutionContext& context,
    scoped_refptr<BlobDataHandle> blob) {
  if (!context.HasContext()) {
    return std::u16string();
  }
  BlobUrlRegistry& registry = BlobUrlRegistry::Get();
  const uint64_t context_id = context.ContextId();
  if (registry.StartObserving(context_id)) {
    context.AddContextDestroyedCallback(base::BindOnce(
        [](uint64_t id) { BlobUrlRegistry::Get().RevokeAllOf(id); },
        context_id));
  }
  std::optional<RendererProcess> process;
  if (context.IsWindow()) {
    process = static_cast<const Window&>(context).Process();
  }
  return base::UTF8ToUTF16(
      registry.Register(std::move(blob), context.GetSecurityOrigin(),
                        context.StorageKey(), context_id, std::move(process)));
}

namespace {

// SecurityOrigin::Create()'s origin of `url` without the BlobURLNullOriginMap:
// a blob: URL's is that of its inner URL, its path alone parsed as a URL, as
// ExtractInnerURL() takes it, where url::Origin::Create() parses all that
// follows the scheme, so that "blob://http:80/x" would be http://0.0.0.80's;
// opaque for one whose inner URL is itself a blob: or a filesystem: URL.
url::Origin TupleOrOpaqueOriginOf(const GURL& url) {
  if (!url.SchemeIs(url::kBlobScheme)) {
    return url::Origin::Create(url);
  }
  const ResolvedURL inner(base::UTF8ToUTF16(url.path()));
  if (!inner.IsValid()) {
    return url::Origin();
  }
  const GURL inner_url(inner.GetString());
  if (inner_url.SchemeIs(url::kBlobScheme) ||
      inner_url.SchemeIs(url::kFileSystemScheme)) {
    return url::Origin();
  }
  return url::Origin::Create(inner_url);
}

}  // namespace

// static
url::Origin PublicUrlManager::OriginOf(const GURL& url,
                                       const ExecutionContext* current) {
  url::Origin origin = TupleOrOpaqueOriginOf(url);
  if (!origin.opaque() || !url.SchemeIs(url::kBlobScheme)) {
    return origin;
  }
  const std::optional<BlobUrlRegistry::Entry> entry =
      BlobUrlRegistry::Get().ResolveEntry(url.GetWithoutRef());
  if (!entry || entry->thread != base::PlatformThread::CurrentRef()) {
    return origin;
  }
  if (entry->process &&
      !(current && current->IsWindow() &&
        IsInSameProcess(*entry->process,
                        static_cast<const Window*>(current)->Process()))) {
    return origin;
  }
  return entry->origin;
}

// static
void PublicUrlManager::Revoke(ExecutionContext& context, const GURL& url) {
  // A URL that cannot have been registered is left alone.
  if (!context.HasContext() || !url.SchemeIs("blob") || url.has_ref()) {
    return;
  }
  // Nor one of another origin, as the context's thread sees it: a blob:null
  // URL that another thread made is a new opaque origin's there, so a worker
  // of the maker's origin revokes nothing of it, the browser's blob included.
  if (!OriginOf(url, &context).IsSameOriginWith(context.GetSecurityOrigin())) {
    return;
  }
  BlobUrlRegistry::Get().Revoke(url, context.GetSecurityOrigin(),
                                context.StorageKey());
}

// static
std::optional<BlobUrlRegistry::Entry> PublicUrlManager::Resolve(
    const ExecutionContext& context,
    const GURL& url) {
  // A context that has gone resolves nothing, as Blink's stopped
  // PublicURLManager does, so a Request that a removed frame's constructor
  // makes names no blob.
  if (!context.HasContext()) {
    return std::nullopt;
  }
  // The browser lets a top-level blob: document load its own URL from any
  // partition. No URL of another partition outlives the navigation to it
  // here, as a frame's go with the document it is under, where the back/
  // forward cache keeps them in Chrome, so nothing here needs that.
  return BlobUrlRegistry::Get().ResolveEntryInPartition(
      url, context.GetSecurityOrigin(), context.StorageKey());
}

}  // namespace mitto
