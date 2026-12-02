// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
// Upstream: third_party/blink/renderer/core/fileapi/file_list.cc

#include "mitto/dom/file_list.h"

#include "mitto/bindings/v8_file_list.h"
#include "mitto/dom/file.h"

namespace mitto {

FileList::FileList() = default;

FileList::~FileList() = default;

// static
bindings::ScriptWrappable* FileList::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<FileList>(
      info, bindings::V8FileList::kWrapperTypeInfo);
}

const bindings::WrapperTypeInfo* FileList::GetWrapperTypeInfo() const {
  return &bindings::V8FileList::kWrapperTypeInfo;
}

void FileList::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(files_);
  bindings::ScriptWrappable::Trace(visitor);
}

File* FileList::Item(uint32_t index) const {
  if (index >= files_.size()) {
    return nullptr;
  }
  return files_[index];
}

}  // namespace mitto
