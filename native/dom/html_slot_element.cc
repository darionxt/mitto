// Copyright (C) 2015 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc

#include "mitto/dom/html_slot_element.h"

#include <algorithm>
#include <set>
#include <utility>
#include <variant>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_slot_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/text.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// Whether `node` is a slot that takes slottables: Blink's
// ToHTMLSlotElementIfSupportsAssignmentOrNull().
HTMLSlotElement* SlotThatTakes(Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<Element&>(node).HasHTMLTagName(u"slot")) {
    return nullptr;
  }
  auto* const slot = static_cast<HTMLSlotElement*>(&node);
  return slot->SupportsAssignment() ? slot : nullptr;
}

// Blink's CollectFlattenedAssignedNodes().
void CollectFlattenedAssignedNodes(
    const HTMLSlotElement& slot,
    HeapValueVector<cppgc::Member<Node>>& nodes) {
  // A copy, which the collector finds in the persistent handles.
  std::vector<cppgc::Persistent<Node>> assigned;
  for (Node* const node : slot.AssignedNodes()) {
    assigned.emplace_back(node);
  }
  if (assigned.empty()) {
    for (Node* child = slot.FirstChild(); child; child = child->NextSibling()) {
      if (slot_assignment::IsSlottable(*child)) {
        assigned.emplace_back(child);
      }
    }
  }
  for (const cppgc::Persistent<Node>& node : assigned) {
    if (HTMLSlotElement* const inner = SlotThatTakes(*node)) {
      CollectFlattenedAssignedNodes(*inner, nodes);
    } else {
      nodes.push_back(node.Get());
    }
  }
}

}  // namespace

// static
HTMLSlotElement* HTMLSlotElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLSlotElement>(document);
}

HTMLSlotElement::HTMLSlotElement(Document& document)
    : HTMLElement(document, u"slot") {}

HTMLSlotElement::~HTMLSlotElement() = default;

const bindings::WrapperTypeInfo* HTMLSlotElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLSlotElement::kWrapperTypeInfo;
}

void HTMLSlotElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(manually_assigned_nodes_);
  visitor->Trace(box_children_);
  HTMLElement::Trace(visitor);
}

HeapValueVector<cppgc::Member<Node>> HTMLSlotElement::AssignedNodesForBinding(
    const bindings::AssignedNodesOptions& options) const {
  if (options.flatten) {
    return FlattenedAssignedNodes();
  }
  HeapValueVector<cppgc::Member<Node>> nodes;
  for (Node* const node : AssignedNodes()) {
    nodes.push_back(node);
  }
  return nodes;
}

HeapValueVector<cppgc::Member<Element>>
HTMLSlotElement::AssignedElementsForBinding(
    const bindings::AssignedNodesOptions& options) const {
  HeapValueVector<cppgc::Member<Element>> elements;
  for (Node* const node : AssignedNodesForBinding(options)) {
    if (node->IsElementNode()) {
      elements.push_back(static_cast<Element*>(node));
    }
  }
  return elements;
}

void HTMLSlotElement::Assign(const std::vector<bindings::ElementOrText>& nodes,
                             bindings::ExceptionState& exception_state) {
  // Blink's Assign(): the nodes in order, each once, which a set of them
  // checks, as Blink's ordered set does.
  std::vector<cppgc::Persistent<Node>> added;
  CPPGC_PLUGIN_IGNORE("|added| holds them.")
  std::set<const Node*> added_set;
  for (const bindings::ElementOrText& item : nodes) {
    Node* const node =
        std::visit([](auto* node) -> Node* { return node; }, item);
    if (added_set.insert(node).second) {
      added.emplace_back(node);
    }
  }
  HeapValueVector<cppgc::Member<Node>> current =
      manually_assigned_nodes_.ToVector();
  current.EraseIf([](const Node* node) { return !node; });
  if (added.empty() && current.empty()) {
    return;
  }
  // Each node leaves the slot that had it, which changes if it takes
  // slottables, and which takes them all out at once.
  bool updated = false;
  std::vector<cppgc::Persistent<HTMLSlotElement>> changed;
  CPPGC_PLUGIN_IGNORE("|changed| holds them.")
  std::set<const Node*> changed_set;
  const auto add_changed = [&changed, &changed_set](HTMLSlotElement* slot) {
    if (changed_set.insert(slot).second) {
      changed.emplace_back(slot);
    }
  };
  std::vector<
      std::pair<cppgc::Persistent<HTMLSlotElement>, std::set<const Node*>>>
      leaving;
  for (const cppgc::Persistent<Node>& node : added) {
    HTMLSlotElement* const previous = node->ManuallyAssignedSlot();
    if (previous == this) {
      continue;
    }
    if (previous) {
      auto found = std::find_if(
          leaving.begin(), leaving.end(),
          [previous](const auto& entry) { return entry.first == previous; });
      if (found == leaving.end()) {
        found =
            leaving.emplace(leaving.end(), previous, std::set<const Node*>());
      }
      found->second.insert(node.Get());
      if (previous->SupportsAssignment()) {
        add_changed(previous);
      }
    }
    updated = true;
    node->SetManuallyAssignedSlot(this);
  }
  for (const auto& [previous, leavers] : leaving) {
    previous->RemoveManuallyAssignedNodes(leavers);
  }
  updated |= added.size() != current.size();
  for (size_t i = 0; !updated && i < added.size(); ++i) {
    updated = added[i].Get() != current[i].Get();
  }
  ShadowRoot* const shadow_root = ContainingShadowRoot();
  if (updated) {
    // What it takes may take other places in the flat tree.
    GetDocument().IncFlatTreeVersion();
    style_invalidation::DidChangeDocument(GetDocument());
    for (Node* const node : current) {
      if (!added_set.contains(node)) {
        node->SetManuallyAssignedSlot(nullptr);
      }
    }
    manually_assigned_nodes_.clear();
    for (const cppgc::Persistent<Node>& node : added) {
      manually_assigned_nodes_.push_back(node.Get());
    }
    if (shadow_root) {
      add_changed(this);
    }
  }
  if (changed.empty()) {
    return;
  }
  // Those of this slot's shadow tree in tree order, then the rest, in the
  // order they changed.
  if (shadow_root) {
    for (Node* node = shadow_root; node; node = node->NextInTree(shadow_root)) {
      if (changed_set.erase(node)) {
        static_cast<HTMLSlotElement*>(node)->EnqueueSlotChangeEvent();
      }
    }
  }
  for (const cppgc::Persistent<HTMLSlotElement>& slot : changed) {
    if (changed_set.contains(slot.Get())) {
      slot->EnqueueSlotChangeEvent();
    }
  }
}

std::u16string HTMLSlotElement::GetName() const {
  const std::u16string* const name = FindAttribute(u"name");
  return name ? *name : std::u16string();
}

bool HTMLSlotElement::SupportsAssignment() const {
  return IsInShadowTree();
}

std::vector<Node*> HTMLSlotElement::AssignedNodes() const {
  return slot_assignment::FindSlottables(*this);
}

HeapValueVector<cppgc::Member<Node>> HTMLSlotElement::FlattenedAssignedNodes()
    const {
  HeapValueVector<cppgc::Member<Node>> nodes;
  if (SupportsAssignment()) {
    CollectFlattenedAssignedNodes(*this, nodes);
  }
  return nodes;
}

bool HTMLSlotElement::HasManuallyAssignedNodes() const {
  for (size_t i = 0; i < manually_assigned_nodes_.size(); ++i) {
    if (manually_assigned_nodes_[i]) {
      return true;
    }
  }
  return false;
}

void HTMLSlotElement::RemoveManuallyAssignedNodes(
    const std::set<const Node*>& nodes) {
  manually_assigned_nodes_.EraseIf(
      [&nodes](const Node* other) { return !other || nodes.contains(other); });
}

void HTMLSlotElement::EnqueueSlotChangeEvent() {
  if (slotchange_event_enqueued_) {
    return;
  }
  MutationObserver::EnqueueSlotChange(*this);
  slotchange_event_enqueued_ = true;
}

void HTMLSlotElement::DispatchSlotChangeEvent() {
  bindings::EventInit init;
  init.bubbles = true;
  Event* const event = Event::Create(u"slotchange", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

Node::InsertionNotificationRequest HTMLSlotElement::InsertedInto(
    Node& insertion_point) {
  if (ShadowRoot* const shadow_root = ContainingShadowRoot()) {
    shadow_root->ClearFirstSlotCache();
  }
  return HTMLElement::InsertedInto(insertion_point);
}

void HTMLSlotElement::RemovedFrom(Node& insertion_point) {
  if (ShadowRoot* const shadow_root = insertion_point.ContainingShadowRoot()) {
    shadow_root->ClearFirstSlotCache();
  }
  if (ShadowRoot* const shadow_root = ContainingShadowRoot()) {
    shadow_root->ClearFirstSlotCache();
  }
  HTMLElement::RemovedFrom(insertion_point);
}

void HTMLSlotElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  if (!name.namespace_uri && name.local_name == u"name") {
    slot_assignment::SlotNameChanged(*this, old_value, new_value);
  }
  HTMLElement::AttributeChanged(name, old_value, new_value);
}

}  // namespace mitto
