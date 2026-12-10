// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
// MA 02110-1301 USA

#include "mitto/dom/mime_type.h"

#include <utility>

#include "mitto/bindings/v8_mime_type.h"
#include "mitto/dom/plugin_array.h"

namespace mitto {

// static
MimeType* MimeType::Create(PluginArray* plugins,
                           std::u16string type,
                           std::u16string suffixes,
                           std::u16string description,
                           std::u16string plugin_name) {
  return bindings::MakeGarbageCollected<MimeType>(
      plugins, std::move(type), std::move(suffixes), std::move(description),
      std::move(plugin_name));
}

MimeType::MimeType(PluginArray* plugins,
                   std::u16string type,
                   std::u16string suffixes,
                   std::u16string description,
                   std::u16string plugin_name)
    : plugins_(plugins),
      type_(std::move(type)),
      suffixes_(std::move(suffixes)),
      description_(std::move(description)),
      plugin_name_(std::move(plugin_name)) {}

MimeType::~MimeType() = default;

const bindings::WrapperTypeInfo* MimeType::GetWrapperTypeInfo() const {
  return &bindings::V8MimeType::kWrapperTypeInfo;
}

void MimeType::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(plugins_);
}

std::u16string MimeType::Type() const {
  return type_;
}

std::u16string MimeType::Suffixes() const {
  return suffixes_;
}

std::u16string MimeType::Description() const {
  return description_;
}

Plugin* MimeType::EnabledPlugin() const {
  return plugins_->NamedItem(plugin_name_);
}

}  // namespace mitto
