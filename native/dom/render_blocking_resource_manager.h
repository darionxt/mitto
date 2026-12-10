// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's render-blocking element set of a document, as Blink's
// RenderBlockingResourceManager keeps it: the link and style elements whose
// style sheets load and the potentially render-blocking scripts, each taken
// only until the body is there, as the document allows adding render-blocking
// elements until then. Removing one that was taken lets the document begin
// rendering, once its body is there and nothing else blocks it.
//
// A Page's document has one when it is an HTML document of a window, as Blink
// makes one then. Font preloads and the elements that links of rel=expect
// wait for, the other things that Blink's holds, are not kept.
//
// Upstream: third_party/blink/renderer/core/loader/render_blocking_resource_manager.h
// Upstream: third_party/blink/renderer/core/loader/render_blocking_resource_manager.cc

#ifndef MITTO_DOM_RENDER_BLOCKING_RESOURCE_MANAGER_H_
#define MITTO_DOM_RENDER_BLOCKING_RESOURCE_MANAGER_H_

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;

class RenderBlockingResourceManager final
    : public cppgc::GarbageCollected<RenderBlockingResourceManager> {
 public:
  explicit RenderBlockingResourceManager(Document& document);
  RenderBlockingResourceManager(const RenderBlockingResourceManager&) = delete;
  RenderBlockingResourceManager& operator=(
      const RenderBlockingResourceManager&) = delete;
  ~RenderBlockingResourceManager();

  void Trace(cppgc::Visitor* visitor) const;

  bool HasRenderBlockingResources() const {
    return HasNonFontRenderBlockingResources();
  }
  bool HasNonFontRenderBlockingResources() const;
  bool HasPendingStylesheets() const;

  // Whether the style sheet that `owner`, a link or a style element, loads is
  // taken as one that blocks rendering, which it is before the body.
  bool AddPendingStylesheet(Element& owner);
  // Whether the style sheet of `owner` blocked rendering, which then no
  // longer waits for it.
  bool RemovePendingStylesheet(const Element& owner);

  void AddPendingScript(Element& script);
  void RemovePendingScript(const Element& script);

 private:
  void RenderBlockingResourceUnblocked();

  // The elements that block rendering, of which Blink keeps hash sets of weak
  // members: each at most once, and none that the collector took.
  WeakHeapVector<Element> pending_stylesheet_owner_nodes_;
  WeakHeapVector<Element> pending_scripts_;
  const cppgc::Member<Document> document_;
};

}  // namespace mitto

#endif  // MITTO_DOM_RENDER_BLOCKING_RESOURCE_MANAGER_H_
