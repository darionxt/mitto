// libxslt as Blink sets it up for XSLTProcessor: the extension elements that
// write more than one result are unregistered, so that xsl:fallback applies,
// and a transform has one extension function, EXSLT's node-set().
//
// libxslt reports what goes wrong in a compile or a transform through its
// generic error function, which Blink leaves writing to the renderer's
// standard error. A Page shares its standard error with the process that
// holds the library, so here it writes nowhere, which no page can tell.
//
// Upstream: third_party/blink/renderer/core/xml/xslt_extensions.h
// Upstream: third_party/blink/renderer/core/xml/xslt_extensions.cc

#ifndef MITTO_DOM_XSLT_EXTENSIONS_H_
#define MITTO_DOM_XSLT_EXTENSIONS_H_

#include <libxslt/xsltInternals.h>

namespace mitto {

// Initializes libxslt once, before any style sheet is compiled.
void InitializeLibXslt();

// Gives a transform EXSLT's node-set(), which also makes a node-set of one text
// node of a string, as libexslt 1.1.11's did.
void RegisterXsltExtensions(xsltTransformContextPtr context);

}  // namespace mitto

#endif  // MITTO_DOM_XSLT_EXTENSIONS_H_
