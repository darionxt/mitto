// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// Copyright (C) 2014 Google Inc. All Rights Reserved.
// Copyright (C) 2010 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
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

#include "mitto/dom/event_path.h"

#include <utility>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Whether `feature` is on, or `fallback`, its setting for stable, on an
// isolate without the bindings' data, such as the tree builder's tests make.
bool IsFeatureEnabled(bindings::RuntimeFeature feature, bool fallback) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return features ? features->IsEnabled(feature) : fallback;
}

// The DOM Standard's get the parent of a shadow root, as Blink's
// GetShadowRootParent(): its host, but null for an event that is not
// composed at the root of the tree of `target`, the node that dispatches it.
Node* ShadowRootParent(ShadowRoot& shadow_root,
                       const Event* event,
                       const Node& target) {
  if (!event || event->Composed() ||
      &shadow_root != target.ContainingShadowRoot()) {
    return shadow_root.Host();
  }
  return nullptr;
}

// What each tree of the path of a related target sees of it, by its root.
using RelatedTargetMap = std::vector<
    std::pair<cppgc::Persistent<Node>, cppgc::Persistent<EventTarget>>>;

// Blink's FindRelatedNode(): what the tree of `root` sees of the related
// target, that of the nearest tree that holds it and is on the related
// target's path, which the trees between learn too.
EventTarget* FindRelatedNode(Node& root, RelatedTargetMap& map) {
  std::vector<cppgc::Persistent<Node>> roots;
  EventTarget* related = nullptr;
  for (Node* current = &root; current;
       current = EventPath::ParentTreeScopeOf(*current)) {
    roots.emplace_back(current);
    for (const auto& [map_root, target] : map) {
      if (map_root.Get() == current && target) {
        related = target.Get();
        break;
      }
    }
    if (related) {
      break;
    }
  }
  CHECK(related);
  for (const cppgc::Persistent<Node>& walked : roots) {
    map.emplace_back(walked, related);
  }
  return related;
}

// Blink's ShouldStopEventPath(), with the roots of the trees of the event's
// target and related target.
bool ShouldStopEventPath(EventTarget& adjusted_target,
                         EventTarget& adjusted_related_target,
                         const Node& target_root,
                         const Node& related_target_root) {
  if (&adjusted_target != &adjusted_related_target) {
    return false;
  }
  Node* const adjusted_target_node = adjusted_target.ToNode();
  Node* const adjusted_related_node = adjusted_related_target.ToNode();
  if (!adjusted_target_node || !adjusted_related_node) {
    return false;
  }
  return &EventPath::TreeScopeRootOf(*adjusted_target_node) != &target_root ||
         &EventPath::TreeScopeRootOf(*adjusted_related_node) !=
             &related_target_root;
}

}  // namespace

TreeScopeEventContext::TreeScopeEventContext(Node& root) : root_(&root) {}

void TreeScopeEventContext::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(root_);
  visitor->Trace(target_);
  visitor->Trace(related_target_);
  visitor->Trace(containing_closed_shadow_tree_);
  visitor->Trace(children_);
}

bool TreeScopeEventContext::IsUnclosedTreeOf(
    const TreeScopeEventContext& other) const {
  // A tree that holds `other`'s, or that no closed shadow tree holds, or that
  // `other`'s holds with no closed shadow tree between them.
  if (IsInclusiveAncestorOf(other) || !containing_closed_shadow_tree_) {
    return true;
  }
  if (IsDescendantOf(other)) {
    return !containing_closed_shadow_tree_->IsDescendantOf(other);
  }
  return false;
}

void TreeScopeEventContext::AddChild(TreeScopeEventContext& child) {
  children_.push_back(&child);
}

int TreeScopeEventContext::CalculateTreeOrderAndSetNearestAncestorClosedTree(
    int order_number,
    TreeScopeEventContext* nearest_ancestor_closed_tree) {
  pre_order_ = order_number;
  containing_closed_shadow_tree_ =
      root_->IsShadowRoot() && !static_cast<ShadowRoot&>(*root_).IsOpen()
          ? this
          : nearest_ancestor_closed_tree;
  for (size_t i = 0; i < children_.size(); ++i) {
    order_number =
        children_[i]->CalculateTreeOrderAndSetNearestAncestorClosedTree(
            order_number + 1, containing_closed_shadow_tree_.Get());
  }
  post_order_ = order_number + 1;
  return order_number + 1;
}

HeapValueVector<cppgc::Member<EventTarget>> TreeScopeEventContext::ComposedPath(
    const EventPath& path) const {
  // Blink's TreeScopeEventContext::EnsureEventPath(): the nodes of the trees
  // that this one may see.
  HeapValueVector<cppgc::Member<EventTarget>> targets;
  targets.reserve(path.size() + 1);
  for (size_t i = 0; i < path.size(); ++i) {
    const NodeEventContext& context = path.at(i);
    if (context.GetTreeScopeEventContext().IsUnclosedTreeOf(*this)) {
      targets.push_back(&context.GetNode());
    }
  }
  if (path.HasWindowEventContext()) {
    if (Window* const window = path.GetWindowEventContext().GetWindow()) {
      targets.push_back(window);
    }
  }
  return targets;
}

NodeEventContext::NodeEventContext(Node& node, Node& tree_root)
    : node_(&node),
      tree_root_(&tree_root),
      invocation_target_in_shadow_tree_(tree_root.IsShadowRoot()) {}

void NodeEventContext::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  visitor->Trace(tree_root_);
  visitor->Trace(tree_scope_event_context_);
}

bool NodeEventContext::CurrentTargetSameAsTarget() const {
  return node_.Get() == Target();
}

void NodeEventContext::HandleLocalEvents(Event& event) const {
  if (EventTarget* const related_target = RelatedTarget()) {
    event.SetRelatedTarget(related_target);
  }
  event.SetTarget(Target());
  event.SetCurrentTarget(node_.Get());
  event.SetInvocationTargetInShadowTree(invocation_target_in_shadow_tree_);
  node_->HandleLocalEvents(event);
}

WindowEventContext::WindowEventContext(Event& event,
                                       const NodeEventContext& top) {
  // Blink never takes load to the window, as Mozilla did not.
  if (event.Type() == u"load") {
    return;
  }
  // With ClearTargetOnlyIfInShadowTree, which is on for stable, Blink keeps
  // the target for a top node that is not a document too, which has no
  // window, but not for one in a shadow tree; without it, for no node but a
  // document.
  Node& node = top.GetNode();
  const bool clear_only_in_shadow_tree =
      IsFeatureEnabled(bindings::RuntimeFeature::kClearTargetOnlyIfInShadowTree,
                       /*fallback=*/true);
  if (clear_only_in_shadow_tree ? node.IsInShadowTree()
                                : !node.IsDocumentNode()) {
    return;
  }
  if (node.IsDocumentNode()) {
    window_ = static_cast<Document&>(node).DefaultView();
  }
  target_ = top.Target();
  related_target_ = top.RelatedTarget();
}

void WindowEventContext::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  visitor->Trace(target_);
  visitor->Trace(related_target_);
}

bool WindowEventContext::HandleLocalEvents(Event& event) const {
  if (!window_) {
    return false;
  }
  event.SetTarget(target_.Get());
  event.SetCurrentTarget(window_.Get());
  if (related_target_) {
    event.SetRelatedTarget(related_target_.Get());
  }
  window_->FireEventListeners(&event);
  return true;
}

EventPath::EventPath(Node& node, Event* event) : node_(&node), event_(event) {
  // EventPathShouldBeEmptyFor(): an event at a pseudo-element comes here for
  // the element that it is of, unless it has gone.
  if (node.GetPseudoId() != kPseudoIdNone) {
    return;
  }
  CalculatePath();
  CalculateAdjustedTargets();
  CalculateTreeOrder();
}

void EventPath::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  visitor->Trace(event_);
  visitor->Trace(node_event_contexts_);
  visitor->Trace(tree_scope_event_contexts_);
  visitor->Trace(window_event_context_);
}

// static
Node& EventPath::TreeScopeRootOf(const Node& node) {
  // Blink's Node::GetTreeScope(): a node in no shadow tree is in its
  // document's, also while it is not in the document.
  if (ShadowRoot* const shadow_root = node.ContainingShadowRoot()) {
    return *shadow_root;
  }
  return node.GetDocument();
}

// static
Node* EventPath::ParentTreeScopeOf(const Node& root) {
  if (!root.IsShadowRoot()) {
    return nullptr;
  }
  return &TreeScopeRootOf(*static_cast<const ShadowRoot&>(root).Host());
}

void EventPath::CalculatePath() {
  // The DOM Standard's get the parent: a host's child's slot, a shadow
  // root's host unless ShadowRootParent() says otherwise, and any other
  // node's parent; the window comes with the window's context. The root of
  // each node's tree changes only where the path goes into a shadow tree or
  // out of one, so it is worked out there alone.
  Node* current = node_.Get();
  Node* root = &TreeScopeRootOf(*current);
  node_event_contexts_.push_back(
      bindings::MakeGarbageCollected<NodeEventContext>(*current, *root));
  while (current) {
    if (HTMLSlotElement* const slot = slot_assignment::FindSlot(*current)) {
      // A slot of the shadow tree of the node's parent, a host.
      root = static_cast<Element*>(current->ParentNode())->GetShadowRoot();
      current = slot;
    } else if (current->IsShadowRoot()) {
      current = ShadowRootParent(static_cast<ShadowRoot&>(*current),
                                 event_.Get(), *node_);
      if (current) {
        root = &TreeScopeRootOf(*current);
      }
    } else {
      current = current->ParentNode();
    }
    if (current) {
      node_event_contexts_.push_back(
          bindings::MakeGarbageCollected<NodeEventContext>(*current, *root));
    }
  }
}

TreeScopeEventContext* EventPath::TreeScopeEventContextOf(
    const Node& root) const {
  for (size_t i = 0; i < tree_scope_event_contexts_.size(); ++i) {
    TreeScopeEventContext* const context = tree_scope_event_contexts_[i];
    if (&context->Root() == &root) {
      return context;
    }
  }
  return nullptr;
}

TreeScopeEventContext* EventPath::EnsureTreeScopeEventContext(
    Node* current_target,
    Node* root) {
  if (!root) {
    return nullptr;
  }
  if (TreeScopeEventContext* const context = TreeScopeEventContextOf(*root)) {
    if (!context->Target() && current_target) {
      context->SetTarget(*current_target);
    }
    return context;
  }
  TreeScopeEventContext* const context =
      bindings::MakeGarbageCollected<TreeScopeEventContext>(*root);
  tree_scope_event_contexts_.push_back(context);
  // A tree inside another sees the target that the outer one sees, if the
  // path has been there; otherwise its first node of the path.
  TreeScopeEventContext* const parent =
      EnsureTreeScopeEventContext(nullptr, ParentTreeScopeOf(*root));
  if (parent && parent->Target()) {
    context->SetTarget(*parent->Target());
  } else if (current_target) {
    context->SetTarget(*current_target);
  }
  return context;
}

void EventPath::CalculateAdjustedTargets() {
  Node* last_root = nullptr;
  TreeScopeEventContext* last_context = nullptr;
  for (size_t i = 0; i < node_event_contexts_.size(); ++i) {
    NodeEventContext* const context = node_event_contexts_[i];
    Node& current = context->GetNode();
    Node& root = context->TreeRoot();
    if (&root != last_root) {
      last_context = EnsureTreeScopeEventContext(&current, &root);
    }
    CHECK(last_context);
    context->SetTreeScopeEventContext(*last_context);
    last_root = &root;
  }
}

void EventPath::CalculateTreeOrder() {
  TreeScopeEventContext* root_tree = nullptr;
  for (size_t i = 0; i < tree_scope_event_contexts_.size(); ++i) {
    TreeScopeEventContext* const context = tree_scope_event_contexts_[i];
    Node* const parent = ParentTreeScopeOf(context->Root());
    if (!parent) {
      CHECK(!root_tree);
      root_tree = context;
      continue;
    }
    TreeScopeEventContext* const parent_context =
        TreeScopeEventContextOf(*parent);
    CHECK(parent_context);
    parent_context->AddChild(*context);
  }
  if (root_tree) {
    root_tree->CalculateTreeOrderAndSetNearestAncestorClosedTree(0, nullptr);
  }
}

void EventPath::AdjustForRelatedTarget(Node& target,
                                       EventTarget* related_target) {
  Node* related_node = related_target ? related_target->ToNode() : nullptr;
  if (!related_node || &target.GetDocument() != &related_node->GetDocument()) {
    return;
  }
  // As CalculatePath() of a pseudo-element begins at the element that it comes
  // from.
  related_node = &event_handling_util::OriginatingNodeOf(*related_node);
  if (related_node->GetPseudoId() != kPseudoIdNone) {
    return;
  }
  // Blink's RetargetRelatedTarget(): the path of an event at the related
  // target gives what each of its trees sees of it.
  RelatedTargetMap map;
  {
    EventPath* const related_path =
        bindings::MakeGarbageCollected<EventPath>(*related_node, nullptr);
    const HeapVector<TreeScopeEventContext>& contexts =
        related_path->tree_scope_event_contexts_;
    for (size_t i = 0; i < contexts.size(); ++i) {
      map.emplace_back(&contexts[i]->Root(), contexts[i]->Target());
    }
  }
  for (size_t i = 0; i < tree_scope_event_contexts_.size(); ++i) {
    TreeScopeEventContext* const context = tree_scope_event_contexts_[i];
    context->SetRelatedTarget(*FindRelatedNode(context->Root(), map));
  }
  // Blink's ShrinkForRelatedTarget().
  const Node& target_root = TreeScopeRootOf(target);
  const Node& related_root = TreeScopeRootOf(*related_node);
  for (size_t i = 0; i < size(); ++i) {
    if (ShouldStopEventPath(*at(i).Target(), *at(i).RelatedTarget(),
                            target_root, related_root)) {
      Shrink(i);
      break;
    }
  }
}

void EventPath::AdjustForReferenceTarget(Node& target, EventTarget* source) {
  if (!IsFeatureEnabled(bindings::RuntimeFeature::kShadowRootReferenceTarget,
                        /*fallback=*/true)) {
    return;
  }
  EventTarget* related_target = source;
  if (Node* const source_node = source ? source->ToNode() : nullptr;
      source_node &&
      &Retarget(TreeScopeRootOf(target), *source_node) == &target) {
    related_target = &target;
  }
  AdjustForRelatedTarget(target, related_target);
}

void EventPath::AdjustForDisabledFormControl() {
  for (size_t i = 0; i < size(); ++i) {
    if (at(i).GetNode().IsDisabledFormControl()) {
      Shrink(i);
      return;
    }
  }
}

// static
Node& EventPath::Retarget(const Node& context_root, Node& target) {
  Node& target_root = TreeScopeRootOf(target);
  if (!target_root.IsShadowRoot()) {
    return target;
  }
  // The trees from each up to the document's, compared from the top: the
  // first of the target's that the context's lacks is the one to leave.
  CPPGC_PLUGIN_IGNORE("Nothing is allocated on the C++ heap meanwhile.")
  std::vector<const Node*> target_roots;
  CPPGC_PLUGIN_IGNORE("Nothing is allocated on the C++ heap meanwhile.")
  std::vector<const Node*> context_roots;
  for (const Node* root = &target_root; root; root = ParentTreeScopeOf(*root)) {
    target_roots.push_back(root);
  }
  for (const Node* root = &context_root; root;
       root = ParentTreeScopeOf(*root)) {
    context_roots.push_back(root);
  }
  auto target_it = target_roots.rbegin();
  auto context_it = context_roots.rbegin();
  while (target_it != target_roots.rend() &&
         context_it != context_roots.rend() && *target_it == *context_it) {
    ++target_it;
    ++context_it;
  }
  // A target that the context's tree holds needs no retargeting.
  if (target_it == target_roots.rend()) {
    return target;
  }
  // The trees of two documents share none: the host of the target's
  // outermost shadow tree, as the DOM Standard's retarget gives, where
  // Blink takes the other document for a shadow root.
  if (!(*target_it)->IsShadowRoot()) {
    return *static_cast<const ShadowRoot*>(
                target_roots[target_roots.size() - 2])
                ->Host();
  }
  return *static_cast<const ShadowRoot*>(*target_it)->Host();
}

void EventPath::Shrink(size_t size) {
  while (node_event_contexts_.size() > size) {
    node_event_contexts_.pop_back();
  }
}

void EventPath::EnsureWindowEventContext() {
  if (!window_event_context_) {
    window_event_context_ = bindings::MakeGarbageCollected<WindowEventContext>(
        *event_, TopNodeEventContext());
  }
}

}  // namespace mitto
