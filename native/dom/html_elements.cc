// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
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
// Copyright (C) 2007, 2008, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_elements.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_camera_element.h"
#include "mitto/bindings/v8_html_credential_element.h"
#include "mitto/bindings/v8_html_data_element.h"
#include "mitto/bindings/v8_html_directory_element.h"
#include "mitto/bindings/v8_html_dlist_element.h"
#include "mitto/bindings/v8_html_embed_element.h"
#include "mitto/bindings/v8_html_fenced_frame_element.h"
#include "mitto/bindings/v8_html_font_element.h"
#include "mitto/bindings/v8_html_frame_element.h"
#include "mitto/bindings/v8_html_geolocation_element.h"
#include "mitto/bindings/v8_html_hr_element.h"
#include "mitto/bindings/v8_html_iframe_element.h"
#include "mitto/bindings/v8_html_install_element.h"
#include "mitto/bindings/v8_html_login_element.h"
#include "mitto/bindings/v8_html_map_element.h"
#include "mitto/bindings/v8_html_marquee_element.h"
#include "mitto/bindings/v8_html_menu_bar_element.h"
#include "mitto/bindings/v8_html_menu_element.h"
#include "mitto/bindings/v8_html_menu_item_element.h"
#include "mitto/bindings/v8_html_menu_list_element.h"
#include "mitto/bindings/v8_html_meter_element.h"
#include "mitto/bindings/v8_html_microphone_element.h"
#include "mitto/bindings/v8_html_mod_element.h"
#include "mitto/bindings/v8_html_object_element.h"
#include "mitto/bindings/v8_html_param_element.h"
#include "mitto/bindings/v8_html_persistent_widget_element.h"
#include "mitto/bindings/v8_html_picture_element.h"
#include "mitto/bindings/v8_html_progress_element.h"
#include "mitto/bindings/v8_html_quote_element.h"
#include "mitto/bindings/v8_html_source_element.h"
#include "mitto/bindings/v8_html_sub_menu_element.h"
#include "mitto/bindings/v8_html_table_caption_element.h"
#include "mitto/bindings/v8_html_time_element.h"
#include "mitto/bindings/v8_html_track_element.h"
#include "mitto/bindings/v8_html_user_media_element.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_internals.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_area_element.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_video_element.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/media_query_list_listener.h"
#include "mitto/dom/progress_shadow_element.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
HTMLDListElement* HTMLDListElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLDListElement>(document);
}

HTMLDListElement::HTMLDListElement(Document& document)
    : HTMLElement(document, u"dl") {}

const bindings::WrapperTypeInfo* HTMLDListElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLDListElement::kWrapperTypeInfo;
}

// static
HTMLDataElement* HTMLDataElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLDataElement>(document);
}

HTMLDataElement::HTMLDataElement(Document& document)
    : HTMLElement(document, u"data") {}

const bindings::WrapperTypeInfo* HTMLDataElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLDataElement::kWrapperTypeInfo;
}

// static
HTMLDirectoryElement* HTMLDirectoryElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLDirectoryElement>(document);
}

HTMLDirectoryElement::HTMLDirectoryElement(Document& document)
    : HTMLElement(document, u"dir") {}

const bindings::WrapperTypeInfo* HTMLDirectoryElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLDirectoryElement::kWrapperTypeInfo;
}

// static
HTMLEmbedElement* HTMLEmbedElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLEmbedElement>(document);
}

HTMLEmbedElement::HTMLEmbedElement(Document& document)
    : HTMLPlugInElement(document, u"embed") {}

const bindings::WrapperTypeInfo* HTMLEmbedElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLEmbedElement::kWrapperTypeInfo;
}

Element::NamedItemType HTMLEmbedElement::GetNamedItemType() const {
  return NamedItemType::kName;
}

void HTMLEmbedElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  // Not the src of an iframe's.
  HTMLElement::AttributeChanged(name, old_value, new_value);
  ParseEmbedAttribute(name, new_value);
}

void HTMLEmbedElement::DidCloneAttributes() {
  HTMLElement::DidCloneAttributes();
  for (const Attribute& attribute : attributes()) {
    ParseEmbedAttribute(attribute.name, &attribute.value);
  }
}

void HTMLEmbedElement::ParseEmbedAttribute(const QualifiedName& name,
                                           const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  // A new type has a layout object laid out again, which updates the plugin
  // unless it shows a frame; a new src gets the element a layout object anew,
  // or its first, which does. An image's src goes to its image loader.
  if (name.local_name == u"type") {
    SetServiceType(new_value ? *new_value : std::u16string());
    SetDisposeView();
    if (HasLayoutObject()) {
      SetNeedsPluginUpdate(true);
      SetNeedsLayout();
    }
  } else if (name.local_name == u"code") {
    SetUrl(new_value ? std::u16string(StripHTMLSpaces(*new_value))
                     : std::u16string());
    SetDisposeView();
  } else if (name.local_name == u"loading") {
    LoadingAttributeChanged(new_value);
  } else if (name.local_name == u"src") {
    SetUrl(new_value ? std::u16string(StripHTMLSpaces(*new_value))
                     : std::u16string());
    SetDisposeView();
    if (!HasLayoutObject() || !IsImageType()) {
      SetNeedsPluginUpdate(true);
      ReattachOnPluginChangeIfNeeded(/*require_layout=*/false);
    } else {
      UpdateImageLoader(/*ignore_previous_error=*/true);
    }
  }
}

bool HTMLEmbedElement::LayoutObjectIsNeeded() const {
  return (FindAttribute(u"src") || FindAttribute(u"type")) &&
         HTMLPlugInElement::LayoutObjectIsNeeded();
}

void HTMLEmbedElement::UpdatePluginInternal() {
  SetNeedsPluginUpdate(false);
  if (Url().empty() && ServiceType().empty()) {
    return;
  }
  if (!AllowedToLoadFrameUrl() || !HasLayoutObject()) {
    return;
  }
  OverrideFlashEmbedWithHtml();
  // What fails to load fires nothing at an embed.
  RequestObject();
}

// static
HTMLFontElement* HTMLFontElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLFontElement>(document);
}

HTMLFontElement::HTMLFontElement(Document& document)
    : HTMLElement(document, u"font") {}

const bindings::WrapperTypeInfo* HTMLFontElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLFontElement::kWrapperTypeInfo;
}

// static
HTMLFrameElement* HTMLFrameElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLFrameElement>(document);
}

HTMLFrameElement::HTMLFrameElement(Document& document)
    : HTMLFrameOwnerElement(document, u"frame") {}

const bindings::WrapperTypeInfo* HTMLFrameElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLFrameElement::kWrapperTypeInfo;
}

int32_t HTMLFrameElement::DefaultTabIndex() const {
  return 0;
}

// static
HTMLHRElement* HTMLHRElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLHRElement>(document);
}

HTMLHRElement::HTMLHRElement(Document& document)
    : HTMLElement(document, u"hr") {}

const bindings::WrapperTypeInfo* HTMLHRElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLHRElement::kWrapperTypeInfo;
}

void HTMLHRElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(nearest_ancestor_select_);
}

// Upstream: third_party/blink/renderer/core/html/html_hr_element.cc
Node::InsertionNotificationRequest HTMLHRElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  // UpdateAncestors().
  nearest_ancestor_select_ =
      HTMLSelectElement::WalkAncestorsForRelatedParts(*this).select;
  if (nearest_ancestor_select_) {
    nearest_ancestor_select_->HrInsertedOrRemoved(*this);
  }
  return InsertionNotificationRequest::kInsertionDone;
}

// Upstream: third_party/blink/renderer/core/html/html_hr_element.cc
void HTMLHRElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  HTMLSelectElement* const old_ancestor_select = nearest_ancestor_select_;
  nearest_ancestor_select_ =
      HTMLSelectElement::WalkAncestorsForRelatedParts(*this).select;
  if (old_ancestor_select != nearest_ancestor_select_) {
    // When removing, we can only lose an associated <select>
    CHECK(old_ancestor_select);
    CHECK(!nearest_ancestor_select_);
    old_ancestor_select->HrInsertedOrRemoved(*this);
  }
}

// static
HTMLIFrameElement* HTMLIFrameElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLIFrameElement>(document);
}

HTMLIFrameElement::HTMLIFrameElement(Document& document)
    : HTMLFrameOwnerElement(document, u"iframe") {}

const bindings::WrapperTypeInfo* HTMLIFrameElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLIFrameElement::kWrapperTypeInfo;
}

Element::NamedItemType HTMLIFrameElement::GetNamedItemType() const {
  return NamedItemType::kName;
}

int32_t HTMLIFrameElement::DefaultTabIndex() const {
  return 0;
}

// Upstream: third_party/blink/renderer/core/html/html_map_element.cc

// static
HTMLMapElement* HTMLMapElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMapElement>(document);
}

HTMLMapElement::HTMLMapElement(Document& document)
    : HTMLElement(document, u"map") {}

const bindings::WrapperTypeInfo* HTMLMapElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLMapElement::kWrapperTypeInfo;
}

std::optional<std::u16string_view> HTMLMapElement::GetName() const {
  const std::u16string* const name = FindAttribute(u"name");
  if (!name) {
    return std::nullopt;
  }
  std::u16string_view map_name = *name;
  if (map_name.starts_with(u'#')) {
    map_name.remove_prefix(1);
  }
  return map_name;
}

HTMLAreaElement* HTMLMapElement::AreaForPoint(
    const PhysicalOffset& location,
    const LayoutBox& image_box) const {
  HTMLAreaElement* default_area = nullptr;
  for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (!node->IsElementNode() ||
        !static_cast<Element*>(node)->HasHTMLTagName(u"area")) {
      continue;
    }
    auto* const area = static_cast<HTMLAreaElement*>(node);
    if (area->IsDefault() && !default_area) {
      default_area = area;
    } else if (area->PointInArea(location, image_box)) {
      return area;
    }
  }

  return default_area;
}

// static
HTMLMarqueeElement* HTMLMarqueeElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMarqueeElement>(document);
}

HTMLMarqueeElement::HTMLMarqueeElement(Document& document)
    : HTMLElement(document, u"marquee") {}

const bindings::WrapperTypeInfo* HTMLMarqueeElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLMarqueeElement::kWrapperTypeInfo;
}

// static
HTMLMenuElement* HTMLMenuElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMenuElement>(document);
}

HTMLMenuElement::HTMLMenuElement(Document& document)
    : HTMLElement(document, u"menu") {}

const bindings::WrapperTypeInfo* HTMLMenuElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLMenuElement::kWrapperTypeInfo;
}

// static
HTMLMeterElement* HTMLMeterElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMeterElement>(document);
}

HTMLMeterElement::HTMLMeterElement(Document& document)
    : HTMLElement(document, u"meter"),
      value_(HTMLDivElement::Create(document)) {
  // DidAddUserAgentShadowRoot().
  HTMLDivElement* const inner = HTMLDivElement::Create(document);
  inner->SetShadowPseudoId(kPseudoMeterInnerElement);
  HTMLDivElement* const bar = HTMLDivElement::Create(document);
  bar->SetShadowPseudoId(u"-webkit-meter-bar");
  UpdateValueAppearance();
  bar->ParserAppendChild(value_.Get());
  inner->ParserAppendChild(bar);
  EnsureUserAgentShadowRoot().ParserAppendChild(inner);
}

void HTMLMeterElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(value_);
  HTMLElement::Trace(visitor);
}

const bindings::WrapperTypeInfo* HTMLMeterElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLMeterElement::kWrapperTypeInfo;
}

// static
HTMLModElement* HTMLModElement::Create(Document& document,
                                       const std::u16string& local_name) {
  return bindings::MakeGarbageCollected<HTMLModElement>(document, local_name);
}

HTMLModElement::HTMLModElement(Document& document,
                               const std::u16string& local_name)
    : HTMLElement(document, local_name) {}

const bindings::WrapperTypeInfo* HTMLModElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLModElement::kWrapperTypeInfo;
}

// static
HTMLObjectElement* HTMLObjectElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLObjectElement>(document);
}

HTMLObjectElement::HTMLObjectElement(Document& document)
    : HTMLPlugInElement(document, u"object") {}

const bindings::WrapperTypeInfo* HTMLObjectElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLObjectElement::kWrapperTypeInfo;
}

Element::NamedItemType HTMLObjectElement::GetNamedItemType() const {
  return NamedItemType::kNameOrId;
}

int32_t HTMLObjectElement::DefaultTabIndex() const {
  return 0;
}

void HTMLObjectElement::Trace(cppgc::Visitor* visitor) const {
  HTMLPlugInElement::Trace(visitor);
  ListedElement::Trace(visitor);
}

Element* HTMLObjectElement::FormOwner() const {
  return Form();
}

Node::InsertionNotificationRequest HTMLObjectElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLPlugInElement::InsertedInto(insertion_point);
  ListedElement::InsertedInto(insertion_point);
  return request;
}

void HTMLObjectElement::RemovedFrom(Node& insertion_point) {
  HTMLPlugInElement::RemovedFrom(insertion_point);
  ListedElement::RemovedFrom(insertion_point);
}

void HTMLObjectElement::DidMoveToNewDocument(Document& old_document) {
  ListedElement::DidMoveToNewDocument(old_document);
  HTMLPlugInElement::DidMoveToNewDocument(old_document);
}

void HTMLObjectElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  // Not the src of an iframe's.
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri && name.local_name == u"form") {
    FormAttributeChanged();
  }
  ParseObjectAttribute(name, new_value);
}

void HTMLObjectElement::DidCloneAttributes() {
  HTMLElement::DidCloneAttributes();
  for (const Attribute& attribute : attributes()) {
    ParseObjectAttribute(attribute.name, &attribute.value);
  }
}

void HTMLObjectElement::ParseObjectAttribute(const QualifiedName& name,
                                             const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"type") {
    SetServiceType(new_value ? *new_value : std::u16string());
    ReloadPluginOnAttributeChange(name.local_name);
  } else if (name.local_name == u"data") {
    SetUrl(new_value ? std::u16string(StripHTMLSpaces(*new_value))
                     : std::u16string());
    // An image's data goes to its image loader.
    if (HasLayoutObject() && IsImageType()) {
      SetNeedsPluginUpdate(true);
      UpdateImageLoader(/*ignore_previous_error=*/true);
    } else {
      ReloadPluginOnAttributeChange(name.local_name);
    }
  } else if (name.local_name == u"classid") {
    ReloadPluginOnAttributeChange(name.local_name);
  } else if (name.local_name == u"loading") {
    LoadingAttributeChanged(new_value);
  }
}

void HTMLObjectElement::ReloadPluginOnAttributeChange(
    std::u16string_view name) {
  // The object element's steps run again for a type that neither classid nor
  // data overrides, a data that no classid does, and a classid: the element
  // gets its layout object anew, which updates the plugin. Otherwise the
  // update waits for a layout that finds no frame to show.
  bool needs_invalidation = true;
  if (name == u"type") {
    needs_invalidation = !FindAttribute(u"classid") && !FindAttribute(u"data");
  } else if (name == u"data") {
    needs_invalidation = !FindAttribute(u"classid");
  }
  SetNeedsPluginUpdate(true);
  if (needs_invalidation) {
    ReattachOnPluginChangeIfNeeded(/*require_layout=*/true);
  }
}

void HTMLObjectElement::ChildrenChanged(ChildrenChangeType type,
                                        Node& child,
                                        bool by_parser) {
  HTMLPlugInElement::ChildrenChanged(type, child, by_parser);
  if (IsConnected() && !use_fallback_content_) {
    SetNeedsPluginUpdate(true);
    ReattachOnPluginChangeIfNeeded(/*require_layout=*/true);
  }
}

bool HTMLObjectElement::UsesFallbackContent() const {
  return use_fallback_content_;
}

// Upstream: third_party/blink/renderer/core/html/html_object_element.cc
bool HTMLObjectElement::DidFinishLoading() const {
  if (!IsConnected()) {
    return false;
  }
  if (const Frame* const frame = ContentFrame(); frame && !frame->IsLoading()) {
    return true;
  }
  if (const ImageLoader* const image_loader = GetImageLoader();
      image_loader && !image_loader->HasPendingActivity() && IsImageType()) {
    return true;
  }
  return UsesFallbackContent();
}

void HTMLObjectElement::SetCreatedByParser() {
  has_finished_parsing_children_ = false;
  SetNeedsPluginUpdate(false);
}

void HTMLObjectElement::FinishParsingChildren() {
  has_finished_parsing_children_ = true;
  if (!use_fallback_content_) {
    SetNeedsPluginUpdate(true);
  }
}

bool HTMLObjectElement::HasFallbackContent() const {
  for (const Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsTextNode()) {
      // Text::ContainsOnlyWhitespaceOrEmpty(), whose ASCII white space has a
      // vertical tab.
      if (!base::ContainsOnlyChars(static_cast<const Text*>(child)->Data(),
                                   u" \t\n\v\f\r")) {
        return true;
      }
    } else if (!child->IsElementNode() ||
               !static_cast<const Element*>(child)->HasHTMLTagName(u"param")) {
      return true;
    }
  }
  return false;
}

void HTMLObjectElement::UpdatePluginInternal() {
  SetNeedsPluginUpdate(false);
  if (!has_finished_parsing_children_) {
    DispatchErrorEvent();
    return;
  }
  // A javascript: URL of a frame of another origin fires error and keeps the
  // frame, with no fallback content.
  if (!AllowedToLoadFrameUrl()) {
    DispatchErrorEvent();
    return;
  }
  if (!HasLayoutObject()) {
    return;
  }
  OverrideFlashEmbedWithHtml();
  // HasValidClassId(): a classid, which no plugin of a Page takes, shows the
  // fallback content.
  const std::u16string* const class_id = FindAttribute(u"classid");
  if ((class_id && !class_id->empty()) || !RequestObject()) {
    if (!Url().empty()) {
      DispatchErrorEvent();
    }
    if (HasFallbackContent()) {
      RenderFallbackContent(/*dispatch_error=*/false);
    }
  }
}

void HTMLObjectElement::RenderFallbackContent(Frame& frame) {
  // Only for the frame that the element still holds.
  if (ContentFrame() == &frame) {
    RenderFallbackContent(/*dispatch_error=*/true);
  }
}

void HTMLObjectElement::RenderFallbackContent(bool dispatch_error) {
  if (dispatch_error) {
    DispatchErrorEvent();
  }
  if (use_fallback_content_ || !IsConnected()) {
    return;
  }
  // An image that its loader had, unless it failed to load, says its
  // response's type first: one that is no image's is loaded as the element's
  // type, with the image dropped, from its plugin update after the element
  // gets its layout object anew.
  if (ImageLoader* const loader = GetImageLoader();
      loader && loader->GetContent() &&
      loader->GetContent()->GetStatus() != ResourceStatus::kLoadError) {
    SetServiceType(base::UTF8ToUTF16(loader->GetContent()->MimeType()));
    if (!IsImageType()) {
      loader->ClearImage();
      ReattachSubtree();
      return;
    }
  }
  // The nested browsing context goes with the frame, and the element and
  // what it holds get their layout objects anew, which lays the fallback
  // content out, with the plugin elements in it.
  DisconnectContentFrame();
  use_fallback_content_ = true;
  ReattachSubtree();
}

// static
HTMLParamElement* HTMLParamElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLParamElement>(document);
}

HTMLParamElement::HTMLParamElement(Document& document)
    : HTMLElement(document, u"param") {}

const bindings::WrapperTypeInfo* HTMLParamElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLParamElement::kWrapperTypeInfo;
}

// static
HTMLPictureElement* HTMLPictureElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLPictureElement>(document);
}

HTMLPictureElement::HTMLPictureElement(Document& document)
    : HTMLElement(document, u"picture") {}

const bindings::WrapperTypeInfo* HTMLPictureElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLPictureElement::kWrapperTypeInfo;
}

// Upstream: third_party/blink/renderer/core/html/html_picture_element.cc
void HTMLPictureElement::SourceChanged(ImageSourceChangeType change_type) {
  const ImageLoader::UpdateFromElementBehavior behavior =
      change_type == ImageSourceChangeType::kMedia
          ? ImageLoader::kUpdateSizeChanged
          : ImageLoader::kUpdateNormal;
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"img")) {
      static_cast<HTMLImageElement*>(child)->SelectSourceURL(behavior);
    }
  }
}

void HTMLPictureElement::AddListenerToSourceChildren() {
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"source")) {
      static_cast<HTMLSourceElement*>(child)->AddMediaQueryListListener();
    }
  }
}

void HTMLPictureElement::RemoveListenerFromSourceChildren() {
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"source")) {
      static_cast<HTMLSourceElement*>(child)->RemoveMediaQueryListListener();
    }
  }
}

// static
HTMLProgressElement* HTMLProgressElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLProgressElement>(document);
}

HTMLProgressElement::HTMLProgressElement(Document& document)
    : HTMLElement(document, u"progress"),
      value_(ProgressShadowElement::Create(document)) {
  // DidAddUserAgentShadowRoot().
  ProgressShadowElement* const inner = ProgressShadowElement::Create(document);
  inner->SetShadowPseudoId(u"-webkit-progress-inner-element");
  ProgressShadowElement* const bar = ProgressShadowElement::Create(document);
  bar->SetShadowPseudoId(u"-webkit-progress-bar");
  value_->SetShadowPseudoId(u"-webkit-progress-value");
  UpdateValue();
  bar->ParserAppendChild(value_.Get());
  inner->ParserAppendChild(bar);
  EnsureUserAgentShadowRoot().ParserAppendChild(inner);
}

void HTMLProgressElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(value_);
  HTMLElement::Trace(visitor);
}

const bindings::WrapperTypeInfo* HTMLProgressElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLProgressElement::kWrapperTypeInfo;
}

// static
HTMLQuoteElement* HTMLQuoteElement::Create(Document& document,
                                           const std::u16string& local_name) {
  return bindings::MakeGarbageCollected<HTMLQuoteElement>(document, local_name);
}

HTMLQuoteElement::HTMLQuoteElement(Document& document,
                                   const std::u16string& local_name)
    : HTMLElement(document, local_name) {}

const bindings::WrapperTypeInfo* HTMLQuoteElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLQuoteElement::kWrapperTypeInfo;
}

// static
HTMLSourceElement* HTMLSourceElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLSourceElement>(document);
}

class HTMLSourceElement::Listener final : public MediaQueryListListener {
 public:
  explicit Listener(HTMLSourceElement& element) : element_(&element) {}

  void NotifyMediaQueryChanged() override {
    element_->NotifyMediaQueryChanged();
  }
  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(element_);
    MediaQueryListListener::Trace(visitor);
  }

 private:
  const cppgc::Member<HTMLSourceElement> element_;
};

HTMLSourceElement::HTMLSourceElement(Document& document)
    : HTMLElement(document, u"source"),
      listener_(bindings::MakeGarbageCollected<Listener>(*this)) {}

HTMLSourceElement::~HTMLSourceElement() = default;

void HTMLSourceElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(media_query_list_);
  visitor->Trace(listener_);
  HTMLElement::Trace(visitor);
}

const bindings::WrapperTypeInfo* HTMLSourceElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLSourceElement::kWrapperTypeInfo;
}

// static
HTMLTableCaptionElement* HTMLTableCaptionElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLTableCaptionElement>(document);
}

HTMLTableCaptionElement::HTMLTableCaptionElement(Document& document)
    : HTMLElement(document, u"caption") {}

const bindings::WrapperTypeInfo* HTMLTableCaptionElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLTableCaptionElement::kWrapperTypeInfo;
}

// static
HTMLTimeElement* HTMLTimeElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLTimeElement>(document);
}

HTMLTimeElement::HTMLTimeElement(Document& document)
    : HTMLElement(document, u"time") {}

const bindings::WrapperTypeInfo* HTMLTimeElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLTimeElement::kWrapperTypeInfo;
}

// static
HTMLTrackElement* HTMLTrackElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLTrackElement>(document);
}

HTMLTrackElement::HTMLTrackElement(Document& document)
    : HTMLElement(document, u"track") {}

const bindings::WrapperTypeInfo* HTMLTrackElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLTrackElement::kWrapperTypeInfo;
}

// static
HTMLCameraElement* HTMLCameraElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLCameraElement>(document);
}

HTMLCameraElement::HTMLCameraElement(Document& document)
    : HTMLElement(document, u"camera") {}

const bindings::WrapperTypeInfo* HTMLCameraElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLCameraElement::kWrapperTypeInfo;
}

// static
HTMLCredentialElement* HTMLCredentialElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLCredentialElement>(document);
}

HTMLCredentialElement::HTMLCredentialElement(Document& document)
    : HTMLElement(document, u"credential") {}

const bindings::WrapperTypeInfo* HTMLCredentialElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLCredentialElement::kWrapperTypeInfo;
}

// static
HTMLFencedFrameElement* HTMLFencedFrameElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLFencedFrameElement>(document);
}

HTMLFencedFrameElement::HTMLFencedFrameElement(Document& document)
    : HTMLElement(document, u"fencedframe") {}

const bindings::WrapperTypeInfo* HTMLFencedFrameElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLFencedFrameElement::kWrapperTypeInfo;
}

// static
HTMLGeolocationElement* HTMLGeolocationElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLGeolocationElement>(document);
}

HTMLGeolocationElement::HTMLGeolocationElement(Document& document)
    : HTMLElement(document, u"geolocation") {}

const bindings::WrapperTypeInfo* HTMLGeolocationElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLGeolocationElement::kWrapperTypeInfo;
}

// static
HTMLInstallElement* HTMLInstallElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLInstallElement>(document);
}

HTMLInstallElement::HTMLInstallElement(Document& document)
    : HTMLElement(document, u"install") {}

const bindings::WrapperTypeInfo* HTMLInstallElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLInstallElement::kWrapperTypeInfo;
}

// static
HTMLLoginElement* HTMLLoginElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLLoginElement>(document);
}

HTMLLoginElement::HTMLLoginElement(Document& document)
    : HTMLElement(document, u"login") {}

const bindings::WrapperTypeInfo* HTMLLoginElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLLoginElement::kWrapperTypeInfo;
}

bool HTMLLoginElement::IsInteractiveContent() const {
  return true;
}

// static
HTMLMenuBarElement* HTMLMenuBarElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMenuBarElement>(document);
}

HTMLMenuBarElement::HTMLMenuBarElement(Document& document)
    : HTMLElement(document, u"menubar") {}

const bindings::WrapperTypeInfo* HTMLMenuBarElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLMenuBarElement::kWrapperTypeInfo;
}

// static
HTMLMenuItemElement* HTMLMenuItemElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMenuItemElement>(document);
}

HTMLMenuItemElement::HTMLMenuItemElement(Document& document)
    : HTMLElement(document, u"menuitem") {}

const bindings::WrapperTypeInfo* HTMLMenuItemElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLMenuItemElement::kWrapperTypeInfo;
}

// static
HTMLMenuListElement* HTMLMenuListElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMenuListElement>(document);
}

HTMLMenuListElement::HTMLMenuListElement(Document& document)
    : HTMLElement(document, u"menulist") {}

const bindings::WrapperTypeInfo* HTMLMenuListElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLMenuListElement::kWrapperTypeInfo;
}

// static
HTMLMicrophoneElement* HTMLMicrophoneElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLMicrophoneElement>(document);
}

HTMLMicrophoneElement::HTMLMicrophoneElement(Document& document)
    : HTMLElement(document, u"microphone") {}

const bindings::WrapperTypeInfo* HTMLMicrophoneElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLMicrophoneElement::kWrapperTypeInfo;
}

// static
HTMLPersistentWidgetElement* HTMLPersistentWidgetElement::Create(
    Document& document) {
  return bindings::MakeGarbageCollected<HTMLPersistentWidgetElement>(document);
}

HTMLPersistentWidgetElement::HTMLPersistentWidgetElement(Document& document)
    : HTMLElement(document, u"persistentwidget") {}

const bindings::WrapperTypeInfo*
HTMLPersistentWidgetElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLPersistentWidgetElement::kWrapperTypeInfo;
}

// static
HTMLSubMenuElement* HTMLSubMenuElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLSubMenuElement>(document);
}

HTMLSubMenuElement::HTMLSubMenuElement(Document& document)
    : HTMLElement(document, u"submenu") {}

const bindings::WrapperTypeInfo* HTMLSubMenuElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLSubMenuElement::kWrapperTypeInfo;
}

// static
HTMLUserMediaElement* HTMLUserMediaElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLUserMediaElement>(document);
}

HTMLUserMediaElement::HTMLUserMediaElement(Document& document)
    : HTMLElement(document, u"usermedia") {}

const bindings::WrapperTypeInfo* HTMLUserMediaElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLUserMediaElement::kWrapperTypeInfo;
}

namespace {

constexpr uint32_t kMaxReflectedUnsigned = 0x7fffffff;

// The content attribute's non-negative integer, as Blink's elements parse
// theirs, or `fallback` for one that is missing, does not parse, is 0 when
// `zero_is_default`, or is beyond 2147483647.
uint32_t UnsignedOr(const Element& element,
                    std::u16string_view name,
                    uint32_t fallback,
                    bool zero_is_default) {
  const std::u16string* const value = element.FindAttribute(name);
  const std::optional<uint32_t> number =
      value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt;
  if (!number || *number > kMaxReflectedUnsigned ||
      (zero_is_default && !*number)) {
    return fallback;
  }
  return *number;
}

// SetUnsignedIntegralAttribute() with a default for a value beyond
// 2147483647.
void SetUnsignedOr(Element& element,
                   std::u16string_view name,
                   uint32_t value,
                   uint32_t fallback) {
  element.SetReflectedUnsignedIntegerAttribute(
      name, value > kMaxReflectedUnsigned ? fallback : value);
}

// ParseHTMLFloatingPointNumber() of the content attribute, or `fallback`.
double NumberOr(const Element& element,
                std::u16string_view name,
                double fallback) {
  const std::u16string* const value = element.FindAttribute(name);
  return value ? ParseHTMLFloatingPointNumber(*value).value_or(fallback)
               : fallback;
}

void SetNumber(Element& element, std::u16string_view name, double value) {
  element.SetAttributeWithoutValidation(name, SerializeForNumberType(value));
}

// Makes a part as long as `ratio` of its bar.
void SetInlineSizeInBar(Element& part, double ratio) {
  part.SetInlineStyleProperties(
      base::StrCat({u"inline-size: ", SerializeForNumberType(ratio * 100),
                    u"%; block-size: 100%"}));
}

}  // namespace

// HTMLMeterElement.
//
// Upstream: third_party/blink/renderer/core/html/html_meter_element.cc

double HTMLMeterElement::Min() const {
  return NumberOr(*this, u"min", 0);
}

void HTMLMeterElement::SetMin(double min) {
  SetNumber(*this, u"min", min);
}

double HTMLMeterElement::Max() const {
  const double min = Min();
  return std::max(NumberOr(*this, u"max", std::max(1.0, min)), min);
}

void HTMLMeterElement::SetMax(double max) {
  SetNumber(*this, u"max", max);
}

double HTMLMeterElement::Value() const {
  return std::min(std::max(NumberOr(*this, u"value", 0), Min()), Max());
}

void HTMLMeterElement::SetValue(double value) {
  SetNumber(*this, u"value", value);
}

double HTMLMeterElement::Low() const {
  const double min = Min();
  return std::min(std::max(NumberOr(*this, u"low", min), min), Max());
}

void HTMLMeterElement::SetLow(double low) {
  SetNumber(*this, u"low", low);
}

double HTMLMeterElement::High() const {
  const double max = Max();
  return std::min(std::max(NumberOr(*this, u"high", max), Low()), max);
}

void HTMLMeterElement::SetHigh(double high) {
  SetNumber(*this, u"high", high);
}

double HTMLMeterElement::Optimum() const {
  const double min = Min();
  const double max = Max();
  return std::min(std::max(NumberOr(*this, u"optimum", (min + max) / 2), min),
                  max);
}

void HTMLMeterElement::SetOptimum(double optimum) {
  SetNumber(*this, u"optimum", optimum);
}

void HTMLMeterElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  static constexpr auto kNumbers = base::MakeFixedFlatSet<std::u16string_view>(
      {u"high", u"low", u"max", u"min", u"optimum", u"value"});
  if (!name.namespace_uri && kNumbers.contains(name.local_name)) {
    UpdateValueAppearance();
  }
}

void HTMLMeterElement::UpdateValueAppearance() {
  const double min = Min();
  const double max = Max();
  const double value = Value();
  SetInlineSizeInBar(*value_, max <= min ? 0 : (value - min) / (max - min));

  // GetGaugeRegion().
  constexpr char16_t kOptimum[] = u"-webkit-meter-optimum-value";
  constexpr char16_t kSuboptimum[] = u"-webkit-meter-suboptimum-value";
  constexpr char16_t kEvenLessGood[] = u"-webkit-meter-even-less-good-value";
  const double low = Low();
  const double high = High();
  const double optimum = Optimum();
  const char16_t* name;
  if (optimum < low) {
    // The optimum range stays under low
    name = value <= low    ? kOptimum
           : value <= high ? kSuboptimum
                           : kEvenLessGood;
  } else if (high < optimum) {
    // The optimum range stays over high
    name = high <= value  ? kOptimum
           : low <= value ? kSuboptimum
                          : kEvenLessGood;
  } else {
    // The optimum range stays between high and low.
    // According to the standard, <meter> never show GaugeRegionEvenLessGood in
    // this case because the value is never less or greater than min or max.
    name = low <= value && value <= high ? kOptimum : kSuboptimum;
  }
  value_->SetShadowPseudoId(name);
}

// HTMLProgressElement.
//
// Upstream: third_party/blink/renderer/core/html/html_progress_element.cc

double HTMLProgressElement::Max() const {
  const double max = NumberOr(*this, u"max", 1);
  return max <= 0 ? 1 : max;
}

void HTMLProgressElement::SetMax(double max) {
  if (max > 0) {
    SetNumber(*this, u"max", max);
  }
}

double HTMLProgressElement::Value() const {
  const double value = NumberOr(*this, u"value", 0);
  return value < 0 ? 0 : std::min(value, Max());
}

void HTMLProgressElement::SetValue(double value) {
  SetNumber(*this, u"value", std::max(value, 0.0));
}

double HTMLProgressElement::Position() const {
  return FindAttribute(u"value") ? Value() / Max() : -1;
}

void HTMLProgressElement::AttributeChanged(const QualifiedName& name,
                                           const std::u16string* old_value,
                                           const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri &&
      (name.local_name == u"value" || name.local_name == u"max")) {
    UpdateValue();
  }
}

void HTMLProgressElement::UpdateValue() {
  // Without a value, Blink sets a length of -100%, which layout takes as 0 and
  // no style sheet can say.
  SetInlineSizeInBar(*value_, std::max(Position(), 0.0));
}

// HTMLTrackElement.

std::u16string HTMLTrackElement::Kind() const {
  const std::u16string* const kind = FindAttribute(u"kind");
  if (!kind) {
    return u"subtitles";
  }
  const std::u16string lower = base::ToLowerASCII(*kind);
  for (const std::u16string_view known :
       {u"subtitles", u"captions", u"descriptions", u"chapters", u"metadata"}) {
    if (lower == known) {
      return lower;
    }
  }
  return u"metadata";
}

void HTMLTrackElement::SetKind(const std::u16string& kind) {
  SetAttributeWithoutValidation(u"kind", kind);
}

// HTMLMarqueeElement.

uint32_t HTMLMarqueeElement::ScrollAmount() const {
  return UnsignedOr(*this, u"scrollamount", 6, /*zero_is_default=*/false);
}

void HTMLMarqueeElement::SetScrollAmount(uint32_t amount) {
  SetUnsignedOr(*this, u"scrollamount", amount, 6);
}

uint32_t HTMLMarqueeElement::ScrollDelay() const {
  return UnsignedOr(*this, u"scrolldelay", 85, /*zero_is_default=*/false);
}

void HTMLMarqueeElement::SetScrollDelay(uint32_t delay) {
  SetUnsignedOr(*this, u"scrolldelay", delay, 85);
}

namespace {

// The setter of an embed's or an object's URL, as Blink's setSrc(), setData()
// and setCodeBase() are: the attribute `attribute` takes what Trusted Types
// give for `value`, a TrustedScriptURL's data or a string that the sink
// `property` of `interface_name` checks.
void SetScriptURLAttribute(Element& element,
                           std::u16string_view attribute,
                           const bindings::TrustedString& value,
                           std::string_view interface_name,
                           std::string_view property,
                           bindings::ExceptionState& exception_state) {
  std::u16string compliant;
  const std::u16string& url = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScriptURL, value,
      TrustedTypesContextOf(element.GetDocument()), interface_name, property,
      compliant, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  element.SetAttributeWithoutValidation(attribute, url);
}

}  // namespace

void HTMLEmbedElement::SetSrc(const bindings::TrustedString& trusted_src,
                              bindings::ExceptionState& exception_state) {
  SetScriptURLAttribute(*this, u"src", trusted_src, "HTMLEmbedElement", "src",
                        exception_state);
}

void HTMLObjectElement::SetData(const bindings::TrustedString& trusted_data,
                                bindings::ExceptionState& exception_state) {
  SetScriptURLAttribute(*this, u"data", trusted_data, "HTMLObjectElement",
                        "data", exception_state);
}

void HTMLObjectElement::SetCodeBase(
    const bindings::TrustedString& trusted_code_base,
    bindings::ExceptionState& exception_state) {
  SetScriptURLAttribute(*this, u"codebase", trusted_code_base,
                        "HTMLObjectElement", "codeBase", exception_state);
}

std::u16string HTMLIFrameElement::Srcdoc() const {
  const std::u16string* const srcdoc = FindAttribute(u"srcdoc");
  return srcdoc ? *srcdoc : u"";
}

void HTMLIFrameElement::SetSrcdoc(const bindings::TrustedString& trusted_srcdoc,
                                  bindings::ExceptionState& exception_state) {
  std::u16string compliant_srcdoc;
  const std::u16string& srcdoc = TrustedTypesCheckForHTML(
      trusted_srcdoc, TrustedTypesContextOf(GetDocument()), "HTMLIFrameElement",
      "srcdoc", compliant_srcdoc, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  SetAttributeWithoutValidation(u"srcdoc", srcdoc);
}

std::u16string HTMLSourceElement::Type() const {
  const std::u16string* const type = FindAttribute(u"type");
  return type ? *type : u"";
}

void HTMLSourceElement::SetType(const std::u16string& type) {
  SetAttributeWithoutValidation(u"type", type);
}

namespace {

// The source's parent, if it is a picture element.
HTMLPictureElement* PictureParent(Node* parent) {
  if (!parent || !parent->IsElementNode() ||
      !static_cast<Element*>(parent)->HasHTMLTagName(u"picture")) {
    return nullptr;
  }
  return static_cast<HTMLPictureElement*>(parent);
}

}  // namespace

// Upstream: third_party/blink/renderer/core/html/html_source_element.cc
void HTMLSourceElement::CreateMediaQueryList(const std::u16string* media) {
  RemoveMediaQueryListListener();
  media_query_list_ =
      media && !media->empty()
          ? MediaQueryList::CreateForAttribute(GetDocument(), *media)
          : nullptr;
  AddMediaQueryListListener();
}

void HTMLSourceElement::AddMediaQueryListListener() {
  if (media_query_list_) {
    media_query_list_->AddListener(*listener_);
  }
}

void HTMLSourceElement::RemoveMediaQueryListListener() {
  if (media_query_list_) {
    media_query_list_->RemoveListener(*listener_);
  }
}

bool HTMLSourceElement::MediaQueryMatches() const {
  return !media_query_list_ || media_query_list_->Matches();
}

void HTMLSourceElement::NotifyMediaQueryChanged() {
  if (HTMLPictureElement* const picture = PictureParent(ParentNode())) {
    picture->SourceChanged(ImageSourceChangeType::kMedia);
  }
}

void HTMLSourceElement::DidCloneAttributes() {
  HTMLElement::DidCloneAttributes();
  CreateMediaQueryList(FindAttribute(u"media"));
}

void HTMLSourceElement::DidMoveToNewDocument(Document& old_document) {
  CreateMediaQueryList(FindAttribute(u"media"));
  HTMLElement::DidMoveToNewDocument(old_document);
}

Node::InsertionNotificationRequest HTMLSourceElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);
  Node* const parent = ParentNode();
  if (parent && parent->IsElementNode() &&
      static_cast<Element*>(parent)->HasHTMLTagName(u"video")) {
    static_cast<HTMLVideoElement*>(parent)->SourceWasAdded();
  }
  if (parent == &insertion_point) {
    if (HTMLPictureElement* const picture = PictureParent(parent)) {
      // One that comes back hears of its media again only once its picture's
      // img is inserted or `media` is set, as in Blink.
      picture->SourceChanged(ImageSourceChangeType::kAdded);
    }
  }
  return InsertionNotificationRequest::kInsertionDone;
}

void HTMLSourceElement::RemovedFrom(Node& insertion_point) {
  if (ParentNode()) {
    if (PictureParent(ParentNode())) {
      RemoveMediaQueryListListener();
    }
  } else if (HTMLPictureElement* const picture =
                 PictureParent(&insertion_point)) {
    RemoveMediaQueryListListener();
    picture->SourceChanged(ImageSourceChangeType::kRemoved);
  }
  HTMLElement::RemovedFrom(insertion_point);
}

void HTMLSourceElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri && name.local_name == u"media") {
    CreateMediaQueryList(new_value);
  }
  if (!name.namespace_uri &&
      (name.local_name == u"srcset" || name.local_name == u"sizes" ||
       name.local_name == u"media" || name.local_name == u"type")) {
    if (HTMLPictureElement* const picture = PictureParent(ParentNode())) {
      picture->SourceChanged(ImageSourceChangeType::kAttribute);
    }
  }
}

// Labelable elements, as Blink's IsLabelable() of each class says.

bool HTMLMeterElement::IsLabelable() const {
  return true;
}

bool HTMLProgressElement::IsLabelable() const {
  return true;
}

// HTMLObjectElement's ListedElement.

const HTMLElement& HTMLObjectElement::ToHTMLElement() const {
  return *this;
}

bool HTMLObjectElement::IsEnumeratable() const {
  return true;
}

bool HTMLObjectElement::WillValidate() const {
  return false;
}

ListedElement* HTMLObjectElement::ToListedElementOrNull() {
  // Blink's ListedElement::From() asks for a form-associated custom element
  // before an object, so a customized object of a form-associated definition
  // is listed through its ElementInternals, whose form owner may differ.
  if (IsFormAssociatedCustomElement()) {
    return &EnsureElementInternals();
  }
  return this;
}

}  // namespace mitto
