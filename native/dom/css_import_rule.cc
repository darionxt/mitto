// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2002, 2006, 2008, 2012 Apple Inc. All rights reserved.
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

#include "mitto/dom/css_import_rule.h"

#include <utility>

#include "base/strings/strcat.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_css_import_rule.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/style_rule_changes.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/style_sheet_contents.h"

namespace mitto {

// static
CSSImportRule* CSSImportRule::Create(scoped_refptr<const StyleRuleBase> rule,
                                     StyleSheetImport& import,
                                     CSSStyleSheet& parent) {
  auto* const wrapper =
      bindings::MakeGarbageCollected<CSSImportRule>(std::move(rule), import);
  wrapper->SetParentStyleSheet(parent);
  return wrapper;
}

CSSImportRule::CSSImportRule(scoped_refptr<const StyleRuleBase> rule,
                             StyleSheetImport& import)
    : CSSRule(std::move(rule)), import_(&import) {}

CSSImportRule::~CSSImportRule() = default;

const bindings::WrapperTypeInfo* CSSImportRule::GetWrapperTypeInfo() const {
  return &bindings::V8CSSImportRule::kWrapperTypeInfo;
}

void CSSImportRule::Trace(cppgc::Visitor* visitor) const {
  CSSRule::Trace(visitor);
  visitor->Trace(import_);
  visitor->Trace(media_);
  visitor->Trace(style_sheet_);
}

std::u16string CSSImportRule::Href() const {
  return Import().Href();
}

MediaList* CSSImportRule::Media() {
  if (!media_) {
    media_ = bindings::MakeGarbageCollected<MediaList>(*this, this);
  }
  return media_.Get();
}

CSSStyleSheet* CSSImportRule::StyleSheet() {
  if (!style_sheet_ && import_->StyleSheet()) {
    style_sheet_ = bindings::MakeGarbageCollected<CSSStyleSheet>(
        *import_->StyleSheet(), *this);
  }
  return style_sheet_.Get();
}

std::optional<std::u16string> CSSImportRule::LayerName() const {
  const CssLayerName& name = Import().LayerName();
  return name.empty() ? std::nullopt : std::optional(CssLayerNameText(name));
}

std::optional<std::u16string> CSSImportRule::SupportsText() const {
  return Import().SupportsText();
}

std::u16string CSSImportRule::CssText() const {
  std::u16string text = u"@import url(";
  SerializeString(Href(), text);
  Import().Modifiers().AppendCssText(text);
  text += u')';
  if (const std::optional<std::u16string> layer = LayerName()) {
    text += u" layer";
    if (!layer->empty()) {
      base::StrAppend(&text, {u"(", *layer, u")"});
    }
  }
  if (const std::optional<std::u16string> supports = SupportsText()) {
    base::StrAppend(&text, {u" supports(", *supports, u")"});
  }
  const std::u16string media = MediaQueries().MediaText();
  base::StrAppend(&text, {media.empty() ? u"" : u" ", media, u";"});
  return text;
}

const MediaQuerySet& CSSImportRule::MediaQueries() const {
  return Import().MediaQueries();
}

void CSSImportRule::SetMediaQueries(
    std::unique_ptr<const MediaQuerySet> queries) {
  ReplaceRule(WithMediaQueries(Import(), std::move(queries)));
}

const StyleRuleImport& CSSImportRule::Import() const {
  return To<StyleRuleImport>(Rule());
}

}  // namespace mitto
