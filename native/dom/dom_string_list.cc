// Copyright (C) 2010 Google Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/dom_string_list.h"

#include <algorithm>
#include <utility>

#include "mitto/bindings/v8_dom_string_list.h"

namespace mitto {

DOMStringList::DOMStringList(std::vector<std::u16string> strings)
    : strings_(std::move(strings)) {}

DOMStringList::~DOMStringList() = default;

// static
bindings::ScriptWrappable* DOMStringList::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<DOMStringList>(
      info, bindings::V8DOMStringList::kWrapperTypeInfo);
}

const bindings::WrapperTypeInfo* DOMStringList::GetWrapperTypeInfo() const {
  return &bindings::V8DOMStringList::kWrapperTypeInfo;
}

std::optional<std::u16string> DOMStringList::Item(uint32_t index) const {
  if (index >= strings_.size()) {
    return std::nullopt;
  }
  return strings_[index];
}

bool DOMStringList::Contains(const std::u16string& string) const {
  // Blink's contains() is a linear search, as the lists are short.
  return std::find(strings_.begin(), strings_.end(), string) != strings_.end();
}

void DOMStringList::Sort() {
  // CodeUnitCompareLessThan, which std::u16string's own comparison is.
  std::sort(strings_.begin(), strings_.end());
}

}  // namespace mitto
