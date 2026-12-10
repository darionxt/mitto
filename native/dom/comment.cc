// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2009 Apple Inc. All rights reserved.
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

#include "mitto/dom/comment.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_comment.h"
#include "mitto/dom/document.h"
#include "mitto/dom/window.h"

namespace mitto {

// static
Comment* Comment::Create(const std::u16string& data) {
  return Create(Window::Current().GetDocument(), data);
}

// static
Comment* Comment::Create(Document& document, const std::u16string& data) {
  return bindings::MakeGarbageCollected<Comment>(document, data);
}

Comment::Comment(Document& document, const std::u16string& data)
    : CharacterData(document, data) {}

const bindings::WrapperTypeInfo* Comment::GetWrapperTypeInfo() const {
  return &bindings::V8Comment::kWrapperTypeInfo;
}

Node* Comment::CloneWithoutChildren(Document& document) const {
  return Create(document, Data());
}

uint16_t Comment::GetNodeType() const {
  return kCommentNode;
}

std::u16string Comment::NodeName() const {
  return u"#comment";
}

}  // namespace mitto
