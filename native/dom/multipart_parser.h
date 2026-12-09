// Copyright 2016 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The parser of a multipart/form-data body that formData() reads, as Blink's
// MultipartParser: it takes the body in pieces and tells its client of each
// part's header fields, of the part's bytes as they come, and of each part's
// end. A part's header fields are those that //net would parse, of which the
// client hears Content-Disposition and Content-Type.
//
// Upstream: third_party/blink/renderer/core/fetch/multipart_parser.h
// Upstream: third_party/blink/renderer/core/fetch/multipart_parser.cc
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc
// Upstream: net/http/http_util.cc
// Upstream: net/http/http_response_headers.cc

#ifndef MITTO_DOM_MULTIPART_PARSER_H_
#define MITTO_DOM_MULTIPART_PARSER_H_

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// The header fields of a part that the client reads, each the first value
// that //net gives for its name, as Blink's HTTPHeaderMap::Add() keeps only
// the first: of the first line of the name, up to a comma outside quotes. A
// value that is not UTF-8 is null, as Blink's String::FromUtf8() gives it.
class MultipartPartHeaders {
 public:
  MultipartPartHeaders();
  MultipartPartHeaders(const MultipartPartHeaders&);
  MultipartPartHeaders& operator=(const MultipartPartHeaders&);
  ~MultipartPartHeaders();

  const std::optional<std::u16string>& content_disposition() const {
    return content_disposition_.value;
  }
  const std::optional<std::u16string>& content_type() const {
    return content_type_.value;
  }

  // Parses a part's header fields, with the empty line that ends them.
  static MultipartPartHeaders Parse(std::string_view text);

 private:
  struct Field {
    Field();
    Field(const Field&);
    Field& operator=(const Field&);
    ~Field();

    bool present = false;
    std::optional<std::u16string> value;

    void Add(std::optional<std::u16string> added);
  };

  Field content_disposition_;
  Field content_type_;
};

class MultipartParser final : public cppgc::GarbageCollected<MultipartParser> {
 public:
  class Client : public cppgc::GarbageCollectedMixin {
   public:
    virtual ~Client() = default;
    // The header fields of a part.
    virtual void PartHeaderFieldsInMultipartReceived(
        const MultipartPartHeaders& header_fields) = 0;
    // Some of a part's bytes, which are never empty, zero or more times for
    // each part.
    virtual void PartDataInMultipartReceived(base::span<const char> bytes) = 0;
    // The end of a part's bytes.
    virtual void PartDataInMultipartFullyReceived() = 0;

    void Trace(cppgc::Visitor* visitor) const override {}
  };

  MultipartParser(std::string boundary, Client* client);
  MultipartParser(const MultipartParser&) = delete;
  MultipartParser& operator=(const MultipartParser&) = delete;
  ~MultipartParser();

  // False if `bytes` do not keep to the grammar, or the client cancelled.
  bool AppendData(base::span<const char> bytes);
  void Cancel();
  // Whether the body ended after a close delimiter.
  bool Finish();

  bool IsCancelled() const { return state_ == State::kCancelled; }

  void Trace(cppgc::Visitor* visitor) const;

 private:
  class Matcher {
   public:
    Matcher();
    Matcher(base::span<const char> match_data, size_t num_matched_bytes);

    bool Match(char value) {
      if (value != match_data_[num_matched_bytes_]) {
        return false;
      }
      ++num_matched_bytes_;
      return true;
    }
    bool Match(base::span<const char> data);
    bool IsMatchComplete() const {
      return num_matched_bytes_ == match_data_.size();
    }
    size_t NumMatchedBytes() const { return num_matched_bytes_; }
    void SetNumMatchedBytes(size_t num_matched_bytes);
    base::span<const char> MatchedData() const {
      return match_data_.first(num_matched_bytes_);
    }

   private:
    base::span<const char> match_data_;
    size_t num_matched_bytes_ = 0u;
  };

  enum class State {
    kParsingPreamble,
    kParsingDelimiterSuffix,
    kParsingPartHeaderFields,
    kParsingPartOctets,
    kParsingDelimiterOrCloseDelimiterSuffix,
    kParsingCloseDelimiterSuffix,
    kParsingEpilogue,
    kCancelled,
    kFinished,
  };

  Matcher CloseDelimiterSuffixMatcher() const;
  Matcher DelimiterMatcher(size_t num_already_matched_bytes = 0u) const;
  Matcher DelimiterSuffixMatcher() const;

  void ParseDataAndDelimiter(base::span<const char>& bytes);
  void ParseDelimiter(base::span<const char>& bytes);
  std::optional<MultipartPartHeaders> ParseHeaderFields(
      base::span<const char>& bytes);
  void ParseTransportPadding(base::span<const char>& bytes) const;

  Matcher matcher_;
  // The start of a header block that comes in pieces.
  std::vector<char> buffered_header_bytes_;
  // What LocateEndOfAdditionalHeaders()'s scan carries from one piece to the
  // next, so that each byte is scanned once.
  char header_scan_last_c_ = '\n';
  bool header_scan_was_lf_ = true;
  const cppgc::Member<Client> client_;
  // "\r\n--" and the boundary.
  const std::string delimiter_;
  State state_ = State::kParsingPreamble;
};

}  // namespace mitto

#endif  // MITTO_DOM_MULTIPART_PARSER_H_
