// Copyright (C) 2011 Google Inc. All rights reserved.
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
// The DOM's MutationObserver, as Blink's MutationObserver and its helpers
// keep one: each node holds the registrations of the observers that observe
// it, each change to a node's children, attributes or data queues a record
// for each observer that a registration on the node or, for a subtree, on an
// ancestor gives an interest in it, and the observers that have records get
// them in a microtask, in the order the observers were made.
//
// A subtree observer of a node that leaves the tree keeps hearing of changes
// under it until it next gets records, through a transient registration on
// the node that left, as the DOM Standard says.
//
// The same delivery fires the slotchange events of the slots that signalled a
// slot change, once the observers have their records, as in Blink.
//
// Upstream: third_party/blink/renderer/core/dom/mutation_observer.h
// Upstream: third_party/blink/renderer/core/dom/mutation_observer.cc
// Upstream: third_party/blink/renderer/core/dom/mutation_observer_registration.cc
// Upstream: third_party/blink/renderer/core/dom/mutation_observer_interest_group.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc

#ifndef MITTO_DOM_MUTATION_OBSERVER_H_
#define MITTO_DOM_MUTATION_OBSERVER_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;
class Element;
class ExecutionContext;
class HTMLSlotElement;
class MutationObserverRegistration;
class MutationRecord;
class Node;

// What an observer observes, and what a record it gets holds, as Blink's
// MutationObserverOptions: the three types, then the flags.
using MutationObserverOptions = uint8_t;
// The flags of an observer's options that say what its records hold.
using MutationRecordDeliveryOptions = uint8_t;

class MutationObserver final : public bindings::ScriptWrappable {
 public:
  enum : MutationObserverOptions {
    kMutationTypeChildList = 1 << 0,
    kMutationTypeAttributes = 1 << 1,
    kMutationTypeCharacterData = 1 << 2,
    kMutationTypeAll = kMutationTypeChildList | kMutationTypeAttributes |
                       kMutationTypeCharacterData,
    kSubtree = 1 << 3,
    kAttributeFilter = 1 << 4,
    kAttributeOldValue = 1 << 5,
    kCharacterDataOldValue = 1 << 6,
  };

  // What an observer hands its records to, as Blink's Delegate: a page's
  // callback (V8DelegateImpl), or an element's own observer, such as a
  // selected option's, which no script sees.
  class Delegate : public cppgc::GarbageCollected<Delegate> {
   public:
    virtual ~Delegate() = default;
    // The execution context that the observer delivers in, which it takes
    // once, as it is made: none for an element of a document of no window.
    virtual ExecutionContext* GetExecutionContext() const = 0;
    // Whether a delivery may go on, which is asked before the observer's
    // transient registrations go: a page's callback needs its realm's window.
    virtual bool CanDeliver(v8::Isolate* isolate) const;
    // Hands it the observer's records, in the order they came.
    virtual void Deliver(
        const std::vector<cppgc::Persistent<MutationRecord>>& records,
        MutationObserver& observer) = 0;
    virtual void Trace(cppgc::Visitor* visitor) const {}
  };
  class V8DelegateImpl;

  // An observer of the DOM's own, with the next priority, as Blink's
  // Create(Delegate*) makes one.
  static MutationObserver* Create(Delegate* delegate);
  // An observer whose callback a page gave, in the current execution context.
  static MutationObserver* Create(v8::Local<v8::Function> callback);
  // Queues `slot`'s slotchange for the next delivery, which it queues if
  // nothing waits for it yet.
  static void EnqueueSlotChange(HTMLSlotElement& slot);
  // Drops the slotchange events that wait for the slots of `document`, which
  // shuts down, as Blink's CleanSlotChangeList() does.
  static void CleanSlotChangeList(const Document& document);

  MutationObserver(ExecutionContext* execution_context, Delegate* delegate);
  ~MutationObserver() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void Observe(Node* target,
               const bindings::MutationObserverInit& options,
               bindings::ExceptionState& exception_state);
  void Disconnect();
  std::vector<MutationRecord*> TakeRecords();

  // What its registrations and the DOM call.
  void ObservationStarted(MutationObserverRegistration* registration);
  void ObservationEnded(MutationObserverRegistration* registration);
  void EnqueueMutationRecord(MutationRecord* record);
  // A transient registration has come, which goes when the observer next gets
  // records, so the observer gets them even if it has none.
  void SetHasTransientRegistration();
  // Hands the observer its records, from the microtask that delivers them.
  void Deliver();
  uint32_t priority() const { return priority_; }
  // The observer's execution context while it has one, as Blink's lifecycle
  // observer gives it: null once its window has gone, or if it had none.
  ExecutionContext* GetExecutionContext() const;
  // Whether it waits for the next delivery, which takes it once, as Blink's
  // set of active observers holds it.
  bool IsActive() const { return active_; }
  void SetActive(bool active) { active_ = active; }

 private:
  cppgc::Member<Delegate> delegate_;
  // The observer's execution context, which delivers nothing once it has
  // gone, or if there was none. Weak, as Blink's lifecycle observer holds
  // it, so that an option adopted from a frame keeps no window of it.
  cppgc::WeakMember<ExecutionContext> context_;
  HeapVector<MutationRecord> records_;
  // What the last takeRecords() took, until the next.
  HeapVector<MutationRecord> taken_records_;
  // Weak, as Blink's: a node holds its registrations, which go with it.
  WeakHeapVector<MutationObserverRegistration> registrations_;
  // The order of the observers' deliveries: the order they were made in.
  const uint32_t priority_;
  bool active_ = false;
};

// An observer's registration on a node, with what it observes there.
class MutationObserverRegistration final
    : public cppgc::GarbageCollected<MutationObserverRegistration> {
 public:
  MutationObserverRegistration(MutationObserver& observer,
                               Node* node,
                               MutationObserverOptions options,
                               std::vector<std::u16string> attribute_filter);
  ~MutationObserverRegistration();

  void Trace(cppgc::Visitor* visitor) const;

  MutationObserver& Observer() const { return *observer_; }
  bool IsSubtree() const { return options_ & MutationObserver::kSubtree; }
  MutationRecordDeliveryOptions DeliveryOptions() const {
    return options_ & (MutationObserver::kAttributeOldValue |
                       MutationObserver::kCharacterDataOldValue);
  }
  // Whether a change of `type` at `node`, of the attribute `attribute_name`
  // for a change of attributes, is one that the registration observes.
  bool ShouldReceiveMutationFrom(const Node& node,
                                 MutationObserverOptions type,
                                 const QualifiedName* attribute_name) const;

  // Observes anew, as observe() on the same node does.
  void ResetObservation(MutationObserverOptions options,
                        std::vector<std::u16string> attribute_filter);
  // `node`, under the registration's node, is leaving its tree: a subtree
  // registration follows it with a transient one.
  void ObservedSubtreeNodeWillDetach(Node& node);
  void ClearTransientRegistrations();
  bool HasTransientRegistrations() const { return has_transient_nodes_; }
  // Takes the registration off its node and its observer.
  void Unregister();
  // Ends it, as its node takes it off.
  void Dispose();

 private:
  cppgc::Member<MutationObserver> observer_;
  // Weak, so that an observer does not keep the nodes it observes.
  cppgc::WeakMember<Node> registration_node_;
  // Its node, kept while it has transient registrations.
  cppgc::Member<Node> registration_node_keep_alive_;
  HeapVector<Node> transient_registration_nodes_;
  bool has_transient_nodes_ = false;
  MutationObserverOptions options_;
  std::vector<std::u16string> attribute_filter_;
};

// The registrations that a node holds.
class NodeMutationObserverData final
    : public cppgc::GarbageCollected<NodeMutationObserverData> {
 public:
  NodeMutationObserverData();
  ~NodeMutationObserverData();

  void Trace(cppgc::Visitor* visitor) const;

  HeapVector<MutationObserverRegistration>& registry() { return registry_; }
  HeapVector<MutationObserverRegistration>& transient_registry() {
    return transient_registry_;
  }

 private:
  HeapVector<MutationObserverRegistration> registry_;
  HeapVector<MutationObserverRegistration> transient_registry_;
};

// The observers that a change of one type at one node concerns, with what
// each wants its records to hold.
class MutationObserverInterestGroup final
    : public cppgc::GarbageCollected<MutationObserverInterestGroup> {
 public:
  // Each is null when no observer is concerned.
  static MutationObserverInterestGroup* CreateForChildListMutation(
      Node& target);
  static MutationObserverInterestGroup* CreateForCharacterDataMutation(
      Node& target);
  static MutationObserverInterestGroup* CreateForAttributesMutation(
      Node& target,
      const QualifiedName& attribute_name);

  explicit MutationObserverInterestGroup(
      MutationRecordDeliveryOptions old_value_flag);
  ~MutationObserverInterestGroup();

  void Trace(cppgc::Visitor* visitor) const;

  // Queues `record` for each observer: the record itself for one that wants
  // the old value, and a record with a null old value, shared, for the rest.
  void EnqueueMutationRecord(MutationRecord* record);
  // Whether an observer wants the old value.
  bool IsOldValueRequested() const;

 private:
  static MutationObserverInterestGroup* CreateIfNeeded(
      Node& target,
      MutationObserverOptions type,
      MutationRecordDeliveryOptions old_value_flag,
      const QualifiedName* attribute_name);

  HeapVector<MutationObserver> observers_;
  std::vector<MutationRecordDeliveryOptions> delivery_options_;
  const MutationRecordDeliveryOptions old_value_flag_;
};

// What an attribute's change calls, as Blink's Element::WillModifyAttribute()
// does: a record of the attribute `name` of `element`, which had `old_value`.
// A change of a node's data queues its record itself, through
// CreateForCharacterDataMutation(), so that it keeps the old data only for an
// observer.
void EnqueueAttributeMutation(Element& element,
                              const QualifiedName& name,
                              const std::optional<std::u16string>& old_value);

// Blink's Node::NotifyMutationObserversNodeWillDetach(): `node` is about to
// leave its parent, and the subtree registrations of its ancestors follow it.
void NotifyMutationObserversNodeWillDetach(Node& node);

// Whether any node may have a registration, which spares the DOM the walk up
// the tree for each change while no observer observes, as Blink's
// Document::MayHaveMutationObservers() does.
bool MayHaveMutationObservers();

}  // namespace mitto

#endif  // MITTO_DOM_MUTATION_OBSERVER_H_
