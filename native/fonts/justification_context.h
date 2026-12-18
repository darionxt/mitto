// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/justification_opportunity.h

#ifndef MITTO_FONTS_JUSTIFICATION_CONTEXT_H_
#define MITTO_FONTS_JUSTIFICATION_CONTEXT_H_

#include <stdint.h>

#include <string_view>
#include <utility>

#include "mitto/text/text_direction.h"
#include "mitto/text/text_justify.h"
#include "third_party/icu/source/common/unicode/umachine.h"

namespace mitto::fonts {

// Information carried between characters when calculating justification
// opportunities.
class JustificationContext {
 public:
  bool IsAfterOpportunity() const { return is_after_opportunity_; }
  void SetAfterOpportunity(bool flag) { is_after_opportunity_ = flag; }

  // Returns a pair of flags;
  // - first: true if we should expand just before `character`
  // - second: true if we should expand just after `character`
  //
  // This function doesn't take care of line edges, so it should be called
  // with is_after_opportunity_=true for the first character of a line, and the
  // `second` result should be ignored for the last character of a line.
  std::pair<bool, bool> CheckOpportunity(text::TextJustify method,
                                         UChar32 character);

  // Returns the number of justification opportunities around `character`, or of
  // `text`.
  uint32_t CountOpportunity(text::TextJustify method, UChar32 character);
  uint32_t CountOpportunities(text::TextJustify method,
                              std::u16string_view text,
                              text::TextDirection direction);

 private:
  // Type of the previously processed character.
  enum class Type : uint8_t {
    kNormal,
    kAtomicInline,
    kCursive,
  };

  Type previous_type_ = Type::kNormal;
  // Whether the previously processed character had the after-glyph opportunity.
  bool is_after_opportunity_ = true;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_JUSTIFICATION_CONTEXT_H_
