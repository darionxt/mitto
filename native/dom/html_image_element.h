// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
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
// The img element, which new Image() makes too. It picks its source from
// srcset, sizes and its picture's source elements as Blink does, and loads
// it through the document's ResourceFetcher with Blink's ImageLoader. Without
// layout, its width and height are those its attributes give, or else its
// natural size.
//
// Upstream: third_party/blink/renderer/core/html/html_image_element.h
// Upstream: third_party/blink/renderer/core/html/html_image_element.cc

#ifndef MITTO_DOM_HTML_IMAGE_ELEMENT_H_
#define MITTO_DOM_HTML_IMAGE_ELEMENT_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/fetcher.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_srcset_parser.h"
#include "mitto/dom/image_loader.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class HTMLFormElement;
class HTMLMapElement;
class HTMLSourceElement;

class HTMLImageElement : public HTMLElement {
 public:
  static HTMLImageElement* Create(Document& document);
  // new Image(width, height), in the current window's document.
  static HTMLImageElement* CreateForJSConstructor(
      std::optional<uint32_t> width,
      std::optional<uint32_t> height);

  explicit HTMLImageElement(Document& document);
  ~HTMLImageElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. The size of the box's content, or without a
  // box the attribute's non-negative integer, or else the natural size, which
  // is 0 before its source loads.
  uint32_t Width();
  void SetWidth(uint32_t value);
  uint32_t Height();
  void SetHeight(uint32_t value);
  // The box's border box corner from the viewport's, untransformed and in
  // layout's units, which is CSSOM View's and Blink's, or 0 without a box.
  int32_t X();
  int32_t Y();
  // The natural size, divided by the density that srcset gave its source.
  uint32_t NaturalWidth() const;
  uint32_t NaturalHeight() const;
  bool Complete() const;
  // The current request's URL: "" until it is available or broken.
  std::u16string CurrentSrc() const;
  v8::Local<v8::Promise> Decode(bindings::ExceptionState& exception_state);
  // HTMLElement's: an image is draggable unless its attribute says "false",
  // and interactive content with a usemap attribute.
  bool Draggable() const override;
  // Its alt attribute, or else its title attribute.
  std::optional<std::u16string> AltText() const override;
  bool IsInteractiveContent() const override;
  // Its ID is a named item of its document only while it has a name.
  NamedItemType GetNamedItemType() const override;

  // What ImageLoader reads: the URL srcset chose, or else src, null for
  // neither.
  std::optional<std::u16string> ImageSourceURL() const;
  const ImageLoader* GetImageLoader() const { return image_loader_.Get(); }
  void DispatchLoadEvent();
  void DispatchErrorEvent();
  bool HasLazyLoadingAttribute() const;

  // The map that usemap names, by its name or its ID, the first of the image's
  // tree, or null.
  HTMLMapElement* GetImageMap() const;

  // The source element that gave the source, whose width and height the image
  // then takes, or null.
  const HTMLSourceElement* Source() const { return source_.Get(); }

  // Picks the source anew, and loads it unless the viewport's change gave
  // the same URL.
  void SelectSourceURL(ImageLoader::UpdateFromElementBehavior behavior);
  // The viewport of its document has another size.
  void NotifyViewportChanged();
  // Its box has another size, whose width is its source size if that is auto.
  void OnResize();
  // Blink's StartLoadingImageDocument(): an image document's img, whose
  // image is `content`, the document's own response, which its loader feeds,
  // and whose src is then the document's URL, which fetches nothing.
  void StartLoadingImageDocument(Resource& content);
  // Its image, which waited to come near the viewport, loads after a microtask.
  void LoadDeferredImageFromMicrotask();

  // Its form owner, which the form's named getter reads, as Blink's
  // HTMLImageElement keeps it: the form that the parser associated it with,
  // while it stays in that form's tree, else its nearest form ancestor.
  Element* FormOwner() const override;
  // The parser's form element pointer: the form, if connected.
  void AssociateByParser(HTMLFormElement* form);
  // The form that the parser associated it with left its tree.
  void FormRemovedFromTree(const Node& form_root);

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;
  void DidAttachBoxes() override;
  void AdjustStyle(ComputedStyleBuilder& builder) const override;

  // One over the density of the candidate that srcset chose.
  float ImageDevicePixelRatio() const { return image_device_pixel_ratio_; }

  // Whether it shows an icon and its alternative text in place of an image,
  // which it does once it has no image to show (html_image_fallback_helper.h).
  bool ShowsFallbackContent() const {
    return layout_disposition_ == LayoutDisposition::kFallbackContent;
  }
  // HTMLImageElement::EnsureCollapsedOrFallbackContent(). Blink collapses an
  // image that a filter of its browser's blocks, which a Page has none of.
  void EnsureFallbackContent();
  // The image that `content` names for it, in place of its own, has failed.
  void EnsureFallbackForGeneratedContent();
  // The loader's load has ended, with an image or without.
  void OnImageLoadComplete();
  // Whether it is the icon in another one's fallback content.
  bool IsFallbackImage() const { return is_fallback_image_; }

 protected:
  // It is such an icon, and has no fallback content itself.
  void SetIsFallbackImage() { is_fallback_image_ = true; }

 private:
  class ViewportChangeListener;

  enum class LayoutDisposition : uint8_t {
    kPrimaryContent,
    kFallbackContent,
  };

  void SetLayoutDisposition(LayoutDisposition layout_disposition,
                            bool force_reattach = false);
  void ResetLayoutDisposition();

  void ResetFormOwner();

  // The image's part of AttributeChanged(), which a clone's attributes go
  // through too.
  void ImageAttributeChanged(const QualifiedName& name,
                             const std::u16string* old_value,
                             const std::u16string* new_value);
  ImageCandidate FindBestFitImageFromPictureParent();
  // What tells srcset's picker that a candidate needs no download.
  SrcsetImageAvailable AvailableImages();
  // The source size that `element`'s sizes gives, an img's or a source's.
  float SourceSize(Element& element);
  void SetBestFitURLAndDPRFromImageCandidate(const ImageCandidate& candidate);
  // Whether it allows auto-sizes: lazy, and sizes auto or "auto,...".
  bool AllowAutoSizes() const;
  // LayoutBoxWidth() while IsBeingRendered(): the width of its content as the
  // last layout has it, or none without a box.
  std::optional<float> RenderedWidth() const;

  cppgc::Member<ImageLoader> image_loader_;
  // While srcset gave the source.
  cppgc::Member<ViewportChangeListener> listener_;
  // The source element whose srcset gave the source, if any.
  cppgc::Member<HTMLSourceElement> source_;
  std::optional<std::u16string> best_fit_image_url_;
  // One over the density of the candidate that srcset chose.
  float image_device_pixel_ratio_ = 1;
  // Whether the source size was auto.
  bool is_auto_sized_ = false;
  // https://html.spec.whatwg.org/#last-auto-sizes-width
  std::optional<float> last_auto_sizes_width_;
  cppgc::Member<HTMLFormElement> form_;
  bool form_was_set_by_parser_ = false;
  LayoutDisposition layout_disposition_ = LayoutDisposition::kPrimaryContent;
  bool is_fallback_image_ = false;
};

// HTMLImageElement::SupportedImageType(): no type, an empty one, or one that
// a decoder takes, as ContentType::GetType() reads it.
bool SupportedImageType(const std::u16string* type);

}  // namespace mitto

#endif  // MITTO_DOM_HTML_IMAGE_ELEMENT_H_
