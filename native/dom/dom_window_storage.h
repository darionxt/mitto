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
//
// What gives a window its localStorage and sessionStorage: Blink's
// DOMWindowStorage, with its checks of who may have storage, and the Page's
// cached areas, which Blink's StorageController and StorageNamespace keep.
// A Page is a renderer process with its windows, so one controller keeps the
// areas of both kinds, by kind and storage key, and sessionStorage's by the
// window's namespace too.
//
// Upstream: third_party/blink/renderer/modules/storage/dom_window_storage.cc
// Upstream: third_party/blink/renderer/modules/storage/storage_controller.cc
// Upstream: third_party/blink/renderer/modules/storage/storage_namespace.cc

#ifndef MITTO_DOM_DOM_WINDOW_STORAGE_H_
#define MITTO_DOM_DOM_WINDOW_STORAGE_H_

#include <stdint.h>

#include <map>
#include <set>
#include <string>
#include <tuple>

#include "base/memory/scoped_refptr.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CachedStorageArea;
class Storage;
class Window;

// The window's Storage of `kind`, which `slot` keeps once made. Throws a
// SecurityError for a document of an opaque origin, unless `exception_state`
// is null, and gives null for a window whose context has gone with its frame,
// or for a Page with no Session to keep its storage or no room for another
// area, as Blink does for disabled storage.
Storage* WindowStorage(Window& window,
                       PageStorageKind kind,
                       cppgc::Member<Storage>& slot,
                       bindings::ExceptionState* exception_state);

class StorageController {
 public:
  // The Page's.
  static StorageController& Get();

  StorageController();
  StorageController(const StorageController&) = delete;
  StorageController& operator=(const StorageController&) = delete;
  ~StorageController();

  // The cached area of `kind` for `storage_key`, of sessionStorage's
  // `session_storage_namespace` (Frame::SessionStorageNamespace()), made the
  // first time for the window of the document numbered `document`, or null
  // once the Page has bound as many as the Session lets it.
  scoped_refptr<CachedStorageArea> GetCachedArea(
      PageStorageKind kind,
      const std::string& storage_key,
      uint64_t session_storage_namespace,
      uint64_t document);

  // Lets the cached areas of sessionStorage's `session_storage_namespace` go,
  // as Blink's StorageNamespace goes with its page, once the window that it
  // is of has closed: each goes once no Storage holds it, so that the areas
  // that the Page has bound stay as many as the cache counts.
  void ReleaseSessionStorageNamespace(uint64_t session_storage_namespace);

 private:
  // ClearAreasIfNeeded(): past the limit of the cache, in bytes or in areas,
  // the areas that no window holds go, and are bound again when one asks.
  void ClearAreasIfNeeded();
  // The areas of a released namespace that no Storage holds go.
  void DropReleasedAreas();

  using AreaKey = std::tuple<PageStorageKind, std::string, uint64_t>;
  std::map<AreaKey, scoped_refptr<CachedStorageArea>> areas_;
  // The sessionStorage namespaces of windows that have closed, while the
  // cache holds an area of them.
  std::set<uint64_t> released_namespaces_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_WINDOW_STORAGE_H_
