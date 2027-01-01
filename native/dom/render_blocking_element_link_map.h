// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The elements that links of rel=expect wait for, as Blink's
// RenderBlockingElementLinkMap keeps them: for each ID that such a link's URL
// names, the links that wait for an element of it to be parsed. Blink keeps
// them for each blocking level, of which Chrome 157 has one, render, so this
// keeps that one alone. The order of the IDs is the map's own, as that of
// Blink's is its hash table's.
//
// Upstream: third_party/blink/renderer/core/loader/render_blocking_element_link_map.h
// Upstream: third_party/blink/renderer/core/loader/render_blocking_element_link_map.cc

#ifndef MITTO_DOM_RENDER_BLOCKING_ELEMENT_LINK_MAP_H_
#define MITTO_DOM_RENDER_BLOCKING_ELEMENT_LINK_MAP_H_

#include <stddef.h>

#include <map>
#include <string>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace cppgc {
class LivenessBroker;
}  // namespace cppgc

namespace mitto {

class HTMLLinkElement;

// It lives in an object on the heap, which traces it, as a HeapVector does.
class RenderBlockingElementLinkMap final {
  CPPGC_DISALLOW_NEW();

 public:
  RenderBlockingElementLinkMap();
  RenderBlockingElementLinkMap(const RenderBlockingElementLinkMap&) = delete;
  RenderBlockingElementLinkMap& operator=(const RenderBlockingElementLinkMap&) =
      delete;
  ~RenderBlockingElementLinkMap();

  void Trace(cppgc::Visitor* visitor) const;

  // AddLinkWithTargetElement(): `link` waits for an element of `id`, unless
  // `id` is empty.
  void AddLinkWithTargetElement(const std::u16string& id,
                                HTMLLinkElement& link);
  // RemoveTargetElement(): an element of `id` has been parsed, so the links
  // that wait for it, or for `id` with the escapes that a URL's fragment
  // has, wait no more. Whether that leaves none waiting, which Blink tells
  // its callback of.
  bool RemoveTargetElement(const std::u16string& id);
  // RemoveLinkWithTargetElement(): `link` waits for `id` no more, and `id`
  // goes once no link waits for it. Whether that leaves none waiting.
  bool RemoveLinkWithTargetElement(const std::u16string& id,
                                   const HTMLLinkElement& link);
  // ForEach()'s links.
  HeapValueVector<cppgc::Member<HTMLLinkElement>> Links() const;
  // Clear(): no link waits any more.
  void Clear();
  // HasElement(): whether a link waits.
  bool HasElement() const { return !entries_.empty(); }

 private:
  // An ID, with the links that wait for it, as Blink's set of weak members:
  // the collector takes a link that only this holds.
  class Entry final : public cppgc::GarbageCollected<Entry> {
   public:
    explicit Entry(std::u16string id);
    Entry(const Entry&) = delete;
    Entry& operator=(const Entry&) = delete;
    ~Entry();

    void Trace(cppgc::Visitor* visitor) const;

    const std::u16string& id() const { return id_; }
    absl::flat_hash_set<HTMLLinkElement*>& links() { return links_; }
    const absl::flat_hash_set<HTMLLinkElement*>& links() const {
      return links_;
    }

   private:
    // The collector's weak callback: drops the links that it found dead.
    void ProcessLinks(const cppgc::LivenessBroker& broker);

    const std::u16string id_;
    // Untraced, so held weakly, in the set's order, as Blink's are in its
    // hash set's.
    absl::flat_hash_set<HTMLLinkElement*> links_;
  };

  Entry* Find(const std::u16string& id) const;
  // Takes the entry of `id` out, if there is one, and puts the last entry in
  // its place.
  void EraseId(const std::u16string& id);

  // The entries, and where each is by its ID.
  HeapVector<Entry> entries_;
  std::map<std::u16string, size_t> index_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RENDER_BLOCKING_ELEMENT_LINK_MAP_H_
