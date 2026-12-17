// Copyright 2016 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_color_types.h"

#include <utility>

namespace mitto {

StyleAutoColor::StyleAutoColor() = default;

StyleAutoColor::StyleAutoColor(StyleColor color) : color_(std::move(color)) {}

StyleAutoColor::StyleAutoColor(const StyleAutoColor& other) = default;

StyleAutoColor::StyleAutoColor(StyleAutoColor&& other) = default;

StyleAutoColor& StyleAutoColor::operator=(const StyleAutoColor& other) =
    default;

StyleAutoColor& StyleAutoColor::operator=(StyleAutoColor&& other) = default;

StyleAutoColor::~StyleAutoColor() = default;

StyleCaretColor::StyleCaretColor() = default;

StyleCaretColor::StyleCaretColor(StyleAutoColor fill_color,
                                 StyleAutoColor text_color)
    : fill_color_(std::move(fill_color)), text_color_(std::move(text_color)) {}

StyleCaretColor::StyleCaretColor(const StyleCaretColor& other) = default;

StyleCaretColor::StyleCaretColor(StyleCaretColor&& other) = default;

StyleCaretColor& StyleCaretColor::operator=(const StyleCaretColor& other) =
    default;

StyleCaretColor& StyleCaretColor::operator=(StyleCaretColor&& other) = default;

StyleCaretColor::~StyleCaretColor() = default;

StyleScrollbarColor::StyleScrollbarColor(StyleColor thumb_color,
                                         StyleColor track_color)
    : thumb_color_(std::move(thumb_color)),
      track_color_(std::move(track_color)) {}

StyleScrollbarColor::~StyleScrollbarColor() = default;

}  // namespace mitto
