#ifndef MITTO_REQUEST_CHANNEL_H_
#define MITTO_REQUEST_CHANNEL_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/synchronization/condition_variable.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "base/time/time.h"
#include "mitto/ip_address_space.h"
#include "net/base/io_buffer.h"
#include "net/base/load_timing_info.h"

namespace mitto {

// One event of a request. Each MITTO_EVENT type uses the fields that MittoEvent
// says it does.
struct RequestEvent {
  RequestEvent();
  RequestEvent(RequestEvent&&);
  RequestEvent& operator=(RequestEvent&&);
  ~RequestEvent();

  int32_t type = 0;
  int32_t status = 0;
  int32_t net_error = 0;
  bool from_cache = false;
  std::string protocol;
  std::string url;
  std::string headers;
  // The status line's reason phrase, and whether the request followed a
  // redirect to get here, which a Page's Response tells its scripts.
  std::string status_text;
  bool redirected = false;
  // What the connection negotiated, which a Page's chrome.loadTimes() gives,
  // as net::HttpResponseInfo has it: the ALPN protocol, "unknown" for none,
  // whether ALPN chose one, and whether it went over HTTP/2 or QUIC.
  std::string alpn_negotiated_protocol;
  bool was_alpn_negotiated = false;
  bool was_fetched_via_spdy = false;
  // For a redirect that is about to be followed: where it goes, and the
  // method of the next hop.
  std::string new_url;
  std::string new_method;
  // Whether //net made `new_url` https: from http: for the request's
  // upgrade_if_insecure, as net::RedirectInfo's insecure_scheme_was_upgraded.
  bool insecure_scheme_was_upgraded = false;
  // How the hop went, for a Page's Performance Timeline, as Chrome's network
  // service gives Blink a response's load timing: //net's times of the hop,
  // the bytes received so far, and whether the cache had the response
  // validated by the server.
  net::LoadTimingInfo load_timing;
  int64_t received_bytes = 0;
  bool validated = false;
  // Whether the HTTP cache answered the hop with a stale response that its
  // stale-while-revalidate allows, and asks for a revalidation, as
  // net::HttpResponseInfo's async_revalidation_requested says of a request
  // with net::LOAD_SUPPORT_ASYNC_REVALIDATION.
  bool async_revalidation_requested = false;
  // When the response came, which a response from the cache keeps, and the
  // method that its request started with, before any redirect.
  base::Time response_time;
  std::string method;
  // When the request's first hop started, and, for a navigation that
  // restarted for Critical-CH, when it did, null once a redirect has come
  // since, and whether it did at all.
  base::TimeTicks first_request_start;
  base::TimeTicks critical_ch_restart;
  bool restarted_for_critical_ch = false;
  // The Referer that the last hop sent, which //net keeps through each
  // redirect, so that a page's navigation gives it to its document.
  std::string referrer;
  // Whether the hop sent credentials, as URLRequest::allow_credentials()
  // says, which network::URLResponseHead's request_include_credentials gives
  // the network service's Cross-Origin-Resource-Policy check.
  bool included_credentials = false;
  // The address space of the address that the response came from, unknown if it
  // came through a proxy, which a document or worker that a Page makes of it
  // has unless its policies say otherwise.
  network::IPAddressSpace address_space = network::IPAddressSpace::kUnknown;
};

// Carries one request's events and body from the network thread to whichever
// thread holds its handle. The network thread only ever holds the lock for a
// moment, so a caller that is slow or blocked cannot hold up its traffic.
class RequestChannel : public base::RefCountedThreadSafe<RequestChannel> {
 public:
  // How much of a body is held here at most. The network thread reads into a
  // buffer of this size, and only once the caller has emptied it and asked for
  // more.
  static constexpr int kReadBufferSize = 64 * 1024;

  // How much of a stream body waits here at most, with no more accepted until
  // //net has taken it all.
  static constexpr size_t kBodyBufferSize = 64 * 1024;

  RequestChannel();

  RequestChannel(const RequestChannel&) = delete;
  RequestChannel& operator=(const RequestChannel&) = delete;

  // Called on any thread.
  //
  // Takes the next event into `event` and returns net::OK. Waits for one for up
  // to `timeout`, or for as long as it takes if that is nullopt. Returns
  // net::ERR_IO_PENDING if none arrived in that time, and
  // net::ERR_INVALID_ARGUMENT if the last event was already taken.
  int NextEvent(std::optional<base::TimeDelta> timeout, RequestEvent& event);

  // Called on any thread.
  //
  // Copies body bytes that have arrived into `output` and returns how many. If
  // none are waiting, returns 0 once the request has finished and otherwise
  // net::ERR_IO_PENDING. In that case `start_reading` says whether the caller
  // has to make the network thread read, because it is not doing so already.
  int Read(base::span<uint8_t> output, bool& start_reading);

  // Called once, before the request starts: a stream body will follow, of `size`
  // bytes if that is known.
  void OpenBody(std::optional<uint64_t> size);

  // Called on any thread.
  //
  // Copies as much of `input` as there is room for and returns how many bytes
  // that was. Returns 0 if nothing more of the body is wanted, because the request
  // has finished or has dropped its body. Returns net::ERR_IO_PENDING if //net has
  // not taken all of the last write, and then a MITTO_EVENT_BODY_WANTED event will
  // say when it has. Returns net::ERR_INVALID_ARGUMENT if the request has no
  // stream, the body has ended or `input` goes past its size. `wake_network_thread`
  // says whether the caller has to make the network thread go on.
  int WriteBody(base::span<const uint8_t> input, bool& wake_network_thread);

  // Called on any thread.
  //
  // Says that nothing more of the body will come, and returns net::OK. Returns
  // net::ERR_INVALID_ARGUMENT if the request has no stream or the body has ended
  // already. `wake_network_thread` is as for WriteBody().
  int EndBody(bool& wake_network_thread);

  // The rest is called on the network thread.

  // Copies bytes of the stream body into `output` and returns how many. Returns 0
  // once the caller has ended the body and all of it has been taken. Otherwise
  // returns net::ERR_IO_PENDING, until the caller's next call that sets
  // `wake_network_thread`. `event_pushed` says whether this pushed a
  // MITTO_EVENT_BODY_WANTED event.
  int TakeBody(base::span<uint8_t> output, bool& event_pushed);

  // Nothing more of the body will be taken.
  void CloseBody();

  // What to read the body into. Nothing else touches it during a read, because
  // a read only starts once the buffer is empty.
  net::IOBuffer* read_buffer() const { return read_buffer_.get(); }

  void Push(RequestEvent event);

  // Makes the first `size` bytes of the buffer available to Read(), and pushes
  // the event that says so.
  void BodyArrived(size_t size);

  // Pushes the last event, with `net_error`. Bytes that have not been read stay
  // available to Read().
  void Finish(int net_error);

 private:
  friend class base::RefCountedThreadSafe<RequestChannel>;

  ~RequestChannel();

  void PushLocked(RequestEvent event) EXCLUSIVE_LOCKS_REQUIRED(lock_);

  base::Lock lock_;
  base::ConditionVariable event_waiting_;
  base::circular_deque<RequestEvent> events_ GUARDED_BY(lock_);
  const scoped_refptr<net::IOBufferWithSize> read_buffer_;
  size_t unread_offset_ GUARDED_BY(lock_) = 0;
  size_t unread_size_ GUARDED_BY(lock_) = 0;
  bool read_requested_ GUARDED_BY(lock_) = false;
  bool finished_ GUARDED_BY(lock_) = false;

  // A stream body. Empty if the request has none.
  std::vector<uint8_t> body_buffer_ GUARDED_BY(lock_);
  size_t unsent_body_offset_ GUARDED_BY(lock_) = 0;
  size_t unsent_body_size_ GUARDED_BY(lock_) = 0;
  // How much the caller may still write, if the size is known.
  std::optional<uint64_t> body_size_left_ GUARDED_BY(lock_);
  bool body_ended_ GUARDED_BY(lock_) = false;
  bool body_closed_ GUARDED_BY(lock_) = false;
  // The caller has been told to write, and has not done so yet.
  bool body_wanted_ GUARDED_BY(lock_) = false;
  // The network thread waits for the caller's next write or end.
  bool waiting_for_body_ GUARDED_BY(lock_) = false;
};

}  // namespace mitto

#endif  // MITTO_REQUEST_CHANNEL_H_
