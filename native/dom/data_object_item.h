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
// An item of a drag data store, as Blink's DataObjectItem: a string of a type
// or a file. The Runtime has the items that a page's script puts in a
// DataTransfer it made, Blink's internal source; those of the clipboard, of a
// drag and of a drop come with input (roadmap, M9).
//
// Upstream: third_party/blink/renderer/core/clipboard/data_object_item.h
// Upstream: third_party/blink/renderer/core/clipboard/data_object_item.cc

#ifndef MITTO_DOM_DATA_OBJECT_ITEM_H_
#define MITTO_DOM_DATA_OBJECT_ITEM_H_

#include <string>

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class File;

class DataObjectItem final : public cppgc::GarbageCollected<DataObjectItem> {
 public:
  enum ItemKind { kStringKind, kFileKind };

  static DataObjectItem* CreateFromString(const std::u16string& type,
                                          const std::u16string& data);
  static DataObjectItem* CreateFromFile(File* file);

  DataObjectItem(ItemKind kind, const std::u16string& type);
  ~DataObjectItem();

  void Trace(cppgc::Visitor* visitor) const;

  ItemKind Kind() const { return kind_; }
  const std::u16string& GetType() const { return type_; }
  // The string of an item of kStringKind.
  const std::u16string& GetAsString() const;
  // The file of an item of kFileKind, or null for a string.
  File* GetAsFile() const;

 private:
  const ItemKind kind_;
  // As it was given, as Blink keeps it.
  const std::u16string type_;
  std::u16string data_;
  cppgc::Member<File> file_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DATA_OBJECT_ITEM_H_
