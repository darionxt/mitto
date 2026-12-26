// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
// What becomes of a selection's ends once both are places where a caret may
// stand: Blink's SelectionAdjuster, without its step for the granularity of a
// mouse's selection.
//
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster.h
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster.cc

#ifndef MITTO_DOM_SELECTION_ADJUSTER_H_
#define MITTO_DOM_SELECTION_ADJUSTER_H_

#include "mitto/dom/editing_forward.h"

namespace mitto {

// Adjusts a selection to be in one tree scope, the anchor's: the focus moves
// to the edge of what holds it there, or to that of the whole scope.
SelectionInDomTree AdjustSelectionToAvoidCrossingShadowBoundaries(
    const SelectionInDomTree& selection);
SelectionInFlatTree AdjustSelectionToAvoidCrossingShadowBoundaries(
    const SelectionInFlatTree& selection);

// Adjusts a selection, which is not none, that the anchor's editing host, or
// the content around the hosts that it is in, holds all of: the focus moves
// back to the edge that it crossed last.
SelectionInDomTree AdjustSelectionToAvoidCrossingEditingBoundaries(
    const SelectionInDomTree& selection);
SelectionInFlatTree AdjustSelectionToAvoidCrossingEditingBoundaries(
    const SelectionInFlatTree& selection);

// Adjusts a selection to be the smallest one that looks the same: a caret if
// nothing that shows is between its ends. The layout must be up to date.
SelectionInDomTree AdjustSelectionType(const SelectionInDomTree& selection);
SelectionInFlatTree AdjustSelectionType(const SelectionInFlatTree& selection);

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_ADJUSTER_H_
