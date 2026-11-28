#include "mitto/dom/xml_document_parser_scope.h"

#include <libxml/globals.h>

namespace mitto {

XmlDocumentParserScope::XmlDocumentParserScope(
    xmlGenericErrorFunc generic_error_func,
    xmlStructuredErrorFunc structured_error_func,
    void* error_context)
    : old_generic_error_func_(xmlGenericError),
      old_structured_error_func_(xmlStructuredError),
      old_generic_error_context_(xmlGenericErrorContext),
      old_structured_error_context_(xmlStructuredErrorContext) {
  if (generic_error_func) {
    xmlSetGenericErrorFunc(error_context, generic_error_func);
  }
  if (structured_error_func) {
    xmlSetStructuredErrorFunc(error_context, structured_error_func);
  }
}

XmlDocumentParserScope::~XmlDocumentParserScope() {
  xmlSetGenericErrorFunc(old_generic_error_context_, old_generic_error_func_);
  xmlSetStructuredErrorFunc(old_structured_error_context_,
                            old_structured_error_func_);
}

}  // namespace mitto
