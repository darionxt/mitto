// Copyright (C) 2006, 2007 Apple Inc.  All rights reserved.
// Copyright (C) 2008, 2009 Google Inc.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer_item_list.cc

#include "mitto/dom/data_transfer_item_list.h"

#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_data_transfer_item_list.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/data_transfer_item.h"
#include "mitto/dom/file.h"

namespace mitto {

DataTransferItemList::DataTransferItemList(DataTransfer* data_transfer,
                                           DataObject* data_object)
    : data_transfer_(data_transfer), data_object_(data_object) {}

const bindings::WrapperTypeInfo* DataTransferItemList::GetWrapperTypeInfo()
    const {
  return &bindings::V8DataTransferItemList::kWrapperTypeInfo;
}

void DataTransferItemList::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(data_transfer_);
  visitor->Trace(data_object_);
  bindings::ScriptWrappable::Trace(visitor);
}

uint32_t DataTransferItemList::Length() const {
  if (!data_transfer_->CanReadTypes()) {
    return 0;
  }
  return data_object_->length();
}

DataTransferItem* DataTransferItemList::Item(uint32_t index) {
  if (!data_transfer_->CanReadTypes()) {
    return nullptr;
  }
  DataObjectItem* item = data_object_->Item(index);
  if (!item) {
    return nullptr;
  }

  return bindings::MakeGarbageCollected<DataTransferItem>(data_transfer_.Get(),
                                                          item);
}

void DataTransferItemList::DeleteItem(
    uint32_t index,
    bindings::ExceptionState& exception_state) {
  if (!data_transfer_->CanWriteData()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The list is not writable.");
    return;
  }
  data_object_->DeleteItem(index);
}

void DataTransferItemList::Clear() {
  if (!data_transfer_->CanWriteData()) {
    return;
  }
  data_object_->ClearAll();
}

DataTransferItem* DataTransferItemList::Add(
    const std::u16string& data,
    const std::u16string& type,
    bindings::ExceptionState& exception_state) {
  if (!data_transfer_->CanWriteData()) {
    return nullptr;
  }
  DataObjectItem* item = data_object_->Add(data, type);
  if (!item) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "An item already exists for type '" + base::UTF16ToUTF8(type) + "'.");
    return nullptr;
  }
  return bindings::MakeGarbageCollected<DataTransferItem>(data_transfer_.Get(),
                                                          item);
}

DataTransferItem* DataTransferItemList::Add(File* file) {
  if (!data_transfer_->CanWriteData()) {
    return nullptr;
  }
  DataObjectItem* item = data_object_->Add(file);
  if (!item) {
    return nullptr;
  }
  return bindings::MakeGarbageCollected<DataTransferItem>(data_transfer_.Get(),
                                                          item);
}

}  // namespace mitto
