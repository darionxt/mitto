// What a Trusted Types sink of HTML takes, a (TrustedHTML or DOMString): the
// string that the value converted to, or the data of the TrustedHTML that came
// in its place, as Blink's union holds either, so that the sink holds only a
// string to Trusted Types (dom/trusted_types_util.h).

#ifndef MITTO_BINDINGS_TRUSTED_STRING_H_
#define MITTO_BINDINGS_TRUSTED_STRING_H_

#include <string>

namespace mitto::bindings {

struct TrustedString {
  std::u16string value;
  // Whether `value` is a TrustedHTML's data.
  bool is_trusted = false;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_TRUSTED_STRING_H_
