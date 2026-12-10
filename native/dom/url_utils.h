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
// The parts of a URL that a page reads and sets on a URL object and on a
// link's href, as Blink's UrlUtilsReadOnly and UrlUtils read and set them: each
// setter changes its part of the URL that Url() gives, and gives the result to
// SetUrl() where Blink does.
//
// Upstream: third_party/blink/renderer/core/url/url_utils.h
// Upstream: third_party/blink/renderer/core/url/url_utils.cc
// Upstream: third_party/blink/renderer/core/url/url_utils_read_only.h
// Upstream: third_party/blink/renderer/core/url/url_utils_read_only.cc

#ifndef MITTO_DOM_URL_UTILS_H_
#define MITTO_DOM_URL_UTILS_H_

#include <string>

namespace mitto {

class ResolvedURL;

class UrlUtils {
 public:
  UrlUtils(const UrlUtils&) = delete;
  UrlUtils& operator=(const UrlUtils&) = delete;

  // The URL's string, or for none what Input() gives.
  std::u16string Href() const;
  std::u16string Origin() const;
  std::u16string Protocol() const;
  void SetProtocol(const std::u16string& value);
  std::u16string Username() const;
  void SetUsername(const std::u16string& value);
  std::u16string Password() const;
  void SetPassword(const std::u16string& value);
  std::u16string Host() const;
  void SetHost(const std::u16string& value);
  std::u16string Hostname() const;
  void SetHostname(const std::u16string& value);
  std::u16string Port() const;
  void SetPort(const std::u16string& value);
  std::u16string Pathname() const;
  void SetPathname(const std::u16string& value);
  std::u16string Search() const;
  void SetSearch(const std::u16string& value);
  std::u16string Hash() const;
  void SetHash(const std::u16string& value);

 protected:
  UrlUtils() = default;
  virtual ~UrlUtils() = default;

  // The URL, or the null URL for none.
  virtual ResolvedURL Url() const = 0;
  virtual void SetUrl(const ResolvedURL& url) = 0;
  // What Href() gives for no URL, such as the href attribute that did not
  // resolve.
  virtual std::u16string Input() const = 0;

  // What search's setter does, which a URL object follows with its search
  // parameters.
  void SetSearchInternal(const std::u16string& value);
};

}  // namespace mitto

#endif  // MITTO_DOM_URL_UTILS_H_
