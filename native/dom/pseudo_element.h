// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004-2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
// A pseudo-element that has a box, such as ::before: an element that stands in
// the tree of boxes beside the children of the element it is of, its
// originating element, and in no tree of the DOM. No script can see it.
// BoxTree makes it when the style of its originating element asks for one, and
// takes it away again.
//
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.h
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element_data.h
// Upstream: third_party/blink/renderer/core/dom/node.h
// Upstream: third_party/blink/renderer/core/layout/generated_children.h
// Upstream: third_party/blink/renderer/core/style/content_data.cc

#ifndef MITTO_DOM_PSEUDO_ELEMENT_H_
#define MITTO_DOM_PSEUDO_ELEMENT_H_

#include <array>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutObject;

// PseudoElementTagName(): the name of a pseudo-element with a box or with a
// CSSPseudoElement, such as "::before", without what is in its parentheses.
std::u16string_view PseudoElementTagName(PseudoId pseudo_id);

class PseudoElement : public Element {
 public:
  PseudoElement(Element& originating_element, PseudoId pseudo_id);

  PseudoId GetPseudoId() const override;

  // Whether it stays, if anything animates it, though its last style gave it no
  // box: that is so where an animation hides it, but not where it would have no
  // box without one either, or has no `content`.
  bool StaysWithoutBox() const { return stays_without_box_; }
  void SetStaysWithoutBox(bool stays) { stays_without_box_ = stays; }

  // The style of its box, for `style`, the one that it has itself. One in
  // `display: contents` has a box all the same, which no script sees, so that
  // the boxes of its content can be found.
  scoped_refptr<const ComputedStyle> LayoutStyle(
      const ComputedStyle& style) const;

  // Makes the boxes of what its `content` gives, in its own box. A backdrop and
  // a first letter show none, and a marker may have a text instead, which
  // BoxTree gives it.
  void AttachContent();
  // Whether its box shows a counter(), or has one in the alternative text of
  // its `content`. Then those of the document are counted again once the box is
  // there.
  bool HasCounters() const;

 private:
  const PseudoId pseudo_id_;
  bool stays_without_box_ = false;
};

// Node::kElementChildPseudoOrder: where the boxes of an element's
// pseudo-elements are, with kPseudoIdNone for the element's children. The box
// of a backdrop is in the top layer.
inline constexpr std::array kElementChildPseudoOrder = {
    kPseudoIdMarker, kPseudoIdCheckMark,  kPseudoIdBefore,   kPseudoIdNone,
    kPseudoIdAfter,  kPseudoIdPickerIcon, kPseudoIdBackdrop,
};

// The pseudo-elements of one element.
class PseudoElementData final
    : public cppgc::GarbageCollected<PseudoElementData> {
 public:
  PseudoElementData();
  PseudoElementData(const PseudoElementData&) = delete;
  PseudoElementData& operator=(const PseudoElementData&) = delete;
  ~PseudoElementData();

  void Trace(cppgc::Visitor* visitor) const;

  PseudoElement* Get(PseudoId pseudo_id) const;
  void Set(PseudoId pseudo_id, PseudoElement* pseudo_element);

 private:
  // By kElementChildPseudoOrder.
  std::array<cppgc::Member<PseudoElement>, kElementChildPseudoOrder.size()>
      elements_;
  // ::first-letter, which is no child: its box goes where its text is.
  cppgc::Member<PseudoElement> first_letter_;
};

// Whether pseudo-elements can have their boxes in this one, which those of
// controls do not take.
bool CanHaveGeneratedChildren(const LayoutObject& layout_object);

}  // namespace mitto

#endif  // MITTO_DOM_PSEUDO_ELEMENT_H_
