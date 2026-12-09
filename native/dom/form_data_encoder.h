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
//
// How a form's entry list and a FormData become bytes, as Blink's
// FormDataEncoder writes them: the encoding that a form's accept-charset
// names; an application/x-www-form-urlencoded or text/plain name and value
// already in that encoding; and the pieces of a multipart/form-data body, a
// boundary of 16 random characters after "----WebKitFormBoundary", and the
// header of each part, with its name and file name quoted and their quotes and
// line breaks percent-encoded.
//
// Upstream: third_party/blink/renderer/platform/network/form_data_encoder.cc

#ifndef MITTO_DOM_FORM_DATA_ENCODER_H_
#define MITTO_DOM_FORM_DATA_ENCODER_H_

#include <string>
#include <string_view>

namespace mitto::form_data_encoder {

// FormDataEncoder's Mode: whether a line break becomes CR LF.
enum class Mode {
  kNormalizeCRLF,
  kDoNotNormalizeCRLF,
};

// EncodedFormData::EncodingType of a body that is not multipart.
enum class EncodingType {
  kFormUrlEncoded,
  kTextPlain,
};

// EncodingFromAcceptCharset(): the canonical name of the first encoding that
// a label of `accept_charset`, split at spaces and commas, names, or else
// `fallback_encoding`.
std::string EncodingFromAcceptCharset(std::u16string_view accept_charset,
                                      std::string_view fallback_encoding);

// AddKeyValuePairAsFormData(): `key` and `value`, in the form's encoding
// already, appended to `buffer` as a text/plain line, or as a pair of an
// application/x-www-form-urlencoded body, after an ampersand if `buffer` holds
// one already.
void AddKeyValuePairAsFormData(std::string& buffer,
                               std::string_view key,
                               std::string_view value,
                               EncodingType encoding_type,
                               Mode mode = Mode::kNormalizeCRLF);
// EncodeStringAsFormData(): `string` escaped as an
// application/x-www-form-urlencoded name or value: letters, digits and "-._*"
// as they are, a space as "+", and each other byte as "%XX".
void EncodeStringAsFormData(std::string& buffer,
                            std::string_view string,
                            Mode mode);

std::string GenerateUniqueBoundaryString();

// "--boundary" and a line break, with "--" before the line break for the last.
void AddBoundaryToMultiPartHeader(std::string& buffer,
                                  std::string_view boundary,
                                  bool is_last_boundary = false);
// A boundary, and a part's Content-Disposition with `name`, in the FormData's
// encoding already.
void BeginMultiPartHeader(std::string& buffer,
                          std::string_view boundary,
                          std::string_view name);
// The part's file name, in the FormData's encoding already.
void AddFilenameToMultiPartHeader(std::string& buffer,
                                  std::string_view filename);
void AddContentTypeToMultiPartHeader(std::string& buffer,
                                     std::string_view mime_type);
// The empty line after a part's header.
void FinishMultiPartHeader(std::string& buffer);

}  // namespace mitto::form_data_encoder

#endif  // MITTO_DOM_FORM_DATA_ENCODER_H_
