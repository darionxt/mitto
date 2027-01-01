// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/render_blocking_resource_manager.h"

#include <stddef.h>

#include <string>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// Whether `items` holds `node`, and so whether Blink's set would. Nothing here
// allocates, so the collector cannot run while it reads.
template <typename T>
bool HoldsNode(const WeakHeapVector<T>& items, const T& node) {
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i] == &node) {
      return true;
    }
  }
  return false;
}

// Whether `items` holds a node that the collector has not taken, as Blink's set
// of weak members drops those.
template <typename T>
bool HoldsAny(const WeakHeapVector<T>& items) {
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i]) {
      return true;
    }
  }
  return false;
}

// Removes `node` from `items`, with those the collector took, and says whether
// it was there.
template <typename T>
bool RemoveNode(WeakHeapVector<T>& items, const T& node) {
  bool found = false;
  items.EraseIf([&node, &found](const T* item) {
    found |= item == &node;
    return item == &node || !item;
  });
  return found;
}

}  // namespace

RenderBlockingResourceManager::RenderBlockingResourceManager(Document& document)
    : document_(&document) {}

RenderBlockingResourceManager::~RenderBlockingResourceManager() = default;

void RenderBlockingResourceManager::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(pending_stylesheet_owner_nodes_);
  visitor->Trace(pending_scripts_);
  visitor->Trace(pending_font_preloads_);
  visitor->Trace(element_render_blocking_links_);
  visitor->Trace(document_);
}

bool RenderBlockingResourceManager::HasNonFontRenderBlockingResources() const {
  return HoldsAny(pending_stylesheet_owner_nodes_) ||
         HoldsAny(pending_scripts_) ||
         element_render_blocking_links_.HasElement();
}

bool RenderBlockingResourceManager::HasRenderBlockingFonts() const {
  return imperative_font_loading_count_ > 0 || HoldsAny(pending_font_preloads_);
}

bool RenderBlockingResourceManager::HasPendingStylesheets() const {
  return HoldsAny(pending_stylesheet_owner_nodes_);
}

bool RenderBlockingResourceManager::AddPendingStylesheet(Node& owner) {
  if (document_->Body()) {
    return false;
  }
  // One already taken stays taken, as when a link's sheet that a script
  // inserted comes to block scripts too.
  if (!HoldsNode(pending_stylesheet_owner_nodes_, owner)) {
    pending_stylesheet_owner_nodes_.push_back(&owner);
  }
  return true;
}

bool RenderBlockingResourceManager::RemovePendingStylesheet(const Node& owner) {
  if (!RemoveNode(pending_stylesheet_owner_nodes_, owner)) {
    return false;
  }
  RenderBlockingResourceUnblocked();
  return true;
}

void RenderBlockingResourceManager::AddPendingScript(Element& script) {
  // A script that a default policy's src change prepares again while it is
  // prepared is taken once, as Blink's set takes it.
  if (document_->Body() || HoldsNode(pending_scripts_, script)) {
    return;
  }
  pending_scripts_.push_back(&script);
}

void RenderBlockingResourceManager::RemovePendingScript(const Element& script) {
  if (!RemoveNode(pending_scripts_, script)) {
    return;
  }
  RenderBlockingResourceUnblocked();
}

void RenderBlockingResourceManager::AddPendingFontPreload(Element& link) {
  if (font_preload_timer_has_fired_ || document_->Body() ||
      HoldsNode(pending_font_preloads_, link)) {
    return;
  }
  pending_font_preloads_.push_back(&link);
  EnsureStartFontPreloadMaxBlockingTimer();
}

void RenderBlockingResourceManager::RemovePendingFontPreload(
    const Element& link) {
  if (!RemoveNode(pending_font_preloads_, link)) {
    return;
  }
  RenderBlockingResourceUnblocked();
}

void RenderBlockingResourceManager::AddPendingParsingElementLink(
    const std::u16string& id,
    HTMLLinkElement& link) {
  // We can only add resources until the body element is parsed.
  // Also we need a valid id.
  if (document_->Body() || id.empty()) {
    return;
  }
  element_render_blocking_links_.AddLinkWithTargetElement(id, link);
  document_->SetHasRenderBlockingExpectLinkElements(true);
}

void RenderBlockingResourceManager::RemovePendingParsingElement(
    const std::u16string& id,
    const Element& element) {
  if (element.IsInShadowTree() || !element.IsConnected()) {
    return;
  }
  if (element_render_blocking_links_.RemoveTargetElement(id)) {
    OnRenderBlockingElementLinkEmpty();
  }
}

void RenderBlockingResourceManager::RemovePendingParsingElementLink(
    const std::u16string& id,
    const HTMLLinkElement& link) {
  if (element_render_blocking_links_.RemoveLinkWithTargetElement(id, link)) {
    OnRenderBlockingElementLinkEmpty();
  }
}

void RenderBlockingResourceManager::ClearPendingParsingElements() {
  if (!element_render_blocking_links_.HasElement()) {
    return;
  }
  if (Window* const window = document_->DefaultView()) {
    for (const HTMLLinkElement* const link :
         element_render_blocking_links_.Links()) {
      const std::u16string* const href = link->FindAttribute(u"href");
      window->AddConsoleMessage(
          ConsoleLevel::kWarning,
          base::StrCat({"Did not find element expected to be parsed from: "
                        "<link rel=expect href=\"",
                        href ? base::UTF16ToUTF8(*href) : std::string(),
                        "\">"}));
    }
  }
  element_render_blocking_links_.Clear();
  OnRenderBlockingElementLinkEmpty();
}

void RenderBlockingResourceManager::OnRenderBlockingElementLinkEmpty() {
  document_->SetHasRenderBlockingExpectLinkElements(false);
  RenderBlockingResourceUnblocked();
}

void RenderBlockingResourceManager::WillInsertDocumentBody() {
  if (!HasNonFontRenderBlockingResources() && HasRenderBlockingFonts()) {
    EnsureStartFontPreloadMaxFCPDelayTimer();
  }
}

class RenderBlockingResourceManager::ImperativeFontLoadFinishedCallback final
    : public cppgc::GarbageCollected<ImperativeFontLoadFinishedCallback>,
      public FontFace::LoadFontCallback {
 public:
  explicit ImperativeFontLoadFinishedCallback(
      RenderBlockingResourceManager& manager)
      : manager_(&manager) {}
  ImperativeFontLoadFinishedCallback(
      const ImperativeFontLoadFinishedCallback&) = delete;
  ImperativeFontLoadFinishedCallback& operator=(
      const ImperativeFontLoadFinishedCallback&) = delete;

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(manager_);
  }

 private:
  void NotifyLoaded(FontFace& font_face) override {
    manager_->RemoveImperativeFontLoading();
  }
  void NotifyError(FontFace& font_face) override {
    manager_->RemoveImperativeFontLoading();
  }

  const cppgc::Member<RenderBlockingResourceManager> manager_;
};

void RenderBlockingResourceManager::AddImperativeFontLoading(
    FontFace& font_face) {
  if (font_face.GetLoadStatus() != FontFace::LoadStatus::kLoading ||
      font_preload_timer_has_fired_ || document_->Body()) {
    return;
  }
  font_face.AddCallback(
      *bindings::MakeGarbageCollected<ImperativeFontLoadFinishedCallback>(
          *this));
  ++imperative_font_loading_count_;
  EnsureStartFontPreloadMaxBlockingTimer();
}

void RenderBlockingResourceManager::RemoveImperativeFontLoading() {
  if (font_preload_timer_has_fired_) {
    return;
  }
  DCHECK(imperative_font_loading_count_);
  --imperative_font_loading_count_;
  RenderBlockingResourceUnblocked();
}

void RenderBlockingResourceManager::RenderBlockingResourceUnblocked() {
  document_->RenderBlockingResourceUnblocked();
  if (!HasNonFontRenderBlockingResources() && HasRenderBlockingFonts() &&
      document_->Body()) {
    EnsureStartFontPreloadMaxFCPDelayTimer();
  }
}

void RenderBlockingResourceManager::EnsureStartFontPreloadMaxBlockingTimer() {
  if (font_preload_timer_has_fired_ ||
      font_preload_max_blocking_timer_started_) {
    return;
  }
  Window* const window = document_->DefaultView();
  if (!window) {
    return;
  }
  // DocumentLoader::RemainingTimeToRenderBlockingFontMaxBlockingTime().
  static constexpr base::TimeDelta kMaxBlockingTimeForRenderBlockingFonts =
      base::Milliseconds(1500);
  const base::TimeTicks max_blocking_time =
      window->GetDocumentLoadTiming().navigation_start +
      kMaxBlockingTimeForRenderBlockingFonts;
  const base::TimeTicks now = base::TimeTicks::Now();
  font_preload_max_blocking_timer_started_ = StartFontPreloadingTimer(
      now < max_blocking_time ? max_blocking_time - now : base::TimeDelta());
}

void RenderBlockingResourceManager::EnsureStartFontPreloadMaxFCPDelayTimer() {
  if (font_preload_timer_has_fired_ ||
      font_preload_max_fcp_delay_timer_started_) {
    return;
  }
  static constexpr base::TimeDelta kMaxFCPDelay = base::Milliseconds(100);
  font_preload_max_fcp_delay_timer_started_ =
      StartFontPreloadingTimer(kMaxFCPDelay);
}

bool RenderBlockingResourceManager::StartFontPreloadingTimer(
    base::TimeDelta delay) {
  Window* const window = document_->DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return false;
  }
  tasks->PostDelayedTask(
      TaskType::kInternalFrameLifecycleControl,
      base::BindOnce(
          [](const cppgc::WeakPersistent<RenderBlockingResourceManager>&
                 manager) {
            if (manager) {
              manager->FontPreloadingTimerFired();
            }
          },
          cppgc::WeakPersistent<RenderBlockingResourceManager>(this)),
      delay);
  return true;
}

void RenderBlockingResourceManager::FontPreloadingTimerFired() {
  if (font_preload_timer_has_fired_) {
    return;
  }
  font_preload_timer_has_fired_ = true;
  pending_font_preloads_.clear();
  imperative_font_loading_count_ = 0;
  document_->RenderBlockingResourceUnblocked();
}

}  // namespace mitto
