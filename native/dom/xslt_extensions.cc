#include "mitto/dom/xslt_extensions.h"

#include <libxml/xpathInternals.h>
#include <libxslt/extensions.h>
#include <libxslt/extra.h>
#include <libxslt/xslt.h>
#include <libxslt/xsltutils.h>

#include "base/check.h"
#include "base/compiler_specific.h"

namespace mitto {

namespace {

// libexslt 1.1.11's node-set(), as Blink copies it.
void ExsltNodeSetFunction(xmlXPathParserContextPtr context, int nargs) {
  if (nargs != 1) {
    xmlXPathSetArityError(context);
    return;
  }

  if (xmlXPathStackIsNodeSet(context)) {
    xsltFunctionNodeSet(context, nargs);
    return;
  }

  // node-set() also takes a string and makes a node-set of one text node of
  // it. This may dereference null if an allocation fails, as Blink's does.

  // A document to hold the text node.
  xsltTransformContextPtr transform_context =
      xsltXPathGetTransformContext(context);
  xmlDocPtr fragment = xsltCreateRVT(transform_context);
  xsltRegisterLocalRVT(transform_context, fragment);

  xmlChar* const value = xmlXPathPopString(context);
  xmlNodePtr const text = xmlNewDocText(fragment, value);
  xmlAddChild(reinterpret_cast<xmlNodePtr>(fragment), text);
  xmlXPathObjectPtr const result = xmlXPathNewNodeSet(text);
  CHECK(result);

  if (value) {
    xmlFree(value);
  }

  valuePush(context, result);
}

PRINTF_FORMAT(2, 3)
void IgnoreGenericError(void*, const char*, ...) {}

}  // namespace

void InitializeLibXslt() {
  static bool did_init = false;
  if (did_init) {
    return;
  }
  did_init = true;

  // xsltInit() registers extension elements that write more results than one
  // (libxslt:debug, saxon:output, xalan:write, xt:document and xsl:document).
  // XSLTProcessor makes only one result tree, so they go before any style
  // sheet is compiled, and xsl:fallback applies instead.
  xsltInit();
  xsltUnregisterExtModuleElement(reinterpret_cast<const xmlChar*>("debug"),
                                 XSLT_LIBXSLT_NAMESPACE);
  xsltUnregisterExtModuleElement(reinterpret_cast<const xmlChar*>("output"),
                                 XSLT_SAXON_NAMESPACE);
  xsltUnregisterExtModuleElement(reinterpret_cast<const xmlChar*>("write"),
                                 XSLT_XALAN_NAMESPACE);
  xsltUnregisterExtModuleElement(reinterpret_cast<const xmlChar*>("document"),
                                 XSLT_XT_NAMESPACE);
  xsltUnregisterExtModuleElement(reinterpret_cast<const xmlChar*>("document"),
                                 XSLT_NAMESPACE);

  xsltSetGenericErrorFunc(nullptr, IgnoreGenericError);
}

void RegisterXsltExtensions(xsltTransformContextPtr context) {
  xsltRegisterExtFunction(
      context, reinterpret_cast<const xmlChar*>("node-set"),
      reinterpret_cast<const xmlChar*>("http://exslt.org/common"),
      ExsltNodeSetFunction);
}

}  // namespace mitto
