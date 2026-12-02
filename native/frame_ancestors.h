// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// X-Frame-Options and a Content-Security-Policy's frame-ancestors, which
// Chrome's network service parses from the response of a frame's navigation
// and its browser holds the frame's ancestors to, as the library does here.

#ifndef MITTO_FRAME_ANCESTORS_H_
#define MITTO_FRAME_ANCESTORS_H_

#include <stddef.h>

#include <string>
#include <string_view>
#include <vector>

#include "base/functional/function_ref.h"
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
  // The errors that NavigationRequest defers to the console of the document
  // that commits, the error page of one that is blocked: X-Frame-Options',
  // and, for a document of the response, what the parser of its
  // frame-ancestors found wrong.
  std::vector<std::string> document_errors;
  // How many more of them the parser found than were kept.
  size_t dropped_document_errors = 0;
};

// `lines` are the response's header lines, `url` its URL after any
// redirects, which `redirected` says it followed, and `ancestors` the origins
// that the frame's ancestors' documents last committed, from its parent up.
// Each violation of frame-ancestors goes to `violation` as it is found, for
// the console of the ancestor that fails it, and at most
// `max_document_errors` document errors are kept.
// Upstream: content/browser/renderer_host/ancestor_throttle.cc
FrameAncestorsCheck CheckFrameAncestors(
    std::string_view lines,
    const GURL& url,
    bool redirected,
    const std::vector<url::Origin>& ancestors,
    size_t max_document_errors,
    base::FunctionRef<void(std::string)> violation);

}  // namespace mitto

#endif  // MITTO_FRAME_ANCESTORS_H_
