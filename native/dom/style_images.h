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
//
// The images that the styles of a document name, such as that of
// `background-image`, and the SVG documents that a filter names.
//
// Blink loads them as it resolves a style, and keeps each in the value that
// names it. Here a style is resolved when something asks for it, so that the
// loads would come in the order of the questions. The box tree goes through the
// styles in Blink's order instead, and tells this of each new one.
//
// The styles in a size container are final only once layout has given it its
// size, before which Blink makes none. So what they name waits for that.
//
// Known Gaps: the images of `::first-letter`, `::first-line` and the
// pseudo-elements in the user agent's shadow trees do not load, nor the SVG
// documents that `clip-path`, `fill`, `stroke` and the markers name.
//
// Upstream: third_party/blink/renderer/core/css/resolver/element_style_resources.cc
// Upstream: third_party/blink/renderer/core/css/css_image_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_generator_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_set_value.cc
// Upstream: third_party/blink/renderer/core/css/css_image_set_option_value.cc
// Upstream: third_party/blink/renderer/core/css/style_image_cache.cc
// Upstream: third_party/blink/renderer/core/svg/svg_resource.cc
// Upstream: third_party/blink/renderer/platform/wtf/hash_functions.h
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_DOM_STYLE_IMAGES_H_
#define MITTO_DOM_STYLE_IMAGES_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/dom/heap_vector.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class CssValue;
class Document;
class Element;
class LayoutImageResourceStyleImage;
class Resource;
class StyleImage;
enum PseudoId : uint8_t;
struct FetchParameters;

class StyleImages final : public cppgc::GarbageCollected<StyleImages> {
 public:
  explicit StyleImages(Document& document);
  StyleImages(const StyleImages&) = delete;
  StyleImages& operator=(const StyleImages&) = delete;
  ~StyleImages();

  void Trace(cppgc::Visitor* visitor) const;

  // StyleResolverState::LoadPendingResources(): Load() loads what `style`
  // names, the new style of `element` or of its pseudo-element `pseudo_id`,
  // unless it did before. The elements come in the order of the flat tree, each
  // before its pseudo-elements. A style that goes by the size of `container`,
  // which may be null, waits until DidSizeContainer().
  void Add(Element& element,
           PseudoId pseudo_id,
           const ComputedStyle& style,
           Element* container);
  // Layout has given `container` its size. The styles that waited for it are
  // final, or are of no use if `has_other_styles`, and the new ones come next.
  void DidSizeContainer(Element& container, bool has_other_styles);
  // Whether some style waits for DidSizeContainer().
  bool HasWaiting() const { return !waiting_styles_.empty(); }
  // Those that still wait are in containers that layout gives no size.
  void Load();
  // Has what `style` names be what `old_style`, which is equal to it and of the
  // same rules, got for the same, also what failed. Leaves out what that one
  // still waits for.
  void KeepImagesOf(const ComputedStyle& old_style, const ComputedStyle& style);
  // Whether `style` names something that Add() has not had yet.
  bool NamesNew(const ComputedStyle& style) const;

  // Whether Load() has asked for the url() of a style, and what it got, which
  // is null too where nothing was fetched.
  bool HasAskedFor(const CssUriValue& url) const;
  Resource* ResourceOf(const CssUriValue& url) const;
  // What `set` shows on the document's screen, or null for none.
  const CssImageSetValue::Option* BestOptionOf(
      const CssImageSetValue& set) const;
  static double ResolutionOf(const CssImageSetValue::Option& option);
  // Adds the images that a box in the view of its frame has by its style to
  // `visible`, just after a layout, as LayoutObject::UpdateImageObservers()
  // makes each box an observer of its images.
  void AddVisibleImages(absl::flat_hash_set<const Resource*>& visible) const;
  // The next Load() tells `image` that it is done.
  void AddWaiting(LayoutImageResourceStyleImage& image);
  void RemoveWaiting(LayoutImageResourceStyleImage& image);
  // CSSImageGeneratorValue::AddClient() and RemoveClient(). The first returns
  // whether `value` had none.
  bool AddClient(const CssCrossfadeValue& value);
  void RemoveClient(const CssCrossfadeValue& value);

 private:
  class Image;
  class WaitingStyles;

  // What of a style names something to load, by how it is loaded.
  enum class Kind {
    kImage,
    // As the property has it, the document has to be able to read the image.
    kCorsImage,
    // The document that a url() of a filter names.
    kSvgDocument,
  };
  struct Request {
    Request(scoped_refptr<const CssUriValue> url, Kind kind);
    Request(const Request&);
    Request& operator=(const Request&);
    ~Request();

    scoped_refptr<const CssUriValue> url;
    Kind kind;
    // Whether a cross-fade names it, and not the style itself.
    bool is_of_crossfade = false;
  };
  using Requests = std::vector<Request>;

  // Adds all that `style` names to `requests`.
  void AddAllOf(const ComputedStyle& style, Requests& requests) const;
  // Adds all that `property`, or the filters, of `style` name to `requests`.
  void AddImagesOf(CssPropertyId property,
                   const ComputedStyle& style,
                   Requests& requests) const;
  void AddFiltersOf(const ComputedStyle& style, Requests& requests) const;
  void AddImage(const StyleImage* image, Kind kind, Requests& requests) const;
  void AddImage(const CssValue& value, Kind kind, Requests& requests) const;
  // Adds what `style` names, and was not asked for before, to `requests_`.
  void AddRequestsOf(const ComputedStyle& style);
  // Takes out what was asked for before, and marks the rest as asked for.
  void KeepNew(Requests& requests);
  // Whether the document has an element of its own for the URL of a mask.
  bool IsLocal(const CssUriValue& url) const;
  // Whether `style` has such a mask, which loads nothing, but counts among the
  // properties that wait for their images, whose number decides their order.
  bool HasLocalMask(const ComputedStyle& style) const;
  // Add() of a style that waits for nothing.
  void AddFinal(Element& element,
                PseudoId pseudo_id,
                const ComputedStyle& style);
  // Has the ::after of each element load now that `element`, the next one, is
  // not in, or of each one if it is null.
  void AddAftersBefore(const Element* element);

  void Load(const Request& request);
  // Has `resource`, which may be null, be what `url` has loaded.
  void AddImageOf(scoped_refptr<const CssUriValue> url, Resource* resource);
  // CSSImageValue::PrepareFetch() and that of an SVG document.
  FetchParameters PrepareFetch(const Request& request) const;
  // Null for a request that is blocked.
  Resource* Fetch(const Request& request, const FetchParameters& params);
  // Lets go of the images whose values are gone, as Blink's garbage collector
  // does.
  void ForgetUnused();

  const cppgc::Member<Document> document_;
  // One for each url() that was loaded, for which nothing loads again, also
  // after a failure.
  HeapVector<Image> images_;
  // Their places in `images_`, or none yet for what waits for Load().
  absl::flat_hash_map<const CssUriValue*, size_t> by_value_;
  // StyleImageCache: the last one of each URL, an HTTP one without its
  // fragment.
  absl::flat_hash_map<std::string, size_t> by_url_;
  // How many there are when ForgetUnused() next looks.
  size_t next_look_;

  Requests requests_;
  // The elements whose descendants come before their ::after, and the styles of
  // those.
  HeapVector<Element> after_elements_;
  std::vector<scoped_refptr<const ComputedStyle>> after_styles_;
  // Null for those that wait no more.
  HeapVector<WaitingStyles> waiting_styles_;
  // The images of boxes that are newer than the last Load().
  HeapVector<LayoutImageResourceStyleImage> waiting_images_;
  // How many clients each has, which keep it alive.
  absl::flat_hash_map<const CssCrossfadeValue*, size_t> crossfade_clients_;
  // The first and the last place there of what waits in an element, so that a
  // container looks at no other's.
  absl::flat_hash_map<const Element*, std::pair<size_t, size_t>>
      waiting_places_;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_IMAGES_H_
