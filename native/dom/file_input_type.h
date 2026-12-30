// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// The input type file, as Blink's FileInputType, whose value is in the
// filename mode: the name of the first of its files after C:\fakepath\, or
// empty, and a script may set it to the empty string alone, which empties its
// FileList. Its files are the FileList that a script gave it, as a page's
// user chooses none: the file chooser and dropped files come with input
// (roadmap, M9).
//
// Upstream: third_party/blink/renderer/core/html/forms/file_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/file_input_type.cc

#ifndef MITTO_DOM_FILE_INPUT_TYPE_H_
#define MITTO_DOM_FILE_INPUT_TYPE_H_

#include <string>
#include <string_view>

#include "mitto/dom/input_type.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FileInputType final : public InputType {
 public:
  explicit FileInputType(HTMLInputElement& element);

  void Trace(cppgc::Visitor* visitor) const override;

  // InputType:
  ValueMode GetValueMode() const override;
  std::u16string ValueInFilenameValueMode() const override;
  bool CanSetValue(std::u16string_view value) override;
  void SetValue(const std::u16string& sanitized_value,
                bool value_changed,
                TextFieldEventBehavior event_behavior,
                TextControlSetValueSelection selection) override;
  FileList* Files() override;
  bool SetFiles(FileList* files) override;
  void CopyNonAttributeProperties(const HTMLInputElement& source) override;
  void UpdateView() override;
  HTMLInputElement* UploadButton() const override;
  void MultipleAttributeChanged() override;
  void DisabledAttributeChanged() override;
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
  // A Page has no choosers, so the activation is used up and none opens.
  void HandleDOMActivateEvent(Event& event) override;

  // Required, and no file selected.
  bool ValueMissing(std::u16string_view value) const override;
  // Each of its files, or for none a File of no name and no bytes, of the
  // type application/octet-stream.
  void AppendToFormData(FormData& form_data) const override;

 protected:
  std::u16string ValueMissingText() const override;
  // Its button, and after it the name of its file.
  void CreateShadowSubtree(ShadowRoot& root) override;

 private:
  std::u16string ButtonLabel() const;
  std::u16string FileStatusText() const;

  cppgc::Member<FileList> file_list_;
  // What the button heard last, before or after it was made. As in Blink, an
  // input that was disabled before it became one for files has a button that is
  // not.
  bool is_button_disabled_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_FILE_INPUT_TYPE_H_
