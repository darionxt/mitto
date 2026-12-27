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

#include "mitto/dom/user_agent_part.h"

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/containers/fixed_flat_set.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/node.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

CssPropertyValue Declaration(CssPropertyId property, CssValueId value) {
  return CssPropertyValue(CssPropertyName(property),
                          base::MakeRefCounted<CssIdentifierValue>(value));
}

// Whether `child` is the summary that its <details> shows.
bool IsSummaryOfDetails(const Element& child) {
  if (!child.HasHTMLTagName(u"summary")) {
    return false;
  }
  for (const Element* before = child.PreviousElementSibling(); before;
       before = before->PreviousElementSibling()) {
    if (before->HasHTMLTagName(u"summary")) {
      return false;
    }
  }
  return true;
}

}  // namespace

bool HasUserAgentPart(const Element& host, PseudoId id) {
  return id == kPseudoIdDetailsContent && host.HasHTMLTagName(u"details");
}

std::u16string_view ShadowPseudoIdOf(PseudoId id) {
  CHECK_EQ(id, kPseudoIdDetailsContent);
  return u"details-content";
}

scoped_refptr<const CssPropertyValueSet> InlineStyleOf(
    const UserAgentPart& part) {
  std::vector<CssPropertyValue> declarations;
  if (part.id == kPseudoIdDetailsContent) {
    if (!part.host.FindAttribute(u"open")) {
      declarations.push_back(
          Declaration(CssPropertyId::kContentVisibility, CssValueId::kHidden));
    }
    declarations.push_back(
        Declaration(CssPropertyId::kDisplay, CssValueId::kBlock));
  }
  if (declarations.empty()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssPropertyValueSet>(
      std::move(declarations), CssParserMode::kHtmlStandardMode);
}

Element* CreateUserAgentPart(Document& document, PseudoId id) {
  CHECK_EQ(id, kPseudoIdDetailsContent);
  return document.CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                u"slot");
}

bool IsHiddenByUserAgent(const Element& host, const Node& child) {
  if (!host.IsHTMLElement()) {
    return host.NamespaceURI() == html_names::kSvgNamespace &&
           host.LocalName() == u"use";
  }
  // An input of a type that needs no such tree, as a checkbox, gets one at its
  // first child all the same (HTMLInputElement::ChildrenChanged()).
  static constexpr auto kHostsWithoutSlot =
      base::MakeFixedFlatSet<std::u16string_view>(
          {u"audio", u"geolocation", u"input", u"meter", u"progress",
           u"textarea", u"usermedia", u"video"});
  const std::u16string_view name = host.LocalName();
  if (kHostsWithoutSlot.contains(name)) {
    return true;
  }
  if (name == u"select" &&
      !static_cast<const HTMLSelectElement&>(host).UsesMenuList()) {
    // CanAssignToCustomizableSelectSlot().
    if (!child.IsElementNode()) {
      return true;
    }
    const auto& element = static_cast<const Element&>(child);
    return !(element.HasHTMLTagName(u"option") ||
             element.HasHTMLTagName(u"optgroup") ||
             element.HasHTMLTagName(u"hr") || element.HasHTMLTagName(u"span") ||
             element.HasHTMLTagName(u"div"));
  }
  return false;
}

PseudoId UserAgentPartAround(const Element& host, const Element& child) {
  if (HasUserAgentPart(host, kPseudoIdDetailsContent)) {
    return IsSummaryOfDetails(child) ? kPseudoIdNone : kPseudoIdDetailsContent;
  }
  return kPseudoIdNone;
}

bool HasUserAgentPartAroundChildren(const Element& host) {
  return HasUserAgentPart(host, kPseudoIdDetailsContent);
}

bool IsInPlainUserAgentSlot(const Element& host, const Element& child) {
  if (HasUserAgentPart(host, kPseudoIdDetailsContent)) {
    return IsSummaryOfDetails(child);
  }
  return host.HasHTMLTagName(u"embed") || host.HasHTMLTagName(u"marquee") ||
         host.HasHTMLTagName(u"object");
}

}  // namespace mitto
