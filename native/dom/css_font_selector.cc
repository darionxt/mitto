// Copyright (C) 2007, 2008, 2011 Apple Inc. All rights reserved.
//           (C) 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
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
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_font_selector.cc
// Upstream: third_party/blink/renderer/core/css/css_font_selector_base.cc

#include "mitto/dom/css_font_selector.h"

#include "mitto/dom/css_segmented_font_face.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/segmented_font_data.h"

namespace mitto {

CssFontSelector::CssFontSelector(FontFaceCache& cache) : cache_(&cache) {}

CssFontSelector::~CssFontSelector() = default;

bool CssFontSelector::HasFaces() const {
  return cache_ && !cache_->IsEmpty();
}

scoped_refptr<const fonts::SegmentedFontData> CssFontSelector::GetFontData(
    const fonts::FontDescription& description,
    std::u16string_view family) {
  if (!HasFaces()) {
    return nullptr;
  }
  CssSegmentedFontFace* const faces =
      cache_->Get(description.GetFontSelectionRequest(), family);
  return faces ? faces->GetFontData(description) : nullptr;
}

void CssFontSelector::WillUseFontData(const fonts::FontDescription& description,
                                      std::u16string_view family,
                                      std::u16string_view text) {
  if (!HasFaces()) {
    return;
  }
  if (CssSegmentedFontFace* const faces =
          cache_->Get(description.GetFontSelectionRequest(), family)) {
    faces->WillUseFontData(text);
  }
}

}  // namespace mitto
