// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The indexedDB of a window or a worker, IndexedDB's IDBFactory, as Blink's:
// open() and deleteDatabase() make a request that the Session answers,
// databases() lists the databases of the context's storage key, and cmp()
// compares two keys. A context whose origin may not reach IndexedDB, which has
// no IndexedDbHost, gets Chrome's SecurityError from each but cmp().
//
// Chrome asks its content settings once whether a frame may use IndexedDB,
// before the first open; a Page's profile allows it, so each call goes to the
// Session at once.
//
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_factory.h
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_factory.cc
// Upstream: third_party/blink/renderer/modules/indexeddb/global_indexed_db.cc

#ifndef MITTO_DOM_IDB_FACTORY_H_
#define MITTO_DOM_IDB_FACTORY_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class IDBOpenDBRequest;
class IndexedDbHost;
class ExecutionContext;
class StorageBucket;

class IDBFactory final : public bindings::ScriptWrappable {
 public:
  explicit IDBFactory(ExecutionContext* execution_context);
  // The factory of `bucket`'s databases, which StorageBucket's indexedDB gives.
  IDBFactory(ExecutionContext* execution_context, StorageBucket* bucket);
  ~IDBFactory() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  IDBOpenDBRequest* Open(const std::u16string& name,
                         std::optional<uint64_t> version,
                         bindings::ExceptionState& exception_state);
  IDBOpenDBRequest* DeleteDatabase(const std::u16string& name,
                                   bindings::ExceptionState& exception_state);
  int16_t Cmp(v8::Local<v8::Value> first,
              v8::Local<v8::Value> second,
              bindings::ExceptionState& exception_state);
  // databases().
  v8::Local<v8::Promise> GetDatabaseInfo(
      bindings::ExceptionState& exception_state);

 private:
  // GetValidContext(): the context, while it is there, or null.
  ExecutionContext* ValidContext() const;
  IDBOpenDBRequest* OpenInternal(const std::u16string& name,
                                 int64_t version,
                                 bindings::ExceptionState& exception_state);

  // The number of the bucket that each of its calls names, 0 for the default.
  uint64_t BucketNumber() const;

  const cppgc::WeakMember<ExecutionContext> execution_context_;
  // Kept for as long as the factory is, since its number names the bucket.
  const cppgc::Member<StorageBucket> bucket_;
};

}  // namespace mitto

#endif  // MITTO_DOM_IDB_FACTORY_H_
