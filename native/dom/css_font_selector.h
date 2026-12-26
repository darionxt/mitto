// Copyright (C) 2007, 2008, 2011 Apple Inc. All rights reserved.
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
// Gives the text of a document the faces that the document has of its own.
// Blink's also gives the families of Chrome's settings for generic ones, which
// fonts::FontCache does here.
//
// Upstream: third_party/blink/renderer/core/css/css_font_selector.h
// Upstream: third_party/blink/renderer/core/css/css_font_selector_base.h

#ifndef MITTO_DOM_CSS_FONT_SELECTOR_H_
#define MITTO_DOM_CSS_FONT_SELECTOR_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/font_face_cache.h"
#include "mitto/fonts/font_selector.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class CssFontSelector final : public fonts::FontSelector {
 public:
  // Styles may keep the selector longer than the document lives, whose
  // StyleEngine has the cache.
  explicit CssFontSelector(FontFaceCache& cache);

  // For StyleEngine::FontsNeedUpdate(), which tells the document too.
  using FontSelector::FontFaceInvalidated;

  // fonts::FontSelector:
  bool HasFaces() const override;
  scoped_refptr<const fonts::SegmentedFontData> GetFontData(
      const fonts::FontDescription& description,
      std::u16string_view family) override;
  void WillUseFontData(const fonts::FontDescription& description,
                       std::u16string_view family,
                       std::u16string_view text) override;

 private:
  ~CssFontSelector() override;

  const cppgc::WeakPersistent<FontFaceCache> cache_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_FONT_SELECTOR_H_
