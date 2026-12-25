// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2007, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All rights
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

#include "mitto/dom/css_style_sheet.h"

#include <utility>
#include <variant>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_css_style_sheet.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/cssom_parser.h"
#include "mitto/css/style_sheet_changes.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/dom/css_import_rule.h"
#include "mitto/dom/css_rule.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_sheet_contents.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"

namespace mitto {

// static
CSSStyleSheet* CSSStyleSheet::Create(
    const bindings::CSSStyleSheetInit& options,
    bindings::ExceptionState& exception_state) {
  Document& document = Window::Current().GetDocument();
  GURL base_url = document.BaseUrl();
  // An option of the feature CSSStyleSheetInitBaseURL, which is off in Chrome.
  if (options.base_url) {
    base_url = document.CompleteUrl(*options.base_url);
    if (!base_url.is_valid()) {
      exception_state.ThrowDOMException(
          "NotAllowedError",
          "The 'baseURL' provided in CSSStyleSheetInit is invalid.");
      return nullptr;
    }
  }
  CSSStyleSheet* const sheet = CreateConstructed(document, base_url);
  if (const auto* text = std::get_if<std::u16string>(&options.media)) {
    sheet->media_queries_ = ParseMediaText(*text);
  } else {
    sheet->media_queries_ = std::make_unique<MediaQuerySet>(
        std::get<MediaList*>(options.media)->Queries().Queries());
  }
  sheet->is_alternate_ = options.alternate;
  sheet->disabled_ = options.disabled;
  return sheet;
}

// static
CSSStyleSheet* CSSStyleSheet::CreateForModule(Document& document,
                                              const GURL& base_url,
                                              std::u16string_view text) {
  CSSStyleSheet* const sheet = CreateConstructed(document, base_url);
  sheet->SetText(text);
  return sheet;
}

// static
CSSStyleSheet* CSSStyleSheet::CreateConstructed(Document& document,
                                                const GURL& base_url) {
  // As Blink's, which takes no encoding of the document's, so that the queries
  // of the sheet's URLs are in UTF-8, and the document's referrer and policy as
  // they are now.
  StyleSheetReferrer referrer;
  referrer.referrer = document.OutgoingReferrer();
  referrer.policy = document.GetReferrerPolicy();
  auto* const contents = bindings::MakeGarbageCollected<StyleSheetContents>(
      document, base_url, GURL(), std::move(referrer),
      /*charset=*/std::string(), /*owner=*/nullptr, /*owner_rule=*/nullptr);
  contents->ParseAuthorStyleSheet(std::u16string_view());
  return bindings::MakeGarbageCollected<CSSStyleSheet>(*contents, document);
}

CSSStyleSheet::CSSStyleSheet(StyleSheetContents& contents, Node& owner_node)
    : contents_(&contents),
      owner_node_(&owner_node),
      media_queries_(std::make_unique<MediaQuerySet>()) {}

CSSStyleSheet::CSSStyleSheet(StyleSheetContents& contents,
                             CSSImportRule& owner_rule)
    : contents_(&contents),
      owner_rule_(&owner_rule),
      media_queries_(std::make_unique<MediaQuerySet>()) {}

CSSStyleSheet::CSSStyleSheet(StyleSheetContents& contents,
                             Document& constructor_document)
    : contents_(&contents),
      constructor_document_(&constructor_document),
      media_queries_(std::make_unique<MediaQuerySet>()) {}

CSSStyleSheet::~CSSStyleSheet() = default;

const bindings::WrapperTypeInfo* CSSStyleSheet::GetWrapperTypeInfo() const {
  return &bindings::V8CSSStyleSheet::kWrapperTypeInfo;
}

void CSSStyleSheet::Trace(cppgc::Visitor* visitor) const {
  StyleSheet::Trace(visitor);
  visitor->Trace(contents_);
  visitor->Trace(owner_node_);
  visitor->Trace(owner_rule_);
  visitor->Trace(constructor_document_);
  visitor->RegisterWeakCallbackMethod<CSSStyleSheet,
                                      &CSSStyleSheet::ProcessAdoptingTrees>(
      this);
  visitor->Trace(css_rules_);
  visitor->Trace(media_);
}

std::u16string CSSStyleSheet::Type() const {
  return u"text/css";
}

std::optional<std::u16string> CSSStyleSheet::Href() const {
  const GURL& url = contents_->OriginalUrl();
  return url.is_empty()
             ? std::nullopt
             : std::optional(base::UTF8ToUTF16(url.possibly_invalid_spec()));
}

Node* CSSStyleSheet::OwnerNode() const {
  return owner_node_.Get();
}

CSSStyleSheet* CSSStyleSheet::ParentStyleSheet() const {
  return owner_rule_ ? owner_rule_->ParentStyleSheet() : nullptr;
}

std::optional<std::u16string> CSSStyleSheet::Title() const {
  return title_.empty() ? std::nullopt : std::optional(title_);
}

MediaList* CSSStyleSheet::Media() {
  // https://drafts.csswg.org/cssom/#dom-cssimportrule-media
  if (owner_rule_) {
    return owner_rule_->Media();
  }
  if (!media_) {
    media_ = bindings::MakeGarbageCollected<MediaList>(*this, /*rule=*/nullptr);
  }
  return media_.Get();
}

bool CSSStyleSheet::Disabled() const {
  return disabled_;
}

void CSSStyleSheet::SetDisabled(bool disabled) {
  if (disabled != disabled_) {
    disabled_ = disabled;
    DidChange();
  }
}

CSSRule* CSSStyleSheet::OwnerRule() const {
  return owner_rule_.Get();
}

CSSRuleList* CSSStyleSheet::CssRules(
    bindings::ExceptionState& exception_state) {
  if (!contents_->IsOriginClean()) {
    exception_state.ThrowDOMException("SecurityError", "Cannot access rules");
    return nullptr;
  }
  if (!css_rules_) {
    css_rules_ = bindings::MakeGarbageCollected<CSSRuleList>(*this);
  }
  return css_rules_.Get();
}

CSSStyleSheet::RuleMutationScope::RuleMutationScope(CSSStyleSheet* sheet)
    : sheet_(sheet) {
  if (sheet_) {
    sheet_->contents_->WillChangeRules();
  }
}

CSSStyleSheet::RuleMutationScope::~RuleMutationScope() {
  if (sheet_) {
    sheet_->DidChange();
  }
}

uint32_t CSSStyleSheet::InsertRule(const std::u16string& text,
                                   uint32_t index,
                                   bindings::ExceptionState& exception_state) {
  if (!contents_->IsOriginClean()) {
    exception_state.ThrowDOMException("SecurityError",
                                      "Cannot access StyleSheet to insertRule");
    return 0;
  }
  if (index > RuleCount()) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        base::StrCat({"The index provided (", base::NumberToString(index),
                      ") is larger than the maximum index (",
                      base::NumberToString(RuleCount()), ")."}));
    return 0;
  }
  scoped_refptr<const StyleRuleBase> rule =
      ParseCssRule(text, contents_->ParserContext(),
                   &contents_->Rules().namespaces, CssNestingContext());
  if (!rule) {
    exception_state.ThrowDOMException(
        "SyntaxError", base::StrCat({"Failed to parse the rule '",
                                     base::UTF16ToUTF8(text), "'."}));
    return 0;
  }
  const RuleMutationScope scope(this);
  if (constructor_document_ && StyleRuleImport::Is(*rule)) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        "Can't insert @import rules into a constructed stylesheet.");
    return 0;
  }
  const bool is_namespace = StyleRuleNamespace::Is(*rule);
  if (!contents_->InsertRule(index, std::move(rule))) {
    if (is_namespace) {
      exception_state.ThrowDOMException("InvalidStateError",
                                        "Failed to insert the rule");
    } else {
      exception_state.ThrowDOMException("HierarchyRequestError",
                                        "Failed to insert the rule.");
    }
    return 0;
  }
  if (css_rules_) {
    css_rules_->DidInsert(index);
  }
  return index;
}

void CSSStyleSheet::DeleteRule(uint32_t index,
                               bindings::ExceptionState& exception_state) {
  if (!contents_->IsOriginClean()) {
    exception_state.ThrowDOMException("SecurityError",
                                      "Cannot access StyleSheet to deleteRule");
    return;
  }
  const size_t count = RuleCount();
  if (index >= count) {
    exception_state.ThrowDOMException(
        "IndexSizeError",
        count == 0
            ? "Style sheet is empty (length 0)."
            : base::StrCat({"The index provided (", base::NumberToString(index),
                            ") is larger than the maximum index (",
                            base::NumberToString(count - 1), ")."}));
    return;
  }
  const RuleMutationScope scope(this);
  if (!contents_->DeleteRule(index)) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Failed to delete rule");
    return;
  }
  if (css_rules_) {
    css_rules_->DidDelete(index);
  }
}

CSSRuleList* CSSStyleSheet::Rules(bindings::ExceptionState& exception_state) {
  return CssRules(exception_state);
}

int32_t CSSStyleSheet::AddRule(const std::u16string& selector,
                               const std::u16string& style,
                               std::optional<uint32_t> index,
                               bindings::ExceptionState& exception_state) {
  InsertRule(
      base::StrCat({selector, u" { ", style, style.empty() ? u"" : u" ", u"}"}),
      index.value_or(static_cast<uint32_t>(RuleCount())), exception_state);
  return -1;
}

void CSSStyleSheet::RemoveRule(uint32_t index,
                               bindings::ExceptionState& exception_state) {
  DeleteRule(index, exception_state);
}

v8::Local<v8::Promise> CSSStyleSheet::Replace(
    const std::u16string& text,
    bindings::ExceptionState& exception_state) {
  if (!constructor_document_) {
    exception_state.ThrowDOMException(
        "NotAllowedError",
        "Can't call replace on non-constructed CSSStyleSheets.");
    return {};
  }
  SetText(text);
  v8::Isolate* const isolate = exception_state.GetIsolate();
  return bindings::PromiseResolve(isolate, bindings::ToV8(isolate, this));
}

void CSSStyleSheet::ReplaceSync(const std::u16string& text,
                                bindings::ExceptionState& exception_state) {
  if (!constructor_document_) {
    exception_state.ThrowDOMException(
        "NotAllowedError",
        "Can't call replaceSync on non-constructed CSSStyleSheets.");
    return;
  }
  SetText(text);
}

void CSSStyleSheet::SetText(std::u16string_view text) {
  if (css_rules_) {
    css_rules_->DidClear();
  }
  const RuleMutationScope scope(this);
  if (!contents_->ReplaceText(text)) {
    return;
  }
  // Document::AddConsoleMessage(): nothing once the document's window has lost
  // its frame.
  if (Window* const window = constructor_document_->DefaultView();
      window && !window->LostFrame()) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "@import rules are not allowed here. See "
        "https://github.com/WICG/construct-stylesheets/issues/"
        "119#issuecomment-588352418.");
  }
}

void CSSStyleSheet::ClearOwnerNode() {
  DidChange();
  contents_->ClearOwner();
  owner_node_ = nullptr;
}

void CSSStyleSheet::WasAdoptedByTree(Node& tree_root) {
  ++adopting_trees_[&tree_root];
  if (tree_root.IsConnected()) {
    tree_root.GetDocument().DidChangeStyleSheets(tree_root);
  }
}

void CSSStyleSheet::WasRemovedFromTree(Node& tree_root) {
  // None is there where a refused sheet has taken the count of one that its
  // list still has.
  if (const auto it = adopting_trees_.find(&tree_root);
      it != adopting_trees_.end() && --it->second == 0) {
    adopting_trees_.erase(it);
  }
  if (tree_root.IsConnected()) {
    tree_root.GetDocument().DidChangeStyleSheets(tree_root);
  }
}

void CSSStyleSheet::ProcessAdoptingTrees(const cppgc::LivenessBroker& broker) {
  absl::erase_if(adopting_trees_, [&broker](const auto& tree) {
    return !broker.IsHeapObjectAlive(tree.first);
  });
}

bool CSSStyleSheet::CanBeActivated(std::u16string_view preferred_name) const {
  if (disabled_) {
    return false;
  }
  // A processing instruction has no element's attributes.
  const Element* const owner =
      owner_node_ && owner_node_->IsElementNode()
          ? static_cast<const Element*>(owner_node_.Get())
          : nullptr;
  const auto* const link = owner && owner->HasHTMLTagName(u"link")
                               ? static_cast<const HTMLLinkElement*>(owner)
                               : nullptr;
  if (owner && !link && owner->IsInShadowTree()) {
    return true;
  }
  if (!(link && link->IsEnabledViaScript()) && !title_.empty() &&
      title_ != preferred_name) {
    return false;
  }
  // CSSStyleSheet::IsAlternate(), which looks for the text anywhere in rel.
  const std::u16string* const rel =
      owner ? owner->FindAttribute(u"rel") : nullptr;
  const bool is_alternate =
      owner_node_ ? rel && rel->find(u"alternate") != std::u16string::npos
                  : is_alternate_;
  return !is_alternate || !title_.empty();
}

void CSSStyleSheet::ReplaceChildRule(
    const StyleRuleBase& old_rule,
    scoped_refptr<const StyleRuleBase> new_rule) {
  const RuleMutationScope scope(this);
  contents_->ReplaceRule(old_rule, std::move(new_rule));
}

const MediaQuerySet& CSSStyleSheet::MediaQueries() const {
  return *media_queries_;
}

void CSSStyleSheet::SetMediaQueries(
    std::unique_ptr<const MediaQuerySet> queries) {
  media_queries_ = std::move(queries);
  DidChange();
}

size_t CSSStyleSheet::RuleCount() const {
  return mitto::RuleCount(contents_->Rules());
}

CSSRule* CSSStyleSheet::CreateRuleAt(size_t index) {
  scoped_refptr<const StyleRuleBase> rule = RuleAt(contents_->Rules(), index);
  if (const std::optional<size_t> import =
          ImportIndexAt(contents_->Rules(), index)) {
    return CSSImportRule::Create(std::move(rule), contents_->ImportAt(*import),
                                 *this);
  }
  return CSSRule::Create(std::move(rule), this, /*parent_rule=*/nullptr);
}

void CSSStyleSheet::DidChange() {
  // CSSStyleSheet::DidMutate(): what changes in an imported sheet, which no
  // node owns, shows only with the next change of another.
  Node* const owner = owner_node_.Get();
  if (owner && owner->IsConnected()) {
    owner->GetDocument().DidChangeStyleSheets(owner->TreeRoot());
  }
  for (const auto& [root, count] : adopting_trees_) {
    if (root->IsConnected()) {
      root->GetDocument().DidChangeStyleSheets(*root);
    }
  }
}

}  // namespace mitto
