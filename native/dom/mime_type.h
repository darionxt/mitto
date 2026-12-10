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
//
// The HTML Standard's MimeType: one of the PDF viewer's two mime types, as
// Blink's DOMMimeType gives them.
//
// Upstream: third_party/blink/renderer/modules/plugins/dom_mime_type.cc

#ifndef MITTO_DOM_MIME_TYPE_H_
#define MITTO_DOM_MIME_TYPE_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Plugin;
class PluginArray;

class MimeType final : public bindings::ScriptWrappable {
 public:
  // A mime type of the plugin named `plugin_name` of `plugins`, the window's
  // navigator.plugins.
  static MimeType* Create(PluginArray* plugins,
                          std::u16string type,
                          std::u16string suffixes,
                          std::u16string description,
                          std::u16string plugin_name);

  MimeType(PluginArray* plugins,
           std::u16string type,
           std::u16string suffixes,
           std::u16string description,
           std::u16string plugin_name);
  ~MimeType() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Type() const;
  std::u16string Suffixes() const;
  std::u16string Description() const;
  // The plugin of navigator.plugins that has its plugin's name, as Blink
  // looks it up: a page lets plugins run unless its settings say otherwise,
  // which a Session's do not.
  Plugin* EnabledPlugin() const;

 private:
  const cppgc::Member<PluginArray> plugins_;
  const std::u16string type_;
  const std::u16string suffixes_;
  const std::u16string description_;
  const std::u16string plugin_name_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MIME_TYPE_H_
