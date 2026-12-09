// Copyright (c) 2008, 2009, 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/clipboard/data_object.cc

#include "mitto/dom/data_object.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/data_object_item.h"
#include "mitto/dom/file.h"

namespace mitto {

// static
DataObject* DataObject::Create() {
  return bindings::MakeGarbageCollected<DataObject>();
}

DataObject::DataObject() = default;

DataObject::~DataObject() = default;

uint32_t DataObject::length() const {
  return static_cast<uint32_t>(item_list_.size());
}

DataObjectItem* DataObject::Item(uint32_t index) {
  if (index >= length()) {
    return nullptr;
  }
  return item_list_[index];
}

void DataObject::DeleteItem(uint32_t index) {
  if (index >= length()) {
    return;
  }
  uint32_t position = 0;
  item_list_.EraseIf(
      [&position, index](DataObjectItem*) { return position++ == index; });
  NotifyItemListChanged();
}

void DataObject::ClearStringItems() {
  if (item_list_.empty()) {
    return;
  }

  const size_t num_items_before = item_list_.size();
  item_list_.EraseIf([](DataObjectItem* item) {
    return item->Kind() == DataObjectItem::kStringKind;
  });
  if (num_items_before != item_list_.size()) {
    NotifyItemListChanged();
  }
}

void DataObject::ClearAll() {
  if (item_list_.empty()) {
    return;
  }
  item_list_.clear();
  NotifyItemListChanged();
}

DataObjectItem* DataObject::Add(const std::u16string& data,
                                const std::u16string& type) {
  DataObjectItem* item = DataObjectItem::CreateFromString(type, data);
  if (!InternalAddStringItem(item)) {
    return nullptr;
  }
  return item;
}

DataObjectItem* DataObject::Add(File* file) {
  if (!file) {
    return nullptr;
  }

  DataObjectItem* item = DataObjectItem::CreateFromFile(file);
  InternalAddFileItem(item);
  return item;
}

void DataObject::ClearData(const std::u16string& type) {
  for (size_t i = 0; i < item_list_.size(); ++i) {
    if (item_list_[i]->Kind() == DataObjectItem::kStringKind &&
        item_list_[i]->GetType() == type) {
      // Per the spec, type must be unique among all items of kind 'string'.
      DeleteItem(static_cast<uint32_t>(i));
      return;
    }
  }
}

std::vector<std::u16string> DataObject::Types() const {
  std::vector<std::u16string> results;
  bool contains_files = false;
  for (size_t i = 0; i < item_list_.size(); ++i) {
    DataObjectItem* const item = item_list_[i];
    switch (item->Kind()) {
      case DataObjectItem::kStringKind:
        // Per the spec, type must be unique among all items of kind 'string'.
        results.push_back(item->GetType());
        break;
      case DataObjectItem::kFileKind:
        contains_files = true;
        break;
    }
  }
  if (contains_files) {
    // The "Files" value that isn't a MIME type but that is inserted into the
    // types array when files are present in the store item list. See
    // https://html.spec.whatwg.org/multipage/dnd.html#concept-datatransfer-types.
    results.push_back(u"Files");
  }
  return results;
}

const std::u16string* DataObject::GetData(const std::u16string& type) const {
  for (size_t i = 0; i < item_list_.size(); ++i) {
    DataObjectItem* const item = item_list_[i];
    if (item->Kind() == DataObjectItem::kStringKind &&
        item->GetType() == type) {
      return &item->GetAsString();
    }
  }
  return nullptr;
}

void DataObject::SetData(const std::u16string& type,
                         const std::u16string& data) {
  ClearData(type);
  CHECK(Add(data, type));
}

bool DataObject::InternalAddStringItem(DataObjectItem* new_item) {
  DCHECK_EQ(new_item->Kind(), DataObjectItem::kStringKind);
  for (size_t i = 0; i < item_list_.size(); ++i) {
    DataObjectItem* const item = item_list_[i];
    if (item->Kind() == DataObjectItem::kStringKind &&
        item->GetType() == new_item->GetType()) {
      return false;
    }
  }

  item_list_.push_back(new_item);
  NotifyItemListChanged();
  return true;
}

void DataObject::InternalAddFileItem(DataObjectItem* new_item) {
  DCHECK_EQ(new_item->Kind(), DataObjectItem::kFileKind);
  item_list_.push_back(new_item);
  NotifyItemListChanged();
}

void DataObject::AddObserver(Observer* observer) {
  observers_.push_back(observer);
}

void DataObject::NotifyItemListChanged() const {
  for (Observer* observer : observers_.ToVector()) {
    observer->OnItemListChanged();
  }
}

void DataObject::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(item_list_);
  visitor->Trace(observers_);
}

}  // namespace mitto
