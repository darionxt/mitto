// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/text_justify.h

#ifndef MITTO_TEXT_TEXT_JUSTIFY_H_
#define MITTO_TEXT_TEXT_JUSTIFY_H_

#include <stdint.h>

namespace mitto::text {

// Represent a justification method.
// https://drafts.csswg.org/css-text-4/#text-justify-property
enum class TextJustify : uint8_t { kAuto, kNone, kInterCharacter, kInterWord };

}  // namespace mitto::text

#endif  // MITTO_TEXT_TEXT_JUSTIFY_H_
