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
// The a element, a hyperlink, and the base of it and the area element, which
// share the URL's parts of their href, and ping and follow it when a click
// activates them, as Blink's HTMLAnchorElementBase::HandleClick() does.
//
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.h
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.cc
// Upstream: third_party/blink/renderer/core/html/anchor_element_utils.cc
// Upstream: third_party/blink/renderer/core/loader/ping_loader.cc

#ifndef MITTO_DOM_HTML_ANCHOR_ELEMENT_H_
#define MITTO_DOM_HTML_ANCHOR_ELEMENT_H_

#include <string>

#include "mitto/dom/html_element.h"
#include "mitto/dom/url_utils.h"

class GURL;

namespace mitto {

class ResolvedURL;
class Window;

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

  // HTMLElement's: a link with href is draggable by default, and focusable.
  bool Draggable() const override;
  int32_t DefaultTabIndex() const override;
  // Node's: a link has activation behaviour, as Blink's has for one with
  // href, which a click that nothing canceled or handled runs before
  // DOMActivate: it follows the link.
  bool HasActivationBehavior() const override;
  void RunActivationBehaviorBeforeDOMActivate(
      Event& event,
      EventDispatchHandlingState* state) override;

 protected:
  HTMLAnchorElementBase(Document& document, const std::u16string& local_name);

 private:
  // UrlUtils's: the URL that href resolves to, null without href or for one
  // that does not resolve, Blink's Url(); SetUrl() writes a URL into href, and
  // Input() is the attribute itself.
  ResolvedURL Url() const override;
  void SetUrl(const ResolvedURL& url) override;
  std::u16string Input() const override;
  // HandleClick(): pings what the ping attribute names, and follows the link
  // that a click activated.
  void HandleClick(Event& event);
  // AnchorElementUtils::SendPings(): sends a ping to each URL of the ping
  // attribute, which says that the link to `destination`, the text of its
  // URL, was followed in `window`.
  void SendPings(Window& window, const std::string& destination) const;
  // NavigateToHyperlink(): the frame that the link's target names navigates
  // to `url`. A new window, which only the user's activation opens, does not
  // open.
  void NavigateToHyperlink(const GURL& url);
};

class HTMLAnchorElement final : public HTMLAnchorElementBase {
 public:
  static HTMLAnchorElement* Create(Document& document);

  explicit HTMLAnchorElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // text, which Blink's IDL implements as textContent: the descendant text,
  // which the setter replaces with one Text node.
  std::u16string TextContent() const { return DescendantTextContent(); }
  void SetTextContent(const std::u16string& text);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_ANCHOR_ELEMENT_H_
