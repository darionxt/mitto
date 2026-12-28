// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/mouse_wheel_event_manager.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/node.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/dom/wheel_event.h"
#include "mitto/dom/window.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {
namespace {

// SubframeForTargetNode(), which knows of no frame of another process.
Frame* LocalSubframeForTargetNode(const Node* node) {
  Frame* const frame = event_handling_util::SubframeForTargetNode(node);
  return frame && &event_handling_util::LocalRootOf(*frame) != frame ? frame
                                                                     : nullptr;
}

}  // namespace

MouseWheelEventManager::MouseWheelEventManager(Document& document)
    : document_(&document) {}

MouseWheelEventManager::~MouseWheelEventManager() = default;

void MouseWheelEventManager::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(wheel_target_);
}

WebInputEventResult MouseWheelEventManager::HandleWheelEvent(
    const WebMouseWheelEvent& event) {
  if (!document_->GetLayoutView()) {
    return WebInputEventResult::kNotHandled;
  }
  if (event.phase == WebMouseWheelEvent::Phase::kEnded) {
    UpdateWheelTarget(/*wheel_target=*/nullptr);
    return WebInputEventResult::kNotHandled;
  }
  // Find and save the wheel_target_, this target will be used for the rest of
  // the current scrolling sequence.
  if (event.phase == WebMouseWheelEvent::Phase::kBegan || !wheel_target_) {
    UpdateWheelTarget(FindTargetNode(event));
  }

  if (Frame* const subframe = LocalSubframeForTargetNode(wheel_target_.Get())) {
    Document* const document = event_handling_util::DocumentOf(*subframe);
    return document ? document->EnsureEventHandler().HandleWheelEvent(event)
                    : WebInputEventResult::kNotHandled;
  }

  Window* const window =
      wheel_target_ ? wheel_target_->GetDocument().DefaultView() : nullptr;
  if (window) {
    WheelEvent* const dom_event =
        bindings::MakeGarbageCollected<WheelEvent>(event, *window);
    dom_event->SetPlatformTimeStamp(event.time_stamp);
    dom_event->SetTrusted(true);
    const DispatchEventResult result =
        wheel_target_->DispatchEventWithResult(dom_event);
    if (result != DispatchEventResult::kNotCanceled) {
      // Reset the target if the dom event is cancelled to make sure that new
      // targeting happens for the next wheel event.
      UpdateWheelTarget(nullptr);
      return event_handling_util::ToWebInputEventResult(result);
    }
  }
  return WebInputEventResult::kNotHandled;
}

void MouseWheelEventManager::NodeWillBeRemoved(Node& node) {
  if (wheel_target_ &&
      node.IsShadowIncludingInclusiveAncestorOf(
          event_handling_util::OriginatingNodeOf(*wheel_target_))) {
    UpdateWheelTarget(/*wheel_target=*/nullptr);
  }
}

Node* MouseWheelEventManager::FindTargetNode(const WebMouseWheelEvent& event) {
  Node* node = event_handling_util::PerformMouseEventHitTest(
                   *document_,
                   gfx::PointF(gfx::ToFlooredPoint(event.position_in_widget)),
                   HitTestRequest::kReadOnly)
                   .InnerNode();
  // Wheel events should not dispatch to text nodes.
  if (node && node->IsTextNode()) {
    // Find first ancestor that has layout object.
    for (node = FlatTreeTraversal::Parent(*node);
         node && !node->GetLayoutObject();
         node = FlatTreeTraversal::Parent(*node)) {
    }
  }
  return node;
}

void MouseWheelEventManager::UpdateWheelTarget(Node* wheel_target) {
  if (wheel_target_ == wheel_target) {
    return;
  }
  const auto clear_target_of = [](const Frame* frame) {
    const Document* const document =
        frame ? event_handling_util::DocumentOf(*frame) : nullptr;
    if (EventHandler* const event_handler =
            document ? document->ExistingEventHandler() : nullptr) {
      event_handler->GetMouseWheelEventManager().UpdateWheelTarget(nullptr);
    }
  };
  // Clear subframe wheel targets before updating wheel target.
  clear_target_of(LocalSubframeForTargetNode(wheel_target_.Get()));

  wheel_target_ = wheel_target;

  if (!wheel_target_) {
    const Window* const window = document_->DefaultView();
    Frame* const frame = window ? window->GetFrame() : nullptr;
    if (frame && &event_handling_util::LocalRootOf(*frame) != frame) {
      clear_target_of(frame->Parent());
    }
  }
}

}  // namespace mitto
