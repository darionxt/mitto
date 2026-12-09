// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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

#include "mitto/dom/form_data_encoder.h"

#include <stdint.h>

#include <algorithm>
#include <array>

#include "base/rand_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/encoding/text_encoding_registry.h"

namespace mitto::form_data_encoder {
namespace {

void AppendPercentEncoded(std::string& buffer, unsigned char c) {
  static constexpr std::string_view kHexChars = "0123456789ABCDEF";
  buffer += '%';
  buffer += kHexChars[c / 16];
  buffer += kHexChars[c % 16];
}

// A line break of `string` as CR LF, a lone CR or LF included.
void AppendNormalized(std::string& buffer, std::string_view string) {
  const size_t length = string.length();
  for (size_t i = 0; i < length; ++i) {
    const char c = string[i];
    if (c == '\n' ||
        (c == '\r' && (i + 1 >= length || string[i + 1] != '\n'))) {
      buffer += "\r\n";
    } else if (c != '\r') {
      buffer += c;
    }
  }
}

// A string as a quoted value, its quotes and line breaks escaped.
void AppendQuotedString(std::string& buffer,
                        std::string_view string,
                        Mode mode) {
  const size_t length = string.length();
  for (size_t i = 0; i < length; ++i) {
    const char c = string[i];
    switch (c) {
      case 0x0a:
        buffer += mode == Mode::kNormalizeCRLF ? "%0D%0A" : "%0A";
        break;
      case 0x0d:
        if (mode == Mode::kNormalizeCRLF) {
          buffer += "%0D%0A";
          if (i + 1 < length && string[i + 1] == 0x0a) {
            ++i;
          }
        } else {
          buffer += "%0D";
        }
        break;
      case '"':
        buffer += "%22";
        break;
      default:
        buffer += c;
    }
  }
}

}  // namespace

std::string EncodingFromAcceptCharset(std::u16string_view accept_charset,
                                      std::string_view fallback_encoding) {
  std::u16string normalized(accept_charset);
  std::replace(normalized.begin(), normalized.end(), u',', u' ');
  for (const std::u16string_view name :
       base::SplitStringPiece(normalized, u" ", base::KEEP_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    std::string encoding = CanonicalTextEncodingName(name);
    if (!encoding.empty()) {
      return encoding;
    }
  }
  return std::string(fallback_encoding);
}

void AddKeyValuePairAsFormData(std::string& buffer,
                               std::string_view key,
                               std::string_view value,
                               EncodingType encoding_type,
                               Mode mode) {
  if (encoding_type == EncodingType::kTextPlain) {
    AppendNormalized(buffer, key);
    buffer += '=';
    AppendNormalized(buffer, value);
    buffer += "\r\n";
    return;
  }
  if (!buffer.empty()) {
    buffer += '&';
  }
  EncodeStringAsFormData(buffer, key, mode);
  buffer += '=';
  EncodeStringAsFormData(buffer, value, mode);
}

void EncodeStringAsFormData(std::string& buffer,
                            std::string_view string,
                            Mode mode) {
  // Same safe characters as Netscape for compatibility.
  static constexpr std::string_view kSafeCharacters = "-._*";

  // http://www.w3.org/TR/html4/interact/forms.html#h-17.13.4.1
  const size_t length = string.length();
  for (size_t i = 0; i < length; ++i) {
    const unsigned char c = string[i];
    if (base::IsAsciiAlphaNumeric(c) ||
        (c != '\0' && kSafeCharacters.find(c) != std::string_view::npos)) {
      buffer += static_cast<char>(c);
    } else if (c == ' ') {
      buffer += '+';
    } else if (mode == Mode::kNormalizeCRLF) {
      if (c == '\n' ||
          (c == '\r' && (i + 1 >= length || string[i + 1] != '\n'))) {
        buffer += "%0D%0A";
      } else if (c != '\r') {
        AppendPercentEncoded(buffer, c);
      }
    } else {
      AppendPercentEncoded(buffer, c);
    }
  }
}

std::string GenerateUniqueBoundaryString() {
  // Twice as likely an 'A' or a 'B', as Blink's map has them twice.
  static constexpr std::array<uint8_t, 64> kAlphaNumericEncodingMap = {
      0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B,
      0x4C, 0x4D, 0x4E, 0x4F, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56,
      0x57, 0x58, 0x59, 0x5A, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67,
      0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70, 0x71, 0x72,
      0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x30, 0x31, 0x32,
      0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x41, 0x42};
  std::array<uint8_t, 16> random_bytes;
  base::RandBytes(random_bytes);
  std::string boundary = "----WebKitFormBoundary";
  for (const uint8_t c : random_bytes) {
    boundary += static_cast<char>(kAlphaNumericEncodingMap[c & 0x3F]);
  }
  return boundary;
}

void AddBoundaryToMultiPartHeader(std::string& buffer,
                                  std::string_view boundary,
                                  bool is_last_boundary) {
  base::StrAppend(&buffer, {"--", boundary});
  if (is_last_boundary) {
    buffer += "--";
  }
  buffer += "\r\n";
}

void BeginMultiPartHeader(std::string& buffer,
                          std::string_view boundary,
                          std::string_view name) {
  AddBoundaryToMultiPartHeader(buffer, boundary);
  buffer += "Content-Disposition: form-data; name=\"";
  AppendQuotedString(buffer, name, Mode::kNormalizeCRLF);
  buffer += '"';
}

void AddFilenameToMultiPartHeader(std::string& buffer,
                                  std::string_view filename) {
  buffer += "; filename=\"";
  AppendQuotedString(buffer, filename, Mode::kDoNotNormalizeCRLF);
  buffer += '"';
}

void AddContentTypeToMultiPartHeader(std::string& buffer,
                                     std::string_view mime_type) {
  base::StrAppend(&buffer, {"\r\nContent-Type: ", mime_type});
}

void FinishMultiPartHeader(std::string& buffer) {
  buffer += "\r\n\r\n";
}

}  // namespace mitto::form_data_encoder
