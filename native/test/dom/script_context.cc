#include "mitto/test/dom/script_context.h"

#include "base/check.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace mitto {

ScriptContext::ScriptContext()
    : handle_scope_(v8::Isolate::GetCurrent()),
      context_(v8::Context::New(v8::Isolate::GetCurrent())),
      context_scope_(context_) {
  bindings::PerIsolateData::From(GetIsolate())
      ->SetDOMExceptionHooks(
          {.create = [](v8::Isolate* isolate, std::string_view name,
                        std::string_view message) -> v8::Local<v8::Value> {
            return bindings::ToV8StringFromUtf8(
                isolate, base::StrCat({name, ": ", message}));
          }});
}

ScriptContext::~ScriptContext() = default;

v8::Local<v8::Value> ScriptContext::Evaluate(std::string_view source) const {
  const v8::Local<v8::String> code = bindings::ToV8StringFromUtf8(
      GetIsolate(), base::StrCat({"(", source, ")"}));
  return v8::Script::Compile(context_, code)
      .ToLocalChecked()
      ->Run(context_)
      .ToLocalChecked();
}

std::string ScriptContext::ToString(v8::Local<v8::Value> value) const {
  return *v8::String::Utf8Value(GetIsolate(), value);
}

std::string ScriptContext::ToJson(v8::Local<v8::Value> value) const {
  return ToString(v8::JSON::Stringify(context_, value).ToLocalChecked());
}

void ScriptContext::SetGlobal(std::string_view name,
                              v8::Local<v8::Value> value) const {
  CHECK(context_->Global()
            ->Set(context_, bindings::ToV8StringFromUtf8(GetIsolate(), name),
                  value)
            .FromMaybe(false));
}

}  // namespace mitto
