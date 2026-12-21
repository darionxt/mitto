// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. ALl rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
//           (C) 2007 Rob Buis (buis@kde.org)
// Copyright (C) 2006, 2007 Rob Buis
// Copyright (C) 2008 Apple, Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// The style element, whose sheet is StyleElement's. It fires load or error at
// the element once the sheet and its imports have all ended, and error for text
// that the policies refuse.
//
// Upstream: third_party/blink/renderer/core/html/html_style_element.h
// Upstream: third_party/blink/renderer/core/html/html_style_element.cc

#ifndef MITTO_DOM_HTML_STYLE_ELEMENT_H_
#define MITTO_DOM_HTML_STYLE_ELEMENT_H_

#include <string>

#include "mitto/dom/html_element.h"
#include "mitto/dom/style_element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLStyleElement final : public HTMLElement, public StyleElement {
 public:
  static HTMLStyleElement* Create(Document& document);

  explicit HTMLStyleElement(Document& document);
  ~HTMLStyleElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface that StyleElement has not.
  DOMTokenList* Blocking() {
    return EnsureTokenList(u"blocking",
                           DOMTokenList::SupportedTokens::kBlocking);
  }

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 private:
  // StyleElement:
  Element& StyleNode() override;
  // Load or error at the element from a task, which holds the load event back.
  void NotifyLoadedSheet(bool error) override;
  // A blocking=render element, or one that the parser made.
  bool IsPotentiallyRenderBlocking() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_STYLE_ELEMENT_H_
