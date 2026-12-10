// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2012 Motorola Mobility Inc.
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// The URL Standard's URL, as Blink's URL has it: a URL that parses as Blink's
// KURL parses it, each part of it read and set as a link's are (UrlUtils), and
// its URLSearchParams kept in step with its query, and the File API's
// createObjectURL() and revokeObjectURL() (public_url_manager.h).
//
// Upstream: third_party/blink/renderer/core/url/url.h
// Upstream: third_party/blink/renderer/core/url/url.cc
// Upstream: third_party/blink/renderer/core/fileapi/url_file_api.cc
// Upstream: third_party/blink/renderer/modules/mediasource/url_media_source.cc

#ifndef MITTO_DOM_URL_H_
#define MITTO_DOM_URL_H_

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/resolved_url.h"
#include "mitto/dom/url_utils.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Blob;
class MediaSource;
class URLSearchParams;

class URL final : public bindings::ScriptWrappable, public UrlUtils {
 public:
  // `new URL(url, base)`, which throws a TypeError for a base or a URL that
  // does not parse.
  static URL* Create(const std::u16string& url,
                     const std::optional<std::u16string>& base,
                     bindings::ExceptionState& exception_state);
  // URL.parse(), null where the constructor would throw.
  static URL* Parse(const std::u16string& url,
                    const std::optional<std::u16string>& base);
  static bool CanParse(const std::u16string& url,
                       const std::optional<std::u16string>& base);
  // A new blob: URL for `blob`, or for `source`, which names nothing a Page
  // loads, since playing media stays out; empty in a context that has gone.
  static std::u16string CreateObjectURL(
      Blob* blob,
      bindings::ExceptionState& exception_state);
  static std::u16string CreateObjectURL(MediaSource* source);
  static void RevokeObjectURL(const std::u16string& url);

  explicit URL(const ResolvedURL& url);
  ~URL() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface that UrlUtils does not have.
  void SetHref(const std::u16string& value,
               bindings::ExceptionState& exception_state);
  void SetSearch(const std::u16string& value);
  URLSearchParams* SearchParams();
  std::u16string ToJSON() const { return Href(); }

  // Whether the URL's search parameters are being set from its query, during
  // which they do not write themselves back.
  bool IsInUpdate() const { return is_in_update_; }

 private:
  friend class URLSearchParams;

  // UrlUtils's.
  ResolvedURL Url() const override;
  void SetUrl(const ResolvedURL& url) override;
  std::u16string Input() const override;

  // The search parameters, if any, take the URL's query again.
  void Update();
  void UpdateSearchParams(std::u16string_view query);

  ResolvedURL url_;
  // Blink's is weak, as the wrapper keeps the object that searchParams gave.
  // This holds it, which nothing tells apart.
  cppgc::Member<URLSearchParams> search_params_;
  bool is_in_update_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_URL_H_
