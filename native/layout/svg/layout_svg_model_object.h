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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_model_object.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_model_object.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_MODEL_OBJECT_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_MODEL_OBJECT_H_

#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/svg_layout_info.h"

namespace mitto {

class SVGElement;

// Most boxes in an svg are of this class. They have a place in the coordinates
// of their parent rather than in a containing block, and no fragments.
class LayoutSVGModelObject : public LayoutObject {
 public:
  LayoutSVGModelObject(SVGElement* element, SvgType type);

  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;

  // Hides LayoutObject's: each is of an element of SVG.
  SVGElement* GetElement() const;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

  // Whether the transform is relative to a reference box that has changed.
  bool CheckForImplicitTransformChange(const SVGLayoutInfo& layout_info,
                                       bool bbox_changed) const;
};

template <>
struct DowncastTraits<LayoutSVGModelObject> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGContainer() || object.IsSVGShape();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_MODEL_OBJECT_H_
