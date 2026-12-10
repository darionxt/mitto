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
//
// The DOM's Comment node.
//
// Upstream: third_party/blink/renderer/core/dom/comment.h
// Upstream: third_party/blink/renderer/core/dom/comment.cc

#ifndef MITTO_DOM_COMMENT_H_
#define MITTO_DOM_COMMENT_H_

#include <string>

#include "mitto/dom/character_data.h"

namespace mitto {

class Comment final : public CharacterData {
 public:
  // new Comment(data), in the current Window's document.
  static Comment* Create(const std::u16string& data);
  static Comment* Create(Document& document, const std::u16string& data);

  Comment(Document& document, const std::u16string& data);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_COMMENT_H_
