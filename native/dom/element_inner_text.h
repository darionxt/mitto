// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// The text of an element as it is rendered, which innerText and outerText read,
// and what sets it.
//
// The getter walks the DOM, not the boxes, so the text of a pseudo-element or a
// marker is never in it. Of layout it asks which nodes have a box, whether that
// is a block, a table's row or a cell, and what a line's text has of each Text
// node, after its white space is collapsed and `text-transform` applied. It
// reads no position.
//
// Upstream: third_party/blink/renderer/core/editing/element_inner_text.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc

#ifndef MITTO_DOM_ELEMENT_INNER_TEXT_H_
#define MITTO_DOM_ELEMENT_INNER_TEXT_H_

#include <string>

namespace mitto {

namespace bindings {
class ExceptionState;
}

class Element;

// Element::GetInnerTextWithoutUpdate(), for boxes that are laid out as they are
// now (Document::UpdateStyleAndLayout()).
std::u16string InnerTextOf(Element& element);

// HTMLElement::setInnerText(): replaces the children of `element` with a Text
// node of `text`, and with a <br> for each line break in it.
void SetInnerTextOf(Element& element, const std::u16string& text);

// HTMLElement::setOuterText(): replaces `element` with the same, and joins it
// with the Text nodes around it. Throws if `element` has no parent.
void SetOuterTextOf(Element& element,
                    const std::u16string& text,
                    bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_INNER_TEXT_H_
