// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a request on the network thread and whoever asked for it say to each
// other. A caller of the C API asks through a RequestChannel, and a Page
// through its PageHost; the request itself, its rules and its hops, are the
// same for both.

#ifndef MITTO_REQUEST_CLIENT_H_
#define MITTO_REQUEST_CLIENT_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/time/time.h"
#include "mitto/cors_error_status.h"
#include "mitto/request_channel.h"
#include "net/base/io_buffer.h"
#include "net/base/request_priority.h"
#include "url/gurl.h"

namespace mitto {

// What a request took, once it has ended, as Chrome's network service tells
// Blink when it completes: the body's bytes as they came over the wire, before
// any content coding was undone, every byte received, headers included, and
// when it ended.
struct RequestTotals {
  int64_t raw_body_bytes = 0;
  int64_t received_bytes = 0;
  base::TimeTicks completion_time;
};

// What was left to read of a body that had all come, and what its request took
// (RunningRequest::AbandonAfterReading()).
struct RestOfBody {
  std::string bytes;
  RequestTotals totals;
};

// Hears how a request goes, on the network thread.
class RequestClient {
 public:
  virtual ~RequestClient() = default;

  // The response so far, as a MITTO_EVENT_RESPONSE_STARTED or
  // MITTO_EVENT_REDIRECT_FOLLOWED event describes it.
  virtual void OnResponseEvent(RequestEvent event) = 0;

  // Whether the response that `event` describes may go on: a redirect be
  // followed, or a response reach the client. net::OK lets it, and any other
  // net error ends the request with it before OnResponseEvent() hears of it,
  // such as net::ERR_FAILED, as Chrome's CORS check fails a request. Called
  // with the event of each.
  virtual int CheckResponse(const RequestEvent& event) = 0;

  // Whether the client checks a redirect itself before the request follows
  // it, as a Page checks a redirect of its own request against its
  // Content-Security-Policies, as Blink's ResourceLoader::WillFollowRedirect()
  // does. False, as for every client but a Page's request, lets the request
  // go on at once. True holds the redirect, with the request's timers
  // stopped, until RunningRequest::FollowRedirect() or the request's end.
  // Called once CheckResponse() and OnResponseEvent() have had the redirect's
  // event, with where it goes, and whether //net upgraded its http: URL to
  // https: for upgrade_if_insecure (RedirectInfo's
  // insecure_scheme_was_upgraded).
  virtual bool HoldsRedirect(const GURL& new_url,
                             bool insecure_scheme_was_upgraded);

  // What the next read of the body goes into, and how many bytes it may take
  // at most. Nothing else touches the buffer during a read.
  virtual net::IOBuffer* read_buffer() = 0;
  virtual int read_size() const = 0;

  // `size` bytes of the body have arrived at the start of read_buffer(). No
  // more is read until the client asks again.
  virtual void OnBodyRead(size_t size) = 0;

  // The stream body wants more of what the caller writes. Only a caller of the
  // C API sends one.
  virtual void OnBodyWanted() {}

  // `position` of the `size` bytes of the body have gone, if the request's
  // options ask for that (RequestOptions::report_upload_progress).
  virtual void OnUploadProgress(uint64_t position, uint64_t size) {}

  // The address that the request, or its preflight, connected to ends it, just
  // before OnTotals(): URLLoaderCompletionStatus's cors_error_status.
  virtual void OnCorsError(const network::CorsErrorStatus& status) {}

  // What the request took, just before OnFinished().
  virtual void OnTotals(const RequestTotals& totals) {}

  // The request has ended: net::OK when all of the body has come, and
  // otherwise a net error. Nothing more comes, and the client may go.
  virtual void OnFinished(int net_error) = 0;
};

// What whoever asked for a request can tell it, on the network thread.
class RunningRequest {
 public:
  // Reads the next part of the body into the client's buffer, once a response
  // has started.
  virtual void ReadBody() = 0;

  // Ends the request, and tells its client nothing more, because the client
  // is going.
  virtual void Abandon() = 0;
  // Ends the request as Abandon() does, once it has read what has come of
  // the body, as Chrome's network service, whose URLLoader reads on into the
  // body's pipe, ends a request when its loader goes: a body that has all
  // come keeps its connection, and a read that waits closes it. Returns what
  // was left of a body that it read to its end, if that is at most `room`
  // bytes, and nothing of a body that is larger, or fails, or whose next part
  // or end has yet to come.
  virtual std::optional<RestOfBody> AbandonAfterReading(size_t room) = 0;
  // Ends the request as Abandon() does, and closes its connection, so that
  // none of what is left of the response comes over it, as URLLoader's
  // BlockResponseForOrb() calls URLRequest::AbortAndCloseConnection().
  virtual void AbortAndCloseConnection() = 0;

  // Ends the request once //net has sent it, or at once if it has, and tells
  // its client nothing more, because the client is going: a dedicated worker
  // that ends, whose loaders Chrome ends with it, though their end reaches the
  // network service only after the worker's thread has gone, when a request
  // that has started is on the wire. A body that streams, or a request in its
  // preflight, ends at once, and one that //net has not sent within a second
  // ends then. `on_end` runs once the request has ended, so that what it
  // holds, such as its share of the keepalive limits, goes with it.
  virtual void AbandonOnceSent(base::ScopedClosureRunner on_end) = 0;

  // Goes on to the request's end with no client, reading and dropping what
  // its response holds, because its client is going and the request outlives
  // it, as Chrome's KeepAliveURLLoader finishes a keepalive request after its
  // renderer has gone. `check_response` takes the place of the client's
  // CheckResponse(), so that the request's checks go on with it, as the
  // network service's CORS checks go on without the renderer. A redirect
  // that the client held is followed, or ends the request with
  // `held_redirect_error` where that is not net::OK, as KeepAliveURLLoader
  // refuses a redirect that its WillFollowRedirect() does not allow.
  // Upstream: content/browser/loader/keep_alive_url_loader.h
  virtual void Detach(
      base::RepeatingCallback<int(const RequestEvent&)> check_response,
      int held_redirect_error) = 0;

  // For a body that streams: goes on with a read of it that waits, now that
  // more of it, or its end, is in its channel. This may end the request.
  virtual void SendBody() = 0;
  // For a body that streams: ends the request with ERR_FAILED, because the
  // body's source failed, as a data pipe's producer that closes with an
  // error fails the upload in Chrome's network service.
  virtual void FailBody() = 0;
  // The client has taken what OnUploadProgress() last told.
  virtual void UploadProgressTaken() = 0;

  // Goes on with `priority`, also after a redirect, as URLLoader::SetPriority()
  // hands it to the request.
  virtual void SetPriority(net::RequestPriority priority) = 0;

  // Follows the redirect that the client's HoldsRedirect() held.
  virtual void FollowRedirect() = 0;
  // Ends the request with `net_error` in place of following the redirect that
  // the client's HoldsRedirect() held, as Chrome's browser ends one that its
  // own checks refuse once the renderer has let it go.
  virtual void RefuseRedirect(int net_error) = 0;

 protected:
  virtual ~RunningRequest() = default;
};

}  // namespace mitto

#endif  // MITTO_REQUEST_CLIENT_H_
