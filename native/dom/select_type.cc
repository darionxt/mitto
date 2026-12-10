// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc

#include "mitto/dom/select_type.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_option_element.h"

namespace mitto {

class MenuListSelectType final : public SelectType {
 public:
  explicit MenuListSelectType(HTMLSelectElement& select) : SelectType(select) {}

  void DidSelectOption(HTMLOptionElement* element,
                       HTMLSelectElement::SelectOptionFlags flags) override {
    // Need to update last_on_change_option_ before UpdateFromElement().
    select_->last_on_change_option_ = element;
  }
};

class ListBoxSelectType final : public SelectType {
 public:
  explicit ListBoxSelectType(HTMLSelectElement& select) : SelectType(select) {}

  // Blink's sets the active selection's anchor and end, which only the
  // user's keys and mouse read, and scrolls to the selection.
  void DidSelectOption(HTMLOptionElement* element,
                       HTMLSelectElement::SelectOptionFlags flags) override {}
};

// static
SelectType* SelectType::Create(HTMLSelectElement& select) {
  if (select.UsesMenuList()) {
    return bindings::MakeGarbageCollected<MenuListSelectType>(select);
  }
  return bindings::MakeGarbageCollected<ListBoxSelectType>(select);
}

SelectType::SelectType(HTMLSelectElement& select) : select_(&select) {}

SelectType::~SelectType() = default;

void SelectType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(select_);
}

}  // namespace mitto
