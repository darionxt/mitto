// Copyright (C) 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.  All rights reserved.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2004, 2005, 2006 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) 2014 Google, Inc.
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
// The elements in an svg that a rect meets or holds.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_layout_support.cc
// Upstream: third_party/blink/renderer/core/svg/svg_svg_element.cc

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/containers/flat_set.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_from_point.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_list.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/layout_svg_viewport_container.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

SVGElement* InnermostCommonSubtreeRoot(SVGSVGElement& svg_root,
                                       SVGElement* reference_element) {
  if (reference_element) {
    // The reference element is a descendant of the <svg> element
    // -> reference element is root of the common subtree.
    if (svg_root.Contains(reference_element)) {
      return reference_element;
    }
    // The <svg> element is not a descendant of the reference element
    // -> no common subtree.
    if (!reference_element->Contains(&svg_root)) {
      return nullptr;
    }
  }
  return &svg_root;
}

SVGGraphicsElement* AsSVGGraphicsElement(Node* node) {
  return IsSVGElement(node) &&
                 static_cast<SVGElement*>(node)->IsSVGGraphicsElement()
             ? static_cast<SVGGraphicsElement*>(node)
             : nullptr;
}

enum class ElementResultFilter {
  kOnlyDescendants,
  kDescendantsOrReference,
};

// The tree holds the elements of the lists here, as no script runs before a
// NodeList has them.
std::vector<Element*> ComputeIntersectionList(SVGSVGElement& root,
                                              SVGElement* reference_element,
                                              const gfx::RectF& rect,
                                              ElementResultFilter filter) {
  std::vector<Element*> elements;
  root.GetDocument().UpdateStyleAndLayout();
  const LayoutObject* const layout_object = root.GetLayoutObject();
  if (!layout_object) {
    return elements;
  }
  SVGElement* const common_subtree_root =
      InnermostCommonSubtreeRoot(root, reference_element);
  if (!common_subtree_root) {
    return elements;
  }

  const HitTestRequest request(
      HitTestRequest::kReadOnly | HitTestRequest::kActive |
      HitTestRequest::kListBased | HitTestRequest::kPenetratingList);
  const HitTestLocation location(rect.CenterPoint(), gfx::QuadF(rect));
  HitTestResult result(request, location);
  // Transform to the local space of `root`.
  // We could transform the location to the space of the reference element (the
  // common subtree), but that quickly gets quite hairy.
  const TransformedHitTestLocation local_location(
      location, root.ComputeCTM(SVGElement::CTMScope::kAncestor, &root));
  if (local_location) {
    if (const auto* const layout_root =
            DynamicTo<LayoutSVGRoot>(layout_object)) {
      layout_root->IntersectChildren(result, *local_location);
    } else {
      To<LayoutSVGViewportContainer>(*layout_object)
          .IntersectChildren(result, *local_location);
    }
  }
  // Do a first pass transforming text-nodes to their parents.
  elements = ElementsFromHitTestResult(TreeScopeOf(root), result);
  // We want all elements that are SVGGraphicsElements and descendants of the
  // common subtree root.
  std::erase_if(elements, [&](Element* element) {
    if (!AsSVGGraphicsElement(element) ||
        !common_subtree_root->Contains(element)) {
      return true;
    }
    return filter == ElementResultFilter::kOnlyDescendants &&
           element == common_subtree_root;
  });
  // Hit-testing traverses the tree from last to first child for each
  // container, so the result needs to be reversed.
  std::ranges::reverse(elements);
  return elements;
}

// One of the element types that can cause graphics to be drawn onto the target
// canvas. Specifically: circle, ellipse, image, line, path, polygon, polyline,
// rect, text and use. An image and a use have no box here yet.
bool IsEnclosureTarget(const LayoutObject* layout_object) {
  if (!layout_object ||
      layout_object->Style().UsedPointerEvents() == EPointerEvents::kNone) {
    return false;
  }
  return layout_object->IsSVGShape() || layout_object->IsSVGText();
}

// Whether `rect`, in the coordinates in `svg_root`, holds all that `element`
// paints.
bool IsEnclosed(SVGSVGElement& svg_root,
                SVGElement& element,
                const gfx::RectF& rect) {
  const LayoutObject* const layout_object = element.GetLayoutObject();
  if (!IsEnclosureTarget(layout_object)) {
    return false;
  }

  const AffineTransform ctm = AsSVGGraphicsElement(&element)->ComputeCTM(
      SVGElement::CTMScope::kAncestor, &svg_root);
  gfx::RectF visual_rect =
      svg_layout_support::VisualRectInLocalSVGCoordinates(*layout_object);
  // AdjustWithClipPathAndMask(). A mask leaves the rect as it is, as Blink adds
  // the rect to the bounds of the mask before it cuts it by them.
  if (const std::optional<gfx::RectF> clip_bounds =
          ClipperBounds(*layout_object)) {
    visual_rect.Intersect(*clip_bounds);
  }
  return rect.Contains(ctm.MapRect(visual_rect));
}

// Reports `member` where an element in `subtree_root`, the elements that it
// looks at, has no box here yet. Null for none of them.
void ReportIfKnownGapOfList(const SVGElement* subtree_root,
                            std::string_view member) {
  if (subtree_root && HoldsSVGElementWithoutBox(*subtree_root)) {
    ReportKnownGapOfGeometry(member);
  }
}

}  // namespace

NodeList* SVGSVGElement::GetIntersectionList(SVGRect* rect,
                                             SVGElement* reference_element) {
  const std::vector<Element*> elements =
      ComputeIntersectionList(*this, reference_element, rect->Rect(),
                              ElementResultFilter::kOnlyDescendants);
  ReportIfKnownGapOfList(InnermostCommonSubtreeRoot(*this, reference_element),
                         "SVGSVGElement.prototype.getIntersectionList");
  return NodeList::CreateStatic({elements.begin(), elements.end()});
}

bool SVGSVGElement::CheckIntersection(SVGElement* element, SVGRect* rect) {
  // If `element` is not an SVGGraphicsElement it can not intersect.
  if (!AsSVGGraphicsElement(element)) {
    return false;
  }

  // Collect intersecting descendants of the SVGSVGElement within `rect`.
  const std::vector<Element*> intersecting_elements =
      ComputeIntersectionList(*this, element, rect->Rect(),
                              ElementResultFilter::kDescendantsOrReference);
  const base::flat_set<const Element*> intersecting_element_set(
      intersecting_elements.begin(), intersecting_elements.end());
  ReportIfKnownGapOfList(element, "SVGSVGElement.prototype.checkIntersection");

  // This implements the spec section named "find the non-container graphics
  // elements" combined with the step that checks if all such elements are also
  // part of the intersecting descendants.
  size_t elements_matched = 0;
  for (Node* node = element; node; node = node->NextInTree(element)) {
    SVGGraphicsElement* const descendant = AsSVGGraphicsElement(node);
    if (!descendant || IsSVGElementNamed(descendant, u"g") ||
        IsSVGElementNamed(descendant, u"svg")) {
      continue;
    }
    if (!intersecting_element_set.contains(descendant)) {
      return false;
    }
    ++elements_matched;
  }
  // If at least one SVGGraphicsElement matched it's an intersection.
  return elements_matched > 0;
}

NodeList* SVGSVGElement::GetEnclosureList(SVGRect* query_rect,
                                          SVGElement* reference_element) {
  UpdateStyleAndLayoutForNode(*this);
  SVGElement* const root = InnermostCommonSubtreeRoot(*this, reference_element);
  ReportIfKnownGapOfList(root, "SVGSVGElement.prototype.getEnclosureList");

  const gfx::RectF rect = query_rect->Rect();
  std::vector<Node*> nodes;
  if (root) {
    for (Node* node = root->NextInTree(root); node;
         node = node->NextInTree(root)) {
      SVGGraphicsElement* const element = AsSVGGraphicsElement(node);
      if (element && IsEnclosed(*this, *element, rect)) {
        nodes.push_back(element);
      }
    }
  }
  return NodeList::CreateStatic(nodes);
}

bool SVGSVGElement::CheckEnclosure(SVGElement* element, SVGRect* rect) {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfList(element, "SVGSVGElement.prototype.checkEnclosure");
  return IsEnclosed(*this, *element, rect->Rect());
}

}  // namespace mitto
