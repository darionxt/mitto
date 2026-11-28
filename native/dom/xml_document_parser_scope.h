// libxml2's error functions, which belong to the thread, set for one parse or
// transform and put back after it, as Blink's XMLDocumentParserScope sets them.
// A function that is null stays as it was.
//
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser_scope.h
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser_scope.cc

#ifndef MITTO_DOM_XML_DOCUMENT_PARSER_SCOPE_H_
#define MITTO_DOM_XML_DOCUMENT_PARSER_SCOPE_H_

#include <libxml/xmlerror.h>

#include "base/memory/raw_ptr.h"

namespace mitto {

class XmlDocumentParserScope {
 public:
  XmlDocumentParserScope(xmlGenericErrorFunc generic_error_func,
                         xmlStructuredErrorFunc structured_error_func,
                         void* error_context);
  XmlDocumentParserScope(const XmlDocumentParserScope&) = delete;
  XmlDocumentParserScope& operator=(const XmlDocumentParserScope&) = delete;
  ~XmlDocumentParserScope();

 private:
  const xmlGenericErrorFunc old_generic_error_func_;
  const xmlStructuredErrorFunc old_structured_error_func_;
  const raw_ptr<void> old_generic_error_context_;
  const raw_ptr<void> old_structured_error_context_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XML_DOCUMENT_PARSER_SCOPE_H_
