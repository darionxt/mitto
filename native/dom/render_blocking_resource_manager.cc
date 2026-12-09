// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/render_blocking_resource_manager.h"

#include <stddef.h>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"

namespace mitto {

namespace {

// Whether `items` holds `element`, and so whether Blink's set would. Nothing
// here allocates, so the collector cannot run while it reads.
bool HoldsElement(const WeakHeapVector<Element>& items,
                  const Element& element) {
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i] == &element) {
      return true;
    }
  }
  return false;
}

// Whether `items` holds an element that the collector has not taken, as
// Blink's set of weak members drops those.
bool HoldsAny(const WeakHeapVector<Element>& items) {
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i]) {
      return true;
    }
  }
  return false;
}

// Removes `element` from `items`, with those the collector took, and says
// whether it was there.
bool RemoveElement(WeakHeapVector<Element>& items, const Element& element) {
  bool found = false;
  items.EraseIf([&element, &found](const Element* item) {
    found |= item == &element;
    return item == &element || !item;
  });
  return found;
}

}  // namespace

RenderBlockingResourceManager::RenderBlockingResourceManager(Document& document)
    : document_(&document) {}

RenderBlockingResourceManager::~RenderBlockingResourceManager() = default;

void RenderBlockingResourceManager::Trace(cppgc::Visitor* visitor) const {
  pending_stylesheet_owner_nodes_.Trace(visitor);
  pending_scripts_.Trace(visitor);
  visitor->Trace(document_);
}

bool RenderBlockingResourceManager::HasNonFontRenderBlockingResources() const {
  return HoldsAny(pending_stylesheet_owner_nodes_) ||
         HoldsAny(pending_scripts_);
}

bool RenderBlockingResourceManager::HasPendingStylesheets() const {
  return HoldsAny(pending_stylesheet_owner_nodes_);
}

bool RenderBlockingResourceManager::AddPendingStylesheet(Element& owner) {
  if (document_->Body()) {
    return false;
  }
  // One already taken stays taken, as when a link's sheet that a script
  // inserted comes to block scripts too.
  if (!HoldsElement(pending_stylesheet_owner_nodes_, owner)) {
    pending_stylesheet_owner_nodes_.push_back(&owner);
  }
  return true;
}

bool RenderBlockingResourceManager::RemovePendingStylesheet(
    const Element& owner) {
  if (!RemoveElement(pending_stylesheet_owner_nodes_, owner)) {
    return false;
  }
  RenderBlockingResourceUnblocked();
  return true;
}

void RenderBlockingResourceManager::AddPendingScript(Element& script) {
  // A script that a default policy's src change prepares again while it is
  // prepared is taken once, as Blink's set takes it.
  if (document_->Body() || HoldsElement(pending_scripts_, script)) {
    return;
  }
  pending_scripts_.push_back(&script);
}

void RenderBlockingResourceManager::RemovePendingScript(const Element& script) {
  if (!RemoveElement(pending_scripts_, script)) {
    return;
  }
  RenderBlockingResourceUnblocked();
}

void RenderBlockingResourceManager::RenderBlockingResourceUnblocked() {
  document_->RenderBlockingResourceUnblocked();
}

}  // namespace mitto
