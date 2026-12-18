// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011 Google Inc. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2009 Rob Buis (rwlbuis@gmail.com)
// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.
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
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The link element, which preloads what rel=preload names through its
// document's ResourceFetcher, and the module script that rel=modulepreload
// names through its window's module map, as Blink's LinkLoader and
// PreloadHelper do, and loads the style sheet that rel=stylesheet names, as
// Blink's LinkStyle does, with its imports, holding back scripts, rendering
// or the parser as the sheet's place says, and fires load or error at the
// link once that ends. Icons, prefetch and the network hints are later work
// of #284.
//
// Upstream: third_party/blink/renderer/core/html/html_link_element.h
// Upstream: third_party/blink/renderer/core/html/html_link_element.cc
// Upstream: third_party/blink/renderer/core/html/link_rel_attribute.cc
// Upstream: third_party/blink/renderer/core/html/link_style.cc
// Upstream: third_party/blink/renderer/core/css/pending_sheet_type.cc
// Upstream: third_party/blink/renderer/core/loader/link_loader.cc
// Upstream: third_party/blink/renderer/core/loader/preload_helper.cc
// Upstream: third_party/blink/renderer/core/loader/pending_link_preload.cc
// Upstream: third_party/blink/renderer/core/loader/resource/css_style_sheet_resource.cc
// Upstream: third_party/blink/renderer/platform/network/mime/mime_type_registry.cc

#ifndef MITTO_DOM_HTML_LINK_ELEMENT_H_
#define MITTO_DOM_HTML_LINK_ELEMENT_H_

#include <cstdint>
#include <optional>
#include <string>

#include "mitto/dom/document.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/modulator.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/style_sheet_contents.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class CSSStyleSheet;
class Window;

// Blink's LinkRelAttribute: the link types of rel, in any case.
struct LinkRelAttribute {
  explicit LinkRelAttribute(std::u16string_view rel);

  bool is_style_sheet = false;
  bool is_alternate = false;
  bool is_icon = false;
  // apple-touch-icon or apple-touch-icon-precomposed, an icon of a touch
  // type, which Chrome's favicon service does not ask for.
  bool is_touch_icon = false;
  // Of those, apple-touch-icon-precomposed, an icon type of its own.
  bool is_touch_precomposed_icon = false;
  bool is_link_prefetch = false;
  bool is_dns_prefetch = false;
  bool is_preconnect = false;
  bool is_link_preload = false;
  bool is_module_preload = false;
  bool is_expect = false;
};

class HTMLLinkElement final : public HTMLElement,
                              public ResourceClient,
                              public StyleSheetOwner {
 public:
  static HTMLLinkElement* Create(Document& document);

  explicit HTMLLinkElement(Document& document);
  ~HTMLLinkElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: its sheet, once it has come, and its token
  // lists, of the link types and the blocking tokens that Blink supports; sizes
  // supports none.
  CSSStyleSheet* Sheet() const { return sheet_.Get(); }
  DOMTokenList* RelList() {
    return EnsureTokenList(u"rel", DOMTokenList::SupportedTokens::kRel);
  }
  DOMTokenList* Sizes() {
    return EnsureTokenList(u"sizes", DOMTokenList::SupportedTokens::kNone);
  }
  DOMTokenList* Blocking() {
    return EnsureTokenList(u"blocking",
                           DOMTokenList::SupportedTokens::kBlocking);
  }

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

  // ResourceClient:
  void NotifyFinished(Resource& resource) override;
  // StyleSheetOwner:
  bool SheetLoaded(bool error) override;
  void SetToPendingState() override;
  void DidLoadImportOfCopy() override;

  // Whether a script took its disabled attribute away, which lets its sheet
  // apply whatever its title.
  bool IsEnabledViaScript() const {
    return disabled_state_ == DisabledState::kEnabledViaScript;
  }
  // StyleSheetCandidate::IsEnabledAndLoading(): its document has no such sheet
  // until the sheet and its imports have come.
  bool IsEnabledAndLoading() const {
    return disabled_state_ != DisabledState::kDisabled && StyleSheetIsLoading();
  }

  // The parser made it, which makes its style sheet block scripts.
  void SetCreatedByParser() { created_by_parser_ = true; }
  // The parser has put the link in, as a self-closing element, so that a
  // later change of it is no longer the parser's, as Blink's
  // FinishParsingChildren() has it.
  void FinishParsingChildren() {
    created_by_parser_ = false;
    created_by_xml_parser_ = false;
  }
  // The XML parser made the link, as Blink's CreateElementFlags::ByParser()
  // marks it, which a preload's parser metadata takes until its end tag,
  // though its sheet blocks nothing, as that parser does not wait for style
  // sheets.
  void SetCreatedByXmlParser() { created_by_xml_parser_ = true; }

 private:
  class ModulePreloadClient;

  // LinkStyle's disabled state: unset until the disabled attribute comes or
  // goes.
  enum class DisabledState { kUnset, kEnabledViaScript, kDisabled };

  // LinkStyle::LoadStylesheetIfNeeded(): fetches the style sheet that the
  // link names, or returns false if it names none.
  bool LoadStylesheetIfNeeded();
  // LinkStyle::NotifyFinished().
  void StyleSheetFinished(Resource& resource);
  // LinkStyle::SetSheetTitle(): the title of its sheet, and of the preferred
  // set of sheets if that has none yet.
  void SetSheetTitle(const std::u16string& title);
  // LinkStyle::SetDisabledState().
  void SetDisabledState(bool disabled);
  // Whether its sheet, or an import of it, still loads.
  bool StyleSheetIsLoading() const;
  // Lets go of its sheet, which tells it nothing more.
  void ClearSheet();
  // An alternate sheet that no script has enabled, which loads lazily and
  // holds nothing back.
  bool IsAlternate() const;
  // A blocking=render link, or a style sheet's that the parser made.
  bool IsPotentiallyRenderBlocking() const;
  // BlockingAttribute::HasRenderToken(): whether blocking has the token
  // render.
  bool HasRenderToken() const;
  // LinkStyle's pending sheet, which the document counts.
  void AddPendingSheet(Document::PendingSheetType type);
  void RemovePendingSheet();
  // HTMLLinkElement::ScheduleEvent(): load or error at the link from a task,
  // which holds the load event back.
  void ScheduleEvent(bool loaded);

  // HTMLLinkElement::Process(): loads what the link asks for, in place of
  // what it loaded before. A change of media changes nothing of a sheet that
  // has come.
  void Process(bool media_change = false);
  bool ShouldLoadLink() const;
  // LinkLoader::Abort(): lets go of the resource that it waits for, and of
  // an event that a task will fire for one that has ended.
  void Abort();
  // LinkLoader::LoadLink() on a media change: whether the link is a preload
  // that is pending and whose media still matches, which stays.
  bool KeepsPendingPreload() const;
  // PreloadHelper's MediaMatches(): whether the link's media, if it has one,
  // matches the Machine of `window`.
  bool PreloadMediaMatches(Window& window) const;
  // MediaQueryMatches(): whether the link's media matches, as it does for
  // none, or in a document that no window shows.
  bool MediaQueryMatches() const;
  // The links of rel=expect, of HandleExpectBlockingChanges(),
  // HandleExpectHrefChanges() and HandleExpectMediaChanges(): each change of
  // blocking, href or media takes the link out of the elements that the
  // render-blocking element set waits for, or puts it back.
  void HandleExpectHrefChanges(const std::u16string* old_value,
                               const std::u16string* new_value);
  void HandleExpectMediaChanges();
  // ParseSameDocumentIdFromHref(): the ID that `href`, or the link's href for
  // null, names in its URL's fragment, if that URL is the document's but for
  // its fragment, and "" for none.
  std::u16string ParseSameDocumentIdFromHref(const std::u16string* href) const;
  // AddExpectRenderBlockingLinkIfNeeded(): a connected link of rel=expect,
  // whose media matches and whose blocking has render, waits for the element
  // that `href`, or its href for null, names.
  void AddExpectRenderBlockingLinkIfNeeded(const std::u16string* href = nullptr,
                                           bool media_known_to_match = false);
  // RemoveExpectRenderBlockingLink(): a link of rel=expect waits no more for
  // the element that `href`, or its href for null, names.
  void RemoveExpectRenderBlockingLink(const std::u16string* href = nullptr);
  // The same for a link whose rel was expect, whatever it is now.
  void RemovePendingParsingElementLink(const std::u16string* href);
  bool IsExpectLink() const;
  // PreloadHelper::DnsPrefetchIfNeeded() and PreconnectIfNeeded(): the
  // hints that a link of rel dns-prefetch or preconnect gives the Session.
  void HintIfNeeded();
  // PreloadHelper::PreloadIfNeeded().
  Resource* PreloadIfNeeded();
  // PreloadHelper::ModulePreloadIfNeeded(): fetches the single module script
  // that rel=modulepreload names, which tells module_preload_ once it ends.
  void ModulePreloadIfNeeded();
  // LinkLoader::NotifyModuleLoadFinished(), from `client`.
  void ModulePreloadFinished(ModulePreloadClient& client, bool loaded);
  // PreloadHelper::PrefetchIfNeeded(): what a link with rel prefetch asks
  // for, as a request of the kind prefetch, at the lowest priority, which
  // holds nothing back and fires load or error at the link.
  Resource* PrefetchIfNeeded();
  // PendingLinkPreload::UnblockRendering(): the font that the link preloads
  // blocks rendering no more.
  void UnblockRendering();
  // HTMLLinkElement::LinkLoaded() and LinkLoadingErrored().
  void DispatchLinkEvent(bool loaded);

  cppgc::Member<Resource> pending_resource_;
  // What a module preload tells of its module script, until Abort() lets it
  // go, as Blink's PendingLinkPreload does.
  cppgc::Member<ModulePreloadClient> module_preload_;
  // The style sheet's fetch, and once it has come, the sheet with its
  // imports.
  cppgc::Member<Resource> style_resource_;
  cppgc::Member<CSSStyleSheet> sheet_;
  Document::PendingSheetType pending_sheet_type_ =
      Document::PendingSheetType::kNone;
  DisabledState disabled_state_ = DisabledState::kUnset;
  // Whether a script has taken the disabled attribute away.
  bool explicitly_enabled_ = false;
  // Whether the sheet blocks rendering, which its imports' fetches take.
  bool render_blocking_ = false;
  // LinkStyle's loading_: from the sheet's fetch until it has parsed, so that
  // an import that ends during the parse tells the link nothing yet.
  bool loading_ = false;
  bool created_by_parser_ = false;
  bool created_by_xml_parser_ = false;
  // Whether Process() is adding the resource as a client, which hears of a
  // resource that has ended at once.
  bool adding_client_ = false;
  // How many times Abort() has run. A task that fires the event of a
  // resource that had ended fires nothing once it differs, as Blink's
  // PendingLinkPreload::FinishObserver, disposed, hears nothing.
  uint64_t load_generation_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_LINK_ELEMENT_H_
