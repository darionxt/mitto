// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_text_path.cc

#include "mitto/layout/svg/layout_svg_text_path.h"

#include <optional>
#include <string>

#include "base/check_op.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_length.h"
#include "mitto/dom/svg_text_path_element.h"
#include "mitto/dom/svg_uri_reference.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_resource_targets.h"
#include "mitto/style/basic_shape_path.h"

namespace mitto {

PathPositionMapper::PathPositionMapper(const Path& path,
                                       float computed_path_length,
                                       float start_offset)
    : position_calculator_(path),
      path_length_(computed_path_length),
      path_start_offset_(start_offset) {}

PathPositionMapper::~PathPositionMapper() = default;

PathPositionMapper::PositionType PathPositionMapper::PointAndNormalAtLength(
    float length,
    PointAndTangent& point_and_tangent) {
  if (length < 0) {
    return kBeforePath;
  }
  if (length > path_length_) {
    return kAfterPath;
  }
  DCHECK_GE(length, 0);
  DCHECK_LE(length, path_length_);

  // The 'side' attribute, which would reverse the path, is behind a flag that
  // is off in Chrome.
  point_and_tangent = position_calculator_.PointAndNormalAtLength(length);
  return kOnPath;
}

LayoutSVGTextPath::LayoutSVGTextPath(SVGTextPathElement* element)
    : LayoutSVGInline(element, SvgType::kTextPath) {}

const char* LayoutSVGTextPath::GetName() const {
  return "LayoutSVGTextPath";
}

bool LayoutSVGTextPath::IsChildAllowed(LayoutObject* child,
                                       const ComputedStyle&) const {
  if (child->IsText()) {
    return svg_layout_support::IsLayoutableTextNode(*child);
  }

  return child->IsSVGInline() && !child->IsSVGTextPath();
}

std::unique_ptr<PathPositionMapper> LayoutSVGTextPath::LayoutPath() const {
  auto& text_path_element = static_cast<SVGTextPathElement&>(*GetNode());

  // Check if 'path' attribute is valid and its value is non-empty.
  Path path = text_path_element.PathOfAttribute();
  // The 'path' attribute defines path data inline, not in a separate
  // element, so there's no element with a 'pathLength' attribute to
  // provide an author path length. We use only the computed path length.
  std::optional<float> author_path_length;
  // If path attribute was not present or produced an empty/invalid path,
  // fall back to href
  if (path.IsEmpty()) {
    // Use href to reference a path element
    const Node& scope = OriginatingTreeScopeOf(text_path_element);
    const std::u16string id = SVGFragmentIdentifier(
        SVGHrefString(text_path_element), scope.GetDocument());
    Element* const target_element =
        id.empty() ? nullptr : View()->GetSvgResourceTargets().Find(scope, id);
    if (!IsSVGElementNamed(target_element, u"path")) {
      return nullptr;
    }
    auto& path_element = static_cast<SVGPathElement&>(*target_element);

    PathBuilder path_data(GetUnzoomedPath(path_element.PathData()));
    if (path_data.IsEmpty()) {
      return nullptr;
    }

    // Spec: The 'transform' attribute on the referenced 'path' ...
    // element represents a supplemental transformation relative to the current
    // user coordinate system for the current 'text' element, including any
    // adjustments to the current user coordinate system due to a possible
    // 'transform' property on the current 'text' element.
    // https://svgwg.org/svg2-draft/text.html#TextPathElement
    path_data.Transform(path_element.LocalCoordinateSpaceTransform(
        SVGElement::CTMScope::kNearestViewport));

    path = path_data.Finalize();
    author_path_length = path_element.AuthorPathLength();
  }

  if (path.IsEmpty()) {
    return nullptr;
  }

  // Determine the length to resolve any percentage 'startOffset'
  // against - either 'pathLength' (author path length) or the
  // computed length of the path.
  const float computed_path_length = path.length();
  const float offset_scale =
      author_path_length ? SVGGeometryElement::PathLengthScaleFactor(
                               computed_path_length, *author_path_length)
                         : 1;
  const float path_start_offset =
      text_path_element.StartOffset()->UserUnitsIn(
          author_path_length.value_or(computed_path_length)) *
      offset_scale;

  return std::make_unique<PathPositionMapper>(path, computed_path_length,
                                              path_start_offset);
}

}  // namespace mitto
