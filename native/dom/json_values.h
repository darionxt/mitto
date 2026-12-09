// What Blink's JSON values give the DOM's console messages.
//
// Upstream: third_party/blink/renderer/platform/json/json_values.cc

#ifndef MITTO_DOM_JSON_VALUES_H_
#define MITTO_DOM_JSON_VALUES_H_

#include <string>
#include <string_view>

namespace mitto {

// JSONValue::QuoteString(): `text` in quotation marks, with Blink's JSON
// escapes, and <, > and control characters as \u escapes, in UTF-8.
std::string QuoteString(std::u16string_view text);

}  // namespace mitto

#endif  // MITTO_DOM_JSON_VALUES_H_
