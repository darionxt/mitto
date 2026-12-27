// Copyright (c) 2009, Google Inc. All rights reserved.
// Copyright (C) 2010 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The datalist element, as Blink's HTMLDataListElement: its options are its
// option descendants, the collection of kDataListOptions that Blink's
// HTMLDataListOptionsCollection is, which an input's list attribute offers.
// Such an input hears of it as its options change, for the arrow of its field.
// A Page has neither the suggestions nor the accessibility that Blink updates
// too, nor the popover and the active option of the experimental
// CustomizableCombobox.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_data_list_element.cc

#ifndef MITTO_DOM_HTML_DATA_LIST_ELEMENT_H_
#define MITTO_DOM_HTML_DATA_LIST_ELEMENT_H_

#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLCollection;

class HTMLDataListElement final : public HTMLElement {
 public:
  static HTMLDataListElement* Create(Document& document);

  explicit HTMLDataListElement(Document& document);
  ~HTMLDataListElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  HTMLCollection* Options();

  // An option has another value or another text.
  void OptionElementChildrenChanged();

  // Node:
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;

 private:
  // Element:
  void AfterFinishParsingChildren() override;

  cppgc::Member<HTMLCollection> options_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_DATA_LIST_ELEMENT_H_
