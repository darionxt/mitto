// Copyright 2026 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/page/scrolling/element_fragment_anchor.cc
// Upstream: third_party/blink/renderer/core/page/scrolling/fragment_anchor.cc

#include "mitto/dom/element_fragment_anchor.h"

#include "base/functional/bind.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/window.h"
#include "mitto/layout/scroll_into_view_util.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// FragmentAnchor::ScrollElementIntoViewWithOptions(), as scrollIntoView()
// without options scrolls, but in no frame around it of another origin.
void ScrollElementIntoView(Element& element) {
  using scroll_into_view_util::LogicalPosition;
  if (!element.GetLayoutObject()) {
    return;
  }
  const auto align = [&element](PhysicalAxis axis) {
    return scroll_into_view_util::ResolveToPhysicalAlignment(
        LogicalPosition::kNearest, LogicalPosition::kStart, axis,
        *element.GetComputedStyle());
  };
  element.ScrollIntoViewNoVisualUpdate(
      {.align_x = align(PhysicalAxis::kHorizontal),
       .align_y = align(PhysicalAxis::kVertical),
       .include_self = false,
       .cross_origin_boundaries = false});
}

}  // namespace

ElementFragmentAnchor::ElementFragmentAnchor(Node& anchor_node)
    : anchor_node_(&anchor_node),
      document_(&anchor_node.GetDocument()),
      needs_focus_(!anchor_node.IsDocumentNode()) {}

ElementFragmentAnchor::~ElementFragmentAnchor() = default;

void ElementFragmentAnchor::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(anchor_node_);
  visitor->Trace(document_);
}

void ElementFragmentAnchor::Installed() {
  // If rendering isn't ready yet, the focus and the scroll come as part of a
  // later frame.
  if (document_->HaveRenderBlockingResourcesLoaded()) {
    ApplyFocusIfNeeded();
  }
  Window* const window = document_->DefaultView();
  if (needs_focus_ && window) {
    window->EnqueueAnimationFrameTask(base::BindOnce(
        [](const cppgc::WeakPersistent<ElementFragmentAnchor>& anchor) {
          if (anchor) {
            anchor->ApplyFocusIfNeeded();
          }
        },
        cppgc::WeakPersistent<ElementFragmentAnchor>(this)));
  }
  needs_invoke_ = true;
}

bool ElementFragmentAnchor::Invoke() {
  if (!anchor_node_) {
    return false;
  }
  // The document keeps this until the focus has been applied.
  if (!needs_invoke_) {
    return needs_focus_;
  }
  if (!document_->HaveRenderBlockingResourcesLoaded()) {
    return true;
  }
  Element* const element_to_scroll =
      anchor_node_->IsElementNode() ? static_cast<Element*>(anchor_node_.Get())
                                    : document_->DocumentElement();
  if (element_to_scroll) {
    ScrollElementIntoView(*element_to_scroll);
  }
  // DidScroll() has cleared it if that scrolled. Document::IsLoadCompleted() is
  // the ready state, so the load event's listeners end it.
  const bool is_load_completed =
      document_->GetReadiness() == Document::Readiness::kComplete;
  needs_invoke_ = !is_load_completed || needs_focus_;
  return needs_invoke_;
}

void ElementFragmentAnchor::DidScroll(ScrollType type) {
  // IsExplicitScrollType(). The page's own scrolls stay as they are.
  if (type != ScrollType::kClamping) {
    needs_invoke_ = false;
  }
}

void ElementFragmentAnchor::ApplyFocusIfNeeded() {
  if (!needs_focus_) {
    return;
  }
  if (!anchor_node_) {
    needs_focus_ = false;
    return;
  }
  if (document_->ApplyFragmentAnchorFocus(*anchor_node_)) {
    needs_focus_ = false;
  }
}

}  // namespace mitto
