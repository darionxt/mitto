// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What Backspace deletes of a text: less than a grapheme cluster where a user
// typed that in parts, as a letter and its accent, and all of an emoji.
//
// Blink feeds the text to a state machine one code unit at a time. Here the
// whole text is at hand.
//
// Upstream: third_party/blink/renderer/core/editing/state_machines/backspace_state_machine.h
// Upstream: third_party/blink/renderer/core/editing/state_machines/backspace_state_machine.cc
// Upstream: third_party/blink/renderer/platform/text/character.h
// Upstream: third_party/blink/renderer/platform/text/character.cc
// Upstream: third_party/blink/renderer/platform/text/character_emoji.cc

#ifndef MITTO_TEXT_BACKSPACE_BOUNDARY_H_
#define MITTO_TEXT_BACKSPACE_BOUNDARY_H_

#include <stddef.h>

#include <string_view>

namespace mitto::text {

// Where what Backspace deletes at `offset` starts, which is neither 0 nor past
// the length of `text`.
size_t PreviousBackspaceBoundary(std::u16string_view text, size_t offset);

}  // namespace mitto::text

#endif  // MITTO_TEXT_BACKSPACE_BOUNDARY_H_
