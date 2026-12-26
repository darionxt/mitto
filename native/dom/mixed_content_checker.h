// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2016 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Mixed content, as Blink's renderer holds a request of a secure context's to
// it: which requests of a window or a worker go to an insecure URL from a
// page loaded over HTTPS, which of them Chrome blocks, which it upgrades to
// HTTPS of itself, as an image, and which upgrade-insecure-requests upgrades.
// Chrome's browser holds a frame's navigations to the same, which the Session
// does.
//
// Chrome's settings are its defaults: no insecure content runs, as
// allowRunningOfInsecureContent is false, and nothing makes the checks
// stricter than a policy's block-all-mixed-content does.
//
// Upstream: third_party/blink/renderer/core/loader/mixed_content_checker.cc
// Upstream: third_party/blink/renderer/platform/loader/mixed_content.cc

#ifndef MITTO_DOM_MIXED_CONTENT_CHECKER_H_
#define MITTO_DOM_MIXED_CONTENT_CHECKER_H_

#include <stdint.h>

#include <string_view>

#include "mitto/dom/content_security_policy.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

class ExecutionContext;
class Window;

class MixedContentChecker final {
 public:
  using RequestContext = ContentSecurityPolicy::RequestContext;
  using ReportingDisposition = ContentSecurityPolicy::ReportingDisposition;

  MixedContentChecker() = delete;

  // IsMixedContent(): whether a request of a document of `origin`, or of a
  // document of an opaque origin made for it, to `url` is mixed content: the
  // origin is HTTPS's and the URL is not potentially trustworthy.
  static bool IsMixedContent(const url::Origin& origin, const GURL& url);

  // ShouldBlockFetch() of a window's request, ShouldBlockFetchOnWorker() of a
  // worker's: whether Chrome blocks a request of `request_context` to `url`,
  // as it starts, or at a redirect, with the URL it started at. A mixed one
  // first reports a violation of the URL it started at to each policy of the
  // context's that has block-all-mixed-content, whatever `reporting` says,
  // and then the console says what came of it, unless `reporting` suppresses
  // that. `outside_settings` asks of a worker's outside settings, its
  // creator's, which its top-level module graph is fetched with.
  static bool ShouldBlockFetch(ExecutionContext& context,
                               RequestContext request_context,
                               const GURL& url_before_redirects,
                               const GURL& url,
                               ReportingDisposition reporting,
                               bool outside_settings = false);

  // ShouldBlockFetchOnWorker() of a module that a worklet of `window` asks
  // for: a worklet blocks each mixed request, one to a local network too, and
  // only `csp`, its copy of the window's policies, says so.
  static bool ShouldBlockFetchOfWorklet(const Window& window,
                                        ContentSecurityPolicy& csp,
                                        const GURL& url_before_redirects,
                                        const GURL& url);

  // UpgradeInsecureRequest() of a request of `request_context` that is no
  // navigation, frame type kNone: makes an http: `url` https:, keeping a port
  // other than 80, under the context's upgrade-insecure-requests, or as
  // Chrome upgrades an image of itself (ShouldAutoupgrade()), whose upgrade
  // the console says. Returns whether the request's redirects are upgraded
  // too: network::ResourceRequest's upgrade_if_insecure, which an https: URL
  // of either gets as well. Blink makes it between the request's report-only
  // and enforced policies.
  static bool UpgradeInsecureRequest(ExecutionContext& context,
                                     RequestContext request_context,
                                     GURL& url,
                                     bool outside_settings = false);

  // The same for a module of a worklet, under `insecure_request_policy`, that
  // of the settings that its graph is fetched with.
  static bool UpgradeInsecureRequestOfWorklet(uint8_t insecure_request_policy,
                                              GURL& url);

  // IsWebSocketAllowed(): whether a context may connect to `url`, a ws: or
  // wss: URL after its upgrade, as WebSocketChannelImpl::Connect() asks, with
  // the console's error for one that it may not.
  static bool IsWebSocketAllowed(ExecutionContext& context, const GURL& url);

  // IsMixedFormAction(): whether a form of `window`'s that submits to `url`
  // is mixed, which never blocks it, with the console's warning, unless
  // `reporting` suppresses that.
  static bool IsMixedFormAction(Window& window,
                                const GURL& url,
                                ReportingDisposition reporting);

  // MixedContentFound(): what `window` hears of a navigation of its frame to
  // `url` that Chrome's browser found to be mixed content in `mixed`'s
  // document, whose request `context` names: the console's error, or its
  // warning where the navigation goes on, which names the page by
  // `mixed_url`, the URL that the browser last committed for that document,
  // where the two frames share a process, and by its origin's URL otherwise,
  // empty for an opaque origin, and a violation of each policy of the window
  // with block-all-mixed-content, of `url_before_redirects`. The console's
  // line has no place, as none of the Page's has.
  static void MixedContentFound(Window& window,
                                const Window& mixed,
                                const GURL& mixed_url,
                                const GURL& url,
                                std::string_view context,
                                bool allowed,
                                const GURL& url_before_redirects);
};

}  // namespace mitto

#endif  // MITTO_DOM_MIXED_CONTENT_CHECKER_H_
