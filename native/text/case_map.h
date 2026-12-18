// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The changes of `text-transform: uppercase` and `lowercase`.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/case_map.h

#ifndef MITTO_TEXT_CASE_MAP_H_
#define MITTO_TEXT_CASE_MAP_H_

#include <string>
#include <string_view>

namespace mitto::text {

class TextOffsetMap;

// This class performs the full Unicode case-mapping.
//
// Use base::ToLowerASCII() and base::ToUpperASCII() for faster, ASCII-only,
// locale-independent case-mapping.
class CaseMap {
 public:
  // `locale` is a language tag, or empty for none.
  explicit CaseMap(std::string_view locale);

  // Where a change makes the text longer or shorter, `offset_map` gets an entry
  // for it. It is empty before.
  std::u16string ToLower(std::u16string_view text,
                         TextOffsetMap* offset_map = nullptr) const;
  std::u16string ToUpper(std::u16string_view text,
                         TextOffsetMap* offset_map = nullptr) const;

 private:
  enum class Type { kLower, kUpper };

  std::u16string Convert(Type type,
                         std::u16string_view text,
                         TextOffsetMap* offset_map) const;

  // Of the languages whose rules differ from the rest's, the text's, or empty.
  const char* locale_;
};

}  // namespace mitto::text

#endif  // MITTO_TEXT_CASE_MAP_H_
