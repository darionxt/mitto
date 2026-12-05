// Web IDL's DOMException, which the bindings throw for the errors that the DOM
// names, such as "InvalidStateError".
//
// Upstream: third_party/blink/renderer/core/dom/dom_exception.h
// Upstream: third_party/blink/renderer/core/dom/dom_exception.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_throw_dom_exception.cc

#ifndef MITTO_DOM_DOM_EXCEPTION_H_
#define MITTO_DOM_DOM_EXCEPTION_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class DOMException : public bindings::ScriptWrappable {
 public:
  // `unsanitized_message` is what the console says in place of `message`, as
  // Blink's for a message that a page may not see, or empty for none.
  static DOMException* Create(const std::u16string& message,
                              const std::u16string& name,
                              const std::u16string& unsanitized_message = {});
  // V8ThrowDOMException::Throw(): throws a new one in the current realm, with
  // the stack where it is thrown.
  static void Throw(v8::Isolate* isolate,
                    const std::u16string& name,
                    const std::u16string& message,
                    const std::u16string& unsanitized_message = {});

  DOMException(const std::u16string& message,
               const std::u16string& name,
               const std::u16string& unsanitized_message = {});
  ~DOMException() override;

  // What the bindings need of a DOMException: see
  // bindings::PerIsolateData::DOMExceptionHooks.
  static bindings::PerIsolateData::DOMExceptionHooks BindingsHooks();

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  uint16_t Code() const;
  std::u16string Name() const { return name_; }
  std::u16string Message() const { return message_; }

  // What the console says of it: its name and message, the unsanitized one if
  // it has one, as "TypeError: x", or nothing for one with no message, as
  // Chrome 157's console has it.
  std::u16string ToStringForConsole() const {
    const std::u16string& message =
        unsanitized_message_.empty() ? message_ : unsanitized_message_;
    return message.empty() ? std::u16string() : name_ + u": " + message;
  }

 private:
  std::u16string message_;
  std::u16string unsanitized_message_;
  const std::u16string name_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_EXCEPTION_H_
