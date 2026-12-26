// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a caret is drawn, a bar as wide as a CSS pixel. Blink has the shapes of
// `caret-shape` too, which only the drawing of a caret asks for.
//
// Upstream: third_party/blink/renderer/core/layout/inline/caret_rect.h

#ifndef MITTO_LAYOUT_CARET_RECT_H_
#define MITTO_LAYOUT_CARET_RECT_H_

#include <stdint.h>

#include "mitto/layout/geometry/physical_rect.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class LayoutObject;
struct InlineCaretPosition;

// A caret in the coordinates of `layout_object`, or empty for none.
struct LocalCaretRect {
  CPPGC_STACK_ALLOCATED();

 public:
  bool IsEmpty() const { return !layout_object || rect.IsEmpty(); }

  const LayoutObject* layout_object = nullptr;
  PhysicalRect rect;
};

// Of a caret in a line. The position is not null.
LocalCaretRect ComputeLocalCaretRect(const InlineCaretPosition& caret_position);

// LayoutObject::LocalCaretRect() and its overrides: of a caret at an offset for
// editing in the node of an object that no line has a place for: in an empty
// block, or before or after a table or a replaced element.
PhysicalRect LocalCaretRectOf(const LayoutObject& object,
                              uint32_t caret_offset);

}  // namespace mitto

#endif  // MITTO_LAYOUT_CARET_RECT_H_
