// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2007, 2012 Apple Inc. All rights reserved.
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
// CSSStyleSheet: a style sheet as a page sees it, over the rules that
// StyleSheetContents holds.
//
// Upstream: third_party/blink/renderer/core/css/css_style_sheet.h
// Upstream: third_party/blink/renderer/core/css/css_style_sheet.cc

#ifndef MITTO_DOM_CSS_STYLE_SHEET_H_
#define MITTO_DOM_CSS_STYLE_SHEET_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/media_query.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_rule_list.h"
#include "mitto/dom/media_list.h"
#include "mitto/dom/style_sheet.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/liveness-broker.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

class GURL;

namespace v8 {
class Promise;
}  // namespace v8

namespace mitto {

namespace bindings {
class ExceptionState;
struct CSSStyleSheetInit;
}  // namespace bindings

class CSSImportRule;
class CSSRule;
class Document;
class Element;
class Node;
class StyleSheetContents;

// https://drafts.csswg.org/cssom/#the-cssstylesheet-interface
class CSSStyleSheet final : public StyleSheet,
                            public CSSRuleList::Owner,
                            public MediaList::Owner {
 public:
  // https://drafts.csswg.org/cssom/#dom-cssstylesheet-cssstylesheet, of the
  // current window's document.
  static CSSStyleSheet* Create(const bindings::CSSStyleSheetInit& options,
                               bindings::ExceptionState& exception_state);
  // The sheet of a CSS module at `base_url`, which the trees of `document` can
  // adopt: https://html.spec.whatwg.org/C/#creating-a-css-module-script
  static CSSStyleSheet* CreateForModule(Document& document,
                                        const GURL& base_url,
                                        std::u16string_view text);

  // The sheet of `owner_node`, a link or a style element, or of `owner_rule`.
  CSSStyleSheet(StyleSheetContents& contents, Element& owner_node);
  CSSStyleSheet(StyleSheetContents& contents, CSSImportRule& owner_rule);
  // One that a page constructs, of `constructor_document`.
  CSSStyleSheet(StyleSheetContents& contents, Document& constructor_document);
  ~CSSStyleSheet() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // StyleSheet:
  std::u16string Type() const override;
  std::optional<std::u16string> Href() const override;
  Node* OwnerNode() const override;
  CSSStyleSheet* ParentStyleSheet() const override;
  std::optional<std::u16string> Title() const override;
  MediaList* Media() override;
  bool Disabled() const override;
  void SetDisabled(bool disabled) override;

  // The other members of the interface. One that reads or changes the rules
  // throws a SecurityError for a sheet of another origin.
  CSSRule* OwnerRule() const;
  CSSRuleList* CssRules(bindings::ExceptionState& exception_state);
  uint32_t InsertRule(const std::u16string& text,
                      uint32_t index,
                      bindings::ExceptionState& exception_state);
  void DeleteRule(uint32_t index, bindings::ExceptionState& exception_state);
  // https://drafts.csswg.org/cssom/#legacy-css-style-sheet-members
  CSSRuleList* Rules(bindings::ExceptionState& exception_state);
  int32_t AddRule(const std::u16string& selector,
                  const std::u16string& style,
                  std::optional<uint32_t> index,
                  bindings::ExceptionState& exception_state);
  void RemoveRule(uint32_t index, bindings::ExceptionState& exception_state);
  // https://drafts.csswg.org/cssom/#dom-cssstylesheet-replace, which parses
  // the text at once, as Blink does.
  v8::Local<v8::Promise> Replace(const std::u16string& text,
                                 bindings::ExceptionState& exception_state);
  void ReplaceSync(const std::u16string& text,
                   bindings::ExceptionState& exception_state);

  // While a rule of `sheet` changes, or a rule that is in none. As in Blink, a
  // setter that opens one before it reads its text makes a change of text that
  // does not parse, too.
  class RuleMutationScope {
    STACK_ALLOCATED();

   public:
    explicit RuleMutationScope(CSSStyleSheet* sheet);
    RuleMutationScope(const RuleMutationScope&) = delete;
    RuleMutationScope& operator=(const RuleMutationScope&) = delete;
    ~RuleMutationScope();

   private:
    CSSStyleSheet* const sheet_;
  };

  StyleSheetContents& Contents() const { return *contents_; }
  // The title of the element that owns it.
  void SetTitle(std::u16string_view title) { title_ = title; }
  // StyleSheetContents' ClearOwner() too: the sheet is none of its element's.
  void ClearOwnerNode();
  // The document that a page constructed the sheet in, the only one whose trees
  // can adopt it, or null for a sheet of an element or a rule.
  Document* ConstructorDocument() const { return constructor_document_.Get(); }
  // The tree of `tree_root`, a document or a shadow root of the same document,
  // has the sheet once more in its adoptedStyleSheets, or once less.
  void WasAdoptedByTree(Node& tree_root);
  void WasRemovedFromTree(Node& tree_root);
  // Whether it applies where the name of the preferred set of sheets is
  // `preferred_name`, if its media match:
  // https://drafts.csswg.org/cssom/#css-style-sheet-collections
  bool CanBeActivated(std::u16string_view preferred_name) const;

  // Puts `new_rule` in place of `old_rule`, one at the top of the sheet.
  void ReplaceChildRule(const StyleRuleBase& old_rule,
                        scoped_refptr<const StyleRuleBase> new_rule);

  // MediaList::Owner:
  const MediaQuerySet& MediaQueries() const override;
  void SetMediaQueries(std::unique_ptr<const MediaQuerySet> queries) override;

 private:
  // An empty one of `document`, whose URLs resolve against `base_url`.
  static CSSStyleSheet* CreateConstructed(Document& document,
                                          const GURL& base_url);

  // CSSRuleList::Owner:
  size_t RuleCount() const override;
  CSSRule* CreateRuleAt(size_t index) override;

  // Tells the document of the element that owns the sheet, or of the trees that
  // adopt it, that the style it gives is another.
  void DidChange();
  // CSSStyleSheet::SetText(), of a constructed sheet.
  void SetText(std::u16string_view text);
  // Forgets the trees that the collector frees.
  void ProcessAdoptingTrees(const cppgc::LivenessBroker& broker);

  const cppgc::Member<StyleSheetContents> contents_;
  cppgc::Member<Element> owner_node_;
  const cppgc::Member<CSSImportRule> owner_rule_;
  const cppgc::Member<Document> constructor_document_;
  // The roots of the trees that adopt it, each with how often its
  // adoptedStyleSheets has the sheet, as Blink's HeapHashMap of WeakMembers.
  absl::flat_hash_map<Node*, size_t> adopting_trees_;
  std::unique_ptr<const MediaQuerySet> media_queries_;
  std::u16string title_;
  bool disabled_ = false;
  // The `alternate` that it was constructed with.
  bool is_alternate_ = false;
  // Null until a page asks for them.
  cppgc::Member<CSSRuleList> css_rules_;
  cppgc::Member<MediaList> media_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_STYLE_SHEET_H_
