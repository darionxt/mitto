// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2009 Apple Inc. All rights reserved.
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
// The DOM's DocumentFragment: a node that holds children with no parent of
// its own, which inserting it gives to the parent, and a template element's
// contents.
//
// Upstream: third_party/blink/renderer/core/dom/document_fragment.h
// Upstream: third_party/blink/renderer/core/dom/document_fragment.cc

#ifndef MITTO_DOM_DOCUMENT_FRAGMENT_H_
#define MITTO_DOM_DOCUMENT_FRAGMENT_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/node.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class DocumentFragment : public Node {
 public:
  // new DocumentFragment(), in the current Window's document.
  static DocumentFragment* Create();
  static DocumentFragment* Create(Document& document);

  explicit DocumentFragment(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  Element* GetElementById(const std::u16string& id) const;

  // The template element whose contents this is, the host that the DOM
  // standard's host-including ancestors go through, as Blink's
  // TemplateContentDocumentFragment::Host().
  Element* Host() const { return host_.Get(); }
  void SetHost(Element* host) { host_ = host; }

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  cppgc::Member<Element> host_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_FRAGMENT_H_
