// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2007, 2012 Apple Inc. All rights reserved.
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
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
// The contents of a style sheet: its rules, as the parser in native/css gives
// them, and its imports, each fetched through the document's ResourceFetcher
// with the sheet's URL as referrer, as Blink's StyleRuleImport fetches one,
// with their own sheets, which import in turn. A sheet is loading until each of
// its imports has loaded, and its owner, a link or a style element, hears of it
// then.
//
// Upstream: third_party/blink/renderer/core/css/style_sheet_contents.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_import.cc

#ifndef MITTO_DOM_STYLE_SHEET_CONTENTS_H_
#define MITTO_DOM_STYLE_SHEET_CONTENTS_H_

#include <stddef.h>

#include <memory>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/resource.h"
#include "mitto/style/rule_set.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class InlineStyleSheet;
class MediaQueryEvaluator;
class StyleSheetImport;
class CssUrlData;
struct CssUrlRequestModifiers;
struct FetchParameters;

// What owns a top-level sheet: a link's or a style element's.
class StyleSheetOwner : public cppgc::GarbageCollectedMixin {
 public:
  // Node::NotifyLoadedSheetAndAllCriticalSubresources(): the sheet and its
  // imports have all loaded, `error` if an import of the sheet failed. Returns
  // false if the owner still makes the sheet, and hears of it again.
  virtual bool SheetLoaded(bool error) = 0;
  // Node::SetToPendingState(): an import that a script inserted loads, in a
  // sheet that had loaded, and SheetLoaded() comes again.
  virtual void SetToPendingState() = 0;
  // An import that a script inserted into a copy of a sheet has come. Its
  // rules apply, though no load comes again and the list of the sheets stays
  // as it was, as in Chrome.
  virtual void DidLoadImportOfCopy() = 0;
};

// CSSParserContext's referrer, which the sheet's imports go with.
struct StyleSheetReferrer {
  // kClientReferrer for the document's, or the URL of a fetched sheet.
  std::string referrer = kClientReferrer;
  // The policy that a fetched sheet's response names, or kDefault for the
  // document's.
  FetchReferrerPolicy policy = FetchReferrerPolicy::kDefault;
};

// CSSStyleSheetResource::GetReferrerPolicy(): the policy that a fetched
// sheet's Referrer-Policy header names, without the legacy keywords, or
// kDefault for none, which leaves its imports to the document's.
FetchReferrerPolicy StyleSheetReferrerPolicy(const Resource& resource);

// Gives `params` the referrer of a style sheet, as StyleSheetReferrer has it,
// if the Session takes it: a URL of the document's origin, or the final one of
// a response that the document has had whole, as a sheet's of another origin
// is. A sheet whose URL is not HTTP's has none.
void SetStyleSheetReferrer(const Document& document,
                           const std::string& referrer,
                           FetchParameters& params);
// Gives `params` what the modifiers of its url() say, over what it has.
void ApplyUrlRequestModifiers(const CssUrlRequestModifiers& modifiers,
                              FetchParameters& params);
// Gives `params` what a url() of a value says of the fetch of its image or
// font: where it goes, the referrer of the sheet that has it, under Chrome's
// own policy unless the sheet's response names one, and its modifiers.
void PrepareFetchOfCssUrl(const Document& document,
                          const CssUrlData& url,
                          FetchParameters& params);

class StyleSheetContents final
    : public cppgc::GarbageCollected<StyleSheetContents> {
 public:
  // A sheet of `owner`, a top-level one, or of `owner_rule`, an imported
  // one. Its imports resolve against `base_url`, or against what the document's
  // is then for one that never came, whose `base_url` is null.
  StyleSheetContents(Document& document,
                     GURL base_url,
                     GURL original_url,
                     StyleSheetReferrer referrer,
                     std::string charset,
                     StyleSheetOwner* owner,
                     StyleSheetImport* owner_rule);
  StyleSheetContents(const StyleSheetContents&) = delete;
  StyleSheetContents& operator=(const StyleSheetContents&) = delete;
  ~StyleSheetContents();

  void Trace(cppgc::Visitor* visitor) const;

  const GURL& BaseUrl() const { return base_url_; }
  const GURL& OriginalUrl() const { return original_url_; }
  StyleSheetContents* ParentStyleSheet() const;
  Document* GetDocument() const { return document_.Get(); }
  // SingleOwnerDocument(): the document of the top-level sheet's owner, or null
  // once that has let go of it, from when no import of it is fetched.
  Document* OwnerDocument() const;
  const StyleSheetReferrer& Referrer() const { return referrer_; }
  const std::string& Charset() const { return charset_; }
  // None until its text is parsed.
  const StyleSheetRules& Rules() const { return *rules_; }
  // What its text was parsed in, and text for another rule of it is.
  const scoped_refptr<const CssParserContext>& ParserContext() const {
    return parser_context_;
  }
  // The fetch of the import at `index` of Rules().import_rules.
  StyleSheetImport& ImportAt(size_t index) const { return *imports_[index]; }

  // EnsureRuleSet(): its rules and those of its imports that apply where the
  // media are those of `evaluator`.
  scoped_refptr<const RuleSet> EnsureRuleSet(
      const MediaQueryEvaluator& evaluator);
  // The same in a set of its own, whose anonymous layers no other has.
  scoped_refptr<const RuleSet> CreateUnconnectedRuleSet(
      const MediaQueryEvaluator& evaluator) const;

  // CSSStyleSheet::WillMutateRules(), before each change of its rules, which
  // CSSStyleSheet::RuleMutationScope calls.
  void WillChangeRules();
  // What the CSSOM changes, as native/css/style_sheet_changes.h has it. An
  // import that comes is fetched, and one that goes is none of this sheet's.
  bool InsertRule(size_t index, scoped_refptr<const StyleRuleBase> rule);
  bool DeleteRule(size_t index);
  void ReplaceRule(const StyleRuleBase& old_rule,
                   scoped_refptr<const StyleRuleBase> new_rule);

  // ParseAuthorStyleSheet(): reads the sheet's text and fetches its imports.
  void ParseAuthorStyleSheet(std::u16string_view text);
  // CSSStyleSheet::SetText(): puts the rules of `text` in place of those of a
  // constructed sheet, in the context that it was made in. Returns whether the
  // text had an @import, which such a sheet leaves out.
  bool ReplaceText(std::u16string_view text);
  // Whether an import of it, or of what it imports, still loads.
  bool IsLoading() const;
  // CheckLoaded(): tells its parent, or its owner, once nothing loads.
  void CheckLoaded();
  // StyleSheetContents::SetReferencedFromResource(): the resource that it came
  // from keeps it for the next link that loads the same, as it has no imports
  // and did not fail.
  void SetReferencedFromResource() { is_referenced_from_resource_ = true; }
  // What it shares with the sheets of other `style` elements, or null.
  void SetInlineStyleSheet(InlineStyleSheet* sheet) { inline_sheet_ = sheet; }
  // An import of it loads: its owner hears of that if it took the sheet for
  // one that had loaded, as StyleRuleImport::RequestStyleSheet() tells it.
  void ImportStartedLoading();
  // NotifyLoadedSheet(): an import of it failed, which its owner hears of.
  void SetLoadErrorOccurred() { did_load_error_occur_ = true; }
  // Lets go of its owner, which hears of nothing more.
  void ClearOwner() { owner_ = nullptr; }
  // Whether the top-level sheet blocks rendering, which boosts the fetch of
  // each import under it, as SetRenderBlocking() has it.
  bool RenderBlocking() const { return render_blocking_; }
  // CSSParserContext::IsOriginClean(): whether the document may read the
  // sheet, whose imports have no entries of their own otherwise.
  bool IsOriginClean() const { return origin_clean_; }
  void SetOriginClean(bool origin_clean) { origin_clean_ = origin_clean; }
  void SetRenderBlocking(bool render_blocking) {
    render_blocking_ = render_blocking;
  }

 private:
  // ClearRuleSet(): the rules of this sheet, and so of those that import it,
  // are others.
  void ClearRuleSet();
  StyleSheetWithImports WithImports() const;

  cppgc::WeakMember<Document> document_;
  const GURL base_url_;
  const GURL original_url_;
  const StyleSheetReferrer referrer_;
  const std::string charset_;
  cppgc::WeakMember<StyleSheetOwner> owner_;
  cppgc::WeakMember<StyleSheetImport> owner_rule_;
  scoped_refptr<const CssParserContext> parser_context_;
  // Never null.
  std::unique_ptr<StyleSheetRules> rules_;
  // One for each of `rules_->import_rules`.
  HeapVector<StyleSheetImport> imports_;
  // Null until it is asked for.
  scoped_refptr<const RuleSet> rule_set_;
  // Whether its owner has heard that it has loaded.
  bool load_completed_ = false;
  bool is_referenced_from_resource_ = false;
  cppgc::Member<InlineStyleSheet> inline_sheet_;
  // Whether Blink's CSSStyleSheet has a copy of what it was made with, since
  // others may have that too. A copy tells the owner nothing of the imports
  // that come to it, and does not block rendering.
  bool is_copy_ = false;
  bool did_load_error_occur_ = false;
  bool render_blocking_ = false;
  bool origin_clean_ = true;
};

// The fetch of an @import rule, and the sheet that came of it, which Blink's
// StyleRuleImport itself holds.
class StyleSheetImport final : public cppgc::GarbageCollected<StyleSheetImport>,
                               public ResourceClient {
 public:
  StyleSheetImport(StyleSheetContents& parent,
                   scoped_refptr<const StyleRuleImport> rule);
  ~StyleSheetImport();

  void Trace(cppgc::Visitor* visitor) const override;

  StyleSheetContents* ParentStyleSheet() const { return parent_.Get(); }
  void ClearParentStyleSheet() { parent_ = nullptr; }
  // The sheet that came, or null. One that failed to load is empty.
  StyleSheetContents* StyleSheet() const { return style_sheet_.Get(); }
  // RequestStyleSheet().
  void RequestStyleSheet();
  bool IsLoading() const;

  // ResourceClient:
  void NotifyFinished(Resource& resource) override;

 private:
  // ResourceForBlockedRequest(): a request that the fetcher cannot start, of
  // a document of no window or of a URL that does not resolve, fails at once,
  // as a style sheet that Blink blocks tells its client, its type taking a
  // synchronous cache hit. The sheet that comes of it is empty.
  void FailBlockedRequest(const GURL& url);

  cppgc::WeakMember<Document> document_;
  // Null once the rule has gone from the sheet.
  cppgc::WeakMember<StyleSheetContents> parent_;
  const scoped_refptr<const StyleRuleImport> rule_;
  cppgc::Member<Resource> resource_;
  cppgc::Member<StyleSheetContents> style_sheet_;
  bool loading_ = false;
};

// A fetched style sheet's text, and the encoding that decoded it, which its
// imports ask for, as Blink gives a sheet's parser context
// CSSStyleSheetResource::Encoding().
struct DecodedStyleSheet {
  std::u16string text;
  std::string encoding;
};

// CSSStyleSheetResource::SheetText(): the text of a fetched style sheet,
// decoded by a byte order mark, else its response's charset, else @charset,
// else the charset hint of the request that made it; or nothing for one that
// failed, or whose Content-Type is not text/css, none or
// application/x-unknown-content-type, unless `lax`, for a sheet of the
// document's origin in quirks mode.
DecodedStyleSheet DecodeStyleSheet(const Resource& resource, bool lax);

// Whether a sheet's text is held to its MIME type laxly: one that is not
// opaque, in a document in quirks mode.
bool IsLaxMimeTypeCheck(const Document& document, const Resource& resource);

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_SHEET_CONTENTS_H_
