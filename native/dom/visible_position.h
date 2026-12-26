// Copyright (C) 2004, 2008 Apple Inc. All rights reserved.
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
// Where a caret stands that is put at a position, Blink's VisiblePosition: a
// canonical position (visible_units.h) and, where a line breaks at it, which of
// the two lines the caret is on.
//
// Blink's class also tells when a change has made it stale. Here it is a
// position with an affinity, which lives no longer than the layout.
//
// Upstream: third_party/blink/renderer/core/editing/visible_position.h

#ifndef MITTO_DOM_VISIBLE_POSITION_H_
#define MITTO_DOM_VISIBLE_POSITION_H_

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/position.h"

namespace mitto {

// Null where no caret may be near `position`, and for null. The affinity is
// `kUpstream` only for a position whose one is and where a line breaks. The
// layout is up to date.
PositionWithAffinity CreateVisiblePosition(
    const PositionWithAffinity& position);
PositionInFlatTreeWithAffinity CreateVisiblePosition(
    const PositionInFlatTreeWithAffinity& position);
PositionWithAffinity CreateVisiblePosition(
    const Position& position,
    TextAffinity affinity = TextAffinity::kDefault);
PositionInFlatTreeWithAffinity CreateVisiblePosition(
    const PositionInFlatTree& position,
    TextAffinity affinity = TextAffinity::kDefault);

}  // namespace mitto

#endif  // MITTO_DOM_VISIBLE_POSITION_H_
