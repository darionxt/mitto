// X-Frame-Options and a Content-Security-Policy's frame-ancestors, which
// Chrome's network service parses from the response of a frame's navigation
// and its browser holds the frame's ancestors to, as the library does here.

#ifndef MITTO_FRAME_ANCESTORS_H_
#define MITTO_FRAME_ANCESTORS_H_

#include <string>
#include <string_view>
#include <vector>

#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

// What AncestorThrottle::WillProcessResponse() makes of the response of a
// frame's navigation that makes a document: whether a
// Content-Security-Policy's frame-ancestors or X-Frame-Options blocks it, and
// what Chrome writes to the console of the page for it.
struct FrameAncestorsCheck {
  FrameAncestorsCheck();
  FrameAncestorsCheck(FrameAncestorsCheck&&);
  FrameAncestorsCheck& operator=(FrameAncestorsCheck&&);
  ~FrameAncestorsCheck();

  bool blocked = false;
  // Errors, in the order Chrome writes them: the violations of
  // frame-ancestors, which go to the console of the ancestor that fails it,
  // then X-Frame-Options' error, and, for a document that commits, what the
  // parser of its frame-ancestors directives found wrong, which go to the
  // frame's.
  std::vector<std::string> console_errors;
};

// `lines` are the response's header lines, `url` its URL after any
// redirects, which `redirected` says it followed, and `ancestors` the origins
// that the frame's ancestors' documents last committed, from its parent up.
// Upstream: content/browser/renderer_host/ancestor_throttle.cc
FrameAncestorsCheck CheckFrameAncestors(
    std::string_view lines,
    const GURL& url,
    bool redirected,
    const std::vector<url::Origin>& ancestors);

}  // namespace mitto

#endif  // MITTO_FRAME_ANCESTORS_H_
