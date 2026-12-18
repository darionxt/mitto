// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The change of `text-transform: capitalize`.
//
// Upstream: third_party/blink/renderer/platform/text/capitalize.h

#ifndef MITTO_TEXT_CAPITALIZE_H_
#define MITTO_TEXT_CAPITALIZE_H_

#include <string>
#include <string_view>

#include "third_party/icu/source/common/unicode/umachine.h"

namespace mitto::text {

// Capitalize (titlecase) each word of a string, which stands after
// `previous_character`. Chrome does so by ICU's rules of a language only with
// its experimental features.
// https://drafts.csswg.org/css-text-3/#valdef-text-transform-capitalize
std::u16string Capitalize(std::u16string_view text,
                          UChar32 previous_character = ' ');

}  // namespace mitto::text

#endif  // MITTO_TEXT_CAPITALIZE_H_
