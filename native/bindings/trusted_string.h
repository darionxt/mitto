// What a sink of Trusted Types takes, such as a (TrustedHTML or DOMString) or
// the union that setAttribute() folds its overloads into: the string that the
// value converted to, or the data of the trusted type that came in its place,
// and which type that was, as Blink's union holds either, so that the sink
// holds only a string to Trusted Types (dom/trusted_types_util.h).

#ifndef MITTO_BINDINGS_TRUSTED_STRING_H_
#define MITTO_BINDINGS_TRUSTED_STRING_H_

#include <string>

namespace mitto::bindings {

struct TrustedString {
  // The trusted type that gave the value, or none for a string.
  enum class Type { kNone, kHTML, kScript, kScriptURL };

  std::u16string value;
  // Whether `value` is a trusted type's data.
  bool is_trusted = false;
  Type type = Type::kNone;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_TRUSTED_STRING_H_
