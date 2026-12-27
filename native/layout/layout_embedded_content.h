// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008, 2009, 2010, 2012 Apple Inc.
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
// Upstream: third_party/blink/renderer/core/layout/layout_embedded_content.h
// Upstream: third_party/blink/renderer/core/layout/layout_embedded_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_frame.h
// Upstream: third_party/blink/renderer/core/layout/layout_iframe.h

#ifndef MITTO_LAYOUT_LAYOUT_EMBEDDED_CONTENT_H_
#define MITTO_LAYOUT_LAYOUT_EMBEDDED_CONTENT_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/natural_sizing_info.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

class Element;

// The box of an element that shows a frame, which has no natural size.
class LayoutEmbeddedContent : public LayoutReplaced {
 public:
  explicit LayoutEmbeddedContent(Element* element);

  const char* GetName() const override;

  bool IsLayoutEmbeddedContent() const final;
  PhysicalNaturalSizingInfo GetNaturalDimensions() const override;

  // The size of the viewport of the frame in it, in layout's pixels, by the
  // last layout: its content box, rounded, so that no fraction of a pixel lays
  // out the frame again.
  gfx::Size FrameSize() const;
  // Whether it is that of an <object> or an <embed>.
  virtual bool IsEmbeddedObject() const;
};

template <>
struct DowncastTraits<LayoutEmbeddedContent> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutEmbeddedContent();
  }
};

// That of a <frame> in a <frameset>, which gives it its size.
class LayoutFrame final : public LayoutEmbeddedContent {
 public:
  explicit LayoutFrame(Element* element);

  const char* GetName() const override;

  bool IsFrame() const override;
};

// That of an <iframe> or a <fencedframe>.
class LayoutIFrame final : public LayoutEmbeddedContent {
 public:
  explicit LayoutIFrame(Element* element);

  const char* GetName() const override;
};

// That of an <object> or an <embed> that shows no image. It takes the natural
// size of the SVG document that its frame shows.
class LayoutEmbeddedObject final : public LayoutEmbeddedContent {
 public:
  explicit LayoutEmbeddedObject(Element* element);

  const char* GetName() const override;

  // The natural size of the SVG document in its frame has changed.
  void NaturalSizeChanged();
  PhysicalNaturalSizingInfo GetNaturalDimensions() const override;
  bool IsEmbeddedObject() const override;

 protected:
  bool ShouldApplyObjectViewBox() const override;
};

template <>
struct DowncastTraits<LayoutEmbeddedObject> {
  static bool AllowFrom(const LayoutObject& object) {
    const auto* const box = DynamicTo<LayoutEmbeddedContent>(object);
    return box && box->IsEmbeddedObject();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_EMBEDDED_CONTENT_H_
