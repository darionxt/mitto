// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2008, 2009 Apple Inc. All rights reserved.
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
// The DOM's CDATASection node: a Text node of a document that is not HTML,
// which createCDATASection() makes.
//
// Upstream: third_party/blink/renderer/core/dom/cdata_section.h
// Upstream: third_party/blink/renderer/core/dom/cdata_section.cc

#ifndef MITTO_DOM_CDATA_SECTION_H_
#define MITTO_DOM_CDATA_SECTION_H_

#include <string>

#include "mitto/dom/text.h"

namespace mitto {

class CDATASection final : public Text {
 public:
  static CDATASection* Create(Document& document, const std::u16string& data);

  CDATASection(Document& document, const std::u16string& data);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;

 protected:
  Text* CloneWithData(Document& document,
                      const std::u16string& data) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_CDATA_SECTION_H_
