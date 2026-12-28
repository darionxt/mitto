// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2010, 2011 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011 Motorola Mobility, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2003, 2007, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.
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
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// The elements of the user agent's shadow trees that a pseudo-element names,
// such as the one in a <details> that ::details-content names.
//
// Blink's elements make these trees themselves, as inputs, textareas, meters
// and progress bars do here (input_type.h, html_elements.h). A Page makes none
// for <details> and <select> yet, so that an element in no tree stands for a
// part of one where its style is asked for.
//
// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.cc
// Upstream: third_party/blink/renderer/core/html/html_details_element.cc
// Upstream: third_party/blink/renderer/core/html/html_marquee_element.cc
// Upstream: third_party/blink/renderer/core/html/html_plugin_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/file_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_opt_group_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_option_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc

#ifndef MITTO_DOM_USER_AGENT_PART_H_
#define MITTO_DOM_USER_AGENT_PART_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class CssPropertyValueSet;
class Document;
class Element;
class Node;

// One part of the shadow tree of `host`.
struct UserAgentPart {
  STACK_ALLOCATED();

 public:
  Element& host;
  PseudoId id;
};

// Whether the shadow tree of `host` has that part. <geolocation> and its kin
// have a ::permission-icon, which no element stands for yet.
bool HasUserAgentPart(const Element& host, PseudoId id);

// Element::ShadowPseudoId(): what a rule's selector finds the part by.
std::u16string_view ShadowPseudoIdOf(PseudoId id);

// The style attribute of the part, or null for none.
scoped_refptr<const CssPropertyValueSet> InlineStyleOf(
    const UserAgentPart& part);

// An element that is as the part is in any host.
Element* CreateUserAgentPart(Document& document, PseudoId id);

// Whether `host` has a shadow tree of the user agent's without a slot for
// `child`, so that no flat tree has the child.
bool IsHiddenByUserAgent(const Element& host, const Node& child);

// The part of `host` that has the slot for `child`, or kPseudoIdNone where the
// slot is in no part, or where there is none.
PseudoId UserAgentPartAround(const Element& host, const Element& child);
// Whether there may be one around a child of `host`.
bool HasUserAgentPartAroundChildren(const Element& host);
// Whether the slot for `child` is an element of its own in that part or in the
// tree, whose style no rule but that of every slot gives. Those that are none
// are ::details-content, which is a slot itself, and the slots that Chrome
// hides or shows by the look of the control: that for the button of a <select>
// and that for what is in an <option>.
bool IsInPlainUserAgentSlot(const Element& host, const Element& child);

}  // namespace mitto

#endif  // MITTO_DOM_USER_AGENT_PART_H_
