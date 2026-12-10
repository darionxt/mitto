// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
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
// The DOM's Attr: an attribute as a node, which reads and writes the
// attribute of its element while it has one, and holds its own value once it
// has none.
//
// Upstream: third_party/blink/renderer/core/dom/attr.h
// Upstream: third_party/blink/renderer/core/dom/attr.cc

#ifndef MITTO_DOM_ATTR_H_
#define MITTO_DOM_ATTR_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ShadowRoot;

class Attr final : public Node {
 public:
  // The node of `element`'s attribute of `name`.
  static Attr* Create(Element& element, const QualifiedName& name);
  // One with no element, as createAttribute() makes it.
  static Attr* Create(Document& document,
                      const QualifiedName& name,
                      const std::u16string& value);

  Attr(Element& element, const QualifiedName& name);
  Attr(Document& document,
       const QualifiedName& name,
       const std::u16string& value);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::optional<std::u16string>& NamespaceURI() const {
    return name_.namespace_uri;
  }
  const std::optional<std::u16string>& Prefix() const { return name_.prefix; }
  const std::u16string& LocalName() const { return name_.local_name; }
  std::u16string Name() const { return name_.ToString(); }
  std::u16string Value() const;
  void SetValue(const std::u16string& value,
                bindings::ExceptionState& exception_state);
  Element* OwnerElement() const { return element_.Get(); }
  bool Specified() const { return true; }

  // Node's.
  uint16_t GetNodeType() const override;
  std::u16string NodeName() const override;
  std::optional<std::u16string> NodeValue() const override;
  void SetNodeValue(const std::optional<std::u16string>& value,
                    bindings::ExceptionState& exception_state) override;
  std::optional<std::u16string> TextContentForBinding() const override;
  void SetTextContentForBinding(
      const std::optional<bindings::TrustedString>& value,
      bindings::ExceptionState& exception_state) override;

  // What the element uses. The name that the element's attribute is found
  // by, Blink's GetQualifiedName().
  const QualifiedName& GetQualifiedName() const { return name_; }
  // Ties the node to `element`, as setAttributeNode() does.
  void AttachToElement(Element& element);
  // Leaves its element, keeping `value`, as removing the attribute does.
  void DetachFromElementWithValue(const std::u16string& value);

  // The shadow root of its tree scope while it has no element, null for its
  // document's. Blink's Attr keeps the tree scope that its element gave it,
  // so this is the shadow root that its element was in when it left, until
  // it joins another element or MoveToDocumentScope(), and its document is
  // that root's, which moves with it (ShadowRoot::AddDetachedAttr()).
  ShadowRoot* DetachedScope() const { return detached_scope_.Get(); }
  // Puts it in its document's tree scope, as adoptNode() does.
  void MoveToDocumentScope();
  // Takes `document`, to which its DetachedScope() moved.
  void FollowScopeToDocument(Document& document) {
    SetDocumentWithoutAdopting(document);
  }

 protected:
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  cppgc::Member<Element> element_;
  const QualifiedName name_;
  // The value while it has no element.
  std::u16string standalone_value_;
  cppgc::Member<ShadowRoot> detached_scope_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ATTR_H_
