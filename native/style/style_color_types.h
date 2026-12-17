// Copyright 2016 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties that take a color or auto.
//
// Upstream: third_party/blink/renderer/core/css/style_auto_color.h
// Upstream: third_party/blink/renderer/core/css/style_caret_color.h
// Upstream: third_party/blink/renderer/core/style/style_scrollbar_color.h

#ifndef MITTO_STYLE_STYLE_COLOR_TYPES_H_
#define MITTO_STYLE_STYLE_COLOR_TYPES_H_

#include <optional>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "mitto/style/style_color.h"

namespace mitto {

class StyleAutoColor {
 public:
  static StyleAutoColor AutoColor() { return StyleAutoColor(); }

  explicit StyleAutoColor(StyleColor color);
  StyleAutoColor(const StyleAutoColor& other);
  StyleAutoColor(StyleAutoColor&& other);
  StyleAutoColor& operator=(const StyleAutoColor& other);
  StyleAutoColor& operator=(StyleAutoColor&& other);
  ~StyleAutoColor();

  bool operator==(const StyleAutoColor& other) const = default;

  bool IsAutoColor() const { return !color_; }
  bool DependsOnCurrentColor() const {
    return color_ && color_->DependsOnCurrentColor();
  }
  const StyleColor& ToStyleColor() const {
    CHECK(color_);
    return *color_;
  }

 private:
  StyleAutoColor();

  std::optional<StyleColor> color_;
};

// caret-color: the caret's color and that of the character under a block caret.
class StyleCaretColor {
 public:
  // auto.
  StyleCaretColor();
  StyleCaretColor(StyleAutoColor fill_color, StyleAutoColor text_color);
  StyleCaretColor(const StyleCaretColor& other);
  StyleCaretColor(StyleCaretColor&& other);
  StyleCaretColor& operator=(const StyleCaretColor& other);
  StyleCaretColor& operator=(StyleCaretColor&& other);
  ~StyleCaretColor();

  bool operator==(const StyleCaretColor& other) const = default;

  bool IsAutoColor() const { return fill_color_.IsAutoColor(); }
  bool DependsOnCurrentColor() const {
    return fill_color_.DependsOnCurrentColor() ||
           text_color_.DependsOnCurrentColor();
  }
  const StyleAutoColor& FillColor() const { return fill_color_; }
  const StyleAutoColor& TextColor() const { return text_color_; }

 private:
  StyleAutoColor fill_color_ = StyleAutoColor::AutoColor();
  StyleAutoColor text_color_ = StyleAutoColor::AutoColor();
};

// scrollbar-color, whose auto is null.
class StyleScrollbarColor : public base::RefCounted<StyleScrollbarColor> {
 public:
  StyleScrollbarColor(StyleColor thumb_color, StyleColor track_color);
  StyleScrollbarColor(const StyleScrollbarColor&) = delete;
  StyleScrollbarColor& operator=(const StyleScrollbarColor&) = delete;

  bool operator==(const StyleScrollbarColor& other) const {
    return thumb_color_ == other.thumb_color_ &&
           track_color_ == other.track_color_;
  }

  const StyleColor& GetThumbColor() const { return thumb_color_; }
  const StyleColor& GetTrackColor() const { return track_color_; }

 private:
  friend class base::RefCounted<StyleScrollbarColor>;
  ~StyleScrollbarColor();

  const StyleColor thumb_color_;
  const StyleColor track_color_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_COLOR_TYPES_H_
