// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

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
