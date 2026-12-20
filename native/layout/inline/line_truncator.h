// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The ellipsis of `text-overflow` and of `-webkit-line-clamp`: where a line is
// cut, and the text that marks it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_truncator.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_truncator.cc
// Upstream: third_party/blink/renderer/platform/text/character.h

#ifndef MITTO_LAYOUT_INLINE_LINE_TRUNCATOR_H_
#define MITTO_LAYOUT_INLINE_LINE_TRUNCATOR_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/ubidi.h"

namespace mitto {

class ComputedStyle;
class InlineLayoutStateStack;
class LineInfo;
class LogicalLineItems;
struct LogicalLineItem;

namespace fonts {
class SimpleFontData;
}  // namespace fonts

// A class to truncate lines and place ellipsis, invoked by the CSS
// 'text-overflow: ellipsis' property.
// https://drafts.csswg.org/css-ui/#overflow-ellipsis
//
// Blink also truncates the middle of the line of an <input type=file>, which
// comes with the layout of form controls.
class LineTruncator final {
 public:
  explicit LineTruncator(const LineInfo& line_info,
                         bool is_ellipsis_caused_by_line_clamp = false);
  LineTruncator(const LineTruncator&) = delete;
  LineTruncator& operator=(const LineTruncator&) = delete;
  ~LineTruncator();

  // Truncate |line_box| and place ellipsis. Returns the new inline-size of the
  // |line_box|.
  //
  // |line_box| should be after bidi reorder, but before box fragments are
  // created.
  LayoutUnit TruncateLine(LayoutUnit line_width,
                          LogicalLineItems* line_box,
                          InlineLayoutStateStack* box_states);

 private:
  const ComputedStyle& EllipsisStyle() const;

  std::u16string ComputeEllipsisText() const;

  // Initialize four ellipsis_*_ data members.
  void SetupEllipsis();

  // Add a child for ellipsis next to |ellipsized_child|.
  LayoutUnit PlaceEllipsisNextTo(LogicalLineItems* line_box,
                                 LogicalLineItem* ellipsized_child);

  bool EllipsizeChild(LayoutUnit line_width,
                      LayoutUnit ellipsis_width,
                      bool is_first_child,
                      LogicalLineItem*,
                      std::optional<LogicalLineItem>* truncated_child);
  bool TruncateChild(LayoutUnit space_for_this_child,
                     bool is_first_child,
                     const LogicalLineItem& child,
                     std::optional<LogicalLineItem>* truncated_child);
  // Create |LogicalLineItem| by truncating text |item| at |offset_to_fit|.
  // |direction| specifies which side of the text is trimmed; if |kLtr|, it
  // keeps the left end and trims the right end.
  LogicalLineItem TruncateText(const LogicalLineItem& item,
                               const fonts::ShapeResult& shape_result,
                               uint32_t offset_to_fit,
                               text::TextDirection direction);
  void HideChild(LogicalLineItem* child);

  raw_ptr<const ComputedStyle> line_style_;
  LayoutUnit available_width_;
  text::TextDirection line_direction_;

  // The following 2 data members are available after SetupEllipsis().
  raw_ptr<const fonts::SimpleFontData> ellipsis_font_data_ = nullptr;
  LayoutUnit ellipsis_width_;

  struct EllipsisShapeResult {
    fonts::SharedShapeResult shape_result;
    std::u16string text;
    UBiDiLevel bidi_level;
  };
  // This data member is available between SetupEllipsis() and
  // PlaceEllipsisNextTo().
  std::vector<EllipsisShapeResult> ellipsis_shape_results_;

  bool use_first_line_style_ = false;
  bool is_ellipsis_caused_by_line_clamp_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_TRUNCATOR_H_
