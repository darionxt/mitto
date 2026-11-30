// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's ElementInternals, which attachInternals() gives a custom
// element, as Blink's: its target element, which it holds, the shadow root
// that it may give, and the custom states that :state() matches. Its members
// of form-associated custom elements stay Known Gaps, with forms.
//
// Upstream: third_party/blink/renderer/core/html/custom/element_internals.cc

#ifndef MITTO_DOM_ELEMENT_INTERNALS_H_
#define MITTO_DOM_ELEMENT_INTERNALS_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CustomStateSet;
class HTMLElement;
class ShadowRoot;

class ElementInternals final : public bindings::ScriptWrappable {
 public:
  explicit ElementInternals(HTMLElement& target);
  ~ElementInternals() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  HTMLElement& Target() const { return *target_; }

  // The members of the interface. The target's shadow root, if it is
  // available to element internals: the type is named in full, as the method
  // takes its name.
  mitto::ShadowRoot* ShadowRoot() const;
  CustomStateSet* States();

  // The states, or null before states makes them.
  CustomStateSet* ExistingStates() const { return states_.Get(); }

  // Its reflected ARIA attributes, which keep their values apart from the
  // target's content attributes, as Blink's accessibility semantics map does:
  // null removes one.
  std::optional<std::u16string> ReflectedNullableStringAttribute(
      std::u16string_view name) const;
  void SetReflectedNullableStringAttribute(
      std::u16string_view name,
      const std::optional<std::u16string>& value);

 private:
  const cppgc::Member<HTMLElement> target_;
  cppgc::Member<CustomStateSet> states_;
  std::map<std::u16string, std::u16string, std::less<>>
      accessibility_semantics_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_INTERNALS_H_
