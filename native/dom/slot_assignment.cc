// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/dom/slot_assignment.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/tree_ordered_map.cc

#include "mitto/dom/slot_assignment.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <set>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

SlotNameMap::SlotNameMap() = default;

SlotNameMap::~SlotNameMap() = default;

void SlotNameMap::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(entries_);
}

SlotNameMap::Entry::Entry(const std::u16string& name, HTMLSlotElement* slot)
    : name(name), slot(slot) {}

SlotNameMap::Entry::~Entry() = default;

void SlotNameMap::Entry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(slot);
}

SlotNameMap::Entry* SlotNameMap::EntryOf(const std::u16string& name) const {
  for (size_t i = 0; i < entries_.size(); ++i) {
    Entry* const entry = entries_[i];
    if (entry->name == name) {
      return entry;
    }
  }
  return nullptr;
}

HTMLSlotElement* SlotNameMap::CachedFirst(const std::u16string& name) const {
  Entry* const entry = EntryOf(name);
  return entry ? entry->slot.Get() : nullptr;
}

void SlotNameMap::Add(const std::u16string& name, HTMLSlotElement& slot) {
  // A new name caches the slot; another for a name forgets the cached one.
  if (Entry* const entry = EntryOf(name)) {
    entry->slot = nullptr;
    ++entry->count;
    return;
  }
  entries_.push_back(bindings::MakeGarbageCollected<Entry>(name, &slot));
}

void SlotNameMap::Remove(const std::u16string& name,
                         const HTMLSlotElement& slot) {
  Entry* const entry = EntryOf(name);
  if (!entry) {
    return;
  }
  if (entry->count == 1) {
    entries_.EraseIf([entry](const Entry* other) { return other == entry; });
    return;
  }
  if (entry->slot.Get() == &slot) {
    entry->slot = nullptr;
  }
  --entry->count;
}

HTMLSlotElement* SlotNameMap::Find(const std::u16string& name,
                                   const ShadowRoot& shadow_root) {
  Entry* const entry = EntryOf(name);
  if (!entry) {
    return nullptr;
  }
  if (entry->slot) {
    return entry->slot.Get();
  }
  for (const Node* node = shadow_root.NextInTree(&shadow_root); node;
       node = node->NextInTree(&shadow_root)) {
    if (node->IsElementNode() &&
        static_cast<const Element&>(*node).HasHTMLTagName(u"slot")) {
      auto* const slot = static_cast<HTMLSlotElement*>(const_cast<Node*>(node));
      if (slot->GetName() == name) {
        entry->slot = slot;
        return slot;
      }
    }
  }
  // A name whose slots have all left the tree, which Blink forgets then.
  entries_.EraseIf([entry](const Entry* other) { return other == entry; });
  return nullptr;
}

FirstSlotCache::FirstSlotCache() = default;

FirstSlotCache::~FirstSlotCache() = default;

void FirstSlotCache::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(slots_);
}

HTMLSlotElement* FirstSlotCache::Find(const std::u16string& name,
                                      const ShadowRoot& shadow_root) {
  if (!built_) {
    built_ = true;
    for (const Node* node = shadow_root.NextInTree(&shadow_root); node;
         node = node->NextInTree(&shadow_root)) {
      if (node->IsElementNode() &&
          static_cast<const Element&>(*node).HasHTMLTagName(u"slot")) {
        auto* const slot =
            static_cast<HTMLSlotElement*>(const_cast<Node*>(node));
        // The first of each name in tree order stays.
        if (indices_.emplace(slot->GetName(), slots_.size()).second) {
          slots_.push_back(slot);
        }
      }
    }
  }
  const auto found = indices_.find(name);
  return found == indices_.end() ? nullptr : slots_[found->second];
}

void FirstSlotCache::Clear() {
  indices_.clear();
  slots_.clear();
  built_ = false;
}

namespace slot_assignment {

namespace {

bool IsSlot(const Node& node) {
  return node.IsElementNode() &&
         static_cast<const Element&>(node).HasHTMLTagName(u"slot");
}

// Blink's NormalizeSlotName(): null is "".
std::u16string NormalizeSlotName(const std::u16string* name) {
  return name ? *name : std::u16string();
}

// A slottable's name.
std::u16string SlotNameOf(const Node& slottable) {
  if (!slottable.IsElementNode()) {
    return std::u16string();
  }
  return NormalizeSlotName(
      static_cast<const Element&>(slottable).FindAttribute(u"slot"));
}

ShadowRoot* ShadowRootOf(const Node& node) {
  return node.IsElementNode()
             ? static_cast<const Element&>(node).GetShadowRoot()
             : nullptr;
}

// The slots of the tree under `root`, `root` too, in tree order.
std::vector<cppgc::Persistent<HTMLSlotElement>> SlotsIn(const Node& root) {
  std::vector<cppgc::Persistent<HTMLSlotElement>> slots;
  for (const Node* node = &root; node; node = node->NextInTree(&root)) {
    if (IsSlot(*node)) {
      slots.emplace_back(
          static_cast<HTMLSlotElement*>(const_cast<Node*>(node)));
    }
  }
  return slots;
}

// The first slot of `shadow_root`'s tree in tree order named `name`, past
// those that `skip` is true for, with `renamed` read as named `renamed_name`:
// what Blink's map of slots by name gives at each step.
template <typename Skip>
HTMLSlotElement* FirstSlotNamed(const ShadowRoot& shadow_root,
                                const std::u16string& name,
                                Skip skip,
                                const HTMLSlotElement* renamed = nullptr,
                                const std::u16string& renamed_name = u"") {
  for (const Node* node = &shadow_root; node;
       node = node->NextInTree(&shadow_root)) {
    if (!IsSlot(*node)) {
      continue;
    }
    auto* const slot = static_cast<HTMLSlotElement*>(const_cast<Node*>(node));
    if (skip(slot)) {
      continue;
    }
    if ((slot == renamed ? renamed_name : slot->GetName()) == name) {
      return slot;
    }
  }
  return nullptr;
}

HTMLSlotElement* FirstSlotNamed(const ShadowRoot& shadow_root,
                                const std::u16string& name) {
  return const_cast<ShadowRoot&>(shadow_root)
      .EnsureFirstSlotCache()
      .Find(name, shadow_root);
}

// The same, by a walk that stops at it, for the removing steps, which clear
// the index anyway: a bulk removal looks the first slot up once a slot.
HTMLSlotElement* WalkToFirstSlotNamed(const ShadowRoot& shadow_root,
                                      const std::u16string& name) {
  return FirstSlotNamed(shadow_root, name,
                        [](const HTMLSlotElement*) { return false; });
}

// Whether `feature` is on, or `fallback`, its setting for stable, on an
// isolate without the bindings' data, such as the tree builder's tests make.
bool IsFeatureEnabled(bindings::RuntimeFeature feature, bool fallback) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return features ? features->IsEnabled(feature) : fallback;
}

bool IsManual(const ShadowRoot& shadow_root) {
  return shadow_root.GetSlotAssignmentMode() == SlotAssignmentMode::kManual;
}

// `child`, a child of `slot`'s host or null, or the nearest of its siblings
// past it or before it that `slot` of a user agent's shadow tree takes.
Node* SkipToUserAgentSlottable(Node* child, const HTMLSlotElement& slot) {
  while (child && FindSlot(*child) != &slot) {
    child = child->NextSibling();
  }
  return child;
}
Node* SkipBackToUserAgentSlottable(Node* child, const HTMLSlotElement& slot) {
  while (child && FindSlot(*child) != &slot) {
    child = child->PreviousSibling();
  }
  return child;
}

// Blink's FindSlotByName() of a root of manual slot assignment, whose map
// holds only the names that renaming put in it.
HTMLSlotElement* FindManualSlotByName(ShadowRoot& shadow_root,
                                      const std::u16string& name) {
  SlotNameMap* const map = shadow_root.GetSlotNameMap();
  return map ? map->Find(name, shadow_root) : nullptr;
}

// Blink's FindHostChildBySlotName().
bool HostHasSlottableNamed(const ShadowRoot& shadow_root,
                           const std::u16string& name) {
  for (Node* child = shadow_root.Host()->FirstChild(); child;
       child = child->NextSibling()) {
    if (IsSlottable(*child) && SlotNameOf(*child) == name) {
      return true;
    }
  }
  return false;
}

// `node`, a child of a host, or the nearest of its siblings past it or before
// it that a slot of this name takes in named slot assignment. Null if none is,
// or if `node` is null.
Node* SkipToSlottableNamed(Node* node, const std::u16string& name) {
  while (node && !(IsSlottable(*node) && SlotNameOf(*node) == name)) {
    node = node->NextSibling();
  }
  return node;
}
Node* SkipBackToSlottableNamed(Node* node, const std::u16string& name) {
  while (node && !(IsSlottable(*node) && SlotNameOf(*node) == name)) {
    node = node->PreviousSibling();
  }
  return node;
}

// Blink's Node::CheckSlotChange(), with `node` a child of its parent.
void CheckSlotChange(Node& node) {
  if (!IsSlottable(node)) {
    return;
  }
  Node* const parent = node.ParentNode();
  if (const ShadowRoot* const shadow_root = ShadowRootOf(*parent)) {
    // No one hears a slot of the user agent's.
    if (shadow_root->IsUserAgent()) {
      return;
    }
    if (HTMLSlotElement* const slot = FindSlot(node)) {
      slot->EnqueueSlotChangeEvent();
    }
    return;
  }
  if (IsSlot(*parent) && node.IsInShadowTree()) {
    auto& slot = static_cast<HTMLSlotElement&>(*parent);
    if (slot.SupportsAssignment() && !HasAssignedNodes(slot)) {
      slot.EnqueueSlotChangeEvent();
    }
  }
}

// Blink's SlotAssignment::DidAddSlot() for each slot that came with `child`
// into a shadow tree, in tree order, as each is told of its insertion: a slot
// that takes the place of the first of its name signals, with the slot it
// replaces, if the host has a slottable of that name. A slot after it among
// them is not in Blink's map yet.
void DidAddSlots(Node& child) {
  ShadowRoot* const shadow_root = child.ContainingShadowRoot();
  if (!shadow_root || shadow_root->IsUserAgent() || IsManual(*shadow_root)) {
    return;
  }
  const std::vector<cppgc::Persistent<HTMLSlotElement>> added = SlotsIn(child);
  CPPGC_PLUGIN_IGNORE("|added| holds them.")
  std::set<const HTMLSlotElement*> not_added_yet;
  for (const cppgc::Persistent<HTMLSlotElement>& slot : added) {
    not_added_yet.insert(slot.Get());
  }
  const auto skip = [&not_added_yet](const HTMLSlotElement* other) {
    return not_added_yet.contains(other);
  };
  for (const cppgc::Persistent<HTMLSlotElement>& added_slot : added) {
    HTMLSlotElement& slot = *added_slot;
    not_added_yet.erase(&slot);
    // Nothing signals for a name that the host has no slottable of, which
    // spares the walk for it.
    const std::u16string name = slot.GetName();
    if (!HostHasSlottableNamed(*shadow_root, name) ||
        FirstSlotNamed(*shadow_root, name, skip) != &slot) {
      continue;
    }
    slot.EnqueueSlotChangeEvent();
    if (HTMLSlotElement* const old_first = FirstSlotNamed(
            *shadow_root, name, [&skip, &slot](const HTMLSlotElement* other) {
              return other == &slot || skip(other);
            })) {
      old_first->EnqueueSlotChangeEvent();
    }
  }
}

}  // namespace

bool IsSlottable(const Node& node) {
  return node.IsElementNode() || node.IsTextNode();
}

HTMLSlotElement* FindSlot(const Node& node) {
  const Node* const parent = node.ParentNode();
  ShadowRoot* const shadow_root = parent ? ShadowRootOf(*parent) : nullptr;
  if (!shadow_root || !IsSlottable(node)) {
    return nullptr;
  }
  if (shadow_root->IsUserAgent()) {
    return shadow_root->Host()->UserAgentSlotFor(node);
  }
  if (shadow_root->GetSlotAssignmentMode() == SlotAssignmentMode::kManual) {
    HTMLSlotElement* const slot = node.ManuallyAssignedSlot();
    return slot && slot->ContainingShadowRoot() == shadow_root ? slot : nullptr;
  }
  return FirstSlotNamed(*shadow_root, SlotNameOf(node));
}

HTMLSlotElement* AssignedSlotForBinding(const Node& node) {
  const Node* const parent = node.ParentNode();
  const ShadowRoot* const shadow_root =
      parent ? ShadowRootOf(*parent) : nullptr;
  return shadow_root && shadow_root->IsOpen() ? FindSlot(node) : nullptr;
}

std::vector<Node*> FindSlottables(const HTMLSlotElement& slot) {
  CPPGC_PLUGIN_IGNORE("The host holds its children.")
  std::vector<Node*> slottables;
  ShadowRoot* const shadow_root = slot.ContainingShadowRoot();
  if (!shadow_root) {
    return slottables;
  }
  Element* const host = shadow_root->Host();
  if (shadow_root->IsUserAgent()) {
    for (Node* child = SkipToUserAgentSlottable(host->FirstChild(), slot);
         child; child = SkipToUserAgentSlottable(child->NextSibling(), slot)) {
      slottables.push_back(child);
    }
    return slottables;
  }
  if (shadow_root->GetSlotAssignmentMode() == SlotAssignmentMode::kManual) {
    const WeakHeapVector<Node>& nodes = slot.ManuallyAssignedNodes();
    for (size_t i = 0; i < nodes.size(); ++i) {
      Node* const node = nodes[i];
      if (node && node->ParentNode() == host) {
        slottables.push_back(node);
      }
    }
    return slottables;
  }
  const std::u16string name = slot.GetName();
  if (FirstSlotNamed(*shadow_root, name) != &slot) {
    return slottables;
  }
  for (Node* child = host->FirstChild(); child; child = child->NextSibling()) {
    if (IsSlottable(*child) && SlotNameOf(*child) == name) {
      slottables.push_back(child);
    }
  }
  return slottables;
}

Node* FirstSlottable(const HTMLSlotElement& slot) {
  ShadowRoot* const shadow_root = slot.ContainingShadowRoot();
  if (!shadow_root) {
    return nullptr;
  }
  if (shadow_root->IsUserAgent()) {
    return SkipToUserAgentSlottable(shadow_root->Host()->FirstChild(), slot);
  }
  if (IsManual(*shadow_root)) {
    CPPGC_PLUGIN_IGNORE("The host holds its children.")
    const std::vector<Node*> slottables = FindSlottables(slot);
    return slottables.empty() ? nullptr : slottables.front();
  }
  const std::u16string name = slot.GetName();
  return FirstSlotNamed(*shadow_root, name) == &slot
             ? SkipToSlottableNamed(shadow_root->Host()->FirstChild(), name)
             : nullptr;
}

Node* LastSlottable(const HTMLSlotElement& slot) {
  ShadowRoot* const shadow_root = slot.ContainingShadowRoot();
  if (!shadow_root) {
    return nullptr;
  }
  if (shadow_root->IsUserAgent()) {
    return SkipBackToUserAgentSlottable(shadow_root->Host()->LastChild(), slot);
  }
  if (IsManual(*shadow_root)) {
    CPPGC_PLUGIN_IGNORE("The host holds its children.")
    const std::vector<Node*> slottables = FindSlottables(slot);
    return slottables.empty() ? nullptr : slottables.back();
  }
  const std::u16string name = slot.GetName();
  return FirstSlotNamed(*shadow_root, name) == &slot
             ? SkipBackToSlottableNamed(shadow_root->Host()->LastChild(), name)
             : nullptr;
}

Node* NextSlottable(const Node& node) {
  const HTMLSlotElement* const slot = FindSlot(node);
  if (!slot) {
    return nullptr;
  }
  if (slot->ContainingShadowRoot()->IsUserAgent()) {
    return SkipToUserAgentSlottable(node.NextSibling(), *slot);
  }
  if (IsManual(*slot->ContainingShadowRoot())) {
    CPPGC_PLUGIN_IGNORE("The host holds its children.")
    const std::vector<Node*> slottables = FindSlottables(*slot);
    auto next = std::ranges::find(slottables, &node);
    return next == slottables.end() || ++next == slottables.end() ? nullptr
                                                                  : *next;
  }
  return SkipToSlottableNamed(node.NextSibling(), SlotNameOf(node));
}

Node* PreviousSlottable(const Node& node) {
  const HTMLSlotElement* const slot = FindSlot(node);
  if (!slot) {
    return nullptr;
  }
  if (slot->ContainingShadowRoot()->IsUserAgent()) {
    return SkipBackToUserAgentSlottable(node.PreviousSibling(), *slot);
  }
  if (IsManual(*slot->ContainingShadowRoot())) {
    CPPGC_PLUGIN_IGNORE("The host holds its children.")
    const std::vector<Node*> slottables = FindSlottables(*slot);
    const auto it = std::ranges::find(slottables, &node);
    return it == slottables.end() || it == slottables.begin() ? nullptr
                                                              : *std::prev(it);
  }
  return SkipBackToSlottableNamed(node.PreviousSibling(), SlotNameOf(node));
}

bool HasAssignedNodes(const HTMLSlotElement& slot) {
  ShadowRoot* const shadow_root = slot.ContainingShadowRoot();
  if (!shadow_root) {
    return false;
  }
  if (shadow_root->IsUserAgent()) {
    return FirstSlottable(slot);
  }
  const std::u16string name = slot.GetName();
  if (!HostHasSlottableNamed(*shadow_root, name)) {
    return false;
  }
  return (IsManual(*shadow_root) ? FindManualSlotByName(*shadow_root, name)
                                 : FirstSlotNamed(*shadow_root, name)) == &slot;
}

void DidInsertChild(Node& child, bool from_parser) {
  // Blink's parser checks the child before it tells the nodes of their
  // insertion, and its DOM tells them first, with
  // SendSlotChangeSignalAfterNodeInserted, on for stable.
  if (from_parser ||
      !IsFeatureEnabled(
          bindings::RuntimeFeature::kSendSlotChangeSignalAfterNodeInserted,
          /*fallback=*/true)) {
    CheckSlotChange(child);
    DidAddSlots(child);
    return;
  }
  DidAddSlots(child);
  CheckSlotChange(child);
}

SlotRemoval::SlotRemoval(Node& child, bool check_child) {
  const cppgc::Persistent<Node> held(&child);
  if (check_child) {
    CheckSlotChange(child);
  }
  shadow_root_ = child.ContainingShadowRoot();
  if (!shadow_root_ || shadow_root_->IsUserAgent()) {
    shadow_root_ = nullptr;
    return;
  }
  const bool manual = IsManual(*shadow_root_);
  std::set<std::u16string> seen;
  for (const cppgc::Persistent<HTMLSlotElement>& slot : SlotsIn(child)) {
    // A later slot of a name among them cannot be the first of that name,
    // and Blink's map never makes it so: the first of the name in the tree
    // that they leave replaces the first among them. Whether it was matters
    // only for a name that the host has a slottable of, which no script
    // changes before DidRemove(), so each name is looked up once at most.
    const std::u16string name = slot->GetName();
    const bool first_of_name_here = seen.insert(name).second;
    slots_.push_back(
        {slot, name,
         !manual && first_of_name_here &&
             HostHasSlottableNamed(*shadow_root_, name) &&
             WalkToFirstSlotNamed(*shadow_root_, name) == slot.Get()});
  }
  // Its first slots change once the child leaves, before any listener that
  // the leaving runs, such as a frame's pagehide, may look them up.
  if (!slots_.empty()) {
    shadow_root_->ClearFirstSlotCache();
  }
}

SlotRemoval::~SlotRemoval() = default;

void SlotRemoval::DidRemove() {
  if (!shadow_root_) {
    return;
  }
  const bool manual =
      shadow_root_->GetSlotAssignmentMode() == SlotAssignmentMode::kManual;
  for (const RemovedSlot& removed : slots_) {
    HTMLSlotElement& slot = *removed.slot;
    if (manual) {
      if (slot.HasManuallyAssignedNodes()) {
        slot.EnqueueSlotChangeEvent();
      }
      continue;
    }
    const std::u16string& name = removed.name;
    if (removed.was_first) {
      slot.EnqueueSlotChangeEvent();
      if (HTMLSlotElement* const new_first =
              WalkToFirstSlotNamed(*shadow_root_, name)) {
        new_first->EnqueueSlotChangeEvent();
      }
    }
  }
}

void WillRemoveChildren(Node& parent) {
  for (Node* child = parent.FirstChild(); child; child = child->NextSibling()) {
    CheckSlotChange(*child);
  }
}

void SlotAttributeChanged(Element& element,
                          const std::u16string* old_value,
                          const std::u16string* new_value) {
  if (old_value == new_value ||
      (old_value && new_value && *old_value == *new_value)) {
    return;
  }
  Node* const parent = element.ParentNode();
  ShadowRoot* const shadow_root = parent ? ShadowRootOf(*parent) : nullptr;
  if (!shadow_root || shadow_root->IsUserAgent()) {
    return;
  }
  element.GetDocument().IncFlatTreeVersion();
  style_invalidation::DidChangeDocument(element.GetDocument());
  // Blink's DidChangeHostChildSlotName(): the slots of the old name and the
  // new, by its map.
  for (const std::u16string& name :
       {NormalizeSlotName(old_value), NormalizeSlotName(new_value)}) {
    if (HTMLSlotElement* const slot =
            IsManual(*shadow_root) ? FindManualSlotByName(*shadow_root, name)
                                   : FirstSlotNamed(*shadow_root, name)) {
      slot->EnqueueSlotChangeEvent();
    }
  }
}

void SlotNameChanged(HTMLSlotElement& slot,
                     const std::u16string* old_value,
                     const std::u16string* new_value) {
  if (old_value == new_value ||
      (old_value && new_value && *old_value == *new_value)) {
    return;
  }
  ShadowRoot* const shadow_root = slot.ContainingShadowRoot();
  if (!shadow_root) {
    return;
  }
  slot.GetDocument().IncFlatTreeVersion();
  style_invalidation::DidChangeDocument(slot.GetDocument());
  shadow_root->ClearFirstSlotCache();
  // Blink's DidRenameSlot(): a removal from the old name, then an addition
  // to the new one, which may be the same once null is "".
  const std::u16string old_name = NormalizeSlotName(old_value);
  const std::u16string new_name = NormalizeSlotName(new_value);
  if (IsManual(*shadow_root)) {
    // As in Blink, renaming is what puts a manual root's slots in its map.
    SlotNameMap& map = shadow_root->EnsureSlotNameMap();
    if (HTMLSlotElement* const old_first = map.CachedFirst(old_name)) {
      map.Remove(old_name, slot);
      HTMLSlotElement* const new_first = map.Find(old_name, *shadow_root);
      if (old_first == &slot && HostHasSlottableNamed(*shadow_root, old_name)) {
        slot.EnqueueSlotChangeEvent();
        if (new_first) {
          new_first->EnqueueSlotChangeEvent();
        }
      }
    }
    HTMLSlotElement* const old_first = map.CachedFirst(new_name);
    map.Add(new_name, slot);
    if (map.Find(new_name, *shadow_root) == &slot &&
        HostHasSlottableNamed(*shadow_root, new_name)) {
      slot.EnqueueSlotChangeEvent();
      if (old_first) {
        old_first->EnqueueSlotChangeEvent();
      }
    }
    return;
  }
  const auto none = [](const HTMLSlotElement*) { return false; };
  if (FirstSlotNamed(*shadow_root, old_name, none, &slot, old_name) == &slot &&
      HostHasSlottableNamed(*shadow_root, old_name)) {
    slot.EnqueueSlotChangeEvent();
    if (HTMLSlotElement* const new_first =
            FirstSlotNamed(*shadow_root, old_name)) {
      new_first->EnqueueSlotChangeEvent();
    }
  }
  HTMLSlotElement* const old_first =
      new_name == old_name
          ? &slot
          : FirstSlotNamed(*shadow_root, new_name,
                           [&slot](const HTMLSlotElement* other) {
                             return other == &slot;
                           });
  if (FirstSlotNamed(*shadow_root, new_name) == &slot &&
      HostHasSlottableNamed(*shadow_root, new_name)) {
    slot.EnqueueSlotChangeEvent();
    if (old_first) {
      old_first->EnqueueSlotChangeEvent();
    }
  }
}

}  // namespace slot_assignment
}  // namespace mitto
