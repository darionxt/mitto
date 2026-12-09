#include "mitto/dom/json_values.h"

#include "base/strings/utf_string_conversions.h"

namespace mitto {

std::string QuoteString(std::u16string_view text) {
  std::u16string quoted = u"\"";
  for (const char16_t c : text) {
    switch (c) {
      case '\b':
        quoted += u"\\b";
        break;
      case '\f':
        quoted += u"\\f";
        break;
      case '\n':
        quoted += u"\\n";
        break;
      case '\r':
        quoted += u"\\r";
        break;
      case '\t':
        quoted += u"\\t";
        break;
      case '\\':
        quoted += u"\\\\";
        break;
      case '"':
        quoted += u"\\\"";
        break;
      default:
        if (c < 32 || c == '<' || c == '>') {
          constexpr char16_t kHexDigits[] = u"0123456789ABCDEF";
          quoted += u"\\u";
          for (int shift = 12; shift >= 0; shift -= 4) {
            quoted += kHexDigits[(c >> shift) & 0xF];
          }
        } else {
          quoted += c;
        }
    }
  }
  quoted += '"';
  return base::UTF16ToUTF8(quoted);
}

}  // namespace mitto
