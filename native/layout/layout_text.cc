// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2004-2009, 2013 Apple Inc. All rights reserved.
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

#include "mitto/layout/layout_text.h"

#include <utility>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

LayoutText::LayoutText(Node* node, std::u16string text)
    : LayoutObject(node), text_(std::move(text)) {
  AddType(kText);
}

// static
LayoutText* LayoutText::CreateAnonymous(
    Document& document,
    scoped_refptr<const ComputedStyle> style,
    std::u16string text) {
  auto* const object =
      bindings::MakeGarbageCollected<LayoutText>(nullptr, std::move(text));
  object->SetDocumentForAnonymous(document);
  object->SetStyle(std::move(style));
  return object;
}

const char* LayoutText::GetName() const {
  return "LayoutText";
}

void LayoutText::SetText(std::u16string text) {
  if (text_ == text) {
    return;
  }
  text_ = std::move(text);
  if (Parent()) {
    SetNeedsLayoutAndIntrinsicWidthsRecalc();
  }
  SetNeedsCollectInlines();
}

void LayoutText::StyleDidChange(const ComputedStyle* old_style,
                                const ComputedStyle& new_style) {
  LayoutObject::StyleDidChange(old_style, new_style);
  SetNeedsCollectInlines();
  SetIsHorizontalWritingMode(new_style.IsHorizontalWritingMode());
}

LayoutBR::LayoutBR(Node* node) : LayoutText(node, u"\n") {
  AddType(kBR);
}

const char* LayoutBR::GetName() const {
  return "LayoutBR";
}

LayoutWordBreak::LayoutWordBreak(Node* node)
    : LayoutText(node, std::u16string()) {
  AddType(kWordBreak);
}

const char* LayoutWordBreak::GetName() const {
  return "LayoutWordBreak";
}

}  // namespace mitto
