// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_html_canvas.cc
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc

#include "mitto/layout/layout_html_canvas.h"

#include "mitto/dom/html_canvas_element.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LayoutHTMLCanvas::LayoutHTMLCanvas(HTMLCanvasElement* element)
    : LayoutReplaced(element), natural_size_(PhysicalSize(element->Size())) {}

const char* LayoutHTMLCanvas::GetName() const {
  return "LayoutHTMLCanvas";
}

bool LayoutHTMLCanvas::IsCanvas() const {
  return true;
}

void LayoutHTMLCanvas::CanvasSizeChanged() {
  PhysicalSize zoomed_size(
      static_cast<const HTMLCanvasElement*>(GetNode())->Size());
  zoomed_size.Scale(Style().EffectiveZoom());

  if (zoomed_size == natural_size_) {
    return;
  }

  natural_size_ = zoomed_size;

  if (!Parent()) {
    return;
  }

  SetIntrinsicLogicalWidthsDirty();
  SetNeedsLayout();
}

PhysicalNaturalSizingInfo LayoutHTMLCanvas::GetNaturalDimensions() const {
  return PhysicalNaturalSizingInfo::MakeFixed(natural_size_);
}

void LayoutHTMLCanvas::StyleDidChange(const ComputedStyle* old_style,
                                      const ComputedStyle& new_style) {
  LayoutReplaced::StyleDidChange(old_style, new_style);

  if (new_style.EffectiveZoom() !=
      (old_style ? *old_style : ComputedStyle::Initial()).EffectiveZoom()) {
    CanvasSizeChanged();
  }
}

}  // namespace mitto
