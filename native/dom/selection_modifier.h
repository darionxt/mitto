// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
// How Selection.modify() moves or extends a selection by a unit of text.
//
// Upstream: third_party/blink/renderer/core/editing/selection_modifier.h
// Upstream: third_party/blink/renderer/core/editing/text_granularity.h

#ifndef MITTO_DOM_SELECTION_MODIFIER_H_
#define MITTO_DOM_SELECTION_MODIFIER_H_

#include <stdint.h>

#include <optional>

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/selection_template.h"
#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

enum class SelectionModifyAlteration : uint8_t {
  kMove,
  // The anchor stays.
  kExtend,
};

enum class SelectionModifyDirection : uint8_t {
  kBackward,
  kForward,
  // One of the two, by the direction of the text.
  kLeft,
  kRight,
};

enum class TextGranularity : uint8_t {
  kCharacter,
  kWord,
  kSentence,
  kLine,
  kParagraph,
  kSentenceBoundary,
  kLineBoundary,
  kParagraphBoundary,
  kDocumentBoundary,
};

struct ModifiedSelection {
  CPPGC_STACK_ALLOCATED();

 public:
  SelectionInDomTree selection;
  // The column that a change by line or paragraph kept to, a coordinate along
  // the lines, for the next such change. None for any other.
  std::optional<LayoutUnit> line_direction_point;
};

// What `selection` becomes, as Blink's SelectionModifier::Modify() on Windows
// has it, or nullopt where it has no place to go. A change by line or paragraph
// keeps to the column of the change before, `line_direction_point`, or without
// one to that of the focus. The layout is up to date.
std::optional<ModifiedSelection> ModifySelection(
    const SelectionInDomTree& selection,
    SelectionModifyAlteration alter,
    SelectionModifyDirection direction,
    TextGranularity granularity,
    std::optional<LayoutUnit> line_direction_point = std::nullopt);

// What `selection` becomes as it goes up, for `kBackward`, or down by at most
// `vertical_distance` pixels to the line that is the farthest, as Blink's
// ModifyWithPageGranularity() has it, or nullopt. The layout is up to date.
std::optional<SelectionInDomTree> ModifySelectionByPage(
    const SelectionInDomTree& selection,
    SelectionModifyAlteration alter,
    int32_t vertical_distance,
    SelectionModifyDirection direction);

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_MODIFIER_H_
