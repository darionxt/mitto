// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shaping_line_breaker.cc

#include "mitto/fonts/shaping_line_breaker.h"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/character.h"

namespace mitto::fonts {

namespace {

constexpr char16_t kSoftHyphen = 0x00AD;
constexpr uint32_t kMaxOffset = std::numeric_limits<uint32_t>::max();

bool IsBreakableSpace(char16_t character) {
  return text::LazyLineBreakIterator::IsBreakableSpace(character) ||
         character == kIdeographicSpace;
}

bool IsAllSpaces(std::u16string_view text, uint32_t start, uint32_t end) {
  return std::ranges::all_of(text.substr(start, end - start),
                             &IsBreakableSpace);
}

bool ShouldHyphenate(std::u16string_view text,
                     uint32_t word_start,
                     uint32_t word_end,
                     uint32_t line_start) {
  // If this is the first word in this line, allow to hyphenate. Otherwise the
  // word will overflow.
  if (word_start <= line_start) {
    return true;
  }
  // Do not hyphenate the last word in a paragraph, except when it's a single
  // word paragraph.
  if (IsAllSpaces(text, word_end, base::checked_cast<uint32_t>(text.size()))) {
    return IsAllSpaces(text, 0, word_start);
  }
  return true;
}

void CheckBreakOffset(uint32_t offset, uint32_t start, uint32_t end) {
  // It is critical to move the offset forward, or LineBreaker may keep adding
  // InlineItemResult until all the memory is consumed.
  CHECK_GT(offset, start);
  // The offset must be within the given range, or LineBreaker will fail to
  // sync item with offset.
  CHECK_LE(offset, end);
}

uint32_t FindNonHangableEnd(std::u16string_view text, uint32_t candidate) {
  DCHECK(IsBreakableSpace(text[candidate]));

  // Looking for the non-hangable run end
  uint32_t non_hangable_end = candidate;
  while (non_hangable_end > 0) {
    if (!IsBreakableSpace(text[--non_hangable_end])) {
      return non_hangable_end + 1;
    }
  }
  return non_hangable_end;
}

// LayoutUnit::ToFloat().
float ToPixels(int32_t value) {
  return static_cast<float>(value) / 64;
}

SharedShapeResult Share(ShapeResult result) {
  return base::MakeRefCounted<base::RefCountedData<ShapeResult>>(
      std::move(result));
}

// A line whose text was shaped for it. Its width is the sum of its runs' from
// the left, which may come out beside the sum in the order of their shaping.
SharedShapeResult ShareLine(ShapeResult result) {
  if (result.runs().size() <= 1) {
    return Share(std::move(result));
  }
  const ShapeResultSegment whole{raw_ref(result), 0, kMaxOffset};
  return Share(ShapeResult::Concatenate(base::span_from_ref(whole)));
}

}  // namespace

ShapingLineBreaker::ShapingLineBreaker(
    SharedShapeResult result,
    const text::LazyLineBreakIterator& break_iterator,
    const text::Hyphenation* hyphenation)
    : result_(std::move(result)),
      break_iterator_(break_iterator),
      hyphenation_(hyphenation) {}

ShapingLineBreaker::~ShapingLineBreaker() = default;

int32_t ShapingLineBreaker::FlipRtl(int32_t value) const {
  return GetShapeResult().IsLtr()
             ? value
             : static_cast<int32_t>(base::ClampSub(0, value));
}

ShapingLineBreaker::EdgeOffset ShapingLineBreaker::FirstSafeOffset(
    uint32_t start) const {
  if (!IsStartOfWrappedLine(start)) {
    // When it's not at the start of a wrapped line, disable reshaping.
    return {start};
  }
  const ShapeResult& result = GetShapeResult();
  if (ShouldTrimStartOfWrappedLine(text_spacing_trim_) &&
      MaybeHanKerningOpen(GetText()[start])) [[unlikely]] {
    // `HanKerning` wants to apply kerning to `kOpen` characters at the start of
    // the line. Reshape it to resolve the `SimpleFontData` and apply
    // `HanKerning` if applicable. Note, it may not actually apply, if the font
    // doesn't have features or the glyph isn't fullwidth.
    if (++start < result.EndIndex()) {
      return {result.CachedNextSafeToBreakOffset(start), true};
    }
    return {start, true};
  }
  return {result.CachedNextSafeToBreakOffset(start)};
}

uint32_t ShapingLineBreaker::Hyphenate(uint32_t offset,
                                       uint32_t word_start,
                                       uint32_t word_end,
                                       bool backwards) const {
  DCHECK(hyphenation_);
  DCHECK_GT(word_end, word_start);
  DCHECK_GE(offset, word_start);
  DCHECK_LE(offset, word_end);
  const uint32_t word_length = word_end - word_start;
  if (word_length < hyphenation_->MinWordLength()) {
    return 0;
  }

  const std::u16string_view word = GetText().substr(word_start, word_length);
  const uint32_t word_offset = offset - word_start;
  if (backwards) {
    if (word_offset < hyphenation_->MinPrefixLength()) {
      return 0;
    }
    const uint32_t prefix_length =
        hyphenation_->LastHyphenLocation(word, word_offset + 1);
    DCHECK(!prefix_length || prefix_length <= word_offset);
    return prefix_length;
  }
  if (word_length - word_offset < hyphenation_->MinSuffixLength()) {
    return 0;
  }
  const uint32_t prefix_length = hyphenation_->FirstHyphenLocation(
      word, word_offset ? word_offset - 1 : 0);
  DCHECK(!prefix_length || prefix_length >= word_offset);
  return prefix_length;
}

ShapingLineBreaker::BreakOpportunity ShapingLineBreaker::Hyphenate(
    uint32_t offset,
    uint32_t start,
    bool backwards) const {
  const std::u16string_view text = GetText();
  uint32_t word_end = break_iterator_->NextBreakOpportunity(offset);
  if (word_end != offset && IsBreakableSpace(text[word_end - 1])) {
    word_end = std::max(offset, FindNonHangableEnd(text, word_end - 1));
  }
  if (word_end == offset) {
    DCHECK(offset == break_iterator_->PreviousBreakOpportunity(offset, start) ||
           IsBreakableSpace(text[offset]));
    return {.offset = word_end};
  }
  const uint32_t previous_break_opportunity =
      break_iterator_->PreviousBreakOpportunity(offset, start);
  uint32_t word_start = previous_break_opportunity;
  // Skip the leading spaces of this word because the break iterator breaks
  // before spaces.
  while (word_start < text.size() &&
         text::LazyLineBreakIterator::IsBreakableSpace(text[word_start])) {
    ++word_start;
  }
  if (offset >= word_start &&
      ShouldHyphenate(text, previous_break_opportunity, word_end, start)) {
    const uint32_t prefix_length =
        Hyphenate(offset, word_start, word_end, backwards);
    if (prefix_length) {
      return {.offset = word_start + prefix_length, .is_hyphenated = true};
    }
  }
  return {.offset = backwards ? previous_break_opportunity : word_end};
}

ShapingLineBreaker::BreakOpportunity ShapingLineBreaker::MakeBreakOpportunity(
    uint32_t break_offset) const {
  // If the break opportunity is preceded by trailing spaces, find the
  // end of non-hangable character (i.e., start of the space run), which may be
  // useful to avoid reshaping.
  const std::u16string_view text = GetText();
  if (break_offset && IsBreakableSpace(text[break_offset - 1])) {
    return {.offset = break_offset,
            .non_hangable_run_end = FindNonHangableEnd(text, break_offset - 1)};
  }
  return {.offset = break_offset};
}

ShapingLineBreaker::BreakOpportunity
ShapingLineBreaker::PreviousBreakOpportunity(uint32_t offset,
                                             uint32_t start) const {
  if (hyphenation_) [[unlikely]] {
    return Hyphenate(offset, start, /*backwards=*/true);
  }
  return MakeBreakOpportunity(
      break_iterator_->PreviousBreakOpportunity(offset, start));
}

ShapingLineBreaker::BreakOpportunity ShapingLineBreaker::NextBreakOpportunity(
    uint32_t offset,
    uint32_t start,
    uint32_t length) const {
  if (hyphenation_) [[unlikely]] {
    return Hyphenate(offset, start, /*backwards=*/false);
  }
  return MakeBreakOpportunity(
      break_iterator_->NextBreakOpportunity(offset, length));
}

void ShapingLineBreaker::SetBreakOffset(
    const BreakOpportunity& break_opportunity,
    Result* result) const {
  result->break_offset = break_opportunity.offset;
  result->is_hyphenated = break_opportunity.is_hyphenated ||
                          GetText()[result->break_offset - 1] == kSoftHyphen;
}

// Shapes a line of text by finding a valid and appropriate break opportunity
// based on the shaping results for the entire paragraph. Re-shapes the start
// and end of the line as needed.
//
// Definitions:
//   Candidate break opportunity: Ideal point to break, disregarding line
//                                breaking rules. May be in the middle of a word
//                                or inside a ligature.
//    Valid break opportunity:    A point where a break is allowed according to
//                                the relevant breaking rules.
//    Safe-to-break:              A point where a break may occur without
//                                affecting the rendering or metrics of the
//                                text. Breaking at safe-to-break point does not
//                                require reshaping.
//
// For example:
//   Given the string "Line breaking example", an available space of 100px and a
//   mono-space font where each glyph is 10px wide.
//
//   Line breaking example
//   |        |
//   0       100px
//
//   The candidate (or ideal) break opportunity would be at an offset of 10 as
//   the break would happen at exactly 100px in that case.
//   The previous valid break opportunity though is at an offset of 5.
//   If we further assume that the font kerns with space then even though it's a
//   valid break opportunity reshaping is required as the combined width of the
//   two segments "Line " and "breaking" may be different from "Line breaking".
SharedShapeResult ShapingLineBreaker::ShapeLine(uint32_t start,
                                                int32_t available_space,
                                                Result* result_out) {
  DCHECK_GE(available_space, 0);
  const ShapeResult& result = GetShapeResult();
  const uint32_t range_start = result.StartIndex();
  const uint32_t range_end = result.EndIndex();
  CHECK_GE(start, range_start);
  CHECK_LT(start, range_end);
  *result_out = Result();
  const std::u16string_view text = GetText();

  // Early return if it's obvious that breaking isn't necessary, before
  // `EnsurePositionData`.
  if (start == range_start && available_space >= result.LayoutWidth() &&
      // Disable if the line start may be trimmed. See `FirstSafeOffset`.
      !(IsStartOfWrappedLine(start) &&
        ShouldTrimStartOfWrappedLine(text_spacing_trim_)) &&
      // Disable if the line start needs reshape.
      result.IsStartSafeToBreak()) {
    SetBreakOffset({.offset = range_end}, result_out);
    return SubRange(range_start, range_end);
  }

  // Line breaking performance relies on high-performance x-position to
  // character offset lookup. Ensure that the desired cache has been computed.
  result.EnsurePositionData();

  // The start position in the original shape results.
  const int32_t start_position =
      result.CachedPositionForOffset(start - range_start);

  // If the start offset is not at a safe-to-break boundary, the content between
  // the start and the next safe-to-break boundary needs to be reshaped.
  std::optional<ShapeResult> line_start_result;
  const EdgeOffset first_safe = FirstSafeOffset(start);
  DCHECK_GE(first_safe.offset, start);
  const HanKerning::Options line_start_options{
      .is_line_start = true, .apply_start = first_safe.han_kerning};
  if (first_safe.offset != start) [[unlikely]] {
    const int32_t first_safe_position =
        result.CachedPositionForOffset(first_safe.offset - range_start);
    line_start_result = Shape(start, first_safe.offset, line_start_options);
    // Adjust the available space to take the reshaping into account.
    const int32_t old_width =
        FlipRtl(base::ClampSub(first_safe_position, start_position));
    const int32_t diff =
        base::ClampSub(old_width, line_start_result->LayoutWidth());
    if (diff) {
      available_space =
          std::max<int32_t>(base::ClampAdd(available_space, diff), 0);
    }
  }

  // Find a candidate break opportunity by identifying the last offset before
  // exceeding the available space and the determine the closest valid break
  // preceding the candidate.
  const int32_t end_position =
      base::ClampAdd(start_position, FlipRtl(available_space));
  uint32_t candidate_break =
      result.CachedOffsetForPosition(end_position) + range_start;
  if (candidate_break < range_end &&
      result.HasAutoSpacingAfter(candidate_break)) [[unlikely]] {
    // If there's an auto-space after the `candidate_break`, check if it can fit
    // without the auto-space.
    candidate_break = result.AdjustOffsetForAutoSpacing(
        TextAutoSpaceInlineSize(), candidate_break, end_position);
  }

  // Extend the `candidate_break` if the next character can fit by applying the
  // `HanKerning` at the line end.
  uint32_t last_safe = 0;
  std::optional<ShapeResult> line_end_result;
  if (candidate_break < range_end && ShouldTrimEnd(text_spacing_trim_) &&
      MaybeHanKerningClose(text[candidate_break])) [[unlikely]] {
    const uint32_t adjusted_candidate_break = candidate_break + 1;
    if (break_iterator_->IsBreakable(adjusted_candidate_break)) {
      last_safe = result.CachedPreviousSafeToBreakOffset(candidate_break);
      line_end_result =
          Shape(last_safe, adjusted_candidate_break, {.apply_end = true});
      const int32_t last_safe_position =
          result.CachedPositionForOffset(last_safe - range_start);
      const int32_t width_to_last_safe =
          FlipRtl(base::ClampSub(last_safe_position, start_position));
      if (ToPixels(width_to_last_safe) + line_end_result->Width() <=
          ToPixels(available_space)) {
        candidate_break = adjusted_candidate_break;
      } else {
        line_end_result.reset();
      }
    }
  }

  if (candidate_break >= range_end) {
    // The |result_| does not have glyphs to fill the available space,
    // and thus unable to compute. Return the result up to range_end. A last
    // character that only fits without half of its width keeps all of it, which
    // Chrome changes with its experimental features.
    DCHECK_EQ(candidate_break, range_end);
    SetBreakOffset({.offset = range_end}, result_out);
    return ShapeToEnd(start, std::move(line_start_result), first_safe.offset);
  }

  // candidate_break should be >= start, but rounding errors can chime in when
  // comparing floats.
  candidate_break = std::max(candidate_break, start);

  // If we are in the middle of a trailing space sequence, which are
  // defined by the UAX#14 spec as Break After (A) class, we should
  // look for breaking opportunityes after the end of the sequence.
  // https://www.unicode.org/reports/tr14/#BA
  BreakOpportunity break_opportunity;
  const bool is_break_after_any_space =
      break_iterator_->BreakSpace() == text::BreakSpaceType::kAfterEverySpace;
  const auto next_opportunity = [&] {
    // No need to scan past range_end for a break opportunity.
    return NextBreakOpportunity(std::max(candidate_break, start + 1), start,
                                range_end);
  };
  if (!IsBreakableSpace(text[candidate_break]) || is_break_after_any_space) {
    break_opportunity = PreviousBreakOpportunity(candidate_break, start);

    // Overflow if there are no break opportunity before candidate_break.
    // Find the next break opportunity after the candidate_break.
    result_out->is_overflow = break_opportunity.offset <= start;
    if (result_out->is_overflow) {
      if (no_result_if_overflow_) {
        return nullptr;
      }
      break_opportunity = next_opportunity();
    }
  } else {
    break_opportunity = next_opportunity();
    DCHECK_GT(break_opportunity.offset, start);

    // If we were looking for a next break opportunity and found one that is
    // after candidate_break but doesn't have a corresponding non-hangable run
    // that spans to at least candidate_break, that would be an overflow.
    // However, there might still be break opportunities before candidate_break
    // that we haven't checked, so we look for them first.
    if (break_opportunity.offset > candidate_break &&
        (!break_opportunity.non_hangable_run_end ||
         *break_opportunity.non_hangable_run_end > candidate_break)) {
      const BreakOpportunity previous_opportunity =
          PreviousBreakOpportunity(candidate_break, start);
      if (previous_opportunity.offset > start) {
        break_opportunity = previous_opportunity;
      } else {
        result_out->is_overflow = true;
        if (no_result_if_overflow_) {
          return nullptr;
        }
      }
    }

    // We don't care whether this result contains only spaces if we
    // are breaking after any space. We shouldn't early return either
    // in that case.
    if (break_opportunity.non_hangable_run_end &&
        *break_opportunity.non_hangable_run_end <= start) {
      result_out->has_trailing_spaces = true;
      result_out->break_offset = std::min(range_end, break_opportunity.offset);
      DCHECK(IsAllSpaces(text, start, result_out->break_offset));
      result_out->is_hyphenated = false;
      return SubRange(start, result_out->break_offset);
    }
  }

  bool reshape_line_end = !line_end_result;
  // |range_end| may not be a break opportunity, but this function cannot
  // measure beyond it.
  if (break_opportunity.offset >= range_end) {
    SetBreakOffset({.offset = range_end}, result_out);
    if (result_out->is_overflow) {
      return ShapeToEnd(start, std::move(line_start_result), first_safe.offset);
    }
    break_opportunity.offset = range_end;
    // Avoid re-shape if at the end of the range.
    // eg. <span>abc</span>def ghi
    // then `range_end` is at the end of the `<span>`, while break opportunity
    // is at the space.
    reshape_line_end = false;
    if (break_opportunity.non_hangable_run_end &&
        range_end < *break_opportunity.non_hangable_run_end) {
      break_opportunity.non_hangable_run_end = std::nullopt;
    }
    if (IsBreakableSpace(text[range_end - 1])) {
      break_opportunity.non_hangable_run_end =
          FindNonHangableEnd(text, range_end - 1);
    }
  }

  // We may have options that imply avoiding re-shape.
  // Note: we must evaluate the need of re-shaping the end of the line, before
  // we consider the non-hangable-run-end.
  if (dont_reshape_end_if_at_space_ && reshape_line_end) {
    // If the actual offset is in a breakable-space sequence, we may need to run
    // the re-shape logic and consider the non-hangable-run-end.
    reshape_line_end = !IsBreakableSpace(text[break_opportunity.offset - 1]);
  }

  // Use the non-hanable-run end as breaking offset (unless we break after eny
  // space)
  if (!is_break_after_any_space && break_opportunity.non_hangable_run_end) {
    break_opportunity.offset =
        std::max(start + 1, *break_opportunity.non_hangable_run_end);
  }
  CheckBreakOffset(break_opportunity.offset, start, range_end);

  // If there are no safe-to-break between the start and the break opportunity,
  // reshape the whole range.
  if (first_safe.offset >= break_opportunity.offset) [[unlikely]] {
    DCHECK_NE(first_safe.offset, start);
    SetBreakOffset(break_opportunity, result_out);
    return ShareLine(
        Shape(start, break_opportunity.offset, line_start_options));
  }

  if (reshape_line_end) {
    // If the previous valid break opportunity is not at a safe-to-break
    // boundary reshape between the safe-to-break offset and the valid break
    // offset. If the resulting width exceeds the available space the
    // preceding boundary is tried until the available space is sufficient.
    while (true) {
      DCHECK_LE(start, break_opportunity.offset);
      if (!is_break_after_any_space && break_opportunity.non_hangable_run_end) {
        break_opportunity.offset =
            std::max(start + 1, *break_opportunity.non_hangable_run_end);
      }
      last_safe =
          result.CachedPreviousSafeToBreakOffset(break_opportunity.offset);
      // No need to reshape the line end because this opportunity is safe.
      if (last_safe == break_opportunity.offset) {
        break;
      }
      CHECK_LT(last_safe, break_opportunity.offset);

      // Moved the opportunity back enough to require reshaping the whole line.
      if (last_safe < first_safe.offset) [[unlikely]] {
        DCHECK(last_safe == 0 || last_safe < start);
        last_safe = start;
        line_start_result.reset();
      }

      // If previously determined to let it overflow, reshape the line end.
      DCHECK_LE(break_opportunity.offset, range_end);
      line_end_result = Shape(last_safe, break_opportunity.offset, {});
      if (result_out->is_overflow) [[unlikely]] {
        break;
      }

      // Check if this opportunity can fit after reshaping the line end.
      const int32_t safe_position =
          result.CachedPositionForOffset(last_safe - range_start);
      if (line_end_result->Width() <=
          ToPixels(FlipRtl(base::ClampSub(end_position, safe_position)))) {
        break;
      }

      // Doesn't fit after the reshape. Try the previous break opportunity.
      line_end_result.reset();
      break_opportunity =
          PreviousBreakOpportunity(break_opportunity.offset - 1, start);
      if (break_opportunity.offset > start) {
        continue;
      }

      // No suitable break opportunity, not exceeding the available space,
      // found. Any break opportunities beyond candidate_break won't fit
      // either because the ShapeResult has the full context.
      // This line will overflow, but there are multiple choices to break,
      // because none can fit. The one after candidate_break is better for
      // ligatures, but the one before is better for kernings.
      result_out->is_overflow = true;
      break_opportunity = PreviousBreakOpportunity(candidate_break, start);
      if (break_opportunity.offset <= start) {
        break_opportunity = next_opportunity();
        if (break_opportunity.offset >= range_end) {
          SetBreakOffset({.offset = range_end}, result_out);
          return ShapeToEnd(start, std::move(line_start_result),
                            first_safe.offset);
        }
      }
      // Loop once more to compute last_safe for the new break opportunity.
    }
  }

  if (!line_end_result) {
    last_safe = break_opportunity.offset;
    DCHECK_GT(last_safe, start);
    if (result.HasAutoSpacingBefore(last_safe)) [[unlikely]] {
      last_safe = result.CachedPreviousSafeToBreakOffset(last_safe - 1);
      DCHECK_LT(last_safe, break_opportunity.offset);
      line_end_result = result.UnapplyAutoSpacing(
          TextAutoSpaceInlineSize(), last_safe, break_opportunity.offset);
    }
  }

  // It is critical to move forward, or callers may end up in an infinite loop.
  CheckBreakOffset(break_opportunity.offset, start, range_end);
  DCHECK_GE(break_opportunity.offset, last_safe);
  SetBreakOffset(break_opportunity, result_out);

  // Create shape results for the line by copying from the re-shaped result (if
  // reshaping was needed) and the original shape results.
  return ConcatShapeResults(start, break_opportunity.offset, first_safe.offset,
                            last_safe, std::move(line_start_result),
                            std::move(line_end_result));
}

SharedShapeResult ShapingLineBreaker::SubRange(uint32_t start,
                                               uint32_t end) const {
  const ShapeResult& result = GetShapeResult();
  if (start <= result.StartIndex() && end >= result.EndIndex() &&
      result.runs().size() == 1) {
    return result_;
  }
  const ShapeResultSegment part{raw_ref(result), start, end};
  return Share(ShapeResult::Concatenate(base::span_from_ref(part)));
}

SharedShapeResult ShapingLineBreaker::ConcatShapeResults(
    uint32_t start,
    uint32_t end,
    uint32_t first_safe,
    uint32_t last_safe,
    std::optional<ShapeResult> line_start_result,
    std::optional<ShapeResult> line_end_result) const {
  if (!line_start_result && !line_end_result) {
    return SubRange(first_safe, last_safe);
  }
  std::vector<ShapeResultSegment> segments;
  segments.reserve(3);
  if (line_start_result) {
    segments.push_back({raw_ref(*line_start_result), 0, kMaxOffset});
  }
  if (last_safe > first_safe) {
    segments.push_back({raw_ref(GetShapeResult()), first_safe, last_safe});
  }
  if (line_end_result) {
    segments.push_back({raw_ref(*line_end_result), last_safe, kMaxOffset});
  }
  ShapeResult line = ShapeResult::Concatenate(segments);
  // The segments point into what goes out of scope before them.
  segments.clear();
  DCHECK_EQ(end - start, line.NumCharacters());
  return Share(std::move(line));
}

// Shape from the specified offset to the end of the ShapeResult.
// If |start| is safe-to-break, this copies the subset of the result.
SharedShapeResult ShapingLineBreaker::ShapeToEnd(
    uint32_t start,
    std::optional<ShapeResult> line_start_result,
    uint32_t first_safe) const {
  const uint32_t range_end = GetShapeResult().EndIndex();
  // If |start| is safe-to-break, no reshape is needed.
  if (!line_start_result) {
    DCHECK_EQ(first_safe, start);
    return SubRange(start, range_end);
  }
  DCHECK_NE(first_safe, start);

  // If no safe-to-break offset is found in range, reshape the entire range.
  if (first_safe >= range_end) [[unlikely]] {
    return ShareLine(*std::move(line_start_result));
  }

  // Otherwise reshape to |first_safe|, then copy the rest.
  return ConcatShapeResults(start, range_end, first_safe, range_end,
                            std::move(line_start_result), std::nullopt);
}

SharedShapeResult ShapingLineBreaker::ShapeLineAt(uint32_t start,
                                                  uint32_t end) {
  DCHECK_GT(end, start);

  const ShapeResult& result = GetShapeResult();
  result.EnsurePositionData();
  const EdgeOffset first_safe = FirstSafeOffset(start);
  DCHECK_GE(first_safe.offset, start);
  std::optional<ShapeResult> line_start_result;
  if (first_safe.offset != start) {
    const HanKerning::Options options{.is_line_start = true,
                                      .apply_start = first_safe.han_kerning};
    if (first_safe.offset >= end) {
      // There is no safe-to-break, reshape the whole range.
      return ShareLine(Shape(start, end, options));
    }
    line_start_result = Shape(start, first_safe.offset, options);
  }

  uint32_t last_safe = end;
  std::optional<ShapeResult> line_end_result;
  if (!dont_reshape_end_if_at_space_ || !IsBreakableSpace(GetText()[end - 1])) {
    last_safe = result.CachedPreviousSafeToBreakOffset(end);
    DCHECK_GE(last_safe, first_safe.offset);
    if (last_safe != end) {
      line_end_result = Shape(last_safe, end, {});
    }
  }

  return ConcatShapeResults(start, end, first_safe.offset, last_safe,
                            std::move(line_start_result),
                            std::move(line_end_result));
}

}  // namespace mitto::fonts
