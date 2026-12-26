// Copyright (C) 2004, 2005, 2007, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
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
// What a page asks of the layout of SVG's text, and the marks that a changed
// attribute of a text's elements leaves on its boxes.
//
// Upstream: third_party/blink/renderer/core/svg/svg_text_content_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_text_positioning_element.cc

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_text.h"
#include "mitto/layout/svg/svg_text_query.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

// The box of `element`, if it is of a <text> or in one that is laid out, or
// null.
LayoutObject* TextOrInlineBox(const Element& element) {
  LayoutObject* const object = element.GetLayoutObject();
  return object &&
                 (object->IsSVGText() || object->IsInInlineFormattingContext())
             ? object
             : nullptr;
}

// Reports `member` of an element of a text with a <textPath> in it, whose
// characters are missing.
void ReportIfKnownGapOfTextPath(const Element& element,
                                std::string_view member) {
  if (!element.IsConnected()) {
    return;
  }
  const Element* outermost = &element;
  for (const Element* current = &element; IsSVGElement(current);
       current = current->ParentElement()) {
    if (IsSVGElementNamed(current, u"text")) {
      outermost = current;
    }
  }
  if (HoldsSVGElementWithoutBox(*outermost)) {
    ReportKnownGapOfGeometry(member);
  }
}

// MarkForLayoutAndParentResourceInvalidation() for an element of a text, whose
// positions are to be found again.
void MarkTextForLayout(LayoutObject& layout_object) {
  if (LayoutSVGText* const text =
          LayoutSVGText::LocateLayoutSVGTextAncestor(&layout_object)) {
    text->SetNeedsPositioningValuesUpdate();
  }
  layout_object.SetNeedsLayout();
}

}  // namespace

// SVGTextContentElement.

int32_t SVGTextContentElement::GetNumberOfChars() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfTextPath(
      *this, "SVGTextContentElement.prototype.getNumberOfChars");
  const LayoutObject* const object = TextOrInlineBox(*this);
  return object
             ? static_cast<int32_t>(SvgTextQuery(*object).NumberOfCharacters())
             : 0;
}

float SVGTextContentElement::GetComputedTextLength() {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfTextPath(
      *this, "SVGTextContentElement.prototype.getComputedTextLength");
  const LayoutObject* const object = TextOrInlineBox(*this);
  if (!object) {
    return 0;
  }
  const SvgTextQuery query(*object);
  return query.SubStringLength(0, query.NumberOfCharacters());
}

float SVGTextContentElement::GetSubStringLength(
    uint32_t charnum,
    uint32_t nchars,
    bindings::ExceptionState& exception_state) {
  if (!CheckCharacterIndex(charnum,
                           "SVGTextContentElement.prototype.getSubStringLength",
                           exception_state)) {
    return 0;
  }
  const SvgTextQuery query(*TextOrInlineBox(*this));
  return query.SubStringLength(
      charnum, std::min(nchars, query.NumberOfCharacters() - charnum));
}

SVGPoint* SVGTextContentElement::GetStartPositionOfChar(
    uint32_t charnum,
    bindings::ExceptionState& exception_state) {
  if (!CheckCharacterIndex(
          charnum, "SVGTextContentElement.prototype.getStartPositionOfChar",
          exception_state)) {
    return nullptr;
  }
  return SVGPoint::CreateDetached(
      SvgTextQuery(*TextOrInlineBox(*this)).StartPositionOfCharacter(charnum));
}

SVGPoint* SVGTextContentElement::GetEndPositionOfChar(
    uint32_t charnum,
    bindings::ExceptionState& exception_state) {
  if (!CheckCharacterIndex(
          charnum, "SVGTextContentElement.prototype.getEndPositionOfChar",
          exception_state)) {
    return nullptr;
  }
  return SVGPoint::CreateDetached(
      SvgTextQuery(*TextOrInlineBox(*this)).EndPositionOfCharacter(charnum));
}

SVGRect* SVGTextContentElement::GetExtentOfChar(
    uint32_t charnum,
    bindings::ExceptionState& exception_state) {
  if (!CheckCharacterIndex(charnum,
                           "SVGTextContentElement.prototype.getExtentOfChar",
                           exception_state)) {
    return nullptr;
  }
  return SVGRect::CreateDetached(
      SvgTextQuery(*TextOrInlineBox(*this)).ExtentOfCharacter(charnum));
}

float SVGTextContentElement::GetRotationOfChar(
    uint32_t charnum,
    bindings::ExceptionState& exception_state) {
  if (!CheckCharacterIndex(charnum,
                           "SVGTextContentElement.prototype.getRotationOfChar",
                           exception_state)) {
    return 0;
  }
  return SvgTextQuery(*TextOrInlineBox(*this)).RotationOfCharacter(charnum);
}

int32_t SVGTextContentElement::GetCharNumAtPosition(
    const bindings::DOMPointInit& point) {
  // If either of the x or y properties on point are infinite or NaN, then the
  // method must return -1.
  if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
    return -1;
  }
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfTextPath(
      *this, "SVGTextContentElement.prototype.getCharNumAtPosition");
  const LayoutObject* const object = TextOrInlineBox(*this);
  return object ? SvgTextQuery(*object).CharacterNumberAtPosition(
                      gfx::PointF(ClampToFloat(point.x), ClampToFloat(point.y)))
                : -1;
}

void SVGTextContentElement::SelectSubString(
    uint32_t charnum,
    uint32_t nchars,
    bindings::ExceptionState& exception_state) {
  if (!CheckCharacterIndex(charnum,
                           "SVGTextContentElement.prototype.selectSubString",
                           exception_state)) {
    return;
  }
  const uint32_t number_of_chars =
      SvgTextQuery(*TextOrInlineBox(*this)).NumberOfCharacters();
  GetDocument().EnsureFrameSelection().SelectSubString(
      *this, charnum, std::min(nchars, number_of_chars - charnum));
}

bool SVGTextContentElement::CheckCharacterIndex(
    uint32_t charnum,
    std::string_view member,
    bindings::ExceptionState& exception_state) {
  UpdateStyleAndLayoutForNode(*this);
  ReportIfKnownGapOfTextPath(*this, member);
  const LayoutObject* const object = TextOrInlineBox(*this);
  const uint32_t number_of_chars =
      object ? SvgTextQuery(*object).NumberOfCharacters() : 0;
  if (charnum < number_of_chars) {
    return true;
  }
  // ExceptionMessages::IndexExceedsMaximumBound().
  exception_state.ThrowDOMException(
      "IndexSizeError",
      base::StrCat({"The charnum provided (", base::NumberToString(charnum),
                    ") is greater than ",
                    charnum == number_of_chars ? "or equal to " : "",
                    "the maximum bound (",
                    base::NumberToString(number_of_chars), ")."}));
  return false;
}

bool SVGTextContentElement::TextLengthIsSpecifiedByUser() const {
  // The parser and a copy set the attribute without a change.
  return text_length_was_set_ || FindAttribute(u"textLength");
}

void SVGTextContentElement::SvgAttributeChanged(const QualifiedName& name) {
  const bool is_text_length =
      !name.namespace_uri && name.local_name == u"textLength";
  if (is_text_length) {
    text_length_was_set_ = true;
  }
  if (is_text_length ||
      (!name.namespace_uri && name.local_name == u"lengthAdjust") ||
      (name.namespace_uri == html_names::kXmlNamespace &&
       name.local_name == u"space")) {
    if (LayoutObject* const layout_object = GetLayoutObject()) {
      MarkTextForLayout(*layout_object);
    }
    return;
  }
  SVGGraphicsElement::SvgAttributeChanged(name);
}

bool SVGTextContentElement::SelfHasRelativeLengths() {
  // Any element of the <text> subtree is advertized as using relative lengths.
  // On any window size change, we have to relayout the text subtree, as the
  // effective 'on-screen' font size may change.
  return true;
}

bool SVGTextContentElement::IsSVGTextContentElement() const {
  return true;
}

// SVGTextPositioningElement.

void SVGTextPositioningElement::SvgAttributeChanged(const QualifiedName& name) {
  const std::u16string_view local_name = name.local_name;
  if (!name.namespace_uri &&
      (local_name == u"x" || local_name == u"y" || local_name == u"dx" ||
       local_name == u"dy" || local_name == u"rotate")) {
    if (LayoutObject* const layout_object = GetLayoutObject()) {
      MarkTextForLayout(*layout_object);
    }
    return;
  }
  SVGTextContentElement::SvgAttributeChanged(name);
}

}  // namespace mitto
