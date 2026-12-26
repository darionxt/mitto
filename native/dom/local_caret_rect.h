// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/local_caret_rect.h

#ifndef MITTO_DOM_LOCAL_CARET_RECT_H_
#define MITTO_DOM_LOCAL_CARET_RECT_H_

#include "mitto/dom/editing_forward.h"
#include "mitto/layout/caret_rect.h"
#include "ui/gfx/geometry/rect.h"

namespace mitto {

// Of a caret at `position`, or empty where that has no box. The layout is up to
// date.
LocalCaretRect LocalCaretRectOfPosition(
    const PositionInFlatTreeWithAffinity& position);

// The same in the document's coordinates, with every transform, as the least
// whole pixels that hold it.
gfx::Rect AbsoluteCaretBoundsOf(const PositionInFlatTreeWithAffinity& position);

}  // namespace mitto

#endif  // MITTO_DOM_LOCAL_CARET_RECT_H_
