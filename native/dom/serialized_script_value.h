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
// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A value as the HTML Standard's StructuredSerialize() writes it, which
// StructuredDeserialize() reads back as a copy: what Blink's
// SerializedScriptValue holds. It is V8's own serializer, as Blink's is
// beneath it, inside Blink's envelope, with the objects of the Runtime's that
// Blink copies or transfers: transferred ArrayBuffers, MessagePorts and
// streams, Blobs and Files, the geometry interfaces' points, rectangles,
// quads and matrices, DOMException and QuotaExceededError, WebAssembly
// modules, and SharedArrayBuffers from a context that may post them, whose
// memory the copy shares. A transferred stream goes as Blink's does, over a
// MessagePort of its own whose other end the value carries. A Blob goes by
// the UUID of its bytes, which the value carries beside its own bytes, as
// Blink's carries the blobs' handles. An object of an interface that Blink
// copies but the Runtime has no class for, such as ImageData, comes back as
// an object of that interface with nothing behind it, as a Known Gap's. Every
// other object that wraps a C++ object is refused with Chrome's
// DataCloneError.
//
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/serialized_script_value.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/v8_script_value_serializer.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/v8_script_value_deserializer.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/trailer_reader.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/trailer_writer.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/serialization/serialization_tag.h
// Upstream: third_party/blink/renderer/bindings/modules/v8/serialization/v8_script_value_serializer_for_modules.cc
// Upstream: third_party/blink/renderer/bindings/modules/v8/serialization/v8_script_value_deserializer_for_modules.cc

#ifndef MITTO_DOM_SERIALIZED_SCRIPT_VALUE_H_
#define MITTO_DOM_SERIALIZED_SCRIPT_VALUE_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/blob_data.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-wasm.h"

namespace mitto {

class ExecutionContext;
class MessagePort;
class MessagePortChannel;
class ReadableStream;
class TransformStream;
class WritableStream;

// What a serialization transfers, as Blink's Transferables: the ArrayBuffers,
// MessagePorts and streams of a transfer list, each in the order of the list.
struct Transferables {
  Transferables();
  Transferables(const Transferables&) = delete;
  Transferables& operator=(const Transferables&) = delete;
  ~Transferables();

  std::vector<v8::Global<v8::ArrayBuffer>> array_buffers;
  std::vector<cppgc::Persistent<MessagePort>> message_ports;
  std::vector<cppgc::Persistent<ReadableStream>> readable_streams;
  std::vector<cppgc::Persistent<WritableStream>> writable_streams;
  std::vector<cppgc::Persistent<TransformStream>> transform_streams;
};

// The blobs that a value carries, by the UUIDs that its bytes name them by,
// as Blink's BlobDataHandleMap.
using BlobDataHandleMap = std::map<std::string, scoped_refptr<BlobDataHandle>>;

class SerializedScriptValue {
 public:
  // Sorts the objects of a transfer list into `transferables`, as
  // SerializedScriptValue::ExtractTransferables() does, or throws Chrome's
  // DataCloneError on the isolate for a duplicate or for an object that the
  // Runtime does not transfer, and returns false.
  static bool ExtractTransferables(
      v8::Isolate* isolate,
      const std::vector<v8::Local<v8::Object>>& transfer,
      Transferables& transferables);

  // Serializes `value`, transferring the ArrayBuffers of `transferables`,
  // which it detaches, writing its MessagePorts by their index, and
  // transferring its streams, each over a new pair of ports. Or throws on the
  // isolate and returns nullopt: a DataCloneError for what cannot be copied,
  // or what a page's getter threw.
  static std::optional<SerializedScriptValue> Serialize(
      v8::Isolate* isolate,
      v8::Local<v8::Value> value,
      Transferables* transferables = nullptr);

  // Serializes `value` as IndexedDB stores it, with Blink's
  // SerializeOptions::kForStorage: a SharedArrayBuffer or a WebAssembly
  // module throws a DataCloneError where the serializer meets it, before the
  // getters after it run.
  static std::optional<SerializedScriptValue> SerializeForStorage(
      v8::Isolate* isolate,
      v8::Local<v8::Value> value);

  // A value that went as its bytes, as Chrome's CloneableMessage carries
  // them, without the WebAssembly modules and the SharedArrayBuffers, which
  // stay in their agent cluster. One from a context of the same Page, or from
  // IndexedDB, has `blob_data_handles`, the blobs it carries, as Chrome's
  // browser hands them over. A message from another Page has none, so its
  // blobs read as empty: a Known Gap.
  static SerializedScriptValue FromWireData(
      std::vector<uint8_t> data,
      BlobDataHandleMap blob_data_handles = BlobDataHandleMap());

  SerializedScriptValue(const SerializedScriptValue&);
  SerializedScriptValue& operator=(const SerializedScriptValue&);
  SerializedScriptValue(SerializedScriptValue&&);
  SerializedScriptValue& operator=(SerializedScriptValue&&);
  ~SerializedScriptValue();

  // A new copy of the value, in the isolate's current context, with `ports`
  // for the MessagePorts it was written with, or null if it cannot be read
  // back, as Blink gives null then. The ArrayBuffers and streams it
  // transferred go to the first copy, which is the only one that a structured
  // clone or a message makes.
  v8::Local<v8::Value> Deserialize(
      v8::Isolate* isolate,
      const std::vector<MessagePort*>& ports = {}) const;

  // Whether `context` exposes the interface of each object that the value
  // holds, as SerializedScriptValue::CanDeserializeIn() says. A message whose
  // value it cannot read is an error there.
  bool CanDeserializeIn(const ExecutionContext& context) const;

  // The bytes, which another process reads with FromWireData().
  const std::vector<uint8_t>& wire_data() const { return data_; }
  // The value that another process reads, FromWireData() of the bytes and the
  // blobs that they name, which it takes from this one.
  SerializedScriptValue WireDataOnly() &&;
  // The other ends of the ports of the streams that it transferred, while no
  // copy has taken them, or null.
  const std::vector<MessagePortChannel>* stream_channels() const;
  // The blobs that the bytes name, by their UUIDs.
  const BlobDataHandleMap& blob_data_handles() const {
    return blob_data_handles_;
  }

  // Whether the value holds what only its own agent cluster can read: a
  // WebAssembly module or a SharedArrayBuffer, as
  // SerializedScriptValue::IsLockedToAgentCluster() says.
  bool IsLockedToAgentCluster() const {
    return !!wasm_modules_ || !shared_array_buffers_.empty();
  }
  // Whether only a context of its own origin may read it, as Chrome has it of
  // a WebAssembly module: SerializedScriptValue::IsOriginCheckRequired().
  bool IsOriginCheckRequired() const { return !!wasm_modules_; }

 private:
  SerializedScriptValue();

  static std::optional<SerializedScriptValue> SerializeWith(
      v8::Isolate* isolate,
      v8::Local<v8::Value> value,
      Transferables* transferables,
      bool for_storage);

  std::vector<uint8_t> data_;
  std::vector<std::shared_ptr<v8::BackingStore>> array_buffers_;
  BlobDataHandleMap blob_data_handles_;
  // The memory of the SharedArrayBuffers that the value holds, which each
  // copy shares, as Blink's shared_array_buffers_contents_.
  std::vector<std::shared_ptr<v8::BackingStore>> shared_array_buffers_;
  // None if the value holds no module. CompiledWasmModule cannot be assigned,
  // so copies share the list.
  std::shared_ptr<const std::vector<v8::CompiledWasmModule>> wasm_modules_;
  // The other ends of the ports of the streams it transferred, as Blink's
  // streams_, or none. Copies share them, and the first copy read takes them.
  struct StreamChannels;
  std::shared_ptr<StreamChannels> streams_;
};

// A serialized value that several owners share and that keeps its identity,
// such as the state of an entry of the session history, which history.state
// gives as the same object while the entry keeps it, as Blink shares a
// scoped_refptr<SerializedScriptValue>.
using SharedSerializedScriptValue = base::RefCountedData<SerializedScriptValue>;

}  // namespace mitto

#endif  // MITTO_DOM_SERIALIZED_SCRIPT_VALUE_H_
