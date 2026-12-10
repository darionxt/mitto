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
// The RadioNodeList that a form's named getter and its elements collection
// give for a name that more than one of its elements has, as Blink's: the
// form's listed elements, but image buttons, whose ID or name is the name, in
// tree order, or for a name that only images of the form have, those images.
// Its value is the value of the first checked radio button among them, which
// setting it checks the first one of.
//
// Upstream: third_party/blink/renderer/core/html/forms/radio_node_list.cc

#ifndef MITTO_DOM_RADIO_NODE_LIST_H_
#define MITTO_DOM_RADIO_NODE_LIST_H_

#include <string>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node_list.h"

namespace mitto {

class Element;
class HTMLFormElement;

class RadioNodeList final : public NodeList {
 public:
  static RadioNodeList* Create(HTMLFormElement& form,
                               const std::u16string& name,
                               bool only_match_images);

  RadioNodeList(HTMLFormElement& form,
                const std::u16string& name,
                bool only_match_images);
  ~RadioNodeList() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string Value() const;
  void SetValue(const std::u16string& value);
  Node* AnonymousIndexedGetter(uint32_t index) const { return Item(index); }

 protected:
  // NodeList:
  void CollectLiveNodes(HeapVector<Node>& nodes) const override;

 private:
  bool ElementMatches(const Element& element) const;
  bool ShouldOnlyMatchImgElements() const { return type() == Type::kRadioImg; }
};

}  // namespace mitto

#endif  // MITTO_DOM_RADIO_NODE_LIST_H_
