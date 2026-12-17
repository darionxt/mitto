// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// Copyright (C) 2006 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright 2024 Google LLC
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// What Blink's image decoders read of an image before they decode a pixel:
// which decoder takes it, by its first bytes, also while the rest of it still
// loads, and its size, with the orientation and density that its EXIF
// metadata gives. An SVG image's natural dimensions come from its root
// element, as Blink's SVGImage lays it out. The Page decodes no pixels, so an
// image whose header reads is one that loads.
//
// Upstream: third_party/blink/renderer/platform/image-decoders/image_decoder.cc
// Upstream: third_party/blink/renderer/platform/image-decoders/avif/avif_image_decoder.cc
// Upstream: third_party/crabbyavif/src/src/parser/mp4box.rs
// Upstream: third_party/blink/renderer/platform/graphics/bitmap_image.cc
// Upstream: third_party/blink/renderer/core/svg/graphics/svg_image.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root.cc
// Upstream: third_party/blink/renderer/core/layout/natural_sizing_info.cc

#ifndef MITTO_DOM_IMAGE_HEADER_H_
#define MITTO_DOM_IMAGE_HEADER_H_

#include <optional>
#include <string_view>

#include "mitto/bindings/runtime_feature_set.h"

namespace mitto {

// Blink's NaturalSizingInfo: natural dimensions that an SVG image may lack,
// and a natural aspect ratio.
struct NaturalSizingInfo {
  float width = 0;
  float height = 0;
  bool has_width = false;
  bool has_height = false;
  // Width over height, as a width and a height; both 0 for none.
  float aspect_width = 0;
  float aspect_height = 0;
};

struct ImageHeader {
  enum class Kind {
    kBitmap,
    kSvg,
  };

  Kind kind = Kind::kBitmap;
  // A bitmap's size as Blink's Image::Size(kRespectImageOrientation) gives
  // it: density corrected by its EXIF resolution, then turned by its
  // orientation.
  int width = 0;
  int height = 0;
  // An SVG image's natural dimensions.
  NaturalSizingInfo sizing;
};

// The header of `body`, whole as the response gave it, with the response's
// MIME type essence `mime_type`: an SVG image for image/svg+xml, and a
// bitmap that a decoder of Chrome's takes otherwise. Nullopt for an image
// that Blink would fail with a decode error: no decoder for its bytes, no
// size, or an SVG image without an svg root element. `features` are the
// Page's, for the lengths of an SVG image's root element.
std::optional<ImageHeader> ReadImageHeader(
    std::string_view body,
    std::string_view mime_type,
    const bindings::RuntimeFeatureSet& features);

// What BitmapImage::SetData() finds of a bitmap's body that still loads, of
// which `body` is what has come.
enum class LoadingImageSniff {
  // Too little to choose a decoder by, as
  // ImageDecoder::HasSufficientDataToSniffMimeType() says.
  kNeedsMoreData,
  // A decoder of Chrome's takes it by its signature.
  kDecoderFound,
  // None does, which ImageResourceContent::UpdateImage() makes a decode
  // error.
  kNoDecoder,
};
LoadingImageSniff SniffLoadingImage(std::string_view body);

// Blink's ConcreteObjectSize(): the CSS default sizing algorithm, for an
// object with `sizing` in a box of `default_width` by `default_height`.
void ConcreteObjectSize(const NaturalSizingInfo& sizing,
                        float default_width,
                        float default_height,
                        float& width,
                        float& height);

}  // namespace mitto

#endif  // MITTO_DOM_IMAGE_HEADER_H_
