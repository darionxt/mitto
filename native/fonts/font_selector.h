// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a page's own faces, those of `@font-face` and of `FontFace`, come from.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_selector.h
// Upstream: third_party/blink/renderer/platform/fonts/font_invalidation_reason.h
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_map.h

#ifndef MITTO_FONTS_FONT_SELECTOR_H_
#define MITTO_FONTS_FONT_SELECTOR_H_

#include <string_view>

#include "base/containers/linked_list.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"

namespace mitto::fonts {

class FontFallbackList;
class SegmentedFontData;
struct FontDescription;

enum class FontInvalidationReason {
  kGeneralInvalidation,
  kFontFaceLoaded,
  kFontFaceDeleted,
};

// Gives a document's own faces to its fonts, which ask it before they ask the
// Machine. Neither its functions nor a face's load that they begin may run
// script or change the faces before they return, as style and layout call them.
class FontSelector : public base::RefCounted<FontSelector> {
 public:
  FontSelector(const FontSelector&) = delete;
  FontSelector& operator=(const FontSelector&) = delete;

  // False if the document has no face at all, for which nobody has to ask.
  virtual bool HasFaces() const;

  // The faces of a family that fit a style best, or null if the document has
  // none of that name, or none that gives a font. A face that still loads gives
  // one of FontCache::GetLoadingFallbackFontData(). `family` is as the style
  // has it, with its case, and never a generic one.
  virtual scoped_refptr<const SegmentedFontData> GetFontData(
      const FontDescription& description,
      std::u16string_view family) = 0;

  // Tells that `text` is to be laid out in a style whose first family is
  // `family`, so that the load of a face for it may begin.
  virtual void WillUseFontData(const FontDescription& description,
                               std::u16string_view family,
                               std::u16string_view text) = 0;

 protected:
  friend class base::RefCounted<FontSelector>;

  FontSelector();
  virtual ~FontSelector();

  // Makes each font that the reason concerns look for its faces again when it
  // is used next. To lay the text out again is the caller's part.
  void FontFaceInvalidated(FontInvalidationReason reason);

 private:
  friend class FontFallbackList;

  // Those that asked for faces, each as long as it lives.
  base::LinkedList<FontFallbackList> lists_;
  // Whether a font asks for something just now.
  bool is_asked_ = false;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_SELECTOR_H_
