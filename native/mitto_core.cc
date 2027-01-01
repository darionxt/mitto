// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2010, 2011 Apple Inc. All rights reserved.
//           (C) 2007 Graham Dennis (graham.dennis@gmail.com)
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

#include <stdint.h>
#include <stdlib.h>

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/barrier_closure.h"
#include "base/byte_size.h"
#include "base/check.h"
#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/containers/unique_ptr_adapters.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/memory/ptr_util.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/message_loop/message_pump_type.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/process/process_handle.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/synchronization/lock.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/task/thread_pool/thread_pool_instance.h"
#include "base/threading/thread.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/types/optional_util.h"
#include "build/build_config.h"
#include "mitto/body_stream.h"
#include "mitto/cache_storage/cache_storage_context.h"
#include "mitto/client_hints.h"
#include "mitto/connect_retrying_socket_factory.h"
#include "mitto/cookie_json.h"
#include "mitto/cors_preflight.h"
#include "mitto/directory_lock.h"
#include "mitto/feature_list.h"
#include "mitto/fetch_rules.h"
#include "mitto/ignore_errors_cert_verifier.h"
#include "mitto/indexed_db/indexed_db_context.h"
#include "mitto/ip_address_space.h"
#include "mitto/local_network_access_checker.h"
#include "mitto/local_network_permissions.h"
#include "mitto/mitto.h"
#include "mitto/network_quality.h"
#include "mitto/network_session_configurator.h"
#include "mitto/page_channel.h"
#include "mitto/page_host.h"
#include "mitto/page_launcher.h"
#include "mitto/page_messages.h"
#include "mitto/preconnect_manager.h"
#include "mitto/range_after_cache.h"
#include "mitto/ready_requests.h"
#include "mitto/request_channel.h"
#include "mitto/request_client.h"
#include "mitto/request_options.h"
#include "mitto/session_settings.h"
#include "mitto/socks5_auth_socket_factory.h"
#include "mitto/sri_message_signatures.h"
#include "mitto/ssl_config_service_mojo.h"
#include "mitto/storage/storage_context.h"
#include "mitto/storage_quota.h"
#include "mitto/stub_resolver_config_reader.h"
#include "mitto/upload_progress_tracker.h"
#include "mitto/windows_fonts.h"
#include "net/base/auth.h"
#include "net/base/completion_once_callback.h"
#include "net/base/elements_upload_data_stream.h"
#include "net/base/io_buffer.h"
#include "net/base/load_flags.h"
#include "net/base/load_states.h"
#include "net/base/net_errors.h"
#include "net/base/network_anonymization_key.h"
#include "net/base/network_change_notifier.h"
#include "net/base/network_handle.h"
#include "net/base/request_priority.h"
#include "net/base/transport_info.h"
#include "net/base/upload_bytes_element_reader.h"
#include "net/cert/caching_cert_verifier.h"
#include "net/cert/cert_net_fetcher.h"
#include "net/cert/cert_verifier.h"
#include "net/cert/cert_verify_proc.h"
#include "net/cert/coalescing_cert_verifier.h"
#include "net/cert/x509_certificate.h"
#include "net/cert_net/cert_net_fetcher_url_request.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_access_result.h"
#include "net/cookies/cookie_options.h"
#include "net/cookies/cookie_store.h"
// //net/dns keeps these three headers to the targets on its friend lists, to
// track who uses them outside the network stack. //mitto uses them as
// //services/network does.
#include "net/dns/host_resolver.h"                      // nogncheck
#include "net/dns/host_resolver_manager.h"              // nogncheck
#include "net/dns/system_dns_config_change_notifier.h"  // nogncheck
#include "net/http/http_cache.h"
#include "net/http/http_connection_info.h"
#include "net/http/http_network_session.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_response_info.h"
#include "net/http/http_status_code.h"
#include "net/http/http_transaction_factory.h"
#include "net/http/http_util.h"
#include "net/log/net_log.h"
#include "net/proxy_resolution/proxy_config_service_fixed.h"
#include "net/proxy_resolution/proxy_config_with_annotation.h"
#include "net/quic/quic_context.h"
#include "net/socket/client_socket_factory.h"
#include "net/ssl/ssl_info.h"
#include "net/ssl/ssl_private_key.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "net/url_request/redirect_info.h"
#include "net/url_request/redirect_util.h"
#include "net/url_request/referrer_policy.h"
#include "net/url_request/url_request.h"
#include "net/url_request/url_request_context.h"
#include "net/url_request/url_request_context_builder.h"
#include "url/gurl.h"
#include "url/origin.h"

#if BUILDFLAG(IS_WIN)
#include "mitto/pin_library.h"
#endif

static_assert(MITTO_PRIORITY_THROTTLED == net::THROTTLED);
static_assert(MITTO_PRIORITY_IDLE == net::IDLE);
static_assert(MITTO_PRIORITY_LOWEST == net::LOWEST);
static_assert(MITTO_PRIORITY_LOW == net::LOW);
static_assert(MITTO_PRIORITY_MEDIUM == net::MEDIUM);
static_assert(MITTO_PRIORITY_HIGHEST == net::HIGHEST);

namespace mitto {
class RequestJob;
}  // namespace mitto

// The handle the C API hands out for a Session. It is created, used and
// destroyed only on the network thread, except for `ready_requests`. Other
// threads just hold the pointer.
struct MittoSession final : public mitto::PageNetwork {
  MittoSession();
  ~MittoSession() override;

  // Ends each running request, with its last event.
  void CancelJobs();

  // mitto::PageNetwork:
  base::WeakPtr<mitto::RunningRequest> StartPageRequest(
      mitto::RequestClient& client,
      GURL url,
      net::HttpRequestHeaders headers,
      mitto::RequestOptions options,
      std::optional<std::vector<char>> body,
      scoped_refptr<mitto::RequestChannel> body_channel) override;
  net::CookieStore& cookie_store() override;
  const scoped_refptr<mitto::KeepaliveInFlight>& keepalive_in_flight()
      override {
    return keepalive_requests;
  }
  const mitto::NetworkQuality* GetNetworkQuality() const override;
  void BroadcastFromPage(const mitto::PageHost& from,
                         const mitto::StorageKey& storage_key,
                         const mitto::PageBroadcast& broadcast) override;
  mitto::CacheStorageContext& cache_storage() override;
  mitto::StorageQuota& storage_quota() override;
  mitto::IndexedDbContext& indexed_db() override;
  mitto::StorageContext& storage_context() override;
  mitto::PreconnectManager& preconnect_manager() override;
  mitto::network::LocalNetworkRefusals LocalNetworkRefusalsOf(
      const url::Origin& origin) override;
  void RefuseLocalNetwork(const url::Origin& origin,
                          const mitto::network::ClientSecurityState& asker,
                          mitto::network::IPAddressSpace space) override;
  mitto::WindowsFonts* windows_fonts() override {
    return windows_fonts_for_pages.get();
  }

  // Says that this Session has its directory for the HTTP cache, if any. It
  // comes first, so that it goes after everything that writes there.
  mitto::DirectoryLock http_cache_directory_lock;
  // The resolver of a Session with a DNS server of its own, which the others
  // must not ask. `context` points to it, so it has to come first.
  std::unique_ptr<net::HostResolverManager> own_host_resolver_manager;
  std::unique_ptr<net::URLRequestContext> context;
  // What its Pages' network hints resolve and connect through, in
  // `context`, so it comes after it.
  std::unique_ptr<mitto::PreconnectManager> preconnect_manager_for_pages;
  // What its Pages' origins were refused of Local Network Access.
  mitto::LocalNetworkPermissions local_network_permissions;
  // The verifier in `context` holds this, and this makes its requests in
  // `context`, until the destructor shuts it down.
  scoped_refptr<net::CertNetFetcherURLRequest> cert_net_fetcher;
  std::unique_ptr<net::HostResolver::ProbeRequest> doh_probes_request;
  base::OneShotTimer doh_probes_timer;
  // What to answer the Session's proxy with when it asks.
  std::optional<net::AuthCredentials> proxy_credentials;
  mitto::ClientHintsStore client_hints_store;
  // What earlier CORS preflights allowed, as a network context keeps it.
  mitto::PreflightCache preflight_cache;
  // The keepalive requests of the Session's Pages in flight, which may
  // outlive their Pages.
  const scoped_refptr<mitto::KeepaliveInFlight> keepalive_requests =
      base::MakeRefCounted<mitto::KeepaliveInFlight>();
  // What rtt and downlink are worked out from, if anything.
  std::optional<mitto::NetworkQuality> network_quality;
  // Stands for what //net reads from a server's ALPS. For tests only.
  std::map<url::Origin, std::string> accept_ch_via_alps;
  mitto::AddressSpaceOverrides address_space_overrides;
  // What its Pages store, with the lock on its directory, if it has one.
  // Before `pages`, which unbind its areas as they go.
  std::unique_ptr<mitto::StorageContext> storage;
  // After `context`, because a request has to go before its context does.
  std::set<std::unique_ptr<mitto::RequestJob>, base::UniquePtrComparator> jobs;
  // What a page's storage holds, which the Session's Pages share: the quota
  // of each storage key first, which the Cache API and IndexedDB report to.
  // Before `pages`, which use it.
  std::unique_ptr<mitto::StorageQuota> quota_manager;
  std::unique_ptr<mitto::CacheStorageContext> cache_storage_context;
  std::unique_ptr<mitto::IndexedDbContext> indexed_db_context;
  // The caller's copies of Windows' font files, if it gave a folder of them.
  std::unique_ptr<mitto::WindowsFonts> windows_fonts_for_pages;
  mitto::ReadyRequests ready_requests;
  // After `ready_requests`, which a Page lists its handle in.
  std::set<std::unique_ptr<mitto::PageHost>, base::UniquePtrComparator> pages;
};

// The handle the C API hands out for a request. Whichever thread holds it talks
// to the request through `channel`, and has the network thread act on `job`,
// which goes away when the request ends.
struct MittoRequest {
  MittoRequest();
  ~MittoRequest();

  scoped_refptr<mitto::RequestChannel> channel;
  base::WeakPtr<mitto::RequestJob> job;
};

MittoRequest::MittoRequest() = default;
MittoRequest::~MittoRequest() = default;

// The handle the C API hands out for a Page. Whichever thread holds it takes
// the Page's events from `events`, and has the network thread act on `host`,
// which goes away when the Page closes or its Session does.
struct MittoPage {
  MittoPage();
  ~MittoPage();

  scoped_refptr<mitto::PageEvents> events;
  base::WeakPtr<mitto::PageHost> host;
  scoped_refptr<mitto::PageProcess> process;
  // Only used on the network thread, while `host` is there.
  raw_ptr<MittoSession> session;
};

MittoPage::MittoPage() = default;
MittoPage::~MittoPage() = default;

namespace mitto {
namespace {

// How long a Session waits to start DoH probes after the process has created
// the network core: the default of kDelayInitialDohProbeTimeoutParam, which
// lives outside //net.
constexpr base::TimeDelta kDelayInitialDohProbeTimeout = base::Seconds(5);

// How long the first Session waits for the system's DNS settings. Reading them
// takes milliseconds, and a machine where it fails never answers.
constexpr base::TimeDelta kSystemDnsConfigTimeout = base::Seconds(1);

// When a request that a worker's end abandoned first looks whether //net has
// sent it yet, which it ends once it has, each look after that waiting twice
// as long up to the longest wait, so that a sent request soon lets its socket
// go to one that waits, and how long it may wait: Chrome's end of a worker's
// loaders reaches its network service after the worker's thread has gone, so
// a request that a socket held back is not sent there.
constexpr base::TimeDelta kFirstSentCheck = base::Milliseconds(1);
constexpr base::TimeDelta kLongestSentCheck = base::Milliseconds(16);
constexpr base::TimeDelta kAbandonedSendGrace = base::Seconds(1);

// What the body's pipe of Chrome's URLLoader holds on a 64-bit desktop, which
// it reads into until its loader goes, and the reads that take it in here.
// Upstream: services/network/public/cpp/loading_params.cc
constexpr int kBodyPipeSize = 2 * 1024 * 1024;
constexpr int kBodyBucketSize = 64 * 1024;

// The subdirectory of a Session's cache directory that //net owns, with the
// name that PopulateHttpCacheDirectories() in //content gives it.
constexpr base::FilePath::CharType kCacheDataDirectoryName[] =
    FILE_PATH_LITERAL("Cache_Data");

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation(
        "mitto_request",
        "A request made by the application that loaded the library.");

constexpr net::NetworkTrafficAnnotationTag kProxyTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation(
        "mitto_proxy",
        "The proxy, if any, that the application named for a Session.");

std::string HeaderLines(const net::HttpResponseHeaders& headers) {
  std::string lines;
  size_t iterator = 0;
  std::string name;
  std::string value;
  while (headers.EnumerateHeaderLines(&iterator, &name, &value)) {
    base::StrAppend(&lines, {name, ": ", value, "\r\n"});
  }
  return lines;
}

}  // namespace

// What a request of the C API's tells the thread that holds its handle:
// through its channel, listing the handle in the Session's ReadyRequests.
class CallerClient final : public RequestClient {
 public:
  CallerClient(scoped_refptr<RequestChannel> channel,
               ReadyRequests& ready,
               uintptr_t handle)
      : channel_(std::move(channel)), ready_(ready), handle_(handle) {}

  CallerClient(const CallerClient&) = delete;
  CallerClient& operator=(const CallerClient&) = delete;

  ~CallerClient() override = default;

  // RequestClient:
  // A caller's request has no CORS check: what it reads is the caller's own.
  int CheckResponse(const RequestEvent& event) override { return net::OK; }
  void OnResponseEvent(RequestEvent event) override {
    channel_->Push(std::move(event));
    ready_->Add(handle_, MITTO_READY_REQUEST);
  }
  net::IOBuffer* read_buffer() override { return channel_->read_buffer(); }
  int read_size() const override { return RequestChannel::kReadBufferSize; }
  void OnBodyRead(size_t size) override {
    channel_->BodyArrived(size);
    ready_->Add(handle_, MITTO_READY_REQUEST);
  }
  void OnBodyWanted() override { ready_->Add(handle_, MITTO_READY_REQUEST); }
  void OnFinished(int net_error) override {
    channel_->Finish(net_error);
    ready_->Add(handle_, MITTO_READY_REQUEST);
  }

 private:
  const scoped_refptr<RequestChannel> channel_;
  const raw_ref<ReadyRequests> ready_;
  // Names the request in the Session's ReadyRequests.
  const uintptr_t handle_;
};

// One request on the network thread. It is made on the thread that starts the
// request, and after that lives only on the network thread, where its Session
// owns it until the request ends. It never waits for whoever asked for it, and
// what it has to say goes to its RequestClient.
class RequestJob final : public net::URLRequest::Delegate,
                         public BodyStream::Delegate,
                         public RunningRequest {
 public:
  // A request of the C API's, whose handle `handle` names in the Session's
  // ReadyRequests. A stream body comes through `channel`.
  static std::unique_ptr<RequestJob> ForCaller(
      MittoSession& session,
      uintptr_t handle,
      scoped_refptr<RequestChannel> channel,
      GURL url,
      net::HttpRequestHeaders headers,
      RequestOptions options,
      std::optional<std::vector<char>> body) {
    auto client =
        std::make_unique<CallerClient>(channel, session.ready_requests, handle);
    RequestClient* const client_pointer = client.get();
    return base::WrapUnique(
        new RequestJob(session, client_pointer, std::move(client),
                       std::move(channel), std::move(url), std::move(headers),
                       std::move(options), std::move(body)));
  }

  // A request of a Page's, which tells `client` how it goes until it finishes
  // or the client abandons it.
  static std::unique_ptr<RequestJob> ForPage(
      MittoSession& session,
      RequestClient& client,
      GURL url,
      net::HttpRequestHeaders headers,
      RequestOptions options,
      std::optional<std::vector<char>> body,
      scoped_refptr<RequestChannel> body_channel) {
    // A fetch() whose body is a stream: network::URLLoader's
    // has_fetch_streaming_upload_body_, for a body of no known size.
    const bool fetch_streaming_upload =
        options.stream_body && !options.stream_body_size;
    auto job = base::WrapUnique(new RequestJob(
        session, &client, nullptr, std::move(body_channel), std::move(url),
        std::move(headers), std::move(options), std::move(body)));
    job->fetch_streaming_upload_ = fetch_streaming_upload;
    return job;
  }

  RequestJob(const RequestJob&) = delete;
  RequestJob& operator=(const RequestJob&) = delete;

  ~RequestJob() override = default;

  // May be called on any thread until the first time the pointer is used.
  base::WeakPtr<RequestJob> GetWeakPtr() {
    return weak_ptr_factory_.GetWeakPtr();
  }

  void Start() {
    request_ = CreateRequest(url_, options_.method, request_headers_);
    if (fetch_rules_) {
      fetch_rules_->ConfigureRequest(*request_);
      // A URL that is not valid fails as such, from //net.
      if (url_.is_valid() && fetch_rules_->IsDisallowedByMode()) {
        // CorsURLLoader fails it before anything goes out, and its client
        // hears of that from a later task.
        base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE,
            base::BindOnce(&RequestJob::Finish, weak_ptr_factory_.GetWeakPtr(),
                           net::ERR_FAILED));
        return;
      }
    } else {
      SetUpTopLevelNavigation(*request_);
    }
    SetCallersReferrer();
    if (body_) {
      SetBody();
    }
    if (options_.stream_body) {
      auto body_stream = std::make_unique<BodyStream>(
          stream_channel_, options_.stream_body_size, *this);
      body_stream_ = body_stream->GetWeakPtr();
      request_->set_upload(std::move(body_stream));
    }
    if (options_.total_timeout) {
      total_timer_.Start(
          FROM_HERE, *options_.total_timeout,
          base::BindOnce(&RequestJob::Finish, base::Unretained(this),
                         net::ERR_TIMED_OUT));
    }
    StartConnectTimer();
    first_request_start_ = base::TimeTicks::Now();
    if (fetch_rules_ &&
        fetch_rules_->NeedsPreflight(request_->method(),
                                     request_->extra_request_headers()) &&
        StartPreflight(PreflightFor(request_->url(), request_->method(),
                                    request_->extra_request_headers(),
                                    request_->referrer(),
                                    request_->referrer_policy()))) {
      return;
    }
    StartRequest();
  }

  // RunningRequest:
  //
  // Reads the next part of the body, as the client has asked. The result goes
  // to OnReadCompleted(), and no more is read until the client asks again.
  void ReadBody() override {
    if (!response_started_) {
      read_wanted_ = true;
      return;
    }
    // A read that a client asked for before it let the request go may still
    // be under way, and the next waits for it.
    if (read_in_progress_) {
      return;
    }
    const int result =
        request_->Read(client_->read_buffer(), client_->read_size());
    if (result == net::ERR_IO_PENDING) {
      read_in_progress_ = true;
      StartReadTimer();
      return;
    }
    OnReadCompleted(request_.get(), result);
  }

  // Goes on with a read of the stream body that waits for the caller, who has
  // now answered. This may delete the job, so nothing may touch it afterwards.
  void SendBody() override {
    // A 303 drops the body, and with it the stream.
    if (body_stream_) {
      body_stream_->OnCallerAnswered();
    }
  }

  void Abandon() override {
    client_ = nullptr;
    Finish(net::ERR_ABORTED);
  }

  std::optional<RestOfBody> AbandonAfterReading(size_t room) override {
    client_ = nullptr;
    std::optional<RestOfBody> rest;
    // What has come is read into a pipe of Chrome's size. A read under way
    // waits already, and a full pipe leaves //net to drain or close what is
    // left, as it does for Chrome's.
    if (request_ && response_started_ && !read_in_progress_) {
      const auto bucket =
          base::MakeRefCounted<net::IOBufferWithSize>(kBodyBucketSize);
      std::string bytes;
      bool fits = true;
      for (int read = 0; read < kBodyPipeSize;) {
        const int result = request_->Read(bucket.get(), bucket->size());
        if (result <= 0) {
          // Only 0 is the body's end. One whose next part, or whose end, has
          // yet to come gives ERR_IO_PENDING, and is cut off here.
          if (result == 0 && fits) {
            rest.emplace(std::move(bytes), Totals());
          }
          break;
        }
        read += result;
        const auto size = static_cast<size_t>(result);
        fits = fits && size <= room - bytes.size();
        if (fits) {
          bytes.append(base::as_string_view(bucket->first(size)));
        }
      }
    }
    Finish(net::ERR_ABORTED);
    return rest;
  }

  void AbortAndCloseConnection() override {
    client_ = nullptr;
    if (request_) {
      request_->AbortAndCloseConnection();
    }
    Finish(net::ERR_ABORTED);
  }

  void AbandonOnceSent(base::ScopedClosureRunner on_end) override {
    client_ = nullptr;
    on_abandoned_end_ = std::move(on_end);
    if (body_stream_ || preflight_ || IsSent()) {
      Finish(net::ERR_ABORTED);
      return;
    }
    abandon_once_sent_ = true;
    send_deadline_ = base::TimeTicks::Now() + kAbandonedSendGrace;
    // //net tells of no write, so the request's load state says when.
    CheckSentAfter(kFirstSentCheck);
  }

  void Detach(base::RepeatingCallback<int(const RequestEvent&)> check_response,
              int held_redirect_error) override {
    owned_detached_client_ =
        std::make_unique<DetachedClient>(*this, std::move(check_response));
    client_ = owned_detached_client_.get();
    // A redirect that its client held goes on with no client to check it, and
    // the response of the hop that it leads to is read once it starts, unless
    // the checks that it was held to refuse it.
    if (held_redirect_) {
      if (held_redirect_error != net::OK) {
        RefuseRedirect(held_redirect_error);
        return;
      }
      read_wanted_ = true;
      FollowRedirect();
      return;
    }
    ReadBody();
  }

  void Cancel() { Finish(net::ERR_ABORTED); }

  void FailBody() override { Finish(net::ERR_FAILED); }

  // RunningRequest:
  void UploadProgressTaken() override {
    if (upload_progress_tracker_) {
      upload_progress_tracker_->OnAckReceived();
    }
  }

  void SetPriority(net::RequestPriority priority) override {
    options_.priority = priority;
    if (request_) {
      request_->SetPriority(priority);
    }
  }

  // BodyStream::Delegate:
  void OnBodyWanted() override { client_->OnBodyWanted(); }

  // A wait for the caller is not a wait for the server. //net reads no response
  // until it has the whole body, so nothing else needs this timer in that time.
  void OnWaitForCallerStarted() override { read_timer_.Stop(); }
  void OnWaitForCallerEnded() override { StartReadTimer(); }

  // net::URLRequest::Delegate:
  int OnConnected(net::URLRequest* request,
                  const net::TransportInfo& info,
                  net::CompletionOnceCallback callback) override {
    // URLLoader::OnConnected() checks this first, before anything of the
    // request goes out. //net ends the request with the error, or asks the
    // network in a cached response's place.
    if (const int error = local_network_access_checker_.OnConnected(
            request->url(), request->initiator(), info);
        error != net::OK) {
      return error;
    }
    over_quic_ = info.negotiated_protocol == net::NextProto::kProtoQUIC;
    connect_timer_.Stop();
    StartReadTimer();
    // A stream cannot go twice, so a request with one goes on as it is.
    if (!fetch_rules_ || options_.stream_body) {
      return net::OK;
    }

    // Nothing has gone out on this request yet, so going on from a later task
    // shows nothing on the wire:
    // NavigationURLLoaderImpl::OnAcceptCHFrameReceived() answers from another
    // process too.
    std::optional<FetchRules::Restart> restart =
        fetch_rules_->OnConnected(*request, AcceptCHFrame(info));
    if (fetch_rules_->request_restarts_exceeded()) {
      read_timer_.Stop();
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&RequestJob::Finish, weak_ptr_factory_.GetWeakPtr(),
                         net::ERR_TOO_MANY_ACCEPT_CH_RESTARTS));
      return net::ERR_IO_PENDING;
    }
    if (restart) {
      read_timer_.Stop();
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&RequestJob::RestartRequest,
                         weak_ptr_factory_.GetWeakPtr(), *std::move(restart)));
      return net::ERR_IO_PENDING;
    }
    return net::OK;
  }

  void OnReceivedRedirect(net::URLRequest* request,
                          const net::RedirectInfo& redirect_info,
                          bool* defer_redirect) override {
    // An abandoned request follows no redirect.
    if (abandon_once_sent_) {
      Finish(net::ERR_ABORTED);
      return;
    }
    // //net is still in the read that brought these headers. Over HTTP/2 it has
    // yet to see the END_STREAM of their frame, so going on from here would
    // cancel a stream that is about to end. Chrome's answer to a redirect comes
    // from a later task, so it never does.
    *defer_redirect = true;
    connect_timer_.Stop();
    read_timer_.Stop();
    // The next hop may reach the proxy another way, and be asked again.
    proxy_auth_answered_ = false;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&RequestJob::ContinueAfterRedirect,
                       weak_ptr_factory_.GetWeakPtr(), redirect_info));
  }

  void OnAuthRequired(net::URLRequest* request,
                      const net::AuthChallengeInfo& auth_info) override {
    // Chrome's network service fails a page's stream at any challenge, a
    // proxy's too, since the stream cannot go again.
    // Upstream: services/network/url_loader.cc
    if (fetch_streaming_upload_) {
      request->CancelWithError(net::ERR_FAILED);
      return;
    }
    // A server's challenge goes to the caller, as a response.
    if (!auth_info.is_proxy) {
      request->CancelAuth();
      return;
    }
    // Chrome would ask a person here. Asked again after an answer, the proxy
    // has refused it, and //net would ask for as long as this answers.
    if (!session_->proxy_credentials || proxy_auth_answered_) {
      request->CancelWithError(net::ERR_PROXY_AUTH_REQUESTED);
      return;
    }
    proxy_auth_answered_ = true;
    request->SetAuth(*session_->proxy_credentials);
  }

  void OnSSLCertificateError(net::URLRequest* request,
                             int net_error,
                             const net::SSLInfo& ssl_info,
                             bool fatal) override {
    // The default cancels with ERR_ABORTED, which would hide the reason.
    request->CancelWithError(net_error);
  }

  void OnCertificateRequested(
      net::URLRequest* request,
      net::SSLCertRequestInfo* cert_request_info) override {
    // A Persona holds no client certificate, so the request goes on without
    // one, as Chrome's does when its store has none to choose from. The
    // default would end it with ERR_SSL_CLIENT_AUTH_CERT_NEEDED.
    request->ContinueWithCertificate(nullptr, nullptr);
  }

  void OnResponseStarted(net::URLRequest* request, int net_error) override {
    if (net_error != net::OK) {
      Finish(net_error);
      return;
    }
    if (abandon_once_sent_) {
      Finish(net::ERR_ABORTED);
      return;
    }
    CompleteUpload();
    // A response from a cache comes with no connection.
    connect_timer_.Stop();
    read_timer_.Stop();
    // NetworkServiceNetworkDelegate::OnHeadersReceived() comes first.
    if (fetch_rules_) {
      fetch_rules_->OnHeadersReceived(*request_);
    }
    // URLLoader::OnResponseStarted(): every final response is held to its
    // message signatures, and to the keys that a page's integrity metadata
    // expects, before the CORS check and anything the browser decides, and
    // one that they block closes its connection.
    if (IsBlockedBySriMessageSignature(
            request_->url(), request_->method(),
            request_->extra_request_headers(), request_->response_headers(),
            fetch_rules_ ? fetch_rules_->params().expected_public_keys
                         : std::vector<std::vector<uint8_t>>())) {
      request_->AbortAndCloseConnection();
      Finish(net::ERR_BLOCKED_BY_RESPONSE);
      return;
    }
    if (fetch_rules_) {
      if (std::optional<FetchRules::Restart> restart =
              fetch_rules_->OnResponseHeaders(*request_);
          restart && !options_.stream_body) {
        // As with a redirect, Chrome answers this from a later task.
        base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE, base::BindOnce(&RequestJob::RestartRequest,
                                      weak_ptr_factory_.GetWeakPtr(),
                                      *std::move(restart)));
        return;
      }
    }
    if (const int error =
            client_->CheckResponse(ResponseEvent(MITTO_EVENT_RESPONSE_STARTED));
        error != net::OK) {
      // URLLoader::BlockResponseForOrb() closes the connection of a response
      // that Opaque Response Blocking blocks, rather than letting //net drain
      // it for the next request.
      if (error == net::ERR_BLOCKED_BY_ORB) {
        request_->AbortAndCloseConnection();
      }
      Finish(error);
      return;
    }
    PushResponseEvent(MITTO_EVENT_RESPONSE_STARTED);

    response_started_ = true;
    if (read_wanted_) {
      ReadBody();
    }
  }

  void OnReadCompleted(net::URLRequest* request, int bytes_read) override {
    read_in_progress_ = false;
    read_timer_.Stop();
    if (bytes_read <= 0) {
      Finish(bytes_read);
      return;
    }
    client_->OnBodyRead(static_cast<size_t>(bytes_read));
  }

 private:
  RequestJob(MittoSession& session,
             RequestClient* client,
             std::unique_ptr<RequestClient> owned_client,
             scoped_refptr<RequestChannel> stream_channel,
             GURL url,
             net::HttpRequestHeaders headers,
             RequestOptions options,
             std::optional<std::vector<char>> body)
      : session_(session),
        owned_client_(std::move(owned_client)),
        client_(client),
        stream_channel_(std::move(stream_channel)),
        url_(std::move(url)),
        request_headers_(std::move(headers)),
        options_(std::move(options)),
        body_(std::move(body)),
        local_network_access_checker_(options_.client_security_state,
                                      session_->address_space_overrides) {
    if (options_.fetch) {
      fetch_rules_.emplace(*std::move(options_.fetch), url_,
                           session_->client_hints_store,
                           base::OptionalToPtr(session_->network_quality));
    }
  }

  // Returns a request that has what every request of this job has, and is not
  // set up any further.
  std::unique_ptr<net::URLRequest> CreateRequest(
      const GURL& url,
      const std::string& method,
      const net::HttpRequestHeaders& headers) {
    std::unique_ptr<net::URLRequest> request = session_->context->CreateRequest(
        url, options_.priority, this, kTrafficAnnotation,
        net::handles::kInvalidNetworkHandle);
    request->set_method(method);
    request->SetExtraRequestHeaders(headers);
    request->SetPriorityIncremental(options_.priority_incremental);
    // A reload validates what the cache holds, as NavigationRequest's
    // LoadFlagsForNavigation() has it, so //net sends Cache-Control:
    // max-age=0 once it goes to the network, and a fetch()'s cache mode has
    // the flags that Blink gives it.
    request->SetLoadFlags(request->load_flags() | options_.cache_load_flags);
    // A history traversal takes what the cache holds, stale or not, as
    // UpdateLoadFlagsWithCacheFlags() has it for HISTORY_DIFFERENT_DOCUMENT.
    if (options_.skip_cache_validation) {
      request->SetLoadFlags(request->load_flags() |
                            net::LOAD_SKIP_CACHE_VALIDATION);
    }
    if (options_.ignore_limits) {
      request->SetLoadFlags(request->load_flags() | net::LOAD_IGNORE_LIMITS);
    }
    // URLLoader's constructor.
    // Upstream: services/network/url_loader.cc
    request->set_upgrade_if_insecure(options_.upgrade_if_insecure);
    return request;
  }

  void SetCallersReferrer() {
    if (!options_.referrer.is_empty()) {
      // The caller's, so no rule changes it, on any hop.
      request_->set_referrer_policy(net::ReferrerPolicy::NEVER_CLEAR);
      request_->SetReferrer(options_.referrer.spec());
    }
  }

  // What Chrome's network service makes of a body held in memory. //net adds
  // the Content-Length from it, and rewinds it for a redirect or a retry. The
  // job outlives the request, and a restart needs the body again.
  void SetBody() {
    std::vector<std::unique_ptr<net::UploadElementReader>> readers;
    readers.push_back(std::make_unique<net::UploadBytesElementReader>(
        base::as_byte_span(*body_)));
    request_->set_upload(std::make_unique<net::ElementsUploadDataStream>(
        std::move(readers), options_.upload_identifier));
  }

  std::string_view AcceptCHFrame(const net::TransportInfo& info) const {
    const auto found =
        session_->accept_ch_via_alps.find(url::Origin::Create(request_->url()));
    return found == session_->accept_ch_via_alps.end()
               ? std::string_view(info.accept_ch_frame)
               : std::string_view(found->second);
  }

  // Puts a new request in the place of the one that has to start over, as
  // ThrottlingURLLoader and NavigationURLLoaderImpl do. It only ever is a
  // navigation's, whose rules have said what it goes on with.
  void RestartRequest(FetchRules::Restart restart) {
    const bool for_critical_ch = restart.for_critical_ch;
    upload_progress_tracker_.reset();
    local_network_access_checker_.Reset();
    std::unique_ptr<net::URLRequest> old_request = std::move(request_);
    const bool has_body = old_request->has_upload();
    request_ =
        CreateRequest(restart.url, old_request->method(), restart.headers);
    fetch_rules_->ConfigureRestartedRequest(*request_, *old_request,
                                            restart.keeps_url_chain);
    old_request.reset();
    SetCallersReferrer();
    if (has_body) {
      SetBody();
    }
    proxy_auth_answered_ = false;
    StartConnectTimer();
    // ThrottlingURLLoader::DidRestartForCriticalClientHint(), for the
    // navigation's timing, where the restart is a redirect of its own.
    if (for_critical_ch) {
      critical_ch_restart_ = base::TimeTicks::Now();
      restarted_for_critical_ch_ = true;
    }
    StartRequest();
  }

  // What a preflight for this request asks about, where it is about to go.
  PreflightRequest PreflightFor(const GURL& url,
                                const std::string& method,
                                const net::HttpRequestHeaders& headers,
                                const std::string& referrer,
                                net::ReferrerPolicy referrer_policy) const {
    PreflightRequest preflight;
    preflight.url = url;
    preflight.method = method;
    preflight.headers = fetch_rules_->HeadersForCors(headers);
    preflight.referrer = referrer;
    preflight.referrer_policy = referrer_policy;
    preflight.initiator = *request_->initiator();
    preflight.isolation_info = request_->isolation_info();
    preflight.priority = request_->priority();
    preflight.priority_incremental = request_->priority_incremental();
    preflight.load_flags = request_->load_flags();
    preflight.destination = fetch_rules_->params().destination;
    preflight.credentials_mode = fetch_rules_->params().credentials_mode;
    preflight.tainted = fetch_rules_->tainted();
    preflight.client_security_state = options_.client_security_state;
    return preflight;
  }

  // CorsURLLoader::StartPreflightCheck(), unless the Session's cache lets the
  // request go without one. Returns whether the request waits for it.
  bool StartPreflight(const PreflightRequest& preflight) {
    if (CanSkipPreflight(session_->preflight_cache, preflight)) {
      return false;
    }
    preflight_ = std::make_unique<PreflightLoader>(
        *session_->context, kTrafficAnnotation, preflight,
        session_->preflight_cache, session_->proxy_credentials,
        session_->address_space_overrides,
        base::BindRepeating(&RequestJob::OnPreflightConnected,
                            weak_ptr_factory_.GetWeakPtr()),
        base::BindOnce(&RequestJob::OnPreflightComplete,
                       weak_ptr_factory_.GetWeakPtr()));
    // The timers cover the preflight as a hop of the request: its connection,
    // and then the wait for its answer.
    StartConnectTimer();
    preflight_->Start();
    return true;
  }

  void OnPreflightConnected() {
    connect_timer_.Stop();
    StartReadTimer();
  }

  // The preflight's answer comes in the middle of //net's work on it, so the
  // request goes on, or ends, from a later task.
  void OnPreflightComplete(int net_error) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&RequestJob::ContinueAfterPreflight,
                                  weak_ptr_factory_.GetWeakPtr(), net_error));
  }

  // CorsURLLoader::OnPreflightRequestComplete(). This may delete the job, so
  // nothing may touch it afterwards.
  void ContinueAfterPreflight(int net_error) {
    read_timer_.Stop();
    if (net_error != net::OK) {
      Finish(net_error);
      return;
    }
    preflight_.reset();
    StartConnectTimer();
    if (deferred_redirect_) {
      DeferredRedirect redirect = *std::move(deferred_redirect_);
      deferred_redirect_.reset();
      request_->FollowDeferredRedirect(redirect.removed_headers,
                                       redirect.modified_headers);
      return;
    }
    StartRequest();
  }

  // Starts the request, whose client hears of its upload if it asked to.
  void StartRequest() {
    if (options_.report_upload_progress) {
      upload_progress_tracker_ = std::make_unique<UploadProgressTracker>(
          *request_, base::BindRepeating(&RequestJob::OnUploadProgress,
                                         base::Unretained(this)));
    }
    request_->Start();
  }

  void OnUploadProgress(const net::UploadProgress& progress) {
    if (client_) {
      client_->OnUploadProgress(progress.position(), progress.size());
    }
  }

  // The response has started, or the request ends.
  void CompleteUpload() {
    if (upload_progress_tracker_) {
      upload_progress_tracker_->OnUploadCompleted();
      upload_progress_tracker_.reset();
    }
  }

  // Pushes an event of `type` that describes the response so far.
  void PushResponseEvent(int32_t type) {
    client_->OnResponseEvent(ResponseEvent(type));
  }

  // An event of `type` that describes the response so far.
  RequestEvent ResponseEvent(int32_t type) const {
    RequestEvent event;
    event.type = type;
    event.status = request_->GetResponseCode();
    event.from_cache = request_->was_cached();
    const net::HttpResponseInfo& response_info = request_->response_info();
    event.protocol =
        net::HttpConnectionInfoToString(response_info.connection_info);
    event.alpn_negotiated_protocol = response_info.alpn_negotiated_protocol;
    event.was_alpn_negotiated = response_info.was_alpn_negotiated;
    event.was_fetched_via_spdy = response_info.was_fetched_via_spdy;
    event.url = request_->url().spec();
    event.headers = HeaderLines(*request_->response_headers());
    event.status_text = request_->response_headers()->GetStatusText();
    event.redirected = request_->url_chain().size() > 1;
    // As network::URLLoader fills a response's head for Blink's timing.
    // Upstream: services/network/url_loader.cc
    request_->GetLoadTimingInfo(&event.load_timing);
    event.received_bytes =
        static_cast<int64_t>(request_->GetTotalReceivedBytes().InBytes());
    event.validated = response_info.cache_entry_status ==
                      net::HttpResponseInfo::CacheEntryStatus::ENTRY_VALIDATED;
    event.async_revalidation_requested =
        response_info.async_revalidation_requested;
    event.response_time = response_info.response_time;
    event.method = options_.method;
    event.first_request_start = first_request_start_;
    event.critical_ch_restart = critical_ch_restart_;
    event.restarted_for_critical_ch = restarted_for_critical_ch_;
    event.referrer = request_->referrer();
    event.included_credentials = request_->allow_credentials();
    event.address_space =
        ResponseAddressSpace(response_info, session_->address_space_overrides);
    return event;
  }

  // Goes on from a redirect that OnReceivedRedirect() deferred. This may delete
  // the job, so nothing may touch it afterwards.
  void ContinueAfterRedirect(const net::RedirectInfo& redirect_info) {
    if (fetch_rules_) {
      fetch_rules_->OnHeadersReceived(*request_);
      if (std::optional<FetchRules::Restart> restart =
              fetch_rules_->OnResponseHeaders(*request_);
          restart && !options_.stream_body) {
        RestartRequest(*std::move(restart));
        return;
      }
    }
    if (!options_.follow_redirects) {
      // The redirect is the response, which a Page's checks see as any other,
      // as CorsURLLoader checks a redirect that Blink does not follow.
      if (const int error = client_->CheckResponse(
              ResponseEvent(MITTO_EVENT_RESPONSE_STARTED));
          error != net::OK) {
        Finish(error);
        return;
      }
      PushResponseEvent(MITTO_EVENT_RESPONSE_STARTED);
      // //net does not read the body of a redirect, so this is all there is.
      Finish(net::OK);
      return;
    }
    // Step 11 of https://fetch.spec.whatwg.org/#http-redirect-fetch, which
    // Chrome does in CorsURLLoader. A stream cannot start again, and a 303 is
    // the one redirect that needs no body. Once a 303 has dropped it, later
    // hops have none to send again.
    if (body_stream_ && request_->GetResponseCode() != net::HTTP_SEE_OTHER) {
      Finish(net::ERR_UPLOAD_STREAM_REWIND_NOT_SUPPORTED);
      return;
    }
    RequestEvent redirect = ResponseEvent(MITTO_EVENT_REDIRECT_FOLLOWED);
    redirect.new_url = redirect_info.new_url.spec();
    redirect.new_method = redirect_info.new_method;
    redirect.insecure_scheme_was_upgraded =
        redirect_info.insecure_scheme_was_upgraded;
    if (const int error = client_->CheckResponse(redirect); error != net::OK) {
      Finish(error);
      return;
    }
    // With where it goes, which a Page's timing compares with where it was.
    client_->OnResponseEvent(std::move(redirect));
    // ThrottlingURLLoader carries the restart's time on the redirect that it
    // makes, and not on the ones after it.
    critical_ch_restart_ = base::TimeTicks();
    // A Page checks a redirect of its own request before the request follows
    // it, as Chrome's network service waits for the renderer's
    // FollowRedirect(). Any other client lets it go on at once.
    if (client_->HoldsRedirect(redirect_info.new_url,
                               redirect_info.insecure_scheme_was_upgraded)) {
      held_redirect_.emplace(redirect_info);
      return;
    }
    GoOnFromRedirect(redirect_info);
  }

  // RunningRequest:
  void FollowRedirect() override {
    if (!held_redirect_) {
      return;
    }
    const net::RedirectInfo redirect_info = *std::move(held_redirect_);
    held_redirect_.reset();
    GoOnFromRedirect(redirect_info);
  }

  void RefuseRedirect(int net_error) override {
    if (!held_redirect_) {
      return;
    }
    held_redirect_.reset();
    Finish(net_error);
  }

  // Goes on from a redirect that its client has let go, as the network
  // service does once the renderer follows it. This may delete the job, so
  // nothing may touch it afterwards.
  void GoOnFromRedirect(const net::RedirectInfo& redirect_info) {
    local_network_access_checker_.Reset();
    // Step 13 of https://fetch.spec.whatwg.org/#http-redirect-fetch, which
    // Chrome does in ResourceLoader::WillFollowRedirect() in Blink. The header
    // stays gone if a later hop comes back to this origin. Fetch does not name
    // Cookie, because a page cannot send one, but a caller's has no domain to
    // keep it where it belongs. //net adds the store's cookies on each hop, so
    // this does not touch them.
    // Upstream: third_party/blink/renderer/platform/loader/fetch/resource_loader.cc
    std::vector<std::string> removed_headers;
    if (!url::IsSameOriginWith(request_->url(), redirect_info.new_url)) {
      removed_headers.emplace_back(net::HttpRequestHeaders::kAuthorization);
      removed_headers.emplace_back(net::HttpRequestHeaders::kCookie);
    }
    net::HttpRequestHeaders modified_headers;
    if (fetch_rules_) {
      fetch_rules_->WillFollowRedirect(*request_, redirect_info,
                                       removed_headers, modified_headers);
      if (fetch_rules_->IsDisallowedByMode()) {
        Finish(net::ERR_FAILED);
        return;
      }
      // CorsURLLoader holds the redirect while a preflight asks the next URL,
      // with the lines that //net will send there, and follows it once that
      // allows the request.
      net::HttpRequestHeaders next_headers = request_->extra_request_headers();
      bool should_clear_upload = false;
      net::RedirectUtil::UpdateHttpRequest(
          request_->url(), request_->method(), redirect_info, removed_headers,
          modified_headers, &next_headers, &should_clear_upload);
      if (fetch_rules_->NeedsPreflight(redirect_info.new_method,
                                       next_headers) &&
          StartPreflight(PreflightFor(
              redirect_info.new_url, redirect_info.new_method, next_headers,
              redirect_info.new_referrer, redirect_info.new_referrer_policy))) {
        deferred_redirect_.emplace(std::move(removed_headers),
                                   std::move(modified_headers));
        return;
      }
    }
    // The next hop has its own connection to get.
    StartConnectTimer();
    request_->FollowDeferredRedirect(removed_headers, modified_headers);
  }

  void StartConnectTimer() {
    if (options_.connect_timeout) {
      connect_timer_.Start(
          FROM_HERE, *options_.connect_timeout,
          base::BindOnce(&RequestJob::Finish, base::Unretained(this),
                         net::ERR_CONNECTION_TIMED_OUT));
    }
  }

  void StartReadTimer() {
    if (options_.read_timeout) {
      received_bytes_at_read_timer_start_ = request_->GetTotalReceivedBytes();
      sent_bytes_at_read_timer_start_ = request_->GetTotalSentBytes();
      read_timer_.Start(FROM_HERE, *options_.read_timeout,
                        base::BindOnce(&RequestJob::OnReadTimerFired,
                                       base::Unretained(this)));
    }
  }

  void OnReadTimerFired() {
    // A content decoder can take bytes and give nothing back yet, and then
    // //net does not complete the read, although the server is still sending. A
    // server that is still taking the body has no reason to answer yet either.
    if (request_->GetTotalReceivedBytes() !=
            received_bytes_at_read_timer_start_ ||
        request_->GetTotalSentBytes() != sent_bytes_at_read_timer_start_) {
      StartReadTimer();
      return;
    }
    Finish(net::ERR_TIMED_OUT);
  }

  // Whether //net has put the request on the wire: it waits for the response,
  // or has its headers. A QUIC stream takes headers that flow control holds
  // back, all or in part, as written, so only its response says so.
  bool IsSent() const {
    if (!request_ || request_->response_headers()) {
      return true;
    }
    if (over_quic_) {
      return false;
    }
    const net::LoadState state = request_->GetLoadState().state;
    return (state == net::LOAD_STATE_WAITING_FOR_RESPONSE ||
            state == net::LOAD_STATE_READING_RESPONSE) &&
           request_->GetTotalSentBytes().InBytes() > 0;
  }

  void CheckSentAfter(base::TimeDelta delay) {
    sent_timer_.Start(FROM_HERE, delay,
                      base::BindOnce(&RequestJob::FinishOnceSent,
                                     base::Unretained(this), delay));
  }

  // Ends the abandoned request once //net has sent it, or once it has waited
  // as long as it may, else looks again after twice `delay`.
  void FinishOnceSent(base::TimeDelta delay) {
    const base::TimeTicks now = base::TimeTicks::Now();
    if (IsSent() || now >= send_deadline_) {
      Finish(net::ERR_ABORTED);
      return;
    }
    CheckSentAfter(
        std::min({2 * delay, kLongestSentCheck, send_deadline_ - now}));
  }

  // What URLLoader's completion status carries, as of now.
  RequestTotals Totals() const {
    RequestTotals totals;
    totals.completion_time = base::TimeTicks::Now();
    if (request_) {
      totals.raw_body_bytes =
          static_cast<int64_t>(request_->GetRawBodyBytes().InBytes());
      totals.received_bytes =
          static_cast<int64_t>(request_->GetTotalReceivedBytes().InBytes());
    }
    return totals;
  }

  // `result` is net::OK when the body ended, otherwise a net error. This
  // deletes the job, so nothing may touch it afterwards.
  void Finish(int result) {
    // Before the request goes.
    const RequestTotals totals = Totals();
    const std::optional<network::CorsErrorStatus> cors_error_status =
        preflight_ ? preflight_->cors_error_status()
                   : local_network_access_checker_.cors_error_status();
    CompleteUpload();
    // Deleting the request from its delegate's callback is allowed.
    preflight_.reset();
    request_.reset();
    // A client that abandoned the request has gone.
    if (client_) {
      if (cors_error_status) {
        client_->OnCorsError(*cors_error_status);
      }
      client_->OnTotals(totals);
      client_->OnFinished(result);
    }
    session_->jobs.erase(session_->jobs.find(this));
  }

  // What a request that has outlived its client tells instead: nothing, as
  // it reads what is left of the response and drops it.
  class DetachedClient final : public RequestClient {
   public:
    DetachedClient(
        RequestJob& job,
        base::RepeatingCallback<int(const RequestEvent&)> check_response)
        : job_(job),
          check_response_(std::move(check_response)),
          buffer_(base::MakeRefCounted<net::IOBufferWithSize>(kReadSize)) {}

    void OnResponseEvent(RequestEvent event) override {}
    int CheckResponse(const RequestEvent& event) override {
      return check_response_.Run(event);
    }
    net::IOBuffer* read_buffer() override { return buffer_.get(); }
    int read_size() const override { return kReadSize; }
    void OnBodyRead(size_t size) override {
      // From a later task, so that reads that complete at once do not nest.
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&RequestJob::ReadBody,
                                    job_->weak_ptr_factory_.GetWeakPtr()));
    }
    void OnFinished(int net_error) override {}

   private:
    static constexpr int kReadSize = 64 * 1024;
    const raw_ref<RequestJob> job_;
    const base::RepeatingCallback<int(const RequestEvent&)> check_response_;
    const scoped_refptr<net::IOBufferWithSize> buffer_;
  };

  const raw_ref<MittoSession> session_;
  // The client of a request of the C API's, which goes with the job.
  const std::unique_ptr<RequestClient> owned_client_;
  // The client of a request that has outlived its own.
  std::unique_ptr<RequestClient> owned_detached_client_;
  raw_ptr<RequestClient> client_;
  // Where a stream body comes from, if the request has one.
  const scoped_refptr<RequestChannel> stream_channel_;
  const GURL url_;
  const net::HttpRequestHeaders request_headers_;
  RequestOptions options_;
  // What a request made for a page does at its start and on each hop.
  std::optional<FetchRules> fetch_rules_;
  // The CORS preflight that the request waits for, if any.
  std::unique_ptr<PreflightLoader> preflight_;
  // A redirect held for that preflight, with what to change in the request's
  // lines when it is followed.
  struct DeferredRedirect {
    std::vector<std::string> removed_headers;
    net::HttpRequestHeaders modified_headers;
  };
  std::optional<DeferredRedirect> deferred_redirect_;
  // A redirect that the client holds until it lets the request follow it
  // (RequestClient::HoldsRedirect()).
  std::optional<net::RedirectInfo> held_redirect_;
  // What to send as the body, which `request_` reads from.
  std::optional<std::vector<char>> body_;
  LocalNetworkAccessChecker local_network_access_checker_;
  // The stream body, which `request_` owns and drops on a 303.
  base::WeakPtr<BodyStream> body_stream_;
  std::unique_ptr<net::URLRequest> request_;
  // Of `request_`, which outlives it.
  std::unique_ptr<UploadProgressTracker> upload_progress_tracker_;
  // When the first request started, and when a navigation last restarted for
  // Critical-CH, if no redirect has come since, for the navigation's timing.
  base::TimeTicks first_request_start_;
  base::TimeTicks critical_ch_restart_;
  bool restarted_for_critical_ch_ = false;
  bool response_started_ = false;
  bool read_wanted_ = false;
  bool read_in_progress_ = false;
  bool proxy_auth_answered_ = false;
  // A Page's fetch() whose body is a stream of no known size.
  bool fetch_streaming_upload_ = false;
  base::OneShotTimer connect_timer_;
  base::OneShotTimer read_timer_;
  base::OneShotTimer total_timer_;
  // An abandoned request that waits for //net to send it, until when, what
  // checks, and what goes once it has ended.
  bool abandon_once_sent_ = false;
  // Whether the request went over QUIC, as its connection said.
  bool over_quic_ = false;
  base::TimeTicks send_deadline_;
  base::OneShotTimer sent_timer_;
  base::ScopedClosureRunner on_abandoned_end_;
  base::ByteSize received_bytes_at_read_timer_start_;
  base::ByteSize sent_bytes_at_read_timer_start_;
  base::WeakPtrFactory<RequestJob> weak_ptr_factory_{this};
};

}  // namespace mitto

MittoSession::MittoSession() = default;

MittoSession::~MittoSession() {
  // This ends its requests, which have to go before `context` does. A worker
  // thread that is waiting for one of them goes on with an error, and may hold
  // the fetcher for longer, but it starts nothing more.
  cert_net_fetcher->Shutdown();
}

void MittoSession::CancelJobs() {
  while (!jobs.empty()) {
    (*jobs.begin())->Cancel();
  }
}

base::WeakPtr<mitto::RunningRequest> MittoSession::StartPageRequest(
    mitto::RequestClient& client,
    GURL url,
    net::HttpRequestHeaders headers,
    mitto::RequestOptions options,
    std::optional<std::vector<char>> body,
    scoped_refptr<mitto::RequestChannel> body_channel) {
  std::unique_ptr<mitto::RequestJob> job = mitto::RequestJob::ForPage(
      *this, client, std::move(url), std::move(headers), std::move(options),
      std::move(body), std::move(body_channel));
  mitto::RequestJob* const started_job = job.get();
  const base::WeakPtr<mitto::RequestJob> weak_job = job->GetWeakPtr();
  jobs.insert(std::move(job));
  started_job->Start();
  return weak_job;
}

net::CookieStore& MittoSession::cookie_store() {
  return *context->cookie_store();
}

const mitto::NetworkQuality* MittoSession::GetNetworkQuality() const {
  return base::OptionalToPtr(network_quality);
}

mitto::CacheStorageContext& MittoSession::cache_storage() {
  return *cache_storage_context;
}

mitto::StorageQuota& MittoSession::storage_quota() {
  return *quota_manager;
}

mitto::IndexedDbContext& MittoSession::indexed_db() {
  return *indexed_db_context;
}

mitto::StorageContext& MittoSession::storage_context() {
  return *storage;
}

mitto::PreconnectManager& MittoSession::preconnect_manager() {
  return *preconnect_manager_for_pages;
}

mitto::network::LocalNetworkRefusals MittoSession::LocalNetworkRefusalsOf(
    const url::Origin& origin) {
  return local_network_permissions.RefusalsOf(origin);
}

void MittoSession::RefuseLocalNetwork(
    const url::Origin& origin,
    const mitto::network::ClientSecurityState& asker,
    mitto::network::IPAddressSpace space) {
  if (!local_network_permissions.Refuse(origin, asker, space)) {
    return;
  }
  for (const std::unique_ptr<mitto::PageHost>& page : pages) {
    page->DeliverLocalNetworkPermissions(origin);
  }
}

void MittoSession::BroadcastFromPage(const mitto::PageHost& from,
                                     const mitto::StorageKey& storage_key,
                                     const mitto::PageBroadcast& broadcast) {
  for (const std::unique_ptr<mitto::PageHost>& page : pages) {
    if (page.get() != &from) {
      page->DeliverBroadcast(storage_key, broadcast);
    }
  }
}

namespace mitto {
namespace {

// As NetworkContext::ActivateDohProbes() does it. Without probes, secure mode
// automatic never finds a DoH server that it can use.
void ActivateDohProbes(MittoSession* session) {
  session->doh_probes_request =
      session->context->host_resolver()->CreateDohProbeRequest();
  session->doh_probes_request->Start();
}

// What CertVerifier::CreateDefault() makes and what NetworkContext wraps
// Chrome's verifier in, with the trust anchors that a Session adds. //net's own
// factory still chooses the rest, and rebuilds the verifier's CertVerifyProc
// for them.
std::unique_ptr<net::CertVerifier> CreateCertVerifier(
    scoped_refptr<net::CertNetFetcher> cert_net_fetcher,
    bssl::ParsedCertificateList additional_trust_anchors) {
  std::unique_ptr<net::CertVerifierWithUpdatableProc> verifier =
      net::CertVerifier::CreateDefaultWithoutCaching(cert_net_fetcher);
  if (!additional_trust_anchors.empty()) {
    net::CertVerifyProc::InstanceParams instance_params;
    instance_params.additional_trust_anchors =
        std::move(additional_trust_anchors);
    verifier->UpdateVerifyProcData(std::move(cert_net_fetcher),
                                   net::CertVerifyProc::ImplParams(),
                                   instance_params);
  }
  return std::make_unique<net::CachingCertVerifier>(
      std::make_unique<net::CoalescingCertVerifier>(std::move(verifier)));
}

// Makes `directory` if it does not exist and takes a lock on it. Chrome relies
// on being one process, and //net on one backend for each directory. A second
// one in the same process would wait for the first to go, so its requests would
// never end, and one in another process would overwrite the first's files.
int LockHttpCacheDirectory(const base::FilePath& directory,
                           DirectoryLock& lock) {
  if (!base::CreateDirectory(directory)) {
    return net::ERR_CACHE_OPEN_FAILURE;
  }
  switch (lock.Take(directory)) {
    case DirectoryLock::Result::kTaken:
      return net::OK;
    case DirectoryLock::Result::kHeld:
      return net::ERR_CACHE_LOCK_TIMEOUT;
    case DirectoryLock::Result::kFailed:
      return net::ERR_CACHE_OPEN_FAILURE;
  }
  NOTREACHED();
}

// Makes `directory` if it does not exist and takes a lock on it, for the
// Session's storage: Chrome's storage service holds a profile's files alone.
int LockStorageDirectory(const base::FilePath& directory, DirectoryLock& lock) {
  if (!base::CreateDirectory(directory)) {
    return net::ERR_FAILED;
  }
  switch (lock.Take(directory)) {
    case DirectoryLock::Result::kTaken:
      return net::OK;
    case DirectoryLock::Result::kHeld:
      return net::ERR_ACCESS_DENIED;
    case DirectoryLock::Result::kFailed:
      return net::ERR_FAILED;
  }
  NOTREACHED();
}

// Blockfile is what ChooseCacheType() in //components picks on Windows, the
// system of every Persona, while macOS and Linux get the simple backend there.
// It shows on the wire. Its writes never finish at once, so over HTTP/2 a 304
// has ended its stream by the time HttpCache lets the network transaction go.
// The simple backend and the one in memory can finish at once, so they cancel
// that stream, with an RST_STREAM that no Baseline holds. Its destructor also
// waits for its work, so a process can end right after destroying a Session.
//
// A directory of //net's own keeps the caller's files apart from it, because a
// cache that //net cannot read makes it rename the whole directory and delete
// it. Chrome also gives //net a directory for No-Vary-Search, whose writes go
// on after a Session has gone, so here those entries last as long as the
// Session.
void ConfigureHttpCache(net::URLRequestContextBuilder& builder,
                        const SessionSettings& settings) {
  if (!settings.http_cache_in_memory && !settings.http_cache_directory) {
    builder.DisableHttpCache();
    // What Chrome's cache does to a request's Range line, which no Session
    // without one would do.
    builder.set_network_delegate(
        std::make_unique<NoHttpCacheNetworkDelegate>());
    return;
  }
  net::URLRequestContextBuilder::HttpCacheParams params;
  if (settings.http_cache_directory) {
    params.type =
        net::URLRequestContextBuilder::HttpCacheParams::DISK_BLOCKFILE;
    params.path =
        settings.http_cache_directory->Append(kCacheDataDirectoryName);
  }
  builder.EnableHttpCache(params);
}

// Whether a Session's sockets try a connect again that the system refused.
bool RetriesRefusedConnects(const SessionSettings& settings) {
#if BUILDFLAG(IS_WIN)
  // Windows refuses one now and then, see ConnectRetryingSocketFactory.
  return true;
#else
  return settings.refused_connects > 0;
#endif
}

// Called on the network thread.
std::unique_ptr<MittoSession> CreateSessionOnNetworkThread(
    SessionSettings settings,
    DirectoryLock http_cache_directory_lock,
    DirectoryLock storage_directory_lock,
    net::HostResolverManager* host_resolver_manager,
    base::TimeTicks doh_probes_start_time) {
  auto session = std::make_unique<MittoSession>();
  session->http_cache_directory_lock = std::move(http_cache_directory_lock);
  // In the Session's storage directory, or in memory without one, with a
  // profile's quota either way, from the disk that holds the directory or the
  // user's home folder, as a normal window has it.
  session->storage = std::make_unique<StorageContext>(
      settings.storage_directory, std::move(storage_directory_lock));
  session->quota_manager = std::make_unique<StorageQuota>(
      settings.storage_directory,
      base::ThreadPool::CreateSequencedTaskRunner({base::MayBlock()}),
      session->storage->blocking_task_runner());
  session->cache_storage_context = std::make_unique<CacheStorageContext>(
      settings.storage_directory, *session->quota_manager,
      settings.failed_cache_puts);
  session->indexed_db_context = std::make_unique<IndexedDbContext>(
      *session->quota_manager, settings.storage_directory,
      session->storage->blocking_task_runner());
  session->cert_net_fetcher =
      base::MakeRefCounted<net::CertNetFetcherURLRequest>();
  if (settings.dns_nameserver) {
    session->own_host_resolver_manager =
        std::make_unique<net::HostResolverManager>(
            net::HostResolver::ManagerOptions(),
            net::NetworkChangeNotifier::GetSystemDnsConfigNotifier(),
            net::NetLog::Get());
    host_resolver_manager = session->own_host_resolver_manager.get();
    ConfigureStubHostResolver(*host_resolver_manager, settings.dns_nameserver);
  }

  net::URLRequestContextBuilder builder;
  builder.set_host_resolver_manager(host_resolver_manager);
  ConfigureHttpCache(builder, settings);
  // Chrome's network service turns these on. They add to what //net puts in
  // Accept-Encoding, over HTTPS and to localhost only.
  // Upstream: services/network/public/mojom/network_context.mojom
  // Upstream: chrome/browser/net/system_network_context_manager.cc
  builder.set_enable_brotli(true);
  builder.set_enable_zstd(true);
  builder.set_accept_language(settings.accept_language);
  builder.set_user_agent(settings.user_agent);
  builder.set_host_mapping_rules(std::move(settings.host_resolver_rules));
  // Only what the settings name, so that the system's settings stay ignored.
  builder.set_proxy_config_service(
      std::make_unique<net::ProxyConfigServiceFixed>(
          net::ProxyConfigWithAnnotation(settings.proxy_config,
                                         kProxyTrafficAnnotation)));
  session->proxy_credentials = std::move(settings.proxy_credentials);
  session->accept_ch_via_alps = std::move(settings.accept_ch_via_alps);
  session->address_space_overrides =
      std::move(settings.address_space_overrides);
  session->network_quality = std::move(settings.network_quality);
  // Only for a Session that needs one, so that no other has anything between
  // //net and its sockets: one with a SOCKS5 proxy and credentials, and on
  // Windows every Session, whose connects the system refuses now and then.
  std::unique_ptr<net::ClientSocketFactory> socket_factory;
  if (settings.socks5_credentials) {
    socket_factory = std::make_unique<Socks5AuthSocketFactory>(
        *std::move(settings.socks5_credentials));
  }
  if (RetriesRefusedConnects(settings)) {
    socket_factory = std::make_unique<ConnectRetryingSocketFactory>(
        std::move(socket_factory), settings.refused_connects);
  }
  if (socket_factory) {
    builder.set_client_socket_factory(std::move(socket_factory));
  }
  std::unique_ptr<net::CertVerifier> cert_verifier = CreateCertVerifier(
      session->cert_net_fetcher, std::move(settings.additional_trust_anchors));
  if (!settings.ignore_certificate_errors_spki_list.empty()) {
    cert_verifier = std::make_unique<IgnoreErrorsCertVerifier>(
        std::move(cert_verifier),
        std::move(settings.ignore_certificate_errors_spki_list));
  }
  builder.SetCertVerifier(std::move(cert_verifier));
  builder.set_ssl_config_service(
      std::make_unique<SSLConfigServiceMojo>(GetNewSSLConfig()));

  net::HttpNetworkSessionParams session_params;
  auto quic_context = std::make_unique<net::QuicContext>();
  ConfigureQuicParams(&session_params, quic_context->params());
  ConfigureHttp2Params(&session_params);
  quic_context->params()->origins_to_force_quic_on =
      std::move(settings.origins_to_force_quic_on);
  quic_context->params()->force_quic_everywhere =
      settings.force_quic_everywhere;
  builder.set_http_network_session_params(session_params);
  builder.set_quic_context(std::move(quic_context));

  session->context = builder.Build();
  session->cert_net_fetcher->SetURLRequestContext(session->context.get());
  session->preconnect_manager_for_pages =
      std::make_unique<mitto::PreconnectManager>(*session->context);
  ConfigureQuicHints(session->context->http_server_properties());
  // The timer belongs to the Session, so it can only run while the Session
  // exists. NetworkService does this with one timer and a list of contexts.
  session->doh_probes_timer.Start(
      FROM_HERE,
      std::max(doh_probes_start_time - base::TimeTicks::Now(),
               base::TimeDelta()),
      base::BindOnce(&ActivateDohProbes, base::Unretained(session.get())));
  return session;
}

// Process-wide state: what //base needs before //net can run, and the network
// thread that all Sessions live on. It is never destroyed, because the library
// cannot know when the process that loaded it stops using it. That is why the
// library is built to stay loaded until the process exits.
// The steps of a Session's close on the network thread, after IndexedDB's,
// each once the one before has finished. Each keeps the Session, which goes
// last, and `destroyed` is signaled once it has.
void EndClosedSession(std::unique_ptr<MittoSession> session,
                      base::WaitableEvent* destroyed) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](std::unique_ptr<MittoSession> session,
                        base::WaitableEvent* destroyed) {
                       session.reset();
                       destroyed->Signal();
                     },
                     std::move(session), destroyed));
}

void CloseCacheStorage(std::unique_ptr<MittoSession> session,
                       base::WaitableEvent* destroyed) {
  CacheStorageContext* const caches = session->cache_storage_context.get();
  caches->Close(
      base::BindOnce(&EndClosedSession, std::move(session), destroyed));
}

void CloseLocalStorage(std::unique_ptr<MittoSession> session,
                       base::WaitableEvent* destroyed) {
  StorageContext* const storage = session->storage.get();
  storage->Close(
      base::BindOnce(&CloseCacheStorage, std::move(session), destroyed));
}

class NetworkCore final : public net::SystemDnsConfigChangeNotifier::Observer {
 public:
  static NetworkCore& Get() {
    static base::NoDestructor<NetworkCore> instance;
    return *instance;
  }

  NetworkCore() : network_thread_("mitto network") {
#if BUILDFLAG(IS_WIN)
    // Before any thread starts.
    PinLibrary();
#endif
    // Failures reach the caller as return values. Logging them as well would
    // write to the stderr of a program that did not ask for it.
    logging::SetMinLogLevel(logging::LOGGING_FATAL);
    // //net reads the command line, but the arguments of the process that
    // loaded the library are not meant for it.
    base::CommandLine::Init(0, nullptr);
    InitFeatureList();
    // What ChromeMainDelegate::CommonEarlyInitialization() does, in its order.
    // These need the feature list, and have to come before anything asks
    // whether the cache is split or network state partitioned, and before any
    // cache exists.
    net::HttpCache::SplitCacheFeatureEnableByDefault();
    net::NetworkAnonymizationKey::PartitionByDefault();
    base::ThreadPoolInstance::CreateAndStartWithDefaultParams("mitto");
    CHECK(network_thread_.StartWithOptions(
        base::Thread::Options(base::MessagePumpType::IO, 0)));
    RunAndWait(base::BindOnce(&NetworkCore::CreateNetworkChangeNotifier,
                              base::Unretained(this)));
    // Chrome has read these settings by the time a page asks for a host, but a
    // program's first request can come right away. Until the
    // HostResolverManager has them it goes to the system's resolver, which sees
    // no HTTPS records.
    system_dns_config_read_.TimedWait(kSystemDnsConfigTimeout);
    RunAndWait(base::BindOnce(&NetworkCore::CreateHostResolverManager,
                              base::Unretained(this)));
  }

  // net::SystemDnsConfigChangeNotifier::Observer:
  void OnSystemDnsConfigChanged(const net::DnsConfig& config) override {
    system_dns_config_read_.Signal();
  }

  std::unique_ptr<MittoSession> CreateSession(
      SessionSettings settings,
      DirectoryLock http_cache_directory_lock,
      DirectoryLock storage_directory_lock) {
    std::unique_ptr<MittoSession> session;
    RunAndWait(base::BindOnce(
        [](NetworkCore* core, SessionSettings settings,
           DirectoryLock http_cache_directory_lock,
           DirectoryLock storage_directory_lock,
           std::unique_ptr<MittoSession>* session) {
          *session = CreateSessionOnNetworkThread(
              std::move(settings), std::move(http_cache_directory_lock),
              std::move(storage_directory_lock),
              core->host_resolver_manager_.get(), core->doh_probes_start_time_);
        },
        base::Unretained(this), std::move(settings),
        std::move(http_cache_directory_lock), std::move(storage_directory_lock),
        base::Unretained(&session)));
    return session;
  }

  // Waits until `session`'s storage has opened, and returns a net error if it
  // cannot, which a later write would otherwise lose without a word.
  int OpenStorage(MittoSession& session) {
    bool opened = false;
    base::WaitableEvent done;
    PostTask(base::BindOnce(
        [](MittoSession* session, bool* opened, base::WaitableEvent* done) {
          // localStorage's database, then IndexedDB's, then the buckets.
          session->storage->Open(base::BindOnce(
              [](MittoSession* session, bool* opened, base::WaitableEvent* done,
                 bool result) {
                if (!result) {
                  done->Signal();
                  return;
                }
                session->indexed_db_context->Open(base::BindOnce(
                    [](MittoSession* session, bool* opened,
                       base::WaitableEvent* done, bool result) {
                      if (!result) {
                        done->Signal();
                        return;
                      }
                      session->quota_manager->Open(base::BindOnce(
                          [](bool* opened, base::WaitableEvent* done,
                             bool result) {
                            *opened = result;
                            done->Signal();
                          },
                          opened, done));
                    },
                    base::Unretained(session), opened, done));
              },
              base::Unretained(session), base::Unretained(opened),
              base::Unretained(done)));
        },
        base::Unretained(&session), base::Unretained(&opened),
        base::Unretained(&done)));
    done.Wait();
    return opened ? net::OK : net::ERR_FAILED;
  }

  // Waits until `session`'s HTTP cache, if any, can take its first request, and
  // returns a net error if it never can. //net opens a cache for the first
  // request that wants it, and goes on without one if that fails, which nothing
  // would tell a caller.
  int OpenHttpCache(MittoSession& session) {
    int result = net::OK;
    base::WaitableEvent done;
    PostTask(base::BindOnce(
        [](MittoSession* session, int* result, base::WaitableEvent* done) {
          net::HttpCache* const cache =
              session->context->http_transaction_factory()->GetCache();
          if (!cache) {
            done->Signal();
            return;
          }
          auto [from_callback, from_here] =
              base::SplitOnceCallback(base::BindOnce(
                  [](int* result, base::WaitableEvent* done,
                     net::HttpCache::GetBackendResult backend) {
                    if (backend.first != net::OK) {
                      *result = net::ERR_CACHE_OPEN_FAILURE;
                    }
                    done->Signal();
                  },
                  base::Unretained(result), base::Unretained(done)));
          net::HttpCache::GetBackendResult backend =
              cache->GetBackend(std::move(from_callback));
          if (backend.first != net::ERR_IO_PENDING) {
            std::move(from_here).Run(std::move(backend));
          }
        },
        base::Unretained(&session), base::Unretained(&result),
        base::Unretained(&done)));
    done.Wait();
    return result;
  }

  // Ends the Session's requests and Pages and destroys it, and then waits for
  // each Page process to end, and for its storage to be written and closed.
  void DestroySession(std::unique_ptr<MittoSession> session) {
    std::vector<scoped_refptr<PageProcess>> processes;
    base::WaitableEvent destroyed;
    base::WaitableEvent storage_closed;
    PostTask(base::BindOnce(
        [](std::unique_ptr<MittoSession> session,
           std::vector<scoped_refptr<PageProcess>>* processes,
           base::WaitableEvent* destroyed,
           base::WaitableEvent* storage_closed) {
          session->CancelJobs();
          for (const std::unique_ptr<PageHost>& page : session->pages) {
            processes->push_back(page->process());
            page->EndWithSession();
          }
          // Its storage writes what it holds before it goes, so that the
          // next Session of its directory finds it, in this process or
          // another: first IndexedDB's connections close and its file takes
          // what they committed, then localStorage's areas make the changes
          // that wait for their maps, then the Cache API closes, and once the
          // Session has gone localStorage writes the rest and lets its
          // directory go.
          session->storage->WhenClosed(base::BindOnce(
              &base::WaitableEvent::Signal, base::Unretained(storage_closed)));
          IndexedDbContext* const indexed_db =
              session->indexed_db_context.get();
          indexed_db->Close(base::BindOnce(&CloseLocalStorage,
                                           std::move(session), destroyed));
        },
        std::move(session), base::Unretained(&processes),
        base::Unretained(&destroyed), base::Unretained(&storage_closed)));
    destroyed.Wait();
    for (const scoped_refptr<PageProcess>& process : processes) {
      process->WaitForExit(kPageExitGrace);
    }
    storage_closed.Wait();
  }

  // Starts the Page program with `theirs` as its end of the channel, on a
  // thread of its own that never ends: on Linux the kernel kills a Page
  // process when the thread that started it ends. Starting a process can take
  // milliseconds, which the network thread would take from its traffic.
  scoped_refptr<PageProcess> LaunchPage(const base::FilePath& program,
                                        PageChannelEnd theirs) {
    {
      base::AutoLock lock(page_launcher_lock_);
      if (!page_launcher_.IsRunning()) {
        CHECK(page_launcher_.Start());
      }
    }
    scoped_refptr<PageProcess> process;
    base::WaitableEvent done;
    page_launcher_.task_runner()->PostTask(
        FROM_HERE,
        base::BindOnce(
            [](const base::FilePath& program, PageChannelEnd theirs,
               scoped_refptr<PageProcess>* process, base::WaitableEvent* done) {
              *process = PageProcess::Launch(program, std::move(theirs));
              done->Signal();
            },
            program, std::move(theirs), base::Unretained(&process),
            base::Unretained(&done)));
    done.Wait();
    return process;
  }

  // Has `session` own `host`, which starts to read `ours` on the network
  // thread. Returns false if it cannot.
  bool AddPage(MittoSession& session,
               std::unique_ptr<PageHost> host,
               PageChannelEnd ours,
               PageOptions options) {
    bool added = false;
    RunAndWait(base::BindOnce(
        [](MittoSession* session, std::unique_ptr<PageHost> host,
           PageChannelEnd ours, PageOptions options, bool* added) {
          PageHost* const started_host = host.get();
          session->pages.insert(std::move(host));
          if (started_host->Start(std::move(ours), std::move(options))) {
            *added = true;
          } else {
            session->pages.erase(session->pages.find(started_host));
          }
        },
        base::Unretained(&session), std::move(host), std::move(ours),
        std::move(options), base::Unretained(&added)));
    return added;
  }

  // Destroys the Page that `host` names, which closes its channel, unless its
  // Session has gone already.
  void RemovePage(MittoSession* session, base::WeakPtr<PageHost> host) {
    RunAndWait(base::BindOnce(
        [](MittoSession* session, base::WeakPtr<PageHost> host) {
          // The Session owns the Page, so it is there while the Page is.
          if (host) {
            session->pages.erase(session->pages.find(host.get()));
          }
        },
        base::Unretained(session), std::move(host)));
  }

  void StartJob(MittoSession& session, std::unique_ptr<RequestJob> job) {
    PostTask(base::BindOnce(
        [](MittoSession* session, std::unique_ptr<RequestJob> job) {
          RequestJob* const started_job = job.get();
          session->jobs.insert(std::move(job));
          started_job->Start();
        },
        base::Unretained(&session), std::move(job)));
  }

  std::string ListCookies(MittoSession& session) {
    std::string cookies;
    base::WaitableEvent done;
    PostTask(base::BindOnce(
        [](MittoSession* session, std::string* cookies,
           base::WaitableEvent* done) {
          session->context->cookie_store()->GetAllCookiesAsync(base::BindOnce(
              [](std::string* cookies, base::WaitableEvent* done,
                 const net::CookieList& list) {
                *cookies = WriteCookies(list);
                done->Signal();
              },
              base::Unretained(cookies), base::Unretained(done)));
        },
        base::Unretained(&session), base::Unretained(&cookies),
        base::Unretained(&done)));
    done.Wait();
    return cookies;
  }

  // Returns whether the store took every one of them. ParseCookies() has
  // already asked it, so this only guards against //net changing its mind.
  bool SetCookies(MittoSession& session, std::vector<CookieToSet> cookies) {
    bool all_set = true;
    base::WaitableEvent done;
    PostTask(base::BindOnce(
        [](MittoSession* session, std::vector<CookieToSet> cookies,
           bool* all_set, base::WaitableEvent* done) {
          const base::RepeatingClosure one_done = base::BarrierClosure(
              cookies.size(), base::BindOnce(&base::WaitableEvent::Signal,
                                             base::Unretained(done)));
          for (CookieToSet& cookie : cookies) {
            // The caller owns this store, so no rule about where a request
            // comes from stands in its way.
            session->context->cookie_store()->SetCanonicalCookieAsync(
                std::move(cookie.cookie), cookie.source_url,
                net::CookieOptions::MakeAllInclusive(),
                base::BindOnce(
                    [](bool* all_set, const base::RepeatingClosure& one_done,
                       net::CookieAccessResult result) {
                      *all_set = *all_set && result.status.IsInclude();
                      one_done.Run();
                    },
                    base::Unretained(all_set), one_done),
                /*cookie_access_result=*/std::nullopt);
          }
        },
        base::Unretained(&session), std::move(cookies),
        base::Unretained(&all_set), base::Unretained(&done)));
    done.Wait();
    return all_set;
  }

  // Returns how many cookies went.
  uint32_t DeleteCookies(MittoSession& session, CookieFilter filter) {
    uint32_t deleted = 0;
    base::WaitableEvent done;
    PostTask(base::BindOnce(
        [](MittoSession* session, CookieFilter filter, uint32_t* deleted,
           base::WaitableEvent* done) {
          session->context->cookie_store()->DeleteMatchingCookiesAsync(
              base::BindRepeating(&CookieFilter::Matches,
                                  base::Owned(std::make_unique<CookieFilter>(
                                      std::move(filter)))),
              base::BindOnce(
                  [](uint32_t* deleted, base::WaitableEvent* done,
                     uint32_t count) {
                    *deleted = count;
                    done->Signal();
                  },
                  base::Unretained(deleted), base::Unretained(done)));
        },
        base::Unretained(&session), std::move(filter),
        base::Unretained(&deleted), base::Unretained(&done)));
    done.Wait();
    return deleted;
  }

  // Runs `task` on the network thread and returns without waiting for it.
  void PostTask(base::OnceClosure task) {
    network_thread_.task_runner()->PostTask(FROM_HERE, std::move(task));
  }

 private:
  // As the network service does it, on the thread that uses it. This also
  // starts the reading of the system's DNS settings.
  void CreateNetworkChangeNotifier() {
    network_change_notifier_ = net::NetworkChangeNotifier::CreateIfNeeded();
    net::NetworkChangeNotifier::GetSystemDnsConfigNotifier()->AddObserver(this);
  }

  // If the settings have arrived, the new HostResolverManager's copy of them is
  // now in the network thread's queue, ahead of any task that creates a
  // Session.
  void CreateHostResolverManager() {
    net::SystemDnsConfigChangeNotifier* const notifier =
        net::NetworkChangeNotifier::GetSystemDnsConfigNotifier();
    notifier->RemoveObserver(this);
    host_resolver_manager_ = std::make_unique<net::HostResolverManager>(
        net::HostResolver::ManagerOptions(), notifier, net::NetLog::Get());
    ConfigureStubHostResolver(*host_resolver_manager_,
                              /*dns_nameserver=*/std::nullopt);
    doh_probes_start_time_ =
        base::TimeTicks::Now() + kDelayInitialDohProbeTimeout;
  }

  void RunAndWait(base::OnceClosure task) {
    base::WaitableEvent done;
    network_thread_.task_runner()->PostTask(
        FROM_HERE, std::move(task).Then(base::BindOnce(
                       &base::WaitableEvent::Signal, base::Unretained(&done))));
    done.Wait();
  }

  base::AtExitManager at_exit_manager_;
  base::Thread network_thread_;
  base::WaitableEvent system_dns_config_read_;
  // Started for the first Page.
  base::Lock page_launcher_lock_;
  base::Thread page_launcher_{"mitto page launcher"};

  // These are used only on the network thread.
  std::unique_ptr<net::NetworkChangeNotifier> network_change_notifier_;
  std::unique_ptr<net::HostResolverManager> host_resolver_manager_;
  base::TimeTicks doh_probes_start_time_;
};

// Returns `headers` in the same order, or nullopt if they cannot be sent as
// given.
std::optional<net::HttpRequestHeaders> ToRequestHeaders(
    base::span<const MittoHeader> headers) {
  net::HttpRequestHeaders request_headers;
  for (const MittoHeader& header : headers) {
    if (!header.name || !header.value) {
      return std::nullopt;
    }
    // SAFETY: The C API says each string holds the size that goes with it.
    const std::string_view name =
        UNSAFE_BUFFERS(std::string_view(header.name, header.name_size));
    const std::string_view value =
        UNSAFE_BUFFERS(std::string_view(header.value, header.value_size));
    // SetHeader() CHECKs that both are valid, and a name it already holds would
    // silently take the new value at the old position. //net would silently
    // drop a Referer, because it only sends the one from SetReferrer().
    if (!net::HttpUtil::IsValidHeaderName(name) ||
        !net::HttpUtil::IsValidHeaderValue(value) ||
        request_headers.HasHeader(name) ||
        base::EqualsCaseInsensitiveASCII(name,
                                         net::HttpRequestHeaders::kReferer)) {
      return std::nullopt;
    }
    request_headers.SetHeader(name, value);
  }
  return request_headers;
}

// Copies `data` into a malloc'd buffer with a trailing NUL byte.
char* CopyToNewBuffer(std::string_view data) {
  const size_t buffer_size = data.size() + 1;
  char* const buffer = static_cast<char*>(malloc(buffer_size));
  CHECK(buffer);
  // SAFETY: `buffer` was just allocated with `buffer_size` bytes.
  base::span<char> output = UNSAFE_BUFFERS(base::span(buffer, buffer_size));
  output.copy_prefix_from(data);
  output[data.size()] = '\0';
  return buffer;
}

}  // namespace
}  // namespace mitto

extern "C" {

uint32_t mitto_abi_version(void) {
  return MITTO_ABI_VERSION;
}

const char* mitto_net_error_name(int32_t net_error) {
  // The list and not net::ErrorToShortString(), which reports an unknown value
  // as a bug in //net. Here it comes from outside the library.
  switch (net_error) {
    case net::OK:
      return "OK";
#define NET_ERROR(label, value) \
  case net::ERR_##label:        \
    return "ERR_" #label;
#include "net/base/net_error_list.h"
#undef NET_ERROR
    default:
      return "ERR_<unknown>";
  }
}

int32_t mitto_session_create(const char* settings,
                             size_t settings_size,
                             MittoSession** session) {
  if (!session) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *session = nullptr;
  if (!settings) {
    return net::ERR_INVALID_ARGUMENT;
  }

  mitto::NetworkCore& core = mitto::NetworkCore::Get();
  // SAFETY: The C API says `settings` holds `settings_size` bytes.
  std::optional<mitto::SessionSettings> parsed = mitto::ParseSessionSettings(
      UNSAFE_BUFFERS(std::string_view(settings, settings_size)));
  if (!parsed) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // Before anything is locked or made.
  std::unique_ptr<mitto::WindowsFonts> windows_fonts;
  if (parsed->windows_fonts_directory) {
    windows_fonts = mitto::WindowsFonts::Open(*parsed->windows_fonts_directory);
    if (!windows_fonts) {
      return net::ERR_FILE_NOT_FOUND;
    }
  }
  mitto::DirectoryLock http_cache_directory_lock;
  if (parsed->http_cache_directory) {
    const int result = mitto::LockHttpCacheDirectory(
        *parsed->http_cache_directory, http_cache_directory_lock);
    if (result != net::OK) {
      return result;
    }
  }
  mitto::DirectoryLock storage_directory_lock;
  if (parsed->storage_directory) {
    const int result = mitto::LockStorageDirectory(*parsed->storage_directory,
                                                   storage_directory_lock);
    if (result != net::OK) {
      return result;
    }
  }
  std::unique_ptr<MittoSession> created = core.CreateSession(
      std::move(*parsed), std::move(http_cache_directory_lock),
      std::move(storage_directory_lock));
  // Only its Pages use it, and it has none yet.
  created->windows_fonts_for_pages = std::move(windows_fonts);
  int result = core.OpenHttpCache(*created);
  if (result == net::OK) {
    result = core.OpenStorage(*created);
  }
  if (result != net::OK) {
    core.DestroySession(std::move(created));
    return result;
  }
  *session = created.release();
  return net::OK;
}

void mitto_session_destroy(MittoSession* session) {
  if (session) {
    session->ready_requests.EndWaitsAndWaitForThem();
    mitto::NetworkCore::Get().DestroySession(base::WrapUnique(session));
  }
}

int32_t mitto_session_list_cookies(MittoSession* session,
                                   char** cookies,
                                   size_t* cookies_size) {
  if (!cookies || !cookies_size) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *cookies = nullptr;
  *cookies_size = 0;
  if (!session) {
    return net::ERR_INVALID_ARGUMENT;
  }
  const std::string json = mitto::NetworkCore::Get().ListCookies(*session);
  *cookies = mitto::CopyToNewBuffer(json);
  *cookies_size = json.size();
  return net::OK;
}

int32_t mitto_session_set_cookies(MittoSession* session,
                                  const char* cookies,
                                  size_t cookies_size) {
  if (!session || !cookies) {
    return net::ERR_INVALID_ARGUMENT;
  }
  mitto::NetworkCore& core = mitto::NetworkCore::Get();
  // SAFETY: The C API says `cookies` holds `cookies_size` bytes.
  std::optional<std::vector<mitto::CookieToSet>> parsed = mitto::ParseCookies(
      UNSAFE_BUFFERS(std::string_view(cookies, cookies_size)));
  if (!parsed || !core.SetCookies(*session, *std::move(parsed))) {
    return net::ERR_INVALID_ARGUMENT;
  }
  return net::OK;
}

int32_t mitto_session_delete_cookies(MittoSession* session,
                                     const char* filter,
                                     size_t filter_size,
                                     uint32_t* deleted) {
  if (!deleted) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *deleted = 0;
  if (!session || !filter) {
    return net::ERR_INVALID_ARGUMENT;
  }
  mitto::NetworkCore& core = mitto::NetworkCore::Get();
  // SAFETY: The C API says `filter` holds `filter_size` bytes.
  std::optional<mitto::CookieFilter> parsed = mitto::ParseCookieFilter(
      UNSAFE_BUFFERS(std::string_view(filter, filter_size)));
  if (!parsed) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *deleted = core.DeleteCookies(*session, *std::move(parsed));
  return net::OK;
}

void mitto_cookies_free(char* cookies) {
  free(cookies);
}

int32_t mitto_session_event_fd(MittoSession* session, int32_t* fd) {
  if (!fd) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *fd = -1;
  if (!session) {
    return net::ERR_INVALID_ARGUMENT;
  }
#if BUILDFLAG(IS_WIN)
  return net::ERR_NOT_IMPLEMENTED;
#else
  const std::optional<int> descriptor =
      session->ready_requests.GetFileDescriptor();
  if (!descriptor) {
    return net::ERR_INSUFFICIENT_RESOURCES;
  }
  *fd = *descriptor;
  return net::OK;
#endif
}

int32_t mitto_session_next_ready(MittoSession* session,
                                 int32_t* kind,
                                 void** handle) {
  if (!kind || !handle) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *kind = 0;
  *handle = nullptr;
  if (!session) {
    return net::ERR_INVALID_ARGUMENT;
  }
  const std::optional<mitto::ReadyHandle> ready =
      session->ready_requests.Take();
  if (!ready) {
    return net::ERR_IO_PENDING;
  }
  *kind = ready->kind;
  *handle = reinterpret_cast<void*>(ready->address);
  return net::OK;
}

int32_t mitto_session_wait_for_event(MittoSession* session,
                                     int64_t timeout_ms) {
  if (!session) {
    return net::ERR_INVALID_ARGUMENT;
  }
  std::optional<base::TimeDelta> timeout;
  if (timeout_ms >= 0) {
    timeout = base::Milliseconds(timeout_ms);
  }
  return session->ready_requests.Wait(timeout);
}

void mitto_session_end_waits(MittoSession* session) {
  if (session) {
    session->ready_requests.EndWaits();
  }
}

int32_t mitto_request_start(MittoSession* session,
                            const char* url,
                            const MittoHeader* headers,
                            size_t header_count,
                            const char* options,
                            size_t options_size,
                            const uint8_t* body,
                            size_t body_size,
                            MittoRequest** request) {
  if (!request) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *request = nullptr;
  if (!session || !url || (!headers && header_count != 0) || !options ||
      (!body && body_size != 0)) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // SAFETY: The C API says `headers` holds `header_count` elements. A span can
  // be null only if it is empty, which the check above makes sure of.
  std::optional<net::HttpRequestHeaders> request_headers =
      mitto::ToRequestHeaders(
          UNSAFE_BUFFERS(base::span(headers, header_count)));
  // SAFETY: The C API says `options` holds `options_size` bytes.
  std::optional<mitto::RequestOptions> parsed_options =
      mitto::ParseRequestOptions(
          UNSAFE_BUFFERS(std::string_view(options, options_size)));
  if (!request_headers || !parsed_options ||
      (parsed_options->stream_body && body)) {
    return net::ERR_INVALID_ARGUMENT;
  }

  std::optional<std::vector<char>> request_body;
  if (body) {
    // SAFETY: The C API says `body` holds `body_size` bytes.
    const base::span<const char> bytes =
        base::as_chars(UNSAFE_BUFFERS(base::span(body, body_size)));
    request_body.emplace(bytes.begin(), bytes.end());
  }

  auto handle = std::make_unique<MittoRequest>();
  handle->channel = base::MakeRefCounted<mitto::RequestChannel>();
  if (parsed_options->stream_body) {
    handle->channel->OpenBody(parsed_options->stream_body_size);
  }
  std::unique_ptr<mitto::RequestJob> job = mitto::RequestJob::ForCaller(
      *session, reinterpret_cast<uintptr_t>(handle.get()), handle->channel,
      GURL(url), std::move(*request_headers), std::move(*parsed_options),
      std::move(request_body));
  handle->job = job->GetWeakPtr();
  mitto::NetworkCore::Get().StartJob(*session, std::move(job));
  *request = handle.release();
  return net::OK;
}

int32_t mitto_request_next_event(MittoRequest* request,
                                 int64_t timeout_ms,
                                 MittoEvent* event) {
  if (!event) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *event = {};
  if (!request) {
    return net::ERR_INVALID_ARGUMENT;
  }
  std::optional<base::TimeDelta> timeout;
  if (timeout_ms >= 0) {
    timeout = base::Milliseconds(timeout_ms);
  }
  mitto::RequestEvent next;
  const int result = request->channel->NextEvent(timeout, next);
  if (result != net::OK) {
    return result;
  }
  event->type = next.type;
  event->status = next.status;
  event->net_error = next.net_error;
  if (next.type == MITTO_EVENT_RESPONSE_STARTED) {
    event->from_cache = next.from_cache;
    event->protocol = mitto::CopyToNewBuffer(next.protocol);
  }
  if (next.type == MITTO_EVENT_RESPONSE_STARTED ||
      next.type == MITTO_EVENT_REDIRECT_FOLLOWED) {
    event->url = mitto::CopyToNewBuffer(next.url);
    event->headers = mitto::CopyToNewBuffer(next.headers);
    event->headers_size = next.headers.size();
  }
  return net::OK;
}

int32_t mitto_request_read(MittoRequest* request,
                           uint8_t* buffer,
                           size_t size) {
  if (!request || !buffer || size == 0) {
    return net::ERR_INVALID_ARGUMENT;
  }
  bool start_reading = false;
  // SAFETY: The C API says `buffer` holds `size` bytes.
  const int result = request->channel->Read(
      UNSAFE_BUFFERS(base::span(buffer, size)), start_reading);
  if (start_reading) {
    mitto::NetworkCore::Get().PostTask(
        base::BindOnce(&mitto::RequestJob::ReadBody, request->job));
  }
  return result;
}

int32_t mitto_request_write_body(MittoRequest* request,
                                 const uint8_t* data,
                                 size_t size) {
  if (!request || !data || size == 0) {
    return net::ERR_INVALID_ARGUMENT;
  }
  bool wake_network_thread = false;
  // SAFETY: The C API says `data` holds `size` bytes.
  const int result = request->channel->WriteBody(
      UNSAFE_BUFFERS(base::span(data, size)), wake_network_thread);
  if (wake_network_thread) {
    mitto::NetworkCore::Get().PostTask(
        base::BindOnce(&mitto::RequestJob::SendBody, request->job));
  }
  return result;
}

int32_t mitto_request_end_body(MittoRequest* request) {
  if (!request) {
    return net::ERR_INVALID_ARGUMENT;
  }
  bool wake_network_thread = false;
  const int result = request->channel->EndBody(wake_network_thread);
  if (wake_network_thread) {
    mitto::NetworkCore::Get().PostTask(
        base::BindOnce(&mitto::RequestJob::SendBody, request->job));
  }
  return result;
}

void mitto_request_cancel(MittoRequest* request) {
  if (request) {
    mitto::NetworkCore::Get().PostTask(
        base::BindOnce(&mitto::RequestJob::Cancel, request->job));
  }
}

void mitto_request_release(MittoRequest* request) {
  if (request) {
    mitto_request_cancel(request);
    delete request;
  }
}

void mitto_event_free(MittoEvent* event) {
  if (!event) {
    return;
  }
  free(event->protocol);
  free(event->url);
  free(event->headers);
  *event = {};
}

int32_t mitto_page_open(MittoSession* session,
                        const char* options,
                        size_t options_size,
                        MittoPage** page) {
  if (!page) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *page = nullptr;
  if (!session || !options) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // SAFETY: The C API says `options` holds `options_size` bytes.
  std::optional<mitto::PageOptions> parsed_options = mitto::ParsePageOptions(
      UNSAFE_BUFFERS(std::string_view(options, options_size)));
  if (!parsed_options) {
    return net::ERR_INVALID_ARGUMENT;
  }
  const base::FilePath program = mitto::PageProgramPath();
  if (program.empty() || !base::PathExists(program)) {
    return net::ERR_FILE_NOT_FOUND;
  }

  parsed_options->navigation_start = base::TimeTicks::Now();
  mitto::NetworkCore& core = mitto::NetworkCore::Get();
  mitto::PageChannelEnd ours;
  mitto::PageChannelEnd theirs;
  if (!mitto::CreatePageChannel(ours, theirs)) {
    return net::ERR_INSUFFICIENT_RESOURCES;
  }
  scoped_refptr<mitto::PageProcess> process =
      core.LaunchPage(program, std::move(theirs));
  if (!process) {
    return net::ERR_FAILED;
  }
  auto handle = std::make_unique<MittoPage>();
  handle->events = base::MakeRefCounted<mitto::PageEvents>();
  handle->process = process;
  handle->session = session;
  auto host = std::make_unique<mitto::PageHost>(
      handle->events, process, session->ready_requests,
      reinterpret_cast<uintptr_t>(handle.get()), *session);
  handle->host = host->GetWeakPtr();
  if (!core.AddPage(*session, std::move(host), std::move(ours),
                    *std::move(parsed_options))) {
    process->Kill();
    process->WaitForExit(mitto::kPageExitGrace);
    return net::ERR_FAILED;
  }
  *page = handle.release();
  return net::OK;
}

int32_t mitto_page_process_id(MittoPage* page, int64_t* process_id) {
  if (!process_id) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *process_id = 0;
  if (!page) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *process_id = page->process->pid();
  return net::OK;
}

int32_t mitto_page_evaluate(MittoPage* page,
                            uint64_t window,
                            const char* script,
                            size_t script_size,
                            uint64_t* call) {
  if (!call) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *call = 0;
  if (!page || !script) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // SAFETY: The C API says `script` holds `script_size` bytes.
  const std::string_view text =
      UNSAFE_BUFFERS(std::string_view(script, script_size));
  if (text.size() > mitto::kMaxScriptSize) {
    return net::ERR_MSG_TOO_BIG;
  }
  if (!base::IsStringUTF8AllowingNoncharacters(text)) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // A window that no event has given yet.
  if (window > page->events->LastWindow()) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *call = page->events->NewCall();
  mitto::NetworkCore::Get().PostTask(base::BindOnce(
      [](base::WeakPtr<mitto::PageHost> host,
         scoped_refptr<mitto::PageEvents> events, uint64_t call,
         uint64_t window, std::string script) {
        if (host) {
          host->Evaluate(call, window, std::move(script));
        } else {
          // The Session has gone, and the Page with it.
          events->PushCallAfterEnd(MITTO_PAGE_EVENT_EVALUATED, call, window);
        }
      },
      page->host, page->events, *call, window, std::string(text)));
  return net::OK;
}

int32_t mitto_page_input(MittoPage* page,
                         uint64_t window,
                         uint32_t flags,
                         const char* samples,
                         size_t samples_size,
                         uint64_t* call) {
  if (!call) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *call = 0;
  if (!page || !samples || (flags & ~uint32_t{MITTO_PAGE_INPUT_AFTER}) != 0) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // SAFETY: The C API says `samples` holds `samples_size` bytes.
  const std::string_view bytes =
      UNSAFE_BUFFERS(std::string_view(samples, samples_size));
  if (bytes.size() > mitto::kMaxInputSamplesSize) {
    return net::ERR_MSG_TOO_BIG;
  }
  // By the rules that the Page reads them by, which it ends at one against.
  if (mitto::InputSamplesRefusal(bytes)) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // A window that no event has given yet.
  if (window > page->events->LastWindow()) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *call = page->events->NewCall();
  mitto::PageInput input;
  input.call = *call;
  input.window = window;
  input.after = (flags & MITTO_PAGE_INPUT_AFTER) != 0;
  input.samples = std::string(bytes);
  mitto::NetworkCore::Get().PostTask(base::BindOnce(
      [](base::WeakPtr<mitto::PageHost> host,
         scoped_refptr<mitto::PageEvents> events, mitto::PageInput input) {
        if (host) {
          host->PlayInput(std::move(input));
        } else {
          // The Session has gone, and the Page with it.
          events->PushCallAfterEnd(MITTO_PAGE_EVENT_INPUT_PLAYED, input.call,
                                   input.window);
        }
      },
      page->host, page->events, std::move(input)));
  return net::OK;
}

int32_t mitto_page_locate(MittoPage* page,
                          uint64_t window,
                          const char* selector,
                          size_t selector_size,
                          uint64_t* call) {
  if (!call) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *call = 0;
  if (!page || !selector) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // SAFETY: The C API says `selector` holds `selector_size` bytes.
  const std::string_view text =
      UNSAFE_BUFFERS(std::string_view(selector, selector_size));
  if (mitto::SelectorRefusal(text)) {
    return net::ERR_INVALID_ARGUMENT;
  }
  // A window that no event has given yet.
  if (window > page->events->LastWindow()) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *call = page->events->NewCall();
  mitto::NetworkCore::Get().PostTask(base::BindOnce(
      [](base::WeakPtr<mitto::PageHost> host,
         scoped_refptr<mitto::PageEvents> events, mitto::PageLocate locate) {
        if (host) {
          host->Locate(std::move(locate));
        } else {
          // The Session has gone, and the Page with it.
          events->PushCallAfterEnd(MITTO_PAGE_EVENT_LOCATED, locate.call,
                                   locate.window);
        }
      },
      page->host, page->events,
      mitto::PageLocate{
          .call = *call, .window = window, .selector = std::string(text)}));
  return net::OK;
}

int32_t mitto_page_next_event(MittoPage* page,
                              int64_t timeout_ms,
                              MittoPageEvent* event) {
  if (!event) {
    return net::ERR_INVALID_ARGUMENT;
  }
  *event = {};
  if (!page) {
    return net::ERR_INVALID_ARGUMENT;
  }
  std::optional<base::TimeDelta> timeout;
  if (timeout_ms >= 0) {
    timeout = base::Milliseconds(timeout_ms);
  }
  mitto::PageEvent next;
  const int result = page->events->NextEvent(timeout, next);
  if (result != net::OK) {
    return result;
  }
  event->type = next.type;
  event->error = next.error;
  event->call = next.call;
  event->window = next.window;
  if (next.type == MITTO_PAGE_EVENT_EVALUATED &&
      next.error == MITTO_PAGE_ERROR_NONE) {
    event->json = mitto::CopyToNewBuffer(next.json);
    event->json_size = next.json.size();
  }
  if (next.error != MITTO_PAGE_ERROR_NONE ||
      next.outcome != MITTO_PAGE_INPUT_PLAYED ||
      next.type == MITTO_PAGE_EVENT_CONSOLE ||
      next.type == MITTO_PAGE_EVENT_KNOWN_GAP) {
    event->message = mitto::CopyToNewBuffer(next.message);
    event->message_size = next.message.size();
  }
  event->level = next.level;
  event->outcome = next.outcome;
  if (next.type == MITTO_PAGE_EVENT_LOCATED) {
    event->place = {.viewport_width = next.places.viewport.x,
                    .viewport_height = next.places.viewport.y,
                    .mouse_x = next.places.mouse.x,
                    .mouse_y = next.places.mouse.y,
                    .area_x = next.places.area.x,
                    .area_y = next.places.area.y,
                    .area_width = next.places.area_size.x,
                    .area_height = next.places.area_size.y,
                    .scroll_x = next.places.scroll.x,
                    .scroll_y = next.places.scroll.y};
  }
  if (next.type == MITTO_PAGE_EVENT_NAVIGATED) {
    event->status = next.status;
    event->net_error = next.net_error;
    event->restored = next.restored ? 1 : 0;
  }
  if (next.type == MITTO_PAGE_EVENT_NAVIGATED ||
      next.type == MITTO_PAGE_EVENT_NAVIGATION_STARTED ||
      next.type == MITTO_PAGE_EVENT_URL_CHANGED ||
      next.type == MITTO_PAGE_EVENT_WINDOW_OPENED) {
    event->url = mitto::CopyToNewBuffer(next.url);
    event->url_size = next.url.size();
  }
  return net::OK;
}

void mitto_page_event_free(MittoPageEvent* event) {
  if (!event) {
    return;
  }
  free(event->json);
  free(event->message);
  free(event->url);
  *event = {};
}

void mitto_page_end_waits(MittoPage* page) {
  if (page) {
    page->events->EndWaits();
  }
}

void mitto_page_close(MittoPage* page) {
  if (!page) {
    return;
  }
  mitto::NetworkCore::Get().RemovePage(page->session, page->host);
  page->process->WaitForExit(mitto::kPageExitGrace);
  delete page;
}

}  // extern "C"
