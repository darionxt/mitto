// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2002, 2005, 2006, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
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
// CSSImportRule: an @import rule, and the sheet that came of its fetch.
//
// Upstream: third_party/blink/renderer/core/css/css_import_rule.h
// Upstream: third_party/blink/renderer/core/css/css_import_rule.cc

#ifndef MITTO_DOM_CSS_IMPORT_RULE_H_
#define MITTO_DOM_CSS_IMPORT_RULE_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/media_query.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/media_list.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CSSStyleSheet;
class StyleSheetImport;

// https://drafts.csswg.org/cssom/#the-cssimportrule-interface
class CSSImportRule final : public CSSRule, public MediaList::Owner {
 public:
  // The wrapper of `rule`, whose fetch is `import`, at the top of `parent`.
  static CSSImportRule* Create(scoped_refptr<const StyleRuleBase> rule,
                               StyleSheetImport& import,
                               CSSStyleSheet& parent);

  CSSImportRule(scoped_refptr<const StyleRuleBase> rule,
                StyleSheetImport& import);
  ~CSSImportRule() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. There is no sheet until it has come.
  std::u16string Href() const;
  MediaList* Media();
  CSSStyleSheet* StyleSheet();
  std::optional<std::u16string> LayerName() const;
  std::optional<std::u16string> SupportsText() const;

  // CSSRule:
  std::u16string CssText() const override;
  // MediaList::Owner:
  const MediaQuerySet& MediaQueries() const override;
  void SetMediaQueries(std::unique_ptr<const MediaQuerySet> queries) override;

 private:
  const StyleRuleImport& Import() const;

  const cppgc::Member<StyleSheetImport> import_;
  // Null until a page asks for them.
  cppgc::Member<MediaList> media_;
  cppgc::Member<CSSStyleSheet> style_sheet_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_IMPORT_RULE_H_
