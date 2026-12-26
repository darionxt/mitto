// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the caret may stop in a text: the ends of grapheme clusters, as
// Blink's editing finds them. Its rules differ from those of
// CharacterBreakIterator, which layout goes by: an Indic consonant joins the
// virama before it whatever comes first, and the second of two regional
// indicators ends its cluster.
//
// Blink feeds the text to two state machines one code unit at a time. Here the
// whole text is at hand.
//
// Upstream: third_party/blink/renderer/core/editing/state_machines/state_machine_util.h
// Upstream: third_party/blink/renderer/core/editing/state_machines/state_machine_util.cc
// Upstream: third_party/blink/renderer/core/editing/state_machines/forward_grapheme_boundary_state_machine.cc
// Upstream: third_party/blink/renderer/core/editing/state_machines/backward_grapheme_boundary_state_machine.cc

#ifndef MITTO_TEXT_GRAPHEME_BOUNDARY_H_
#define MITTO_TEXT_GRAPHEME_BOUNDARY_H_

#include <stddef.h>

#include <string_view>

namespace mitto::text {

// The nearest boundary past `offset`, which is less than the length of `text`,
// and may be in a cluster.
size_t NextGraphemeBoundary(std::u16string_view text, size_t offset);

// The nearest boundary before `offset`, which is neither 0 nor past the length
// of `text`, and may be in a cluster.
size_t PreviousGraphemeBoundary(std::u16string_view text, size_t offset);

}  // namespace mitto::text

#endif  // MITTO_TEXT_GRAPHEME_BOUNDARY_H_
