// Copyright (C) 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc. All rights
// reserved.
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What HTMLMediaElement::GetSupportsType() makes of a type, by way of the MIME
// type registry.
//
// Upstream: third_party/blink/renderer/core/html/media/html_media_element.cc
// Upstream: third_party/blink/renderer/platform/network/mime/mime_type_registry.cc

#include <string>
#include <string_view>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/media/content_type.h"
#include "mitto/media/type_checks.h"
#include "mitto/text/case_map.h"

namespace mitto::media {

namespace {

// ToASCIIOrEmpty() of the MIME type registry: nothing for a string with a
// character beyond ASCII.
std::string AsciiOrEmpty(std::u16string_view text) {
  return base::IsStringASCII(text) ? base::UTF16ToASCII(text) : std::string();
}

}  // namespace

SupportsType MediaElementSupportsType(std::u16string_view type,
                                      const PlatformDecoders& decoders) {
  const ContentType content_type(type);
  // Lower case by Unicode's rules, by which the Kelvin sign becomes a "k".
  const std::u16string mime_type =
      text::CaseMap("").ToLower(content_type.GetType());
  if (mime_type.empty()) {
    return SupportsType::kNotSupported;
  }

  // The codecs string is not lower-cased because MP4 values are case sensitive
  // per http://tools.ietf.org/html/rfc4281#page-7.
  return IsSupportedMediaFormat(
      AsciiOrEmpty(mime_type), SplitCodecs(AsciiOrEmpty(content_type.Codecs())),
      decoders);
}

}  // namespace mitto::media
