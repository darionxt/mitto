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
//
// What few elements of SVG have: the elements that name one another by their
// URLs, and those that stand for others in the shadow tree of a <use>.
//
// Upstream: third_party/blink/renderer/core/svg/svg_element_rare_data.h

#ifndef MITTO_DOM_SVG_ELEMENT_RARE_DATA_H_
#define MITTO_DOM_SVG_ELEMENT_RARE_DATA_H_

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class SVGElement;

class SVGElementRareData final
    : public cppgc::GarbageCollected<SVGElementRareData> {
 public:
  SVGElementRareData();
  SVGElementRareData(const SVGElementRareData&) = delete;
  SVGElementRareData& operator=(const SVGElementRareData&) = delete;
  ~SVGElementRareData();

  void Trace(cppgc::Visitor* visitor) const;

  // The elements that this one goes by, such as the <path> of a <textPath>, and
  // those that go by this one.
  WeakHeapVector<SVGElement> outgoing_references;
  WeakHeapVector<SVGElement> incoming_references;
  // Its copies in the shadow trees of <use> elements, each once.
  WeakHeapVector<SVGElement> element_instances;
  // The element that this one is such a copy of, or null.
  cppgc::Member<SVGElement> corresponding_element;
  // Whether a <use> of another document names it, or did.
  bool is_resource_target = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_ELEMENT_RARE_DATA_H_
