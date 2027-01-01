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
// The slot element: where a shadow tree shows the children of its host that
// it takes, by name or, in manual slot assignment, by assign(), as Blink's
// HTMLSlotElement does (slot_assignment.h).
//
// Upstream: third_party/blink/renderer/core/html/html_slot_element.h
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc

#ifndef MITTO_DOM_HTML_SLOT_ELEMENT_H_
#define MITTO_DOM_HTML_SLOT_ELEMENT_H_

#include <set>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class HTMLSlotElement final : public HTMLElement {
 public:
  static HTMLSlotElement* Create(Document& document);

  explicit HTMLSlotElement(Document& document);
  ~HTMLSlotElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  HeapValueVector<cppgc::Member<Node>> AssignedNodesForBinding(
      const bindings::AssignedNodesOptions& options) const;
  HeapValueVector<cppgc::Member<Element>> AssignedElementsForBinding(
      const bindings::AssignedNodesOptions& options) const;
  // The nodes become its manually assigned nodes, in order and each once,
  // and leave any other slot's, which then signal a slot change as this one
  // does if they change.
  void Assign(const std::vector<bindings::ElementOrText>& nodes,
              bindings::ExceptionState& exception_state);

  // What the DOM uses.
  // Its name, "" for none.
  std::u16string GetName() const;
  // Whether it takes slottables, which it does in a shadow tree.
  bool SupportsAssignment() const;
  // The DOM Standard's assigned nodes, as Blink works them out when they are
  // read. Only the slot's host holds them, so the list is good until the tree
  // changes.
  std::vector<Node*> AssignedNodes() const;
  // The flattened assigned nodes: the assigned nodes, or the slot's own
  // slottable children while it has none, with each slot among them that
  // takes slottables replaced by its own.
  HeapValueVector<cppgc::Member<Node>> FlattenedAssignedNodes() const;
  // The manually assigned nodes, which manual slot assignment reads. A node
  // that is collected leaves null in its place, and one that leaves the host
  // stays among them, in case it comes back.
  const WeakHeapVector<Node>& ManuallyAssignedNodes() const {
    return manually_assigned_nodes_;
  }
  // Whether one of them is still there.
  bool HasManuallyAssignedNodes() const;
  // Takes `nodes` out of them, at once.
  void RemoveManuallyAssignedNodes(const std::set<const Node*>& nodes);
  // Queues its slotchange for the next delivery of mutation records, once:
  // the DOM Standard's signal a slot change.
  void EnqueueSlotChangeEvent();
  void ClearSlotChangeEventEnqueued() { slotchange_event_enqueued_ = false; }
  // Fires its slotchange, which bubbles and is not composed.
  void DispatchSlotChangeEvent();

  // For the tree of boxes, of a slot that takes slottables: its children in the
  // flat tree at the last update.
  HeapVector<Node>& BoxChildren() { return box_children_; }
  const HeapVector<Node>& BoxChildren() const { return box_children_; }

  // Node's: a slot that goes into a shadow tree or leaves one changes which
  // slot comes first for its name.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;

  // Element's.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 private:
  WeakHeapVector<Node> manually_assigned_nodes_;
  HeapVector<Node> box_children_;
  bool slotchange_event_enqueued_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_SLOT_ELEMENT_H_
