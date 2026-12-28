// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2009, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Nikolas Zimmermann
// <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) 2009 Cameron McCormack <cam@mcc.id.au>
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
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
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
// The DOM's SVGElement: an element of the SVG namespace, and the class of
// those whose name SVG does not know, as Blink's SVGUnknownElement is one. It
// keeps the animated values that a page asked for of its attributes.
//
// Upstream: third_party/blink/renderer/core/svg/svg_element.h
// Upstream: third_party/blink/renderer/core/svg/svg_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_unknown_element.h

#ifndef MITTO_DOM_SVG_ELEMENT_H_
#define MITTO_DOM_SVG_ELEMENT_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/svg_animated_values.h"
#include "mitto/dom/svg_geometry.h"
#include "mitto/dom/svg_length.h"
#include "mitto/dom/svg_lists.h"
#include "mitto/dom/svg_transforms.h"
#include "mitto/geometry/affine_transform.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class SVGElementRareData;
class SVGSVGElement;
class SVGUseElement;

class SVGElement : public Element {
 public:
  static SVGElement* Create(Document& document,
                            const std::u16string& local_name);

  SVGElement(Document& document, const std::u16string& local_name);
  ~SVGElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: a click.
  void AccessKeyAction() override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Element's: an element of SVG can't have the focus, but a graphics
  // element can (svg_elements.h).
  FocusableState SupportsFocus() const override;
  // Whether a listener of focus, blur, focusin or focusout is on it.
  bool HasFocusEventListeners() const;

  // For layout.

  // Whether requiredExtensions and systemLanguage let it have a box. They say
  // nothing about an element that does not take them.
  virtual bool IsValid();
  // Whether a length of its own goes by the viewport or a font.
  virtual bool SelfHasRelativeLengths();
  virtual bool IsSVGGraphicsElement() const;
  virtual bool IsSVGTextContentElement() const;
  // Whether it is a primitive of a <filter>, such as feOffset, and so a
  // SVGFilterPrimitiveStandardAttributes.
  virtual bool IsFilterEffect() const;

  // Blink's CTMScope: how far up a transform of coordinates goes, to the
  // nearest viewport element, to the screen, or to a given ancestor.
  enum class CTMScope { kNearestViewport, kScreen, kAncestor };
  // The transform of the coordinates in it to those of its parent, and for an
  // outermost svg in the scope of the screen to the viewport.
  virtual AffineTransform LocalCoordinateSpaceTransform(CTMScope scope);

  // The members of the interface, and of SVGURIReference and
  // SVGFilterPrimitiveStandardAttributes, which the interfaces that include
  // them reach here.
  SVGAnimatedString* ClassName();
  SVGAnimatedString* Href();
  SVGAnimatedString* Result();
  // SVGTests', which the interfaces that include it reach here.
  SVGStringList* RequiredExtensions();
  SVGStringList* SystemLanguage();
  // SVGFitToViewBox's, and preserveAspectRatio of image and feImage too.
  SVGAnimatedRect* ViewBox();
  SVGAnimatedPreserveAspectRatio* PreserveAspectRatio();
  // The nearest svg ancestor, but none for an outermost svg, and the nearest
  // svg, image or symbol ancestor, as Blink's ownerSVGElement() and
  // viewportElement() walk up.
  SVGSVGElement* OwnerSVGElement() const;
  SVGElement* ViewportElement() const;

  // Blink's SVG load event: once the element and the SVG elements it holds
  // have their resources, load fires at it if it is structurally external or
  // an svg and something listens, and SendSVGLoadEventToSelfAndAncestorChain-
  // IfPossible() goes on to its SVG ancestors until the document's load event
  // has finished, but never to an outermost svg, whose load is the
  // document's. Whether it had its resources.
  bool SendSVGLoadEventIfPossible();
  void SendSVGLoadEventToSelfAndAncestorChainIfPossible();
  // Whether the resources of the element and of its SVG children have come.
  virtual bool HaveLoadedRequiredResources();

  // Writes back the value that a page set of an animated value, which the
  // value keeps rather than reading again.
  // A null value removes the attribute.
  void SynchronizeAnimatedAttribute(const QualifiedName& name,
                                    const std::optional<std::u16string>& value);

  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  // Node's: the nonce hides as the element goes into a tree.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;

  // The copies of elements in the shadow trees of <use> elements, their
  // instances. The element that this one is such a copy of, or null; and the
  // <use> whose shadow tree it is in, or null.
  SVGElement* CorrespondingElement() const;
  void SetCorrespondingElement(SVGElement* corresponding_element);
  SVGUseElement* GeneratingUseElement() const;
  bool InUseShadowTree() const;
  // Whether a <use> of another document names this element, or the one that it
  // is a copy of, which :target then matches.
  void SetIsResourceTarget();
  bool IsResourceTarget() const;
  // Its own instances.
  HeapValueVector<cppgc::Member<SVGElement>> InstancesForElement() const;
  void AddInstance(SVGElement& instance);
  // Has each <use> with an instance of it build its shadow tree again, and
  // forgets them.
  void InvalidateInstances();

  // What ObserveSVGReferenceTarget() tells: another element may have the ID
  // that the element's URL names.
  virtual void ReferenceTargetChanged() {}
  // Marks what goes by this element for layout, such as a <textPath> by its
  // path.
  void MarkIncomingReferencesForLayout();

 protected:
  // Blink's SvgAttributeChanged(): `name` changed, by the DOM, or by a page
  // that set an animated value's baseVal, which writes it back.
  virtual void SvgAttributeChanged(const QualifiedName& name) {}
  // SVGTests::IsValid(), for the classes that take the two attributes.
  bool AreTestsValid();
  // Whether the element names a resource of its own, as an image with an
  // href does.
  virtual bool IsStructurallyExternal() const;

  // Element's: the copy's event handler content attributes set handlers, as
  // Blink's CloneAttributesFrom() runs them through AttributeChanged().
  void DidCloneAttributes() override;
  // Element's and EventTarget's: its instances get the same.
  void InlineStyleChanged(bool is_attribute_behind) override;
  void DidAddListener(const EventListenerEntry& entry) override;
  void DidRemoveListener(const EventListenerEntry& entry) override;

  // The same object for the attribute on every read, made the first time, as
  // Blink makes its own with the element.
  SVGAnimatedString* AnimatedString(std::u16string_view attribute);
  SVGAnimatedBoolean* AnimatedBoolean(std::u16string_view attribute);
  SVGAnimatedEnumeration* AnimatedEnumeration(std::u16string_view attribute,
                                              const SVGEnumerationMap& map,
                                              uint16_t initial_value);
  SVGAnimatedInteger* AnimatedInteger(std::u16string_view attribute,
                                      int32_t initial_value);
  // A half of feConvolveMatrix's order.
  SVGAnimatedInteger* AnimatedOrder(SVGPairHalf half);
  SVGAnimatedNumber* AnimatedNumber(
      std::u16string_view attribute,
      float initial_value,
      SVGAnimatedNumber::Syntax syntax = SVGAnimatedNumber::Syntax::kNumber);
  // A half of an attribute of one number or two, such as stdDeviation.
  SVGAnimatedNumber* AnimatedNumberHalf(std::u16string_view attribute,
                                        SVGPairHalf half,
                                        float initial_value);
  SVGAnimatedNumberList* AnimatedNumberList(std::u16string_view attribute);
  SVGAnimatedLengthList* AnimatedLengthList(std::u16string_view attribute,
                                            SVGLengthMode mode);
  SVGAnimatedLength* AnimatedLength(std::u16string_view attribute,
                                    SVGLengthMode mode,
                                    SVGAnimatedLength::Initial initial,
                                    bool text_length = false);
  // A marker's orient.
  SVGAnimatedAngle* AnimatedOrient();
  // A polyline's or polygon's points.
  SVGAnimatedPointList* AnimatedPointList();
  SVGAnimatedTransformList* AnimatedTransformList(
      std::u16string_view attribute);

  void AddReferenceTo(SVGElement& target_element);
  void RemoveAllOutgoingReferences();

 private:
  SVGElementRareData& EnsureSVGRareData();
  void RemoveAllIncomingReferences();
  // Gives the attribute, or its lack for a null value, to the instances too.
  void SynchronizeAttributeInShadowInstances(const QualifiedName& name,
                                             const std::u16string* value);
  SVGAnimatedPropertyBase* FindAnimated(std::u16string_view attribute,
                                        SVGPairHalf half) const;

  HeapVector<SVGAnimatedPropertyBase> animated_values_;
  cppgc::Member<SVGElementRareData> svg_rare_data_;
  // An animated value writes its attribute back, which it need not read.
  bool synchronizing_ = false;
};

// Whether `node` is an element of SVG, and one of the local name.
bool IsSVGElement(const Node* node);
bool IsSVGElementNamed(const Node* node, std::u16string_view local_name);

// Blink's IsOutermostSVGSVGElement(): an svg with no parent, or a parent that
// is a foreignObject or no SVG element, but none that a <use> shows.
bool IsOutermostSVGSVGElement(const SVGElement& element);

// Whether the bounds of `element`, an element of SVG that is laid out, may not
// be Chrome's: it is a text, or holds one, whose font does not tell where the
// ink of its glyphs is, which bounds are united with.
bool HasKnownGapOfSVGBounds(const Element& element);

}  // namespace mitto

#endif  // MITTO_DOM_SVG_ELEMENT_H_
