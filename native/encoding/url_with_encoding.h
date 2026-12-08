// Resolves a URL that a document gives, such as a script's src, with its query
// in the document's encoding, as the URL Standard has it and Blink's
// KURL(base, relative, encoding) does for Document::CompleteURL(): each
// character of the query that the encoding has becomes its bytes, and one it
// lacks becomes "&#" its code point ";", percent-encoded as "%26%23...%3B".
// The path and the fragment stay UTF-8.
//
// Upstream: third_party/blink/renderer/platform/weborigin/kurl.cc

#ifndef MITTO_ENCODING_URL_WITH_ENCODING_H_
#define MITTO_ENCODING_URL_WITH_ENCODING_H_

#include <string>
#include <string_view>

#include "url/gurl.h"

namespace mitto {

// `relative` resolved against `base`, with the query in `encoding`, a
// canonical name, or in UTF-8 if it is empty, UTF-8 or UTF-16, which the URL
// Standard encodes as UTF-8. An invalid `base`, such as an empty one, counts as
// none, so that only an absolute URL resolves. An invalid GURL if it does not
// resolve.
GURL ResolveUrlWithEncoding(const GURL& base,
                            std::u16string_view relative,
                            std::string_view encoding);

// Blink's KURL(base, relative) in UTF-8: the URL that `relative` resolves to
// against `base`, or else a URL that is not valid, of the canonicalizer's
// output as far as it got, which KURL keeps as its string.
GURL ResolveUrlKeepingFailure(const GURL& base, std::u16string_view relative);

// What Blink's KURL keeps of `relative` when it does not resolve against
// `base`: the canonicalizer's output as far as it got, which KURL keeps as its
// string while it is not valid, so that a URL such as "//[" is not empty.
// Empty for one that resolves.
std::string UnresolvedUrlSpec(const GURL& base,
                              std::u16string_view relative,
                              std::string_view encoding);

}  // namespace mitto

#endif  // MITTO_ENCODING_URL_WITH_ENCODING_H_
