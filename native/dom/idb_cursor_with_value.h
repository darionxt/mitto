// Copyright (C) 2011 Google Inc. All rights reserved.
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
// IndexedDB's IDBCursorWithValue, as Blink's: the cursor that openCursor()
// makes, which has its record's value too. Its value attribute lives in
// IDBCursor, as Blink keeps it, so that the cursor's code stays in one place.
//
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_cursor_with_value.h
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_cursor_with_value.cc

#ifndef MITTO_DOM_IDB_CURSOR_WITH_VALUE_H_
#define MITTO_DOM_IDB_CURSOR_WITH_VALUE_H_

#include <stdint.h>

#include "mitto/dom/idb_cursor.h"
#include "mitto/indexed_db_messages.h"

namespace mitto {

class IDBIndex;
class IDBObjectStore;
class IDBRequest;
class IDBTransaction;

class IDBCursorWithValue final : public IDBCursor {
 public:
  IDBCursorWithValue(uint64_t cursor,
                     IndexedDbCursorDirection direction,
                     IDBRequest* request,
                     IDBObjectStore* source_object_store,
                     IDBIndex* source_index,
                     IDBTransaction* transaction);
  ~IDBCursorWithValue() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  bool IsKeyCursor() const override;
  bool IsCursorWithValue() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_IDB_CURSOR_WITH_VALUE_H_
