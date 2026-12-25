// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which engine Chrome on Windows gives a page's font file to. Each has its own
// rules for a line's height and a glyph's advance.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/font_format_check.h

#ifndef MITTO_FONTS_FONT_FORMAT_CHECK_H_
#define MITTO_FONTS_FONT_FORMAT_CHECK_H_

#include <hb.h>
#include <stdint.h>

namespace mitto::fonts {

enum class FontEngine : uint8_t { kDirectWrite, kFontations };

// The engine for a font that the sanitizer has let through.
FontEngine GetFontEngine(const hb_face_t& face);

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FORMAT_CHECK_H_
