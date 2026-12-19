// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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

#include "mitto/dom/processing_instruction.h"

#include <algorithm>
#include <string>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_processing_instruction.h"
#include "mitto/dom/css_style_sheet.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_xslt.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/media_list.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/window.h"
#include "mitto/dom/xsl_style_sheet.h"
#include "mitto/dom/xsl_style_sheet_resource.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

using Attributes = std::vector<std::pair<std::u16string, std::u16string>>;

// The code point at `index`, which moves past it, or nothing for a lone
// surrogate.
std::optional<UChar32> NextCodePoint(std::u16string_view text, size_t& index) {
  const char16_t lead = text[index++];
  if (!U16_IS_SURROGATE(lead)) {
    return lead;
  }
  if (U16_IS_SURROGATE_LEAD(lead) && index < text.size() &&
      U16_IS_TRAIL(text[index])) {
    return U16_GET_SUPPLEMENTARY(lead, text[index++]);
  }
  return std::nullopt;
}

bool HasCategory(UChar32 c, std::initializer_list<int8_t> categories) {
  return std::ranges::find(categories, u_charType(c)) != categories.end();
}

// Rules (c) and (d) of Blink's IsValidNameStart(): no compatibility character
// and no font or compatibility decomposition.
bool IsCompatibility(UChar32 c) {
  if (c >= 0xF900 && c < 0xFFFE) {
    return true;
  }
  const int32_t decomposition =
      u_getIntPropertyValue(c, UCHAR_DECOMPOSITION_TYPE);
  return decomposition == U_DT_FONT || decomposition == U_DT_COMPAT;
}

bool IsValidNameStart(UChar32 c) {
  if ((c >= 0x02BB && c <= 0x02C1) || c == 0x559 || c == 0x6E5 || c == 0x6E6 ||
      c == ':' || c == '_') {
    return true;
  }
  return HasCategory(c, {U_LOWERCASE_LETTER, U_UPPERCASE_LETTER, U_OTHER_LETTER,
                         U_TITLECASE_LETTER, U_LETTER_NUMBER}) &&
         !IsCompatibility(c);
}

bool IsValidNamePart(UChar32 c) {
  if (IsValidNameStart(c) || c == 0x00B7 || c == 0x0387 || c == '-' ||
      c == '.') {
    return true;
  }
  return HasCategory(
             c, {U_NON_SPACING_MARK, U_ENCLOSING_MARK, U_COMBINING_SPACING_MARK,
                 U_MODIFIER_LETTER, U_DECIMAL_DIGIT_NUMBER}) &&
         !IsCompatibility(c);
}

// XML's spaces, which separate attributes.
bool IsXMLSpace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// XML 1.0's Char.
bool IsXMLChar(UChar32 c) {
  return c == 0x9 || c == 0xA || c == 0xD || (c >= 0x20 && c <= 0xD7FF) ||
         (c >= 0xE000 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0x10FFFF);
}

// XML 1.0 fifth edition's NameStartChar and NameChar, which libxml2 reads an
// attribute's name by.
bool IsXMLNameStartChar(UChar32 c) {
  return c == ':' || c == '_' || (c >= 'A' && c <= 'Z') ||
         (c >= 'a' && c <= 'z') || (c >= 0xC0 && c <= 0xD6) ||
         (c >= 0xD8 && c <= 0xF6) || (c >= 0xF8 && c <= 0x2FF) ||
         (c >= 0x370 && c <= 0x37D) || (c >= 0x37F && c <= 0x1FFF) ||
         (c >= 0x200C && c <= 0x200D) || (c >= 0x2070 && c <= 0x218F) ||
         (c >= 0x2C00 && c <= 0x2FEF) || (c >= 0x3001 && c <= 0xD7FF) ||
         (c >= 0xF900 && c <= 0xFDCF) || (c >= 0xFDF0 && c <= 0xFFFD) ||
         (c >= 0x10000 && c <= 0xEFFFF);
}

bool IsXMLNameChar(UChar32 c) {
  return IsXMLNameStartChar(c) || c == '-' || c == '.' ||
         (c >= '0' && c <= '9') || c == 0xB7 || (c >= 0x300 && c <= 0x36F) ||
         (c >= 0x203F && c <= 0x2040);
}

// A reference after '&' in an attribute's value, which moves past its ';':
// a character reference or one of XML's five entities, else nothing.
std::optional<std::u16string> ParseReference(std::u16string_view data,
                                             size_t& index) {
  const size_t end = data.find(';', index);
  if (end == std::u16string_view::npos) {
    return std::nullopt;
  }
  const std::u16string_view name = data.substr(index, end - index);
  index = end + 1;
  if (name.starts_with(u"#")) {
    const bool hex = name.starts_with(u"#x");
    const std::u16string_view digits = name.substr(hex ? 2 : 1);
    if (digits.empty()) {
      return std::nullopt;
    }
    UChar32 code_point = 0;
    for (const char16_t c : digits) {
      int digit = -1;
      if (c >= '0' && c <= '9') {
        digit = c - '0';
      } else if (hex && c >= 'a' && c <= 'f') {
        digit = c - 'a' + 10;
      } else if (hex && c >= 'A' && c <= 'F') {
        digit = c - 'A' + 10;
      }
      if (digit < 0) {
        return std::nullopt;
      }
      code_point = code_point * (hex ? 16 : 10) + digit;
      if (code_point > 0x10FFFF) {
        return std::nullopt;
      }
    }
    if (!IsXMLChar(code_point)) {
      return std::nullopt;
    }
    std::u16string text;
    if (U_IS_BMP(code_point)) {
      text += static_cast<char16_t>(code_point);
    } else {
      text += U16_LEAD(code_point);
      text += U16_TRAIL(code_point);
    }
    return text;
  }
  static constexpr std::pair<std::u16string_view, char16_t> kEntities[] = {
      {u"lt", '<'},
      {u"gt", '>'},
      {u"amp", '&'},
      {u"apos", '\''},
      {u"quot", '"'}};
  for (const auto& [entity, character] : kEntities) {
    if (name == entity) {
      return std::u16string(1, character);
    }
  }
  return std::nullopt;
}

// ParseAttributes(): the attributes of the start tag `<attrs DATA />`, as
// libxml2's SAX2 handler gets them, or nothing where libxml2 stops before the
// tag ends. Values have their references read and their spaces made ' ', and
// namespace declarations are none, though one twice stops libxml2 too.
std::optional<Attributes> ParsePseudoAttributes(std::u16string_view data) {
  Attributes attributes;
  std::vector<std::u16string> declarations;
  size_t index = 0;
  // The tag's own space comes before the first attribute.
  bool spaced = true;
  while (true) {
    while (index < data.size() && IsXMLSpace(data[index])) {
      ++index;
      spaced = true;
    }
    if (index == data.size()) {
      return attributes;
    }
    // The tag can end within the data, which closes it before libxml2 reads
    // what follows.
    if (data[index] == '>' || data.substr(index, 2) == u"/>") {
      return attributes;
    }
    if (!spaced) {
      return std::nullopt;
    }
    const size_t name_start = index;
    std::optional<UChar32> c = NextCodePoint(data, index);
    if (!c || !IsXMLNameStartChar(*c)) {
      return std::nullopt;
    }
    while (index < data.size()) {
      size_t next = index;
      c = NextCodePoint(data, next);
      if (!c || !IsXMLNameChar(*c)) {
        break;
      }
      index = next;
    }
    const std::u16string name(data.substr(name_start, index - name_start));
    while (index < data.size() && IsXMLSpace(data[index])) {
      ++index;
    }
    if (index == data.size() || data[index] != '=') {
      return std::nullopt;
    }
    ++index;
    while (index < data.size() && IsXMLSpace(data[index])) {
      ++index;
    }
    if (index == data.size() || (data[index] != '"' && data[index] != '\'')) {
      return std::nullopt;
    }
    const char16_t quote = data[index++];
    std::u16string value;
    while (true) {
      if (index == data.size()) {
        return std::nullopt;
      }
      const char16_t unit = data[index];
      if (unit == quote) {
        ++index;
        break;
      }
      if (unit == '<') {
        return std::nullopt;
      }
      if (unit == '&') {
        ++index;
        const std::optional<std::u16string> text = ParseReference(data, index);
        if (!text) {
          return std::nullopt;
        }
        value += *text;
        continue;
      }
      if (unit == '\r') {
        // A line break of CR LF is one space.
        ++index;
        if (index < data.size() && data[index] == '\n') {
          ++index;
        }
        value += u' ';
        continue;
      }
      size_t next = index;
      c = NextCodePoint(data, next);
      if (!c || !IsXMLChar(*c)) {
        return std::nullopt;
      }
      value += IsXMLSpace(unit) ? std::u16string_view(u" ")
                                : data.substr(index, next - index);
      index = next;
    }
    spaced = false;
    // "xmlns:" with no prefix is an ordinary attribute to libxml2.
    if (name == u"xmlns" ||
        (name.starts_with(u"xmlns:") && name != u"xmlns:")) {
      if (std::ranges::contains(declarations, name)) {
        return std::nullopt;
      }
      declarations.push_back(name);
      continue;
    }
    if (std::ranges::any_of(
            attributes, [&name](const auto& a) { return a.first == name; })) {
      return std::nullopt;
    }
    attributes.emplace_back(name, std::move(value));
  }
}

}  // namespace

// static
ProcessingInstruction* ProcessingInstruction::Create(
    Document& document,
    const std::u16string& target,
    const std::u16string& data) {
  return bindings::MakeGarbageCollected<ProcessingInstruction>(document, target,
                                                               data);
}

ProcessingInstruction::ProcessingInstruction(Document& document,
                                             const std::u16string& target,
                                             const std::u16string& data)
    : CharacterData(document, data), target_(target) {}

ProcessingInstruction::~ProcessingInstruction() = default;

// static
bool ProcessingInstruction::IsValidName(std::u16string_view name) {
  if (name.empty()) {
    return false;
  }
  size_t index = 0;
  bool first = true;
  while (index < name.size()) {
    const std::optional<UChar32> c = NextCodePoint(name, index);
    if (!c || !(first ? IsValidNameStart(*c) : IsValidNamePart(*c))) {
      return false;
    }
    first = false;
  }
  return true;
}

const bindings::WrapperTypeInfo* ProcessingInstruction::GetWrapperTypeInfo()
    const {
  return &bindings::V8ProcessingInstruction::kWrapperTypeInfo;
}

void ProcessingInstruction::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(resource_);
  visitor->Trace(css_sheet_);
  visitor->Trace(xsl_sheet_);
  CharacterData::Trace(visitor);
}

bool ProcessingInstruction::IsXMLStylesheet() const {
  // Blink's GetFrame(): not in a document that has lost its frame.
  return target_ == u"xml-stylesheet" &&
         GetDocument().IsCurrentDocumentOfItsWindow() &&
         ParentNode() == &GetDocument();
}

StyleSheet* ProcessingInstruction::Sheet() const {
  if (css_sheet_) {
    return css_sheet_.Get();
  }
  return xsl_sheet_.Get();
}

bool ProcessingInstruction::IsLoading() const {
  // An XSLT sheet's imports and includes load as it parses, so it never loads
  // after that.
  return loading_ || (css_sheet_ && css_sheet_->Contents().IsLoading());
}

Node::InsertionNotificationRequest ProcessingInstruction::InsertedInto(
    Node& insertion_point) {
  CharacterData::InsertedInto(insertion_point);
  if (!insertion_point.IsConnected()) {
    return InsertionNotificationRequest::kInsertionDone;
  }
  return InsertionNotificationRequest::
      kInsertionShouldCallDidNotifySubtreeInsertions;
}

void ProcessingInstruction::DidNotifySubtreeInsertionsToDocument() {
  CharacterData::DidNotifySubtreeInsertionsToDocument();
  std::u16string href;
  std::u16string charset;
  const bool is_valid = CheckStyleSheet(href, charset);
  DocumentXslt::ProcessingInstructionInsertedIntoDocument(GetDocument(), *this);
  GetDocument().DidChangeStyleSheetCandidates(GetDocument());
  if (is_valid) {
    ProcessStylesheet(href, charset);
  }
}

void ProcessingInstruction::RemovedFrom(Node& insertion_point) {
  CharacterData::RemovedFrom(insertion_point);
  if (!insertion_point.IsConnected()) {
    return;
  }
  DocumentXslt::ProcessingInstructionRemovedFromDocument(GetDocument(), *this);
  GetDocument().DidChangeStyleSheetCandidates(GetDocument());
  if (IsLoading()) {
    RemovePendingSheet();
  }
  ClearSheet();
  ClearResource();
}

bool ProcessingInstruction::CheckStyleSheet(std::u16string& href,
                                            std::u16string& charset) {
  if (!IsXMLStylesheet()) {
    return false;
  }
  const std::u16string type = GetAttribute(u"type").value_or(u"");
  is_css_ = type.empty() || type == u"text/css";
  is_xsl_ = type == u"text/xml" || type == u"text/xsl" ||
            type == u"application/xml" || type == u"application/xhtml+xml" ||
            type == u"application/rss+xml" || type == u"application/atom+xml";
  if (!is_css_ && !is_xsl_) {
    return false;
  }
  // XSLTProcessor::IsXSLTEnabled(), which each Persona's seed leaves on.
  if (is_xsl_) {
    v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
    const bindings::RuntimeFeatureSet* const features =
        isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
    if (!features || !features->IsEnabled(bindings::RuntimeFeature::kXSLT)) {
      is_xsl_ = false;
      return false;
    }
  }
  href = GetAttribute(u"href").value_or(u"");
  charset = GetAttribute(u"charset").value_or(u"");
  alternate_ = GetAttribute(u"alternate").value_or(u"") == u"yes";
  title_ = GetAttribute(u"title").value_or(u"");
  media_ = GetAttribute(u"media").value_or(u"");
  // An alternate sheet needs a title.
  return !alternate_ || !title_.empty();
}

void ProcessingInstruction::ProcessStylesheet(const std::u16string& href,
                                              const std::u16string& charset) {
  ClearResource();
  // One whose href names an element of the document loads nothing, and is no
  // sheet of CSS.
  if (href.size() > 1 && href.front() == u'#') {
    if (is_xsl_) {
      // Its URL is what follows the `#`, as Blink has it.
      const GURL url(std::u16string_view(href).substr(1));
      xsl_sheet_ = bindings::MakeGarbageCollected<XSLStyleSheet>(
          nullptr, this, url.possibly_invalid_spec(), url, /*embedded=*/true);
    }
    return;
  }
  if (is_xsl_) {
    ProcessXslStylesheet(href);
  } else {
    ProcessCssStylesheet(href, charset);
  }
}

void ProcessingInstruction::ProcessCssStylesheet(
    const std::u16string& href,
    const std::u16string& charset) {
  Document& document = GetDocument();
  FetchParameters params;
  // The sheet keeps what the canonicalizer gave for a URL that is not valid.
  params.url = document.CompleteUrlKeepingFailure(href);
  params.type = ResourceType::kCSSStyleSheet;
  // A charset that names no encoding leaves the sheet none.
  params.charset = charset.empty() ? document.Encoding()
                                   : CanonicalTextEncodingName(charset);
  params.initiator_name = u"processinginstruction";
  loading_ = true;
  // Whatever its media, and however it came.
  document.AddPendingBlockingSheet(*this,
                                   Document::PendingSheetType::kBlocking);
  Resource* const resource = document.Fetcher().RequestResource(params);
  if (!resource) {
    // A fetch that never starts fails at once, with an empty sheet.
    CssSheetFinished(params.url, nullptr);
    return;
  }
  resource_ = resource;
  resource->AddClient(this);
}

void ProcessingInstruction::ProcessXslStylesheet(const std::u16string& href) {
  Document& document = GetDocument();
  FetchParameters params;
  params.url = document.CompleteUrl(href);
  params.type = ResourceType::kXSLStyleSheet;
  params.mode = FetchMode::kSameOrigin;
  params.credentials = FetchCredentialsMode::kInclude;
  // ResourceLoaderOptions' initiator_info for a processing instruction.
  params.initiator_name = u"processinginstruction";
  loading_ = true;
  // BaseFetchContext::CanRequest() refuses a URL of another origin in mode
  // same-origin, with Blink's console error, and the resource that it gives
  // instead fails at once, as one that a fetch never starts for does here.
  Window* const window = document.DefaultView();
  // ResourceFetcher holds it to the report-only policies before CanRequest()
  // refuses it for its origin, as RequestResource() does for one that it lets
  // through.
  // A document that freezes refuses it then, with an entry of its own, and
  // CanRequest() asks no mode of a data: URL, so the enforced policies hold
  // one, with an entry of its own, before the Page refuses it for its origin.
  bool refused = false;
  if (window && params.url.is_valid() &&
      !RequestUrlOrigin(params.url)
           .IsSameOriginWith(window->GetSecurityOrigin())) {
    window->CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kXslt,
                               params.url);
    refused = document.RefusesRequestWhileFreezing(params.url) ||
              (params.url.SchemeIs(url::kDataScheme) &&
               !window->AllowedByEnforcedCSP(
                   ContentSecurityPolicy::RequestContext::kXslt, params.url));
    if (refused) {
      window->AddBlockedResourceTiming(params.url, params.initiator_name,
                                       /*render_blocking=*/false);
    }
  }
  Resource* const resource =
      window && params.url.is_valid() && !refused &&
              CanRequestInModeSameOrigin(*window, params.url)
          ? document.Fetcher().RequestResource(params)
          : nullptr;
  if (!resource) {
    loading_ = false;
    xsl_sheet_ = bindings::MakeGarbageCollected<XSLStyleSheet>(
        nullptr, this, params.url.possibly_invalid_spec(), params.url);
    xsl_sheet_->ParseString(std::u16string());
    SheetLoaded(/*error=*/true);
    return;
  }
  resource_ = resource;
  resource->AddClient(this);
}

void ProcessingInstruction::UpdateStylesheetIfNeeded() {
  if (!IsXMLStylesheet()) {
    return;
  }
  if (css_sheet_ && css_sheet_->Contents().IsLoading()) {
    RemovePendingSheet();
  }
  ClearSheet();
  std::u16string href;
  std::u16string charset;
  if (CheckStyleSheet(href, charset)) {
    ProcessStylesheet(href, charset);
  }
}

void ProcessingInstruction::ClearResource() {
  loading_ = false;
  if (Resource* const resource = resource_.Get()) {
    resource_ = nullptr;
    resource->RemoveClient(this);
  }
}

void ProcessingInstruction::NotifyFinished(Resource& resource) {
  if (&resource != resource_.Get()) {
    return;
  }
  resource_ = nullptr;
  resource.RemoveClient(this);
  if (!IsConnected()) {
    loading_ = false;
    return;
  }
  if (resource.GetType() == ResourceType::kCSSStyleSheet) {
    CssSheetFinished(resource.Url(), &resource);
    return;
  }
  // Its data has come to name no XSLT sheet since.
  if (!is_xsl_) {
    loading_ = false;
    return;
  }
  // The load event waits while the sheet parses, which loads its imports and
  // includes, and while its document's transform may run.
  const cppgc::Persistent<Document> document = &GetDocument();
  document->IncrementLoadEventDelayCount();
  // XSLStyleSheetResource's sheet: its body, decoded as XML is, or nothing for
  // a load that failed, by its status too, or that gave no body.
  const FetchResponseHead& head = resource.Response();
  const GURL final_url = head.url.empty() ? resource.Url() : GURL(head.url);
  xsl_sheet_ = bindings::MakeGarbageCollected<XSLStyleSheet>(
      nullptr, this, resource.Url().possibly_invalid_spec(), final_url);
  xsl_sheet_->ParseString(resource.ErrorOccurred() || resource.Body().empty()
                              ? std::u16string()
                              : DecodeXslStyleSheet(head, resource.Body()));
  loading_ = false;
  SheetLoaded(/*error=*/false);
  document->DecrementLoadEventDelayCountAndCheckLoadEvent();
}

void ProcessingInstruction::CssSheetFinished(const GURL& url,
                                             const Resource* resource) {
  Document& document = GetDocument();
  // The sheet's imports resolve against its response's URL and go with it as
  // their referrer, under the policy that the response names. The sheet needs
  // the MIME type of one, whatever the document's mode.
  GURL base_url = url;
  StyleSheetReferrer referrer;
  DecodedStyleSheet decoded;
  if (resource) {
    const FetchResponseHead& head = resource->Response();
    if (!head.url.empty()) {
      base_url = GURL(head.url);
    }
    referrer.policy = StyleSheetReferrerPolicy(*resource);
    decoded = DecodeStyleSheet(*resource, /*lax=*/false);
  }
  referrer.referrer = base_url.possibly_invalid_spec();
  auto* const contents = bindings::MakeGarbageCollected<StyleSheetContents>(
      document, base_url, url, std::move(referrer), std::move(decoded.encoding),
      this, nullptr);
  contents->SetOriginClean(resource && resource->IsCorsSameOrigin());
  css_sheet_ = bindings::MakeGarbageCollected<CSSStyleSheet>(*contents, *this);
  css_sheet_->SetDisabled(alternate_);
  css_sheet_->SetTitle(title_);
  if (!alternate_) {
    document.SetPreferredStyleSheetSetNameIfNotSet(title_);
  }
  css_sheet_->SetMediaQueries(ParseMediaText(media_));
  contents->ParseAuthorStyleSheet(decoded.text);
  loading_ = false;
  // One whose data has come to name no style sheet at all since blocks scripts
  // for good, as in Blink.
  if (is_css_) {
    contents->CheckLoaded();
  }
}

bool ProcessingInstruction::SheetLoaded(bool error) {
  if (IsLoading()) {
    return false;
  }
  if (is_xsl_) {
    DocumentXslt::SheetLoaded(GetDocument(), *this);
  } else {
    RemovePendingSheet();
  }
  return true;
}

void ProcessingInstruction::SetToPendingState() {
  // Blink has no such function for a processing instruction, and Chrome stops
  // the page's process here.
  GetDocument().AddPendingBlockingSheet(*this,
                                        Document::PendingSheetType::kBlocking);
}

void ProcessingInstruction::DidLoadImportOfCopy() {
  GetDocument().DidLoadImportOfCopy(TreeRoot());
}

void ProcessingInstruction::ClearSheet() {
  if (CSSStyleSheet* const sheet = css_sheet_.Get()) {
    css_sheet_ = nullptr;
    sheet->ClearOwnerNode();
  }
  if (XSLStyleSheet* const sheet = xsl_sheet_.Get()) {
    xsl_sheet_ = nullptr;
    sheet->ClearOwnerNode();
  }
}

void ProcessingInstruction::RemovePendingSheet() {
  if (is_xsl_) {
    return;
  }
  Document& document = GetDocument();
  document.DidChangeStyleSheets(document);
  document.RemovePendingBlockingSheet(*this,
                                      Document::PendingSheetType::kBlocking);
}

uint16_t ProcessingInstruction::GetNodeType() const {
  return kProcessingInstructionNode;
}

std::u16string ProcessingInstruction::NodeName() const {
  return target_;
}

Node* ProcessingInstruction::CloneWithoutChildren(Document& document) const {
  return Create(document, target_, Data());
}

void ProcessingInstruction::DidChangeData() {
  attributes_dirty_ = true;
  // Its sheet loads again as the data now says, and the document's
  // transform hears whether it is one of XSLT.
  const bool was_xsl = is_xsl_;
  std::u16string href;
  std::u16string charset;
  CheckStyleSheet(href, charset);
  if (IsConnected()) {
    GetDocument().DidChangeStyleSheetCandidates(GetDocument());
    if (was_xsl && !is_xsl_) {
      DocumentXslt::ProcessingInstructionRemovedFromDocument(GetDocument(),
                                                             *this);
    } else if (!was_xsl && is_xsl_) {
      DocumentXslt::ProcessingInstructionInsertedIntoDocument(GetDocument(),
                                                              *this);
    }
  }
  UpdateStylesheetIfNeeded();
}

void ProcessingInstruction::ProcessAttributesIfNeeded() {
  if (!attributes_dirty_) {
    return;
  }
  attributes_dirty_ = false;
  attributes_ = ParsePseudoAttributes(Data()).value_or(Attributes());
}

std::optional<std::u16string> ProcessingInstruction::GetAttribute(
    const std::u16string& name) {
  ProcessAttributesIfNeeded();
  for (const auto& [key, value] : attributes_) {
    if (key == name) {
      return value;
    }
  }
  return std::nullopt;
}

bool ProcessingInstruction::HasAttribute(const std::u16string& name) {
  return GetAttribute(name).has_value();
}

void ProcessingInstruction::SetAttribute(
    const std::u16string& name,
    const std::u16string& value,
    bindings::ExceptionState& exception_state) {
  if (!IsValidAttributeLocalName(name)) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        base::StrCat({"Invalid attribute name: ", base::UTF16ToUTF8(name)}));
    return;
  }
  ProcessAttributesIfNeeded();
  const auto it = std::ranges::find_if(
      attributes_, [&name](const auto& a) { return a.first == name; });
  if (it != attributes_.end()) {
    it->second = value;
  } else {
    attributes_.emplace_back(name, value);
  }
  UpdateDataFromAttributes();
}

void ProcessingInstruction::RemoveAttribute(const std::u16string& name) {
  ProcessAttributesIfNeeded();
  const auto it = std::ranges::find_if(
      attributes_, [&name](const auto& a) { return a.first == name; });
  if (it == attributes_.end()) {
    return;
  }
  attributes_.erase(it);
  UpdateDataFromAttributes();
}

void ProcessingInstruction::ToggleAttribute(
    const std::u16string& name,
    std::optional<bool> force,
    bindings::ExceptionState& exception_state) {
  if (!IsValidAttributeLocalName(name)) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        base::StrCat({"Invalid attribute name: ", base::UTF16ToUTF8(name)}));
    return;
  }
  const bool present = HasAttribute(name);
  if (force.value_or(!present)) {
    if (!present) {
      SetAttribute(name, u"", exception_state);
    }
  } else {
    RemoveAttribute(name);
  }
}

bool ProcessingInstruction::HasAttributes() {
  ProcessAttributesIfNeeded();
  return !attributes_.empty();
}

std::vector<std::u16string> ProcessingInstruction::GetAttributeNames() {
  ProcessAttributesIfNeeded();
  std::vector<std::u16string> names;
  names.reserve(attributes_.size());
  for (const auto& [key, value] : attributes_) {
    names.push_back(key);
  }
  return names;
}

// MarkupFormatter::AppendAttributeValue() escapes each value as an attribute's
// of the document's kind of markup, HTML or XML. Blink's
// SetDataFromAttributeChange() writes the data as observers hear of it,
// without moving live ranges in it and without reading it again, so the
// attributes stay as set even where XML would read the data otherwise.
void ProcessingInstruction::UpdateDataFromAttributes() {
  std::u16string data;
  for (size_t i = 0; i < attributes_.size(); ++i) {
    if (i) {
      data += u' ';
    }
    data += attributes_[i].first;
    data += u"=\"";
    data += EscapeAttributeValue(attributes_[i].second,
                                 GetDocument().IsHTMLDocument());
    data += u'"';
  }
  SetDataWithoutUpdate(data);
  UpdateStylesheetIfNeeded();
}

}  // namespace mitto
