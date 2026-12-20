// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shaping_line_breaker.h

#ifndef MITTO_FONTS_SHAPING_LINE_BREAKER_H_
#define MITTO_FONTS_SHAPING_LINE_BREAKER_H_

#include <stdint.h>

#include <optional>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/fonts/han_kerning.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/text_spacing_trim.h"
#include "mitto/text/hyphenation.h"
#include "mitto/text/text_break_iterator.h"

namespace mitto::fonts {

// Shapes a line of text by finding the ideal break position as indicated by the
// available space and the shape results for the entire paragraph. Once an ideal
// break position has been found the text is scanned backwards until a valid and
// and appropriate break opportunity is identified. Unless the break opportunity
// is at a safe-to-break boundary (as identified by HarfBuzz) the beginning and/
// or end of the line is reshaped to account for differences caused by breaking.
//
// This allows for significantly faster and more efficient line breaking by only
// reshaping when absolutely necessarily and by only evaluating likely candidate
// break opportunities instead of measuring and evaluating all possible options.
//
// Widths are in layout's units, of 1/64 px.
class ShapingLineBreaker {
 public:
  // `result` is of the part of the iterator's text that is to be broken. The
  // iterator and the hyphenation, which may be null, outlive this.
  ShapingLineBreaker(SharedShapeResult result,
                     const text::LazyLineBreakIterator& break_iterator,
                     const text::Hyphenation* hyphenation);
  virtual ~ShapingLineBreaker();

  ShapingLineBreaker(const ShapingLineBreaker&) = delete;
  ShapingLineBreaker& operator=(const ShapingLineBreaker&) = delete;

  // Represents details of the result of |ShapeLine()|.
  struct Result {
    // Indicates the resulting break offset.
    uint32_t break_offset = 0;

    // Indicates that the shape result contains trailing spaces
    bool has_trailing_spaces = false;

    // True if there were no break opportunities that can fit. When this is
    // false, the result width should be smaller than or equal to the available
    // space.
    bool is_overflow = false;

    // True if the break is hyphenated, either by automatic hyphenation or
    // soft-hyphen characters.
    // The hyphen glyph is not included in the |ShapeResult|, and that appending
    // a hyphen glyph may overflow the specified available space.
    bool is_hyphenated = false;
  };

  // Set the start of the current line.
  void SetLineStart(uint32_t offset) { line_start_ = offset; }
  // Disable reshaping the end edge if it is at a breakable space, even if it
  // is not safe-to-break. Good for performance if accurate width is not
  // critical.
  void SetDontReshapeEndIfAtSpace() { dont_reshape_end_if_at_space_ = true; }
  // Returns nullptr if this line overflows. When the word is very long, such
  // as URL or data, creating ShapeResult is expensive. Set this option to
  // suppress if ShapeResult is not needed when this line overflows.
  bool NoResultIfOverflow() const { return no_result_if_overflow_; }
  void SetNoResultIfOverflow() { no_result_if_overflow_ = true; }
  void SetIsAfterForcedBreak(bool value) { is_after_forced_break_ = value; }
  void SetTextSpacingTrim(TextSpacingTrim value) { text_spacing_trim_ = value; }

  // Shapes the line from `start_offset` on that fits in `available_space`,
  // which is not negative, or else the shortest one that there is.
  SharedShapeResult ShapeLine(uint32_t start_offset,
                              int32_t available_space,
                              Result* result_out);

  // Shapes a line between two offsets.
  SharedShapeResult ShapeLineAt(uint32_t start, uint32_t end);

 protected:
  const ShapeResult& GetShapeResult() const { return result_->data; }

  // Shapes a part of the text, as the options say at a line's edges, with the
  // spacing that the result has.
  virtual ShapeResult Shape(uint32_t start,
                            uint32_t end,
                            HanKerning::Options options) = 0;
  // The space that `text-autospace` adds in the text's font, which a line
  // gives up at its end.
  virtual float TextAutoSpaceInlineSize() const = 0;

 private:
  friend class ShapingLineBreakerTest;

  struct EdgeOffset {
    uint32_t offset = 0;
    bool han_kerning = false;
  };

  // Represents a break opportunity offset and its properties.
  struct BreakOpportunity {
    uint32_t offset = 0;
    std::optional<uint32_t> non_hangable_run_end;
    bool is_hyphenated = false;
  };

  std::u16string_view GetText() const { return break_iterator_->Text(); }

  // Logical advance to visual, or vice versa. This class computes using visual
  // positions.
  int32_t FlipRtl(int32_t value) const;

  // True if the `offset` is start of a line, except the first line.
  bool IsStartOfWrappedLine(uint32_t offset) const {
    return offset && offset == line_start_ && !is_after_forced_break_;
  }
  EdgeOffset FirstSafeOffset(uint32_t start) const;

  BreakOpportunity PreviousBreakOpportunity(uint32_t offset,
                                            uint32_t start) const;
  BreakOpportunity NextBreakOpportunity(uint32_t offset,
                                        uint32_t start,
                                        uint32_t length) const;
  // With the place of the spaces at whose end it is, if it is.
  BreakOpportunity MakeBreakOpportunity(uint32_t break_offset) const;
  BreakOpportunity Hyphenate(uint32_t offset,
                             uint32_t start,
                             bool backwards) const;
  uint32_t Hyphenate(uint32_t offset,
                     uint32_t word_start,
                     uint32_t word_end,
                     bool backwards) const;

  // The part of the text's own result between two offsets.
  SharedShapeResult SubRange(uint32_t start, uint32_t end) const;
  SharedShapeResult ShapeToEnd(uint32_t start,
                               std::optional<ShapeResult> line_start_result,
                               uint32_t first_safe) const;
  SharedShapeResult ConcatShapeResults(
      uint32_t start,
      uint32_t end,
      uint32_t first_safe,
      uint32_t last_safe,
      std::optional<ShapeResult> line_start_result,
      std::optional<ShapeResult> line_end_result) const;

  void SetBreakOffset(const BreakOpportunity& break_opportunity,
                      Result* result) const;

  const SharedShapeResult result_;
  const raw_ref<const text::LazyLineBreakIterator> break_iterator_;
  const raw_ptr<const text::Hyphenation> hyphenation_;
  uint32_t line_start_ = 0;
  bool dont_reshape_end_if_at_space_ = false;
  bool no_result_if_overflow_ = false;
  bool is_after_forced_break_ = false;
  TextSpacingTrim text_spacing_trim_ = TextSpacingTrim::kNormal;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SHAPING_LINE_BREAKER_H_
