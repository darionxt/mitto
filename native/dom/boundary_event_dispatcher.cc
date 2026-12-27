// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/boundary_event_dispatcher.h"

#include <stddef.h>

#include <algorithm>
#include <string_view>

#include "mitto/dom/document.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"

namespace mitto {
namespace {

using Ancestors = HeapValueVector<cppgc::Member<Node>>;

HTMLFrameOwnerElement* FindFrameOwnerIfNested(
    const Window& possible_outer_window,
    const Window& possible_inner_window) {
  const Frame* const possible_outer_frame = possible_outer_window.GetFrame();
  const Frame* const possible_inner_frame = possible_inner_window.GetFrame();
  if (!possible_outer_frame || !possible_inner_frame) {
    return nullptr;
  }
  const Frame* child_frame = possible_inner_frame;
  while (child_frame && child_frame->Parent() != possible_outer_frame) {
    child_frame = child_frame->Parent();
  }
  if (!child_frame) {
    return nullptr;
  }
  return child_frame->Owner();
}

Ancestors BuildAncestorChain(Node* target) {
  Ancestors ancestors;
  if (!event_handling_util::IsInDocument(target)) {
    return ancestors;
  }
  // Index 0 element in the ancestors arrays will be the corresponding
  // target. So the root of their document will be their last element.
  Node* node = target;
  while (node) {
    ancestors.push_back(node);
    // FlatTreeTraversal's parent of a pseudo-element, which the DOM does not
    // know here.
    node = node->GetPseudoId() == kPseudoIdNone
               ? FlatTreeTraversal::Parent(*node)
               : node->BoxState().parent.Get();
  }
  return ancestors;
}

// Whether one of `ancestors` listens in the capture phase. Their window may do
// so too, but Chrome doesn't ask it.
bool HasCapturingListeners(const Ancestors& ancestors,
                           std::u16string_view type) {
  return std::ranges::any_of(
      ancestors, [&](const cppgc::Member<Node>& ancestor) {
        return ancestor->HasCapturingEventListeners(type);
      });
}

}  // namespace

BoundaryEventDispatcher::BoundaryEventDispatcher(
    std::u16string_view over_event,
    std::u16string_view out_event,
    std::u16string_view enter_event,
    std::u16string_view leave_event)
    : over_event_(over_event),
      out_event_(out_event),
      enter_event_(enter_event),
      leave_event_(leave_event) {}

BoundaryEventDispatcher::~BoundaryEventDispatcher() = default;

void BoundaryEventDispatcher::SendBoundaryEvents(
    Node* exited_target,
    bool original_exited_target_removed,
    Node* entered_target) {
  if (exited_target == entered_target && !original_exited_target_removed) {
    return;
  }

  // An EventTarget must never be exposed to a cross-origin ExecutionContext
  // through `relatedTarget` (e.g. the touch pointer stream is owned by the
  // local-root frame's PointerEventManager, which hit-tests through every
  // same-process child frame).
  // When the contexts have an inner/outer relationship in the frame hierarchy,
  // the event in the outer document uses the frame owner (e.g. iframe) element
  // that lives in that context as its relatedTarget. In other cases (e.g. for
  // the event in the inner document, or sibling/cousin frames), the related
  // target is null.
  if (exited_target && entered_target) {
    const Window* const exited_window =
        exited_target->GetDocument().DefaultView();
    const Window* const entered_window =
        entered_target->GetDocument().DefaultView();
    const bool is_same_origin =
        exited_window && entered_window &&
        (exited_window == entered_window ||
         (Window::CanAccess(*exited_window, *entered_window) &&
          Window::CanAccess(*entered_window, *exited_window)));
    if (!is_same_origin) {
      const bool has_windows = exited_window && entered_window;
      Node* const exited_related_target =
          has_windows ? FindFrameOwnerIfNested(*exited_window, *entered_window)
                      : nullptr;
      Node* const entered_related_target =
          has_windows ? FindFrameOwnerIfNested(*entered_window, *exited_window)
                      : nullptr;
      SendBoundaryEventsSameOrigin(
          exited_target, original_exited_target_removed, exited_related_target);
      SendBoundaryEventsSameOrigin(entered_related_target,
                                   /*original_exited_target_removed=*/false,
                                   entered_target);
      return;
    }
  }

  SendBoundaryEventsSameOrigin(exited_target, original_exited_target_removed,
                               entered_target);
}

void BoundaryEventDispatcher::SendBoundaryEventsSameOrigin(
    Node* exited_target,
    bool original_exited_target_removed,
    Node* entered_target) {
  if (exited_target == entered_target && !original_exited_target_removed) {
    return;
  }

  // No page sees a pseudo-element. Of one that a listener removed, which comes
  // from no element any more, Blink gives it the object all the same.
  const auto related = [](Node* node) {
    return node && event_handling_util::OriginatingNodeOf(*node)
                           .GetPseudoId() == kPseudoIdNone
               ? node
               : nullptr;
  };

  // Dispatch out event
  if (event_handling_util::IsInDocument(exited_target) &&
      !original_exited_target_removed) {
    Dispatch(*exited_target, related(entered_target), out_event_,
             /*check_for_listener=*/false);
  }

  // Create lists of all exited/entered ancestors, locate the common ancestor.
  //
  // A note on mouseenter and mouseleave: These are non-bubbling events, and
  // they are dispatched if there is a capturing event handler on an ancestor or
  // a normal event handler on the element itself. This special handling is
  // necessary to avoid O(n^2) capturing event handler checks.
  //
  // Note, however, that this optimization can possibly cause some
  // unanswered/missing/redundant mouseenter or mouseleave events in certain
  // contrived eventhandling scenarios, e.g., when:
  // - the mouseleave handler for a node sets the only
  //   capturing-mouseleave-listener in its ancestor, or
  // - DOM mods in any mouseenter/mouseleave handler changes the common ancestor
  //   of exited & entered nodes, etc.
  // We think the spec specifies a "frozen" state to avoid such corner cases
  // (check the discussion on "candidate event listeners" at
  // http://www.w3.org/TR/uievents), but our code below preserves one such
  // behavior from past only to match Firefox and IE behavior.
  const Ancestors exited_ancestors = BuildAncestorChain(exited_target);
  const Ancestors entered_ancestors = BuildAncestorChain(entered_target);
  size_t exited_common_parent_index = exited_ancestors.size();
  size_t entered_common_parent_index = entered_ancestors.size();
  while (exited_common_parent_index > 0 && entered_common_parent_index > 0 &&
         exited_ancestors[exited_common_parent_index - 1] ==
             entered_ancestors[entered_common_parent_index - 1]) {
    --exited_common_parent_index;
    --entered_common_parent_index;
  }

  const bool exited_node_has_capturing_ancestor =
      HasCapturingListeners(exited_ancestors, leave_event_);

  // Dispatch leave events, in child-to-parent order.
  for (size_t i = 0; i < exited_common_parent_index; ++i) {
    Dispatch(*exited_ancestors[i], related(entered_target), leave_event_,
             !exited_node_has_capturing_ancestor);
  }

  // Dispatch over event
  if (event_handling_util::IsInDocument(entered_target)) {
    Dispatch(*entered_target, related(exited_target), over_event_,
             /*check_for_listener=*/false);
  }

  // Defer locating capturing enter listener until /after/ dispatching the leave
  // events because the leave handlers might set a capturing enter handler.
  const bool entered_node_has_capturing_ancestor =
      HasCapturingListeners(entered_ancestors, enter_event_);

  // Dispatch enter events, in parent-to-child order.
  for (size_t i = entered_common_parent_index; i > 0; --i) {
    Dispatch(*entered_ancestors[i - 1], related(exited_target), enter_event_,
             !entered_node_has_capturing_ancestor);
  }
}

}  // namespace mitto
