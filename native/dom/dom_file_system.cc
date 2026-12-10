// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Copyright 2012 The Chromium Authors
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/dom_file_system.h"

#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_dom_file_system.h"
#include "mitto/dom/directory_entry.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace mitto {

namespace {

// storage::GetIdentifierFromOrigin(): the scheme, the host, with an IPv6
// address's colons as underscores, and the port, 0 for the scheme's default,
// each after an underscore.
std::string IdentifierOf(const url::Origin& origin) {
  const GURL url = origin.GetURL();
  if (url.SchemeIsFile()) {
    return "file__0";
  }
  std::string host = url.GetHost();
  if (host.size() >= 5 && host.front() == '[' && host.back() == ']') {
    base::ReplaceChars(host, ":", "_", &host);
  }
  const int port = url.IntPort();
  return base::StrCat(
      {url.GetScheme(), "_", host, "_",
       base::NumberToString(port == url::PORT_UNSPECIFIED ? 0 : port)});
}

}  // namespace

// static
DOMFileSystem* DOMFileSystem::Create(const url::Origin& origin, Type type) {
  return bindings::MakeGarbageCollected<DOMFileSystem>(origin, type);
}

// storage::GetFileSystemName() and GetFileSystemRootURI(), as the browser
// gives them for the origin.
DOMFileSystem::DOMFileSystem(const url::Origin& origin, Type type)
    : name_(base::UTF8ToUTF16(base::StrCat(
          {IdentifierOf(origin), ":",
           type == Type::kTemporary ? "Temporary" : "Persistent"}))),
      root_url_(base::UTF8ToUTF16(base::StrCat(
          {"filesystem:", origin.GetURL().GetWithEmptyPath().spec(),
           type == Type::kTemporary ? "temporary" : "persistent", "/"}))),
      root_(DirectoryEntry::Create(this, u"/")) {}

DOMFileSystem::~DOMFileSystem() = default;

const bindings::WrapperTypeInfo* DOMFileSystem::GetWrapperTypeInfo() const {
  return &bindings::V8DOMFileSystem::kWrapperTypeInfo;
}

void DOMFileSystem::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(root_);
}

std::u16string DOMFileSystem::UrlOf(const std::u16string& full_path) const {
  // The path after its leading slash. Only the root entry exists, since
  // making the others is a Known Gap, so no path needs the escapes that
  // EncodeWithUrlEscapeSequences() would add.
  return root_url_ + full_path.substr(1);
}

}  // namespace mitto
