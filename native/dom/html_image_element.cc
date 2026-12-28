// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2004, 2008, 2010 Apple Inc. All rights reserved.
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

#include "mitto/dom/html_image_element.h"

#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_image_element.h"
#include "mitto/css/media_values.h"
#include "mitto/css/sizes_attribute_parser.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_image_fallback_helper.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_srcset_parser.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/media_query_list_listener.h"
#include "mitto/dom/media_query_matcher.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/window.h"
#include "mitto/encoding/content_type.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_image.h"
#include "mitto/mime_types.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace mitto {
namespace {

void FireSimpleEvent(EventTarget& target, const std::u16string& type) {
  bindings::EventInit init;
  Event* const event = Event::Create(type, init);
  event->SetTrusted(true);
  target.DispatchEvent(event);
}

// The node as an element of an HTML tag, or null.
template <typename T>
T* AsHtmlElement(Node* node, std::u16string_view tag) {
  if (!node || !node->IsElementNode() ||
      !static_cast<Element*>(node)->HasHTMLTagName(tag)) {
    return nullptr;
  }
  return static_cast<T*>(node);
}

// The window whose active document `document` is.
Window* ActiveWindowOf(const Document& document) {
  Window* const window = document.DefaultView();
  if (!window || !window->HasContext() || &window->GetDocument() != &document) {
    return nullptr;
  }
  return window;
}

}  // namespace

bool SupportedImageType(const std::u16string* type) {
  if (!type) {
    return true;
  }
  std::u16string_view stripped = base::TrimWhitespace(*type, base::TRIM_ALL);
  if (const size_t semi = stripped.find(';');
      semi != std::u16string_view::npos) {
    stripped = base::TrimWhitespace(stripped.substr(0, semi), base::TRIM_ALL);
  }
  return stripped.empty() ||
         IsSupportedImagePrefixedMimeType(base::UTF16ToUTF8(stripped));
}

// static
HTMLImageElement* HTMLImageElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLImageElement>(document);
}

// static
HTMLImageElement* HTMLImageElement::CreateForJSConstructor(
    std::optional<uint32_t> width,
    std::optional<uint32_t> height) {
  HTMLImageElement* const image = Create(Window::Current().GetDocument());
  // Blink's overloads take a width before a height, so a width left
  // undefined before a height converts to 0.
  if (height && !width) {
    width = 0;
  }
  if (width) {
    image->SetWidth(*width);
  }
  if (height) {
    image->SetHeight(*height);
  }
  return image;
}

class HTMLImageElement::ViewportChangeListener final
    : public MediaQueryListListener {
 public:
  explicit ViewportChangeListener(HTMLImageElement& element)
      : element_(&element) {}

  void NotifyMediaQueryChanged() override { element_->NotifyViewportChanged(); }
  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(element_);
    MediaQueryListListener::Trace(visitor);
  }

 private:
  const cppgc::Member<HTMLImageElement> element_;
};

HTMLImageElement::HTMLImageElement(Document& document)
    : HTMLElement(document, u"img"),
      image_loader_(bindings::MakeGarbageCollected<ImageLoader>(*this)) {}

HTMLImageElement::~HTMLImageElement() = default;

bool HTMLImageElement::IsInteractiveContent() const {
  return FindAttribute(u"usemap");
}

const bindings::WrapperTypeInfo* HTMLImageElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLImageElement::kWrapperTypeInfo;
}

void HTMLImageElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(image_loader_);
  visitor->Trace(listener_);
  visitor->Trace(source_);
  visitor->Trace(form_);
  HTMLElement::Trace(visitor);
}

Element::NamedItemType HTMLImageElement::GetNamedItemType() const {
  return NamedItemType::kNameOrIdWithName;
}

bool HTMLImageElement::Draggable() const {
  const std::u16string* value = FindAttribute(u"draggable");
  return !value || !base::EqualsCaseInsensitiveASCII(*value, u"false");
}

void HTMLImageElement::SetWidth(uint32_t value) {
  SetReflectedUnsignedIntegerAttribute(u"width", value);
}

void HTMLImageElement::SetHeight(uint32_t value) {
  SetReflectedUnsignedIntegerAttribute(u"height", value);
}

uint32_t HTMLImageElement::NaturalWidth() const {
  return image_loader_->DensityCorrectedNaturalSize(image_device_pixel_ratio_)
      .width();
}

uint32_t HTMLImageElement::NaturalHeight() const {
  return image_loader_->DensityCorrectedNaturalSize(image_device_pixel_ratio_)
      .height();
}

bool HTMLImageElement::Complete() const {
  return image_loader_->ImageComplete();
}

std::u16string HTMLImageElement::CurrentSrc() const {
  // The URL that was chosen, for a load that failed an access check.
  if (image_loader_->HadError()) {
    return best_fit_image_url_.value_or(std::u16string());
  }
  // The pending request becomes the current one once it is available or
  // broken.
  const Resource* const content = image_loader_->GetContent();
  if (!content || (!content->ErrorOccurred() && !content->HasImage())) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(content->Url().spec());
}

v8::Local<v8::Promise> HTMLImageElement::Decode(
    bindings::ExceptionState& exception_state) {
  return image_loader_->Decode(exception_state);
}

std::optional<std::u16string> HTMLImageElement::ImageSourceURL() const {
  if (best_fit_image_url_) {
    return best_fit_image_url_;
  }
  if (const std::u16string* src = FindAttribute(u"src")) {
    return *src;
  }
  return std::nullopt;
}

void HTMLImageElement::DispatchLoadEvent() {
  FireSimpleEvent(*this, u"load");
}

void HTMLImageElement::DispatchErrorEvent() {
  FireSimpleEvent(*this, u"error");
}

bool HTMLImageElement::HasLazyLoadingAttribute() const {
  const std::u16string* value = FindAttribute(u"loading");
  return value && base::EqualsCaseInsensitiveASCII(*value, u"lazy");
}

bool HTMLImageElement::AllowAutoSizes() const {
  const std::u16string* sizes = FindAttribute(u"sizes");
  return HasLazyLoadingAttribute() && sizes &&
         (base::EqualsCaseInsensitiveASCII(*sizes, u"auto") ||
          base::StartsWith(*sizes, u"auto,",
                           base::CompareCase::INSENSITIVE_ASCII));
}

void HTMLImageElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  ImageAttributeChanged(name, old_value, new_value);
}

void HTMLImageElement::DidCloneAttributes() {
  HTMLElement::DidCloneAttributes();
  // Element::CloneAttributesFrom(): each copied attribute changes as it would
  // be set, so a copy selects its source and loads it.
  const std::vector<Attribute> attributes = this->attributes();
  for (const Attribute& attribute : attributes) {
    ImageAttributeChanged(attribute.name, nullptr, &attribute.value);
  }
}

void HTMLImageElement::DidAttachBoxes() {
  image_loader_->OnAttachLayoutTree();
}

std::optional<std::u16string> HTMLImageElement::AltText() const {
  for (const std::u16string_view name : {u"alt", u"title"}) {
    if (const std::u16string* const text = FindAttribute(name)) {
      return *text;
    }
  }
  return std::nullopt;
}

void HTMLImageElement::AdjustStyle(ComputedStyleBuilder& builder) const {
  if (ShowsFallbackContent()) {
    AdjustHostStyleForAltText(*this, builder);
  }
}

void HTMLImageElement::EnsureFallbackContent() {
  if (!is_fallback_image_) {
    SetLayoutDisposition(LayoutDisposition::kFallbackContent);
  }
}

void HTMLImageElement::EnsureFallbackForGeneratedContent() {
  // Its box is that of the image that `content` names, whatever it shows
  // otherwise.
  SetLayoutDisposition(LayoutDisposition::kFallbackContent,
                       /*force_reattach=*/true);
}

void HTMLImageElement::OnImageLoadComplete() {
  ResetLayoutDisposition();
}

void HTMLImageElement::ResetLayoutDisposition() {
  if (image_loader_->ImageIsPotentiallyAvailable()) {
    SetLayoutDisposition(LayoutDisposition::kPrimaryContent);
  } else {
    EnsureFallbackContent();
  }
}

void HTMLImageElement::SetLayoutDisposition(
    LayoutDisposition layout_disposition,
    bool force_reattach) {
  if (layout_disposition_ == layout_disposition && !force_reattach) {
    return;
  }
  if (ShadowRoot* const shadow_root = UserAgentShadowRoot()) {
    shadow_root->RemoveChildren();
  }
  layout_disposition_ = layout_disposition;
  if (ShowsFallbackContent()) {
    CreateAltTextShadowTree(*this);
  }
  // Both its style and the class of its box go by what it shows.
  style_invalidation::DidChangeStyleOf(*this);
  SetNeedsNewBoxes();
}

void HTMLImageElement::ImageAttributeChanged(const QualifiedName& name,
                                             const std::u16string* old_value,
                                             const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"alt" || name.local_name == u"title") {
    UpdateAltText(*this);
  } else if (name.local_name == u"src" || name.local_name == u"srcset" ||
             name.local_name == u"sizes") {
    SelectSourceURL(ImageLoader::kUpdateIgnorePreviousError);
  } else if (name.local_name == u"referrerpolicy") {
    // Only a change of the policy, not of how it is written, is a relevant
    // mutation.
    const FetchReferrerPolicy old_policy =
        old_value ? FetchReferrerPolicyFromStringWithLegacyKeywords(*old_value)
                  : FetchReferrerPolicy::kDefault;
    const FetchReferrerPolicy new_policy =
        new_value ? FetchReferrerPolicyFromStringWithLegacyKeywords(*new_value)
                  : FetchReferrerPolicy::kDefault;
    if (old_policy != new_policy) {
      image_loader_->UpdateFromElement(ImageLoader::kUpdateIgnorePreviousError);
    }
  } else if (name.local_name == u"loading") {
    // An image that is no longer lazy loads now.
    if (!HasLazyLoadingAttribute()) {
      GetDocument().UnobserveForLazyLoadedAutoSizedImg(*this);
      image_loader_->LoadDeferredImage();
    }
  } else if (name.local_name == u"crossorigin") {
    auto state = [](const std::u16string* value) {
      return CrossOriginAttributeFromValue(
          value ? std::optional<std::u16string>(*value) : std::nullopt);
    };
    if (state(old_value) != state(new_value)) {
      image_loader_->UpdateFromElement(ImageLoader::kUpdateIgnorePreviousError);
    }
  }
}

HTMLMapElement* HTMLImageElement::GetImageMap() const {
  // TreeScope::GetImageMap(), which keeps the maps of a tree by their names.
  const std::u16string* const url = FindAttribute(u"usemap");
  if (!url) {
    return nullptr;
  }
  const size_t hash_pos = url->find(u'#');
  if (hash_pos == std::u16string::npos || hash_pos + 1 == url->size()) {
    return nullptr;
  }
  const std::u16string_view name =
      std::u16string_view(*url).substr(hash_pos + 1);
  const Node& scope = TreeScopeOf(*this);
  for (Node* node = scope.FirstChild(); node; node = node->NextInTree(&scope)) {
    auto* const map = AsHtmlElement<HTMLMapElement>(node, u"map");
    if (!map) {
      continue;
    }
    const std::u16string* const id = map->FindAttribute(u"id");
    if (map->GetName() == name || (id && *id == name)) {
      return map;
    }
  }
  return nullptr;
}

Element* HTMLImageElement::FormOwner() const {
  return form_.Get();
}

void HTMLImageElement::AssociateByParser(HTMLFormElement* form) {
  // AssociateWith().
  if (form && form->IsConnected()) {
    form_ = form;
    form_was_set_by_parser_ = true;
    form_->Associate(*this);
    form_->DidAssociateByParser();
  }
}

void HTMLImageElement::FormRemovedFromTree(const Node& form_root) {
  if (&HighestAncestorOrSelf(*this) != &form_root) {
    ResetFormOwner();
  }
}

void HTMLImageElement::ResetFormOwner() {
  form_was_set_by_parser_ = false;
  HTMLFormElement* const nearest_form = FindFormAncestor();
  if (form_) {
    if (nearest_form == form_.Get()) {
      return;
    }
    form_->Disassociate(*this);
  }
  form_ = nearest_form;
  if (nearest_form) {
    nearest_form->Associate(*this);
  }
}

Node::InsertionNotificationRequest HTMLImageElement::InsertedInto(
    Node& insertion_point) {
  if (!form_was_set_by_parser_ || &HighestAncestorOrSelf(insertion_point) !=
                                      &HighestAncestorOrSelf(*form_)) {
    ResetFormOwner();
  }
  if (listener_) {
    GetDocument().EnsureMediaQueryMatcher().AddViewportListener(*listener_);
  }
  bool was_added_to_picture_parent = false;
  if (auto* const picture =
          AsHtmlElement<HTMLPictureElement>(ParentNode(), u"picture")) {
    picture->AddListenerToSourceChildren();
    was_added_to_picture_parent = picture == &insertion_point;
  }
  if (was_added_to_picture_parent) {
    // An img that goes into a picture picks its source anew.
    SelectSourceURL(ImageLoader::kUpdateIgnorePreviousError);
  } else if (insertion_point.IsConnected() &&
             !image_loader_->ImageIsPotentiallyAvailable()) {
    // If the <img> was inserted into the tree, and the image is not
    // potentially available, fallback rendering needs to be triggered.
    image_loader_->NoImageResourceToLoad();
  }
  image_loader_->DidInsertElement();
  return HTMLElement::InsertedInto(insertion_point);
}

void HTMLImageElement::RemovedFrom(Node& insertion_point) {
  if (!form_ ||
      &HighestAncestorOrSelf(*form_) != &HighestAncestorOrSelf(*this)) {
    ResetFormOwner();
  }
  if (listener_) {
    GetDocument().EnsureMediaQueryMatcher().RemoveViewportListener(*listener_);
  }
  Node* const parent = ParentNode();
  if (auto* const picture = AsHtmlElement<HTMLPictureElement>(
          parent ? parent : &insertion_point, u"picture")) {
    picture->RemoveListenerFromSourceChildren();
    // One that leaves its picture picks its source anew, still by its last
    // auto-sizes width, as in Blink.
    if (!parent) {
      SelectSourceURL(ImageLoader::kUpdateIgnorePreviousError);
    }
  }
  HTMLElement::RemovedFrom(insertion_point);
  if (!GetDocument().StatePreservingAtomicMoveInProgress()) {
    last_auto_sizes_width_.reset();
  }
}

void HTMLImageElement::DidMoveToNewDocument(Document& old_document) {
  old_document.UnobserveForLazyLoadedAutoSizedImg(*this);
  image_loader_->ElementDidMoveToNewDocument();
  HTMLElement::DidMoveToNewDocument(old_document);
  SelectSourceURL(ImageLoader::kUpdateIgnorePreviousError);
}

// https://html.spec.whatwg.org/#update-the-source-set
ImageCandidate HTMLImageElement::FindBestFitImageFromPictureParent() {
  source_ = nullptr;
  auto* const picture_parent =
      AsHtmlElement<HTMLPictureElement>(ParentNode(), u"picture");
  if (!picture_parent) {
    return ImageCandidate();
  }
  Window* const window = ActiveWindowOf(GetDocument());
  for (Node* child = picture_parent->FirstChild(); child;
       child = child->NextSibling()) {
    if (child == this) {
      return ImageCandidate();
    }
    auto* const source = AsHtmlElement<HTMLSourceElement>(child, u"source");
    if (!source) {
      continue;
    }
    const std::u16string* srcset = source->FindAttribute(u"srcset");
    if (!srcset || srcset->empty()) {
      continue;
    }
    if (!SupportedImageType(source->FindAttribute(u"type"))) {
      continue;
    }
    if (!source->MediaQueryMatches()) {
      continue;
    }
    const SrcsetWarning warn =
        window ? base::BindRepeating(
                     [](Window* window, std::string message) {
                       window->AddConsoleMessage(ConsoleLevel::kWarning,
                                                 std::move(message));
                     },
                     base::Unretained(window))
               : SrcsetWarning();
    const ImageCandidate candidate = BestFitSourceForSrcsetAttribute(
        window ? window->LayoutZoomFactor() : 1, SourceSize(*source), *srcset,
        warn, AvailableImages());
    if (candidate.IsEmpty()) {
      continue;
    }
    source_ = source;
    return candidate;
  }
  return ImageCandidate();
}

SrcsetImageAvailable HTMLImageElement::AvailableImages() {
  // AvoidDownloadIfHigherDensityResourceIsInCache(): a denser candidate that
  // the document has loaded already, or a data: URL. One that failed or is
  // broken has left Blink's memory cache.
  return base::BindRepeating(
      [](Document* document, const std::u16string& url) {
        const GURL resolved = document->CompleteUrl(StripHTMLSpaces(url));
        if (resolved.SchemeIs(url::kDataScheme)) {
          return true;
        }
        const Resource* const resource =
            document->HasFetcher()
                ? document->Fetcher().CachedResource(resolved)
                : nullptr;
        return resource && resource->IsLoaded() && !resource->ErrorOccurred();
      },
      base::Unretained(&GetDocument()));
}

float HTMLImageElement::SourceSize(Element& element) {
  Window* const window = ActiveWindowOf(GetDocument());
  if (!window) {
    return 0;
  }
  std::optional<std::u16string> sizes;
  if (const std::u16string* value = element.FindAttribute(u"sizes")) {
    sizes = *value;
  }
  // A source before an img that allows auto-sizes may leave sizes out,
  // which stands for auto.
  if (!sizes && &element != this && AllowAutoSizes()) {
    sizes = u"auto";
  }
  MediaValues values = MediaValuesFor(*window);
  values.strict_mode = !GetDocument().InQuirksMode();
  const MediaQueryFeatures features = MediaQueryFeatures::From(
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  SizesAutoContext auto_context;
  auto_context.allows_auto_sizes = AllowAutoSizes();
  if (auto_context.allows_auto_sizes) {
    auto_context.rendered_width = RenderedWidth();
    auto_context.last_auto_sizes_width = last_auto_sizes_width_;
  }
  const SizesAttributeParser parser(values, features, sizes, auto_context);
  is_auto_sized_ = parser.IsAuto();
  if (is_auto_sized_ && auto_context.rendered_width) {
    last_auto_sizes_width_ = auto_context.rendered_width;
  }
  if (is_auto_sized_ && HasLazyLoadingAttribute()) {
    GetDocument().ObserveForLazyLoadedAutoSizedImg(*this);
  } else {
    GetDocument().UnobserveForLazyLoadedAutoSizedImg(*this);
  }
  return parser.Size();
}

void HTMLImageElement::SetBestFitURLAndDPRFromImageCandidate(
    const ImageCandidate& candidate) {
  best_fit_image_url_ = candidate.Url();
  const float old_image_device_pixel_ratio = image_device_pixel_ratio_;
  if (candidate.Density() >= 0) {
    image_device_pixel_ratio_ = 1.0f / candidate.Density();
  }
  if (auto* const layout_image = DynamicTo<LayoutImage>(GetLayoutObject())) {
    layout_image->SetImageDevicePixelRatio(image_device_pixel_ratio_);
    if (old_image_device_pixel_ratio != image_device_pixel_ratio_) {
      layout_image->NaturalSizeChanged();
      RunStyleChangeCallbacks();
    }
  }
  const bool goes_by_viewport =
      candidate.GetResourceWidth() > 0 ||
      (!candidate.SrcOrigin() &&
       bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
           ->features()
           .IsEnabled(bindings::RuntimeFeature::kImageSrcsetReselection));
  if (goes_by_viewport) {
    if (!listener_) {
      listener_ = bindings::MakeGarbageCollected<ViewportChangeListener>(*this);
    }
    GetDocument().EnsureMediaQueryMatcher().AddViewportListener(*listener_);
  } else if (listener_) {
    GetDocument().EnsureMediaQueryMatcher().RemoveViewportListener(*listener_);
  }
}

void HTMLImageElement::OnResize() {
  // Going without a box is no reason for another source:
  // https://html.spec.whatwg.org/#relevant-mutations
  if (is_auto_sized_ && HasLazyLoadingAttribute() && RenderedWidth()) {
    SelectSourceURL(ImageLoader::kUpdateSizeChanged);
  }
}

void HTMLImageElement::NotifyViewportChanged() {
  // Another source may fit better, and another density gives the image another
  // natural size.
  SelectSourceURL(ImageLoader::kUpdateSizeChanged);
}

void HTMLImageElement::StartLoadingImageDocument(Resource& content) {
  image_loader_->SetImageForImageDocument(content);
  SetAttributeWithoutValidation(u"src",
                                base::UTF8ToUTF16(content.Url().spec()));
}

void HTMLImageElement::LoadDeferredImageFromMicrotask() {
  image_loader_->LoadDeferredImage(/*update_from_microtask=*/true);
}

void HTMLImageElement::SelectSourceURL(
    ImageLoader::UpdateFromElementBehavior behavior) {
  Window* const window = ActiveWindowOf(GetDocument());
  if (!window) {
    return;
  }
  if (FindAttribute(u"srcset") ||
      AsHtmlElement<HTMLPictureElement>(ParentNode(), u"picture")) {
    window->UpdateViewportSize();
  }
  ImageCandidate candidate = FindBestFitImageFromPictureParent();
  if (candidate.IsEmpty()) {
    const float source_size = SourceSize(*this);
    const std::u16string* src = FindAttribute(u"src");
    const std::u16string* srcset = FindAttribute(u"srcset");
    const SrcsetWarning warn = base::BindRepeating(
        [](Window* window, std::string message) {
          window->AddConsoleMessage(ConsoleLevel::kWarning, std::move(message));
        },
        base::Unretained(window));
    candidate = BestFitSourceForImageAttributes(
        window->LayoutZoomFactor(), source_size,
        src ? std::optional<std::u16string>(*src) : std::nullopt,
        srcset ? std::optional<std::u16string>(*srcset) : std::nullopt, warn,
        AvailableImages());
  }
  const std::optional<std::u16string> old_url = best_fit_image_url_;
  SetBestFitURLAndDPRFromImageCandidate(candidate);
  // A change of the viewport loads only a new URL, not a new density.
  if (behavior != ImageLoader::kUpdateSizeChanged ||
      best_fit_image_url_ != old_url) {
    image_loader_->UpdateFromElement(behavior);
  }
  ResetLayoutDisposition();
}

}  // namespace mitto
