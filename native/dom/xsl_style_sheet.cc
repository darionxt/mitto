/*
 * This file is part of the XSL implementation.
 *
 * Copyright (C) 2004, 2006, 2008, 2012 Apple Inc. All rights reserved.
 * Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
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

#include "mitto/dom/xsl_style_sheet.h"

#include <libxml/parser.h>
#include <libxml/parserInternals.h>
#include <libxml/uri.h>
#include <libxslt/xsltutils.h>

#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_style_sheet.h"
#include "mitto/dom/document.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/node.h"
#include "mitto/dom/transform_source.h"
#include "mitto/dom/xml_document_parser_scope.h"
#include "mitto/dom/xsl_style_sheet_resource.h"
#include "mitto/dom/xslt_extensions.h"
#include "mitto/dom/xslt_processor.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

XSLStyleSheet::XSLStyleSheet(Document* owner_document,
                             Node* root,
                             std::string original_url,
                             GURL final_url,
                             bool embedded)
    : owner_node_(root),
      original_url_(std::move(original_url)),
      final_url_(std::move(final_url)),
      embedded_(embedded),
      owner_document_(owner_document) {}

XSLStyleSheet::XSLStyleSheet(XSLStyleSheet* parent,
                             std::string original_url,
                             GURL final_url)
    : original_url_(std::move(original_url)),
      final_url_(std::move(final_url)),
      // A child is processed once libxslt has asked for it.
      processed_(false),
      parent_style_sheet_(parent) {}

XSLStyleSheet::~XSLStyleSheet() {
  if (!stylesheet_doc_taken_ && stylesheet_doc_) {
    xmlFreeDoc(stylesheet_doc_.ExtractAsDangling());
  }
}

const bindings::WrapperTypeInfo* XSLStyleSheet::GetWrapperTypeInfo() const {
  return &bindings::V8StyleSheet::kWrapperTypeInfo;
}

std::u16string XSLStyleSheet::Type() const {
  return u"text/xml";
}

std::optional<std::u16string> XSLStyleSheet::Href() const {
  return base::UTF8ToUTF16(original_url_);
}

Node* XSLStyleSheet::OwnerNode() const {
  return owner_node_.Get();
}

XSLStyleSheet* XSLStyleSheet::ParentStyleSheet() const {
  return parent_style_sheet_.Get();
}

std::optional<std::u16string> XSLStyleSheet::Title() const {
  return std::u16string();
}

MediaList* XSLStyleSheet::Media() {
  return nullptr;
}

bool XSLStyleSheet::Disabled() const {
  return disabled_;
}

void XSLStyleSheet::SetDisabled(bool disabled) {
  disabled_ = disabled;
}

void XSLStyleSheet::Trace(cppgc::Visitor* visitor) const {
  StyleSheet::Trace(visitor);
  visitor->Trace(owner_node_);
  visitor->Trace(children_);
  visitor->Trace(parent_style_sheet_);
  visitor->Trace(owner_document_);
}

Document* XSLStyleSheet::OwnerDocument() const {
  for (const XSLStyleSheet* sheet = this; sheet;
       sheet = sheet->parent_style_sheet_.Get()) {
    if (sheet->owner_document_) {
      return sheet->owner_document_.Get();
    }
    if (sheet->owner_node_) {
      return &sheet->owner_node_->GetDocument();
    }
  }
  return nullptr;
}

bool XSLStyleSheet::ParseString(const std::u16string& source) {
  EnsureLibxmlInitialized();

  // Parsed in one piece into a tree.
  if (!stylesheet_doc_taken_ && stylesheet_doc_) {
    xmlFreeDoc(stylesheet_doc_.ExtractAsDangling());
  }
  stylesheet_doc_ = nullptr;
  stylesheet_doc_taken_ = false;

  const XmlDocumentParserScope scope(
      OwnerDocument(), XSLTProcessor::GenericErrorFunc,
      XSLTProcessor::ParseErrorFunc, XSLTProcessor::ConsoleOf(OwnerDocument()));
  if (source.empty()) {
    return false;
  }
  const auto bytes = base::as_chars(base::span(source));
  const int size = base::checked_cast<int>(bytes.size());

  xmlParserCtxtPtr const context =
      xmlCreateMemoryParserCtxt(bytes.data(), size);
  if (!context) {
    return false;
  }
  if (parent_style_sheet_) {
    // A transform may leave its result with references to the dictionaries
    // of the sheet and its children, and freeing a document that uses more
    // than one corrupts memory, so a child takes its parent's.
    xmlDictFree(context->dict);
    context->dict = parent_style_sheet_->stylesheet_doc_->dict;
    xmlDictReference(context->dict);
  }
  stylesheet_doc_ = xmlCtxtReadMemory(
      context, bytes.data(), size, final_url_.possibly_invalid_spec().c_str(),
      Utf16EncodingName(),
      XML_PARSE_NOENT | XML_PARSE_DTDATTR | XML_PARSE_NOWARNING |
          XML_PARSE_NOCDATA);
  xmlFreeParserCtxt(context);
  LoadChildSheets();
  return stylesheet_doc_ != nullptr;
}

void XSLStyleSheet::LoadChildSheets() {
  if (!stylesheet_doc_) {
    return;
  }
  // The root element, past a DTD and the like.
  xmlNodePtr root = stylesheet_doc_->children;
  while (root && root->type != XML_ELEMENT_NODE) {
    root = root->next;
  }
  if (!root) {
    return;
  }
  const auto href_of = [](xmlNodePtr element) {
    xmlChar* const href = xsltGetNsProp(
        element, reinterpret_cast<const xmlChar*>("href"), XSLT_NAMESPACE);
    std::string value = href ? reinterpret_cast<const char*>(href) : "";
    xmlFree(href);
    return value;
  };
  // The imports, which come first among the root's elements.
  xmlNodePtr current = root->children;
  while (current) {
    if (current->type != XML_ELEMENT_NODE) {
      current = current->next;
      continue;
    }
    if (!IS_XSLT_ELEM(current) || !IS_XSLT_NAME(current, "import")) {
      break;
    }
    LoadChildSheet(href_of(current));
    // A load that freed the tree, as one in Blink may (crbug.com/496271580),
    // ends the walk.
    if (stylesheet_doc_taken_) {
      return;
    }
    current = current->next;
  }
  // Then the includes.
  for (; current; current = current->next) {
    if (current->type == XML_ELEMENT_NODE && IS_XSLT_ELEM(current) &&
        IS_XSLT_NAME(current, "include")) {
      LoadChildSheet(href_of(current));
      if (stylesheet_doc_taken_) {
        return;
      }
    }
  }
}

void XSLStyleSheet::LoadChildSheet(const std::string& href) {
  // Against the parent's URL.
  const GURL url = ResolveAgainst(BaseUrl(), href);
  // A sheet whose URL a sheet above it has is a cycle, which loads nothing.
  for (const XSLStyleSheet* parent = ParentStyleSheet(); parent;
       parent = parent->ParentStyleSheet()) {
    if (url == parent->BaseUrl()) {
      return;
    }
  }
  Document* const owner = OwnerDocument();
  if (!owner) {
    return;
  }
  std::optional<LoadedXslStyleSheet> loaded =
      FetchXslStyleSheetSynchronously(*owner, url);
  if (!loaded) {
    return;
  }
  XSLStyleSheet* const child = bindings::MakeGarbageCollected<XSLStyleSheet>(
      this, url.possibly_invalid_spec(), std::move(loaded->url));
  children_.push_back(child);
  child->ParseString(loaded->text);
}

xmlDocPtr XSLStyleSheet::LocateStylesheetSubResource(xmlDocPtr parent_doc,
                                                     const xmlChar* uri) {
  const bool matched_parent = parent_doc == GetDocument();
  for (size_t i = 0; i < children_.size(); ++i) {
    XSLStyleSheet* const child = children_[i];
    if (matched_parent) {
      if (child->processed_) {
        // libxslt has it already.
        continue;
      }
      // The child's href canonicalized by libxml2, as libxslt canonicalized
      // the URI it asks for.
      xmlChar* const base =
          xmlNodeGetBase(parent_doc, reinterpret_cast<xmlNodePtr>(parent_doc));
      xmlChar* const child_uri = xmlBuildURI(
          reinterpret_cast<const xmlChar*>(child->href().c_str()), base);
      const bool equal = xmlStrEqual(uri, child_uri);
      xmlFree(base);
      xmlFree(child_uri);
      if (equal) {
        child->MarkAsProcessed();
        return child->GetDocument();
      }
      continue;
    }
    if (xmlDocPtr const result =
            child->LocateStylesheetSubResource(parent_doc, uri)) {
      return result;
    }
  }
  return nullptr;
}

void XSLStyleSheet::MarkAsProcessed() {
  DCHECK(!processed_);
  DCHECK(!stylesheet_doc_taken_);
  processed_ = true;
  stylesheet_doc_taken_ = true;
}

xmlDocPtr XSLStyleSheet::GetDocument() const {
  if (embedded_) {
    if (const Document* const document = OwnerDocument()) {
      if (const TransformSource* const source =
              document->GetTransformSource()) {
        return source->PlatformSource();
      }
    }
  }
  return stylesheet_doc_;
}

xsltStylesheetPtr XSLStyleSheet::CompileStyleSheet() {
  InitializeLibXslt();

  // libxslt finds the element by the document's processing instruction, and
  // compiles a copy of it.
  if (embedded_) {
    return xsltLoadStylesheetPI(GetDocument());
  }

  // libxslt may spoil the tree of a sheet that fails to compile, so a second
  // try is unsafe.
  if (compilation_failed_) {
    return nullptr;
  }

  // The compiled sheet owns the tree from here on.
  DCHECK(!stylesheet_doc_taken_);
  xsltStylesheetPtr const result = xsltParseStylesheetDoc(stylesheet_doc_);
  if (result) {
    stylesheet_doc_taken_ = true;
  } else {
    // The tree is of no more use, and goes now rather than with the sheet.
    compilation_failed_ = true;
    xmlFreeDoc(stylesheet_doc_.ExtractAsDangling());
  }
  return result;
}

void XSLStyleSheet::ClearDocuments() {
  // libxslt owns them now.
  stylesheet_doc_ = nullptr;
  for (size_t i = 0; i < children_.size(); ++i) {
    children_[i]->ClearDocuments();
  }
}

}  // namespace mitto
