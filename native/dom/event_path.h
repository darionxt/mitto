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
//
// The path of an event that a node dispatches: the node and its ancestors, and
// then the window of a document, as Blink's EventPath works it out once for
// each dispatch.
//
// The path goes from a host's child to the slot that takes it, and from a
// shadow root to its host, but for an event that is not composed at the root
// of the tree of the node that dispatches it.
//
// Each node of the path belongs to a tree, a TreeScopeEventContext, which
// holds the event's target and related target as the listeners of that tree
// see them, and the path that composedPath() gives them: a node of a shadow
// tree is in its shadow root's, and any other node in its document's, as
// Blink's TreeScope has them. The target a tree sees is the outermost node of
// the path in it, unless a tree that holds it sees one, which then it sees as
// well; composedPath() leaves out the nodes of closed shadow trees that the
// listener's tree is not in.
//
// Upstream: third_party/blink/renderer/core/dom/events/event_path.h
// Upstream: third_party/blink/renderer/core/dom/events/event_path.cc
// Upstream: third_party/blink/renderer/core/dom/events/node_event_context.cc
// Upstream: third_party/blink/renderer/core/dom/events/tree_scope_event_context.cc
// Upstream: third_party/blink/renderer/core/dom/events/window_event_context.cc

#ifndef MITTO_DOM_EVENT_PATH_H_
#define MITTO_DOM_EVENT_PATH_H_

#include <stddef.h>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Event;
class EventPath;
class EventTarget;
class Node;
class Window;

// One tree of the path, and the event's target as its nodes see it.
class TreeScopeEventContext final
    : public cppgc::GarbageCollected<TreeScopeEventContext> {
 public:
  // `root` is the root of the tree: a document, or the root of a tree that is
  // not in one.
  explicit TreeScopeEventContext(Node& root);

  void Trace(cppgc::Visitor* visitor) const;

  Node& Root() const { return *root_; }
  EventTarget* Target() const { return target_.Get(); }
  void SetTarget(EventTarget& target) { target_ = &target; }
  EventTarget* RelatedTarget() const { return related_target_.Get(); }
  void SetRelatedTarget(EventTarget& target) { related_target_ = &target; }

  // What composedPath() gives a listener of this tree: the path's nodes that
  // it may see, then the window, if the path has one.
  HeapValueVector<cppgc::Member<EventTarget>> ComposedPath(
      const EventPath& path) const;

  // Blink's tree of trees: each tree's trees inside it on the path, which
  // number the trees in order, and the innermost closed shadow tree that
  // holds each, or null.
  void AddChild(TreeScopeEventContext& child);
  int CalculateTreeOrderAndSetNearestAncestorClosedTree(
      int order_number,
      TreeScopeEventContext* nearest_ancestor_closed_tree);

 private:
  bool IsInclusiveAncestorOf(const TreeScopeEventContext& other) const {
    return pre_order_ <= other.pre_order_ && other.post_order_ <= post_order_;
  }
  bool IsDescendantOf(const TreeScopeEventContext& other) const {
    return other.pre_order_ < pre_order_ && post_order_ < other.post_order_;
  }
  // Whether a listener of `other` sees the nodes of this tree: those of no
  // closed shadow tree that `other` is not in.
  bool IsUnclosedTreeOf(const TreeScopeEventContext& other) const;

  cppgc::Member<Node> root_;
  cppgc::Member<EventTarget> target_;
  cppgc::Member<EventTarget> related_target_;
  cppgc::Member<TreeScopeEventContext> containing_closed_shadow_tree_;
  HeapVector<TreeScopeEventContext> children_;
  int pre_order_ = -1;
  int post_order_ = -1;
};

// One node of the path: the current target of its listeners, and its tree.
class NodeEventContext final
    : public cppgc::GarbageCollected<NodeEventContext> {
 public:
  // `tree_root` is the root of the node's tree, as TreeScopeRootOf() gives
  // it.
  NodeEventContext(Node& node, Node& tree_root);

  void Trace(cppgc::Visitor* visitor) const;

  Node& GetNode() const { return *node_; }
  Node& TreeRoot() const { return *tree_root_; }
  TreeScopeEventContext& GetTreeScopeEventContext() const {
    return *tree_scope_event_context_;
  }
  void SetTreeScopeEventContext(TreeScopeEventContext& context) {
    tree_scope_event_context_ = &context;
  }
  // The event's target and related target as this node's tree sees them.
  EventTarget* Target() const { return tree_scope_event_context_->Target(); }
  EventTarget* RelatedTarget() const {
    return tree_scope_event_context_->RelatedTarget();
  }
  // Whether the listeners here see the node that dispatches, at the target
  // phase, rather than capturing or bubbling.
  bool CurrentTargetSameAsTarget() const;

  // Sets the event's target, related target and current target for this
  // node, and runs the node's listeners, as Blink's
  // NodeEventContext::HandleLocalEvents() does.
  void HandleLocalEvents(Event& event) const;

 private:
  cppgc::Member<Node> node_;
  cppgc::Member<Node> tree_root_;
  cppgc::Member<TreeScopeEventContext> tree_scope_event_context_;
  const bool invocation_target_in_shadow_tree_;
};

// The window at the end of the path, for an event at a node of a document
// that has one, but for `load`, which Blink never takes to the window, and the
// target and related target that it sees, which stay the event's after the
// dispatch: none for a path whose top is in a shadow tree.
class WindowEventContext final
    : public cppgc::GarbageCollected<WindowEventContext> {
 public:
  WindowEventContext(Event& event, const NodeEventContext& top);

  void Trace(cppgc::Visitor* visitor) const;

  Window* GetWindow() const { return window_.Get(); }
  // The event's target as the window sees it, also after the dispatch.
  EventTarget* Target() const { return target_.Get(); }
  EventTarget* RelatedTarget() const { return related_target_.Get(); }

  // Runs the window's listeners, and returns whether the path has a window.
  bool HandleLocalEvents(Event& event) const;

 private:
  cppgc::Member<Window> window_;
  cppgc::Member<EventTarget> target_;
  cppgc::Member<EventTarget> related_target_;
};

class EventPath final : public cppgc::GarbageCollected<EventPath> {
 public:
  // The path of `event` at `node`, or with no event, the path of an event that
  // is composed, as a related target's.
  EventPath(Node& node, Event* event);

  void Trace(cppgc::Visitor* visitor) const;

  bool IsEmpty() const { return node_event_contexts_.empty(); }
  size_t size() const { return node_event_contexts_.size(); }
  const NodeEventContext& at(size_t index) const {
    return *node_event_contexts_[index];
  }
  const NodeEventContext& TopNodeEventContext() const { return at(size() - 1); }

  // Makes the window's context, once the dispatch starts, as Blink's does.
  void EnsureWindowEventContext();
  const WindowEventContext& GetWindowEventContext() const {
    return *window_event_context_;
  }
  bool HasWindowEventContext() const { return window_event_context_; }

  // The root of the tree that `node` is in, its shadow root's or its
  // document, and of the tree that holds that tree, the tree of the shadow
  // root's host, or null for a document's.
  static Node& TreeScopeRootOf(const Node& node);
  static Node* ParentTreeScopeOf(const Node& root);

  // Blink's AdjustForRelatedTarget(), for an event of an interface with a
  // relatedTarget, before its dispatch at `target`: each tree sees the
  // related target retargeted to it, and the path stops at the first node
  // whose tree sees the target and the related target as the same node,
  // unless they are in the trees of the event's.
  void AdjustForRelatedTarget(Node& target, EventTarget* related_target);
  // Blink's AdjustForReferenceTarget(), with ShadowRootReferenceTarget, for
  // an event whose related target starts as its source: the same, with the
  // target as the related target if the target's tree sees the source as
  // the target.
  void AdjustForReferenceTarget(Node& target, EventTarget* source);

  // Blink's AdjustForDisabledFormControl(), for the buttons of a mouse that a
  // person pressed: the path stops at the first form control that is disabled.
  void AdjustForDisabledFormControl();

  // Blink's TreeScope::Retarget(): `target` as the tree of `context_root`
  // sees it, the host of the outermost shadow tree that holds it and that
  // the context's tree is not in, or `target` itself.
  static Node& Retarget(const Node& context_root, Node& target);

 private:
  // Blink's CalculatePath(): the node and each parent in turn.
  void CalculatePath();
  // Blink's CalculateAdjustedTargets(): each node's tree, and the target that
  // tree sees.
  void CalculateAdjustedTargets();
  // Blink's CalculateTreeOrderAndSetNearestAncestorClosedTree().
  void CalculateTreeOrder();
  TreeScopeEventContext* TreeScopeEventContextOf(const Node& root) const;
  TreeScopeEventContext* EnsureTreeScopeEventContext(Node* current_target,
                                                     Node* root);
  // The path drops its nodes from `size` on.
  void Shrink(size_t size);

  cppgc::Member<Node> node_;
  cppgc::Member<Event> event_;
  HeapVector<NodeEventContext> node_event_contexts_;
  HeapVector<TreeScopeEventContext> tree_scope_event_contexts_;
  cppgc::Member<WindowEventContext> window_event_context_;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_PATH_H_
