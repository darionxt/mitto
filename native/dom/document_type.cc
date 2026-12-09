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

#include "mitto/dom/document_type.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_document_type.h"

namespace mitto {

// static
DocumentType* DocumentType::Create(Document& document,
                                   const std::u16string& name,
                                   const std::u16string& public_id,
                                   const std::u16string& system_id) {
  return bindings::MakeGarbageCollected<DocumentType>(document, name, public_id,
                                                      system_id);
}

DocumentType::DocumentType(Document& document,
                           const std::u16string& name,
                           const std::u16string& public_id,
                           const std::u16string& system_id)
    : Node(&document),
      name_(name),
      public_id_(public_id),
      system_id_(system_id) {}

const bindings::WrapperTypeInfo* DocumentType::GetWrapperTypeInfo() const {
  return &bindings::V8DocumentType::kWrapperTypeInfo;
}

Node* DocumentType::CloneWithoutChildren(Document& document) const {
  return Create(document, name_, public_id_, system_id_);
}

uint16_t DocumentType::GetNodeType() const {
  return kDocumentTypeNode;
}

std::u16string DocumentType::NodeName() const {
  return name_;
}

}  // namespace mitto
