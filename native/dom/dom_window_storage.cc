// Copyright 2015 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2009 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL GOOGLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/dom_window_storage.h"

#include <iterator>
#include <string_view>
#include <utility>

#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/cached_storage_area.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/storage.h"
#include "mitto/dom/storage_backend.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

namespace {

// kStorageControllerTotalCacheLimitInBytes: what the Page's cached areas may
// hold before those that no window holds go.
constexpr size_t kTotalCacheLimitInBytes = 5 * 1024 * 1024;

// How many areas the Page keeps cached before those that no window holds go,
// beside Blink's limit of bytes: half as many as the Session lets a Page
// bind, where Chrome's browser takes any number. An area that goes loads
// again from the Session when a window reaches it, so no script can tell.
constexpr size_t kMaxCachedAreas = kMaxPageStorageAreas / 2;

}  // namespace

Storage* WindowStorage(Window& window,
                       PageStorageKind kind,
                       cppgc::Member<Storage>& slot,
                       bindings::ExceptionState* exception_state) {
  // GetOrCreateLocalStorage(): a window that has lost its frame, as a removed
  // frame's that a script still holds, whose context has gone, has none, not
  // even one it made. The Page program given a script has a window with no
  // frame, whose context remains.
  if (!window.HasContext()) {
    return nullptr;
  }
  // GetOrCreateLocalStorage() and GetOrCreateSessionStorage(): a document of
  // an opaque origin has no storage.
  if (window.GetSecurityOrigin().opaque()) {
    if (exception_state) {
      const Document& document = window.GetDocument();
      exception_state->ThrowDOMException(
          "SecurityError",
          document.IsSandboxed(SandboxFlags::kOrigin)
              ? Storage::kAccessSandboxedMessage
          : GURL(document.UrlForBinding()).SchemeIs(url::kDataScheme)
              ? Storage::kAccessDataMessage
              : Storage::kAccessDeniedMessage);
    }
    return nullptr;
  }
  if (slot) {
    return slot.Get();
  }
  // As for a frame whose storage is disabled: no Session keeps it.
  if (!StorageBackend::Get()) {
    return nullptr;
  }
  // Documents of one origin in two partitions, as a top-level document's and
  // a frame's of the same origin under another site, have an area each, and
  // so do two windows' sessionStorage, as each page has a namespace of its
  // own in Blink.
  const Frame* const frame = window.GetFrame();
  scoped_refptr<CachedStorageArea> area =
      StorageController::Get().GetCachedArea(
          kind, window.StorageKey(),
          kind == PageStorageKind::kSession && frame
              ? frame->SessionStorageNamespace()
              : kOwnWindow,
          window.DocumentId());
  if (area) {
    slot = Storage::Create(window, std::move(area));
  }
  return slot.Get();
}

Storage* Window::LocalStorage(bindings::ExceptionState& exception_state) {
  return WindowStorage(*this, PageStorageKind::kLocal, local_storage_,
                       &exception_state);
}

Storage* Window::SessionStorage(bindings::ExceptionState& exception_state) {
  return WindowStorage(*this, PageStorageKind::kSession, session_storage_,
                       &exception_state);
}

// DOMWindowStorageController::DidAddEventListener(): a window hears of storage
// events once it has its Storage objects, which a listener of them makes. That
// of a frame is laid out for its `resize`.
void Window::ListenersChanged(std::u16string_view type) {
  if (type == u"resize" && IsInFrame() && HasDocument()) {
    GetDocument().EnsureFrameScrolling().ResizeListenersChanged();
  }
  if (HasDocument() && HasEventListeners(type)) {
    GetDocument().AddListenerTypeIfNeeded(type);
  }
  if (type == u"storage" && HasEventListeners(type)) {
    WindowStorage(*this, PageStorageKind::kLocal, local_storage_,
                  /*exception_state=*/nullptr);
    WindowStorage(*this, PageStorageKind::kSession, session_storage_,
                  /*exception_state=*/nullptr);
  }
}

// static
StorageController& StorageController::Get() {
  static base::NoDestructor<StorageController> controller;
  return *controller;
}

StorageController::StorageController() = default;
StorageController::~StorageController() = default;

scoped_refptr<CachedStorageArea> StorageController::GetCachedArea(
    PageStorageKind kind,
    const std::string& storage_key,
    uint64_t session_storage_namespace,
    uint64_t document) {
  DropReleasedAreas();
  ClearAreasIfNeeded();
  const AreaKey key(kind, storage_key, session_storage_namespace);
  const auto found = areas_.find(key);
  if (found != areas_.end()) {
    return found->second;
  }
  // Only the windows of frames that a script holds on to once they have gone
  // can take up the areas that the Session lets a Page bind.
  if (areas_.size() >= kMaxPageStorageAreas) {
    return nullptr;
  }
  return areas_
      .emplace(key, base::MakeRefCounted<CachedStorageArea>(
                        kind, document, *StorageBackend::Get()))
      .first->second;
}

void StorageController::ReleaseSessionStorageNamespace(
    uint64_t session_storage_namespace) {
  released_namespaces_.insert(session_storage_namespace);
  DropReleasedAreas();
}

void StorageController::DropReleasedAreas() {
  if (released_namespaces_.empty()) {
    return;
  }
  std::erase_if(areas_, [this](const auto& entry) {
    const auto& [kind, storage_key, session_storage_namespace] = entry.first;
    return kind == PageStorageKind::kSession &&
           released_namespaces_.contains(session_storage_namespace) &&
           entry.second->HasOneRef();
  });
  std::set<uint64_t> held;
  for (const auto& [key, area] : areas_) {
    const auto& [kind, storage_key, session_storage_namespace] = key;
    if (kind == PageStorageKind::kSession &&
        released_namespaces_.contains(session_storage_namespace)) {
      held.insert(session_storage_namespace);
    }
  }
  released_namespaces_.swap(held);
}

void StorageController::ClearAreasIfNeeded() {
  size_t total = 0;
  for (const auto& [key, area] : areas_) {
    total += area->memory_used();
  }
  if (total < kTotalCacheLimitInBytes && areas_.size() < kMaxCachedAreas) {
    return;
  }
  std::erase_if(areas_,
                [](const auto& entry) { return entry.second->HasOneRef(); });
}

}  // namespace mitto
