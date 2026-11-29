/**
 * Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/**
 * Copyright (C) 2001-2002 Thomas Broyer, Charlie Bozeman and Daniel Veillard.
 * Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is fur-
 * nished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FIT-
 * NESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
 * AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CON-
 * NECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * Except as contained in this notice, the name of the authors shall not
 * be used in advertising or otherwise to promote the sale, use or other deal-
 * ings in this Software without prior written authorization from him.
 */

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
