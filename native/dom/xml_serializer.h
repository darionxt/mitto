// Copyright (C) 2003, 2006 Apple Computer, Inc.
// Copyright (C) 2006 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2003, 2006 Apple Inc. All rights reserved.
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
// MA 02110-1301 USA
//
// DOM Parsing's XMLSerializer: the markup of a node as XML, whatever its
// document, as Blink writes it (markup_serializer.h).
//
// Upstream: third_party/blink/renderer/core/xml/xml_serializer.h
// Upstream: third_party/blink/renderer/core/xml/xml_serializer.cc

#ifndef MITTO_DOM_XML_SERIALIZER_H_
#define MITTO_DOM_XML_SERIALIZER_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class Node;

class XMLSerializer final : public bindings::ScriptWrappable {
 public:
  static XMLSerializer* Create();

  XMLSerializer();
  ~XMLSerializer() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string SerializeToString(Node* root) const;
};

}  // namespace mitto

#endif  // MITTO_DOM_XML_SERIALIZER_H_
