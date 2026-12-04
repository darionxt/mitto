// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/file_input_type.cc

#include "mitto/dom/file_input_type.h"

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/file.h"
#include "mitto/dom/file_list.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/platform_locale.h"

namespace mitto {

FileInputType::FileInputType(HTMLInputElement& element)
    : InputType(Type::kFile, element),
      file_list_(bindings::MakeGarbageCollected<FileList>()) {}

void FileInputType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(file_list_);
  InputType::Trace(visitor);
}

FileList* FileInputType::Files() {
  return file_list_.Get();
}

bool FileInputType::CanSetValue(std::u16string_view value) {
  // For security reasons, we don't allow setting the filename, but we do allow
  // clearing it.  The HTML5 spec (as of the 10/24/08 working draft) says that
  // the value attribute isn't applicable to the file upload control at all, but
  // for now we are keeping this behavior to avoid breaking existing websites
  // that may be relying on this.
  return value.empty();
}

InputType::ValueMode FileInputType::GetValueMode() const {
  return ValueMode::kFilename;
}

std::u16string FileInputType::ValueInFilenameValueMode() const {
  if (file_list_->IsEmpty()) {
    return std::u16string();
  }

  // HTML5 tells us that we're supposed to use this goofy value for
  // file input controls. Historically, browsers revealed the real
  // file path, but that's a privacy problem. Code on the web
  // decided to try to parse the value by looking for backslashes
  // (because that's what Windows file paths use). To be compatible
  // with that code, we make up a fake path for the file.
  return u"C:\\fakepath\\" + file_list_->Item(0)->Name();
}

void FileInputType::SetValue(const std::u16string&,
                             bool value_changed,
                             TextControlSetValueSelection) {
  if (!value_changed) {
    return;
  }

  file_list_->Clear();
}

bool FileInputType::SetFiles(FileList* files) {
  if (!files) {
    return false;
  }

  bool files_changed = false;
  if (files->Length() != file_list_->Length()) {
    files_changed = true;
  } else {
    for (uint32_t i = 0; i < files->Length(); ++i) {
      // File::HasSameSource(): the same blob, as a page's files have no path
      // on disk.
      if (files->Item(i)->GetBlobDataHandle() !=
          file_list_->Item(i)->GetBlobDataHandle()) {
        files_changed = true;
        break;
      }
    }
  }

  file_list_ = files;
  return files_changed;
}

void FileInputType::CopyNonAttributeProperties(const HTMLInputElement& source) {
  DCHECK(file_list_->IsEmpty());
  FileList* const source_list = source.Files();
  for (uint32_t i = 0; i < source_list->Length(); ++i) {
    File* const file = source_list->Item(i);
    file_list_->Append(file->Clone(file->Name()));
  }
}

bool FileInputType::ValueMissing(std::u16string_view value) const {
  return GetElement().FindAttribute(u"required") && value.empty();
}

std::u16string FileInputType::ValueMissingText() const {
  return Locale::DefaultLocale().QueryString(
      GetElement().FindAttribute(u"multiple")
          ? Locale::StringId::kValueMissingMultipleFile
          : Locale::StringId::kValueMissingFile);
}

}  // namespace mitto
