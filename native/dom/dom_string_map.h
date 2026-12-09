// Copyright (C) 2010 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// The DOM's DOMStringMap: an element's dataset, its data-* attributes as
// named properties in camel case, which setting and deleting change.
//
// Upstream: third_party/blink/renderer/core/dom/dom_string_map.h
// Upstream: third_party/blink/renderer/core/dom/dataset_dom_string_map.cc

#ifndef MITTO_DOM_DOM_STRING_MAP_H_
#define MITTO_DOM_DOM_STRING_MAP_H_

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Element;

class DOMStringMap final : public bindings::ScriptWrappable {
 public:
  static DOMStringMap* Create(Element& element);

  explicit DOMStringMap(Element& element);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The named property operations, as Blink's DatasetDOMStringMap has them.
  std::optional<std::u16string> AnonymousNamedGetter(
      const std::u16string& name) const;
  void AnonymousNamedSetter(const std::u16string& name,
                            const std::u16string& value,
                            bindings::ExceptionState& exception_state);
  // Whether it deleted an attribute: otherwise it leaves the property to an
  // ordinary delete, as Blink's kDidNotIntercept does.
  bool AnonymousNamedDeleter(const std::u16string& name);
  std::vector<std::u16string> NamedPropertyEnumerator() const;
  bool NamedPropertyQuery(const std::u16string& name) const;

 private:
  const cppgc::Member<Element> element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_STRING_MAP_H_
