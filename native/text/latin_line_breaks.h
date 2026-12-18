// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a line breaks between two characters of Latin-1. Chrome's build writes
// a table of them; here the ones that only ICU knows are asked of it when a
// text first has them.
//
// Upstream: third_party/blink/renderer/platform/text/character_property_data_generator.cc

#ifndef MITTO_TEXT_LATIN_LINE_BREAKS_H_
#define MITTO_TEXT_LATIN_LINE_BREAKS_H_

namespace mitto::text {

inline constexpr char16_t kFastLineBreakMinChar = '!';
inline constexpr char16_t kFastLineBreakMaxChar = 0xFF;

// Whether a line may break between two characters, each from
// `kFastLineBreakMinChar` to `kFastLineBreakMaxChar`. Between printable ASCII
// characters this is for compatibility, and not always what Unicode says.
bool IsFastLineBreak(char16_t character, char16_t next);

}  // namespace mitto::text

#endif  // MITTO_TEXT_LATIN_LINE_BREAKS_H_
