// Copyright (C) 2003, 2006 Apple Inc. All rights reserved.
// Copyright (C) 2006 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
// Copyright (C) 2003, 2006 Apple Computer, Inc.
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

#include "mitto/dom/xml_serializer.h"

#include "base/check.h"
#include "mitto/bindings/v8_xml_serializer.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/node.h"

namespace mitto {

// static
XMLSerializer* XMLSerializer::Create() {
  return bindings::MakeGarbageCollected<XMLSerializer>();
}

XMLSerializer::XMLSerializer() = default;

XMLSerializer::~XMLSerializer() = default;

const bindings::WrapperTypeInfo* XMLSerializer::GetWrapperTypeInfo() const {
  return &bindings::V8XMLSerializer::kWrapperTypeInfo;
}

std::u16string XMLSerializer::SerializeToString(Node* root) const {
  DCHECK(root);
  return SerializeNodeAsXml(*root);
}

}  // namespace mitto
