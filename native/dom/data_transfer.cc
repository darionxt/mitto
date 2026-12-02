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
// Copyright (c) 2008, 2009, Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer.cc
// Upstream: third_party/blink/renderer/core/clipboard/clipboard_utilities.cc

#include "mitto/dom/data_transfer.h"

#include <string_view>
#include <vector>

#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_data_transfer.h"
#include "mitto/dom/data_object_item.h"
#include "mitto/dom/data_transfer_item_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/file.h"
#include "mitto/dom/file_list.h"
#include "mitto/dom/script_values.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "url/gurl.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr char16_t kMimeTypePlainText[] = u"text/plain";
constexpr char16_t kMimeTypeUriList[] = u"text/uri-list";

// WTF's IsSpaceOrNewline(), which String::StripWhiteSpace() strips: ASCII
// whitespace, and above it the characters whose bidirectional class is
// whitespace.
bool IsSpaceOrNewline(char16_t c) {
  return c <= 0x7f ? base::IsAsciiWhitespace(c)
                   : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
}

std::u16string_view StripWhiteSpace(std::u16string_view text) {
  size_t start = 0;
  size_t end = text.size();
  while (start < end && IsSpaceOrNewline(text[start])) {
    ++start;
  }
  while (end > start && IsSpaceOrNewline(text[end - 1])) {
    --end;
  }
  return text.substr(start, end - start);
}

// Converts a type into its canonical representation, as Blink's NormalizeType()
// does, following the HTML Standard's DataTransfer: "text" and "text/plain;"
// with parameters are "text/plain", and "url" is "text/uri-list", whose first
// URL getData() gives.
std::u16string NormalizeType(std::u16string_view type,
                             bool* convert_to_url = nullptr) {
  const std::u16string clean_type = base::ToLowerASCII(StripWhiteSpace(type));
  if (clean_type == u"text" || clean_type.starts_with(u"text/plain;")) {
    return kMimeTypePlainText;
  }
  if (clean_type == u"url") {
    if (convert_to_url) {
      *convert_to_url = true;
    }
    return kMimeTypeUriList;
  }
  return clean_type;
}

// Blink's ConvertURIListToURL(): the first URL of a text/uri-list, a line
// that is not a comment and parses as a URL by itself, or empty for none.
std::u16string ConvertURIListToURL(std::u16string_view uri_list) {
  // Line separator is \r\n per RFC 2483 - however, for compatibility
  // reasons we allow just \n here.
  size_t start = 0;
  while (start < uri_list.size()) {
    size_t end = uri_list.find('\n', start);
    if (end == std::u16string_view::npos) {
      end = uri_list.size();
    }
    const std::u16string_view line =
        StripWhiteSpace(uri_list.substr(start, end - start));
    start = end + 1;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    const GURL url(line);
    if (url.is_valid()) {
      return base::UTF8ToUTF16(url.spec());
    }
  }
  return std::u16string();
}

}  // namespace

// static
DataTransfer* DataTransfer::Create() {
  DataTransfer* data = Create(
      kCopyAndPaste, DataTransferAccessPolicy::kWritable, DataObject::Create());
  data->drop_effect_ = u"none";
  data->effect_allowed_ = u"none";
  return data;
}

// static
DataTransfer* DataTransfer::Create(DataTransferType type,
                                   DataTransferAccessPolicy policy,
                                   DataObject* data_object) {
  return bindings::MakeGarbageCollected<DataTransfer>(type, policy,
                                                      data_object);
}

// static
bindings::ScriptWrappable* DataTransfer::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  CHECK_EQ(&info, &bindings::V8DataTransfer::kWrapperTypeInfo);
  return Create();
}

DataTransfer::DataTransfer(DataTransferType type,
                           DataTransferAccessPolicy policy,
                           DataObject* data_object)
    : policy_(policy),
      // A new drag data store starts with effectAllowed "uninitialized".
      // https://html.spec.whatwg.org/multipage/dnd.html#the-drag-data-store
      effect_allowed_(u"uninitialized"),
      transfer_type_(type),
      data_object_(data_object),
      data_store_item_list_changed_(true),
      files_(bindings::MakeGarbageCollected<FileList>()) {
  data_object_->AddObserver(this);
  OnItemListChanged();
}

DataTransfer::~DataTransfer() = default;

const bindings::WrapperTypeInfo* DataTransfer::GetWrapperTypeInfo() const {
  return &bindings::V8DataTransfer::kWrapperTypeInfo;
}

void DataTransfer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(data_object_);
  visitor->Trace(types_);
  visitor->Trace(files_);
  bindings::ScriptWrappable::Trace(visitor);
}

void DataTransfer::SetDropEffect(const std::u16string& effect) {
  if (!IsForDragAndDrop()) {
    return;
  }

  // The attribute must ignore any attempts to set it to a value other than
  // none, copy, link, and move.
  if (effect != u"none" && effect != u"copy" && effect != u"link" &&
      effect != u"move") {
    return;
  }

  // The specification states that dropEffect can be changed at all times, even
  // if the DataTransfer instance is protected or neutered.
  drop_effect_ = effect;
}

void DataTransfer::SetEffectAllowed(const std::u16string& effect) {
  if (!IsForDragAndDrop()) {
    return;
  }

  // The attribute must ignore any attempts to set it to a value other than
  // none, copy, copyLink, copyMove, link, linkMove, move, all, and
  // uninitialized.
  static constexpr std::u16string_view kEffects[] = {
      u"none",     u"copy", u"copyLink", u"copyMove",     u"link",
      u"linkMove", u"move", u"all",      u"uninitialized"};
  bool valid = false;
  for (const std::u16string_view allowed : kEffects) {
    valid = valid || effect == allowed;
  }
  if (!valid) {
    return;
  }

  if (CanWriteData()) {
    effect_allowed_ = effect;
  }
}

void DataTransfer::ClearData(const std::optional<std::u16string>& type) {
  if (!CanWriteData()) {
    return;
  }
  if (!type) {
    // As per spec
    // https://html.spec.whatwg.org/multipage/dnd.html#dom-datatransfer-cleardata,
    // `clearData()` doesn't remove `kFileKind` objects from `item_list_`.
    data_object_->ClearStringItems();
  } else {
    data_object_->ClearData(NormalizeType(*type));
  }
}

std::u16string DataTransfer::GetData(const std::u16string& type) const {
  if (!CanReadData()) {
    return std::u16string();
  }

  bool convert_to_url = false;
  const std::u16string* data =
      data_object_->GetData(NormalizeType(type, &convert_to_url));
  if (!data) {
    return std::u16string();
  }
  if (!convert_to_url) {
    return *data;
  }
  return ConvertURIListToURL(*data);
}

void DataTransfer::SetData(const std::u16string& type,
                           const std::u16string& data) {
  if (!CanWriteData()) {
    return;
  }

  data_object_->SetData(NormalizeType(type), data);
}

bool DataTransfer::HasDataStoreItemListChanged() const {
  return data_store_item_list_changed_ || !CanReadTypes();
}

void DataTransfer::OnItemListChanged() {
  data_store_item_list_changed_ = true;
  files_->Clear();

  if (!CanReadData()) {
    return;
  }

  for (uint32_t i = 0; i < data_object_->length(); ++i) {
    if (data_object_->Item(i)->Kind() == DataObjectItem::kFileKind) {
      if (File* file = data_object_->Item(i)->GetAsFile()) {
        files_->Append(file);
      }
    }
  }
}

v8::Local<v8::Value> DataTransfer::Types() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // [CachedAttribute=hasDataStoreItemListChanged]: the array that the
  // getter gave last, until the store's list changes.
  if (!types_.IsEmpty() && !HasDataStoreItemListChanged()) {
    return types_.Get(isolate);
  }
  std::vector<std::u16string> types;
  if (CanReadTypes()) {
    data_store_item_list_changed_ = false;
    types = data_object_->Types();
  }
  // Of the receiver's realm, as Blink converts the frozen array with the
  // receiver's ScriptState.
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  const v8::Local<v8::Array> array = FrozenArrayOfStrings(isolate, types);
  types_.Reset(isolate, array);
  return array;
}

FileList* DataTransfer::Files() const {
  if (!CanReadData()) {
    files_->Clear();
    return files_.Get();
  }
  return files_.Get();
}

void DataTransfer::SetDragImage(Element* image, int32_t, int32_t) {
  DCHECK(image);

  // A drag image is a drag's, which comes with input (roadmap, M9); one
  // that a page made takes none.
  if (!IsForDragAndDrop()) {
    return;
  }
}

bool DataTransfer::CanReadTypes() const {
  return policy_ == DataTransferAccessPolicy::kReadable ||
         policy_ == DataTransferAccessPolicy::kTypesReadable ||
         policy_ == DataTransferAccessPolicy::kWritable;
}

bool DataTransfer::CanReadData() const {
  return policy_ == DataTransferAccessPolicy::kReadable ||
         policy_ == DataTransferAccessPolicy::kWritable;
}

bool DataTransfer::CanWriteData() const {
  return policy_ == DataTransferAccessPolicy::kWritable;
}

DataTransferItemList* DataTransfer::Items() {
  // TODO(crbug.com/331320416): According to the spec, we are supposed to
  // return the same collection of items each time. We now return a wrapper
  // that always wraps the *same* set of items, so JS shouldn't be able to
  // tell, but we probably still want to fix this.
  return bindings::MakeGarbageCollected<DataTransferItemList>(this,
                                                              data_object_);
}

}  // namespace mitto
