// Copyright (c) 2009, Google Inc. All rights reserved.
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
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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

#include "mitto/layout/svg/layout_svg_model_object.h"

#include <string_view>

#include "base/notreached.h"
#include "mitto/dom/svg_element.h"
#include "mitto/layout/svg/svg_content_container.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

// IsLayoutObjectOfResourceContainer(): whether `object` is in a resource, such
// as a <clipPath>.
bool IsInResourceContainer(const LayoutObject& object) {
  static constexpr std::u16string_view kResources[] = {
      u"clipPath", u"filter",  u"linearGradient", u"marker",
      u"mask",     u"pattern", u"radialGradient",
  };
  for (const LayoutObject* current = &object; current;
       current = current->Parent()) {
    if (!current->IsSVGHiddenContainer()) {
      continue;
    }
    for (const std::u16string_view name : kResources) {
      if (IsSVGElementNamed(current->GetNode(), name)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace

LayoutSVGModelObject::LayoutSVGModelObject(SVGElement* element, SvgType type)
    : LayoutObject(element) {
  SetSvgType(type);
}

bool LayoutSVGModelObject::IsChildAllowed(LayoutObject* child,
                                          const ComputedStyle& style) const {
  return SVGContentContainer::IsChildAllowed(*child);
}

SVGElement* LayoutSVGModelObject::GetElement() const {
  return static_cast<SVGElement*>(GetNode());
}

void LayoutSVGModelObject::StyleDidChange(const ComputedStyle* old_style,
                                          const ComputedStyle& new_style) {
  LayoutObject::StyleDidChange(old_style, new_style);
  if (old_style && SelfNeedsFullLayout()) {
    SetNeedsTransformUpdate();
  }
  // LayoutSVGResourceContainer::StyleChanged(): elsewhere a <textPath> goes on
  // along the path as it was, until its text has a layout for another reason.
  if (old_style && IsInResourceContainer(*this)) {
    GetElement()->MarkIncomingReferencesForLayout();
  }
}

bool LayoutSVGModelObject::CheckForImplicitTransformChange(
    const SVGLayoutInfo& layout_info,
    bool bbox_changed) const {
  // If the transform is relative to the reference box, check relevant
  // conditions to see if we need to recompute the transform.
  switch (Style().TransformBox()) {
    case ETransformBox::kViewBox:
      return layout_info.viewport_changed;
    case ETransformBox::kFillBox:
    case ETransformBox::kContentBox:
    case ETransformBox::kStrokeBox:
    case ETransformBox::kBorderBox:
      return bbox_changed;
  }
  NOTREACHED();
}

}  // namespace mitto
