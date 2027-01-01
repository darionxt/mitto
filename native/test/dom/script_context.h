// An isolate with a context to run a test's scripts in, for what reads a
// page's objects. A DOMException is the string of its name and message there.

#ifndef MITTO_TEST_DOM_SCRIPT_CONTEXT_H_
#define MITTO_TEST_DOM_SCRIPT_CONTEXT_H_

#include <string>
#include <string_view>

#include "mitto/test/dom/dom_test_helpers.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class ScriptContext {
 public:
  ScriptContext();
  ScriptContext(const ScriptContext&) = delete;
  ScriptContext& operator=(const ScriptContext&) = delete;
  ~ScriptContext();

  v8::Isolate* GetIsolate() const { return v8::Isolate::GetCurrent(); }

  // The value of the expression in `source`, which must not throw.
  v8::Local<v8::Value> Evaluate(std::string_view source) const;
  // What String() gives for `value`.
  std::string ToString(v8::Local<v8::Value> value) const;
  // What JSON.stringify() gives for `value`.
  std::string ToJson(v8::Local<v8::Value> value) const;
  // Makes `value` the global variable `name`.
  void SetGlobal(std::string_view name, v8::Local<v8::Value> value) const;

 private:
  // The isolate goes last.
  TestIsolate isolate_;
  const v8::HandleScope handle_scope_;
  const v8::Local<v8::Context> context_;
  const v8::Context::Scope context_scope_;
};

}  // namespace mitto

#endif  // MITTO_TEST_DOM_SCRIPT_CONTEXT_H_
