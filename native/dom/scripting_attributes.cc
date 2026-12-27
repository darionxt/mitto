// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2003, 2008, 2009, 2010 Apple Inc. All rights reserved.
//           (C) 2000 Simon Hausmann (hausmann@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2009 Rob Buis (rwlbuis@gmail.com)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2003, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 1997 Martin Jones (mjones@kde.org)
//           (C) 1997 Torben Weis (weis@kde.org)
//           (C) 1998 Waldo Bastian (bastian@kde.org)
//           (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2010 Apple Inc. All rights reserved.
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
// Copyright (C) 2007, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All rights
// reserved.
// Copyright (C) 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/scripting_attributes.h"

#include <algorithm>
#include <initializer_list>
#include <string>
#include <string_view>

#include "base/strings/string_util.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/html_names.h"
#include "url/url_constants.h"
#include "url/url_util.h"

namespace mitto {
namespace {

bool IsOneOf(const Element& element,
             std::initializer_list<std::u16string_view> names) {
  return std::ranges::any_of(names, [&](std::u16string_view name) {
    return IsHTMLElementNamed(element, name);
  });
}

// Element::IsURLAttribute() of each class, for the attribute `name`, which has
// no namespace if `is_plain`.
bool IsUrlAttribute(const Element& element,
                    std::u16string_view name,
                    bool is_plain) {
  if (name == u"href" && element.LocalName() == u"a" &&
      element.NamespaceURI() == html_names::kSvgNamespace) {
    return true;
  }
  if (!is_plain) {
    return false;
  }
  if (name == u"href") {
    return IsOneOf(element, {u"a", u"area", u"base", u"link"}) ||
           (element.LocalName() == u"a" &&
            element.NamespaceURI() == html_names::kMathMlNamespace);
  }
  if (name == u"src") {
    return IsOneOf(element, {u"audio", u"frame", u"iframe", u"img", u"input",
                             u"source", u"track", u"video"});
  }
  if (name == u"longdesc") {
    return IsOneOf(element, {u"frame", u"iframe", u"img"});
  }
  if (name == u"cite") {
    return IsOneOf(element, {u"blockquote", u"del", u"ins", u"q"});
  }
  if (name == u"background") {
    return IsOneOf(element, {u"body", u"table", u"td", u"th"});
  }
  if (name == u"formaction") {
    return IsOneOf(element, {u"button", u"input"});
  }
  return (name == u"action" && IsHTMLElementNamed(element, u"form")) ||
         (name == u"poster" && IsHTMLElementNamed(element, u"video")) ||
         ((name == u"lowsrc" || name == u"usemap") &&
          IsHTMLElementNamed(element, u"img"));
}

}  // namespace

bool IsScriptingAttribute(const Element& element,
                          const Element::Attribute& attribute) {
  // As the parser reads the name that setAttributeNS() gave.
  const std::u16string name = base::ToLowerASCII(attribute.name.local_name);
  const bool is_plain = !attribute.name.namespace_uri;
  if (is_plain &&
      (name.starts_with(u"on") ||
       (name == u"srcdoc" && IsOneOf(element, {u"frame", u"iframe"})))) {
    return true;
  }
  return IsUrlAttribute(element, name, is_plain) &&
         url::FindAndCompareScheme(std::u16string_view(attribute.value),
                                   url::kJavaScriptScheme, nullptr);
}

}  // namespace mitto
