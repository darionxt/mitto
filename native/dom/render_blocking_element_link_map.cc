// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2007, 2008, 2011, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2012 Research In Motion Limited. All rights reserved.
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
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
// Upstream: third_party/blink/renderer/core/loader/render_blocking_element_link_map.cc
// Upstream: third_party/blink/renderer/platform/weborigin/kurl.cc

#include "mitto/dom/render_blocking_element_link_map.h"

#include <stddef.h>

#include <string>
#include <utility>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_link_element.h"
#include "url/url_util.h"
#include "v8/include/cppgc/liveness-broker.h"

namespace mitto {

namespace {

// KURL's EncodeWithUrlEscapeSequences(): `text` in UTF-8, with the escapes
// of a URI component, but for the slash, which it keeps.
std::u16string EncodeWithUrlEscapeSequences(const std::u16string& text) {
  const std::string utf8 = base::UTF16ToUTF8(text);
  std::string escaped(url::UriComponentEncoder(utf8).view());
  base::ReplaceSubstringsAfterOffset(&escaped, 0, "%2F", "/");
  return base::UTF8ToUTF16(escaped);
}

}  // namespace

RenderBlockingElementLinkMap::Entry::Entry(std::u16string id)
    : id_(std::move(id)) {}

RenderBlockingElementLinkMap::Entry::~Entry() = default;

void RenderBlockingElementLinkMap::Entry::Trace(cppgc::Visitor* visitor) const {
  visitor->RegisterWeakCallbackMethod<Entry, &Entry::ProcessLinks>(this);
}

void RenderBlockingElementLinkMap::Entry::ProcessLinks(
    const cppgc::LivenessBroker& broker) {
  absl::erase_if(links_, [&broker](HTMLLinkElement* link) {
    return !broker.IsHeapObjectAlive(link);
  });
}

RenderBlockingElementLinkMap::RenderBlockingElementLinkMap() = default;

RenderBlockingElementLinkMap::~RenderBlockingElementLinkMap() = default;

void RenderBlockingElementLinkMap::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(entries_);
}

RenderBlockingElementLinkMap::Entry* RenderBlockingElementLinkMap::Find(
    const std::u16string& id) const {
  const auto found = index_.find(id);
  return found == index_.end() ? nullptr : entries_[found->second];
}

void RenderBlockingElementLinkMap::EraseId(const std::u16string& id) {
  const auto found = index_.find(id);
  if (found == index_.end()) {
    return;
  }
  const size_t index = found->second;
  const size_t last = entries_.size() - 1;
  if (index != last) {
    Entry* const moved = entries_[last];
    entries_.set(index, moved);
    index_[moved->id()] = index;
  }
  entries_.pop_back();
  index_.erase(found);
}

void RenderBlockingElementLinkMap::AddLinkWithTargetElement(
    const std::u16string& id,
    HTMLLinkElement& link) {
  // We don't add empty ids.
  if (id.empty()) {
    return;
  }
  Entry* entry = Find(id);
  if (!entry) {
    entry = bindings::MakeGarbageCollected<Entry>(id);
    index_.emplace(id, entries_.size());
    entries_.push_back(entry);
  }
  entry->links().insert(&link);
}

bool RenderBlockingElementLinkMap::RemoveTargetElement(
    const std::u16string& id) {
  // RemoveTargetElementFromElementLinkMap(): nothing for an empty ID, or
  // when no link waits.
  if (id.empty() || entries_.empty()) {
    return false;
  }
  EraseId(id);
  EraseId(EncodeWithUrlEscapeSequences(id));
  return entries_.empty();
}

bool RenderBlockingElementLinkMap::RemoveLinkWithTargetElement(
    const std::u16string& id,
    const HTMLLinkElement& link) {
  // We don't add empty ids.
  if (id.empty()) {
    return false;
  }
  Entry* const entry = Find(id);
  if (!entry) {
    return false;
  }
  entry->links().erase(&link);
  if (entry->links().empty()) {
    EraseId(id);
  }
  return entries_.empty();
}

HeapValueVector<cppgc::Member<HTMLLinkElement>>
RenderBlockingElementLinkMap::Links() const {
  // Makes room first, as the collector, which that can run, takes dead links
  // out of the sets.
  size_t count = 0;
  for (size_t i = 0; i < entries_.size(); ++i) {
    count += entries_[i]->links().size();
  }
  HeapValueVector<cppgc::Member<HTMLLinkElement>> links;
  links.reserve(count);
  for (size_t i = 0; i < entries_.size(); ++i) {
    for (HTMLLinkElement* const link : entries_[i]->links()) {
      links.push_back(link);
    }
  }
  return links;
}

void RenderBlockingElementLinkMap::Clear() {
  entries_.clear();
  index_.clear();
}

}  // namespace mitto
