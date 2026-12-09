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
//
// The File API's FileReaderSync, which a dedicated worker has, as Blink's:
// each read gives all of a Blob at once, as FileReader's would, from the bytes
// that the worker holds, where Blink waits for the browser's.
//
// Upstream: third_party/blink/renderer/core/fileapi/file_reader_sync.h
// Upstream: third_party/blink/renderer/core/fileapi/file_reader_sync.cc

#ifndef MITTO_DOM_FILE_READER_SYNC_H_
#define MITTO_DOM_FILE_READER_SYNC_H_

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Blob;

class FileReaderSync final : public bindings::ScriptWrappable {
 public:
  // `new FileReaderSync()`.
  static FileReaderSync* Create();

  FileReaderSync();
  ~FileReaderSync() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  v8::Local<v8::ArrayBuffer> ReadAsArrayBuffer(
      Blob* blob,
      bindings::ExceptionState& exception_state);
  std::u16string ReadAsBinaryString(Blob* blob,
                                    bindings::ExceptionState& exception_state);
  std::u16string ReadAsText(Blob* blob,
                            const std::optional<std::u16string>& label,
                            bindings::ExceptionState& exception_state);
  std::u16string ReadAsDataURL(Blob* blob,
                               bindings::ExceptionState& exception_state);
};

}  // namespace mitto

#endif  // MITTO_DOM_FILE_READER_SYNC_H_
