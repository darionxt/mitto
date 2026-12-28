// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// The HTML Standard's DataTransfer, as Blink's: a drag data store, its
// DataObject, that a page reads and writes by the type of each string, and
// whose files a FileList keeps. `new DataTransfer()` makes one of Blink's copy
// and paste kind that a script may write, whose dropEffect and effectAllowed
// stay "none" and which takes no drag image. Those of a drag and of the
// clipboard have an access policy that says what a script may do.
//
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer.h
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer.cc

#ifndef MITTO_DOM_DATA_TRANSFER_H_
#define MITTO_DOM_DATA_TRANSFER_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/drag_operation.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-traced-handle.h"

class GURL;

namespace v8 {
class Array;
class Value;
}  // namespace v8

namespace mitto {

class DataTransferItemList;
class Element;
class FileList;
class FrameSelection;
class Node;

// Used for drag and drop and copy/paste.
// Drag and Drop:
// http://www.whatwg.org/specs/web-apps/current-work/multipage/dnd.html
// Clipboard API (copy/paste):
// http://dev.w3.org/2006/webapi/clipops/clipops.html
class DataTransfer final : public bindings::ScriptWrappable,
                           public DataObject::Observer {
 public:
  // Whether this transfer is serving a drag-drop or copy-paste request.
  enum DataTransferType {
    kCopyAndPaste,
    kDragAndDrop,
  };

  // The HTML Standard's drag data store modes.
  enum class DataTransferAccessPolicy {
    kNumb,
    kTypesReadable,
    kReadable,
    kWritable,
  };

  // `new DataTransfer()`.
  static DataTransfer* Create();
  static DataTransfer* Create(DataTransferType type,
                              DataTransferAccessPolicy policy,
                              DataObject* data_object);
  // An empty one that a script may write, for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  DataTransfer(DataTransferType type,
               DataTransferAccessPolicy policy,
               DataObject* data_object);
  ~DataTransfer() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  bool IsForCopyAndPaste() const { return transfer_type_ == kCopyAndPaste; }
  bool IsForDragAndDrop() const { return transfer_type_ == kDragAndDrop; }

  // The members of the interface.
  std::u16string DropEffect() const {
    return DropEffectIsInitialized() ? drop_effect_ : u"none";
  }
  void SetDropEffect(const std::u16string& effect);
  const std::u16string& EffectAllowed() const { return effect_allowed_; }
  void SetEffectAllowed(const std::u16string& effect);
  DataTransferItemList* Items();
  void SetDragImage(Element* image, int32_t x, int32_t y);
  // The types of the store, as a frozen array that stays the same until the
  // store's list of items changes, as Blink's [CachedAttribute] keeps it.
  v8::Local<v8::Value> Types();
  std::u16string GetData(const std::u16string& type) const;
  void SetData(const std::u16string& type, const std::u16string& data);
  void ClearData(const std::optional<std::u16string>& type);
  FileList* Files() const;

  bool CanReadTypes() const;
  bool CanReadData() const;
  bool CanWriteData() const;

  void SetAccessPolicy(DataTransferAccessPolicy policy);
  DataObject* GetDataObject() const { return data_object_.Get(); }

  // What a drag does with the effects. The target's choice has none until an
  // event gives it one.
  bool DropEffectIsInitialized() const { return !drop_effect_.empty(); }
  void ResetDropEffect() { drop_effect_.clear(); }
  DragOperationsMask SourceOperation() const;
  DragOperation DestinationOperation() const;
  void SetSourceOperation(DragOperationsMask operations);
  void SetDestinationOperationFromEffectAllowed();
  void SetDestinationOperation(DragOperation operation);

  // Put what a drag takes along into the store: a link, whose element is
  // `node`, or an image, for whose element a link around it may be. A drag of
  // an image also has its file in Chrome.
  void WriteUrl(const Node& node, const GURL& url);
  void DeclareAndWriteDragImage(const Element& element,
                                const GURL& link_url,
                                const GURL& image_url);
  // And the text of a selection, whose document's layout is up to date. Chrome
  // also gives its markup, with the styles that it shows with.
  void WriteSelection(const FrameSelection& selection);

  // DataObject::Observer:
  void OnItemListChanged() override;

 private:
  bool HasDataStoreItemListChanged() const;

  DataTransferAccessPolicy policy_;
  // Empty for none that is set yet, which script sees as "none".
  std::u16string drop_effect_;
  std::u16string effect_allowed_;
  const DataTransferType transfer_type_;
  const cppgc::Member<DataObject> data_object_;

  bool data_store_item_list_changed_;
  // The frozen array that Types() last gave.
  v8::TracedReference<v8::Array> types_;

  const cppgc::Member<FileList> files_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DATA_TRANSFER_H_
