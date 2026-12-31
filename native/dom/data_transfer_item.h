// Copyright (C) 2011 Google Inc. All rights reserved.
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
// The HTML Standard's DataTransferItem, as Blink's: an entry of a
// DataTransfer's store, a string of a type or a file. getAsString() hands the
// string to its callback from a task on the user interaction task source.
// webkitGetAsEntry() and getAsFileSystemHandle() are of a dropped file's file
// system, and no file is dropped on a Page.
//
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer_item.h
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer_item.cc

#ifndef MITTO_DOM_DATA_TRANSFER_ITEM_H_
#define MITTO_DOM_DATA_TRANSFER_ITEM_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

namespace v8 {
class Function;
}  // namespace v8

namespace mitto {

class DataObjectItem;
class DataTransfer;
class File;

class DataTransferItem final : public bindings::ScriptWrappable {
 public:
  DataTransferItem(DataTransfer* data_transfer, DataObjectItem* item);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Kind() const;
  std::u16string Type() const;
  // `callback`, empty for null, gets the string of a string's item.
  void GetAsString(v8::Local<v8::Function> callback);
  File* GetAsFile() const;

 private:
  const cppgc::Member<DataTransfer> data_transfer_;
  const cppgc::Member<DataObjectItem> item_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DATA_TRANSFER_ITEM_H_
