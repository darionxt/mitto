// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/loader/render_blocking_element_link_map.cc
// Upstream: third_party/blink/renderer/platform/weborigin/kurl.cc

#include "mitto/dom/render_blocking_element_link_map.h"

#include <stddef.h>

#include <string>
#include <utility>
#include <vector>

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
  entries_.Trace(visitor);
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

std::vector<HTMLLinkElement*> RenderBlockingElementLinkMap::Links() const {
  std::vector<HTMLLinkElement*> links;
  for (size_t i = 0; i < entries_.size(); ++i) {
    links.insert(links.end(), entries_[i]->links().begin(),
                 entries_[i]->links().end());
  }
  return links;
}

void RenderBlockingElementLinkMap::Clear() {
  entries_.clear();
  index_.clear();
}

}  // namespace mitto
