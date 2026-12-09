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
//
// The File and Directory Entries API's DOMFileSystem, which
// webkitRequestFileSystem() gives its success callback: the file system of the
// document's origin, by Chrome's name for it, and its root directory.
//
// Upstream: third_party/blink/renderer/modules/filesystem/dom_file_system.cc
// Upstream: third_party/blink/renderer/modules/filesystem/dom_file_system_base.cc
// Upstream: storage/common/file_system/file_system_util.cc
// Upstream: storage/common/database/database_identifier.cc

#ifndef MITTO_DOM_DOM_FILE_SYSTEM_H_
#define MITTO_DOM_DOM_FILE_SYSTEM_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "url/origin.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DirectoryEntry;

class DOMFileSystem final : public bindings::ScriptWrappable {
 public:
  // The two kinds of file system that a page can ask for, as
  // mojom::FileSystemType numbers them.
  enum class Type { kTemporary = 0, kPersistent = 1 };

  // The file system of `type` of the non-opaque `origin`.
  static DOMFileSystem* Create(const url::Origin& origin, Type type);

  DOMFileSystem(const url::Origin& origin, Type type);
  ~DOMFileSystem() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Name() const { return name_; }
  DirectoryEntry* Root() const { return root_.Get(); }

  // The URL of the entry at `full_path`, which starts with "/", as
  // DOMFileSystemBase::CreateFileSystemURL() writes it.
  std::u16string UrlOf(const std::u16string& full_path) const;

 private:
  const std::u16string name_;
  // The browser's root URL of the file system, such as
  // "filesystem:https://example.com/temporary/".
  const std::u16string root_url_;
  cppgc::Member<DirectoryEntry> root_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOM_FILE_SYSTEM_H_
