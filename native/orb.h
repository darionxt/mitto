// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Opaque Response Blocking, as Chrome 157's network service holds a renderer's
// request of mode no-cors to it: a response from another origin than its
// initiator's that is sure to be no image, script, style sheet or media, by its
// MIME type, its X-Content-Type-Options or its first bytes, is blocked. Chrome
// 157 has kOpaqueResponseBlockingErrorsForAllFetches off, so a blocked request
// of an empty destination, a fetch()'s, gets an empty response, and any other
// a network error.
//
// Upstream: services/network/public/cpp/orb/orb_api.h
// Upstream: services/network/public/cpp/orb/orb_impl.h

#ifndef MITTO_ORB_H_
#define MITTO_ORB_H_

#include <stdint.h>

#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "base/memory/raw_ref.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace net {
class HttpResponseHeaders;
}  // namespace net

namespace mitto::network::orb {

// The response's content length, as URLLoader gives URLResponseHead's: its
// Content-Length, or -1 for none.
int64_t ContentLengthOf(const net::HttpResponseHeaders& headers);

// Used to strip response headers if ORB made a decision to block the response.
void SanitizeBlockedResponseHeaders(net::HttpResponseHeaders& headers,
                                    int64_t& content_length);

// Per-URLLoaderFactory state (used by ORB for marking specific URLs as media
// and allowing them in subsequent range requests).
using PerFactoryState = std::set<GURL>;

// OpaqueResponseBlockingAnalyzer, the one ResponseAnalyzer that Chrome makes.
class ResponseAnalyzer final {
 public:
  // Decision for what to do with the HTTP response being analyzed.
  enum class Decision {
    kAllow,
    kBlock,
    kSniffMore,
  };

  // Decision for how to signal a blocking decision to the network stack and
  // the application.
  enum class BlockedResponseHandling {
    kEmptyResponse,
    kNetworkError,
  };

  // The caller needs to guarantee that `state`'s lifetime is at least as long
  // as the lifetime of the ResponseAnalyzer.
  explicit ResponseAnalyzer(PerFactoryState& state);

  ResponseAnalyzer(const ResponseAnalyzer&) = delete;
  ResponseAnalyzer& operator=(const ResponseAnalyzer&) = delete;

  ~ResponseAnalyzer();

  // The Init method should be called exactly once.  The Init method attempts
  // to calculate the `Decision` based on the HTTP response headers.  If
  // `kSniffMore` is returned, then Sniff or HandleEndOfSniffableResponseBody
  // needs to be called to reach the `Decision`. `no_cors` says whether the
  // request's mode is no-cors, and `empty_destination` whether its destination
  // is the empty string; `content_length` is the response's, or -1.
  Decision Init(const GURL& request_url,
                const std::optional<url::Origin>& request_initiator,
                bool no_cors,
                bool empty_destination,
                const net::HttpResponseHeaders& headers,
                int64_t content_length);

  // The Sniff method should be called if an earlier call to Init (or Sniff)
  // returned Decision::kSniffMore.  This method will attempt to calculate the
  // `Decision` based on the (prefix of the) HTTP response body.
  Decision Sniff(std::string_view data);

  // The HandleEndOfSniffableResponseBody should be called if earlier calls to
  // Init/Sniff returned kSniffMore, but there is nothing more to sniff (because
  // the end of the response body was reached, or because we've reached the
  // maximum number of bytes to sniff).  This method will return kAllow or
  // kBlock (and should not return kSniffMore).
  Decision HandleEndOfSniffableResponseBody();

  // True if the analyzed response should report the blocking decision in a
  // warning message written to the DevTools console.
  bool ShouldReportBlockedResponse() const;

  // How should a blocked response be treated?
  BlockedResponseHandling ShouldHandleBlockedResponseAs() const;

 private:
  void StoreAllowedAudioVideoRequest(const GURL& media_url);
  bool IsAllowedAudioVideoRequest(const GURL& media_url);

  // The MIME type from the `Content-Type` header of the HTTP response.
  std::string mime_type_;

  // Whether the HTTP status is OK according to
  // https://fetch.spec.whatwg.org/#ok-status.
  bool is_http_status_okay_ = true;

  // Whether the `X-Content-Type-Options: nosniff` HTTP response header is
  // present.
  bool is_no_sniff_header_present_ = true;

  // Final request URL (final = after all redirects).
  GURL final_request_url_;

  // Whether Content length was 0, or the HTTP status was 204.
  bool is_empty_response_ = false;

  // Remembering which past requests sniffed as media.
  raw_ref<PerFactoryState> per_factory_state_;

  // Whether the request destination is the empty string. Note that this value
  // always originates from the renderer.
  bool empty_destination_ = true;
};

}  // namespace mitto::network::orb

#endif  // MITTO_ORB_H_
