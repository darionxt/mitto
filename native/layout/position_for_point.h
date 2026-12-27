// Copyright 2019 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2012 Apple Inc.
//               All rights reserved.
// Copyright (C) 2006 Oliver Hunt <ojh16@student.canterbury.ac.nz>
// Copyright (C) 2006 Apple Computer Inc.
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Where a caret goes for a point in a layout object, as Blink's
// PositionForPoint() of each kind of layout object, of a box fragment, of an
// inline cursor and of a text item finds it, which are functions here, as
// only hit tests need them yet. A point is in the object's coordinates, or in
// its containing block's for an inline object, as a hit test's local point
// is. With no editing in a Page beside the selection, a position next to
// editable content stays where these find it (editing_utilities.h).
//
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow.cc
// Upstream: third_party/blink/renderer/core/layout/layout_br.cc
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc
// Upstream: third_party/blink/renderer/core/layout/layout_text.cc
// Upstream: third_party/blink/renderer/core/layout/physical_box_fragment.cc
// Upstream: third_party/blink/renderer/core/layout/physical_fragment.h
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_inline_text.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_root.cc
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text.cc
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_row.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_cursor.cc
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.cc
// Upstream: third_party/blink/renderer/core/layout/inline/inline_caret_position.cc

#ifndef MITTO_LAYOUT_POSITION_FOR_POINT_H_
#define MITTO_LAYOUT_POSITION_FOR_POINT_H_

#include <stdint.h>

#include "mitto/dom/position.h"
#include "mitto/geometry/physical_offset.h"

namespace mitto {

class FragmentItem;
class FragmentItems;
class InlineCursor;
class LayoutObject;
class PhysicalBoxFragment;
struct InlineCaretPosition;

// InlineCaretPosition::ToPositionInDOMTreeWithAffinity(): the position of a
// caret in a line, which is not null.
PositionWithAffinity ToPositionInDomTreeWithAffinity(
    const InlineCaretPosition& caret_position);

// LayoutObject::PositionForPoint() and its overrides.
PositionWithAffinity PositionForPoint(const LayoutObject& object,
                                      const PhysicalOffset& point);
// PhysicalBoxFragment::PositionForPoint(): `point` in `fragment`.
PositionWithAffinity PositionForPoint(const PhysicalBoxFragment& fragment,
                                      PhysicalOffset point);

// LayoutObject's positions of its node: at `offset` in it, first in it or
// before it, last in it or after it, before it and after it, or near it for
// an object of no node.
PositionWithAffinity CreatePositionWithAffinity(
    const LayoutObject& object,
    int offset,
    TextAffinity affinity = TextAffinity::kDownstream);
PositionWithAffinity FirstPositionInOrBeforeThis(const LayoutObject& object);
PositionWithAffinity LastPositionInOrAfterThis(const LayoutObject& object);
PositionWithAffinity PositionBeforeThis(const LayoutObject& object);
PositionWithAffinity PositionAfterThis(const LayoutObject& object);

// InlineCursor's: a point of the lines of the cursor's root, which moves the
// cursor over them; of the line or inline box at the cursor; of the item at
// the cursor; the position at `text_offset` of the text at the cursor; and
// the first and last position of the line at the cursor.
PositionWithAffinity PositionForPointInInlineFormattingContext(
    InlineCursor& cursor,
    const PhysicalOffset& point,
    const PhysicalBoxFragment& container);
PositionWithAffinity PositionForPointInInlineBox(const InlineCursor& cursor,
                                                 const PhysicalOffset& point);
PositionWithAffinity PositionForPointInChild(
    const InlineCursor& cursor,
    const PhysicalOffset& point_in_container);
PositionWithAffinity PositionForPointInText(const InlineCursor& cursor,
                                            uint32_t text_offset);
PositionWithAffinity PositionForStartOfLine(const InlineCursor& cursor);
PositionWithAffinity PositionForEndOfLine(const InlineCursor& cursor);

// FragmentItem's, of a text item at `cursor`: the position at `point` in it,
// or at `text_offset`, and the offset in the text content at `point`.
PositionWithAffinity PositionForPointInText(const FragmentItem& item,
                                            const PhysicalOffset& point,
                                            const InlineCursor& cursor);
PositionWithAffinity PositionForPointInText(const FragmentItem& item,
                                            uint32_t text_offset,
                                            const InlineCursor& cursor);
uint32_t TextOffsetForPoint(const FragmentItem& item,
                            const PhysicalOffset& point,
                            const FragmentItems& items);

}  // namespace mitto

#endif  // MITTO_LAYOUT_POSITION_FOR_POINT_H_
