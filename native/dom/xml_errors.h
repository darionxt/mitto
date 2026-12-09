// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. AND ITS CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL GOOGLE INC.
// OR ITS CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The errors of an XML parse and the block that shows them, as Blink's
// XMLErrors has them: each error, warning or fatal error with its line and
// column, up to 25 that are not fatal, and the parsererror element that goes
// first in the document once the parser has stopped on an error.
//
// Upstream: third_party/blink/renderer/core/xml/parser/xml_errors.h
// Upstream: third_party/blink/renderer/core/xml/parser/xml_errors.cc

#ifndef MITTO_DOM_XML_ERRORS_H_
#define MITTO_DOM_XML_ERRORS_H_

#include <string>
#include <string_view>

#include "mitto/dom/markup_position.h"

namespace mitto {

class Document;

class XmlErrors {
 public:
  enum class Type {
    kWarning,
    kNonFatal,
    kFatal,
  };

  XmlErrors() = default;

  // An error at a zero-based position, which the message gives one-based.
  void HandleError(Type type, std::string_view message, MarkupPosition where);

  // InsertErrorMessageBlock(): the parsererror element with the errors, first
  // in the document element, or in a body that an HTML element puts the
  // document's own element in when that is an SVG element or missing.
  void InsertErrorMessageBlock(Document& document) const;

 private:
  int error_count_ = 0;
  // TextPosition::BelowRangePosition(), which no error has.
  MarkupPosition last_error_position_{-2, -2};
  std::u16string error_messages_;
};

// MatchesXHTMLSubsetDTD(): whether a doctype's public identifier names one of
// the XHTML DTDs whose entities the HTML Standard has an XML parser know.
// Upstream: third_party/blink/renderer/core/xml/parser/xhtml_subset.cc
bool MatchesXhtmlSubsetDtd(std::u16string_view public_id);

}  // namespace mitto

#endif  // MITTO_DOM_XML_ERRORS_H_
