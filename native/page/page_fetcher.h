// What a window's fetch() asks its Session through: each request a fetch
// Request Kind's, on the Page's requests, with the document as its Initiator.
// One serves one window, and cancels what it has open when it stops or goes,
// as a document's loaders are cancelled when it goes, but for keepalive
// requests, which it lets go on.

#ifndef MITTO_PAGE_PAGE_FETCHER_H_
#define MITTO_PAGE_PAGE_FETCHER_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/dom/fetcher.h"
#include "mitto/page/page_requests.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

// The byte of a request's referrer policy, where kDefault leaves the
// document's to the Session.
PageReferrerPolicy ToPageReferrerPolicy(FetchReferrerPolicy policy);

// The digests that a response's Unencoded-Digest line asserts, as the DOM
// keeps them.
std::vector<IntegrityMetadata> UnencodedDigestsOf(
    const PageResponseStarted& response);

class PageFetcher final : public Fetcher {
 public:
  // The fetcher of a document, or of a worker.
  enum class Kind { kDocument, kWorker };

  // `context` is the window or the worker whose fetcher this is, whose
  // policies hold the redirects of its requests, as a ResourceFetcher's
  // FetchContext is its owner's, whichever realm called it.
  PageFetcher(PageRequests& requests, Kind kind, ExecutionContext& context);

  PageFetcher(const PageFetcher&) = delete;
  PageFetcher& operator=(const PageFetcher&) = delete;

  // Stops the requests that are open, as Stop() does.
  ~PageFetcher() override;

  // The context has gone: each open request is cancelled, or, if it is a
  // keepalive request or a worker's, let go, and its client hears nothing more.
  // The Session ends a worker's once it hears that the worker has gone, as the
  // network service does once the worker's thread has ended, so what a worker
  // asks for just before it closes is still sent. The clients go with the
  // fetcher, since one of them may be what ended the context, and still run.
  void Stop();
  // As Stop(), for the old document of a window that a document of its
  // origin keeps, whose context goes on: each client then hears that its
  // request failed, a keepalive one's too, whose request goes on, as Blink's
  // ResourceFetcher::StopFetching() fails the old document's loaders.
  void Abort();
  // As a frame that goes stops its loading while its context still runs:
  // each client that ends then (FetchClient::EndsAsFrameGoes()) hears that
  // its request failed, as Blink's fetch() does, and the request is
  // cancelled, or let go for a keepalive one, which goes on. The others, a
  // deferred one among them, wait for Stop().
  void StopFetching();
  // ResourceFetcher::StopFetching() as window.stop() runs it, while the
  // document goes on: each of the requests `numbers` names that is still open
  // but a deferred one is cancelled, or let go for a keepalive one, which goes
  // on in the Session, and its client hears that it failed with ERR_ABORTED,
  // as Blink's loaders' clients hear of a cancellation. OpenRequests() gives
  // the numbers, as of before any client heard of the stop.
  std::vector<uint64_t> OpenRequests() const;
  void StopForWindow(const std::vector<uint64_t>& numbers);

  // Fetcher:
  void Fetch(FetchRequestData request,
             std::unique_ptr<FetchClient> client) override;
  void FetchSynchronously(FetchRequestData request,
                          base::TimeDelta timeout,
                          FetchClient& client) override;
  void TakeFrameCacheMode(FetchRequestData& request) const override;
  bool HasFinishedResponse(std::string_view url) const override;
  void PrefetchDns(const GURL& url) override;
  void Preconnect(const GURL& url, bool allow_credentials) override;

  // What sends the stale revalidation of `request`, which went with
  // allows_stale and whose redirects `checks` held, through this fetcher, as
  // Blink's ResourceFetcher::RevalidateStaleResource() copies the stale
  // resource's request: at the lowest priority, taking no stale response, and
  // held to the context's enforced policies again, which report nothing. It
  // adds an entry of initiator type "other" to the Performance Timeline and
  // ends once all of its body has come or it fails. Unless it `finishes`, as a
  // copy of fetch()'s, whose stream nothing reads, does not, it does both only
  // if it fails.
  StaleRevalidator StaleRevalidatorFor(PageRequest request,
                                       const FetchRedirectChecks& checks,
                                       bool finishes);

 private:
  class Request;

  // The Session's request for `data`, or nothing for one that takes more than
  // a frame holds, a Known Gap.
  static std::optional<PageRequest> ToPageRequest(FetchRequestData& data);

  // Destroys request `number` and its client.
  void Finished(uint64_t number);
  // Request `number`, which fetch() or an XMLHttpRequest let go of, waits for
  // the task that cancels it (PageRequests::FailAndCancelLater()).
  void WaitForCancel(uint64_t number);
  // Cancels at once each request that waits for that task, as Blink's
  // ResourceFetcher::StopFetching() cancels the loaders of its resources, so
  // that the Session hears of each cancel before it hears that the document
  // or the frame has gone, and lets no such keepalive request go on.
  void CancelThoseLetGo();

  // ScheduleStaleRevalidate(): the revalidation goes from a later task of the
  // context's networking task runner, and RevalidateStaleResource() sends it.
  void ScheduleStaleRevalidation(PageRequest request,
                                 FetchRedirectChecks checks,
                                 bool finishes,
                                 base::OnceClosure ended);
  void RevalidateStale(PageRequest request,
                       FetchRedirectChecks checks,
                       bool finishes,
                       base::OnceClosure ended);

  const raw_ref<PageRequests> requests_;
  std::map<uint64_t, std::unique_ptr<Request>> open_;
  // The requests that Stop() stopped.
  std::vector<std::unique_ptr<Request>> stopped_;
  const Kind kind_;
  const cppgc::WeakPersistent<ExecutionContext> context_;
  // The bytes of the bodies of the open keepalive requests.
  size_t keepalive_bytes_ = 0;
  // The requests that wait for the task that cancels them (WaitForCancel()).
  std::vector<uint64_t> cancels_later_;
  // The final URLs of the responses that have come whole, as the Session
  // keeps them for the document.
  std::set<std::string, std::less<>> finished_responses_;
  base::WeakPtrFactory<PageFetcher> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_FETCHER_H_
