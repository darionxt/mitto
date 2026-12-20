// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The hyphen at the end of a line that breaks inside a word, shaped.
//
// Upstream: third_party/blink/renderer/core/layout/inline/hyphen_result.h
// Upstream: third_party/blink/renderer/core/layout/inline/hyphen_result.cc

#ifndef MITTO_LAYOUT_INLINE_HYPHEN_RESULT_H_
#define MITTO_LAYOUT_INLINE_HYPHEN_RESULT_H_

#include <string>

#include "mitto/fonts/shape_result.h"
#include "mitto/geometry/layout_unit.h"

namespace mitto {

class ComputedStyle;

// Hyphen glyphs and their width, of one line.
class HyphenResult {
 public:
  HyphenResult();
  explicit HyphenResult(const ComputedStyle& style);
  HyphenResult(const HyphenResult&);
  HyphenResult& operator=(const HyphenResult&);
  ~HyphenResult();

  explicit operator bool() const { return !!shape_result_; }

  const std::u16string& Text() const { return text_; }
  const fonts::ShapeResult& GetShapeResult() const {
    return shape_result_->data;
  }
  const fonts::SharedShapeResult& GetSharedShapeResult() const {
    return shape_result_;
  }
  LayoutUnit InlineSize() const {
    return LayoutUnit::FromFloatCeil(GetShapeResult().SnappedWidth())
        .ClampNegativeToZero();
  }

  void Shape(const ComputedStyle& style);

 private:
  std::u16string text_;
  fonts::SharedShapeResult shape_result_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_HYPHEN_RESULT_H_
