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
// It holds the font preloads before the body too, as Blink's does, so that a
// preloaded font has a chance to be used by the first frame, though for a
// short time only: at most until 1500 ms after the navigation started, and
// once the body is there and nothing but fonts block rendering, at most 100
// ms more.
//
// And the links of rel=expect with blocking=render, which wait for an element
// whose ID their URL's fragment names to be parsed, past the body too, until
// the parser is about to stop.
//
// A Page's document has one when it is an HTML document of a window, as Blink
// makes one then. The fonts that FontFace loads, which come with M9, the other
// thing that Blink's holds, are not kept.
//
// Upstream: third_party/blink/renderer/core/loader/render_blocking_resource_manager.h
// Upstream: third_party/blink/renderer/core/loader/render_blocking_resource_manager.cc

#ifndef MITTO_DOM_RENDER_BLOCKING_RESOURCE_MANAGER_H_
#define MITTO_DOM_RENDER_BLOCKING_RESOURCE_MANAGER_H_

#include <stddef.h>

#include <string>

#include "base/time/time.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/render_blocking_element_link_map.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class FontFace;
class HTMLLinkElement;
class Node;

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
    return HasNonFontRenderBlockingResources() || HasRenderBlockingFonts();
  }
  bool HasNonFontRenderBlockingResources() const;
  bool HasRenderBlockingFonts() const;
  bool HasPendingStylesheets() const;

  // As the parser inserts the body: if only fonts block rendering, they block
  // it for 100 ms more at most.
  void WillInsertDocumentBody();

  // Whether the style sheet that `owner`, a link, a style element or a
  // processing instruction, loads is taken as one that blocks rendering, which
  // it is before the body.
  bool AddPendingStylesheet(Node& owner);
  // Whether the style sheet of `owner` blocked rendering, which then no
  // longer waits for it.
  bool RemovePendingStylesheet(const Node& owner);

  void AddPendingScript(Element& script);
  void RemovePendingScript(const Element& script);

  // The font that `link`, of rel=preload and as=font, preloads, which blocks
  // rendering until it has loaded or failed, or the link lets it go, if it
  // starts before the body and before either cap has passed.
  void AddPendingFontPreload(Element& link);
  void RemovePendingFontPreload(const Element& link);

  // The same for `font_face`, if it loads, which a script asked for by its
  // load() or by document.fonts.load().
  void AddImperativeFontLoading(FontFace& font_face);

  // AddPendingParsingElementLink(): `link`, of rel=expect, waits for an
  // element of `id` to be parsed, if `id` is not empty and the body is not
  // there yet.
  void AddPendingParsingElementLink(const std::u16string& id,
                                    HTMLLinkElement& link);
  // RemovePendingParsingElement(): an element of `id` or the name `id` has
  // been parsed, so the links that wait for it wait no more, if `element` is
  // in the document's tree and not in a shadow tree, as only those are what
  // a URL's fragment can indicate.
  void RemovePendingParsingElement(const std::u16string& id,
                                   const Element& element);
  void RemovePendingParsingElementLink(const std::u16string& id,
                                       const HTMLLinkElement& link);
  // ClearPendingParsingElements(): as the parser is about to stop, the links
  // that still wait wait no more, each with Chrome's console warning.
  void ClearPendingParsingElements();

 private:
  class ImperativeFontLoadFinishedCallback;

  void RemoveImperativeFontLoading();

  // OnRenderBlockingElementLinkEmpty(): no link of rel=expect waits any more.
  void OnRenderBlockingElementLinkEmpty();
  void RenderBlockingResourceUnblocked();
  // The timers, each started once: one until 1500 ms after the navigation
  // started, and one of 100 ms. The first to fire lets every font go, and no
  // font blocks rendering after that.
  void EnsureStartFontPreloadMaxBlockingTimer();
  void EnsureStartFontPreloadMaxFCPDelayTimer();
  // Whether FontPreloadingTimerFired() is to run once `delay` has passed,
  // which it does unless the collector has taken the manager by then, as it
  // may once its document has gone though the window's tasks go on. It is
  // not without a window to run it.
  bool StartFontPreloadingTimer(base::TimeDelta delay);
  void FontPreloadingTimerFired();

  // The nodes that block rendering, of which Blink keeps hash sets of weak
  // members: each at most once, and none that the collector took.
  WeakHeapVector<Node> pending_stylesheet_owner_nodes_;
  WeakHeapVector<Element> pending_scripts_;
  WeakHeapVector<Element> pending_font_preloads_;
  size_t imperative_font_loading_count_ = 0;
  RenderBlockingElementLinkMap element_render_blocking_links_;
  const cppgc::Member<Document> document_;
  bool font_preload_max_blocking_timer_started_ = false;
  bool font_preload_max_fcp_delay_timer_started_ = false;
  bool font_preload_timer_has_fired_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_RENDER_BLOCKING_RESOURCE_MANAGER_H_
