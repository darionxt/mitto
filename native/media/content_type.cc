// Copyright (C) 2006, 2008 Apple Inc.  All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2009 Google Inc.  All rights reserved.
// Copyright (C) 2006 Apple Inc.  All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2006 George Staikos <staikos@kde.org>
// Copyright (C) 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller ( mueller@kde.org )
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/media/content_type.h"

#include <stddef.h>

#include "base/strings/string_util.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::media {

namespace {

// WTF's IsSpaceOrNewline().
bool IsSpaceOrNewline(char16_t c) {
  return c <= 0x7F ? c == ' ' || (c >= '\t' && c <= '\r')
                   : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
}

// WTF's StripWhiteSpace().
std::u16string_view StripWhiteSpace(std::u16string_view text) {
  while (!text.empty() && IsSpaceOrNewline(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && IsSpaceOrNewline(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// The end of the parameter of `type` that starts at `start`: the next
// semicolon outside quotes, or the end.
size_t ParameterEnd(std::u16string_view type, size_t start) {
  bool is_quote = false;
  for (size_t i = start; i < type.size(); ++i) {
    if (type[i] == '"') {
      is_quote = !is_quote;
    } else if (type[i] == ';' && !is_quote) {
      return i;
    }
  }
  return type.size();
}

}  // namespace

ContentType::ContentType(std::u16string_view content_type)
    : type_(StripWhiteSpace(content_type)) {}

ContentType::~ContentType() = default;

std::u16string ContentType::GetType() const {
  // "type" can have parameters after a semi-colon, strip them
  return std::u16string(
      StripWhiteSpace(std::u16string_view(type_).substr(0, type_.find(u';'))));
}

std::u16string ContentType::Codecs() const {
  const std::u16string_view type = type_;
  // The type itself counts as the first parameter, as Blink has it.
  for (size_t start = 0; start < type.size();) {
    const size_t end = ParameterEnd(type, start);
    const std::u16string_view parameter =
        StripWhiteSpace(type.substr(start, end - start));
    start = end + 1;
    const size_t separator = parameter.find(u'=');
    if (separator == std::u16string_view::npos ||
        !base::EqualsCaseInsensitiveASCII(
            StripWhiteSpace(parameter.substr(0, separator)), u"codecs")) {
      continue;
    }
    std::u16string value(StripWhiteSpace(parameter.substr(separator + 1)));
    std::erase(value, u'"');
    return value;
  }
  return std::u16string();
}

}  // namespace mitto::media
