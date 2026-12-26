// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The font of a face that a page makes of an ArrayBuffer.
//
// Upstream: third_party/blink/renderer/core/css/binary_data_font_face_source.h

#ifndef MITTO_DOM_BINARY_DATA_FONT_FACE_SOURCE_H_
#define MITTO_DOM_BINARY_DATA_FONT_FACE_SOURCE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/css_font_face_source.h"
#include "mitto/fonts/font_custom_platform_data.h"

namespace mitto {

class BinaryDataFontFaceSource final : public CssFontFaceSource {
 public:
  // `font` is null if no font can be made of the bytes.
  explicit BinaryDataFontFaceSource(
      scoped_refptr<const fonts::FontCustomPlatformData> font);
  ~BinaryDataFontFaceSource() override;

  // CssFontFaceSource:
  bool IsValid() const override;

 protected:
  scoped_refptr<const fonts::SimpleFontData> CreateFontData(
      const fonts::FontDescription& description,
      const fonts::FontSelectionCapabilities& capabilities) override;

 private:
  const scoped_refptr<const fonts::FontCustomPlatformData> font_;
};

}  // namespace mitto

#endif  // MITTO_DOM_BINARY_DATA_FONT_FACE_SOURCE_H_
