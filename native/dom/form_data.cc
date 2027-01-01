// Copyright (C) 2010 Google Inc. All rights reserved.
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

#include "mitto/dom/form_data.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_form_data.h"
#include "mitto/dom/blob.h"
#include "mitto/dom/blob_data.h"
#include "mitto/dom/file.h"
#include "mitto/dom/form_data_encoder.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/encoding/text_codec.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// The File an entry holds for `blob`: the File itself, a copy named
// `filename`, or for a Blob that is not a File a new one of its bytes, named
// `filename` or "blob", of now.
File* CreateFileFromBlob(Blob* blob,
                         const std::optional<std::u16string>& filename) {
  if (blob->IsFile()) {
    File* const file = static_cast<File*>(blob);
    return filename ? file->Clone(*filename) : file;
  }
  return File::Create(filename.value_or(u"blob"), std::u16string(),
                      base::Time::Now(), blob->GetBlobDataHandle());
}

// Each CR, LF and CRLF as CRLF, as Blink's NormalizeLineEndingsToCrLf().
std::u16string NormalizeLineEndingsToCrLf(std::u16string_view text) {
  std::u16string normalized;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\r') {
      normalized += u"\r\n";
      if (i + 1 < text.size() && text[i + 1] == '\n') {
        ++i;
      }
    } else if (text[i] == '\n') {
      normalized += u"\r\n";
    } else {
      normalized += text[i];
    }
  }
  return normalized;
}

// ReplaceUnmatchedSurrogates(): each lone surrogate as U+FFFD.
std::u16string ReplaceUnmatchedSurrogates(const std::u16string& text) {
  std::u16string result;
  for (size_t i = 0; i < text.size(); ++i) {
    const char16_t c = text[i];
    if (U16_IS_LEAD(c) && i + 1 < text.size() && U16_IS_TRAIL(text[i + 1])) {
      result.push_back(c);
      result.push_back(text[++i]);
    } else if (U16_IS_SURROGATE(c)) {
      result.push_back(0xFFFD);
    } else {
      result.push_back(c);
    }
  }
  return result;
}

}  // namespace

class FormData::IterationSource final : public bindings::PairIterationSource {
 public:
  explicit IterationSource(FormData* form_data) : form_data_(form_data) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(form_data_);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    if (current_ >= form_data_->size()) {
      return false;
    }
    const Entry& entry = *form_data_->EntryAt(current_++);
    if (kind != bindings::PairIterationKind::kValue) {
      *key = bindings::ToV8String(isolate, entry.name());
    }
    if (kind != bindings::PairIterationKind::kKey) {
      *value = ValueOf(entry);
    }
    return true;
  }

 private:
  const cppgc::Member<FormData> form_data_;
  size_t current_ = 0;
};

FormData::Entry::Entry(std::u16string name, std::u16string value)
    : name_(std::move(name)), value_(std::move(value)) {}

FormData::Entry::Entry(std::u16string name,
                       Blob* blob,
                       std::optional<std::u16string> filename)
    : name_(std::move(name)),
      file_(CreateFileFromBlob(blob, filename)),
      filename_(std::move(filename)) {}

FormData::Entry::~Entry() = default;

void FormData::Entry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(file_);
}

FormData::MultipartBody::MultipartBody() = default;
FormData::MultipartBody::MultipartBody(MultipartBody&&) = default;
FormData::MultipartBody& FormData::MultipartBody::operator=(MultipartBody&&) =
    default;
FormData::MultipartBody::~MultipartBody() = default;

std::string FormData::MultipartBody::ContentType() const {
  return base::StrCat({"multipart/form-data; boundary=", boundary});
}

// static
// https://xhr.spec.whatwg.org/#dom-formdata
FormData* FormData::Create(const std::optional<HTMLFormElement*>& form,
                           HTMLElement* submitter,
                           bindings::ExceptionState& exception_state) {
  if (!form || !*form) {
    return Create();
  }
  // 1.1. If submitter is non-null, it must be a submit button whose form
  // owner is this form.
  HTMLFormControlElement* control = nullptr;
  if (submitter) {
    if (submitter->IsFormControlElement()) {
      control = static_cast<HTMLFormControlElement*>(submitter);
    }
    if (!control || !control->CanBeSuccessfulSubmitButton()) {
      exception_state.ThrowTypeError(
          "The specified element is not a submit button.");
      return nullptr;
    }
    if (control->FormOwner() != *form) {
      exception_state.ThrowDOMException(
          "NotFoundError",
          "The specified element is not owned by this form element.");
      return nullptr;
    }
  }
  // 1.2. and 1.3. The form's entry list, or an error while it constructs
  // one.
  FormData* const form_data =
      (*form)->ConstructEntryList(control, kUtf8EncodingName);
  if (!form_data) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The form is constructing entry list.");
    return nullptr;
  }
  // 1.4. A copy, apart from the FormData that the formdata event gave.
  return CreateCopy(*form_data);
}

// static
FormData* FormData::Create() {
  return bindings::MakeGarbageCollected<FormData>();
}

// static
FormData* FormData::CreateCopy(const FormData& other) {
  FormData* const copy = Create();
  for (size_t i = 0; i < other.entries_.size(); ++i) {
    copy->entries_.push_back(other.entries_[i]);
  }
  return copy;
}

// static
void FormData::AppendFromElement(const std::u16string& name,
                                 const std::u16string& value) {
  entries_.push_back(bindings::MakeGarbageCollected<Entry>(
      ReplaceUnmatchedSurrogates(name), ReplaceUnmatchedSurrogates(value)));
}

void FormData::AppendFromElement(const std::u16string& name, File* file) {
  entries_.push_back(bindings::MakeGarbageCollected<Entry>(
      ReplaceUnmatchedSurrogates(name), file, std::nullopt));
}

void FormData::AppendFromElement(const std::u16string& name, int value) {
  Append(ReplaceUnmatchedSurrogates(name), base::NumberToString16(value));
}

bindings::ScriptWrappable* FormData::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<FormData>(
      info, bindings::V8FormData::kWrapperTypeInfo);
}

FormData::FormData() = default;
FormData::~FormData() = default;

const bindings::WrapperTypeInfo* FormData::GetWrapperTypeInfo() const {
  return &bindings::V8FormData::kWrapperTypeInfo;
}

void FormData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(entries_);
  bindings::ScriptWrappable::Trace(visitor);
}

void FormData::Append(const std::u16string& name, const std::u16string& value) {
  entries_.push_back(bindings::MakeGarbageCollected<Entry>(name, value));
}

void FormData::Append(const std::u16string& name,
                      Blob* blob,
                      const std::optional<std::u16string>& filename) {
  entries_.push_back(
      bindings::MakeGarbageCollected<Entry>(name, blob, filename));
}

void FormData::DeleteEntry(const std::u16string& name) {
  entries_.EraseIf([&name](Entry* entry) { return entry->name() == name; });
}

v8::Local<v8::Value> FormData::Get(const std::u16string& name) const {
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i]->name() == name) {
      return ValueOf(*entries_[i]);
    }
  }
  return v8::Null(v8::Isolate::GetCurrent());
}

std::vector<v8::Local<v8::Value>> FormData::GetAll(
    const std::u16string& name) const {
  std::vector<v8::Local<v8::Value>> values;
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i]->name() == name) {
      values.push_back(ValueOf(*entries_[i]));
    }
  }
  return values;
}

bool FormData::Has(const std::u16string& name) const {
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i]->name() == name) {
      return true;
    }
  }
  return false;
}

void FormData::Set(const std::u16string& name, const std::u16string& value) {
  SetEntry(bindings::MakeGarbageCollected<Entry>(name, value));
}

void FormData::Set(const std::u16string& name,
                   Blob* blob,
                   const std::optional<std::u16string>& filename) {
  SetEntry(bindings::MakeGarbageCollected<Entry>(name, blob, filename));
}

bindings::PairIterationSource* FormData::CreateIterationSource() {
  return bindings::MakeGarbageCollected<IterationSource>(this);
}

void FormData::SetEntry(Entry* entry) {
  // The first entry of the name takes its place, and the others go.
  size_t first = entries_.size();
  for (size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i]->name() == entry->name()) {
      first = i;
      break;
    }
  }
  if (first == entries_.size()) {
    entries_.push_back(entry);
    return;
  }
  entries_.set(first, entry);
  const std::u16string& name = entry->name();
  entries_.EraseIf([&name, entry](Entry* other) {
    return other != entry && other->name() == name;
  });
}

std::u16string FormData::EncodingName() const {
  return base::UTF8ToUTF16(encoding_);
}

std::string FormData::Encode(std::u16string_view text) const {
  return NewTextCodec(encoding_)->Encode(text,
                                         UnencodableHandling::kXmlCharRef);
}

std::string FormData::EncodeFormData(
    form_data_encoder::EncodingType type) const {
  std::string encoded_data;
  for (size_t i = 0; i < entries_.size(); ++i) {
    const Entry& entry = *entries_[i];
    form_data_encoder::AddKeyValuePairAsFormData(
        encoded_data, Encode(entry.name()),
        entry.IsFile()
            ? Encode(ReplaceUnmatchedSurrogates(entry.file()->Name()))
            : Encode(entry.value()),
        type);
  }
  return encoded_data;
}

FormData::MultipartBody FormData::EncodeMultiPartFormData() const {
  MultipartBody body;
  body.boundary = form_data_encoder::GenerateUniqueBoundaryString();
  for (size_t i = 0; i < entries_.size(); ++i) {
    const Entry& entry = *entries_[i];
    form_data_encoder::BeginMultiPartHeader(body.bytes, body.boundary,
                                            Encode(entry.name()));
    if (File* const file = entry.file()) {
      // The relative path, if it has one, or else its name, unless append()
      // or set() took a file name.
      std::u16string name = file->WebkitRelativePath().empty()
                                ? file->Name()
                                : file->WebkitRelativePath();
      if (entry.filename()) {
        name = *entry.filename();
      }
      // The header has filename="..." even for an empty name.
      form_data_encoder::AddFilenameToMultiPartHeader(body.bytes, Encode(name));
      const std::string& type = file->GetBlobDataHandle()->GetType();
      form_data_encoder::AddContentTypeToMultiPartHeader(
          body.bytes, type.empty() ? "application/octet-stream" : type);
    }
    form_data_encoder::FinishMultiPartHeader(body.bytes);
    if (File* const file = entry.file()) {
      const base::span<const uint8_t> bytes =
          file->GetBlobDataHandle()->Bytes();
      body.bytes.append(bytes.begin(), bytes.end());
      body.has_files = true;
    } else {
      body.bytes += Encode(NormalizeLineEndingsToCrLf(entry.value()));
    }
    body.bytes += "\r\n";
  }
  form_data_encoder::AddBoundaryToMultiPartHeader(body.bytes, body.boundary,
                                                  /*is_last_boundary=*/true);
  return body;
}

// static
v8::Local<v8::Value> FormData::ValueOf(const Entry& entry) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (File* const file = entry.file()) {
    return bindings::ToV8(isolate, file);
  }
  return bindings::ToV8String(isolate, entry.value());
}

}  // namespace mitto
