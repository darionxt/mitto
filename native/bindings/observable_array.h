// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An attribute of an observable array type, such as a document's
// adoptedStyleSheets: https://webidl.spec.whatwg.org/#idl-observable-array
//
// Script sees a Proxy of an empty Array, whose traps read and change the list
// that a class derived from this one keeps.
//
// Blink's generator writes the class of each element type, with the functions
// of the attribute's owner to call for each change. Here the owner derives from
// this class, so that one set of traps serves every type.
//
// Upstream: third_party/blink/renderer/platform/bindings/observable_array.h

#ifndef MITTO_BINDINGS_OBSERVABLE_ARRAY_H_
#define MITTO_BINDINGS_OBSERVABLE_ARRAY_H_

#include <stdint.h>

#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto::bindings {

class ExceptionState;

class ObservableArray : public v8::Object::Wrappable {
 public:
  ObservableArray(const ObservableArray&) = delete;
  ObservableArray& operator=(const ObservableArray&) = delete;
  ~ObservableArray() override;

  const char* GetHumanReadableName() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The array that script sees, the same one each time, in the realm that a
  // wrapper is made in (script_wrappable.h).
  v8::Local<v8::Object> ToV8(v8::Isolate* isolate);

  virtual uint32_t Size() const = 0;

  // Drops the elements from `length` on, the last one first. False, with no
  // change, if there are fewer.
  // https://webidl.spec.whatwg.org/#observable-array-exotic-object-set-the-length
  bool SetLength(uint32_t length);

 protected:
  ObservableArray();

  virtual v8::Local<v8::Value> ElementToV8(v8::Isolate* isolate,
                                           uint32_t index) = 0;
  // Puts `value`, as an element, in the place of the one at `index`, or after
  // the last one if `index` is Size(). Throws for a value that is none, or that
  // the attribute refuses.
  virtual void SetElement(uint32_t index,
                          v8::Local<v8::Value> value,
                          ExceptionState& exception_state) = 0;
  virtual void RemoveLastElement() = 0;

 private:
  class Handler;

  // Empty until script asks for it.
  v8::TracedReference<v8::Object> array_;
};

}  // namespace mitto::bindings

#endif  // MITTO_BINDINGS_OBSERVABLE_ARRAY_H_
