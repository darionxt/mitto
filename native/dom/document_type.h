// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2009 Apple Inc. All rights reserved.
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
// The DOM's DocumentType, a document's doctype.
//
// Upstream: third_party/blink/renderer/core/dom/document_type.h
// Upstream: third_party/blink/renderer/core/dom/document_type.cc

#ifndef MITTO_DOM_DOCUMENT_TYPE_H_
#define MITTO_DOM_DOCUMENT_TYPE_H_

#include <string>

#include "mitto/dom/node.h"

namespace mitto {

class DocumentType final : public Node {
 public:
  static DocumentType* Create(Document& document,
                              const std::u16string& name,
                              const std::u16string& public_id,
                              const std::u16string& system_id);

  DocumentType(Document& document,
               const std::u16string& name,
               const std::u16string& public_id,
               const std::u16string& system_id);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  const std::u16string& Name() const { return name_; }
  const std::u16string& PublicId() const { return public_id_; }
  const std::u16string& SystemId() const { return system_id_; }

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  const std::u16string name_;
  const std::u16string public_id_;
  const std::u16string system_id_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_TYPE_H_
