/*
 * This file is part of the XSL implementation.
 *
 * Copyright (C) 2004, 2007, 2008 Apple, Inc. All rights reserved.
 * Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple, Inc. All rights reserved.
 * Copyright (C) 2005, 2006 Alexey Proskuryakov <ap@webkit.org>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

/*
 * Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
 * reserved.
 * Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
 * Copyright (C) 2011 Igalia S.L.
 * Copyright (C) 2011 Motorola Mobility. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "mitto/dom/xslt_processor.h"

#include <libxml/hash.h>
#include <libxml/xmlIO.h>
#include <libxslt/documents.h>
#include <libxslt/imports.h>
#include <libxslt/security.h>
#include <libxslt/transform.h>
#include <libxslt/variables.h>
#include <libxslt/xsltutils.h>
#include <stdint.h>

#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_xslt_processor.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_document.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/markup_serializer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/dom/transform_source.h"
#include "mitto/dom/window.h"
#include "mitto/dom/xml_document.h"
#include "mitto/dom/xml_document_parser_scope.h"
#include "mitto/dom/xsl_style_sheet.h"
#include "mitto/dom/xsl_style_sheet_resource.h"
#include "mitto/dom/xslt_extensions.h"
#include "mitto/dom/xslt_unicode_sort.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Twice libxslt's limit of variables, as Blink has it (crbug.com/796505).
constexpr int kDoubleXsltMaxVars = 30000;

constexpr char kDeprecationWarning[] =
    "XSLTProcessor and XSLT Processing Instructions have been deprecated by "
    "all browsers. These features will be removed from this browser soon. See "
    "https://chromestatus.com/feature/4709671889534976.";

// The sheet of the transform in progress, whose children libxslt asks for as
// it compiles it, and the source's document, whose window loads what
// document() asks for. libxslt's loader takes no context of its own, so Blink
// keeps them in globals too.
XSLStyleSheet* g_current_sheet = nullptr;
Document* g_source_document = nullptr;

// What document() loads: a raw resource of the source document's window, in
// mode same-origin, parsed in pieces with the transform's options, with its
// errors in the console of the sheet's owner's frame, and kept only if it is
// well formed.
xmlDocPtr LoadDocument(const xmlChar* uri,
                       int options,
                       xsltTransformContextPtr context) {
  // libxslt has resolved `uri` against the sheet already, so the source's base,
  // which a source of no URL lacks, matters only for one it could not.
  xmlChar* const base = xmlNodeGetBase(context->document->doc, context->node);
  const GURL url =
      ResolveAgainst(GURL(base ? reinterpret_cast<const char*>(base) : ""),
                     reinterpret_cast<const char*>(uri));
  xmlFree(base);
  if (!g_source_document) {
    return nullptr;
  }
  const std::optional<std::string> data =
      FetchRawSynchronously(*g_source_document, url);
  if (!g_current_sheet || !data) {
    return nullptr;
  }
  const XmlDocumentParserScope scope(
      g_current_sheet->OwnerDocument(), XSLTProcessor::GenericErrorFunc,
      XSLTProcessor::ParseErrorFunc,
      XSLTProcessor::ConsoleOf(g_current_sheet->OwnerDocument()));
  // The encoding is the content's: neither Gecko nor WinIE takes the one
  // that the response's headers name, as Blink notes.
  xmlParserCtxtPtr const parser = xmlCreatePushParserCtxt(
      nullptr, nullptr, nullptr, 0, reinterpret_cast<const char*>(uri));
  xmlDocPtr doc = nullptr;
  if (parser && !xmlCtxtUseOptions(parser, options)) {
    xmlParseChunk(parser, data->data(), base::checked_cast<int>(data->size()),
                  /*terminate=*/1);
    if (parser->wellFormed) {
      doc = parser->myDoc;
    } else if (parser->myDoc) {
      xmlFreeDoc(parser->myDoc);
    }
  }
  xmlFreeParserCtxt(parser);
  return doc;
}

// What libxslt loads: for xsl:import and xsl:include, the child sheet that the
// sheet's parse loaded; for document(), what LoadDocument() gives.
xmlDocPtr DocLoaderFunc(const xmlChar* uri,
                        xmlDictPtr,
                        int options,
                        void* context,
                        xsltLoadType type) {
  if (!g_current_sheet) {
    return nullptr;
  }
  switch (type) {
    case XSLT_LOAD_DOCUMENT:
      return LoadDocument(uri, options,
                          static_cast<xsltTransformContextPtr>(context));
    case XSLT_LOAD_STYLESHEET:
      return g_current_sheet->LocateStylesheetSubResource(
          static_cast<xsltStylesheetPtr>(context)->doc, uri);
    default:
      return nullptr;
  }
}

// Sets the loader and what it reads for one transform, and puts them back
// after it.
class LoaderScope {
 public:
  LoaderScope(XSLStyleSheet* sheet, Document& source_document) {
    xsltSetLoaderFunc(DocLoaderFunc);
    g_current_sheet = sheet;
    g_source_document = &source_document;
  }
  LoaderScope(const LoaderScope&) = delete;
  LoaderScope& operator=(const LoaderScope&) = delete;
  ~LoaderScope() {
    xsltSetLoaderFunc(nullptr);
    g_current_sheet = nullptr;
    g_source_document = nullptr;
  }
};

// How many of `bytes`' first bytes are whole UTF-8 sequences: all but a
// sequence that the end cuts.
size_t WholeUtf8Length(base::span<const char> bytes) {
  size_t lead = bytes.size();
  for (size_t back = 1; back <= 4 && back <= bytes.size(); ++back) {
    const auto byte = static_cast<unsigned char>(bytes[bytes.size() - back]);
    if ((byte & 0xC0) != 0x80) {
      lead = bytes.size() - back;
      break;
    }
  }
  if (lead == bytes.size()) {
    return bytes.size();
  }
  const auto byte = static_cast<unsigned char>(bytes[lead]);
  size_t length = 1;
  if ((byte & 0xE0) == 0xC0) {
    length = 2;
  } else if ((byte & 0xF0) == 0xE0) {
    length = 3;
  } else if ((byte & 0xF8) == 0xF0) {
    length = 4;
  }
  return bytes.size() - lead < length ? lead : bytes.size();
}

// Takes the next bytes of the result, which libxslt writes as UTF-8, as
// Blink's WriteToStringBuilder() does. Bytes that are not UTF-8, which a
// parameter with a lone surrogate puts there, fail the write, and with it the
// transform, where Blink's CHECK ends Chrome's renderer.
int WriteToString(void* context, const char* buffer, int len) {
  if (!len) {
    return 0;
  }
  // SAFETY: libxslt gives `len` bytes at `buffer`.
  const auto bytes = UNSAFE_BUFFERS(
      base::span(base::unchecked, buffer, base::checked_cast<size_t>(len)));
  const std::string_view text =
      base::as_string_view(bytes.first(WholeUtf8Length(bytes)));
  if (!base::IsStringUTF8AllowingNoncharacters(text)) {
    return -1;
  }
  static_cast<std::u16string*>(context)->append(base::UTF8ToUTF16(text));
  return base::checked_cast<int>(text.size());
}

// A string in UTF-8 as Blink's StringUtf8Adaptor writes it, leniently: a lone
// surrogate goes as the three bytes of its code point, where
// base::UTF16ToUTF8() would write U+FFFD, so the transform tells the two apart,
// as Chrome's does.
std::string ToLenientUtf8(std::u16string_view string) {
  std::string utf8;
  utf8.reserve(string.size());
  for (size_t i = 0; i < string.size(); ++i) {
    uint32_t code_point = string[i];
    if (code_point >= 0xD800 && code_point <= 0xDBFF && i + 1 < string.size() &&
        string[i + 1] >= 0xDC00 && string[i + 1] <= 0xDFFF) {
      code_point =
          0x10000 + ((code_point - 0xD800) << 10) + (string[i + 1] - 0xDC00);
      ++i;
    }
    if (code_point < 0x80) {
      utf8.push_back(static_cast<char>(code_point));
    } else if (code_point < 0x800) {
      utf8.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
      utf8.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
    } else if (code_point < 0x10000) {
      utf8.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
      utf8.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
      utf8.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
    } else {
      utf8.push_back(static_cast<char>(0xF0 | (code_point >> 18)));
      utf8.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3F)));
      utf8.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
      utf8.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
    }
  }
  return utf8;
}

// A libxml2 message as Blink's console takes it, which reads the bytes as
// Latin-1, in UTF-8.
std::string Latin1ToUtf8(std::string_view latin1) {
  std::u16string utf16;
  utf16.reserve(latin1.size());
  for (const char byte : latin1) {
    utf16.push_back(static_cast<unsigned char>(byte));
  }
  return base::UTF16ToUTF8(utf16);
}

bool SaveResultToString(xmlDocPtr result_doc,
                        xsltStylesheetPtr sheet,
                        std::u16string& result) {
  xmlOutputBufferPtr const output = xmlAllocOutputBuffer(nullptr);
  if (!output) {
    return false;
  }
  std::u16string text;
  output->context = &text;
  output->writecallback = WriteToString;

  const int written = xsltSaveResultTo(output, result_doc, sheet);
  // Negative where a write failed, as WriteToString() fails one.
  const int closed = xmlOutputBufferClose(output);
  if (written < 0 || closed < 0) {
    return false;
  }

  // libxslt adds a line feed to the result
  // (https://bugzilla.gnome.org/show_bug.cgi?id=495668).
  if (!text.empty() && text.back() == u'\n') {
    text.pop_back();
  }
  result = std::move(text);
  return true;
}

// The MIME type of a result: HTML, text, which goes in a <pre>, or XML.
std::u16string ResultMimeType(xmlDocPtr result_doc, xsltStylesheetPtr sheet) {
  const xmlChar* result_type = nullptr;
  XSLT_GET_IMPORT_PTR(result_type, sheet, method);
  if (!result_type && result_doc->type == XML_HTML_DOCUMENT_NODE) {
    result_type = reinterpret_cast<const xmlChar*>("html");
  }
  if (xmlStrEqual(result_type, reinterpret_cast<const xmlChar*>("html"))) {
    return u"text/html";
  }
  if (xmlStrEqual(result_type, reinterpret_cast<const xmlChar*>("text"))) {
    return u"text/plain";
  }
  return u"application/xml";
}

// Blink's CreateFragmentForTransformToFragment(): HTML as the children of a
// body, whose scripts run once they are connected, text as one text node, and
// XML as a fragment with no context, or null if it is not well formed.
DocumentFragment* CreateFragmentForTransformToFragment(
    const std::u16string& source,
    const std::u16string& mime_type,
    Document& output) {
  DocumentFragment* const fragment = DocumentFragment::Create(output);
  if (mime_type == u"text/html") {
    // The body puts the parser in the "in body" insertion mode.
    Element* const fake_body = output.CreateElement(
        std::u16string(html_names::kXhtmlNamespace), std::nullopt, u"body");
    for (const cppgc::Persistent<Node>& child : ParseHtmlFragment(
             *fake_body, source, FragmentParserOptions(*fake_body),
             FragmentScripts::kRunnable)) {
      fragment->ParserAppendChild(child.Get());
    }
  } else if (mime_type == u"text/plain") {
    fragment->ParserAppendChild(output.CreateTextNode(source));
  } else {
    const cppgc::Persistent<HtmlTreeBuilderReferences> references =
        bindings::MakeGarbageCollected<HtmlTreeBuilderReferences>(output);
    // What an attribute throws goes nowhere, as Blink's IGNORE_EXCEPTION
    // takes it.
    const v8::TryCatch try_catch(v8::Isolate::GetCurrent());
    if (!LibxmlTreeBuilder::ParseFragment(source, *fragment,
                                          /*context_element=*/nullptr,
                                          *references)) {
      return nullptr;
    }
  }
  return fragment;
}

// The window of `document`'s execution context, as Blink's
// GetExecutionContext() gives it: for a window's document, the window while
// the document is its window's, and none once another document has taken its
// place or its frame has gone, as Blink's Document::Shutdown() leaves it with
// none; and for a document of no window, the window that made it.
}  // namespace

bool ApplyXslt(xsltStylesheetPtr sheet,
               xmlDocPtr source,
               const std::map<std::u16string, std::u16string>& parameters,
               std::u16string& mime_type,
               std::u16string& result,
               std::optional<std::u16string>& encoding) {
  xmlChar* const original_method = sheet->method;
  if (!original_method && mime_type == u"text/html") {
    sheet->method =
        const_cast<xmlChar*>(reinterpret_cast<const xmlChar*>("html"));
  }
  // An XML declaration would keep the result from parsing as a fragment, and
  // the result is always parsed at once.
  sheet->omitXmlDeclaration = 1;
  xsltMaxVars = kDoubleXsltMaxVars;

  xsltTransformContextPtr const transform_context =
      xsltNewTransformContext(sheet, source);
  RegisterXsltExtensions(transform_context);

  // The loader decides what may be read.
  xsltSecurityPrefsPtr const security_prefs = xsltNewSecurityPrefs();
  CHECK_EQ(0, xsltSetSecurityPrefs(security_prefs, XSLT_SECPREF_WRITE_FILE,
                                   xsltSecurityForbid));
  CHECK_EQ(0,
           xsltSetSecurityPrefs(security_prefs, XSLT_SECPREF_CREATE_DIRECTORY,
                                xsltSecurityForbid));
  CHECK_EQ(0, xsltSetSecurityPrefs(security_prefs, XSLT_SECPREF_WRITE_NETWORK,
                                   xsltSecurityForbid));
  CHECK_EQ(0, xsltSetCtxtSecurityPrefs(security_prefs, transform_context));

  // libxslt's own xsl:sort compares code points
  // (https://bugs.webkit.org/show_bug.cgi?id=16077).
  xsltSetCtxtSortFunc(transform_context, XsltUnicodeSortFunction);

  // A workaround of Blink's for libxslt before 1.1.13.
  if (!transform_context->globalVars) {
    transform_context->globalVars = xmlHashCreate(20);
  }

  // Each name and value in UTF-8, then null.
  std::vector<std::string> strings;
  for (const auto& [name, value] : parameters) {
    strings.push_back(ToLenientUtf8(name));
    strings.push_back(ToLenientUtf8(value));
  }
  std::vector<const char*> params;
  if (!strings.empty()) {
    for (const std::string& string : strings) {
      params.push_back(string.c_str());
    }
    params.push_back(nullptr);
  }
  xsltQuoteUserParams(transform_context,
                      params.empty() ? nullptr : params.data());
  xmlDocPtr const result_doc = xsltApplyStylesheetUser(
      sheet, source, nullptr, nullptr, nullptr, transform_context);

  xsltFreeTransformContext(transform_context);
  xsltFreeSecurityPrefs(security_prefs);

  const bool success = SaveResultToString(result_doc, sheet, result);
  if (success) {
    mime_type = ResultMimeType(result_doc, sheet);
    if (result_doc->encoding) {
      // Read as Latin-1, as Blink's String takes the bytes of the name.
      encoding = base::UTF8ToUTF16(
          Latin1ToUtf8(reinterpret_cast<const char*>(result_doc->encoding)));
    }
  }
  xmlFreeDoc(result_doc);
  sheet->method = original_method;
  return success;
}

std::u16string TextAsXhtmlDocument(std::u16string text) {
  base::ReplaceSubstringsAfterOffset(&text, 0, u"&", u"&amp;");
  base::ReplaceSubstringsAfterOffset(&text, 0, u"<", u"&lt;");
  return u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         u"<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.0 Strict//EN\" "
         u"\"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd\">\n"
         u"<html xmlns=\"http://www.w3.org/1999/xhtml\">\n"
         u"<head><title/></head>\n"
         u"<body>\n"
         u"<pre>" +
         text +
         u"</pre>\n"
         u"</body>\n"
         u"</html>\n";
}

// static
XSLTProcessor* XSLTProcessor::Create(bindings::ExceptionState&) {
  // XSLT is on wherever the interface is, so the constructor never throws
  // Blink's NotSupportedError.
  Window& window = Window::Current();
  window.AddConsoleMessageDiscardingDuplicates(ConsoleLevel::kWarning,
                                               kDeprecationWarning);
  return bindings::MakeGarbageCollected<XSLTProcessor>(window.GetDocument());
}

// static
XSLTProcessor* XSLTProcessor::CreateForProcessingInstruction(
    Document& document) {
  if (Window* const window = document.DefaultView()) {
    window->AddConsoleMessageDiscardingDuplicates(ConsoleLevel::kWarning,
                                                  kDeprecationWarning);
  }
  return bindings::MakeGarbageCollected<XSLTProcessor>(document);
}

XSLTProcessor::XSLTProcessor(Document& document) : document_(&document) {}

XSLTProcessor::~XSLTProcessor() = default;

const bindings::WrapperTypeInfo* XSLTProcessor::GetWrapperTypeInfo() const {
  return &bindings::V8XSLTProcessor::kWrapperTypeInfo;
}

void XSLTProcessor::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(stylesheet_);
  visitor->Trace(stylesheet_root_node_);
  visitor->Trace(document_);
  bindings::ScriptWrappable::Trace(visitor);
}

// static
void XSLTProcessor::GenericErrorFunc(void*, const char*, ...) {}

// static
void XSLTProcessor::ParseErrorFunc(void* user_data, const xmlError* error) {
  Window* const window = static_cast<Window*>(user_data);
  if (!window || !error->message) {
    return;
  }
  ConsoleLevel level = ConsoleLevel::kError;
  switch (error->level) {
    case XML_ERR_NONE:
      level = ConsoleLevel::kDebug;
      break;
    case XML_ERR_WARNING:
      level = ConsoleLevel::kWarning;
      break;
    case XML_ERR_ERROR:
    case XML_ERR_FATAL:
    default:
      level = ConsoleLevel::kError;
      break;
  }
  window->AddConsoleMessage(level, Latin1ToUtf8(error->message));
}

// static
Window* XSLTProcessor::ConsoleOf(Document* document) {
  Window* const window = document ? document->DefaultView() : nullptr;
  return window && window->GetFrame() ? window : nullptr;
}

DocumentFragment* XSLTProcessor::TransformToFragment(Node* source,
                                                     Document* output) {
  std::u16string mime_type;
  std::u16string result;
  std::optional<std::u16string> encoding;
  // An HTML output document takes HTML by default.
  if (output->IsHTMLDocument()) {
    mime_type = u"text/html";
  }
  if (!TransformToString(*source, mime_type, result, encoding)) {
    return nullptr;
  }
  return CreateFragmentForTransformToFragment(result, mime_type, *output);
}

Document* XSLTProcessor::TransformToDocument(Node* source) {
  std::u16string mime_type;
  std::u16string result;
  std::optional<std::u16string> encoding;
  if (!TransformToString(*source, mime_type, result, encoding)) {
    return nullptr;
  }
  return CreateDocumentFromSource(std::move(result), encoding, mime_type,
                                  *source);
}

void XSLTProcessor::SetParameter(const std::optional<std::u16string>&,
                                 const std::u16string& local_name,
                                 const std::u16string& value) {
  // The namespace counts for nothing, as in Blink.
  parameters_[local_name] = value;
}

std::optional<std::u16string> XSLTProcessor::GetParameter(
    const std::optional<std::u16string>&,
    const std::u16string& local_name) const {
  const auto found = parameters_.find(local_name);
  if (found == parameters_.end()) {
    return std::nullopt;
  }
  return found->second;
}

void XSLTProcessor::RemoveParameter(const std::optional<std::u16string>&,
                                    const std::u16string& local_name) {
  parameters_.erase(local_name);
}

void XSLTProcessor::Reset() {
  stylesheet_ = nullptr;
  stylesheet_root_node_ = nullptr;
  parameters_.clear();
}

bool XSLTProcessor::TransformToString(Node& source,
                                      std::u16string& mime_type,
                                      std::u16string& result,
                                      std::optional<std::u16string>& encoding) {
  Document& owner_document = source.GetDocument();
  // What libxml2 and libxslt report of the compile and the transform goes
  // nowhere, where Blink leaves it for the renderer's standard error.
  const XmlDocumentParserScope scope(nullptr, GenericErrorFunc, nullptr,
                                     nullptr);

  // The sheet, parsed again from the node that importStylesheet() kept, whose
  // owner is the node's parent's document, or the processor's for a node of
  // no parent. Its parse loads its imports and includes.
  if (!stylesheet_ && stylesheet_root_node_) {
    Node* const root = stylesheet_root_node_.Get();
    stylesheet_ = bindings::MakeGarbageCollected<XSLStyleSheet>(
        root->ParentNode() ? &root->ParentNode()->GetDocument()
                           : document_.Get(),
        root, GURL(root->GetDocument().UrlForBinding()));
    // Whatever the node is, its markup is the sheet.
    stylesheet_->ParseString(SerializeNode(*root));
  }
  const LoaderScope loader(stylesheet_.Get(), owner_document);
  xsltStylesheetPtr const sheet = stylesheet_ && stylesheet_->GetDocument()
                                      ? stylesheet_->CompileStyleSheet()
                                      : nullptr;
  if (!sheet) {
    stylesheet_ = nullptr;
    return false;
  }
  stylesheet_->ClearDocuments();

  // XmlDocPtrFromNode(): a document's transform source, which the document
  // keeps, or else the source's markup parsed again.
  const bool source_is_document = &source == &owner_document;
  bool success = false;
  TransformSource* const transform_source =
      source_is_document ? owner_document.GetTransformSource() : nullptr;
  if (transform_source && transform_source->PlatformSource()) {
    success = ApplyXslt(sheet, transform_source->PlatformSource(), parameters_,
                        mime_type, result, encoding);
  } else if (xmlDocPtr const source_doc = XmlDocPtrForString(
                 &owner_document, SerializeNode(source),
                 source_is_document
                     ? base::UTF16ToUTF8(owner_document.UrlForBinding())
                     : std::string())) {
    success =
        ApplyXslt(sheet, source_doc, parameters_, mime_type, result, encoding);
    xmlFreeDoc(source_doc);
  }

  xsltFreeStylesheet(sheet);
  stylesheet_ = nullptr;
  return success;
}

Document* XSLTProcessor::CreateDocumentFromSource(
    std::u16string source,
    const std::optional<std::u16string>& encoding,
    const std::u16string& mime_type,
    Node& source_node) {
  Document& owner_document = source_node.GetDocument();
  Window* const context_window = ExecutionContextWindowOf(owner_document);
  if (!context_window) {
    return nullptr;
  }

  // The source document's URL, if the source is one, and otherwise none.
  std::u16string type = mime_type;
  if (mime_type == u"text/plain") {
    type = u"application/xhtml+xml";
    source = TextAsXhtmlDocument(std::move(source));
  }

  // DocumentInit with the source's execution context, which gives the
  // context's origin, and no frame, of the type the result's MIME type says.
  Document* const document =
      type == u"text/html"
          ? static_cast<Document*>(HTMLDocument::Create())
          : static_cast<Document*>(XMLDocument::Create(std::move(type)));
  document->SetCreator(context_window);
  if (&source_node == &owner_document) {
    document->SetUrl(owner_document.UrlForBinding());
  }
  document->SetOrigin(context_window->GetSecurityOrigin());

  const std::string canonical_encoding =
      encoding && !encoding->empty() ? CanonicalTextEncodingName(*encoding)
                                     : std::string("UTF-8");
  if (!canonical_encoding.empty()) {
    document->SetEncoding(canonical_encoding,
                          /*detected_heuristically=*/false,
                          /*saw_decoding_error=*/false);
  } else if (Window* const window = ConsoleOf(document_.Get())) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Document encoding not valid: " + base::UTF16ToUTF8(*encoding));
  }
  document->SetContent(source);
  return document;
}

}  // namespace mitto
