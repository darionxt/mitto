// Copyright (C) 2010 Google Inc.  All rights reserved.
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

#include "mitto/dom/file_reader_sync.h"

#include <string_view>

#include "base/containers/span.h"
#include "base/strings/string_view_util.h"
#include "mitto/bindings/v8_file_reader_sync.h"
#include "mitto/dom/blob.h"
#include "mitto/dom/file_reader_loader.h"
#include "mitto/dom/stream_chunks.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

std::string_view BytesOf(const Blob& blob) {
  return base::as_string_view(blob.GetBlobDataHandle()->Bytes());
}

}  // namespace

// static
FileReaderSync* FileReaderSync::Create() {
  return bindings::MakeGarbageCollected<FileReaderSync>();
}

FileReaderSync::FileReaderSync() = default;
FileReaderSync::~FileReaderSync() = default;

const bindings::WrapperTypeInfo* FileReaderSync::GetWrapperTypeInfo() const {
  return &bindings::V8FileReaderSync::kWrapperTypeInfo;
}

v8::Local<v8::ArrayBuffer> FileReaderSync::ReadAsArrayBuffer(
    Blob* blob,
    bindings::ExceptionState& exception_state) {
  return NewArrayBuffer(v8::Isolate::GetCurrent(),
                        blob->GetBlobDataHandle()->Bytes());
}

std::u16string FileReaderSync::ReadAsBinaryString(
    Blob* blob,
    bindings::ExceptionState& exception_state) {
  return FileReaderResultAsString(BytesOf(*blob),
                                  FileReadType::kReadAsBinaryString,
                                  std::u16string(), std::string_view());
}

std::u16string FileReaderSync::ReadAsText(
    Blob* blob,
    const std::optional<std::u16string>& label,
    bindings::ExceptionState& exception_state) {
  return FileReaderResultAsString(BytesOf(*blob), FileReadType::kReadAsText,
                                  label.value_or(std::u16string()),
                                  std::string_view());
}

std::u16string FileReaderSync::ReadAsDataURL(
    Blob* blob,
    bindings::ExceptionState& exception_state) {
  return FileReaderResultAsString(BytesOf(*blob), FileReadType::kReadAsDataURL,
                                  std::u16string(),
                                  blob->GetBlobDataHandle()->GetType());
}

}  // namespace mitto
