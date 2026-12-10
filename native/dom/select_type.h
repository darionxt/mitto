// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// What a select does as a menu list or as a list box when an option is
// selected, as Blink's SelectType, MenuListSelectType and ListBoxSelectType
// have it: a menu list keeps the option as the one of its last change, which
// the select's selection algorithm reads. The rest of Blink's SelectType is
// the select's popup, its rendering and the user's input, which a Page does
// not have: a list box's active selection, which only keys and the mouse
// read, is not kept either.
//
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc

#ifndef MITTO_DOM_SELECT_TYPE_H_
#define MITTO_DOM_SELECT_TYPE_H_

#include "mitto/dom/html_select_element.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLOptionElement;

class SelectType : public cppgc::GarbageCollected<SelectType> {
 public:
  // One of the kind that `select` uses now.
  static SelectType* Create(HTMLSelectElement& select);

  virtual ~SelectType();

  virtual void Trace(cppgc::Visitor* visitor) const;

  // SelectOption() selected `element`, or none, with `flags`.
  virtual void DidSelectOption(HTMLOptionElement* element,
                               HTMLSelectElement::SelectOptionFlags flags) = 0;

 protected:
  explicit SelectType(HTMLSelectElement& select);

  cppgc::Member<HTMLSelectElement> select_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECT_TYPE_H_
