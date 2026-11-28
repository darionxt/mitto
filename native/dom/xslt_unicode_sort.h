// xsl:sort as Blink sorts: text by ICU's collation of the sort's lang, English
// by default, with its case-order, where libxslt's own sort compares code
// points.
//
// Upstream: third_party/blink/renderer/core/xml/xslt_unicode_sort.h
// Upstream: third_party/blink/renderer/core/xml/xslt_unicode_sort.cc

#ifndef MITTO_DOM_XSLT_UNICODE_SORT_H_
#define MITTO_DOM_XSLT_UNICODE_SORT_H_

#include <libxslt/xsltInternals.h>

namespace mitto {

// A sort function for xsltSetCtxtSortFunc().
void XsltUnicodeSortFunction(xsltTransformContextPtr context,
                             xmlNodePtr* sorts,
                             int nbsorts);

}  // namespace mitto

#endif  // MITTO_DOM_XSLT_UNICODE_SORT_H_
