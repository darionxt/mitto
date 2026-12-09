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
// IndexedDB's IDBKeyRange: a range of keys, with a lower and an upper bound,
// either of which may be absent and each of which may be open, that a page
// makes with only(), lowerBound(), upperBound() or bound(), and that the
// methods of object stores, indexes and cursors read, as a key too. A range
// travels to the Session as an IndexedDbKeyRange, in which an absent bound is
// None, and so does no range, with both bounds None and closed.
//
// Blink keeps one key for both bounds of a range of one key; this keeps both.
//
// Upstream: third_party/blink/renderer/modules/indexeddb/idb_key_range.cc

#ifndef MITTO_DOM_IDB_KEY_RANGE_H_
#define MITTO_DOM_IDB_KEY_RANGE_H_

#include <optional>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/indexed_db_key.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class IDBKeyRange final : public bindings::ScriptWrappable {
 public:
  // A range of `range`'s bounds, each of which is valid, or None for one that
  // is absent, which is open.
  explicit IDBKeyRange(IndexedDbKeyRange range);
  ~IDBKeyRange() override;

  // Blink's FromScriptValue(): the range of `value` into `*range`: nullopt for
  // null or undefined, a range's own, or the range of the one key that the
  // value converts to, or Chrome's DataError for a value that does not convert
  // to a valid key. Returns false if anything threw.
  static bool FromScriptValue(v8::Isolate* isolate,
                              v8::Local<v8::Value> value,
                              bindings::ExceptionState& exception_state,
                              std::optional<IndexedDbKeyRange>* range);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The range, as it travels to the Session.
  const IndexedDbKeyRange& Range() const { return range_; }

  // The members of the interface.
  v8::Local<v8::Value> LowerValue() const;
  v8::Local<v8::Value> UpperValue() const;
  bool LowerOpen() const { return range_.lower_open; }
  bool UpperOpen() const { return range_.upper_open; }
  static IDBKeyRange* Only(v8::Local<v8::Value> value,
                           bindings::ExceptionState& exception_state);
  static IDBKeyRange* LowerBound(v8::Local<v8::Value> bound,
                                 bool open,
                                 bindings::ExceptionState& exception_state);
  static IDBKeyRange* UpperBound(v8::Local<v8::Value> bound,
                                 bool open,
                                 bindings::ExceptionState& exception_state);
  static IDBKeyRange* Bound(v8::Local<v8::Value> lower,
                            v8::Local<v8::Value> upper,
                            bool lower_open,
                            bool upper_open,
                            bindings::ExceptionState& exception_state);
  bool Includes(v8::Local<v8::Value> key,
                bindings::ExceptionState& exception_state) const;

 private:
  const IndexedDbKeyRange range_;
};

}  // namespace mitto

#endif  // MITTO_DOM_IDB_KEY_RANGE_H_
