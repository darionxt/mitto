// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The sheets of `adoptedStyleSheets`, of a document or a shadow root.
//
// Upstream: third_party/blink/renderer/core/dom/tree_scope.h

#ifndef MITTO_DOM_ADOPTED_STYLE_SHEET_LIST_H_
#define MITTO_DOM_ADOPTED_STYLE_SHEET_LIST_H_

#include <stdint.h>

#include <vector>

#include "mitto/bindings/observable_array.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CSSStyleSheet;
class Node;

// https://drafts.csswg.org/cssom/#dom-documentorshadowroot-adoptedstylesheets
class AdoptedStyleSheetList final : public bindings::ObservableArray {
 public:
  // That of `tree_root`, a document or a shadow root.
  explicit AdoptedStyleSheetList(Node& tree_root);
  ~AdoptedStyleSheetList() override;

  void Trace(cppgc::Visitor* visitor) const override;

  std::vector<CSSStyleSheet*> Sheets() const { return sheets_.ToStdVector(); }

  // Puts `sheets` in the place of those that it has, up to the first that it
  // refuses: https://webidl.spec.whatwg.org/#dfn-attribute-setter
  void Assign(const std::vector<CSSStyleSheet*>& sheets,
              bindings::ExceptionState& exception_state);
  // Drops them all, as the shadow root went to another document.
  void Clear();

  // bindings::ObservableArray:
  uint32_t Size() const override;

 private:
  // bindings::ObservableArray:
  v8::Local<v8::Value> ElementToV8(v8::Isolate* isolate,
                                   uint32_t index) override;
  void SetElement(uint32_t index,
                  v8::Local<v8::Value> value,
                  bindings::ExceptionState& exception_state) override;
  void RemoveLastElement() override;

  // Tells `sheet` that the tree adopts it, or throws if the tree cannot.
  // https://drafts.csswg.org/cssom/#extensions-to-the-document-or-shadow-root-interface
  bool Adopt(CSSStyleSheet& sheet, bindings::ExceptionState& exception_state);

  const cppgc::Member<Node> tree_root_;
  HeapVector<CSSStyleSheet> sheets_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ADOPTED_STYLE_SHEET_LIST_H_
