// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2012 Intel Corporation. All rights reserved.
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
//
// A Content-Type or Content-Disposition value parsed as Blink parses it: a
// type, or a type and a subtype, then parameters, each a token and a token or
// quoted string after ";". A value whose parameters do not parse has its type
// but no parameters, and is not valid.
//
// Upstream: third_party/blink/renderer/platform/network/header_field_tokenizer.cc
// Upstream: third_party/blink/renderer/platform/network/parsed_content_header_field_parameters.cc
// Upstream: third_party/blink/renderer/platform/network/parsed_content_type.cc
// Upstream: third_party/blink/renderer/platform/network/parsed_content_disposition.cc

#ifndef MITTO_DOM_PARSED_CONTENT_TYPE_H_
#define MITTO_DOM_PARSED_CONTENT_TYPE_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mitto {

// What a parameter's value may hold: Blink's HeaderFieldTokenizer::Mode, in
// which kRelaxed takes the separators "(),/:<=>?@[\]" as token characters.
enum class HeaderFieldMode {
  kNormal,
  kRelaxed,
};

// The parameters after a type, as Blink's ParsedContentHeaderFieldParameters.
class ParsedContentParameters {
 public:
  explicit ParsedContentParameters(
      std::vector<std::pair<std::u16string, std::u16string>> parameters);
  ParsedContentParameters(const ParsedContentParameters&);
  ParsedContentParameters& operator=(const ParsedContentParameters&);
  ~ParsedContentParameters();

  // The value of the last parameter named `name`, in any case, if any.
  std::optional<std::u16string> ValueForName(std::u16string_view name) const;
  // Each name and value, in the order in which they are written.
  const std::vector<std::pair<std::u16string, std::u16string>>& Items() const {
    return parameters_;
  }

 private:
  std::vector<std::pair<std::u16string, std::u16string>> parameters_;
};

class ParsedContentType {
 public:
  explicit ParsedContentType(std::u16string_view content_type,
                             HeaderFieldMode mode = HeaderFieldMode::kNormal);
  ~ParsedContentType();

  // "type/subtype" as written, or empty if it does not parse.
  const std::u16string& MimeType() const { return mime_type_; }
  // Null for an invalid value.
  std::optional<std::u16string> ParameterValueForName(
      std::u16string_view name) const;
  // Of a valid value alone.
  const ParsedContentParameters& GetParameters() const { return *parameters_; }
  bool IsValid() const { return parameters_.has_value(); }

 private:
  std::u16string mime_type_;
  std::optional<ParsedContentParameters> parameters_;
};

class ParsedContentDisposition {
 public:
  explicit ParsedContentDisposition(
      std::u16string_view content_disposition,
      HeaderFieldMode mode = HeaderFieldMode::kNormal);
  ~ParsedContentDisposition();

  // The type as written, or null if it does not parse.
  const std::optional<std::u16string>& Type() const { return type_; }
  std::optional<std::u16string> Filename() const {
    return ParameterValueForName(u"filename");
  }
  std::optional<std::u16string> ParameterValueForName(
      std::u16string_view name) const;
  bool IsValid() const { return parameters_.has_value(); }

 private:
  std::optional<std::u16string> type_;
  std::optional<ParsedContentParameters> parameters_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PARSED_CONTENT_TYPE_H_
