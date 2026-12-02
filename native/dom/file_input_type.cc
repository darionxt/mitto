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

namespace mitto {

FileInputType::FileInputType(HTMLInputElement& element)
    : InputType(Type::kFile, element) {}

InputType::ValueMode FileInputType::GetValueMode() const {
  return ValueMode::kFilename;
}

std::u16string FileInputType::ValueInFilenameValueMode() const {
  // No file is ever selected.
  return std::u16string();
}

bool FileInputType::CanSetValue(std::u16string_view value) {
  // For security reasons, we don't allow setting the filename, but we do
  // allow clearing it. The HTML5 spec (as of the 10/24/08 working draft)
  // says that the value attribute isn't applicable to the file upload
  // control at all, but for now we are keeping this behavior to avoid
  // breaking existing websites that may be relying on this.
  return value.empty();
}

void FileInputType::SetValue(const std::u16string&, bool) {
  // Clearing the selected files, of which there are none.
}

}  // namespace mitto
