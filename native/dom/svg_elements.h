// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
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
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The elements of SVG, whose classes have their interfaces' animated values,
// lists, rectangles, aspect ratios, angles, points and transforms: each other
// member of theirs that is not a reflected attribute is a Known Gap. Blink's
// classes of the same names hold what layout and animation need. SVG's a
// follows its link as Blink's does.
//
// Upstream: third_party/blink/renderer/core/svg/svg_tag_names.json5
// Upstream: third_party/blink/renderer/core/svg/svg_a_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_filter_primitive_standard_attributes.h

#ifndef MITTO_DOM_SVG_ELEMENTS_H_
#define MITTO_DOM_SVG_ELEMENTS_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/bindings/dictionaries.h"
#include "mitto/css/svg_path.h"
#include "mitto/dom/script_element_base.h"
#include "mitto/dom/svg_element.h"
#include "mitto/geometry/affine_transform.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Path;

class SVGAnimationElement : public SVGElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

 protected:
  SVGAnimationElement(Document& document, const std::u16string& local_name);
};

class SVGComponentTransferFunctionElement : public SVGElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumberList* TableValues();
  SVGAnimatedEnumeration* Type();
  SVGAnimatedNumber* Slope();
  SVGAnimatedNumber* Intercept();
  SVGAnimatedNumber* Amplitude();
  SVGAnimatedNumber* Exponent();
  SVGAnimatedNumber* Offset();

 protected:
  SVGComponentTransferFunctionElement(Document& document,
                                      const std::u16string& local_name);
};

// SVGFilterPrimitiveStandardAttributes, which the filter primitives include:
// their subregion's lengths, as Blink's class of that name has them.
class SVGFilterPrimitiveStandardAttributes : public SVGElement {
 public:
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();

  // SVGElement:
  bool IsFilterEffect() const final;

 protected:
  SVGFilterPrimitiveStandardAttributes(Document& document,
                                       const std::u16string& local_name);
};

class SVGGradientElement : public SVGElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedEnumeration* GradientUnits();
  SVGAnimatedTransformList* GradientTransform();
  SVGAnimatedEnumeration* SpreadMethod();

 protected:
  SVGGradientElement(Document& document, const std::u16string& local_name);
};

class SVGGraphicsElement : public SVGElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedTransformList* Transform();
  SVGRect* GetBBoxFromJavascript();
  SVGMatrix* GetCTM();
  SVGMatrix* GetScreenCTM();
  SVGElement* NearestViewportElement() const;
  SVGElement* FarthestViewportElement() const;

  // Element's: one that is rendered can have the focus with a listener of a
  // focus event, or for what makes any element focusable.
  FocusableState SupportsFocus() const override;

  // Blink's IsNonRendered(): its box is in one that does not show what it
  // holds, such as that of defs. It says nothing of an element with no box.
  bool IsNonRendered() const;

  // The transform of its coordinates to those of what `scope` names, which is
  // `ancestor` for CTMScope::kAncestor.
  AffineTransform ComputeCTM(CTMScope scope,
                             const SVGGraphicsElement* ancestor = nullptr);
  // The bounding box of its box, which it has.
  virtual gfx::RectF GetBBox();

  // SVGElement:
  bool IsValid() override;
  bool IsSVGGraphicsElement() const override;
  AffineTransform LocalCoordinateSpaceTransform(CTMScope scope) override;

 protected:
  SVGGraphicsElement(Document& document, const std::u16string& local_name);

  // SVGElement:
  void SvgAttributeChanged(const QualifiedName& name) override;
};

class SVGGeometryElement : public SVGGraphicsElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumber* PathLength();
  virtual float GetTotalLength(bindings::ExceptionState& exception_state);
  virtual SVGPoint* GetPointAtLength(float length,
                                     bindings::ExceptionState& exception_state);
  bool IsPointInFill(const bindings::DOMPointInit& point);
  bool IsPointInStroke(const bindings::DOMPointInit& point);

  // Its outline in its own coordinates, by its computed style and its box.
  virtual Path AsPath() = 0;
  // What a length along the outline that goes by `pathLength` is to be
  // multiplied by: 1 without that attribute.
  float PathLengthScaleFactor();
  static float PathLengthScaleFactor(float computed_path_length,
                                     float author_path_length);
  // That attribute, or nothing where it is not there or is an error.
  std::optional<float> AuthorPathLength();
  // Whether its box has to take its outline again for a new size of the
  // viewport. Boxes that find out from the style do not ask.
  virtual bool PathDependsOnViewport();

 protected:
  SVGGeometryElement(Document& document, const std::u16string& local_name);

  // SVGElement:
  void SvgAttributeChanged(const QualifiedName& name) override;
  // Whether the element's outline goes by the attribute.
  virtual bool IsGeometryAttribute(std::u16string_view local_name) const = 0;
};

class SVGTextContentElement : public SVGGraphicsElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* TextLength();
  SVGAnimatedEnumeration* LengthAdjust();
  int32_t GetNumberOfChars();
  float GetComputedTextLength();
  float GetSubStringLength(uint32_t charnum,
                           uint32_t nchars,
                           bindings::ExceptionState& exception_state);
  SVGPoint* GetStartPositionOfChar(uint32_t charnum,
                                   bindings::ExceptionState& exception_state);
  SVGPoint* GetEndPositionOfChar(uint32_t charnum,
                                 bindings::ExceptionState& exception_state);
  SVGRect* GetExtentOfChar(uint32_t charnum,
                           bindings::ExceptionState& exception_state);
  float GetRotationOfChar(uint32_t charnum,
                          bindings::ExceptionState& exception_state);
  int32_t GetCharNumAtPosition(const bindings::DOMPointInit& point);
  void SelectSubString(uint32_t charnum,
                       uint32_t nchars,
                       bindings::ExceptionState& exception_state);

  // Whether textLength has been set, even where it is gone again.
  bool TextLengthIsSpecifiedByUser() const;
  // Whether textLength stretches the glyphs, and not only what is between them.
  bool AdjustsLengthOfGlyphs();

  // SVGElement:
  bool SelfHasRelativeLengths() override;
  bool IsSVGTextContentElement() const override;

 protected:
  SVGTextContentElement(Document& document, const std::u16string& local_name);

  // SVGElement:
  void SvgAttributeChanged(const QualifiedName& name) override;

 private:
  // Brings the layout up to date, and returns whether the text has the
  // character, or else throws.
  bool CheckCharacterIndex(uint32_t charnum,
                           bindings::ExceptionState& exception_state);

  bool text_length_was_set_ = false;
};

class SVGTextPositioningElement : public SVGTextContentElement {
 public:
  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLengthList* X();
  SVGAnimatedLengthList* Y();
  SVGAnimatedLengthList* Dx();
  SVGAnimatedLengthList* Dy();
  SVGAnimatedNumberList* Rotate();

 protected:
  SVGTextPositioningElement(Document& document,
                            const std::u16string& local_name);

  // SVGElement:
  void SvgAttributeChanged(const QualifiedName& name) override;
};

class SVGAElement final : public SVGGraphicsElement {
 public:
  static SVGAElement* Create(Document& document);

  explicit SVGAElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* SvgTarget();
  int32_t DefaultTabIndex() const override;
  // Element's: a link that is not editable can have the focus while it is
  // rendered.
  FocusableState SupportsFocus() const override;
  // Node's: activation behaviour, href or not, as Blink's SVGAElement has,
  // which runs nothing of its own. Its default event handler follows the
  // link that a click activates, as Blink's DefaultEventHandler() does,
  // after a descendant's DOMActivate, which may handle the click first.
  bool HasActivationBehavior() const override;
  void DefaultEventHandler(Event& event) override;
  DOMTokenList* RelList() {
    return EnsureTokenList(u"rel", DOMTokenList::SupportedTokens::kRel);
  }
};

class SVGAnimateElement final : public SVGAnimationElement {
 public:
  static SVGAnimateElement* Create(Document& document);

  explicit SVGAnimateElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGAnimateMotionElement final : public SVGAnimationElement {
 public:
  static SVGAnimateMotionElement* Create(Document& document);

  explicit SVGAnimateMotionElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGAnimateTransformElement final : public SVGAnimationElement {
 public:
  static SVGAnimateTransformElement* Create(Document& document);

  explicit SVGAnimateTransformElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGCircleElement final : public SVGGeometryElement {
 public:
  static SVGCircleElement* Create(Document& document);

  explicit SVGCircleElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* Cx();
  SVGAnimatedLength* Cy();
  SVGAnimatedLength* R();

  // SVGGeometryElement:
  Path AsPath() override;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

class SVGClipPathElement final : public SVGElement {
 public:
  static SVGClipPathElement* Create(Document& document);

  explicit SVGClipPathElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedEnumeration* ClipPathUnits();
  SVGAnimatedTransformList* Transform();

  // SVGElement:
  AffineTransform LocalCoordinateSpaceTransform(CTMScope scope) override;
};

class SVGDefsElement final : public SVGGraphicsElement {
 public:
  static SVGDefsElement* Create(Document& document);

  explicit SVGDefsElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element's: never focusable.
  FocusableState SupportsFocus() const override;
};

class SVGDescElement final : public SVGElement {
 public:
  static SVGDescElement* Create(Document& document);

  explicit SVGDescElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGEllipseElement final : public SVGGeometryElement {
 public:
  static SVGEllipseElement* Create(Document& document);

  explicit SVGEllipseElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* Cx();
  SVGAnimatedLength* Cy();
  SVGAnimatedLength* Rx();
  SVGAnimatedLength* Ry();

  // SVGGeometryElement:
  Path AsPath() override;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

class SVGFEBlendElement final : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEBlendElement* Create(Document& document);

  explicit SVGFEBlendElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedString* In2();
  SVGAnimatedEnumeration* Mode();
};

class SVGFEColorMatrixElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEColorMatrixElement* Create(Document& document);

  explicit SVGFEColorMatrixElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumberList* Values();
  SVGAnimatedString* In1();
  SVGAnimatedEnumeration* Type();
};

class SVGFEComponentTransferElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEComponentTransferElement* Create(Document& document);

  explicit SVGFEComponentTransferElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
};

class SVGFECompositeElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFECompositeElement* Create(Document& document);

  explicit SVGFECompositeElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In2();
  SVGAnimatedString* In1();
  SVGAnimatedEnumeration* SvgOperator();
  SVGAnimatedNumber* K1();
  SVGAnimatedNumber* K2();
  SVGAnimatedNumber* K3();
  SVGAnimatedNumber* K4();
};

class SVGFEConvolveMatrixElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEConvolveMatrixElement* Create(Document& document);

  explicit SVGFEConvolveMatrixElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumberList* KernelMatrix();
  SVGAnimatedString* In1();
  SVGAnimatedInteger* OrderX();
  SVGAnimatedInteger* OrderY();
  SVGAnimatedNumber* Divisor();
  SVGAnimatedNumber* Bias();
  SVGAnimatedInteger* TargetX();
  SVGAnimatedInteger* TargetY();
  SVGAnimatedEnumeration* EdgeMode();
  SVGAnimatedNumber* KernelUnitLengthX();
  SVGAnimatedNumber* KernelUnitLengthY();
  SVGAnimatedBoolean* PreserveAlpha();
};

class SVGFEDiffuseLightingElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEDiffuseLightingElement* Create(Document& document);

  explicit SVGFEDiffuseLightingElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedNumber* SurfaceScale();
  SVGAnimatedNumber* DiffuseConstant();
  SVGAnimatedNumber* KernelUnitLengthX();
  SVGAnimatedNumber* KernelUnitLengthY();
};

class SVGFEDisplacementMapElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEDisplacementMapElement* Create(Document& document);

  explicit SVGFEDisplacementMapElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedString* In2();
  SVGAnimatedNumber* Scale();
  SVGAnimatedEnumeration* XChannelSelector();
  SVGAnimatedEnumeration* YChannelSelector();
};

class SVGFEDistantLightElement final : public SVGElement {
 public:
  static SVGFEDistantLightElement* Create(Document& document);

  explicit SVGFEDistantLightElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumber* Azimuth();
  SVGAnimatedNumber* Elevation();
};

class SVGFEDropShadowElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEDropShadowElement* Create(Document& document);

  explicit SVGFEDropShadowElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedNumber* Dx();
  SVGAnimatedNumber* Dy();
  SVGAnimatedNumber* StdDeviationX();
  SVGAnimatedNumber* StdDeviationY();
  void SetStdDeviation(float std_deviation_x, float std_deviation_y);
};

class SVGFEFloodElement final : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEFloodElement* Create(Document& document);

  explicit SVGFEFloodElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGFEFuncAElement final : public SVGComponentTransferFunctionElement {
 public:
  static SVGFEFuncAElement* Create(Document& document);

  explicit SVGFEFuncAElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGFEFuncBElement final : public SVGComponentTransferFunctionElement {
 public:
  static SVGFEFuncBElement* Create(Document& document);

  explicit SVGFEFuncBElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGFEFuncGElement final : public SVGComponentTransferFunctionElement {
 public:
  static SVGFEFuncGElement* Create(Document& document);

  explicit SVGFEFuncGElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGFEFuncRElement final : public SVGComponentTransferFunctionElement {
 public:
  static SVGFEFuncRElement* Create(Document& document);

  explicit SVGFEFuncRElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGFEGaussianBlurElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEGaussianBlurElement* Create(Document& document);

  explicit SVGFEGaussianBlurElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedNumber* StdDeviationX();
  SVGAnimatedNumber* StdDeviationY();
  void SetStdDeviation(float std_deviation_x, float std_deviation_y);
};

class SVGFEMergeElement final : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEMergeElement* Create(Document& document);

  explicit SVGFEMergeElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGFEMergeNodeElement final : public SVGElement {
 public:
  static SVGFEMergeNodeElement* Create(Document& document);

  explicit SVGFEMergeNodeElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
};

class SVGFEMorphologyElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEMorphologyElement* Create(Document& document);

  explicit SVGFEMorphologyElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedEnumeration* SvgOperator();
  SVGAnimatedNumber* RadiusX();
  SVGAnimatedNumber* RadiusY();
};

class SVGFEOffsetElement final : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFEOffsetElement* Create(Document& document);

  explicit SVGFEOffsetElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedNumber* Dx();
  SVGAnimatedNumber* Dy();
};

class SVGFEPointLightElement final : public SVGElement {
 public:
  static SVGFEPointLightElement* Create(Document& document);

  explicit SVGFEPointLightElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumber* X();
  SVGAnimatedNumber* Y();
  SVGAnimatedNumber* Z();
};

class SVGFESpecularLightingElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFESpecularLightingElement* Create(Document& document);

  explicit SVGFESpecularLightingElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
  SVGAnimatedNumber* SurfaceScale();
  SVGAnimatedNumber* SpecularConstant();
  SVGAnimatedNumber* SpecularExponent();
  SVGAnimatedNumber* KernelUnitLengthX();
  SVGAnimatedNumber* KernelUnitLengthY();
};

class SVGFESpotLightElement final : public SVGElement {
 public:
  static SVGFESpotLightElement* Create(Document& document);

  explicit SVGFESpotLightElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumber* X();
  SVGAnimatedNumber* Y();
  SVGAnimatedNumber* Z();
  SVGAnimatedNumber* PointsAtX();
  SVGAnimatedNumber* PointsAtY();
  SVGAnimatedNumber* PointsAtZ();
  SVGAnimatedNumber* SpecularExponent();
  SVGAnimatedNumber* LimitingConeAngle();
};

class SVGFETileElement final : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFETileElement* Create(Document& document);

  explicit SVGFETileElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedString* In1();
};

class SVGFETurbulenceElement final
    : public SVGFilterPrimitiveStandardAttributes {
 public:
  static SVGFETurbulenceElement* Create(Document& document);

  explicit SVGFETurbulenceElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumber* BaseFrequencyX();
  SVGAnimatedNumber* BaseFrequencyY();
  SVGAnimatedInteger* NumOctaves();
  SVGAnimatedNumber* Seed();
  SVGAnimatedEnumeration* StitchTiles();
  SVGAnimatedEnumeration* Type();
};

class SVGFilterElement final : public SVGElement {
 public:
  static SVGFilterElement* Create(Document& document);

  explicit SVGFilterElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();
  SVGAnimatedEnumeration* FilterUnits();
  SVGAnimatedEnumeration* PrimitiveUnits();
};

class SVGForeignObjectElement final : public SVGGraphicsElement {
 public:
  static SVGForeignObjectElement* Create(Document& document);

  explicit SVGForeignObjectElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();

 protected:
  void SvgAttributeChanged(const QualifiedName& name) override;
};

class SVGGElement final : public SVGGraphicsElement {
 public:
  static SVGGElement* Create(Document& document);

  explicit SVGGElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGLineElement final : public SVGGeometryElement {
 public:
  static SVGLineElement* Create(Document& document);

  explicit SVGLineElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X1();
  SVGAnimatedLength* Y1();
  SVGAnimatedLength* X2();
  SVGAnimatedLength* Y2();

  // SVGGeometryElement:
  Path AsPath() override;
  bool PathDependsOnViewport() override;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

class SVGLinearGradientElement final : public SVGGradientElement {
 public:
  static SVGLinearGradientElement* Create(Document& document);

  explicit SVGLinearGradientElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X1();
  SVGAnimatedLength* Y1();
  SVGAnimatedLength* X2();
  SVGAnimatedLength* Y2();
};

class SVGMPathElement final : public SVGElement {
 public:
  static SVGMPathElement* Create(Document& document);

  explicit SVGMPathElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGMarkerElement final : public SVGElement {
 public:
  static SVGMarkerElement* Create(Document& document);

  explicit SVGMarkerElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* RefX();
  SVGAnimatedLength* RefY();
  SVGAnimatedLength* MarkerWidth();
  SVGAnimatedLength* MarkerHeight();
  SVGAnimatedEnumeration* MarkerUnits();
  SVGAnimatedEnumeration* OrientType();
  SVGAnimatedAngle* OrientAngle();
  AffineTransform ViewBoxToViewTransform(const gfx::SizeF& viewport_size);
  // Each sets the attribute, as a page would, with a record for mutation
  // observers.
  void SetOrientToAuto();
  void SetOrientToAngle(SVGAngle* angle);
};

class SVGMaskElement final : public SVGElement {
 public:
  static SVGMaskElement* Create(Document& document);

  explicit SVGMaskElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();
  SVGAnimatedEnumeration* MaskUnits();
  SVGAnimatedEnumeration* MaskContentUnits();

  // SVGElement:
  bool IsValid() override;
};

class SVGMetadataElement final : public SVGElement {
 public:
  static SVGMetadataElement* Create(Document& document);

  explicit SVGMetadataElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGPathElement final : public SVGGeometryElement {
 public:
  static SVGPathElement* Create(Document& document);

  explicit SVGPathElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // SVGGeometryElement:
  float GetTotalLength(bindings::ExceptionState& exception_state) override;
  SVGPoint* GetPointAtLength(
      float length,
      bindings::ExceptionState& exception_state) override;
  Path AsPath() override;

  // The data of its `d`, from the style, or without one the attribute.
  SvgPath PathData() const;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

class SVGPatternElement final : public SVGElement {
 public:
  static SVGPatternElement* Create(Document& document);

  explicit SVGPatternElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();
  SVGAnimatedEnumeration* PatternUnits();
  SVGAnimatedEnumeration* PatternContentUnits();
  SVGAnimatedTransformList* PatternTransform();

  // SVGElement:
  bool IsValid() override;
};

class SVGPolygonElement final : public SVGGeometryElement {
 public:
  static SVGPolygonElement* Create(Document& document);

  explicit SVGPolygonElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGPointList* PointsFromJavascript();
  SVGPointList* AnimatedPoints();

  // SVGGeometryElement:
  Path AsPath() override;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

class SVGPolylineElement final : public SVGGeometryElement {
 public:
  static SVGPolylineElement* Create(Document& document);

  explicit SVGPolylineElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGPointList* PointsFromJavascript();
  SVGPointList* AnimatedPoints();

  // SVGGeometryElement:
  Path AsPath() override;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

class SVGRadialGradientElement final : public SVGGradientElement {
 public:
  static SVGRadialGradientElement* Create(Document& document);

  explicit SVGRadialGradientElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* Cx();
  SVGAnimatedLength* Cy();
  SVGAnimatedLength* R();
  SVGAnimatedLength* Fx();
  SVGAnimatedLength* Fy();
  SVGAnimatedLength* Fr();
};

class SVGRectElement final : public SVGGeometryElement {
 public:
  static SVGRectElement* Create(Document& document);

  explicit SVGRectElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();
  SVGAnimatedLength* Rx();
  SVGAnimatedLength* Ry();

  // SVGGeometryElement:
  Path AsPath() override;

 protected:
  bool IsGeometryAttribute(std::u16string_view local_name) const override;
};

// What <svg> and <symbol> share: a viewport and a viewBox.
// Upstream: third_party/blink/renderer/core/svg/svg_viewport_container_element.h
class SVGViewportContainerElement : public SVGGraphicsElement {
 public:
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();

  // The viewBox, or an empty rect for none.
  gfx::RectF CurrentViewBoxRect();
  // Whether its viewBox is valid and has no area, for which it shows nothing.
  bool HasEmptyViewBox() const;
  AffineTransform ViewBoxToViewTransform(const gfx::SizeF& viewport_size);

  // SVGElement:
  bool SelfHasRelativeLengths() override;

 protected:
  SVGViewportContainerElement(Document& document,
                              const std::u16string& local_name);

  void SvgAttributeChanged(const QualifiedName& name) override;
};

class SVGSVGElement final : public SVGViewportContainerElement {
 public:
  static SVGSVGElement* Create(Document& document);

  explicit SVGSVGElement(Document& document);
  ~SVGSVGElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  float CurrentScale() const;
  void SetCurrentScale(float scale);
  SVGPoint* CurrentTranslateFromJavascript();
  NodeList* GetIntersectionList(SVGRect* rect, SVGElement* reference_element);
  NodeList* GetEnclosureList(SVGRect* rect, SVGElement* reference_element);
  bool CheckIntersection(SVGElement* element, SVGRect* rect);
  bool CheckEnclosure(SVGElement* element, SVGRect* rect);
  SVGAngle* CreateSVGAngle();
  SVGLength* CreateSVGLength();
  SVGNumber* CreateSVGNumber();
  SVGPoint* CreateSVGPoint();
  SVGMatrix* CreateSVGMatrix();
  SVGRect* CreateSVGRect();
  SVGTransform* CreateSVGTransform();
  SVGTransform* CreateSVGTransformFromMatrix(SVGMatrix* matrix);
  void DeselectAll();

  // Its natural size, of each axis whose attribute is no percentage.
  std::optional<float> IntrinsicWidth();
  std::optional<float> IntrinsicHeight();
  gfx::Vector2dF CurrentTranslateOffset() const;
  // currentScale or currentTranslate has changed.
  void UpdateUserTransform();
  // Whether its zoomAndPan, if it is the root of an SVG document, lets the
  // document's frame have another zoom.
  bool ZoomAndPanEnabled() const;

  // SVGElement:
  AffineTransform LocalCoordinateSpaceTransform(CTMScope scope) override;

 protected:
  void SvgAttributeChanged(const QualifiedName& name) override;

 private:
  float current_scale_ = 1;
  bool had_zoom_and_pan_ = false;
  // Null until a page reads it.
  cppgc::Member<SVGPoint> current_translate_;
};

// SVG's script element, which its ScriptLoader prepares as it does the HTML
// Standard's, as Blink's SVGScriptElement has it: its href, or else its
// xlink:href, is its source, it has async and integrity but no defer,
// charset, nomodule or crossorigin, and it never blocks rendering.
// Upstream: third_party/blink/renderer/core/svg/svg_script_element.cc
class SVGScriptElement final : public SVGElement, public ScriptElementBase {
 public:
  static SVGScriptElement* Create(Document& document);

  explicit SVGScriptElement(Document& document);
  ~SVGScriptElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // What the parser tells it before it inserts it, as HTMLScriptElement's.
  void SetCreatedByParser(Document& parser_document);
  void SetAlreadyStarted();
  void SetStartPosition(int line, int column);

  // ScriptElementBase's.
  Element& AsElement() override;
  const Element& AsElement() const override;
  ScriptLoader& Loader() const override;
  std::optional<std::u16string> SourceAttributeValue() const override;
  std::optional<std::u16string> TypeAttributeValue() const override;
  std::optional<std::u16string> LanguageAttributeValue() const override;
  std::optional<std::u16string> EventAttributeValue() const override;
  std::optional<std::u16string> ForAttributeValue() const override;
  std::optional<std::u16string> CharsetAttributeValue() const override;
  std::optional<std::u16string> IntegrityAttributeValue() const override;
  std::optional<std::u16string> CrossOriginAttributeValue() const override;
  std::optional<std::u16string> ReferrerPolicyAttributeValue() const override;
  std::optional<std::u16string> FetchPriorityAttributeValue() const override;
  bool AsyncAttributeValue() const override;
  bool DeferAttributeValue() const override;
  bool NomoduleAttributeValue() const override;
  bool IsPotentiallyRenderBlocking() const override;
  int StartLine() const override;
  int StartColumn() const override;
  void DispatchLoadEvent() override;
  void DispatchErrorEvent() override;
  bool ChildTextIsScriptText(const std::u16string& child_text) const override;
  void ReleaseScriptText() override;
  // Gives [[ScriptText]] `text`, unless the script has started and reads
  // it no more.
  void SetScriptText(const std::u16string& text);
  std::string_view InterfaceName() const override;
  // Blink's FinishParsingChildren(), as HTMLScriptElement's.
  void FinishParsingChildren();

  // Node's.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element's.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  cppgc::Member<ScriptLoader> loader_;
  int start_line_ = 0;
  int start_column_ = 0;
  // [[ScriptText]], Blink's script_text_internal_slot_, kept whether or not a
  // policy requires Trusted Types yet, until the script starts.
  std::u16string script_text_;
  bool children_changed_by_api_ = false;
};

class SVGSetElement final : public SVGAnimationElement {
 public:
  static SVGSetElement* Create(Document& document);

  explicit SVGSetElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGStopElement final : public SVGElement {
 public:
  static SVGStopElement* Create(Document& document);

  explicit SVGStopElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  SVGAnimatedNumber* Offset();
};

class SVGSwitchElement final : public SVGGraphicsElement {
 public:
  static SVGSwitchElement* Create(Document& document);

  explicit SVGSwitchElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGSymbolElement final : public SVGViewportContainerElement {
 public:
  static SVGSymbolElement* Create(Document& document);

  explicit SVGSymbolElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGTSpanElement final : public SVGTextPositioningElement {
 public:
  static SVGTSpanElement* Create(Document& document);

  explicit SVGTSpanElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGTextElement final : public SVGTextPositioningElement {
 public:
  static SVGTextElement* Create(Document& document);

  explicit SVGTextElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGTitleElement final : public SVGElement {
 public:
  static SVGTitleElement* Create(Document& document);

  explicit SVGTitleElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

class SVGViewElement final : public SVGElement {
 public:
  static SVGViewElement* Create(Document& document);

  explicit SVGViewElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_ELEMENTS_H_
