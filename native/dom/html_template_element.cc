// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (c) 2012, Google Inc. All rights reserved.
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
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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

#include "mitto/dom/html_template_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_template_element.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"

namespace mitto {

// static
HTMLTemplateElement* HTMLTemplateElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLTemplateElement>(document);
}

HTMLTemplateElement::HTMLTemplateElement(Document& document)
    : HTMLElement(document, u"template") {}

const bindings::WrapperTypeInfo* HTMLTemplateElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLTemplateElement::kWrapperTypeInfo;
}

void HTMLTemplateElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(content_);
}

DocumentFragment* HTMLTemplateElement::Content() const {
  if (!content_) {
    content_ = DocumentFragment::Create(GetDocument().EnsureTemplateDocument());
    content_->SetHost(const_cast<HTMLTemplateElement*>(this));
  }
  return content_.Get();
}

void HTMLTemplateElement::CloningSteps(Node& copy, bool deep) const {
  // The HTML Standard's cloning steps: a deep copy gets copies of the
  // contents in its own.
  if (!deep || !content_) {
    return;
  }
  DocumentFragment* const contents =
      static_cast<HTMLTemplateElement&>(copy).Content();
  for (Node* child = content_->FirstChild(); child;
       child = child->NextSibling()) {
    child->CloneInto(contents->GetDocument(), true, contents);
  }
}

void HTMLTemplateElement::DidMoveToNewDocument(Document& old_document) {
  HTMLElement::DidMoveToNewDocument(old_document);
  // The HTML Standard's adopting steps: the contents move to the template
  // document of the new document, their custom element registries as an
  // adoption moves them, as Blink's AdoptIfNeeded() does.
  if (content_) {
    Document& template_document = GetDocument().EnsureTemplateDocument();
    custom_element::TreeScopeMove registries(*content_, template_document,
                                             /*new_tree=*/nullptr);
    content_->SetTreeDocument(template_document);
    registries.Finish();
  }
}

}  // namespace mitto
