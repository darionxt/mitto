// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2011, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Levin <levin@chromium.org>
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
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2023 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2008 Apple Inc.  All rights reserved.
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

#include "mitto/dom/style_images.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>
#include <variant>

#include "base/containers/span.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/style_sheet_contents.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_image_resource_style_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/mime_types.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/content_data.h"
#include "mitto/style/fill_layers.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/style_image.h"
#include "mitto/style/style_paint_types.h"
#include "url/gurl.h"

namespace mitto {

namespace {

constexpr size_t kNotLoaded = std::numeric_limits<size_t>::max();
constexpr size_t kFirstLook = 256;

GURL WithoutFragment(const GURL& url) {
  if (!url.has_ref()) {
    return url;
  }
  GURL::Replacements replacements;
  replacements.ClearRef();
  return url.ReplaceComponents(replacements);
}

// The properties that take an image, in the order of their numbers, which are
// Blink's.
constexpr auto kImageProperties = std::to_array<CssPropertyId>({
    CssPropertyId::kBackgroundImage,
    CssPropertyId::kBorderImageSource,
    CssPropertyId::kContent,
    CssPropertyId::kCursor,
    CssPropertyId::kListStyleImage,
    CssPropertyId::kMaskImage,
    CssPropertyId::kShapeOutside,
    CssPropertyId::kWebkitBoxReflect,
    CssPropertyId::kWebkitMaskBoxImageSource,
});

// HashInt(): Thomas Wang's 32 bit mix function.
uint32_t HashInt(uint32_t key) {
  key += ~(key << 15);
  key ^= key >> 10;
  key += key << 3;
  key ^= key >> 6;
  key += ~(key << 11);
  key ^= key >> 16;
  return key;
}

// `properties`, places in kImageProperties, in the order of a
// HashSet<CSSPropertyID> that they went into one after the other, in which
// LoadPendingImages() loads their images. It shows in the requests of an
// element with more than one. Of two that meet in the table, the first to go in
// comes first. StyleCascade::ApplyMatchResult() puts them in by their numbers.
std::vector<size_t> InHashSetOrder(base::span<const size_t> properties) {
  if (properties.size() < 2) {
    return std::vector<size_t>(properties.begin(), properties.end());
  }
  using Table = std::vector<std::optional<size_t>>;
  const auto insert = [](size_t property, Table& table) {
    const size_t mask = table.size() - 1;
    size_t bucket =
        HashInt(static_cast<uint32_t>(kImageProperties[property])) & mask;
    for (size_t probe_count = 1; table[bucket]; ++probe_count) {
      bucket = (bucket + probe_count) & mask;
    }
    table[bucket] = property;
  };

  // KeyTraits::kMinimumTableSize, and twice as many once half of them are full.
  Table table(8);
  size_t count = 0;
  for (const size_t property : properties) {
    insert(property, table);
    if (++count * 2 >= table.size()) {
      Table larger(table.size() * 2);
      for (const std::optional<size_t> moved : table) {
        if (moved) {
          insert(*moved, larger);
        }
      }
      table = std::move(larger);
    }
  }
  std::vector<size_t> ordered;
  for (const std::optional<size_t> property : table) {
    if (property) {
      ordered.push_back(*property);
    }
  }
  return ordered;
}

// Element::IsDescendantOf() in the flat tree, or whether both are one.
bool IsInFlatTreeOf(const Element& element, const Element& ancestor) {
  for (const Element* parent = &element; parent;
       parent = parent->FlatTreeParentElement()) {
    if (parent == &ancestor) {
      return true;
    }
  }
  return false;
}

}  // namespace

// StyleFetchedImage: what a url() has loaded, or a null resource for one that
// nothing was fetched for. It keeps the load going.
class StyleImages::Image final : public cppgc::GarbageCollected<Image>,
                                 public ResourceClient {
 public:
  Image(scoped_refptr<const CssUriValue> url, Resource* resource)
      : url_(std::move(url)), resource_(resource) {}

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(resource_);
  }

  const CssUriValue& Url() const { return *url_; }
  Resource* GetResource() const { return resource_.Get(); }
  bool IsUsed() const { return !url_->HasOneRef(); }

  // ResourceClient:
  void NotifyFinished(Resource& resource) override {}
  bool MayShowImage() const override { return true; }
  ImageVisibility GetImageVisibility() const override {
    return ImageVisibility::kByStyles;
  }

 private:
  const scoped_refptr<const CssUriValue> url_;
  const cppgc::Member<Resource> resource_;
};

// Styles that wait for the size of one container, with no other's among them.
class StyleImages::WaitingStyles final
    : public cppgc::GarbageCollected<WaitingStyles> {
 public:
  explicit WaitingStyles(Element& container) : container_(&container) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(container_);
    visitor->Trace(elements_);
  }

  Element& GetContainer() const { return *container_; }

  void Add(Element& element, PseudoId pseudo_id, const ComputedStyle& style) {
    elements_.push_back(&element);
    styles_.emplace_back(pseudo_id, base::WrapRefCounted(&style));
  }

  void AddFinalTo(StyleImages& images) const {
    for (size_t i = 0; i < styles_.size(); ++i) {
      const auto& [pseudo_id, style] = styles_[i];
      images.AddFinal(*elements_[i], pseudo_id, *style);
    }
  }

 private:
  const cppgc::Member<Element> container_;
  // Each style's element, and the style.
  HeapVector<Element> elements_;
  std::vector<std::pair<PseudoId, scoped_refptr<const ComputedStyle>>> styles_;
};

StyleImages::Request::Request(scoped_refptr<const CssUriValue> url, Kind kind)
    : url(std::move(url)), kind(kind) {}
StyleImages::Request::Request(const Request&) = default;
StyleImages::Request& StyleImages::Request::operator=(const Request&) = default;
StyleImages::Request::~Request() = default;

StyleImages::StyleImages(Document& document)
    : document_(&document), next_look_(kFirstLook) {}

StyleImages::~StyleImages() = default;

void StyleImages::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(images_);
  visitor->Trace(after_elements_);
  visitor->Trace(waiting_styles_);
  visitor->Trace(waiting_images_);
}

void StyleImages::Add(Element& element,
                      PseudoId pseudo_id,
                      const ComputedStyle& style,
                      Element* container) {
  if (container) {
    WaitingStyles* waiting =
        waiting_styles_.empty() ? nullptr : waiting_styles_.back();
    // Only the first of a container's walks up from it, as a page may have many
    // elements deep in containers.
    if (!waiting || &waiting->GetContainer() != container) {
      const size_t place = waiting_styles_.size();
      waiting = bindings::MakeGarbageCollected<WaitingStyles>(*container);
      waiting_styles_.push_back(waiting);
      for (const Element* around = container; around;
           around = around->FlatTreeParentElement()) {
        waiting_places_.try_emplace(around, place, place).first->second.second =
            place;
      }
    }
    waiting->Add(element, pseudo_id, style);
    return;
  }
  AddFinal(element, pseudo_id, style);
}

void StyleImages::AddFinal(Element& element,
                           PseudoId pseudo_id,
                           const ComputedStyle& style) {
  AddAftersBefore(&element);
  if (pseudo_id == kPseudoIdAfter || pseudo_id == kPseudoIdPickerIcon) {
    // What it shares with a descendant loads for that one. The last of the list
    // loads first, and a ::picker-icon comes after the ::after of its element.
    size_t place = after_elements_.size();
    if (pseudo_id == kPseudoIdPickerIcon && place > 0 &&
        after_elements_.back() == &element) {
      --place;
    }
    after_elements_.insert(place, &element);
    after_styles_.insert(after_styles_.begin() + place,
                         base::WrapRefCounted(&style));
    return;
  }
  AddRequestsOf(style);
}

void StyleImages::AddRequestsOf(const ComputedStyle& style) {
  // ElementStyleResources::LoadPendingResources().
  std::array<Requests, kImageProperties.size()> images;
  std::vector<size_t> pending;
  for (size_t i = 0; i < images.size(); ++i) {
    AddImagesOf(kImageProperties[i], style, images[i]);
    if (std::ranges::any_of(images[i],
                            [this](const Request& request) {
                              return !by_value_.contains(request.url.get());
                            }) ||
        (kImageProperties[i] == CssPropertyId::kMaskImage &&
         HasLocalMask(style))) {
      pending.push_back(i);
    }
  }
  for (const size_t i : InHashSetOrder(pending)) {
    // A value that two properties share loads for the first of them here.
    KeepNew(images[i]);
    std::ranges::move(images[i], std::back_inserter(requests_));
  }
  Requests documents;
  AddFiltersOf(style, documents);
  KeepNew(documents);
  std::ranges::move(documents, std::back_inserter(requests_));
}

void StyleImages::KeepImagesOf(const ComputedStyle& old_style,
                               const ComputedStyle& style) {
  Requests old_requests;
  AddAllOf(old_style, old_requests);
  Requests requests;
  AddAllOf(style, requests);
  if (old_requests.size() != requests.size()) {
    return;
  }
  for (size_t i = 0; i < requests.size(); ++i) {
    const CssUriValue& old_url = *old_requests[i].url;
    if (HasAskedFor(old_url) && !by_value_.contains(requests[i].url.get())) {
      AddImageOf(requests[i].url, ResourceOf(old_url));
    }
  }
}

void StyleImages::AddAllOf(const ComputedStyle& style,
                           Requests& requests) const {
  for (const CssPropertyId property : kImageProperties) {
    AddImagesOf(property, style, requests);
  }
  AddFiltersOf(style, requests);
}

bool StyleImages::NamesNew(const ComputedStyle& style) const {
  Requests requests;
  AddAllOf(style, requests);
  return std::ranges::any_of(requests, [this](const Request& request) {
    return !by_value_.contains(request.url.get());
  });
}

void StyleImages::AddVisibleImages(
    absl::flat_hash_set<const Resource*>& visible) const {
  for (const LayoutObject* object = document_->GetLayoutView(); object;
       object = object->NextInPreOrder()) {
    // Only a LayoutBox has a priority to give.
    const auto* const box = DynamicTo<LayoutBox>(object);
    if (!box) {
      continue;
    }
    Requests requests;
    for (const CssPropertyId property : kImageProperties) {
      // Those two have a box of their own for the image, which is a client of
      // it.
      if (property != CssPropertyId::kContent &&
          property != CssPropertyId::kListStyleImage) {
        AddImagesOf(property, box->Style(), requests);
      }
    }
    if (requests.empty() || !IsContentBoxInView(*box)) {
      continue;
    }
    for (const Request& request : requests) {
      // What observes the images of a cross-fade is the cross-fade, which says
      // nothing of where it is.
      const Resource* const resource =
          request.is_of_crossfade ? nullptr : ResourceOf(*request.url);
      if (resource) {
        visible.insert(resource);
      }
    }
  }
}

void StyleImages::AddImagesOf(CssPropertyId property,
                              const ComputedStyle& style,
                              Requests& requests) const {
  switch (property) {
    case CssPropertyId::kBackgroundImage:
      for (const FillLayer& layer : style.BackgroundLayers().Layers()) {
        AddImage(layer.image.get(), Kind::kImage, requests);
      }
      return;
    case CssPropertyId::kBorderImageSource:
      AddImage(style.BorderImageSource(), Kind::kImage, requests);
      return;
    case CssPropertyId::kContent:
      if (const ContentData* const content = style.Content()) {
        for (const ContentData::Item& item : content->GetItems()) {
          if (const auto* const image =
                  std::get_if<ContentData::Image>(&item)) {
            AddImage(image->get(), Kind::kImage, requests);
          }
        }
      }
      return;
    case CssPropertyId::kCursor:
      if (const CursorList* const cursors = style.Cursors()) {
        for (const CursorList::Cursor& cursor : cursors->Cursors()) {
          AddImage(cursor.image.get(), Kind::kImage, requests);
        }
      }
      return;
    case CssPropertyId::kListStyleImage:
      AddImage(style.ListStyleImage(), Kind::kImage, requests);
      return;
    case CssPropertyId::kMaskImage:
      for (const FillLayer& layer : style.MaskLayers().Layers()) {
        const auto* const url =
            layer.image ? DynamicTo<CssUriValue>(&layer.image->Value())
                        : nullptr;
        if (!url || !IsLocal(*url)) {
          AddImage(layer.image.get(), Kind::kCorsImage, requests);
        }
      }
      return;
    case CssPropertyId::kShapeOutside:
      if (const ShapeValue* const shape = style.ShapeOutside()) {
        AddImage(shape->GetImage(), Kind::kCorsImage, requests);
      }
      return;
    case CssPropertyId::kWebkitBoxReflect:
      if (const StyleReflection* const reflection = style.BoxReflect()) {
        AddImage(reflection->Mask().GetImage(), Kind::kImage, requests);
      }
      return;
    case CssPropertyId::kWebkitMaskBoxImageSource:
      AddImage(style.MaskBoxImageSource(), Kind::kImage, requests);
      return;
    default:
      NOTREACHED();
  }
}

void StyleImages::AddFiltersOf(const ComputedStyle& style,
                               Requests& requests) const {
  for (const FilterOperations* const filters :
       {&style.Filter(), &style.BackdropFilter()}) {
    for (const FilterOperation& filter : *filters) {
      if (filter.source && !IsLocal(*filter.source)) {
        requests.emplace_back(filter.source, Kind::kSvgDocument);
      }
    }
  }
}

void StyleImages::DidSizeContainer(Element& container, bool has_other_styles) {
  // All that is around the container has its styles by now.
  AddAftersBefore(nullptr);
  const auto found = waiting_places_.find(&container);
  if (found == waiting_places_.end()) {
    return;
  }
  const auto [first, last] = found->second;
  for (size_t i = first; i <= last; ++i) {
    const WaitingStyles* const waiting = waiting_styles_[i];
    if (!waiting) {
      continue;
    }
    Element& waits_for = waiting->GetContainer();
    if (has_other_styles) {
      if (!IsInFlatTreeOf(waits_for, container)) {
        continue;
      }
      // What waits in them next comes after all that waits now.
      for (const Element* around = &waits_for; around != &container;
           around = around->FlatTreeParentElement()) {
        waiting_places_.erase(around);
      }
    } else if (&waits_for == &container) {
      waiting->AddFinalTo(*this);
    } else {
      continue;
    }
    waiting_styles_.set(i, nullptr);
  }
  if (has_other_styles) {
    waiting_places_.erase(&container);
  }
}

void StyleImages::Load() {
  AddAftersBefore(nullptr);
  for (size_t i = 0; i < waiting_styles_.size(); ++i) {
    if (const WaitingStyles* const waiting = waiting_styles_[i]) {
      waiting->AddFinalTo(*this);
    }
  }
  waiting_styles_.clear();
  waiting_places_.clear();
  AddAftersBefore(nullptr);
  const Requests requests = std::exchange(requests_, {});
  for (const Request& request : requests) {
    Load(request);
  }
  for (size_t i = 0; i < waiting_images_.size(); ++i) {
    waiting_images_[i]->DidLoadStyleImages();
  }
  waiting_images_.clear();
  if (images_.size() >= next_look_) {
    ForgetUnused();
  }
}

bool StyleImages::HasAskedFor(const CssUriValue& url) const {
  const auto found = by_value_.find(&url);
  return found != by_value_.end() && found->second != kNotLoaded;
}

Resource* StyleImages::ResourceOf(const CssUriValue& url) const {
  const auto found = by_value_.find(&url);
  return found != by_value_.end() && found->second != kNotLoaded
             ? images_[found->second]->GetResource()
             : nullptr;
}

const CssImageSetValue::Option* StyleImages::BestOptionOf(
    const CssImageSetValue& set) const {
  // CSSImageSetValue::GetBestOption(), for a screen of `scale` device pixels to
  // one of CSS.
  const Window* const window = document_->DefaultView();
  if (!window) {
    return nullptr;
  }
  const double scale = window->LayoutZoomFactor();
  const CssImageSetValue::Option* best = nullptr;
  double best_resolution = 0;
  for (const CssImageSetValue::Option& option : set.Options()) {
    const double resolution = ResolutionOf(option);
    if (resolution <= 0 ||
        (option.type &&
         !IsSupportedImageMimeType(base::UTF16ToUTF8(*option.type)))) {
      continue;
    }
    // The lowest resolution that is enough, or the highest where none is. Of
    // two with the same one, the first.
    const bool is_better =
        best_resolution < scale
            ? resolution > best_resolution
            : resolution >= scale && resolution < best_resolution;
    if (!best || is_better) {
      best = &option;
      best_resolution = resolution;
    }
  }
  // StyleImageLoader::ResolveImageSet() takes no other image than a url() or a
  // gradient.
  return best && !CssCrossfadeValue::Is(*best->image) &&
                 !CssPaintValue::Is(*best->image)
             ? best
             : nullptr;
}

double StyleImages::ResolutionOf(const CssImageSetValue::Option& option) {
  return option.resolution ? option.resolution->GetValueIfKnown().value_or(0)
                           : 1;
}

void StyleImages::AddWaiting(LayoutImageResourceStyleImage& image) {
  waiting_images_.push_back(&image);
}

void StyleImages::RemoveWaiting(LayoutImageResourceStyleImage& image) {
  waiting_images_.EraseIf([&image](const LayoutImageResourceStyleImage* item) {
    return item == &image;
  });
}

bool StyleImages::AddClient(const CssCrossfadeValue& value) {
  return ++crossfade_clients_[&value] == 1;
}

void StyleImages::RemoveClient(const CssCrossfadeValue& value) {
  const auto clients = crossfade_clients_.find(&value);
  CHECK(clients != crossfade_clients_.end());
  if (--clients->second == 0) {
    crossfade_clients_.erase(clients);
  }
}

void StyleImages::AddImage(const StyleImage* image,
                           Kind kind,
                           Requests& requests) const {
  if (image) {
    AddImage(image->Value(), kind, requests);
  }
}

void StyleImages::AddImage(const CssValue& value,
                           Kind kind,
                           Requests& requests) const {
  // StyleImageLoader::Load(). A gradient, a color, paint() and the `none` of a
  // cross-fade load nothing.
  if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
    requests.emplace_back(base::WrapRefCounted(url), kind);
  } else if (const auto* const pair = DynamicTo<CssCrossfadeValue>(&value)) {
    const size_t first = requests.size();
    AddImage(pair->FromImage(), kind, requests);
    AddImage(pair->ToImage(), kind, requests);
    for (Request& request : base::span(requests).subspan(first)) {
      request.is_of_crossfade = true;
    }
  } else if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
    const CssImageSetValue::Option* const best = BestOptionOf(*set);
    if (const auto* const best_url =
            best ? DynamicTo<CssUriValue>(best->image.get()) : nullptr) {
      requests.emplace_back(base::WrapRefCounted(best_url), kind);
    }
  }
}

void StyleImages::KeepNew(Requests& requests) {
  Requests kept;
  for (Request& request : requests) {
    if (by_value_.try_emplace(request.url.get(), kNotLoaded).second) {
      kept.push_back(std::move(request));
    }
  }
  requests = std::move(kept);
}

bool StyleImages::HasLocalMask(const ComputedStyle& style) const {
  return std::ranges::any_of(
      style.MaskLayers().Layers(), [this](const FillLayer& layer) {
        const auto* const url =
            layer.image ? DynamicTo<CssUriValue>(&layer.image->Value())
                        : nullptr;
        return url && IsLocal(*url);
      });
}

bool StyleImages::IsLocal(const CssUriValue& url) const {
  // CSSUrlData::IsLocal().
  const CssUrlData& data = url.UrlData();
  return data.IsLocal() || WithoutFragment(data.ResolvedUrl()) ==
                               WithoutFragment(GURL(document_->url()));
}

void StyleImages::AddAftersBefore(const Element* element) {
  while (!after_elements_.empty() &&
         !(element && IsInFlatTreeOf(*element, *after_elements_.back()))) {
    AddRequestsOf(*after_styles_.back());
    after_elements_.pop_back();
    after_styles_.pop_back();
  }
}

void StyleImages::Load(const Request& request) {
  const FetchParameters params = PrepareFetch(request);
  Resource* resource = nullptr;
  if (request.kind == Kind::kSvgDocument) {
    resource = Fetch(request, params);
  } else {
    // StyleImageCache::CacheImageContent(). A data: or a blob: URL is another
    // one for each fragment.
    const GURL url = params.url.SchemeIsHTTPOrHTTPS()
                         ? WithoutFragment(params.url)
                         : params.url;
    size_t& place =
        by_url_.try_emplace(url.possibly_invalid_spec(), images_.size())
            .first->second;
    resource = place < images_.size() ? images_[place]->GetResource() : nullptr;
    if (!resource || resource->ErrorOccurred() ||
        (params.mode == FetchMode::kCors && !resource->IsCorsSameOrigin())) {
      place = images_.size();
      resource = Fetch(request, params);
    }
  }
  AddImageOf(request.url, resource);
}

void StyleImages::AddImageOf(scoped_refptr<const CssUriValue> url,
                             Resource* resource) {
  by_value_[url.get()] = images_.size();
  auto* const image =
      bindings::MakeGarbageCollected<Image>(std::move(url), resource);
  images_.push_back(image);
  if (resource) {
    resource->AddClient(image);
  }
}

FetchParameters StyleImages::PrepareFetch(const Request& request) const {
  const CssUrlData& data = request.url->UrlData();
  FetchParameters params;
  params.type = request.kind == Kind::kSvgDocument ? ResourceType::kSVGDocument
                                                   : ResourceType::kImage;
  params.initiator_name =
      request.url->Initiator().empty() ? u"css" : request.url->Initiator();
  // ExternalSVGResourceDocumentContent::Load() does not tell of the sheet.
  params.from_origin_dirty_style_sheet =
      request.kind != Kind::kSvgDocument && !data.IsFromOriginCleanStyleSheet();
  PrepareFetchOfCssUrl(*document_, data, params);
  if (request.kind != Kind::kSvgDocument && data.ResolvedUrl().is_empty() &&
      !data.UnresolvedUrl().empty()) {
    // An image that did not resolve, as in a sheet of a data: URL, may by now,
    // which Blink tries for neither a filter nor a font.
    params.url = document_->CompleteUrlKeepingFailure(data.UnresolvedUrl());
  }
  if (data.Modifiers().cross_origin !=
      CssUrlRequestModifiers::CrossOrigin::kNotSet) {
    return params;
  }
  switch (request.kind) {
    case Kind::kImage:
      break;
    case Kind::kCorsImage:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kSameOrigin;
      break;
    case Kind::kSvgDocument:
      params.mode = FetchMode::kSameOrigin;
      break;
  }
  return params;
}

Resource* StyleImages::Fetch(const Request& request,
                             const FetchParameters& params) {
  if (params.url.is_valid()) {
    return document_->Fetcher().RequestResource(params);
  }
  // ResourceFetcher::PrepareRequest() blocks a URL that does not resolve, with
  // the reports and the entry that SVGFEImageElement::FetchImageResource() has
  // for one too.
  if (Window* const window = document_->DefaultView()) {
    window->CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kImage,
                               params.url);
    if (!params.from_origin_dirty_style_sheet) {
      window->AddBlockedResourceTiming(params.url, params.initiator_name,
                                       /*render_blocking=*/false);
    }
  }
  return nullptr;
}

void StyleImages::ForgetUnused() {
  by_value_.clear();
  // Where each image goes, or kNotLoaded for one that goes nowhere.
  std::vector<size_t> new_places;
  new_places.reserve(images_.size());
  size_t kept = 0;
  images_.EraseIf([this, &new_places, &kept](Image* image) {
    if (!image->IsUsed()) {
      if (Resource* const resource = image->GetResource()) {
        resource->RemoveClient(image);
      }
      new_places.push_back(kNotLoaded);
      return true;
    }
    new_places.push_back(kept);
    by_value_.emplace(&image->Url(), kept);
    ++kept;
    return false;
  });
  absl::erase_if(by_url_, [&new_places](const auto& entry) {
    return new_places[entry.second] == kNotLoaded;
  });
  for (auto& [url, place] : by_url_) {
    place = new_places[place];
  }
  next_look_ = std::max(kFirstLook, images_.size() * 2);
}

}  // namespace mitto
