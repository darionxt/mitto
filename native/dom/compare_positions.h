// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// Which of two positions comes first in the DOM's tree. Blink's Comparator
// takes each point as an offset or as the child before it, to count no more
// children than it must; here every point is an offset.
//
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.h
// Upstream: third_party/blink/renderer/core/editing/compare_positions.cc

#ifndef MITTO_DOM_COMPARE_POSITIONS_H_
#define MITTO_DOM_COMPARE_POSITIONS_H_

#include <stdint.h>

#include "mitto/dom/editing_forward.h"

namespace mitto {

class Node;

// -1 if the point at `offset_a` in `container_a` is before the one at
// `offset_b` in `container_b`, 0 if they are the same, and 1 if it is after.
// Points of different trees are 0 and set `disconnected`, which may be null.
int16_t ComparePositionsInDomTree(const Node& container_a,
                                  uint32_t offset_a,
                                  const Node& container_b,
                                  uint32_t offset_b,
                                  bool* disconnected);

// The same of two positions that are not null, through the hosts of shadow
// trees to the tree scope that holds both: a point in a shadow tree comes
// before its host's first child, and after a point that is there itself.
// Positions of no common tree scope are 0.
int16_t ComparePositions(const Position& position_a,
                         const Position& position_b);
// The same in the flat tree, which has no scopes.
int16_t ComparePositions(const PositionInFlatTree& position_a,
                         const PositionInFlatTree& position_b);

}  // namespace mitto

#endif  // MITTO_DOM_COMPARE_POSITIONS_H_
