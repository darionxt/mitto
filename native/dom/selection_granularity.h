// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a selection of the mouse grows to whole words, as a double click makes
// one, or to whole paragraphs, as a third click does.
//
// Blink's GranularityAdjuster has a step for each TextGranularity, in both
// trees. The mouse takes three of them, all in the flat tree: kCharacter, which
// changes nothing, kWord and kParagraph. The layout is up to date for each
// function here.
//
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster.h
// Upstream: third_party/blink/renderer/core/editing/visible_selection.h
// Upstream: third_party/blink/renderer/core/editing/visible_units.h

#ifndef MITTO_DOM_SELECTION_GRANULARITY_H_
#define MITTO_DOM_SELECTION_GRANULARITY_H_

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/selection_modifier.h"

namespace mitto {

// The start of the word or paragraph that `start` is in, or null. `start` is
// not null.
PositionInFlatTree ComputeStartRespectingGranularity(
    const PositionInFlatTreeWithAffinity& start,
    TextGranularity granularity);
// The end of the one that `end`, which is not null, is in, of a selection from
// `start`. A paragraph has the break after it, as the last word of one has.
PositionInFlatTree ComputeEndRespectingGranularity(
    const PositionInFlatTree& start,
    const PositionInFlatTreeWithAffinity& end,
    TextGranularity granularity);

// ExpandWithGranularity() of a caret at `position`: the word or paragraph there
// as a visible selection, or none.
SelectionInFlatTree ExpandWithGranularity(
    const PositionInFlatTreeWithAffinity& position,
    TextGranularity granularity);

// Past the white space from `position` on, but not past the end of its line.
PositionInFlatTree SkipWhitespace(const PositionInFlatTree& position);

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_GRANULARITY_H_
