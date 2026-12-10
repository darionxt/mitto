// Copyright (C) 2013 Google, Inc. All Rights Reserved.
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
//
// A token of the HTML Standard's tokenizer, which the tree builder consumes:
// https://html.spec.whatwg.org/multipage/parsing.html#tokenization
// It holds what Blink's HTMLToken holds, processing instructions included.
//
// Upstream: third_party/blink/renderer/core/html/parser/html_token.h

#ifndef MITTO_HTML_HTML_TOKEN_H_
#define MITTO_HTML_HTML_TOKEN_H_

#include <optional>
#include <string>
#include <vector>

namespace mitto {

struct HtmlAttribute {
  friend bool operator==(const HtmlAttribute&, const HtmlAttribute&) = default;

  std::u16string name;
  std::u16string value;
};

struct HtmlToken {
  enum class Type {
    kUninitialized,
    kDoctype,
    kStartTag,
    kEndTag,
    kComment,
    kCharacter,
    // <?target data>.
    kProcessingInstruction,
    kEndOfFile,
  };

  HtmlToken();
  HtmlToken(const HtmlToken&);
  HtmlToken(HtmlToken&&);
  HtmlToken& operator=(const HtmlToken&);
  HtmlToken& operator=(HtmlToken&&);
  ~HtmlToken();

  friend bool operator==(const HtmlToken&, const HtmlToken&) = default;

  Type type = Type::kUninitialized;

  // A tag's name, a DOCTYPE's name or a processing instruction's target.
  std::u16string name;
  // Whether a DOCTYPE has no name at all, as <!DOCTYPE> has not.
  bool name_missing = false;

  // A comment's, a processing instruction's or a run of characters' data.
  std::u16string data;

  // A tag's attributes, in the order of the input. A start tag has no two of
  // the same name: the tokenizer keeps the first, and says that it dropped
  // one, which keeps the element's nonce from counting.
  std::vector<HtmlAttribute> attributes;
  bool has_duplicate_attribute = false;
  bool self_closing = false;

  // A DOCTYPE's identifiers, missing unless it gives them, and its
  // force-quirks flag.
  std::optional<std::u16string> public_identifier;
  std::optional<std::u16string> system_identifier;
  bool force_quirks = false;
};

}  // namespace mitto

#endif  // MITTO_HTML_HTML_TOKEN_H_
