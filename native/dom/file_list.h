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
// The File API's FileList, as Blink's: the files that an input of type file
// holds, or that a DataTransfer's store holds, in order. A page makes none
// itself, as it has no constructor; it gets one from those, and a structured
// clone copies one.
//
// Upstream: third_party/blink/renderer/core/fileapi/file_list.h
// Upstream: third_party/blink/renderer/core/fileapi/file_list.cc

#ifndef MITTO_DOM_FILE_LIST_H_
#define MITTO_DOM_FILE_LIST_H_

#include <stdint.h>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/file.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FileList final : public bindings::ScriptWrappable {
 public:
  FileList();
  ~FileList() override;

  // An empty list, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: the file at `index`, or null past the end.
  File* Item(uint32_t index) const;
  uint32_t Length() const { return static_cast<uint32_t>(files_.size()); }

  bool IsEmpty() const { return files_.empty(); }
  void Clear() { files_.clear(); }
  void Append(File* file) { files_.push_back(file); }

 private:
  HeapVector<File> files_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FILE_LIST_H_
