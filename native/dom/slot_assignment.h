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
// Slots: which slot of a shadow tree takes each child of its host, and when a
// slot signals a slot change, as Blink's SlotAssignment and the slot checks of
// its Node and ContainerNode have them.
//
// A slottable is an element or a Text node, and its name is its slot
// attribute, "" for none and for a Text node. In named slot assignment a
// slottable goes to the first slot in tree order of its name; in manual slot
// assignment, to the slot whose assign() last took it, if that slot is in its
// parent's shadow tree.
//
// Blink works assignments out when they are read, as here, and signals slot
// changes from the mutations that may change them, not from a comparison of
// assigned nodes as the DOM Standard does: so a slot added with nothing to
// take signals none, even for its own slottable children, and a comment or
// processing instruction that goes into a slot showing its own children
// signals none either. Its map of first slots by name gives what this works
// out from the tree before and after each mutation. A root of manual slot
// assignment keeps that map as Blink does, which only renaming a slot fills,
// in a SlotNameMap: from then on its slots' renaming, a host's child's slot
// attribute and the fallback of its slots signal as in Chrome.
//
// In a user agent's shadow tree the host says which slot takes a child
// (Element::UserAgentSlotFor()), where Blink's host assigns them all anew at
// each change (ManuallyAssignSlots()). No slot there signals a change, as no
// one hears it.
//
// Upstream: third_party/blink/renderer/core/dom/slot_assignment.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/tree_ordered_map.cc

#ifndef MITTO_DOM_SLOT_ASSIGNMENT_H_
#define MITTO_DOM_SLOT_ASSIGNMENT_H_

#include <stddef.h>

#include <map>
#include <string>
#include <vector>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class HTMLSlotElement;
class Node;
class ShadowRoot;

// Blink's TreeOrderedMap of slots by name, as a root of manual slot
// assignment keeps it: each name's count of the slots added under it and its
// cached first slot, which may since have left the tree.
class SlotNameMap final : public cppgc::GarbageCollected<SlotNameMap> {
 public:
  SlotNameMap();
  ~SlotNameMap();

  void Trace(cppgc::Visitor* visitor) const;

  // GetCachedFirstSlotWithoutAccessingNodeTree().
  HTMLSlotElement* CachedFirst(const std::u16string& name) const;
  void Add(const std::u16string& name, HTMLSlotElement& slot);
  void Remove(const std::u16string& name, const HTMLSlotElement& slot);
  // GetSlotByName(): the cached slot, or else the first slot of the name in
  // `shadow_root`'s tree, for a name that has an entry.
  HTMLSlotElement* Find(const std::u16string& name,
                        const ShadowRoot& shadow_root);

 private:
  class Entry final : public cppgc::GarbageCollected<Entry> {
   public:
    Entry(const std::u16string& name, HTMLSlotElement* slot);
    ~Entry();
    void Trace(cppgc::Visitor* visitor) const;

    const std::u16string name;
    size_t count = 1;
    cppgc::Member<HTMLSlotElement> slot;
  };

  Entry* EntryOf(const std::u16string& name) const;

  HeapVector<Entry> entries_;
};

// The first slot of each name in a root of named slot assignment, as Blink's
// map of slots by name finds it: an index of the names that its tree's slots
// have, made in one walk when a lookup needs it, and kept until a slot goes
// into the root's tree or leaves it, or one of its slots is renamed.
class FirstSlotCache final : public cppgc::GarbageCollected<FirstSlotCache> {
 public:
  FirstSlotCache();
  ~FirstSlotCache();

  void Trace(cppgc::Visitor* visitor) const;

  HTMLSlotElement* Find(const std::u16string& name,
                        const ShadowRoot& shadow_root);
  void Clear();

 private:
  std::map<std::u16string, size_t> indices_;
  HeapVector<HTMLSlotElement> slots_;
  bool built_ = false;
};

namespace slot_assignment {

// Whether `node` is a slottable.
bool IsSlottable(const Node& node);

// The slot that takes `node`, a child of a host, or null: Blink's
// AssignedSlotFor().
HTMLSlotElement* FindSlot(const Node& node);

// The same, but null in a closed shadow tree: assignedSlot.
HTMLSlotElement* AssignedSlotForBinding(const Node& node);

// What `slot` takes of its shadow tree's host's children, in order. Only the
// host holds them, so the list is good until the tree changes.
std::vector<Node*> FindSlottables(const HTMLSlotElement& slot);

// One of these at a time, so that a walk over them does not list them all at
// each step, but in manual slot assignment: the first and the last that `slot`
// takes, and those beside `node` that the slot which takes it takes. Null where
// there is none.
Node* FirstSlottable(const HTMLSlotElement& slot);
Node* LastSlottable(const HTMLSlotElement& slot);
Node* NextSlottable(const Node& node);
Node* PreviousSlottable(const Node& node);

// Blink's HasAssignedNodesSlow(), by which a slot's own children show: in
// named slot assignment, whether it is the first slot of its name and the
// host has a slottable of that name, and in manual slot assignment never.
bool HasAssignedNodes(const HTMLSlotElement& slot);

// Called once `child` has gone into its parent: the slots that came with it
// into a shadow tree and `child` itself signal what they change, in the order
// of Blink's parser if `from_parser`, and else of its DOM.
void DidInsertChild(Node& child, bool from_parser);

// The removing steps of the slots that leave a shadow tree with a child, as
// Blink's DidRemoveSlot() has them: made before the child leaves, which it
// signals the changes of, unless `check_child` is false because that was done
// for each child before any left; and DidRemove() once it has left, when a
// slot that was the first of its name signals, with the slot that replaces
// it, if the host has a slottable of that name, and in manual slot
// assignment a slot that has manually assigned nodes does.
class SlotRemoval {
 public:
  SlotRemoval(Node& child, bool check_child);
  SlotRemoval(const SlotRemoval&) = delete;
  SlotRemoval& operator=(const SlotRemoval&) = delete;
  ~SlotRemoval();

  void DidRemove();

 private:
  // A slot, and its name and whether it was the first of it before it
  // left, which a listener that its leaving runs, such as a frame's
  // pagehide, may change.
  struct RemovedSlot {
    cppgc::Persistent<HTMLSlotElement> slot;
    std::u16string name;
    bool was_first = false;
  };

  cppgc::Persistent<ShadowRoot> shadow_root_;
  std::vector<RemovedSlot> slots_;
};

// Called before a child of `parent` leaves when all of them are to leave:
// each signals what its leaving changes, before any leaves, as in Blink.
void WillRemoveChildren(Node& parent);

// The attribute change steps of a slottable's slot attribute, and of a slot's
// name attribute, with Blink's values: null and "" differ.
void SlotAttributeChanged(Element& element,
                          const std::u16string* old_value,
                          const std::u16string* new_value);
void SlotNameChanged(HTMLSlotElement& slot,
                     const std::u16string* old_value,
                     const std::u16string* new_value);

}  // namespace slot_assignment
}  // namespace mitto

#endif  // MITTO_DOM_SLOT_ASSIGNMENT_H_
