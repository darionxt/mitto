// Copyright 2026 The Chromium Authors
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
//
// The elements of the HTML Standard whose classes have little of their own
// beyond their interface: their reflected attributes, with those that Blink's
// classes read by hand, such as a form control's formAction and a meter's
// numbers. Each other member of theirs is a Known Gap. The form controls have
// files of their own.
//
// Upstream: third_party/blink/renderer/core/html/html_tag_names.json5
// Upstream: third_party/blink/renderer/core/html/html_login_element.cc
// Upstream: third_party/blink/renderer/core/html/html_picture_element.h
// Upstream: third_party/blink/renderer/core/html/html_source_element.h

#ifndef MITTO_DOM_HTML_ELEMENTS_H_
#define MITTO_DOM_HTML_ELEMENTS_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_plugin_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/geometry/physical_offset.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLAreaElement;
class HTMLDivElement;
class HTMLSelectElement;
class LayoutBox;
class MediaQueryList;
class ProgressShadowElement;
struct QualifiedName;

class HTMLDListElement final : public HTMLElement {
 public:
  static HTMLDListElement* Create(Document& document);

  explicit HTMLDListElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLDataElement final : public HTMLElement {
 public:
  static HTMLDataElement* Create(Document& document);

  explicit HTMLDataElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLDirectoryElement final : public HTMLElement {
 public:
  static HTMLDirectoryElement* Create(Document& document);

  explicit HTMLDirectoryElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

// Blink's HTMLEmbedElement: src, else code, and type decide what it loads,
// once it has either, and a change of src or type loads it again.
class HTMLEmbedElement final : public HTMLPlugInElement {
 public:
  static HTMLEmbedElement* Create(Document& document);

  explicit HTMLEmbedElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  NamedItemType GetNamedItemType() const override;

  // The members of the interface beyond its reflected attributes: the URL
  // that src reflects, as Blink's GetURLAttribute() resolves it.
  std::u16string Src() const { return ReflectedURLAttribute(u"src"); }
  void SetSrc(const bindings::TrustedString& src,
              bindings::ExceptionState& exception_state);

 protected:
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;
  // HTMLPlugInElement:
  bool LayoutObjectIsNeeded() const override;

 private:
  // HTMLEmbedElement::ParseAttribute() of src, code and type.
  void ParseEmbedAttribute(const QualifiedName& name,
                           const std::u16string* new_value);
  // HTMLPlugInElement:
  void UpdatePluginInternal() override;
};

class HTMLFontElement final : public HTMLElement {
 public:
  static HTMLFontElement* Create(Document& document);

  explicit HTMLFontElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLFrameElement final : public HTMLFrameOwnerElement {
 public:
  static HTMLFrameElement* Create(Document& document);

  explicit HTMLFrameElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  int32_t DefaultTabIndex() const override;
};

class HTMLHRElement final : public HTMLElement {
 public:
  static HTMLHRElement* Create(Document& document);

  explicit HTMLHRElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Node: it tells the select that it belongs to as it comes and goes, so
  // that the select counts its list items again (html_select_element.h).
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;

 private:
  cppgc::Member<HTMLSelectElement> nearest_ancestor_select_;
};

class HTMLIFrameElement final : public HTMLFrameOwnerElement {
 public:
  static HTMLIFrameElement* Create(Document& document);

  explicit HTMLIFrameElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Blink's HTMLIFrameElement adds its name to the document's named items
  // itself, as it enters and leaves the tree and its name changes.
  NamedItemType GetNamedItemType() const override;
  int32_t DefaultTabIndex() const override;
  DOMTokenList* Sandbox() {
    return EnsureTokenList(u"sandbox", DOMTokenList::SupportedTokens::kSandbox);
  }

  std::u16string Srcdoc() const;
  void SetSrcdoc(const bindings::TrustedString& srcdoc,
                 bindings::ExceptionState& exception_state);
};

class HTMLMapElement final : public HTMLElement {
 public:
  static HTMLMapElement* Create(Document& document);

  explicit HTMLMapElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The name attribute without a `#` that starts it, or null.
  std::optional<std::u16string_view> GetName() const;
  // The first area whose shape holds the point, from the corner of the image's
  // border box, or else the first of the default shape, or null.
  HTMLAreaElement* AreaForPoint(const PhysicalOffset& location,
                                const LayoutBox& image_box) const;
};

class HTMLMarqueeElement final : public HTMLElement {
 public:
  static HTMLMarqueeElement* Create(Document& document);

  explicit HTMLMarqueeElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The content attribute's non-negative integer, else 6 and 85.
  uint32_t ScrollAmount() const;
  void SetScrollAmount(uint32_t amount);
  uint32_t ScrollDelay() const;
  void SetScrollDelay(uint32_t delay);
};

class HTMLMenuElement final : public HTMLElement {
 public:
  static HTMLMenuElement* Create(Document& document);

  explicit HTMLMenuElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLMeterElement final : public HTMLElement {
 public:
  static HTMLMeterElement* Create(Document& document);

  explicit HTMLMeterElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  bool IsLabelable() const override;

  // The members of the interface: each number of its content attribute,
  // clamped to the others as Blink's meter clamps it.
  double Min() const;
  void SetMin(double min);
  double Max() const;
  void SetMax(double max);
  double Value() const;
  void SetValue(double value);
  double Low() const;
  void SetLow(double low);
  double High() const;
  void SetHigh(double high);
  double Optimum() const;
  void SetOptimum(double optimum);

  // Element: its bar shows its numbers.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void Trace(cppgc::Visitor* visitor) const override;

 private:
  // UpdateValueAppearance(): how long the part for the value is, and which of
  // three names it has.
  void UpdateValueAppearance();

  // The part of the value in its bar.
  cppgc::Member<HTMLDivElement> value_;
};

// The element of each of del, ins.
class HTMLModElement final : public HTMLElement {
 public:
  static HTMLModElement* Create(Document& document,
                                const std::u16string& local_name);

  HTMLModElement(Document& document, const std::u16string& local_name);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

// A listed element with its form owner (listed_element.h), as Blink's
// HTMLObjectElement is one.
// Blink's HTMLObjectElement: data and type decide what it loads, and a change
// of either, or of its children while it shows what it loaded, loads it
// again. What fails, or what nothing loads, fires error, and its fallback
// content, if any, shows in place of a frame.
class HTMLObjectElement final : public HTMLPlugInElement, public ListedElement {
 public:
  static HTMLObjectElement* Create(Document& document);

  explicit HTMLObjectElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  NamedItemType GetNamedItemType() const override;
  int32_t DefaultTabIndex() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The form attribute of the bindings: the form owner, retargeted.
  HTMLElement* FormForBinding() const { return RetargetedForm(); }

  // ListedElement: an object element is never a candidate for constraint
  // validation, so checkValidity() and reportValidity() give true.
  const HTMLElement& ToHTMLElement() const override;
  bool IsEnumeratable() const override;
  bool WillValidate() const override;

  // HTMLElement:
  ListedElement* ToListedElementOrNull() override;
  Element* FormOwner() const override;

  // Node and Element: as a form control's (html_form_control_element.h).
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

  // The members of the interface beyond its reflected attributes: the URLs
  // that data and codebase reflect.
  std::u16string Data() const { return ReflectedURLAttribute(u"data"); }
  void SetData(const bindings::TrustedString& data,
               bindings::ExceptionState& exception_state);
  std::u16string CodeBase() const { return ReflectedURLAttribute(u"codebase"); }
  void SetCodeBase(const bindings::TrustedString& code_base,
                   bindings::ExceptionState& exception_state);

  // The parser made it, which asks for no plugin update until an attribute
  // does, and has put in all of its children, which asks for one, and which
  // HTMLObjectElement::UpdatePluginInternal() waits for.
  void SetCreatedByParser();
  void FinishParsingChildren();

  // HTMLObjectElement::RenderFallbackContent(): error at the element for
  // `dispatch_error`, then its frame goes and its fallback content shows,
  // as Chrome's browser asks for an object whose navigation failed or whose
  // response's status is not a success, and its image loader for an image
  // that failed or whose status is not one; but for an image whose response
  // is of a type that is no image's, the element loads that type instead.
  void RenderFallbackContent(bool dispatch_error);
  // HTMLFrameOwnerElement:
  void RenderFallbackContent(Frame& frame) override;

  // HTMLPlugInElement:
  bool UsesFallbackContent() const override;
  // HTMLObjectElement::DidFinishLoading(): whether it is connected and knows
  // what it shows: what loaded into its frame, an image that loaded or
  // failed, or its fallback content. A Page shows no plugin.
  bool DidFinishLoading() const;

  void DidCloneAttributes() override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;

 private:
  // HTMLObjectElement::ParseAttribute() of type, data and classid.
  void ParseObjectAttribute(const QualifiedName& name,
                            const std::u16string* new_value);
  // HTMLObjectElement::ReloadPluginOnAttributeChange().
  void ReloadPluginOnAttributeChange(std::u16string_view name);
  // HTMLObjectElement::HasFallbackContent(): a child but white space and
  // param elements.
  bool HasFallbackContent() const;
  // HTMLPlugInElement:
  void UpdatePluginInternal() override;

  bool has_finished_parsing_children_ = true;
  bool use_fallback_content_ = false;
};

class HTMLParamElement final : public HTMLElement {
 public:
  static HTMLParamElement* Create(Document& document);

  explicit HTMLParamElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

// What changed about a <source> of a <picture>.
enum class ImageSourceChangeType {
  kAdded,
  kRemoved,
  kAttribute,
  // Whether its `media` matches.
  kMedia,
};

class HTMLPictureElement final : public HTMLElement {
 public:
  static HTMLPictureElement* Create(Document& document);

  explicit HTMLPictureElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // A source child came, went or changed: each img child picks its source
  // anew, as Blink's SourceChanged() has them.
  void SourceChanged(ImageSourceChangeType change_type);
  // The sources hear of their media queries while the picture has an image.
  void AddListenerToSourceChildren();
  void RemoveListenerFromSourceChildren();
};

class HTMLProgressElement final : public HTMLElement {
 public:
  static HTMLProgressElement* Create(Document& document);

  explicit HTMLProgressElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  bool IsLabelable() const override;

  // The members of the interface: max is the positive number of its content
  // attribute, else 1, and value the number of its own, at least 0 and at
  // most max. Setting max to 0 or less does nothing.
  double Max() const;
  void SetMax(double max);
  double Value() const;
  void SetValue(double value);
  // value / max, or -1 for a progress of no value attribute.
  double Position() const;

  // Element: its bar shows its position.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void Trace(cppgc::Visitor* visitor) const override;

 private:
  // DidElementStateChange().
  void UpdateValue();

  // The part of the value in its bar.
  cppgc::Member<ProgressShadowElement> value_;
};

// The element of each of blockquote, q.
class HTMLQuoteElement final : public HTMLElement {
 public:
  static HTMLQuoteElement* Create(Document& document,
                                  const std::u16string& local_name);

  HTMLQuoteElement(Document& document, const std::u16string& local_name);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLSourceElement final : public HTMLElement {
 public:
  static HTMLSourceElement* Create(Document& document);

  explicit HTMLSourceElement(Document& document);
  ~HTMLSourceElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  std::u16string Type() const;
  void SetType(const std::u16string& type);

  // Whether its media attribute, if it has one, matches.
  bool MediaQueryMatches() const;
  void AddMediaQueryListListener();
  void RemoveMediaQueryListListener();

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;

 private:
  class Listener;

  void CreateMediaQueryList(const std::u16string* media);
  void NotifyMediaQueryChanged();

  cppgc::Member<MediaQueryList> media_query_list_;
  const cppgc::Member<Listener> listener_;
};

class HTMLTableCaptionElement final : public HTMLElement {
 public:
  static HTMLTableCaptionElement* Create(Document& document);

  explicit HTMLTableCaptionElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLTimeElement final : public HTMLElement {
 public:
  static HTMLTimeElement* Create(Document& document);

  explicit HTMLTimeElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLTrackElement final : public HTMLElement {
 public:
  static HTMLTrackElement* Create(Document& document);

  explicit HTMLTrackElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // subtitles while the kind attribute is missing, one of the five kinds of
  // text track it names in any case, else metadata.
  std::u16string Kind() const;
  void SetKind(const std::u16string& kind);
};

// The elements behind a runtime-enabled feature, which the factory makes only
// while their feature is on.

class HTMLCameraElement final : public HTMLElement {
 public:
  static HTMLCameraElement* Create(Document& document);

  explicit HTMLCameraElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLCredentialElement final : public HTMLElement {
 public:
  static HTMLCredentialElement* Create(Document& document);

  explicit HTMLCredentialElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLFencedFrameElement final : public HTMLElement {
 public:
  static HTMLFencedFrameElement* Create(Document& document);

  explicit HTMLFencedFrameElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLGeolocationElement final : public HTMLElement {
 public:
  static HTMLGeolocationElement* Create(Document& document);

  explicit HTMLGeolocationElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLInstallElement final : public HTMLElement {
 public:
  static HTMLInstallElement* Create(Document& document);

  explicit HTMLInstallElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLLoginElement final : public HTMLElement {
 public:
  static HTMLLoginElement* Create(Document& document);

  explicit HTMLLoginElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // HTMLElement's: interactive content, as Blink's says.
  bool IsInteractiveContent() const override;
};

class HTMLMenuBarElement final : public HTMLElement {
 public:
  static HTMLMenuBarElement* Create(Document& document);

  explicit HTMLMenuBarElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLMenuItemElement final : public HTMLElement {
 public:
  static HTMLMenuItemElement* Create(Document& document);

  explicit HTMLMenuItemElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLMenuListElement final : public HTMLElement {
 public:
  static HTMLMenuListElement* Create(Document& document);

  explicit HTMLMenuListElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLMicrophoneElement final : public HTMLElement {
 public:
  static HTMLMicrophoneElement* Create(Document& document);

  explicit HTMLMicrophoneElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLPersistentWidgetElement final : public HTMLElement {
 public:
  static HTMLPersistentWidgetElement* Create(Document& document);

  explicit HTMLPersistentWidgetElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLSubMenuElement final : public HTMLElement {
 public:
  static HTMLSubMenuElement* Create(Document& document);

  explicit HTMLSubMenuElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class HTMLUserMediaElement final : public HTMLElement {
 public:
  static HTMLUserMediaElement* Create(Document& document);

  explicit HTMLUserMediaElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_ELEMENTS_H_
