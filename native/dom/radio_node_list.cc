// Copyright (c) 2012 Motorola Mobility, Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY MOTOROLA MOBILITY, INC. AND ITS CONTRIBUTORS
// ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
// TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL MOTOROLA MOBILITY, INC. OR ITS
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
// OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
// WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
// OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
// ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/html/forms/radio_node_list.cc

#include "mitto/dom/radio_node_list.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_radio_node_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/listed_element.h"

namespace mitto {

namespace {

// ToRadioButtonInputElement(): a radio button whose value is not empty.
HTMLInputElement* ToRadioButtonInputElement(Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<Element&>(node).HasHTMLTagName(u"input")) {
    return nullptr;
  }
  auto* const input = static_cast<HTMLInputElement*>(&node);
  if (input->Type() != u"radio" || input->DefaultOnValue().empty()) {
    return nullptr;
  }
  return input;
}

}  // namespace

// static
RadioNodeList* RadioNodeList::Create(HTMLFormElement& form,
                                     const std::u16string& name,
                                     bool only_match_images) {
  return bindings::MakeGarbageCollected<RadioNodeList>(form, name,
                                                       only_match_images);
}

RadioNodeList::RadioNodeList(HTMLFormElement& form,
                             const std::u16string& name,
                             bool only_match_images)
    : NodeList(only_match_images ? Type::kRadioImg : Type::kRadio, &form) {
  set_name(name);
}

RadioNodeList::~RadioNodeList() = default;

const bindings::WrapperTypeInfo* RadioNodeList::GetWrapperTypeInfo() const {
  return &bindings::V8RadioNodeList::kWrapperTypeInfo;
}

std::u16string RadioNodeList::Value() const {
  if (ShouldOnlyMatchImgElements()) {
    return std::u16string();
  }
  const uint32_t length = Length();
  for (uint32_t i = 0; i < length; ++i) {
    const HTMLInputElement* const input = ToRadioButtonInputElement(*Item(i));
    if (input && input->Checked()) {
      return input->DefaultOnValue();
    }
  }
  return std::u16string();
}

void RadioNodeList::SetValue(const std::u16string& value) {
  if (ShouldOnlyMatchImgElements()) {
    return;
  }
  const uint32_t length = Length();
  for (uint32_t i = 0; i < length; ++i) {
    HTMLInputElement* const input = ToRadioButtonInputElement(*Item(i));
    if (input && input->DefaultOnValue() == value) {
      input->SetChecked(true);
      return;
    }
  }
}

void RadioNodeList::CollectLiveNodes(HeapVector<Node>& nodes) const {
  // A form's list searches its tree, a document's or a shadow tree's, or the
  // form alone while it is in neither.
  Node& form = *root();
  const Node& search_root = form.IsConnected() || form.IsInShadowTree()
                                ? EventPath::TreeScopeRootOf(form)
                                : form;
  for (Node* node = search_root.FirstChild(); node;
       node = node->NextInTree(&search_root)) {
    if (node->IsElementNode() &&
        ElementMatches(static_cast<const Element&>(*node))) {
      nodes.push_back(node);
    }
  }
}

bool RadioNodeList::ElementMatches(const Element& element) const {
  // MatchesByIdOrName().
  const auto matches_by_id_or_name = [&] {
    const std::u16string* const id = element.FindAttribute(u"id");
    const std::u16string* const name = element.FindAttribute(u"name");
    return (id && *id == this->name()) || (name && *name == this->name());
  };
  if (!element.IsHTMLElement()) {
    return false;
  }
  if (ShouldOnlyMatchImgElements()) {
    return element.HasHTMLTagName(u"img") &&
           static_cast<const HTMLImageElement&>(element).FormOwner() ==
               root() &&
           matches_by_id_or_name();
  }
  ListedElement* const listed =
      ListedElement::From(const_cast<Element&>(element));
  if (!listed) {
    return false;
  }
  if (element.HasHTMLTagName(u"input") &&
      static_cast<const HTMLInputElement&>(element).Type() == u"image") {
    return false;
  }
  // Blink's formOwner(), the element's own, which for a customized image of a
  // form-associated definition is its image's, not its internals'.
  return static_cast<const HTMLElement&>(element).FormOwner() == root() &&
         matches_by_id_or_name();
}

}  // namespace mitto
