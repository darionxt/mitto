// Copyright (C) 2009, 2010, 2012, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/encoding/text_codec.h"

#include "base/notreached.h"
#include "base/strings/stringprintf.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

// static
std::string TextCodec::GetUnencodableReplacement(int32_t code_point,
                                                 UnencodableHandling handling) {
  // Blink prints the code point with "%u" and "%x", which read it unsigned.
  const auto value = static_cast<uint32_t>(code_point);
  switch (handling) {
    case UnencodableHandling::kXmlCharRef:
      return base::StringPrintf("&#%u;", value);
    case UnencodableHandling::kUrlEncodedCharRef:
      return base::StringPrintf("%%26%%23%u%%3B", value);
    case UnencodableHandling::kCssEscape:
      return base::StringPrintf("\\%x ", value);
    case UnencodableHandling::kNone:
      break;
  }
  NOTREACHED();
}

// Upstream: third_party/blink/renderer/platform/wtf/text/string_builder.h
void AppendCodePoint(std::u16string& result, int32_t code_point) {
  if (U_IS_BMP(code_point)) {
    result.push_back(static_cast<char16_t>(code_point));
    return;
  }
  result.push_back(U16_LEAD(code_point));
  result.push_back(U16_TRAIL(code_point));
}

}  // namespace mitto
