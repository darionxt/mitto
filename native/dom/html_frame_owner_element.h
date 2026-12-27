// Copyright (C) 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Ericsson AB. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An element that holds a frame, `iframe` or `frame`, as Blink's
// HTMLFrameOwnerElement and HTMLFrameElementBase have it: once it is in a
// document that has a frame, it makes a child frame of that frame, named by
// its name, and navigates it to its src, or to about:blank; a change of its src
// navigates the frame again; and once it leaves the document, the frame goes.
// Its load event fires once its frame's window's has. An iframe keeps its csp
// attribute as HTMLIFrameElement checks it.
//
// Upstream: third_party/blink/renderer/core/css/style_engine.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_owner_element.cc
// Upstream: third_party/blink/renderer/core/html/html_frame_element_base.cc
// Upstream: third_party/blink/renderer/core/html/html_iframe_element.cc
// Upstream: third_party/blink/renderer/platform/network/content_security_policy_parsers.cc

#ifndef MITTO_DOM_HTML_FRAME_OWNER_ELEMENT_H_
#define MITTO_DOM_HTML_FRAME_OWNER_ELEMENT_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/permissions_policy_state.h"
#include "mitto/dom/sandbox_flags.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
enum class FetchReferrerPolicy;
class Frame;
class PermissionsPolicy;
class Window;

// Blink's mojom::DeferredFetchPolicy: the quota of fetchLater() that a frame's
// element reserves for its documents, none, the normal 64 KiB or the minimal
// 8 KiB.
enum class DeferredFetchPolicy {
  kDisabled,
  kDeferredFetch,
  kDeferredFetchMinimal
};

// Blink's FrameOwnerElementType: the element that holds a frame, which
// decides the destination of the frame's navigations.
enum class FrameOwnerElementType { kIframe, kFrame, kObject, kEmbed };

class HTMLFrameOwnerElement : public HTMLElement {
 public:
  ~HTMLFrameOwnerElement() override;

  // Which element it is.
  FrameOwnerElementType OwnerType() const;

  // HTMLFrameOwnerElement::RenderFallbackContent(), which Chrome's browser
  // asks of the element whose frame `frame` is, for an object's navigation
  // that failed or whose response's status is not a success: an object shows
  // its fallback content; another element does nothing.
  virtual void RenderFallbackContent(Frame& frame);

  // contentWindow: the window of the element's frame, or null without one.
  Window* ContentWindow() const;
  // contentDocument: the document of the element's frame, if its origin is
  // the current window's, as the HTML Standard's getter and Blink's
  // [CheckSecurity=ReturnValue] check it, and otherwise null.
  mitto::Document* ContentDocument() const;
  // getSVGDocument() of an embed, an iframe or an object: contentDocument,
  // if it is an SVG document, as Blink's IsSVGDocument() says of one that an
  // image/svg+xml response made.
  mitto::Document* GetSVGDocument() const;

  // Element's: every element that holds a frame can have the focus, as
  // Blink's HTMLFrameElementBase and HTMLPlugInElement say, and sequential
  // navigation reaches it while it has a frame. Focusing an iframe or a frame
  // focuses its frame, and the frame loses the focus with it, if it still
  // has it.
  FocusableState SupportsFocus() const override;
  bool IsKeyboardFocusable() const override;
  void SetFocused(bool now_focused, FocusType focus_type) override;

  // What the Page uses.
  //
  // The element's frame, or null.
  Frame* ContentFrame() const { return content_frame_; }
  // What its sandbox attribute withholds from the documents that its frame
  // navigates to, which is an iframe's alone.
  SandboxFlags GetSandboxFlags() const { return sandbox_flags_; }
  // Whether it is an iframe whose credentialless attribute makes the documents
  // that its frame navigates to credentialless.
  bool IsCredentialless() const { return credentialless_; }
  // An iframe's csp attribute, the policy that it requires the documents that
  // its frame navigates to to enforce, or nullopt for none or for a value that
  // Blink refuses.
  const std::optional<std::u16string>& RequiredCsp() const {
    return required_csp_;
  }
  // What it lets a document that its frame navigates to inherit of its own
  // document's permissions policy, which an iframe's allow says.
  const ParsedPolicy& GetContainerPolicy() const { return container_policy_; }
  // iframe.featurePolicy.
  PermissionsPolicy* FeaturePolicy();
  // LayoutEmbeddedContent::UpdateGeometry(): gives the viewport of its frame
  // the size of the element's box, which is laid out. Without a box, the frame
  // keeps the size that it has, which is none if it never had another.
  void UpdateFrameGeometry();
  // The LayoutZoomFactor() of its frame: the effective zoom of the last style
  // that gave the element a box, and its document's before the first.
  float FrameZoom() const { return frame_zoom_; }
  // Brings FrameZoom() to what it is in Blink by now, whose frames update the
  // element's style, as does what WillTakeFrameZoom() is called for.
  void UpdateFrameZoom();
  // Blink updates the element's style here, and with it the frame's zoom. A
  // Page does so once something asks for that.
  void WillTakeFrameZoom() { is_frame_zoom_outdated_ = true; }
  // The size of its box's frame, in layout's pixels, or nullopt without a box
  // or before the box is laid out.
  std::optional<gfx::Size> LaidOutFrameSize() const;
  // The frame goes, as its documents have unloaded: the element holds none.
  void ClearContentFrame() { content_frame_ = nullptr; }
  // FrameOwner::MarginWidth() and MarginHeight(): what the marginwidth and
  // marginheight of an iframe or a frame element give the body element of the
  // frame's documents, or -1.
  int32_t MarginWidth() const { return margin_width_; }
  int32_t MarginHeight() const { return margin_height_; }
  // FrameOwner::GetPreferredColorScheme(): whether the documents of the frame
  // prefer a dark color scheme, by the last style that the element got. They
  // prefer a light one before the first.
  bool PrefersDark() const { return prefers_dark_; }
  // Whether Chrome's element would have a box by now, which media queries in
  // the frame's documents bring up to date first: its last style gives it one,
  // or the page has drawn a frame since the element got its own or since a
  // change that may have given it a box.
  bool MayHaveBox() const { return may_have_box_; }
  // The quota of fetchLater() that the element reserves, as its FramePolicy's
  // deferred_fetch_policy holds it, which a navigation that its frame's
  // parent starts sets and a document of the parent's origin clears.
  DeferredFetchPolicy GetDeferredFetchPolicy() const {
    return deferred_fetch_policy_;
  }
  void SetDeferredFetchPolicy(DeferredFetchPolicy policy) {
    deferred_fetch_policy_ = policy;
  }
  // HTMLFrameOwnerElement::DispatchLoad(): load at the element, once its
  // frame's window's load event has been dispatched.
  void DispatchLoad();
  // HTMLFrameOwnerElement::CancelPendingLazyLoad(): the navigation that a lazy
  // frame waits with goes, as any navigation of its frame takes its place.
  void CancelPendingLazyLoad();
  // HTMLFrameOwnerElement::ShouldLazyLoadChildren(): whether a frame under the
  // element's frame's documents may wait without loading=lazy, which no frame
  // does yet but where Blink's automatic lazy loading would let it.
  bool ShouldLazyLoadChildren() const { return should_lazy_load_children_; }

  void Trace(cppgc::Visitor* visitor) const override;

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void RemovedFrom(Node& insertion_point) override;

  // Element: tells the documents of its frame which color scheme they prefer,
  // the used one of the element, or that of its own document for `normal`.
  void DidRecalcStyle(const ComputedStyle& style) override;

 protected:
  HTMLFrameOwnerElement(mitto::Document& document,
                        const std::u16string& local_name);

  // HTMLFrameOwnerElement::LoadOrRedirectSubframe(), as a plugin element
  // loads what it names: makes the element's frame, named `name`, if it has
  // none, and navigates it to `url`, in place of its entry for
  // `replace_current_item`. Returns whether the navigation started.
  bool LoadOrRedirectSubframe(const GURL& url,
                              std::u16string name,
                              bool replace_current_item);
  // HTMLFrameOwnerElement::DisconnectContentFrame(): the element's frame
  // goes, with its documents.
  void DisconnectContentFrame();
  // HTMLFrameOwnerElement::ParseAttribute() of loading, which any frame's
  // element has: a frame that waits loads now, unless it is still lazy.
  void LoadingAttributeChanged(const std::u16string* new_value);

  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;

 private:
  // HTMLFrameElementBase::ParseAttribute() and HTMLIFrameElement's: src,
  // srcdoc, name, id, sandbox and the margins.
  void ParseFrameAttribute(const QualifiedName& name,
                           const std::u16string* old_value,
                           const std::u16string* new_value);
  // HTMLFrameElementBase::SetMarginWidth() and SetMarginHeight(): the element
  // has that `name` with that value in `margin`, one of its own, and so does
  // the body element of its frame's document.
  void SetMargin(std::u16string_view name, int32_t value, int32_t& margin);
  // The element has a new frame, in a document of `window`.
  void DidCreateFrame(Window& window);
  // Has the element count as one with a box once `window` has drawn a frame,
  // until its next style says that it has none. One that is still hidden then
  // waits for the next change.
  void MayHaveBoxAfterFrame(Window& window);
  // Does so at the next change of the document's styles.
  void AwaitChangeForBox();
  // Works out the container policy again, as Blink's UpdateContainerPolicy()
  // does when an attribute that it comes from changes and before each load.
  void UpdateContainerPolicy();
  // The origin of the document that its frame is to show.
  url::Origin OriginForPermissionsPolicy() const;
  // What that document's permissions policy would allow.
  std::unique_ptr<PermissionsPolicyState> FrameState(Window& window) const;
  // HTMLFrameElementBase::SetLocation(): the URL the frame is to show, which
  // it navigates to now if the element is connected.
  void SetLocation(std::u16string location);
  // HTMLFrameElementBase::OpenURL() and
  // HTMLFrameOwnerElement::LoadOrRedirectSubframe(): makes the element's frame
  // if it has none, and navigates it to its URL, about:blank for none.
  void OpenURL();
  // HTMLFrameOwnerElement::LazyLoadIfPossible(): whether the frame's
  // navigation to `url` waits until the frame comes near the viewport, as a
  // frame with loading=lazy does, for an HTTP or HTTPS URL of a document that
  // runs scripts. The navigation that waits takes the place of the frame's
  // entry for `replace_current_item`.
  bool LazyLoadIfPossible(const GURL& url, bool replace_current_item = false);
  // LazyLoadFrameObserver::LoadImmediately(): the navigation that waits goes.
  void LoadLazyFrameImmediately();
  // HTMLFrameOwnerElement::ReferrerPolicyAttribute(): the referrer policy that
  // an iframe's referrerpolicy gives the navigation that it starts, which no
  // other element has.
  FetchReferrerPolicy ReferrerPolicyAttribute() const;
  bool IsLazyLoadPending() const { return lazy_load_url_.has_value(); }
  // Tells the document of the frame of a change, which an SVG document can
  // refuse.
  void SetFrameZoom(float zoom);

  raw_ptr<Frame> content_frame_ = nullptr;
  // The URL the frame is to show, as src or srcdoc gives it, before it is
  // resolved against the document's base URL.
  std::u16string url_;
  // The name the frame gets when the element makes it: its name, or its ID.
  std::u16string frame_name_;
  int32_t margin_width_ = -1;
  int32_t margin_height_ = -1;
  float frame_zoom_ = 1;
  bool is_frame_zoom_outdated_ = false;
  bool prefers_dark_ = false;
  bool may_have_box_ = false;
  // Whether the last style gave it one.
  bool last_style_had_box_ = false;
  // Whether the next change of the document's styles calls for a frame, after
  // which an element without a box may have one.
  bool awaits_change_for_box_ = false;
  SandboxFlags sandbox_flags_ = SandboxFlags::kNone;
  bool credentialless_ = false;
  std::optional<std::u16string> required_csp_;
  ParsedPolicy container_policy_;
  // An iframe's featurePolicy.
  cppgc::Member<PermissionsPolicy> feature_policy_;
  DeferredFetchPolicy deferred_fetch_policy_ = DeferredFetchPolicy::kDisabled;
  // DoesParentAllowLazyLoadingChildren(), then false once the element has
  // lazy loaded its frame or said loading=eager.
  bool should_lazy_load_children_;
  // Whether the element has had a LazyLoadFrameObserver, which a frame that it
  // makes later does not wait for, as Blink keeps the observer.
  bool has_lazy_load_observer_ = false;
  // The URL that the frame's navigation waits with, and the number of the
  // wait, which a later one or a cancel takes the place of.
  std::optional<GURL> lazy_load_url_;
  // Value-initialized, FetchReferrerPolicy::kDefault.
  FetchReferrerPolicy lazy_load_referrer_policy_{};
  bool lazy_load_replace_current_item_ = false;
  uint64_t lazy_load_number_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FRAME_OWNER_ELEMENT_H_
