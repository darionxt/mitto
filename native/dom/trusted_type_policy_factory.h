// Copyright 2018 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' TrustedTypePolicyFactory, the trustedTypes of a window or a
// worker, as Blink's: createPolicy(), which makes a policy of a name that the
// trusted-types directive of each enforced Content-Security-Policy allows, and
// one named "default" only once, the default policy, emptyHTML and
// emptyScript, Blink's tables of the attributes and properties that take a
// trusted type, and whether a value is an object of each trusted type. The
// sinks hold strings to Trusted Types (trusted_types_util.h).
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_type_policy_factory.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_type_policy_factory.cc
// Upstream: third_party/blink/renderer/core/trustedtypes/generate_eventhandler_names.py
// Upstream: third_party/blink/renderer/core/events/event_type_names.json5
// Upstream: third_party/blink/renderer/core/html/html_attribute_names.json5
// Upstream: third_party/blink/renderer/core/svg/svg_attribute_names.json5
// Upstream: third_party/blink/renderer/core/mathml/mathml_attribute_names.json5

#ifndef MITTO_DOM_TRUSTED_TYPE_POLICY_FACTORY_H_
#define MITTO_DOM_TRUSTED_TYPE_POLICY_FACTORY_H_

#include <optional>
#include <string>

#include "base/containers/flat_set.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class ExecutionContext;
class TrustedHTML;
class TrustedScript;
class TrustedTypePolicy;

class TrustedTypePolicyFactory final : public bindings::ScriptWrappable {
 public:
  // The factory of `owner`, a window or a worker, as Blink's is its
  // ExecutionContextClient.
  explicit TrustedTypePolicyFactory(ExecutionContext& owner);
  ~TrustedTypePolicyFactory() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  TrustedTypePolicy* CreatePolicy(
      const std::u16string& policy_name,
      const std::optional<bindings::TrustedTypePolicyOptions>& policy_options,
      bindings::ExceptionState& exception_state);
  // Null until a page makes a policy named "default", as Blink's gives,
  // though the IDL does not make it nullable.
  TrustedTypePolicy* DefaultPolicy() const { return default_policy_.Get(); }
  // The same object on each read, as Blink's factory makes once.
  TrustedHTML* EmptyHTML();
  TrustedScript* EmptyScript();
  std::optional<std::u16string> GetPropertyType(
      const std::u16string& tag_name,
      const std::u16string& property,
      const std::optional<std::u16string>& element_ns) const;
  // Blink's three-deep object, {element: {attributes|properties: {name:
  // type}}}, made in the current realm, as Blink's v8::Object::New() makes
  // it, or null for a namespace. Its entries go through the objects'
  // prototypes, as Blink's Has(), Get() and Set() do, and what a page's
  // accessor there throws goes to the caller, where Blink's checks end the
  // renderer.
  v8::Local<v8::Value> GetTypeMapping(
      const std::optional<std::u16string>& ns) const;
  bool IsHTML(v8::Local<v8::Value> checked_object) const;
  bool IsScript(v8::Local<v8::Value> checked_object) const;
  bool IsScriptURL(v8::Local<v8::Value> checked_object) const;
  // Whether `name` is the content attribute of an event handler, which takes
  // a TrustedScript on an element of HTML, SVG or MathML, as Blink's
  // IsTrustedTypesEventHandlerAttribute() asks.
  static bool IsEventHandlerAttributeName(std::u16string_view name);
  std::optional<std::u16string> GetAttributeType(
      const std::u16string& tag_name,
      const std::u16string& attribute,
      const std::optional<std::u16string>& element_ns,
      const std::optional<std::u16string>& attr_ns) const;

 private:
  // Weak, as Blink's ExecutionContextClient holds it.
  const cppgc::WeakMember<ExecutionContext> owner_;
  cppgc::Member<TrustedTypePolicy> default_policy_;
  // The names of the policies made, which a trusted-types directive without
  // 'allow-duplicates' lets no other policy have.
  base::flat_set<std::u16string> policy_names_;
  cppgc::Member<TrustedHTML> empty_html_;
  cppgc::Member<TrustedScript> empty_script_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TRUSTED_TYPE_POLICY_FACTORY_H_
