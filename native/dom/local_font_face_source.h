// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// `local()`: a font of the Machine's, by its full name or its PostScript name.
// Blink looks for it on another thread on Windows, and has none until it finds
// it; the Machine's fonts are known at once.
//
// Upstream: third_party/blink/renderer/core/css/local_font_face_source.h

#ifndef MITTO_DOM_LOCAL_FONT_FACE_SOURCE_H_
#define MITTO_DOM_LOCAL_FONT_FACE_SOURCE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/css_font_face_source.h"
#include "mitto/fonts/font_custom_platform_data.h"

namespace mitto {

class LocalFontFaceSource final : public CssFontFaceSource {
 public:
  // `font` is null if the Machine has none of the name.
  explicit LocalFontFaceSource(
      scoped_refptr<const fonts::FontCustomPlatformData> font);
  ~LocalFontFaceSource() override;

  // CssFontFaceSource:
  bool IsLocalNonBlocking() const override;
  bool IsValid() const override;

 protected:
  scoped_refptr<const fonts::SimpleFontData> CreateFontData(
      const fonts::FontDescription& description,
      const fonts::FontSelectionCapabilities& capabilities) override;

 private:
  const scoped_refptr<const fonts::FontCustomPlatformData> font_;
};

}  // namespace mitto

#endif  // MITTO_DOM_LOCAL_FONT_FACE_SOURCE_H_
