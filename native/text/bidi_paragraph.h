// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which parts of a paragraph read in which direction, and in what order they
// stand on a line.
//
// Upstream: third_party/blink/renderer/platform/text/bidi_paragraph.h

#ifndef MITTO_TEXT_BIDI_PARAGRAPH_H_
#define MITTO_TEXT_BIDI_PARAGRAPH_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "mitto/text/text_direction.h"
#include "third_party/icu/source/common/unicode/ubidi.h"

namespace mitto::text {

// BidiParagraph resolves bidirectional runs in a paragraph using ICU BiDi.
// http://userguide.icu-project.org/transforms/bidi
//
// Given a string of a paragraph, it runs Unicode Bidirectional Algorithm in
// UAX#9 and create logical runs.
// http://unicode.org/reports/tr9/
// It can also create visual runs once lines breaks are determined.
class BidiParagraph {
 public:
  // Splits the given paragraph to bidi runs and resolves the bidi embedding
  // level of each run. `text` is not empty, and outlives this.
  //
  // Without a base direction, the paragraph takes the one that the heuristic
  // rules defined in UAX#9 give it, as for 'unicode-bidi: plaintext'.
  BidiParagraph(std::u16string_view text,
                std::optional<TextDirection> base_direction);

  BidiParagraph(const BidiParagraph&) = delete;
  BidiParagraph& operator=(const BidiParagraph&) = delete;

  ~BidiParagraph();

  // @return the entire text is unidirectional.
  bool IsUnidirectional() const {
    return ubidi_getDirection(ubidi_.get()) != UBIDI_MIXED;
  }

  // The base direction (a.k.a. paragraph direction) of this block.
  TextDirection BaseDirection() const { return base_direction_; }

  // Compute the base direction for a given string using the heuristic
  // rules defined in UAX#9. It determines the direction by the first strong
  // character, or returns `nullopt` if no strong characters are found before
  // the first segment break, where `stop_at` is true.
  // http://unicode.org/reports/tr9/#The_Paragraph_Level
  static std::optional<TextDirection> BaseDirectionForString(
      std::u16string_view text,
      bool (*stop_at)(UChar32) = nullptr);

  struct Run {
    Run(uint32_t start, uint32_t end, UBiDiLevel level)
        : start(start), end(end), level(level) {
      DCHECK_GT(end, start);
    }

    uint32_t Length() const { return end - start; }
    TextDirection Direction() const { return DirectionFromLevel(level); }

    bool operator==(const Run& other) const = default;

    uint32_t start;
    uint32_t end;
    UBiDiLevel level;
  };

  // Get a list of `Run` in the logical order (before bidi reorder.)
  std::vector<Run> GetLogicalRuns() const;

  // Returns the end offset of a logical run that starts from the |start|
  // offset.
  uint32_t GetLogicalRun(uint32_t start, UBiDiLevel* level) const;

  // Get a list of `Run` in the visual order (after bidi reorder.)
  std::vector<Run> GetVisualRuns() const;

  // Create a list of indices in the visual order.
  // A wrapper for ICU |ubidi_reorderVisual()|.
  static std::vector<int32_t> IndicesInVisualOrder(
      base::span<const UBiDiLevel> levels);

 private:
  struct UBiDiDeleter {
    void operator()(UBiDi* ubidi) const { ubidi_close(ubidi); }
  };

  const std::unique_ptr<UBiDi, UBiDiDeleter> ubidi_;
  const uint32_t length_;
  TextDirection base_direction_ = TextDirection::kLtr;
};

}  // namespace mitto::text

#endif  // MITTO_TEXT_BIDI_PARAGRAPH_H_
