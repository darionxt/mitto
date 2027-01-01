// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003-2008, 2011, 2012, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2014 Samsung Electronics. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Stefan Schimanski (1Stein@gmx.de)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/html_collection.cc
// Upstream: third_party/blink/renderer/core/html/html_object_element.cc
// Upstream: third_party/blink/renderer/platform/network/mime/mime_type_registry.cc

#include "mitto/dom/html_collection.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/v8_html_collection.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

bool IsHTMLSpace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

// MIMETypeRegistry::IsJavaAppletMIMEType(): one of these, compared without
// case, which the versions of a JVM may follow.
bool IsJavaAppletMIMEType(std::u16string_view mime_type) {
  return base::StartsWith(mime_type, u"application/x-java-applet",
                          base::CompareCase::INSENSITIVE_ASCII) ||
         base::StartsWith(mime_type, u"application/x-java-bean",
                          base::CompareCase::INSENSITIVE_ASCII) ||
         base::StartsWith(mime_type, u"application/x-java-vm",
                          base::CompareCase::INSENSITIVE_ASCII);
}

// HTMLObjectElement::ContainsJavaApplet(): whether an object's type is a Java
// applet's, or the value of a param child that a name of "type" names, or
// whether an object child contains one, which `containing` holds once its
// object children have been decided.
bool ContainsJavaApplet(const Element& object,
                        const absl::flat_hash_set<const Element*>& containing) {
  if (const std::u16string* type = object.FindAttribute(u"type");
      type && IsJavaAppletMIMEType(*type)) {
    return true;
  }
  for (Node* node = object.FirstChild(); node; node = node->NextSibling()) {
    if (!node->IsElementNode()) {
      continue;
    }
    const Element& child = *static_cast<Element*>(node);
    if (child.HasHTMLTagName(u"param")) {
      const std::u16string* name = child.FindAttribute(u"name");
      const std::u16string* value = child.FindAttribute(u"value");
      if (name && base::EqualsCaseInsensitiveASCII(*name, u"type") && value &&
          IsJavaAppletMIMEType(*value)) {
        return true;
      }
    }
    if (child.HasHTMLTagName(u"object") && containing.contains(&child)) {
      return true;
    }
  }
  return false;
}

// The objects under `root` that contain a Java applet, in tree order, as
// Blink's ElementMatches() takes them for document.applets. An object's
// object children come after it in tree order, so going back over the objects
// from the last decides each after them. That reads each child once and
// recurses nowhere, where Blink's ContainsJavaApplet() asks each object's
// object children again, so that the work grows with the square of their
// depth, as does the stack.
// kFormControls: a form's listed elements that its elements collection lists,
// all but its image buttons, as Blink's HTMLFormControlsCollection reads
// them, or the listed elements under a fieldset, as Blink's ElementMatches()
// of kFormControls takes them.
void AppendFormControls(Node& root, HeapVector<Element>& elements) {
  if (root.IsElementNode() &&
      static_cast<Element&>(root).HasHTMLTagName(u"form")) {
    for (ListedElement* const listed :
         static_cast<HTMLFormElement&>(root).ListedElements().ToVector()) {
      if (listed->IsEnumeratable()) {
        elements.push_back(&listed->ToHTMLElement());
      }
    }
    return;
  }
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node->IsElementNode() &&
        ListedElement::From(static_cast<Element&>(*node))) {
      elements.push_back(static_cast<Element*>(node));
    }
  }
}

void AppendJavaAppletObjects(Node& root, HeapVector<Element>& elements) {
  CPPGC_PLUGIN_IGNORE("The caller holds |root|, and that its tree.")
  std::vector<Element*> objects;
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node->IsElementNode() &&
        static_cast<Element*>(node)->HasHTMLTagName(u"object")) {
      objects.push_back(static_cast<Element*>(node));
    }
  }
  absl::flat_hash_set<const Element*> containing;
  for (auto object = objects.rbegin(); object != objects.rend(); ++object) {
    if (ContainsJavaApplet(**object, containing)) {
      containing.insert(*object);
    }
  }
  for (Element* object : objects) {
    if (containing.contains(object)) {
      elements.push_back(object);
    }
  }
}

// The classes of a class attribute or of getElementsByClassName()'s
// argument, each once, as Blink's SpaceSplitString keeps them.
std::vector<std::u16string> SplitClasses(std::u16string_view text,
                                         bool fold_case) {
  std::vector<std::u16string> classes;
  size_t start = 0;
  while (start < text.size()) {
    while (start < text.size() && IsHTMLSpace(text[start])) {
      ++start;
    }
    size_t end = start;
    while (end < text.size() && !IsHTMLSpace(text[end])) {
      ++end;
    }
    if (end > start) {
      std::u16string name(text.substr(start, end - start));
      if (fold_case) {
        name = base::ToLowerASCII(name);
      }
      if (std::find(classes.begin(), classes.end(), name) == classes.end()) {
        classes.push_back(std::move(name));
      }
    }
    start = end;
  }
  return classes;
}

void AppendRows(Node& section, HeapVector<Element>& rows) {
  for (Node* child = section.FirstChild(); child;
       child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"tr")) {
      rows.push_back(static_cast<Element*>(child));
    }
  }
}

// Appends the rows of a table in the order of Blink's HTMLTableRowsCollection:
// those of each thead child, then the tr children and the rows of each tbody
// child, then the rows of each tfoot child.
void AppendTableRows(Node& table, HeapVector<Element>& rows) {
  for (Node* child = table.FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"thead")) {
      AppendRows(*child, rows);
    }
  }
  for (Node* child = table.FirstChild(); child; child = child->NextSibling()) {
    if (!child->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(child);
    if (element->HasHTMLTagName(u"tr")) {
      rows.push_back(element);
    } else if (element->HasHTMLTagName(u"tbody")) {
      AppendRows(*child, rows);
    }
  }
  for (Node* child = table.FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"tfoot")) {
      AppendRows(*child, rows);
    }
  }
}

}  // namespace

bool IsAllNamedElement(const Element& element) {
  for (const std::u16string_view name :
       {u"a", u"button", u"embed", u"form", u"frame", u"frameset", u"iframe",
        u"img", u"input", u"map", u"meta", u"object", u"select", u"textarea"}) {
    if (element.HasHTMLTagName(name)) {
      return true;
    }
  }
  return false;
}

// static
HTMLCollection* HTMLCollection::Create(Node* root, Type type) {
  return bindings::MakeGarbageCollected<HTMLCollection>(root, type);
}

// static
HTMLCollection* HTMLCollection::CreateTagCollection(
    Node* root,
    const std::u16string& name) {
  // Blink makes an HTMLTagCollection in an HTML document.
  HTMLCollection* const collection = Create(
      root, root->GetDocument().IsHTMLDocument() ? Type::kHTMLTagCollection
                                                 : Type::kTagCollection);
  collection->name_ = name;
  return collection;
}

// static
HTMLCollection* HTMLCollection::CreateTagCollectionNS(
    Node* root,
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& local_name) {
  HTMLCollection* const collection = Create(root, Type::kTagCollectionNS);
  collection->name_ = local_name;
  collection->namespace_uri_ = namespace_uri;
  return collection;
}

// static
HTMLCollection* HTMLCollection::CreateClassCollection(
    Node* root,
    const std::u16string& class_names) {
  HTMLCollection* const collection = Create(root, Type::kClassCollection);
  collection->name_ = class_names;
  collection->class_names_ =
      SplitClasses(class_names, root->GetDocument().InQuirksMode());
  return collection;
}

// static
HTMLCollection* HTMLCollection::CreateNamedItems(Node* root,
                                                 Type type,
                                                 const std::u16string& name) {
  CHECK(type == Type::kDocumentAllNamedItems ||
        type == Type::kWindowNamedItems || type == Type::kDocumentNamedItems);
  HTMLCollection* const collection = Create(root, type);
  collection->name_ = name;
  return collection;
}

// static
bindings::ScriptWrappable* HTMLCollection::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<HTMLCollection>(
      info, bindings::V8HTMLCollection::kWrapperTypeInfo, nullptr,
      Type::kEmpty);
}

HTMLCollection::HTMLCollection(Node* root, Type type)
    : root_(root), type_(type) {}

HTMLCollection::~HTMLCollection() = default;

const bindings::WrapperTypeInfo* HTMLCollection::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLCollection::kWrapperTypeInfo;
}

void HTMLCollection::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(root_);
  visitor->Trace(elements_);
}

// Blink's ElementMatches() of each kind of collection.
bool HTMLCollection::Matches(const Element& element) const {
  switch (type_) {
    case Type::kEmpty:
      return false;
    case Type::kDocApplets:
      // Elements() finds them itself, each object after its object children.
      NOTREACHED();
    case Type::kFormControls:
      // Elements() finds them itself, from the form's listed elements.
      NOTREACHED();
    case Type::kDocImages:
      return element.HasHTMLTagName(u"img");
    case Type::kDocEmbeds:
      return element.HasHTMLTagName(u"embed");
    case Type::kDocLinks:
      return (element.HasHTMLTagName(u"a") ||
              element.HasHTMLTagName(u"area")) &&
             element.FindAttribute(u"href");
    case Type::kDocForms:
      return element.HasHTMLTagName(u"form");
    case Type::kDocScripts:
      return element.HasHTMLTagName(u"script");
    case Type::kDocAnchors:
      return element.HasHTMLTagName(u"a") && element.FindAttribute(u"name");
    case Type::kChildren:
    case Type::kTableRows:
      return true;
    case Type::kTBodies:
      return element.HasHTMLTagName(u"tbody");
    case Type::kSectionRows:
      return element.HasHTMLTagName(u"tr");
    case Type::kRowCells:
      return element.HasHTMLTagName(u"td") || element.HasHTMLTagName(u"th");
    case Type::kSelectOptions:
      // Elements() finds them itself, from the select's option list.
      NOTREACHED();
    case Type::kDataListOptions:
      return element.HasHTMLTagName(u"option");
    case Type::kSelectedOptions:
      return element.HasHTMLTagName(u"option") &&
             static_cast<const HTMLOptionElement&>(element).Selected() &&
             static_cast<const HTMLOptionElement&>(element)
                     .OwnerSelectElement() == root_.Get();
    case Type::kTagCollection:
      return name_ == u"*" || name_ == element.TagQName().ToString();
    case Type::kHTMLTagCollection:
      if (name_ == u"*") {
        return true;
      }
      if (element.IsHTMLElement()) {
        return base::ToLowerASCII(name_) == element.TagQName().ToString();
      }
      return name_ == element.TagQName().ToString();
    case Type::kTagCollectionNS:
      if (name_ != u"*" && name_ != element.LocalName()) {
        return false;
      }
      return (namespace_uri_ && *namespace_uri_ == u"*") ||
             namespace_uri_ == element.NamespaceURI();
    case Type::kClassCollection: {
      if (class_names_.empty()) {
        return false;
      }
      const std::u16string* classes = element.FindAttribute(u"class");
      if (!classes) {
        return false;
      }
      const std::vector<std::u16string> element_classes =
          SplitClasses(*classes, element.GetDocument().InQuirksMode());
      return std::all_of(class_names_.begin(), class_names_.end(),
                         [&element_classes](const std::u16string& name) {
                           return std::find(element_classes.begin(),
                                            element_classes.end(),
                                            name) != element_classes.end();
                         });
    }
    case Type::kDocumentAllNamedItems: {
      if (IsAllNamedElement(element)) {
        const std::u16string* name = element.FindAttribute(u"name");
        if (name && *name == name_) {
          return true;
        }
      }
      const std::u16string* id = element.FindAttribute(u"id");
      return id && *id == name_;
    }
    case Type::kWindowNamedItems: {
      // WindowNameCollection: images, forms, embeds and objects by name, and
      // any element by ID.
      if (element.HasHTMLTagName(u"img") || element.HasHTMLTagName(u"form") ||
          element.HasHTMLTagName(u"embed") ||
          element.HasHTMLTagName(u"object")) {
        const std::u16string* name = element.FindAttribute(u"name");
        if (name && *name == name_) {
          return true;
        }
      }
      const std::u16string* id = element.FindAttribute(u"id");
      return id && *id == name_;
    }
    case Type::kDocumentNamedItems: {
      // DocumentNameCollection, with DocumentNamedPropertiesIgnoreExposedness,
      // which Chrome ships: forms, iframes and embeds by name, objects by name
      // or ID, and images by name, or by ID while they have a name.
      const std::u16string* name = element.FindAttribute(u"name");
      if (element.HasHTMLTagName(u"form") ||
          element.HasHTMLTagName(u"iframe") ||
          element.HasHTMLTagName(u"embed")) {
        return name && *name == name_;
      }
      const std::u16string* id = element.FindAttribute(u"id");
      if (element.HasHTMLTagName(u"object")) {
        return (name && *name == name_) || (id && *id == name_);
      }
      if (element.HasHTMLTagName(u"img")) {
        return (name && *name == name_) ||
               (id && *id == name_ && name && !name->empty());
      }
      return false;
    }
  }
}

const HeapVector<Element>& HTMLCollection::Elements() const {
  if (elements_version_ == DomTreeVersion()) {
    return elements_;
  }
  elements_.clear();
  elements_version_ = DomTreeVersion();
  if (!root_ || type_ == Type::kEmpty) {
    return elements_;
  }
  if (type_ == Type::kTableRows) {
    AppendTableRows(*root_, elements_);
    return elements_;
  }
  if (type_ == Type::kDocApplets) {
    AppendJavaAppletObjects(*root_, elements_);
    return elements_;
  }
  if (type_ == Type::kFormControls) {
    AppendFormControls(*root_, elements_);
    return elements_;
  }
  if (type_ == Type::kSelectOptions) {
    // HTMLOptionsCollection::ElementMatches() takes the options that belong
    // to the select, which its option list walks to, skipping the subtrees
    // that hold none of them.
    for (HTMLOptionElement& option :
         static_cast<HTMLSelectElement&>(*root_).GetOptionList()) {
      elements_.push_back(&option);
    }
    return elements_;
  }
  if (type_ == Type::kChildren || type_ == Type::kTBodies ||
      type_ == Type::kSectionRows || type_ == Type::kRowCells) {
    for (Node* child = root_->FirstChild(); child;
         child = child->NextSibling()) {
      if (child->IsElementNode() && Matches(*static_cast<Element*>(child))) {
        elements_.push_back(static_cast<Element*>(child));
      }
    }
    return elements_;
  }
  for (Node* node = root_->FirstChild(); node;
       node = node->NextInTree(root_.Get())) {
    if (node->IsElementNode() && Matches(*static_cast<Element*>(node))) {
      elements_.push_back(static_cast<Element*>(node));
    }
  }
  return elements_;
}

void HTMLCollection::InvalidateCache() const {
  elements_.clear();
  elements_version_.reset();
}

uint32_t HTMLCollection::Length() const {
  return static_cast<uint32_t>(Elements().size());
}

Element* HTMLCollection::Item(uint32_t index) const {
  const HeapVector<Element>& elements = Elements();
  return index < elements.size() ? elements[index] : nullptr;
}

// The DOM standard's namedItem(): the first element whose ID is `name`, or of
// the HTML namespace whose name attribute is.
Element* HTMLCollection::NamedItem(const std::u16string& name) const {
  if (name.empty()) {
    return nullptr;
  }
  CPPGC_PLUGIN_IGNORE("The collection holds them.")
  const std::vector<Element*> elements = Elements().ToStdVector();
  for (Element* element : elements) {
    const std::u16string* id = element->FindAttribute(u"id");
    if (id && *id == name) {
      return element;
    }
  }
  for (Element* element : elements) {
    if (!element->IsHTMLElement()) {
      continue;
    }
    const std::u16string* element_name = element->FindAttribute(u"name");
    if (element_name && *element_name == name) {
      return element;
    }
  }
  return nullptr;
}

std::vector<std::u16string> HTMLCollection::NamedPropertyEnumerator() const {
  std::vector<std::u16string> names;
  const auto add = [&names](const std::u16string* name) {
    if (name && !name->empty() &&
        std::find(names.begin(), names.end(), *name) == names.end()) {
      names.push_back(*name);
    }
  };
  for (Element* element : Elements().ToVector()) {
    add(element->FindAttribute(u"id"));
    if (element->IsHTMLElement()) {
      add(element->FindAttribute(u"name"));
    }
  }
  return names;
}

bool HTMLCollection::NamedPropertyQuery(const std::u16string& name) const {
  return NamedItem(name) != nullptr;
}

}  // namespace mitto
