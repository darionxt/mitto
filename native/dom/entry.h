// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// The File and Directory Entries API's Entry: an entry of a file system that
// webkitRequestFileSystem() gave, with its path, name and URL. Moving,
// copying, removing it and reading its metadata are Known Gaps.
//
// Upstream: third_party/blink/renderer/modules/filesystem/entry.cc
// Upstream: third_party/blink/renderer/modules/filesystem/entry_base.cc
// Upstream: third_party/blink/renderer/modules/filesystem/dom_file_path.cc

#ifndef MITTO_DOM_ENTRY_H_
#define MITTO_DOM_ENTRY_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DOMFileSystem;

class Entry : public bindings::ScriptWrappable {
 public:
  ~Entry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  virtual bool IsFile() const;
  virtual bool IsDirectory() const;
  std::u16string Name() const;
  std::u16string FullPath() const { return full_path_; }
  DOMFileSystem* Filesystem() const { return file_system_.Get(); }
  std::u16string ToURL() const;

 protected:
  Entry(DOMFileSystem* file_system, const std::u16string& full_path);

 private:
  cppgc::Member<DOMFileSystem> file_system_;
  const std::u16string full_path_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ENTRY_H_
