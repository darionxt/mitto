// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// The a element, a hyperlink, and the base of it and the area element, which
// share the URL's parts of their href, and ping and follow it when a click
// activates them, as Blink's HTMLAnchorElementBase::HandleClick() does, with
// the parts of it that SVG's a shares.
//
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.h
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.cc
// Upstream: third_party/blink/renderer/core/html/anchor_element_utils.cc
// Upstream: third_party/blink/renderer/core/loader/ping_loader.cc

#ifndef MITTO_DOM_HTML_ANCHOR_ELEMENT_H_
#define MITTO_DOM_HTML_ANCHOR_ELEMENT_H_

#include <string>
#include <string_view>

#include "mitto/dom/html_element.h"
#include "mitto/dom/url_utils.h"

class GURL;

namespace mitto {

class ResolvedURL;
class Window;
struct WindowFeatures;

// Blink's HTMLAnchorElementBase with its UrlUtils: each part of the URL that
// href resolves to, and each setter, which changes that part and writes the
// URL back into href, as Blink's do.
class HTMLAnchorElementBase : public HTMLElement, public UrlUtils {
 public:
  // The members of HTMLHyperlinkElementUtils that UrlUtils does not have.
  void SetHref(const std::u16string& value);
  // relList, of the link types that Blink's RelList supports.
  DOMTokenList* RelList() {
    return EnsureTokenList(u"rel", DOMTokenList::SupportedTokens::kRel);
  }

  // HTMLElement's: a link with href is draggable by default, focusable, and
  // interactive content.
  bool Draggable() const override;
  int32_t DefaultTabIndex() const override;
  bool IsInteractiveContent() const override;
  // Element's: a link can have the focus, unless it is editable, as long as
  // its style lets it, and sequential navigation reaches it, as Chrome tabs
  // to links.
  FocusableState SupportsFocus() const override;
  FocusableState IsFocusableState() const override;
  bool IsKeyboardFocusable() const override;
  // Node's: a link has activation behaviour, as Blink's has for one with
  // href, which a click that nothing canceled or handled runs before
  // DOMActivate: it follows the link. Without CleanUpActivationBehavior,
  // Blink follows it from the default handler of a click that reaches it
  // instead, whatever the click's activation target is.
  bool HasActivationBehavior() const override;
  void RunActivationBehaviorBeforeDOMActivate(
      Event& event,
      EventDispatchHandlingState* state) override;
  void DefaultEventHandler(Event& event) override;
  // Element's: an editable link, as in an editor, is never :active.
  void SetActive(bool active) override;

  // Element's and Node's: a link of rel=expect that waits for the link's
  // name, as the indicated part of a URL may be an a or area of that name,
  // waits no more as the name changes, as the link goes into the document,
  // and as the parser puts in all of its children.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;

 protected:
  HTMLAnchorElementBase(Document& document, const std::u16string& local_name);

  void AfterFinishParsingChildren() override;

 private:
  // UrlUtils's: the URL that href resolves to, null without href or for one
  // that does not resolve, Blink's Url(); SetUrl() writes a URL into href, and
  // Input() is the attribute itself.
  ResolvedURL Url() const override;
  void SetUrl(const ResolvedURL& url) override;
  std::u16string Input() const override;
  // Whether `event` follows the link: a click of a mouse event at a live link.
  bool IsLinkClick(const Event& event) const;
  // Whether it can be followed: it has href and is not editable, since a click
  // on a link in an editor puts the caret there.
  bool IsLiveLink() const;
  // HandleClick(): pings what the ping attribute names, and follows the link
  // that a click activated.
  void HandleClick(Event& event);
};

// What Blink's AnchorElementUtils does for a link that a click follows, an
// a's, an area's or an SVG a's.
//
// SendPings(): sends a ping to each URL of the link's ping attribute, which
// says that the link to `destination`, the text of its URL, was followed in
// `window`.
void SendLinkPings(const Element& link,
                   Window& window,
                   const std::string& destination);
// HandleDownloadAttribute(): whether the link's download attribute takes the
// place of its navigation to `url` in `window`.
bool LinkDownloads(const Element& link, const Window& window, const GURL& url);
// HandleRelAttribute(), and FormSubmission::Create()'s copy of it for a form:
// what the rel of `element`, a link or a form, asks of a window that its
// navigation to `target`, a target that CleanNavigationTarget() has cleaned,
// opens. noreferrer sends no referrer and takes no opener, noopener takes
// none, and neither does _blank, unless rel has opener.
WindowFeatures RelWindowFeatures(const Element& element,
                                 std::u16string_view target);
// The frame that `target` names navigates to `url`, with the link's rel, as
// FindOrCreateFrameForNavigation() finds it, or a new window opens for it, or
// the new tab or window that the modifier keys or the button of `event`, the
// click, ask for (navigation_policy.h), either with the user's activation or
// where the Session allows pop-ups.
void FollowLink(Element& link,
                const GURL& url,
                std::u16string target,
                const Event& event);

class HTMLAnchorElement final : public HTMLAnchorElementBase {
 public:
  static HTMLAnchorElement* Create(Document& document);

  explicit HTMLAnchorElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // text, which Blink's IDL implements as textContent: the descendant text,
  // and Node::SetTextContent() as its setter.
  std::u16string TextContent() const { return DescendantTextContent(); }
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_ANCHOR_ELEMENT_H_
