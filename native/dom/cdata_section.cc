// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2008, 2009 Apple Inc. All rights reserved.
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

#include "mitto/dom/cdata_section.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_cdata_section.h"

namespace mitto {

// static
CDATASection* CDATASection::Create(Document& document,
                                   const std::u16string& data) {
  return bindings::MakeGarbageCollected<CDATASection>(document, data);
}

CDATASection::CDATASection(Document& document, const std::u16string& data)
    : Text(document, data) {}

const bindings::WrapperTypeInfo* CDATASection::GetWrapperTypeInfo() const {
  return &bindings::V8CDATASection::kWrapperTypeInfo;
}

uint16_t CDATASection::GetNodeType() const {
  return kCdataSectionNode;
}

std::u16string CDATASection::NodeName() const {
  return u"#cdata-section";
}

Text* CDATASection::CloneWithData(Document& document,
                                  const std::u16string& data) const {
  return Create(document, data);
}

}  // namespace mitto
