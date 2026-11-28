#include "mitto/dom/xsl_style_sheet.h"

#include <libxml/parser.h>
#include <libxml/parserInternals.h>

#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xml_document_parser_scope.h"
#include "mitto/dom/xslt_extensions.h"
#include "mitto/dom/xslt_processor.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

XSLStyleSheet::XSLStyleSheet(Document* owner_document, Node* root, GURL url)
    : owner_node_(root),
      final_url_(std::move(url)),
      owner_document_(owner_document) {}

XSLStyleSheet::~XSLStyleSheet() {
  if (!stylesheet_doc_taken_ && stylesheet_doc_) {
    xmlFreeDoc(stylesheet_doc_.ExtractAsDangling());
  }
}

void XSLStyleSheet::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(owner_node_);
  visitor->Trace(owner_document_);
}

Document* XSLStyleSheet::OwnerDocument() const {
  if (owner_document_) {
    return owner_document_.Get();
  }
  return owner_node_ ? &owner_node_->GetDocument() : nullptr;
}

bool XSLStyleSheet::ParseString(const std::u16string& source) {
  EnsureLibxmlInitialized();

  // Parsed in one piece into a tree.
  if (!stylesheet_doc_taken_ && stylesheet_doc_) {
    xmlFreeDoc(stylesheet_doc_.ExtractAsDangling());
  }
  stylesheet_doc_ = nullptr;
  stylesheet_doc_taken_ = false;

  const XmlDocumentParserScope scope(XSLTProcessor::GenericErrorFunc,
                                     XSLTProcessor::ParseErrorFunc,
                                     XSLTProcessor::ConsoleOf(OwnerDocument()));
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
  stylesheet_doc_ = xmlCtxtReadMemory(
      context, bytes.data(), size, final_url_.possibly_invalid_spec().c_str(),
      Utf16EncodingName(),
      XML_PARSE_NOENT | XML_PARSE_DTDATTR | XML_PARSE_NOWARNING |
          XML_PARSE_NOCDATA);
  xmlFreeParserCtxt(context);
  return stylesheet_doc_ != nullptr;
}

xsltStylesheetPtr XSLStyleSheet::CompileStyleSheet() {
  InitializeLibXslt();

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
  // libxslt owns it now.
  stylesheet_doc_ = nullptr;
}

}  // namespace mitto
