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

#include "mitto/dom/entry.h"

#include "mitto/bindings/v8_entry.h"
#include "mitto/dom/dom_file_system.h"

namespace mitto {

Entry::Entry(DOMFileSystem* file_system, const std::u16string& full_path)
    : file_system_(file_system), full_path_(full_path) {}

Entry::~Entry() = default;

const bindings::WrapperTypeInfo* Entry::GetWrapperTypeInfo() const {
  return &bindings::V8Entry::kWrapperTypeInfo;
}

void Entry::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(file_system_);
}

bool Entry::IsFile() const {
  return false;
}

bool Entry::IsDirectory() const {
  return false;
}

// DOMFilePath::GetName(): what follows the last slash, so "" for the root.
std::u16string Entry::Name() const {
  const size_t slash = full_path_.rfind(u'/');
  return slash == std::u16string::npos ? full_path_
                                       : full_path_.substr(slash + 1);
}

std::u16string Entry::ToURL() const {
  return file_system_->UrlOf(full_path_);
}

}  // namespace mitto
