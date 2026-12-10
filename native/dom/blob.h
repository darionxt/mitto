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
// The File API's Blob, as Blink's: an immutable run of bytes with a type, made
// from strings, buffers and other blobs, that slices, streams and reads as
// text, an ArrayBuffer or bytes. Its bytes are a BlobDataHandle, which every
// Blob made from it, and every copy that a message or a worker gets, shares.
//
// Upstream: third_party/blink/renderer/core/fileapi/blob.h
// Upstream: third_party/blink/renderer/core/fileapi/blob.cc

#ifndef MITTO_DOM_BLOB_H_
#define MITTO_DOM_BLOB_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/blob_data.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class ReadableStream;

class Blob : public bindings::ScriptWrappable {
 public:
  // `new Blob(blobParts, options)`.
  static Blob* Create(
      const std::optional<std::vector<
          bindings::ArrayBufferOrArrayBufferViewOrBlobOrUSVString>>& blob_parts,
      const bindings::BlobPropertyBag& options);
  // One of the bytes of `handle`.
  static Blob* Create(scoped_refptr<BlobDataHandle> handle);
  // One of `bytes`, of `content_type`, as Blink's Blob::Create(data, type).
  static Blob* Create(base::span<const uint8_t> bytes,
                      std::string_view content_type);
  // The one a Known Gap gives: empty, of no type.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  explicit Blob(scoped_refptr<BlobDataHandle> handle);
  ~Blob() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  uint64_t Size() const;
  std::u16string Type() const;
  Blob* Slice(int64_t start,
              int64_t end,
              const std::u16string& content_type,
              bindings::ExceptionState& exception_state) const;
  ReadableStream* Stream() const;
  ReadableStream* TextStream(bindings::ExceptionState& exception_state) const;
  v8::Local<v8::Promise> Text();
  v8::Local<v8::Promise> ArrayBuffer();
  v8::Local<v8::Promise> Bytes();

  const scoped_refptr<BlobDataHandle>& GetBlobDataHandle() const {
    return blob_data_handle_;
  }
  virtual bool IsFile() const;
  // Adds all of its bytes to `blob_data`.
  void AppendTo(BlobData& blob_data) const;

  // A type as Blink's NormalizeType() keeps it: in lowercase, or empty if it
  // is longer than 65,535 characters or has any that are not printable ASCII.
  static std::string NormalizeType(std::u16string_view type);
  // Fills `blob_data` with `parts`, as Blink's PopulateBlobData() does.
  static void PopulateBlobData(
      BlobData& blob_data,
      const std::vector<
          bindings::ArrayBufferOrArrayBufferViewOrBlobOrUSVString>& parts,
      bool normalize_line_endings_to_native);
  // Where a slice of a blob of `size` starts and ends, as Blink's
  // ClampSliceOffsets() works them out: a negative offset counts from the
  // end, and both are clamped to the blob.
  static void ClampSliceOffsets(uint64_t size, int64_t& start, int64_t& end);

 private:
  const scoped_refptr<BlobDataHandle> blob_data_handle_;
};

}  // namespace mitto

#endif  // MITTO_DOM_BLOB_H_
