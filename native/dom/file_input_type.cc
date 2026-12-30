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

#include <utility>

#include "base/check.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/blob_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/file.h"
#include "mitto/dom/file_list.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/style/computed_style.h"

namespace mitto {

FileInputType::FileInputType(HTMLInputElement& element)
    : InputType(Type::kFile, element),
      file_list_(bindings::MakeGarbageCollected<FileList>()) {}

void FileInputType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(file_list_);
  InputType::Trace(visitor);
}

void FileInputType::AppendToFormData(FormData& form_data) const {
  const std::u16string* const attribute = GetElement().FindAttribute(u"name");
  const std::u16string name = attribute ? *attribute : std::u16string();
  if (!file_list_ || file_list_->Length() == 0) {
    // Blink's File of an empty path, which its blob gives the type of a
    // file of no known type.
    form_data.AppendFromElement(
        name, File::Create(std::u16string(), std::u16string(), std::nullopt,
                           BlobDataHandle::Create(std::string(),
                                                  "application/octet-stream")));
    return;
  }
  for (uint32_t i = 0; i < file_list_->Length(); ++i) {
    form_data.AppendFromElement(name, file_list_->Item(i));
  }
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
                             TextFieldEventBehavior,
                             TextControlSetValueSelection) {
  if (!value_changed) {
    return;
  }

  file_list_->Clear();
  GetElement().UpdateView();
}

void FileInputType::CreateShadowSubtree(ShadowRoot& root) {
  Document& document = GetElement().GetDocument();
  HTMLInputElement* const button = HTMLInputElement::Create(document);
  button->SetAttributeWithoutValidation(u"type", u"button");
  button->SetAttributeWithoutValidation(u"value", ButtonLabel());
  button->SetShadowPseudoId(kPseudoFileUploadButton);
  button->SetAttributeWithoutValidation(u"id", kIdFileUploadButton);
  if (is_button_disabled_) {
    button->SetAttributeWithoutValidation(u"disabled", std::u16string());
  }
  root.ParserAppendChild(button);
  root.ParserAppendChild(document.CreateElement(html_names::kXhtmlNamespace,
                                                std::nullopt, u"span"));
}

HTMLInputElement* FileInputType::UploadButton() const {
  return HasCreatedShadowSubtree()
             ? static_cast<HTMLInputElement*>(
                   GetElement().UserAgentShadowRoot()->GetElementById(
                       kIdFileUploadButton))
             : nullptr;
}

void FileInputType::DisabledAttributeChanged() {
  const bool was_disabled =
      std::exchange(is_button_disabled_, GetElement().IsDisabledFormControl());
  HTMLInputElement* const button = UploadButton();
  if (!button || is_button_disabled_ == was_disabled) {
    return;
  }
  if (is_button_disabled_) {
    button->SetAttributeWithoutValidation(u"disabled", std::u16string());
  } else {
    button->RemoveAttribute(QualifiedName{.local_name = u"disabled"});
  }
}

void FileInputType::MultipleAttributeChanged() {
  if (HTMLInputElement* const button = UploadButton()) {
    button->SetAttributeWithoutValidation(u"value", ButtonLabel());
  }
}

std::u16string FileInputType::ButtonLabel() const {
  return Locale::DefaultLocale().QueryString(
      GetElement().FindAttribute(u"multiple")
          ? Locale::StringId::kMultipleFilesButtonLabel
          : Locale::StringId::kFileButtonLabel);
}

std::u16string FileInputType::FileStatusText() const {
  Locale& locale = Locale::DefaultLocale();
  if (file_list_->IsEmpty()) {
    return locale.QueryString(Locale::StringId::kFileNoFileLabel);
  }
  if (file_list_->Length() == 1) {
    // LayoutTheme::DisplayNameForFile().
    return file_list_->Item(0)->Name();
  }
  return locale.QueryString(Locale::StringId::kFileMultipleUpload,
                            locale.ConvertToLocalizedNumber(
                                base::NumberToString16(file_list_->Length())));
}

void FileInputType::UpdateView() {
  GetElement().UserAgentShadowRoot()->LastChild()->SetTextContent(
      FileStatusText());
}

void FileInputType::AdjustStyle(ComputedStyleBuilder& builder) const {
  builder.SetShouldIgnoreOverflowPropertyForInlineBlockBaseline();
}

void FileInputType::HandleDOMActivateEvent(Event& event) {
  if (!GetElement().IsDisabledFormControl() &&
      ConsumeActivationForChooser(
          "File chooser dialog can only be shown with a user activation.")) {
    event.SetDefaultHandled();
  }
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
  GetElement().UpdateView();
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
