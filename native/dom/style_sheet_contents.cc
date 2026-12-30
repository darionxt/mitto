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

#include "mitto/dom/style_sheet_contents.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/style_sheet_changes.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/inline_style_sheet_cache.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/subresource_integrity.h"
#include "mitto/dom/window.h"
#include "mitto/encoding/content_type.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/encoding/text_resource_decoder.h"
#include "mitto/encoding/url_with_encoding.h"
#include "mitto/header_rules.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// EqualIgnoringFragmentIdentifier().
bool EqualIgnoringFragment(const GURL& a, const GURL& b) {
  GURL::Replacements no_fragment;
  no_fragment.ClearRef();
  return a.is_valid() && b.is_valid() &&
         a.ReplaceComponents(no_fragment) == b.ReplaceComponents(no_fragment);
}

}  // namespace

void SetStyleSheetReferrer(const Document& document,
                           const std::string& referrer,
                           FetchParameters& params) {
  if (referrer == kClientReferrer) {
    return;
  }
  const GURL url(referrer);
  // SecurityPolicy::GenerateReferrer(): a sheet of another scheme, such as a
  // data: URL's, is none.
  if (!url.SchemeIsHTTPOrHTTPS()) {
    params.referrer = kNoReferrer;
    return;
  }
  const Window* const window = document.DefaultView();
  const Fetcher* const fetcher = window ? window->GetFetcher() : nullptr;
  if (url.is_valid() &&
      (document.GetOrigin().IsSameOriginWith(url) ||
       (fetcher && fetcher->HasFinishedResponse(url.spec())))) {
    params.referrer = url.spec();
  }
}

void ApplyUrlRequestModifiers(const CssUrlRequestModifiers& modifiers,
                              FetchParameters& params) {
  if (modifiers.referrer_policy) {
    params.referrer_policy = FetchReferrerPolicyFromString(
        base::ASCIIToUTF16(CssValueName(*modifiers.referrer_policy)));
  }
  switch (modifiers.cross_origin) {
    case CssUrlRequestModifiers::CrossOrigin::kNotSet:
      break;
    case CssUrlRequestModifiers::CrossOrigin::kAnonymous:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kSameOrigin;
      break;
    case CssUrlRequestModifiers::CrossOrigin::kUseCredentials:
      params.mode = FetchMode::kCors;
      params.credentials = FetchCredentialsMode::kInclude;
      break;
  }
  if (modifiers.integrity) {
    params.integrity = ParseIntegrityAttribute(*modifiers.integrity, nullptr);
  }
}

void PrepareFetchOfCssUrl(const Document& document,
                          const CssUrlData& url,
                          FetchParameters& params) {
  // CSSUrlData::ResolveUrl(): one that may be dangling markup has to show it,
  // which the fetch of it blocks.
  params.url =
      url.IsPotentiallyDanglingMarkup() && !url.UnresolvedUrl().empty()
          ? document.CompleteUrlKeepingFailure(url.UnresolvedUrl())
          : url.ResolvedUrl();
  const CssReferrer* const referrer = url.Referrer();
  if (referrer) {
    params.referrer_policy = referrer->policy;
    SetStyleSheetReferrer(document, referrer->referrer, params);
  }
  ApplyUrlRequestModifiers(url.Modifiers(), params);
  if (!referrer) {
    params.referrer_policy = FetchReferrerPolicy::kNoReferrer;
  } else if (params.referrer_policy == FetchReferrerPolicy::kDefault) {
    // ReferrerUtils::MojoReferrerPolicyResolveDefault(): Chrome's own, and not
    // that of the document.
    params.referrer_policy = FetchReferrerPolicy::kStrictOriginWhenCrossOrigin;
  }
}

bool IsLaxMimeTypeCheck(const Document& document, const Resource& resource) {
  // ResourceResponse::IsCorsSameOrigin(): a basic or cors response, not an
  // opaque one.
  return document.InQuirksMode() && !resource.Response().opaque;
}

FetchReferrerPolicy StyleSheetReferrerPolicy(const Resource& resource) {
  return FetchReferrerPolicyFromHeaderValue(
      HeaderField(resource.Response().headers, "referrer-policy"));
}

DecodedStyleSheet DecodeStyleSheet(const Resource& resource, bool lax) {
  // CSSStyleSheetResource's decoder: the request's charset hint, the
  // response's charset over it, and @charset or a byte order mark over both.
  TextResourceDecoder decoder(TextResourceDecoderOptions(
      TextResourceDecoderOptions::ContentType::kCss, resource.Charset()));
  const std::string charset =
      GetMimeTypeAndCharset(
          HeaderField(resource.Response().headers, "content-type"))
          .charset;
  if (!charset.empty()) {
    decoder.SetEncoding(
        CanonicalTextEncodingName(charset),
        TextResourceDecoder::EncodingSource::kEncodingFromHttpHeader);
  }
  DecodedStyleSheet sheet;
  if (resource.ErrorOccurred()) {
    sheet.encoding = decoder.encoding();
    return sheet;
  }
  // CanUseSheet(): Content-Type as it came, before any sniffing.
  if (!lax) {
    const std::string content_type =
        GetMimeTypeAndCharset(
            HeaderField(resource.Response().headers, "content-type"))
            .mime_type;
    if (!content_type.empty() && content_type != "text/css" &&
        content_type != "application/x-unknown-content-type") {
      sheet.encoding = decoder.encoding();
      return sheet;
    }
  }
  sheet.text = decoder.Decode(base::as_byte_span(resource.Body()));
  sheet.text += decoder.Flush();
  sheet.encoding = decoder.encoding();
  return sheet;
}

StyleSheetContents::StyleSheetContents(Document& document,
                                       GURL base_url,
                                       GURL original_url,
                                       StyleSheetReferrer referrer,
                                       std::string charset,
                                       StyleSheetOwner* owner,
                                       StyleSheetImport* owner_rule)
    : document_(&document),
      base_url_(std::move(base_url)),
      original_url_(std::move(original_url)),
      referrer_(std::move(referrer)),
      charset_(std::move(charset)),
      owner_(owner),
      owner_rule_(owner_rule),
      rules_(std::make_unique<StyleSheetRules>()) {}

StyleSheetContents::~StyleSheetContents() = default;

void StyleSheetContents::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(owner_);
  visitor->Trace(owner_rule_);
  visitor->Trace(imports_);
  visitor->Trace(inline_sheet_);
}

StyleSheetContents* StyleSheetContents::ParentStyleSheet() const {
  const StyleSheetImport* const rule = owner_rule_.Get();
  return rule ? rule->ParentStyleSheet() : nullptr;
}

Document* StyleSheetContents::OwnerDocument() const {
  const StyleSheetContents* root = this;
  while (const StyleSheetContents* const parent = root->ParentStyleSheet()) {
    root = parent;
  }
  return root->owner_ ? document_.Get() : nullptr;
}

void StyleSheetContents::ParseAuthorStyleSheet(std::u16string_view text) {
  Document* const document = document_.Get();
  if (!document) {
    return;
  }
  // StyleRuleImport::NotifyFinished(): an imported sheet whose rule is in no
  // sheet any more parses in StrictCSSParserContext().
  const bool is_detached = owner_rule_ && !ParentStyleSheet();
  const Window* const window = document->DefaultView();
  CssParserContext::Options options;
  options.features =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
  options.mode = document->InQuirksMode() && !is_detached
                     ? CssParserMode::kHtmlQuirksMode
                     : CssParserMode::kHtmlStandardMode;
  options.base_url = base_url_;
  options.encoding = charset_;
  options.referrer =
      base::MakeRefCounted<CssReferrer>(referrer_.referrer, referrer_.policy);
  options.image_names = document->StyleImageNames();
  options.on_font_source = document->FontSourceCallback();
  options.animation_use = document->StyleAnimationUse();
  options.on_scroll_snapping = document->ScrollSnappingCallback();
  options.on_scroll_state = document->ScrollStateCallback();
  options.on_display_lock = document->DisplayLockCallback();
  options.origin_clean = origin_clean_;
  options.is_html_document = document->IsHTMLDocument() && !is_detached;
  options.is_secure_context =
      window && window->IsSecureContext() && !is_detached;
  parser_context_ = base::MakeRefCounted<CssParserContext>(std::move(options));
  rules_ = ParseStyleSheet(text, parser_context_);
  ClearRuleSet();
  for (const scoped_refptr<const StyleRuleImport>& rule :
       rules_->import_rules) {
    imports_.push_back(
        bindings::MakeGarbageCollected<StyleSheetImport>(*this, rule));
  }
  // Each fetch starts once the sheet holds every rule, as Blink requests an
  // import as its rule is set in the sheet, in order.
  for (StyleSheetImport* import : imports_.ToVector()) {
    import->RequestStyleSheet();
  }
}

scoped_refptr<const RuleSet> StyleSheetContents::EnsureRuleSet(
    const MediaQueryEvaluator& evaluator) {
  if (!rule_set_ || rule_set_->DidMediaQueryResultsChange(evaluator)) {
    rule_set_ = CreateUnconnectedRuleSet(evaluator);
  }
  return rule_set_;
}

scoped_refptr<const RuleSet> StyleSheetContents::CreateUnconnectedRuleSet(
    const MediaQueryEvaluator& evaluator) const {
  return base::MakeRefCounted<RuleSet>(WithImports(), evaluator);
}

void StyleSheetContents::ClearRuleSet() {
  for (StyleSheetContents* sheet = this; sheet;
       sheet = sheet->ParentStyleSheet()) {
    sheet->rule_set_ = nullptr;
  }
}

StyleSheetWithImports StyleSheetContents::WithImports() const {
  StyleSheetWithImports sheet(rules_.get());
  for (const StyleSheetImport* const import : imports_.ToVector()) {
    const StyleSheetContents* const imported = import->StyleSheet();
    sheet.imports.push_back(imported ? imported->WithImports()
                                     : StyleSheetWithImports());
  }
  return sheet;
}

bool StyleSheetContents::ReplaceText(std::u16string_view text) {
  rules_ = ParseConstructedStyleSheet(text, parser_context_,
                                      std::move(rules_->namespaces));
  ClearRuleSet();
  return rules_->had_refused_import;
}

void StyleSheetContents::WillChangeRules() {
  if (is_referenced_from_resource_ ||
      (inline_sheet_ && inline_sheet_->is_used_again())) {
    is_copy_ = true;
    render_blocking_ = false;
  } else if (inline_sheet_) {
    inline_sheet_->set_is_changed();
  }
  is_referenced_from_resource_ = false;
  inline_sheet_ = nullptr;
}

bool StyleSheetContents::InsertRule(size_t index,
                                    scoped_refptr<const StyleRuleBase> rule) {
  if (!mitto::InsertRule(*rules_, index, std::move(rule))) {
    return false;
  }
  ClearRuleSet();
  if (const std::optional<size_t> position = ImportIndexAt(*rules_, index)) {
    auto* const import = bindings::MakeGarbageCollected<StyleSheetImport>(
        *this, rules_->import_rules[*position]);
    imports_.insert(*position, import);
    import->RequestStyleSheet();
  }
  return true;
}

bool StyleSheetContents::DeleteRule(size_t index) {
  ClearRuleSet();
  if (const std::optional<size_t> position = ImportIndexAt(*rules_, index)) {
    // As in Chrome, one that still loads never ends for the sheet's owner,
    // whose scripts wait on.
    imports_[*position]->ClearParentStyleSheet();
    imports_.erase(*position);
  }
  return mitto::DeleteRule(*rules_, index);
}

void StyleSheetContents::ReplaceRule(
    const StyleRuleBase& old_rule,
    scoped_refptr<const StyleRuleBase> new_rule) {
  ClearRuleSet();
  mitto::ReplaceRule(*rules_, old_rule, std::move(new_rule));
}

bool StyleSheetContents::IsLoading() const {
  for (const StyleSheetImport* import : imports_.ToVector()) {
    if (import->IsLoading()) {
      return true;
    }
  }
  return false;
}

void StyleSheetContents::CheckLoaded() {
  if (IsLoading()) {
    return;
  }
  if (StyleSheetContents* const parent = ParentStyleSheet()) {
    parent->CheckLoaded();
    return;
  }
  StyleSheetOwner* const owner = owner_.Get();
  if (!owner) {
    return;
  }
  if (!load_completed_) {
    load_completed_ = owner->SheetLoaded(did_load_error_occur_);
  } else if (is_copy_) {
    owner->DidLoadImportOfCopy();
  }
}

void StyleSheetContents::ImportStartedLoading() {
  StyleSheetOwner* const owner = owner_.Get();
  if (owner && load_completed_ && !is_copy_) {
    load_completed_ = false;
    owner->SetToPendingState();
  }
}

StyleSheetImport::StyleSheetImport(StyleSheetContents& parent,
                                   scoped_refptr<const StyleRuleImport> rule)
    : document_(parent.GetDocument()),
      parent_(&parent),
      rule_(std::move(rule)) {}

StyleSheetImport::~StyleSheetImport() = default;

void StyleSheetImport::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(parent_);
  visitor->Trace(resource_);
  visitor->Trace(style_sheet_);
}

bool StyleSheetImport::IsLoading() const {
  return loading_ || (style_sheet_ && style_sheet_->IsLoading());
}

void StyleSheetImport::RequestStyleSheet() {
  StyleSheetContents* const parent = parent_.Get();
  Document* const document = parent ? parent->OwnerDocument() : nullptr;
  if (!document) {
    return;
  }
  const std::u16string_view href = StripHTMLSpaces(rule_->Href());
  const GURL url = parent->BaseUrl().is_valid()
                       ? ResolveUrlKeepingFailure(parent->BaseUrl(), href)
                       : document->CompleteUrlKeepingFailure(href);
  if (!url.is_valid()) {
    // Blink's KURL keeps the text of a URL that does not resolve, and the
    // fetcher blocks it. Empty text, as of a relative URL against a base of
    // about:blank, matches the null URL of an inline sheet above it, which
    // the check for a cycle takes as one, so that it imports nothing.
    if (url.is_empty()) {
      for (const StyleSheetContents* sheet = parent; sheet;
           sheet = sheet->ParentStyleSheet()) {
        if (sheet->OriginalUrl().is_empty()) {
          return;
        }
      }
    }
    FailBlockedRequest(url);
    return;
  }
  // A sheet that imports itself, or one above it, imports nothing. An inline
  // sheet's base URL is what the document's was when the sheet was made, as
  // Blink's parser context gives it, so that @import "" imports nothing either.
  const StyleSheetContents* root = parent;
  for (const StyleSheetContents* sheet = parent; sheet;
       sheet = sheet->ParentStyleSheet()) {
    if (EqualIgnoringFragment(url, sheet->BaseUrl()) ||
        EqualIgnoringFragment(url, sheet->OriginalUrl())) {
      return;
    }
    root = sheet;
  }
  FetchParameters params;
  params.url = url;
  params.type = ResourceType::kCSSStyleSheet;
  params.referrer_policy = parent->Referrer().policy;
  SetStyleSheetReferrer(*document, parent->Referrer().referrer, params);
  params.charset = parent->Charset();
  params.render_blocking = root->RenderBlocking();
  // StyleRuleImport::RequestStyleSheet().
  params.initiator_name = u"css";
  params.from_origin_dirty_style_sheet = !parent->IsOriginClean();
  ApplyUrlRequestModifiers(rule_->Modifiers(), params);
  Resource* const resource = document->Fetcher().RequestResource(params);
  if (!resource) {
    // A document of no window, whose null fetch context Blink gives it.
    FailBlockedRequest(url);
    return;
  }
  resource_ = resource;
  loading_ = true;
  resource->AddClient(this);
  if (loading_) {
    parent->ImportStartedLoading();
  }
}

void StyleSheetImport::FailBlockedRequest(const GURL& url) {
  if (StyleSheetContents* const parent = parent_.Get()) {
    if (Document* const document = parent->GetDocument()) {
      style_sheet_ = bindings::MakeGarbageCollected<StyleSheetContents>(
          *document, GURL(), url, StyleSheetReferrer(), parent->Charset(),
          /*owner=*/nullptr, this);
      style_sheet_->SetOriginClean(false);
      style_sheet_->ParseAuthorStyleSheet(std::u16string_view());
    }
    // StyleSheetContents::NotifyLoadedSheet() of a resource with an error.
    parent->SetLoadErrorOccurred();
    parent->CheckLoaded();
  }
}

void StyleSheetImport::NotifyFinished(Resource& resource) {
  if (&resource != resource_.Get() || !loading_) {
    return;
  }
  resource.RemoveClient(this);
  resource_ = nullptr;
  StyleSheetContents* const parent = parent_.Get();
  Document* const document = document_.Get();
  // A resource with integrity metadata, such as a link preload of a style
  // gives it, that did not pass fails the import as a load error, for each
  // element that takes it from then on, and sends its integrity report, as
  // CSSResourceIntegrityEnforcement has it.
  const bool integrity_failed =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(
              bindings::RuntimeFeature::kCSSResourceIntegrityEnforcement) &&
      !resource.Integrity().empty() && !resource.PassedIntegrityChecks();
  if (integrity_failed) {
    resource.SetFailedByImport();
    Window* const window =
        parent && document ? document->DefaultView() : nullptr;
    if (window && window->HasContext() && &window->GetDocument() == document) {
      for (const std::string& message : resource.IntegrityReport()) {
        window->AddConsoleMessage(ConsoleLevel::kError, message);
      }
    }
  }
  if (document && !integrity_failed) {
    // The imported sheet's imports resolve against its response's URL and go
    // with it as referrer, under the policy that its response names. A sheet
    // that failed to load, or of the wrong type, is empty. A rule that has gone
    // from its sheet has one too, which imports nothing.
    const GURL response_url(resource.Response().url);
    StyleSheetReferrer referrer;
    referrer.referrer = response_url.spec();
    referrer.policy = StyleSheetReferrerPolicy(resource);
    DecodedStyleSheet decoded = DecodeStyleSheet(
        resource, parent && IsLaxMimeTypeCheck(*document, resource));
    style_sheet_ = bindings::MakeGarbageCollected<StyleSheetContents>(
        *document, response_url, resource.Url(), std::move(referrer),
        std::move(decoded.encoding), nullptr, this);
    style_sheet_->SetOriginClean(resource.IsCorsSameOrigin());
    style_sheet_->ParseAuthorStyleSheet(decoded.text);
  }
  loading_ = false;
  if (parent) {
    // StyleSheetContents::NotifyLoadedSheet().
    if (resource.ErrorOccurred() || integrity_failed) {
      parent->SetLoadErrorOccurred();
    }
    parent->CheckLoaded();
  }
}

}  // namespace mitto
