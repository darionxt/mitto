// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' TrustedTypePolicy, as Blink's: a policy that
// trustedTypes.createPolicy() makes, with the callbacks of its
// TrustedTypePolicyOptions, whose create*() make a TrustedHTML, TrustedScript
// or TrustedScriptURL of what the callback gives for the input, the empty
// string for null or undefined, and whose createParserOptions() makes a
// TrustedHTMLParserOptions of the options that its callback gives.
//
// Each callback is called as Blink's generated callback functions call one: in
// its own realm, with no `this`, after checking that its realm and the realm
// that gave it may still run scripts, and what it throws goes to the caller.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_type_policy.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_type_policy.cc

#ifndef MITTO_DOM_TRUSTED_TYPE_POLICY_H_
#define MITTO_DOM_TRUSTED_TYPE_POLICY_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/function_ref.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/execution_context.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class TrustedHTML;
class TrustedHTMLParserOptions;
class TrustedScript;
class TrustedScriptURL;

class TrustedTypePolicy final : public bindings::ScriptWrappable {
 public:
  // The policy named `name` with the callbacks of `options`, which the
  // current call gives.
  TrustedTypePolicy(v8::Isolate* isolate,
                    std::u16string name,
                    const bindings::TrustedTypePolicyOptions& options);
  ~TrustedTypePolicy() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& Name() const { return name_; }
  TrustedHTML* CreateHTML(const std::u16string& input,
                          const std::vector<v8::Local<v8::Value>>& args,
                          bindings::ExceptionState& exception_state);
  TrustedScript* CreateScript(const std::u16string& input,
                              const std::vector<v8::Local<v8::Value>>& args,
                              bindings::ExceptionState& exception_state);
  TrustedScriptURL* CreateScriptURL(
      const std::u16string& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bindings::ExceptionState& exception_state);
  // Blink's createParserOptions(): the callback gets a copy of `input`, with
  // a Sanitizer of its own, and what it gives converts back as
  // SetHTMLUnsafeOptions, whose Sanitizer the result keeps a copy of; null or
  // undefined gives options that name none.
  TrustedHTMLParserOptions* CreateParserOptions(
      const bindings::SetHTMLUnsafeOptions& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bindings::ExceptionState& exception_state);

  // What the default policy's checks of Trusted Types ask
  // (trusted_types_util.h): whether the options gave createHTML or
  // createParserOptions, as Blink's HasCreateHTML() and
  // HasCreateParserOptions(), and Blink's createHTMLInternal() and
  // createParserOptionsInternal(), which keep a callback's null or undefined
  // apart: what createHTML gives, null for null or undefined, or nothing once
  // it threw; and the options that createParserOptions gives, null for null or
  // undefined, or nothing once it threw.
  bool HasCreateHTML() const { return !create_html_.function.IsEmpty(); }
  bool HasCreateScript() const { return !create_script_.function.IsEmpty(); }
  bool HasCreateScriptURL() const {
    return !create_script_url_.function.IsEmpty();
  }
  bool HasCreateParserOptions() const {
    return !create_parser_options_.function.IsEmpty();
  }
  std::optional<std::optional<std::u16string>> CreateHTMLInternal(
      const std::u16string& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bindings::ExceptionState& exception_state);
  // The same for createScript and createScriptURL, the latter's result a
  // USVString?.
  std::optional<std::optional<std::u16string>> CreateScriptInternal(
      const std::u16string& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bindings::ExceptionState& exception_state);
  std::optional<std::optional<std::u16string>> CreateScriptURLInternal(
      const std::u16string& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bindings::ExceptionState& exception_state);
  std::optional<TrustedHTMLParserOptions*> CreateParserOptionsInternal(
      const bindings::SetHTMLUnsafeOptions& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bindings::ExceptionState& exception_state);

 private:
  // A callback of the options, and the realms that it came from.
  struct Callback {
    CPPGC_DISALLOW_NEW();

   public:
    Callback();
    Callback(v8::Isolate* isolate,
             const std::optional<v8::Local<v8::Function>>& function);
    ~Callback();

    void Trace(cppgc::Visitor* visitor) const { visitor->Trace(function); }

    v8::TracedReference<v8::Function> function;
    CallbackRealms realms;
  };

  // Whether `callback`, the options' member named `member`, was given; one
  // that was not throws Blink's TypeError.
  bool HasCallback(const Callback& callback,
                   std::string_view member,
                   bindings::ExceptionState& exception_state) const;

  // Blink's generated Invoke() of a callback that was given: calls it with
  // the argument that `make_input` makes in the callback's relevant realm
  // and `args`, and hands `take_result` what it gave, in that realm. False
  // once it or `take_result` threw.
  bool Call(const Callback& callback,
            base::FunctionRef<v8::Local<v8::Value>(v8::Local<v8::Context>)>
                make_input,
            const std::vector<v8::Local<v8::Value>>& args,
            base::FunctionRef<bool(v8::Local<v8::Value>)> take_result,
            bindings::ExceptionState& exception_state) const;

  // Blink's create*Internal(): what `callback`, the options' member named
  // `member`, of the callback type `callback_name`, gives for `input` and
  // `args`, converted as a DOMString? or, with `usv`, a USVString?, empty for
  // null; or nothing once it threw, or threw Blink's TypeError for an absent
  // callback.
  std::optional<std::optional<std::u16string>> Invoke(
      const Callback& callback,
      std::string_view member,
      std::string_view callback_name,
      const std::u16string& input,
      const std::vector<v8::Local<v8::Value>>& args,
      bool usv,
      bindings::ExceptionState& exception_state) const;

  const std::u16string name_;
  Callback create_html_;
  Callback create_script_;
  Callback create_script_url_;
  Callback create_parser_options_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TRUSTED_TYPE_POLICY_H_
