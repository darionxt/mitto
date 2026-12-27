// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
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
// Copyright (C) 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_embedded_content.cc
// Upstream: third_party/blink/renderer/core/layout/layout_embedded_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_frame.cc
// Upstream: third_party/blink/renderer/core/layout/layout_iframe.cc

#include "mitto/layout/layout_embedded_content.h"

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// LocalFrameView::EmbeddedReplacedContent() of the frame of `owner`: the box of
// the svg that is its document's root, or null for any other document.
const LayoutSVGRoot* EmbeddedReplacedContent(
    const HTMLFrameOwnerElement& owner) {
  const Window* const window = owner.ContentWindow();
  const LayoutView* const view = window && window->HasDocument()
                                     ? window->GetDocument().GetLayoutView()
                                     : nullptr;
  return view ? DynamicTo<LayoutSVGRoot>(view->FirstChild()) : nullptr;
}

}  // namespace

LayoutEmbeddedContent::LayoutEmbeddedContent(Element* element)
    : LayoutReplaced(element) {}

const char* LayoutEmbeddedContent::GetName() const {
  return "LayoutEmbeddedContent";
}

bool LayoutEmbeddedContent::IsLayoutEmbeddedContent() const {
  return true;
}

PhysicalNaturalSizingInfo LayoutEmbeddedContent::GetNaturalDimensions() const {
  return PhysicalNaturalSizingInfo::None();
}

gfx::Size LayoutEmbeddedContent::FrameSize() const {
  return ToRoundedSize(PhysicalContentBoxRect(*this).size);
}

bool LayoutEmbeddedContent::IsEmbeddedObject() const {
  return false;
}

LayoutFrame::LayoutFrame(Element* element) : LayoutEmbeddedContent(element) {
  SetInline(false);
}

const char* LayoutFrame::GetName() const {
  return "LayoutFrame";
}

bool LayoutFrame::IsFrame() const {
  return true;
}

LayoutIFrame::LayoutIFrame(Element* element) : LayoutEmbeddedContent(element) {}

const char* LayoutIFrame::GetName() const {
  return "LayoutIFrame";
}

LayoutEmbeddedObject::LayoutEmbeddedObject(Element* element)
    : LayoutEmbeddedContent(element) {}

const char* LayoutEmbeddedObject::GetName() const {
  return "LayoutEmbeddedObject";
}

void LayoutEmbeddedObject::NaturalSizeChanged() {
  SetNeedsLayoutAndIntrinsicWidthsRecalc();
}

PhysicalNaturalSizingInfo LayoutEmbeddedObject::GetNaturalDimensions() const {
  const LayoutSVGRoot* const svg_root = EmbeddedReplacedContent(
      static_cast<const HTMLFrameOwnerElement&>(*GetElement()));
  if (!svg_root) {
    return LayoutEmbeddedContent::GetNaturalDimensions();
  }
  NaturalSizingInfo sizing_info = svg_root->UnscaledNaturalSizingInfo();
  // Scale based on our zoom as the embedded document doesn't have that info.
  sizing_info.size.Scale(Style().EffectiveZoom());
  return PhysicalNaturalSizingInfo::FromSizingInfo(sizing_info);
}

bool LayoutEmbeddedObject::IsEmbeddedObject() const {
  return true;
}

bool LayoutEmbeddedObject::ShouldApplyObjectViewBox() const {
  return false;
}

}  // namespace mitto
