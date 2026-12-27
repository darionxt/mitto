// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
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
