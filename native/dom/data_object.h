// Copyright (c) 2008, 2009, Google Inc. All rights reserved.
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
// A drag data store, as Blink's DataObject: its items in order, strings of
// types that differ and files, and the observers that hear of each change of
// the list, as a DataTransfer keeps its FileList by it. The Runtime's are
// those of a DataTransfer that a page made and of a drag; the clipboard's come
// with input (roadmap, M9).
//
// Upstream: third_party/blink/renderer/core/clipboard/data_object.h
// Upstream: third_party/blink/renderer/core/clipboard/data_object.cc

#ifndef MITTO_DOM_DATA_OBJECT_H_
#define MITTO_DOM_DATA_OBJECT_H_

#include <stdint.h>

#include <string>
#include <vector>

#include "mitto/dom/data_object_item.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class File;

class DataObject final : public cppgc::GarbageCollected<DataObject> {
 public:
  class Observer : public cppgc::GarbageCollectedMixin {
   public:
    // Called whenever the underlying item list changes, e.g. via add() or
    // remove().
    virtual void OnItemListChanged() = 0;
  };

  static DataObject* Create();

  DataObject();
  ~DataObject();

  void Trace(cppgc::Visitor* visitor) const;

  // DataTransferItemList support.
  uint32_t length() const;
  DataObjectItem* Item(uint32_t index);
  // FIXME: Implement V8DataTransferItemList::indexedPropertyDeleter to get this
  // called.
  void DeleteItem(uint32_t index);
  void ClearAll();
  // Returns null if an item already exists with the provided type.
  DataObjectItem* Add(const std::u16string& data, const std::u16string& type);
  DataObjectItem* Add(File* file);

  // WebCore helpers.
  void ClearData(const std::u16string& type);
  void ClearStringItems();

  std::vector<std::u16string> Types() const;
  // The string of the item of `type`, or null for none.
  const std::u16string* GetData(const std::u16string& type) const;
  void SetData(const std::u16string& type, const std::u16string& data);

  void AddObserver(Observer* observer);

 private:
  bool InternalAddStringItem(DataObjectItem* item);
  void InternalAddFileItem(DataObjectItem* item);

  void NotifyItemListChanged() const;

  HeapVector<DataObjectItem> item_list_;
  HeapVector<Observer> observers_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DATA_OBJECT_H_
